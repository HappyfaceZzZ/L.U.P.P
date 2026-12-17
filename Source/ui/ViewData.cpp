#include "ui/ViewData.h"

namespace lupp
{

namespace
{
    constexpr float kNormaliseTo = -14.0f;
}

ViewSettings ViewSettings::load (const juce::ValueTree& s)
{
    ViewSettings v;
    v.page       = juce::jlimit (0, (int) kNumPages - 1, (int) s.getProperty ("viewPage", v.page));
    v.compareCorridor = s.getProperty ("viewCompareCorridor", v.compareCorridor);
    v.split      = s.getProperty ("viewSplit", v.split);
    v.difference = s.getProperty ("viewDifference", v.difference);
    v.dbRange    = juce::jlimit (0, 2, (int) s.getProperty ("viewDbRange", v.dbRange));
    v.live       = s.getProperty ("viewLive", v.live);
    v.tilt       = (float) (double) s.getProperty ("viewTilt", (double) v.tilt);
    v.smoothing  = juce::jlimit (0, 2, (int) s.getProperty ("viewSmoothing", v.smoothing));
    v.corridor   = s.getProperty ("viewCorridor", v.corridor);
    v.levelMatch = s.getProperty ("viewLevelMatch", v.levelMatch);
    v.speed      = juce::jlimit (0, 2, (int) s.getProperty ("viewSpeed", v.speed));
    v.midSide    = s.getProperty ("viewMidSide", v.midSide);
    v.showMixOnWaveform = s.getProperty ("viewMixWave", v.showMixOnWaveform);
    return v;
}

void ViewSettings::save (juce::ValueTree& s) const
{
    s.setProperty ("viewPage", page, nullptr);
    s.setProperty ("viewCompareCorridor", compareCorridor, nullptr);
    s.setProperty ("viewSplit", split, nullptr);
    s.setProperty ("viewDifference", difference, nullptr);
    s.setProperty ("viewDbRange", dbRange, nullptr);
    s.setProperty ("viewLive", live, nullptr);
    s.setProperty ("viewTilt", (double) tilt, nullptr);
    s.setProperty ("viewSmoothing", smoothing, nullptr);
    s.setProperty ("viewCorridor", corridor, nullptr);
    s.setProperty ("viewLevelMatch", levelMatch, nullptr);
    s.setProperty ("viewSpeed", speed, nullptr);
    s.setProperty ("viewMidSide", midSide, nullptr);
    s.setProperty ("viewMixWave", showMixOnWaveform, nullptr);
}

std::map<int, juce::Colour> assignCurveColours (const std::vector<ReferenceEntry>& entries, int activeId)
{
    std::map<int, juce::Colour> colours;
    int extra = 0;
    for (const auto& e : entries)
    {
        if (e.id == activeId)
            colours[e.id] = theme::ref;
        else if (e.visible && extra < ReferenceLibrary::kMaxExtraVisible)
            colours[e.id] = theme::extraCurveColours[extra++];
    }
    return colours;
}

ViewData::ViewData (LuppProcessor& p) : proc (p)
{
    view = ViewSettings::load (proc.params.state);
    proc.analyser.setLiveResponse (view.liveSeconds());
    loadSnapshots();
}

bool ViewData::takeSnapshot()
{
    const Profile* p = mixProfile();
    if (p == nullptr && snap.hasAverageA) p = &snap.averageA;
    if (p == nullptr) return false;

    MixSnapshot s;
    s.profile = std::make_shared<Profile> (*p);
    s.lufs = mixLufs;
    s.name = "Snapshot " + juce::Time::getCurrentTime().formatted ("%H:%M");
    snapshots.push_back (s);
    while ((int) snapshots.size() > kMaxSnapshots)
        snapshots.erase (snapshots.begin());
    saveSnapshots();
    return true;
}

void ViewData::clearSnapshots()
{
    snapshots.clear();
    saveSnapshots();
}

void ViewData::saveSnapshots()
{
    auto& state = proc.params.state;
    state.removeChild (state.getChildWithName ("Snapshots"), nullptr);
    juce::ValueTree t ("Snapshots");
    for (auto& s : snapshots)
    {
        juce::ValueTree c ("Snapshot");
        c.setProperty ("name", s.name, nullptr);
        c.setProperty ("lufs", std::isnan (s.lufs) ? -1000.0 : (double) s.lufs, nullptr);
        c.setProperty ("profile", profileToString (*s.profile), nullptr);
        c.setProperty ("hasDyn", s.profile->hasDynamics, nullptr);
        t.appendChild (c, nullptr);
    }
    state.appendChild (t, nullptr);
}

void ViewData::loadSnapshots()
{
    snapshots.clear();
    for (const auto& c : proc.params.state.getChildWithName ("Snapshots"))
    {
        auto prof = profileFromString (c.getProperty ("profile").toString(), c.getProperty ("hasDyn", false));
        if (prof == nullptr) continue;
        MixSnapshot s;
        s.name = c.getProperty ("name").toString();
        const double l = c.getProperty ("lufs", -1000.0);
        s.lufs = l > -999.0 ? (float) l : std::numeric_limits<float>::quiet_NaN();
        s.profile = prof;
        snapshots.push_back (s);
    }
}

void ViewData::refresh()
{
    proc.analyser.getSnapshot (snap);
    entries = proc.library.getEntries();
    activeId = proc.library.getActiveId();
    active = nullptr;
    for (auto& e : entries)
        if (e.id == activeId) active = &e;
    colours = assignCurveColours (entries, activeId);

    mixLufs = proc.meterMix.integrated();
    playing = proc.hostPlaying.load();
    looping = proc.loopActive.load();
    hostPos = proc.hostPositionSeconds.load();
    refPos = proc.refPositionSeconds.load();
    offset = proc.params.getRawParameterValue (ParamIDs::offset)->load();
}

float ViewData::offsetFor (float lufs) const
{
    return (view.levelMatch && ! std::isnan (lufs) && lufs > -70.0f) ? kNormaliseTo - lufs : 0.0f;
}

const Profile* ViewData::mixProfile() const
{
    if (view.live) return snap.hasLiveA ? &snap.liveA : nullptr;
    return snap.hasAverageA ? &snap.averageA : nullptr;
}

const Profile* ViewData::refProfile (const ReferenceEntry& e) const
{
    if (e.id == activeId && view.live)
        return snap.hasLiveB ? &snap.liveB : nullptr;
    return e.hasSpectrum() ? e.profile.get() : nullptr;
}

std::optional<float> ViewData::bandDifferenceDb (float loHz, float hiHz) const
{
    const auto* a = mixProfile();
    const auto* b = activeRefProfile();
    if (a == nullptr || b == nullptr || active == nullptr)
        return std::nullopt;

    const float offA = mixOffset(), offB = offsetFor (active->integratedLufs);
    double pa = 0.0, pb = 0.0;
    int n = 0;
    for (int i = 0; i < kSpectrumGridSize; ++i)
    {
        const float f = SpectrumCore::gridFrequency (i);
        if (f < loHz || f > hiHz) continue;
        pa += std::pow (10.0, (a->powerDb[(size_t) i] + offA) / 10.0);
        pb += std::pow (10.0, (b->powerDb[(size_t) i] + offB) / 10.0);
        ++n;
    }
    if (n == 0 || pa <= 0.0 || pb <= 0.0)
        return std::nullopt;
    return (float) (10.0 * std::log10 (pb / pa));
}

} // namespace lupp
