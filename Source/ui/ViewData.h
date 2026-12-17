#pragma once

// One snapshot of everything the pages draw, refreshed once per GUI frame, plus
// the view options that are shared between pages and saved with the project.

#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <optional>
#include "PluginProcessor.h"
#include "ui/Theme.h"

namespace lupp
{

struct ViewSettings
{
    enum Page { Compare = 0, Playback, Spectrum, Correlation, Stereo, Dynamics, Loudness, kNumPages };

    int page = Compare;
    bool compareCorridor = false;  // compare page: target is the corridor instead of the active reference
    bool split = false;        // spectrum: false = overlay
    bool difference = false;   // spectrum: one B-A curve instead of the spectra (wins over split)
    int dbRange = 0;           // spectrum: 0 = 60 dB (difference +-12), 1 = 36 dB (+-8), 2 = 24 dB (+-5)
    bool live = false;         // false = long-term average
    float tilt = 4.5f;         // dB/octave around 1 kHz
    int smoothing = 1;         // 0 = 1/12 oct, 1 = 1/6 oct, 2 = 1/3 oct
    bool corridor = false;
    bool levelMatch = true;    // normalise every curve to the same loudness
    int speed = 1;             // live response: 0 fast, 1 medium, 2 slow
    bool midSide = false;      // stereo page: mid/side spectra instead of width
    bool showMixOnWaveform = true;

    static ViewSettings load (const juce::ValueTree& state);
    void save (juce::ValueTree& state) const;
    float liveSeconds() const      { return speed == 0 ? 0.08f : speed == 1 ? 0.3f : 1.2f; }
    float rangeDb() const          { return dbRange == 0 ? 60.0f : dbRange == 1 ? 36.0f : 24.0f; }
    float differenceRangeDb() const{ return dbRange == 0 ? 12.0f : dbRange == 1 ? 8.0f : 5.0f; }
    float smoothingOctaves() const { return smoothing == 0 ? 1.0f / 12.0f : smoothing == 1 ? 1.0f / 6.0f : 1.0f / 3.0f; }
};

// Colours of the reference curves: active = orange, up to three more visible ones
std::map<int, juce::Colour> assignCurveColours (const std::vector<ReferenceEntry>& entries, int activeId);

// The mix's spectrum/stereo profile frozen at one moment, for before/after comparisons
struct MixSnapshot
{
    juce::String name;
    std::shared_ptr<const Profile> profile;
    float lufs = std::numeric_limits<float>::quiet_NaN();
};

struct ViewData
{
    explicit ViewData (LuppProcessor& p);

    void refresh();
    void saveView()  { view.save (proc.params.state); proc.analyser.setLiveResponse (view.liveSeconds()); }

    // Mix snapshots (kept in the plugin state)
    static constexpr int kMaxSnapshots = 3;
    std::vector<MixSnapshot> snapshots;
    bool takeSnapshot();          // false if there is nothing to capture yet
    void clearSnapshots();
    void loadSnapshots();
    void saveSnapshots();

    LuppProcessor& proc;
    ViewSettings view;

    SpectrumAnalyser::Snapshot snap;
    std::vector<ReferenceEntry> entries;
    int activeId = 0;
    const ReferenceEntry* active = nullptr;     // points into entries
    std::map<int, juce::Colour> colours;

    float mixLufs = std::numeric_limits<float>::quiet_NaN();
    bool playing = false, looping = false;
    double hostPos = 0.0, refPos = 0.0, offset = 0.0;

    // Level offset that shows a curve as if the track were at -14 LUFS (when level match is on)
    float offsetFor (float lufs) const;
    float mixOffset() const { return offsetFor (mixLufs); }

    // Profile of the mix (live or average), or nullptr
    const Profile* mixProfile() const;
    // Profile of a reference: live for the active one in live mode, otherwise long-term
    const Profile* refProfile (const ReferenceEntry& e) const;
    const Profile* activeRefProfile() const { return active != nullptr ? refProfile (*active) : nullptr; }

    // B vs A in dB inside a frequency range (power average, level matched, no tilt)
    std::optional<float> bandDifferenceDb (float loHz, float hiHz) const;

    // Map of reference time (seconds in the file) to project time and back (Sync mode)
    double refToProject (double refSeconds) const { return refSeconds + offset; }
    double projectToRef (double projectSeconds) const { return projectSeconds - offset; }
};

} // namespace lupp
