#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include <memory>
#include <vector>
#include <optional>
#include <array>
#include "dsp/SpectrumCore.h"

namespace lupp
{

// Min/max envelope of a whole file for the waveform view
struct WaveformOverview
{
    double bucketSeconds = 0.01;
    std::vector<float> minimum, maximum;
};

// One reference track in the list.
struct ReferenceEntry
{
    enum class Status { Pending, Analysing, Ready, Error };
    static constexpr int kNumCues = 4;

    int id = 0;                       // stable id (indices shift when the list changes)
    juce::File file;
    juce::String name;
    Status status = Status::Pending;
    juce::String error;

    // Analysis of the whole file
    float integratedLufs = std::numeric_limits<float>::quiet_NaN();
    float loudnessRange  = 0.0f;
    float samplePeakDb   = -100.0f;
    float truePeakDb     = -100.0f;
    float maxShortTerm   = -100.0f;
    double lengthSeconds = 0.0;
    juce::int64 fileModTime = 0;      // used to trust cached analysis on project reload

    std::shared_ptr<const Profile> profile;                    // spectrum, stereo, correlation, band dynamics
    std::shared_ptr<const std::vector<float>> shortTermHistory; // 100 ms slots, file timeline
    std::shared_ptr<const std::vector<float>> psrHistory;       // 100 ms slots, file timeline
    std::shared_ptr<const WaveformOverview> overview;          // not saved; rebuilt when needed

    // User settings
    bool visible = false;             // drawn as its own curve (the active one always is)
    bool inCorridor = true;           // part of the "genre corridor" average
    std::array<double, kNumCues> cues { -1.0, -1.0, -1.0, -1.0 };   // seconds in the file, < 0 = unset
    double loopStart = 0.0, loopEnd = 0.0;                          // seconds, valid when end > start

    bool hasLoudness() const { return status == Status::Ready && ! std::isnan (integratedLufs); }
    bool hasSpectrum() const { return status == Status::Ready && profile != nullptr; }
    bool hasLoop() const     { return loopEnd > loopStart + 0.05; }

    juce::ValueTree toValueTree() const;
    static ReferenceEntry fromValueTree (const juce::ValueTree&);
};

// Compact text form of a Profile (used for references and mix snapshots in the state)
juce::String profileToString (const Profile&);
std::shared_ptr<Profile> profileFromString (const juce::String&, bool hasDynamics);

// Decoded audio of the active reference, resampled to the host rate, always stereo.
struct ReferenceAudio
{
    int entryId = 0;
    double sampleRate = 0.0;
    juce::int64 length = 0;           // valid samples (the buffer has extra zero padding)
    juce::AudioBuffer<float> buffer;
};

// Holds the reference list, analyses every reference in the background and keeps
// the active reference decoded in RAM for the audio thread.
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

    int addFiles (const juce::StringArray& paths);   // up to kMaxReferences in total; returns how many were added
    void restoreEntry (const ReferenceEntry& cached);
    void removeEntry (int id);
    void moveEntry (int id, int newIndex);
    void clear();

    void setActive (int id);
    int getActiveId() const { return activeId.load(); }
    bool setVisible (int id, bool shouldBeVisible);   // false if the limit is reached
    void setInCorridor (int id, bool inCorridor);
    void setCue (int id, int cueIndex, double seconds);      // seconds < 0 clears
    void setLoop (int id, double startSeconds, double endSeconds);
    void relink (int id, const juce::File& newFile);         // point an entry at another file and re-analyse

    std::vector<ReferenceEntry> getEntries() const;
    std::optional<ReferenceEntry> getActiveEntry() const;
    bool isActiveLoaded() const;

    // Allocates the scratch space used for crossfades (call from prepareToPlay)
    void prepareAudio (double sampleRate, int maxBlockSize);

    // --- audio thread ---------------------------------------------------------
    // Copies reference audio for [startSample, startSample + numSamples) into dest
    // (positions outside the file are silence). When the reference was just switched,
    // the previous one is crossfaded out over ~10 ms. Never blocks.
    // Returns the entry id of the audio that is playing, 0 if none, -1 if the
    // loader held the lock this block (dest is silent then).
    int readActive (juce::AudioBuffer<float>& dest, juce::int64 startSample, int numSamples, int destOffset = 0);

    // Plain read of the current reference at any position (no switch crossfade).
    bool readAt (juce::AudioBuffer<float>& dest, juce::int64 startSample, int numSamples, int destOffset = 0) const;

    juce::int64 activeLengthSamples() const { return activeLength.load(); }

    // Loop region of the active reference in host-rate samples (start >= end: no loop)
    juce::int64 activeLoopStart() const { return loopStartSamples.load(); }
    juce::int64 activeLoopEnd() const   { return loopEndSamples.load(); }

    // Loudness values the processor uses (NaN when unknown)
    float activeIntegratedLufs() const   { return activeLufs.load(); }
    float activeTruePeakDb() const       { return activeTruePeak.load(); }
    float quietestIntegratedLufs() const { return quietestLufs.load(); }

    // Full analysis of a decoded stereo buffer (also used by the tests)
    static void analyse (const juce::AudioBuffer<float>& audio, int numSamples, double rate, ReferenceEntry& into);
    static std::shared_ptr<const WaveformOverview> makeOverview (const juce::AudioBuffer<float>& audio, int numSamples, double rate);

private:
    void run() override;
    void loadActive();
    void analysePending();
    void updateDerived();   // call with entriesLock held
    void releaseFinishedPrevious();
    std::unique_ptr<juce::AudioFormatReader> openReader (const juce::File& f);
    static void copyResults (const ReferenceEntry& from, ReferenceEntry& to);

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

    std::atomic<float> activeLufs { std::numeric_limits<float>::quiet_NaN() };
    std::atomic<float> activeTruePeak { -100.0f };
    std::atomic<float> quietestLufs { std::numeric_limits<float>::quiet_NaN() };
    std::atomic<juce::int64> loopStartSamples { 0 }, loopEndSamples { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReferenceLibrary)
};

} // namespace lupp
