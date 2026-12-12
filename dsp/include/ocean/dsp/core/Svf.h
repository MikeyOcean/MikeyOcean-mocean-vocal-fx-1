#pragma once

#include <cmath>
#include "Utilities.h"

namespace ocean::dsp
{
    /** Topology-preserving-transform state variable filter (Zavalishin/Simper). Stable under modulation. */
    class Svf
    {
    public:
        enum class Mode { LowPass, HighPass };

        void reset() noexcept { ic1 = ic2 = 0.0f; }

        void setCoefficients (double sampleRate, double cutoffHz, double q = 0.7071) noexcept
        {
            const double fc = std::clamp (cutoffHz, 5.0, 0.49 * sampleRate);
            const double g  = std::tan (kPi * fc / sampleRate);
            k  = static_cast<float> (1.0 / q);
            a1 = static_cast<float> (1.0 / (1.0 + g * (g + 1.0 / q)));
            a2 = static_cast<float> (g) * a1;
            a3 = static_cast<float> (g) * a2;
        }

        float process (float v0, Mode mode) noexcept
        {
            const float v3 = v0 - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            if (std::abs (ic1) < 1.0e-20f) ic1 = 0.0f;   // denormal guard
            if (std::abs (ic2) < 1.0e-20f) ic2 = 0.0f;
            return mode == Mode::LowPass ? v2 : v0 - k * v1 - v2;
        }

    private:
        float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, k = 1.414f;
        float ic1 = 0.0f, ic2 = 0.0f;
    };

    /** Peak envelope follower with separate attack/release (output is linear amplitude). */
    class EnvelopeFollower
    {
    public:
        void prepare (double sampleRate, double attackMs, double releaseMs) noexcept
        {
            att = static_cast<float> (std::exp (-1.0 / (0.001 * attackMs  * sampleRate)));
            rel = static_cast<float> (std::exp (-1.0 / (0.001 * releaseMs * sampleRate)));
        }
        void reset() noexcept { env = 0.0f; }
        float process (float x) noexcept
        {
            const float a = std::abs (x);
            const float c = a > env ? att : rel;
            env = a + c * (env - a);
            if (env < 1.0e-12f) env = 0.0f;
            return env;
        }
        float value() const noexcept { return env; }

    private:
        float att = 0.0f, rel = 0.0f, env = 0.0f;
    };
}
