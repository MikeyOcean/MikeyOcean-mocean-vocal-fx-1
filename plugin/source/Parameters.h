#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/** Stable parameter IDs. Never rename an ID once released: sessions and automation depend on it. */
namespace ParamIDs
{
    inline constexpr const char* inGain  = "inGain";
    inline constexpr const char* outGain = "outGain";
    inline constexpr const char* aOn     = "aOn";
    inline constexpr const char* bOn     = "bOn";
}

/** Bump when parameters are added; used for VST3/AU parameter-version handling. */
inline constexpr int kParamVersion = 1;

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
