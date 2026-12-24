#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace zygote::repair
{
/** 40 overlapping triangular bands with fixed centre frequencies: one transform bin (46.9 Hz) apart at the bottom,
    equally spaced on the ERB-rate scale (Glasberg & Moore 1990) above. */
class BandMap
{
public:
    static constexpr int kBands = 40;
    static constexpr double kFirst = 46.875, kLast = 20000.0;

    static const std::array<double, kBands>& centres() noexcept
    {
        static const std::array<double, kBands> c = [] {
            std::array<double, kBands> v {};
            const auto build = [&v] (double q) {
                v[0] = kFirst;
                for (int b = 1; b < kBands; ++b)
                    v[(std::size_t) b] = v[(std::size_t) b - 1] + std::max (kFirst, q * 24.7 * (1.0 + 0.00437 * v[(std::size_t) b - 1]));
                return v[kBands - 1];
            };
            double low = 0.2, high = 4.0;
            for (int i = 0; i < 60; ++i)
            {
                const double q = 0.5 * (low + high);
                (build (q) < kLast ? low : high) = q;
            }
            build (0.5 * (low + high));
            return v;
        }();
        return c;
    }

    void prepare (int maxBins)
    {
        lower.assign ((std::size_t) maxBins, 0);
        share.assign ((std::size_t) maxBins, 0.0f);
    }
    /** heard: the bands are means of so many bins (0: all). If that is more than there are, the missing ones hold nothing. The bins above get the
        value of the last band. */
    void configure (double binHz, int numBins, int heard = 0) noexcept
    {
        bins = numBins;
        const int counted = heard > 0 ? heard : bins;
        gathered = std::min (counted, bins);
        const auto& c = centres();
        std::array<double, kBands> sum {};
        int b = 0;
        for (int k = 0; k < std::max (bins, counted); ++k)
        {
            const double f = k * binHz;
            while (b < kBands - 2 && f >= c[(std::size_t) b + 1])
                ++b;
            const double t = std::clamp ((f - c[(std::size_t) b]) / (c[(std::size_t) b + 1] - c[(std::size_t) b]), 0.0, 1.0);
            if (k < bins)
            {
                lower[(std::size_t) k] = b;
                share[(std::size_t) k] = (float) t;
            }
            if (k > 0 && k < counted)
            {
                sum[(std::size_t) b] += 1.0 - t;
                sum[(std::size_t) b + 1] += t;
            }
        }
        for (int i = 0; i < kBands; ++i)
            scale[(std::size_t) i] = sum[(std::size_t) i] > 1.0e-6 ? (float) (1.0 / sum[(std::size_t) i]) : 0.0f;
    }
    /** Mean of a per-bin quantity in every band (bin 0 left out). */
    void gather (const float* perBin, float* perBand) const noexcept
    {
        std::fill (perBand, perBand + kBands, 0.0f);
        for (int k = 1; k < gathered; ++k)
        {
            const int b = lower[(std::size_t) k];
            const float t = share[(std::size_t) k], v = perBin[k];
            perBand[b] += v * (1.0f - t);
            perBand[b + 1] += v * t;
        }
        for (int b = 0; b < kBands; ++b)
            perBand[b] *= scale[(std::size_t) b];
    }
    /** Interpolates band values to the bins. */
    void spread (const float* perBand, float* perBin) const noexcept
    {
        for (int k = 0; k < bins; ++k)
        {
            const int b = lower[(std::size_t) k];
            perBin[k] = perBand[b] + share[(std::size_t) k] * (perBand[b + 1] - perBand[b]);
        }
    }

private:
    int bins = 0, gathered = 0;
    std::vector<int> lower;
    std::vector<float> share;
    std::array<float, kBands> scale {};
};

} // namespace zygote::repair
