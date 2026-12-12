#pragma once

#include <cmath>

namespace ocean::dsp
{
    /** Note divisions available for tempo-synced effects, as a fraction of a whole note. */
    enum class Division { Quarter, Eighth, Sixteenth, ThirtySecond, SixtyFourth, Half, Bar };

    enum class Feel { Straight, Triplet, Dotted };

    constexpr double divisionToWholeNotes (Division d) noexcept
    {
        switch (d)
        {
            case Division::Bar:          return 1.0;
            case Division::Half:         return 1.0 / 2.0;
            case Division::Quarter:      return 1.0 / 4.0;
            case Division::Eighth:       return 1.0 / 8.0;
            case Division::Sixteenth:    return 1.0 / 16.0;
            case Division::ThirtySecond: return 1.0 / 32.0;
            case Division::SixtyFourth:  return 1.0 / 64.0;
        }
        return 1.0 / 4.0;
    }

    constexpr double feelMultiplier (Feel f) noexcept
    {
        switch (f)
        {
            case Feel::Straight: return 1.0;
            case Feel::Triplet:  return 2.0 / 3.0;
            case Feel::Dotted:   return 3.0 / 2.0;
        }
        return 1.0;
    }

    /** Samples per quarter-note beat. bpm must be > 0. */
    inline double samplesPerBeat (double sampleRate, double bpm) noexcept
    {
        return sampleRate * 60.0 / bpm;
    }

    /** Length in samples of a note division at the given tempo (assumes 4/4 quarter-note beats). */
    inline double divisionLengthSamples (double sampleRate, double bpm, Division d, Feel f = Feel::Straight) noexcept
    {
        return samplesPerBeat (sampleRate, bpm) * 4.0 * divisionToWholeNotes (d) * feelMultiplier (f);
    }

    /** Length in quarter-note beats (PPQ units) of a division. */
    inline double divisionLengthPpq (Division d, Feel f = Feel::Straight) noexcept
    {
        return 4.0 * divisionToWholeNotes (d) * feelMultiplier (f);
    }

    inline double msToSamples (double ms, double sampleRate) noexcept { return ms * 0.001 * sampleRate; }
}
