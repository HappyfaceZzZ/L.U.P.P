#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <optional>
#include "ui/ViewData.h"
#include "ui/BandController.h"

namespace lupp
{

// Spectrum page: Pro-Q style curves, overlay/split, live/average, corridor, band isolation
class AnalyserPanel : public juce::Component
{
public:
    explicit AnalyserPanel (ViewData&);

    void update();   // call after ViewData::refresh()
    void setBandOff() { band.setOff(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    struct Curve
    {
        Grid db {};
        juce::Colour colour;
        juce::String name;
        bool isActiveRef = false;
    };

    void applyViewSettings();
    Grid prepare (const Grid& g, float offsetDb) const;
    void drawGraph (juce::Graphics&, juce::Rectangle<float> area, bool showMix, bool showRefs, const juce::String& title);
    void drawDifference (juce::Graphics&, const Grid& a, const Grid& b, juce::Rectangle<float> area,
                         const std::function<float (float)>& yOf);
    void drawDifferenceGraph (juce::Graphics&, juce::Rectangle<float> area);
    void updateDbWindow();
    float yForDiff (float db, juce::Rectangle<float> a) const;
    void drawLegend (juce::Graphics&, juce::Rectangle<float> area, bool showMix, bool showRefs);
    void drawHover (juce::Graphics&, juce::Rectangle<float> area, bool showMix, bool showRefs);
    juce::Rectangle<float> graphAt (juce::Point<float>) const;
    float yForDb (float db, juce::Rectangle<float> a) const;

    ViewData& data;
    BandController band;

    juce::TextButton overlayButton { "Overlay" }, splitButton { "Split" }, differenceButton { "Difference" };
    juce::TextButton averageButton { "Average" }, liveButton { "Live" };
    juce::TextButton corridorButton { "Corridor" }, levelButton { "Level match" };
    juce::TextButton snapshotButton { "Snapshot" }, clearSnapshotsButton { "Clear" };
    std::vector<std::pair<Grid, juce::String>> snapshotCurves;
    juce::ComboBox tiltBox, smoothBox, speedBox, rangeBox;

    std::optional<Curve> mixCurve;
    std::vector<Curve> refCurves;      // active first, then extras
    bool hasCorridor = false;
    int corridorCount = 0;
    Grid corridorMean {}, corridorSpread {};
    juce::String hint;

    juce::Rectangle<float> graphA, graphB;   // graphB is empty in overlay mode
    std::optional<juce::Point<float>> hover;

    // Visible dB window of the spectrum. 60 dB is fixed; the zoomed ranges follow the loudest curve.
    static constexpr float kDbTop = -18.0f, kDbBottom = -78.0f;
    float dbTop = kDbTop, dbBottom = kDbBottom;
    int dbWindowRange = 0;
};

} // namespace lupp
