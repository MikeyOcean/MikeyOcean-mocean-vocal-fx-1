#include "ocean/dsp/capture/TakeRecorder.h"

#include <algorithm>
#include <cmath>

namespace ocean::dsp::capture
{
    void TakeRecorder::prepare (double sampleRate, double maxSeconds)
    {
        // Keep an existing take across sample-rate/block-size re-prepares when the size is unchanged.
        const auto newCap = static_cast<int64_t> (maxSeconds * sampleRate);
        const bool sizeChanged = newCap != cap;
        sr = sampleRate;
        cap = newCap;
        binSize = std::max<int64_t> (1, (cap + kOverviewBins - 1) / kOverviewBins);

        if (sizeChanged)
        {
            for (auto& b : takeBuf)  b.assign (static_cast<size_t> (cap), 0.0f);
            for (auto& b : printBuf) b.assign (static_cast<size_t> (cap), 0.0f);
            for (auto& o : overviewTake)  o.store (0.0f);
            for (auto& o : overviewPrint) o.store (0.0f);
            takeLen = 0;
            printLen = 0;
        }
        playPos = 0;
        setState (State::Idle);
        pending = static_cast<int> (Cmd::None);
    }

    void TakeRecorder::updateOverview (std::array<std::atomic<float>, kOverviewBins>& ov, int64_t pos, int64_t bs, float v) noexcept
    {
        const auto bin = static_cast<size_t> (std::min<int64_t> (kOverviewBins - 1, pos / bs));
        if (v > ov[bin].load (std::memory_order_relaxed))
            ov[bin].store (v, std::memory_order_relaxed);
    }

    void TakeRecorder::applyPending() noexcept
    {
        const auto cmd = static_cast<Cmd> (pending.exchange (static_cast<int> (Cmd::None)));
        switch (cmd)
        {
            case Cmd::None: break;

            case Cmd::Record:
                takeLen = 0;
                printLen = 0;
                playPos = 0;
                for (auto& o : overviewTake)  o.store (0.0f, std::memory_order_relaxed);
                for (auto& o : overviewPrint) o.store (0.0f, std::memory_order_relaxed);
                setState (State::Recording);
                break;

            case Cmd::Play:
                if (takeLen.load() > 0)
                {
                    playPos = 0;
                    printLen = 0;
                    for (auto& o : overviewPrint) o.store (0.0f, std::memory_order_relaxed);
                    setState (State::Playing);
                }
                break;

            case Cmd::Stop:
                setState (State::Idle);
                break;

            case Cmd::Clear:
                takeLen = 0;
                printLen = 0;
                playPos = 0;
                for (auto& o : overviewTake)  o.store (0.0f, std::memory_order_relaxed);
                for (auto& o : overviewPrint) o.store (0.0f, std::memory_order_relaxed);
                setState (State::Idle);
                break;
        }
    }

    void TakeRecorder::processInput (float* const* channels, int numChannels, int numSamples) noexcept
    {
        endAfterOutput = false;
        applyPending();
        numSamples = std::min (numSamples, kMaxChunk);
        chunkCount = numSamples;

        const auto st = state();
        float* L = channels[0];
        float* R = numChannels > 1 ? channels[1] : nullptr;

        if (st == State::Recording)
        {
            int64_t len = takeLen.load();
            for (int i = 0; i < numSamples; ++i)
            {
                chunkPositions[static_cast<size_t> (i)] = -1;
                chunkPlay[static_cast<size_t> (i)] = -1;
                if (len >= cap) { setState (State::Idle); continue; }
                const float l = L[i], r = R != nullptr ? R[i] : l;
                takeBuf[0][static_cast<size_t> (len)] = l;
                takeBuf[1][static_cast<size_t> (len)] = r;
                updateOverview (overviewTake, len, binSize, std::max (std::abs (l), std::abs (r)));
                ++len;
            }
            takeLen = len;
            return;
        }

        if (st == State::Playing)
        {
            const int64_t len = takeLen.load();
            const int64_t total = len + printLatency;     // play on through the FX latency
            int64_t pos = playPos.load();
            bool playing = true;
            for (int i = 0; i < numSamples; ++i)
            {
                if (playing && pos >= total)
                {
                    if (loop.load() && len > 0) { pos = 0; printLen = 0; }
                    else playing = false;
                }

                const auto si = static_cast<size_t> (i);
                if (playing)
                {
                    const int64_t printPos = pos - printLatency;
                    chunkPositions[si] = (printPos >= 0 && printPos < len) ? printPos : -1;
                    chunkPlay[si] = pos;
                    const bool inTake = pos < len;
                    L[i] = inTake ? takeBuf[0][static_cast<size_t> (pos)] : 0.0f;
                    if (R != nullptr) R[i] = inTake ? takeBuf[1][static_cast<size_t> (pos)] : 0.0f;
                    ++pos;
                }
                else
                {
                    chunkPositions[si] = -1;
                    chunkPlay[si] = -1;
                    L[i] = 0.0f;
                    if (R != nullptr) R[i] = 0.0f;
                }
            }
            playPos = pos;
            endAfterOutput = ! playing;   // go Idle only after this chunk is printed (export safety)
            return;
        }

        for (int i = 0; i < numSamples; ++i)
        {
            chunkPositions[static_cast<size_t> (i)] = -1;
            chunkPlay[static_cast<size_t> (i)] = -1;
        }
    }

    void TakeRecorder::processOutput (const float* const* channels, int numChannels, int numSamples) noexcept
    {
        numSamples = std::min (numSamples, chunkCount);
        const float* L = channels[0];
        const float* R = numChannels > 1 ? channels[1] : nullptr;
        int64_t furthest = printLen.load();

        for (int i = 0; i < numSamples; ++i)
        {
            const int64_t pos = chunkPositions[static_cast<size_t> (i)];
            if (pos < 0) continue;
            const float l = L[i], r = R != nullptr ? R[i] : l;
            printBuf[0][static_cast<size_t> (pos)] = l;
            printBuf[1][static_cast<size_t> (pos)] = r;
            updateOverview (overviewPrint, pos, binSize, std::max (std::abs (l), std::abs (r)));
            furthest = std::max (furthest, pos + 1);
        }
        printLen = furthest;

        if (endAfterOutput)
        {
            endAfterOutput = false;
            if (state() == State::Playing) setState (State::Idle);
        }
    }
}
