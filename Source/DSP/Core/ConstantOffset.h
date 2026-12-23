#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace zygote::repair
{
/** The constant offset of a converter disturbs every model of the signal. It is told from wind, bursts and hum by its steadiness:
    the means of the tenths of a second of the last three seconds agree with each other. Without one the samples stay as they are. */
class ConstantOffset
{
public:
    void prepare (double sampleRate) noexcept
    {
        length = std::max (1, (int) (0.1 * sampleRate));
        settle = (float) (1.0 - std::exp (-1.0 / (0.2 * sampleRate)));
        reset();
    }

    void reset() noexcept
    {
        sum = 0.0;
        count = at = filled = zeros = agreed = 0;
        wanted = taken = 0.0f;
    }

    float process (float x, bool on) noexcept
    {
        // A cut has no offset.
        zeros = x == 0.0f ? std::min (zeros + 1, kCut) : 0;
        if (zeros == kCut)
            return x;
        sum += x;
        if (++count == length)
        {
            means[(std::size_t) at] = (float) (sum / length);
            at = (at + 1) % kBlocks;
            filled = std::min (filled + 1, kBlocks);
            sum = 0.0;
            count = 0;
            judge();
        }
        const float goal = on ? wanted : 0.0f;
        if (goal == 0.0f && taken == 0.0f)
            return x;
        taken += settle * (goal - taken);
        if (goal == 0.0f && std::abs (taken) < 1.0e-7f)
            taken = 0.0f;
        return x - taken;
    }

    /** What is being taken out now. */
    float current() const noexcept { return zeros == kCut ? 0.0f : taken; }

private:
    static constexpr int kBlocks = 32, kCut = 64;

    void judge() noexcept
    {
        if (filled < 6)
            return;
        auto sorted = means;
        std::sort (sorted.begin(), sorted.begin() + filled);
        const float middle = sorted[(std::size_t) (filled / 2)];
        const float spread = sorted[(std::size_t) ((3 * filled) / 4)] - sorted[(std::size_t) (filled / 4)];
        const bool known = wanted != 0.0f;
        if (std::abs (middle) < (known ? 0.0004f : 0.001f) || spread > (known ? 0.5f : 0.25f) * std::abs (middle))
        {
            wanted = 0.0f;
            agreed = 0;
            return;
        }
        // The longer it stays, the more certain it is; a new recording in the same track starts again.
        agreed = known && std::abs (middle - wanted) < 0.25f * std::abs (wanted) ? std::min (agreed + 1, 200) : 1;
        wanted += (middle - wanted) / (float) agreed;
    }

    std::array<float, kBlocks> means {};
    double sum = 0.0;
    int length = 4800, count = 0, at = 0, filled = 0, zeros = 0, agreed = 0;
    float settle = 0.0f, wanted = 0.0f, taken = 0.0f;
};
} // namespace zygote::repair
