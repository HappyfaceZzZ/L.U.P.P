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
    bandOnParam    = params.getRawParameterValue (ParamIDs::bandOn);
    bandModeParam  = params.getRawParameterValue (ParamIDs::bandMode);
    bandLowParam   = params.getRawParameterValue (ParamIDs::bandLow);
    bandHighParam  = params.getRawParameterValue (ParamIDs::bandHigh);
    bandSlopeParam = params.getRawParameterValue (ParamIDs::bandSlope);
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

    // Band isolation (logarithmic frequency ranges)
    auto logRange = [] (float start, float end)
    {
        return NormalisableRange<float> (start, end,
            [] (float s, float e, float v) { return s * std::pow (e / s, v); },
            [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); },
            [] (float, float, float v) { return v; });
    };
    auto hzAttributes = AudioParameterFloatAttributes()
        .withLabel ("Hz")
        .withStringFromValueFunction ([] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, 2) + " k" : String (juce::roundToInt (v)); })
        .withValueFromStringFunction ([] (const String& t) { const float v = t.getFloatValue(); return t.containsIgnoreCase ("k") ? v * 1000.0f : v; });

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::bandOn, 1 }, "Band", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::bandMode, 1 }, "Band mode", StringArray { "Solo", "Mute" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::bandLow, 1 }, "Band low", logRange (20.0f, 20000.0f), 250.0f, hzAttributes));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::bandHigh, 1 }, "Band high", logRange (20.0f, 20000.0f), 2500.0f, hzAttributes));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::bandSlope, 1 }, "Band slope", StringArray { "24 dB/oct", "48 dB/oct" }, 1));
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
    jumpScratch.setSize (2, samplesPerBlock, false, true, false);
    library.prepareAudio (sampleRate, samplesPerBlock);
    band.prepare (sampleRate, samplesPerBlock);
    fadeLength = juce::jmax (16, (int) std::lround (sampleRate * 0.005));   // 5 ms
    fadeRemaining = 0;
    wasPlaying = false;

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

void LuppProcessor::setParam (const char* id, float plainValue)
{
    if (auto* p = params.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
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


    if (refBuffer.getNumSamples() < numSamples)
    {
        // Only if the host lied in prepareToPlay
        refBuffer.setSize (2, numSamples, false, false, true);
        jumpScratch.setSize (2, numSamples, false, false, true);
    }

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

    // Crossfade over 5 ms whenever the reference position jumps, starts or stops,
    // so loops, locate and play/stop never click.
    if (playing && ! wasPlaying)            { fadeFromValid = false; fadeRemaining = fadeLength; }
    else if (! playing && wasPlaying)       { fadeFromValid = true; fadeFromPos = expectedRefStart; fadeRemaining = fadeLength; }
    else if (playing && refStart != expectedRefStart) { fadeFromValid = true; fadeFromPos = expectedRefStart; fadeRemaining = fadeLength; }

    int playedId = 0;
    if (playing)
        playedId = library.readActive (refBuffer, refStart, numSamples);
    else
        refBuffer.clear (0, numSamples);

    if (fadeRemaining > 0)
    {
        if (! (fadeFromValid && library.readAt (jumpScratch, fadeFromPos, numSamples)))
            jumpScratch.clear (0, numSamples);

        for (int ch = 0; ch < 2; ++ch)
        {
            auto* d = refBuffer.getWritePointer (ch);
            const auto* old = jumpScratch.getReadPointer (ch);
            for (int i = 0; i < numSamples; ++i)
            {
                const float w = juce::jlimit (0.0f, 1.0f, (float) (fadeLength - fadeRemaining + i) / (float) fadeLength);
                d[i] = d[i] * w + old[i] * (1.0f - w);
            }
        }
        fadeFromPos += numSamples;
        fadeRemaining = juce::jmax (0, fadeRemaining - numSamples);
    }

    wasPlaying = playing;
    expectedRefStart = refStart + numSamples;
    refPositionSeconds.store (std::max<double> (0.0, (double) refStart / sr));

    // A different reference is now playing: its live meter and live spectrum start over
    if (playedId > 0 && playedId != lastPlayedId)
    {
        lastPlayedId = playedId;
        meterRef.reset();
        analyser.resetLive (SpectrumAnalyser::B);
    }
    const bool refPlaying = playing && playedId > 0;

    // --- Metering (before matching gain, so matching never feeds back) --------
    meterMix.process (buffer.getArrayOfReadPointers(), 2, numSamples);
    if (refPlaying)
        meterRef.process (refBuffer.getArrayOfReadPointers(), 2, numSamples);

    // --- Spectrum (also before matching gain; the display normalises by loudness) --
    analyser.push (SpectrumAnalyser::A, buffer.getReadPointer (0), buffer.getReadPointer (1), numSamples);
    if (refPlaying)
        analyser.push (SpectrumAnalyser::B, refBuffer.getReadPointer (0), refBuffer.getReadPointer (1), numSamples);

    // --- Loudness matching ----------------------------------------------------
    float mixDb, refDb;
    computeTargetGains (mixDb, refDb);
    appliedMixGainDb.store (mixDb);
    appliedRefGainDb.store (refDb);
    mixGainSmooth.setTargetValue (juce::Decibels::decibelsToGain (mixDb));
    refGainSmooth.setTargetValue (juce::Decibels::decibelsToGain (refDb));

    // --- A/B crossfade ----------------------------------------------------------
    abSmooth.setTargetValue (abParam->load() > 0.5f ? 1.0f : 0.0f);

    auto* outL = buffer.getWritePointer (0);
    auto* outR = buffer.getWritePointer (1);
    const auto* refL = refBuffer.getReadPointer (0);
    const auto* refR = refBuffer.getReadPointer (1);

    for (int i = 0; i < numSamples; ++i)
    {
        const float x  = abSmooth.getNextValue();
        const float ga = std::cos (x * juce::MathConstants<float>::halfPi) * mixGainSmooth.getNextValue();
        const float gb = std::sin (x * juce::MathConstants<float>::halfPi) * refGainSmooth.getNextValue();
        outL[i] = outL[i] * ga + refL[i] * gb;
        outR[i] = outR[i] * ga + refR[i] * gb;
    }

    // --- Band isolation (same for A and B) -----------------------------------------
    band.setParameters (bandOnParam->load() > 0.5f,
                        (BandIsolator::Mode) (int) bandModeParam->load(),
                        bandLowParam->load(), bandHighParam->load(),
                        (int) bandSlopeParam->load() == 1);
    band.process (buffer, numSamples);

    // --- Monitor mode -------------------------------------------------------------
    const auto monitor = (MonitorMode) (int) monitorParam->load();
    if (monitor != MonitorMode::Stereo)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            float l = outL[i], r = outR[i];
            switch (monitor)
            {
                case MonitorMode::Stereo: break;
                case MonitorMode::Mono:  { const float m = 0.5f * (l + r); l = r = m; break; }
                case MonitorMode::Left:  r = l; break;
                case MonitorMode::Right: l = r; break;
                case MonitorMode::Sides: { const float sd = 0.5f * (l - r); l = sd; r = sd; break; }
            }
            outL[i] = l;
            outR[i] = r;
        }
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
