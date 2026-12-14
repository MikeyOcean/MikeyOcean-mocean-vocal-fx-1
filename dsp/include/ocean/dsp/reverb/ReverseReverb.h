#pragma once

#include <array>
#include <cstdint>
#include <limits>
#include <vector>

#include "FdnReverb.h"
#include "../core/Svf.h"
#include "../core/Transport.h"
#include "../core/Utilities.h"

namespace ocean::dsp::reverb
{
    enum class Mode     { SwellIntoNote, ReversedTail };
    enum class TimeMode { Sync, Free };
    /** Swell Into Note: swell only into phrase starts (after a quieter stretch), or before every window. */
    enum class SwellOn  { Phrases, Always };

    /** Window (= swell length) choices in quarter-note beats: 1/8, 1/4, 1/2 bar... shown as note values. */
    inline constexpr std::array<double, 4> kWindowBeats { 0.5, 1.0, 2.0, 4.0 };   // 1/8, 1/4, 1/2, 1 bar
    /** Tremolo (chop) rates in beats. 0 = off. */
    inline constexpr std::array<double, 4> kTremBeats { 0.0, 0.5, 0.25, 0.125 };  // off, 1/8, 1/16, 1/32

    struct Params
    {
        bool     enabled     = true;
        Mode     mode        = Mode::SwellIntoNote;
        SwellOn  swellOn     = SwellOn::Phrases;
        TimeMode timeMode    = TimeMode::Sync;
        int      windowIndex = 2;          // 1/2 bar
        float    windowMs    = 1000.0f;    // Free mode
        float    size        = 0.65f;      // 0..1
        float    decaySec    = 3.0f;
        float    preDelayMs  = 0.0f;       // Swell: gap between the swell's peak and the word
        float    dampHz      = 7000.0f;
        float    lowCutHz    = 150.0f;
        float    highCutHz   = 12000.0f;
        float    mix         = 0.6f;
        float    feedback    = 0.0f;       // 0..0.9
        float    width       = 1.0f;       // 0..1.5
        float    xfadeMs     = 25.0f;      // window-edge crossfade
        float    shape       = 0.0f;       // 0 = natural swell, 1 = steeper rise
        int      tremIndex   = 0;
        float    tremDepth   = 1.0f;
    };

    struct Status
    {
        float swellLevel = 0.0f;   // envelope of the wet signal (UI meter)
        int   latency = 0;
        int   windowSamples = 0;
    };

    /**
        Reverse reverb.

        Swell Into Note (lookahead): input is cut into windows of length W (grid-aligned when the host
        is playing). Each finished window is reversed, run through a dedicated reverb, and the result is
        reversed again - the reverb tail now *precedes* the audio, rising into it. The dry path is
        delayed by latency D = W (collect) + W/4 (render, spread over time) + W (swell) so the swell
        peaks exactly as each window's audio starts. D is reported to the host (PDC).

        Reversed Tail (zero latency): a live reverb runs on the input; each window's reverb output is
        played backwards during the next window - a backwards swell built from what was just sung.

        Latency policy: the latency only changes while the transport is stopped. While playing, it is
        held, and a larger window than the held latency allows is shortened to fit.

        Real-time safe: prepare() allocates; process() never allocates or locks.
    */
    class ReverseReverb
    {
    public:
        static constexpr double kMaxWindowSeconds = 4.0;
        static constexpr double kMinWindowSeconds = 0.05;
        static constexpr float  kMaxXfadeMs = 200.0f;

        void prepare (double sampleRate);
        void reset();
        void setParams (const Params& p) noexcept { params = p; }

        /** io: processed in place (dry delayed by the latency + wet). reverbIn: what feeds the reverb
            (nullptr = io itself, i.e. serial). 1 or 2 channels. */
        void process (float* const* io, const float* const* reverbIn, int numChannels, int numSamples,
                      const TransportInfo& transport) noexcept;

        int    getLatencySamples() const noexcept { return latency; }
        Status getStatus() const noexcept { return status; }

        /** Window length in samples for the given settings (clamped to 50 ms .. 4 s). */
        static int windowSamples (const Params& p, double sampleRate, double bpm) noexcept;
        /** Latency the Swell mode needs for a window: W + ceil(W/4) + W. Reversed Tail needs 0. */
        static int latencyFor (const Params& p, double sampleRate, double bpm) noexcept;

        /** Offline (message thread; allocates): a swell for the first word of a recorded take at or after
            `searchFrom` (lets the user pick which word).
            The result ends where the word starts and is exactly one window long (+ crossfade),
            so dropped one window before the word it lands on the grid. */
        struct OfflineSwell
        {
            std::vector<float> left, right;
            int64_t onsetSample = -1;   // where the word starts in the take
            int swellSamples = 0;       // length of the rising part (file length minus the short fade after the peak)
        };
        static OfflineSwell renderOfflineSwell (const float* left, const float* right, int64_t length,
                                                double sampleRate, double bpm, const Params& p, int64_t searchFrom = 0);

    private:
        struct Job
        {
            bool active = false;
            int inBuf = 0, zBuf = 0;
            int L = 0, S = 0, xf = 0, offset = 0;   // offset: where the phrase starts inside the window
            int done = 0, total = 0, rate = 1;
            int64_t windowStart = 0;
        };
        struct Player
        {
            bool active = false;
            int zBuf = 0, S = 0, xf = 0, skip = 0;
            int64_t onset = 0;       // output-time index where the word starts
        };

        void closeWindow (int64_t now) noexcept;
        void renderSteps (int steps) noexcept;
        void updateFilters() noexcept;
        float shapeGain (double x) const noexcept;

        double sr = 48000.0;
        Params params;
        TransportInfo transport;
        Status status;
        int latency = 0;
        bool firstBlock = true;
        double lastBpm = 120.0;

        // dry delay (latency compensation)
        std::array<std::vector<float>, 2> dryBuf;
        int dryMask = 0, dryW = 0;

        // windowing
        int64_t now = 0;           // absolute sample counter
        int64_t winStart = 0;
        int winPos = 0, winLen = 0;
        int64_t lastWinIndex = std::numeric_limits<int64_t>::min();
        int maxWin = 0;

        // swell mode
        std::array<std::array<std::vector<float>, 2>, 2> inBuf;    // [buffer][channel]
        int inCur = 0;
        static constexpr int kEnvBlock = 64;
        std::array<std::vector<float>, 2> winEnv;     // per-window 64-sample peak envelope
        std::array<float, 2> winPeak { 0.0f, 0.0f };
        float prevWindowPeak = 0.0f;
        int prevWindowLen = 0;
        std::array<std::array<std::vector<float>, 2>, 3> zBuf;     // [buffer][channel]
        int zNext = 0, zCap = 0;
        FdnReverb renderVerb;
        Job job;
        std::array<Player, 4> players {};

        // tail mode
        FdnReverb liveVerb;
        std::array<std::array<std::vector<float>, 2>, 2> tailBuf;
        int tailCur = 0, tailPlayBuf = 0, tailPlayLen = 0, tailPlayPos = 0;

        // output stage
        std::array<Svf, 2> lowCut, highCut;
        int filterCountdown = 0;
        Smoother mixSmooth, widthSmooth;
        LinearRamp enableRamp;
        EnvelopeFollower wetEnv;
        float lastWetMono = 0.0f;
        double tremPhase = 0.0;
    };
}
