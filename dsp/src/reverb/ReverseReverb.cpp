#include "ocean/dsp/reverb/ReverseReverb.h"
#include "ocean/dsp/TempoMath.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ocean::dsp::reverb
{
    namespace
    {
        int latencyForWindow (int W) noexcept { return 2 * W + (W + 3) / 4; }

        /** Largest window whose Swell latency fits inside D. */
        int windowForLatency (int D) noexcept
        {
            int W = static_cast<int> (static_cast<int64_t> (D) * 4 / 9);
            while (W > 0 && latencyForWindow (W) > D) --W;
            return W;
        }

        FdnReverb::Settings verbSettings (const Params& p, bool withPreDelay)
        {
            FdnReverb::Settings s;
            s.size = p.size;
            s.decaySec = p.decaySec;
            s.dampHz = p.dampHz;
            s.preDelayMs = withPreDelay ? p.preDelayMs : 0.0f;
            s.modDepth = 1.0f;
            return s;
        }

        float tremGain (double phase, float depth) noexcept
        {
            const double c = std::cos (2.0 * kPi * phase);
            const float gate = static_cast<float> (std::clamp (0.5 + 1.5 * c, 0.0, 1.0));   // rounded square "chop"
            return 1.0f - depth * (1.0f - gate);
        }
    }

    //==============================================================================
    int ReverseReverb::windowSamples (const Params& p, double sampleRate, double bpm) noexcept
    {
        double secs;
        if (p.timeMode == TimeMode::Sync)
        {
            const auto idx = static_cast<size_t> (std::clamp (p.windowIndex, 0, static_cast<int> (kWindowBeats.size()) - 1));
            secs = kWindowBeats[idx] * 60.0 / std::clamp (bpm, 30.0, 300.0);
        }
        else
        {
            secs = p.windowMs * 0.001;
        }
        secs = std::clamp (secs, kMinWindowSeconds, kMaxWindowSeconds);
        return static_cast<int> (std::lround (secs * sampleRate));
    }

    int ReverseReverb::latencyFor (const Params& p, double sampleRate, double bpm) noexcept
    {
        return p.mode == Mode::SwellIntoNote ? latencyForWindow (windowSamples (p, sampleRate, bpm)) : 0;
    }

    //==============================================================================
    void ReverseReverb::prepare (double sampleRate)
    {
        sr = sampleRate;
        maxWin = static_cast<int> (std::ceil (kMaxWindowSeconds * sr)) + 1;
        const int xfMax = static_cast<int> (std::ceil (kMaxXfadeMs * 0.001 * sr));

        int dryCap = 1;
        while (dryCap < latencyForWindow (maxWin) + 8) dryCap <<= 1;
        for (auto& b : dryBuf) b.assign (static_cast<size_t> (dryCap), 0.0f);
        dryMask = dryCap - 1;

        for (auto& buf : inBuf)   for (auto& ch : buf) ch.assign (static_cast<size_t> (maxWin), 0.0f);
        for (auto& e : winEnv)    e.assign (static_cast<size_t> (maxWin / kEnvBlock + 2), 0.0f);
        winPeak = { 0.0f, 0.0f };
        for (auto& buf : tailBuf) for (auto& ch : buf) ch.assign (static_cast<size_t> (maxWin), 0.0f);
        zCap = maxWin + xfMax;
        for (auto& buf : zBuf)    for (auto& ch : buf) ch.assign (static_cast<size_t> (zCap), 0.0f);

        renderVerb.set (verbSettings (params, false));
        renderVerb.prepare (sr);
        liveVerb.set (verbSettings (params, true));
        liveVerb.prepare (sr);

        mixSmooth.prepare (sr, 20.0);
        widthSmooth.prepare (sr, 30.0);
        wetEnv.prepare (sr, 5.0, 120.0);
        enableRamp.setTimeSamples (0.02 * sr);

        latency = latencyFor (params, sr, lastBpm);
        reset();
    }

    void ReverseReverb::reset()
    {
        for (auto& b : dryBuf) std::fill (b.begin(), b.end(), 0.0f);
        dryW = 0;
        now = 0;
        winStart = 0;
        winPos = 0;
        winLen = std::max (1, windowSamples (params, sr, lastBpm));
        lastWinIndex = std::numeric_limits<int64_t>::min();
        inCur = 0;
        firstBlock = true;
        prevWindowPeak = 0.0f;
        prevWindowLen = 0;
        zNext = 0;
        job = Job{};
        for (auto& p : players) p = Player{};
        tailCur = tailPlayBuf = tailPlayLen = tailPlayPos = 0;
        renderVerb.reset();
        liveVerb.reset();
        for (auto& f : lowCut) f.reset();
        for (auto& f : highCut) f.reset();
        filterCountdown = 0;
        mixSmooth.snap (params.mix);
        widthSmooth.snap (params.width);
        enableRamp.snap (params.enabled ? 1.0f : 0.0f);
        wetEnv.reset();
        lastWetMono = 0.0f;
        tremPhase = 0.0;
        updateFilters();
    }

    void ReverseReverb::updateFilters() noexcept
    {
        for (size_t ch = 0; ch < 2; ++ch)
        {
            lowCut[ch].setCoefficients (sr, std::clamp (params.lowCutHz, 20.0f, 2000.0f));
            highCut[ch].setCoefficients (sr, std::clamp (params.highCutHz, 1000.0f, 20000.0f));
        }
    }

    float ReverseReverb::shapeGain (double x) const noexcept
    {
        if (params.shape <= 0.001f) return 1.0f;
        return static_cast<float> (std::pow (std::clamp (x, 0.0, 1.0), 3.0 * params.shape));
    }

    //==============================================================================
    void ReverseReverb::closeWindow (int64_t /*at*/) noexcept
    {
        const int L = std::min (winPos, maxWin);

        if (params.mode == Mode::SwellIntoNote)
        {
            const int W = windowForLatency (latency);
            if (L >= 64 && W >= static_cast<int> (kMinWindowSeconds * sr))
            {
                // Skip silent windows (saves CPU, and there is nothing to swell into).
                // Peak and a 64-sample envelope are tracked while collecting, so closing a window is cheap
                // (no full-window scans in one audio block).
                const float peak = winPeak[static_cast<size_t> (inCur)];
                const auto& envCur  = winEnv[static_cast<size_t> (inCur)];
                const auto& envPrev = winEnv[static_cast<size_t> (inCur ^ 1)];
                const int blocks = (L + kEnvBlock - 1) / kEnvBlock;
                // Phrases: a swell only leads into a phrase start: the first word of this window must follow a
                // quiet stretch (150-500 ms, looking back into the previous window). The swell then peaks on
                // that word rather than on the window edge.
                int offset = 0;
                bool wanted = peak > 1.0e-5f;
                if (wanted && params.swellOn == SwellOn::Phrases)
                {
                    const float thr = 0.1f * peak;   // -20 dB of this window's loudest moment
                    const auto& cur = inBuf[static_cast<size_t> (inCur)];
                    auto loud = [thr] (const std::array<std::vector<float>, 2>& b, int i)
                    {
                        return std::abs (b[0][static_cast<size_t> (i)]) >= thr || std::abs (b[1][static_cast<size_t> (i)]) >= thr;
                    };

                    // first loud 64-sample block, then the exact sample inside it
                    int b0 = 0;
                    while (b0 < blocks && envCur[static_cast<size_t> (b0)] < thr) ++b0;
                    int onsetIdx = std::min (b0 * kEnvBlock, L);
                    while (onsetIdx < L && ! loud (cur, onsetIdx)) ++onsetIdx;

                    // quiet before it (block resolution), looking back into the previous window if needed
                    const int quietNeeded = std::clamp (W / 4, static_cast<int> (0.15 * sr), static_cast<int> (0.5 * sr));
                    const int quietBlocks = (quietNeeded + kEnvBlock - 1) / kEnvBlock;
                    const int prevBlocks = (prevWindowLen + kEnvBlock - 1) / kEnvBlock;
                    bool quiet = true;
                    for (int k = 1; k <= quietBlocks && quiet; ++k)
                    {
                        const int bi = b0 - k;
                        if (bi >= 0)                   quiet = envCur[static_cast<size_t> (bi)] < thr;
                        else if (prevBlocks + bi >= 0) quiet = envPrev[static_cast<size_t> (prevBlocks + bi)] < thr;
                        else break;                    // before any recorded audio: counts as quiet
                    }
                    wanted = quiet;
                    offset = std::max (0, onsetIdx - static_cast<int> (0.005 * sr));
                    if (L - offset < 64) wanted = false;
                }
                prevWindowPeak = peak;
                prevWindowLen = L;

                if (wanted)
                {
                    if (job.active) renderSteps (job.total - job.done);   // never overlap two renders

                    job = Job{};
                    job.active = true;
                    job.inBuf = inCur;
                    job.zBuf = zNext;
                    zNext = (zNext + 1) % static_cast<int> (zBuf.size());
                    job.L = L;
                    job.offset = offset;
                    job.S = std::min (W, zCap - 1);
                    const int used = L - offset;                  // audio from the phrase start to the window end
                    job.xf = std::clamp (static_cast<int> (params.xfadeMs * 0.001 * sr), 1, std::min (used / 2, zCap - job.S));
                    job.total = used + job.S;
                    const int budget = std::max (1, latency - job.S - job.L + offset - 8);
                    job.rate = std::max (1, (job.total + budget - 1) / budget);
                    job.windowStart = winStart;
                    renderVerb.set (verbSettings (params, false));
                    renderVerb.reset();
                }
            }
            inCur ^= 1;
        }
        else
        {
            tailPlayBuf = tailCur;
            tailPlayLen = L;
            tailPlayPos = 0;
            tailCur ^= 1;
        }
    }

    void ReverseReverb::renderSteps (int steps) noexcept
    {
        if (! job.active) return;
        auto& src = inBuf[static_cast<size_t> (job.inBuf)];
        auto& z = zBuf[static_cast<size_t> (job.zBuf)];
        const int keep = job.S + job.xf;

        for (int k = 0; k < steps && job.done < job.total; ++k, ++job.done)
        {
            const int j = job.done;
            float inL = 0.0f, inR = 0.0f;
            if (j < job.L - job.offset)
            {
                inL = src[0][static_cast<size_t> (job.L - 1 - j)];   // reversed input (window end -> phrase start)
                inR = src[1][static_cast<size_t> (job.L - 1 - j)];
            }
            float yL, yR;
            renderVerb.process (inL, inR, yL, yR);
            const int zi = job.total - 1 - j;                         // reverse the reverb back
            if (zi < keep)
            {
                z[0][static_cast<size_t> (zi)] = yL;
                z[1][static_cast<size_t> (zi)] = yR;
            }
        }

        if (job.done >= job.total)
        {
            job.active = false;
            Player* slot = &players[0];
            for (auto& p : players)
                if (! p.active) { slot = &p; break; }
            slot->active = true;
            slot->zBuf = job.zBuf;
            slot->S = job.S;
            slot->xf = job.xf;
            slot->skip = std::clamp (static_cast<int> (params.preDelayMs * 0.001 * sr), 0, job.S / 2);
            slot->onset = job.windowStart + job.offset + latency;
        }
    }

    //==============================================================================
    void ReverseReverb::process (float* const* io, const float* const* reverbIn, int numChannels, int numSamples,
                                 const TransportInfo& t) noexcept
    {
        if (numChannels <= 0 || numSamples <= 0) return;
        transport = t;
        if (t.hasTempo && t.bpm > 0.0) lastBpm = std::clamp (t.bpm, 30.0, 300.0);
        const double bpm = lastBpm;
        const bool ppqValid = t.isPlaying && t.hasPpq && params.timeMode == TimeMode::Sync;
        const double ppqPerSample = bpm / (60.0 * sr);

        // ---- Latency policy: only changes while stopped -------------------------------------
        const int required = latencyFor (params, sr, bpm);
        // The first block after prepare/reset may set it even while playing: nothing has played through yet,
        // and the host tempo is only known now.
        const bool mayChange = ! t.isPlaying || firstBlock;
        firstBlock = false;
        if (mayChange && required != latency)
        {
            latency = required;
            job = Job{};
            for (auto& p : players) p = Player{};
            winPos = 0;
            winStart = now;
            lastWinIndex = std::numeric_limits<int64_t>::min();
        }

        const int targetW = windowSamples (params, sr, bpm);
        const int effW = params.mode == Mode::SwellIntoNote ? std::min (targetW, windowForLatency (latency)) : targetW;
        const int xfSamples = std::max (1, static_cast<int> (params.xfadeMs * 0.001 * sr));

        liveVerb.set (verbSettings (params, true));
        mixSmooth.target   = std::clamp (params.mix, 0.0f, 1.0f);
        widthSmooth.target = std::clamp (params.width, 0.0f, 1.5f);
        enableRamp.target  = params.enabled ? 1.0f : 0.0f;
        const float fb = std::clamp (params.feedback, 0.0f, 0.9f);
        const auto tremIdx = static_cast<size_t> (std::clamp (params.tremIndex, 0, static_cast<int> (kTremBeats.size()) - 1));
        const double tremBeats = kTremBeats[tremIdx];

        const bool stereo = numChannels >= 2;
        float* ioL = io[0];
        float* ioR = stereo ? io[1] : nullptr;
        const float* rvL = reverbIn != nullptr ? reverbIn[0] : nullptr;
        const float* rvR = reverbIn != nullptr ? (stereo ? reverbIn[1] : reverbIn[0]) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            const float inL = ioL[i];
            const float inR = stereo ? ioR[i] : inL;
            const float srcL = rvL != nullptr ? rvL[i] : inL;
            const float srcR = rvR != nullptr ? rvR[i] : inR;

            // ---- dry path, delayed by the reported latency ----------------------------------
            dryBuf[0][static_cast<size_t> (dryW)] = inL;
            dryBuf[1][static_cast<size_t> (dryW)] = inR;
            const int rd = (dryW - latency) & dryMask;
            const float dryL = dryBuf[0][static_cast<size_t> (rd)];
            const float dryR = dryBuf[1][static_cast<size_t> (rd)];
            dryW = (dryW + 1) & dryMask;

            // ---- window framing (grid-aligned while the host plays) -------------------------
            const double ppqNow = t.ppq + static_cast<double> (i) * ppqPerSample;
            bool boundary = false;
            if (ppqValid)
            {
                const double wb = kWindowBeats[static_cast<size_t> (std::clamp (params.windowIndex, 0, 3))];
                const auto wi = static_cast<int64_t> (std::floor (ppqNow / wb + 1.0e-9));
                if (wi != lastWinIndex)
                {
                    boundary = lastWinIndex != std::numeric_limits<int64_t>::min() || winPos > 0;
                    lastWinIndex = wi;
                }
                if (winPos >= effW) boundary = true;   // window longer than the held latency allows
            }
            else
            {
                lastWinIndex = std::numeric_limits<int64_t>::min();
                if (winPos >= winLen) boundary = true;
            }
            if (winPos >= maxWin) boundary = true;

            if (boundary)
            {
                closeWindow (now);
                winStart = now;
                winPos = 0;
                winLen = std::max (1, effW);
            }

            // ---- collect / live reverb ------------------------------------------------------
            const float fbIn = fb * lastWetMono;
            if (params.mode == Mode::SwellIntoNote)
            {
                if (winPos < maxWin)
                {
                    const float xl = srcL + fbIn, xr = srcR + fbIn;
                    inBuf[static_cast<size_t> (inCur)][0][static_cast<size_t> (winPos)] = xl;
                    inBuf[static_cast<size_t> (inCur)][1][static_cast<size_t> (winPos)] = xr;
                    const float a = std::max (std::abs (xl), std::abs (xr));
                    auto& env = winEnv[static_cast<size_t> (inCur)][static_cast<size_t> (winPos / kEnvBlock)];
                    if ((winPos % kEnvBlock) == 0) env = 0.0f;          // lazily cleared as the window fills
                    env = std::max (env, a);
                    if (winPos == 0) winPeak[static_cast<size_t> (inCur)] = 0.0f;
                    winPeak[static_cast<size_t> (inCur)] = std::max (winPeak[static_cast<size_t> (inCur)], a);
                }
            }
            else
            {
                float yL, yR;
                liveVerb.process (srcL + fbIn, srcR + fbIn, yL, yR);
                if (winPos < maxWin)
                {
                    tailBuf[static_cast<size_t> (tailCur)][0][static_cast<size_t> (winPos)] = yL;
                    tailBuf[static_cast<size_t> (tailCur)][1][static_cast<size_t> (winPos)] = yR;
                }
            }
            ++winPos;

            // ---- amortised swell rendering ---------------------------------------------------
            if (job.active) renderSteps (job.rate);

            // ---- wet signal ------------------------------------------------------------------
            float wL = 0.0f, wR = 0.0f;
            if (params.mode == Mode::SwellIntoNote)
            {
                for (auto& p : players)
                {
                    if (! p.active) continue;
                    const int64_t idx = now - p.onset + p.S + p.skip;
                    if (idx < p.skip) continue;                 // not started yet
                    if (idx >= p.S + p.xf) { p.active = false; continue; }
                    const auto zi = static_cast<size_t> (idx);
                    const int rel = static_cast<int> (idx - p.skip);
                    const int fi = std::max (1, std::min (p.xf, p.S / 4));
                    float e = rel < fi ? equalPowerIn (static_cast<float> (rel) / static_cast<float> (fi)) : 1.0f;
                    if (idx >= p.S) e *= equalPowerOut (static_cast<float> (idx - p.S) / static_cast<float> (p.xf));
                    else            e *= shapeGain (static_cast<double> (idx) / p.S);
                    wL += e * zBuf[static_cast<size_t> (p.zBuf)][0][zi];
                    wR += e * zBuf[static_cast<size_t> (p.zBuf)][1][zi];
                }
            }
            else if (tailPlayPos < tailPlayLen)
            {
                const int j = tailPlayPos++;
                const auto src = static_cast<size_t> (tailPlayLen - 1 - j);
                const int f = std::max (1, std::min (xfSamples, tailPlayLen / 4));
                float e = 1.0f;
                if (j < f)                    e *= equalPowerIn (static_cast<float> (j) / static_cast<float> (f));
                if (j >= tailPlayLen - f)     e *= equalPowerOut (static_cast<float> (j - (tailPlayLen - f)) / static_cast<float> (f));
                // Built-in rising envelope: each reversed window always swells into the next grid line
                // (the reversed reverb alone can peak mid-window when a word sits inside it).
                const double x = static_cast<double> (j) / tailPlayLen;
                e *= static_cast<float> (std::pow (x, 1.5 + 3.0 * params.shape));
                wL = e * tailBuf[static_cast<size_t> (tailPlayBuf)][0][src];
                wR = e * tailBuf[static_cast<size_t> (tailPlayBuf)][1][src];
            }

            // ---- tremolo chop (locked to the output timeline) ---------------------------------
            if (tremBeats > 0.0 && params.tremDepth > 0.0f)
            {
                double ph;
                if (ppqValid)
                {
                    const double ppqOut = ppqNow - static_cast<double> (latency) * ppqPerSample;
                    ph = ppqOut / tremBeats;
                }
                else
                {
                    tremPhase += ppqPerSample / tremBeats;
                    if (tremPhase > 1.0e6) tremPhase -= std::floor (tremPhase);
                    ph = tremPhase;
                }
                const float g = tremGain (ph - std::floor (ph), std::clamp (params.tremDepth, 0.0f, 1.0f));
                wL *= g;
                wR *= g;
            }

            // ---- width, cuts --------------------------------------------------------------------
            const float width = widthSmooth.next();
            const float mid = 0.5f * (wL + wR), side = 0.5f * (wL - wR) * width;
            wL = mid + side;
            wR = mid - side;
            if (--filterCountdown <= 0) { filterCountdown = 64; updateFilters(); }
            wL = highCut[0].process (lowCut[0].process (wL, Svf::Mode::HighPass), Svf::Mode::LowPass);
            wR = highCut[1].process (lowCut[1].process (wR, Svf::Mode::HighPass), Svf::Mode::LowPass);

            lastWetMono = std::clamp (0.5f * (wL + wR), -4.0f, 4.0f);
            status.swellLevel = wetEnv.process (std::max (std::abs (wL), std::abs (wR)));

            // ---- mix ------------------------------------------------------------------------------
            const float m = mixSmooth.next() * enableRamp.next();
            if (stereo)
            {
                ioL[i] = dryL + m * wL;
                ioR[i] = dryR + m * wR;
            }
            else
            {
                ioL[i] = dryL + m * 0.5f * (wL + wR);
            }
            ++now;
        }

        status.latency = latency;
        status.windowSamples = effW;
    }

    //==============================================================================
    ReverseReverb::OfflineSwell ReverseReverb::renderOfflineSwell (const float* left, const float* right, int64_t length,
                                                                    double sampleRate, double bpm, const Params& p,
                                                                    int64_t searchFrom)
    {
        OfflineSwell out;
        if (length <= 0 || left == nullptr) return out;
        if (right == nullptr) right = left;

        // 1) Find the first word: first sample above -20 dB of the take's peak, backed off by 5 ms.
        float peak = 0.0f;
        for (int64_t n = 0; n < length; ++n) peak = std::max ({ peak, std::abs (left[n]), std::abs (right[n]) });
        if (peak < 1.0e-5f) return out;
        const float thr = std::max (peak * 0.1f, 1.0e-4f);
        int64_t onset = std::clamp<int64_t> (searchFrom, 0, length);
        while (onset < length && std::abs (left[onset]) < thr && std::abs (right[onset]) < thr) ++onset;
        if (onset >= length) return out;   // nothing after the marker
        onset = std::max<int64_t> (std::max<int64_t> (0, searchFrom), onset - static_cast<int64_t> (0.005 * sampleRate));
        out.onsetSample = onset;

        // 2) Reverse the window that follows the onset, reverb it, reverse it back.
        const int W = windowSamples (p, sampleRate, bpm);
        const int S = W;
        const int xf = std::clamp (static_cast<int> (p.xfadeMs * 0.001 * sampleRate), 1, W / 2);
        const int gap = std::clamp (static_cast<int> (p.preDelayMs * 0.001 * sampleRate), 0, S / 2);
        const int total = W + S;

        FdnReverb verb;
        verb.set (verbSettings (p, false));
        verb.prepare (sampleRate);

        std::vector<float> zL (static_cast<size_t> (total)), zR (static_cast<size_t> (total));
        for (int j = 0; j < total; ++j)
        {
            float inL = 0.0f, inR = 0.0f;
            if (j < W)
            {
                const int64_t src = onset + (W - 1 - j);
                if (src < length) { inL = left[src]; inR = right[src]; }
            }
            float yL, yR;
            verb.process (inL, inR, yL, yR);
            zL[static_cast<size_t> (total - 1 - j)] = yL;
            zR[static_cast<size_t> (total - 1 - j)] = yR;
        }

        // 3) Keep the swell (it ends at the word, peaking `gap` before it), shape, chop, width, cuts.
        const int outLen = S + xf;
        out.left.assign (static_cast<size_t> (outLen), 0.0f);
        out.right.assign (static_cast<size_t> (outLen), 0.0f);
        out.swellSamples = S;

        ReverseReverb shaper;          // only used for its shape curve
        shaper.params = p;
        std::array<Svf, 2> lc, hc;
        for (size_t c = 0; c < 2; ++c)
        {
            lc[c].setCoefficients (sampleRate, std::clamp (p.lowCutHz, 20.0f, 2000.0f));
            hc[c].setCoefficients (sampleRate, std::clamp (p.highCutHz, 1000.0f, 20000.0f));
        }
        const double tremBeats = kTremBeats[static_cast<size_t> (std::clamp (p.tremIndex, 0, 3))];
        const double samplesPerBeat = sampleRate * 60.0 / std::clamp (bpm, 30.0, 300.0);
        const int fi = std::max (1, std::min (xf, S / 4));

        float outPeak = 0.0f;
        for (int i = 0; i < outLen; ++i)
        {
            const int zi = i + gap;
            float l = zi < total ? zL[static_cast<size_t> (zi)] : 0.0f;
            float r = zi < total ? zR[static_cast<size_t> (zi)] : 0.0f;
            float e = i < fi ? equalPowerIn (static_cast<float> (i) / static_cast<float> (fi)) : 1.0f;
            if (zi >= S) e *= equalPowerOut (static_cast<float> (zi - S) / static_cast<float> (xf));
            else         e *= shaper.shapeGain (static_cast<double> (zi) / S);
            if (tremBeats > 0.0)
            {
                const double beatsFromWord = static_cast<double> (i - S) / samplesPerBeat;   // grid locked to the word
                const double ph = beatsFromWord / tremBeats;
                e *= tremGain (ph - std::floor (ph), std::clamp (p.tremDepth, 0.0f, 1.0f));
            }
            l *= e;
            r *= e;
            const float mid = 0.5f * (l + r), side = 0.5f * (l - r) * std::clamp (p.width, 0.0f, 1.5f);
            l = hc[0].process (lc[0].process (mid + side, Svf::Mode::HighPass), Svf::Mode::LowPass);
            r = hc[1].process (lc[1].process (mid - side, Svf::Mode::HighPass), Svf::Mode::LowPass);
            out.left[static_cast<size_t> (i)] = l;
            out.right[static_cast<size_t> (i)] = r;
            outPeak = std::max ({ outPeak, std::abs (l), std::abs (r) });
        }

        // 4) Level: peak at 70% of the take's peak, so it sits under the vocal by default.
        if (outPeak > 1.0e-9f)
        {
            const float g = 0.7f * peak / outPeak;
            for (auto& v : out.left) v *= g;
            for (auto& v : out.right) v *= g;
        }
        return out;
    }
}
