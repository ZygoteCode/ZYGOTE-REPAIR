#pragma once

#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Engine/ZTPE/EventTracker.h"

#include <array>

namespace zygote::dsp
{
/** Operational sibilance profile of the current voice (spec 9.1 / 9.2): distributions of the
    events' spectral peak, level re the voice, rise time and duration, kept as histograms with
    exponential forgetting (each new event multiplies the old weights by `decay`; 0.97 gives an
    effective memory of about 33 events). Not biometric: only these four acoustic statistics.
    Medians feed the adaptive split frequency, the Adaptive Reduction reference and the Auto
    lookahead ramp. Events shorter than 20 ms or burst-like are ignored. */
class SibilanceProfile
{
public:
    static constexpr int kPeakBins = 24;      // 1/6 octave from 1.5 kHz
    static constexpr int kLevelBins = 60;     // 1 dB from -40 dB re voice
    static constexpr int kRiseBins = 50;      // 2 ms
    static constexpr int kDurationBins = 40;  // 10 ms

    void reset() noexcept
    {
        peakS.fill (0.0);
        peakSh.fill (0.0);
        level.fill (0.0);
        rise.fill (0.0);
        duration.fill (0.0);
        count = 0.0;
        countS = countSh = 0.0;
    }

    void setDecay (double d) noexcept { decay = std::clamp (d, 0.5, 1.0); }

    void addEvent (const EventSummary& e, double splitHz) noexcept
    {
        if (e.burstLike || e.durationMs < 20.0 || ! std::isfinite (e.peakHz))
            return;
        scale (peakS, decay);
        scale (peakSh, decay);
        scale (level, decay);
        scale (rise, decay);
        scale (duration, decay);
        count = count * decay + 1.0;
        countS *= decay;
        countSh *= decay;
        const int pb = std::clamp ((int) std::floor (6.0 * std::log2 (std::max (e.peakHz, 1500.0) / 1500.0)), 0, kPeakBins - 1);
        if (e.peakHz >= splitHz)
        {
            peakS[(std::size_t) pb] += 1.0;
            countS += 1.0;
        }
        else
        {
            peakSh[(std::size_t) pb] += 1.0;
            countSh += 1.0;
        }
        level[(std::size_t) std::clamp ((int) std::floor (e.peakRelDb + 40.0), 0, kLevelBins - 1)] += 1.0;
        rise[(std::size_t) std::clamp ((int) std::floor (e.riseMs / 2.0), 0, kRiseBins - 1)] += 1.0;
        duration[(std::size_t) std::clamp ((int) std::floor (e.durationMs / 10.0), 0, kDurationBins - 1)] += 1.0;
    }

    /** Effective number of events (with forgetting). */
    [[nodiscard]] double eventCount() const noexcept { return count; }
    [[nodiscard]] double sEventCount() const noexcept { return countS; }
    [[nodiscard]] double shEventCount() const noexcept { return countSh; }

    [[nodiscard]] double medianSPeakHz (double fallback) const noexcept
    {
        return countS < 0.5 ? fallback : 1500.0 * std::pow (2.0, (median (peakS) + 0.5) / 6.0);
    }
    [[nodiscard]] double medianShPeakHz (double fallback) const noexcept
    {
        return countSh < 0.5 ? fallback : 1500.0 * std::pow (2.0, (median (peakSh) + 0.5) / 6.0);
    }
    [[nodiscard]] double medianLevelRelDb (double fallback) const noexcept
    {
        return count < 0.5 ? fallback : median (level) + 0.5 - 40.0;
    }
    [[nodiscard]] double medianRiseMs (double fallback) const noexcept
    {
        return count < 0.5 ? fallback : 2.0 * (median (rise) + 0.5);
    }
    [[nodiscard]] double medianDurationMs (double fallback) const noexcept
    {
        return count < 0.5 ? fallback : 10.0 * (median (duration) + 0.5);
    }
    /** Spread of the level distribution (inter-quartile range, dB): event variability. */
    [[nodiscard]] double levelIqrDb() const noexcept
    {
        return count < 2.0 ? 0.0 : quantile (level, 0.75) - quantile (level, 0.25);
    }

private:
    template <std::size_t N>
    static void scale (std::array<double, N>& h, double k) noexcept
    {
        for (auto& v : h)
            v *= k;
    }

    template <std::size_t N>
    static double quantile (const std::array<double, N>& h, double q) noexcept
    {
        double total = 0.0;
        for (const double v : h)
            total += v;
        if (total <= 0.0)
            return 0.0;
        double acc = 0.0;
        for (std::size_t i = 0; i < N; ++i)
        {
            const double next = acc + h[i];
            if (next >= q * total)
                return (double) i + (h[i] > 0.0 ? (q * total - acc) / h[i] : 0.0) - 0.5;
            acc = next;
        }
        return (double) N - 1;
    }

    template <std::size_t N>
    static double median (const std::array<double, N>& h) noexcept { return quantile (h, 0.5); }

    std::array<double, kPeakBins> peakS {}, peakSh {};
    std::array<double, kLevelBins> level {};
    std::array<double, kRiseBins> rise {};
    std::array<double, kDurationBins> duration {};
    double count = 0.0, countS = 0.0, countSh = 0.0;
    double decay = 0.97;
};

} // namespace zygote::dsp
