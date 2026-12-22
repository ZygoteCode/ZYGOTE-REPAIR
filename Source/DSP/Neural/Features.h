#pragma once

#include "DSP/Modules/Module.h"
#include "DSP/Spectral/BandMap.h"

#include <vector>

namespace zygote::repair
{
/** Input of the networks, step for step the same as ML/zygote_ml/features.py (the parity test compares both). One step is
    256 samples at 48 kHz in every layout. Per band: level against the running loudness, height above the running floor,
    and how much keeps its phase from one window to the next. */
class NetworkFeatures
{
public:
    static constexpr int kBands = BandMap::kBands, kCount = 3 * kBands + 1, kMaxLag = 8, kLow = 128;

    void prepare (int maxBinsIn)
    {
        maxBins = maxBinsIn;
        const auto n = (std::size_t) maxBins;
        map.prepare (maxBins);
        for (auto* v : { &crossRe, &crossIm, &now, &before, &power, &work })
            v->assign (n, 0.0f);
        for (auto* v : { &pastRe, &pastIm })
            v->assign (n * kMaxLag, 0.0f);
    }

    void configure (const SpectralLayout& l) noexcept
    {
        const bool changed = l.size != layout.size || l.hop != layout.hop;
        layout = l;
        spacing = std::max (1, (int) std::lround (0.0053333 / l.hopSeconds()));
        stepSeconds = spacing * l.hopSeconds();
        lag = std::clamp (l.size / (l.hop * spacing), 1, kMaxLag);
        map.configure (l.binHz(), l.bins);
        reference = (float) (l.size * 48000.0 / (1024.0 * l.sampleRate)); // power per 46.9 Hz, whatever the window
        if (changed)
            reset();
    }

    void reset() noexcept
    {
        for (auto* v : { &crossRe, &crossIm, &now, &before, &pastRe, &pastIm })
            std::fill (v->begin(), v->end(), 0.0f);
        std::fill (values.begin(), values.end() - 1, 0.0f);
        lowest.fill (0.0f);
        lowPower.fill (0.0f);
        steps = phase = at = 0;
        loudness = average = 0.0f;
    }

    /** Feeds one frame of the group transform; true when a step is complete and values() is new. */
    bool push (const float* re, const float* im) noexcept
    {
        if (++phase < spacing)
            return false;
        phase = 0;
        const int bins = layout.bins;
        const float norm = 1.0f / ((float) layout.size * (float) layout.size), a = std::exp (-(float) stepSeconds / 0.050f), b = 1.0f - a;
        float* pr = pastRe.data() + (std::ptrdiff_t) at * maxBins;
        float* pi = pastIm.data() + (std::ptrdiff_t) at * maxBins;
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            const float x = re[k], y = im[k], u = pr[k], v = pi[k], p = (x * x + y * y) * norm;
            crossRe[i] = a * crossRe[i] + b * (x * u + y * v) * norm;
            crossIm[i] = a * crossIm[i] + b * (y * u - x * v) * norm;
            now[i] = a * now[i] + b * p;
            before[i] = a * before[i] + b * (u * u + v * v) * norm;
            power[i] = p;
            work[i] = (crossRe[i] * crossRe[i] + crossIm[i] * crossIm[i]) / (now[i] * before[i] + 1.0e-24f) * p;
            pr[k] = x;
            pi[k] = y;
        }
        at = (at + 1) % lag;

        std::array<float, (std::size_t) kBands> e {}, c {};
        map.gather (power.data(), e.data());
        map.gather (work.data(), c.data());
        float sum = 0.0f;
        std::array<float, (std::size_t) kBands> level {};
        for (int i = 0; i < kBands; ++i)
        {
            const auto n = (std::size_t) i;
            level[n] = std::log10 (e[n] * reference + 1.0e-12f);
            sum += e[n] * reference + 1.0e-12f;
        }
        // Loudness: a short average that falls by no more than 2.5 dB per second.
        const float s = std::exp (-(float) stepSeconds / 0.150f);
        average = s * average + (1.0f - s) * sum / (float) kBands;
        const float loud = std::log10 (average + 1.0e-12f);
        loudness = steps == 0 ? loud : std::max (loud, loudness - 0.25f * (float) stepSeconds);
        if (steps == 0)
            floor = level;
        const float drift = (float) stepSeconds * (0.15f + 1.5f * std::exp (-(float) (steps * stepSeconds) / 0.7f));
        for (int i = 0; i < kBands; ++i)
        {
            const auto n = (std::size_t) i;
            floor[n] = steps == 0 ? level[n] : std::min (level[n], floor[n] + drift);
            values[n] = (level[n] - loudness) / 1.5f;
            values[n + kBands] = std::clamp ((level[n] - floor[n]) / 1.5f, 0.0f, 4.0f);
            values[n + 2 * kBands] = 2.0f * std::clamp (c[n] / (e[n] + 1.0e-16f), 0.0f, 1.0f) - 1.0f;
        }

        // The lowest bins divided by their running level (for the larger networks).
        for (int k = 0; k < kLow; ++k)
        {
            const auto i = (std::size_t) k;
            lowPower[i] = a * lowPower[i] + b * (re[k] * re[k] + im[k] * im[k]);
            const float g = 1.0f / std::sqrt (lowPower[i] + 1.0e-6f);
            lowest[i] = re[k] * g;
            lowest[i + kLow] = im[k] * g;
        }
        ++steps;
        return true;
    }

    /** The last value tells the network whether its output belongs to the newest frame (0) or to the one two steps before (1). */
    void setAhead (bool yes) noexcept { values[(std::size_t) kCount - 1] = yes ? 1.0f : 0.0f; }
    [[nodiscard]] const float* get() const noexcept { return values.data(); }
    [[nodiscard]] const float* low() const noexcept { return lowest.data(); }
    [[nodiscard]] const BandMap& bands() const noexcept { return map; }

private:
    SpectralLayout layout;
    BandMap map;
    int maxBins = 0, spacing = 1, lag = 4, phase = 0, at = 0, steps = 0;
    double stepSeconds = 0.00533;
    float reference = 1.0f, loudness = 0.0f, average = 0.0f;
    std::vector<float> crossRe, crossIm, now, before, power, work, pastRe, pastIm;
    std::array<float, (std::size_t) kBands> floor {};
    std::array<float, (std::size_t) kCount> values {};
    std::array<float, (std::size_t) (2 * kLow)> lowest {};
    std::array<float, (std::size_t) kLow> lowPower {};
};
} // namespace zygote::repair
