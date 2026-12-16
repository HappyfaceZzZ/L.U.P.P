#pragma once

// Tab bar and the analysis pages besides Spectrum (AnalyserPanel):
// Playback, Correlation, Stereo Image, Dynamics, Loudness.

#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>
#include "ui/ViewData.h"
#include "ui/BandController.h"
#include "dsp/CompareModel.h"

namespace lupp
{

class PageTabs : public juce::Component
{
public:
    explicit PageTabs (ViewData& d) : data (d) {}
    std::function<void (int)> onPageChange;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverTab = -1; repaint(); }
    static const char* name (int page);
private:
    juce::Rectangle<float> tabBounds (int i) const;
    void drawIcon (juce::Graphics&, int page, juce::Rectangle<float>, juce::Colour);
    ViewData& data;
    int hoverTab = -1;
};

// Base for pages: toolbar helpers, Average/Live and smoothing controls
class Page : public juce::Component
{
public:
    explicit Page (ViewData& d) : data (d) {}
    virtual void update() { repaint(); }

protected:
    void addSourceControls();                       // Average | Live + smoothing
    void layoutSourceControls (juce::Rectangle<int>& bar);
    void syncSourceControls();
    static void styleToggle (juce::TextButton&);

    ViewData& data;
    juce::TextButton averageButton { "Average" }, liveButton { "Live" };
    juce::ComboBox smoothBox;
};

// Page with one or more frequency graphs that support band isolation and hover
class FrequencyPage : public Page
{
public:
    explicit FrequencyPage (ViewData& d) : Page (d), band (d, *this) {}

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

protected:
    struct Line { juce::String text; juce::Colour colour; };
    virtual std::vector<Line> hoverLines (juce::Rectangle<float> graph, float hz) = 0;
    void drawHover (juce::Graphics&, juce::Rectangle<float> graph);
    juce::Rectangle<float> graphAt (juce::Point<float>) const;

    // Curves of a profile field for mix, active reference and extra visible references
    struct Series { Grid values {}; juce::Colour colour; juce::String name; bool isMix = false, isActive = false; };
    std::vector<Series> collect (const Grid& (*field) (const Profile&), bool smoothIt = true) const;

    BandController band;
    std::vector<juce::Rectangle<float>> freqGraphs;
    std::optional<juce::Point<float>> hover;
};

class CorrelationPage : public FrequencyPage
{
public:
    explicit CorrelationPage (ViewData&);
    void paint (juce::Graphics&) override;
    void resized() override;
protected:
    std::vector<Line> hoverLines (juce::Rectangle<float>, float hz) override;
private:
    juce::Rectangle<float> graphArea, side;
};

class StereoPage : public FrequencyPage
{
public:
    explicit StereoPage (ViewData&);
    void paint (juce::Graphics&) override;
    void resized() override;
protected:
    std::vector<Line> hoverLines (juce::Rectangle<float>, float hz) override;
private:
    void drawScope (juce::Graphics&, juce::Rectangle<float>);
    juce::TextButton widthButton { "Width" }, midSideButton { "Mid / Side" };
    juce::Rectangle<float> panGraph, lowerGraph, side;
};

class DynamicsPage : public FrequencyPage
{
public:
    explicit DynamicsPage (ViewData&);
    void paint (juce::Graphics&) override;
    void resized() override;
protected:
    std::vector<Line> hoverLines (juce::Rectangle<float>, float hz) override;
private:
    juce::Rectangle<float> timeline, bandGraph, side;
};

class ComparePage : public Page
{
public:
    explicit ComparePage (ViewData&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update() override;
private:
    juce::TextButton refButton { "Reference" }, corridorButton { "Corridor" };
    juce::Rectangle<float> grid, bottom;
    Comparison result;
    std::vector<Suggestion> suggestions;
    juce::String targetName, message;
};

class LoudnessPage : public Page
{
public:
    explicit LoudnessPage (ViewData&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    juce::TextButton clearButton { "Clear history" };
    juce::Rectangle<float> timeline, stats, streaming;
    std::vector<std::pair<juce::Rectangle<float>, int>> streamRows;   // row bounds -> choice index
};

class PlaybackPage : public Page
{
public:
    explicit PlaybackPage (ViewData&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    double xToTime (float x) const;
    float timeToX (double t) const;
    void cueClicked (int index, const juce::ModifierKeys&);
    void locateTo (double refSeconds);
    void showMenu (double refSeconds);
    int cueNear (float x) const;

    juce::TextButton syncButton { "Sync" }, loopButton { "Loop" };
    juce::OwnedArray<juce::TextButton> cueButtons;
    juce::TextButton loopFromCuesButton { "Loop 1-2" }, clearLoopButton { "Clear loop" }, mixButton { "Mix overlay" };

    juce::Rectangle<float> wave, lane, ruler;
    double viewStart = 0.0, viewEnd = 1.0, length = 0.0;
    int lastActiveId = -1;

    enum class Drag { None, Click, Cue, Loop };
    Drag drag = Drag::None;
    int dragCue = -1;
    double dragStartTime = 0.0;
};

} // namespace lupp
