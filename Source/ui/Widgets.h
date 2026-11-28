#pragma once

#include "../Parameters.h"
#include "Theme.h"

#include <functional>
#include <memory>

namespace bl::ui
{

using APVTS = juce::AudioProcessorValueTreeState;

//==============================================================================
/** The one control that matters on a tile. Draws its value in the centre so
    the eye never has to leave the dial. */
class KnobSlider : public juce::Slider
{
public:
    explicit KnobSlider (juce::Colour accentColour)
        : accent (accentColour)
    {
        setSliderStyle (juce::Slider::RotaryVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setMouseDragSensitivity (220);
        setRotaryParameters (kStart, kEnd, true);
        setWantsKeyboardFocus (false);
        setScrollWheelEnabled (true);
    }

    /** Double-click (or alt-click) returns to the default. Done through the
        Slider's own handler, which wraps the change in a gesture so a host
        records it in automation like any other move. */
    void setDefault (double value)
    {
        setDoubleClickReturnValue (true, value);
    }

    /** For a control where turning it down means doing more (Reduction), the
        arc grows from the right, so a fuller ring always reads as "more". */
    void setFillFromEnd (bool shouldFillFromEnd)
    {
        fillFromEnd = shouldFillFromEnd;
        repaint();
    }

    std::function<juce::String (float)> format;

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (3.0f);
        const float d = std::min (b.getWidth(), b.getHeight());
        auto circle = juce::Rectangle<float> (d, d).withCentre (b.getCentre());

        const float t = (float) valueToProportionOfLength (getValue());
        const float angle = kStart + juce::jlimit (0.0f, 1.0f, t) * (kEnd - kStart);

        const auto arc = [&circle] (float from, float to)
        {
            juce::Path p;
            p.addCentredArc (circle.getCentreX(), circle.getCentreY(),
                             circle.getWidth() * 0.5f - 3.5f,
                             circle.getHeight() * 0.5f - 3.5f,
                             0.0f, from, to, true);
            return p;
        };

        const juce::PathStrokeType stroke (4.5f, juce::PathStrokeType::curved,
                                           juce::PathStrokeType::rounded);

        g.setColour (pal::stroke);
        g.strokePath (arc (kStart, kEnd), stroke);

        g.setColour (accent.withAlpha (isEnabled() ? 0.92f : 0.3f));
        if (fillFromEnd)
            g.strokePath (arc (angle, kEnd), stroke);
        else
            g.strokePath (arc (kStart, angle), stroke);

        auto inner = circle.reduced (9.0f);
        g.setColour (pal::panelHi);
        g.fillEllipse (inner);
        g.setColour (pal::stroke.withAlpha (0.8f));
        g.drawEllipse (inner, 1.0f);

        const float dir = angle - juce::MathConstants<float>::halfPi;
        const auto point = juce::Point<float> (std::cos (dir), std::sin (dir));
        const auto centre = circle.getCentre();

        // A short tick at the rim of the cap, clear of the value in the middle.
        g.setColour (pal::text.withAlpha (0.9f));
        g.drawLine ({ centre + point * (circle.getWidth() * 0.30f),
                      centre + point * (circle.getWidth() * 0.38f) }, 2.0f);

        if (format != nullptr)
        {
            g.setColour (pal::text);
            g.setFont (uiFont (juce::jlimit (11.0f, 15.0f, circle.getWidth() * 0.14f), true));
            g.drawText (format ((float) getValue()), inner.reduced (2.0f).toNearestInt(),
                        juce::Justification::centred, false);
        }
    }

private:
    static constexpr float kStart = 3.92699f;   // 225 degrees
    static constexpr float kEnd   = 8.63938f;   // 495 degrees

    juce::Colour accent;
    bool fillFromEnd = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KnobSlider)
};

//==============================================================================
/** A panel with a caption, one big dial, and a line explaining it. */
class KnobTile : public juce::Component,
                 public juce::SettableTooltipClient
{
public:
    KnobTile (APVTS& state, Param p, juce::Colour accentColour, const juce::String& hint)
        : param (p), accent (accentColour), hintText (hint), knob (accentColour)
    {
        knob.format = [p] (float v) { return formatParamValue (p, v); };
        knob.setDefault (paramDef (p).def);
        knob.setFillFromEnd (p == Param::Reduction || p == Param::ExhaleReduction);
        knob.setTooltip (juce::String (paramDef (p).name) + ": drag or scroll to change, "
                         "double-click to reset to " + formatParamValue (p, paramDef (p).def));

        addAndMakeVisible (knob);
        attachment = std::make_unique<APVTS::SliderAttachment> (state, paramId (p), knob);

        setTooltip (hintText);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.75f);

        drawPanel (g, r, 12.0f, pal::panel);

        g.setColour (accent);
        g.fillEllipse (r.getX() + 13.0f, r.getY() + 15.0f, 6.0f, 6.0f);

        g.setColour (pal::text);
        g.setFont (uiFont (12.0f, true));
        g.drawText (juce::String (paramDef (param).name).toUpperCase(),
                    (int) r.getX() + 26, (int) r.getY() + 8, getWidth() - 36, 20,
                    juce::Justification::centredLeft, false);

        g.setColour (pal::dim);
        g.setFont (uiFont (11.5f));
        g.drawFittedText (hintText, hintArea, juce::Justification::centred, 2, 0.92f);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop (26);
        hintArea = r.removeFromBottom (44).reduced (12, 2);
        r.removeFromBottom (2);

        const int d = juce::jmin (r.getWidth() - 40, r.getHeight() - 6);
        knob.setBounds (r.withSizeKeepingCentre (d, d));
    }

private:
    Param param;
    juce::Colour accent;
    juce::String hintText;
    KnobSlider knob;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
    juce::Rectangle<int> hintArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KnobTile)
};

//==============================================================================
/** A tile whose whole face is a switch, for the one on/off decision that changes
    how much the detector listens to. */
class ToggleTile : public juce::Component,
                   public juce::SettableTooltipClient
{
public:
    ToggleTile (APVTS& state, Param p, juce::Colour accentColour, const juce::String& hint)
        : param (p), accent (accentColour), hintText (hint)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip (hintText);

        if (auto* target = state.getParameter (paramId (p)))
            attachment = std::make_unique<juce::ParameterAttachment> (
                *target, [this] (float v) { on = v > 0.5f; repaint(); });

        if (attachment != nullptr)
            attachment->sendInitialUpdate();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.75f);

        drawPanel (g, r, 12.0f, pal::panel);

        g.setColour (accent);
        g.fillEllipse (r.getX() + 13.0f, r.getY() + 15.0f, 6.0f, 6.0f);

        g.setColour (pal::text);
        g.setFont (uiFont (12.0f, true));
        g.drawText (juce::String (paramDef (param).name).toUpperCase(),
                    (int) r.getX() + 26, (int) r.getY() + 8, getWidth() - 36, 20,
                    juce::Justification::centredLeft, false);

        auto pill = pillArea.toFloat();
        g.setColour (on ? accent.withAlpha (0.9f) : pal::panelSoft);
        g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);

        if (! on)
        {
            g.setColour (pal::stroke);
            g.drawRoundedRectangle (pill.reduced (0.5f), pill.getHeight() * 0.5f, 1.0f);
        }

        g.setColour (on ? juce::Colours::black : pal::dim);
        g.setFont (uiFont (13.0f, true));
        g.drawText (on ? "ON" : "OFF", pillArea, juce::Justification::centred, false);

        g.setColour (pal::dim);
        g.setFont (uiFont (11.5f));
        g.drawFittedText (hintText, hintArea, juce::Justification::centred, 2, 0.92f);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop (30);
        hintArea = r.removeFromBottom (44).reduced (12, 2);
        r.removeFromBottom (6);

        const int h = 34;
        const int w = juce::jmin (110, r.getWidth() - 60);
        pillArea = r.withSizeKeepingCentre (w, h);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! getLocalBounds().contains (e.getPosition()) || e.mouseWasDraggedSinceMouseDown())
            return;

        if (attachment != nullptr)
            attachment->setValueAsCompleteGesture (on ? 0.0f : 1.0f);
    }

private:
    Param param;
    juce::Colour accent;
    juce::String hintText;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    juce::Rectangle<int> pillArea, hintArea;
    bool on = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToggleTile)
};

//==============================================================================
/** Header meters: input and output level over -52..0 dB, and the gain the
    detector is taking right now over 0..-30 dB (the Reduction range), drawn
    from the right so it reads as a cut. */
class LevelMeter : public juce::Component,
                   public juce::SettableTooltipClient
{
public:
    LevelMeter()
    {
        setTooltip ("IN and OUT: peak levels. GR: gain being taken from the inhale you are "
                    "hearing now.");
    }

    void setLevels (float inputLevel, float outputLevel, float reductionDb)
    {
        const auto toUnit = [] (float gain)
        {
            return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (gain, -52.0f) + 52.0f) / 52.0f);
        };

        const auto nextIn  = toUnit (inputLevel);
        const auto nextOut = toUnit (outputLevel);
        const auto nextRed = juce::jlimit (0.0f, 1.0f, -reductionDb / 30.0f);

        if (std::abs (nextIn - inLevel) > 0.01f || std::abs (nextOut - outLevel) > 0.01f
            || std::abs (nextRed - redLevel) > 0.01f)
        {
            inLevel = nextIn;
            outLevel = nextOut;
            redLevel = nextRed;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        const int row = r.getHeight() / 3;

        drawBar (g, r.removeFromTop (row), "IN", inLevel, false);
        drawBar (g, r.removeFromTop (row), "OUT", outLevel, false);
        drawBar (g, r, "GR", redLevel, true);
    }

private:
    void drawBar (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& label,
                  float level, bool reduction)
    {
        g.setColour (pal::dim);
        g.setFont (uiFont (9.0f, true));
        g.drawText (label, area.removeFromLeft (26), juce::Justification::centredLeft, false);

        auto track = area.toFloat().withSizeKeepingCentre ((float) area.getWidth(), 4.0f);
        g.setColour (pal::stroke);
        g.fillRoundedRectangle (track, 2.0f);

        if (level <= 0.0f)
            return;

        if (reduction)
        {
            g.setColour (pal::amber);
            g.fillRoundedRectangle (track.withLeft (track.getRight() - track.getWidth() * level), 2.0f);
        }
        else
        {
            g.setColour (level > 0.92f ? pal::pink : pal::teal);
            g.fillRoundedRectangle (track.withWidth (track.getWidth() * level), 2.0f);
        }
    }

    float inLevel = 0.0f;
    float outLevel = 0.0f;
    float redLevel = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelMeter)
};

//==============================================================================
/** The header's listen switch: the result, only what was removed, or the dry
    track. It is the whole point of the plugin, so it lives in the header. */
class MonitorSwitch : public juce::Component,
                      public juce::SettableTooltipClient
{
public:
    explicit MonitorSwitch (APVTS& state, Param p)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Result is the finished vocal. Removed plays only the inhale signal that "
                    "was taken away, so you can hear that nothing else went with it. Original "
                    "is the untouched input.");

        if (auto* target = state.getParameter (paramId (p)))
            attachment = std::make_unique<juce::ParameterAttachment> (
                *target, [this] (float v) { setSelected ((int) std::lround (v)); });

        if (attachment != nullptr)
            attachment->sendInitialUpdate();

        choices = paramChoices (p);
    }

    void setSelected (int index)
    {
        if (selected != index)
        {
            selected = index;
            repaint();
        }
    }

    int getSelected() const noexcept { return selected; }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);

        g.setColour (pal::panelSoft);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (pal::stroke);
        g.drawRoundedRectangle (r, 8.0f, 1.0f);

        const int count = juce::jmax (1, choices.size());
        const float w = r.getWidth() / (float) count;

        for (int i = 0; i < count; ++i)
        {
            auto cell = r.withX (r.getX() + w * (float) i).withWidth (w).reduced (3.0f);
            const bool active = i == selected;

            if (active)
            {
                g.setColour (accentFor (i));
                g.fillRoundedRectangle (cell, 6.0f);
            }
            else if (i == hovered)
            {
                g.setColour (pal::panelHi);
                g.fillRoundedRectangle (cell, 6.0f);
            }

            g.setColour (active ? juce::Colours::black : (i == hovered ? pal::text : pal::dim));
            g.setFont (uiFont (11.0f, true));
            g.drawText (choices[i].toUpperCase(), cell, juce::Justification::centred, false);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override  { setHovered (indexAt (e.getPosition().x)); }
    void mouseExit (const juce::MouseEvent&) override     { setHovered (-1); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! getLocalBounds().contains (e.getPosition()) || e.mouseWasDraggedSinceMouseDown())
            return;

        if (attachment != nullptr)
            attachment->setValueAsCompleteGesture ((float) indexAt (e.getPosition().x));
    }

private:
    int indexAt (int x) const
    {
        const int count = juce::jmax (1, choices.size());
        return juce::jlimit (0, count - 1,
                             (int) ((float) x / (float) juce::jmax (1, getWidth()) * (float) count));
    }

    void setHovered (int index)
    {
        if (hovered != index)
        {
            hovered = index;
            repaint();
        }
    }

    juce::Colour accentFor (int index) const
    {
        // The active cell's label is black, so every fill has to be light.
        switch (index)
        {
            case 1:  return pal::amber;
            case 2:  return pal::text.withAlpha (0.85f);
            default: return pal::teal;
        }
    }

    juce::StringArray choices;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    int selected = 0;
    int hovered = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MonitorSwitch)
};

} // namespace bl::ui
