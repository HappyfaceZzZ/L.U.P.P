#include "PluginEditor.h"

namespace lupp
{

using namespace theme;

// ===========================================================================
// ABSwitch
// ===========================================================================

void ABSwitch::paint (juce::Graphics& g)
{
    // Two joined selectors of equal width. The one you hear is filled with its colour
    // (sage for A, coral for B) and carries a speaker; the other is an ivory key with a dot.
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    auto left = r.withWidth (r.getWidth() * 0.5f);
    auto right = r.withLeft (left.getRight());

    auto half = [&] (juce::Rectangle<float> area, bool on, juce::Colour c, bool isLeft,
                     const juce::String& letter, const juce::String& word, const juce::String& detail)
    {
        const auto shape = keyShape (area, ! isLeft, isLeft);
        auto fill = on ? c : bodyHi;
        if (hover && ! on) fill = bodyLo.interpolatedWith (bodyHi, 0.5f);
        g.setColour (fill);
        g.fillPath (shape);
        g.setColour (on ? c.darker (0.25f) : ink.withAlpha (0.42f));
        g.strokePath (shape, juce::PathStrokeType (1.0f));

        auto inner = area.reduced (18.0f, 0.0f);
        if (! on)
        {
            g.setColour (c);
            g.fillEllipse (inner.removeFromLeft (11.0f).withSizeKeepingCentre (11.0f, 11.0f));
            inner.removeFromLeft (12.0f);
        }
        g.setColour (ink);
        g.setFont (font (juce::jmin (26.0f, area.getHeight() * 0.5f), true));
        g.drawText (letter, inner.removeFromLeft (area.getHeight() * 0.5f), juce::Justification::centredLeft);
        inner.removeFromLeft (10.0f);

        if (on)
            drawSpeaker (g, inner.removeFromRight (18.0f).withSizeKeepingCentre (18.0f, 16.0f), ink);
        inner.removeFromRight (10.0f);

        const auto wordFont = spaced (juce::jmin (12.5f, area.getHeight() * 0.25f));
        g.setFont (wordFont);
        g.drawText (word, inner, juce::Justification::centredLeft);
        if (detail.isNotEmpty())
        {
            const float w = textWidth (wordFont, word) + 20.0f;
            g.setFont (spaced (juce::jmin (11.5f, area.getHeight() * 0.23f), false));
            g.setColour (ink.withAlpha (0.85f));
            g.drawText (upper (detail), inner.withTrimmedLeft (w), juce::Justification::centredLeft, true);
        }
    };

    if (blind)
    {
        // Neutral colour for both: nothing gives away which side is which
        half (left, ! b, ochre, true, "X", "BLIND", {});
        half (right, b, ochre, false, "Y", "BLIND", {});
    }
    else
    {
        half (left, ! b, mix, true, "A", "MIX", {});
        half (right, b, ref, false, "B", "REFERENCE", refName);
    }
}

// ===========================================================================
// MeterPanel
// ===========================================================================

void MeterPanel::drawBar (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& label,
                          float value, float maxValue, juce::Colour c)
{
    constexpr float lo = -48.0f, hi = 0.0f;
    auto top = area.removeFromTop (18.0f);
    g.setFont (font (12.0f));
    g.setColour (textDim);
    g.drawText (label, top, juce::Justification::centredLeft);
    g.setFont (mono (12.5f, true));
    g.setColour (text);
    g.drawText (formatLufs (value) + " LUFS", top, juce::Justification::centredRight);

    auto bar = area.removeFromTop (8.0f);
    g.setColour (panelHi);
    g.fillRect (bar);

    auto norm = [&] (float v) { return juce::jlimit (0.0f, 1.0f, (v - lo) / (hi - lo)); };
    if (value > lo)
    {
        g.setColour (c);
        g.fillRect (bar.withWidth (juce::jmax (2.0f, bar.getWidth() * norm (value))));
    }
    if (maxValue > lo)
    {
        g.setColour (text.withAlpha (0.85f));
        const float x = bar.getX() + bar.getWidth() * norm (maxValue);
        g.fillRect (x - 1.0f, bar.getY() - 2.0f, 2.0f, bar.getHeight() + 4.0f);
    }
}

void MeterPanel::paint (juce::Graphics& g)
{
    const auto c = isRef ? ref : mix;
    auto r = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (background);
    g.fillRoundedRectangle (r, radius);
    if (active)
    {
        g.setColour (c);
        g.drawRoundedRectangle (r, radius, 1.5f);
    }

    auto area = r.reduced (18.0f, 12.0f);

    // Header: dot and name, track (B), match gain badge
    auto header = area.removeFromTop (24.0f);
    g.setColour (c);
    g.fillEllipse (header.getX(), header.getCentreY() - 5.5f, 11.0f, 11.0f);
    const auto titleFont = spaced (12.5f);
    g.setFont (titleFont);
    g.setColour (text);
    const juce::String title = isRef ? "B   REFERENCE" : "A   MIX";
    g.drawText (title, header.withTrimmedLeft (22.0f), juce::Justification::centredLeft);

    const bool gainActive = std::abs (gainDb) >= 0.05f;
    const auto badgeText = "MATCH " + formatDb (gainDb);
    const auto badgeFont = mono (12.0f, true);
    const float badgeW = textWidth (badgeFont, badgeText) + 18.0f;
    auto badge = header.removeFromRight (badgeW);
    g.setFont (badgeFont);
    if (gainActive)
    {
        g.setColour (ochre);
        g.fillRoundedRectangle (badge.withSizeKeepingCentre (badgeW, 22.0f), radius);
        g.setColour (ink);
    }
    else
    {
        g.setColour (textFaint);
    }
    g.drawText (badgeText, badge, gainActive ? juce::Justification::centred : juce::Justification::centredRight);

    if (isRef && trackName.isNotEmpty())
    {
        auto line = header.withTrimmedLeft (22.0f + textWidth (titleFont, title) + 16.0f).withTrimmedRight (12.0f);
        g.setFont (font (12.0f));
        g.setColour (textDim);
        const auto fileLoudness = std::isnan (trackLufs) ? juce::String() : "  (" + formatLufs (trackLufs) + " LUFS)";
        g.drawText (trackName + fileLoudness, line, juce::Justification::centredLeft, true);
    }

    area.removeFromTop (4.0f);
    auto stats = area.removeFromBottom (38.0f);
    area.removeFromBottom (8.0f);

    // Left: integrated
    auto left = area.removeFromLeft (area.getWidth() * 0.36f);
    if (inactiveMessage.isNotEmpty())
    {
        g.setFont (font (13.0f));
        g.setColour (textDim);
        g.drawFittedText (inactiveMessage, left.toNearestInt(), juce::Justification::centredLeft, 3);
    }
    else
    {
        g.setFont (mono (juce::jmin (42.0f, left.getHeight() * 0.64f), true));
        g.setColour (text);
        g.drawText (formatLufs (meter.integrated()), left.withTrimmedBottom (16.0f), juce::Justification::centredLeft);
        g.setFont (spaced (10.0f));
        g.setColour (textDim);
        g.drawText ("LUFS INTEGRATED", left.removeFromBottom (16.0f), juce::Justification::centredLeft);
    }

    // Right: momentary + short-term bars
    area.removeFromLeft (14.0f);
    const float barH = 28.0f;
    const float gap = juce::jmax (2.0f, (area.getHeight() - 2.0f * barH) / 3.0f);
    area.removeFromTop (gap);
    drawBar (g, area.removeFromTop (barH), "Momentary", meter.momentary(), meter.maxMomentaryValue(), c);
    area.removeFromTop (gap);
    drawBar (g, area.removeFromTop (barH), "Short-term", meter.shortTerm(), meter.maxShortTermValue(), c);

    // Bottom: stats in one row under a hairline, with hairlines between the cells
    g.setColour (outline);
    g.drawHorizontalLine ((int) stats.getY(), stats.getX(), stats.getRight());
    stats.removeFromTop (6.0f);
    const float integrated = meter.integrated();
    const float peak = truePeakDb;
    const juce::String values[] = {
        juce::String (meter.loudnessRange(), 1) + " LU",
        peak > -99.0f ? juce::String (peak, 1) + " dBTP" : juce::String ("--"),
        (peak > -99.0f && integrated > -69.9f) ? juce::String (peak - integrated, 1) + " dB" : juce::String ("--"),
        formatLufs (meter.maxShortTermValue())
    };
    const char* labels[] = { "LRA", "TRUE PEAK", "PLR", "MAX S" };
    const float cellW = stats.getWidth() / 4.0f;
    for (int i = 0; i < 4; ++i)
    {
        auto cell = stats.withX (stats.getX() + cellW * (float) i).withWidth (cellW);
        if (i > 0)
        {
            g.setColour (outline);
            g.drawVerticalLine ((int) cell.getX(), cell.getY() + 2.0f, cell.getBottom() - 2.0f);
            cell.removeFromLeft (12.0f);
        }
        g.setFont (spaced (9.5f));
        g.setColour (textDim);
        g.drawText (labels[i], cell.removeFromTop (14.0f), juce::Justification::centredLeft);
        g.setFont (mono (13.0f, true));
        g.setColour (i == 1 && peak > -1.0f ? (peak > 0.0f ? ref : warn) : text);
        g.drawText (values[i], cell, juce::Justification::centredLeft);
    }
}

// ===========================================================================
// ReferenceList
// ===========================================================================

void ReferenceList::refresh()
{
    const auto before = entries.size();
    entries = library.getEntries();
    activeId = library.getActiveId();
    colours = assignCurveColours (entries, activeId);
    if (entries.size() != before && onLayoutChange) onLayoutChange();
    repaint();
}

int ReferenceList::rowHeight() const
{
    if (entries.empty()) return kMaxRow;
    return juce::jlimit (kMinRow, kMaxRow, (getHeight() - kHeader - 44) / (int) entries.size());
}

int ReferenceList::contentHeight() const
{
    return kHeader + rowHeight() * (int) entries.size();
}

juce::Rectangle<int> ReferenceList::rowBounds (int row) const
{
    return { 0, kHeader + row * rowHeight(), getWidth(), rowHeight() };
}

// Hit areas on the title line of a row: [dot] name ... [C] lufs [x]
juce::Rectangle<int> ReferenceList::visibleBounds (int row) const
{
    return rowBounds (row).withHeight (32).withTrimmedLeft (10).withWidth (22).reduced (2, 7);
}

juce::Rectangle<int> ReferenceList::removeBounds (int row) const
{
    return rowBounds (row).withHeight (32).removeFromRight (34).reduced (8, 7);
}

juce::Rectangle<int> ReferenceList::corridorBounds (int row) const
{
    return rowBounds (row).withHeight (32).withTrimmedRight (34 + 56).removeFromRight (24).reduced (2, 8);
}

juce::String ReferenceList::getTooltip()
{
    const int row = rowAt (lastMouse.y);
    if (row < 0) return {};
    if (visibleBounds (row).expanded (2).contains (lastMouse))
        return entries[(size_t) row].id == activeId ? "The selected reference is always shown"
                                                    : "Show this reference as its own curve (up to 4 at once)";
    if (corridorBounds (row).expanded (2).contains (lastMouse))
        return "Include in the corridor (average of several references)";
    return {};
}

int ReferenceList::rowAt (int y) const
{
    if (y < kHeader) return -1;
    const int row = (y - kHeader) / rowHeight();
    return row < (int) entries.size() ? row : -1;
}

void ReferenceList::drawThumbnail (juce::Graphics& g, juce::Rectangle<float> a, const ReferenceEntry& e) const
{
    // Min/max envelope of the whole file; before the overview exists (a restored session),
    // fall back to the short-term loudness history mirrored around the centre line.
    const int columns = juce::jmax (8, (int) (a.getWidth() / 1.5f));
    const float mid = a.getCentreY(), half = a.getHeight() * 0.5f;
    bool any = false;
    std::vector<float> upper ((size_t) columns, 0.0f), lower ((size_t) columns, 0.0f), average ((size_t) columns, 0.0f);

    if (e.overview != nullptr && ! e.overview->maximum.empty())
    {
        const auto& mx = e.overview->maximum;
        const auto& mn = e.overview->minimum;
        const size_t n = mx.size();
        for (int c = 0; c < columns; ++c)
        {
            const size_t i0 = n * (size_t) c / (size_t) columns, i1 = juce::jmax (i0 + 1, n * (size_t) (c + 1) / (size_t) columns);
            float hiV = 0.0f, loV = 0.0f, sum = 0.0f;
            int count = 0;
            for (size_t i = i0; i < i1 && i < n; ++i)
            {
                hiV = juce::jmax (hiV, mx[i]); loV = juce::jmin (loV, mn[i]);
                sum += 0.5f * (mx[i] - mn[i]); ++count;
            }
            upper[(size_t) c] = juce::jlimit (0.0f, 1.0f, hiV);
            lower[(size_t) c] = juce::jlimit (0.0f, 1.0f, -loV);
            average[(size_t) c] = juce::jlimit (0.0f, 1.0f, count > 0 ? 0.62f * sum / (float) count : 0.0f);
        }
        any = true;
    }
    else if (e.shortTermHistory != nullptr && ! e.shortTermHistory->empty())
    {
        const auto& h = *e.shortTermHistory;
        const size_t n = h.size();
        for (int c = 0; c < columns; ++c)
        {
            const float v = h[juce::jmin (n - 1, n * (size_t) c / (size_t) columns)];
            const float level = std::isnan (v) ? 0.0f : juce::jlimit (0.0f, 1.0f, std::pow (10.0f, (v + 3.0f) / 20.0f));
            upper[(size_t) c] = lower[(size_t) c] = level;
            average[(size_t) c] = level * 0.6f;
        }
        any = true;
    }

    if (! any)
    {
        g.setColour (ink.withAlpha (0.25f));
        g.drawHorizontalLine ((int) mid, a.getX(), a.getRight());
        return;
    }
    // thin vertical strokes, one per column: peaks light, the average level solid
    for (int c = 0; c < columns; ++c)
    {
        const float x = a.getX() + a.getWidth() * (float) c / (float) (columns - 1);
        g.setColour (ink.withAlpha (0.38f));
        g.fillRect (x, mid - upper[(size_t) c] * half, 1.0f, (upper[(size_t) c] + lower[(size_t) c]) * half + 1.0f);
        g.setColour (ink.withAlpha (0.92f));
        g.fillRect (x, mid - average[(size_t) c] * half, 1.0f, 2.0f * average[(size_t) c] * half + 1.0f);
    }
}

void ReferenceList::paint (juce::Graphics& g)
{
    // The sidebar sits on the ivory body: ink text, hairlines, a pale apricot selection
    auto header = getLocalBounds().removeFromTop (kHeader).reduced (16, 0);
    g.setFont (spaced (13.0f));
    g.setColour (ink);
    g.drawText ("REFERENCES", header, juce::Justification::centredLeft);
    g.setFont (mono (12.5f));
    g.drawText (juce::String ((int) entries.size()) + " / " + juce::String (ReferenceLibrary::kMaxReferences),
                header, juce::Justification::centredRight);
    g.setColour (bodyLine);
    g.drawHorizontalLine (kHeader - 1, 0.0f, (float) getWidth());

    if (entries.empty())
    {
        auto hint = getLocalBounds().withTrimmedTop (kHeader).reduced (14).withTrimmedBottom (44).toFloat();
        juce::Path border;
        border.addRoundedRectangle (hint, 6.0f);
        juce::Path dashed;
        const float dashes[] = { 5.0f, 4.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, border, dashes, 2);
        g.setColour (dropHighlight ? ref : ink.withAlpha (0.35f));
        g.fillPath (dashed);

        g.setColour (ink);
        g.setFont (font (14.0f, true));
        g.drawText ("Drop reference tracks here", hint.withTrimmedBottom (20.0f), juce::Justification::centred);
        g.setFont (mono (11.5f));
        g.setColour (inkDim);
        g.drawText ("WAV  AIFF  FLAC  MP3  OGG", hint.withTrimmedTop (24.0f), juce::Justification::centred);
        return;
    }

    if (dropHighlight)
    {
        g.setColour (ref);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), radius, 1.5f);
    }

    const int rowH = rowHeight();
    const bool thumbnails = rowH >= 64;

    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];
        auto row = rowBounds (i);
        const bool isActive = e.id == activeId;

        if (isActive || i == hoverRow)
        {
            g.setColour (isActive ? bodyTint : bodyLo.withAlpha (0.55f));
            g.fillRect (row.reduced (0, 1));
        }
        if (i < (int) entries.size() - 1 && ! isActive && entries[(size_t) i + 1].id != activeId)
        {
            g.setColour (bodyLine);
            g.drawHorizontalLine (row.getBottom() - 1, 16.0f, (float) getWidth() - 16.0f);
        }

        auto titleLine = row.withHeight (32).withTrimmedTop (2);

        // visibility dot
        {
            auto dot = visibleBounds (i).toFloat();
            dot = dot.withSizeKeepingCentre (12.0f, 12.0f);
            if (colours.count (e.id))
            {
                g.setColour (colours.at (e.id));
                g.fillEllipse (dot);
            }
            else
            {
                g.setColour (inkDim);
                g.drawEllipse (dot.reduced (0.75f), 1.4f);
            }
        }

        // remove button on hover
        if (i == hoverRow)
        {
            auto x = removeBounds (i).toFloat().reduced (5.0f);
            g.setColour (inkDim);
            g.drawLine (x.getX(), x.getY(), x.getRight(), x.getBottom(), 1.4f);
            g.drawLine (x.getRight(), x.getY(), x.getX(), x.getBottom(), 1.4f);
        }
        titleLine.removeFromRight (34);

        // loudness / status
        juce::String right;
        juce::Colour rightColour = ink;
        switch (e.status)
        {
            case ReferenceEntry::Status::Pending:
            case ReferenceEntry::Status::Analysing: right = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")); rightColour = inkDim; break;
            case ReferenceEntry::Status::Error:     right = "!"; rightColour = bad; break;
            case ReferenceEntry::Status::Ready:     right = formatLufs (e.integratedLufs); break;
        }
        g.setFont (mono (13.5f, true));
        g.setColour (rightColour);
        g.drawText (right, titleLine.removeFromRight (56), juce::Justification::centredRight, true);

        // corridor chip
        if (e.status != ReferenceEntry::Status::Error)
        {
            auto cb = corridorBounds (i).toFloat().withSizeKeepingCentre (17.0f, 15.0f);
            g.setFont (font (10.0f, true));
            if (e.inCorridor)
            {
                g.setColour (bodyLine.withAlpha (0.8f));
                g.fillRoundedRectangle (cb, 2.5f);
                g.setColour (ink.withAlpha (0.45f));
                g.drawRoundedRectangle (cb, 2.5f, 1.0f);
                g.setColour (ink);
            }
            else
            {
                g.setColour (ink.withAlpha (0.22f));
                g.drawRoundedRectangle (cb, 2.5f, 1.0f);
                g.setColour (ink.withAlpha (0.3f));
            }
            g.drawText ("C", cb, juce::Justification::centred);
        }
        titleLine.removeFromRight (30);

        titleLine.removeFromLeft (38);
        g.setFont (font (14.5f, isActive));
        g.setColour (ink);
        g.drawText (e.name, titleLine.withTrimmedRight (6), juce::Justification::centredLeft, true);

        if (thumbnails)
        {
            auto wave = row.withTrimmedTop (34).withTrimmedBottom (10).reduced (16, 0).toFloat();
            if (e.status == ReferenceEntry::Status::Error)
            {
                g.setFont (font (12.0f));
                g.setColour (bad);
                g.drawText (e.error, wave, juce::Justification::centredLeft, true);
            }
            else if (e.status != ReferenceEntry::Status::Ready)
            {
                g.setFont (font (12.0f));
                g.setColour (inkDim);
                g.drawText ("Analysing...", wave, juce::Justification::centredLeft, true);
            }
            else
            {
                drawThumbnail (g, wave, e);
            }
        }
    }
}

void ReferenceList::mouseMove (const juce::MouseEvent& e)
{
    lastMouse = e.getPosition();
    const int row = rowAt (e.y);
    if (row != hoverRow) { hoverRow = row; repaint(); }
}

void ReferenceList::mouseDown (const juce::MouseEvent& e)
{
    const int row = rowAt (e.y);
    if (row < 0) return;

    const int id = entries[(size_t) row].id;
    if (e.mods.isPopupMenu())
    {
        const auto entry = entries[(size_t) row];
        juce::PopupMenu m;
        m.addItem ("Select", entry.id != activeId, false, [this, id] { library.setActive (id); });
        m.addItem ("Show as curve", entry.id != activeId, entry.visible || entry.id == activeId, [this, id, entry] { library.setVisible (id, ! entry.visible); });
        m.addItem ("Include in corridor", true, entry.inCorridor, [this, id, entry] { library.setInCorridor (id, ! entry.inCorridor); });
        m.addSeparator();
        m.addItem ("Move up", row > 0, false, [this, id, row] { library.moveEntry (id, row - 1); });
        m.addItem ("Move down", row < (int) entries.size() - 1, false, [this, id, row] { library.moveEntry (id, row + 1); });
        m.addSeparator();
        m.addItem (entry.status == ReferenceEntry::Status::Error ? "Find the file..." : "Relink to another file...", [this, id] { if (onRelink) onRelink (id); });
        m.addItem ("Show in folder", entry.file.existsAsFile(), false, [entry] { entry.file.revealToUser(); });
        m.addSeparator();
        m.addItem ("Remove", [this, id] { library.removeEntry (id); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        return;
    }
    if (removeBounds (row).contains (e.getPosition()))
    {
        library.removeEntry (id);
        return;
    }
    if (visibleBounds (row).expanded (3).contains (e.getPosition()))
    {
        if (id != activeId)
            library.setVisible (id, ! entries[(size_t) row].visible);
        return;
    }
    if (corridorBounds (row).expanded (3).contains (e.getPosition()))
    {
        library.setInCorridor (id, ! entries[(size_t) row].inCorridor);
        return;
    }
    library.setActive (id);
    dragId = id;
}

void ReferenceList::mouseDrag (const juce::MouseEvent& e)
{
    if (dragId == 0 || e.getDistanceFromDragStart() < 5)
        return;

    const int target = juce::jlimit (0, (int) entries.size() - 1, (e.y - kHeader) / rowHeight());
    const auto it = std::find_if (entries.begin(), entries.end(), [this] (const ReferenceEntry& x) { return x.id == dragId; });
    if (it != entries.end() && (int) std::distance (entries.begin(), it) != target)
    {
        library.moveEntry (dragId, target);
        entries = library.getEntries();   // keep local order in sync while dragging
        repaint();
    }
}

// ===========================================================================
// Editor
// ===========================================================================

LuppEditor::LuppEditor (LuppProcessor& p)
    : juce::AudioProcessorEditor (p),
      proc (p),
      mixPanel (p.meterMix, false),
      refPanel (p.meterRef, true),
      refList (p.library),
      viewData (p),
      tabs (viewData),
      comparePage (viewData),
      spectrumPage (viewData),
      playbackPage (viewData),
      correlationPage (viewData),
      stereoPage (viewData),
      dynamicsPage (viewData),
      loudnessPage (viewData)
{
    setLookAndFeel (&lnf);

    abSwitch.onToggle = [this] { proc.toggleAB(); };
    abSwitch.setTooltip ("Switch between your mix (A) and the reference (B). Shortcut: B");
    addAndMakeVisible (abSwitch);
    addAndMakeVisible (mixPanel);
    addAndMakeVisible (refPanel);
    addAndMakeVisible (refList);
    addAndMakeVisible (tabs);
    for (int i = 0; i < ViewSettings::kNumPages; ++i)
        addChildComponent (pageFor (i));
    tabs.onPageChange = [this] (int i) { showPage (i); };
    showPage (viewData.view.page);

    // Monitor mode buttons
    const juce::StringArray monitorNames { "Stereo", "Mono", "L", "R", "Side" };
    for (int i = 0; i < monitorNames.size(); ++i)
    {
        auto* b = monitorButtons.add (new juce::TextButton (monitorNames[i]));
        b->setClickingTogglesState (false);
        b->onClick = [this, i]
        {
            if (auto* param = proc.params.getParameter (ParamIDs::monitor))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost (param->convertTo0to1 ((float) i));
                param->endChangeGesture();
            }
        };
        addAndMakeVisible (b);
    }

    // Loudness matching
    matchLabel.setText ("MATCH", juce::dontSendNotification);
    matchLabel.setColour (juce::Label::textColourId, ink);
    matchLabel.setFont (spaced (11.0f));
    matchLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (matchLabel);

    matchBox.addItemList ({ "Off", "Ref to mix", "Mix to ref", "Target LUFS", "Quietest" }, 1);
    matchBox.setTooltip ("Loudness matching, based on integrated LUFS");
    addAndMakeVisible (matchBox);
    matchAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.params, ParamIDs::matchMode, matchBox);

    targetSlider.setSliderStyle (juce::Slider::LinearBar);
    targetSlider.setTextValueSuffix (" LUFS");
    targetSlider.setTooltip ("Target loudness for the Target LUFS mode");
    addAndMakeVisible (targetSlider);
    targetAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, ParamIDs::target, targetSlider);

    // Reference sync offset
    offsetLabel.setText ("START OFFSET", juce::dontSendNotification);
    offsetLabel.setColour (juce::Label::textColourId, ink);
    offsetLabel.setFont (spaced (10.5f));
    addAndMakeVisible (offsetLabel);

    offsetSlider.setSliderStyle (juce::Slider::LinearBar);
    offsetSlider.setTextValueSuffix (" s");
    offsetSlider.setTooltip ("Project time where the reference track starts playing");
    addAndMakeVisible (offsetSlider);
    offsetAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, ParamIDs::offset, offsetSlider);

    alignButton.setTooltip ("Make the reference start at the current DAW position");
    alignButton.onClick = [this]
    {
        if (auto* param = proc.params.getParameter (ParamIDs::offset))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 ((float) proc.hostPositionSeconds.load()));
            param->endChangeGesture();
        }
    };
    addAndMakeVisible (alignButton);

    addButton.getProperties().set ("flat", true);
    addButton.setTooltip ("Add reference tracks (or drop files on the list)");
    addButton.onClick = [this] { openFileChooser(); };
    addAndMakeVisible (addButton);

    resetButton.setTooltip ("Restart integrated loudness, LRA, true peak and the mix average for both sides (or double-click a meter)");
    resetButton.onClick = [this] { proc.resetMeters(); };
    addAndMakeVisible (resetButton);
    mixPanel.onDoubleClick = [this] { proc.resetMeters(); };
    refPanel.onDoubleClick = [this] { proc.resetMeters(); };

    blindButton.setTooltip ("Blind test: X and Y are your mix and the reference in random order");
    blindButton.onClick = [this]
    {
        if (blindPanel.isRunning()) blindPanel.stop();
        else if (! blindPanel.start()) flash ("The blind test needs a loaded reference");
        abSwitch.setBlind (blindPanel.isRunning());
    };
    blindPanel.onFinished = [this] { abSwitch.setBlind (false); };
    addAndMakeVisible (blindButton);
    addChildComponent (blindPanel);

    helpButton.setTooltip ("Quick guide: shortcuts and mouse gestures (H)");
    helpButton.onClick = [this] { helpOverlay.setVisible (true); helpOverlay.toFront (false); };
    addAndMakeVisible (helpButton);
    addChildComponent (helpOverlay);

    saveImageButton.setTooltip ("Save a picture of the plugin window (PNG)");
    saveImageButton.onClick = [this] { saveImage(); };
    addAndMakeVisible (saveImageButton);

    refList.onRelink = [this] (int id) { relinkReference (id); };
    refList.onLayoutChange = [this] { resized(); };

    proc.library.addChangeListener (this);
    refList.refresh();
    updateTrackInfo();

    // reopen at the size it had last time (read it before the size limits trigger a resize)
    const int savedW = juce::jlimit (1000, 2560, (int) proc.params.state.getProperty ("editorW", 1280));
    const int savedH = juce::jlimit (760, 1600, (int) proc.params.state.getProperty ("editorH", 900));
    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (1000, 760, 2560, 1600);
    setSize (savedW, savedH);
    sizeRestored = true;

    // The very first time L.U.P.P opens, show the quick guide
    if (! (bool) proc.params.state.getProperty ("seenHelp", false))
    {
        proc.params.state.setProperty ("seenHelp", true, nullptr);
        helpOverlay.setVisible (true);
        helpOverlay.toFront (false);
    }

    sendLookAndFeelChange();   // make sure every child (slider text boxes too) is built with the L.U.P.P look
    timerCallback();   // correct state on the very first frame
    startTimerHz (30);
}

LuppEditor::~LuppEditor()
{
    proc.library.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void LuppEditor::paint (juce::Graphics& g)
{
    g.fillAll (body);

    // Top bar: a slim instrument strip under a hairline
    g.setColour (bodyLine);
    g.drawHorizontalLine (topBar.getBottom() - 1, 0.0f, (float) getWidth());
    for (int x : topSeparators)
        g.drawVerticalLine (x, (float) topBar.getY() + 14.0f, (float) topBar.getBottom() - 14.0f);

    // Logo: the three-leaf mark, L.U.P.P. in spaced capitals and the maker underneath
    {
        auto logo = topBar.withTrimmedLeft (22).withWidth (240).toFloat();
        drawLeafMark (g, logo.removeFromLeft (38.0f).withSizeKeepingCentre (38.0f, 38.0f));
        logo.removeFromLeft (12.0f);
        auto lines = logo.withSizeKeepingCentre (logo.getWidth(), 36.0f);
        g.setFont (juce::Font (juce::FontOptions().withTypeface (typeface (1)).withHeight (24.0f).withKerningFactor (0.2f)));
        g.setColour (ink);
        g.drawText ("L.U.P.P.", lines.removeFromTop (23.0f), juce::Justification::centredLeft);
        g.setFont (spaced (9.5f, true));
        g.setColour (ink.withAlpha (0.8f));
        g.drawText ("LITTLE RED CABIN", lines.withTrimmedTop (2.0f), juce::Justification::topLeft);
    }

    // Sidebar: same ivory, a hairline to the workspace and one above its anchor controls
    g.setColour (bodyLine);
    g.drawVerticalLine (sidebar.getRight(), (float) sidebar.getY(), (float) sidebar.getBottom());
    g.drawHorizontalLine (sidebarControls.getY(), (float) sidebar.getX() + 16.0f, (float) sidebar.getRight() - 16.0f);

    // Transport row: where the reference is, under a hairline
    g.drawHorizontalLine (statusBar.getY(), (float) statusBar.getX(), (float) statusBar.getRight());
    auto row = statusBar.withTrimmedTop (1).toFloat();
    const auto buttonsLeft = (float) saveImageButton.getX();
    g.drawVerticalLine ((int) buttonsLeft - 14, row.getY() + 10.0f, row.getBottom() - 10.0f);
    auto info = row.withRight (buttonsLeft - 28.0f);

    const bool playing = proc.hostPlaying.load();
    auto led = info.removeFromLeft (14.0f).withSizeKeepingCentre (8.0f, 8.0f);
    g.setColour (playing ? mix.darker (0.15f) : ink.withAlpha (0.25f));
    g.fillEllipse (led);
    info.removeFromLeft (8.0f);

    if (transportTime.isNotEmpty() && statusText.isEmpty())
    {
        const auto timeFont = mono (14.0f, true);
        g.setFont (timeFont);
        g.setColour (ink);
        const float w = textWidth (timeFont, transportTime) + 20.0f;
        g.drawText (transportTime, info.removeFromLeft (w), juce::Justification::centredLeft);
        if (transportProgress >= 0.0f)
        {
            // a read-only position line: sage up to the playhead, a fine rule after it
            auto line = info.withSizeKeepingCentre (info.getWidth(), 3.0f);
            g.setColour (bodyLine);
            g.fillRoundedRectangle (line, 1.5f);
            g.setColour (mix.darker (0.1f));
            g.fillRoundedRectangle (line.withWidth (line.getWidth() * transportProgress), 1.5f);
        }
    }
    else
    {
        g.setFont (font (13.0f));
        g.setColour (inkDim);
        g.drawText (statusText, info, juce::Justification::centredLeft, true);
    }
}

void LuppEditor::resized()
{
    auto r = getLocalBounds();
    topBar = r.removeFromTop (64);
    topSeparators.clear();

    // Top bar controls: logo | monitor keys | blind test | match | help
    {
        // A narrow window drops the MATCH caption and tightens the gaps so every key keeps its full text
        const bool compact = getWidth() < 1180;
        const int gap = compact ? 10 : 16;
        auto bar = topBar.reduced (compact ? 14 : 18, 15);
        bar.removeFromLeft (compact ? 206 : 232);
        topSeparators.push_back (bar.getX() - gap);

        helpButton.setBounds (bar.removeFromRight (34));
        bar.removeFromRight (gap);
        topSeparators.push_back (bar.getRight());
        bar.removeFromRight (gap);

        targetSlider.setBounds (bar.removeFromRight (compact ? 104 : 124));
        bar.removeFromRight (8);
        matchBox.setBounds (bar.removeFromRight (compact ? 120 : juce::jlimit (124, 150, getWidth() / 10)));
        matchLabel.setVisible (! compact);
        if (! compact)
        {
            bar.removeFromRight (8);
            matchLabel.setBounds (bar.removeFromRight (56));
            bar.removeFromRight (12);
        }
        if (! compact) topSeparators.push_back (bar.getRight());
        bar.removeFromRight (gap);

        blindButton.setBounds (bar.removeFromRight (keyWidth (blindButton.getButtonText(), compact ? 22 : 36)));
        bar.removeFromRight (gap);
        topSeparators.push_back (bar.getRight());

        bar.removeFromLeft (8);
        // Equal keys when there is room, otherwise each key as wide as its caption needs
        const int n = monitorButtons.size();
        const int equal = (bar.getWidth() - 24) / n;
        int widest = 0;
        for (auto* b : monitorButtons) widest = juce::jmax (widest, keyWidth (b->getButtonText(), 24));
        int pad = 24;
        auto total = [&] (int p) { int t = 0; for (auto* b : monitorButtons) t += juce::jmax (40, keyWidth (b->getButtonText(), p)); return t; };
        while (pad > 10 && total (pad) > bar.getWidth()) pad -= 2;
        for (int i = 0; i < n; ++i)
        {
            auto* b = monitorButtons[i];
            const int w = equal >= widest ? juce::jmin (76, equal) : juce::jmax (40, keyWidth (b->getButtonText(), pad));
            b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < n - 1 ? juce::Button::ConnectedOnRight : 0));
            b->setBounds (bar.removeFromLeft (w));
            bar.removeFromLeft (-1);
        }
    }

    if (sizeRestored)
    {
        proc.params.state.setProperty ("editorW", getWidth(), nullptr);
        proc.params.state.setProperty ("editorH", getHeight(), nullptr);
    }
    helpOverlay.setBounds (getLocalBounds());

    // Left: the references sidebar, full height
    sidebar = r.removeFromLeft (juce::jlimit (250, 360, getWidth() * 21 / 100));
    {
        auto s = sidebar;
        auto controls = s.removeFromBottom (102);
        sidebarControls = controls;
        controls = controls.reduced (16, 14);
        alignButton.setBounds (controls.removeFromTop (32));
        controls.removeFromTop (10);
        auto offsetRow = controls.removeFromTop (30);
        offsetLabel.setBounds (offsetRow.removeFromLeft (offsetRow.getWidth() / 2));
        offsetSlider.setBounds (offsetRow);

        refList.setBounds (s);
        const int listBottom = juce::jmin (refList.getY() + refList.contentHeight() + 6, s.getBottom() - 40);
        addButton.setBounds (s.getX() + 10, refList.getEntriesCount() == 0 ? s.getBottom() - 44 : listBottom, 200, 34);
    }

    // Right: the workspace with A/B, tabs, page, meters and the transport row
    auto work = r.withTrimmedLeft (1);
    statusBar = work.removeFromBottom (52).reduced (16, 0);
    {
        auto sb = statusBar.reduced (0, 9);
        resetButton.setBounds (sb.removeFromRight (keyWidth (resetButton.getButtonText(), 40)));
        sb.removeFromRight (10);
        saveImageButton.setBounds (sb.removeFromRight (keyWidth (saveImageButton.getButtonText(), 40)));
    }

    auto content = work.reduced (16, 0).withTrimmedTop (14);
    abSwitch.setBounds (content.removeFromTop (52));
    content.removeFromTop (6);
    tabs.setBounds (content.removeFromTop (44));
    content.removeFromTop (4);

    auto meters = content.removeFromBottom (158);
    content.removeFromBottom (12);
    for (int i = 0; i < ViewSettings::kNumPages; ++i)
        pageFor (i)->setBounds (content);

    blindPanel.setBounds (tabs.getBounds().getUnion (meters));
    const int half = (meters.getWidth() - 12) / 2;
    mixPanel.setBounds (meters.removeFromLeft (half));
    meters.removeFromLeft (12);
    refPanel.setBounds (meters);
}

juce::Component* LuppEditor::pageFor (int index)
{
    switch (index)
    {
        case ViewSettings::Compare:     return &comparePage;
        case ViewSettings::Playback:    return &playbackPage;
        case ViewSettings::Correlation: return &correlationPage;
        case ViewSettings::Stereo:      return &stereoPage;
        case ViewSettings::Dynamics:    return &dynamicsPage;
        case ViewSettings::Loudness:    return &loudnessPage;
        default:                        return &spectrumPage;
    }
}

void LuppEditor::showPage (int index)
{
    for (int i = 0; i < ViewSettings::kNumPages; ++i)
        pageFor (i)->setVisible (i == index);
    viewData.refresh();
    if (index == ViewSettings::Spectrum) spectrumPage.update();
    else if (auto* page = dynamic_cast<Page*> (pageFor (index))) page->update();
    tabs.repaint();
}

bool LuppEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (helpOverlay.isVisible()) helpOverlay.setVisible (false);
        else spectrumPage.setBandOff();
        return true;
    }
    if (key == juce::KeyPress::upKey)   { cycleReference (-1); return true; }
    if (key == juce::KeyPress::downKey) { cycleReference (1);  return true; }
    if (key == juce::KeyPress::tabKey)
    {
        const int n = ViewSettings::kNumPages;
        const int next = (viewData.view.page + (key.getModifiers().isShiftDown() ? n - 1 : 1)) % n;
        viewData.view.page = next;
        viewData.saveView();
        showPage (next);
        return true;
    }
    const auto c = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
    auto toggleMonitor = [this] (MonitorMode m)
    {
        const int current = (int) proc.params.getRawParameterValue (ParamIDs::monitor)->load();
        proc.setParam (ParamIDs::monitor, current == (int) m ? 0.0f : (float) m);
    };
    if (c == 'm') { toggleMonitor (MonitorMode::Mono); return true; }
    if (c == 's') { toggleMonitor (MonitorMode::Sides); return true; }
    if (c == 'l')
    {
        const bool loop = (int) proc.params.getRawParameterValue (ParamIDs::refMode)->load() == 1;
        proc.setParam (ParamIDs::refMode, loop ? 0.0f : 1.0f);
        return true;
    }
    if (c == 'h' || c == '?')
    {
        helpOverlay.setVisible (! helpOverlay.isVisible());
        helpOverlay.toFront (false);
        return true;
    }
    if (c == 'b')
    {
        proc.toggleAB();
        return true;
    }
    if (c >= '1' && c <= '9')   // 1-9 selects a reference
    {
        const auto entries = proc.library.getEntries();
        const auto index = (size_t) (c - '1');
        if (index < entries.size())
            proc.library.setActive (entries[index].id);
        return true;
    }
    return false;
}

bool LuppEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (proc.formatManager.findFormatForFileExtension (juce::File (f).getFileExtension()) != nullptr)
            return true;
    return false;
}

void LuppEditor::filesDropped (const juce::StringArray& files, int, int)
{
    refList.setDropHighlight (false);
    juce::StringArray audioFiles;
    for (auto& f : files)
        if (proc.formatManager.findFormatForFileExtension (juce::File (f).getFileExtension()) != nullptr)
            audioFiles.add (f);
    proc.library.addFiles (audioFiles);
}

void LuppEditor::flash (const juce::String& message)
{
    flashMessage = message;
    flashUntil = juce::Time::getMillisecondCounter() + 4000;
}

void LuppEditor::cycleReference (int delta)
{
    const auto entries = proc.library.getEntries();
    if (entries.empty()) return;
    int index = 0;
    for (size_t i = 0; i < entries.size(); ++i)
        if (entries[i].id == proc.library.getActiveId()) index = (int) i;
    index = (index + delta + (int) entries.size()) % (int) entries.size();
    proc.library.setActive (entries[(size_t) index].id);
}

void LuppEditor::relinkReference (int id)
{
    chooser = std::make_unique<juce::FileChooser> ("Find the reference file", juce::File (proc.params.state.getProperty ("lastFolder").toString()),
                                                   proc.getFileWildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, id] (const juce::FileChooser& fc)
                          {
                              if (fc.getResult().existsAsFile())
                              {
                                  proc.params.state.setProperty ("lastFolder", fc.getResult().getParentDirectory().getFullPathName(), nullptr);
                                  proc.library.relink (id, fc.getResult());
                              }
                          });
}

void LuppEditor::saveImage()
{
    auto image = createComponentSnapshot (getLocalBounds(), true, 1.0f);
    const auto name = "L.U.P.P " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S") + ".png";
    chooser = std::make_unique<juce::FileChooser> ("Save image", juce::File::getSpecialLocation (juce::File::userPicturesDirectory).getChildFile (name), "*.png");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, image] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f == juce::File()) return;
                              f = f.withFileExtension ("png");
                              f.deleteFile();
                              juce::PNGImageFormat png;
                              if (auto os = f.createOutputStream())
                                  if (png.writeImageToStream (image, *os))
                                      flash ("Saved " + f.getFullPathName());
                          });
}

void LuppEditor::openFileChooser()
{
    chooser = std::make_unique<juce::FileChooser> ("Add reference tracks", juce::File (proc.params.state.getProperty ("lastFolder").toString()),
                                                   proc.getFileWildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& fc)
                          {
                              juce::StringArray paths;
                              for (auto& f : fc.getResults())
                                  paths.add (f.getFullPathName());
                              if (! fc.getResults().isEmpty())
                                  proc.params.state.setProperty ("lastFolder", fc.getResults()[0].getParentDirectory().getFullPathName(), nullptr);
                              proc.library.addFiles (paths);
                          });
}

void LuppEditor::updateTrackInfo()
{
    const auto entries = proc.library.getEntries();
    const int active = proc.library.getActiveId();
    for (auto& e : entries)
        if (e.id == active)
        {
            refPanel.setTrackInfo (e.name, e.hasLoudness() ? e.integratedLufs : std::numeric_limits<float>::quiet_NaN());
            abSwitch.setReferenceName (e.name);
            return;
        }
    refPanel.setTrackInfo ({}, std::numeric_limits<float>::quiet_NaN());
    abSwitch.setReferenceName ({});
}

void LuppEditor::timerCallback()
{
    const bool isB = proc.params.getRawParameterValue (ParamIDs::ab)->load() > 0.5f;
    abSwitch.setState (isB);

    const int monitor = (int) proc.params.getRawParameterValue (ParamIDs::monitor)->load();
    for (int i = 0; i < monitorButtons.size(); ++i)
        monitorButtons[i]->setToggleState (i == monitor, juce::dontSendNotification);

    mixPanel.setActive (! isB);
    refPanel.setActive (isB);
    mixPanel.setGainDb (proc.appliedMixGainDb.load());
    refPanel.setGainDb (proc.appliedRefGainDb.load());
    mixPanel.setTruePeak (proc.truePeakMixDb.load());
    refPanel.setTruePeak (proc.truePeakRefDb.load());
    blindButton.setToggleState (blindPanel.isRunning(), juce::dontSendNotification);
    abSwitch.setBlind (blindPanel.isRunning());

    // Reference state + status line
    const bool playing = proc.hostPlaying.load();
    const int activeId = proc.library.getActiveId();
    double lengthSeconds = 0.0;
    for (auto& e : proc.library.getEntries())
        if (e.id == activeId) lengthSeconds = e.lengthSeconds;

    juce::String refMessage;
    transportTime.clear();
    transportProgress = -1.0f;
    if (activeId == 0)
    {
        refMessage = "Drop a reference track in the list to the left";
        statusText = "No reference loaded";
    }
    else if (! proc.library.isActiveLoaded())
    {
        refMessage = "Loading reference...";
        statusText = "Loading reference...";
    }
    else if (! playing)
    {
        statusText = juce::String (juce::CharPointer_UTF8 ("Stopped \xe2\x80\x94 start playback in your DAW. The reference follows the DAW transport."));
    }
    else
    {
        const double pos = proc.refPositionSeconds.load();
        statusText.clear();
        transportTime = formatTime (pos) + " / " + formatTime (lengthSeconds);
        if (lengthSeconds > 0.0)
            transportProgress = (float) juce::jlimit (0.0, 1.0, pos / lengthSeconds);
        if (pos > lengthSeconds && lengthSeconds > 0.0)
            statusText = "Reference " + transportTime + "  (past the end of the reference)";
    }
    refPanel.setInactiveMessage (refMessage);
    if (juce::Time::getMillisecondCounter() < flashUntil)
        statusText = flashMessage;

    mixPanel.repaint();
    refPanel.repaint();
    viewData.refresh();
    if (viewData.view.page == ViewSettings::Spectrum) spectrumPage.update();
    else if (auto* page = dynamic_cast<Page*> (pageFor (viewData.view.page))) page->update();
    repaint (statusBar);
}

} // namespace lupp
