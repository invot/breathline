#pragma once

#include "PluginProcessor.h"
#include "ui/BreathGraph.h"
#include "ui/Widgets.h"

#include <memory>

namespace bl
{

/** One page: a header with the listen switch and meters, independent Inhale and Exhale stages,
    and the live map of what the detector found. */
class BreathlineEditor : public juce::AudioProcessorEditor,
                         private juce::Timer
{
public:
    explicit BreathlineEditor (BreathlineProcessor&);
    ~BreathlineEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    ui::MonitorSwitch& getMonitorSwitch() { return monitorSwitch; }

private:
    void timerCallback() override;
    void refreshLatencyText();

    BreathlineProcessor& processor;
    ui::BreathlineLNF lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };

    ui::KnobTile reductionTile, toleranceTile, smoothTile;
    ui::ToggleTile gapsTile;
    ui::KnobTile deEssTile;
    juce::TextButton inhaleButton { "INHALE" }, exhaleButton { "EXHALE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> inhaleAttachment, exhaleAttachment;
    ui::BreathGraph graph;
    ui::LevelMeter meter;
    ui::MonitorSwitch monitorSwitch;

    juce::TextButton bypassButton { "BYPASS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;

    juce::String latencyText = "PDC --";
    float shownReductionDb = 0.0f;
    juce::Rectangle<int> headerArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BreathlineEditor)
};

} // namespace bl
