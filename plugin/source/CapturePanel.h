#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

/**
    CAPTURE strip: record a vocal take into the plugin, play it back through the effects
    (perform the stutter live while it plays), then save or drag the processed result into the DAW.
*/
class CapturePanel final : public juce::Component, private juce::Timer
{
public:
    explicit CapturePanel (MoceanVocalFXProcessor&);
    ~CapturePanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void setScale (float s) { scale = s; resized(); }

private:
    void timerCallback() override;
    void updateButtons();
    void saveAs (bool fx);
    juce::File writeForDrag (bool fx);
    void showMessage (const juce::String& m, bool error = false);

    /** Drag this tile out of the plugin and drop it on a DAW track (writes the WAV first). */
    struct DragTile final : juce::Component, juce::SettableTooltipClient
    {
        DragTile (CapturePanel& o, bool isFx);
        void paint (juce::Graphics&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        CapturePanel& owner;
        bool fx;
        bool dragging = false;
    };

    struct Waveform final : juce::Component, juce::SettableTooltipClient
    {
        explicit Waveform (ocean::dsp::capture::TakeRecorder& r) : rec (r) {}
        void paint (juce::Graphics&) override;
        ocean::dsp::capture::TakeRecorder& rec;
    };

    MoceanVocalFXProcessor& processor;
    ocean::dsp::capture::TakeRecorder& rec;
    float scale = 1.0f;

    juce::TextButton recButton { "REC" }, stopButton { "STOP" }, playButton { "PLAY FX" }, clearButton { "CLEAR" };
    juce::ToggleButton loopButton { "LOOP" };
    juce::TextButton saveFxButton { "SAVE FX..." }, saveDryButton { "SAVE DRY..." };
    DragTile dragFx { *this, true }, dragDry { *this, false };
    Waveform waveform { rec };
    juce::Slider bpmSlider { juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft };
    juce::Label bpmLabel { {}, "TEMPO" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> bpmAtt;

    juce::String message;
    bool messageIsError = false;
    int messageTicks = 0;
    juce::Rectangle<float> titleArea, statusArea;
    std::unique_ptr<juce::FileChooser> chooser;
    int lastState = -1;
};
