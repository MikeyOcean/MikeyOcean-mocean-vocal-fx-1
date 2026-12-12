#pragma once

#include <array>
#include <cstdint>
#include "../TempoMath.h"

namespace ocean::dsp::stutter
{
    /** Stutter rate index: 0 = 1/4, 1 = 1/8, 2 = 1/16, 3 = 1/32, 4 = 1/64. */
    inline constexpr int kNumRates = 5;

    inline Division rateIndexToDivision (int idx) noexcept
    {
        switch (idx)
        {
            case 0:  return Division::Quarter;
            case 1:  return Division::Eighth;
            case 2:  return Division::Sixteenth;
            case 3:  return Division::ThirtySecond;
            default: return Division::SixtyFourth;
        }
    }

    enum class TimeMode    { Sync, Free };
    enum class SliceSource { FromTrigger, BeforeTrigger };
    enum class TriggerMode { Manual, AutoPhraseEnd, AutoTransient, Pattern };
    enum class RampCurve   { Linear, Accelerate, Decelerate };
    enum class ReverseMode { Off, All, Alternate };
    enum class PanMode     { Off, PingPong, Spread, Sweep };

    /** Quantize grid for trigger starts, in quarter-note beats. 0 = off. */
    inline constexpr std::array<double, 5> kQuantizePpq { 0.0, 0.125, 0.25, 0.5, 1.0 };   // off, 1/32, 1/16, 1/8, 1/4

    /** Ramp lengths in beats: 1/8 bar, 1/4 bar, 1/2 bar, 1 bar, 2 bars. */
    inline constexpr std::array<double, 5> kRampBeats { 0.5, 1.0, 2.0, 4.0, 8.0 };

    /** Repeat counts. 0 = infinite (while held / step on). */
    inline constexpr std::array<int, 8> kRepeatCounts { 0, 2, 3, 4, 6, 8, 12, 16 };

    inline constexpr int kMaxSteps = 16;

    /** All stutter settings in plain units. Set once per block; values used per repeat are latched at repeat start. */
    struct Params
    {
        // timing
        TimeMode timeMode   = TimeMode::Sync;
        int      rateIndex  = 2;              // 1/16
        Feel     feel       = Feel::Straight;
        float    freeMs     = 125.0f;
        int      repeats    = 0;              // 0 = infinite
        SliceSource source  = SliceSource::FromTrigger;
        int      quantizeIndex = 2;           // 1/16

        // build-up ramp
        bool      rampOn     = false;
        int       rampStart  = 1;             // 1/8
        int       rampEnd    = 3;             // 1/32
        int       rampLenIndex = 3;           // 1 bar
        RampCurve rampCurve  = RampCurve::Linear;

        // per-repeat shaping
        float decayDb     = 0.0f;   // per repeat, <= 0
        float fadeIn      = 0.0f;   // 0..1 build from quiet to full across repeats
        float pitchStep   = 0.0f;   // semitones per repeat
        bool  pitchGlide  = false;  // glide continuously instead of stepping
        ReverseMode reverse = ReverseMode::Off;
        float gate        = 1.0f;   // 0.05..1
        float swing       = 0.0f;   // 0..0.5
        PanMode panMode   = PanMode::Off;
        float panAmount   = 0.5f;   // 0..1
        float xfadeMs     = 3.0f;   // slice-edge crossfade

        // output
        float hpHz   = 20.0f;       // <= 20 Hz = off
        float lpHz   = 20000.0f;    // >= 20 kHz = off
        float mix    = 1.0f;
        bool  duckDry = true;

        // triggers
        TriggerMode trigger   = TriggerMode::Manual;
        float thresholdDb     = -30.0f;
        float autoHoldMs      = 120.0f;
        float autoReleaseMs   = 400.0f;
        int   numSteps        = 16;
        std::array<bool,  kMaxSteps> stepOn   {};
        std::array<float, kMaxSteps> stepProb {};   // 0..1
        uint32_t seed = 1;
    };

    struct TransportInfo
    {
        double bpm       = 120.0;
        bool   hasTempo  = false;
        bool   isPlaying = false;
        bool   hasPpq    = false;
        double ppq       = 0.0;    // position at the first sample of the block
    };

    struct GateEvent
    {
        int  offset = 0;
        bool on = false;
    };

    struct Status
    {
        bool  active       = false;
        int   repeatIndex  = -1;
        int   rateIndex    = 2;      // current (ramped) rate
        int   patternStep  = -1;
        float inputLevel   = 0.0f;
    };

    /** Pure function: rate index for a given point in the ramp (rounded to whole rate steps so it stays on the grid). */
    int rampRateIndex (int startIdx, int endIdx, double elapsedBeats, double rampBeats, RampCurve curve) noexcept;
}
