#include "ui/AnalyserPanel.h"
#include "ui/GraphUtils.h"

namespace lupp
{

using namespace theme;

namespace
{
    void styleToggle (juce::TextButton& b)
    {
        b.setClickingTogglesState (false);
        b.setColour (juce::TextButton::buttonOnColourId, panelHi.brighter (0.12f));
    }
}

AnalyserPanel::AnalyserPanel (ViewData& d) : data (d), band (d, *this)
{
    for (auto* b : { &overlayButton, &splitButton, &differenceButton, &averageButton, &liveButton, &corridorButton, &levelButton })
    {
        styleToggle (*b);
        addAndMakeVisible (b);
    }

    auto& v = data.view;
    overlayButton.onClick  = [this, &v] { v.split = false; v.difference = false; applyViewSettings(); };
    splitButton.onClick    = [this, &v] { v.split = true;  v.difference = false; applyViewSettings(); };
    differenceButton.onClick = [this, &v] { v.difference = true; applyViewSettings(); };
    averageButton.onClick  = [this, &v] { v.live = false;  applyViewSettings(); };
    liveButton.onClick     = [this, &v] { v.live = true;   applyViewSettings(); };
    corridorButton.onClick = [this, &v] { v.corridor = ! v.corridor; applyViewSettings(); };
    levelButton.onClick    = [this, &v] { v.levelMatch = ! v.levelMatch; applyViewSettings(); };

    overlayButton.setTooltip ("A and B in the same graph, with the difference shaded");
    splitButton.setTooltip ("A on top, references below");
    differenceButton.setTooltip ("One curve: the reference minus your mix. Above the line the reference has more (add it to your mix), below it your mix has more");
    averageButton.setTooltip ("Long-term average: the whole reference file, and your mix since the last reset");
    liveButton.setTooltip ("What is playing right now");
    corridorButton.setTooltip ("Average and spread of all references marked C in the list");
    levelButton.setTooltip ("Show every curve as if the tracks were equally loud (by integrated LUFS)");

    snapshotButton.setTooltip ("Freeze the mix curve as a dashed line, to compare before and after a change (up to 3, kept with the project)");
    clearSnapshotsButton.setTooltip ("Remove all snapshots");
    snapshotButton.onClick = [this] { data.takeSnapshot(); update(); };
    clearSnapshotsButton.onClick = [this] { data.clearSnapshots(); update(); };
    addAndMakeVisible (snapshotButton);
    addAndMakeVisible (clearSnapshotsButton);

    const float tilts[] = { 0.0f, 3.0f, 4.5f, 6.0f };
    int tiltIndex = 2;
    for (int i = 0; i < 4; ++i) if (std::abs (tilts[i] - v.tilt) < 0.01f) tiltIndex = i;

    tiltBox.addItemList ({ "Tilt 0", "Tilt 3", "Tilt 4.5", "Tilt 6" }, 1);
    smoothBox.addItemList ({ "1/12 oct", "1/6 oct", "1/3 oct" }, 1);
    speedBox.addItemList ({ "Fast", "Medium", "Slow" }, 1);
    tiltBox.setSelectedItemIndex (tiltIndex, juce::dontSendNotification);
    smoothBox.setSelectedItemIndex (v.smoothing, juce::dontSendNotification);
    speedBox.setSelectedItemIndex (v.speed, juce::dontSendNotification);
    rangeBox.setSelectedItemIndex (v.dbRange, juce::dontSendNotification);
    for (auto* b : { &tiltBox, &smoothBox, &speedBox, &rangeBox }) addAndMakeVisible (b);

    tiltBox.onChange   = [this, tilts, &v] { v.tilt = tilts[juce::jlimit (0, 3, tiltBox.getSelectedItemIndex())]; applyViewSettings(); };
    smoothBox.onChange = [this, &v] { v.smoothing = smoothBox.getSelectedItemIndex(); applyViewSettings(); };
    speedBox.onChange  = [this, &v] { v.speed = speedBox.getSelectedItemIndex(); applyViewSettings(); };
    rangeBox.onChange  = [this, &v] { v.dbRange = juce::jlimit (0, 2, rangeBox.getSelectedItemIndex()); applyViewSettings(); };

    tiltBox.setTooltip ("Tilt in dB/octave around 1 kHz. 4.5 makes a typical mix look roughly flat");
    smoothBox.setTooltip ("Smoothing in fractions of an octave");
    speedBox.setTooltip ("Response speed of the live curves");
    rangeBox.setTooltip ("Vertical range of the graph. A smaller range makes small differences easier to see");

    applyViewSettings();
}

void AnalyserPanel::applyViewSettings()
{
    auto& v = data.view;
    data.saveView();

    overlayButton.setToggleState (! v.split && ! v.difference, juce::dontSendNotification);
    splitButton.setToggleState (v.split && ! v.difference, juce::dontSendNotification);
    differenceButton.setToggleState (v.difference, juce::dontSendNotification);
    tiltBox.setEnabled (! v.difference);   // the tilt cancels out in B-A

    // The range box reads in dB of spectrum, or +- dB of difference
    rangeBox.clear (juce::dontSendNotification);
    const juce::String pm (juce::CharPointer_UTF8 ("\xc2\xb1"));
    if (v.difference) rangeBox.addItemList ({ pm + "12 dB", pm + "8 dB", pm + "5 dB" }, 1);
    else              rangeBox.addItemList ({ "60 dB", "36 dB", "24 dB" }, 1);
    rangeBox.setSelectedItemIndex (v.dbRange, juce::dontSendNotification);
    averageButton.setToggleState (! v.live, juce::dontSendNotification);
    liveButton.setToggleState (v.live, juce::dontSendNotification);
    corridorButton.setToggleState (v.corridor, juce::dontSendNotification);
    levelButton.setToggleState (v.levelMatch, juce::dontSendNotification);
    smoothBox.setSelectedItemIndex (v.smoothing, juce::dontSendNotification);
    speedBox.setEnabled (v.live);

    resized();
    update();
}

void AnalyserPanel::resized()
{
    auto r = getLocalBounds().reduced (0, 10);
    auto bar = r.removeFromTop (30);

    // Grouped keys on the left, view options on the right. In a narrow window the keys get tighter,
    // then the boxes narrower, and as a last resort the snapshot keys step aside.
    speedBox.setVisible (data.view.live);          // only the live curves have a speed
    tiltBox.setVisible (! data.view.difference);   // the tilt cancels out in B-A
    levelButton.setButtonText ("Level match");
    const int numBoxes = (data.view.live ? 4 : 3) - (data.view.difference ? 1 : 0);
    auto keysWidth = [this] (int pad, bool withSnapshots)
    {
        int w = 12 + 12 + 8 + 12;   // gaps between the groups
        for (auto* b : { &overlayButton, &splitButton, &differenceButton, &averageButton, &liveButton, &corridorButton, &levelButton })
            w += keyWidth (b->getButtonText(), pad);
        if (withSnapshots) w += keyWidth (snapshotButton.getButtonText(), pad) + keyWidth (clearSnapshotsButton.getButtonText(), pad);
        return w;
    };
    int pad = 30, boxW = 100;
    bool snapshots = true;
    auto fits = [&] { return keysWidth (pad, snapshots) + numBoxes * (boxW + 8) <= bar.getWidth(); };
    while (! fits() && pad > 22) pad -= 4;   // below about 22 the caption no longer fits its key
    if (! fits()) boxW = 84;
    if (! fits()) snapshots = false;
    if (! fits()) levelButton.setButtonText ("Match");
    if (! fits()) boxW = 72;
    snapshotButton.setVisible (snapshots);
    clearSnapshotsButton.setVisible (snapshots);

    auto placeRight = [&] (juce::Component& box) { box.setBounds (bar.removeFromRight (boxW)); bar.removeFromRight (8); };
    if (data.view.live) placeRight (speedBox);
    placeRight (smoothBox);
    if (! data.view.difference) placeRight (tiltBox);
    placeRight (rangeBox);

    layoutSegmented (bar, { { &overlayButton, 0 }, { &splitButton, 0 }, { &differenceButton, 0 } }, 12, pad);
    layoutSegmented (bar, { { &averageButton, 0 }, { &liveButton, 0 } }, 12, pad);
    layoutSegmented (bar, { { &corridorButton, 0 } }, 8, pad);
    layoutSegmented (bar, { { &levelButton, 0 } }, 12, pad);
    if (snapshots)
        layoutSegmented (bar, { { &snapshotButton, 0 }, { &clearSnapshotsButton, 0 } }, 0, pad);

    r.removeFromTop (10);
    auto area = r.toFloat();
    if (data.view.split && ! data.view.difference)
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

Grid AnalyserPanel::prepare (const Grid& src, float offsetDb) const
{
    Grid g = src;
    for (int i = 0; i < kSpectrumGridSize; ++i)
        g[(size_t) i] += offsetDb + data.view.tilt * std::log2 (SpectrumCore::gridFrequency (i) / 1000.0f);
    return graph::smooth (g, data.view.smoothingOctaves());
}

void AnalyserPanel::update()
{
    hint.clear();

    mixCurve.reset();
    if (const auto* p = data.mixProfile())
    {
        Curve c;
        c.db = prepare (p->powerDb, data.mixOffset());
        c.colour = mix;
        c.name = "Mix";
        mixCurve = c;
    }
    else if (! data.view.live)
    {
        hint = "Play your mix to build its average spectrum";
    }

    snapshotCurves.clear();
    for (auto& snap : data.snapshots)
        snapshotCurves.push_back ({ prepare (snap.profile->powerDb, data.offsetFor (snap.lufs)), snap.name });
    clearSnapshotsButton.setEnabled (! data.snapshots.empty());
    snapshotButton.setEnabled (data.mixProfile() != nullptr);

    refCurves.clear();
    auto addRef = [&] (const ReferenceEntry& e, bool isActive)
    {
        const auto* p = data.refProfile (e);
        if (p == nullptr) return;
        Curve c;
        c.db = prepare (p->powerDb, data.offsetFor (e.integratedLufs));
        c.colour = data.colours.count (e.id) ? data.colours.at (e.id) : ref;
        c.name = e.name;
        c.isActiveRef = isActive;
        refCurves.push_back (c);
    };
    for (const auto& e : data.entries) if (e.id == data.activeId) addRef (e, true);
    for (const auto& e : data.entries) if (e.id != data.activeId && data.colours.count (e.id)) addRef (e, false);

    hasCorridor = false;
    corridorCount = 0;
    if (data.view.corridor)
    {
        std::vector<Grid> members;
        for (const auto& e : data.entries)
            if (e.inCorridor && e.hasSpectrum())
                members.push_back (prepare (e.profile->powerDb, data.offsetFor (e.integratedLufs)));

        corridorCount = (int) members.size();
        if (corridorCount > 0)
        {
            for (int i = 0; i < kSpectrumGridSize; ++i)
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

    updateDbWindow();
    repaint();
}

void AnalyserPanel::updateDbWindow()
{
    const auto& v = data.view;
    const float range = v.rangeDb();
    if (v.dbRange == 0) { dbTop = kDbTop; dbBottom = kDbBottom; dbWindowRange = 0; return; }

    // The loudest point of the visible curves (ignoring the extreme ends), with a little headroom
    float peak = -1000.0f;
    auto scan = [&] (const Grid& g)
    {
        for (int i = 0; i < kSpectrumGridSize; ++i)
        {
            const float f = SpectrumCore::gridFrequency (i);
            if (f >= 30.0f && f <= 14000.0f) peak = juce::jmax (peak, g[(size_t) i]);
        }
    };
    if (mixCurve.has_value()) scan (mixCurve->db);
    for (auto& c : refCurves) scan (c.db);
    if (hasCorridor) scan (corridorMean);
    if (peak < -200.0f) { dbTop = kDbTop; dbBottom = dbTop - range; dbWindowRange = v.dbRange; return; }

    // Snap to 3 dB and only move when it really changes, so live curves don't make the scale jump
    const float wanted = std::ceil ((peak + 3.0f) / 3.0f) * 3.0f;
    if (dbWindowRange != v.dbRange || peak > dbTop - 1.0f || dbTop - wanted >= 6.0f)
        dbTop = wanted;
    dbBottom = dbTop - range;
    dbWindowRange = v.dbRange;
}

float AnalyserPanel::yForDb (float db, juce::Rectangle<float> a) const
{
    const float t = (db - dbBottom) / (dbTop - dbBottom);
    return a.getBottom() - a.getHeight() * juce::jlimit (-0.05f, 1.05f, t);
}

juce::Rectangle<float> AnalyserPanel::graphAt (juce::Point<float> p) const
{
    if (graphA.contains (p)) return graphA;
    if (graphB.contains (p)) return graphB;
    return {};
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

float AnalyserPanel::yForDiff (float db, juce::Rectangle<float> a) const
{
    const float r = data.view.differenceRangeDb();
    const float half = (a.getHeight() - 36.0f) * 0.5f;   // room for the labels at the top and bottom
    return a.getCentreY() - half * juce::jlimit (-1.08f, 1.08f, db / r);
}

void AnalyserPanel::paint (juce::Graphics& g)
{
    if (data.view.difference)
        drawDifferenceGraph (g, graphA);
    else if (data.view.split)
    {
        drawGraph (g, graphA, true, false, "A  MIX");
        drawGraph (g, graphB, false, true, "B  REFERENCES");
    }
    else
    {
        drawGraph (g, graphA, true, true, {});
    }
}

void AnalyserPanel::drawDifference (juce::Graphics& g, const Grid& a, const Grid& b, juce::Rectangle<float> area,
                                    const std::function<float (float)>& yOf)
{
    juce::Path more, less;
    for (int i = 0; i < kSpectrumGridSize - 1; ++i)
    {
        const float x0 = graph::xForFreq (SpectrumCore::gridFrequency (i), area);
        const float x1 = graph::xForFreq (SpectrumCore::gridFrequency (i + 1), area);
        juce::Path quad;
        quad.startNewSubPath (x0, yOf (a[(size_t) i]));
        quad.lineTo (x1, yOf (a[(size_t) i + 1]));
        quad.lineTo (x1 + 0.5f, yOf (b[(size_t) i + 1]));
        quad.lineTo (x0, yOf (b[(size_t) i]));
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
    graph::background (g, a);
    graph::freqGrid (g, a);
    const auto y = [this, a] (float v) { return yForDb (v, a); };
    {
        const float step = data.view.dbRange == 0 ? 12.0f : 6.0f;
        std::vector<std::pair<float, juce::String>> lines;
        for (float v = std::floor ((dbTop - 0.5f * step) / step) * step; v > dbBottom + 0.5f * step; v -= step)
            lines.push_back ({ v, juce::String ((int) v) });
        if (data.view.dbRange == 0) lines = { { -30.0f, juce::String ("-30") }, { -42.0f, juce::String ("-42") }, { -54.0f, juce::String ("-54") }, { -66.0f, juce::String ("-66") } };
        graph::valueLines (g, a, y, lines);
    }

    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (a.toNearestInt());

    const bool overlay = showMix && showRefs;

    if (showRefs && hasCorridor)
    {
        juce::Path bandPath;
        for (int i = 0; i < kSpectrumGridSize; ++i)
        {
            const float x = graph::xForFreq (SpectrumCore::gridFrequency (i), a);
            const float yy = yForDb (corridorMean[(size_t) i] + juce::jmax (1.0f, corridorSpread[(size_t) i]), a);
            if (i == 0) bandPath.startNewSubPath (x, yy); else bandPath.lineTo (x, yy);
        }
        for (int i = kSpectrumGridSize - 1; i >= 0; --i)
            bandPath.lineTo (graph::xForFreq (SpectrumCore::gridFrequency (i), a),
                             yForDb (corridorMean[(size_t) i] - juce::jmax (1.0f, corridorSpread[(size_t) i]), a));
        bandPath.closeSubPath();
        g.setColour (text.withAlpha (0.07f));
        g.fillPath (bandPath);
        graph::dashed (g, graph::curvePath (corridorMean, a, y), text.withAlpha (0.45f));
    }

    if (showRefs)
        for (auto& c : refCurves)
            if (! c.isActiveRef)
                graph::curve (g, c.db, a, y, c.colour.withAlpha (0.9f), 1.4f, overlay ? 0.0f : 0.10f);

    const Curve* active = nullptr;
    for (auto& c : refCurves) if (c.isActiveRef) active = &c;

    if (overlay && active != nullptr && mixCurve.has_value())
        drawDifference (g, mixCurve->db, active->db, a, y);

    if (showRefs && active != nullptr)
        graph::curve (g, active->db, a, y, active->colour, overlay ? 1.8f : 1.6f, overlay ? 0.08f : 0.32f);

    if (showMix)
        for (size_t i = 0; i < snapshotCurves.size(); ++i)
            graph::dashed (g, graph::curvePath (snapshotCurves[i].first, a, y), mix.interpolatedWith (text, 0.3f + 0.2f * (float) i), 1.6f);

    if (showMix && mixCurve.has_value())
        graph::curve (g, mixCurve->db, a, y, mix, overlay ? 2.0f : 1.6f, overlay ? 0.10f : 0.32f);

    if (showMix && ! mixCurve.has_value() && hint.isNotEmpty())
        graph::message (g, a.withTrimmedBottom (showRefs ? a.getHeight() * 0.5f : 0.0f), hint);
    if (showRefs && refCurves.empty() && ! hasCorridor)
        graph::message (g, a.withTrimmedTop (showMix ? a.getHeight() * 0.5f : 0.0f),
                        data.entries.empty() ? "Drop reference tracks in the list to compare"
                                             : (data.view.live ? "Start playback to see the reference live" : "Analysing references..."));

    if (title.isNotEmpty())
        graph::title (g, a, title);

    band.draw (g, a, a == graphA);
    drawLegend (g, a, showMix, showRefs);
    drawHover (g, a, showMix, showRefs);
}

void AnalyserPanel::drawDifferenceGraph (juce::Graphics& g, juce::Rectangle<float> a)
{
    if (a.isEmpty()) return;
    graph::background (g, a);
    graph::freqGrid (g, a);

    const float r = data.view.differenceRangeDb();
    const auto y = [this, a] (float v) { return yForDiff (v, a); };
    auto label = [] (float v) { return (v > 0 ? "+" : "") + juce::String (v, std::abs (v - std::round (v)) > 0.01f ? 1 : 0); };
    graph::valueLines (g, a, y, std::vector<std::pair<float, juce::String>> { { r, label (r) }, { r * 0.5f, label (r * 0.5f) },
                                                                             { -r * 0.5f, label (-r * 0.5f) }, { -r, label (-r) } });

    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (a.toNearestInt());

    // zero line: the mix
    g.setColour (text.withAlpha (0.55f));
    g.fillRect (a.getX(), y (0.0f) - 0.5f, a.getWidth(), 1.0f);

    // which side means what
    g.setFont (spaced (10.5f));
    auto top = a.reduced (12.0f, 8.0f).removeFromTop (14.0f);
    auto bottom = a.reduced (12.0f, 8.0f).removeFromBottom (52.0f).removeFromTop (14.0f);
    g.setColour (ref);
    g.drawText ("REFERENCE HAS MORE  /  ADD TO YOUR MIX", top, juce::Justification::centredLeft);
    g.setColour (mix);
    g.drawText ("YOUR MIX HAS MORE  /  TAKE OUT", bottom, juce::Justification::centredLeft);

    const Curve* active = nullptr;
    for (auto& c : refCurves) if (c.isActiveRef) active = &c;

    if (! mixCurve.has_value())
    {
        graph::message (g, a, hint.isNotEmpty() ? hint : juce::String ("Play your mix to compare it"));
    }
    else if (active == nullptr && ! hasCorridor)
    {
        graph::message (g, a, data.entries.empty() ? "Drop reference tracks in the list to compare"
                                                   : (data.view.live ? "Start playback to see the reference live" : "Analysing references..."));
    }
    else
    {
        const auto& m = mixCurve->db;
        auto minus = [&m] (const Grid& b) { Grid d {}; for (int i = 0; i < kSpectrumGridSize; ++i) d[(size_t) i] = b[(size_t) i] - m[(size_t) i]; return d; };

        if (hasCorridor)
        {
            const Grid d = minus (corridorMean);
            juce::Path spread;
            for (int i = 0; i < kSpectrumGridSize; ++i)
            {
                const float x = graph::xForFreq (SpectrumCore::gridFrequency (i), a);
                const float yy = y (d[(size_t) i] + juce::jmax (0.5f, corridorSpread[(size_t) i]));
                if (i == 0) spread.startNewSubPath (x, yy); else spread.lineTo (x, yy);
            }
            for (int i = kSpectrumGridSize - 1; i >= 0; --i)
                spread.lineTo (graph::xForFreq (SpectrumCore::gridFrequency (i), a), y (d[(size_t) i] - juce::jmax (0.5f, corridorSpread[(size_t) i])));
            spread.closeSubPath();
            g.setColour (text.withAlpha (0.07f));
            g.fillPath (spread);
            graph::dashed (g, graph::curvePath (d, a, y), text.withAlpha (0.5f));
        }

        for (auto& c : refCurves)
        {
            if (c.isActiveRef) continue;
            g.setColour (c.colour.withAlpha (0.8f));
            g.strokePath (graph::curvePath (minus (c.db), a, y), juce::PathStrokeType (1.3f));
        }

        if (active != nullptr)
        {
            const Grid d = minus (active->db);
            Grid zero {};
            drawDifference (g, zero, d, a, y);   // shade between the zero line and the curve
            g.setColour (text);
            g.strokePath (graph::curvePath (d, a, y), juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    band.draw (g, a, true);

    // legend: what each line is
    std::vector<std::pair<juce::Colour, juce::String>> items;
    if (mixCurve.has_value())
    {
        if (active != nullptr) items.push_back ({ text, "B - A   " + active->name });
        for (auto& c : refCurves) if (! c.isActiveRef) items.push_back ({ c.colour, c.name + " - A" });
        if (hasCorridor) items.push_back ({ text.withAlpha (0.6f), "Corridor - A (" + juce::String (corridorCount) + ")" });
    }
    g.setFont (font (11.5f));
    float yy = a.getY() + 8.0f + (band.read().on ? 34.0f : 0.0f);
    for (auto& it : items)
    {
        auto row = juce::Rectangle<float> (a.getRight() - 230.0f, yy, 190.0f, 16.0f);
        g.setColour (it.first);
        g.fillRoundedRectangle (row.getX(), row.getCentreY() - 1.5f, 12.0f, 3.0f, 1.5f);
        g.setColour (text.withAlpha (0.85f));
        g.drawText (it.second, row.withTrimmedLeft (18.0f), juce::Justification::centredLeft, true);
        yy += 17.0f;
    }

    drawHover (g, a, true, true);
}

void AnalyserPanel::drawLegend (juce::Graphics& g, juce::Rectangle<float> a, bool showMix, bool showRefs)
{
    struct Item { juce::Colour c; juce::String text; bool dashed; };
    std::vector<Item> items;
    if (showMix && mixCurve.has_value()) items.push_back ({ mix, "Mix", false });
    if (showMix)
        for (size_t i = 0; i < snapshotCurves.size(); ++i)
            items.push_back ({ mix.interpolatedWith (text, 0.3f + 0.2f * (float) i), snapshotCurves[i].second, true });
    if (showRefs)
    {
        for (auto& c : refCurves) items.push_back ({ c.colour, c.name, false });
        if (hasCorridor) items.push_back ({ text.withAlpha (0.6f), "Corridor (" + juce::String (corridorCount) + ")", true });
    }
    if (items.empty()) return;

    g.setFont (font (11.5f));
    float yy = a.getY() + 8.0f + ((band.read().on && a == graphA) ? 34.0f : 0.0f);
    for (auto& it : items)
    {
        auto row = juce::Rectangle<float> (a.getRight() - 210.0f, yy, 170.0f, 16.0f);
        g.setColour (it.c);
        if (it.dashed) g.fillRect (row.getX(), row.getCentreY() - 0.75f, 10.0f, 1.5f);
        else           g.fillRoundedRectangle (row.getX(), row.getCentreY() - 1.5f, 12.0f, 3.0f, 1.5f);
        g.setColour (text.withAlpha (0.85f));
        g.drawText (it.text, row.withTrimmedLeft (18.0f), juce::Justification::centredLeft, true);
        yy += 17.0f;
    }
}

void AnalyserPanel::drawHover (juce::Graphics& g, juce::Rectangle<float> a, bool showMix, bool showRefs)
{
    if (! hover.has_value() || ! a.contains (*hover) || band.isDragging()) return;

    const float x = hover->x;
    const float hz = graph::freqForX (x, a);
    g.setColour (text.withAlpha (0.25f));
    g.drawVerticalLine ((int) x, a.getY(), a.getBottom());

    juce::StringArray lines;
    std::vector<juce::Colour> colours;
    lines.add (graph::freqText (hz) + "   " + graph::noteName (hz));
    colours.push_back (text);

    std::optional<float> aDb, bDb;
    if (showMix && mixCurve.has_value()) { aDb = graph::valueAt (mixCurve->db, hz); lines.add ("A   " + juce::String (*aDb, 1) + " dB"); colours.push_back (mix); }
    if (showRefs)
        for (auto& c : refCurves)
            if (c.isActiveRef) { bDb = graph::valueAt (c.db, hz); lines.add ("B   " + juce::String (*bDb, 1) + " dB"); colours.push_back (c.colour); }
    if (aDb && bDb)
    {
        const float dd = *bDb - *aDb;
        lines.add ("B-A " + juce::String (dd > 0 ? "+" : "") + juce::String (dd, 1) + " dB");
        colours.push_back (std::abs (dd) < 1.0f ? good : text);
    }

    const float w = 132.0f, h = 8.0f + 16.0f * (float) lines.size();
    auto box = juce::Rectangle<float> (x + 12.0f, a.getY() + 44.0f, w, h);
    if (box.getRight() > a.getRight() - 4.0f) box.setX (x - 12.0f - w);

    g.setColour (panel.withAlpha (0.94f));
    g.fillRoundedRectangle (box, radius);
    g.setColour (outline);
    g.drawRoundedRectangle (box, radius, 1.0f);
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
    band.updateCursor (e.position, graphAt (e.position));
    repaint();
}

void AnalyserPanel::mouseExit (const juce::MouseEvent&)    { hover.reset(); repaint(); }
void AnalyserPanel::mouseDown (const juce::MouseEvent& e)  { band.mouseDown (e, graphAt (e.position)); }
void AnalyserPanel::mouseDrag (const juce::MouseEvent& e)  { hover = e.position; band.mouseDrag (e, graphAt (e.position)); }
void AnalyserPanel::mouseUp (const juce::MouseEvent& e)    { band.mouseUp (e); }
void AnalyserPanel::mouseDoubleClick (const juce::MouseEvent& e) { band.mouseDoubleClick (e, graphAt (e.position)); }
void AnalyserPanel::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { band.mouseWheel (e, w, graphAt (e.position)); }

} // namespace lupp
