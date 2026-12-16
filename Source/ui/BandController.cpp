#include "ui/BandController.h"
#include "ui/GraphUtils.h"

namespace lupp
{

using namespace theme;

BandController::State BandController::read() const
{
    auto& p = data.proc.params;
    State b;
    b.on    = p.getRawParameterValue (ParamIDs::bandOn)->load() > 0.5f;
    b.mode  = (int) p.getRawParameterValue (ParamIDs::bandMode)->load();
    b.lo    = p.getRawParameterValue (ParamIDs::bandLow)->load();
    b.hi    = p.getRawParameterValue (ParamIDs::bandHigh)->load();
    b.steep = (int) p.getRawParameterValue (ParamIDs::bandSlope)->load() == 1;
    if (b.hi < b.lo) std::swap (b.lo, b.hi);
    return b;
}

void BandController::write (const State& b)
{
    auto set = [this] (const char* id, float v)
    {
        if (auto* p = data.proc.params.getParameter (id))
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
    owner.repaint();
}

void BandController::beginGesture()
{
    if (gestureOpen) return;
    gestureOpen = true;
    for (auto* id : { ParamIDs::bandOn, ParamIDs::bandMode, ParamIDs::bandLow, ParamIDs::bandHigh, ParamIDs::bandSlope })
        if (auto* p = data.proc.params.getParameter (id)) p->beginChangeGesture();
}

void BandController::endGesture()
{
    if (! gestureOpen) return;
    gestureOpen = false;
    for (auto* id : { ParamIDs::bandOn, ParamIDs::bandMode, ParamIDs::bandLow, ParamIDs::bandHigh, ParamIDs::bandSlope })
        if (auto* p = data.proc.params.getParameter (id)) p->endChangeGesture();
}

void BandController::setOff()
{
    auto b = read();
    if (! b.on) return;
    b.on = false;
    beginGesture();
    write (b);
    endGesture();
}

void BandController::updateCursor (juce::Point<float> p, juce::Rectangle<float> a)
{
    const auto b = read();
    if (chipSolo.contains (p) || chipMute.contains (p) || chipSlope.contains (p) || chipClose.contains (p))
        owner.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    else if (a.isEmpty())
        owner.setMouseCursor (juce::MouseCursor::NormalCursor);
    else if (b.on && (std::abs (p.x - graph::xForFreq (b.lo, a)) < 6.0f || std::abs (p.x - graph::xForFreq (b.hi, a)) < 6.0f))
        owner.setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    else if (b.on && p.x > graph::xForFreq (b.lo, a) && p.x < graph::xForFreq (b.hi, a))
        owner.setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    else
        owner.setMouseCursor (juce::MouseCursor::CrosshairCursor);
}

bool BandController::mouseDown (const juce::MouseEvent& e, juce::Rectangle<float> a)
{
    const auto p = e.position;
    auto b = read();

    if (b.on)
    {
        if (chipSolo.contains (p))  { b.mode = 0; beginGesture(); write (b); endGesture(); return true; }
        if (chipMute.contains (p))  { b.mode = 1; beginGesture(); write (b); endGesture(); return true; }
        if (chipSlope.contains (p)) { b.steep = ! b.steep; beginGesture(); write (b); endGesture(); return true; }
        if (chipClose.contains (p)) { setOff(); return true; }
    }

    if (a.isEmpty() || e.mods.isPopupMenu())
        return false;

    dragGraph = a;
    const float hz = graph::freqForX (p.x, a);
    beginGesture();

    if (e.mods.isAltDown())
    {
        beforeAudition = b;
        drag = Drag::Audition;
        widthLog = b.on ? std::log2 (b.hi / b.lo) : 1.0f;
        write ({ true, 0, hz / std::pow (2.0f, widthLog * 0.5f), hz * std::pow (2.0f, widthLog * 0.5f), b.steep });
        return true;
    }

    const float xLo = graph::xForFreq (b.lo, a), xHi = graph::xForFreq (b.hi, a);
    if (b.on && std::abs (p.x - xLo) < 6.0f)      drag = Drag::EdgeLow;
    else if (b.on && std::abs (p.x - xHi) < 6.0f) drag = Drag::EdgeHigh;
    else if (b.on && p.x > xLo && p.x < xHi)
    {
        drag = Drag::Move;
        offsetLog = std::log2 (hz / b.lo);
        widthLog = std::log2 (b.hi / b.lo);
    }
    else
    {
        drag = Drag::Create;
        anchorHz = hz;
    }
    return true;
}

bool BandController::mouseDrag (const juce::MouseEvent& e, juce::Rectangle<float>)
{
    if (drag == Drag::None)
        return false;

    const auto a = dragGraph;
    const float hz = graph::freqForX (e.position.x, a);
    auto b = read();

    switch (drag)
    {
        case Drag::None: return false;
        case Drag::Create:
            if (e.getDistanceFromDragStart() < 4) return true;
            b.on = true;
            b.lo = juce::jmin (anchorHz, hz);
            b.hi = juce::jmax (anchorHz, hz);
            break;
        case Drag::EdgeLow:  b.lo = juce::jmin (hz, b.hi / 1.12f); break;
        case Drag::EdgeHigh: b.hi = juce::jmax (hz, b.lo * 1.12f); break;
        case Drag::Move:
        {
            float lo = hz / std::pow (2.0f, offsetLog);
            lo = juce::jlimit (20.0f, 20000.0f / std::pow (2.0f, widthLog), lo);
            b.lo = lo;
            b.hi = lo * std::pow (2.0f, widthLog);
            break;
        }
        case Drag::Audition:
            b.on = true; b.mode = 0;
            b.lo = hz / std::pow (2.0f, widthLog * 0.5f);
            b.hi = hz * std::pow (2.0f, widthLog * 0.5f);
            break;
    }
    write (b);
    return true;
}

bool BandController::mouseUp (const juce::MouseEvent&)
{
    if (drag == Drag::None)
        return false;
    if (drag == Drag::Audition)
        write (beforeAudition);
    drag = Drag::None;
    endGesture();
    return true;
}

bool BandController::mouseDoubleClick (const juce::MouseEvent& e, juce::Rectangle<float> a)
{
    if (a.isEmpty()) return false;
    const float hz = graph::freqForX (e.position.x, a);
    auto b = read();
    b.on = true;
    b.lo = hz / std::sqrt (2.0f);   // one octave around the click
    b.hi = hz * std::sqrt (2.0f);
    beginGesture();
    write (b);
    endGesture();
    return true;
}

bool BandController::mouseWheel (const juce::MouseEvent&, const juce::MouseWheelDetails& w, juce::Rectangle<float> a)
{
    auto b = read();
    if (! b.on || a.isEmpty()) return false;

    const float centre = std::sqrt (b.lo * b.hi);
    float width = std::log2 (b.hi / b.lo);
    width = juce::jlimit (1.0f / 6.0f, 9.0f, width * std::pow (2.0f, -w.deltaY * 1.5f));
    b.lo = centre / std::pow (2.0f, width * 0.5f);
    b.hi = centre * std::pow (2.0f, width * 0.5f);
    beginGesture();
    write (b);
    endGesture();
    return true;
}

void BandController::draw (juce::Graphics& g, juce::Rectangle<float> a, bool withChip, bool withHint)
{
    const auto b = read();
    if (withChip) chipSolo = chipMute = chipSlope = chipClose = {};

    if (! b.on)
    {
        if (withChip && withHint)
        {
            g.setFont (font (11.0f));
            g.setColour (textFaint.brighter (0.2f));
            g.drawText (juce::String (juce::CharPointer_UTF8 ("Drag to isolate a band  \xc2\xb7  double-click for one octave  \xc2\xb7  Alt-drag to audition")),
                        a.reduced (10.0f, 22.0f).removeFromBottom (14.0f), juce::Justification::centredLeft);
        }
        return;
    }

    const float xLo = graph::xForFreq (b.lo, a), xHi = graph::xForFreq (b.hi, a);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    if (b.mode == 0)
    {
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (a.getX(), a.getY(), xLo, a.getBottom()));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xHi, a.getY(), a.getRight(), a.getBottom()));
    }
    else
    {
        auto muted = juce::Rectangle<float>::leftTopRightBottom (xLo, a.getY(), xHi, a.getBottom());
        g.fillRect (muted);
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (muted.toNearestInt());
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        for (float x = muted.getX() - muted.getHeight(); x < muted.getRight(); x += 10.0f)
            g.drawLine (x, muted.getBottom(), x + muted.getHeight(), muted.getY(), 1.0f);
    }

    g.setColour (juce::Colours::white.withAlpha (0.7f));
    g.fillRect (xLo - 1.0f, a.getY(), 2.0f, a.getHeight());
    g.fillRect (xHi - 1.0f, a.getY(), 2.0f, a.getHeight());

    if (! withChip) return;

    juce::String label = graph::freqText (b.lo) + juce::String (juce::CharPointer_UTF8 (" \xe2\x80\x93 ")) + graph::freqText (b.hi);
    if (const auto diff = data.bandDifferenceDb (b.lo, b.hi))
        label << "    B vs A  " << (*diff > 0 ? "+" : "") << juce::String (*diff, 1) << " dB";

    const auto chipFont = font (12.0f, true);
    const float textW = juce::GlyphArrangement::getStringWidth (chipFont, label) + 16.0f;
    const float chipW = textW + 52.0f * 3.0f + 26.0f + 10.0f;
    const float centre = juce::jlimit (a.getX() + chipW * 0.5f + 6.0f, a.getRight() - chipW * 0.5f - 6.0f, (xLo + xHi) * 0.5f);
    auto chip = juce::Rectangle<float> (centre - chipW * 0.5f, a.getY() + 8.0f, chipW, 26.0f);

    g.setColour (panel.withAlpha (0.96f));
    g.fillRoundedRectangle (chip, radius);
    g.setColour (outline.brighter (0.2f));
    g.drawRoundedRectangle (chip, radius, 1.0f);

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
    button (chipSolo, "SOLO", b.mode == 0, juce::Colour (0xfff2c14e));
    button (chipMute, "MUTE", b.mode == 1, bad);
    button (chipSlope, b.steep ? "48 dB" : "24 dB", false, text);

    g.setColour (textDim);
    const auto cx = chipClose.reduced (6.0f);
    g.drawLine (cx.getX(), cx.getY(), cx.getRight(), cx.getBottom(), 1.5f);
    g.drawLine (cx.getRight(), cx.getY(), cx.getX(), cx.getBottom(), 1.5f);

    g.setFont (chipFont);
    g.setColour (text);
    g.drawText (label, inner, juce::Justification::centred);
}

} // namespace lupp
