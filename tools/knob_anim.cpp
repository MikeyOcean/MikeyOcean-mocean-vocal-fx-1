// Renders frames of the SWELL knob being turned (water slosh check). Usage: plugin_knob_anim <outdir>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

using namespace juce;

int main (int argc, char** argv)
{
    if (argc < 2) return 1;
    ScopedJuceInitialiser_GUI init;
    std::unique_ptr<AudioProcessor> base (createPluginFilter());
    auto* proc = dynamic_cast<MoceanVocalFXProcessor*> (base.get());
    proc->setPlayConfigDetails (2, 2, 48000.0, 512);
    proc->prepareToPlay (48000.0, 512);
    std::unique_ptr<AudioProcessorEditor> editor (proc->createEditorAndMakeActive());

    // The biggest rotary slider on the right half = the SWELL knob in Simple view.
    Slider* knob = nullptr;
    for (auto* c : editor->getChildren())
        if (auto* sl = dynamic_cast<Slider*> (c))
            if (sl->isVisible() && sl->getX() > editor->getWidth() / 2 && (knob == nullptr || sl->getWidth() > knob->getWidth()))
                knob = sl;
    if (knob == nullptr) return 2;

    auto& p = knob->getProperties();
    float agit = 0, tilt = 0, phase = 0;
    const File dir (argv[1]);
    dir.createDirectory();
    for (int f = 0; f < 90; ++f)
    {
        // turn the knob up (frames 5-25), then down a bit (45-55), like a user would
        float target = -1.0f;
        if (f >= 5 && f < 25)  target = 0.25f + 0.55f * (float) (f - 5) / 20.0f;
        if (f >= 45 && f < 55) target = 0.80f - 0.25f * (float) (f - 45) / 10.0f;
        if (target >= 0.0f)
        {
            const float last = (float) knob->valueToProportionOfLength (knob->getValue());
            knob->setValue (knob->proportionOfLengthToValue (target), sendNotificationSync);
            const float delta = target - last;
            agit = jmin (1.0f, agit + 0.22f + 3.0f * std::abs (delta));
            tilt = jlimit (-1.0f, 1.0f, tilt + (delta > 0 ? 0.6f : -0.6f));
        }
        // same per-frame update as the editor's WaterAnimator (60 fps)
        agit *= 0.955f; tilt *= 0.92f; phase += 0.10f + 0.32f * agit;
        p.set ("agit", agit); p.set ("tilt", tilt); p.set ("phase", phase);

        auto img = knob->createComponentSnapshot (knob->getLocalBounds(), true, 1.0f);
        PNGImageFormat png;
        const auto out = dir.getChildFile (String::formatted ("f%03d.png", f));
        out.deleteFile();
        FileOutputStream os { out };
        png.writeImageToStream (img, os);
    }
    editor.reset();
    return 0;
}
