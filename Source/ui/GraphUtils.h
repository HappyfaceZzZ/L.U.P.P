#pragma once

// Drawing helpers shared by all analysis pages: logarithmic frequency axis,
// value axes, curves, timeline grid.

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "dsp/SpectrumCore.h"
#include "ui/Theme.h"

namespace lupp::graph
{

inline float xForFreq (float hz, juce::Rectangle<float> a)
{
    return a.getX() + a.getWidth() * std::log (hz / SpectrumCore::kMinHz) / std::log (SpectrumCore::kMaxHz / SpectrumCore::kMinHz);
}

inline float freqForX (float x, juce::Rectangle<float> a)
{
    const float t = juce::jlimit (0.0f, 1.0f, (x - a.getX()) / a.getWidth());
    return SpectrumCore::kMinHz * std::pow (SpectrumCore::kMaxHz / SpectrumCore::kMinHz, t);
}

inline float valueAt (const Grid& g, float hz)
{
    const float pos = (float) (kSpectrumGridSize - 1) * std::log (hz / SpectrumCore::kMinHz) / std::log (SpectrumCore::kMaxHz / SpectrumCore::kMinHz);
    const int i = juce::jlimit (0, kSpectrumGridSize - 2, (int) std::floor (pos));
    const float f = juce::jlimit (0.0f, 1.0f, pos - (float) i);
    return g[(size_t) i] * (1.0f - f) + g[(size_t) i + 1] * f;
}

inline juce::String freqText (float hz)
{
    return hz >= 1000.0f ? juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz"
                         : juce::String ((int) std::lround (hz)) + " Hz";
}

inline juce::String noteName (float hz)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int midi = (int) std::lround (69.0 + 12.0 * std::log2 (hz / 440.0));
    return juce::String (names[(midi % 12 + 12) % 12]) + juce::String (midi / 12 - 1);
}

inline juce::String timeText (double seconds)
{
    const int s = (int) std::floor (std::max (0.0, seconds));
    return juce::String::formatted ("%d:%02d", s / 60, s % 60);
}

// Fractional-octave smoothing (the grid is uniform in log frequency)
inline Grid smooth (const Grid& g, float octaves)
{
    const float pointsPerOctave = (float) (kSpectrumGridSize - 1) / std::log2 (SpectrumCore::kMaxHz / SpectrumCore::kMinHz);
    const int half = juce::jmax (0, (int) std::lround (octaves * pointsPerOctave * 0.5f));
    if (half == 0) return g;
    Grid out {};
    for (int i = 0; i < kSpectrumGridSize; ++i)
    {
        float sum = 0.0f; int n = 0;
        for (int k = std::max (0, i - half); k <= std::min (kSpectrumGridSize - 1, i + half); ++k) { sum += g[(size_t) k]; ++n; }
        out[(size_t) i] = sum / (float) n;
    }
    return out;
}

using YMap = std::function<float (float value)>;

// Linear value axis: value range [lo, hi] onto the rectangle
inline YMap linearY (juce::Rectangle<float> a, float lo, float hi)
{
    return [a, lo, hi] (float v) { return a.getBottom() - a.getHeight() * juce::jlimit (-0.05f, 1.05f, (v - lo) / (hi - lo)); };
}

inline void background (juce::Graphics& g, juce::Rectangle<float> a)
{
    g.setColour (theme::background);
    g.fillRoundedRectangle (a, theme::radius);
}

inline void freqGrid (juce::Graphics& g, juce::Rectangle<float> a, bool labels = true)
{
    for (float decade : { 10.0f, 100.0f, 1000.0f, 10000.0f })
        for (int m = 1; m <= 9; ++m)
        {
            const float f = decade * (float) m;
            if (f < SpectrumCore::kMinHz || f > SpectrumCore::kMaxHz) continue;
            g.setColour (theme::text.withAlpha (m == 1 ? 0.09f : 0.035f));
            g.drawVerticalLine ((int) xForFreq (f, a), a.getY(), a.getBottom());
        }
    if (! labels) return;
    g.setFont (theme::mono (10.0f));
    g.setColour (theme::textFaint.brighter (0.3f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xForFreq (f, a);
        const auto label = f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f);
        g.drawText (label, juce::Rectangle<float> (x + 3.0f, a.getBottom() - 16.0f, 40.0f, 14.0f), juce::Justification::centredLeft);
    }
}

// Horizontal reference lines with labels at the right edge
inline void valueLines (juce::Graphics& g, juce::Rectangle<float> a, const YMap& y,
                        const std::vector<std::pair<float, juce::String>>& lines, float emphasise = std::numeric_limits<float>::quiet_NaN())
{
    g.setFont (theme::mono (10.0f));
    for (auto& [v, label] : lines)
    {
        const float yy = y (v);
        const bool strong = ! std::isnan (emphasise) && std::abs (v - emphasise) < 1.0e-4f;
        g.setColour (theme::text.withAlpha (strong ? 0.16f : 0.045f));
        g.drawHorizontalLine ((int) yy, a.getX(), a.getRight());
        g.setColour (theme::textFaint.brighter (0.3f));
        g.drawText (label, juce::Rectangle<float> (a.getRight() - 40.0f, yy - 7.0f, 36.0f, 14.0f), juce::Justification::centredRight);
    }
}

inline void valueLines (juce::Graphics& g, juce::Rectangle<float> a, const YMap& y,
                        std::initializer_list<std::pair<float, const char*>> lines, float emphasise = std::numeric_limits<float>::quiet_NaN())
{
    std::vector<std::pair<float, juce::String>> v;
    for (auto& [value, label] : lines) v.push_back ({ value, juce::String (label) });
    valueLines (g, a, y, v, emphasise);
}

inline juce::Path curvePath (const Grid& values, juce::Rectangle<float> a, const YMap& y)
{
    juce::Path p;
    for (int i = 0; i < kSpectrumGridSize; ++i)
    {
        const float x = xForFreq (SpectrumCore::gridFrequency (i), a);
        const float yy = y (values[(size_t) i]);
        if (i == 0) p.startNewSubPath (x, yy); else p.lineTo (x, yy);
    }
    return p;
}

// Curve with an optional gradient fill down to `fillTo` (a y coordinate)
inline void curve (juce::Graphics& g, const Grid& values, juce::Rectangle<float> a, const YMap& y, juce::Colour c,
                   float lineWidth, float fillAlpha = 0.0f, float fillTo = std::numeric_limits<float>::quiet_NaN())
{
    auto line = curvePath (values, a, y);
    if (fillAlpha > 0.0f)
    {
        const float base = std::isnan (fillTo) ? a.getBottom() : fillTo;
        juce::Path fill (line);
        fill.lineTo (a.getRight(), base);
        fill.lineTo (a.getX(), base);
        fill.closeSubPath();
        g.setColour (c.withAlpha (fillAlpha * 0.55f));   // flat fill, no gradients
        g.fillPath (fill);
    }
    g.setColour (c);
    g.strokePath (line, juce::PathStrokeType (lineWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

inline void dashed (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width = 1.2f)
{
    juce::Path d;
    const float dashes[] = { 5.0f, 4.0f };
    juce::PathStrokeType (width).createDashedStroke (d, p, dashes, 2);
    g.setColour (c);
    g.fillPath (d);
}

// Timeline grid for [t0, t1] seconds with labels at the bottom
inline void timeGrid (juce::Graphics& g, juce::Rectangle<float> a, double t0, double t1)
{
    const double span = std::max (1.0, t1 - t0);
    double step = 1.0;
    for (double s : { 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0, 300.0, 600.0 })
        if (span / s <= 12.0) { step = s; break; }
    g.setFont (theme::mono (10.0f));
    for (double t = std::ceil (t0 / step) * step; t <= t1; t += step)
    {
        const float x = a.getX() + a.getWidth() * (float) ((t - t0) / span);
        g.setColour (theme::text.withAlpha (0.05f));
        g.drawVerticalLine ((int) x, a.getY(), a.getBottom());
        g.setColour (theme::textFaint.brighter (0.3f));
        g.drawText (timeText (t), juce::Rectangle<float> (x + 3.0f, a.getBottom() - 16.0f, 44.0f, 14.0f), juce::Justification::centredLeft);
    }
}

inline void title (juce::Graphics& g, juce::Rectangle<float> a, const juce::String& text)
{
    const auto f = theme::spaced (10.5f);
    auto line = a.reduced (10.0f, 8.0f).removeFromTop (14.0f);
    const float w = juce::jmin (line.getWidth(), theme::textWidth (f, text) + 12.0f);
    g.setColour (theme::background.withAlpha (0.82f));
    g.fillRect (line.withWidth (w).expanded (4.0f, 2.0f));
    g.setFont (f);
    g.setColour (theme::textDim);
    g.drawText (text, line, juce::Justification::centredLeft);
}

inline void message (juce::Graphics& g, juce::Rectangle<float> a, const juce::String& text)
{
    g.setFont (theme::font (13.0f));
    g.setColour (theme::textDim);
    g.drawFittedText (text, a.toNearestInt().reduced (20), juce::Justification::centred, 3);
}

} // namespace lupp::graph
