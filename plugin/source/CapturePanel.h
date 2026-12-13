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
    enum class Kind { Fx, Dry, Swell };
    void saveAs (Kind);
    juce::File writeFile (Kind, const juce::File& dest);
    void showMessage (const juce::String& m, bool error = false);

    /** Drag this tile out of the plugin and drop it on a DAW track (writes the WAV first). */
    struct DragTile final : juce::Component, juce::SettableTooltipClient
    {
        DragTile (CapturePanel& o, Kind k);
        void paint (juce::Graphics&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        CapturePanel& owner;
        Kind kind;
        bool dragging = false;
    };

    struct Waveform final : juce::Component, juce::SettableTooltipClient
    {
        explicit Waveform (ocean::dsp::capture::TakeRecorder& r) : rec (r) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        int64_t shownSamples() const;
        ocean::dsp::capture::TakeRecorder& rec;
        int64_t swellMarker = -1;   // take position the swell's word search starts from (-1 = first word)
    };

    MoceanVocalFXProcessor& processor;
    ocean::dsp::capture::TakeRecorder& rec;
    float scale = 1.0f;

    juce::TextButton recButton { "REC" }, stopButton { "STOP" }, playButton { "PLAY FX" }, clearButton { "CLEAR" };
    juce::ToggleButton loopButton { "LOOP" };
    juce::TextButton saveFxButton { "SAVE FX..." }, saveDryButton { "SAVE DRY..." }, saveSwellButton { "SAVE SWELL..." };
    DragTile dragFx { *this, Kind::Fx }, dragDry { *this, Kind::Dry }, dragSwell { *this, Kind::Swell };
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
