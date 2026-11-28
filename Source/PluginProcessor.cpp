#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace bl
{

BreathlineProcessor::BreathlineProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    for (int i = 0; i < (int) Param::Count; ++i)
        cached[(size_t) i] = apvts.getRawParameterValue (paramId ((Param) i));
}

bool BreathlineProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();

    const bool inOk = in == juce::AudioChannelSet::mono()
                   || in == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::mono()
                    || out == juce::AudioChannelSet::stereo();

    return inOk && outOk && ! in.isDisabled() && ! out.isDisabled();
}

void BreathlineProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    monoScratch.assign ((size_t) std::max (16, samplesPerBlock), 0.0f);
    setLatencySamples (engine.latencySamples());
}

void BreathlineProcessor::releaseResources()
{
    engine.reset();
}

BreathSettings BreathlineProcessor::buildSettings() const
{
    const auto v = [this] (Param p)
    {
        return cached[(size_t) p]->load (std::memory_order_relaxed);
    };

    BreathSettings s;
    s.inhaleEnabled = v (Param::InhaleEnabled) > 0.5f;
    s.exhaleEnabled = v (Param::ExhaleEnabled) > 0.5f;
    s.exhaleReductionDb = v (Param::ExhaleReduction);
    s.reductionDb = v (Param::Reduction);
    s.tolerance = v (Param::Tolerance) * 0.01f;
    s.smoothMs = v (Param::Smooth);
    s.gapsOnly = v (Param::GapsOnly) > 0.5f;
    return s;
}

MonitorMode BreathlineProcessor::monitorMode() const
{
    const int index = (int) std::lround (cached[(size_t) Param::Listen]->load (std::memory_order_relaxed));

    switch (index)
    {
        case 1:  return MonitorMode::removed;
        case 2:  return MonitorMode::original;
        default: return MonitorMode::result;
    }
}

void BreathlineProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int n = buffer.getNumSamples();
    const int channels = buffer.getNumChannels();

    if (n <= 0)
        return;

    const bool bypass = cached[(size_t) Param::Bypass]->load (std::memory_order_relaxed) > 0.5f;
    const auto settings = buildSettings();
    const auto monitor = monitorMode();

    if (channels >= 2)
    {
        auto* l = buffer.getWritePointer (0);
        auto* r = buffer.getWritePointer (1);

        if (getTotalNumInputChannels() < 2)
            buffer.copyFrom (1, 0, buffer, 0, 0, n);

        engine.process (l, r, n, settings, monitor, bypass);

        if (getTotalNumOutputChannels() == 1)
            for (int i = 0; i < n; ++i)
                l[i] = 0.5f * (l[i] + r[i]);

        for (int ch = 2; ch < channels; ++ch)
            buffer.clear (ch, 0, n);
    }
    else
    {
        auto* l = buffer.getWritePointer (0);

        if ((int) monoScratch.size() < n)
            monoScratch.resize ((size_t) n);

        std::copy (l, l + n, monoScratch.begin());
        engine.process (l, monoScratch.data(), n, settings, monitor, bypass);
    }
}

juce::AudioProcessorEditor* BreathlineProcessor::createEditor()
{
    return new BreathlineEditor (*this);
}

void BreathlineProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::MemoryOutputStream out (destData, true);
    state.writeToStream (out);
}

void BreathlineProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto tree = juce::ValueTree::readFromData (data, (size_t) sizeInBytes);

    if (tree.isValid() && tree.hasType (apvts.state.getType()))
    {
        // Sessions saved before the two stages existed retain their original sound.
        for (const auto p : { Param::InhaleEnabled, Param::ExhaleEnabled, Param::ExhaleReduction })
        {
            if (! tree.getChildWithProperty ("id", paramId (p)).isValid())
            {
                juce::ValueTree parameter ("PARAM");
                parameter.setProperty ("id", paramId (p), nullptr);
                parameter.setProperty ("value", paramDef (p).def, nullptr);
                tree.appendChild (parameter, nullptr);
            }
        }
        apvts.replaceState (tree);
    }
}

} // namespace bl

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new bl::BreathlineProcessor();
}
