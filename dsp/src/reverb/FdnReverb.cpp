#include "ocean/dsp/reverb/FdnReverb.h"
#include "ocean/dsp/core/Utilities.h"

#include <algorithm>
#include <cmath>

namespace ocean::dsp::reverb
{
    namespace
    {
        // Main tank delay times at size = 1 (ms). Spread and mutually non-harmonic.
        constexpr std::array<double, FdnReverb::N> kLineMs { 43.1, 51.7, 59.3, 67.9, 77.3, 86.9, 97.1, 108.7 };
        // Diffuser stage spans (ms) at size = 1.
        constexpr std::array<double, FdnReverb::kStages> kStageMs { 4.0, 7.0, 12.0, 19.0 };
        constexpr std::array<double, FdnReverb::N> kLfoHz { 0.11, 0.17, 0.23, 0.29, 0.13, 0.19, 0.31, 0.37 };
        constexpr std::array<float, FdnReverb::N> kOutSignL { 1, -1, 1, -1, 1, -1, 1, -1 };
        constexpr std::array<float, FdnReverb::N> kOutSignR { 1, 1, -1, -1, 1, 1, -1, -1 };

        constexpr double kMaxScale = 1.4, kMinScale = 0.35;
        constexpr double kMaxModMs = 0.6;

        double sizeToScale (double size) { return kMinScale + (kMaxScale - kMinScale) * std::clamp (size, 0.0, 1.0); }

        /** In-place fast Walsh-Hadamard transform for N = 8, orthonormal. */
        inline void hadamard8 (std::array<float, FdnReverb::N>& x) noexcept
        {
            for (int h = 1; h < FdnReverb::N; h <<= 1)
                for (int i = 0; i < FdnReverb::N; i += h << 1)
                    for (int j = i; j < i + h; ++j)
                    {
                        const float a = x[static_cast<size_t> (j)], b = x[static_cast<size_t> (j + h)];
                        x[static_cast<size_t> (j)] = a + b;
                        x[static_cast<size_t> (j + h)] = a - b;
                    }
            const float s = 0.35355339f;   // 1/sqrt(8)
            for (auto& v : x) v *= s;
        }
    }

    void FdnReverb::prepare (double sampleRate)
    {
        sr = sampleRate;
        const auto ms = [this] (double m) { return static_cast<int> (std::ceil (m * 0.001 * sr)); };

        preL.prepare (ms (kMaxPreDelayMs) + 2);
        preR.prepare (ms (kMaxPreDelayMs) + 2);

        // Diffuser: each channel gets a delay inside its own slice of the stage span (fixed "random" spread).
        for (size_t s = 0; s < kStages; ++s)
            for (size_t c = 0; c < N; ++c)
            {
                const double frac = (static_cast<double> (c) + 0.25 + 0.5 * hashToUnit (s * 31 + 7, c)) / N;
                diffLen[s][c] = std::max (1, static_cast<int> (frac * kStageMs[s] * 0.001 * sr));
                diffSign[s][c] = hashToUnit (s * 17 + 3, c + 100) < 0.5 ? -1.0f : 1.0f;
                diff[s][c].prepare (static_cast<int> (diffLen[s][c] * kMaxScale) + 4);
            }

        for (size_t i = 0; i < N; ++i)
        {
            baseLen[i] = kLineMs[i] * 0.001 * sr;
            lines[i].prepare (static_cast<int> (baseLen[i] * kMaxScale + kMaxModMs * 0.001 * sr) + 8);
            const double w = 2.0 * kPi * kLfoHz[i] / sr;
            lfoRotC[i] = static_cast<float> (std::cos (w));
            lfoRotS[i] = static_cast<float> (std::sin (w));
        }

        sizeCoeff = static_cast<float> (std::exp (-1.0 / (0.3 * sr)));   // ~300 ms size glide
        current = target;
        sizeSmoothed = target.size;
        reset();
    }

    void FdnReverb::reset() noexcept
    {
        preL.clear();
        preR.clear();
        for (auto& st : diff) for (auto& d : st) d.clear();
        for (auto& l : lines) l.clear();
        for (size_t i = 0; i < N; ++i)
        {
            dampState[i] = 0.0f;
            const double ph = 2.0 * kPi * static_cast<double> (i) / N;
            lfoC[i] = static_cast<float> (std::cos (ph));
            lfoS[i] = static_cast<float> (std::sin (ph));
        }
        sizeSmoothed = target.size;
        coeffCountdown = 0;
        updateCoefficients();
    }

    void FdnReverb::set (const Settings& s) noexcept
    {
        target = s;
        target.size = std::clamp (s.size, 0.0f, 1.0f);
        target.decaySec = std::clamp (s.decaySec, 0.1f, 30.0f);
        target.dampHz = std::clamp (s.dampHz, 500.0f, 20000.0f);
        target.preDelayMs = std::clamp (s.preDelayMs, 0.0f, kMaxPreDelayMs);
        target.modDepth = std::clamp (s.modDepth, 0.0f, 1.0f);
    }

    void FdnReverb::updateCoefficients() noexcept
    {
        current = target;
        const double scale = sizeToScale (sizeSmoothed);
        const double damp = std::min (static_cast<double> (current.dampHz), 0.45 * sr);
        const auto a = static_cast<float> (1.0 - std::exp (-2.0 * kPi * damp / sr));
        for (size_t st = 0; st < kStages; ++st)
            for (size_t c = 0; c < N; ++c)
                diffCur[st][c] = std::max (1, static_cast<int> (diffLen[st][c] * scale + 0.5));
        for (size_t i = 0; i < N; ++i)
        {
            curLen[i] = baseLen[i] * scale;
            // Per-line gain so every loop decays 60 dB in decaySec.
            gain[i] = static_cast<float> (std::pow (10.0, -3.0 * curLen[i] / (static_cast<double> (current.decaySec) * sr)));
            dampCoeff[i] = a;
        }
        modSamples = static_cast<float> (current.modDepth * kMaxModMs * 0.001 * sr);
    }

    void FdnReverb::process (float inL, float inR, float& outL, float& outR) noexcept
    {
        sizeSmoothed = target.size + sizeCoeff * (sizeSmoothed - target.size);
        if (--coeffCountdown <= 0)
        {
            coeffCountdown = 32;
            updateCoefficients();
        }

        // Pre-delay
        preL.push (inL);
        preR.push (inR);
        const double pd = std::max (1.0, static_cast<double> (current.preDelayMs) * 0.001 * sr);
        const float pl = current.preDelayMs > 0.0f ? preL.read (pd) : inL;
        const float pr = current.preDelayMs > 0.0f ? preR.read (pd) : inR;

        // Spread into 8 channels and diffuse
        std::array<float, N> x;
        for (size_t c = 0; c < N; ++c) x[c] = (c % 2 == 0) ? pl : pr;

        for (size_t s = 0; s < kStages; ++s)
        {
            for (size_t c = 0; c < N; ++c)
            {
                auto& d = diff[s][c];
                d.push (x[c]);
                x[c] = d.readInt (diffCur[s][c]) * diffSign[s][c];   // whole-sample taps, updated every 32 samples
            }
            hadamard8 (x);
        }

        // Tank: read modulated lines, damp, Householder mix, feed back with input
        std::array<float, N> y;
        float sum = 0.0f;
        for (size_t i = 0; i < N; ++i)
        {
            const double d = curLen[i] + static_cast<double> (modSamples * (1.0f + lfoS[i]));
            float v = lines[i].read (std::max (2.0, d));
            dampState[i] += dampCoeff[i] * (v - dampState[i]);
            if (std::abs (dampState[i]) < 1.0e-20f) dampState[i] = 0.0f;
            v = dampState[i] * gain[i];
            y[i] = v;
            sum += v;
        }

        const float hh = sum * (2.0f / N);
        float oL = 0.0f, oR = 0.0f;
        for (size_t i = 0; i < N; ++i)
        {
            lines[i].push (y[i] - hh + x[i]);
            oL += kOutSignL[i] * y[i];
            oR += kOutSignR[i] * y[i];
        }

        // LFO phasors
        for (size_t i = 0; i < N; ++i)
        {
            const float c = lfoC[i] * lfoRotC[i] - lfoS[i] * lfoRotS[i];
            const float s = lfoS[i] * lfoRotC[i] + lfoC[i] * lfoRotS[i];
            lfoC[i] = c;
            lfoS[i] = s;
        }
        if (++lfoRenorm >= 4096)
        {
            lfoRenorm = 0;
            for (size_t i = 0; i < N; ++i)
            {
                const float m = 1.0f / std::sqrt (lfoC[i] * lfoC[i] + lfoS[i] * lfoS[i]);
                lfoC[i] *= m;
                lfoS[i] *= m;
            }
        }

        outL = oL * 0.35f;
        outR = oR * 0.35f;
    }
}
