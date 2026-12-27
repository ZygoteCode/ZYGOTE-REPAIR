#pragma once

#include "DSP/Core/Simd.h"
#include "DSP/Impulse/ImpulseRepair.h"

namespace zygote::repair
{
/** Runs the impulse engine between 44.1 and 88.2 kHz whatever the rate of the track. An oversampled recording is predictable to
    its last bits: a model of it calls rounding noise an event and a click a detail. The recording itself is never resampled: the
    difference that the repair makes is, and what lies above half of the base rate fades out for the length of a repair. */
class BaseRateRepair
{
public:
    /** narrow: 2 or 4 for recordings that use only a half or a quarter of the band. */
    void prepare (double sampleRate, int maxBlock, int narrow = 1)
    {
        factor = 1;
        while (sampleRate / (2 * factor) >= 44000.0)
            factor *= 2;
        factor *= narrow;
        base = sampleRate / factor;
        length = kTaps * factor + 1;
        blockLength = maxBlock / factor + 2;
        if (factor == 1)
            return;
        taps.assign ((std::size_t) length, 0.0f);
        const double centre = 0.5 * (length - 1), cut = 1.0 / factor; // of half the full rate
        double sum = 0.0;
        for (int i = 0; i < length; ++i)
        {
            const double t = i - centre, u = t / centre;
            const double sinc = std::abs (t) < 1.0e-9 ? cut : std::sin (kPi * cut * t) / (kPi * t);
            const double w = bessel (7.9 * std::sqrt (std::max (0.0, 1.0 - u * u))) / bessel (7.9);
            taps[(std::size_t) i] = (float) (sinc * w);
            sum += sinc * w;
        }
        for (auto& t : taps)
            t = (float) (t / sum);
        // One phase of the interpolator after the other, newest sample last.
        lowLength = kTaps + 1;
        phases.assign ((std::size_t) (factor * lowLength), 0.0f);
        for (int p = 0; p < factor; ++p)
            for (int j = 0; j * factor + p < length; ++j)
                phases[(std::size_t) (p * lowLength + lowLength - 1 - j)] = taps[(std::size_t) (j * factor + p)] * (float) factor;
        for (auto& c : channel)
        {
            c.history.assign ((std::size_t) (2 * length), 0.0f);
            for (auto* v : { &c.change, &c.plain, &c.mask })
                v->assign ((std::size_t) (2 * lowLength), 0.0f);
            for (auto* v : { &c.low, &c.dry, &c.listen })
                v->assign ((std::size_t) blockLength, 0.0f);
            c.lowDelay.prepare ((int) (0.2 * base) + 1024);
            c.delay.prepare ((int) (0.2 * sampleRate) + 1024);
        }
    }

    void reset() noexcept
    {
        engine.reset();
        for (auto& c : channel)
        {
            for (auto* v : { &c.history, &c.change, &c.plain, &c.mask })
                std::fill (v->begin(), v->end(), 0.0f);
            c.lowDelay.reset();
            c.delay.reset();
            c.busy = 0;
        }
        position = phase = lowPosition = 0;
    }

    /** Rate the engine runs at: its settings are in samples of this rate. */
    [[nodiscard]] double rate() const noexcept { return base; }
    [[nodiscard]] int ratio() const noexcept { return factor; }
    [[nodiscard]] int latencyOf (const ImpulseSettings& s) const noexcept { return factor * s.latency() + (factor == 1 ? 0 : length - 1); }
    [[nodiscard]] int latency() const noexcept { return latencyOf (engine.settings()); }

    void configure (const ImpulseSettings& s) noexcept
    {
        engine.configure (s);
        if (factor > 1)
            for (auto& c : channel)
            {
                c.lowDelay.setDelay (s.latency());
                c.delay.setDelay (latency());
            }
    }

    /** ImpulseRepair::give, counted in samples of the full rate. */
    void give (int c, std::int64_t start, int count) noexcept
    {
        if (factor == 1)
            return engine.give (c, start, count);
        const std::int64_t half = (length - 1) / 2;
        engine.give (c, std::max<std::int64_t> (0, (start + half + 1) / factor - 1), std::max (1, count / factor + 1));
    }

    /** x[c]: n samples in place, delayed by latency(). pitchAt (time) and onEvent (time, length, event) count full-rate samples from
        the first one of this block. */
    template <typename PitchAt, typename OnEvent>
    void process (float* const* x, int channels, int n, PitchAt&& pitchAt, OnEvent&& onEvent, float* const* detector = nullptr) noexcept
    {
        if (factor == 1)
        {
            const int late = engine.settings().latency();
            engine.process (
                x, channels, n, [&] (int remaining) { return period (pitchAt (n - remaining - late)); },
                [&] (const ImpulseEvent& e, int remaining) { onEvent (n - remaining - late + e.start, e.length, e); }, detector);
            return;
        }
        // Down to the base rate.
        const int firstPhase = phase, firstLow = lowPosition;
        int count = 0;
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < channels; ++c)
                channel[(std::size_t) c].history[(std::size_t) position] = channel[(std::size_t) c].history[(std::size_t) (position + length)] = x[c][i];
            position = position + 1 == length ? 0 : position + 1;
            if (++phase < factor)
                continue;
            phase = 0;
            for (int c = 0; c < channels; ++c)
                channel[(std::size_t) c].low[(std::size_t) count] = dot (taps.data(), channel[(std::size_t) c].history.data() + position, length);
            ++count;
        }
        std::array<float*, 2> low { channel[0].low.data(), channel[1].low.data() }, listen { channel[0].listen.data(), channel[1].listen.data() };
        for (int c = 0; c < channels; ++c)
            channel[(std::size_t) c].lowDelay.process (low[(std::size_t) c], channel[(std::size_t) c].dry.data(), count);
        const int late = engine.settings().latency(), half = (length - 1) / 2;
        const auto timeOf = [&] (int remaining, int offset) { return n - 1 - phase - factor * (remaining + late - offset - 1) - half; };
        engine.process (
            low.data(), channels, count, [&] (int remaining) { return period (pitchAt (timeOf (remaining, 0))); },
            [&] (const ImpulseEvent& e, int remaining) { onEvent (timeOf (remaining, e.start), e.length * factor, e); }, detector != nullptr ? listen.data() : nullptr);
        // The change goes back up.
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = channel[(std::size_t) c];
            int at = 0, p = firstPhase, write = firstLow;
            float held = detector != nullptr && detector[c] != nullptr && count > 0 ? ch.listen[0] : 0.0f;
            for (int i = 0; i < n; ++i)
            {
                if (++p == factor)
                {
                    p = 0;
                    const float dry = ch.dry[(std::size_t) at], change = ch.low[(std::size_t) at] - dry;
                    held = ch.listen[(std::size_t) at];
                    ch.change[(std::size_t) write] = ch.change[(std::size_t) (write + lowLength)] = change;
                    ch.plain[(std::size_t) write] = ch.plain[(std::size_t) (write + lowLength)] = dry;
                    ch.mask[(std::size_t) write] = ch.mask[(std::size_t) (write + lowLength)] = change != 0.0f ? 1.0f : 0.0f;
                    write = write + 1 == lowLength ? 0 : write + 1;
                    ch.busy = change != 0.0f ? lowLength : std::max (0, ch.busy - 1);
                    ++at;
                }
                if (detector != nullptr && detector[c] != nullptr)
                    detector[c][i] = held;
                float y = 0.0f;
                ch.delay.process (&x[c][i], &y, 1);
                if (ch.busy > 0)
                {
                    const float* t = phases.data() + p * lowLength;
                    const float add = dot (t, ch.change.data() + write, lowLength), here = dot (t, ch.plain.data() + write, lowLength);
                    const float open = std::clamp (1.25f * dot (t, ch.mask.data() + write, lowLength), 0.0f, 1.0f);
                    y += add - open * (y - here);
                }
                x[c][i] = y;
            }
            lowPosition = write;
        }
    }

    ImpulseRepair engine;

private:
    static constexpr int kTaps = 30; // per sample of the base rate: 20 kHz pass, 28 kHz are 80 dB down (base rate 48 kHz)

    static double bessel (double x) noexcept
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 30; ++k)
        {
            term *= (0.5 * x / k) * (0.5 * x / k);
            sum += term;
        }
        return sum;
    }
    [[nodiscard]] int period (float hz) const noexcept { return hz > 0.0f ? (int) (base / hz) : 0; }

    struct Channel
    {
        std::vector<float> history, change, plain, mask, low, dry, listen;
        SampleDelay lowDelay, delay;
        int busy = 0; // base samples until the interpolator is empty again
    };
    int factor = 1, length = 1, lowLength = 1, blockLength = 0, position = 0, phase = 0, lowPosition = 0;
    double base = 48000.0;
    std::vector<float> taps, phases;
    std::array<Channel, 2> channel;
};
} // namespace zygote::repair
