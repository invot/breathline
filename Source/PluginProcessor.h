#pragma once

#include "Parameters.h"
#include "core/BreathEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <vector>

namespace bl
{

class BreathlineEditor;

class BreathlineProcessor : public juce::AudioProcessor
{
public:
    BreathlineProcessor();
    ~BreathlineProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "breathline"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    bool isBusesLayoutSupported (const BusesLayout&) const override;

    juce::AudioProcessorValueTreeState apvts;

    // ---- editor helpers -------------------------------------------------
    float deEssGain() const { return engine.deEssGain(); }
    float inputMeter() const  { return engine.inputLevel(); }
    float outputMeter() const { return engine.outputLevel(); }
    int breathCount() const   { return engine.breathCount(); }
    float removedSeconds() const { return engine.removedSeconds(); }
    int reportedLatency() const { return engine.latencySamples(); }
    float displayRate() const { return engine.displayRate(); }
    bool drainDisplay (DisplayPoint& point) { return engine.popDisplay (point); }

private:
    BreathSettings buildSettings() const;
    MonitorMode monitorMode() const;

    std::array<std::atomic<float>*, (size_t) Param::Count> cached {};

    BreathEngine engine;
    std::vector<float> monoScratch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BreathlineProcessor)
};

} // namespace bl
