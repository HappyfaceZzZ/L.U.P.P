#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <optional>
#include "PluginProcessor.h"
#include "ui/Theme.h"

namespace lupp
{

// View options for the analyser, stored as properties on the plugin state so they
// are saved with the project.
struct ViewSettings
{
    bool split = false;        // false = overlay
    bool live = false;         // false = long-term average
    float tilt = 4.5f;         // dB/octave around 1 kHz
    int smoothing = 1;         // 0 = 1/12 oct, 1 = 1/6 oct, 2 = 1/3 oct
    bool corridor = false;
    bool levelMatch = true;    // normalise every curve to the same loudness
    int speed = 1;             // live response: 0 fast, 1 medium, 2 slow

    static ViewSettings load (const juce::ValueTree& state);
    void save (juce::ValueTree& state) const;
    float liveSeconds() const  { return speed == 0 ? 0.08f : speed == 1 ? 0.3f : 1.2f; }
    float smoothingOctaves() const { return smoothing == 0 ? 1.0f / 12.0f : smoothing == 1 ? 1.0f / 6.0f : 1.0f / 3.0f; }
};

// Colours of the reference curves: active = magenta, up to three more visible ones
std::map<int, juce::Colour> assignCurveColours (const std::vector<ReferenceEntry>& entries, int activeId);

class AnalyserPanel : public juce::Component
{
public:
    explicit AnalyserPanel (LuppProcessor&);

    void update();   // pull new data from the processor (call from a timer)

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    // Band isolation, also used by the editor's keyboard shortcuts
    void setBandOff();

private:
    using Grid = SpectrumCore::Grid;

    struct Curve
    {
        Grid db {};
        juce::Colour colour;
        juce::String name;
        bool isMix = false, isActiveRef = false;
    };

    void applyViewSettings();
    void prepareCurve (Grid& g, float offsetDb) const;
    void drawGraph (juce::Graphics&, juce::Rectangle<float> area, bool showMix, bool showRefs, const juce::String& title);
    void drawGrid (juce::Graphics&, juce::Rectangle<float> area);
    juce::Path makeLine (const Grid&, juce::Rectangle<float> area) const;
    void drawFilled (juce::Graphics&, const Grid&, juce::Rectangle<float> area, juce::Colour, float fillAlpha, float lineWidth);
    void drawDifference (juce::Graphics&, const Grid& a, const Grid& b, juce::Rectangle<float> area);
    void drawLegend (juce::Graphics&, juce::Rectangle<float> area, bool showMix, bool showRefs);
    void drawHover (juce::Graphics&, juce::Rectangle<float> area, bool showMix, bool showRefs);

    float xForFreq (float hz, juce::Rectangle<float> area) const;
    float freqForX (float x, juce::Rectangle<float> area) const;
    float yForDb (float db, juce::Rectangle<float> area) const;
    static float valueAt (const Grid&, float hz);

    // --- band isolation ---
    struct BandState { bool on = false; int mode = 0; float lo = 250.0f, hi = 2500.0f; bool steep = true; };
    BandState readBand() const;
    void writeBand (const BandState&);
    void beginBandGesture();
    void endBandGesture();
    juce::Rectangle<float> graphAt (juce::Point<float>) const;
    void drawBand (juce::Graphics&, juce::Rectangle<float> area, bool withChip);
    void updateCursor (juce::Point<float>);

    enum class Drag { None, Create, EdgeLow, EdgeHigh, Move, Audition };
    Drag drag = Drag::None;
    float dragAnchorHz = 1000.0f, dragOffsetLog = 0.0f, dragWidthLog = 1.0f;
    BandState beforeAudition;
    bool gestureOpen = false;
    juce::Rectangle<float> chipSolo, chipMute, chipSlope, chipClose;
    std::optional<float> bandDiffDb;     // B vs A inside the band (long-term or live, level matched)
    Grid rawMix {}, rawRef {};
    bool hasRawMix = false, hasRawRef = false;

    LuppProcessor& proc;
    ViewSettings view;

    // toolbar
    juce::TextButton overlayButton { "Overlay" }, splitButton { "Split" };
    juce::TextButton averageButton { "Average" }, liveButton { "Live" };
    juce::TextButton corridorButton { "Corridor" }, levelButton { "Level match" };
    juce::ComboBox tiltBox, smoothBox, speedBox;
    juce::Label tiltLabel, smoothLabel, speedLabel;

    // data for this frame
    std::optional<Curve> mixCurve;
    std::vector<Curve> refCurves;      // active first, then extras
    bool hasCorridor = false;
    int corridorCount = 0;
    Grid corridorMean {}, corridorSpread {};
    juce::String hint;

    juce::Rectangle<float> graphA, graphB;   // graphB is empty in overlay mode
    std::optional<juce::Point<float>> hover;

    static constexpr float kDbTop = -18.0f, kDbBottom = -78.0f;
};

} // namespace lupp
