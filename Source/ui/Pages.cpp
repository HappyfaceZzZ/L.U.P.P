#include "ui/Pages.h"
#include "ui/GraphUtils.h"

namespace lupp
{

using namespace theme;

namespace
{
    const juce::Colour cueColours[] = { juce::Colour (0xffffd23f), juce::Colour (0xff3ecf8e), juce::Colour (0xff9b7bff), juce::Colour (0xffe6ebf1) };

    // Draws a series on a timeline [t0, t1]; value (t) returns NaN for gaps
    void timelineSeries (juce::Graphics& g, juce::Rectangle<float> a, double t0, double t1,
                         const std::function<float (double)>& value, const graph::YMap& y,
                         juce::Colour c, float width, float fillAlpha = 0.0f)
    {
        juce::Path p;
        bool open = false;
        const int steps = juce::jmax (2, (int) a.getWidth());
        float firstX = 0.0f, lastX = 0.0f;
        for (int i = 0; i <= steps; ++i)
        {
            const double t = t0 + (t1 - t0) * (double) i / (double) steps;
            const float v = value (t);
            const float x = a.getX() + a.getWidth() * (float) i / (float) steps;
            if (std::isnan (v)) { open = false; continue; }
            if (! open) { p.startNewSubPath (x, y (v)); open = true; firstX = x; }
            else p.lineTo (x, y (v));
            lastX = x;
        }
        if (fillAlpha > 0.0f && ! p.isEmpty())
        {
            juce::Path f (p);
            f.lineTo (lastX, a.getBottom());
            f.lineTo (firstX, a.getBottom());
            g.setColour (c.withAlpha (fillAlpha));
            g.fillPath (f);
        }
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    float meanOf (const std::vector<float>& v)
    {
        double s = 0.0; int n = 0;
        for (auto x : v) if (! std::isnan (x)) { s += x; ++n; }
        return n > 0 ? (float) (s / n) : std::numeric_limits<float>::quiet_NaN();
    }

    juce::String fmt (float v, int decimals, const juce::String& unit)
    {
        return (std::isnan (v) || v <= -99.0f) ? juce::String ("--") : juce::String (v, decimals) + unit;
    }

    // A small two-column comparison table
    void compareTable (juce::Graphics& g, juce::Rectangle<float> a, const juce::String& heading,
                       const std::vector<std::tuple<juce::String, juce::String, juce::String>>& rows)
    {
        g.setFont (font (11.5f, true));
        g.setColour (textDim);
        auto head = a.removeFromTop (22.0f);
        g.drawText (heading, head, juce::Justification::centredLeft);
        const float colW = juce::jmin (90.0f, a.getWidth() * 0.3f);
        g.setColour (mix);
        g.drawText ("A", head.withX (a.getRight() - colW * 2.0f).withWidth (colW), juce::Justification::centredRight);
        g.setColour (ref);
        g.drawText ("B", head.withX (a.getRight() - colW).withWidth (colW), juce::Justification::centredRight);

        for (auto& [label, va, vb] : rows)
        {
            auto row = a.removeFromTop (24.0f);
            g.setColour (outline.withAlpha (0.6f));
            g.drawHorizontalLine ((int) row.getY(), row.getX(), row.getRight());
            g.setFont (font (12.0f));
            g.setColour (textDim);
            g.drawText (label, row, juce::Justification::centredLeft);
            g.setFont (mono (13.0f, true));
            g.setColour (text);
            g.drawText (va, row.withX (a.getRight() - colW * 2.0f).withWidth (colW), juce::Justification::centredRight);
            g.drawText (vb, row.withX (a.getRight() - colW).withWidth (colW), juce::Justification::centredRight);
        }
    }

    void sidePanel (juce::Graphics& g, juce::Rectangle<float> a)
    {
        g.setColour (panelHi.withAlpha (0.35f));
        g.fillRoundedRectangle (a, 8.0f);
    }

    // Horizontal -1..+1 bar with a marker
    void bipolarBar (juce::Graphics& g, juce::Rectangle<float> a, float v, juce::Colour c, const juce::String& label)
    {
        auto top = a.removeFromTop (16.0f);
        g.setFont (font (11.5f));
        g.setColour (textDim);
        g.drawText (label, top, juce::Justification::centredLeft);
        g.setFont (mono (12.0f, true));
        g.setColour (text);
        g.drawText (std::isnan (v) ? juce::String ("--") : juce::String (v, 2), top, juce::Justification::centredRight);
        auto bar = a.removeFromTop (8.0f);
        g.setColour (panelHi);
        g.fillRoundedRectangle (bar, 4.0f);
        g.setColour (bad.withAlpha (0.25f));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * 0.5f), 4.0f);
        if (! std::isnan (v))
        {
            const float x = bar.getX() + bar.getWidth() * (0.5f + 0.5f * juce::jlimit (-1.0f, 1.0f, v));
            g.setColour (c);
            g.fillRoundedRectangle (x - 3.0f, bar.getY() - 3.0f, 6.0f, bar.getHeight() + 6.0f, 3.0f);
        }
    }
}

// ===========================================================================
// PageTabs
// ===========================================================================

const char* PageTabs::name (int page)
{
    static const char* names[] = { "Compare", "Playback", "Spectrum", "Correlation", "Stereo Image", "Dynamics", "Loudness" };
    return names[juce::jlimit (0, (int) ViewSettings::kNumPages - 1, page)];
}

juce::Rectangle<float> PageTabs::tabBounds (int i) const
{
    const float w = (float) getWidth() / (float) ViewSettings::kNumPages;
    return { w * (float) i, 0.0f, w, (float) getHeight() };
}

void PageTabs::drawIcon (juce::Graphics& g, int page, juce::Rectangle<float> r, juce::Colour c)
{
    g.setColour (c);
    const float cx = r.getCentreX(), cy = r.getCentreY(), w = r.getWidth(), h = r.getHeight();
    switch (page)
    {
        case ViewSettings::Compare:
            for (int i = 0; i < 5; ++i)
            {
                const float v = std::sin ((float) i * 1.7f + 0.4f);
                const float x = r.getX() + w * ((float) i + 0.5f) / 5.0f;
                g.fillRoundedRectangle (x - 2.0f, juce::jmin (cy, cy - v * h * 0.45f), 4.0f, juce::jmax (1.5f, std::abs (v) * h * 0.45f), 1.0f);
            }
            g.setColour (c.withAlpha (0.5f));
            g.drawLine (r.getX(), cy, r.getRight(), cy, 1.0f);
            break;
        case ViewSettings::Playback:
            for (int i = 0; i < 9; ++i)
            {
                const float hh = h * (0.25f + 0.75f * std::abs (std::sin ((float) i * 1.3f)));
                g.fillRect (r.getX() + w * (float) i / 9.0f, cy - hh * 0.5f, w / 13.0f, hh);
            }
            break;
        case ViewSettings::Spectrum:
        {
            juce::Path p;
            p.startNewSubPath (r.getX(), r.getBottom());
            for (int i = 0; i <= 12; ++i)
                p.lineTo (r.getX() + w * (float) i / 12.0f, r.getBottom() - h * (0.35f + 0.5f * std::exp (-std::pow (((float) i - 4.0f) / 3.0f, 2.0f)) + 0.1f * std::sin ((float) i)));
            p.lineTo (r.getRight(), r.getBottom());
            p.closeSubPath();
            g.setColour (c.withAlpha (0.35f));
            g.fillPath (p);
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (1.2f));
            break;
        }
        case ViewSettings::Correlation:
            g.drawLine (r.getX(), cy, r.getRight(), cy, 1.0f);
            for (int i = 0; i < 7; ++i)
            {
                const float v = std::sin ((float) i * 0.9f) * 0.8f;
                const float x = r.getX() + w * ((float) i + 0.5f) / 7.0f;
                g.fillRect (x - 1.5f, juce::jmin (cy, cy - v * h * 0.5f), 3.0f, std::abs (v) * h * 0.5f);
            }
            break;
        case ViewSettings::Stereo:
            g.drawEllipse (r.withSizeKeepingCentre (h, h), 1.2f);
            g.drawLine (cx, r.getY(), cx, r.getBottom(), 1.0f);
            g.fillEllipse (juce::Rectangle<float> (h * 0.35f, h * 0.6f).withCentre ({ cx, cy }));
            break;
        case ViewSettings::Dynamics:
        {
            juce::Path p;
            for (int i = 0; i <= 16; ++i)
            {
                const float x = r.getX() + w * (float) i / 16.0f;
                const float y = cy - (i % 2 ? 1.0f : -1.0f) * h * 0.45f * (0.3f + 0.7f * std::abs (std::sin ((float) i * 0.5f)));
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.strokePath (p, juce::PathStrokeType (1.2f));
            break;
        }
        case ViewSettings::Loudness:
            for (int i = 0; i < 3; ++i)
            {
                const float bh = h * (0.45f + 0.25f * (float) i);
                g.fillRoundedRectangle (cx - w * 0.3f + (float) i * w * 0.22f, r.getBottom() - bh, w * 0.14f, bh, 1.5f);
            }
            break;
        default: break;
    }
}

void PageTabs::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);

    for (int i = 0; i < ViewSettings::kNumPages; ++i)
    {
        auto t = tabBounds (i).reduced (4.0f, 4.0f);
        const bool selected = data.view.page == i;
        if (selected || hoverTab == i)
        {
            g.setColour (selected ? panelHi.brighter (0.08f) : panelHi.withAlpha (0.5f));
            g.fillRoundedRectangle (t, 7.0f);
        }
        if (selected)
        {
            g.setGradientFill (juce::ColourGradient (mix, t.getX(), 0.0f, ref, t.getRight(), 0.0f, false));
            g.fillRoundedRectangle (t.removeFromBottom (2.0f).reduced (16.0f, 0.0f), 1.0f);
        }
        auto inner = tabBounds (i).reduced (4.0f, 6.0f);
        const auto c = selected ? text : textDim;
        auto iconArea = inner.removeFromLeft (juce::jmin (44.0f, inner.getWidth() * 0.32f)).withSizeKeepingCentre (26.0f, 16.0f);
        drawIcon (g, i, iconArea, c);
        g.setFont (font (12.5f, selected));
        g.setColour (c);
        g.drawText (name (i), inner.withTrimmedLeft (4.0f), juce::Justification::centredLeft, true);
    }
}

void PageTabs::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < ViewSettings::kNumPages; ++i)
        if (tabBounds (i).contains (e.position))
        {
            data.view.page = i;
            data.saveView();
            if (onPageChange) onPageChange (i);
            repaint();
        }
}

void PageTabs::mouseMove (const juce::MouseEvent& e)
{
    int h = -1;
    for (int i = 0; i < ViewSettings::kNumPages; ++i)
        if (tabBounds (i).contains (e.position)) h = i;
    if (h != hoverTab) { hoverTab = h; repaint(); }
}

// ===========================================================================
// Page base
// ===========================================================================

void Page::styleToggle (juce::TextButton& b)
{
    b.setClickingTogglesState (false);
    b.setColour (juce::TextButton::buttonOnColourId, panelHi.brighter (0.12f));
}

void Page::addSourceControls()
{
    styleToggle (averageButton);
    styleToggle (liveButton);
    averageButton.setTooltip ("Long-term average: the whole reference file, and your mix since the last reset");
    liveButton.setTooltip ("What is playing right now");
    averageButton.onClick = [this] { data.view.live = false; data.saveView(); syncSourceControls(); update(); };
    liveButton.onClick    = [this] { data.view.live = true;  data.saveView(); syncSourceControls(); update(); };
    smoothBox.addItemList ({ "1/12 oct", "1/6 oct", "1/3 oct" }, 1);
    smoothBox.setTooltip ("Smoothing in fractions of an octave");
    smoothBox.onChange = [this] { data.view.smoothing = smoothBox.getSelectedItemIndex(); data.saveView(); update(); };
    addAndMakeVisible (averageButton);
    addAndMakeVisible (liveButton);
    addAndMakeVisible (smoothBox);
    syncSourceControls();
}

void Page::layoutSourceControls (juce::Rectangle<int>& bar)
{
    averageButton.setBounds (bar.removeFromLeft (68)); bar.removeFromLeft (4);
    liveButton.setBounds (bar.removeFromLeft (46));    bar.removeFromLeft (10);
    smoothBox.setBounds (bar.removeFromRight (84));    bar.removeFromRight (6);
}

void Page::syncSourceControls()
{
    averageButton.setToggleState (! data.view.live, juce::dontSendNotification);
    liveButton.setToggleState (data.view.live, juce::dontSendNotification);
    smoothBox.setSelectedItemIndex (data.view.smoothing, juce::dontSendNotification);
}

// ===========================================================================
// FrequencyPage
// ===========================================================================

juce::Rectangle<float> FrequencyPage::graphAt (juce::Point<float> p) const
{
    for (auto& r : freqGraphs) if (r.contains (p)) return r;
    return {};
}

std::vector<FrequencyPage::Series> FrequencyPage::collect (const Grid& (*field) (const Profile&), bool smoothIt) const
{
    std::vector<Series> out;
    auto add = [&] (const Profile* p, juce::Colour c, const juce::String& n, bool isMix, bool isActive)
    {
        if (p == nullptr) return;
        Series s;
        s.values = smoothIt ? graph::smooth (field (*p), data.view.smoothingOctaves()) : field (*p);
        s.colour = c; s.name = n; s.isMix = isMix; s.isActive = isActive;
        out.push_back (s);
    };
    for (auto& e : data.entries)
        if (e.id != data.activeId && data.colours.count (e.id))
            add (data.refProfile (e), data.colours.at (e.id), e.name, false, false);
    if (data.active != nullptr)
        add (data.activeRefProfile(), ref, data.active->name, false, true);
    add (data.mixProfile(), mix, "Mix", true, false);
    return out;   // drawing order: extras, active reference, mix on top
}

void FrequencyPage::drawHover (juce::Graphics& g, juce::Rectangle<float> a)
{
    if (! hover.has_value() || ! a.contains (*hover) || band.isDragging()) return;
    const float hz = graph::freqForX (hover->x, a);
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.drawVerticalLine ((int) hover->x, a.getY(), a.getBottom());

    auto lines = hoverLines (a, hz);
    lines.insert (lines.begin(), { graph::freqText (hz) + "   " + graph::noteName (hz), text });
    const float w = 150.0f, h = 8.0f + 16.0f * (float) lines.size();
    auto box = juce::Rectangle<float> (hover->x + 12.0f, a.getY() + 44.0f, w, h);
    if (box.getRight() > a.getRight() - 4.0f) box.setX (hover->x - 12.0f - w);
    g.setColour (panel.withAlpha (0.94f));
    g.fillRoundedRectangle (box, 6.0f);
    g.setColour (outline);
    g.drawRoundedRectangle (box, 6.0f, 1.0f);
    g.setFont (mono (12.0f, true));
    for (size_t i = 0; i < lines.size(); ++i)
    {
        g.setColour (lines[i].colour);
        g.drawText (lines[i].text, box.reduced (10.0f, 4.0f).withY (box.getY() + 4.0f + 16.0f * (float) i).withHeight (16.0f),
                    juce::Justification::centredLeft);
    }
}

void FrequencyPage::mouseMove (const juce::MouseEvent& e)
{
    hover = e.position;
    band.updateCursor (e.position, graphAt (e.position));
    repaint();
}
void FrequencyPage::mouseExit (const juce::MouseEvent&)    { hover.reset(); repaint(); }
void FrequencyPage::mouseDown (const juce::MouseEvent& e)  { band.mouseDown (e, graphAt (e.position)); }
void FrequencyPage::mouseDrag (const juce::MouseEvent& e)  { hover = e.position; band.mouseDrag (e, graphAt (e.position)); }
void FrequencyPage::mouseUp (const juce::MouseEvent& e)    { band.mouseUp (e); }
void FrequencyPage::mouseDoubleClick (const juce::MouseEvent& e) { band.mouseDoubleClick (e, graphAt (e.position)); }
void FrequencyPage::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { band.mouseWheel (e, w, graphAt (e.position)); }

// ===========================================================================
// Correlation
// ===========================================================================

CorrelationPage::CorrelationPage (ViewData& d) : FrequencyPage (d) { addSourceControls(); }

void CorrelationPage::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    auto bar = r.removeFromTop (28);
    layoutSourceControls (bar);
    r.removeFromTop (10);
    side = r.removeFromRight (230).toFloat();
    r.removeFromRight (10);
    graphArea = r.toFloat();
    freqGraphs = { graphArea };
}

std::vector<FrequencyPage::Line> CorrelationPage::hoverLines (juce::Rectangle<float>, float hz)
{
    std::vector<Line> out;
    for (auto& s : collect ([] (const Profile& p) -> const Grid& { return p.corr; }))
        if (s.isMix || s.isActive)
            out.push_back ({ juce::String (s.isMix ? "A   " : "B   ") + juce::String (graph::valueAt (s.values, hz), 2), s.colour });
    return out;
}

void CorrelationPage::paint (juce::Graphics& g)
{
    auto a = graphArea;
    graph::background (g, a);
    graph::freqGrid (g, a);
    const auto y = graph::linearY (a.withTrimmedTop (10.0f).withTrimmedBottom (20.0f), -1.0f, 1.0f);

    // negative correlation zone
    g.setColour (bad.withAlpha (0.05f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (a.getX(), y (0.0f), a.getRight(), a.getBottom()));
    graph::valueLines (g, a, y, { { 1.0f, "+1" }, { 0.5f, "+0.5" }, { 0.0f, "0" }, { -0.5f, "-0.5" }, { -1.0f, "-1" } }, 0.0f);

    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (a.toNearestInt());
        const auto series = collect ([] (const Profile& p) -> const Grid& { return p.corr; });
        for (auto& s : series)
        {
            if (s.isMix)
            {
                // highlight where the mix goes out of phase
                juce::Path neg;
                for (int i = 0; i < kSpectrumGridSize - 1; ++i)
                    if (s.values[(size_t) i] < 0.0f || s.values[(size_t) i + 1] < 0.0f)
                    {
                        const float x0 = graph::xForFreq (SpectrumCore::gridFrequency (i), a), x1 = graph::xForFreq (SpectrumCore::gridFrequency (i + 1), a);
                        neg.addQuadrilateral (x0, y (0.0f), x1 + 0.5f, y (0.0f), x1 + 0.5f, y (juce::jmin (0.0f, s.values[(size_t) i + 1])), x0, y (juce::jmin (0.0f, s.values[(size_t) i])));
                    }
                g.setColour (bad.withAlpha (0.45f));
                g.fillPath (neg);
            }
            graph::curve (g, s.values, a, y, s.colour, s.isMix ? 2.0f : s.isActive ? 1.8f : 1.3f);
        }
        if (series.empty())
            graph::message (g, a, data.view.live ? "Start playback to see phase correlation per band" : "Play your mix and add a reference to compare phase per band");
    }
    graph::title (g, a, "PHASE CORRELATION PER BAND");
    band.draw (g, a, true);
    drawHover (g, a);

    // Side panel: broadband correlation and mono compatibility
    sidePanel (g, side);
    auto s = side.reduced (14.0f, 12.0f);
    g.setFont (font (11.5f, true));
    g.setColour (textDim);
    g.drawText ("OVERALL", s.removeFromTop (18.0f), juce::Justification::centredLeft);
    s.removeFromTop (6.0f);
    const auto* pa = data.mixProfile();
    const auto* pb = data.activeRefProfile();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    bipolarBar (g, s.removeFromTop (30.0f), pa ? pa->corrTotal : nan, mix, "A  correlation");
    s.removeFromTop (8.0f);
    bipolarBar (g, s.removeFromTop (30.0f), pb ? pb->corrTotal : nan, ref, "B  correlation");
    s.removeFromTop (18.0f);

    // weakest band (with meaningful energy)
    auto weakest = [] (const Profile* p) -> std::pair<float, float>
    {
        if (p == nullptr) return { 0.0f, std::numeric_limits<float>::quiet_NaN() };
        const float maxDb = *std::max_element (p->powerDb.begin(), p->powerDb.end());
        float wv = 2.0f, wf = 0.0f;
        for (int i = 0; i < kSpectrumGridSize; ++i)
        {
            const float f = SpectrumCore::gridFrequency (i);
            if (f < 30.0f || f > 16000.0f || p->powerDb[(size_t) i] < maxDb - 45.0f) continue;
            if (p->corr[(size_t) i] < wv) { wv = p->corr[(size_t) i]; wf = f; }
        }
        return { wf, wv > 1.5f ? std::numeric_limits<float>::quiet_NaN() : wv };
    };
    const auto wa = weakest (pa), wb = weakest (pb);
    compareTable (g, s.removeFromTop (22.0f + 24.0f * 3.0f), "MONO COMPATIBILITY", {
        { "Mono fold-down", fmt (pa ? pa->monoLossDb : nan, 1, " dB"), fmt (pb ? pb->monoLossDb : nan, 1, " dB") },
        { "Weakest band", std::isnan (wa.second) ? juce::String ("--") : graph::freqText (wa.first), std::isnan (wb.second) ? juce::String ("--") : graph::freqText (wb.first) },
        { "  correlation", fmt (wa.second, 2, ""), fmt (wb.second, 2, "") },
    });
    s.removeFromTop (12.0f);
    g.setFont (font (11.0f));
    g.setColour (textFaint.brighter (0.3f));
    g.drawFittedText ("+1 = mono, 0 = unrelated, below 0 = out of phase (cancels in mono). Red shows where your mix is out of phase.",
                      s.removeFromTop (60.0f).toNearestInt(), juce::Justification::topLeft, 4);
}

// ===========================================================================
// Stereo image
// ===========================================================================

StereoPage::StereoPage (ViewData& d) : FrequencyPage (d)
{
    addSourceControls();
    for (auto* b : { &widthButton, &midSideButton })
    {
        styleToggle (*b);
        addAndMakeVisible (b);
    }
    widthButton.onClick = [this] { data.view.midSide = false; data.saveView(); update(); };
    midSideButton.onClick = [this] { data.view.midSide = true; data.saveView(); update(); };
    widthButton.setTooltip ("Stereo width per band: share of side energy");
    midSideButton.setTooltip ("Mid and side spectra (level matched, tilted like the spectrum page)");
}

void StereoPage::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    auto bar = r.removeFromTop (28);
    layoutSourceControls (bar);
    widthButton.setBounds (bar.removeFromLeft (60)); bar.removeFromLeft (4);
    midSideButton.setBounds (bar.removeFromLeft (86));
    r.removeFromTop (10);
    side = r.removeFromRight (240).toFloat();
    r.removeFromRight (10);
    auto left = r.toFloat();
    panGraph = left.removeFromTop ((left.getHeight() - 10.0f) * 0.5f);
    left.removeFromTop (10.0f);
    lowerGraph = left;
    freqGraphs = { panGraph, lowerGraph };
}

std::vector<FrequencyPage::Line> StereoPage::hoverLines (juce::Rectangle<float> a, float hz)
{
    std::vector<Line> out;
    const bool isPan = a == panGraph;
    auto field = isPan ? +[] (const Profile& p) -> const Grid& { return p.pan; }
                       : +[] (const Profile& p) -> const Grid& { return p.width; };
    for (auto& s : collect (field))
        if (s.isMix || s.isActive)
        {
            const float v = graph::valueAt (s.values, hz);
            const auto t = isPan ? (std::abs (v) < 0.01f ? juce::String ("C") : juce::String (v < 0 ? "L " : "R ") + juce::String ((int) std::lround (std::abs (v) * 100.0f)) + "%")
                                 : juce::String ((int) std::lround (v * 100.0f)) + "% side";
            out.push_back ({ juce::String (s.isMix ? "A   " : "B   ") + t, s.colour });
        }
    return out;
}

void StereoPage::drawScope (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (background);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawLine (r.getCentreX(), r.getY() + 6.0f, r.getCentreX(), r.getBottom() - 6.0f);
    g.drawLine (r.getX() + 6.0f, r.getCentreY(), r.getRight() - 6.0f, r.getCentreY());
    g.drawLine (r.getX() + 12.0f, r.getY() + 12.0f, r.getRight() - 12.0f, r.getBottom() - 12.0f);
    g.drawLine (r.getRight() - 12.0f, r.getY() + 12.0f, r.getX() + 12.0f, r.getBottom() - 12.0f);
    g.setFont (font (10.0f, true));
    g.setColour (textFaint.brighter (0.3f));
    g.drawText ("M", r.withHeight (14.0f).translated (0.0f, 4.0f), juce::Justification::centred);
    g.drawText ("L", juce::Rectangle<float> (r.getX() + 8.0f, r.getY() + 6.0f, 14.0f, 14.0f), juce::Justification::centred);
    g.drawText ("R", juce::Rectangle<float> (r.getRight() - 22.0f, r.getY() + 6.0f, 14.0f, 14.0f), juce::Justification::centred);

    const auto& snap = data.snap;
    const bool showB = data.playing && data.snap.hasLiveB;
    // Auto gain: the loudest sample of either side reaches 45 % of the width
    float peak = 1.0e-4f;
    for (int sd = 0; sd < (showB ? 2 : 1); ++sd)
        for (int i = 0; i < SpectrumAnalyser::kScopeSize; ++i)
            peak = std::max ({ peak, std::abs (snap.scopeL[sd][(size_t) i]), std::abs (snap.scopeR[sd][(size_t) i]) });
    const float k = 0.45f * r.getWidth() / peak;

    for (int sd = showB ? 1 : 0; sd >= 0; --sd)
    {
        g.setColour ((sd == 0 ? mix : ref).withAlpha (0.55f));
        for (int i = 0; i < SpectrumAnalyser::kScopeSize; i += 2)
        {
            const float l = snap.scopeL[sd][(size_t) i], rr = snap.scopeR[sd][(size_t) i];
            const float x = r.getCentreX() + (rr - l) * 0.7071f * k;
            const float yy = r.getCentreY() - (l + rr) * 0.7071f * k;
            g.fillRect (x, yy, 1.6f, 1.6f);
        }
    }
}

void StereoPage::paint (juce::Graphics& g)
{
    widthButton.setToggleState (! data.view.midSide, juce::dontSendNotification);
    midSideButton.setToggleState (data.view.midSide, juce::dontSendNotification);

    // Spectral pan
    {
        auto a = panGraph;
        graph::background (g, a);
        graph::freqGrid (g, a);
        const auto y = graph::linearY (a.withTrimmedTop (8.0f).withTrimmedBottom (18.0f), -1.0f, 1.0f);
        graph::valueLines (g, a, y, { { 1.0f, "R" }, { 0.5f, "" }, { 0.0f, "C" }, { -0.5f, "" }, { -1.0f, "L" } }, 0.0f);
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (a.toNearestInt());
        const auto series = collect ([] (const Profile& p) -> const Grid& { return p.pan; });
        for (auto& s : series)
            graph::curve (g, s.values, a, y, s.colour, s.isMix ? 2.0f : s.isActive ? 1.8f : 1.3f);
        if (series.empty()) graph::message (g, a, "Play your mix and add a reference");
        graph::title (g, a, "SPECTRAL PAN  (left / right balance per band)");
        band.draw (g, a, true);
        drawHover (g, a);
    }

    // Width or mid/side
    {
        auto a = lowerGraph;
        graph::background (g, a);
        graph::freqGrid (g, a);
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (a.toNearestInt());
        if (! data.view.midSide)
        {
            const auto y = graph::linearY (a.withTrimmedTop (8.0f).withTrimmedBottom (18.0f), 0.0f, 1.0f);
            graph::valueLines (g, a, y, { { 0.0f, "mono" }, { 0.25f, "" }, { 0.5f, "wide" }, { 0.75f, "" }, { 1.0f, "phase" } });
            for (auto& s : collect ([] (const Profile& p) -> const Grid& { return p.width; }))
                graph::curve (g, s.values, a, y, s.colour, s.isMix ? 2.0f : s.isActive ? 1.8f : 1.3f, s.isMix ? 0.18f : 0.0f);
            graph::title (g, a, "STEREO WIDTH  (side energy per band)");
        }
        else
        {
            const auto y = graph::linearY (a.withTrimmedTop (8.0f).withTrimmedBottom (18.0f), -84.0f, -18.0f);
            graph::valueLines (g, a, y, { { -30.0f, "-30" }, { -48.0f, "-48" }, { -66.0f, "-66" } });
            auto prep = [this] (const Grid& src, float off)
            {
                Grid gg = src;
                for (int i = 0; i < kSpectrumGridSize; ++i)
                    gg[(size_t) i] += off + data.view.tilt * std::log2 (SpectrumCore::gridFrequency (i) / 1000.0f);
                return graph::smooth (gg, data.view.smoothingOctaves());
            };
            auto drawPair = [&] (const Profile* p, float off, juce::Colour c)
            {
                if (p == nullptr) return;
                graph::curve (g, prep (p->midDb, off), a, y, c, 1.8f, 0.10f);
                graph::dashed (g, graph::curvePath (prep (p->sideDb, off), a, y), c, 1.6f);
            };
            if (data.active != nullptr) drawPair (data.activeRefProfile(), data.offsetFor (data.active->integratedLufs), ref);
            drawPair (data.mixProfile(), data.mixOffset(), mix);
            graph::title (g, a, "MID (solid) / SIDE (dashed)");
        }
        band.draw (g, a, false, false);
        drawHover (g, a);
    }

    // Side: vectorscope + numbers
    sidePanel (g, side);
    auto s = side.reduced (12.0f);
    const float sq = juce::jmin (s.getWidth(), s.getHeight() * 0.55f);
    drawScope (g, s.removeFromTop (sq).withSizeKeepingCentre (sq, sq));
    s.removeFromTop (12.0f);
    const auto* pa = data.mixProfile();
    const auto* pb = data.activeRefProfile();
    auto bal = [] (const Profile* p)
    {
        if (p == nullptr) return juce::String ("--");
        const float v = p->panTotal;
        return std::abs (v) < 0.01f ? juce::String ("C") : juce::String (v < 0 ? "L " : "R ") + juce::String (juce::roundToInt (std::abs (v) * 100.0f)) + "%";
    };
    const float nan = std::numeric_limits<float>::quiet_NaN();
    compareTable (g, s.removeFromTop (22.0f + 24.0f * 3.0f), "STEREO", {
        { "Side energy", pa ? juce::String (juce::roundToInt (pa->widthTotal * 100.0f)) + "%" : "--", pb ? juce::String (juce::roundToInt (pb->widthTotal * 100.0f)) + "%" : "--" },
        { "Balance", bal (pa), bal (pb) },
        { "Correlation", fmt (pa ? pa->corrTotal : nan, 2, ""), fmt (pb ? pb->corrTotal : nan, 2, "") },
    });
}

// ===========================================================================
// Dynamics
// ===========================================================================

DynamicsPage::DynamicsPage (ViewData& d) : FrequencyPage (d) { addSourceControls(); }

void DynamicsPage::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    auto bar = r.removeFromTop (28);
    layoutSourceControls (bar);
    averageButton.setVisible (false);   // band dynamics is a long-term measure
    liveButton.setVisible (false);
    r.removeFromTop (10);
    side = r.removeFromRight (230).toFloat();
    r.removeFromRight (10);
    auto left = r.toFloat();
    timeline = left.removeFromTop ((left.getHeight() - 10.0f) * 0.5f);
    left.removeFromTop (10.0f);
    bandGraph = left;
    freqGraphs = { bandGraph };
}

std::vector<FrequencyPage::Line> DynamicsPage::hoverLines (juce::Rectangle<float>, float hz)
{
    std::vector<Line> out;
    const bool wasLive = data.view.live;
    data.view.live = false;
    for (auto& s : collect ([] (const Profile& p) -> const Grid& { return p.dynDb; }))
        if (s.isMix || s.isActive)
            out.push_back ({ juce::String (s.isMix ? "A   " : "B   ") + juce::String (graph::valueAt (s.values, hz), 1) + " dB", s.colour });
    data.view.live = wasLive;
    return out;
}

void DynamicsPage::paint (juce::Graphics& g)
{
    const auto* activeEntry = data.active;
    const double refLen = activeEntry != nullptr ? activeEntry->lengthSeconds : 0.0;
    const double lastMix = (double) (data.proc.historyMix.lastWrittenSlot() + 1) / TimelineHistory::kSlotsPerSecond;
    const double t1 = std::max ({ 30.0, lastMix + 5.0, data.offset + refLen + 2.0, data.hostPos + 5.0 });

    // PSR over time
    {
        auto a = timeline;
        graph::background (g, a);
        graph::timeGrid (g, a, 0.0, t1);
        const auto y = graph::linearY (a.withTrimmedTop (24.0f).withTrimmedBottom (18.0f), 0.0f, 20.0f);
        graph::valueLines (g, a, y, { { 0.0f, "0" }, { 5.0f, "5" }, { 10.0f, "10" }, { 15.0f, "15" }, { 20.0f, "20" } });
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (a.toNearestInt());
        if (activeEntry != nullptr && activeEntry->psrHistory != nullptr && ! data.looping)
        {
            const auto& h = *activeEntry->psrHistory;
            timelineSeries (g, a, 0.0, t1, [&] (double t)
            {
                const auto i = (long) std::floor ((t - data.offset) * 10.0);
                return (i >= 0 && i < (long) h.size()) ? h[(size_t) i] : std::numeric_limits<float>::quiet_NaN();
            }, y, ref, 1.6f, 0.08f);
        }
        timelineSeries (g, a, 0.0, t1, [this] (double t) { return data.proc.historyMix.read (TimelineHistory::slotFor (t), TimelineHistory::Psr); },
                        y, mix, 1.8f, 0.10f);
        const float px = a.getX() + a.getWidth() * (float) (data.hostPos / t1);
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.drawVerticalLine ((int) px, a.getY(), a.getBottom());
        graph::title (g, a, "PSR OVER TIME  (true peak vs short-term loudness, higher = more punch)");
    }

    // Band dynamics
    {
        auto a = bandGraph;
        graph::background (g, a);
        graph::freqGrid (g, a);
        const auto y = graph::linearY (a.withTrimmedTop (24.0f).withTrimmedBottom (18.0f), 0.0f, 12.0f);
        graph::valueLines (g, a, y, { { 0.0f, "0" }, { 3.0f, "3" }, { 6.0f, "6" }, { 9.0f, "9" }, { 12.0f, "12" } });
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (a.toNearestInt());
        const bool wasLive = data.view.live;
        data.view.live = false;   // long-term only
        int drawn = 0;
        for (auto& s : collect ([] (const Profile& p) -> const Grid& { return p.dynDb; }))
        {
            graph::curve (g, s.values, a, y, s.colour, s.isMix ? 2.0f : s.isActive ? 1.8f : 1.3f, s.isMix ? 0.15f : 0.0f);
            ++drawn;
        }
        data.view.live = wasLive;
        if (drawn == 0) graph::message (g, a, "Play your mix to measure how much each band moves");
        graph::title (g, a, "BAND DYNAMICS  (level variation per band, lower = more compressed)");
        band.draw (g, a, true);
        drawHover (g, a);
    }

    // Numbers
    sidePanel (g, side);
    auto s = side.reduced (14.0f, 12.0f);
    const float psrA = data.proc.psrMix.load();
    float psrB = data.proc.psrRef.load();
    if (! data.playing && activeEntry != nullptr && activeEntry->psrHistory != nullptr)
        psrB = std::numeric_limits<float>::quiet_NaN();

    auto big = s.removeFromTop (64.0f);
    auto bigCell = [&] (juce::Rectangle<float> r, const juce::String& label, float v, juce::Colour c)
    {
        g.setFont (font (11.0f, true));
        g.setColour (c);
        g.drawText (label, r.removeFromTop (16.0f), juce::Justification::centredLeft);
        g.setFont (mono (30.0f, true));
        g.setColour (text);
        g.drawText (fmt (v, 1, ""), r, juce::Justification::centredLeft);
    };
    bigCell (big.removeFromLeft (big.getWidth() * 0.5f), "PSR  A", psrA, mix);
    bigCell (big, "PSR  B", psrB, ref);
    s.removeFromTop (14.0f);

    std::vector<float> mixPsr;
    for (int i = 0; i <= data.proc.historyMix.lastWrittenSlot(); ++i)
        mixPsr.push_back (data.proc.historyMix.read (i, TimelineHistory::Psr));
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float mixTp = data.proc.truePeakMixDb.load();
    const float plrA = (mixTp > -99.0f && data.mixLufs > -69.9f) ? mixTp - data.mixLufs : nan;
    const float plrB = (activeEntry != nullptr && activeEntry->hasLoudness()) ? activeEntry->truePeakDb - activeEntry->integratedLufs : nan;
    compareTable (g, s.removeFromTop (22.0f + 24.0f * 3.0f), "WHOLE TRACK", {
        { "PSR average", fmt (meanOf (mixPsr), 1, " dB"), fmt (activeEntry && activeEntry->psrHistory ? meanOf (*activeEntry->psrHistory) : nan, 1, " dB") },
        { "PLR", fmt (plrA, 1, " dB"), fmt (plrB, 1, " dB") },
        { "Loudness range", fmt (data.proc.meterMix.loudnessRange(), 1, " LU"), fmt (activeEntry ? activeEntry->loudnessRange : nan, 1, " LU") },
    });
}

// ===========================================================================
// Compare
// ===========================================================================

ComparePage::ComparePage (ViewData& d) : Page (d)
{
    for (auto* b : { &refButton, &corridorButton })
    {
        styleToggle (*b);
        addAndMakeVisible (b);
    }
    refButton.setTooltip ("Compare your mix with the selected reference");
    corridorButton.setTooltip ("Compare your mix with the average of all references marked C");
    refButton.onClick = [this] { data.view.compareCorridor = false; data.saveView(); update(); };
    corridorButton.onClick = [this] { data.view.compareCorridor = true; data.saveView(); update(); };
}

void ComparePage::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    auto bar = r.removeFromTop (28);
    refButton.setBounds (bar.removeFromLeft (84)); bar.removeFromLeft (4);
    corridorButton.setBounds (bar.removeFromLeft (80));
    r.removeFromTop (10);
    auto area = r.toFloat();
    bottom = area.removeFromBottom (juce::jmax (120.0f, area.getHeight() * 0.34f));
    area.removeFromBottom (10.0f);
    grid = area;
}

void ComparePage::update()
{
    refButton.setToggleState (! data.view.compareCorridor, juce::dontSendNotification);
    corridorButton.setToggleState (data.view.compareCorridor, juce::dontSendNotification);

    result = {};
    suggestions.clear();
    message.clear();
    auto norm = [] (float lufs) { return (! std::isnan (lufs) && lufs > -70.0f) ? -14.0f - lufs : 0.0f; };

    if (! data.snap.hasAverageA)
    {
        message = "Play your mix for a while (the whole song is best), then L.U.P.P compares it band by band.";
    }
    else if (data.view.compareCorridor)
    {
        std::vector<std::pair<const Profile*, float>> members;
        for (auto& e : data.entries)
            if (e.inCorridor && e.hasSpectrum())
                members.push_back ({ e.profile.get(), norm (e.integratedLufs) });
        if (members.empty())
            message = "Mark references with C in the list to build a corridor.";
        else
        {
            const auto target = averageProfiles (members);
            result = compareProfiles (data.snap.averageA, norm (data.mixLufs), target, 0.0f);
            targetName = "corridor of " + juce::String ((int) members.size()) + " reference" + (members.size() > 1 ? "s" : "");
        }
    }
    else if (data.active == nullptr || ! data.active->hasSpectrum())
    {
        message = data.active == nullptr ? "Add a reference track to compare with." : "Analysing the reference...";
    }
    else
    {
        result = compareProfiles (data.snap.averageA, norm (data.mixLufs), *data.active->profile, norm (data.active->integratedLufs));
        targetName = data.active->name;
    }
    suggestions = makeSuggestions (result);
    repaint();
}

void ComparePage::paint (juce::Graphics& g)
{
    graph::background (g, grid);
    graph::background (g, bottom);
    if (! result.valid)
    {
        graph::message (g, grid, message);
        return;
    }

    // --- Grid: one column per band, rows for tone, width, dynamics and phase ---
    auto a = grid.reduced (12.0f, 10.0f);
    auto header = a.removeFromTop (44.0f);
    const float labelW = 92.0f;
    header.removeFromLeft (labelW);
    const float colW = header.getWidth() / (float) kNumCompareBands;

    auto severityColour = [] (float amount, float ok, float bigger)
    {
        return amount < ok ? good : amount < bigger ? warn : bad;
    };

    for (int b = 0; b < kNumCompareBands; ++b)
    {
        auto col = header.withX (header.getX() + colW * (float) b).withWidth (colW);
        g.setFont (font (12.5f, true));
        g.setColour (text);
        g.drawText (kCompareBands[b].name, col.removeFromTop (20.0f), juce::Justification::centred);
        g.setFont (font (10.5f));
        g.setColour (textFaint.brighter (0.3f));
        auto compact = [] (float hz) { return hz >= 1000.0f ? juce::String (hz / 1000.0f, hz < 10000.0f && std::fmod (hz, 1000.0f) > 1.0f ? 1 : 0) + "k" : juce::String ((int) hz); };
        g.drawText (compact (kCompareBands[b].lo) + "-" + compact (kCompareBands[b].hi) + " Hz", col, juce::Justification::centredTop);
    }

    struct Row { const char* name; const char* hint; float range; };
    const Row rows[] = { { "TONE", "dB your mix needs", 6.0f }, { "WIDTH", "width your mix needs", 0.3f }, { "DYNAMICS", "your mix vs ref", 4.0f } };
    const float rowH = (a.getHeight() - 34.0f) / 3.0f;

    for (int row = 0; row < 3; ++row)
    {
        auto r = a.removeFromTop (rowH);
        g.setColour (outline.withAlpha (0.5f));
        g.drawHorizontalLine ((int) r.getY(), r.getX(), r.getRight());
        auto label = r.removeFromLeft (labelW);
        g.setFont (font (11.5f, true));
        g.setColour (textDim);
        g.drawText (rows[row].name, label.withTrimmedBottom (label.getHeight() * 0.5f), juce::Justification::bottomLeft);
        g.setFont (font (10.0f));
        g.setColour (textFaint.brighter (0.3f));
        g.drawText (rows[row].hint, label.withTrimmedTop (label.getHeight() * 0.5f), juce::Justification::topLeft);

        for (int b = 0; b < kNumCompareBands; ++b)
        {
            const auto& br = result.bands[(size_t) b];
            auto cell = r.withX (r.getX() + colW * (float) b).withWidth (colW).reduced (colW * 0.28f, 8.0f);
            float v = 0.0f, amount = 0.0f;
            juce::String txt;
            juce::Colour c;
            if (row == 0) { v = br.toneDb; amount = std::abs (v); c = severityColour (amount, 1.0f, 3.0f); txt = (v > 0 ? "+" : "") + juce::String (v, 1); }
            if (row == 1) { v = br.widthDiff; amount = std::abs (v); c = severityColour (amount, 0.08f, 0.2f); txt = (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
            if (row == 2)
            {
                if (! br.hasDynamics) { g.setFont (font (11.0f)); g.setColour (textFaint); g.drawText ("--", cell, juce::Justification::centred); continue; }
                v = br.dynamicsDb; amount = std::abs (v); c = severityColour (amount, 1.0f, 2.5f);
                txt = v > 0.5f ? "tighter" : v < -0.5f ? "looser" : "same";
            }

            // centre line + bar (tone: up = add; width: up = mix wider; dynamics: up = mix more compressed)
            const float mid = cell.getCentreY();
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawHorizontalLine ((int) mid, cell.getX() - colW * 0.2f, cell.getRight() + colW * 0.2f);
            const float h = juce::jlimit (-1.0f, 1.0f, v / rows[row].range) * (cell.getHeight() * 0.5f - 8.0f);
            auto bar = juce::Rectangle<float>::leftTopRightBottom (cell.getX(), juce::jmin (mid, mid - h), cell.getRight(), juce::jmax (mid, mid - h));
            g.setColour (c.withAlpha (0.85f));
            g.fillRoundedRectangle (bar.withHeight (juce::jmax (2.0f, bar.getHeight())), 3.0f);
            g.setFont (mono (12.0f, true));
            g.setColour (text);
            const auto textArea = h >= 0 ? juce::Rectangle<float> (cell.getX() - 20.0f, mid - h - 18.0f, cell.getWidth() + 40.0f, 16.0f)
                                         : juce::Rectangle<float> (cell.getX() - 20.0f, mid - h + 2.0f, cell.getWidth() + 40.0f, 16.0f);
            g.drawText (txt, textArea, juce::Justification::centred);
        }
    }

    // Phase row
    {
        auto r = a;
        g.setColour (outline.withAlpha (0.5f));
        g.drawHorizontalLine ((int) r.getY(), r.getX(), r.getRight());
        auto label = r.removeFromLeft (labelW);
        g.setFont (font (11.5f, true));
        g.setColour (textDim);
        g.drawText ("PHASE", label, juce::Justification::centredLeft);
        for (int b = 0; b < kNumCompareBands; ++b)
        {
            const float corr = result.bands[(size_t) b].mixCorrelation;
            auto cell = r.withX (r.getX() + colW * (float) b).withWidth (colW);
            const auto c = corr < 0.0f ? bad : corr < 0.3f ? warn : good;
            g.setColour (c);
            g.fillEllipse (cell.withSizeKeepingCentre (8.0f, 8.0f).translated (-22.0f, 0.0f));
            g.setFont (mono (11.5f, true));
            g.setColour (textDim);
            g.drawText (juce::String (corr, 2), cell.translated (8.0f, 0.0f), juce::Justification::centred);
        }
    }

    // --- Bottom: score + suggestions ---
    auto bt = bottom.reduced (14.0f, 10.0f);
    auto scoreArea = bt.removeFromLeft (170.0f);
    {
        const float sc = result.score;
        auto circle = scoreArea.withSizeKeepingCentre (juce::jmin (110.0f, scoreArea.getHeight() - 10.0f), juce::jmin (110.0f, scoreArea.getHeight() - 10.0f));
        g.setColour (panelHi);
        g.drawEllipse (circle.reduced (4.0f), 8.0f);
        juce::Path arc;
        arc.addCentredArc (circle.getCentreX(), circle.getCentreY(), circle.getWidth() * 0.5f - 4.0f, circle.getHeight() * 0.5f - 4.0f,
                           0.0f, 0.0f, juce::MathConstants<float>::twoPi * sc / 100.0f, true);
        g.setGradientFill (juce::ColourGradient (mix, circle.getX(), circle.getY(), ref, circle.getRight(), circle.getBottom(), false));
        g.strokePath (arc, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setFont (mono (30.0f, true));
        g.setColour (text);
        g.drawText (juce::String (juce::roundToInt (sc)), circle.translated (0.0f, -6.0f), juce::Justification::centred);
        g.setFont (font (10.5f, true));
        g.setColour (textDim);
        g.drawText ("MATCH", circle.translated (0.0f, 20.0f), juce::Justification::centred);
    }
    bt.removeFromLeft (16.0f);
    bt.removeFromBottom (16.0f);   // footnote
    g.setFont (font (11.5f, true));
    g.setColour (textDim);
    g.drawText ("TO GET CLOSER TO " + targetName.toUpperCase(), bt.removeFromTop (20.0f), juce::Justification::centredLeft, true);
    if (suggestions.empty())
    {
        g.setFont (font (13.0f));
        g.setColour (good);
        g.drawText ("Your mix is close to the target in every band.", bt.removeFromTop (24.0f), juce::Justification::centredLeft);
    }
    const float lineH = juce::jmin (20.0f, bt.getHeight() / (float) juce::jmax<size_t> (1, suggestions.size()));
    for (auto& sug : suggestions)
    {
        auto line = bt.removeFromTop (lineH);
        g.setColour (sug.severity > 4.0f ? bad : sug.severity > 2.0f ? warn : textDim);
        g.fillEllipse (line.getX(), line.getCentreY() - 3.0f, 6.0f, 6.0f);
        g.setFont (font (12.5f));
        g.setColour (text);
        g.drawText (juce::String (sug.text), line.withTrimmedLeft (14.0f), juce::Justification::centredLeft, true);
    }
    g.setFont (font (10.5f));
    g.setColour (textFaint.brighter (0.3f));
    g.drawText ("Level matched by integrated loudness. Uses the long-term average of your mix since the last reset.",
                bottom.reduced (14.0f, 6.0f).removeFromBottom (14.0f).withTrimmedLeft (186.0f), juce::Justification::centredLeft, true);
}

// ===========================================================================
// Loudness
// ===========================================================================

LoudnessPage::LoudnessPage (ViewData& d) : Page (d)
{
    clearButton.setTooltip ("Forget the loudness history of your mix on the timeline");
    clearButton.onClick = [this] { data.proc.clearHistory(); repaint(); };
    addAndMakeVisible (clearButton);
}

void LoudnessPage::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    auto bar = r.removeFromTop (28);
    clearButton.setBounds (bar.removeFromRight (110));
    r.removeFromTop (10);
    auto top = r.removeFromTop ((int) (r.getHeight() * 0.48f));
    timeline = top.toFloat();
    r.removeFromTop (10);
    auto bottom = r.toFloat();
    stats = bottom.removeFromLeft (bottom.getWidth() * 0.42f);
    bottom.removeFromLeft (10.0f);
    streaming = bottom;
}

void LoudnessPage::paint (juce::Graphics& g)
{
    const auto* activeEntry = data.active;
    const int platform = (int) data.proc.params.getRawParameterValue (ParamIDs::stream)->load();
    const float target = (platform > 0 && platform <= kNumStreamingPlatforms) ? kStreamingPlatforms[platform - 1].targetLufs
                                                                              : data.proc.params.getRawParameterValue (ParamIDs::target)->load();
    const double refLen = activeEntry != nullptr ? activeEntry->lengthSeconds : 0.0;
    const double lastMix = (double) (data.proc.historyMix.lastWrittenSlot() + 1) / TimelineHistory::kSlotsPerSecond;
    const double t1 = std::max ({ 30.0, lastMix + 5.0, data.offset + refLen + 2.0, data.hostPos + 5.0 });

    // Timeline
    {
        auto a = timeline;
        graph::background (g, a);
        graph::timeGrid (g, a, 0.0, t1);
        const auto y = graph::linearY (a.withTrimmedTop (24.0f).withTrimmedBottom (18.0f), -36.0f, 0.0f);
        graph::valueLines (g, a, y, { { 0.0f, "0" }, { -6.0f, "-6" }, { -12.0f, "-12" }, { -18.0f, "-18" }, { -24.0f, "-24" }, { -30.0f, "-30" } });
        g.setColour (good.withAlpha (0.6f));
        g.drawHorizontalLine ((int) y (target), a.getX(), a.getRight());
        g.setFont (font (10.5f, true));
        g.drawText ("target " + juce::String (target, 1), juce::Rectangle<float> (a.getX() + 8.0f, y (target) - 15.0f, 120.0f, 14.0f), juce::Justification::centredLeft);

        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (a.toNearestInt());
        if (activeEntry != nullptr && activeEntry->shortTermHistory != nullptr && ! data.looping)
        {
            const auto& h = *activeEntry->shortTermHistory;
            timelineSeries (g, a, 0.0, t1, [&] (double t)
            {
                const auto i = (long) std::floor ((t - data.offset) * 10.0);
                return (i >= 0 && i < (long) h.size()) ? h[(size_t) i] : std::numeric_limits<float>::quiet_NaN();
            }, y, ref, 1.6f, 0.08f);
        }
        timelineSeries (g, a, 0.0, t1, [this] (double t) { return data.proc.historyMix.read (TimelineHistory::slotFor (t), TimelineHistory::Momentary); },
                        y, mix.withAlpha (0.35f), 1.0f);
        timelineSeries (g, a, 0.0, t1, [this] (double t) { return data.proc.historyMix.read (TimelineHistory::slotFor (t), TimelineHistory::ShortTerm); },
                        y, mix, 1.8f, 0.10f);
        const float px = a.getX() + a.getWidth() * (float) (data.hostPos / t1);
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.drawVerticalLine ((int) px, a.getY(), a.getBottom());
        graph::title (g, a, "SHORT-TERM LOUDNESS OVER TIME  (thin: momentary)");
    }

    // Stats
    {
        sidePanel (g, stats);
        auto s = stats.reduced (14.0f, 12.0f);
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float mixTp = data.proc.truePeakMixDb.load();
        const bool hasB = activeEntry != nullptr && activeEntry->hasLoudness();
        compareTable (g, s, "WHOLE TRACK", {
            { "Integrated", fmt (data.mixLufs > -69.9f ? data.mixLufs : nan, 1, " LUFS"), fmt (hasB ? activeEntry->integratedLufs : nan, 1, " LUFS") },
            { "Max short-term", fmt (data.proc.meterMix.maxShortTermValue(), 1, ""), fmt (hasB ? activeEntry->maxShortTerm : nan, 1, "") },
            { "Max momentary", fmt (data.proc.meterMix.maxMomentaryValue(), 1, ""), juce::String ("--") },
            { "Loudness range", fmt (data.proc.meterMix.loudnessRange(), 1, " LU"), fmt (hasB ? activeEntry->loudnessRange : nan, 1, " LU") },
            { "True peak", fmt (mixTp, 1, " dBTP"), fmt (hasB ? activeEntry->truePeakDb : nan, 1, " dBTP") },
            { "PLR", fmt ((mixTp > -99.0f && data.mixLufs > -69.9f) ? mixTp - data.mixLufs : nan, 1, " dB"),
                     fmt (hasB ? activeEntry->truePeakDb - activeEntry->integratedLufs : nan, 1, " dB") },
        });
        if (mixTp > -1.0f)
        {
            g.setFont (font (11.5f, true));
            g.setColour (warn);
            g.drawText ("Mix true peak above -1 dBTP", stats.reduced (14.0f, 10.0f).removeFromBottom (16.0f), juce::Justification::centredLeft);
        }
    }

    // Streaming
    {
        sidePanel (g, streaming);
        auto s = streaming.reduced (14.0f, 10.0f);
        auto head = s.removeFromTop (22.0f);
        g.setFont (font (11.5f, true));
        g.setColour (textDim);
        g.drawText ("STREAMING NORMALISATION  (click to preview)", head, juce::Justification::centredLeft);

        const float colW = 64.0f;
        auto cols = s.removeFromTop (16.0f);
        g.setFont (font (10.5f, true));
        g.setColour (textFaint.brighter (0.3f));
        g.drawText ("target", cols.withX (s.getRight() - colW * 3.0f).withWidth (colW), juce::Justification::centredRight);
        g.setColour (mix); g.drawText ("A gain", cols.withX (s.getRight() - colW * 2.0f).withWidth (colW), juce::Justification::centredRight);
        g.setColour (ref); g.drawText ("B gain", cols.withX (s.getRight() - colW).withWidth (colW), juce::Justification::centredRight);

        streamRows.clear();
        const float rowH = juce::jmin (24.0f, s.getHeight() / (float) (kNumStreamingPlatforms + 1));
        const float mixTp = data.proc.truePeakMixDb.load();
        for (int i = 0; i <= kNumStreamingPlatforms; ++i)
        {
            auto row = s.removeFromTop (rowH);
            streamRows.push_back ({ row, i });
            const bool selected = platform == i;
            if (selected)
            {
                g.setColour (panelHi.brighter (0.1f));
                g.fillRoundedRectangle (row.expanded (4.0f, 0.0f), 5.0f);
            }
            g.setFont (font (12.0f, selected));
            g.setColour (selected ? text : textDim);
            if (i == 0)
            {
                g.drawText ("Off (normal monitoring)", row, juce::Justification::centredLeft);
                continue;
            }
            const auto& pl = kStreamingPlatforms[i - 1];
            g.drawText (juce::String (pl.name) + (pl.approximate ? "  ~" : ""), row, juce::Justification::centredLeft);
            g.setFont (mono (12.0f, true));
            g.drawText (juce::String (pl.targetLufs, 0), row.withX (s.getRight() - colW * 3.0f).withWidth (colW), juce::Justification::centredRight);
            const float ga = data.mixLufs > -69.9f ? streamingGainDb (pl, data.mixLufs, mixTp) : std::numeric_limits<float>::quiet_NaN();
            const float gb = (activeEntry != nullptr && activeEntry->hasLoudness()) ? streamingGainDb (pl, activeEntry->integratedLufs, activeEntry->truePeakDb)
                                                                                     : std::numeric_limits<float>::quiet_NaN();
            g.setColour (text);
            g.drawText (std::isnan (ga) ? juce::String ("--") : formatDb (ga), row.withX (s.getRight() - colW * 2.0f).withWidth (colW), juce::Justification::centredRight);
            g.drawText (std::isnan (gb) ? juce::String ("--") : formatDb (gb), row.withX (s.getRight() - colW).withWidth (colW), juce::Justification::centredRight);
        }
        g.setFont (font (10.5f));
        g.setColour (textFaint.brighter (0.3f));
        g.drawFittedText ("~ = observed value, the service publishes no number. Spotify Loud uses a limiter, which the preview does not emulate.",
                          s.toNearestInt(), juce::Justification::bottomLeft, 2);
    }
}

void LoudnessPage::mouseDown (const juce::MouseEvent& e)
{
    for (auto& [row, index] : streamRows)
        if (row.contains (e.position))
            data.proc.setParam (ParamIDs::stream, (float) index);
    repaint();
}

// ===========================================================================
// Playback
// ===========================================================================

PlaybackPage::PlaybackPage (ViewData& d) : Page (d)
{
    for (auto* b : { &syncButton, &loopButton, &mixButton })
    {
        styleToggle (*b);
        addAndMakeVisible (b);
    }
    syncButton.setTooltip ("The reference follows the project timeline");
    loopButton.setTooltip ("The reference loops its loop region while the DAW plays");
    syncButton.onClick = [this] { data.proc.setParam (ParamIDs::refMode, 0.0f); };
    loopButton.onClick = [this] { data.proc.setParam (ParamIDs::refMode, 1.0f); };
    mixButton.setTooltip ("Show your mix (peaks from the last playback) on top of the reference");
    mixButton.onClick = [this] { data.view.showMixOnWaveform = ! data.view.showMixOnWaveform; data.saveView(); repaint(); };

    for (int i = 0; i < ReferenceEntry::kNumCues; ++i)
    {
        auto* b = cueButtons.add (new juce::TextButton (juce::String (i + 1)));
        b->setTooltip ("Cue " + juce::String (i + 1) + ".  Click: jump the reference here.  Shift-click: set at the playhead.  Alt-click: clear");
        b->onClick = [this, i] { cueClicked (i, juce::ModifierKeys::getCurrentModifiers()); };
        addAndMakeVisible (b);
    }

    loopFromCuesButton.setTooltip ("Loop between cue 1 and cue 2");
    loopFromCuesButton.onClick = [this]
    {
        if (data.active == nullptr) return;
        const auto& c = data.active->cues;
        if (c[0] >= 0.0 && c[1] > c[0] + 0.05)
        {
            data.proc.library.setLoop (data.active->id, c[0], c[1]);
            data.proc.setParam (ParamIDs::refMode, 1.0f);
        }
    };
    clearLoopButton.onClick = [this]
    {
        if (data.active == nullptr) return;
        data.proc.library.setLoop (data.active->id, 0.0, 0.0);
        data.proc.setParam (ParamIDs::refMode, 0.0f);
    };
    addAndMakeVisible (loopFromCuesButton);
    addAndMakeVisible (clearLoopButton);
}

void PlaybackPage::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    auto bar = r.removeFromTop (28);
    syncButton.setBounds (bar.removeFromLeft (54)); bar.removeFromLeft (4);
    loopButton.setBounds (bar.removeFromLeft (54)); bar.removeFromLeft (14);
    for (auto* b : cueButtons) { b->setBounds (bar.removeFromLeft (30)); bar.removeFromLeft (4); }
    bar.removeFromLeft (10);
    loopFromCuesButton.setBounds (bar.removeFromLeft (76)); bar.removeFromLeft (4);
    clearLoopButton.setBounds (bar.removeFromLeft (82));
    mixButton.setBounds (bar.removeFromRight (96));
    r.removeFromTop (10);
    lane = r.removeFromBottom (70).toFloat();
    r.removeFromBottom (8);
    wave = r.toFloat();
}

void PlaybackPage::update()
{
    const int id = data.activeId;
    const double len = data.active != nullptr ? data.active->lengthSeconds : 0.0;
    if (id != lastActiveId || ! juce::approximatelyEqual (len, length))
    {
        lastActiveId = id;
        length = len;
        viewStart = 0.0;
        viewEnd = juce::jmax (1.0, len);
    }

    const bool loopMode = (int) data.proc.params.getRawParameterValue (ParamIDs::refMode)->load() == 1;
    syncButton.setToggleState (! loopMode, juce::dontSendNotification);
    loopButton.setToggleState (loopMode, juce::dontSendNotification);
    mixButton.setToggleState (data.view.showMixOnWaveform, juce::dontSendNotification);
    for (int i = 0; i < cueButtons.size(); ++i)
    {
        const bool set = data.active != nullptr && data.active->cues[(size_t) i] >= 0.0;
        cueButtons[i]->setColour (juce::TextButton::buttonColourId, set ? cueColours[i].withAlpha (0.35f) : panelHi);
        cueButtons[i]->setColour (juce::TextButton::textColourOffId, set ? text : textFaint);
    }
    repaint();
}

double PlaybackPage::xToTime (float x) const
{
    return viewStart + (viewEnd - viewStart) * (double) juce::jlimit (0.0f, 1.0f, (x - wave.getX()) / wave.getWidth());
}

float PlaybackPage::timeToX (double t) const
{
    return wave.getX() + wave.getWidth() * (float) ((t - viewStart) / (viewEnd - viewStart));
}

int PlaybackPage::cueNear (float x) const
{
    if (data.active == nullptr) return -1;
    for (int i = 0; i < ReferenceEntry::kNumCues; ++i)
        if (data.active->cues[(size_t) i] >= 0.0 && std::abs (timeToX (data.active->cues[(size_t) i]) - x) < 6.0f)
            return i;
    return -1;
}

void PlaybackPage::locateTo (double refSeconds)
{
    // Sync mode: shift the reference so that this point plays at the current project position
    if ((int) data.proc.params.getRawParameterValue (ParamIDs::refMode)->load() != 0)
        return;
    data.proc.setParam (ParamIDs::offset, (float) juce::jlimit (-600.0, 600.0, data.hostPos - refSeconds));
}

void PlaybackPage::cueClicked (int index, const juce::ModifierKeys& mods)
{
    if (data.active == nullptr) return;
    const int id = data.active->id;
    if (mods.isAltDown())        data.proc.library.setCue (id, index, -1.0);
    else if (mods.isShiftDown()) data.proc.library.setCue (id, index, data.refPos);
    else if (data.active->cues[(size_t) index] >= 0.0) locateTo (data.active->cues[(size_t) index]);
    else                          data.proc.library.setCue (id, index, data.refPos);   // first click on an empty cue sets it
}

void PlaybackPage::showMenu (double t)
{
    if (data.active == nullptr) return;
    const int id = data.active->id;
    const auto entry = *data.active;
    juce::PopupMenu m;
    for (int i = 0; i < ReferenceEntry::kNumCues; ++i)
        m.addItem ("Set cue " + juce::String (i + 1) + " here", [this, id, i, t] { data.proc.library.setCue (id, i, t); });
    m.addSeparator();
    m.addItem ("Loop starts here", [this, id, t, entry] { data.proc.library.setLoop (id, t, entry.hasLoop() ? entry.loopEnd : juce::jmin (entry.lengthSeconds, t + 8.0)); });
    m.addItem ("Loop ends here", [this, id, t, entry] { data.proc.library.setLoop (id, entry.hasLoop() ? entry.loopStart : juce::jmax (0.0, t - 8.0), t); });
    m.addItem ("Clear loop", entry.hasLoop(), false, [this, id] { data.proc.library.setLoop (id, 0.0, 0.0); data.proc.setParam (ParamIDs::refMode, 0.0f); });
    m.addSeparator();
    m.addItem ("Zoom to fit", [this] { viewStart = 0.0; viewEnd = juce::jmax (1.0, length); repaint(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

void PlaybackPage::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::None;
    if (! wave.contains (e.position) || data.active == nullptr) return;
    const double t = xToTime (e.position.x);
    if (e.mods.isPopupMenu()) { showMenu (t); return; }
    dragCue = cueNear (e.position.x);
    if (dragCue >= 0)               drag = Drag::Cue;
    else if (e.mods.isShiftDown())  { drag = Drag::Loop; dragStartTime = t; }
    else                            drag = Drag::Click;
}

void PlaybackPage::mouseDrag (const juce::MouseEvent& e)
{
    if (data.active == nullptr) return;
    const double t = juce::jlimit (0.0, length, xToTime (e.position.x));
    if (drag == Drag::Cue)
        data.proc.library.setCue (data.active->id, dragCue, t);
    else if (drag == Drag::Loop && e.getDistanceFromDragStart() > 3)
        data.proc.library.setLoop (data.active->id, dragStartTime, t);
}

void PlaybackPage::mouseUp (const juce::MouseEvent& e)
{
    if (drag == Drag::Click && e.getDistanceFromDragStart() < 4)
        locateTo (juce::jlimit (0.0, length, xToTime (e.position.x)));
    drag = Drag::None;
}

void PlaybackPage::mouseMove (const juce::MouseEvent& e)
{
    if (wave.contains (e.position))
        setMouseCursor (cueNear (e.position.x) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::IBeamCursor);
    else
        setMouseCursor (juce::MouseCursor::NormalCursor);
}

void PlaybackPage::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (length <= 0.0) return;
    const double span = viewEnd - viewStart;
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        const double shift = -(double) (std::abs (w.deltaX) > 0.0f ? w.deltaX : w.deltaY) * span * 0.5;
        viewStart = juce::jlimit (0.0, juce::jmax (0.0, length - span), viewStart + shift);
        viewEnd = viewStart + span;
    }
    else
    {
        const double at = xToTime (e.position.x);
        const double newSpan = juce::jlimit (1.0, juce::jmax (1.0, length), span * std::pow (2.0, -(double) w.deltaY * 2.0));
        const double frac = (at - viewStart) / span;
        viewStart = juce::jlimit (0.0, juce::jmax (0.0, length - newSpan), at - frac * newSpan);
        viewEnd = viewStart + newSpan;
    }
    repaint();
}

void PlaybackPage::paint (juce::Graphics& g)
{
    graph::background (g, wave);
    graph::background (g, lane);
    const auto* e = data.active;
    if (e == nullptr)
    {
        graph::message (g, wave, "Drop a reference track in the list to see it here");
        return;
    }

    graph::timeGrid (g, wave, viewStart, viewEnd);
    const bool loopMode = data.looping;

    // Loop region
    if (e->hasLoop())
    {
        auto lr = juce::Rectangle<float>::leftTopRightBottom (timeToX (e->loopStart), wave.getY(), timeToX (e->loopEnd), wave.getBottom())
                      .getIntersection (wave);
        g.setColour (juce::Colours::white.withAlpha (loopMode ? 0.10f : 0.05f));
        g.fillRect (lr);
        g.setColour (juce::Colours::white.withAlpha (loopMode ? 0.8f : 0.35f));
        g.fillRect (timeToX (e->loopStart) - 1.0f, wave.getY(), 2.0f, wave.getHeight());
        g.fillRect (timeToX (e->loopEnd) - 1.0f, wave.getY(), 2.0f, wave.getHeight());
        g.setFont (font (10.5f, true));
        g.drawText (loopMode ? "LOOP" : "loop (off)", juce::Rectangle<float> (timeToX (e->loopStart) + 22.0f, wave.getY() + 2.0f, 80.0f, 14.0f), juce::Justification::centredLeft);
    }

    // Waveform
    const float mid = wave.getCentreY(), half = wave.getHeight() * 0.42f;
    if (e->overview != nullptr && ! e->overview->maximum.empty())
    {
        const auto& o = *e->overview;
        g.setColour (ref.withAlpha (0.75f));
        for (int px = 0; px < (int) wave.getWidth(); ++px)
        {
            const double ta = xToTime (wave.getX() + (float) px), tb = xToTime (wave.getX() + (float) px + 1.0f);
            const auto i0 = (size_t) juce::jlimit<long> (0, (long) o.maximum.size() - 1, (long) (ta / o.bucketSeconds));
            const auto i1 = (size_t) juce::jlimit<long> ((long) i0, (long) o.maximum.size() - 1, (long) (tb / o.bucketSeconds));
            float lo = 0.0f, hi = 0.0f;
            for (size_t i = i0; i <= i1; ++i) { lo = std::min (lo, o.minimum[i]); hi = std::max (hi, o.maximum[i]); }
            g.fillRect (wave.getX() + (float) px, mid - hi * half, 1.0f, juce::jmax (1.0f, (hi - lo) * half));
        }
    }
    else
    {
        graph::message (g, wave, e->status == ReferenceEntry::Status::Ready ? "Loading waveform..." : "Analysing...");
    }

    // Mix peaks from the last playback (Sync mode): an envelope, the maximum over
    // +-400 ms around each point, so drum hits read as a contour instead of spikes
    if (data.view.showMixOnWaveform && ! loopMode)
    {
        juce::Path outline;
        juce::Path area;
        bool open = false;
        float lastX = 0.0f;
        std::vector<juce::Point<float>> lower;
        auto flush = [&]
        {
            if (! open) return;
            for (auto it = lower.rbegin(); it != lower.rend(); ++it) area.lineTo (*it);
            area.closeSubPath();
            lower.clear();
            open = false;
        };
        for (int px = 0; px <= (int) wave.getWidth(); px += 2)
        {
            const double t = data.refToProject (xToTime (wave.getX() + (float) px));
            float pk = std::numeric_limits<float>::quiet_NaN();
            for (int s = TimelineHistory::slotFor (t - 0.4); s <= TimelineHistory::slotFor (t + 0.4); ++s)
            {
                const float v = data.proc.historyMix.read (s, TimelineHistory::Peak);
                if (! std::isnan (v)) pk = std::isnan (pk) ? v : std::max (pk, v);
            }
            if (std::isnan (pk)) { flush(); continue; }
            const float x = wave.getX() + (float) px;
            const float v = juce::jmin (1.0f, pk) * half;
            if (! open) { outline.startNewSubPath (x, mid - v); area.startNewSubPath (x, mid - v); open = true; }
            else { outline.lineTo (x, mid - v); area.lineTo (x, mid - v); }
            lower.push_back ({ x, mid + v });
            lastX = x;
        }
        flush();
        juce::ignoreUnused (lastX);
        g.setColour (mix.withAlpha (0.10f));
        g.fillPath (area);
        g.setColour (mix.withAlpha (0.95f));
        g.strokePath (outline, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved));
        juce::Path mirrored (outline);
        mirrored.applyTransform (juce::AffineTransform::verticalFlip (mid * 2.0f));
        g.strokePath (mirrored, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved));
    }

    // Cues
    for (int i = 0; i < ReferenceEntry::kNumCues; ++i)
    {
        const double c = e->cues[(size_t) i];
        if (c < 0.0 || c < viewStart || c > viewEnd) continue;
        const float x = timeToX (c);
        g.setColour (cueColours[i]);
        g.fillRect (x - 1.0f, wave.getY(), 2.0f, wave.getHeight());
        auto tag = juce::Rectangle<float> (x - 1.0f, wave.getY(), 16.0f, 16.0f);
        g.fillRoundedRectangle (tag, 3.0f);
        g.setColour (juce::Colours::black);
        g.setFont (font (11.0f, true));
        g.drawText (juce::String (i + 1), tag, juce::Justification::centred);
    }

    // Playhead
    if (data.refPos >= viewStart && data.refPos <= viewEnd)
    {
        g.setColour (juce::Colours::white);
        g.fillRect (timeToX (data.refPos) - 1.0f, wave.getY(), 2.0f, wave.getHeight());
    }

    g.setFont (font (11.5f, true));
    g.setColour (textDim);
    g.drawText (e->name + "   " + graph::timeText (data.refPos) + " / " + graph::timeText (e->lengthSeconds)
                    + (loopMode ? "   LOOP" : "   starts at " + juce::String (data.offset, 2) + " s in the project"),
                wave.reduced (10.0f, 8.0f).removeFromTop (14.0f).withTrimmedLeft (e->hasLoop() ? 0.0f : 0.0f), juce::Justification::centredRight);

    // Loudness lane: reference vs mix short-term on the reference timeline
    {
        const auto y = graph::linearY (lane.reduced (0.0f, 6.0f), -30.0f, 0.0f);
        g.setFont (font (10.5f, true));
        g.setColour (textFaint.brighter (0.3f));
        g.drawText ("SHORT-TERM", lane.reduced (8.0f, 4.0f), juce::Justification::topLeft);
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (lane.toNearestInt());
        if (e->shortTermHistory != nullptr)
        {
            const auto& h = *e->shortTermHistory;
            timelineSeries (g, lane, viewStart, viewEnd, [&] (double t)
            {
                const auto i = (long) std::floor (t * 10.0);
                return (i >= 0 && i < (long) h.size()) ? h[(size_t) i] : std::numeric_limits<float>::quiet_NaN();
            }, y, ref, 1.4f, 0.10f);
        }
        if (! loopMode)
            timelineSeries (g, lane, viewStart, viewEnd, [this] (double t)
            {
                return data.proc.historyMix.read (TimelineHistory::slotFor (data.refToProject (t)), TimelineHistory::ShortTerm);
            }, y, mix, 1.4f);
    }

    g.setFont (font (11.0f));
    g.setColour (textFaint.brighter (0.2f));
    g.drawText (juce::String (juce::CharPointer_UTF8 ("Click: jump  \xc2\xb7  drag a cue to move it  \xc2\xb7  Shift-drag: loop region  \xc2\xb7  right-click: menu  \xc2\xb7  wheel: zoom")),
                wave.reduced (10.0f, 22.0f).removeFromBottom (14.0f), juce::Justification::centredLeft);
}

} // namespace lupp
