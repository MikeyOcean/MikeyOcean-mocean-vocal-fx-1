#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace ocean::dsp::capture
{
    /**
        Capture recorder: records a vocal "take", plays it back as the input of the effect chain,
        and records ("prints") the processed result so it can be exported or dragged into a DAW.

        Threading:
        - Control calls (requestRecord/Play/Stop/Clear, setLoop) may come from any thread; they are
          applied by the audio thread at the start of the next processInput().
        - processInput()/processOutput() run on the audio thread. No allocation, no locks.
        - take()/print() buffers may be read by the message thread only while state() == Idle and no
          request is pending (e.g. for export).

        Per audio chunk the host calls: processInput (record, or replace input with take audio)
        -> effects -> processOutput (print processed audio while playing).
    */
    class TakeRecorder
    {
    public:
        enum class State { Idle = 0, Recording = 1, Playing = 2 };

        static constexpr int kOverviewBins = 4096;
        static constexpr int kMaxChunk = 4096;

        void prepare (double sampleRate, double maxSeconds);

        // ---- control (any thread) ------------------------------------------------------
        void requestRecord() noexcept { pending.store (static_cast<int> (Cmd::Record)); }
        void requestPlay()   noexcept { pending.store (static_cast<int> (Cmd::Play)); }
        void requestStop()   noexcept { pending.store (static_cast<int> (Cmd::Stop)); }
        void requestClear()  noexcept { pending.store (static_cast<int> (Cmd::Clear)); }
        void setLoop (bool shouldLoop) noexcept { loop.store (shouldLoop); }

        /** Audio thread: latency of the effect chain. Playback runs this much past the end of the take
            (feeding silence) and the print is shifted back by it, so the FX print lines up with the take. */
        void setPrintLatency (int samples) noexcept { printLatency = samples > 0 ? samples : 0; }

        // ---- audio thread --------------------------------------------------------------
        /** Records input (Recording) or overwrites it with the take (Playing). numSamples <= kMaxChunk. */
        void processInput (float* const* channels, int numChannels, int numSamples) noexcept;
        /** While Playing, stores the processed output at the same take positions. */
        void processOutput (const float* const* channels, int numChannels, int numSamples) noexcept;

        // ---- status (any thread) -------------------------------------------------------
        State   state() const noexcept         { return static_cast<State> (stateAtomic.load()); }
        bool    hasPendingRequest() const noexcept { return pending.load() != static_cast<int> (Cmd::None); }
        int64_t takeLength() const noexcept    { return takeLen.load(); }
        int64_t printLength() const noexcept   { return printLen.load(); }
        int64_t playPosition() const noexcept  { return playPos.load(); }
        int64_t capacity() const noexcept      { return cap; }
        double  sampleRate() const noexcept    { return sr; }
        bool    isLooping() const noexcept     { return loop.load(); }
        float   takeOverview (int bin) const noexcept  { return overviewTake[static_cast<size_t> (bin)].load (std::memory_order_relaxed); }
        float   printOverview (int bin) const noexcept { return overviewPrint[static_cast<size_t> (bin)].load (std::memory_order_relaxed); }
        int64_t samplesPerBin() const noexcept { return binSize; }
        /** Audio thread, after processInput: print position of sample i in the current chunk (-1 = none). */
        int64_t chunkPosition (int i) const noexcept { return i < chunkCount ? chunkPositions[static_cast<size_t> (i)] : -1; }
        /** Audio thread, after processInput: playback clock of sample i (counts on through the latency tail; -1 = not playing). */
        int64_t chunkPlayIndex (int i) const noexcept { return i < chunkCount ? chunkPlay[static_cast<size_t> (i)] : -1; }

        // ---- export (message thread, only while Idle) ------------------------------------
        const std::vector<float>& take (int ch) const noexcept  { return takeBuf[static_cast<size_t> (ch & 1)]; }
        const std::vector<float>& print (int ch) const noexcept { return printBuf[static_cast<size_t> (ch & 1)]; }

    private:
        enum class Cmd { None = 0, Record, Play, Stop, Clear };
        void applyPending() noexcept;
        void setState (State s) noexcept { stateAtomic.store (static_cast<int> (s)); }
        static void updateOverview (std::array<std::atomic<float>, kOverviewBins>& ov, int64_t pos, int64_t binSize, float v) noexcept;

        double sr = 48000.0;
        int64_t cap = 0, binSize = 1;
        std::array<std::vector<float>, 2> takeBuf, printBuf;
        std::array<std::atomic<float>, kOverviewBins> overviewTake {}, overviewPrint {};
        std::array<int64_t, kMaxChunk> chunkPositions {}, chunkPlay {};
        int printLatency = 0;
        int chunkCount = 0;
        bool endAfterOutput = false;

        std::atomic<int> pending { 0 };
        std::atomic<int> stateAtomic { 0 };
        std::atomic<bool> loop { true };
        std::atomic<int64_t> takeLen { 0 }, printLen { 0 }, playPos { 0 };
    };
}
