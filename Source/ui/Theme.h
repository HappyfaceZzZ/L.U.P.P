#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace lupp::theme
{
    // Palette
    inline const juce::Colour background { 0xff0d1015 };
    inline const juce::Colour panel      { 0xff151a21 };
    inline const juce::Colour panelHi    { 0xff1c232c };
    inline const juce::Colour outline    { 0xff262e39 };
    inline const juce::Colour text       { 0xffe6ebf1 };
    inline const juce::Colour textDim    { 0xff7f8a98 };
    inline const juce::Colour textFaint  { 0xff4a5462 };
    inline const juce::Colour mix        { 0xff22d3c5 };   // A  cyan  (chromatic aberration, short side)
    inline const juce::Colour ref        { 0xfff0509b };   // B  magenta (chromatic aberration, long side)
    inline const juce::Colour good       { 0xff3ecf8e };
    inline const juce::Colour warn       { 0xffffc857 };
    inline const juce::Colour bad        { 0xffff5d5d };

    inline juce::Font font (float size, bool bold = false)
    {
        auto opts = juce::FontOptions (size);
        return juce::Font (bold ? opts.withStyle ("Bold") : opts);
    }

    inline juce::Font mono (float size, bool bold = false)
    {
        auto opts = juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size,
                                       bold ? juce::Font::bold : juce::Font::plain);
        return juce::Font (opts);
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

    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel()
        {
            setColour (juce::ResizableWindow::backgroundColourId, background);
            setColour (juce::TextButton::buttonColourId, panelHi);
            setColour (juce::TextButton::buttonOnColourId, outline);
            setColour (juce::TextButton::textColourOffId, textDim);
            setColour (juce::TextButton::textColourOnId, text);
            setColour (juce::ComboBox::backgroundColourId, panelHi);
            setColour (juce::ComboBox::outlineColourId, outline);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, textDim);
            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, panelHi);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::highlightedTextColourId, text);
            setColour (juce::Slider::backgroundColourId, panelHi);
            setColour (juce::Slider::trackColourId, outline);
            setColour (juce::Slider::thumbColourId, text);
            setColour (juce::Slider::textBoxTextColourId, text);
            setColour (juce::Slider::textBoxBackgroundColourId, panelHi);
            setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::Label::textColourId, text);
            setColour (juce::TooltipWindow::backgroundColourId, panelHi);
            setColour (juce::TooltipWindow::textColourId, text);
            setColour (juce::TooltipWindow::outlineColourId, outline);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                   bool highlighted, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            auto c = b.getToggleState() ? findColour (juce::TextButton::buttonOnColourId)
                                        : findColour (juce::TextButton::buttonColourId);
            if (highlighted) c = c.brighter (0.08f);
            if (down)        c = c.brighter (0.15f);
            g.setColour (c);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (outline);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);
        }

        juce::Font getTextButtonFont (juce::TextButton&, int height) override
        {
            return font (juce::jmin (13.0f, (float) height * 0.5f), true);
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override       { return font (13.0f); }
        juce::Font getPopupMenuFont() override                      { return font (14.0f); }
        juce::Font getLabelFont (juce::Label&) override             { return font (13.0f); }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float minPos, float maxPos,
                               juce::Slider::SliderStyle style, juce::Slider& s) override
        {
            if (style != juce::Slider::LinearBar)
            {
                LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, style, s);
                return;
            }
            auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (0.5f);
            g.setColour (panelHi);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (outline.brighter (0.2f));
            g.fillRoundedRectangle (r.withRight (juce::jmax (r.getX() + 6.0f, sliderPos)), 6.0f);
            g.setColour (outline);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);
        }

        juce::Label* createSliderTextBox (juce::Slider& s) override
        {
            auto* l = LookAndFeel_V4::createSliderTextBox (s);
            l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
            l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
            l->setColour (juce::Label::textColourId, text);
            l->setFont (font (13.0f, true));
            return l;
        }

        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
        {
            auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
            g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (box.findColour (juce::ComboBox::outlineColourId));
            g.drawRoundedRectangle (r, 6.0f, 1.0f);

            juce::Path arrow;
            const float cx = (float) w - 14.0f, cy = (float) h * 0.5f;
            arrow.addTriangle (cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f);
            g.setColour (box.findColour (juce::ComboBox::arrowColourId));
            g.fillPath (arrow);
        }
    };
}
