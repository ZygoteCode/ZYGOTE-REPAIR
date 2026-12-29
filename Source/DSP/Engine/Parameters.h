#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace zygote::repair
{
/** The twelve repair modules. The default processing order is in the parameter table: almost this one, but the wind goes
    before the plosives, or every gust would look like one, and the room before the noise: its prediction wants the recording
    as it came. */
enum class ModuleId
{
    DeClip = 0,
    DeClick,
    DeCrackle,
    DeHum,
    DePlosive,
    DeWind,
    DeBleed,
    DeNoise,
    DeReverb,
    MouthDeClick,
    DeBreath,
    DeEss,
    Global // pseudo module: engine-wide parameters
};
inline constexpr int kNumModules = 12;

enum class Unit
{
    Percent,
    Db,
    Hz,
    Ms,
    Seconds,
    Ratio,
    Count,
    Choice,
    Toggle
};

/** Every parameter of the engine and of the plug-in (ParameterTable.def). */
enum class Param : int
{
#define ZR_FLOAT(e, id, name, module, lo, hi, def, mid, unit) e,
#define ZR_CHOICE(e, id, name, module, def, labels) e,
#define ZR_BOOL(e, id, name, module, def) e,
#define ZR_COMMON(p, id, module, order) \
    p##On, p##Bypass, p##Solo, p##Listen, p##Mix, p##In, p##Out, p##Channels, p##Lane, p##Order,
#include "DSP/Engine/ParameterTable.def"
#undef ZR_FLOAT
#undef ZR_CHOICE
#undef ZR_BOOL
#undef ZR_COMMON
    Count
};
inline constexpr int kNumParams = (int) Param::Count;

struct ParamInfo
{
    const char* id;
    const char* name;
    ModuleId module;
    float minimum, maximum, defaultValue;
    float mid;           // value at half travel, 0 = linear
    Unit unit;
    const char* labels;  // choices, separated by '|'
};

/** Descriptor of a parameter. */
[[nodiscard]] const ParamInfo& paramInfo (Param p) noexcept;
/** Parameter with this identifier, Param::Count when unknown. */
[[nodiscard]] Param findParam (std::string_view id) noexcept;
/** Display name of a module ("De-Noise") and its technical name ("Z-DENOISE"). */
[[nodiscard]] const char* moduleName (ModuleId m) noexcept;
[[nodiscard]] const char* moduleCode (ModuleId m) noexcept;

/** Position of the shared controls inside each module's block (same order as ZR_COMMON). */
enum class Common : int
{
    On = 0,
    Bypass,
    Solo,
    Listen,
    Mix,
    In,
    Out,
    Channels,
    Lane,
    Order,
    Count
};
/** Shared parameter of a module. */
[[nodiscard]] Param commonParam (ModuleId m, Common c) noexcept;

enum class Quality
{
    Live = 0,
    Balanced,
    Studio
};
enum class ChannelMode
{
    Linked = 0,
    DualMono,
    MidSide,
    MidOnly,
    SideOnly
};
enum class Lane
{
    Main = 0,
    A,
    B
};
enum class Listen
{
    Off = 0,
    Removed,
    Detector
};

/** A complete, plain-value parameter state. */
struct ParamSet
{
    std::array<float, (std::size_t) kNumParams> values {};

    ParamSet() noexcept;
    [[nodiscard]] float operator[] (Param p) const noexcept { return values[(std::size_t) p]; }
    float& operator[] (Param p) noexcept { return values[(std::size_t) p]; }
    [[nodiscard]] bool on (Param p) const noexcept { return values[(std::size_t) p] >= 0.5f; }
    [[nodiscard]] int choice (Param p) const noexcept { return (int) (values[(std::size_t) p] + 0.5f); }
    /** Whose networks and rules are wanted (Param::Networks), as a number that grows: 1 to 3 for versions 0.1 to 0.3, kNow for this one. What came with version 0.3 asks for
        version() >= 3, what is new for version() >= 4: so a session of an earlier version keeps its sound. */
    static constexpr int kNow = 4;
    [[nodiscard]] int version() const noexcept;
    /** Percentages as 0..1. */
    [[nodiscard]] double unit (Param p) const noexcept { return (double) values[(std::size_t) p] * 0.01; }
    [[nodiscard]] double get (Param p) const noexcept { return (double) values[(std::size_t) p]; }
    /** Sets a value clamped to the parameter's range. */
    void set (Param p, double value) noexcept;
};

/** False when the other settings leave this control without any effect (a frequency that is found automatically, a threshold
    of a function that has none). The interface dims it. A test renders both ends of every such control. */
[[nodiscard]] bool inUse (Param p, const ParamSet& s) noexcept;

} // namespace zygote::repair
