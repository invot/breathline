#include "PluginEditor.h"
#include "ui/Logo.h"

#include <algorithm>
#include <cmath>

namespace bl
{

BreathlineEditor::BreathlineEditor (BreathlineProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      reductionTile (p.apvts, Param::Reduction, ui::pal::teal,
                     "How far each inhale is pulled down at its peak."),
      toleranceTile (p.apvts, Param::Tolerance, ui::pal::purple,
                     "How eagerly it looks. Higher finds softer and shorter breaths."),
      smoothTile (p.apvts, Param::Smooth, ui::pal::teal,
                  "Fade at each end, so the level never steps."),
      gapsTile (p.apvts, Param::GapsOnly, ui::pal::amber,
                "Only count a breath that follows a gap of silence."),
      deEssTile (p.apvts, Param::ExhaleReduction, ui::pal::purple,
                 "Maximum high-frequency reduction on sibilants."),
      monitorSwitch (p.apvts, Param::Listen)
{
    setLookAndFeel (&lookAndFeel);
    setOpaque (true);

    addAndMakeVisible (reductionTile);
    addAndMakeVisible (toleranceTile);
    addAndMakeVisible (smoothTile);
    addAndMakeVisible (gapsTile);
    addAndMakeVisible (deEssTile);
    addAndMakeVisible (inhaleButton);
    addAndMakeVisible (exhaleButton);
    for (auto* button : { &inhaleButton, &exhaleButton })
    {
        button->setClickingTogglesState (true);
        button->setColour (juce::TextButton::buttonOnColourId, ui::pal::teal);
    }
    inhaleButton.setTooltip ("Enable or disable inhale reduction independently of Exhale.");
    exhaleButton.setTooltip ("Enable or disable Exhale: a stereo-linked de-esser for harsh sibilants.");
    inhaleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        p.apvts, paramId (Param::InhaleEnabled), inhaleButton);
    exhaleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        p.apvts, paramId (Param::ExhaleEnabled), exhaleButton);
    addAndMakeVisible (graph);
    addAndMakeVisible (meter);
    addAndMakeVisible (monitorSwitch);
    addAndMakeVisible (bypassButton);

    bypassButton.setClickingTogglesState (true);
    bypassButton.setColour (juce::TextButton::buttonOnColourId, ui::pal::pink);
    bypassButton.setTooltip ("Plays the untouched input, whatever Listen is set to. "
                             "Still delayed by the same amount, so it stays in time.");
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.apvts, paramId (Param::Bypass), bypassButton);

    graph.setPointsPerSecond (processor.displayRate());

    setResizable (true, true);
    setResizeLimits (980, 600, 1500, 900);
    setSize (1120, 660);

    refreshLatencyText();
    timerCallback();
    startTimerHz (30);
}

BreathlineEditor::~BreathlineEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void BreathlineEditor::refreshLatencyText()
{
    const double sr = processor.getSampleRate();
    const int latency = processor.reportedLatency();

    juce::String next = "PDC --";

    if (sr > 0.0 && latency > 0)
        next = "PDC " + juce::String (1000.0 * (double) latency / sr, 0) + " ms" + ui::sep()
             + juce::String (sr / 1000.0, 1) + " kHz";

    if (next != latencyText)
    {
        latencyText = next;
        repaint (headerArea);
    }
}

void BreathlineEditor::timerCallback()
{
    const bool inhaleOn = inhaleButton.getToggleState();
    const bool exhaleOn = exhaleButton.getToggleState();
    inhaleButton.setButtonText (inhaleOn ? "INHALE ON" : "INHALE OFF");
    exhaleButton.setButtonText (exhaleOn ? "EXHALE ON" : "EXHALE OFF");
    juce::Component* const inhaleTiles[] = { &reductionTile, &toleranceTile, &smoothTile, &gapsTile };
    for (auto* tile : inhaleTiles)
    {
        tile->setEnabled (inhaleOn);
        tile->setAlpha (inhaleOn ? 1.0f : 0.45f);
    }
    deEssTile.setEnabled (exhaleOn);
    deEssTile.setAlpha (exhaleOn ? 1.0f : 0.45f);
    DisplayPoint point;
    bool added = false;
    float lowestGain = 1.0f;

    while (processor.drainDisplay (point))
    {
        graph.push (point);
        lowestGain = std::min (lowestGain, point.gain);
        added = true;
    }

    // Gain reduction for the header: the deepest cut heard since the last tick,
    // held briefly and released over about a quarter second.
    const float tickDb = juce::Decibels::gainToDecibels (std::min (lowestGain, processor.deEssGain()), -60.0f);
    shownReductionDb = std::min (tickDb, shownReductionDb * 0.85f);

    if (shownReductionDb > -0.05f)
        shownReductionDb = 0.0f;

    meter.setLevels (processor.inputMeter(), processor.outputMeter(), shownReductionDb);
    graph.setPointsPerSecond (processor.displayRate());

    const int listen = (int) std::lround (processor.apvts
                                              .getRawParameterValue (paramId (Param::Listen))
                                              ->load());
    graph.setStats (processor.breathCount(), processor.removedSeconds(), listen,
                    processor.apvts.getRawParameterValue (paramId (Param::Reduction))->load());

    if (added)
        graph.repaint();

    refreshLatencyText();
}

void BreathlineEditor::paint (juce::Graphics& g)
{
    g.fillAll (ui::pal::bg);

    const auto header = headerArea.toFloat();
    ui::drawPanel (g, header, 14.0f, ui::pal::header);

    auto logo = juce::Rectangle<float> (header.getX() + 12.0f, header.getCentreY() - 15.0f, 30.0f, 30.0f);
    ui::drawLogoMark (g, logo);

    g.setColour (ui::pal::text);
    g.setFont (ui::uiFont (18.0f, true));
    g.drawText ("breathline", (int) logo.getRight() + 10, (int) logo.getY() - 2, 160, 20,
                juce::Justification::centredLeft, false);

    // Stops short of the listen switch, so a narrow window never overlaps them.
    const int subX = (int) logo.getRight() + 11;
    const int subW = juce::jmax (0, monitorSwitch.getX() - 12 - subX);

    g.setColour (ui::pal::dim);
    g.setFont (ui::uiFont (11.0f));
    g.drawFittedText (juce::String ("inhale + exhale") + ui::sep() + latencyText,
                      subX, (int) logo.getY() + 18, subW, 14,
                      juce::Justification::centredLeft, 1, 0.9f);
}

void BreathlineEditor::resized()
{
    auto b = getLocalBounds().reduced (14, 0);

    b.removeFromTop (10);
    headerArea = b.removeFromTop (58);
    b.removeFromTop (12);
    b.removeFromBottom (14);

    auto stages = b.removeFromTop (30);
    b.removeFromTop (6);
    auto tiles = b.removeFromTop (juce::jlimit (168, 196, b.getHeight() / 2));
    b.removeFromTop (12);
    graph.setBounds (b);

    {
        const int gap = 10;
        const int w = (tiles.getWidth() - gap * 4) / 5;
        inhaleButton.setBounds (stages.withWidth (132));
        exhaleButton.setBounds (stages.withTrimmedLeft (4 * (w + gap)).withWidth (w));
        auto row = tiles;

        juce::Component* const tileRow[] = { &reductionTile, &toleranceTile, &smoothTile, &gapsTile, &deEssTile };

        for (auto* tile : tileRow)
        {
            tile->setBounds (row.removeFromLeft (w));
            row.removeFromLeft (gap);
        }
    }

    auto h = headerArea.reduced (12, 0);
    bypassButton.setBounds (h.removeFromRight (78).withSizeKeepingCentre (78, 30));
    h.removeFromRight (8);
    meter.setBounds (h.removeFromRight (130).withSizeKeepingCentre (130, 42));
    h.removeFromRight (16);

    monitorSwitch.setBounds (headerArea.withSizeKeepingCentre (360, 34));
}

} // namespace bl
