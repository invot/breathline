#include "BreathGraph.h"

#include <algorithm>
#include <cmath>

namespace bl::ui
{

namespace
{
    constexpr float kWindowSeconds = 6.0f;

    /** The gain lane spans the whole Reduction range, in dB, so a -15 dB cut
        sits half way down and a -30 dB one at the bottom. A linear gain scale
        would squash everything past -10 dB into the last few pixels. */
    constexpr float kLaneRangeDb = 30.0f;

    float laneY (juce::Rectangle<float> lane, float gainDb)
    {
        return lane.getY() + juce::jlimit (0.0f, 1.0f, -gainDb / kLaneRangeDb) * (lane.getHeight() - 2.0f);
    }

    juce::String monitorLabel (int mode)
    {
        switch (mode)
        {
            case 1:  return "HEARING: REMOVED";
            case 2:  return "HEARING: ORIGINAL";
            default: return {};
        }
    }
}

BreathGraph::BreathGraph()
{
    setInterceptsMouseClicks (false, false);
}

void BreathGraph::push (const DisplayPoint& point)
{
    points.push_back (point);

    if (points.size() > 6000)
        points.erase (points.begin(), points.begin() + 1500);
}

void BreathGraph::setPointsPerSecond (float rate)
{
    if (rate > 1.0f)
        pointsPerSecond = rate;
}

void BreathGraph::setStats (int breaths, float removedSeconds, int monitorMode, float reductionDb)
{
    if (breaths != shownBreaths || std::abs (removedSeconds - shownRemoved) > 0.01f
        || monitorMode != shownMonitor || std::abs (reductionDb - shownReduction) > 0.01f)
    {
        shownBreaths = breaths;
        shownRemoved = removedSeconds;
        shownMonitor = monitorMode;
        shownReduction = reductionDb;
        repaint();
    }
}

void BreathGraph::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();

    drawPanel (g, r, 14.0f, pal::panel);

    auto header = r.reduced (18.0f, 0.0f).removeFromTop (36.0f);

    g.setColour (pal::amber);
    g.fillEllipse (header.getX(), header.getY() + 15.0f, 6.0f, 6.0f);

    g.setColour (pal::text);
    g.setFont (uiFont (12.0f, true));
    g.drawText ("INHALE MAP", (int) header.getX() + 13, (int) header.getY() + 8, 140, 20,
                juce::Justification::centredLeft, false);

    juce::String summary;

    if (shownBreaths == 0)
        summary = "waiting for a breath";
    else
        summary = juce::String (shownBreaths) + (shownBreaths == 1 ? " inhale" : " inhales")
                + sep() + juce::String (shownRemoved, 1) + " s taken out";

    if (const auto monitor = monitorLabel (shownMonitor); monitor.isNotEmpty())
        summary = monitor + sep() + summary;

    g.setColour (shownMonitor == 1 ? pal::amber : pal::dim);
    g.setFont (uiFont (11.5f, shownMonitor != 0));
    g.drawText (summary, header.withTrimmedLeft (150), juce::Justification::centredRight, false);

    auto plot = r.reduced (16.0f, 0.0f).withTrimmedTop (40.0f).withTrimmedBottom (26.0f);

    if (plot.getHeight() < 30.0f)
        return;

    auto caption = plot.removeFromBottom (16.0f);
    const float waveH = plot.getHeight() * 0.70f;
    const float laneH = plot.getHeight() - waveH - 8.0f;

    auto wave = plot.withHeight (waveH);
    auto lane = plot.withTrimmedTop (waveH + 8.0f).withHeight (laneH);

    g.setColour (pal::bg.withAlpha (0.5f));
    g.fillRoundedRectangle (plot, 8.0f);

    // One second grid.
    const float secondPx = plot.getWidth() / kWindowSeconds;

    for (int s = 1; s < (int) kWindowSeconds; ++s)
    {
        const float x = plot.getRight() - secondPx * (float) s;
        g.setColour (pal::stroke.withAlpha (0.45f));
        g.drawVerticalLine ((int) std::round (x), plot.getY() + 4.0f, plot.getBottom() - 4.0f);
    }

    // Time axis, under the plot rather than over the gain lane.
    g.setColour (pal::dim.withAlpha (0.8f));
    g.setFont (uiFont (9.5f));
    g.drawText (juce::String ((int) kWindowSeconds) + " s ago", caption.withTrimmedLeft (4.0f),
                juce::Justification::centredLeft, false);
    g.drawText ("now", caption.withTrimmedRight (4.0f), juce::Justification::centredRight, false);

    const int visible = juce::jlimit (1, juce::jmax (1, (int) points.size()),
                                      (int) std::lround (pointsPerSecond * kWindowSeconds));
    const int first = juce::jmax (0, (int) points.size() - visible);
    const int columns = juce::jmax (1, (int) plot.getWidth());

    if ((int) points.size() - first < 4)
    {
        g.setColour (pal::dim.withAlpha (0.7f));
        g.setFont (uiFont (13.0f));
        g.drawText ("Play the vocal and the breaths it finds appear here",
                    wave.toNearestInt(), juce::Justification::centred, false);
        return;
    }

    const float centreY = wave.getCentreY();
    const float half = wave.getHeight() * 0.5f - 6.0f;

    juce::Path gainFill, gainLine;
    bool started = false;

    // Region bands first, so the waveform and the gain line sit on top of them.
    {
        int runStart = -1;

        for (int x = 0; x <= columns; ++x)
        {
            bool breath = false;

            if (x < columns)
            {
                const int i0 = first + (int) ((float) x * (float) visible / (float) columns);
                const int i1 = juce::jmin ((int) points.size() - 1,
                                           first + (int) ((float) (x + 1) * (float) visible / (float) columns));

                for (int i = i0; i <= i1; ++i)
                    breath = breath || points[(size_t) i].breath;
            }

            if (breath && runStart < 0)
                runStart = x;
            else if (! breath && runStart >= 0)
            {
                const float x0 = plot.getX() + (float) runStart;
                const float x1 = plot.getX() + (float) x;
                const float w = juce::jmax (2.0f, x1 - x0);

                g.setColour (pal::amber.withAlpha (0.22f));
                g.fillRect (juce::Rectangle<float> (x0, wave.getY(), w, wave.getHeight()));
                g.setColour (pal::amber.withAlpha (0.8f));
                g.fillRect (juce::Rectangle<float> (x0, wave.getY(), w, 2.0f));
                g.setColour (pal::amber.withAlpha (0.45f));
                g.fillRect (juce::Rectangle<float> (x0, wave.getY(), 1.0f, wave.getHeight()));
                g.fillRect (juce::Rectangle<float> (x1 - 1.0f, wave.getY(), 1.0f, wave.getHeight()));
                runStart = -1;
            }
        }
    }

    for (int x = 0; x < columns; ++x)
    {
        const int i0 = first + (int) ((float) x * (float) visible / (float) columns);
        const int i1 = juce::jmin ((int) points.size() - 1,
                                   first + (int) ((float) (x + 1) * (float) visible / (float) columns));

        float level = 0.0f, gain = 1.0f;
        bool breath = false;

        for (int i = i0; i <= i1; ++i)
        {
            level = std::max (level, points[(size_t) i].level);
            gain = std::min (gain, points[(size_t) i].gain);
            breath = breath || points[(size_t) i].breath;
        }

        const float px = plot.getX() + (float) x;
        const float h = std::max (1.0f, level * half);

        g.setColour (breath ? pal::amber : pal::text.withAlpha (0.28f));
        g.fillRect (px, centreY - h, 1.0f, h * 2.0f);

        const float y = laneY (lane, 20.0f * std::log10 (std::max (gain, 1.0e-3f)));

        if (! started)
        {
            gainFill.startNewSubPath (px, lane.getY());
            gainFill.lineTo (px, y);
            gainLine.startNewSubPath (px, y);
            started = true;
        }
        else
        {
            gainFill.lineTo (px, y);
            gainLine.lineTo (px, y);
        }
    }

    if (started)
    {
        gainFill.lineTo (plot.getRight(), lane.getY());
        gainFill.closeSubPath();

        g.setColour (pal::amber.withAlpha (0.16f));
        g.fillPath (gainFill);

        g.setColour (pal::amber);
        g.strokePath (gainLine, juce::PathStrokeType (1.4f));
    }

    // The lane's references, dotted so they never read as a detection: 0 dB at
    // the top, and the Reduction setting, which is the deepest any cut goes
    // (a borderline breath is cut less).
    {
        const float dashes[] = { 2.0f, 4.0f };
        const float setY = laneY (lane, shownReduction);

        g.setColour (pal::stroke);
        g.drawDashedLine ({ lane.getX(), lane.getY(), lane.getRight(), lane.getY() }, dashes, 2, 1.0f);

        g.setFont (uiFont (9.5f));

        if (shownReduction < -0.5f && lane.getHeight() > 30.0f)
        {
            g.setColour (pal::amber.withAlpha (0.45f));
            g.drawDashedLine ({ lane.getX(), setY, lane.getRight(), setY }, dashes, 2, 1.0f);

            g.setColour (pal::amber.withAlpha (0.85f));
            const float labelY = juce::jmin (setY + 1.0f, lane.getBottom() - 12.0f);
            g.drawText (juce::String (shownReduction, 1) + " dB set",
                        juce::Rectangle<float> (lane.getX() + 4.0f, labelY, 90.0f, 12.0f),
                        juce::Justification::centredLeft, false);
        }
    }

    // Legend.
    auto legend = r.reduced (18.0f, 0.0f).removeFromBottom (22.0f);
    const float chipY = legend.getCentreY();

    const juce::String labels[] = { "vocal", "inhale found", "gain taken (0 to -30 dB)" };
    const juce::Colour chips[] = { pal::text.withAlpha (0.30f), pal::amber.withAlpha (0.85f),
                                   pal::amber.withAlpha (0.5f) };
    const float widths[] = { 52.0f, 98.0f, 170.0f };

    g.setFont (uiFont (10.0f));
    float lx = legend.getX();

    for (int i = 0; i < 3; ++i)
    {
        g.setColour (chips[i]);
        g.fillRect (lx, chipY - 3.0f, 12.0f, 6.0f);
        g.setColour (pal::dim);
        g.drawText (labels[i], juce::Rectangle<float> (lx + 17.0f, chipY - 7.0f, widths[i], 14.0f),
                    juce::Justification::centredLeft, false);
        lx += 17.0f + widths[i] + 12.0f;
    }
}

} // namespace bl::ui
