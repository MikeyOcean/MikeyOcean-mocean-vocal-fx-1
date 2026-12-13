#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>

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
    capBpmParam  = apvts.getRawParameterValue (ParamIDs::capBpm);
    routingParam = apvts.getRawParameterValue (ParamIDs::routing);
    reverseRefs.attach (apvts);

    // Report a latency estimate from the start (some hosts read it before prepareToPlay);
    // prepareToPlay and the first block correct it for the real sample rate and tempo.
    setLatencySamples (ocean::dsp::reverb::ReverseReverb::latencyFor (reverseRefs.read(), 44100.0, 120.0));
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
    stutter.prepare (sampleRate);   // allocates the stutter ring (8 s)
    recorder.prepare (sampleRate, kCaptureSeconds);   // allocates take + print buffers (kept if size unchanged)
    midiGate = false;

    reverse.setParams (reverseRefs.read());
    reverse.prepare (sampleRate);   // allocates the window, swell and latency buffers (about 10 s)
    reportedLatency = reverse.getLatencySamples();
    uiStatus.latencySamples = reportedLatency.load();
    uiStatus.prepared = true;
    setLatencySamples (reportedLatency.load());
}

void MoceanVocalFXProcessor::handleAsyncUpdate()
{
    // Message thread: tell the host about a new latency (the DSP only changes it while stopped).
    const int lat = pendingLatency.load();
    if (lat != getLatencySamples())
        setLatencySamples (lat);
    reportedLatency = lat;
}

void MoceanVocalFXProcessor::checkLatency() noexcept
{
    const int lat = reverse.getLatencySamples();
    uiStatus.latencySamples = lat;
    if (lat != reportedLatency.load() && lat != pendingLatency.load())
    {
        pendingLatency = lat;
        triggerAsyncUpdate();
    }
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
    uiStatus.hostHasTempo = transport.hasTempo;
    if (transport.hasTempo) uiStatus.bpm = transport.bpm;

    // ---- Parameters -------------------------------------------------------------------
    stutter.setParams (stutterRefs.read());
    reverse.setParams (reverseRefs.read());
    const bool parallel  = routingParam->load() > 0.5f;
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

        // Capture: record the input, or replace it with the take while previewing
        float* chunkChans[2] { buffer.getWritePointer (0) + start, chans > 1 ? buffer.getWritePointer (1) + start : nullptr };
        recorder.setPrintLatency (reverse.getLatencySamples());
        recorder.processInput (chunkChans, chans, n);
        const bool previewing = recorder.state() == ocean::dsp::capture::TakeRecorder::State::Playing;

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

        // Previewing a take with the host stopped (or in the standalone app): run an internal
        // transport from the take position, so quantize and the step pattern still lock to the beat.
        if (previewing && ! transport.isPlaying)
        {
            const double bpm = transport.hasTempo ? transport.bpm : (double) capBpmParam->load();
            const auto takePos = recorder.chunkPlayIndex (0);
            chunkTransport.bpm = bpm;
            chunkTransport.hasTempo = true;
            chunkTransport.isPlaying = true;
            chunkTransport.hasPpq = true;
            chunkTransport.ppq = takePos >= 0 ? (double) takePos * bpm / (60.0 * getSampleRate()) : 0.0;
        }

        stutter.process (chunkChans, chans, n, chunkTransport, paramGate, gates.data(), numGates);

        // Module A on/off crossfade
        for (int i = 0; i < n; ++i)
        {
            const float on = aOnGain.getNextValue();
            for (int ch = 0; ch < chans; ++ch)
            {
                auto* d = buffer.getWritePointer (ch) + start;
                const float dry = dryScratch.getSample (ch, i);
                d[i] = dry + on * (d[i] - dry);
            }
        }

        // Module B: reverse reverb. Serial: fed by the stutter output. Parallel: fed by the pre-stutter
        // signal, while the stutter output passes through the (latency-compensated) dry path.
        const float* reverbIn[2] { dryScratch.getReadPointer (0), dryScratch.getReadPointer (chans > 1 ? 1 : 0) };
        reverse.process (chunkChans, parallel ? reverbIn : nullptr, chans, n, chunkTransport);

        // Output gain
        for (int i = 0; i < n; ++i)
        {
            const float g = outGain.getNextValue();
            for (int ch = 0; ch < chans; ++ch)
                buffer.getWritePointer (ch)[start + i] *= g;
        }

        // Live display
        {
            scopeAcc.stutter = scopeAcc.stutter || stutter.getStatus().active;
            scopeAcc.swell = std::max (scopeAcc.swell, reverse.getStatus().swellLevel);
            const float* inCh[2]  { dryScratch.getReadPointer (0), dryScratch.getReadPointer (chans > 1 ? 1 : 0) };
            const float* outCh[2] { buffer.getReadPointer (0) + start, buffer.getReadPointer (chans > 1 ? 1 : 0) + start };
            pushScope (inCh, outCh, chans, n, chunkTransport.ppq, ppqPerSample,
                       chunkTransport.isPlaying && chunkTransport.hasPpq);
        }

        // Capture: print the processed take
        const float* outChans[2] { buffer.getReadPointer (0) + start, chans > 1 ? buffer.getReadPointer (1) + start : nullptr };
        recorder.processOutput (outChans, chans, n);
    }

    const auto s = stutter.getStatus();
    uiStatus.stutterActive = s.active;
    uiStatus.repeatIndex   = s.repeatIndex;
    uiStatus.rateIndex     = s.rateIndex;
    uiStatus.patternStep   = s.patternStep;
    uiStatus.inputLevel    = s.inputLevel;
    uiStatus.swellLevel    = reverse.getStatus().swellLevel;
    checkLatency();
}

void MoceanVocalFXProcessor::pushScope (const float* const* in, const float* const* out, int chans, int n,
                                        double ppqStart, double ppqPerSample, bool ppqValid) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        for (int ch = 0; ch < jmin (2, chans); ++ch)
        {
            scopeAcc.in  = jmax (scopeAcc.in,  std::abs (in[ch][i]));
            scopeAcc.out = jmax (scopeAcc.out, std::abs (out[ch][i]));
        }
        if (ppqValid)
        {
            const double ppq = ppqStart + i * ppqPerSample;
            const auto beatNow = (int64_t) std::floor (ppq);
            if (scopeLastPpq >= 0.0 && beatNow != (int64_t) std::floor (scopeLastPpq))
            {
                scopeAcc.beat = true;
                if (beatNow % 4 == 0) scopeAcc.bar = true;
            }
            scopeLastPpq = ppq;
        }
        else
        {
            scopeLastPpq = -1.0;
        }

        if (++scopeCount >= kScopeBin)
        {
            int s1, n1, s2, n2;
            scopeFifo.prepareToWrite (1, s1, n1, s2, n2);
            if (n1 > 0) scopeData[(size_t) s1] = scopeAcc;      // dropped if the UI isn't reading (FIFO full)
            scopeFifo.finishedWrite (n1);
            scopeAcc = ScopeBin{};
            scopeCount = 0;
        }
    }
}

void MoceanVocalFXProcessor::setCurrentProgram (int index)
{
    if (! isPositiveAndBelow (index, presets.numFactory())) return;
    currentProgram = index;
    // Hosts call this on the message thread; parameter changes are safe there.
    presets.loadFactory (index);
}

void MoceanVocalFXProcessor::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer&)
{
    // Bypassed: pass the dry signal, but keep it delayed by the reported latency so tracks stay aligned.
    ScopedNoDenormals noDenormals;
    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int total  = buffer.getNumSamples();
    const int chans  = jmin (2, numOut);
    if (numIn == 1 && numOut == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, total);

    auto p = reverseRefs.read();
    p.enabled = false;
    reverse.setParams (p);
    st::TransportInfo transport;
    for (int start = 0; start < total; start += kChunk)
    {
        const int n = jmin (kChunk, total - start);
        float* ch[2] { buffer.getWritePointer (0) + start, chans > 1 ? buffer.getWritePointer (1) + start : nullptr };
        reverse.process (ch, nullptr, chans, n, transport);
    }
    checkLatency();
}

File MoceanVocalFXProcessor::getExportFolder()
{
    return File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Mocean Vocal FX 1");
}

double MoceanVocalFXProcessor::captureTempo() const
{
    return uiStatus.hostHasTempo.load() ? uiStatus.bpm.load() : (double) capBpmParam->load();
}

static Result writeWav24 (const File& destination, const float* const* data, int numChannels, int64_t len, double sr)
{
    destination.getParentDirectory().createDirectory();
    destination.deleteFile();
    std::unique_ptr<OutputStream> stream = destination.createOutputStream();
    if (stream == nullptr)
        return Result::fail ("Could not write to " + destination.getFullPathName());

    WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, AudioFormatWriterOptions{}.withSampleRate (sr)
                                                                         .withNumChannels (numChannels)
                                                                         .withBitsPerSample (24));
    if (writer == nullptr)
        return Result::fail ("Could not create the WAV file.");
    writer->writeFromFloatArrays (data, numChannels, (int) len);
    return Result::ok();
}

Result MoceanVocalFXProcessor::exportSwell (const File& destination, String& info, int64_t searchFrom)
{
    using State = ocean::dsp::capture::TakeRecorder::State;
    if (recorder.state() != State::Idle || recorder.hasPendingRequest())
        return Result::fail ("Press STOP before exporting.");
    if (recorder.takeLength() <= 0)
        return Result::fail ("Nothing recorded yet: press REC first.");

    const double bpm = captureTempo();
    const auto swell = ocean::dsp::reverb::ReverseReverb::renderOfflineSwell (
        recorder.take (0).data(), recorder.take (1).data(), recorder.takeLength(), recorder.sampleRate(), bpm, reverseRefs.read(),
        searchFrom);
    if (swell.left.empty())
        return Result::fail (searchFrom > 0 ? "No vocal found after the swell marker: move it before a word."
                                            : "No vocal found in the take (it's silent).");

    const float* data[2] { swell.left.data(), swell.right.data() };
    auto r = writeWav24 (destination, data, 2, (int64_t) swell.left.size(), recorder.sampleRate());
    if (r.wasOk())
    {
        const auto p = reverseRefs.read();
        const String len = p.timeMode == ocean::dsp::reverb::TimeMode::Sync
                             ? StringArray { "1/8 note", "1/4 note", "1/2 note", "1 bar" }[jlimit (0, 3, p.windowIndex)]
                             : String (roundToInt (p.windowMs)) + " ms";
        info = "Swell is " + len + " long at " + String (bpm, 1) + " BPM: drop it " + len + " before the word.";
    }
    return r;
}

Result MoceanVocalFXProcessor::exportTake (bool fx, const File& destination)
{
    using State = ocean::dsp::capture::TakeRecorder::State;
    if (recorder.state() != State::Idle || recorder.hasPendingRequest())
        return Result::fail ("Press STOP before exporting.");

    const auto len = fx ? recorder.printLength() : recorder.takeLength();
    if (len <= 0)
        return Result::fail (fx ? "Nothing printed yet: press PLAY and let the take play through once."
                                : "Nothing recorded yet: press REC first.");

    const float* data[2] { (fx ? recorder.print (0) : recorder.take (0)).data(),
                           (fx ? recorder.print (1) : recorder.take (1)).data() };
    return writeWav24 (destination, data, 2, len, recorder.sampleRate());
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
        {
            const auto tree = ValueTree::fromXml (*xml);
            apvts.replaceState (tree);

            // replaceState skips parameters whose current value already *means* the same thing (e.g. a switch
            // at 0.77 vs a saved 1). Hosts expect the exact saved value back, so push every value explicitly.
            for (int i = 0; i < tree.getNumChildren(); ++i)
            {
                const auto child = tree.getChild (i);
                if (auto* p = apvts.getParameter (child.getProperty ("id").toString()))
                {
                    const float norm = p->convertTo0to1 ((float) child.getProperty ("value"));
                    if (std::abs (p->getValue() - norm) > 1.0e-7f)
                        p->setValueNotifyingHost (norm);
                }
            }
        }
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MoceanVocalFXProcessor();
}
