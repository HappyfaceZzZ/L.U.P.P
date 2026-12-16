#include "PluginEditor.h"

namespace lupp
{

using namespace theme;

// ===========================================================================
// ABSwitch
// ===========================================================================

void ABSwitch::paint (juce::Graphics& g)
{
    // Two hardware keys side by side. The pressed key is dark with a lit LED.
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float gap = 8.0f;
    auto left = r.withWidth ((r.getWidth() - gap) * 0.5f);
    auto right = r.withLeft (left.getRight() + gap);

    auto drawKeyHalf = [&] (juce::Rectangle<float> area, bool on, juce::Colour led, const juce::String& letter,
                            const juce::String& word)
    {
        drawKey (g, area, on, hover && ! on, false);

        auto inner = area.reduced (16.0f, 0.0f);
        const auto fg = on ? text : ink;
        g.setColour (fg);
        g.setFont (font (area.getHeight() * 0.46f, true));
        auto letterArea = inner.removeFromLeft (area.getHeight() * 0.55f);
        g.drawText (letter, letterArea, juce::Justification::centredLeft);
        g.setFont (spaced (juce::jmin (12.0f, area.getHeight() * 0.2f)));
        g.setColour (on ? textDim : inkDim);
        g.drawText (word, inner.withTrimmedRight (24.0f), juce::Justification::centredLeft);

        // LED
        const float d = 8.0f;
        auto ledArea = juce::Rectangle<float> (area.getRight() - 16.0f - d, area.getCentreY() - d * 0.5f, d, d);
        if (on)
        {
            g.setColour (led.withAlpha (0.25f));
            g.fillEllipse (ledArea.expanded (3.0f));
            g.setColour (led);
            g.fillEllipse (ledArea);
        }
        else
        {
            g.setColour (bodyLo);
            g.fillEllipse (ledArea);
            g.setColour (bodyLine);
            g.drawEllipse (ledArea, 1.0f);
        }
    };

    if (blind)
    {
        const juce::Colour neutral (0xfff2efe8);
        drawKeyHalf (left, ! b, neutral, "X", "BLIND");
        drawKeyHalf (right, b, neutral, "Y", "BLIND");
    }
    else
    {
        drawKeyHalf (left, ! b, mix, "A", "MIX");
        drawKeyHalf (right, b, ref, "B", "REFERENCE");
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
    g.setFont (mono (13.0f, true));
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
        g.setColour (text.withAlpha (0.8f));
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
    g.setColour (active ? c : bodyLine);
    g.drawRoundedRectangle (r, radius, active ? 1.5f : 1.0f);

    auto area = r.reduced (16.0f, 10.0f);

    // Header: name, track (B), match gain
    auto header = area.removeFromTop (22.0f);
    g.setColour (c);
    g.fillEllipse (header.getX(), header.getCentreY() - 4.5f, 9.0f, 9.0f);
    g.setFont (spaced (11.5f));
    g.setColour (text);
    const juce::String title = isRef ? "B  REFERENCE" : "A  MIX";
    g.drawText (title, header.withTrimmedLeft (16.0f), juce::Justification::centredLeft);

    const bool gainActive = std::abs (gainDb) >= 0.05f;
    g.setFont (mono (11.5f, true));
    g.setColour (gainActive ? c : textFaint);
    g.drawText ("MATCH " + formatDb (gainDb), header, juce::Justification::centredRight);

    if (isRef)
    {
        auto line = header.withTrimmedLeft (130.0f).withTrimmedRight (110.0f);
        g.setFont (font (12.0f));
        g.setColour (textDim);
        const auto fileLoudness = std::isnan (trackLufs) ? juce::String() : "  (" + formatLufs (trackLufs) + " LUFS)";
        g.drawText (trackName + fileLoudness, line, juce::Justification::centredLeft, true);
    }

    area.removeFromTop (6.0f);
    auto stats = area.removeFromBottom (34.0f);

    // Left: integrated
    auto left = area.removeFromLeft (area.getWidth() * 0.38f);
    if (inactiveMessage.isNotEmpty())
    {
        g.setFont (font (13.0f));
        g.setColour (textDim);
        g.drawFittedText (inactiveMessage, left.toNearestInt(), juce::Justification::centredLeft, 3);
    }
    else
    {
        g.setFont (mono (juce::jmin (40.0f, left.getHeight() * 0.62f), true));
        g.setColour (text);
        g.drawText (formatLufs (meter.integrated()), left.withTrimmedBottom (14.0f), juce::Justification::centredLeft);
        g.setFont (spaced (9.5f));
        g.setColour (textDim);
        g.drawText ("LUFS INTEGRATED", left.removeFromBottom (14.0f), juce::Justification::centredLeft);
    }

    // Right: momentary + short-term bars
    area.removeFromLeft (12.0f);
    const float barH = 28.0f;
    const float gap = juce::jmax (4.0f, (area.getHeight() - 2.0f * barH) / 3.0f);
    area.removeFromTop (gap);
    drawBar (g, area.removeFromTop (barH), "Momentary", meter.momentary(), meter.maxMomentaryValue(), c);
    area.removeFromTop (gap);
    drawBar (g, area.removeFromTop (barH), "Short-term", meter.shortTerm(), meter.maxShortTermValue(), c);

    // Bottom: stats in one row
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
        g.setFont (spaced (9.0f));
        g.setColour (textDim);
        g.drawText (labels[i], cell.removeFromTop (14.0f), juce::Justification::centredLeft);
        g.setFont (mono (13.0f, true));
        g.setColour (i == 1 && peak > -1.0f ? (peak > 0.0f ? bad : warn) : text);
        g.drawText (values[i], cell, juce::Justification::centredLeft);
    }
}

// ===========================================================================
// ReferenceList
// ===========================================================================

void ReferenceList::refresh()
{
    entries = library.getEntries();
    activeId = library.getActiveId();
    colours = assignCurveColours (entries, activeId);
    repaint();
}

juce::Rectangle<int> ReferenceList::visibleBounds (int row) const
{
    return rowBounds (row).withTrimmedRight (30 + 64 + 24).removeFromRight (22).reduced (3, 11);
}

juce::Rectangle<int> ReferenceList::corridorBounds (int row) const
{
    return rowBounds (row).withTrimmedRight (30 + 64).removeFromRight (22).reduced (3, 11);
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

juce::Rectangle<int> ReferenceList::rowBounds (int row) const
{
    return { 0, kHeader + row * kRow, getWidth(), kRow };
}

juce::Rectangle<int> ReferenceList::removeBounds (int row) const
{
    return rowBounds (row).removeFromRight (30).reduced (4);
}

int ReferenceList::rowAt (int y) const
{
    if (y < kHeader) return -1;
    const int row = (y - kHeader) / kRow;
    return row < (int) entries.size() ? row : -1;
}

void ReferenceList::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (background);
    g.fillRoundedRectangle (r, radius);
    g.setColour (dropHighlight ? ref : bodyLine);
    g.drawRoundedRectangle (r, radius, dropHighlight ? 1.5f : 1.0f);

    auto header = getLocalBounds().removeFromTop (kHeader).reduced (14, 0);
    g.setFont (spaced (11.0f));
    g.setColour (textDim);
    g.drawText ("REFERENCES", header, juce::Justification::centredLeft);
    g.drawText (juce::String ((int) entries.size()) + " / " + juce::String (ReferenceLibrary::kMaxReferences),
                header, juce::Justification::centredRight);

    if (entries.empty())
    {
        auto hint = getLocalBounds().withTrimmedTop (kHeader).reduced (14).toFloat();
        juce::Path border;
        border.addRoundedRectangle (hint, 8.0f);
        juce::Path dashed;
        const float dashes[] = { 6.0f, 5.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, border, dashes, 2);
        g.setColour (dropHighlight ? ref : textFaint);
        g.fillPath (dashed);

        g.setColour (textDim);
        g.setFont (font (14.0f, true));
        g.drawText ("Drop reference tracks here", hint.withTrimmedBottom (20.0f), juce::Justification::centred);
        g.setFont (font (12.0f));
        g.setColour (textFaint);
        g.drawText ("WAV  AIFF  FLAC  MP3  OGG", hint.withTrimmedTop (24.0f), juce::Justification::centred);
        return;
    }

    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];
        auto row = rowBounds (i).reduced (6, 2);
        const bool isActive = e.id == activeId;

        if (isActive || i == hoverRow)
        {
            g.setColour (isActive ? panelHi.brighter (0.04f) : panelHi.withAlpha (0.6f));
            g.fillRoundedRectangle (row.toFloat(), 6.0f);
        }
        if (isActive)
        {
            g.setColour (ref);
            g.fillRoundedRectangle (row.removeFromLeft (3).toFloat(), 1.5f);
        }
        else row.removeFromLeft (3);

        row.removeFromLeft (6);
        g.setFont (mono (12.0f));
        g.setColour (isActive ? ref : textFaint);
        g.drawText (juce::String (i + 1), row.removeFromLeft (20), juce::Justification::centredLeft);

        // right-hand side: loudness / status, then remove button on hover
        if (i == hoverRow)
        {
            auto x = removeBounds (i).toFloat().reduced (6.0f);
            g.setColour (textDim);
            g.drawLine (x.getX(), x.getY(), x.getRight(), x.getBottom(), 1.5f);
            g.drawLine (x.getRight(), x.getY(), x.getX(), x.getBottom(), 1.5f);
        }
        row.removeFromRight (28);


        juce::String right;
        juce::Colour rightColour = textDim;
        switch (e.status)
        {
            case ReferenceEntry::Status::Pending:
            case ReferenceEntry::Status::Analysing: right = "analysing"; rightColour = textFaint; break;
            case ReferenceEntry::Status::Error:     right = e.error; rightColour = bad; break;
            case ReferenceEntry::Status::Ready:     right = formatLufs (e.integratedLufs); break;
        }
        g.setFont (mono (12.0f, e.status == ReferenceEntry::Status::Ready));
        g.setColour (rightColour);
        const int rightW = e.status == ReferenceEntry::Status::Error ? 110 : 64;
        g.drawText (right, row.removeFromRight (rightW), juce::Justification::centredRight, true);

        if (e.status != ReferenceEntry::Status::Error)
        {
            // visibility dot + corridor toggle (drawn at their own bounds)
            {
                auto vb = visibleBounds (i).toFloat();
                const auto d = juce::jmin (vb.getWidth(), vb.getHeight());
                auto dot = vb.withSizeKeepingCentre (d, d);
                if (colours.count (e.id))
                {
                    g.setColour (colours.at (e.id));
                    g.fillEllipse (dot);
                }
                else
                {
                    g.setColour (textFaint);
                    g.drawEllipse (dot.reduced (0.75f), 1.5f);
                }

                auto cb = corridorBounds (i).toFloat();
                g.setColour (e.inCorridor ? textDim : textFaint.withAlpha (0.6f));
                g.setFont (font (10.0f, true));
                if (e.inCorridor)
                    g.fillRoundedRectangle (cb.withSizeKeepingCentre (d + 4.0f, d), 3.0f);
                else
                    g.drawRoundedRectangle (cb.withSizeKeepingCentre (d + 4.0f, d), 3.0f, 1.0f);
                g.setColour (e.inCorridor ? panel : textFaint);
                g.drawText ("C", cb, juce::Justification::centred);
            }
            row.removeFromRight (48);
        }

        g.setFont (font (13.5f, isActive));
        g.setColour (isActive ? text : text.withAlpha (0.82f));
        g.drawText (e.name, row.withTrimmedRight (8), juce::Justification::centredLeft, true);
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

    const int target = juce::jlimit (0, (int) entries.size() - 1, (e.y - kHeader) / kRow);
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
    matchLabel.setColour (juce::Label::textColourId, inkDim);
    matchLabel.setFont (spaced (10.5f));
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
    offsetLabel.setText ("Reference starts at", juce::dontSendNotification);
    offsetLabel.setColour (juce::Label::textColourId, inkDim);
    offsetLabel.setFont (font (12.0f));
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

    // Top bar: the "front panel" strip
    g.setColour (bodyHi.interpolatedWith (body, 0.5f));
    g.fillRect (topBar);
    g.setColour (bodyLine);
    g.drawHorizontalLine (topBar.getBottom() - 1, 0.0f, (float) getWidth());

    // Logo: letter-spaced capitals with an orange dot, the way a model name sits on a hi-fi front
    auto logo = topBar.withTrimmedLeft (22).withWidth (220).reduced (0, 10);
    const auto logoFont = juce::Font (juce::FontOptions().withTypeface (typeface (1)).withHeight (19.0f).withKerningFactor (0.22f));
    g.setFont (logoFont);
    g.setColour (ink);
    const juce::String name ("L.U.P.P");
    g.drawText (name, logo.removeFromTop (20), juce::Justification::bottomLeft);
    const float nameW = juce::GlyphArrangement::getStringWidth (logoFont, name);
    g.setColour (accent);
    g.fillEllipse ((float) logo.getX() + nameW + 3.0f, (float) logo.getY() - 8.0f, 6.0f, 6.0f);
    g.setFont (spaced (8.5f, false));
    g.setColour (inkDim);
    g.drawText ("LEVEL, UNITY & PRECISION", logo.withTrimmedTop (2), juce::Justification::topLeft);

    // Status bar: a small recessed display
    g.setColour (bodyLine);
    g.drawHorizontalLine (statusBar.getY(), 0.0f, (float) getWidth());
    auto lcd = statusBar.reduced (16, 7).withTrimmedRight (240).toFloat();
    g.setColour (background);
    g.fillRoundedRectangle (lcd, radius);
    const bool playing = proc.hostPlaying.load();
    auto ledArea = juce::Rectangle<float> (lcd.getX() + 10.0f, lcd.getCentreY() - 3.0f, 6.0f, 6.0f);
    g.setColour (playing ? mix : textFaint);
    g.fillEllipse (ledArea);
    g.setFont (mono (11.5f));
    g.setColour (playing ? text : textDim);
    g.drawText (statusText, lcd.withTrimmedLeft (24.0f).withTrimmedRight (8.0f), juce::Justification::centredLeft, true);
}

void LuppEditor::resized()
{
    auto r = getLocalBounds();
    topBar = r.removeFromTop (54);
    statusBar = r.removeFromBottom (38);

    // Top bar controls
    {
        auto bar = topBar.reduced (16, 12);
        bar.removeFromLeft (210);

        auto right = bar.removeFromRight (380);
        targetSlider.setBounds (right.removeFromRight (120));
        right.removeFromRight (8);
        matchBox.setBounds (right.removeFromRight (140));
        right.removeFromRight (8);
        matchLabel.setBounds (right.removeFromRight (60));

        helpButton.setBounds (bar.removeFromRight (30));
        bar.removeFromRight (6);
        blindButton.setBounds (bar.removeFromRight (86));
        bar.removeFromRight (10);

        const int bw = 58;
        auto monitorArea = bar.withSizeKeepingCentre (bw * monitorButtons.size() + 4 * (monitorButtons.size() - 1), bar.getHeight());
        for (auto* b : monitorButtons)
        {
            b->setBounds (monitorArea.removeFromLeft (bw));
            monitorArea.removeFromLeft (4);
        }
    }

    {
        auto sb = statusBar.reduced (16, 6);
        resetButton.setBounds (sb.removeFromRight (120));
        sb.removeFromRight (8);
        saveImageButton.setBounds (sb.removeFromRight (100));
    }
    if (sizeRestored)
    {
        proc.params.state.setProperty ("editorW", getWidth(), nullptr);
        proc.params.state.setProperty ("editorH", getHeight(), nullptr);
    }
    helpOverlay.setBounds (getLocalBounds());

    auto content = r.reduced (16);

    // Left column: references
    auto left = content.removeFromLeft (juce::jlimit (260, 400, getWidth() * 30 / 100));
    content.removeFromLeft (16);

    auto offsetRow = left.removeFromBottom (30);
    left.removeFromBottom (8);
    auto addRow = left.removeFromBottom (30);
    left.removeFromBottom (10);
    refList.setBounds (left);

    addButton.setBounds (addRow.removeFromLeft (90));
    alignButton.setBounds (addRow.removeFromRight (150));

    offsetLabel.setBounds (offsetRow.removeFromLeft (130));
    offsetSlider.setBounds (offsetRow);

    // Right: A/B switch, analyser, meters
    abSwitch.setBounds (content.removeFromTop (60));
    content.removeFromTop (12);

    auto meters = content.removeFromBottom (150);
    content.removeFromBottom (12);
    tabs.setBounds (content.removeFromTop (40));
    content.removeFromTop (8);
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
            return;
        }
    refPanel.setTrackInfo ({}, std::numeric_limits<float>::quiet_NaN());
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
        statusText = juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6  Reference ")) + formatTime (pos) + " / " + formatTime (lengthSeconds);
        if (pos > lengthSeconds && lengthSeconds > 0.0)
            statusText << "   (past the end of the reference)";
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
