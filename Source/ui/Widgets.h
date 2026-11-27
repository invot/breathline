#pragma once

#include "../Parameters.h"
#include "Theme.h"

#include <functional>
#include <memory>

namespace bl::ui
{

using APVTS = juce::AudioProcessorValueTreeState;

//==============================================================================
/** A slider that returns to its parameter default on double-click. */
class ResetSlider : public juce::Slider
{
public:
    ResetSlider() = default;

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        setValue (defaultValue, juce::sendNotificationSync);
    }

    double defaultValue = 0.0;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResetSlider)
};

//==============================================================================
/** The one control that matters on a tile. Draws its value in the centre so
    the eye never has to leave the dial. */
class KnobSlider : public ResetSlider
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
        g.strokePath (arc (kStart, angle), stroke);

        auto inner = circle.reduced (9.0f);
        g.setColour (pal::panelHi);
        g.fillEllipse (inner);
        g.setColour (pal::stroke.withAlpha (0.8f));
        g.drawEllipse (inner, 1.0f);

        const float dir = angle - juce::MathConstants<float>::halfPi;
        const auto point = juce::Point<float> (std::cos (dir), std::sin (dir));
        const auto centre = circle.getCentre();

        g.setColour (pal::text.withAlpha (0.9f));
        g.drawLine ({ centre + point * (circle.getWidth() * 0.19f),
                      centre + point * (circle.getWidth() * 0.34f) }, 2.0f);

        if (format != nullptr)
        {
            g.setColour (pal::text);
            g.setFont (uiFont (juce::jlimit (9.5f, 13.0f, circle.getWidth() * 0.13f), true));
            g.drawText (format ((float) getValue()), inner.reduced (2.0f).toNearestInt(),
                        juce::Justification::centred, false);
        }
    }

private:
    static constexpr float kStart = 3.92699f;   // 225 degrees
    static constexpr float kEnd   = 8.63938f;   // 495 degrees

    juce::Colour accent;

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
        knob.defaultValue = paramDef (p).def;
        knob.setTooltip (juce::String (paramDef (p).name) + "  (double-click to reset)");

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
        g.setFont (uiFont (10.5f, true));
        g.drawText (juce::String (paramDef (param).name).toUpperCase(),
                    (int) r.getX() + 26, (int) r.getY() + 8, getWidth() - 36, 20,
                    juce::Justification::centredLeft, false);

        g.setColour (pal::dim);
        g.setFont (uiFont (9.5f));
        g.drawFittedText (hintText, hintArea, juce::Justification::centred, 2, 0.92f);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop (26);
        hintArea = r.removeFromBottom (42).reduced (12, 2);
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
        g.setFont (uiFont (10.5f, true));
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
        g.setFont (uiFont (9.5f));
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
/** Header input/output levels, -52 dB to 0 dB. */
class LevelMeter : public juce::Component
{
public:
    LevelMeter() = default;

    void setLevels (float inputLevel, float outputLevel)
    {
        const auto nextIn  = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (inputLevel, -52.0f) + 52.0f) / 52.0f);
        const auto nextOut = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (outputLevel, -52.0f) + 52.0f) / 52.0f);

        if (std::abs (nextIn - inLevel) > 0.01f || std::abs (nextOut - outLevel) > 0.01f)
        {
            inLevel = nextIn;
            outLevel = nextOut;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (r.getHeight() / 2);

        drawBar (g, top, "IN", inLevel);
        drawBar (g, r, "OUT", outLevel);
    }

private:
    void drawBar (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& label, float level)
    {
        g.setColour (pal::dim);
        g.setFont (uiFont (7.5f, true));
        g.drawText (label, area.removeFromLeft (20), juce::Justification::centredLeft, false);

        auto track = area.toFloat().withSizeKeepingCentre ((float) area.getWidth(), 3.0f);
        g.setColour (pal::stroke);
        g.fillRoundedRectangle (track, 1.5f);

        auto fill = track.withWidth (track.getWidth() * level);
        g.setColour (level > 0.92f ? pal::pink : pal::teal);
        g.fillRoundedRectangle (fill, 1.5f);
    }

    float inLevel = 0.0f;
    float outLevel = 0.0f;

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

            g.setColour (active ? juce::Colours::black : pal::dim);
            g.setFont (uiFont (9.5f, true));
            g.drawText (choices[i].toUpperCase(), cell, juce::Justification::centred, false);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! getLocalBounds().contains (e.getPosition()) || e.mouseWasDraggedSinceMouseDown())
            return;

        const int count = juce::jmax (1, choices.size());
        const int index = juce::jlimit (0, count - 1,
                                        (int) ((float) e.getPosition().x / (float) getWidth() * (float) count));

        if (attachment != nullptr)
            attachment->setValueAsCompleteGesture ((float) index);
    }

private:
    juce::Colour accentFor (int index) const
    {
        switch (index)
        {
            case 1:  return pal::amber;
            case 2:  return pal::panelHi;
            default: return pal::teal;
        }
    }

    juce::StringArray choices;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    int selected = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MonitorSwitch)
};

} // namespace bl::ui
