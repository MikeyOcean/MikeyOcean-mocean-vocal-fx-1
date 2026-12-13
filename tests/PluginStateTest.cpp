// Integration test: state save/restore of every parameter, factory + user presets, and random automation.
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

#include <cmath>
#include <cstdio>

using namespace juce;

static int fail (const String& msg) { std::printf ("FAIL: %s\n", msg.toRawUTF8()); return 1; }

static std::unique_ptr<MoceanVocalFXProcessor> makeProcessor()
{
    std::unique_ptr<AudioProcessor> base (createPluginFilter());
    return std::unique_ptr<MoceanVocalFXProcessor> (dynamic_cast<MoceanVocalFXProcessor*> (base.release()));
}

static bool renderIsClean (MoceanVocalFXProcessor& p, int blocks, Random& rnd, bool automate)
{
    AudioBuffer<float> buf (2, 512);
    MidiBuffer midi;
    auto params = p.getParameters();
    for (int b = 0; b < blocks; ++b)
    {
        if (automate)
            for (int k = 0; k < 6; ++k)
                if (auto* prm = params[rnd.nextInt (params.size())])
                    prm->setValueNotifyingHost (rnd.nextFloat());
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
                buf.setSample (ch, i, (rnd.nextFloat() * 2.0f - 1.0f) * 0.5f);
        p.processBlock (buf, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
            {
                const float v = buf.getSample (ch, i);
                if (! std::isfinite (v) || std::abs (v) > 64.0f) return false;
            }
    }
    return true;
}

int main()
{
    ScopedJuceInitialiser_GUI init;
    Random rnd (1234);

    // 1) every parameter survives save -> restore
    auto a = makeProcessor();
    a->setPlayConfigDetails (2, 2, 48000.0, 512);
    a->prepareToPlay (48000.0, 512);
    for (auto* prm : a->getParameters())
        prm->setValueNotifyingHost (rnd.nextFloat());
    a->presets.setCurrentName ("Session Sound");
    MemoryBlock state;
    a->getStateInformation (state);

    auto b = makeProcessor();
    // Like pluginval: b starts from different random values, then restores.
    for (auto* prm : b->getParameters())
        prm->setValueNotifyingHost (rnd.nextFloat());
    b->setStateInformation (state.getData(), (int) state.getSize());
    int checked = 0;
    for (int i = 0; i < a->getParameters().size(); ++i)
    {
        auto* pa = dynamic_cast<RangedAudioParameter*> (a->getParameters()[i]);
        auto* pb = dynamic_cast<RangedAudioParameter*> (b->getParameters()[i]);
        if (pa == nullptr || pb == nullptr) return fail ("parameter type");
        // Compare what the parameter means (on/off and choice parameters keep the raw value they were set to,
        // but save and behave as their snapped value), i.e. the value as the host displays it.
        if (pa->getCurrentValueAsText() != pb->getCurrentValueAsText())
            return fail ("state recall mismatch for " + pa->getParameterID() + ": " + pa->getCurrentValueAsText()
                         + " vs " + pb->getCurrentValueAsText());
        // And the exact saved (snapped) value, as hosts and pluginval check it.
        const float saved = pa->convertTo0to1 (pa->convertFrom0to1 (pa->getValue()));
        if (std::abs (pb->getValue() - saved) > 1e-3f)
            return fail ("raw value not restored for " + pa->getParameterID() + ": " + String (pb->getValue()) + " vs " + String (saved));
        ++checked;
    }
    if (b->presets.currentName() != "Session Sound") return fail ("preset name not recalled");
    std::printf ("state recall: %d parameters + preset name restored exactly\n", checked);

    // 2) factory presets: count, names, values applied, and clean audio for each
    auto c = makeProcessor();
    c->setPlayConfigDetails (2, 2, 48000.0, 512);
    c->prepareToPlay (48000.0, 512);
    std::printf ("factory presets (%d):", c->getNumPrograms());
    if (c->getNumPrograms() < 11) return fail ("need at least 10 presets plus Init");
    for (int i = 0; i < c->getNumPrograms(); ++i)
    {
        c->setCurrentProgram (i);
        if (c->presets.currentName() != c->getProgramName (i)) return fail ("program name");
        if (! renderIsClean (*c, 40, rnd, false)) return fail ("preset " + c->getProgramName (i) + " produced bad audio");
        std::printf (" [%s]", c->getProgramName (i).toRawUTF8());
    }
    std::printf ("\n");
    c->setCurrentProgram (3);   // Trap Triplet Chop -> feel = triplet
    if (std::lround (c->apvts.getRawParameterValue (ParamIDs::aFeel)->load()) != 1) return fail ("preset value not applied");
    c->setCurrentProgram (0);   // Init resets it
    if (std::lround (c->apvts.getRawParameterValue (ParamIDs::aFeel)->load()) != 0) return fail ("Init should reset");

    // 3) user preset round trip
    const String name = "__mvfx_test_preset__";
    c->setCurrentProgram (10);
    const float sizeBefore = c->apvts.getRawParameterValue (ParamIDs::bSize)->load();
    if (c->presets.saveUser (name).failed()) return fail ("save user preset");
    c->setCurrentProgram (0);
    if (! c->presets.loadUser (name)) return fail ("load user preset");
    if (std::abs (c->apvts.getRawParameterValue (ParamIDs::bSize)->load() - sizeBefore) > 1e-4f) return fail ("user preset value");
    if (! c->presets.userPresetNames().contains (name)) return fail ("user preset listed");
    if (c->presets.deleteUser (name).failed()) return fail ("delete user preset");
    std::printf ("user preset: save / list / load / delete OK (%s)\n", PresetManager::userFolder().getFullPathName().toRawUTF8());

    // 4) random automation of every parameter while processing
    if (! renderIsClean (*c, 600, rnd, true)) return fail ("automation produced bad audio");
    std::printf ("automation fuzz: 600 blocks with random parameter changes, output finite and bounded\n");

    std::printf ("PASS: state recall, presets, automation\n");
    return 0;
}
