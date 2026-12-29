#include "DSP/Engine/Parameters.h"

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
namespace
{
    constexpr const char* kListenLabels = "Off|Removed|Detector";
    constexpr const char* kChannelLabels = "Linked|Dual Mono|Mid / Side|Mid Only|Side Only";
    constexpr const char* kLaneLabels = "Main|A|B";

    constexpr ParamInfo kTable[] = {
#define ZR_FLOAT(e, id, name, module, lo, hi, def, mid, unit) \
    { id, name, ModuleId::module, (float) (lo), (float) (hi), (float) (def), (float) (mid), Unit::unit, "" },
#define ZR_CHOICE(e, id, name, module, def, labels) \
    { id, name, ModuleId::module, 0.0f, -1.0f, (float) (def), 0.0f, Unit::Choice, labels },
#define ZR_BOOL(e, id, name, module, def) \
    { id, name, ModuleId::module, 0.0f, 1.0f, (float) (def), 0.0f, Unit::Toggle, "" },
#define ZR_COMMON(p, id, module, order) \
    { id "On", "On", ModuleId::module, 0.0f, 1.0f, 0.0f, 0.0f, Unit::Toggle, "" }, \
    { id "Bypass", "Bypass", ModuleId::module, 0.0f, 1.0f, 0.0f, 0.0f, Unit::Toggle, "" }, \
    { id "Solo", "Solo", ModuleId::module, 0.0f, 1.0f, 0.0f, 0.0f, Unit::Toggle, "" }, \
    { id "Listen", "Listen", ModuleId::module, 0.0f, 2.0f, 0.0f, 0.0f, Unit::Choice, kListenLabels }, \
    { id "Mix", "Dry / Wet", ModuleId::module, 0.0f, 100.0f, 100.0f, 0.0f, Unit::Percent, "" }, \
    { id "In", "In Gain", ModuleId::module, -24.0f, 24.0f, 0.0f, 0.0f, Unit::Db, "" }, \
    { id "Out", "Out Gain", ModuleId::module, -24.0f, 24.0f, 0.0f, 0.0f, Unit::Db, "" }, \
    { id "Channels", "Channels", ModuleId::module, 0.0f, 4.0f, 0.0f, 0.0f, Unit::Choice, kChannelLabels }, \
    { id "Lane", "Lane", ModuleId::module, 0.0f, 2.0f, 0.0f, 0.0f, Unit::Choice, kLaneLabels }, \
    { id "Order", "Order", ModuleId::module, 1.0f, 12.0f, (float) (order), 0.0f, Unit::Count, "" },
#include "DSP/Engine/ParameterTable.def"
#undef ZR_FLOAT
#undef ZR_CHOICE
#undef ZR_BOOL
#undef ZR_COMMON
    };
    static_assert (sizeof (kTable) / sizeof (kTable[0]) == (std::size_t) kNumParams);

    /** The choice maxima are the number of labels minus one: filled once here. */
    struct Table
    {
        std::array<ParamInfo, (std::size_t) kNumParams> info {};
        std::array<int, (std::size_t) kNumModules> firstCommon {};
        Table() noexcept
        {
            for (int i = 0; i < kNumParams; ++i)
            {
                auto& p = info[(std::size_t) i];
                p = kTable[i];
                if (p.unit == Unit::Choice)
                {
                    int n = 0;
                    for (const char* c = p.labels; *c != 0; ++c)
                        n += *c == '|' ? 1 : 0;
                    p.maximum = (float) n;
                }
                if (p.module != ModuleId::Global && std::string_view (p.name) == "On")
                    firstCommon[(std::size_t) p.module] = i;
            }
        }
    };
    const Table& table() noexcept
    {
        static const Table t;
        return t;
    }
} // namespace

const ParamInfo& paramInfo (Param p) noexcept { return table().info[(std::size_t) p]; }

Param findParam (std::string_view id) noexcept
{
    for (int i = 0; i < kNumParams; ++i)
        if (id == table().info[(std::size_t) i].id)
            return (Param) i;
    return Param::Count;
}

const char* moduleName (ModuleId m) noexcept
{
    static constexpr const char* names[] = { "De-Clip", "De-Click", "De-Crackle", "De-Hum", "De-Plosive", "De-Wind", "De-Bleed",
                                             "De-Noise", "De-Reverb", "Mouth De-Click", "De-Breath", "De-Ess", "Global" };
    return names[(std::size_t) m];
}

const char* moduleCode (ModuleId m) noexcept
{
    static constexpr const char* names[] = { "Z-DECLIP", "Z-DECLICK", "Z-DECRACKLE", "Z-DEHUM", "Z-DEPLOSIVE", "Z-DEWIND", "Z-DEBLEED",
                                             "Z-DENOISE", "Z-DEREVERB", "Z-MOUTH", "Z-DEBREATH", "Z-DEESS", "Z-CORE" };
    return names[(std::size_t) m];
}

Param commonParam (ModuleId m, Common c) noexcept { return (Param) (table().firstCommon[(std::size_t) m] + (int) c); }

ParamSet::ParamSet() noexcept
{
    for (int i = 0; i < kNumParams; ++i)
        values[(std::size_t) i] = paramInfo ((Param) i).defaultValue;
}

int ParamSet::version() const noexcept
{
    const int v = choice (Param::Networks);
    return v == 0 ? kNow : v;
}

void ParamSet::set (Param p, double value) noexcept
{
    const auto& info = paramInfo (p);
    if (! std::isfinite (value))
        value = info.defaultValue;
    values[(std::size_t) p] = std::clamp ((float) value, info.minimum, info.maximum);
}

bool inUse (Param p, const ParamSet& s) noexcept
{
    const int ess = s.choice (Param::EssMode); // Leveler, Adaptive, Wide, Split, Spectral, Hybrid
    // A network alone has one control: how much it may take away. (Without a model the signal processing works in its place,
    // with all of its controls.)
    // The networks know nothing but voices; De-Reverb has one for instruments as well. In Live the signal processing works beside those of version 0.1,
    // those of today were trained for it.
    const bool voice = s.choice (Param::Content) == 0, live = s.choice (Param::Quality) == 0, today = s.version() != 1;
    const bool alone = voice && (! live || today), instruments = ! voice && ! live && today;
    if (p >= Param::NoiseThreshold && p <= Param::NoiseArtifact && alone && s.choice (Param::NoiseMode) == 4)
        return false;
    if (p >= Param::ReverbCharacter && p <= Param::ReverbArtifact && (voice || instruments) && s.choice (Param::ReverbEngine) > 0)
        return false;
    if (p == Param::ReverbEarly && (alone || instruments) && s.choice (Param::ReverbEngine) == 1)
        return false;
    if (p >= Param::WindDetection && p <= Param::WindStereo && p != Param::WindReduction && alone && s.choice (Param::WindEngine) == 1)
        return false;
    if (p >= Param::BleedTarget && p <= Param::BleedLearn && p != Param::BleedLeakage && voice && s.choice (Param::BleedModel) == 3)
        return false;
    // Since version 0.4 no gain stands between the filter and the network behind it.
    if ((p == Param::BleedTarget || p == Param::BleedStrength || p == Param::BleedPreserve || p == Param::BleedStereo || p == Param::BleedArtifact) && voice && s.choice (Param::BleedModel) == 4 && s.version() >= 4)
        return false;
    if (p > Param::MouthEngine && p <= Param::MouthAdaptive && p != Param::MouthSensitivity && p != Param::MouthReduction && p != Param::MouthRepair && voice && ! live && s.choice (Param::MouthEngine) == 2 && s.version() < 3)
        return false;
    if (p >= Param::ClipMethod && p <= Param::ClipLookahead && p != Param::ClipSeverity && p != Param::ClipStrength && s.choice (Param::ClipShape) == 1)
        return false;
    switch (p)
    {
        case Param::ClipThreshold: return ! s.on (Param::ClipAuto);
        case Param::ClipTransient:
        case Param::ClipHarmonic: return s.choice (Param::ClipMethod) == 1 || s.choice (Param::ClipMethod) >= 3;
        case Param::ClipLookahead: return s.choice (Param::ClipMethod) != 0;
        case Param::HumFrequency: return s.choice (Param::HumMode) == 3;
        case Param::PlosiveAttack:
        case Param::PlosiveLookahead:
        case Param::PlosiveRebuild: return s.choice (Param::PlosiveEngine) == 1;
        case Param::PlosiveVoice: return s.choice (Param::PlosiveEngine) != 2;
        case Param::BleedCoherence: return s.choice (Param::BleedModel) != 2;
        case Param::BleedLearn: return s.choice (Param::BleedModel) == 1;
        case Param::BleedStereo: return s.choice (Param::BleedChannels) != 0;
        case Param::NoiseMusic: return s.choice (Param::NoiseMode) != 2;
        case Param::ReverbDecay: return ! s.on (Param::ReverbAuto);
        case Param::ReverbWidth: return s.choice (Param::ReverbMode) != 1;
        case Param::BreathLevel: return s.choice (Param::BreathMode) == 0;
        case Param::BreathReduction: return s.choice (Param::BreathMode) != 2;
        case Param::EssTarget:
        case Param::EssEvenness:
        case Param::EssLift:
        case Param::EssAhead: return ess == 0;
        case Param::EssWhistle: return ess <= 1;
        case Param::EssEngine: return ess <= 1 && s.version() >= 4;
        case Param::EssFrequency: return ess >= 2;
        case Param::EssFocus: return ess >= 3;
        case Param::EssThreshold:
        case Param::EssRatio: return ess != 0;
        case Param::EssBrightness: return ess != 0 && ess != 2;
        case Param::EssLookahead: return ess <= 3 && ! (ess <= 1 && s.version() >= 4 && s.choice (Param::EssEngine) == 1); // the network of Studio always hears 0.17 s ahead
        default: return true;
    }
}

} // namespace zygote::repair
