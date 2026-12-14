// CPU profile of the full plugin (both modules, every factory preset). Usage: plugin_cpu_profile
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include <chrono>

using namespace juce;

struct Head final : AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (true); return p;
    }
};

int main()
{
    ScopedJuceInitialiser_GUI init;
    std::printf ("| Preset | SR | Buffer | Avg CPU (1 core) | Worst block / budget |\n|---|---|---|---|---|\n");
    double worstAvg = 0.0, worstPeak = 0.0;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int bs : { 128, 512 })
        {
            std::unique_ptr<AudioProcessor> base (createPluginFilter());
            auto* p = dynamic_cast<MoceanVocalFXProcessor*> (base.get());
            Head head;
            p->setPlayHead (&head);
            p->setPlayConfigDetails (2, 2, sr, bs);
            for (int preset = 0; preset < p->getNumPrograms(); ++preset)
            {
                p->setCurrentProgram (preset);
                p->prepareToPlay (sr, bs);
                AudioBuffer<float> buf (2, bs);
                MidiBuffer midi;
                auto* hold = p->apvts.getParameter (ParamIDs::aHold);
                Random rnd (7);
                const int blocks = (int) (20.0 * sr / bs);   // 20 s of audio
                double total = 0.0, worst = 0.0;
                for (int b = 0; b < blocks; ++b)
                {
                    head.ppq = (double) b * bs / sr * head.bpm / 60.0;
                    const double beatInBar = std::fmod (head.ppq, 4.0);
                    hold->setValueNotifyingHost (beatInBar >= 2.0 && beatInBar < 4.0 ? 1.0f : 0.0f);   // stutter half the time
                    for (int ch = 0; ch < 2; ++ch)
                        for (int i = 0; i < bs; ++i)   // "vocal": noisy tone with phrase gaps
                        {
                            const double t = (double) (b * bs + i) / sr;
                            const bool sing = std::fmod (t, 2.0) < 1.4;
                            buf.setSample (ch, i, sing ? (float) (0.3 * std::sin (2 * MathConstants<double>::pi * 220 * t) + 0.05 * (rnd.nextFloat() - 0.5)) : 0.0f);
                        }
                    const auto t0 = std::chrono::steady_clock::now();
                    p->processBlock (buf, midi);
                    const double dt = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
                    total += dt;
                    worst = jmax (worst, dt);
                }
                const double audioSecs = (double) blocks * bs / sr;
                const double avg = 100.0 * total / audioSecs;
                const double peak = 100.0 * worst / ((double) bs / sr);
                worstAvg = jmax (worstAvg, avg);
                worstPeak = jmax (worstPeak, peak);
                if (preset == 0 || preset == 1 || preset == 8 || preset == 10 || preset == 12)
                    std::printf ("| %s | %.1f kHz | %d | %.2f %% | %.1f %% |\n", p->getProgramName (preset).toRawUTF8(), sr / 1000.0, bs, avg, peak);
            }
        }
    std::printf ("\nWorst average across all 13 presets x 3 rates x 2 buffers: %.2f %% of one core; worst single block: %.1f %% of its time budget\n", worstAvg, worstPeak);
    return 0;
}
