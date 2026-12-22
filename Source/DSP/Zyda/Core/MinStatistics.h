#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace zygote::dsp
{
/** Running minimum of a level (dB) over the last kSubWindows * subWindow seconds, kept as
    sub-window minima (O(1) per sample, no allocation): the "minimum statistics" principle of
    R. Martin (2001) for noise-floor tracking. Returns `fallback` until a value has been seen. */
class MinStatistics
{
public:
    static constexpr int kSubWindows = 32;

    void prepare (double sampleRate, double windowSeconds = 8.0) noexcept
    {
        subWindowSamples = std::max (1, (int) std::lround (windowSeconds / kSubWindows * sampleRate));
        reset();
    }

    void reset() noexcept
    {
        ring.fill (kNone);
        subMin = ringMin = kNone;
        subCount = write = filled = 0;
    }

    double process (double levelDb) noexcept
    {
        subMin = std::min (subMin, levelDb);
        if (++subCount >= subWindowSamples)
        {
            ring[(std::size_t) write] = subMin;
            write = (write + 1) % kSubWindows;
            filled = std::min (filled + 1, kSubWindows);
            ringMin = kNone;
            for (int i = 0; i < filled; ++i)
                ringMin = std::min (ringMin, ring[(std::size_t) i]);
            subMin = kNone;
            subCount = 0;
        }
        return value();
    }

    [[nodiscard]] double value (double fallback = -120.0) const noexcept
    {
        const double m = std::min (ringMin, subMin);
        return m < kNone ? m : fallback;
    }

private:
    static constexpr double kNone = 1.0e9;
    std::array<double, kSubWindows> ring {};
    double subMin = kNone, ringMin = kNone;
    int subWindowSamples = 1, subCount = 0, write = 0, filled = 0;
};

} // namespace zygote::dsp
