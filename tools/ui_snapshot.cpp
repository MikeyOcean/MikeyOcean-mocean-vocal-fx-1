// Renders the plugin UI to a PNG after playing audio through it (headless check of the live display).
// Usage: plugin_ui_snapshot <vocal.wav> <out.png> [advanced]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"
#include "ScopeView.h"

using namespace juce;

struct FakePlayHead final : AudioPlayHead
{
    double bpm = 90.0, ppq = 0.0;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        p.setIsPlaying (true);
        return p;
    }
};

int main (int argc, char** argv)
{
    if (argc < 3) return 1;
    ScopedJuceInitialiser_GUI init;
    const double sr = 48000.0;
    const int block = 512;

    WavAudioFormat wav;
    std::unique_ptr<AudioFormatReader> reader (wav.createReaderFor (File (argv[1]).createInputStream().release(), true));
    if (reader == nullptr) return 2;
    AudioBuffer<float> vocal (1, (int) reader->lengthInSamples);
    reader->read (&vocal, 0, vocal.getNumSamples(), 0, true, false);

    std::unique_ptr<AudioProcessor> base (createPluginFilter());
    auto* proc = dynamic_cast<MoceanVocalFXProcessor*> (base.get());
    FakePlayHead head;
    proc->setPlayHead (&head);
    proc->setPlayConfigDetails (2, 2, sr, block);
    proc->setCurrentProgram (12);   // Stutter Into Swell
    proc->prepareToPlay (sr, block);

    if (argc > 3 && String (argv[3]) == "advanced")
        proc->apvts.state.setProperty ("uiAdvanced", true, nullptr);
    std::unique_ptr<AudioProcessorEditor> editor (proc->createEditorAndMakeActive());
    editor->setSize (1120, 940);

    // 6 s: vocal line on beats 0 and 4 (90 BPM), stutter held on beats 2..4
    const double beat = sr * 60.0 / 90.0;
    AudioBuffer<float> buf (2, block);
    MidiBuffer midi;
    auto* hold = proc->apvts.getParameter (ParamIDs::aHold);
    for (int64_t pos = 0; pos < (int64_t) (9.0 * beat); pos += block)
    {
        head.ppq = (double) pos / beat;
        hold->setValueNotifyingHost (head.ppq >= 1.5 && head.ppq < 3.5 ? 1.0f : 0.0f);
        for (int i = 0; i < block; ++i)
        {
            const int64_t n = pos + i;
            float v = 0.0f;
            for (double lineBeat : { 0.0, 4.0 })
            {
                const int64_t k = n - (int64_t) (lineBeat * beat);
                if (k >= 0 && k < vocal.getNumSamples()) v += 0.8f * vocal.getSample (0, (int) k);
            }
            buf.setSample (0, i, v);
            buf.setSample (1, i, v);
        }
        proc->processBlock (buf, midi);
    }
    for (auto* c : editor->getChildren())
        if (auto* sv = dynamic_cast<ScopeView*> (c)) sv->pull();

    auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    PNGImageFormat png;
    const File outFile (argv[2]);
    outFile.deleteFile();
    FileOutputStream out { outFile };
    png.writeImageToStream (img, out);
    std::printf ("wrote %s\n", argv[2]);
    editor.reset();
    return 0;
}
