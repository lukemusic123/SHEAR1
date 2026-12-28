#pragma once

#include "Theme.h"

namespace shear::ui
{
class ShearLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ShearLookAndFeel()
    {
        setColour (juce::PopupMenu::backgroundColourId, col::panel);
        setColour (juce::PopupMenu::textColourId, col::text2);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::activeBg);
        setColour (juce::PopupMenu::highlightedTextColourId, col::activeText);
        setColour (juce::TooltipWindow::backgroundColourId, col::panel);
        setColour (juce::TooltipWindow::textColourId, col::text);
        setColour (juce::TooltipWindow::outlineColourId, col::btnLine);
    }

    // ---- rotary knobs: arc style -----------------------------------------------------------
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        const bool bipolar = (bool) s.getProperties()["bipolar"];
        const juce::Colour accent ((juce::uint32) (juce::int64) s.getProperties()["accent"]);

        const float size = (float) juce::jmin (w, h);
        const float sw = size >= 70.0f ? 5.0f : 4.0f;
        const juce::Point<float> c ((float) x + (float) w * 0.5f, (float) y + (float) h * 0.5f);
        const float r = size * 0.5f - 6.0f;
        const float cap = r - (sw * 0.5f + 4.0f);

        juce::Path track;
        track.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, endAngle, true);
        g.setColour (col::knobTrack);
        g.strokePath (track, juce::PathStrokeType (sw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float angle = startAngle + pos * (endAngle - startAngle);
        const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;

        if (std::abs (angle - from) > 0.01f)
        {
            juce::Path value;
            value.addCentredArc (c.x, c.y, r, r, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
            strokeGlow (g, value, accent, sw, 0.8f);
        }

        g.setColour (col::capFill);
        g.fillEllipse (c.x - cap, c.y - cap, cap * 2.0f, cap * 2.0f);
        g.setColour (col::btnLine);
        g.drawEllipse (c.x - cap, c.y - cap, cap * 2.0f, cap * 2.0f, 1.0f);

        juce::Path pointer;
        pointer.startNewSubPath (c.getPointOnCircumference (cap * 0.3f, angle));
        pointer.lineTo (c.getPointOnCircumference (cap - 3.0f, angle));
        g.setColour (col::ptr);
        g.strokePath (pointer, juce::PathStrokeType (size >= 70.0f ? 3.0f : 2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (s.hasKeyboardFocus (false))
        {
            g.setColour (accent.withAlpha (0.6f));
            g.drawEllipse (c.x - r - 3.0f, c.y - r - 3.0f, (r + 3.0f) * 2.0f, (r + 3.0f) * 2.0f, 1.0f);
        }
    }

    // ---- horizontal sliders: thin track, round thumb -----------------------------------------
    int getSliderThumbRadius (juce::Slider&) override { return 7; }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos,
                           float, float, juce::Slider::SliderStyle, juce::Slider& s) override
    {
        const float cy = (float) y + (float) h * 0.5f;
        const juce::Rectangle<float> track ((float) x, cy - 3.0f, (float) w, 6.0f);

        g.setColour (col::knobTrack);
        g.fillRoundedRectangle (track, 3.0f);

        auto fill = track.withRight (sliderPos);
        g.setColour (col::skewCol.withAlpha (0.85f));
        g.fillRoundedRectangle (fill, 3.0f);

        g.setColour (col::panel);
        g.fillEllipse (sliderPos - 8.0f, cy - 8.0f, 16.0f, 16.0f);
        g.setColour (col::outLine);
        g.fillEllipse (sliderPos - 6.0f, cy - 6.0f, 12.0f, 12.0f);

        if (s.hasKeyboardFocus (false))
        {
            g.setColour (col::pos.withAlpha (0.7f));
            g.drawEllipse (sliderPos - 9.0f, cy - 9.0f, 18.0f, 18.0f, 1.0f);
        }
    }

    juce::Font getPopupMenuFont() override { return mono (13.0f); }

    juce::Rectangle<int> getTooltipBounds (const juce::String& tip, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override
    {
        const auto f = mono (12.0f);
        juce::GlyphArrangement ga;
        ga.addLineOfText (f, tip, 0.0f, 0.0f);
        const int w = (int) std::ceil (ga.getBoundingBox (0, -1, true).getWidth()) + 20;
        return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                     screenPos.y > parentArea.getCentreY() ? screenPos.y - 30 : screenPos.y + 18, w, 24)
            .constrainedWithin (parentArea);
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height) override
    {
        g.setColour (col::panel);
        g.fillRoundedRectangle (0.0f, 0.0f, (float) width, (float) height, 4.0f);
        g.setColour (col::btnLine);
        g.drawRoundedRectangle (0.5f, 0.5f, (float) width - 1.0f, (float) height - 1.0f, 4.0f, 1.0f);
        drawText (g, text, juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height), mono (12.0f), col::text, juce::Justification::centred);
    }
};

} // namespace shear::ui
