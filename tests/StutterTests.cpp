#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "ocean/dsp/stutter/StutterProcessor.h"

#include <cmath>
#include <functional>
#include <vector>

using namespace ocean::dsp;
using namespace ocean::dsp::stutter;
using Catch::Matchers::WithinAbs;

namespace
{
    constexpr double kSr  = 48000.0;
    constexpr double kBpm = 120.0;   // 1/8 = 12000 samples, 1/16 = 6000, 1/32 = 3000

    /** Input whose value identifies the sample index exactly (period 9973, a prime). */
    float idSignal (int64_t n) { return static_cast<float> ((n % 9973) + 1) / 9973.0f * 0.5f; }

    Params cleanParams()
    {
        Params p;
        p.timeMode = TimeMode::Sync;
        p.rateIndex = 1;            // 1/8
        p.quantizeIndex = 0;        // off
        p.xfadeMs = 1.0f;
        p.mix = 1.0f;
        p.duckDry = true;
        p.hpHz = 20.0f;
        p.lpHz = 20000.0f;
        return p;
    }

    struct Harness
    {
        StutterProcessor proc;
        int block = 200;   // divides all trigger points used below
        TransportInfo transport;

        Harness (const Params& p, bool playing = false)
        {
            proc.setParams (p);
            proc.prepare (kSr);
            transport.bpm = kBpm;
            transport.hasTempo = true;
            transport.isPlaying = playing;
            transport.hasPpq = playing;
            transport.ppq = 0.0;
        }

        /** Runs n samples of input; gate(n) gives the manual gate for each block. Returns stereo output. */
        std::pair<std::vector<float>, std::vector<float>>
        run (int64_t total, const std::function<float (int64_t)>& input, const std::function<bool (int64_t)>& gate)
        {
            std::vector<float> outL (static_cast<size_t> (total)), outR (static_cast<size_t> (total));
            std::vector<float> bl (static_cast<size_t> (block)), br (static_cast<size_t> (block));
            for (int64_t pos = 0; pos < total; pos += block)
            {
                const int n = static_cast<int> (std::min<int64_t> (block, total - pos));
                for (int i = 0; i < n; ++i)
                    bl[static_cast<size_t> (i)] = br[static_cast<size_t> (i)] = input (pos + i);
                float* ch[2] { bl.data(), br.data() };
                transport.ppq = static_cast<double> (pos) * kBpm / (60.0 * kSr);
                proc.process (ch, 2, n, transport, gate (pos));
                for (int i = 0; i < n; ++i)
                {
                    outL[static_cast<size_t> (pos + i)] = bl[static_cast<size_t> (i)];
                    outR[static_cast<size_t> (pos + i)] = br[static_cast<size_t> (i)];
                }
            }
            return { outL, outR };
        }
    };
}

//==============================================================================
TEST_CASE ("rate ramp: equal time per rate, clamps at the ends")
{
    // 1/8 -> 1/32 over 4 beats: three rates, each gets 4/3 beat
    REQUIRE (rampRateIndex (1, 3, 0.0,  4.0, RampCurve::Linear) == 1);
    REQUIRE (rampRateIndex (1, 3, 1.3,  4.0, RampCurve::Linear) == 1);
    REQUIRE (rampRateIndex (1, 3, 1.4,  4.0, RampCurve::Linear) == 2);
    REQUIRE (rampRateIndex (1, 3, 2.7,  4.0, RampCurve::Linear) == 3);
    REQUIRE (rampRateIndex (1, 3, 99.0, 4.0, RampCurve::Linear) == 3);
    // reverse direction (slow-down)
    REQUIRE (rampRateIndex (3, 1, 0.0, 4.0, RampCurve::Linear) == 3);
    REQUIRE (rampRateIndex (3, 1, 4.0, 4.0, RampCurve::Linear) == 1);
    // accelerate stays on the start rate longer than linear
    REQUIRE (rampRateIndex (1, 3, 1.6, 4.0, RampCurve::Accelerate) == 1);
    REQUIRE (rampRateIndex (1, 3, 1.6, 4.0, RampCurve::Linear) == 2);
}

TEST_CASE ("slice timing: 'before trigger' repeats the last 1/8 note exactly")
{
    auto p = cleanParams();
    p.source = SliceSource::BeforeTrigger;
    Harness h (p);

    const int64_t trig = 48000;                 // gate on at 1 s (block aligned)
    const int64_t L = 12000;                    // 1/8 @ 120 BPM
    auto [outL, outR] = h.run (trig + 5 * L, idSignal, [&] (int64_t n) { return n >= trig; });

    const int64_t sliceStart = trig - L;
    const int64_t fade = 48;                    // 1 ms
    for (int64_t t = trig; t < trig + 5 * L; ++t)
    {
        const int64_t off = (t - trig) % L;
        if (off < 2 * fade || off > L - 2 * fade) continue;   // skip crossfade zones
        REQUIRE_THAT (outL[static_cast<size_t> (t)], WithinAbs (idSignal (sliceStart + off), 1e-6));
    }
}

TEST_CASE ("slice timing: 'from trigger' first repeat is the live vocal, then it repeats")
{
    auto p = cleanParams();
    p.source = SliceSource::FromTrigger;
    p.rateIndex = 2;                            // 1/16 = 6000
    Harness h (p);

    const int64_t start = 24000, L = 6000;
    auto [outL, outR] = h.run (start + 6 * L, idSignal, [&] (int64_t n) { return n >= start; });
    for (int64_t t = start + 200; t < start + 6 * L; ++t)
    {
        const int64_t off = (t - start) % L;
        if (off < 100 || off > L - 100) continue;
        REQUIRE_THAT (outL[static_cast<size_t> (t)], WithinAbs (idSignal (start + off), 1e-6));
    }
}

TEST_CASE ("quantize: a trigger mid-beat starts on the next 1/16 grid line")
{
    auto p = cleanParams();
    p.source = SliceSource::BeforeTrigger;
    p.quantizeIndex = 2;                         // 1/16 = 6000 samples
    Harness h (p, true);
    h.block = 100;                               // trigger lands mid-grid

    const int64_t trig = 61000;                  // grid lines at 60000, 66000
    auto [outL, outR] = h.run (90000, idSignal, [&] (int64_t n) { return n >= trig; });

    // Before 66000 the output is still dry (input), after it the stutter plays.
    REQUIRE_THAT (outL[65000], WithinAbs (idSignal (65000), 1e-6));
    const int64_t L = 12000, start = 66000, sliceStart = start - L;
    REQUIRE_THAT (outL[static_cast<size_t> (start + 3000)], WithinAbs (idSignal (sliceStart + 3000), 1e-6));
    REQUIRE_THAT (outL[static_cast<size_t> (start + L + 3000)], WithinAbs (idSignal (sliceStart + 3000), 1e-6));
}

TEST_CASE ("reverse: odd repeats play the slice backwards (Alternate)")
{
    auto p = cleanParams();
    p.source = SliceSource::BeforeTrigger;
    p.reverse = ReverseMode::Alternate;
    Harness h (p);

    const int64_t trig = 48000, L = 12000, sliceStart = trig - L;
    auto [outL, outR] = h.run (trig + 4 * L, idSignal, [&] (int64_t n) { return n >= trig; });

    for (int64_t off = 200; off < L - 200; off += 97)
    {
        // repeat 0 forward, repeat 1 reversed, repeat 2 forward
        REQUIRE_THAT (outL[static_cast<size_t> (trig + off)],         WithinAbs (idSignal (sliceStart + off), 1e-6));
        REQUIRE_THAT (outL[static_cast<size_t> (trig + L + off)],     WithinAbs (idSignal (sliceStart + L - 1 - off), 1e-6));
        REQUIRE_THAT (outL[static_cast<size_t> (trig + 2 * L + off)], WithinAbs (idSignal (sliceStart + off), 1e-6));
    }
}

TEST_CASE ("crossfades: no clicks at slice edges, gate edges, start and stop")
{
    auto p = cleanParams();
    p.rateIndex = 3;                     // 1/32 (3000 samples): lots of edges
    p.source = SliceSource::BeforeTrigger;
    p.xfadeMs = 3.0f;

    const double f = 220.0;
    auto sine = [&] (int64_t n) { return static_cast<float> (0.8 * std::sin (2.0 * kPi * f * static_cast<double> (n) / kSr)); };
    const float maxNaturalStep = static_cast<float> (0.8 * 2.0 * kPi * f / kSr);  // ~0.023

    for (float gate : { 1.0f, 0.5f, 0.2f })
        for (auto rev : { ReverseMode::Off, ReverseMode::Alternate })
        {
            p.gate = gate;
            p.reverse = rev;
            p.pitchStep = (rev == ReverseMode::Off) ? 0.0f : 1.0f;
            p.repeats = (rev == ReverseMode::Off) ? 0 : 8;     // max +7 st => natural step x1.5
            Harness h (p);
            auto [outL, outR] = h.run (200000, sine, [] (int64_t n) { return n >= 48000 && n < 150000; });

            float worst = 0.0f;
            for (size_t i = 1; i < outL.size(); ++i)
                worst = std::max (worst, std::abs (outL[i] - outL[i - 1]));
            INFO ("gate " << gate << " reverse " << (rev == ReverseMode::Off ? "off" : "alt") << " worst step " << worst);
            REQUIRE (worst < 3.0f * maxNaturalStep);   // a hard cut would be up to 1.6
        }
}

TEST_CASE ("finite repeats: event ends and the dry vocal returns")
{
    auto p = cleanParams();
    p.repeats = 4;
    p.source = SliceSource::BeforeTrigger;
    Harness h (p);
    const int64_t trig = 48000, L = 12000;
    // one-shot: gate only for one block
    auto [outL, outR] = h.run (trig + 6 * L, idSignal, [&] (int64_t n) { return n == trig; });
    const int64_t after = trig + 4 * L + 500;
    REQUIRE_THAT (outL[static_cast<size_t> (after)], WithinAbs (idSignal (after), 1e-6));
    REQUIRE ((outL[static_cast<size_t> (trig + 3 * L + 3000)] - idSignal (trig + 3 * L + 3000)) != 0.0f);
}

TEST_CASE ("build-up ramp: 1/8 -> 1/16 -> 1/32 produces repeats of the right lengths")
{
    auto p = cleanParams();
    p.rampOn = true;
    p.rampStart = 1;
    p.rampEnd = 3;
    p.rampLenIndex = 2;            // 2 beats: 1/8 for 2/3 beat, 1/16 for 2/3, then 1/32
    p.source = SliceSource::BeforeTrigger;
    Harness h (p);

    const int64_t trig = 96000;
    auto [outL, outR] = h.run (trig + 96000, idSignal, [&] (int64_t n) { return n >= trig; });
    const int64_t sliceStart = trig - 12000;

    // repeats start at: 0 (1/8), 12000 (1/8: elapsed 0.5 beat < 2/3), 24000 (1/16), 30000 (1/16), 36000 (1/16)?
    // elapsed beats: 0, .5, 1.0 -> idx2 (1/16) ... 1.25 -> idx2, 1.5 -> idx3 (1/32 = 1500)
    // Check a mid-point of the third repeat (1/16 long) maps to slice offset 2000.
    REQUIRE_THAT (outL[static_cast<size_t> (trig + 24000 + 2000)], WithinAbs (idSignal (sliceStart + 2000), 1e-6));
    REQUIRE_THAT (outL[static_cast<size_t> (trig + 30000 + 2000)], WithinAbs (idSignal (sliceStart + 2000), 1e-6));
    // After 1.5 beats (36000 samples) repeats are 1/32 = 3000 samples.
    for (int r = 0; r < 6; ++r)
        REQUIRE_THAT (outL[static_cast<size_t> (trig + 36000 + 3000 * r + 700)], WithinAbs (idSignal (sliceStart + 700), 1e-6));
    // ...and a point past 3000 into the slice never appears (repeat is only 3000 long).
    REQUIRE_THAT (outL[static_cast<size_t> (trig + 36000 + 3000 * 2 + 2500)], WithinAbs (idSignal (sliceStart + 2500), 1e-6));
}

TEST_CASE ("pattern: deterministic across runs and follows the steps")
{
    auto p = cleanParams();
    p.trigger = TriggerMode::Pattern;
    p.rateIndex = 2;                 // 1/16 steps
    p.numSteps = 16;
    for (int i = 0; i < kMaxSteps; ++i)
    {
        p.stepOn[static_cast<size_t> (i)] = (i % 4 == 2);
        p.stepProb[static_cast<size_t> (i)] = 0.6f;
    }
    p.seed = 1234;

    auto render = [&]
    {
        Harness h (p, true);
        auto out = h.run (48000 * 8, idSignal, [] (int64_t) { return false; });
        return out.first;
    };
    const auto a = render();
    const auto b = render();
    REQUIRE (a == b);

    int changed = 0;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i] != idSignal (static_cast<int64_t> (i))) ++changed;
    REQUIRE (changed > 0);
}

TEST_CASE ("auto phrase-end: a burst followed by silence triggers a stutter of the phrase tail")
{
    auto p = cleanParams();
    p.trigger = TriggerMode::AutoPhraseEnd;
    p.thresholdDb = -30.0f;
    p.autoHoldMs = 100.0f;
    p.repeats = 4;
    Harness h (p);

    // 1 s of "vocal" then silence
    auto in = [] (int64_t n) { return n < 48000 ? static_cast<float> (0.5 * std::sin (0.05 * static_cast<double> (n))) : 0.0f; };
    auto [outL, outR] = h.run (48000 * 3, in, [] (int64_t) { return false; });

    double energyAfter = 0.0;
    for (int64_t n = 48000 + 9600; n < 48000 * 2; ++n)
        energyAfter += outL[static_cast<size_t> (n)] * outL[static_cast<size_t> (n)];
    REQUIRE (energyAfter > 10.0);   // silence would give 0
}

TEST_CASE ("output stays finite and bounded under random settings and noise")
{
    uint64_t s = 42;
    auto rnd = [&] { s = splitmix64 (s); return static_cast<double> (s >> 11) / 9007199254740992.0; };

    for (int run = 0; run < 20; ++run)
    {
        Params p;
        p.rateIndex = static_cast<int> (rnd() * 5);
        p.feel = static_cast<Feel> (static_cast<int> (rnd() * 3));
        p.pitchStep = static_cast<float> (rnd() * 24 - 12);
        p.pitchGlide = rnd() > 0.5;
        p.reverse = static_cast<ReverseMode> (static_cast<int> (rnd() * 3));
        p.gate = static_cast<float> (0.05 + rnd() * 0.95);
        p.swing = static_cast<float> (rnd() * 0.5);
        p.panMode = static_cast<PanMode> (static_cast<int> (rnd() * 4));
        p.hpHz = static_cast<float> (20 + rnd() * 2000);
        p.lpHz = static_cast<float> (1000 + rnd() * 19000);
        p.rampOn = rnd() > 0.5;
        p.source = rnd() > 0.5 ? SliceSource::FromTrigger : SliceSource::BeforeTrigger;
        p.repeats = kRepeatCounts[static_cast<size_t> (rnd() * 8)];
        Harness h (p, true);
        h.block = 1 + static_cast<int> (rnd() * 1000);
        auto [outL, outR] = h.run (48000 * 3, [&] (int64_t) { return static_cast<float> (rnd() * 2 - 1); },
                                   [] (int64_t n) { return (n / 20000) % 2 == 1; });
        for (float x : outL) { REQUIRE (std::isfinite (x)); REQUIRE (std::abs (x) < 8.0f); }
    }
}

TEST_CASE ("slice timing holds at 44.1k, 96k and 192k with a 1/8 triplet")
{
    for (double sr : { 44100.0, 96000.0, 192000.0 })
    {
        Params p = cleanParams();
        p.source = SliceSource::BeforeTrigger;
        p.feel = Feel::Triplet;
        StutterProcessor proc;
        proc.setParams (p);
        proc.prepare (sr);

        TransportInfo t;
        t.bpm = 97.0;
        t.hasTempo = true;
        const auto L = static_cast<int64_t> (std::llround (divisionLengthSamples (sr, 97.0, Division::Eighth, Feel::Triplet)));
        const int64_t trig = static_cast<int64_t> (sr);   // 1 s
        const int block = 64;
        std::vector<float> out;
        std::vector<float> bl (block), br (block);
        for (int64_t pos = 0; pos < trig + 3 * L; pos += block)
        {
            for (int i = 0; i < block; ++i) bl[static_cast<size_t> (i)] = br[static_cast<size_t> (i)] = idSignal (pos + i);
            float* ch[2] { bl.data(), br.data() };
            const int64_t trigAligned = (trig / block) * block;
            proc.process (ch, 2, block, t, pos >= trigAligned);
            out.insert (out.end(), bl.begin(), bl.end());
        }
        const int64_t start = (trig / block) * block;
        const int64_t off = L / 2;
        INFO ("sr " << sr << " L " << L);
        // Repeat 2 mid-point equals the slice mid-point. Slots can be fractional (e.g. 9092.78 samples),
        // in which case the engine interpolates, so allow up to one sample of the id ramp (0.5/9973 per sample).
        const float got = out[static_cast<size_t> (start + 2 * L + off)];
        REQUIRE_THAT (got, WithinAbs (idSignal (start - L + off), 1.01 * 0.5 / 9973.0));
    }
}

TEST_CASE ("auto phrase-end: the stutter stops as soon as the next line starts")
{
    auto p = cleanParams();
    p.trigger = TriggerMode::AutoPhraseEnd;
    p.thresholdDb = -30.0f;
    p.autoHoldMs = 100.0f;
    p.repeats = 16;                 // long enough to run into the next line
    Harness h (p);

    // line 1: 0..1 s, silence, line 2 from 1.5 s
    auto in = [] (int64_t n)
    {
        const bool singing = n < 48000 || n >= 72000;
        return singing ? static_cast<float> (0.5 * std::sin (0.05 * static_cast<double> (n))) : 0.0f;
    };
    auto [outL, outR] = h.run (48000 * 3, in, [] (int64_t) { return false; });

    // 30 ms after line 2 starts, the output is the dry line 2 again.
    for (int64_t n = 72000 + 1440; n < 72000 + 4800; ++n)
        REQUIRE_THAT (outL[static_cast<size_t> (n)], WithinAbs (in (n), 1e-5));
}
