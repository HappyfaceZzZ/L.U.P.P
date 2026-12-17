#include "ui/Overlays.h"

namespace lupp
{

using namespace theme;

// ===========================================================================
// Blind test
// ===========================================================================

BlindTestPanel::BlindTestPanel (LuppProcessor& p) : proc (p)
{
    for (auto* b : { &preferX, &preferY, &stopButton, &againButton, &closeButton })
        addChildComponent (b);
    // The choice keys sit on the dark screen, so they use screen text instead of the key cap's ink
    for (auto* b : { &preferX, &preferY })
    {
        b->setColour (juce::TextButton::buttonColourId, panelHi.brighter (0.1f));
        b->setColour (juce::TextButton::textColourOffId, text);
    }
    preferX.onClick = [this] { choose (false); };
    preferY.onClick = [this] { choose (true); };
    stopButton.onClick = [this] { stop(); };
    againButton.onClick = [this] { start(); };
    closeButton.onClick = [this] { stop(); };
    setVisible (false);
}

BlindTestPanel::~BlindTestPanel()
{
    proc.blindSwap.store (false);
}

bool BlindTestPanel::start()
{
    if (! proc.library.isActiveLoaded())
        return false;

    if (! running)
    {
        previousMatch = proc.params.getRawParameterValue (ParamIDs::matchMode)->load();
        previousStream = proc.params.getRawParameterValue (ParamIDs::stream)->load();
    }
    // Louder always sounds better: make sure both sides are level matched
    if ((int) previousMatch == (int) MatchMode::Off)
        proc.setParam (ParamIDs::matchMode, (float) MatchMode::RefToMix);
    proc.setParam (ParamIDs::stream, 0.0f);

    running = true;
    showingResults = false;
    numChoices = 0;
    newRound();
    setVisible (true);
    resized();
    repaint();
    return true;
}

void BlindTestPanel::stop()
{
    if (running)
    {
        proc.blindSwap.store (false);
        proc.setParam (ParamIDs::matchMode, previousMatch);
        proc.setParam (ParamIDs::stream, previousStream);
        proc.setParam (ParamIDs::ab, 0.0f);
    }
    running = false;
    showingResults = false;
    setVisible (false);
    if (onFinished) onFinished();
}

void BlindTestPanel::newRound()
{
    proc.blindSwap.store (juce::Random::getSystemRandom().nextBool());
    proc.setParam (ParamIDs::ab, 0.0f);   // every round starts on X
}

void BlindTestPanel::choose (bool chooseY)
{
    if (! running || showingResults) return;
    choices[(size_t) numChoices].swap = proc.blindSwap.load();
    choices[(size_t) numChoices].preferY = chooseY;
    ++numChoices;
    if (numChoices >= kRounds)
        showResults();
    else
        newRound();
    resized();
    repaint();
}

int BlindTestPanel::referenceChosenCount() const
{
    return (int) std::count_if (choices.begin(), choices.begin() + numChoices, [] (const Choice& c) { return c.choseReference(); });
}

void BlindTestPanel::showResults()
{
    showingResults = true;
    proc.blindSwap.store (false);
    proc.setParam (ParamIDs::ab, 0.0f);
}

void BlindTestPanel::resized()
{
    auto r = getLocalBounds().reduced (40).withSizeKeepingCentre (juce::jmin (560, getWidth() - 40), juce::jmin (380, getHeight() - 40));
    auto buttons = r.removeFromBottom (44).reduced (20, 0);

    for (auto* b : { &preferX, &preferY, &stopButton, &againButton, &closeButton })
        b->setVisible (false);

    if (! running) return;
    if (showingResults)
    {
        const int w = 140;
        auto row = buttons.withSizeKeepingCentre (w * 2 + 10, 34);
        againButton.setBounds (row.removeFromLeft (w));
        row.removeFromLeft (10);
        closeButton.setBounds (row);
        againButton.setVisible (true);
        closeButton.setVisible (true);
    }
    else
    {
        auto row = buttons.withSizeKeepingCentre (150 * 2 + 10 + 100 + 10, 34);
        preferX.setBounds (row.removeFromLeft (150)); row.removeFromLeft (10);
        preferY.setBounds (row.removeFromLeft (150)); row.removeFromLeft (10);
        stopButton.setBounds (row);
        for (auto* b : { &preferX, &preferY, &stopButton }) b->setVisible (true);
    }
}

void BlindTestPanel::paint (juce::Graphics& g)
{
    g.fillAll (background.withAlpha (0.93f));
    auto r = getLocalBounds().reduced (40).withSizeKeepingCentre (juce::jmin (560, getWidth() - 40), juce::jmin (380, getHeight() - 40)).toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (r, radius);
    g.setColour (outline);
    g.drawRoundedRectangle (r, radius, 1.0f);

    auto a = r.reduced (28.0f, 24.0f);
    g.setFont (font (20.0f, true));
    g.setColour (text);

    if (! showingResults)
    {
        g.drawText ("Blind test  " + juce::String (numChoices + 1) + " / " + juce::String (kRounds), a.removeFromTop (30.0f), juce::Justification::centredLeft);
        a.removeFromTop (10.0f);
        g.setFont (font (14.0f));
        g.setColour (textDim);
        g.drawFittedText ("Your mix and the reference are hidden behind X and Y, and swapped at random every round. "
                          "Both are level matched. Switch with the X / Y button above (or press B) and pick the one that sounds best to you.\n\n"
                          "The analysis is hidden until the test is done.",
                          a.removeFromTop (110.0f).toNearestInt(), juce::Justification::topLeft, 6);

        // round dots
        auto dots = a.removeFromTop (30.0f);
        for (int i = 0; i < kRounds; ++i)
        {
            auto d = juce::Rectangle<float> (dots.getX() + (float) i * 22.0f, dots.getCentreY() - 6.0f, 12.0f, 12.0f);
            g.setColour (i < numChoices ? text : i == numChoices ? warn : panelHi);
            g.fillEllipse (d);
        }
        return;
    }

    const int refCount = referenceChosenCount();
    g.drawText ("Result", a.removeFromTop (30.0f), juce::Justification::centredLeft);
    a.removeFromTop (8.0f);
    g.setFont (font (16.0f, true));
    g.setColour (ref);
    g.drawText ("Reference preferred " + juce::String (refCount) + " of " + juce::String (kRounds), a.removeFromTop (24.0f), juce::Justification::centredLeft);
    g.setColour (mix);
    g.drawText ("Your mix preferred " + juce::String (kRounds - refCount) + " of " + juce::String (kRounds), a.removeFromTop (24.0f), juce::Justification::centredLeft);
    a.removeFromTop (8.0f);
    g.setFont (font (12.5f));
    for (int i = 0; i < numChoices; ++i)
    {
        const auto& c = choices[(size_t) i];
        g.setColour (c.choseReference() ? ref : mix);
        g.drawText ("Round " + juce::String (i + 1) + ":  you chose " + (c.preferY ? "Y" : "X") + "  =  " + (c.choseReference() ? "reference" : "your mix"),
                    a.removeFromTop (18.0f), juce::Justification::centredLeft);
    }
    a.removeFromTop (8.0f);
    g.setFont (font (12.5f));
    g.setColour (textDim);
    g.drawFittedText (refCount >= 4 ? "The reference wins clearly. Check the Compare page for where the difference is."
                      : refCount <= 1 ? "Your mix holds up. Nice!"
                                      : "Close call: the two are hard to tell apart.",
                      a.toNearestInt(), juce::Justification::topLeft, 2);
}

// ===========================================================================
// Help
// ===========================================================================

void HelpOverlay::paint (juce::Graphics& g)
{
    g.fillAll (background.withAlpha (0.985f));
    auto r = getLocalBounds().reduced (60, 50).toFloat();

    auto titleRow = r.removeFromTop (34.0f);
    drawLeafMark (g, titleRow.removeFromLeft (30.0f).withSizeKeepingCentre (30.0f, 30.0f));
    titleRow.removeFromLeft (12.0f);
    const auto titleFont = font (22.0f, true);
    g.setFont (titleFont);
    g.setColour (text);
    g.drawText ("L.U.P.P.  quick guide", titleRow, juce::Justification::centredLeft);
    g.setFont (spaced (10.5f, false));
    g.setColour (textDim);
    g.drawText (juce::String (juce::CharPointer_UTF8 ("LEVEL, UNITY & PRECISION   \xc2\xb7   LITTLE RED CABIN")),
                titleRow.withTrimmedLeft (textWidth (titleFont, "L.U.P.P.  quick guide") + 24.0f), juce::Justification::centredLeft, true);
    r.removeFromTop (4.0f);
    g.setFont (font (12.5f));
    g.setColour (textDim);
    g.drawText ("Click anywhere to close.  The plugin window needs keyboard focus for the shortcuts "
                "(in REAPER: right-click the FX window title > Send all keyboard input to plug-in, or use Scripts/LUPP_ToggleAB.lua).",
                r.removeFromTop (22.0f), juce::Justification::centredLeft, true);
    r.removeFromTop (16.0f);

    const std::vector<std::pair<const char*, const char*>> keys {
        { "B", "Switch A / B" },
        { "1 - 9", "Select reference" },
        { "Up / Down", "Previous / next reference" },
        { "M", "Mono on / off" },
        { "S", "Side on / off" },
        { "L", "Sync / loop mode" },
        { "Tab", "Next page  (Shift+Tab: previous)" },
        { "Esc", "Turn the band off / close this" },
        { "H  or  ?", "This guide" },
    };
    const std::vector<std::pair<const char*, const char*>> mouse {
        { "Drop files", "Add references (up to 16)" },
        { "List: dot / C", "Show as curve / include in corridor" },
        { "List: right-click", "Relink a moved file, show in folder, remove" },
        { "Graph: drag", "Isolate a band (Solo / Mute)" },
        { "Graph: double-click", "One-octave band" },
        { "Graph: Alt + drag", "Audition a band while held" },
        { "Graph: wheel", "Band wider / narrower" },
        { "Waveform: click", "Jump the reference there" },
        { "Waveform: Shift + drag", "Loop region" },
        { "Meters: double-click", "Reset loudness" },
    };

    auto column = [&] (juce::Rectangle<float> c, const char* title, const std::vector<std::pair<const char*, const char*>>& items, juce::Colour titleColour)
    {
        g.setFont (font (12.0f, true));
        g.setColour (titleColour);
        g.drawText (title, c.removeFromTop (24.0f), juce::Justification::centredLeft);
        for (auto& [k, d] : items)
        {
            auto row = c.removeFromTop (26.0f);
            g.setColour (outline.withAlpha (0.5f));
            g.drawHorizontalLine ((int) row.getY(), row.getX(), row.getRight());
            g.setFont (mono (12.5f, true));
            g.setColour (text);
            g.drawText (k, row.removeFromLeft (row.getWidth() * 0.42f), juce::Justification::centredLeft);
            g.setFont (font (12.5f));
            g.setColour (textDim);
            g.drawText (d, row, juce::Justification::centredLeft, true);
        }
    };

    auto left = r.removeFromLeft (r.getWidth() * 0.48f);
    r.removeFromLeft (r.getWidth() * 0.06f);
    column (left, "KEYBOARD", keys, mix);
    column (r, "MOUSE", mouse, ref);
}

} // namespace lupp
