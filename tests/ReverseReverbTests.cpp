#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "ocean/dsp/reverb/ReverseReverb.h"

#include <cmath>
#include <functional>
#include <vector>

using namespace ocean::dsp;
using namespace ocean::dsp::reverb;
using Catch::Matchers::WithinAbs;

namespace
{
    constexpr double kSr = 48000.0, kBpm = 120.0;   // 1/4 note = 24000 samples

    Params baseParams()
    {
        Params p;
        p.mode = Mode::SwellIntoNote;
        p.timeMode = TimeMode::Sync;
        p.windowIndex = 1;          // 1/4 note
        p.mix = 1.0f;
        p.lowCutHz = 20.0f;
        p.highCutHz = 20000.0f;
        p.decaySec = 2.0f;
        return p;
    }

    /** Runs the processor; returns output (left) and the wet-only part (output minus delayed dry). */
    struct Run { std::vector<float> out, wet; int latency = 0; };

    Run run (ReverseReverb& rr, int64_t total, const std::function<float (int64_t)>& in, bool playing = false, int block = 256,
             const std::function<void (int64_t, Params&)>& automate = nullptr, Params* p = nullptr)
    {
        Run r;
        r.out.resize (static_cast<size_t> (total));
        std::vector<float> l (static_cast<size_t> (block)), rt (static_cast<size_t> (block));
        for (int64_t pos = 0; pos < total; pos += block)
        {
            const int n = static_cast<int> (std::min<int64_t> (block, total - pos));
            if (automate && p) { automate (pos, *p); rr.setParams (*p); }
            for (int i = 0; i < n; ++i) l[static_cast<size_t> (i)] = rt[static_cast<size_t> (i)] = in (pos + i);
            TransportInfo t;
            t.bpm = kBpm; t.hasTempo = true; t.isPlaying = playing; t.hasPpq = playing;
            t.ppq = static_cast<double> (pos) * kBpm / (60.0 * kSr);
            float* ch[2] { l.data(), rt.data() };
            rr.process (ch, nullptr, 2, n, t);
            for (int i = 0; i < n; ++i) r.out[static_cast<size_t> (pos + i)] = l[static_cast<size_t> (i)];
        }
        r.latency = rr.getLatencySamples();
        r.wet.resize (r.out.size());
        for (size_t n = 0; n < r.out.size(); ++n)
        {
            const auto src = static_cast<int64_t> (n) - r.latency;
            r.wet[n] = r.out[n] - (src >= 0 ? in (src) : 0.0f);
        }
        return r;
    }

    double energy (const std::vector<float>& x, int64_t a, int64_t b)
    {
        double e = 0.0;
        for (int64_t n = std::max<int64_t> (0, a); n < std::min<int64_t> (b, static_cast<int64_t> (x.size())); ++n)
            e += static_cast<double> (x[static_cast<size_t> (n)]) * x[static_cast<size_t> (n)];
        return e;
    }

    /** A "word": noise burst with a fast attack, 0.25 s long. */
    float word (int64_t n, int64_t start)
    {
        if (n < start || n >= start + 12000) return 0.0f;
        const auto k = static_cast<uint64_t> (n);
        const double v = static_cast<double> (splitmix64 (k) >> 11) * (2.0 / 9007199254740992.0) - 1.0;
        return static_cast<float> (0.4 * v);
    }
}

TEST_CASE ("swell mode: latency = 2W + W/4 and the dry path is delayed by exactly that")
{
    auto p = baseParams();
    p.mix = 0.0f;
    ReverseReverb rr;
    rr.setParams (p);
    rr.prepare (kSr);

    REQUIRE (ReverseReverb::latencyFor (p, kSr, kBpm) == 2 * 24000 + 6000);
    auto r = run (rr, 120000, [] (int64_t n) { return n == 1000 ? 1.0f : 0.0f; });
    REQUIRE (r.latency == 54000);
    REQUIRE_THAT (r.out[1000 + 54000], WithinAbs (1.0, 1e-7));
    REQUIRE_THAT (r.out[1000], WithinAbs (0.0, 1e-7));
}

TEST_CASE ("swell mode: the swell rises before the word and peaks right as it starts")
{
    auto p = baseParams();
    ReverseReverb rr;
    rr.setParams (p);
    rr.prepare (kSr);

    const int64_t W = 24000, wordStart = 3 * W;       // word starts exactly on a window boundary
    auto r = run (rr, 8 * W, [&] (int64_t n) { return word (n, wordStart); });
    const int64_t onsetOut = wordStart + r.latency;   // where the (delayed) word plays

    const double before   = energy (r.wet, onsetOut - 2 * W, onsetOut - W - 100);   // before the swell window
    const double firstQ   = energy (r.wet, onsetOut - W, onsetOut - 3 * W / 4);
    const double lastQ    = energy (r.wet, onsetOut - W / 4, onsetOut);
    INFO ("before " << before << " first quarter " << firstQ << " last quarter " << lastQ);
    REQUIRE (before < 1e-6);
    REQUIRE (lastQ > 4.0 * firstQ);       // rising swell
    REQUIRE (lastQ > 0.5);                // and clearly audible

    // Loudest part of the swell is within 1/8 of a window of the word.
    int64_t argmax = 0;
    float mx = 0.0f;
    for (int64_t n = onsetOut - W; n < onsetOut + 200; ++n)
        if (std::abs (r.wet[static_cast<size_t> (n)]) > mx) { mx = std::abs (r.wet[static_cast<size_t> (n)]); argmax = n; }
    INFO ("peak at " << (argmax - onsetOut) << " samples from the word");
    REQUIRE (argmax > onsetOut - W / 8);
}

TEST_CASE ("swell mode: windows lock to the host grid while playing")
{
    auto p = baseParams();
    ReverseReverb rr;
    rr.setParams (p);
    rr.prepare (kSr);
    // Host plays from ppq 0; word on beat 3 (a grid line). Block size 100 so blocks don't line up with beats.
    const int64_t W = 24000, wordStart = 3 * W;
    auto r = run (rr, 8 * W, [&] (int64_t n) { return word (n, wordStart); }, true, 100);
    const int64_t onsetOut = wordStart + r.latency;
    REQUIRE (energy (r.wet, onsetOut - W / 4, onsetOut) > 4.0 * energy (r.wet, onsetOut - W, onsetOut - 3 * W / 4));
}

TEST_CASE ("latency is held while the transport plays and updates when it stops")
{
    auto p = baseParams();
    ReverseReverb rr;
    rr.setParams (p);
    rr.prepare (kSr);
    run (rr, 1000, [] (int64_t) { return 0.0f; }, true);
    REQUIRE (rr.getLatencySamples() == 54000);

    p.windowIndex = 2;   // 1/2 note -> would need 108000
    rr.setParams (p);
    run (rr, 48000, [] (int64_t) { return 0.0f; }, true);
    REQUIRE (rr.getLatencySamples() == 54000);              // held
    run (rr, 1000, [] (int64_t) { return 0.0f; }, false);
    REQUIRE (rr.getLatencySamples() == 2 * 48000 + 12000);  // stopped -> updated
}

TEST_CASE ("reversed tail mode: zero latency, and a rising backwards swell in the next window")
{
    auto p = baseParams();
    p.mode = Mode::ReversedTail;
    ReverseReverb rr;
    rr.setParams (p);
    rr.prepare (kSr);

    const int64_t W = 24000;
    auto r = run (rr, 6 * W, [&] (int64_t n) { return word (n, W); });   // word inside window 1
    REQUIRE (r.latency == 0);
    // Nothing reversed plays in the word's own window; window 2 holds the reversed tail, rising.
    REQUIRE (energy (r.wet, W, 2 * W) < 1e-6);
    const double firstQ = energy (r.wet, 2 * W, 2 * W + W / 4);
    const double lastQ  = energy (r.wet, 2 * W + 3 * W / 4, 3 * W);
    INFO ("first " << firstQ << " last " << lastQ);
    REQUIRE (lastQ > 2.0 * firstQ);
}

TEST_CASE ("module off: output is exactly the delayed dry signal")
{
    auto p = baseParams();
    p.enabled = false;
    ReverseReverb rr;
    rr.setParams (p);
    rr.prepare (kSr);
    const int64_t W = 24000;
    auto r = run (rr, 6 * W, [&] (int64_t n) { return word (n, W); });
    for (float v : r.wet) REQUIRE (std::abs (v) < 1e-7f);
}

TEST_CASE ("offline capture swell ends at the word and rises into it")
{
    auto p = baseParams();
    p.windowIndex = 2;                                   // 1/2 note = 48000 @ 120
    const int64_t len = 96000, start = 14400;            // word at 0.3 s
    std::vector<float> take (static_cast<size_t> (len));
    for (int64_t n = 0; n < len; ++n) take[static_cast<size_t> (n)] = word (n, start);

    auto s = ReverseReverb::renderOfflineSwell (take.data(), take.data(), len, kSr, kBpm, p);
    REQUIRE (s.onsetSample > start - 300);
    REQUIRE (s.onsetSample <= start);
    REQUIRE (s.swellSamples == 48000);
    REQUIRE (static_cast<int> (s.left.size()) > s.swellSamples);

    const int S = s.swellSamples;
    const double firstQ = energy (s.left, 0, S / 4);
    const double lastQ  = energy (s.left, 3 * S / 4, S);
    REQUIRE (lastQ > 4.0 * firstQ);
    float mx = 0.0f; int arg = 0;
    for (int i = 0; i < static_cast<int> (s.left.size()); ++i)
        if (std::abs (s.left[static_cast<size_t> (i)]) > mx) { mx = std::abs (s.left[static_cast<size_t> (i)]); arg = i; }
    INFO ("offline peak at " << arg << " of " << S);
    REQUIRE (arg > S - S / 8);
}

TEST_CASE ("reverse reverb: stable and finite under random settings, feedback and noise")
{
    uint64_t seed = 3;
    auto rnd = [&] { seed = splitmix64 (seed); return static_cast<double> (seed >> 11) / 9007199254740992.0; };
    for (int k = 0; k < 12; ++k)
    {
        Params p;
        p.mode = rnd() < 0.5 ? Mode::SwellIntoNote : Mode::ReversedTail;
        p.timeMode = rnd() < 0.7 ? TimeMode::Sync : TimeMode::Free;
        p.windowIndex = static_cast<int> (rnd() * 4);
        p.windowMs = static_cast<float> (50 + rnd() * 1500);
        p.size = static_cast<float> (rnd());
        p.decaySec = static_cast<float> (0.3 + rnd() * 10);
        p.feedback = static_cast<float> (rnd() * 0.9);
        p.width = static_cast<float> (rnd() * 1.5);
        p.tremIndex = static_cast<int> (rnd() * 4);
        p.shape = static_cast<float> (rnd());
        p.preDelayMs = static_cast<float> (rnd() * 250);
        ReverseReverb rr;
        rr.setParams (p);
        rr.prepare (44100.0);
        auto r = run (rr, 44100 * 4, [&] (int64_t) { return static_cast<float> (rnd() * 2 - 1); }, rnd() < 0.5,
                      1 + static_cast<int> (rnd() * 700));
        for (float v : r.out) { REQUIRE (std::isfinite (v)); REQUIRE (std::abs (v) < 50.0f); }
    }
}

TEST_CASE ("swell mode, Phrases: swells into a phrase start (on the word), not into its continuation")
{
    auto p = baseParams();
    ReverseReverb rr;
    rr.setParams (p);
    rr.prepare (kSr);

    // A 1.5-window phrase starting 0.3 window AFTER a window boundary.
    const int64_t W = 24000, phrase = 3 * W + 7200, phraseLen = 36000;
    auto sing = [&] (int64_t n)
    {
        if (n < phrase || n >= phrase + phraseLen) return 0.0f;
        const double v = static_cast<double> (splitmix64 (static_cast<uint64_t> (n)) >> 11) * (2.0 / 9007199254740992.0) - 1.0;
        return static_cast<float> (0.4 * v);
    };
    auto r = run (rr, 9 * W, sing);
    const int64_t onsetOut = phrase + r.latency;

    // The swell peaks on the actual first word (not at the window edge 7200 samples = 150 ms earlier)
    int64_t argmax = 0;
    float mx = 0.0f;
    for (int64_t n = onsetOut - W; n < onsetOut + 100; ++n)
        if (std::abs (r.wet[static_cast<size_t> (n)]) > mx) { mx = std::abs (r.wet[static_cast<size_t> (n)]); argmax = n; }
    INFO ("peak at " << (argmax - onsetOut) << " samples from the word");
    REQUIRE (argmax > onsetOut - 2880);   // within 60 ms: the reverb's own build-up time (~40 ms) leads the word

    // No second swell into the continuation window (4W..5W). Such a swell would fill the stretch between the
    // end of the first swell's 25 ms fade (onsetOut + 1200) and the continuation window's start.
    const int64_t contOut = 4 * W + r.latency;
    const double between = energy (r.wet, onsetOut + 2400, contOut - 500);
    INFO ("energy between " << between);
    REQUIRE (between < 0.02 * energy (r.wet, onsetOut - W / 4, onsetOut));
}

TEST_CASE ("swell mode, Always: every voiced window gets its own swell")
{
    auto p = baseParams();
    p.swellOn = SwellOn::Always;
    ReverseReverb rr;
    rr.setParams (p);
    rr.prepare (kSr);
    const int64_t W = 24000;
    auto r = run (rr, 9 * W, [&] (int64_t n) { return n >= 3 * W && n < 5 * W ? word (n, n) * 0.0f + 0.3f * static_cast<float> (std::sin (0.01 * static_cast<double> (n))) : 0.0f; });
    const int64_t secondOut = 4 * W + r.latency;   // continuation window also swells
    REQUIRE (energy (r.wet, secondOut - W / 4, secondOut) > 0.5);
}

TEST_CASE ("latency is set from the host tempo on the first block, even if the host is already playing")
{
    auto p = baseParams();
    ReverseReverb rr;
    rr.setParams (p);
    rr.prepare (kSr);                                     // prepared before the tempo is known (assumes 120)
    std::vector<float> l (256, 0.0f), r (256, 0.0f);
    float* ch[2] { l.data(), r.data() };
    TransportInfo t;
    t.bpm = 90.0; t.hasTempo = true; t.isPlaying = true; t.hasPpq = true;
    rr.process (ch, nullptr, 2, 256, t);
    REQUIRE (rr.getLatencySamples() == ReverseReverb::latencyFor (p, kSr, 90.0));
    t.bpm = 140.0;                                        // later tempo changes while playing are held
    rr.process (ch, nullptr, 2, 256, t);
    REQUIRE (rr.getLatencySamples() == ReverseReverb::latencyFor (p, kSr, 90.0));
}

TEST_CASE ("offline capture swell: a marker picks a later word")
{
    auto p = baseParams();
    p.windowIndex = 1;
    const int64_t len = 144000, first = 10000, second = 90000;
    std::vector<float> take (static_cast<size_t> (len));
    for (int64_t n = 0; n < len; ++n) take[static_cast<size_t> (n)] = word (n, first) + word (n, second);

    auto a = ReverseReverb::renderOfflineSwell (take.data(), take.data(), len, kSr, kBpm, p);
    auto b = ReverseReverb::renderOfflineSwell (take.data(), take.data(), len, kSr, kBpm, p, 60000);
    REQUIRE (a.onsetSample <= first);
    REQUIRE (a.onsetSample > first - 300);
    REQUIRE (b.onsetSample <= second);
    REQUIRE (b.onsetSample > second - 300);
    auto none = ReverseReverb::renderOfflineSwell (take.data(), take.data(), len, kSr, kBpm, p, 110000);
    REQUIRE (none.left.empty());   // nothing after the marker
}
