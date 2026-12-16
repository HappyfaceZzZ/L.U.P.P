#include "ui/AnalyserPanel.h"

namespace lupp
{

using namespace theme;

namespace
{
    constexpr float kNormaliseTo = -14.0f;   // every curve is shown as if the track were at this loudness
    constexpr float kMinValidLufs = -70.0f;

    const juce::Colour extraColours[] = { juce::Colour (0xff9b7bff), juce::Colour (0xffffb547), juce::Colour (0xffa3e635) };

    juce::String noteName (float hz)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int midi = (int) std::lround (69.0 + 12.0 * std::log2 (hz / 440.0));
        return juce::String (names[(midi % 12 + 12) % 12]) + juce::String (midi / 12 - 1);
    }

    juce::String freqText (float hz)
    {
        return hz >= 1000.0f ? juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz"
                             : juce::String ((int) std::lround (hz)) + " Hz";
    }

    void styleToggle (juce::TextButton& b)
    {
        b.setClickingTogglesState (false);
        b.setColour (juce::TextButton::buttonOnColourId, panelHi.brighter (0.12f));
    }
}

// ---------------------------------------------------------------------------
// ViewSettings
// ---------------------------------------------------------------------------

ViewSettings ViewSettings::load (const juce::ValueTree& s)
{
    ViewSettings v;
    v.split      = s.getProperty ("viewSplit", v.split);
    v.live       = s.getProperty ("viewLive", v.live);
    v.tilt       = (float) (double) s.getProperty ("viewTilt", (double) v.tilt);
    v.smoothing  = s.getProperty ("viewSmoothing", v.smoothing);
    v.corridor   = s.getProperty ("viewCorridor", v.corridor);
    v.levelMatch = s.getProperty ("viewLevelMatch", v.levelMatch);
    v.speed      = s.getProperty ("viewSpeed", v.speed);
    return v;
}

void ViewSettings::save (juce::ValueTree& s) const
{
    s.setProperty ("viewSplit", split, nullptr);
    s.setProperty ("viewLive", live, nullptr);
    s.setProperty ("viewTilt", (double) tilt, nullptr);
    s.setProperty ("viewSmoothing", smoothing, nullptr);
    s.setProperty ("viewCorridor", corridor, nullptr);
    s.setProperty ("viewLevelMatch", levelMatch, nullptr);
    s.setProperty ("viewSpeed", speed, nullptr);
}

std::map<int, juce::Colour> assignCurveColours (const std::vector<ReferenceEntry>& entries, int activeId)
{
    std::map<int, juce::Colour> colours;
    int extra = 0;
    for (const auto& e : entries)
    {
        if (e.id == activeId)
            colours[e.id] = ref;
        else if (e.visible && extra < ReferenceLibrary::kMaxExtraVisible)
            colours[e.id] = extraColours[extra++];
    }
    return colours;
}

// ---------------------------------------------------------------------------
// AnalyserPanel
// ---------------------------------------------------------------------------

AnalyserPanel::AnalyserPanel (LuppProcessor& p) : proc (p)
{
    view = ViewSettings::load (proc.params.state);

    for (auto* b : { &overlayButton, &splitButton, &averageButton, &liveButton, &corridorButton, &levelButton })
    {
        styleToggle (*b);
        addAndMakeVisible (b);
    }

    overlayButton.onClick  = [this] { view.split = false; applyViewSettings(); };
    splitButton.onClick    = [this] { view.split = true;  applyViewSettings(); };
    averageButton.onClick  = [this] { view.live = false;  applyViewSettings(); };
    liveButton.onClick     = [this] { view.live = true;   applyViewSettings(); };
    corridorButton.onClick = [this] { view.corridor = ! view.corridor; applyViewSettings(); };
    levelButton.onClick    = [this] { view.levelMatch = ! view.levelMatch; applyViewSettings(); };

    overlayButton.setTooltip ("A and B in the same graph, with the difference shaded");
    splitButton.setTooltip ("A on top, references below");
    averageButton.setTooltip ("Long-term average: the whole reference file, and your mix since the last reset");
    liveButton.setTooltip ("What is playing right now");
    corridorButton.setTooltip ("Average and spread of all references marked for the corridor in the list");
    levelButton.setTooltip ("Show every curve as if the tracks were equally loud (by integrated LUFS)");

    auto setupBox = [this] (juce::ComboBox& box, juce::Label& label, const juce::String& text,
                            const juce::StringArray& items, int selectedIndex)
    {
        label.setText (text, juce::dontSendNotification);
        label.setFont (font (11.5f, true));
        label.setColour (juce::Label::textColourId, textDim);
        label.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (label);
        box.addItemList (items, 1);
        box.setSelectedItemIndex (selectedIndex, juce::dontSendNotification);
        addAndMakeVisible (box);
    };

    const float tilts[] = { 0.0f, 3.0f, 4.5f, 6.0f };
    int tiltIndex = 2;
    for (int i = 0; i < 4; ++i) if (std::abs (tilts[i] - view.tilt) < 0.01f) tiltIndex = i;

    setupBox (tiltBox, tiltLabel, "TILT", { "Tilt 0", "Tilt 3", "Tilt 4.5", "Tilt 6" }, tiltIndex);
    setupBox (smoothBox, smoothLabel, "SMOOTH", { "1/12 oct", "1/6 oct", "1/3 oct" }, view.smoothing);
    setupBox (speedBox, speedLabel, "SPEED", { "Fast", "Medium", "Slow" }, view.speed);

    tiltBox.onChange   = [this, tilts] { view.tilt = tilts[juce::jlimit (0, 3, tiltBox.getSelectedItemIndex())]; applyViewSettings(); };
    smoothBox.onChange = [this] { view.smoothing = smoothBox.getSelectedItemIndex(); applyViewSettings(); };
    speedBox.onChange  = [this] { view.speed = speedBox.getSelectedItemIndex(); applyViewSettings(); };

    tiltBox.setTooltip ("Tilt in dB/octave around 1 kHz. 4.5 makes a typical mix look roughly flat");
    smoothBox.setTooltip ("Smoothing in fractions of an octave");
    speedBox.setTooltip ("Response speed of the live curves");
    for (auto* l : { &tiltLabel, &smoothLabel, &speedLabel }) l->setVisible (false);

    applyViewSettings();
}

void AnalyserPanel::applyViewSettings()
{
    view.save (proc.params.state);
    proc.analyser.setLiveResponse (view.liveSeconds());

    overlayButton.setToggleState (! view.split, juce::dontSendNotification);
    splitButton.setToggleState (view.split, juce::dontSendNotification);
    averageButton.setToggleState (! view.live, juce::dontSendNotification);
    liveButton.setToggleState (view.live, juce::dontSendNotification);
    corridorButton.setToggleState (view.corridor, juce::dontSendNotification);
    levelButton.setToggleState (view.levelMatch, juce::dontSendNotification);
    speedBox.setEnabled (view.live);

    resized();
    update();
}

void AnalyserPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    auto bar = r.removeFromTop (28);

    auto place = [&] (juce::Component& c, int w) { c.setBounds (bar.removeFromLeft (w)); bar.removeFromLeft (4); };
    place (overlayButton, 66); place (splitButton, 50); bar.removeFromLeft (10);
    place (averageButton, 68); place (liveButton, 46); bar.removeFromLeft (10);
    place (corridorButton, 72); place (levelButton, 88);

    auto placeRight = [&] (juce::Component& box, int w) { box.setBounds (bar.removeFromRight (w)); bar.removeFromRight (6); };
    placeRight (speedBox, 86);
    placeRight (smoothBox, 84);
    placeRight (tiltBox, 92);

    r.removeFromTop (10);
    auto area = r.toFloat();
    if (view.split)
    {
        const float h = (area.getHeight() - 10.0f) * 0.5f;
        graphA = area.removeFromTop (h);
        area.removeFromTop (10.0f);
        graphB = area;
    }
    else
    {
        graphA = area;
        graphB = {};
    }
}

// ---------------------------------------------------------------------------
// Data
// ---------------------------------------------------------------------------

void AnalyserPanel::prepareCurve (Grid& g, float offsetDb) const
{
    // level offset + tilt around 1 kHz
    for (int i = 0; i < SpectrumCore::kGridSize; ++i)
        g[(size_t) i] += offsetDb + view.tilt * std::log2 (SpectrumCore::gridFrequency (i) / 1000.0f);

    // fractional-octave smoothing (the grid is uniform in log frequency)
    const float pointsPerOctave = (float) (SpectrumCore::kGridSize - 1) / std::log2 (SpectrumCore::kMaxHz / SpectrumCore::kMinHz);
    const int half = juce::jmax (0, (int) std::lround (view.smoothingOctaves() * pointsPerOctave * 0.5f));
    if (half == 0) return;

    Grid out {};
    for (int i = 0; i < SpectrumCore::kGridSize; ++i)
    {
        float sum = 0.0f; int n = 0;
        for (int k = std::max (0, i - half); k <= std::min (SpectrumCore::kGridSize - 1, i + half); ++k) { sum += g[(size_t) k]; ++n; }
        out[(size_t) i] = sum / (float) n;
    }
    g = out;
}

void AnalyserPanel::update()
{
    SpectrumAnalyser::Snapshot snap;
    proc.analyser.getSnapshot (snap);

    const auto entries = proc.library.getEntries();
    const int activeId = proc.library.getActiveId();
    const auto colours = assignCurveColours (entries, activeId);

    auto offsetFor = [this] (float lufs)
    {
        return (view.levelMatch && ! std::isnan (lufs) && lufs > kMinValidLufs) ? kNormaliseTo - lufs : 0.0f;
    };

    hint.clear();

    // A
    mixCurve.reset();
    hasRawMix = hasRawRef = false;
    const bool haveMix = view.live ? snap.hasLiveA : snap.hasAverageA;
    if (haveMix)
    {
        Curve c;
        c.db = view.live ? snap.liveA : snap.averageA;
        const float off = offsetFor (proc.meterMix.integrated());
        for (size_t i = 0; i < rawMix.size(); ++i) rawMix[i] = c.db[i] + off;
        hasRawMix = true;
        prepareCurve (c.db, off);
        c.colour = mix;
        c.name = "A  Mix";
        c.isMix = true;
        mixCurve = c;
    }
    else if (! view.live)
    {
        hint = "Play your mix to build its average spectrum";
    }

    // References: active first, then the extra visible ones
    refCurves.clear();
    auto addRef = [&] (const ReferenceEntry& e, bool isActive)
    {
        Curve c;
        if (isActive && view.live)
        {
            if (! snap.hasLiveB) return;
            c.db = snap.liveB;
        }
        else
        {
            if (! e.hasSpectrum()) return;
            std::copy (e.spectrumDb.begin(), e.spectrumDb.end(), c.db.begin());
        }
        if (isActive)
        {
            const float off = offsetFor (e.integratedLufs);
            for (size_t i = 0; i < rawRef.size(); ++i) rawRef[i] = c.db[i] + off;
            hasRawRef = true;
        }
        prepareCurve (c.db, offsetFor (e.integratedLufs));
        c.colour = colours.count (e.id) ? colours.at (e.id) : ref;
        c.name = e.name;
        c.isActiveRef = isActive;
        refCurves.push_back (c);
    };

    for (const auto& e : entries) if (e.id == activeId) addRef (e, true);
    for (const auto& e : entries) if (e.id != activeId && colours.count (e.id)) addRef (e, false);

    // Corridor: mean and spread of the marked references (long-term spectra)
    hasCorridor = false;
    corridorCount = 0;
    if (view.corridor)
    {
        std::vector<Grid> members;
        for (const auto& e : entries)
            if (e.inCorridor && e.hasSpectrum())
            {
                Grid g;
                std::copy (e.spectrumDb.begin(), e.spectrumDb.end(), g.begin());
                prepareCurve (g, offsetFor (e.integratedLufs));
                members.push_back (g);
            }

        corridorCount = (int) members.size();
        if (corridorCount > 0)
        {
            for (int i = 0; i < SpectrumCore::kGridSize; ++i)
            {
                float mean = 0.0f;
                for (auto& m : members) mean += m[(size_t) i];
                mean /= (float) corridorCount;
                float var = 0.0f;
                for (auto& m : members) var += (m[(size_t) i] - mean) * (m[(size_t) i] - mean);
                corridorMean[(size_t) i] = mean;
                corridorSpread[(size_t) i] = std::sqrt (var / (float) corridorCount);
            }
            hasCorridor = true;
        }
    }

    // B vs A inside the isolated band (power average, no tilt, no smoothing)
    bandDiffDb.reset();
    const auto band = readBand();
    if (band.on && hasRawMix && hasRawRef)
    {
        double pa = 0.0, pb = 0.0; int n = 0;
        for (int i = 0; i < SpectrumCore::kGridSize; ++i)
        {
            const float f = SpectrumCore::gridFrequency (i);
            if (f < band.lo || f > band.hi) continue;
            pa += std::pow (10.0, rawMix[(size_t) i] / 10.0);
            pb += std::pow (10.0, rawRef[(size_t) i] / 10.0);
            ++n;
        }
        if (n > 0 && pa > 0.0 && pb > 0.0)
            bandDiffDb = (float) (10.0 * std::log10 (pb / pa));
    }

    repaint();
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

float AnalyserPanel::xForFreq (float hz, juce::Rectangle<float> a) const
{
    return a.getX() + a.getWidth() * std::log (hz / SpectrumCore::kMinHz) / std::log (SpectrumCore::kMaxHz / SpectrumCore::kMinHz);
}

float AnalyserPanel::freqForX (float x, juce::Rectangle<float> a) const
{
    const float t = juce::jlimit (0.0f, 1.0f, (x - a.getX()) / a.getWidth());
    return SpectrumCore::kMinHz * std::pow (SpectrumCore::kMaxHz / SpectrumCore::kMinHz, t);
}

float AnalyserPanel::yForDb (float db, juce::Rectangle<float> a) const
{
    const float t = (db - kDbBottom) / (kDbTop - kDbBottom);
    return a.getBottom() - a.getHeight() * juce::jlimit (-0.05f, 1.05f, t);
}

float AnalyserPanel::valueAt (const Grid& g, float hz)
{
    const float pos = (float) (SpectrumCore::kGridSize - 1) * std::log (hz / SpectrumCore::kMinHz) / std::log (SpectrumCore::kMaxHz / SpectrumCore::kMinHz);
    const int i = juce::jlimit (0, SpectrumCore::kGridSize - 2, (int) std::floor (pos));
    const float f = juce::jlimit (0.0f, 1.0f, pos - (float) i);
    return g[(size_t) i] * (1.0f - f) + g[(size_t) i + 1] * f;
}

juce::Path AnalyserPanel::makeLine (const Grid& g, juce::Rectangle<float> a) const
{
    juce::Path p;
    for (int i = 0; i < SpectrumCore::kGridSize; ++i)
    {
        const float x = xForFreq (SpectrumCore::gridFrequency (i), a);
        const float y = yForDb (g[(size_t) i], a);
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    return p;
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

void AnalyserPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (panel);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (outline);
    g.drawRoundedRectangle (r, 10.0f, 1.0f);

    if (view.split)
    {
        drawGraph (g, graphA, true, false, "A  MIX");
        drawGraph (g, graphB, false, true, "B  REFERENCES");
    }
    else
    {
        drawGraph (g, graphA, true, true, {});
    }
}

void AnalyserPanel::drawGrid (juce::Graphics& g, juce::Rectangle<float> a)
{
    g.setGradientFill (juce::ColourGradient (background.brighter (0.04f), a.getX(), a.getY(),
                                             background, a.getX(), a.getBottom(), false));
    g.fillRoundedRectangle (a, 6.0f);

    // frequency lines
    for (float decade : { 10.0f, 100.0f, 1000.0f, 10000.0f })
        for (int m = 1; m <= 9; ++m)
        {
            const float f = decade * (float) m;
            if (f < SpectrumCore::kMinHz || f > SpectrumCore::kMaxHz) continue;
            const float x = xForFreq (f, a);
            g.setColour (juce::Colours::white.withAlpha (m == 1 ? 0.09f : 0.035f));
            g.drawVerticalLine ((int) x, a.getY(), a.getBottom());
        }

    g.setFont (font (10.5f));
    g.setColour (textFaint.brighter (0.3f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xForFreq (f, a);
        const auto label = f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f);
        g.drawText (label, juce::Rectangle<float> (x + 3.0f, a.getBottom() - 16.0f, 40.0f, 14.0f), juce::Justification::centredLeft);
    }

    // level lines every 12 dB
    for (float db = kDbTop - 12.0f; db > kDbBottom; db -= 12.0f)
    {
        const float y = yForDb (db, a);
        g.setColour (juce::Colours::white.withAlpha (0.045f));
        g.drawHorizontalLine ((int) y, a.getX(), a.getRight());
        g.setColour (textFaint.brighter (0.3f));
        g.drawText (juce::String ((int) db), juce::Rectangle<float> (a.getRight() - 34.0f, y - 7.0f, 30.0f, 14.0f),
                    juce::Justification::centredRight);
    }
}

void AnalyserPanel::drawFilled (juce::Graphics& g, const Grid& db, juce::Rectangle<float> a, juce::Colour c,
                                float fillAlpha, float lineWidth)
{
    auto line = makeLine (db, a);
    if (fillAlpha > 0.0f)
    {
        juce::Path fill (line);
        fill.lineTo (a.getRight(), a.getBottom());
        fill.lineTo (a.getX(), a.getBottom());
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (c.withAlpha (fillAlpha), a.getX(), a.getY() + a.getHeight() * 0.25f,
                                                 c.withAlpha (fillAlpha * 0.08f), a.getX(), a.getBottom(), false));
        g.fillPath (fill);
    }
    g.setColour (c);
    g.strokePath (line, juce::PathStrokeType (lineWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void AnalyserPanel::drawDifference (juce::Graphics& g, const Grid& a, const Grid& b, juce::Rectangle<float> area)
{
    // Shade between A and B: magenta where the reference has more energy, cyan where the mix has more
    juce::Path more, less;
    for (int i = 0; i < SpectrumCore::kGridSize - 1; ++i)
    {
        const float x0 = xForFreq (SpectrumCore::gridFrequency (i), area);
        const float x1 = xForFreq (SpectrumCore::gridFrequency (i + 1), area);
        const float a0 = yForDb (a[(size_t) i], area), a1 = yForDb (a[(size_t) i + 1], area);
        const float b0 = yForDb (b[(size_t) i], area), b1 = yForDb (b[(size_t) i + 1], area);

        juce::Path quad;
        quad.startNewSubPath (x0, a0);
        quad.lineTo (x1, a1);
        quad.lineTo (x1 + 0.5f, b1);
        quad.lineTo (x0, b0);
        quad.closeSubPath();

        const float diff = (b[(size_t) i] + b[(size_t) i + 1]) - (a[(size_t) i] + a[(size_t) i + 1]);
        (diff > 0.0f ? more : less).addPath (quad);
    }
    g.setColour (ref.withAlpha (0.30f));
    g.fillPath (more);
    g.setColour (mix.withAlpha (0.26f));
    g.fillPath (less);
}

void AnalyserPanel::drawGraph (juce::Graphics& g, juce::Rectangle<float> a, bool showMix, bool showRefs, const juce::String& title)
{
    if (a.isEmpty()) return;
    drawGrid (g, a);

    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (a.toNearestInt());

    const bool overlay = showMix && showRefs;

    // Corridor
    if (showRefs && hasCorridor)
    {
        juce::Path band;
        for (int i = 0; i < SpectrumCore::kGridSize; ++i)
        {
            const float x = xForFreq (SpectrumCore::gridFrequency (i), a);
            const float y = yForDb (corridorMean[(size_t) i] + juce::jmax (1.0f, corridorSpread[(size_t) i]), a);
            if (i == 0) band.startNewSubPath (x, y); else band.lineTo (x, y);
        }
        for (int i = SpectrumCore::kGridSize - 1; i >= 0; --i)
            band.lineTo (xForFreq (SpectrumCore::gridFrequency (i), a),
                         yForDb (corridorMean[(size_t) i] - juce::jmax (1.0f, corridorSpread[(size_t) i]), a));
        band.closeSubPath();
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.fillPath (band);

        auto meanLine = makeLine (corridorMean, a);
        juce::Path dashed;
        const float dashes[] = { 5.0f, 4.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, meanLine, dashes, 2);
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.fillPath (dashed);
    }

    // Extra references (lines only)
    if (showRefs)
        for (auto& c : refCurves)
            if (! c.isActiveRef)
                drawFilled (g, c.db, a, c.colour.withAlpha (0.9f), overlay ? 0.0f : 0.10f, 1.4f);

    const Curve* active = nullptr;
    for (auto& c : refCurves) if (c.isActiveRef) active = &c;

    if (overlay && active != nullptr && mixCurve.has_value())
        drawDifference (g, mixCurve->db, active->db, a);

    if (showRefs && active != nullptr)
        drawFilled (g, active->db, a, active->colour, overlay ? 0.08f : 0.32f, overlay ? 1.8f : 1.6f);

    if (showMix && mixCurve.has_value())
        drawFilled (g, mixCurve->db, a, mix, overlay ? 0.10f : 0.32f, overlay ? 2.0f : 1.6f);

    // Messages
    if (showMix && ! mixCurve.has_value() && hint.isNotEmpty())
    {
        g.setFont (font (13.0f));
        g.setColour (textDim);
        g.drawText (hint, a.withTrimmedBottom (showRefs ? a.getHeight() * 0.5f : 0.0f), juce::Justification::centred);
    }
    if (showRefs && refCurves.empty() && ! hasCorridor)
    {
        g.setFont (font (13.0f));
        g.setColour (textDim);
        g.drawText (proc.library.getEntries().empty() ? "Drop reference tracks in the list to compare"
                                                      : (view.live ? "Start playback to see the reference live" : "Analysing references..."),
                    a.withTrimmedTop (showMix ? a.getHeight() * 0.5f : 0.0f), juce::Justification::centred);
    }

    if (title.isNotEmpty())
    {
        g.setFont (font (11.5f, true));
        g.setColour (textDim);
        g.drawText (title, a.reduced (10.0f, 8.0f).removeFromTop (14.0f), juce::Justification::centredLeft);
    }

    drawBand (g, a, a == graphA);
    drawLegend (g, a, showMix, showRefs);
    drawHover (g, a, showMix, showRefs);
}

void AnalyserPanel::drawLegend (juce::Graphics& g, juce::Rectangle<float> a, bool showMix, bool showRefs)
{
    struct Item { juce::Colour c; juce::String text; bool dashed; };
    std::vector<Item> items;
    if (showMix && mixCurve.has_value()) items.push_back ({ mix, "Mix", false });
    if (showRefs)
    {
        for (auto& c : refCurves) items.push_back ({ c.colour, c.name, false });
        if (hasCorridor) items.push_back ({ juce::Colours::white.withAlpha (0.6f), "Corridor (" + juce::String (corridorCount) + ")", true });
    }
    if (items.empty()) return;

    g.setFont (font (11.5f));
    float y = a.getY() + 8.0f;
    if (readBand().on && a == graphA)
        y += 34.0f;   // leave room for the band chip
    for (auto& it : items)
    {
        auto row = juce::Rectangle<float> (a.getRight() - 210.0f, y, 170.0f, 16.0f);
        g.setColour (it.c);
        if (it.dashed)
            g.fillRect (row.getX(), row.getCentreY() - 0.75f, 10.0f, 1.5f);
        else
            g.fillRoundedRectangle (row.getX(), row.getCentreY() - 1.5f, 12.0f, 3.0f, 1.5f);
        g.setColour (text.withAlpha (0.85f));
        g.drawText (it.text, row.withTrimmedLeft (18.0f), juce::Justification::centredLeft, true);
        y += 17.0f;
    }
}

void AnalyserPanel::drawHover (juce::Graphics& g, juce::Rectangle<float> a, bool showMix, bool showRefs)
{
    if (! hover.has_value() || ! a.contains (*hover)) return;

    const float x = hover->x;
    const float hz = freqForX (x, a);
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.drawVerticalLine ((int) x, a.getY(), a.getBottom());

    juce::StringArray lines;
    std::vector<juce::Colour> colours;
    lines.add (freqText (hz) + "   " + noteName (hz));
    colours.push_back (text);

    std::optional<float> aDb, bDb;
    if (showMix && mixCurve.has_value()) { aDb = valueAt (mixCurve->db, hz); lines.add ("A   " + juce::String (*aDb, 1) + " dB"); colours.push_back (mix); }
    if (showRefs)
        for (auto& c : refCurves)
            if (c.isActiveRef) { bDb = valueAt (c.db, hz); lines.add ("B   " + juce::String (*bDb, 1) + " dB"); colours.push_back (c.colour); }
    if (aDb && bDb)
    {
        const float d = *bDb - *aDb;
        lines.add ("B-A " + juce::String (d > 0 ? "+" : "") + juce::String (d, 1) + " dB");
        colours.push_back (std::abs (d) < 1.0f ? good : text);
    }

    const float w = 132.0f, h = 8.0f + 16.0f * (float) lines.size();
    auto box = juce::Rectangle<float> (x + 12.0f, a.getY() + 10.0f, w, h);
    if (box.getRight() > a.getRight() - 4.0f) box.setX (x - 12.0f - w);

    g.setColour (panel.withAlpha (0.94f));
    g.fillRoundedRectangle (box, 6.0f);
    g.setColour (outline);
    g.drawRoundedRectangle (box, 6.0f, 1.0f);
    g.setFont (mono (12.0f, true));
    for (int i = 0; i < lines.size(); ++i)
    {
        g.setColour (colours[(size_t) i]);
        g.drawText (lines[i], box.reduced (10.0f, 4.0f).withY (box.getY() + 4.0f + 16.0f * (float) i).withHeight (16.0f),
                    juce::Justification::centredLeft);
    }
}

void AnalyserPanel::mouseMove (const juce::MouseEvent& e)
{
    hover = e.position;
    updateCursor (e.position);
    repaint();
}

void AnalyserPanel::mouseExit (const juce::MouseEvent&)
{
    hover.reset();
    repaint();
}

// ---------------------------------------------------------------------------
// Band isolation
// ---------------------------------------------------------------------------

AnalyserPanel::BandState AnalyserPanel::readBand() const
{
    BandState b;
    b.on    = proc.params.getRawParameterValue (ParamIDs::bandOn)->load() > 0.5f;
    b.mode  = (int) proc.params.getRawParameterValue (ParamIDs::bandMode)->load();
    b.lo    = proc.params.getRawParameterValue (ParamIDs::bandLow)->load();
    b.hi    = proc.params.getRawParameterValue (ParamIDs::bandHigh)->load();
    b.steep = (int) proc.params.getRawParameterValue (ParamIDs::bandSlope)->load() == 1;
    if (b.hi < b.lo) std::swap (b.lo, b.hi);
    return b;
}

void AnalyserPanel::writeBand (const BandState& b)
{
    auto set = [this] (const char* id, float v)
    {
        if (auto* p = proc.params.getParameter (id))
        {
            const float norm = p->convertTo0to1 (v);
            if (std::abs (p->getValue() - norm) > 1.0e-6f)
                p->setValueNotifyingHost (norm);
        }
    };
    float lo = juce::jlimit (20.0f, 20000.0f, juce::jmin (b.lo, b.hi));
    float hi = juce::jlimit (20.0f, 20000.0f, juce::jmax (b.lo, b.hi));
    if (hi < lo * 1.12f) { const float c = std::sqrt (lo * hi); lo = c / 1.06f; hi = c * 1.06f; }
    set (ParamIDs::bandLow, lo);
    set (ParamIDs::bandHigh, hi);
    set (ParamIDs::bandMode, (float) b.mode);
    set (ParamIDs::bandSlope, b.steep ? 1.0f : 0.0f);
    set (ParamIDs::bandOn, b.on ? 1.0f : 0.0f);
    update();
}

void AnalyserPanel::beginBandGesture()
{
    if (gestureOpen) return;
    gestureOpen = true;
    for (auto* id : { ParamIDs::bandOn, ParamIDs::bandMode, ParamIDs::bandLow, ParamIDs::bandHigh })
        if (auto* p = proc.params.getParameter (id)) p->beginChangeGesture();
}

void AnalyserPanel::endBandGesture()
{
    if (! gestureOpen) return;
    gestureOpen = false;
    for (auto* id : { ParamIDs::bandOn, ParamIDs::bandMode, ParamIDs::bandLow, ParamIDs::bandHigh })
        if (auto* p = proc.params.getParameter (id)) p->endChangeGesture();
}

void AnalyserPanel::setBandOff()
{
    auto b = readBand();
    if (! b.on) return;
    b.on = false;
    beginBandGesture();
    writeBand (b);
    endBandGesture();
}

juce::Rectangle<float> AnalyserPanel::graphAt (juce::Point<float> p) const
{
    if (graphA.contains (p)) return graphA;
    if (graphB.contains (p)) return graphB;
    return {};
}

void AnalyserPanel::updateCursor (juce::Point<float> p)
{
    const auto a = graphAt (p);
    if (a.isEmpty()) { setMouseCursor (juce::MouseCursor::NormalCursor); return; }

    const auto b = readBand();
    if (chipSolo.contains (p) || chipMute.contains (p) || chipSlope.contains (p) || chipClose.contains (p))
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    else if (b.on && (std::abs (p.x - xForFreq (b.lo, a)) < 6.0f || std::abs (p.x - xForFreq (b.hi, a)) < 6.0f))
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    else if (b.on && p.x > xForFreq (b.lo, a) && p.x < xForFreq (b.hi, a))
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    else
        setMouseCursor (juce::MouseCursor::CrosshairCursor);
}

void AnalyserPanel::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.position;
    auto b = readBand();

    // Chip buttons
    if (b.on)
    {
        if (chipSolo.contains (p))  { b.mode = 0; beginBandGesture(); writeBand (b); endBandGesture(); return; }
        if (chipMute.contains (p))  { b.mode = 1; beginBandGesture(); writeBand (b); endBandGesture(); return; }
        if (chipSlope.contains (p)) { b.steep = ! b.steep; beginBandGesture(); writeBand (b); endBandGesture(); return; }
        if (chipClose.contains (p)) { setBandOff(); return; }
    }

    const auto a = graphAt (p);
    if (a.isEmpty()) return;
    const float hz = freqForX (p.x, a);
    beginBandGesture();

    if (e.mods.isAltDown())
    {
        // Temporary audition band that follows the mouse
        beforeAudition = b;
        drag = Drag::Audition;
        dragWidthLog = b.on ? std::log2 (b.hi / b.lo) : 1.0f;
        writeBand ({ true, 0, hz / std::pow (2.0f, dragWidthLog * 0.5f), hz * std::pow (2.0f, dragWidthLog * 0.5f), b.steep });
        return;
    }

    const float xLo = xForFreq (b.lo, a), xHi = xForFreq (b.hi, a);
    if (b.on && std::abs (p.x - xLo) < 6.0f)      drag = Drag::EdgeLow;
    else if (b.on && std::abs (p.x - xHi) < 6.0f) drag = Drag::EdgeHigh;
    else if (b.on && p.x > xLo && p.x < xHi)
    {
        drag = Drag::Move;
        dragOffsetLog = std::log2 (hz / b.lo);
        dragWidthLog = std::log2 (b.hi / b.lo);
    }
    else
    {
        drag = Drag::Create;
        dragAnchorHz = hz;
    }
}

void AnalyserPanel::mouseDrag (const juce::MouseEvent& e)
{
    hover = e.position;
    const auto a = graphAt (e.mouseDownPosition).isEmpty() ? graphA : graphAt (e.mouseDownPosition);
    const float hz = freqForX (e.position.x, a);
    auto b = readBand();

    switch (drag)
    {
        case Drag::None: return;
        case Drag::Create:
            if (e.getDistanceFromDragStart() < 4) return;
            b.on = true;
            b.lo = juce::jmin (dragAnchorHz, hz);
            b.hi = juce::jmax (dragAnchorHz, hz);
            break;
        case Drag::EdgeLow:  b.lo = juce::jmin (hz, b.hi / 1.12f); break;
        case Drag::EdgeHigh: b.hi = juce::jmax (hz, b.lo * 1.12f); break;
        case Drag::Move:
        {
            float lo = hz / std::pow (2.0f, dragOffsetLog);
            lo = juce::jlimit (20.0f, 20000.0f / std::pow (2.0f, dragWidthLog), lo);
            b.lo = lo;
            b.hi = lo * std::pow (2.0f, dragWidthLog);
            break;
        }
        case Drag::Audition:
            b.on = true; b.mode = 0;
            b.lo = hz / std::pow (2.0f, dragWidthLog * 0.5f);
            b.hi = hz * std::pow (2.0f, dragWidthLog * 0.5f);
            break;
    }
    writeBand (b);
}

void AnalyserPanel::mouseUp (const juce::MouseEvent&)
{
    if (drag == Drag::Audition)
        writeBand (beforeAudition);
    drag = Drag::None;
    endBandGesture();
}

void AnalyserPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto a = graphAt (e.position);
    if (a.isEmpty()) return;
    const float hz = freqForX (e.position.x, a);
    auto b = readBand();
    b.on = true;
    b.lo = hz / std::sqrt (2.0f);   // one octave around the click
    b.hi = hz * std::sqrt (2.0f);
    beginBandGesture();
    writeBand (b);
    endBandGesture();
}

void AnalyserPanel::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    auto b = readBand();
    const auto a = graphAt (e.position);
    if (! b.on || a.isEmpty()) return;

    // Widen / narrow around the band's centre
    const float centre = std::sqrt (b.lo * b.hi);
    float width = std::log2 (b.hi / b.lo);
    width = juce::jlimit (1.0f / 6.0f, 9.0f, width * std::pow (2.0f, -w.deltaY * 1.5f));
    b.lo = centre / std::pow (2.0f, width * 0.5f);
    b.hi = centre * std::pow (2.0f, width * 0.5f);
    beginBandGesture();
    writeBand (b);
    endBandGesture();
}

void AnalyserPanel::drawBand (juce::Graphics& g, juce::Rectangle<float> a, bool withChip)
{
    const auto b = readBand();
    if (withChip) chipSolo = chipMute = chipSlope = chipClose = {};

    if (! b.on)
    {
        if (withChip)
        {
            g.setFont (font (11.0f));
            g.setColour (textFaint.brighter (0.2f));
            g.drawText (juce::String (juce::CharPointer_UTF8 ("Drag to isolate a band  \xc2\xb7  double-click for one octave  \xc2\xb7  Alt-drag to audition")),
                        a.reduced (10.0f, 22.0f).removeFromBottom (14.0f), juce::Justification::centredLeft);
        }
        return;
    }

    const float xLo = xForFreq (b.lo, a), xHi = xForFreq (b.hi, a);
    const auto shade = juce::Colours::black.withAlpha (0.55f);
    g.setColour (shade);
    if (b.mode == 0)
    {
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (a.getX(), a.getY(), xLo, a.getBottom()));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xHi, a.getY(), a.getRight(), a.getBottom()));
    }
    else
    {
        auto muted = juce::Rectangle<float>::leftTopRightBottom (xLo, a.getY(), xHi, a.getBottom());
        g.fillRect (muted);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        for (float x = muted.getX() - muted.getHeight(); x < muted.getRight(); x += 10.0f)
            g.drawLine (juce::Line<float> (x, muted.getBottom(), x + muted.getHeight(), muted.getY()).withShortenedStart (0.0f), 1.0f);
    }

    g.setColour (juce::Colours::white.withAlpha (0.7f));
    g.fillRect (xLo - 1.0f, a.getY(), 2.0f, a.getHeight());
    g.fillRect (xHi - 1.0f, a.getY(), 2.0f, a.getHeight());

    if (! withChip) return;

    // Chip: mode, range, B vs A, buttons
    juce::String label = freqText (b.lo) + juce::String (juce::CharPointer_UTF8 (" \xe2\x80\x93 ")) + freqText (b.hi);
    if (bandDiffDb.has_value())
        label << "    B vs A  " << (*bandDiffDb > 0 ? "+" : "") << juce::String (*bandDiffDb, 1) << " dB";

    g.setFont (font (12.0f, true));
    const float textW = juce::GlyphArrangement::getStringWidth (font (12.0f, true), label) + 16.0f;
    const float chipW = textW + 52.0f + 52.0f + 52.0f + 26.0f + 10.0f;
    const float centre = juce::jlimit (a.getX() + chipW * 0.5f + 6.0f, a.getRight() - chipW * 0.5f - 6.0f, (xLo + xHi) * 0.5f);
    auto chip = juce::Rectangle<float> (centre - chipW * 0.5f, a.getY() + 8.0f, chipW, 26.0f);

    g.setColour (panel.withAlpha (0.96f));
    g.fillRoundedRectangle (chip, 6.0f);
    g.setColour (outline.brighter (0.2f));
    g.drawRoundedRectangle (chip, 6.0f, 1.0f);

    auto inner = chip.reduced (4.0f, 3.0f);
    auto button = [&] (juce::Rectangle<float> r, const juce::String& t, bool on, juce::Colour c)
    {
        g.setColour (on ? c.withAlpha (0.9f) : panelHi);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? juce::Colours::black : textDim);
        g.setFont (font (11.0f, true));
        g.drawText (t, r, juce::Justification::centred);
    };
    chipSolo  = inner.removeFromLeft (50.0f);  inner.removeFromLeft (2.0f);
    chipMute  = inner.removeFromLeft (50.0f);  inner.removeFromLeft (2.0f);
    chipSlope = inner.removeFromLeft (50.0f);
    chipClose = inner.removeFromRight (22.0f);
    button (chipSolo, "SOLO", b.mode == 0, juce::Colour (0xffffd23f));
    button (chipMute, "MUTE", b.mode == 1, bad);
    button (chipSlope, b.steep ? "48 dB" : "24 dB", false, text);

    g.setColour (textDim);
    const auto cx = chipClose.reduced (6.0f);
    g.drawLine (cx.getX(), cx.getY(), cx.getRight(), cx.getBottom(), 1.5f);
    g.drawLine (cx.getRight(), cx.getY(), cx.getX(), cx.getBottom(), 1.5f);

    g.setFont (font (12.0f, true));
    g.setColour (text);
    g.drawText (label, inner, juce::Justification::centred);
}

} // namespace lupp
