#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace zygote::repair
{
/** Quantile of the last values of many series at once, at constant cost: every series has a histogram, and a pointer into it
    that moves by a few steps per value (Huang, Yang and Tang 1979 for the median of an image). Values are counted in 128
    levels between `low` and `high`; inside a level the result is interpolated. prepare() allocates, the rest does not. */
class SlidingQuantile
{
public:
    static constexpr int kLevels = 128;

    void prepare (int seriesIn, int windowIn, float lowIn, float highIn)
    {
        series = seriesIn;
        window = windowIn;
        low = lowIn;
        step = (highIn - lowIn) / (float) kLevels;
        history.assign ((std::size_t) series * (std::size_t) window, 0);
        histogram.assign ((std::size_t) series * kLevels, 0);
        pointer.assign ((std::size_t) series, 0);
        below.assign ((std::size_t) series, 0);
        reset();
    }

    void reset() noexcept
    {
        std::fill (histogram.begin(), histogram.end(), (std::uint16_t) 0);
        std::fill (pointer.begin(), pointer.end(), 0);
        std::fill (below.begin(), below.end(), 0);
        count = at = 0;
    }

    [[nodiscard]] int size() const noexcept { return count; }

    /** One new value for the first n series; the oldest ones leave when `length` values are held. Every call uses the same n. */
    void push (const float* value, int n, int length, float quantile) noexcept
    {
        length = std::clamp (length, 1, window);
        const bool full = count >= length;
        const int oldest = (at + window - std::min (count, length)) % window;
        const float inverse = 1.0f / step;
        const int held = full ? length : count + 1;
        const float target = quantile * (float) held;
        for (int s = 0; s < n; ++s)
        {
            std::uint16_t* h = histogram.data() + (std::ptrdiff_t) s * kLevels;
            int& m = pointer[(std::size_t) s];
            int& b = below[(std::size_t) s];
            if (full)
            {
                const int old = history[(std::size_t) oldest * (std::size_t) series + (std::size_t) s];
                --h[old];
                b -= old < m ? 1 : 0;
            }
            const int level = (int) std::clamp ((value[s] - low) * inverse, 0.0f, (float) kLevels - 0.01f);
            history[(std::size_t) at * (std::size_t) series + (std::size_t) s] = (std::uint8_t) level;
            ++h[level];
            b += level < m ? 1 : 0;
            while (m > 0 && (float) b > target)
                b -= h[--m];
            while (m < kLevels - 1 && (float) (b + h[m]) <= target)
                b += h[m++];
        }
        at = (at + 1) % window;
        count = held;
        wanted = target;
    }

    [[nodiscard]] float get (int s) const noexcept
    {
        const int m = pointer[(std::size_t) s], inside = histogram[(std::size_t) s * kLevels + (std::size_t) m];
        const float part = inside > 0 ? std::clamp ((wanted - (float) below[(std::size_t) s]) / (float) inside, 0.0f, 1.0f) : 0.5f;
        return low + ((float) m + part) * step;
    }

private:
    int series = 0, window = 1, count = 0, at = 0;
    float low = 0.0f, step = 1.0f, wanted = 0.0f;
    std::vector<std::uint8_t> history;
    std::vector<std::uint16_t> histogram;
    std::vector<int> pointer, below;
};
} // namespace zygote::repair
