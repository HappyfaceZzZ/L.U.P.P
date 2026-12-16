#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace lupp
{

namespace
{
    constexpr float kMaxMatchGainDb = 24.0f;
    constexpr float kMinValidLufs = -70.0f;

    bool valid (float lufs) { return ! std::isnan (lufs) && lufs > kMinValidLufs; }
}

LuppProcessor::LuppProcessor()
    : juce::AudioProcessor (BusesProperties()
                              .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                              .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "LuppState", createLayout())
{
    formatManager.registerBasicFormats();

    abParam      = params.getRawParameterValue (ParamIDs::ab);
    monitorParam = params.getRawParameterValue (ParamIDs::monitor);
    matchParam   = params.getRawParameterValue (ParamIDs::matchMode);
    targetParam  = params.getRawParameterValue (ParamIDs::target);
    offsetParam  = params.getRawParameterValue (ParamIDs::offset);
}

juce::AudioProcessorValueTreeState::ParameterLayout LuppProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::ab, 1 }, "A/B", false));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::monitor, 1 }, "Monitor",
                                                        StringArray { "Stereo", "Mono", "Left", "Right", "Sides" }, 0));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::matchMode, 1 }, "Loudness match",
                                                        StringArray { "Off", "Ref to Mix", "Mix to Ref", "Target", "Quietest" }, 1));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::target, 1 }, "Target LUFS",
                                                       NormalisableRange<float> (-30.0f, -6.0f, 0.5f), -14.0f,
                                                       AudioParameterFloatAttributes().withLabel ("LUFS")));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::offset, 1 }, "Reference start",
                                                       NormalisableRange<float> (0.0f, 600.0f, 0.01f), 0.0f,
                                                       AudioParameterFloatAttributes().withLabel ("s")));
    return layout;
}

bool LuppProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void LuppProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate.store (sampleRate);
    refBuffer.setSize (2, samplesPerBlock, false, true, false);

    meterMix.prepare (sampleRate, 2);
    meterRef.prepare (sampleRate, 2);

    abSmooth.reset (sampleRate, 0.03);            // 30 ms crossfade between A and B
    abSmooth.setCurrentAndTargetValue (abParam->load() > 0.5f ? 1.0f : 0.0f);

    mixGainSmooth.reset (sampleRate, 0.25);
    refGainSmooth.reset (sampleRate, 0.25);
    mixGainSmooth.setCurrentAndTargetValue (1.0f);
    refGainSmooth.setCurrentAndTargetValue (1.0f);

    library.setHostSampleRate (sampleRate);
    analyser.setSampleRate (sampleRate);
}

void LuppProcessor::toggleAB()
{
    if (auto* p = params.getParameter (ParamIDs::ab))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
        p->endChangeGesture();
    }
}

void LuppProcessor::computeTargetGains (float& mixDb, float& refDb) const
{
    mixDb = 0.0f;
    refDb = 0.0f;

    const float mixLufs = meterMix.integrated();
    const float refLufs = library.activeIntegratedLufs();
    const float target  = targetParam->load();

    switch ((MatchMode) (int) matchParam->load())
    {
        case MatchMode::Off:
            break;

        case MatchMode::RefToMix:   // B is turned to the loudness of A
            if (valid (mixLufs) && valid (refLufs)) refDb = mixLufs - refLufs;
            break;

        case MatchMode::MixToRef:   // A is turned to the loudness of B
            if (valid (mixLufs) && valid (refLufs)) mixDb = refLufs - mixLufs;
            break;

        case MatchMode::Target:     // both to a fixed target
            if (valid (mixLufs)) mixDb = target - mixLufs;
            if (valid (refLufs)) refDb = target - refLufs;
            break;

        case MatchMode::Quietest:   // both down to the quietest of all tracks
        {
            float quietest = library.quietestIntegratedLufs();
            if (valid (mixLufs) && (! valid (quietest) || mixLufs < quietest))
                quietest = mixLufs;
            if (valid (quietest))
            {
                if (valid (mixLufs)) mixDb = quietest - mixLufs;
                if (valid (refLufs)) refDb = quietest - refLufs;
            }
            break;
        }
    }

    mixDb = juce::jlimit (-kMaxMatchGainDb, kMaxMatchGainDb, mixDb);
    refDb = juce::jlimit (-kMaxMatchGainDb, kMaxMatchGainDb, refDb);
}

void LuppProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();

    // Offline render / bounce: pass the mix through untouched, so L.U.P.P can
    // never end up printed into a bounce by mistake.
    if (isNonRealtime())
        return;

    if (resetRequested.exchange (false))
    {
        meterMix.resetIntegrated();
        meterRef.resetIntegrated();
    }

    // A different reference: its live meter starts over
    if (const int id = library.getActiveId(); id != lastActiveId)
    {
        lastActiveId = id;
        meterRef.reset();
        analyser.resetLive (SpectrumAnalyser::B);
    }

    if (refBuffer.getNumSamples() < numSamples)
        refBuffer.setSize (2, numSamples, false, false, true);   // only if the host lied in prepareToPlay

    // --- Host transport -------------------------------------------------------
    bool playing = false;
    juce::int64 hostSample = 0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying() || pos->getIsRecording();
            if (auto t = pos->getTimeInSamples())
                hostSample = *t;
        }
    hostPlaying.store (playing);
    hostPositionSeconds.store ((double) hostSample / getSampleRate());

    // --- Reference (B) --------------------------------------------------------
    const double sr = getSampleRate();
    const auto refStart = hostSample - (juce::int64) std::llround (offsetParam->load() * sr);
    bool haveRef = false;
    if (playing)
        haveRef = library.readActive (refBuffer, refStart, numSamples);
    if (! haveRef)
        refBuffer.clear (0, numSamples);
    refPositionSeconds.store (std::max<double> (0.0, (double) refStart / sr));

    // --- Metering (before matching gain, so matching never feeds back) --------
    meterMix.process (buffer.getArrayOfReadPointers(), 2, numSamples);
    if (playing && haveRef)
        meterRef.process (refBuffer.getArrayOfReadPointers(), 2, numSamples);

    // --- Spectrum (also before matching gain; the display normalises by loudness) --
    analyser.push (SpectrumAnalyser::A, buffer.getReadPointer (0), buffer.getReadPointer (1), numSamples);
    if (playing && haveRef)
        analyser.push (SpectrumAnalyser::B, refBuffer.getReadPointer (0), refBuffer.getReadPointer (1), numSamples);

    // --- Loudness matching ----------------------------------------------------
    float mixDb, refDb;
    computeTargetGains (mixDb, refDb);
    appliedMixGainDb.store (mixDb);
    appliedRefGainDb.store (refDb);
    mixGainSmooth.setTargetValue (juce::Decibels::decibelsToGain (mixDb));
    refGainSmooth.setTargetValue (juce::Decibels::decibelsToGain (refDb));

    // --- A/B crossfade + monitor mode ------------------------------------------
    abSmooth.setTargetValue (abParam->load() > 0.5f ? 1.0f : 0.0f);
    const auto monitor = (MonitorMode) (int) monitorParam->load();

    auto* outL = buffer.getWritePointer (0);
    auto* outR = buffer.getWritePointer (1);
    const auto* refL = refBuffer.getReadPointer (0);
    const auto* refR = refBuffer.getReadPointer (1);

    for (int i = 0; i < numSamples; ++i)
    {
        const float x  = abSmooth.getNextValue();
        const float ga = std::cos (x * juce::MathConstants<float>::halfPi) * mixGainSmooth.getNextValue();
        const float gb = std::sin (x * juce::MathConstants<float>::halfPi) * refGainSmooth.getNextValue();

        float l = outL[i] * ga + refL[i] * gb;
        float r = outR[i] * ga + refR[i] * gb;

        switch (monitor)
        {
            case MonitorMode::Stereo: break;
            case MonitorMode::Mono:  { const float m = 0.5f * (l + r); l = r = m; break; }
            case MonitorMode::Left:  r = l; break;
            case MonitorMode::Right: l = r; break;
            case MonitorMode::Sides: { const float s = 0.5f * (l - r); l = s; r = s; break; }
        }

        outL[i] = l;
        outR[i] = r;
    }
}

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

void LuppProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = params.copyState();
    juce::ValueTree refs ("References");

    const auto entries = library.getEntries();
    int activeIndex = -1;
    for (size_t i = 0; i < entries.size(); ++i)
    {
        const auto& e = entries[i];
        juce::ValueTree t ("Reference");
        t.setProperty ("path", e.file.getFullPathName(), nullptr);
        t.setProperty ("lufs", e.hasLoudness() ? (double) e.integratedLufs : -1000.0, nullptr);
        t.setProperty ("lra", (double) e.loudnessRange, nullptr);
        t.setProperty ("peak", (double) e.samplePeakDb, nullptr);
        t.setProperty ("length", e.lengthSeconds, nullptr);
        t.setProperty ("modTime", e.fileModTime, nullptr);
        t.setProperty ("visible", e.visible, nullptr);
        t.setProperty ("corridor", e.inCorridor, nullptr);
        if (! e.spectrumDb.empty())
            t.setProperty ("spectrum", juce::MemoryBlock (e.spectrumDb.data(), e.spectrumDb.size() * sizeof (float)).toBase64Encoding(), nullptr);
        refs.appendChild (t, nullptr);
        if (e.id == library.getActiveId())
            activeIndex = (int) i;
    }
    refs.setProperty ("active", activeIndex, nullptr);

    state.removeChild (state.getChildWithName ("References"), nullptr);
    state.appendChild (refs, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void LuppProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType (params.state.getType()))
        return;

    auto refs = state.getChildWithName ("References");
    state.removeChild (refs, nullptr);
    params.replaceState (state);

    library.clear();
    for (const auto& t : refs)
    {
        ReferenceEntry e;
        e.file = juce::File (t.getProperty ("path").toString());
        const double lufs = t.getProperty ("lufs", -1000.0);
        e.integratedLufs = lufs > -999.0 ? (float) lufs : std::numeric_limits<float>::quiet_NaN();
        e.loudnessRange = (float) (double) t.getProperty ("lra", 0.0);
        e.samplePeakDb = (float) (double) t.getProperty ("peak", -100.0);
        e.lengthSeconds = t.getProperty ("length", 0.0);
        e.fileModTime = (juce::int64) t.getProperty ("modTime", 0);
        e.visible = t.getProperty ("visible", false);
        e.inCorridor = t.getProperty ("corridor", true);
        juce::MemoryBlock spec;
        if (spec.fromBase64Encoding (t.getProperty ("spectrum").toString())
            && spec.getSize() == sizeof (float) * (size_t) SpectrumCore::kGridSize)
        {
            e.spectrumDb.resize ((size_t) SpectrumCore::kGridSize);
            std::memcpy (e.spectrumDb.data(), spec.getData(), spec.getSize());
        }
        library.restoreEntry (e);
    }

    const int activeIndex = refs.getProperty ("active", -1);
    const auto entries = library.getEntries();
    if (juce::isPositiveAndBelow (activeIndex, (int) entries.size()))
        library.setActive (entries[(size_t) activeIndex].id);
}

juce::AudioProcessorEditor* LuppProcessor::createEditor()
{
    return new LuppEditor (*this);
}

} // namespace lupp

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new lupp::LuppProcessor();
}
