#pragma once

// L.U.P.P "hi-fi" look: a light aluminium body with black screens, in the spirit of
// Scandinavian hi-fi and Teenage Engineering. Flat surfaces, hairlines, small radii,
// one accent colour. Fonts are embedded (Inter + JetBrains Mono) so it looks the
// same on every machine.

#include <juce_gui_basics/juce_gui_basics.h>
#include "LuppFonts.h"

namespace lupp::theme
{
    // --- Screens (graphs, meters, lists): dark ---------------------------------
    inline const juce::Colour background { 0xff141513 };   // screen fill
    inline const juce::Colour panel      { 0xff1a1b19 };
    inline const juce::Colour panelHi    { 0xff262825 };
    inline const juce::Colour outline    { 0xff30322e };
    inline const juce::Colour text       { 0xffedeae3 };
    inline const juce::Colour textDim    { 0xff9a968d };
    inline const juce::Colour textFaint  { 0xff5b5953 };

    // --- Body (the "aluminium" around the screens): light ---------------------
    inline const juce::Colour body       { 0xffdad8d2 };
    inline const juce::Colour bodyHi     { 0xffe7e5e0 };   // raised key
    inline const juce::Colour bodyLo     { 0xffcac7c0 };   // recessed
    inline const juce::Colour bodyLine   { 0xffb6b2aa };
    inline const juce::Colour ink        { 0xff1e1e1c };
    inline const juce::Colour inkDim     { 0xff6b675f };

    // --- Signal colours ----------------------------------------------------------
    inline const juce::Colour mix        { 0xff9fe3c8 };   // A  mint
    inline const juce::Colour ref        { 0xffff5a1f };   // B  accent orange (also the brand colour)
    inline const juce::Colour accent     { 0xffff5a1f };
    inline const juce::Colour good       { 0xff8bd17c };
    inline const juce::Colour warn       { 0xfff2c14e };
    inline const juce::Colour bad        { 0xffe5484d };

    inline constexpr float radius = 4.0f;

    // --- Fonts ---------------------------------------------------------------------
    inline juce::Typeface::Ptr typeface (int which)
    {
        static juce::Typeface::Ptr faces[] = {
            juce::Typeface::createSystemTypefaceFor (LuppFonts::InterRegular_otf, (size_t) LuppFonts::InterRegular_otfSize),
            juce::Typeface::createSystemTypefaceFor (LuppFonts::InterSemiBold_otf, (size_t) LuppFonts::InterSemiBold_otfSize),
            juce::Typeface::createSystemTypefaceFor (LuppFonts::JetBrainsMonoRegular_ttf, (size_t) LuppFonts::JetBrainsMonoRegular_ttfSize),
            juce::Typeface::createSystemTypefaceFor (LuppFonts::JetBrainsMonoBold_ttf, (size_t) LuppFonts::JetBrainsMonoBold_ttfSize),
            juce::Typeface::createSystemTypefaceFor (LuppFonts::InterMedium_otf, (size_t) LuppFonts::InterMedium_otfSize),
        };
        return faces[juce::jlimit (0, 4, which)];
    }

    inline juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions().withTypeface (typeface (bold ? 1 : 0)).withHeight (size));
    }

    inline juce::Font medium (float size)
    {
        return juce::Font (juce::FontOptions().withTypeface (typeface (4)).withHeight (size));
    }

    inline juce::Font mono (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions().withTypeface (typeface (bold ? 3 : 2)).withHeight (size));
    }

    // Letter-spaced capitals for labels on the body, like printing on a hi-fi front panel
    inline juce::Font spaced (float size, bool bold = true)
    {
        return juce::Font (juce::FontOptions().withTypeface (typeface (bold ? 1 : 0)).withHeight (size).withKerningFactor (0.12f));
    }

    inline juce::String formatLufs (float v, int decimals = 1)
    {
        return v <= -69.95f || std::isnan (v) ? juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93\xe2\x80\x93"))
                                              : juce::String (v, decimals);
    }

    inline juce::String formatDb (float v)
    {
        if (std::abs (v) < 0.05f) return "0.0 dB";
        return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB";
    }

    inline juce::String formatTime (double seconds)
    {
        const int s = (int) std::floor (std::max (0.0, seconds));
        return juce::String::formatted ("%d:%02d", s / 60, s % 60);
    }

    // A flat key cap on the body: light when off, ink when on
    inline void drawKey (juce::Graphics& g, juce::Rectangle<float> r, bool on, bool highlighted, bool down)
    {
        r = r.reduced (0.5f);
        auto fill = on ? ink : bodyHi;
        if (highlighted) fill = on ? ink.brighter (0.15f) : fill.brighter (0.25f);
        if (down)        fill = on ? ink.brighter (0.25f) : bodyLo;
        g.setColour (fill);
        g.fillRoundedRectangle (r, radius);
        if (! on)
        {
            g.setColour (bodyLine);
            g.drawRoundedRectangle (r, radius, 1.0f);
            g.setColour (bodyLine.withAlpha (0.8f));          // a hint of a key edge
            g.fillRect (r.getX() + radius, r.getBottom() - 1.0f, r.getWidth() - 2.0f * radius, 1.0f);
        }
    }

    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel()
        {
            setColour (juce::ResizableWindow::backgroundColourId, body);
            setColour (juce::TextButton::buttonColourId, bodyHi);
            setColour (juce::TextButton::buttonOnColourId, ink);
            setColour (juce::TextButton::textColourOffId, ink);
            setColour (juce::TextButton::textColourOnId, text);
            setColour (juce::ComboBox::backgroundColourId, bodyHi);
            setColour (juce::ComboBox::outlineColourId, bodyLine);
            setColour (juce::ComboBox::textColourId, ink);
            setColour (juce::ComboBox::arrowColourId, inkDim);
            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, panelHi);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::highlightedTextColourId, text);
            setColour (juce::Slider::backgroundColourId, bodyLo);
            setColour (juce::Slider::trackColourId, bodyLine);
            setColour (juce::Slider::thumbColourId, ink);
            setColour (juce::Slider::textBoxTextColourId, ink);
            setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::Label::textColourId, ink);
            setColour (juce::TextEditor::textColourId, ink);
            setColour (juce::TextEditor::backgroundColourId, bodyHi);
            setColour (juce::TooltipWindow::backgroundColourId, panel);
            setColour (juce::TooltipWindow::textColourId, text);
            setColour (juce::TooltipWindow::outlineColourId, outline);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                   bool highlighted, bool down) override
        {
            // A button can override its key colour (cue buttons do); otherwise it is a key cap
            const auto custom = b.findColour (juce::TextButton::buttonColourId);
            if (! b.getToggleState() && custom != bodyHi)
            {
                auto r = b.getLocalBounds().toFloat().reduced (0.5f);
                g.setColour (highlighted ? custom.brighter (0.1f) : custom);
                g.fillRoundedRectangle (r, radius);
                g.setColour (bodyLine);
                g.drawRoundedRectangle (r, radius, 1.0f);
                return;
            }
            drawKey (g, b.getLocalBounds().toFloat(), b.getToggleState(), highlighted && b.isEnabled(), down);
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            g.setFont (getTextButtonFont (b, b.getHeight()));
            auto c = b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
            if (! b.isEnabled()) c = c.withAlpha (0.35f);
            g.setColour (c);
            g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 2), juce::Justification::centred, 1);
        }

        juce::Font getTextButtonFont (juce::TextButton&, int height) override
        {
            return medium (juce::jmin (12.5f, (float) height * 0.46f));
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override       { return medium (12.5f); }
        juce::Font getPopupMenuFont() override                      { return font (13.5f); }
        juce::Font getLabelFont (juce::Label&) override             { return font (12.5f); }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float minPos, float maxPos,
                               juce::Slider::SliderStyle style, juce::Slider& s) override
        {
            if (style != juce::Slider::LinearBar)
            {
                LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, style, s);
                return;
            }
            auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (0.5f);
            g.setColour (bodyLo);
            g.fillRoundedRectangle (r, radius);
            // bipolar ranges fill from zero, others from the left
            const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
            const float from = bipolar ? (float) s.getPositionOfValue (0.0) : r.getX();
            // value shown as a thin strip along the bottom edge, like a level indicator on a front panel
            auto strip = r.reduced (radius, 0.0f).removeFromBottom (3.0f).translated (0.0f, -2.0f);
            g.setColour (bodyLine);
            g.fillRect (strip);
            g.setColour (s.isEnabled() ? ink : inkDim);
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (from, sliderPos), strip.getY(),
                                                                    juce::jmax (from, sliderPos) + 1.0f, strip.getBottom()));
            g.setColour (bodyLine);
            g.drawRoundedRectangle (r, radius, 1.0f);
        }

        juce::Label* createSliderTextBox (juce::Slider& s) override
        {
            auto* l = LookAndFeel_V4::createSliderTextBox (s);
            l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
            l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
            l->setColour (juce::Label::textColourId, ink);
            l->setFont (mono (12.5f, true));
            return l;
        }

        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
        {
            drawKey (g, { 0.0f, 0.0f, (float) w, (float) h }, false, box.isMouseOver(), false);
            juce::Path arrow;
            const float cx = (float) w - 13.0f, cy = (float) h * 0.5f;
            arrow.addTriangle (cx - 3.5f, cy - 1.5f, cx + 3.5f, cy - 1.5f, cx, cy + 2.5f);
            g.setColour (box.isEnabled() ? inkDim : inkDim.withAlpha (0.4f));
            g.fillPath (arrow);
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (8, 1, box.getWidth() - 26, box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
        }

        void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
        {
            g.fillAll (panel);
            g.setColour (outline);
            g.drawRect (0, 0, w, h);
        }

        void drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h) override
        {
            g.fillAll (panel);
            g.setColour (outline);
            g.drawRect (0, 0, w, h);
            g.setColour (text);
            g.setFont (font (12.5f));
            g.drawFittedText (t, juce::Rectangle<int> (w, h).reduced (8, 4), juce::Justification::centredLeft, 4);
        }
    };
}
