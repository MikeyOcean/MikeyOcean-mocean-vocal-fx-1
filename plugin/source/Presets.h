#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/**
    Factory + user presets.

    - Factory presets are defined in code (Presets.cpp) as parameter values in plain units, applied on top
      of the defaults, so adding a parameter later never breaks them.
    - User presets are XML files (*.mvfxpreset) in
      <user app data>/Mikey Ocean/Mocean Vocal FX 1/Presets.
    - The current preset name is stored in the plugin state ("presetName"), so sessions recall it.

    Message thread only.
*/
class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState&);

    int numFactory() const;
    juce::String factoryName (int index) const;
    void loadFactory (int index);

    juce::StringArray userPresetNames() const;
    bool loadUser (const juce::String& name);
    juce::Result saveUser (const juce::String& name);
    juce::Result deleteUser (const juce::String& name);

    juce::String currentName() const;
    void setCurrentName (const juce::String&);

    static juce::File userFolder();
    static constexpr const char* kExtension = ".mvfxpreset";

private:
    void resetToDefaults();
    void setPlain (const juce::String& id, float value);

    juce::AudioProcessorValueTreeState& apvts;
};
