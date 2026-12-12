#include "Parameters.h"

using namespace juce;

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbAttr = AudioParameterFloatAttributes().withLabel ("dB")
                    .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; });

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::inGain, kParamVersion }, "Input Gain",
                                                       NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, dbAttr));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::outGain, kParamVersion }, "Output Gain",
                                                       NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, dbAttr));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::aOn, kParamVersion }, "Stutter On", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::bOn, kParamVersion }, "Reverse Reverb On", true));

    return layout;
}
