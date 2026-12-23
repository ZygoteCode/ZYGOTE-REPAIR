#pragma once

#include "DSP/Impulse/BaseRateRepair.h"

namespace zygote::repair
{
/** Runs the impulse engine at a rate that fits the recording. A call, a memo, an old file that was sampled at 16 kHz is as empty
    above 8 kHz as an oversampled one is above 24: at 48 kHz a model predicts it to its last bits, and a click in it, smoothed by
    the converter, looks no different from the voice. At 24 kHz (up to 10 kHz of band) or 12 kHz (telephone) it is a click again.

    The latency is that of the whole band in every case: the shorter steps of the slow engines pay for their filters. The band
    comes from the shared analysis; a new path runs beside the old one until it knows the recording, then takes over. */
class BandedRepair
{
public:
    /** engineFor (engine, rate): prepares one engine. */
    template <typename EngineFor>
    void prepare (double sampleRate, int maxBlock, EngineFor&& engineFor)
    {
        for (int b = 0; b < kPaths; ++b)
        {
            auto& p = path[(std::size_t) b];
            p.repair.prepare (sampleRate, maxBlock, 1 << b);
            engineFor (p.repair.engine, p.repair.rate());
            for (auto& d : p.pad)
                d.prepare ((int) (0.2 * sampleRate) + 1024);
        }
        for (auto& s : beside)
            s.assign ((std::size_t) maxBlock, 0.0f);
        warm = (int) (0.1 * sampleRate);
        fade = (int) (0.01 * sampleRate);
    }

    void reset() noexcept
    {
        for (int b = 0; b < kPaths; ++b)
            clear (b);
        now = 0;
        next = -1;
        since = 0;
    }

    /** Rate of the engine that hears the whole band. */
    [[nodiscard]] double rate() const noexcept { return path[0].repair.rate(); }
    [[nodiscard]] int latency() const noexcept { return path[0].repair.latency(); }
    /** 0 whole band, 1 half, 2 a quarter. */
    [[nodiscard]] int band() const noexcept { return now; }

    /** settingsFor (rate): what the engine shall do at that rate. */
    template <typename SettingsFor>
    void configure (SettingsFor&& settingsFor) noexcept
    {
        path[0].repair.configure (settingsFor (path[0].repair.rate()));
        path[0].usable = true;
        for (int b = 1; b < kPaths; ++b)
        {
            auto& p = path[(std::size_t) b];
            ImpulseSettings s = settingsFor (p.repair.rate());
            const auto tooLong = [&] { return std::max (0, (p.repair.latencyOf (s) - latency() + p.repair.ratio() - 1) / p.repair.ratio()); };
            s.hop = std::max (12, s.hop - tooLong());
            s.after = std::max (s.order + 8, s.after - tooLong());
            p.usable = tooLong() == 0;
            if (! p.usable)
                continue;
            p.repair.configure (s);
            p.padding = latency() - p.repair.latency();
            for (auto& d : p.pad)
                d.setDelay (p.padding);
        }
    }

    /** Detection settings of the block; the sizes stay. */
    template <typename SettingsFor>
    void update (SettingsFor&& settingsFor) noexcept
    {
        for (int b = 0; b < kPaths; ++b)
            if (b == now || b == next)
                path[(std::size_t) b].repair.engine.update (settingsFor (path[(std::size_t) b].repair.rate()));
    }

    /** As BaseRateRepair::process. bandwidth: highest frequency of the recording in Hz, 0 = all of it. */
    template <typename PitchAt, typename OnEvent>
    void process (float* const* x, int channels, int n, float bandwidth, PitchAt&& pitchAt, OnEvent&& onEvent, float* const* detector = nullptr) noexcept
    {
        for (auto& p : path)
            p.repair.engine.setBand (bandwidth > 0.0f ? 0.98 * bandwidth / p.repair.rate() : 0.0);
        if (const int wanted = choose (bandwidth); next < 0 && wanted != now)
        {
            next = wanted;
            since = 0;
            clear (next);
        }
        if (next < 0)
            return run (now, x, channels, n, pitchAt, onEvent, detector);

        std::array<float*, 2> other { beside[0].data(), beside[1].data() };
        for (int c = 0; c < channels; ++c)
            std::copy (x[c], x[c] + n, other[(std::size_t) c]);
        run (now, x, channels, n, pitchAt, onEvent, detector);
        run (next, other.data(), channels, n, pitchAt, [] (int, int, const ImpulseEvent&) {}, nullptr);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i)
                x[c][i] += std::clamp ((float) (since + i - warm) / (float) fade, 0.0f, 1.0f) * (other[(std::size_t) c][i] - x[c][i]);
        since += n;
        if (since >= warm + fade)
        {
            now = next;
            next = -1;
        }
    }

private:
    static constexpr int kPaths = 3;
    struct Path
    {
        BaseRateRepair repair;
        std::array<SampleDelay, 2> pad;
        int padding = 0;
        bool usable = true;
    };

    void clear (int b) noexcept
    {
        auto& p = path[(std::size_t) b];
        p.repair.reset();
        for (auto& d : p.pad)
            d.reset();
    }

    [[nodiscard]] int choose (float bandwidth) const noexcept
    {
        if (bandwidth <= 0.0f)
            return 0;
        for (int b = kPaths - 1; b > 0; --b)
            // The filters pass 0.42 of the rate; a band on the border does not switch to and fro.
            if (path[(std::size_t) b].usable && bandwidth < (b == now ? 0.455 : 0.435) * path[(std::size_t) b].repair.rate())
                return b;
        return 0;
    }

    template <typename PitchAt, typename OnEvent>
    void run (int b, float* const* x, int channels, int n, PitchAt&& pitchAt, OnEvent&& onEvent, float* const* detector) noexcept
    {
        auto& p = path[(std::size_t) b];
        const int late = p.padding;
        if (late > 0)
            for (int c = 0; c < channels; ++c)
                p.pad[(std::size_t) c].process (x[c], x[c], n);
        p.repair.process (
            x, channels, n, [&] (int at) { return pitchAt (at - late); }, [&] (int at, int length, const ImpulseEvent& e) { onEvent (at - late, length, e); }, detector);
    }

    std::array<Path, kPaths> path;
    std::array<std::vector<float>, 2> beside;
    int now = 0, next = -1, since = 0, warm = 4800, fade = 480;
};
} // namespace zygote::repair
