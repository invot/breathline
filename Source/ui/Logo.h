#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace bl::ui
{
// Approved ioline mark, matching Assets/icon.svg. Parsed once for all paint calls.
inline void drawLogoMark (juce::Graphics& g, juce::Rectangle<float> bounds)
{
    static constexpr char svg[] = R"ioline(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 30 30" color="#12d6c5" role="img" aria-label="breathline"><rect x=".6" y=".6" width="28.8" height="28.8" rx="8" fill="#26262a" stroke="#12d6c5" stroke-opacity=".85" stroke-width="1.2"/><g fill="none" stroke="#12d6c5" stroke-width="1.6" stroke-linecap="round"><path d="M5.5 15h15.4a3.7 3.7 0 1 0-3.5-2.5"/><path transform="translate(1 -2.5)" d="M13.1 20.3a3.05 3.05 0 1 1-1.6 2.7"/></g></svg>)ioline";
    static const auto drawable = juce::Drawable::createFromImageData (svg, sizeof (svg) - 1);
    if (drawable != nullptr)
        drawable->drawWithin (g, bounds, juce::RectanglePlacement::stretchToFit, 1.0f);
}
} // namespace bl::ui
