#pragma once

// Band isolation on any graph with a frequency axis: drag to create, drag edges or
// the middle, scroll to resize, double-click for one octave, Alt-drag to audition.
// Draws the shading and the chip (Solo / Mute / slope / close, range, B vs A).

#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/ViewData.h"

namespace lupp
{

class BandController
{
public:
    struct State { bool on = false; int mode = 0; float lo = 250.0f, hi = 2500.0f; bool steep = true; };

    BandController (ViewData& d, juce::Component& ownerComponent) : data (d), owner (ownerComponent) {}

    State read() const;
    void write (const State&);
    void setOff();

    // Mouse handling; each returns true if it used the event. `graph` is the
    // frequency graph under the mouse (empty if none).
    bool mouseDown (const juce::MouseEvent&, juce::Rectangle<float> graph);
    bool mouseDrag (const juce::MouseEvent&, juce::Rectangle<float> graph);
    bool mouseUp (const juce::MouseEvent&);
    bool mouseDoubleClick (const juce::MouseEvent&, juce::Rectangle<float> graph);
    bool mouseWheel (const juce::MouseEvent&, const juce::MouseWheelDetails&, juce::Rectangle<float> graph);
    void updateCursor (juce::Point<float>, juce::Rectangle<float> graph);

    void draw (juce::Graphics&, juce::Rectangle<float> graph, bool withChip, bool withHint = true);

    bool isDragging() const { return drag != Drag::None; }

private:
    void beginGesture();
    void endGesture();

    ViewData& data;
    juce::Component& owner;

    enum class Drag { None, Create, EdgeLow, EdgeHigh, Move, Audition };
    Drag drag = Drag::None;
    float anchorHz = 1000.0f, offsetLog = 0.0f, widthLog = 1.0f;
    juce::Rectangle<float> dragGraph;
    State beforeAudition;
    bool gestureOpen = false;
    juce::Rectangle<float> chipSolo, chipMute, chipSlope, chipClose;
};

} // namespace lupp
