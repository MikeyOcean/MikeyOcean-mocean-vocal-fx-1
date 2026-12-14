#include "Parameters.h"

using namespace juce;
namespace st = ocean::dsp::stutter;

String ParamIDs::aStep (int i) { return "aStep" + String (i + 1).paddedLeft ('0', 2); }
String ParamIDs::aProb (int i) { return "aProb" + String (i + 1).paddedLeft ('0', 2); }

namespace
{
    const StringArray kRates     { "1/4", "1/8", "1/16", "1/32", "1/64" };
    const StringArray kFeels     { "Straight", "Triplet", "Dotted" };
    const StringArray kTimeModes { "Sync", "Free (ms)" };
    const StringArray kRepeats   { "Hold", "2", "3", "4", "6", "8", "12", "16" };
    const StringArray kSources   { "Live", "Just Sung" };
    const StringArray kQuantize  { "Off", "1/32", "1/16", "1/8", "1/4" };
    const StringArray kRampLens  { "1/8 Bar", "1/4 Bar", "1/2 Bar", "1 Bar", "2 Bars" };
    const StringArray kCurves    { "Linear", "Accelerate", "Decelerate" };
    const StringArray kReverse   { "Off", "All", "Alternate" };
    const StringArray kPanModes  { "Off", "Ping-Pong", "Spread", "Sweep" };
    const StringArray kTriggers  { "Manual", "Auto: Phrase End", "Auto: Transient", "Pattern" };
    const StringArray kSteps     { "8", "16" };
    const StringArray kRouting   { "A into B", "Parallel" };
    const StringArray kBModes    { "Swell Into Note", "Reversed Tail" };
    const StringArray kSwellOn   { "Phrases", "Always" };
    const StringArray kBWindows  { "1/8", "1/4", "1/2", "1 Bar" };
    const StringArray kTrem      { "Off", "1/8", "1/16", "1/32" };

    ParameterID pid (const String& id) { return { id, kParamVersion }; }

    AudioParameterFloatAttributes unit (const String& suffix, int decimals = 1)
    {
        return AudioParameterFloatAttributes().withLabel (suffix)
            .withStringFromValueFunction ([suffix, decimals] (float v, int) { return String (v, decimals) + " " + suffix; });
    }

    AudioParameterFloatAttributes percent()
    {
        return AudioParameterFloatAttributes().withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })
            .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue() / 100.0f; });
    }

    AudioParameterFloatAttributes hertz()
    {
        return AudioParameterFloatAttributes().withLabel ("Hz")
            .withStringFromValueFunction ([] (float v, int)
            {
                return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz";
            });
    }

    NormalisableRange<float> skewed (float lo, float hi, float centre, float step = 0.0f)
    {
        NormalisableRange<float> r (lo, hi, step);
        r.setSkewForCentre (centre);
        return r;
    }

    template <typename Layout>
    void addChoice (Layout& g, const char* id, const String& name, const StringArray& items, int def)
    {
        g.addChild (std::make_unique<AudioParameterChoice> (pid (id), name, items, def));
    }

    template <typename Layout>
    void addBool (Layout& g, const char* id, const String& name, bool def)
    {
        g.addChild (std::make_unique<AudioParameterBool> (pid (id), name, def));
    }
}

AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbAttr = unit ("dB");

    // ---- global -------------------------------------------------------------------------
    layout.add (std::make_unique<AudioParameterFloat> (pid (ParamIDs::inGain),  "Input Gain",
                                                       NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, dbAttr));
    layout.add (std::make_unique<AudioParameterFloat> (pid (ParamIDs::outGain), "Output Gain",
                                                       NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, dbAttr));
    layout.add (std::make_unique<AudioParameterBool> (pid (ParamIDs::aOn), "Stutter On", true));
    layout.add (std::make_unique<AudioParameterBool> (pid (ParamIDs::bOn), "Reverse Reverb On", true));
    layout.add (std::make_unique<AudioParameterFloat> (pid (ParamIDs::capBpm), "Capture Tempo",
                                                       NormalisableRange<float> (40.0f, 220.0f, 0.1f), 90.0f, unit ("BPM")));

    layout.add (std::make_unique<AudioParameterChoice> (pid (ParamIDs::routing), "Routing", kRouting, 0));

    // ---- module B: reverse reverb -------------------------------------------------------
    {
        auto b = std::make_unique<AudioProcessorParameterGroup> ("reverse", "Reverse Reverb", " | ");
        addChoice (*b, ParamIDs::bMode, "Reverse Mode", kBModes, 0);
        addChoice (*b, ParamIDs::bSwellOn, "Reverse Swell On", kSwellOn, 0);
        addChoice (*b, ParamIDs::bTimeMode, "Reverse Time Mode", kTimeModes, 0);
        addChoice (*b, ParamIDs::bWindow, "Reverse Length", kBWindows, 2);
        b->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::bWindowMs), "Reverse Length (ms)",
                                                            skewed (50.0f, 4000.0f, 800.0f, 1.0f), 1000.0f, unit ("ms", 0)));
        b->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::bSize), "Reverse Size",
                                                            NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.65f, percent()));
        b->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::bDecay), "Reverse Decay",
                                                            skewed (0.3f, 12.0f, 3.0f, 0.01f), 3.0f, unit ("s", 2)));
        b->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::bPreDelay), "Reverse Gap / Pre-delay",
                                                            skewed (0.0f, 250.0f, 60.0f, 0.1f), 0.0f, unit ("ms", 0)));
        b->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::bDamp), "Reverse Damping",
                                                            skewed (1000.0f, 20000.0f, 6000.0f, 1.0f), 7000.0f, hertz()));
        b->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::bLowCut), "Reverse Low Cut",
                                                            skewed (20.0f, 1000.0f, 200.0f, 1.0f), 150.0f, hertz()));
        b->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::bHighCut), "Reverse High Cut",
                                                            skewed (2000.0f, 20000.0f, 8000.0f, 1.0f), 12000.0f, hertz()));
        b->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::bMix), "Reverse Mix",
                                                            NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.6f, percent()));
        b->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::bFeedback), "Reverse Feedback",
                                                            NormalisableRange<float> (0.0f, 0.9f, 0.01f), 0.0f, percent()));
        b->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::bWidth), "Reverse Width",
                                                            NormalisableRange<float> (0.0f, 1.5f, 0.01f), 1.0f, percent()));
        b->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::bXfade), "Reverse Crossfade",
                                                            skewed (1.0f, 200.0f, 30.0f, 0.1f), 25.0f, unit ("ms", 0)));
        b->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::bShape), "Reverse Swell Shape",
                                                            NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f, percent()));
        addChoice (*b, ParamIDs::bTrem, "Reverse Chop", kTrem, 0);
        b->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::bTremDepth), "Reverse Chop Depth",
                                                            NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f, percent()));
        layout.add (std::move (b));
    }

    // ---- module A: stutter --------------------------------------------------------------
    auto a = std::make_unique<AudioProcessorParameterGroup> ("stutter", "Stutter", " | ");

    addBool   (*a, ParamIDs::aHold,  "Stutter (Hold)", false);
    addBool   (*a, ParamIDs::aLatch, "Stutter Latch", false);
    addChoice (*a, ParamIDs::aTrigMode, "Stutter Trigger", kTriggers, 0);
    addChoice (*a, ParamIDs::aTimeMode, "Stutter Time Mode", kTimeModes, 0);
    addChoice (*a, ParamIDs::aRate, "Stutter Rate", kRates, 2);
    addChoice (*a, ParamIDs::aFeel, "Stutter Feel", kFeels, 0);
    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aFreeMs), "Stutter Free Time",
                                                        skewed (10.0f, 2000.0f, 200.0f, 0.1f), 125.0f, unit ("ms", 0)));
    addChoice (*a, ParamIDs::aRepeats, "Stutter Repeats", kRepeats, 0);
    addChoice (*a, ParamIDs::aSource, "Stutter Slice Source", kSources, 0);
    addChoice (*a, ParamIDs::aQuantize, "Stutter Quantize", kQuantize, 2);

    addBool   (*a, ParamIDs::aRampOn, "Stutter Roll On", false);
    addChoice (*a, ParamIDs::aRampStart, "Stutter Roll Start", kRates, 1);
    addChoice (*a, ParamIDs::aRampEnd, "Stutter Roll End", kRates, 3);
    addChoice (*a, ParamIDs::aRampLen, "Stutter Roll Length", kRampLens, 3);
    addChoice (*a, ParamIDs::aRampCurve, "Stutter Roll Curve", kCurves, 0);

    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aDecay), "Stutter Decay",
                                                        NormalisableRange<float> (-12.0f, 0.0f, 0.1f), 0.0f, unit ("dB/rpt")));
    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aFadeIn), "Stutter Build",
                                                        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f, percent()));
    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aPitch), "Stutter Pitch Step",
                                                        NormalisableRange<float> (-12.0f, 12.0f, 0.5f), 0.0f, unit ("st/rpt")));
    addBool   (*a, ParamIDs::aPitchGlide, "Stutter Pitch Glide", false);
    addChoice (*a, ParamIDs::aReverse, "Stutter Reverse", kReverse, 0);
    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aGate), "Stutter Gate",
                                                        NormalisableRange<float> (0.05f, 1.0f, 0.01f), 1.0f, percent()));
    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aSwing), "Stutter Swing",
                                                        NormalisableRange<float> (0.0f, 0.5f, 0.01f), 0.0f, percent()));
    addChoice (*a, ParamIDs::aPanMode, "Stutter Pan Mode", kPanModes, 0);
    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aPanAmt), "Stutter Pan Amount",
                                                        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.6f, percent()));
    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aXfade), "Stutter Slice Fade",
                                                        skewed (0.5f, 10.0f, 3.0f, 0.1f), 3.0f, unit ("ms")));
    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aHP), "Stutter Low Cut",
                                                        skewed (20.0f, 2000.0f, 200.0f, 1.0f), 20.0f, hertz()));
    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aLP), "Stutter High Cut",
                                                        skewed (1000.0f, 20000.0f, 6000.0f, 1.0f), 20000.0f, hertz()));
    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aMix), "Stutter Mix",
                                                        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f, percent()));
    addBool   (*a, ParamIDs::aDuck, "Stutter Replace Dry", true);

    a->addChild (std::make_unique<AudioParameterInt> (pid (ParamIDs::aMidiNote), "Stutter MIDI Note", 0, 127, 36,
                                                      AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int)
                                                      { return MidiMessage::getMidiNoteName (v, true, true, 3); })));
    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aThresh), "Stutter Auto Threshold",
                                                        NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -30.0f, dbAttr));
    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aAutoHold), "Stutter Auto Hold",
                                                        skewed (20.0f, 1000.0f, 150.0f, 1.0f), 120.0f, unit ("ms", 0)));
    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aAutoRel), "Stutter Auto Release",
                                                        skewed (50.0f, 4000.0f, 500.0f, 1.0f), 400.0f, unit ("ms", 0)));

    a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aIntensity), "Stutter Intensity",
                                                        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f, percent()));
    addChoice (*a, ParamIDs::aSteps, "Stutter Pattern Steps", kSteps, 1);
    a->addChild (std::make_unique<AudioParameterInt> (pid (ParamIDs::aSeed), "Stutter Pattern Seed", 1, 9999, 1));
    for (int i = 0; i < st::kMaxSteps; ++i)
    {
        const bool defOn = (i >= 12);   // default: a roll on the last beat of the bar
        a->addChild (std::make_unique<AudioParameterBool> (pid (ParamIDs::aStep (i)), "Stutter Step " + String (i + 1), defOn));
        a->addChild (std::make_unique<AudioParameterFloat> (pid (ParamIDs::aProb (i)), "Stutter Step " + String (i + 1) + " Chance",
                                                            NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f, percent()));
    }

    layout.add (std::move (a));
    return layout;
}

//==============================================================================
void StutterParamRefs::attach (AudioProcessorValueTreeState& s)
{
    auto get = [&s] (const String& id)
    {
        auto* p = s.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    };

    hold = get (ParamIDs::aHold);            latch = get (ParamIDs::aLatch);        midiNote = get (ParamIDs::aMidiNote);
    timeMode = get (ParamIDs::aTimeMode);    rate = get (ParamIDs::aRate);          feel = get (ParamIDs::aFeel);
    freeMs = get (ParamIDs::aFreeMs);        repeats = get (ParamIDs::aRepeats);    source = get (ParamIDs::aSource);
    quantize = get (ParamIDs::aQuantize);    rampOn = get (ParamIDs::aRampOn);      rampStart = get (ParamIDs::aRampStart);
    rampEnd = get (ParamIDs::aRampEnd);      rampLen = get (ParamIDs::aRampLen);    rampCurve = get (ParamIDs::aRampCurve);
    decay = get (ParamIDs::aDecay);          fadeIn = get (ParamIDs::aFadeIn);      pitch = get (ParamIDs::aPitch);
    pitchGlide = get (ParamIDs::aPitchGlide); reverse = get (ParamIDs::aReverse);   gate = get (ParamIDs::aGate);
    swing = get (ParamIDs::aSwing);          panMode = get (ParamIDs::aPanMode);    panAmt = get (ParamIDs::aPanAmt);
    xfade = get (ParamIDs::aXfade);          hp = get (ParamIDs::aHP);              lp = get (ParamIDs::aLP);
    mix = get (ParamIDs::aMix);              duck = get (ParamIDs::aDuck);          trigMode = get (ParamIDs::aTrigMode);
    thresh = get (ParamIDs::aThresh);        autoHold = get (ParamIDs::aAutoHold);  autoRel = get (ParamIDs::aAutoRel);
    steps = get (ParamIDs::aSteps);          seed = get (ParamIDs::aSeed);          intensity = get (ParamIDs::aIntensity);

    for (int i = 0; i < st::kMaxSteps; ++i)
    {
        stepOn[static_cast<size_t> (i)]   = get (ParamIDs::aStep (i));
        stepProb[static_cast<size_t> (i)] = get (ParamIDs::aProb (i));
    }
}

st::Params StutterParamRefs::read() const noexcept
{
    auto idx = [] (const std::atomic<float>* p) { return roundToInt (p->load()); };
    auto on  = [] (const std::atomic<float>* p) { return p->load() > 0.5f; };

    st::Params p;
    p.timeMode      = idx (timeMode) == 0 ? st::TimeMode::Sync : st::TimeMode::Free;
    p.rateIndex     = idx (rate);
    p.feel          = static_cast<ocean::dsp::Feel> (idx (feel));
    p.freeMs        = freeMs->load();
    p.repeats       = st::kRepeatCounts[static_cast<size_t> (jlimit (0, 7, idx (repeats)))];
    p.source        = idx (source) == 0 ? st::SliceSource::FromTrigger : st::SliceSource::BeforeTrigger;
    p.quantizeIndex = idx (quantize);
    p.rampOn        = on (rampOn);
    p.rampStart     = idx (rampStart);
    p.rampEnd       = idx (rampEnd);
    p.rampLenIndex  = idx (rampLen);
    p.rampCurve     = static_cast<st::RampCurve> (idx (rampCurve));
    p.decayDb       = decay->load();
    p.fadeIn        = fadeIn->load();
    p.pitchStep     = pitch->load();
    p.pitchGlide    = on (pitchGlide);
    p.reverse       = static_cast<st::ReverseMode> (idx (reverse));
    p.gate          = gate->load();
    p.swing         = swing->load();
    p.panMode       = static_cast<st::PanMode> (idx (panMode));
    p.panAmount     = panAmt->load();
    p.xfadeMs       = xfade->load();
    p.hpHz          = hp->load();
    p.lpHz          = lp->load();
    p.mix           = mix->load();
    p.duckDry       = on (duck);
    p.trigger       = static_cast<st::TriggerMode> (idx (trigMode));
    p.thresholdDb   = thresh->load();
    p.autoHoldMs    = autoHold->load();
    p.autoReleaseMs = autoRel->load();
    p.numSteps      = idx (steps) == 0 ? 8 : 16;
    p.seed          = static_cast<uint32_t> (idx (seed));
    for (size_t i = 0; i < st::kMaxSteps; ++i)
    {
        p.stepOn[i]   = on (stepOn[i]);
        p.stepProb[i] = stepProb[i]->load();
    }
    applyIntensity (p, intensity->load());
    return p;
}

void StutterParamRefs::applyIntensity (st::Params& p, float k) noexcept
{
    k = jlimit (0.0f, 1.0f, k);
    p.mix *= jmin (1.0f, 2.0f * k);                       // 0..50 %: blend the stutter in
    if (k >= 0.75f) p.rateIndex = jmin (st::kNumRates - 1, p.rateIndex + 1);   // 75 %+: one step faster
    if (k >= 0.9f && ! p.rampOn)                         // 90 %+: build-up roll
    {
        p.rampOn = true;
        p.rampStart = jmax (0, p.rateIndex - 1);
        p.rampEnd = jmin (st::kNumRates - 1, p.rateIndex + 1);
        p.rampLenIndex = 2;                               // 1/2 bar
    }
}

//==============================================================================
void ReverseParamRefs::attach (AudioProcessorValueTreeState& s)
{
    auto get = [&s] (const char* id) { auto* p = s.getRawParameterValue (id); jassert (p != nullptr); return p; };
    on = get (ParamIDs::bOn);             mode = get (ParamIDs::bMode);          swellOn = get (ParamIDs::bSwellOn);          timeMode = get (ParamIDs::bTimeMode);
    window = get (ParamIDs::bWindow);     windowMs = get (ParamIDs::bWindowMs);  size = get (ParamIDs::bSize);
    decay = get (ParamIDs::bDecay);       preDelay = get (ParamIDs::bPreDelay);  damp = get (ParamIDs::bDamp);
    lowCut = get (ParamIDs::bLowCut);     highCut = get (ParamIDs::bHighCut);    mix = get (ParamIDs::bMix);
    feedback = get (ParamIDs::bFeedback); width = get (ParamIDs::bWidth);        xfade = get (ParamIDs::bXfade);
    shape = get (ParamIDs::bShape);       trem = get (ParamIDs::bTrem);          tremDepth = get (ParamIDs::bTremDepth);
}

ocean::dsp::reverb::Params ReverseParamRefs::read() const noexcept
{
    namespace rv = ocean::dsp::reverb;
    auto idx = [] (const std::atomic<float>* p) { return roundToInt (p->load()); };
    rv::Params p;
    p.enabled     = on->load() > 0.5f;
    p.mode        = idx (mode) == 0 ? rv::Mode::SwellIntoNote : rv::Mode::ReversedTail;
    p.swellOn     = idx (swellOn) == 0 ? rv::SwellOn::Phrases : rv::SwellOn::Always;
    p.timeMode    = idx (timeMode) == 0 ? rv::TimeMode::Sync : rv::TimeMode::Free;
    p.windowIndex = idx (window);
    p.windowMs    = windowMs->load();
    p.size        = size->load();
    p.decaySec    = decay->load();
    p.preDelayMs  = preDelay->load();
    p.dampHz      = damp->load();
    p.lowCutHz    = lowCut->load();
    p.highCutHz   = highCut->load();
    p.mix         = mix->load();
    p.feedback    = feedback->load();
    p.width       = width->load();
    p.xfadeMs     = xfade->load();
    p.shape       = shape->load();
    p.tremIndex   = idx (trem);
    p.tremDepth   = tremDepth->load();
    return p;
}
