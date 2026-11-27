#pragma once

#include "Theme.h"

#include <cmath>

namespace bl::ui
{

/** The mark: four bars swelling up and away, an inhale read as a level ramp.
    Geometry is relative to a 30 px tile, so the header mark and anything larger
    stay the same drawing. */
inline void drawLogoMark (juce::Graphics& g, juce::Rectangle<float> tile)
{
    const float s = tile.getWidth() / 30.0f;

    g.setColour (pal::panelSoft);
    g.fillRoundedRectangle (tile, 8.0f * s);

    g.setColour (pal::teal.withAlpha (0.8f));
    g.drawRoundedRectangle (tile, 8.0f * s, 1.2f * s);

    const float heights[] = { 7.0f, 13.0f, 18.0f, 11.0f };
    const float alphas[]  = { 0.55f, 0.8f, 1.0f, 0.7f };

    for (int i = 0; i < 4; ++i)
    {
        const float x = tile.getX() + (7.0f + (float) i * 4.6f) * s;
        const float h = heights[i] * s;
        const float cy = tile.getCentreY() + 2.0f * s;

        g.setColour (pal::teal.withAlpha (alphas[i]));
        g.fillRoundedRectangle (x, cy - h * 0.5f, 2.4f * s, h, 1.2f * s);
    }
}

} // namespace bl::ui
