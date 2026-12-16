#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include <memory>
#include <vector>

namespace lupp
{

// One reference track in the list.
struct ReferenceEntry
{
    enum class Status { Pending, Analysing, Ready, Error };

    int id = 0;                       // stable id (indices shift when the list changes)
    juce::File file;
    juce::String name;
    Status status = Status::Pending;
    juce::String error;

    float integratedLufs = std::numeric_limits<float>::quiet_NaN();
    float loudnessRange  = 0.0f;
    float samplePeakDb   = -100.0f;
    double lengthSeconds = 0.0;
    juce::int64 fileModTime = 0;      // used to trust cached analysis on project reload

    std::vector<float> spectrumDb;    // long-term average spectrum on SpectrumCore's grid (empty until analysed)
    bool visible = false;             // drawn as its own curve in the analyser (the active one always is)
    bool inCorridor = true;           // part of the "genre corridor" average

    bool hasLoudness() const { return status == Status::Ready && ! std::isnan (integratedLufs); }
    bool hasSpectrum() const { return status == Status::Ready && ! spectrumDb.empty(); }
};

// Decoded audio of the active reference, resampled to the host rate, always stereo.
struct ReferenceAudio
{
    int entryId = 0;
    double sampleRate = 0.0;
    juce::int64 length = 0;           // valid samples (the buffer has extra zero padding)
    juce::AudioBuffer<float> buffer;
};

// Holds the reference list, analyses loudness of every reference in the background and
// keeps the active reference decoded in RAM for the audio thread.
class ReferenceLibrary : public juce::ChangeBroadcaster,
                         private juce::Thread
{
public:
    static constexpr int kMaxReferences = 16;
    static constexpr int kMaxExtraVisible = 3;   // + the active reference = 4 curves

    explicit ReferenceLibrary (juce::AudioFormatManager& formats);
    ~ReferenceLibrary() override;

    // --- message thread -------------------------------------------------------
    void setHostSampleRate (double rate);

    // Adds files (up to kMaxReferences in total). Returns how many were added.
    int addFiles (const juce::StringArray& paths);
    void restoreEntry (const ReferenceEntry& cached);   // used when loading plugin state
    void removeEntry (int id);
    void moveEntry (int id, int newIndex);
    void clear();

    void setActive (int id);
    bool setVisible (int id, bool shouldBeVisible);   // false if the limit is reached
    void setInCorridor (int id, bool inCorridor);
    int getActiveId() const { return activeId.load(); }

    std::vector<ReferenceEntry> getEntries() const;
    bool isActiveLoaded() const;

    // Allocates the scratch space used for crossfades (call from prepareToPlay)
    void prepareAudio (double sampleRate, int maxBlockSize);

    // --- audio thread ---------------------------------------------------------
    // Copies reference audio for [startSample, startSample + numSamples) into dest
    // (positions outside the file are silence). When the reference was just switched,
    // the previous one is crossfaded out over ~10 ms. Never blocks.
    // Returns the entry id of the audio that is playing, 0 if none, -1 if the
    // loader held the lock this block (dest is silent then).
    int readActive (juce::AudioBuffer<float>& dest, juce::int64 startSample, int numSamples);

    // Plain read of the current reference at any position (no switch crossfade).
    // Used to continue the old position while crossfading after a transport jump.
    bool readAt (juce::AudioBuffer<float>& dest, juce::int64 startSample, int numSamples) const;

    juce::int64 activeLengthSamples() const { return activeLength.load(); }

    // Loudness values the processor uses for matching (NaN when unknown)
    float activeIntegratedLufs() const  { return activeLufs.load(); }
    float quietestIntegratedLufs() const { return quietestLufs.load(); }

private:
    void run() override;
    void loadActive();
    void analysePending();
    void updateDerivedLoudness();   // call with entriesLock held

    std::unique_ptr<juce::AudioFormatReader> openReader (const juce::File& f);
    static void analyse (const juce::AudioBuffer<float>& audio, double rate, ReferenceEntry& into);

    juce::AudioFormatManager& formatManager;

    mutable juce::CriticalSection entriesLock;
    std::vector<ReferenceEntry> entries;
    int nextId = 1;

    std::atomic<int> activeId { 0 };
    std::atomic<double> hostRate { 0.0 };
    std::atomic<bool> reloadRequested { false };

    mutable juce::SpinLock audioLock;            // only held for pointer swaps / block copies
    std::shared_ptr<ReferenceAudio> activeAudio;
    std::shared_ptr<ReferenceAudio> previousAudio;   // being crossfaded out after a switch
    std::atomic<juce::int64> activeLength { 0 };
    juce::AudioBuffer<float> switchScratch;
    int switchFadePos = 0, switchFadeLength = 480;
    std::atomic<bool> previousFinished { false };

    void releaseFinishedPrevious();

    std::atomic<float> activeLufs { std::numeric_limits<float>::quiet_NaN() };
    std::atomic<float> quietestLufs { std::numeric_limits<float>::quiet_NaN() };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReferenceLibrary)
};

} // namespace lupp
