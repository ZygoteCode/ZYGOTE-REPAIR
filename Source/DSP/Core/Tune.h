#pragma once

/** ZR_TUNED (name, value): an internal constant. In development builds (ZYGOTE_TUNING=ON) the offline renderer
    can override it (--tune name=value), so the validation scripts can search values without recompiling. In
    every other build it is the literal value and nothing else. */
#ifdef ZYGOTE_TUNING
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
namespace zygote::repair
{
struct Tuning
{
    std::vector<std::pair<std::string, double>> values;
    std::uint64_t generation = 1; // raised whenever `values` changes
    std::vector<float> dump;      // what a detector saw, for the training of its network (--dump file)
    [[nodiscard]] double find (const char* name, double fallback) const
    {
        for (const auto& [k, v] : values)
            if (k == name)
                return v;
        return fallback;
    }
};
inline Tuning& tuning() noexcept
{
    static thread_local Tuning t;
    return t;
}
} // namespace zygote::repair
#define ZR_TUNED(name, value)                                                 \
    ([]() -> double {                                                         \
        static thread_local std::uint64_t seen = 0;                           \
        static thread_local double v = 0.0;                                   \
        auto& t = ::zygote::repair::tuning();                                 \
        if (seen != t.generation)                                             \
        {                                                                     \
            seen = t.generation;                                              \
            v = t.find (#name, (value));                                      \
        }                                                                     \
        return v;                                                             \
    }())
#else
#define ZR_TUNED(name, value) ((double) (value))
#endif
