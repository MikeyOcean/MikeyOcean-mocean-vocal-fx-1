#include "ocean/dsp/stutter/StutterProcessor.h"

#include <algorithm>
#include <cmath>

namespace ocean::dsp::stutter
{
    //==============================================================================
    int rampRateIndex (int startIdx, int endIdx, double elapsedBeats, double rampBeats, RampCurve curve) noexcept
    {
        startIdx = std::clamp (startIdx, 0, kNumRates - 1);
        endIdx   = std::clamp (endIdx,   0, kNumRates - 1);
        if (startIdx == endIdx || rampBeats <= 0.0)
            return endIdx;

        const double x = std::clamp (elapsedBeats / rampBeats, 0.0, 1.0);
        double y = x;
        if (curve == RampCurve::Accelerate)      y = x * x;
        else if (curve == RampCurve::Decelerate) y = 1.0 - (1.0 - x) * (1.0 - x);

        // Every rate in the ramp gets an equal share of the ramp time.
        const int levels = std::abs (endIdx - startIdx) + 1;
        const int level  = std::min (levels - 1, static_cast<int> (std::floor (y * levels)));
        return startIdx + (endIdx > startIdx ? level : -level);
    }

    //==============================================================================
    void StutterProcessor::prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        ring.prepare (2, static_cast<int> (kRingSeconds * sampleRate));

        mixSmooth.prepare (sampleRate, 20.0);
        hpSmooth.prepare (sampleRate, 30.0);
        lpSmooth.prepare (sampleRate, 30.0);

        envFast.prepare   (sampleRate, 0.5, 15.0);
        envSlow.prepare   (sampleRate, 10.0, 150.0);
        envPhrase.prepare (sampleRate, 2.0, 60.0);

        reset();
    }

    void StutterProcessor::reset()
    {
        ring.clear();
        for (auto& v : voices) v = Voice{};
        ev = Event{};
        pend = Pending{};
        duckEnv.snap (0.0f);
        mixSmooth.snap (params.mix);
        hpSmooth.snap (params.hpHz);
        lpSmooth.snap (params.lpHz);
        for (auto& f : hpf) f.reset();
        for (auto& f : lpf) f.reset();
        filterCountdown = 0;
        updateFilters();
        gateState = midiGate = false;
        envFast.reset(); envSlow.reset(); envPhrase.reset();
        phraseAbove = false;
        phraseFallAbs = -1;
        autoCooldownUntil = 0;
        lastPatternStep = std::numeric_limits<int64_t>::min();
        status = Status{};
    }

    //==============================================================================
    double StutterProcessor::currentBpm() const noexcept
    {
        return transport.hasTempo ? std::clamp (transport.bpm, 30.0, 300.0) : lastBpm;
    }

    double StutterProcessor::rateLengthSamples (int rateIdx) const noexcept
    {
        double len;
        if (params.timeMode == TimeMode::Sync)
        {
            len = divisionLengthSamples (sampleRate, currentBpm(), rateIndexToDivision (rateIdx), params.feel);
        }
        else
        {
            const int base = params.rampOn ? params.rampStart : params.rateIndex;
            len = msToSamples (params.freeMs, sampleRate) * std::pow (2.0, -(rateIdx - base));
        }
        return std::clamp (len, 16.0, 0.25 * ring.capacityFrames());
    }

    void StutterProcessor::updateFilters() noexcept
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            hpf[static_cast<size_t> (ch)].setCoefficients (sampleRate, hpSmooth.value);
            lpf[static_cast<size_t> (ch)].setCoefficients (sampleRate, lpSmooth.value);
        }
    }

    StutterProcessor::Voice* StutterProcessor::freeVoice() noexcept
    {
        for (auto& v : voices)
            if (! v.active) return &v;

        // Steal the voice furthest into its life.
        Voice* oldest = &voices[0];
        for (auto& v : voices)
            if (v.t > oldest->t) oldest = &v;
        return oldest;
    }

    void StutterProcessor::releaseAllVoices (int64_t)
    {
        for (auto& v : voices)
            if (v.active)
                v.fadeOutStart = std::min (v.fadeOutStart, v.t);
    }

    //==============================================================================
    void StutterProcessor::requestEvent (Kind kind, int64_t now, SliceSource src, int maxRepeats, int64_t anchor,
                                         int64_t sliceEndHint, bool quantize, double ppqNow, bool ppqValid)
    {
        pend.on = true;
        pend.kind = kind;
        pend.source = src;
        pend.maxRepeats = maxRepeats;
        pend.anchor = anchor;
        pend.sliceEndHint = sliceEndHint;
        pend.startAbs = now;

        const auto qIdx = static_cast<size_t> (std::clamp (params.quantizeIndex, 0, static_cast<int> (kQuantizePpq.size()) - 1));
        const double q = kQuantizePpq[qIdx];
        if (quantize && ppqValid && q > 0.0 && params.timeMode == TimeMode::Sync)
        {
            const double target = std::ceil (ppqNow / q - 1.0e-6) * q;
            const double samplesPerPpq = samplesPerBeat (sampleRate, currentBpm());
            pend.startAbs = now + static_cast<int64_t> (std::llround ((target - ppqNow) * samplesPerPpq));
        }
    }

    void StutterProcessor::beginEvent (int64_t now)
    {
        releaseAllVoices (now);

        ev = Event{};
        ev.active = true;
        ev.kind = pend.kind;
        ev.source = pend.source;
        ev.maxRepeats = pend.maxRepeats;
        ev.startAbs = pend.startAbs;
        ev.serial = ++eventCounter;

        const int firstRate = params.rampOn ? params.rampStart : params.rateIndex;
        const double firstLen = rateLengthSamples (firstRate);

        if (ev.source == SliceSource::BeforeTrigger)
        {
            const int64_t end = pend.sliceEndHint >= 0 ? pend.sliceEndHint : ev.startAbs;
            ev.sliceStart = static_cast<double> (end) - std::round (firstLen);
        }
        else
        {
            ev.sliceStart = static_cast<double> (pend.anchor >= 0 ? pend.anchor : ev.startAbs);
        }

        ev.nextRepeatAt = static_cast<double> (ev.startAbs);
        pend = Pending{};
        duckEnv.target = 1.0f;
    }

    void StutterProcessor::stopEvent (int64_t now)
    {
        releaseAllVoices (now);
        ev.active = false;
        ev.stopping = false;
        duckEnv.target = 0.0f;
    }

    void StutterProcessor::spawnRepeat (int64_t now)
    {
        const int k = ev.repeatIndex;
        const double bpm = currentBpm();

        int rateIdx = params.rateIndex;
        if (params.rampOn)
        {
            const double elapsedBeats = (ev.nextRepeatAt - static_cast<double> (ev.startAbs)) / samplesPerBeat (sampleRate, bpm);
            const auto lenIdx = static_cast<size_t> (std::clamp (params.rampLenIndex, 0, static_cast<int> (kRampBeats.size()) - 1));
            rateIdx = rampRateIndex (params.rampStart, params.rampEnd, elapsedBeats, kRampBeats[lenIdx], params.rampCurve);
        }

        double len = rateLengthSamples (rateIdx);

        // Moving to a *longer* slice is only allowed when it lands back on that slice's grid.
        if (ev.prevLength > 0.0 && len > ev.prevLength + 0.5)
        {
            const double elapsed = ev.nextRepeatAt - static_cast<double> (ev.startAbs);
            if (std::fmod (elapsed, len) > 1.0)
            {
                len = ev.prevLength;
                rateIdx = status.rateIndex;
            }
        }
        ev.prevLength = len;

        double slot = len;
        if (params.swing > 0.0f)
            slot *= (k % 2 == 0) ? (1.0 + params.swing) : (1.0 - params.swing);

        Voice* v = freeVoice();
        *v = Voice{};
        v->active = true;
        v->sliceStart = ev.sliceStart;
        v->length = slot;
        v->t = static_cast<double> (now) - ev.nextRepeatAt;     // sub-sample start offset, keeps the grid drift-free
        v->live = (k == 0 && ev.source == SliceSource::FromTrigger
                   && std::abs (ev.sliceStart - static_cast<double> (ev.startAbs)) < 0.5);

        // Pitch
        if (! v->live)
        {
            v->semis = std::clamp (static_cast<double> (k) * params.pitchStep, -24.0, 24.0);
            if (params.pitchGlide)
                v->semisPerSample = static_cast<double> (params.pitchStep) / slot;
        }

        // Direction
        v->reverse = ! v->live && (params.reverse == ReverseMode::All
                                   || (params.reverse == ReverseMode::Alternate && (k % 2) == 1));

        // Gain: decay per repeat, plus optional fade-in (build) across the repeats
        const int nRef = ev.maxRepeats > 0 ? ev.maxRepeats : 8;
        const float build = (1.0f - params.fadeIn)
                          + params.fadeIn * std::min (1.0f, static_cast<float> (k) / static_cast<float> (std::max (1, nRef - 1)));
        v->gain = dbToGain (params.decayDb * static_cast<float> (k)) * build;

        // Pan (balance law: centre = unity on both sides)
        float pan = 0.0f;
        if (! v->live && isStereo)
        {
            switch (params.panMode)
            {
                case PanMode::Off:      break;
                case PanMode::PingPong: pan = (k % 2 == 1) ? params.panAmount : -params.panAmount; break;
                case PanMode::Spread:   pan = params.panAmount * static_cast<float> (2.0 * hashToUnit (ev.serial, static_cast<uint64_t> (k)) - 1.0); break;
                case PanMode::Sweep:    pan = params.panAmount * (-1.0f + 2.0f * std::min (1.0f, static_cast<float> (k) / static_cast<float> (std::max (1, nRef - 1)))); break;
            }
        }
        v->gL = std::min (1.0f, 1.0f - pan);
        v->gR = std::min (1.0f, 1.0f + pan);

        // Crossfades
        v->fadeLen = std::max (1.0, std::min (msToSamples (params.xfadeMs, sampleRate), slot * 0.25));
        v->fadeOutStart = params.gate >= 0.999f ? slot
                                                : std::max (v->fadeLen, static_cast<double> (params.gate) * slot - v->fadeLen);
        v->linearFadeIn = (k == 0);
        v->readOff = v->t * std::pow (2.0, v->semis / 12.0);

        ev.nextRepeatAt += slot;
        ++ev.repeatIndex;
        status.rateIndex = rateIdx;
        status.repeatIndex = k;

        if (ev.maxRepeats > 0 && ev.repeatIndex >= ev.maxRepeats)
        {
            ev.stopping = true;
            ev.endAt = ev.nextRepeatAt;
        }
    }

    //==============================================================================
    void StutterProcessor::process (float* const* channels, int numChannels, int numSamples, const TransportInfo& t,
                                    bool paramGate, const GateEvent* gateEvents, int numGateEvents) noexcept
    {
        if (numChannels <= 0 || numSamples <= 0)
            return;

        transport = t;
        if (transport.hasTempo && transport.bpm > 0.0)
            lastBpm = std::clamp (transport.bpm, 30.0, 300.0);

        const bool stereo   = numChannels >= 2;
        isStereo = stereo;
        const bool ppqValid = transport.hasPpq && transport.isPlaying;
        const double ppqPerSample = currentBpm() / (60.0 * sampleRate);

        mixSmooth.target = std::clamp (params.mix, 0.0f, 1.0f);
        hpSmooth.target  = std::clamp (params.hpHz, 20.0f, 20000.0f);
        lpSmooth.target  = std::clamp (params.lpHz, 20.0f, 20000.0f);
        duckEnv.setTimeSamples (std::max (1.0, msToSamples (params.xfadeMs, sampleRate)));

        const float thrGain = dbToGain (params.thresholdDb);
        const auto holdSamples    = static_cast<int64_t> (msToSamples (params.autoHoldMs, sampleRate));
        const auto releaseSamples = static_cast<int64_t> (msToSamples (params.autoReleaseMs, sampleRate));
        const int  autoRepeats    = params.repeats > 0 ? params.repeats : 4;
        const int  numSteps       = std::clamp (params.numSteps, 1, kMaxSteps);

        if (! ppqValid && ev.active && ev.kind == Kind::Pattern)
            stopEvent (ring.writeCount());
        if (! ppqValid)
            lastPatternStep = std::numeric_limits<int64_t>::min();

        float* L = channels[0];
        float* R = stereo ? channels[1] : nullptr;
        int gi = 0;

        for (int i = 0; i < numSamples; ++i)
        {
            const float inL = L[i];
            const float inR = stereo ? R[i] : inL;

            const int64_t now = ring.writeCount();
            const float frame[2] { inL, inR };
            ring.push (frame);

            const double ppqNow = transport.ppq + static_cast<double> (i) * ppqPerSample;
            const float level = std::max (std::abs (inL), std::abs (inR));
            status.inputLevel = envPhrase.process (level);
            const float fast = envFast.process (level);
            const float slow = envSlow.process (level);

            // ---- Manual / MIDI gate ---------------------------------------------------
            while (gi < numGateEvents && gateEvents[gi].offset <= i)
                midiGate = gateEvents[gi++].on;

            const bool g = paramGate || midiGate;
            if (g && ! gateState)
            {
                requestEvent (Kind::Manual, now, params.source, params.repeats, -1, -1, true, ppqNow, ppqValid);
            }
            else if (! g && gateState && params.repeats == 0)
            {
                if (pend.on && pend.kind == Kind::Manual) pend = Pending{};
                if (ev.active && ev.kind == Kind::Manual) stopEvent (now);
            }
            gateState = g;

            // ---- Auto triggers (manual always wins) ------------------------------------
            if (! gateState)
            {
                if (params.trigger == TriggerMode::AutoPhraseEnd)
                {
                    if (status.inputLevel > thrGain)
                    {
                        phraseAbove = true;
                        phraseFallAbs = -1;

                        // The next line has started: an auto stutter hands straight back to the live vocal.
                        if (ev.active && ev.kind == Kind::Auto && now > ev.startAbs + holdSamples / 2)
                            stopEvent (now);
                        if (pend.on && pend.kind == Kind::Auto)
                            pend = Pending{};
                    }
                    else if (phraseAbove)
                    {
                        if (phraseFallAbs < 0) phraseFallAbs = now;
                        if (now - phraseFallAbs >= holdSamples && now >= autoCooldownUntil)
                        {
                            requestEvent (Kind::Auto, now, SliceSource::BeforeTrigger, autoRepeats, -1, phraseFallAbs, true, ppqNow, ppqValid);
                            phraseAbove = false;
                            autoCooldownUntil = now + releaseSamples;
                        }
                    }
                }
                else if (params.trigger == TriggerMode::AutoTransient)
                {
                    if (fast > thrGain && gainToDb (fast) - gainToDb (slow) > 8.0f && now >= autoCooldownUntil)
                    {
                        requestEvent (Kind::Auto, now, params.source, autoRepeats,
                                      params.source == SliceSource::FromTrigger ? now : -1, -1, true, ppqNow, ppqValid);
                        autoCooldownUntil = now + releaseSamples;
                    }
                }
                else if (params.trigger == TriggerMode::Pattern && ppqValid && params.timeMode == TimeMode::Sync)
                {
                    const double stepPpq = divisionLengthPpq (rateIndexToDivision (params.rateIndex), params.feel);
                    const auto step = static_cast<int64_t> (std::floor (ppqNow / stepPpq + 1.0e-7));
                    if (step != lastPatternStep)
                    {
                        lastPatternStep = step;
                        const auto idx = static_cast<size_t> (((step % numSteps) + numSteps) % numSteps);
                        status.patternStep = static_cast<int> (idx);
                        const bool on = params.stepOn[idx]
                                     && hashToUnit (params.seed, static_cast<uint64_t> (step)) < static_cast<double> (params.stepProb[idx]);
                        const bool patternRunning = (ev.active && ev.kind == Kind::Pattern) || (pend.on && pend.kind == Kind::Pattern);
                        if (on && ! patternRunning)
                            requestEvent (Kind::Pattern, now, params.source, 0, -1, -1, false, ppqNow, ppqValid);
                        else if (! on && ev.active && ev.kind == Kind::Pattern)
                            stopEvent (now);
                    }
                }
            }

            // ---- Event scheduling --------------------------------------------------------
            if (pend.on && now >= pend.startAbs)
                beginEvent (now);

            if (ev.active)
            {
                if (ev.stopping)
                {
                    if (static_cast<double> (now) >= ev.endAt)
                    {
                        ev.active = false;
                        ev.stopping = false;
                        duckEnv.target = 0.0f;
                    }
                }
                else if (static_cast<double> (now) >= ev.nextRepeatAt - 1.0e-9)
                {
                    spawnRepeat (now);
                }
            }

            // ---- Render voices -----------------------------------------------------------
            float wetL = 0.0f, wetR = 0.0f;
            bool anyVoice = false;
            for (auto& v : voices)
            {
                if (! v.active) continue;

                float e = 1.0f;
                if (v.t < v.fadeLen)
                {
                    const auto x = static_cast<float> (v.t / v.fadeLen);
                    e = v.linearFadeIn ? x : equalPowerIn (x);
                }
                if (v.t >= v.fadeOutStart)
                {
                    const double x = (v.t - v.fadeOutStart) / v.fadeLen;
                    if (x >= 1.0) { v.active = false; continue; }
                    e *= equalPowerOut (static_cast<float> (x));
                }

                const double pos = v.reverse ? v.sliceStart + (v.length - 1.0) - v.readOff
                                             : v.sliceStart + v.readOff;
                const float vg = e * v.gain;
                wetL += ring.read (0, pos) * vg * v.gL;
                wetR += ring.read (1, pos) * vg * v.gR;

                const double speed = (v.semis == 0.0 && v.semisPerSample == 0.0) ? 1.0 : std::pow (2.0, v.semis / 12.0);
                v.readOff += speed;
                v.t += 1.0;
                if (v.semisPerSample != 0.0)
                    v.semis = std::clamp (v.semis + v.semisPerSample, -24.0, 24.0);
                anyVoice = true;
            }

            // ---- Wet filter --------------------------------------------------------------
            hpSmooth.next();
            lpSmooth.next();
            if (--filterCountdown <= 0)
            {
                filterCountdown = 32;
                updateFilters();
            }
            if (hpSmooth.value > 20.5f)
            {
                wetL = hpf[0].process (wetL, Svf::Mode::HighPass);
                wetR = hpf[1].process (wetR, Svf::Mode::HighPass);
            }
            if (lpSmooth.value < 19900.0f)
            {
                wetL = lpf[0].process (wetL, Svf::Mode::LowPass);
                wetR = lpf[1].process (wetR, Svf::Mode::LowPass);
            }

            // ---- Mix ---------------------------------------------------------------------
            const float m = mixSmooth.next();
            const float d = duckEnv.next();
            const float dryGain = params.duckDry ? 1.0f - m * d : 1.0f;

            if (stereo)
            {
                L[i] = inL * dryGain + m * wetL;
                R[i] = inR * dryGain + m * wetR;
            }
            else
            {
                L[i] = inL * dryGain + m * 0.5f * (wetL + wetR);
            }

            status.active = ev.active || anyVoice;
        }

        if (! status.active) status.repeatIndex = -1;
        if (params.trigger != TriggerMode::Pattern || ! ppqValid) status.patternStep = -1;
    }
}
