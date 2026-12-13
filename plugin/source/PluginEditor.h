#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class CapturePanel;
class ScopeView;

namespace Theme
{
    inline const juce::Colour background { 0xff0b1117 };
    inline const juce::Colour panel      { 0xff121c24 };
    inline const juce::Colour panelHi    { 0xff182630 };
    inline const juce::Colour outline    { 0xff1f2e3a };
    inline const juce::Colour accent     { 0xff19c3b5 };   // ocean teal
    inline const juce::Colour accent2    { 0xffff6f61 };   // coral (active stutter)
    inline const juce::Colour text       { 0xffe6f1f3 };
    inline const juce::Colour textDim    { 0xff7d9199 };
}

//==============================================================================
/** Big momentary STUTTER pad. Press = hold parameter on (automation gesture), release = off. */
class StutterPad final : public juce::Component, public juce::SettableTooltipClient
{
public:
    StutterPad (juce::RangedAudioParameter& holdParam, MoceanVocalFXProcessor::UiStatus& status);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void refresh();

private:
    juce::RangedAudioParameter& hold;
    MoceanVocalFXProcessor::UiStatus& status;
    bool pressed = false, lit = false;
};

//==============================================================================
/** 8/16-step pattern editor: click a step to toggle it; drag up/down on a step to set its chance. */
class StepSequencer final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit StepSequencer (juce::AudioProcessorValueTreeState&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void setPlayingStep (int s) { if (s != playing) { playing = s; repaint(); } }

private:
    int stepAt (juce::Point<float>) const;
    int numSteps() const;
    juce::Rectangle<float> cellBounds (int i) const;

    juce::AudioProcessorValueTreeState& apvts;
    std::array<juce::RangedAudioParameter*, 16> onParams {}, probParams {};
    juce::RangedAudioParameter* stepsParam = nullptr;
    int dragStep = -1, playing = -1;
    bool dragged = false;
    float dragStartProb = 1.0f;
};

//==============================================================================
class MoceanVocalFXEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MoceanVocalFXEditor (MoceanVocalFXProcessor&);
    ~MoceanVocalFXEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseWidth  = 1120;
    static constexpr int baseHeight = 940;

private:
    void timerCallback() override;

    struct LookAndFeel final : juce::LookAndFeel_V4
    {
        LookAndFeel();
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                               float start, float end, juce::Slider&) override;
        void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    };

    /** A labelled control bound to one parameter. */
    struct Cell
    {
        juce::String id;
        std::unique_ptr<juce::Label> label;
        std::unique_ptr<juce::Component> control;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   sliderAtt;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAtt;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>   buttonAtt;
    };

    Cell& addKnob   (const juce::String& id, const juce::String& name, const juce::String& tip);
    Cell& addCombo  (const juce::String& id, const juce::String& name, const juce::String& tip);
    Cell& addToggle (const juce::String& id, const juce::String& name, const juce::String& tip);
    Cell& addNumber (const juce::String& id, const juce::String& name, const juce::String& tip);
    Cell* find (const juce::String& id);
    void layoutRow (juce::Rectangle<float> row, const juce::StringArray& ids, float scale);

    MoceanVocalFXProcessor& processor;
    LookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 500 };

    std::vector<std::unique_ptr<Cell>> cells;
    StutterPad pad;
    StepSequencer sequencer;
    std::unique_ptr<CapturePanel> capture;
    std::unique_ptr<ScopeView> scope;

    // header: logo + presets
    juce::Image logo;
    juce::Rectangle<float> logoArea, titleArea;
    juce::ComboBox presetBox;
    juce::TextButton prevPreset { "<" }, nextPreset { ">" }, savePreset { "SAVE" }, deletePreset { "DELETE" };
    juce::String shownPreset;
    void refreshPresetList();
    void stepPreset (int delta);
    void askSavePreset();
    void askDeletePreset();
    juce::ScopedMessageBox deleteBox;

    juce::Rectangle<float> sectionA, sectionB, statusArea;
    juce::String statusText;
    std::vector<std::pair<juce::String, juce::Rectangle<float>>> headings, headingsB;
    juce::Rectangle<float> latencyArea;
    juce::String latencyText;
    float swellLevel = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MoceanVocalFXEditor)
};
