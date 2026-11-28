#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace bl::ui
{

namespace pal
{
    inline const juce::Colour bg        { 0xff101012 };
    inline const juce::Colour header    { 0xff151517 };
    inline const juce::Colour panel     { 0xff1e1e21 };
    inline const juce::Colour panelSoft { 0xff26262a };
    inline const juce::Colour panelHi   { 0xff303036 };
    inline const juce::Colour stroke    { 0xff36363c };
    inline const juce::Colour text      { 0xffe8e8ec };
    inline const juce::Colour dim       { 0xff8c8c94 };
    // The ioline brand colour, taken from Assets/icon.svg, so the accent and the
    // mark read as one product.
    inline const juce::Colour teal      { 0xff12d6c5 };
    inline const juce::Colour pink      { 0xffff8a9b };
    inline const juce::Colour purple    { 0xffa99bff };
    inline const juce::Colour yellow    { 0xfff3e3a6 };
    inline const juce::Colour amber     { 0xffe9b06a };
}

inline juce::Font uiFont (float height, bool bold = false)
{
   #if defined (JUCE_MAJOR_VERSION) && JUCE_MAJOR_VERSION >= 8
    juce::Font f { juce::FontOptions{}.withHeight (height) };
   #else
    juce::Font f { height };
   #endif

    return bold ? f.boldened() : f;
}

/** The middle-dot separator. Built from UTF-8 explicitly: a raw non-ASCII literal
    passed to juce::String is read as Latin-1 and renders as two characters. */
inline juce::String sep()
{
    return juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
}

inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r,
                       float radius = 14.0f, juce::Colour fill = pal::panel)
{
    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    g.setColour (pal::stroke.withAlpha (0.85f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

//==============================================================================
class BreathlineLNF : public juce::LookAndFeel_V4
{
public:
    BreathlineLNF()
    {
        setColour (juce::ResizableWindow::backgroundColourId, pal::bg);
        setColour (juce::PopupMenu::backgroundColourId, pal::panelSoft);
        setColour (juce::PopupMenu::textColourId, pal::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, pal::purple.withAlpha (0.35f));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);

        setColour (juce::ComboBox::backgroundColourId, pal::panelSoft);
        setColour (juce::ComboBox::textColourId, pal::text);
        setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
        setColour (juce::ComboBox::arrowColourId, pal::dim);

        setColour (juce::Label::textColourId, pal::text);
        setColour (juce::TextButton::buttonColourId, pal::panelSoft);
        setColour (juce::TextButton::buttonOnColourId, pal::purple);
        setColour (juce::TextButton::textColourOffId, pal::text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::black);

        setColour (juce::TooltipWindow::backgroundColourId, pal::panelSoft);
        setColour (juce::TooltipWindow::textColourId, pal::text);
        setColour (juce::TooltipWindow::outlineColourId, pal::stroke);
    }

    juce::Font getLabelFont (juce::Label&) override                  { return uiFont (12.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override  { return uiFont (11.0f, true); }
    juce::Font getPopupMenuFont() override                          { return uiFont (13.0f); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                               bool highlighted, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);

        juce::Colour c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId)
                                            : b.findColour (juce::TextButton::buttonColourId);

        if (down)
            c = c.brighter (0.16f);
        else if (highlighted)
            c = c.brighter (0.07f);

        g.setColour (c);
        g.fillRoundedRectangle (r, 7.0f);

        if (! b.getToggleState())
        {
            g.setColour (pal::stroke);
            g.drawRoundedRectangle (r, 7.0f, 1.0f);
        }
    }
};

} // namespace bl::ui
