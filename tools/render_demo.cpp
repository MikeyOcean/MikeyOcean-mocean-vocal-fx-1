// Offline render harness for the stutter engine (no JUCE).
// Usage: ocean_render_demo <line1.wav> <line2.wav> <outdir> [--no-beat]
// Inputs: 48 kHz, 16-bit PCM mono WAVs. Writes one 16-bit stereo WAV per scenario with a simple beat underneath.

#include "ocean/dsp/stutter/StutterProcessor.h"
#include "ocean/dsp/reverb/ReverseReverb.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

using namespace ocean::dsp;
using namespace ocean::dsp::stutter;

namespace
{
    constexpr double kSr = 48000.0, kBpm = 90.0;
    const double kBeat = kSr * 60.0 / kBpm;

    std::vector<float> readWavMono16 (const std::string& path)
    {
        std::ifstream f (path, std::ios::binary);
        std::vector<char> bytes ((std::istreambuf_iterator<char> (f)), {});
        std::vector<float> out;
        size_t p = 12;
        while (p + 8 <= bytes.size())
        {
            uint32_t size;
            std::memcpy (&size, &bytes[p + 4], 4);
            if (std::memcmp (&bytes[p], "data", 4) == 0)
            {
                for (size_t i = p + 8; i + 1 < p + 8 + size && i + 1 < bytes.size(); i += 2)
                {
                    int16_t s;
                    std::memcpy (&s, &bytes[i], 2);
                    out.push_back (static_cast<float> (s) / 32768.0f);
                }
                break;
            }
            p += 8 + size + (size & 1);
        }
        return out;
    }

    void writeWavStereo16 (const std::string& path, const std::vector<float>& l, const std::vector<float>& r)
    {
        std::ofstream f (path, std::ios::binary);
        const auto n = static_cast<uint32_t> (l.size());
        const uint32_t dataBytes = n * 4, riff = 36 + dataBytes, sr = 48000, br = sr * 4, fmtSize = 16;
        const uint16_t fmt = 1, ch = 2, align = 4, bits = 16;
        f.write ("RIFF", 4); f.write (reinterpret_cast<const char*> (&riff), 4); f.write ("WAVEfmt ", 8);
        f.write (reinterpret_cast<const char*> (&fmtSize), 4); f.write (reinterpret_cast<const char*> (&fmt), 2);
        f.write (reinterpret_cast<const char*> (&ch), 2); f.write (reinterpret_cast<const char*> (&sr), 4);
        f.write (reinterpret_cast<const char*> (&br), 4); f.write (reinterpret_cast<const char*> (&align), 2);
        f.write (reinterpret_cast<const char*> (&bits), 2); f.write ("data", 4);
        f.write (reinterpret_cast<const char*> (&dataBytes), 4);
        for (uint32_t i = 0; i < n; ++i)
            for (float x : { l[i], r[i] })
            {
                const auto s = static_cast<int16_t> (std::lround (std::clamp (x, -1.0f, 1.0f) * 32767.0f));
                f.write (reinterpret_cast<const char*> (&s), 2);
            }
    }

    /** Tiny drum machine so the stutter can be heard against a grid. */
    std::vector<float> makeBeat (size_t n)
    {
        std::vector<float> b (n, 0.0f);
        uint64_t rng = 7;
        auto noise = [&] { rng = splitmix64 (rng); return static_cast<float> ((rng >> 11) * (2.0 / 9007199254740992.0) - 1.0); };
        auto hit = [&] (double beat, int len, const std::function<float (int)>& fn)
        {
            const auto start = static_cast<size_t> (beat * kBeat);
            for (int i = 0; i < len && start + static_cast<size_t> (i) < n; ++i)
                b[start + static_cast<size_t> (i)] += fn (i);
        };
        const double total = static_cast<double> (n) / kBeat;
        for (double beat = 0; beat < total; beat += 0.5)
        {
            hit (beat, 3000, [&] (int i) { return 0.06f * noise() * std::exp (-static_cast<float> (i) / 500.0f); });   // hats
            const double inBar = std::fmod (beat, 4.0);
            if (inBar == 0.0 || inBar == 2.5)
                hit (beat, 14000, [&] (int i)
                {
                    const double t = i / kSr;
                    const double ph = 2.0 * kPi * (45.0 * t + 60.0 * (1.0 - std::exp (-t * 30.0)) / 30.0);
                    return static_cast<float> (0.55 * std::sin (ph) * std::exp (-t * 7.0));
                });
            if (inBar == 1.0 || inBar == 3.0)
                hit (beat, 9000, [&] (int i) { return 0.22f * noise() * std::exp (-static_cast<float> (i) / 2500.0f); });
        }
        return b;
    }

    namespace rv = ocean::dsp::reverb;

    struct Scenario
    {
        std::string name;
        std::function<void (Params&)> setup;
        std::vector<std::pair<double, double>> gates;   // [onBeat, offBeat)
        std::function<void (rv::Params&)> reverse = nullptr;   // module B (nullptr = off)
        bool offlineSwell = false;                              // Capture-style swell placed before each line
    };
}

int main (int argc, char** argv)
{
    if (argc < 4) { std::fprintf (stderr, "usage: %s line1.wav line2.wav outdir\n", argv[0]); return 1; }

    const auto l1 = readWavMono16 (argv[1]);
    const auto l2 = readWavMono16 (argv[2]);
    const std::string outDir = argv[3];

    const auto total = static_cast<size_t> (16.5 * kBeat);
    std::vector<float> vocal (total, 0.0f);
    auto place = [&] (const std::vector<float>& line, double beat)
    {
        const auto start = static_cast<size_t> (beat * kBeat);
        for (size_t i = 0; i < line.size() && start + i < total; ++i) vocal[start + i] += 0.8f * line[i];
    };
    place (l1, 0.0); place (l2, 4.0); place (l1, 8.0); place (l2, 12.0);
    const bool noBeat = argc > 4 && std::string (argv[4]) == "--no-beat";
    const auto beat = noBeat ? std::vector<float> (total, 0.0f) : makeBeat (total);

    const std::vector<Scenario> scenarios {
        { "01_dry", [] (Params& p) { p.mix = 0.0f; }, {} },
        { "02_roll_8th_to_32nd_into_next_line", [] (Params& p)
          { p.source = SliceSource::BeforeTrigger; p.rampOn = true; p.rampStart = 1; p.rampEnd = 3; p.rampLenIndex = 2; },
          { { 1.5, 4.0 }, { 9.5, 12.0 } } },
        { "03_live_16th_stutter_on_first_word", [] (Params& p)
          { p.rateIndex = 2; p.source = SliceSource::FromTrigger; },
          { { 4.0, 4.75 }, { 12.0, 12.75 } } },
        { "04_pitch_riser_build", [] (Params& p)
          { p.rateIndex = 2; p.source = SliceSource::BeforeTrigger; p.pitchStep = 1.0f; p.fadeIn = 0.6f; p.hpHz = 250.0f; },
          { { 1.5, 4.0 }, { 9.5, 12.0 } } },
        { "05_triplet_pingpong_reverse", [] (Params& p)
          { p.rateIndex = 1; p.feel = Feel::Triplet; p.source = SliceSource::BeforeTrigger; p.panMode = PanMode::PingPong;
            p.panAmount = 0.9f; p.reverse = ReverseMode::Alternate; p.decayDb = -1.5f; },
          { { 1.5, 4.0 }, { 9.5, 12.0 } } },
        { "06_tape_drop_gated", [] (Params& p)
          { p.rateIndex = 2; p.source = SliceSource::BeforeTrigger; p.pitchStep = -1.5f; p.pitchGlide = true;
            p.gate = 0.55f; p.lpHz = 6000.0f; },
          { { 1.5, 4.0 }, { 9.5, 12.0 } } },
        { "07_pattern_steps_8_to_11", [] (Params& p)
          { p.trigger = TriggerMode::Pattern; p.rateIndex = 2; p.source = SliceSource::FromTrigger;
            for (size_t i = 0; i < kMaxSteps; ++i) { p.stepOn[i] = (i >= 7 && i <= 10); p.stepProb[i] = 1.0f; } },
          {} },
        { "08_auto_phrase_end", [] (Params& p)
          { p.trigger = TriggerMode::AutoPhraseEnd; p.rateIndex = 1; p.repeats = 4; p.decayDb = -3.0f;
            p.thresholdDb = -32.0f; p.autoHoldMs = 120.0f; p.quantizeIndex = 2; },
          {} },

        // ---- Module B: reverse reverb ---------------------------------------------------------
        { "09_swell_into_note_half", [] (Params& p) { p.mix = 0.0f; }, {},
          [] (rv::Params& r) { r.windowIndex = 2; } },
        { "10_swell_into_note_quarter_chopped_16th", [] (Params& p) { p.mix = 0.0f; }, {},
          [] (rv::Params& r) { r.windowIndex = 1; r.tremIndex = 2; r.mix = 0.8f; } },
        { "11_reversed_tail_zero_latency", [] (Params& p) { p.mix = 0.0f; }, {},
          [] (rv::Params& r) { r.mode = rv::Mode::ReversedTail; r.windowIndex = 2; r.mix = 0.8f; } },
        { "12_stutter_roll_into_reverse_swell", [] (Params& p)
          { p.source = SliceSource::BeforeTrigger; p.rampOn = true; p.rampStart = 1; p.rampEnd = 3; p.rampLenIndex = 2; },
          { { 1.5, 4.0 }, { 9.5, 12.0 } },
          [] (rv::Params& r) { r.windowIndex = 1; r.mix = 0.5f; } },
        { "13_capture_swell_before_each_line", [] (Params& p) { p.mix = 0.0f; }, {}, nullptr, true },
        { "14_swell_always_reverse_wash", [] (Params& p) { p.mix = 0.0f; }, {},
          [] (rv::Params& r) { r.windowIndex = 1; r.swellOn = rv::SwellOn::Always; r.mix = 0.5f; } },
    };

    for (const auto& sc : scenarios)
    {
        Params p;
        p.quantizeIndex = 2;
        sc.setup (p);

        StutterProcessor proc;
        proc.setParams (p);
        proc.prepare (kSr);

        rv::Params rp;
        if (sc.reverse) sc.reverse (rp);
        rv::ReverseReverb rr;
        rr.setParams (rp);
        rr.prepare (kSr);
        const int lat = sc.reverse ? rv::ReverseReverb::latencyFor (rp, kSr, kBpm) : 0;

        std::vector<float> outL (total + static_cast<size_t> (lat)), outR (total + static_cast<size_t> (lat));
        const int block = 256;
        std::vector<float> bl (block), br (block);
        const size_t runLen = total + static_cast<size_t> (lat);   // run on through the latency, then shift back (PDC)
        for (size_t pos = 0; pos < runLen; pos += block)
        {
            const int n = static_cast<int> (std::min<size_t> (block, runLen - pos));
            for (int i = 0; i < n; ++i)
            {
                const size_t k = pos + static_cast<size_t> (i);
                bl[static_cast<size_t> (i)] = br[static_cast<size_t> (i)] = k < total ? vocal[k] : 0.0f;
            }

            TransportInfo t;
            t.bpm = kBpm; t.hasTempo = true; t.isPlaying = true; t.hasPpq = true;
            t.ppq = static_cast<double> (pos) / kBeat;

            bool gate = false;
            for (auto& g : sc.gates)
                if (t.ppq >= g.first - 0.01 && t.ppq < g.second) gate = true;

            float* ch[2] { bl.data(), br.data() };
            proc.process (ch, 2, n, t, gate);
            if (sc.reverse) rr.process (ch, nullptr, 2, n, t);
            for (int i = 0; i < n; ++i)
            {
                outL[pos + static_cast<size_t> (i)] = bl[static_cast<size_t> (i)];
                outR[pos + static_cast<size_t> (i)] = br[static_cast<size_t> (i)];
            }
        }

        // Latency compensation (what the DAW does), then the beat underneath
        std::vector<float> finL (total), finR (total);
        for (size_t k = 0; k < total; ++k)
        {
            finL[k] = outL[k + static_cast<size_t> (lat)] + beat[k];
            finR[k] = outR[k + static_cast<size_t> (lat)] + beat[k];
        }

        // Capture-style: render a swell from each line and drop it one window before the line
        if (sc.offlineSwell)
        {
            rv::Params sp;
            sp.windowIndex = 2;
            for (double lineBeat : { 0.0, 4.0, 8.0, 12.0 })
            {
                const auto& line = (static_cast<int> (lineBeat) / 4) % 2 == 0 ? l1 : l2;
                auto sw = rv::ReverseReverb::renderOfflineSwell (line.data(), line.data(), static_cast<int64_t> (line.size()), kSr, kBpm, sp);
                if (sw.left.empty()) continue;
                const double wordAt = lineBeat * kBeat + static_cast<double> (sw.onsetSample);
                const auto startAt = static_cast<int64_t> (wordAt) - sw.swellSamples;
                for (size_t i = 0; i < sw.left.size(); ++i)
                {
                    const int64_t k = startAt + static_cast<int64_t> (i);
                    if (k < 0 || k >= static_cast<int64_t> (total)) continue;
                    finL[static_cast<size_t> (k)] += 0.8f * sw.left[i];
                    finR[static_cast<size_t> (k)] += 0.8f * sw.right[i];
                }
            }
        }

        writeWavStereo16 (outDir + "/" + sc.name + ".wav", finL, finR);
        std::printf ("wrote %s\n", sc.name.c_str());
    }
    return 0;
}
