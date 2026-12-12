#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "ocean/dsp/TempoMath.h"
#include "ocean/dsp/Version.h"

using namespace ocean::dsp;
using Catch::Matchers::WithinAbs;

TEST_CASE ("library reports a version")
{
    REQUIRE (version() != nullptr);
}

TEST_CASE ("samples per beat")
{
    REQUIRE_THAT (samplesPerBeat (48000.0, 120.0), WithinAbs (24000.0, 1e-9));
    REQUIRE_THAT (samplesPerBeat (44100.0, 90.0),  WithinAbs (29400.0, 1e-9));
}

TEST_CASE ("straight division lengths at 120 BPM / 48 kHz")
{
    const double sr = 48000.0, bpm = 120.0;
    REQUIRE_THAT (divisionLengthSamples (sr, bpm, Division::Bar),          WithinAbs (96000.0, 1e-9));
    REQUIRE_THAT (divisionLengthSamples (sr, bpm, Division::Quarter),      WithinAbs (24000.0, 1e-9));
    REQUIRE_THAT (divisionLengthSamples (sr, bpm, Division::Eighth),       WithinAbs (12000.0, 1e-9));
    REQUIRE_THAT (divisionLengthSamples (sr, bpm, Division::Sixteenth),    WithinAbs (6000.0,  1e-9));
    REQUIRE_THAT (divisionLengthSamples (sr, bpm, Division::ThirtySecond), WithinAbs (3000.0,  1e-9));
    REQUIRE_THAT (divisionLengthSamples (sr, bpm, Division::SixtyFourth),  WithinAbs (1500.0,  1e-9));
}

TEST_CASE ("triplet and dotted feels")
{
    const double sr = 48000.0, bpm = 120.0;
    REQUIRE_THAT (divisionLengthSamples (sr, bpm, Division::Eighth, Feel::Triplet), WithinAbs (8000.0,  1e-9));
    REQUIRE_THAT (divisionLengthSamples (sr, bpm, Division::Eighth, Feel::Dotted),  WithinAbs (18000.0, 1e-9));
    REQUIRE_THAT (divisionLengthPpq (Division::Sixteenth, Feel::Triplet), WithinAbs (1.0 / 6.0, 1e-12));
}

TEST_CASE ("three 1/8 triplets fill one quarter note")
{
    for (double bpm : { 60.0, 87.5, 140.0, 174.0 })
        REQUIRE_THAT (3.0 * divisionLengthSamples (96000.0, bpm, Division::Eighth, Feel::Triplet),
                      WithinAbs (divisionLengthSamples (96000.0, bpm, Division::Quarter), 1e-6));
}
