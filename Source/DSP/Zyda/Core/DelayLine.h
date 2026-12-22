#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace zygote::dsp
{
/** Integer-sample delay line with a capacity fixed in prepare() (allocation happens there only).
    push() then read (delay) returns the sample written `delay` pushes ago (delay 0 = the sample
    just pushed). */
class DelayLine
{
public:
    void prepare (int maxDelaySamples)
    {
        buffer.assign ((std::size_t) std::max (1, maxDelaySamples + 1), 0.0);
        write = 0;
    }

    /** `value`: what read() returns until real samples get there. */
    void reset (double value = 0.0) noexcept
    {
        std::fill (buffer.begin(), buffer.end(), value);
        write = 0;
    }

    void push (double x) noexcept
    {
        write = (write + 1 == buffer.size()) ? 0 : write + 1;
        buffer[write] = x;
    }

    [[nodiscard]] double read (int delay) const noexcept
    {
        const std::size_t size = buffer.size();
        const std::size_t d = (std::size_t) std::clamp (delay, 0, (int) size - 1);
        return buffer[write >= d ? write - d : write + size - d]; // = (write + size - d) % size
    }

    [[nodiscard]] int capacity() const noexcept { return (int) buffer.size() - 1; }

private:
    std::vector<double> buffer;
    std::size_t write = 0;
};

/** Running maximum over the last N+1 samples (N = window, changeable up to the prepared
    capacity) with a monotonic queue: O(1) amortised per sample, no allocation after prepare().
    Used to hold gain-reduction demands for the duration of the lookahead, so that a reduction
    starts before the event reaches the output and ends only once it has passed. */
class SlidingMax
{
public:
    void prepare (int maxWindow)
    {
        capacity = (std::size_t) std::max (1, maxWindow + 2);
        values.assign (capacity, 0.0);
        stamps.assign (capacity, 0);
        window = 0;
        reset();
    }

    void reset() noexcept
    {
        head = tail = count = 0;
        time = 0;
    }

    void setWindow (int windowSamples) noexcept { window = (long long) std::clamp (windowSamples, 0, (int) capacity - 2); }

    double process (double v) noexcept
    {
        ++time;
        // The two arrays by pointer: through the vectors the compiler reloads their address after every write.
        double* const value = values.data();
        long long* const stamp = stamps.data();
        if (const std::size_t newest = back(); count > 0 && value[newest] == v)
        {
            // The same value again (control-rate inputs repeat for many samples): popping and pushing it
            // would only move its time, and the elements before it are larger.
            stamp[newest] = time;
        }
        else
        {
            while (count > 0 && value[back()] <= v)
            {
                tail = back();
                --count;
            }
            value[tail] = v;
            stamp[tail] = time;
            tail = tail + 1 == capacity ? 0 : tail + 1;
            ++count;
        }
        while (stamps[head] < time - window)
        {
            head = head + 1 == capacity ? 0 : head + 1;
            --count;
        }
        return values[head];
    }

private:
    // Index arithmetic by comparison: these run dozens of times per sample, an integer division costs more than the rest.
    [[nodiscard]] std::size_t back() const noexcept { return tail == 0 ? capacity - 1 : tail - 1; }

    std::vector<double> values;
    std::vector<long long> stamps;
    std::size_t capacity = 1, head = 0, tail = 0, count = 0;
    long long time = 0, window = 0;
};

/** Lookahead shaping of a gain-reduction demand (dB, >= 0): running maximum over W + 1 samples
    followed by a moving average over W + 1 samples. With the audio delayed by W samples, a demand
    that appears in the sidechain at sample n0 is reached in full exactly when the event reaches
    the output (the average then covers W + 1 held values), is approached by a linear ramp over the
    W samples before it, and is released only after the event has passed. W = 0 is the identity.
    O(1) per sample; the running sum is recomputed exactly once per buffer cycle (no drift). */
class HoldAverage
{
public:
    void prepare (int maxWindow)
    {
        max.prepare (maxWindow);
        capacity = (std::size_t) std::max (1, maxWindow + 2);
        ring.assign (capacity, 0.0);
        window = 0;
        reset();
    }

    void reset() noexcept
    {
        max.reset();
        std::fill (ring.begin(), ring.end(), 0.0);
        write = 0;
        sum = 0.0;
    }

    void setWindow (int windowSamples) noexcept
    {
        const int w = std::clamp (windowSamples, 0, (int) capacity - 2);
        if (w == window)
            return;
        window = w;
        max.setWindow (w);
        recomputeSum();
    }

    [[nodiscard]] int getWindow() const noexcept { return window; }

    double process (double v) noexcept
    {
        const double m = max.process (v);
        write = (write + 1 == capacity) ? 0 : write + 1;
        const std::size_t span = (std::size_t) (window + 1);
        const double leaving = ring[write >= span ? write - span : write + capacity - span];
        ring[write] = m;
        if (window == 0)
        {
            sum = m;
            return m;
        }
        sum += m - leaving;
        if (write == 0)
            recomputeSum();
        return std::max (0.0, sum / (double) (window + 1));
    }

private:
    void recomputeSum() noexcept
    {
        sum = 0.0;
        for (int i = 0; i <= window; ++i)
            sum += ring[(write + capacity - (std::size_t) i) % capacity];
    }

    SlidingMax max;
    std::vector<double> ring;
    std::size_t capacity = 1, write = 0;
    int window = 0;
    double sum = 0.0;
};

} // namespace zygote::dsp
