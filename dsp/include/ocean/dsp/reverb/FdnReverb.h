#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace ocean::dsp::reverb
{
    /**
        8-line feedback delay network reverb, written from scratch for vocals.

        Signal path:  stereo in -> pre-delay -> 4-stage Hadamard diffuser (dense early build-up)
                      -> 8 modulated delay lines with Householder feedback, per-line damping
                      and per-line gain that sets RT60 exactly -> decorrelated stereo out.

        - prepare() allocates for the largest size/pre-delay; process() never allocates.
        - Size and decay can change continuously (size is smoothed; lines read fractionally).
    */
    class FdnReverb
    {
    public:
        static constexpr int N = 8;
        static constexpr int kStages = 4;

        struct Settings
        {
            float size       = 0.6f;     // 0..1 (room scale)
            float decaySec   = 2.5f;     // RT60, seconds
            float dampHz     = 8000.0f;  // high-frequency damping inside the tank
            float preDelayMs = 0.0f;     // 0..250
            float modDepth   = 1.0f;     // 0..1 (chorus-like line modulation, stops metallic ringing)
        };

        void prepare (double sampleRate);
        void reset() noexcept;
        void set (const Settings& s) noexcept;
        void process (float inL, float inR, float& outL, float& outR) noexcept;

        static constexpr float kMaxPreDelayMs = 250.0f;

    private:
        struct Delay
        {
            std::vector<float> buf;
            int mask = 0, w = 0;

            void prepare (int maxSamples)
            {
                int n = 1;
                while (n < maxSamples + 4) n <<= 1;
                buf.assign (static_cast<size_t> (n), 0.0f);
                mask = n - 1;
                w = 0;
            }
            void clear() noexcept { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
            void push (float x) noexcept { buf[static_cast<size_t> (w)] = x; w = (w + 1) & mask; }
            /** Read `d` samples behind the most recent write (d >= 1), linear interpolation. */
            float read (double d) const noexcept
            {
                const auto di = static_cast<int> (d);
                const auto f  = static_cast<float> (d - di);
                const float a = buf[static_cast<size_t> ((w - di) & mask)];
                const float b = buf[static_cast<size_t> ((w - di - 1) & mask)];
                return a + f * (b - a);
            }
            float readInt (int d) const noexcept { return buf[static_cast<size_t> ((w - d) & mask)]; }
        };

        void updateCoefficients() noexcept;

        double sr = 48000.0;
        Settings target, current;
        float sizeSmoothed = 0.6f, sizeCoeff = 0.0f;
        int coeffCountdown = 0;

        Delay preL, preR;
        std::array<std::array<Delay, N>, kStages> diff;
        std::array<std::array<int, N>, kStages> diffLen {}, diffCur {};
        std::array<std::array<float, N>, kStages> diffSign {};

        std::array<Delay, N> lines;
        std::array<double, N> baseLen {};        // samples at size = 1
        std::array<double, N> curLen {};
        std::array<float, N> gain {}, dampCoeff {}, dampState {};
        std::array<float, N> lfoC {}, lfoS {}, lfoRotC {}, lfoRotS {};
        float modSamples = 0.0f;
        int lfoRenorm = 0;
    };
}
