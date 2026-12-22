#pragma once

#include "DSP/Core/MathUtils.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace zygote::repair
{
/** Integer delay for block processing; the delay can change at any time (the caller fades). */
class SampleDelay
{
public:
    void prepare (int maximum)
    {
        int size = 64;
        while (size < maximum + 2)
            size <<= 1;
        data.assign ((std::size_t) size, 0.0f);
        mask = size - 1;
        write = 0;
    }
    void reset() noexcept
    {
        std::fill (data.begin(), data.end(), 0.0f);
        write = 0;
    }
    void setDelay (int samples) noexcept { delay = std::clamp (samples, 0, mask); }
    [[nodiscard]] int getDelay() const noexcept { return delay; }

    /** out may alias in. */
    void process (const float* in, float* out, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = in[i];
            data[(std::size_t) write] = x;
            out[i] = data[(std::size_t) ((write - delay) & mask)];
            write = (write + 1) & mask;
        }
    }

    /** Like process(), reading a crossfade from `oldDelay` to the current delay; `position` counts the samples
        since the change and is advanced (no fade once it reaches `length`). */
    void processCrossfade (const float* in, float* out, int n, int oldDelay, int& position, int fade) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            data[(std::size_t) write] = in[i];
            const float now = data[(std::size_t) ((write - delay) & mask)];
            if (position < fade)
            {
                const float f = (float) position / (float) fade;
                const float old = data[(std::size_t) ((write - std::min (oldDelay, mask)) & mask)];
                out[i] = old + f * (now - old);
                ++position;
            }
            else
                out[i] = now;
            write = (write + 1) & mask;
        }
    }

private:
    std::vector<float> data;
    int mask = 0, write = 0, delay = 0;
};

/** Contiguous sliding window: the last `length` samples are always readable as one array. Pushing is
    amortised O(1): the storage holds several windows and is moved back when it is full. */
class SlidingWindow
{
public:
    void prepare (int maxLength, int maxPush)
    {
        length = maxLength;
        storage.assign ((std::size_t) (maxLength * 3 + maxPush), 0.0f);
        end = maxLength;
    }
    void reset() noexcept
    {
        std::fill (storage.begin(), storage.end(), 0.0f);
        end = length;
    }
    void push (const float* x, int n) noexcept
    {
        if (end + n > (int) storage.size())
        {
            std::memmove (storage.data(), storage.data() + end - length, sizeof (float) * (std::size_t) length);
            end = length;
        }
        std::copy (x, x + n, storage.begin() + end);
        end += n;
    }
    /** Pointer to the oldest of the last `count` samples (count <= prepared length). */
    [[nodiscard]] float* last (int count) noexcept { return storage.data() + end - count; }
    [[nodiscard]] const float* last (int count) const noexcept { return storage.data() + end - count; }

private:
    std::vector<float> storage;
    int length = 0, end = 0;
};

/** One-pole parameter smoother evaluated per sample. */
class Smoothed
{
public:
    void prepare (double timeSeconds, double sampleRate) noexcept { a = onePoleCoefficient (timeSeconds, sampleRate); }
    void snap (double v) noexcept { value = target = v; }
    void setTarget (double v) noexcept { target = v; }
    [[nodiscard]] double next() noexcept
    {
        value = target + a * (value - target);
        return value;
    }
    [[nodiscard]] bool settled() const noexcept { return std::abs (value - target) < 1.0e-6; }
    [[nodiscard]] double current() const noexcept { return value; }
    [[nodiscard]] double goal() const noexcept { return target; }

private:
    double value = 0.0, target = 0.0, a = 0.0;
};

} // namespace zygote::repair
