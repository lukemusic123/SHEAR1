#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Theme.h"

namespace shear::ui
{
using Apvts = juce::AudioProcessorValueTreeState;

// ---------------------------------------------------------------------------------------------
// A flat button.  Lit (filled phosphor green) when switched on.
// ---------------------------------------------------------------------------------------------
class ChipButton : public juce::Button
{
public:
    enum class Icon { none, power, prev, next };

    explicit ChipButton (const juce::String& name, const juce::String& label = {}, float size = 12.0f, float tracking = 0.08f)
        : juce::Button (name), text (label), fontSize (size), fontTracking (tracking)
    {
        setClickingTogglesState (true);
        setWantsKeyboardFocus (true);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void setLabel (const juce::String& l)       { text = l; repaint(); }
    void setSecondary (const juce::String& s)   { secondary = s; repaint(); }
    void setIcon (Icon i)                       { icon = i; repaint(); }
    void setLitWhenOn (bool b)                  { litWhenOn = b; }
    void setLitColour (juce::Colour c)          { litColour = c; repaint(); }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        const bool lit = litWhenOn && getToggleState();
        const int e = getConnectedEdgeFlags();
        const bool left = (e & ConnectedOnLeft) == 0, right = (e & ConnectedOnRight) == 0;

        juce::Path shape;
        shape.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 4.0f, 4.0f, left, right, left, right);

        if (lit)
        {
            g.setColour (litColour.withAlpha (down ? 0.75f : 1.0f));
            g.fillPath (shape);
        }
        else
        {
            g.setColour (col::panel.brighter (down ? 0.25f : over ? 0.12f : 0.0f));
            g.fillPath (shape);
        }

        g.setColour (lit ? litColour : col::btnLine);
        g.strokePath (shape, juce::PathStrokeType (1.0f));

        const auto fg = lit ? col::activeText : (over ? col::text : col::text2);
        auto area = getLocalBounds().toFloat();

        if (icon == Icon::power || icon == Icon::prev || icon == Icon::next)
        {
            juce::Path p;
            const auto c = juce::Point<float> (area.getCentreX(), area.getCentreY());

            if (icon == Icon::power)
            {
                const float ix = text.isEmpty() ? c.x : area.getX() + 14.0f + 7.0f;
                p.addCentredArc (ix, c.y + 1.0f, 5.0f, 5.0f, 0.0f, 0.45f, juce::MathConstants<float>::twoPi - 0.45f, true);
                p.startNewSubPath (ix, c.y - 6.0f);
                p.lineTo (ix, c.y);
                area.removeFromLeft (14.0f + 14.0f);
            }
            else
            {
                const float s = icon == Icon::prev ? -1.0f : 1.0f;
                p.startNewSubPath (c.x - 2.5f * s, c.y - 5.0f);
                p.lineTo (c.x + 2.5f * s, c.y);
                p.lineTo (c.x - 2.5f * s, c.y + 5.0f);
            }

            g.setColour (fg);
            g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        if (text.isNotEmpty())
        {
            const auto f = mono (fontSize, true, fontTracking);

            if (secondary.isEmpty())
            {
                drawText (g, text, area, f, fg, juce::Justification::centred);
            }
            else
            {
                juce::GlyphArrangement ga1, ga2;
                const auto f2 = mono (fontSize - 1.0f, false, 0.02f);
                ga1.addLineOfText (f, text, 0.0f, 0.0f);
                ga2.addLineOfText (f2, secondary, 0.0f, 0.0f);
                const float w1 = ga1.getBoundingBox (0, -1, true).getWidth();
                const float w2 = ga2.getBoundingBox (0, -1, true).getWidth();
                const float x0 = area.getCentreX() - (w1 + 10.0f + w2) * 0.5f;
                drawText (g, text, juce::Rectangle<float> (x0, area.getY(), w1 + 4.0f, area.getHeight()), f, fg);
                drawText (g, secondary, juce::Rectangle<float> (x0 + w1 + 10.0f, area.getY(), w2 + 4.0f, area.getHeight()), f2,
                          lit ? col::activeText.withAlpha (0.75f) : col::muted);
            }
        }

        if (hasKeyboardFocus (false))
        {
            g.setColour (col::pos.withAlpha (0.6f));
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 3.0f, 1.0f);
        }
    }

    using juce::Button::clicked;
    void clicked() override {}

protected:
    juce::String text, secondary;
    float fontSize, fontTracking;
    Icon icon = Icon::none;
    bool litWhenOn = true;
    juce::Colour litColour = col::activeBg;
};

// ---------------------------------------------------------------------------------------------
// Loudness Target button: click to switch on, drag up/down (or scroll) on it to change the target
// ---------------------------------------------------------------------------------------------
class LoudnessChip : public ChipButton
{
public:
    LoudnessChip (Apvts& state, const juce::String& toggleId, const juce::String& targetId)
        : ChipButton ("loudness", "LOUDNESS TARGET"),
          toggleAttachment (*state.getParameter (toggleId), *this),
          targetParam (*state.getParameter (targetId)),
          targetAttachment (targetParam, [this] (float v) { setSecondary (formatDb (v, 1, false) + " LUFS"); })
    {
        targetAttachment.sendInitialUpdate();
        setTooltip ("Loudness Target: the plugin sets Drive for you to reach this loudness. Drag up/down or scroll over the button to change the target.");
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragStartValue = targetParam.convertFrom0to1 (targetParam.getValue());
        dragged = false;
        ChipButton::mouseDown (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragged && e.getDistanceFromDragStart() < 4)
            return;

        if (! dragged)
        {
            dragged = true;
            targetAttachment.beginGesture();
        }

        targetAttachment.setValueAsPartOfGesture (dragStartValue - (float) e.getDistanceFromDragStartY() * 0.1f);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragged)
        {
            targetAttachment.endGesture();
            dragged = false;
            return;   // a drag never counts as a click
        }

        ChipButton::mouseUp (e);
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        const float v = targetParam.convertFrom0to1 (targetParam.getValue());
        targetAttachment.setValueAsCompleteGesture (v + (w.deltaY > 0 ? 0.5f : -0.5f));
    }

private:
    juce::ButtonParameterAttachment toggleAttachment;
    juce::RangedAudioParameter& targetParam;
    juce::ParameterAttachment targetAttachment;
    float dragStartValue = 0.0f;
    bool dragged = false;
};

// ---------------------------------------------------------------------------------------------
// A segmented selector (2x 4x 8x 16x) bound to a choice parameter
// ---------------------------------------------------------------------------------------------
class ChoiceSegment : public juce::Component
{
public:
    ChoiceSegment (Apvts& state, const juce::String& paramId, const juce::StringArray& labels)
        : attachment (*state.getParameter (paramId), [this] (float v) { select ((int) std::lround (v)); })
    {
        const int n = labels.size();

        for (int i = 0; i < n; ++i)
        {
            auto* b = buttons.add (new ChipButton ("choice" + juce::String (i), labels[i], 13.0f, 0.0f));
            b->setClickingTogglesState (false);
            int edges = 0;
            if (i > 0) edges |= juce::Button::ConnectedOnLeft;
            if (i < n - 1) edges |= juce::Button::ConnectedOnRight;
            b->setConnectedEdges (edges);
            b->onClick = [this, i] { attachment.setValueAsCompleteGesture ((float) i); };
            addAndMakeVisible (b);
        }

        attachment.sendInitialUpdate();
    }

    void setTooltipAll (const juce::String& t)
    {
        for (auto* b : buttons)
            b->setTooltip (t);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        const int w = r.getWidth() / juce::jmax (1, buttons.size());

        for (auto* b : buttons)
            b->setBounds (r.removeFromLeft (w));
    }

private:
    void select (int index)
    {
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setToggleState (i == index, juce::dontSendNotification);
    }

    juce::OwnedArray<ChipButton> buttons;
    juce::ParameterAttachment attachment;
};

// ---------------------------------------------------------------------------------------------
// Rotary knob with a label and a value readout underneath
// ---------------------------------------------------------------------------------------------
class ShearSlider : public juce::Slider
{
public:
    void mouseDown (const juce::MouseEvent& e) override
    {
        // hold shift when you start dragging for fine control
        setMouseDragSensitivity (e.mods.isShiftDown() ? 1600 : 220);
        juce::Slider::mouseDown (e);
    }
};

class ParamKnob : public juce::Component
{
public:
    ParamKnob (Apvts& state, const juce::String& paramId, const juce::String& labelText,
               juce::Colour accent, std::function<juce::String (double)> formatter,
               bool big = false, bool bipolar = false, const juce::String& tip = {})
        : label (labelText), format (std::move (formatter)), isBig (big)
    {
        slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        slider.setMouseDragSensitivity (220);
        slider.getProperties().set ("accent", (juce::int64) accent.getARGB());
        slider.getProperties().set ("bipolar", bipolar);
        slider.setTooltip (tip + (tip.isEmpty() ? "" : "  ") + "(double-click resets, shift-drag for fine control)");
        slider.onValueChange = [this] { repaint(); };
        addAndMakeVisible (slider);

        attachment = std::make_unique<Apvts::SliderAttachment> (state, paramId, slider);
    }

    void resized() override
    {
        const int s = isBig ? 76 : 60;
        slider.setBounds (juce::Rectangle<int> (s, s).withCentre ({ getWidth() / 2, s / 2 }));
    }

    void paint (juce::Graphics& g) override
    {
        const int s = isBig ? 76 : 60;
        auto r = getLocalBounds().toFloat();
        r.removeFromTop ((float) s + 2.0f);

        const float readoutH = isBig ? 26.0f : 17.0f;
        drawText (g, format (slider.getValue()), r.removeFromTop (readoutH), mono (isBig ? 18.0f : 12.0f, true),
                  col::text, juce::Justification::centred);

        if (label.isNotEmpty())
            drawText (g, label, r.removeFromTop (15.0f), mono (11.0f, false, 0.1f), col::muted, juce::Justification::centred);
    }

private:
    ShearSlider slider;
    std::unique_ptr<Apvts::SliderAttachment> attachment;
    juce::String label;
    std::function<juce::String (double)> format;
    bool isBig;
};

// ---------------------------------------------------------------------------------------------
// A horizontal slider on one row:  LABEL ------o------ value
// ---------------------------------------------------------------------------------------------
class LinearParam : public juce::Component
{
public:
    LinearParam (Apvts& state, const juce::String& paramId, const juce::String& labelText,
                 std::function<juce::String (double)> formatter, const juce::String& tip = {})
        : label (labelText), format (std::move (formatter))
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        slider.setMouseDragSensitivity (220);
        slider.setTooltip (tip + (tip.isEmpty() ? "" : "  ") + "(double-click resets)");
        slider.onValueChange = [this] { repaint(); };
        addAndMakeVisible (slider);

        attachment = std::make_unique<Apvts::SliderAttachment> (state, paramId, slider);
    }

    void setDimmed (bool d)
    {
        if (dimmed != d)
        {
            dimmed = d;
            slider.setEnabled (! d);
            repaint();
        }
    }

    void setOverrideText (const juce::String& t)
    {
        if (overrideText != t)
        {
            overrideText = t;
            repaint();
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromLeft (labelWidth);
        r.removeFromRight (valueWidth);
        slider.setBounds (r.reduced (4, 0));
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const auto fg = dimmed ? col::muted.withAlpha (0.55f) : col::muted;
        drawText (g, label, r.removeFromLeft ((float) labelWidth), mono (11.0f, false, 0.1f), fg);
        drawText (g, overrideText.isNotEmpty() ? overrideText : format (slider.getValue()), r.removeFromRight ((float) valueWidth),
                  mono (12.0f, true), dimmed ? col::text.withAlpha (0.6f) : col::text, juce::Justification::centredRight);
    }

    int labelWidth = 50, valueWidth = 62;

private:
    ShearSlider slider;
    std::unique_ptr<Apvts::SliderAttachment> attachment;
    juce::String label, overrideText;
    std::function<juce::String (double)> format;
    bool dimmed = false;
};

} // namespace shear::ui
