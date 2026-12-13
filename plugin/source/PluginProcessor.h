#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ocean/dsp/stutter/StutterProcessor.h>
#include <ocean/dsp/capture/TakeRecorder.h>
#include <ocean/dsp/reverb/ReverseReverb.h>
#include "Parameters.h"
#include "Presets.h"

class MoceanVocalFXProcessor final : public juce::AudioProcessor, private juce::AsyncUpdater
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
    double getTailLengthSeconds() const override { return 12.0; }   // reverb decay + swell window

    // Factory presets are exposed to the host as programs.
    int getNumPrograms() override { return presets.numFactory(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override { return presets.factoryName (index); }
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
        std::atomic<bool>   hostHasTempo { false };
        std::atomic<float>  swellLevel { 0.0f };
        std::atomic<int>    latencySamples { 0 };
        std::atomic<bool>   prepared { false };
    } uiStatus;

    PresetManager presets { apvts };

    /** Live display feed: one bin per kScopeBin samples, written by the audio thread, read by the UI. */
    struct ScopeBin
    {
        float in = 0.0f, out = 0.0f, swell = 0.0f;
        bool stutter = false, beat = false, bar = false;
    };
    static constexpr int kScopeBin = 256;
    juce::AbstractFifo scopeFifo { 4096 };
    std::array<ScopeBin, 4096> scopeData {};

    /** Capture recorder (record a take, play it through the FX, print the result). */
    ocean::dsp::capture::TakeRecorder& getRecorder() noexcept { return recorder; }
    static constexpr double kCaptureSeconds = 32.0;

    /** Writes the take (dry) or the printed FX pass to a 24-bit WAV. Message thread only; fails while recording/playing. */
    juce::Result exportTake (bool fx, const juce::File& destination);
    /** Renders a reverse swell for the first word of the take (current module B settings) and writes it.
        `info` gets a one-line placement hint. Message thread only. */
    juce::Result exportSwell (const juce::File& destination, juce::String& info, int64_t searchFrom = 0);
    /** Tempo used for Capture renders: the host's if it reports one, otherwise the Capture Tempo. */
    double captureTempo() const;

    /** Default export folder: ~/Music/Mocean Vocal FX 1 */
    static juce::File getExportFolder();

private:
    static constexpr int kChunk = 512;

    std::atomic<float>* inGainParam  = nullptr;
    std::atomic<float>* outGainParam = nullptr;
    std::atomic<float>* aOnParam     = nullptr;
    std::atomic<float>* capBpmParam  = nullptr;
    std::atomic<float>* routingParam = nullptr;
    ReverseParamRefs reverseRefs;
    ocean::dsp::reverb::ReverseReverb reverse;
    std::atomic<int> reportedLatency { 0 }, pendingLatency { -1 };
    void handleAsyncUpdate() override;
    void checkLatency() noexcept;
    ocean::dsp::capture::TakeRecorder recorder;

    StutterParamRefs stutterRefs;
    ocean::dsp::stutter::StutterProcessor stutter;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inGain, outGain;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> aOnGain;
    juce::AudioBuffer<float> dryScratch;
    bool midiGate = false;
    int currentProgram = 0;

    // scope accumulation (audio thread)
    ScopeBin scopeAcc;
    int scopeCount = 0;
    double scopeLastPpq = -1.0;
    void pushScope (const float* const* in, const float* const* out, int chans, int n, double ppqStart, double ppqPerSample, bool ppqValid) noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MoceanVocalFXProcessor)
};
