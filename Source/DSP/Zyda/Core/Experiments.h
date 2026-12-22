#pragma once

/** Development only. In an experiment build (CMake option ZYGOTE_EXPERIMENTS, never used for a
    release) ZD_KNOB (name, value) reads the environment variable `name` once per process, so a
    design can be swept without rebuilding; in every other build it is the constant `value`. */
#if defined(ZYGOTE_EXPERIMENTS) && ZYGOTE_EXPERIMENTS
    #include <cstdlib>

namespace zygote::dsp::experiments
{
inline double readKnob (const char* name, double fallback) noexcept
{
    #if defined(_MSC_VER)
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s (&value, &length, name) != 0 || value == nullptr)
        return fallback;
    const double v = std::atof (value);
    std::free (value);
    return v;
    #else
    const char* value = std::getenv (name);
    return value != nullptr ? std::atof (value) : fallback;
    #endif
}
} // namespace zygote::dsp::experiments

    #define ZD_KNOB(name, value) ([] { static const double knobValue = ::zygote::dsp::experiments::readKnob (name, value); return knobValue; }())
#else
    #define ZD_KNOB(name, value) (value)
#endif
