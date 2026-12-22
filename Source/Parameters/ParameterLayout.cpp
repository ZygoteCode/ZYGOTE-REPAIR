#include "Parameters/ParameterLayout.h"

namespace zygote::params
{
using namespace juce;
using repair::ModuleId;
using repair::Param;
using repair::Unit;

namespace
{
    bool isShared (Param p, repair::Common c)
    {
        const auto m = repair::paramInfo (p).module;
        return m != ModuleId::Global && repair::commonParam (m, c) == p;
    }

    float parse (Unit unit, const String& text)
    {
        const auto s = text.trim().replaceCharacter (',', '.');
        if (s.equalsIgnoreCase ("off"))
            return 0.0f;
        float v = s.getFloatValue();
        if (unit == Unit::Hz && s.containsIgnoreCase ("k"))
            v *= 1000.0f;
        if (unit == Unit::Ms && s.containsIgnoreCase ("s") && ! s.containsIgnoreCase ("ms"))
            v *= 1000.0f;
        return v;
    }

    NormalisableRange<float> rangeOf (const repair::ParamInfo& info)
    {
        if (info.unit == Unit::Hz && info.minimum > 0.0f)
        {
            // Frequencies: equal steps of the control are equal intervals.
            return { info.minimum, info.maximum,
                     [] (float low, float high, float x) { return low * std::pow (high / low, x); },
                     [] (float low, float high, float v) { return std::log (v / low) / std::log (high / low); },
                     [] (float low, float high, float v) { return jlimit (low, high, v); } };
        }
        NormalisableRange<float> r (info.minimum, info.maximum);
        if (info.mid > info.minimum && info.mid < info.maximum)
            r.setSkewForCentre (info.mid);
        return r;
    }
} // namespace

String idOf (Param p) { return repair::paramInfo (p).id; }

String hostName (Param p)
{
    const auto& info = repair::paramInfo (p);
    return info.module == ModuleId::Global ? String (info.name) : String (repair::moduleName (info.module)) + " " + info.name;
}

String valueText (Param p, float v)
{
    const auto& info = repair::paramInfo (p);
    switch (info.unit)
    {
        case Unit::Percent: return String (roundToInt (v)) + " %";
        case Unit::Db: return (v > 0.05f && info.minimum < 0.0f ? "+" : "") + String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB";
        case Unit::Hz: return v >= 999.5f ? String (v / 1000.0f, 2) + " kHz" : (v < 99.95f ? String (v, 1) : String (roundToInt (v))) + " Hz";
        case Unit::Ms: return (v < 9.95f ? String (v, 1) : String (roundToInt (v))) + " ms";
        case Unit::Seconds: return String (v, 2) + " s";
        case Unit::Ratio: return String (v, 1) + " : 1";
        case Unit::Count: return String (roundToInt (v));
        case Unit::Choice: return StringArray::fromTokens (String (info.labels), "|", {})[roundToInt (v)];
        case Unit::Toggle: return v >= 0.5f ? "On" : "Off";
    }
    return String (v);
}

bool isMonitoringParameter (const String& parameterId)
{
    const auto p = repair::findParam (parameterId.toStdString());
    if (p == Param::Count)
        return false;
    return p == Param::Bypass || p == Param::Delta || p == Param::GainMatch || p == Param::NoiseLearn || p == Param::BleedLearn
           || isShared (p, repair::Common::Solo) || isShared (p, repair::Common::Listen) || isShared (p, repair::Common::Bypass);
}

bool isExcludedFromPresets (const String& parameterId) { return isMonitoringParameter (parameterId); }

AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    const auto make = [] (Param p) -> std::unique_ptr<RangedAudioParameter> {
        const auto& info = repair::paramInfo (p);
        const ParameterID pid { info.id, 1 };
        const auto name = hostName (p);
        switch (info.unit)
        {
            case Unit::Choice:
                return std::make_unique<AudioParameterChoice> (pid, name, StringArray::fromTokens (String (info.labels), "|", {}), roundToInt (info.defaultValue));
            case Unit::Toggle: return std::make_unique<AudioParameterBool> (pid, name, info.defaultValue >= 0.5f);
            case Unit::Count: return std::make_unique<AudioParameterInt> (pid, name, roundToInt (info.minimum), roundToInt (info.maximum), roundToInt (info.defaultValue));
            default: break;
        }
        const auto unit = info.unit;
        return std::make_unique<AudioParameterFloat> (
            pid, name, rangeOf (info), info.defaultValue,
            AudioParameterFloatAttributes()
                .withStringFromValueFunction ([p] (float v, int) { return valueText (p, v); })
                .withValueFromStringFunction ([unit] (const String& t) { return parse (unit, t); }));
    };
    // One group per module, in the order of the table: global controls first.
    auto global = std::make_unique<AudioProcessorParameterGroup> ("global", "Global", "|");
    std::array<std::unique_ptr<AudioProcessorParameterGroup>, (std::size_t) repair::kNumModules> groups;
    for (int m = 0; m < repair::kNumModules; ++m)
        groups[(std::size_t) m] = std::make_unique<AudioProcessorParameterGroup> (String (repair::moduleCode ((ModuleId) m)), repair::moduleName ((ModuleId) m), "|");
    for (int i = 0; i < repair::kNumParams; ++i)
    {
        const auto p = (Param) i;
        const auto m = repair::paramInfo (p).module;
        (m == ModuleId::Global ? *global : *groups[(std::size_t) m]).addChild (make (p));
    }
    layout.add (std::move (global));
    for (auto& g : groups)
        layout.add (std::move (g));
    return layout;
}

ParameterReader::ParameterReader (AudioProcessorValueTreeState& state)
{
    for (int i = 0; i < repair::kNumParams; ++i)
    {
        values[(std::size_t) i] = state.getRawParameterValue (repair::paramInfo ((Param) i).id);
        jassert (values[(std::size_t) i] != nullptr);
    }
}

void ParameterReader::read (repair::ParamSet& p) const noexcept
{
    for (int i = 0; i < repair::kNumParams; ++i)
        p.values[(std::size_t) i] = values[(std::size_t) i]->load (std::memory_order_relaxed);
}

} // namespace zygote::params
