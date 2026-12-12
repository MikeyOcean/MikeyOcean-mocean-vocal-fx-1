#pragma once

#include <cstdint>
#include <vector>
#include <algorithm>

namespace ocean::dsp
{
    /**
        Multichannel circular buffer addressed by absolute sample index.

        - Allocates only in prepare().
        - push() appends one frame; writeCount() is the absolute index of the next frame.
        - Reads outside the stored window return 0; reads past the newest frame return the newest frame,
          so "live" reads can never touch unwritten memory.
    */
    class RingBuffer
    {
    public:
        void prepare (int numChannels, int minCapacity)
        {
            int cap = 1;
            while (cap < minCapacity) cap <<= 1;
            capacity = cap;
            mask = cap - 1;
            channels = std::max (1, numChannels);
            data.assign (static_cast<size_t> (channels * capacity), 0.0f);
            written = 0;
        }

        void clear() noexcept
        {
            std::fill (data.begin(), data.end(), 0.0f);
            written = 0;
        }

        /** Append one frame. `frame` must have numChannels() values. */
        void push (const float* frame) noexcept
        {
            const auto idx = static_cast<size_t> (written & mask);
            for (int ch = 0; ch < channels; ++ch)
                data[static_cast<size_t> (ch * capacity) + idx] = frame[ch];
            ++written;
        }

        int64_t writeCount() const noexcept { return written; }
        int capacityFrames() const noexcept  { return capacity; }
        int numChannels() const noexcept     { return channels; }

        /** Sample at absolute index (clamped to the newest frame; 0 if older than the window). */
        float sample (int ch, int64_t absIndex) const noexcept
        {
            if (written == 0) return 0.0f;
            if (absIndex >= written) absIndex = written - 1;
            if (absIndex < written - capacity || absIndex < 0) return 0.0f;
            return data[static_cast<size_t> (ch * capacity) + static_cast<size_t> (absIndex & mask)];
        }

        /** 4-point, 3rd-order Hermite read at a fractional absolute position. Exact at integer positions. */
        float read (int ch, double absPos) const noexcept
        {
            const double fl = absPos < 0.0 ? static_cast<double> (static_cast<int64_t> (absPos) - 1)
                                           : static_cast<double> (static_cast<int64_t> (absPos));
            const auto i = static_cast<int64_t> (fl);
            const auto f = static_cast<float> (absPos - fl);
            const float x0 = sample (ch, i);
            if (f <= 0.0f) return x0;
            const float xm1 = sample (ch, i - 1), x1 = sample (ch, i + 1), x2 = sample (ch, i + 2);
            const float c1 = 0.5f * (x1 - xm1);
            const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
            const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            return ((c3 * f + c2) * f + c1) * f + x0;
        }

    private:
        std::vector<float> data;
        int capacity = 0, mask = 0, channels = 1;
        int64_t written = 0;
    };
}
