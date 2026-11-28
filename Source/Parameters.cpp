#include "Parameters.h"

#include <cmath>
#include <iterator>

namespace bl
{

namespace
{
    constexpr ParamKind F = ParamKind::Float;
    constexpr ParamKind C = ParamKind::Choice;
    constexpr ParamKind B = ParamKind::Bool;

    const ParamDef defs[] =
    {
        { "bypass",    "Bypass",           B, 0, 1, 0, 1, "", 0 },
        { "reduction", "Reduction",        F, -30, 0, -15, 1, "dB", 1 },
        { "tolerance", "Tolerance",        F, 0, 100, 58, 1, "%", 0 },
        { "smooth",    "Smooth",           F, 5, 120, 30, 1, "ms", 0 },
        { "gapsOnly",  "Between phrases",  B, 0, 1, 1, 1, "", 0 },
        { "listen",    "Listen",           C, 0, 2, 0, 1, "", 0,
          { "Result", "Removed", "Original" } },
        { "inhaleEnabled", "Inhale", B, 0, 1, 1, 1, "", 0 },
        { "exhaleEnabled", "Exhale", B, 0, 1, 0, 1, "", 0 },
        { "exhaleReduction", "De-ess", F, -18, 0, -9, 1, "dB", 1 }
    };

    static_assert (std::size (defs) == (size_t) Param::Count, "parameter table size");
}

const ParamDef& paramDef (Param p)
{
    const int i = (int) p;
    return defs[(size_t) (i >= 0 && i < (int) Param::Count ? i : 0)];
}

const char* paramId (Param p)
{
    return paramDef (p).id;
}

juce::NormalisableRange<float> paramRange (Param p)
{
    const auto& d = paramDef (p);
    return juce::NormalisableRange<float> (d.min, d.max, 0.0f, d.skew > 0.0f ? d.skew : 1.0f);
}

juce::StringArray paramChoices (Param p)
{
    juce::StringArray out;

    for (const auto* c : paramDef (p).choices)
        if (c != nullptr && *c != 0)
            out.add (c);

    return out;
}

juce::String formatParamValue (Param p, float value)
{
    const auto& d = paramDef (p);

    if (d.kind == ParamKind::Bool)
        return value >= 0.5f ? "On" : "Off";

    if (d.kind == ParamKind::Choice)
    {
        const auto choices = paramChoices (p);
        const int index = juce::jlimit (0, choices.size() - 1, (int) std::lround (value));
        return choices.isEmpty() ? juce::String (index) : choices[index];
    }

    const juce::String suffix = d.suffix;

    if (suffix == "%")
        return juce::String (juce::roundToInt (value)) + "%";

    if (suffix == "dB")
        return (value > 0.0f ? "+" : "") + juce::String (value, 1) + " dB";

    if (suffix == "ms")
        return juce::String (juce::roundToInt (value)) + " ms";

    return juce::String (value, d.decimals);
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (int i = 0; i < (int) Param::Count; ++i)
    {
        const auto p = (Param) i;
        const auto& d = defs[(size_t) i];
        const juce::String id = d.id;
        const juce::String name = d.name;

        if (d.kind == ParamKind::Bool)
        {
            layout.add (std::make_unique<juce::AudioParameterBool> (id, name, d.def >= 0.5f));
        }
        else if (d.kind == ParamKind::Choice)
        {
            const auto choices = paramChoices (p);
            layout.add (std::make_unique<juce::AudioParameterChoice> (
                id, name, choices, juce::jlimit (0, choices.size() - 1, (int) std::lround (d.def))));
        }
        else
        {
            auto attrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                [p] (float v, int) { return formatParamValue (p, v); });

            layout.add (std::make_unique<juce::AudioParameterFloat> (
                id, name, paramRange (p), d.def, attrs));
        }
    }

    return layout;
}

} // namespace bl
