#pragma once

#include <array>
#include <limits>
#include "StutterTypes.h"
#include "../core/RingBuffer.h"
#include "../core/Svf.h"
#include "../core/Utilities.h"

namespace ocean::dsp::stutter
{
    /**
        Real-time vocal stutter.

        Incoming audio is recorded continuously into a ring buffer. A trigger (manual gate, MIDI, auto
        detection or the step pattern) starts an "event": a slice of audio is frozen and replayed as a
        sequence of repeats, each latching its own length (tempo-synced, optionally ramping 1/8 → 1/32),
        gain, pitch, direction and pan. Repeats are rendered by overlapping voices with equal-power
        crossfades so slice edges never click.

        Real-time safe: prepare() allocates; process() never allocates, locks or blocks.
        Channels: 1 or 2 (processed in place).
    */
    class StutterProcessor
    {
    public:
        static constexpr int kMaxVoices = 6;
        static constexpr int kMaxGateEvents = 64;
        static constexpr double kRingSeconds = 8.0;

        void prepare (double sampleRate);
        void reset();

        void setParams (const Params& p) noexcept { params = p; }
        const Params& getParams() const noexcept   { return params; }

        /** paramGate = manual hold/latch state for this block; gateEvents = sample-accurate MIDI gate changes. */
        void process (float* const* channels, int numChannels, int numSamples, const TransportInfo& transport,
                      bool paramGate, const GateEvent* gateEvents = nullptr, int numGateEvents = 0) noexcept;

        Status getStatus() const noexcept { return status; }
        double getSampleRate() const noexcept { return sampleRate; }

    private:
        enum class Kind { Manual, Auto, Pattern };

        struct Voice
        {
            bool   active = false;
            double sliceStart = 0.0;   // absolute index of slice content start
            double length = 0.0;       // repeat slot length (samples)
            double fadeOutStart = 0.0; // in voice time
            double fadeLen = 1.0;
            double t = 0.0;            // voice time (samples since start)
            double readOff = 0.0;      // content offset (advances by speed)
            double semis = 0.0, semisPerSample = 0.0;
            bool   reverse = false, linearFadeIn = false, live = false;
            float  gain = 1.0f, gL = 1.0f, gR = 1.0f;
        };

        struct Event
        {
            bool   pending = false, active = false, stopping = false;
            Kind   kind = Kind::Manual;
            SliceSource source = SliceSource::FromTrigger;
            int64_t startAbs = 0;
            double sliceStart = 0.0;
            double nextRepeatAt = 0.0;  // absolute (fractional) time of next repeat
            double prevLength = 0.0;
            int    repeatIndex = 0;
            int    maxRepeats = 0;
            double endAt = 0.0;
            uint64_t serial = 0;
        };

        struct Pending
        {
            bool on = false;
            Kind kind = Kind::Manual;
            SliceSource source = SliceSource::FromTrigger;
            int maxRepeats = 0;
            int64_t startAbs = 0;
            int64_t anchor = -1;        // FromTrigger: slice content starts here (-1 = at start)
            int64_t sliceEndHint = -1;  // BeforeTrigger: slice ends here (-1 = at start)
        };

        // helpers
        double currentBpm() const noexcept;
        double rateLengthSamples (int rateIdx) const noexcept;
        void   requestEvent (Kind kind, int64_t now, SliceSource src, int maxRepeats, int64_t anchor, int64_t sliceEndHint,
                             bool quantize, double ppqNow, bool ppqValid);
        void   beginEvent (int64_t now);
        void   stopEvent (int64_t now);
        void   spawnRepeat (int64_t now);
        void   releaseAllVoices (int64_t now);
        Voice* freeVoice() noexcept;
        void   updateFilters() noexcept;

        double sampleRate = 48000.0;
        Params params;
        TransportInfo transport;
        Status status;

        RingBuffer ring;
        std::array<Voice, kMaxVoices> voices {};
        Event ev;
        Pending pend;
        uint64_t eventCounter = 0;

        LinearRamp duckEnv;
        Smoother mixSmooth, hpSmooth, lpSmooth;
        std::array<Svf, 2> hpf, lpf;
        int filterCountdown = 0;

        // gates / auto / pattern state
        bool gateState = false, midiGate = false;
        EnvelopeFollower envFast, envSlow, envPhrase;
        bool  phraseAbove = false;
        int64_t phraseFallAbs = -1;
        int64_t autoCooldownUntil = 0;
        int64_t lastPatternStep = std::numeric_limits<int64_t>::min();
        bool patternWasPlaying = false;
        double lastBpm = 120.0;
        bool isStereo = true;
    };
}
