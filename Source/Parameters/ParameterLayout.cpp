#include "Parameters/ParameterLayout.h"

#include <algorithm>
#include <numeric>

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

namespace
{
    /** A choice that got more items after it had been published. Hosts store automation as a position from 0 to 1, so every old item
        keeps its position, and each new one takes the middle between two of them. */
    class GrownChoice final : public RangedAudioParameter
    {
    public:
        GrownChoice (const ParameterID& id, const String& nameIn, StringArray items, int defaultIndex, int published)
            : RangedAudioParameter (id, nameIn), labels (std::move (items)), range (0.0f, (float) (labels.size() - 1), [this] (float, float, float x) { return (float) indexAt (x); }, [this] (float, float, float v) { return positions[(std::size_t) jlimit (0, labels.size() - 1, roundToInt (v))]; }, [] (float low, float high, float v) { return jlimit (low, high, (float) roundToInt (v)); }), start (defaultIndex), value ((float) defaultIndex)
        {
            jassert (published > 1 && labels.size() <= 2 * published - 1);
            for (int i = 0; i < labels.size(); ++i) // from the middle outwards: the best place is the one hosts step through first
                positions.push_back (i < published ? (float) i / (float) (published - 1) : ((float) ((published - 1) / 2 + (i - published)) + 0.5f) / (float) (published - 1));
        }
        const NormalisableRange<float>& getNormalisableRange() const override { return range; }
        [[nodiscard]] const StringArray& getLabels() const noexcept { return labels; }
        [[nodiscard]] StringArray getOrdered() const
        {
            std::vector<int> order (positions.size());
            std::iota (order.begin(), order.end(), 0);
            std::sort (order.begin(), order.end(), [this] (int a, int b) { return positions[(std::size_t) a] < positions[(std::size_t) b]; });
            StringArray s;
            for (const int i : order)
                s.add (labels[i]);
            return s;
        }

    private:
        [[nodiscard]] int indexAt (float x) const
        {
            int best = 0;
            for (int i = 1; i < (int) positions.size(); ++i)
                if (std::abs (positions[(std::size_t) i] - x) < std::abs (positions[(std::size_t) best] - x))
                    best = i;
            return best;
        }
        float getValue() const override { return convertTo0to1 (value.load()); }
        void setValue (float x) override { value = convertFrom0to1 (x); }
        float getDefaultValue() const override { return convertTo0to1 ((float) start); }
        int getNumSteps() const override { return labels.size(); }
        bool isDiscrete() const override { return true; }
        String getText (float x, int) const override { return labels[indexAt (x)]; }
        float getValueForText (const String& text) const override { return convertTo0to1 ((float) jmax (0, labels.indexOf (text, true))); }

        StringArray labels;
        std::vector<float> positions;
        NormalisableRange<float> range;
        int start;
        std::atomic<float> value;
    };
} // namespace

String idOf (Param p) { return repair::paramInfo (p).id; }

StringArray choicesOf (const RangedAudioParameter& p)
{
    if (const auto* c = dynamic_cast<const AudioParameterChoice*> (&p))
        return c->choices;
    if (const auto* g = dynamic_cast<const GrownChoice*> (&p))
        return g->getOrdered();
    return {};
}

int valueOfChoice (const RangedAudioParameter& p, const String& name)
{
    if (const auto* g = dynamic_cast<const GrownChoice*> (&p))
        return g->getLabels().indexOf (name, true);
    return choicesOf (p).indexOf (name, true);
}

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
    return p == Param::Bypass || p == Param::Delta || p == Param::GainMatch || p == Param::Networks || p == Param::NoiseLearn || p == Param::BleedLearn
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
            {
                const auto labels = StringArray::fromTokens (String (info.labels), "|", {});
                // What version 0.1 had of a choice that has more items now.
                if (const int published = p == Param::ClipMethod ? 4 : (p == Param::MouthEngine ? 2 : 0); published > 0)
                    return std::make_unique<GrownChoice> (pid, name, labels, roundToInt (info.defaultValue), published);
                // Other networks cannot be exchanged while the sound runs.
                return std::make_unique<AudioParameterChoice> (pid, name, labels, roundToInt (info.defaultValue), AudioParameterChoiceAttributes().withAutomatable (p != Param::Networks));
            }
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
