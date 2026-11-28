#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace bl
{

enum class Param : int
{
    Bypass = 0,
    Reduction,
    Tolerance,
    Smooth,
    GapsOnly,
    Listen,
    InhaleEnabled,
    ExhaleEnabled,
    ExhaleReduction,
    Count
};

enum class ParamKind { Float, Choice, Bool };

struct ParamDef
{
    const char* id = "";
    const char* name = "";
    ParamKind kind = ParamKind::Float;
    float min = 0.0f, max = 1.0f, def = 0.0f, skew = 1.0f;
    const char* suffix = "";
    int decimals = 0;
    const char* choices[8] = {};
};

const ParamDef& paramDef (Param);
const char* paramId (Param);
juce::NormalisableRange<float> paramRange (Param);
juce::String formatParamValue (Param, float value);
juce::StringArray paramChoices (Param);

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace bl
