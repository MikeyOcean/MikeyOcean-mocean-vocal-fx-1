#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ocean/dsp/stutter/StutterProcessor.h>
#include <ocean/dsp/capture/TakeRecorder.h>
#include "Parameters.h"

class MoceanVocalFXProcessor final : public juce::AudioProcessor
{
public:
    MoceanVocalFXProcessor();
    ~MoceanVocalFXProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    /** Read by the editor's timer (message thread). Written once per block on the audio thread. */
    struct UiStatus
    {
        std::atomic<bool>   stutterActive { false };
        std::atomic<int>    repeatIndex { -1 }, rateIndex { 2 }, patternStep { -1 };
        std::atomic<float>  inputLevel { 0.0f };
        std::atomic<bool>   hostPlaying { false };
        std::atomic<double> bpm { 120.0 };
    } uiStatus;

    /** Capture recorder (record a take, play it through the FX, print the result). */
    ocean::dsp::capture::TakeRecorder& getRecorder() noexcept { return recorder; }
    static constexpr double kCaptureSeconds = 32.0;

    /** Writes the take (dry) or the printed FX pass to a 24-bit WAV. Message thread only; fails while recording/playing. */
    juce::Result exportTake (bool fx, const juce::File& destination);
    /** Default export folder: ~/Music/Mocean Vocal FX 1 */
    static juce::File getExportFolder();

private:
    static constexpr int kChunk = 512;

    std::atomic<float>* inGainParam  = nullptr;
    std::atomic<float>* outGainParam = nullptr;
    std::atomic<float>* aOnParam     = nullptr;
    std::atomic<float>* capBpmParam  = nullptr;
    ocean::dsp::capture::TakeRecorder recorder;

    StutterParamRefs stutterRefs;
    ocean::dsp::stutter::StutterProcessor stutter;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inGain, outGain;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> aOnGain;
    juce::AudioBuffer<float> dryScratch;
    bool midiGate = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MoceanVocalFXProcessor)
};
