#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <ocean/dsp/stutter/StutterTypes.h>
#include <ocean/dsp/reverb/ReverseReverb.h>

/** Stable parameter IDs. Never rename an ID once released: sessions and automation depend on it. */
namespace ParamIDs
{
    // global
    inline constexpr const char* inGain  = "inGain";
    inline constexpr const char* outGain = "outGain";
    inline constexpr const char* aOn     = "aOn";
    inline constexpr const char* bOn     = "bOn";
    inline constexpr const char* capBpm  = "capBpm";
    inline constexpr const char* routing = "routing";

    // module B: reverse reverb
    inline constexpr const char* bMode      = "bMode";
    inline constexpr const char* bSwellOn   = "bSwellOn";
    inline constexpr const char* bTimeMode  = "bTimeMode";
    inline constexpr const char* bWindow    = "bWindow";
    inline constexpr const char* bWindowMs  = "bWindowMs";
    inline constexpr const char* bSize      = "bSize";
    inline constexpr const char* bDecay     = "bDecay";
    inline constexpr const char* bPreDelay  = "bPreDelay";
    inline constexpr const char* bDamp      = "bDamp";
    inline constexpr const char* bLowCut    = "bLowCut";
    inline constexpr const char* bHighCut   = "bHighCut";
    inline constexpr const char* bMix       = "bMix";
    inline constexpr const char* bFeedback  = "bFeedback";
    inline constexpr const char* bWidth     = "bWidth";
    inline constexpr const char* bXfade     = "bXfade";
    inline constexpr const char* bShape     = "bShape";
    inline constexpr const char* bTrem      = "bTrem";
    inline constexpr const char* bTremDepth = "bTremDepth";

    // module A: stutter
    inline constexpr const char* aTimeMode   = "aTimeMode";
    inline constexpr const char* aRate       = "aRate";
    inline constexpr const char* aFeel       = "aFeel";
    inline constexpr const char* aFreeMs     = "aFreeMs";
    inline constexpr const char* aRepeats    = "aRepeats";
    inline constexpr const char* aSource     = "aSource";
    inline constexpr const char* aQuantize   = "aQuantize";
    inline constexpr const char* aRampOn     = "aRampOn";
    inline constexpr const char* aRampStart  = "aRampStart";
    inline constexpr const char* aRampEnd    = "aRampEnd";
    inline constexpr const char* aRampLen    = "aRampLen";
    inline constexpr const char* aRampCurve  = "aRampCurve";
    inline constexpr const char* aDecay      = "aDecay";
    inline constexpr const char* aFadeIn     = "aFadeIn";
    inline constexpr const char* aPitch      = "aPitch";
    inline constexpr const char* aPitchGlide = "aPitchGlide";
    inline constexpr const char* aReverse    = "aReverse";
    inline constexpr const char* aGate       = "aGate";
    inline constexpr const char* aSwing      = "aSwing";
    inline constexpr const char* aPanMode    = "aPanMode";
    inline constexpr const char* aPanAmt     = "aPanAmt";
    inline constexpr const char* aXfade      = "aXfade";
    inline constexpr const char* aHP         = "aHP";
    inline constexpr const char* aLP         = "aLP";
    inline constexpr const char* aMix        = "aMix";
    inline constexpr const char* aDuck       = "aDuck";
    inline constexpr const char* aTrigMode   = "aTrigMode";
    inline constexpr const char* aHold       = "aHold";
    inline constexpr const char* aLatch      = "aLatch";
    inline constexpr const char* aMidiNote   = "aMidiNote";
    inline constexpr const char* aThresh     = "aThresh";
    inline constexpr const char* aAutoHold   = "aAutoHold";
    inline constexpr const char* aAutoRel    = "aAutoRel";
    inline constexpr const char* aSteps      = "aSteps";
    inline constexpr const char* aSeed       = "aSeed";
    inline constexpr const char* aIntensity  = "aIntensity";

    juce::String aStep (int i);   // "aStep01".."aStep16"
    juce::String aProb (int i);   // "aProb01".."aProb16"
}

/** Bump when parameters are added; used for VST3/AU parameter-version handling. */
inline constexpr int kParamVersion = 1;

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

/** Cached raw parameter pointers for the audio thread, and conversion to DSP params. */
struct StutterParamRefs
{
    void attach (juce::AudioProcessorValueTreeState&);
    ocean::dsp::stutter::Params read() const noexcept;

    /** The one-knob STUTTER macro on top of the detailed settings. 0.5 = no change.
        Below: blends the stutter in (mix x 2k). Above: faster rate (+1 step from 75%), and from 90% a
        build-up roll from the rate to two steps faster. */
    static void applyIntensity (ocean::dsp::stutter::Params&, float intensity) noexcept;

    std::atomic<float>* hold = nullptr;
    std::atomic<float>* latch = nullptr;
    std::atomic<float>* midiNote = nullptr;

private:
    std::atomic<float> *timeMode{}, *rate{}, *feel{}, *freeMs{}, *repeats{}, *source{}, *quantize{},
                       *rampOn{}, *rampStart{}, *rampEnd{}, *rampLen{}, *rampCurve{},
                       *decay{}, *fadeIn{}, *pitch{}, *pitchGlide{}, *reverse{}, *gate{}, *swing{},
                       *panMode{}, *panAmt{}, *xfade{}, *hp{}, *lp{}, *mix{}, *duck{},
                       *trigMode{}, *thresh{}, *autoHold{}, *autoRel{}, *steps{}, *seed{}, *intensity{};
    std::array<std::atomic<float>*, ocean::dsp::stutter::kMaxSteps> stepOn {}, stepProb {};
};

/** Cached raw parameter pointers for module B. */
struct ReverseParamRefs
{
    void attach (juce::AudioProcessorValueTreeState&);
    ocean::dsp::reverb::Params read() const noexcept;

private:
    std::atomic<float> *on{}, *mode{}, *swellOn{}, *timeMode{}, *window{}, *windowMs{}, *size{}, *decay{}, *preDelay{}, *damp{},
                       *lowCut{}, *highCut{}, *mix{}, *feedback{}, *width{}, *xfade{}, *shape{}, *trem{}, *tremDepth{};
};
