#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "ReferenceLibrary.h"
#include "dsp/LoudnessMeter.h"
#include "dsp/SpectrumAnalyser.h"
#include "dsp/BandIsolator.h"
#include "dsp/TruePeak.h"
#include "dsp/History.h"
#include "dsp/StreamingTargets.h"

namespace lupp
{

namespace ParamIDs
{
    inline constexpr auto ab        = "ab";
    inline constexpr auto monitor   = "monitor";
    inline constexpr auto matchMode = "matchMode";
    inline constexpr auto target    = "target";
    inline constexpr auto offset    = "offset";
    inline constexpr auto bandOn    = "bandOn";
    inline constexpr auto bandMode  = "bandMode";
    inline constexpr auto bandLow   = "bandLow";
    inline constexpr auto bandHigh  = "bandHigh";
    inline constexpr auto bandSlope = "bandSlope";
    inline constexpr auto refMode   = "refMode";
    inline constexpr auto stream    = "streamPreview";
}

enum class MonitorMode { Stereo = 0, Mono, Left, Right, Sides };
enum class MatchMode   { Off = 0, RefToMix, MixToRef, Target, Quietest };
enum class RefMode     { Sync = 0, Loop };

class LuppProcessor : public juce::AudioProcessor
{
public:
    LuppProcessor();
    ~LuppProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "L.U.P.P"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- shared with the editor ------------------------------------------------
    juce::AudioProcessorValueTreeState params;
    juce::AudioFormatManager formatManager;
    ReferenceLibrary library { formatManager };

    LoudnessMeter meterMix;   // A, measured before any matching gain
    LoudnessMeter meterRef;   // B, measured before any matching gain

    SpectrumAnalyser analyser;
    TruePeakMeter truePeakMix, truePeakRef;
    TimelineHistory historyMix;              // the mix on the project timeline

    void resetMeters()  { resetRequested.store (true); analyser.resetAverage(); }
    void clearHistory() { historyMix.clear(); }

    std::atomic<float> psrMix { std::numeric_limits<float>::quiet_NaN() }, psrRef { std::numeric_limits<float>::quiet_NaN() };
    std::atomic<float> truePeakMixDb { -100.0f }, truePeakRefDb { -100.0f };
    std::atomic<bool> loopActive { false };
    std::atomic<bool> blindSwap { false };   // blind test: the A/B switch is secretly reversed
    void toggleAB();
    void setParam (const char* id, float plainValue);   // message thread helper with host notification

    std::atomic<float> appliedMixGainDb { 0.0f }, appliedRefGainDb { 0.0f };
    std::atomic<bool>  hostPlaying { false };
    std::atomic<double> refPositionSeconds { 0.0 };
    std::atomic<double> hostPositionSeconds { 0.0 };
    std::atomic<double> currentSampleRate { 48000.0 };

    juce::String getFileWildcard() const { return formatManager.getWildcardForAllFormats(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void computeTargetGains (float& mixDb, float& refDb) const;

    juce::AudioBuffer<float> refBuffer, jumpScratch, loopScratch;
    void readReference (bool playing, juce::int64 hostSample, int numSamples, int& playedId);
    void applyWrapFade (int offset, int count);
    void updateHistories (bool playing, juce::int64 hostSample, int numSamples, bool refPlaying);

    // Loop mode state (audio thread only)
    bool wasLooping = false;
    juce::int64 loopAnchor = 0;
    int wrapFadeRemaining = 0;
    juce::int64 wrapContPos = 0;

    // PSR windows: true peak per 100 ms over the last 3 s
    std::array<float, 30> psrWindowMix {}, psrWindowRef {};
    int psrPosMix = 0, psrPosRef = 0;
    int64_t lastMixBlocks = 0, lastRefBlocks = 0;
    BandIsolator band;

    // Transport-jump crossfade state (audio thread only)
    bool wasPlaying = false;
    juce::int64 expectedRefStart = 0;
    juce::int64 fadeFromPos = 0;
    bool fadeFromValid = false;
    int fadeRemaining = 0, fadeLength = 240;
    juce::SmoothedValue<float> abSmooth, mixGainSmooth, refGainSmooth;
    std::atomic<bool> resetRequested { false };
    int lastPlayedId = -1;

    std::atomic<float>* abParam = nullptr;
    std::atomic<float>* monitorParam = nullptr;
    std::atomic<float>* matchParam = nullptr;
    std::atomic<float>* targetParam = nullptr;
    std::atomic<float>* offsetParam = nullptr;
    std::atomic<float>* bandOnParam = nullptr;
    std::atomic<float>* bandModeParam = nullptr;
    std::atomic<float>* bandLowParam = nullptr;
    std::atomic<float>* bandHighParam = nullptr;
    std::atomic<float>* bandSlopeParam = nullptr;
    std::atomic<float>* refModeParam = nullptr;
    std::atomic<float>* streamParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LuppProcessor)
};

} // namespace lupp
