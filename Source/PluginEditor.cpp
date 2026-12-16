#include "PluginEditor.h"

namespace lupp
{

using namespace theme;

// ===========================================================================
// ABSwitch
// ===========================================================================

void ABSwitch::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float radius = r.getHeight() * 0.5f;

    g.setColour (panel);
    g.fillRoundedRectangle (r, radius);

    auto left = r.withWidth (r.getWidth() * 0.5f);
    auto right = r.withLeft (left.getRight());

    auto drawHalf = [&] (juce::Rectangle<float> area, bool on, juce::Colour c, const juce::String& letter,
                         const juce::String& word, bool isLeft)
    {
        juce::Path p;
        p.addRoundedRectangle (area.getX(), area.getY(), area.getWidth(), area.getHeight(), radius, radius,
                               isLeft, ! isLeft, isLeft, ! isLeft);
        if (on)
        {
            g.setGradientFill (juce::ColourGradient (c.brighter (0.15f), area.getX(), area.getY(),
                                                     c.darker (0.25f), area.getX(), area.getBottom(), false));
            g.fillPath (p);
        }
        else if (hover)
        {
            g.setColour (c.withAlpha (0.08f));
            g.fillPath (p);
        }

        auto textArea = area.reduced (radius * 0.6f, 0.0f).toNearestInt();
        const auto fg = on ? juce::Colours::white : c.withAlpha (0.55f);
        g.setColour (fg);
        g.setFont (font (area.getHeight() * 0.52f, true));
        auto letterArea = textArea.removeFromLeft ((int) (area.getHeight() * 0.62f));
        g.drawText (letter, letterArea, juce::Justification::centred);
        g.setFont (font (juce::jmin (15.0f, area.getHeight() * 0.2f), true));
        g.drawText (word, textArea, juce::Justification::centredLeft);
    };

    drawHalf (left, ! b, mix, "A", "MIX", true);
    drawHalf (right, b, ref, "B", "REFERENCE", false);

    g.setColour (outline);
    g.drawRoundedRectangle (r, radius, 1.0f);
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
    g.fillRoundedRectangle (bar, 4.0f);

    auto norm = [&] (float v) { return juce::jlimit (0.0f, 1.0f, (v - lo) / (hi - lo)); };
    if (value > lo)
    {
        g.setColour (c);
        g.fillRoundedRectangle (bar.withWidth (juce::jmax (8.0f, bar.getWidth() * norm (value))), 4.0f);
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

    g.setColour (panel);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (active ? c.withAlpha (0.9f) : outline);
    g.drawRoundedRectangle (r, 10.0f, active ? 2.0f : 1.0f);

    auto area = r.reduced (18.0f, 14.0f);

    // Header
    auto header = area.removeFromTop (24.0f);
    g.setColour (c);
    g.fillEllipse (header.getX(), header.getCentreY() - 5.0f, 10.0f, 10.0f);
    g.setFont (font (14.0f, true));
    g.setColour (text);
    g.drawText (isRef ? "B  REFERENCE" : "A  MIX", header.withTrimmedLeft (18.0f), juce::Justification::centredLeft);

    const bool gainActive = std::abs (gainDb) >= 0.05f;
    g.setFont (mono (12.0f, true));
    g.setColour (gainActive ? c : textFaint);
    g.drawText ("MATCH " + formatDb (gainDb), header, juce::Justification::centredRight);

    // Track line (reference only)
    if (isRef)
    {
        auto line = area.removeFromTop (20.0f);
        g.setFont (font (12.5f));
        g.setColour (textDim);
        const auto fileLoudness = std::isnan (trackLufs) ? juce::String() : "   file " + formatLufs (trackLufs) + " LUFS";
        g.drawText ((trackName.isEmpty() ? juce::String ("No reference selected") : trackName) + fileLoudness,
                    line, juce::Justification::centredLeft, true);
    }
    else
    {
        area.removeFromTop (20.0f);
    }

    // Big integrated number
    area.removeFromTop (6.0f);
    auto big = area.removeFromTop (juce::jlimit (44.0f, 80.0f, area.getHeight() * 0.28f));
    if (inactiveMessage.isNotEmpty())
    {
        g.setFont (font (15.0f));
        g.setColour (textDim);
        g.drawFittedText (inactiveMessage, big.toNearestInt(), juce::Justification::centredLeft, 2);
    }
    else
    {
        const float integrated = meter.integrated();
        g.setFont (mono (big.getHeight() * 0.78f, true));
        g.setColour (text);
        g.drawText (formatLufs (integrated), big, juce::Justification::centredLeft);
        g.setFont (font (12.0f, true));
        g.setColour (textDim);
        g.drawText ("LUFS INTEGRATED", big.removeFromBottom (16.0f), juce::Justification::centredRight);
    }

    area.removeFromTop (10.0f);
    drawBar (g, area.removeFromTop (30.0f), "Momentary", meter.momentary(), meter.maxMomentaryValue(), c);
    area.removeFromTop (8.0f);
    drawBar (g, area.removeFromTop (30.0f), "Short-term", meter.shortTerm(), meter.maxShortTermValue(), c);
    area.removeFromTop (12.0f);

    // Stats grid
    const float integrated = meter.integrated();
    const float peak = meter.samplePeakDb();
    const juce::String values[] = {
        juce::String (meter.loudnessRange(), 1) + " LU",
        peak > -99.0f ? juce::String (peak, 1) + " dBFS" : juce::String ("--"),
        (peak > -99.0f && integrated > -69.9f) ? juce::String (peak - integrated, 1) + " dB" : juce::String ("--"),
        formatLufs (meter.maxShortTermValue()) + " LUFS"
    };
    const char* labels[] = { "Loudness range", "Peak", "PLR", "Max short-term" };

    const float cellW = area.getWidth() / 2.0f;
    const float cellH = juce::jmin (44.0f, area.getHeight() / 2.0f);
    for (int i = 0; i < 4; ++i)
    {
        juce::Rectangle<float> cell (area.getX() + cellW * (float) (i % 2), area.getY() + cellH * (float) (i / 2), cellW, cellH);
        g.setFont (font (11.5f));
        g.setColour (textDim);
        g.drawText (labels[i], cell.removeFromTop (16.0f), juce::Justification::centredLeft);
        g.setFont (mono (15.0f, true));
        g.setColour (text);
        g.drawText (values[i], cell.removeFromTop (20.0f), juce::Justification::centredLeft);
    }
}

// ===========================================================================
// ReferenceList
// ===========================================================================

void ReferenceList::refresh()
{
    entries = library.getEntries();
    activeId = library.getActiveId();
    repaint();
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
    g.setColour (panel);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (dropHighlight ? ref : outline);
    g.drawRoundedRectangle (r, 10.0f, dropHighlight ? 2.0f : 1.0f);

    auto header = getLocalBounds().removeFromTop (kHeader).reduced (14, 0);
    g.setFont (font (12.0f, true));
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

        g.setFont (font (13.5f, isActive));
        g.setColour (isActive ? text : text.withAlpha (0.82f));
        g.drawText (e.name, row.withTrimmedRight (8), juce::Justification::centredLeft, true);
    }
}

void ReferenceList::mouseMove (const juce::MouseEvent& e)
{
    const int row = rowAt (e.y);
    if (row != hoverRow) { hoverRow = row; repaint(); }
}

void ReferenceList::mouseDown (const juce::MouseEvent& e)
{
    const int row = rowAt (e.y);
    if (row < 0) return;

    const int id = entries[(size_t) row].id;
    if (removeBounds (row).contains (e.getPosition()))
    {
        library.removeEntry (id);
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
      refList (p.library)
{
    setLookAndFeel (&lnf);

    abSwitch.onToggle = [this] { proc.toggleAB(); };
    abSwitch.setTooltip ("Switch between your mix (A) and the reference (B). Shortcut: B");
    addAndMakeVisible (abSwitch);
    addAndMakeVisible (mixPanel);
    addAndMakeVisible (refPanel);
    addAndMakeVisible (refList);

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
    matchLabel.setColour (juce::Label::textColourId, textDim);
    matchLabel.setFont (font (11.5f, true));
    matchLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (matchLabel);

    matchBox.addItemList ({ "Off", "Ref to mix", "Mix to ref", "Target LUFS", "Quietest" }, 1);
    matchBox.setTooltip ("Loudness matching, based on integrated LUFS");
    addAndMakeVisible (matchBox);
    matchAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.params, ParamIDs::matchMode, matchBox);

    targetSlider.setSliderStyle (juce::Slider::LinearBar);
    targetSlider.setTextValueSuffix (" LUFS");
    targetSlider.setColour (juce::Slider::trackColourId, outline);
    targetSlider.setTooltip ("Target loudness for the Target LUFS mode");
    addAndMakeVisible (targetSlider);
    targetAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, ParamIDs::target, targetSlider);

    // Reference sync offset
    offsetLabel.setText ("Reference starts at", juce::dontSendNotification);
    offsetLabel.setColour (juce::Label::textColourId, textDim);
    offsetLabel.setFont (font (12.0f));
    addAndMakeVisible (offsetLabel);

    offsetSlider.setSliderStyle (juce::Slider::LinearBar);
    offsetSlider.setTextValueSuffix (" s");
    offsetSlider.setColour (juce::Slider::trackColourId, outline);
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

    resetButton.setTooltip ("Restart integrated loudness, LRA and max values for both sides");
    resetButton.onClick = [this] { proc.resetMeters(); };
    addAndMakeVisible (resetButton);

    proc.library.addChangeListener (this);
    refList.refresh();
    updateTrackInfo();

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (820, 540, 2560, 1600);
    setSize (1100, 680);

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
    g.fillAll (background);

    // Top bar
    g.setColour (panel);
    g.fillRect (topBar);
    g.setColour (outline);
    g.drawHorizontalLine (topBar.getBottom() - 1, 0.0f, (float) getWidth());

    auto logo = topBar.withTrimmedLeft (20).withWidth (220).reduced (0, 9);
    g.setFont (font (17.0f, true));
    g.setColour (text);
    g.drawText ("L.U.P.P", logo.removeFromTop (20), juce::Justification::bottomLeft);
    g.setFont (font (10.5f));
    g.setColour (textDim);
    g.drawText ("Level, Unity & Precision Plugin", logo, juce::Justification::topLeft);
    g.setColour (mix);
    g.fillEllipse ((float) logo.getX() + 72.0f, (float) logo.getY() - 13.0f, 6.0f, 6.0f);
    g.setColour (ref);
    g.fillEllipse ((float) logo.getX() + 81.0f, (float) logo.getY() - 13.0f, 6.0f, 6.0f);

    // Status bar
    g.setColour (panel);
    g.fillRect (statusBar);
    g.setColour (outline);
    g.drawHorizontalLine (statusBar.getY(), 0.0f, (float) getWidth());
    g.setFont (font (12.5f));
    g.setColour (proc.hostPlaying.load() ? text : textDim);
    g.drawText (statusText, statusBar.reduced (20, 0).withTrimmedRight (140), juce::Justification::centredLeft, true);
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

        const int bw = 58;
        auto monitorArea = bar.withSizeKeepingCentre (bw * monitorButtons.size() + 4 * (monitorButtons.size() - 1), bar.getHeight());
        for (auto* b : monitorButtons)
        {
            b->setBounds (monitorArea.removeFromLeft (bw));
            monitorArea.removeFromLeft (4);
        }
    }

    resetButton.setBounds (statusBar.reduced (16, 6).removeFromRight (120));

    auto body = r.reduced (16);

    // Left column: references
    auto left = body.removeFromLeft (juce::jlimit (260, 400, getWidth() * 30 / 100));
    body.removeFromLeft (16);

    auto offsetRow = left.removeFromBottom (30);
    left.removeFromBottom (8);
    auto addRow = left.removeFromBottom (30);
    left.removeFromBottom (10);
    refList.setBounds (left);

    addButton.setBounds (addRow.removeFromLeft (90));
    alignButton.setBounds (addRow.removeFromRight (150));

    offsetLabel.setBounds (offsetRow.removeFromLeft (130));
    offsetSlider.setBounds (offsetRow);

    // Right: A/B switch and meters
    abSwitch.setBounds (body.removeFromTop (juce::jlimit (64, 110, body.getHeight() / 6)));
    body.removeFromTop (16);

    const int half = (body.getWidth() - 16) / 2;
    mixPanel.setBounds (body.removeFromLeft (half));
    body.removeFromLeft (16);
    refPanel.setBounds (body);
}

bool LuppEditor::keyPressed (const juce::KeyPress& key)
{
    const auto c = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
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

void LuppEditor::openFileChooser()
{
    chooser = std::make_unique<juce::FileChooser> ("Add reference tracks", juce::File(), proc.getFileWildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& fc)
                          {
                              juce::StringArray paths;
                              for (auto& f : fc.getResults())
                                  paths.add (f.getFullPathName());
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

    mixPanel.repaint();
    refPanel.repaint();
    repaint (statusBar);
}

} // namespace lupp
