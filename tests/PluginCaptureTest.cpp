// Integration test: drives the real plugin processor (no host) through
// record -> play through FX (with the stutter held) -> export dry + FX WAVs.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"

#include <cmath>
#include <cstdio>

using namespace juce;

static int fail (const char* msg) { std::printf ("FAIL: %s\n", msg); return 1; }

int main()
{
    ScopedJuceInitialiser_GUI init;
    constexpr double sr = 48000.0;
    constexpr int block = 480;

    std::unique_ptr<AudioProcessor> base (createPluginFilter());
    auto* proc = dynamic_cast<MoceanVocalFXProcessor*> (base.get());
    if (proc == nullptr) return fail ("processor type");

    // Reverse reverb in Swell mode, but silent (mix 0) so the print can be compared exactly with the take.
    proc->apvts.getParameter (ParamIDs::bMix)->setValueNotifyingHost (0.0f);

    proc->setPlayConfigDetails (2, 2, sr, block);
    proc->prepareToPlay (sr, block);
    auto& rec = proc->getRecorder();

    // Latency: Swell mode, 1/2 note window at the default 120 BPM -> 2 x 48000 + 12000
    std::printf ("reported latency: %d samples\n", proc->getLatencySamples());
    if (proc->getLatencySamples() != 108000) return fail ("latency should be 108000 samples");

    AudioBuffer<float> buf (2, block);
    MidiBuffer midi;
    int64_t n = 0;
    auto runBlocks = [&] (int count, bool sine)
    {
        for (int b = 0; b < count; ++b)
        {
            for (int i = 0; i < block; ++i, ++n)
            {
                const float v = sine ? 0.4f * (float) std::sin (2.0 * MathConstants<double>::pi * 220.0 * (double) n / sr) : 0.0f;
                buf.setSample (0, i, v);
                buf.setSample (1, i, v);
            }
            proc->processBlock (buf, midi);
        }
    };

    // 1) record 1 s
    rec.requestRecord();
    runBlocks (100, true);
    rec.requestStop();
    runBlocks (1, false);
    if (rec.takeLength() != 48000) { std::printf ("take length %lld\n", (long long) rec.takeLength()); return fail ("take length"); }

    // 2) play through FX once (no loop), holding the stutter for the middle part
    rec.setLoop (false);
    rec.requestPlay();
    auto* hold = proc->apvts.getParameter (ParamIDs::aHold);
    runBlocks (30, false);
    hold->setValueNotifyingHost (1.0f);
    runBlocks (40, false);
    hold->setValueNotifyingHost (0.0f);
    runBlocks (40 + 108000 / block + 2, false);   // runs past the end + the latency tail -> idle
    if (rec.state() != ocean::dsp::capture::TakeRecorder::State::Idle) return fail ("should be idle after playback");
    if (rec.printLength() != 48000) { std::printf ("print length %lld\n", (long long) rec.printLength()); return fail ("print length"); }

    // FX print must differ from the dry take while the stutter was held, and match it before.
    double diffBefore = 0.0, diffDuring = 0.0;
    for (int i = 1000; i < 13000; ++i)  diffBefore += std::abs (rec.print (0)[(size_t) i] - rec.take (0)[(size_t) i]);
    for (int i = 20000; i < 30000; ++i) diffDuring += std::abs (rec.print (0)[(size_t) i] - rec.take (0)[(size_t) i]);
    std::printf ("mean |fx - dry| before stutter: %.6f, during stutter: %.6f\n", diffBefore / 12000.0, diffDuring / 10000.0);
    if (diffBefore / 12000.0 > 1e-4) return fail ("print should equal the take before the stutter");
    if (diffDuring / 10000.0 < 1e-3) return fail ("print should differ while the stutter is held");

    // 3) export both
    const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("mvfx_capture_test");
    dir.deleteRecursively();
    for (bool fx : { true, false })
    {
        const auto f = dir.getChildFile (fx ? "fx.wav" : "dry.wav");
        const auto r = proc->exportTake (fx, f);
        if (r.failed()) { std::printf ("%s\n", r.getErrorMessage().toRawUTF8()); return fail ("export"); }
        WavAudioFormat wav;
        std::unique_ptr<AudioFormatReader> reader (wav.createReaderFor (f.createInputStream().release(), true));
        if (reader == nullptr || reader->lengthInSamples != 48000 || reader->numChannels != 2 || reader->bitsPerSample != 24)
            return fail ("exported wav format");
        std::printf ("exported %s: %lld samples, %d ch, %d-bit\n", f.getFileName().toRawUTF8(),
                     (long long) reader->lengthInSamples, (int) reader->numChannels, (int) reader->bitsPerSample);
    }

    // 4) export refused while recording
    rec.requestRecord();
    runBlocks (1, true);
    if (proc->exportTake (false, dir.getChildFile ("x.wav")).wasOk()) return fail ("export must fail while recording");

    proc->releaseResources();
    // 5) reverse swell export from the take
    rec.requestStop();
    runBlocks (1, false);
    {
        const auto f = dir.getChildFile ("swell.wav");
        String info;
        const auto r = proc->exportSwell (f, info);
        if (r.failed()) { std::printf ("%s\n", r.getErrorMessage().toRawUTF8()); return fail ("swell export"); }
        WavAudioFormat wav;
        std::unique_ptr<AudioFormatReader> reader (wav.createReaderFor (f.createInputStream().release(), true));
        if (reader == nullptr || reader->lengthInSamples < 48000) return fail ("swell wav");
        std::printf ("exported swell: %lld samples. %s\n", (long long) reader->lengthInSamples, info.toRawUTF8());
    }

    std::printf ("PASS: latency, capture record / play-through-FX (latency-aligned) / export dry, FX and swell\n");
    return 0;
}
