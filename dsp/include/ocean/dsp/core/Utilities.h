#pragma once

#include <cmath>
#include <cstdint>
#include <algorithm>

namespace ocean::dsp
{
    inline constexpr double kPi = 3.14159265358979323846;

    inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
    inline float gainToDb (float g) noexcept  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

    /** Equal-power fade curves, x in [0,1]. */
    inline float equalPowerIn  (float x) noexcept { return std::sin (static_cast<float> (kPi * 0.5) * std::clamp (x, 0.0f, 1.0f)); }
    inline float equalPowerOut (float x) noexcept { return std::cos (static_cast<float> (kPi * 0.5) * std::clamp (x, 0.0f, 1.0f)); }

    /** Linear ramp toward a target at a fixed rate per sample (used for crossfade envelopes). */
    struct LinearRamp
    {
        float value = 0.0f, target = 0.0f, step = 0.001f;

        void setTimeSamples (double samples) noexcept { step = static_cast<float> (1.0 / std::max (1.0, samples)); }
        void snap (float v) noexcept { value = target = v; }
        float next() noexcept
        {
            if (value < target)      value = std::min (target, value + step);
            else if (value > target) value = std::max (target, value - step);
            return value;
        }
    };

    /** One-pole exponential smoother for continuous parameters (mix, cutoff...). */
    struct Smoother
    {
        float value = 0.0f, target = 0.0f, coeff = 0.0f;

        void prepare (double sampleRate, double timeMs) noexcept
        {
            coeff = static_cast<float> (std::exp (-1.0 / (0.001 * timeMs * sampleRate)));
        }
        void snap (float v) noexcept { value = target = v; }
        float next() noexcept
        {
            value = target + coeff * (value - target);
            return value;
        }
    };

    /** SplitMix64: deterministic hash → uniform [0,1). Used for repeatable "random" decisions. */
    inline uint64_t splitmix64 (uint64_t x) noexcept
    {
        x += 0x9E3779B97F4A7C15ull;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
        return x ^ (x >> 31);
    }

    inline double hashToUnit (uint64_t a, uint64_t b) noexcept
    {
        const auto h = splitmix64 (a * 0x100000001B3ull ^ splitmix64 (b));
        return static_cast<double> (h >> 11) * (1.0 / 9007199254740992.0);
    }
}
