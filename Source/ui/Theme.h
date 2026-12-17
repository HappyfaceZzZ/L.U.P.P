#pragma once

// L.U.P.P look (Little Red Cabin): a warm ivory body with dark espresso screens.
// Restrained, flat, mid-century Scandinavian: hairlines, small radii, no shadows or
// gradients. Sage green is the mix (A), terracotta coral the reference (B), ochre the
// third colour. Fonts are embedded (Inter + JetBrains Mono) so it looks the same on
// every machine.

#include <juce_gui_basics/juce_gui_basics.h>
#include "LuppFonts.h"

namespace lupp::theme
{
    // --- Screens (graphs, meters, tables): dark espresso ---------------------------
    inline const juce::Colour background { 0xff2e1f19 };   // screen fill
    inline const juce::Colour panel      { 0xff3a2820 };
    inline const juce::Colour panelHi    { 0xff4a362c };
    inline const juce::Colour outline    { 0xff5a463b };
    inline const juce::Colour text       { 0xfff7efdf };
    inline const juce::Colour textDim    { 0xffc9b6a0 };
    inline const juce::Colour textFaint  { 0xff8e7766 };

    // --- Body (the ivory around the screens) ------------------------------------------
    inline const juce::Colour body       { 0xfff7efdf };
    inline const juce::Colour bodyHi     { 0xfffbf6ec };   // key cap
    inline const juce::Colour bodyLo     { 0xffeadfca };   // recessed (value boxes)
    inline const juce::Colour bodyLine   { 0xffdccbb0 };   // hairline
    inline const juce::Colour bodyTint   { 0xfff6dfc6 };   // pale apricot (selected row)
    inline const juce::Colour ink        { 0xff38231c };
    inline const juce::Colour inkDim     { 0xff7d6656 };

    // --- Signal colours ----------------------------------------------------------------
    inline const juce::Colour mix        { 0xffa1c6a1 };   // A  sage
    inline const juce::Colour ref        { 0xffee8468 };   // B  terracotta coral (also the brand colour)
    inline const juce::Colour accent     { 0xffee8468 };
    inline const juce::Colour ochre      { 0xffeac364 };
    inline const juce::Colour lavender   { 0xffb7a6da };
    inline const juce::Colour sky        { 0xff8fb8d4 };
    inline const juce::Colour good       { 0xffa1c6a1 };
    inline const juce::Colour warn       { 0xffeac364 };
    inline const juce::Colour bad        { 0xffe0574b };

    // Extra reference curves (after the active reference) and the four cue colours
    inline const juce::Colour extraCurveColours[] = { ochre, lavender, sky };
    inline const juce::Colour cueColours[]        = { mix, ref, ochre, lavender };

    inline constexpr float radius = 3.0f;

    // --- Fonts ---------------------------------------------------------------------------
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

    // Letter-spaced capitals for labels, like printing on an instrument front panel
    inline juce::Font spaced (float size, bool bold = true)
    {
        return juce::Font (juce::FontOptions().withTypeface (typeface (bold ? 1 : 0)).withHeight (size).withKerningFactor (0.12f));
    }

    // Key captions: medium weight, lightly tracked capitals
    inline juce::Font keyFont (float size = 11.5f)
    {
        return juce::Font (juce::FontOptions().withTypeface (typeface (4)).withHeight (size).withKerningFactor (0.08f));
    }

    inline float textWidth (const juce::Font& f, const juce::String& s)
    {
        return juce::GlyphArrangement::getStringWidth (f, s);
    }

    // Width a key needs for its caption
    // Uppercase that also handles Latin-1 letters (a ring, a/o umlaut, e acute...):
    // String::toUpperCase leaves them lower case on Windows, so "forsta" with an umlaut became "FoRSTA"
    inline juce::String upper (const juce::String& s)
    {
        juce::String out;
        out.preallocateBytes (s.getNumBytesAsUTF8() + 4);
        for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
        {
            juce::juce_wchar c = *p;
            if ((c >= 0xe0 && c <= 0xfe && c != 0xf7)) c -= 0x20;
            else if (c == 0xff) c = 0x178;
            else c = juce::CharacterFunctions::toUpperCase (c);
            out += juce::String::charToString (c);
        }
        return out;
    }

    inline int keyWidth (const juce::String& caption, int padding = 30)
    {
        return (int) std::ceil (textWidth (keyFont(), upper (caption))) + padding;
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

    // A rectangle with rounded corners only on the sides that are not joined to a neighbour
    inline juce::Path keyShape (juce::Rectangle<float> r, bool joinedLeft, bool joinedRight)
    {
        juce::Path p;
        p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), radius, radius,
                               ! joinedLeft, ! joinedRight, ! joinedLeft, ! joinedRight);
        return p;
    }

    // A flat key on the body: ivory with a fine ink outline when off, solid ink when on
    inline void drawKey (juce::Graphics& g, juce::Rectangle<float> r, bool on, bool highlighted, bool down,
                         bool joinedLeft = false, bool joinedRight = false)
    {
        r = r.reduced (0.5f);
        auto fill = on ? ink : bodyHi;
        if (highlighted) fill = on ? ink.brighter (0.2f) : bodyLo.interpolatedWith (bodyHi, 0.5f);
        if (down)        fill = on ? ink.brighter (0.3f) : bodyLo;
        const auto shape = keyShape (r, joinedLeft, joinedRight);
        g.setColour (fill);
        g.fillPath (shape);
        g.setColour (on ? ink : ink.withAlpha (0.42f));
        g.strokePath (shape, juce::PathStrokeType (1.0f));
    }

    // Keys side by side that share their edges (a segmented control), left to right.
    // A width of 0 sizes the key to its caption.
    inline void layoutSegmented (juce::Rectangle<int>& bar, std::initializer_list<std::pair<juce::Button*, int>> keys,
                                 int gapAfter = 10, int padding = 30)
    {
        const int n = (int) keys.size();
        int i = 0;
        for (auto& [b, w] : keys)
        {
            const int width = w > 0 ? w : keyWidth (b->getButtonText(), padding);
            b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < n - 1 ? juce::Button::ConnectedOnRight : 0));
            b->setBounds (bar.removeFromLeft (width));
            if (i < n - 1) bar.removeFromLeft (-1);   // shared hairline
            ++i;
        }
        bar.removeFromLeft (gapAfter);
    }

    // The three-leaf mark: three almond-shaped leaves fanning out from one point
    inline void drawLeafMark (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const float s = juce::jmin (r.getWidth(), r.getHeight());
        const juce::Point<float> base (r.getCentreX(), r.getCentreY() + s * 0.36f);
        const float wide = s * 0.30f, gap = s * 0.08f;
        const juce::Colour colours[] = { ref, mix, ochre };
        const float angles[] = { -1.12f, 0.0f, 1.12f };
        for (int i = 0; i < 3; ++i)
        {
            const float l = i == 1 ? s * 0.62f : s * 0.56f;
            juce::Path leaf;   // an almond, starting a small gap away from the shared point
            leaf.startNewSubPath (0.0f, -gap);
            leaf.quadraticTo (-wide, -gap - l * 0.5f, 0.0f, -gap - l);
            leaf.quadraticTo (wide, -gap - l * 0.5f, 0.0f, -gap);
            leaf.closeSubPath();
            leaf.applyTransform (juce::AffineTransform::rotation (angles[i]).translated (base.x, base.y));
            g.setColour (colours[i]);
            g.fillPath (leaf);
        }
    }

    // A small loudspeaker glyph (the side you are listening to)
    inline void drawSpeaker (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
    {
        const float h = r.getHeight();
        juce::Path p;
        const float x = r.getX(), cy = r.getCentreY();
        p.startNewSubPath (x, cy - h * 0.16f);
        p.lineTo (x + h * 0.22f, cy - h * 0.16f);
        p.lineTo (x + h * 0.48f, cy - h * 0.40f);
        p.lineTo (x + h * 0.48f, cy + h * 0.40f);
        p.lineTo (x + h * 0.22f, cy + h * 0.16f);
        p.lineTo (x, cy + h * 0.16f);
        p.closeSubPath();
        g.setColour (c);
        g.fillPath (p);
        for (int i = 0; i < 2; ++i)
        {
            juce::Path arc;
            const float rad = h * (0.26f + 0.2f * (float) i);
            arc.addCentredArc (x + h * 0.5f, cy, rad, rad, 0.0f, 0.7f, juce::MathConstants<float>::pi - 0.7f, true);
            g.strokePath (arc, juce::PathStrokeType (h * 0.08f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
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
            setColour (juce::TextButton::textColourOnId, body);
            setColour (juce::ComboBox::backgroundColourId, bodyHi);
            setColour (juce::ComboBox::outlineColourId, bodyLine);
            setColour (juce::ComboBox::textColourId, ink);
            setColour (juce::ComboBox::arrowColourId, ink);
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
            setColour (juce::TextEditor::highlightColourId, bodyTint);
            setColour (juce::CaretComponent::caretColourId, ink);
            setColour (juce::TooltipWindow::backgroundColourId, panel);
            setColour (juce::TooltipWindow::textColourId, text);
            setColour (juce::TooltipWindow::outlineColourId, outline);
        }

        // Buttons marked "flat" are plain text links on the body (e.g. "+ Add reference")
        static bool isFlat (const juce::Button& b) { return (bool) b.getProperties().getWithDefault ("flat", false); }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                   bool highlighted, bool down) override
        {
            auto r = b.getLocalBounds().toFloat();
            if (isFlat (b))
            {
                if (highlighted || down)
                {
                    g.setColour (bodyLo.withAlpha (down ? 0.9f : 0.6f));
                    g.fillRoundedRectangle (r, radius);
                }
                return;
            }
            // A button can override its key colour (cue buttons, keys on a dark screen do)
            const auto custom = b.findColour (juce::TextButton::buttonColourId);
            if (! b.getToggleState() && custom != bodyHi)
            {
                const auto shape = keyShape (r.reduced (0.5f), b.isConnectedOnLeft(), b.isConnectedOnRight());
                g.setColour (highlighted ? custom.brighter (0.08f) : custom);
                g.fillPath (shape);
                g.setColour (custom.getPerceivedBrightness() > 0.5f ? ink.withAlpha (0.42f) : outline);
                g.strokePath (shape, juce::PathStrokeType (1.0f));
                return;
            }
            drawKey (g, r, b.getToggleState(), highlighted && b.isEnabled(), down, b.isConnectedOnLeft(), b.isConnectedOnRight());
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            g.setFont (getTextButtonFont (b, b.getHeight()));
            auto c = b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
            if (! b.isEnabled()) c = c.withAlpha (0.35f);
            g.setColour (c);
            const auto just = isFlat (b) ? juce::Justification::centredLeft : juce::Justification::centred;
            g.drawFittedText (upper (b.getButtonText()), b.getLocalBounds().reduced (isFlat (b) ? 8 : 4, 2), just, 1, 1.0f);
        }

        juce::Font getTextButtonFont (juce::TextButton& b, int height) override
        {
            return keyFont (isFlat (b) ? 12.5f : juce::jmin (11.5f, (float) height * 0.44f));
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override       { return keyFont (11.5f); }
        juce::Font getPopupMenuFont() override                      { return font (13.5f); }
        juce::Font getLabelFont (juce::Label&) override             { return font (12.5f); }

        void drawLabel (juce::Graphics& g, juce::Label& label) override
        {
            // Combo box captions are capitals, like the keys next to them
            if (dynamic_cast<juce::ComboBox*> (label.getParentComponent()) != nullptr && ! label.isBeingEdited())
            {
                g.setFont (label.getFont());
                g.setColour (label.findColour (juce::Label::textColourId).withMultipliedAlpha (label.isEnabled() ? 1.0f : 0.4f));
                g.drawFittedText (upper (label.getText()), label.getLocalBounds(), label.getJustificationType(), 1, 1.0f);
                return;
            }
            LookAndFeel_V4::drawLabel (g, label);
        }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float minPos, float maxPos,
                               juce::Slider::SliderStyle style, juce::Slider& s) override
        {
            if (style != juce::Slider::LinearBar)
            {
                LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, style, s);
                return;
            }
            // A recessed value box with the value as a thin strip along the bottom edge
            auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (0.5f);
            g.setColour (bodyLo);
            g.fillRoundedRectangle (r, radius);
            const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
            const float from = bipolar ? (float) s.getPositionOfValue (0.0) : r.getX();
            auto strip = r.reduced (radius, 0.0f).removeFromBottom (2.0f).translated (0.0f, -2.0f);
            g.setColour (bodyLine);
            g.fillRect (strip);
            g.setColour (s.isEnabled() ? ink : inkDim);
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (from, sliderPos), strip.getY(),
                                                                    juce::jmax (from, sliderPos) + 1.0f, strip.getBottom()));
            g.setColour (ink.withAlpha (0.25f));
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
            drawKey (g, { 0.0f, 0.0f, (float) w, (float) h }, false, box.isMouseOver (true), false);
            // a thin chevron
            const float cx = (float) w - 14.0f, cy = (float) h * 0.5f;
            juce::Path chevron;
            chevron.startNewSubPath (cx - 4.0f, cy - 2.0f);
            chevron.lineTo (cx, cy + 2.0f);
            chevron.lineTo (cx + 4.0f, cy - 2.0f);
            g.setColour (box.isEnabled() ? ink : ink.withAlpha (0.4f));
            g.strokePath (chevron, juce::PathStrokeType (1.3f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (10, 1, box.getWidth() - 30, box.getHeight() - 2);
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
