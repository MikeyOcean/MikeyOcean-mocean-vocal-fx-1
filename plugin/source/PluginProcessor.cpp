#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr const char* kStateTag = "MoceanVocalFX1State";
}

MoceanVocalFXProcessor::MoceanVocalFXProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  AudioChannelSet::stereo(), true)
                        .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, kStateTag, createParameterLayout())
{
    inGainParam  = apvts.getRawParameterValue (ParamIDs::inGain);
    outGainParam = apvts.getRawParameterValue (ParamIDs::outGain);
}

bool MoceanVocalFXProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo())
        return false;

    if (in != AudioChannelSet::mono() && in != AudioChannelSet::stereo())
        return false;

    // mono->mono, mono->stereo, stereo->stereo. (stereo->mono not supported.)
    return ! (in == AudioChannelSet::stereo() && out == AudioChannelSet::mono());
}

void MoceanVocalFXProcessor::prepareToPlay (double sampleRate, int /*samplesPerBlock*/)
{
    inGain.reset (sampleRate, 0.02);
    outGain.reset (sampleRate, 0.02);
    inGain.setCurrentAndTargetValue  (Decibels::decibelsToGain (inGainParam->load()));
    outGain.setCurrentAndTargetValue (Decibels::decibelsToGain (outGainParam->load()));
    setLatencySamples (0);
}

void MoceanVocalFXProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& /*midi*/)
{
    ScopedNoDenormals noDenormals;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int n      = buffer.getNumSamples();

    // Mono in -> stereo out: duplicate the input so both sides carry the vocal.
    if (numIn == 1 && numOut == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);
    else
        for (int ch = numIn; ch < numOut; ++ch)
            buffer.clear (ch, 0, n);

    inGain.setTargetValue  (Decibels::decibelsToGain (inGainParam->load()));
    outGain.setTargetValue (Decibels::decibelsToGain (outGainParam->load()));

    // Phase 1: pass-through with smoothed input/output gain. Modules A and B arrive in Phases 2-3.
    for (int i = 0; i < n; ++i)
    {
        const float g = inGain.getNextValue() * outGain.getNextValue();
        for (int ch = 0; ch < numOut; ++ch)
            buffer.getWritePointer (ch)[i] *= g;
    }
}

void MoceanVocalFXProcessor::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer&)
{
    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    if (numIn == 1 && numOut == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
}

AudioProcessorEditor* MoceanVocalFXProcessor::createEditor()
{
    return new MoceanVocalFXEditor (*this);
}

void MoceanVocalFXProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("paramVersion", kParamVersion, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void MoceanVocalFXProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MoceanVocalFXProcessor();
}
