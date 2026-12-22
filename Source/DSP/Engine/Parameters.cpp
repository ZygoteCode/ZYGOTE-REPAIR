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

void ParamSet::set (Param p, double value) noexcept
{
    const auto& info = paramInfo (p);
    if (! std::isfinite (value))
        value = info.defaultValue;
    values[(std::size_t) p] = std::clamp ((float) value, info.minimum, info.maximum);
}

} // namespace zygote::repair
