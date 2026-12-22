#pragma once

#include "DSP/Zyda/Engine/ZSCI/ZydaParameters.h"

#include <span>
#include <string_view>

namespace zygote::dsp
{
/** One user parameter: the single source of truth for the plugin layout (IDs, names, ranges,
    defaults), the presets, the offline renderer and the documentation. Values are in real units
    (dB, ms, Hz, %, choice index, 0/1 for switches). */
struct ParamSpec
{
    enum class Kind { Float, Choice, Switch };

    const char* id;
    const char* name;
    const char* group;
    Kind kind;
    double min, max, defaultValue;
    double centre;              // skew centre for long ranges (0 = linear)
    const char* unit;
    std::span<const char* const> choices;
    void (*apply) (ZydaParameters&, double);
    double (*read) (const ZydaParameters&);
};

/** All parameters, in display order. */
std::span<const ParamSpec> parameterSpecs() noexcept;

/** Looks a parameter up by ID (nullptr if unknown). */
const ParamSpec* findParameter (std::string_view id) noexcept;

/** Sets a parameter by ID, clamped to its range; false if the ID is unknown. */
bool setParameter (ZydaParameters& p, std::string_view id, double value) noexcept;

/** True for the parameters that act only through the threshold stages. The S Leveler takes the place
    of those stages, so while it is on these change nothing and the editor dims them. */
bool replacedByLeveler (std::string_view id) noexcept;

} // namespace zygote::dsp
