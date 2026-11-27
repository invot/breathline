#pragma once

#include "../core/BreathEngine.h"
#include "Theme.h"

#include <vector>

namespace bl::ui
{

/** The live map of the last few seconds: the vocal's level, the regions the
    detector called an inhale, and how much gain was taken from each sample.
    It scrolls with the audio (delayed to match), so what is on the right is
    what the listener is hearing right now. */
class BreathGraph : public juce::Component
{
public:
    BreathGraph();

    void push (const DisplayPoint& point);
    void setPointsPerSecond (float rate);
    void setStats (int breaths, float removedSeconds, int monitorMode, float reductionDb);

    void paint (juce::Graphics&) override;

private:
    std::vector<DisplayPoint> points;
    float pointsPerSecond = 240.0f;
    int shownBreaths = 0;
    float shownRemoved = 0.0f;
    int shownMonitor = 0;
    float shownReduction = -15.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BreathGraph)
};

} // namespace bl::ui
