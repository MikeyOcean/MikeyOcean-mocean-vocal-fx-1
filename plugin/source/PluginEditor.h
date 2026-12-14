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
    inline const juce::Colour accent       { 0xff19c3b5 };   // ocean teal
    inline const juce::Colour accentBright { 0xff5ef2e4 };   // water surface
    inline const juce::Colour accentDeep   { 0xff0a5f6e };   // deep water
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
    struct Ripple { float age = 0.0f; };
    juce::RangedAudioParameter& hold;
    MoceanVocalFXProcessor::UiStatus& status;
    bool pressed = false, lit = false;
    float phase = 0.0f;
    int lastRepeat = -1;
    std::vector<Ripple> ripples;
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
/** Big pill of 2-4 choices bound to a choice parameter (Simple view: RATE, LENGTH). */
class SegmentedChoice final : public juce::Component, public juce::SettableTooltipClient
{
public:
    SegmentedChoice (juce::RangedAudioParameter&, std::vector<std::pair<int, juce::String>> options);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    std::vector<std::pair<int, juce::String>> options;
    juce::ParameterAttachment attachment;
    int current = -1;
};

/** A switch that sets a choice parameter to `onIndex` when on and `offIndex` when off (Simple view: AUTO, NO LATENCY). */
class ChoiceToggle final : public juce::ToggleButton
{
public:
    ChoiceToggle (juce::RangedAudioParameter&, const juce::String& text, int onIndex, int offIndex);

private:
    juce::ParameterAttachment attachment;
    int onIndex, offIndex;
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
        ~LookAndFeel() override;
        juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
        juce::Typeface::Ptr regular, semibold;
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

    /** Animates the water in knobs after their value changes. */
    struct WaterAnimator final : juce::Timer
    {
        void stir (juce::Slider&);
        void timerCallback() override;
        juce::Array<juce::Slider*> knobs;
    };

    MoceanVocalFXProcessor& processor;
    juce::SharedResourcePointer<LookAndFeel> lnf;   // shared by all open editors; also the default look (fonts)
    WaterAnimator water;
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

    // ---- Simple view ------------------------------------------------------------------------------
    bool isAdvanced() const;
    void setAdvanced (bool);
    void updateViewVisibility();
    void layoutSimple (float s);
    juce::Slider& makeBigKnob (const juce::String& id, const juce::String& tip);

    juce::TextButton simpleTab { "SIMPLE" }, advancedTab { "ADVANCED" };
    std::vector<std::unique_ptr<juce::Slider>> bigKnobs;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> bigKnobAtts;
    juce::Slider* stutterKnob = nullptr;
    juce::Slider* swellKnob = nullptr;
    std::unique_ptr<SegmentedChoice> rateChoice, lengthChoice;
    std::unique_ptr<ChoiceToggle> autoToggle, noLatencyToggle;
    juce::ToggleButton simpleLatch { "LATCH" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> simpleLatchAtt;
    juce::Rectangle<float> simpleTextA, simpleTextB, bigLabelA, bigLabelB, rateLabel, lengthLabel;

    juce::Rectangle<float> sectionA, sectionB, statusArea;
    juce::String statusText;
    std::vector<std::pair<juce::String, juce::Rectangle<float>>> headings, headingsB;
    juce::Rectangle<float> latencyArea;
    juce::String latencyText;
    float swellLevel = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MoceanVocalFXEditor)
};
