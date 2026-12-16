#include "ui/ViewData.h"

namespace lupp
{

namespace
{
    constexpr float kNormaliseTo = -14.0f;
    const juce::Colour extraColours[] = { juce::Colour (0xff9b7bff), juce::Colour (0xffffb547), juce::Colour (0xffa3e635) };
}

ViewSettings ViewSettings::load (const juce::ValueTree& s)
{
    ViewSettings v;
    v.page       = juce::jlimit (0, (int) kNumPages - 1, (int) s.getProperty ("viewPage", v.page));
    v.split      = s.getProperty ("viewSplit", v.split);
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
    s.setProperty ("viewSplit", split, nullptr);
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
            colours[e.id] = extraColours[extra++];
    }
    return colours;
}

ViewData::ViewData (LuppProcessor& p) : proc (p)
{
    view = ViewSettings::load (proc.params.state);
    proc.analyser.setLiveResponse (view.liveSeconds());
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
