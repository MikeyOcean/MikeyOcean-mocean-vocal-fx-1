#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;
namespace st = ocean::dsp::stutter;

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
    aOnParam     = apvts.getRawParameterValue (ParamIDs::aOn);
    stutterRefs.attach (apvts);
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
    aOnGain.reset (sampleRate, 0.01);
    inGain.setCurrentAndTargetValue  (Decibels::decibelsToGain (inGainParam->load()));
    outGain.setCurrentAndTargetValue (Decibels::decibelsToGain (outGainParam->load()));
    aOnGain.setCurrentAndTargetValue (aOnParam->load() > 0.5f ? 1.0f : 0.0f);

    dryScratch.setSize (2, kChunk, false, true, false);

    stutter.setParams (stutterRefs.read());
    stutter.prepare (sampleRate);   // allocates the capture ring (8 s)
    midiGate = false;

    setLatencySamples (0);
}

void MoceanVocalFXProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int total  = buffer.getNumSamples();
    const int chans  = jmin (2, numOut);

    // Mono in -> stereo out: duplicate the input so both sides carry the vocal.
    if (numIn == 1 && numOut == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, total);
    else
        for (int ch = numIn; ch < numOut; ++ch)
            buffer.clear (ch, 0, total);

    // ---- Host transport --------------------------------------------------------------
    st::TransportInfo transport;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm())            { transport.bpm = *bpm; transport.hasTempo = *bpm > 0.0; }
            if (auto ppq = pos->getPpqPosition())    { transport.ppq = *ppq; transport.hasPpq = true; }
            transport.isPlaying = pos->getIsPlaying();
        }
    }
    uiStatus.hostPlaying = transport.isPlaying;
    if (transport.hasTempo) uiStatus.bpm = transport.bpm;

    // ---- Parameters -------------------------------------------------------------------
    stutter.setParams (stutterRefs.read());
    const bool paramGate = stutterRefs.hold->load() > 0.5f || stutterRefs.latch->load() > 0.5f;
    const int  midiNote  = roundToInt (stutterRefs.midiNote->load());

    inGain.setTargetValue  (Decibels::decibelsToGain (inGainParam->load()));
    outGain.setTargetValue (Decibels::decibelsToGain (outGainParam->load()));
    aOnGain.setTargetValue (aOnParam->load() > 0.5f ? 1.0f : 0.0f);

    // ---- Process in fixed-size chunks (keeps scratch buffers pre-allocated) ------------
    auto midiIt = midi.cbegin();
    const double ppqPerSample = (transport.hasTempo ? transport.bpm : 120.0) / (60.0 * getSampleRate());

    for (int start = 0; start < total; start += kChunk)
    {
        const int n = jmin (kChunk, total - start);

        // Input gain
        for (int i = 0; i < n; ++i)
        {
            const float g = inGain.getNextValue();
            for (int ch = 0; ch < chans; ++ch)
                buffer.getWritePointer (ch)[start + i] *= g;
        }

        // Keep the dry signal for the module on/off crossfade
        for (int ch = 0; ch < chans; ++ch)
            dryScratch.copyFrom (ch, 0, buffer, ch, start, n);

        // MIDI note gate events inside this chunk
        std::array<st::GateEvent, st::StutterProcessor::kMaxGateEvents> gates;
        int numGates = 0;
        for (; midiIt != midi.cend(); ++midiIt)
        {
            const auto meta = *midiIt;
            if (meta.samplePosition >= start + n) break;
            const auto msg = meta.getMessage();
            if (msg.getNoteNumber() != midiNote) continue;
            if (msg.isNoteOn())                      midiGate = true;
            else if (msg.isNoteOff() || msg.isAllNotesOff()) midiGate = false;
            else continue;
            if (numGates < static_cast<int> (gates.size()))
                gates[static_cast<size_t> (numGates++)] = { jmax (0, meta.samplePosition - start), midiGate };
        }

        st::TransportInfo chunkTransport = transport;
        chunkTransport.ppq = transport.ppq + start * ppqPerSample;

        float* chans2[2] { buffer.getWritePointer (0) + start, chans > 1 ? buffer.getWritePointer (1) + start : nullptr };
        stutter.process (chans2, chans, n, chunkTransport, paramGate, gates.data(), numGates);

        // Module A on/off crossfade, then output gain
        for (int i = 0; i < n; ++i)
        {
            const float on = aOnGain.getNextValue();
            const float g  = outGain.getNextValue();
            for (int ch = 0; ch < chans; ++ch)
            {
                auto* d = buffer.getWritePointer (ch) + start;
                const float dry = dryScratch.getSample (ch, i);
                d[i] = (dry + on * (d[i] - dry)) * g;
            }
        }
    }

    const auto s = stutter.getStatus();
    uiStatus.stutterActive = s.active;
    uiStatus.repeatIndex   = s.repeatIndex;
    uiStatus.rateIndex     = s.rateIndex;
    uiStatus.patternStep   = s.patternStep;
    uiStatus.inputLevel    = s.inputLevel;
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
