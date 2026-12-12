#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace Theme
{
    inline const juce::Colour background { 0xff0b1117 };
    inline const juce::Colour panel      { 0xff121c24 };
    inline const juce::Colour outline    { 0xff1f2e3a };
    inline const juce::Colour accent     { 0xff19c3b5 };   // ocean teal
    inline const juce::Colour accent2    { 0xffff6f61 };   // coral (active stutter)
    inline const juce::Colour text       { 0xffe6f1f3 };
    inline const juce::Colour textDim    { 0xff7d9199 };
}

class MoceanVocalFXEditor final : public juce::AudioProcessorEditor
{
public:
    explicit MoceanVocalFXEditor (MoceanVocalFXProcessor&);
    ~MoceanVocalFXEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseWidth  = 900;
    static constexpr int baseHeight = 540;

private:
    struct LookAndFeel final : juce::LookAndFeel_V4
    {
        LookAndFeel();
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                               float start, float end, juce::Slider&) override;
    };

    MoceanVocalFXProcessor& processor;
    LookAndFeel lnf;

    juce::Slider inGainKnob, outGainKnob;
    juce::Label  inGainLabel, outGainLabel;
    juce::ToggleButton aOnButton { "STUTTER" }, bOnButton { "REVERSE REVERB" };

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAttachment> inGainAtt, outGainAtt;
    std::unique_ptr<ButtonAttachment> aOnAtt, bOnAtt;

    juce::Rectangle<float> sectionA, sectionB;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MoceanVocalFXEditor)
};
