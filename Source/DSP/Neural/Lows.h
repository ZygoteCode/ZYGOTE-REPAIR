#pragma once

#include "DSP/Core/MathUtils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace zygote::repair
{
/** The lowest 750 Hz with four times the resolution of a frame, without a second transform (ML/zygote_ml/features.py, Fine; chain.py, Lines).

    A window of 21 ms cannot tell the fundamental of a voice from the wind beside it, and what it measures of the wind jumps by 5 dB from frame to frame. But a partial turns from
    frame to frame by an angle that belongs to its exact frequency: hop and window are a quarter apart, so at the place p, in bins, it is a quarter turn times p. The
    frames of one bin, each turned back by the angle of a line, add up for that line only. 64 lines, 11.7 Hz apart (at 48 kHz), for the lowest 16 bins.

    Seeing: level of every line over sixteen frames. Filtering: a gain G for the line with the angle a is the filter over the frames n that has h(n) = G exp(i a n) / 16; the
    lines around a bin add up, and with all gains at one everything but the answered frame cancels. Eight frames on both sides, 107 ms: only a network that answers at least eight
    frames late can have it. */
struct Lows
{
    static constexpr int kBins = 16, kSpread = 4, kLines = kBins * kSpread, kLong = 16, kSide = 8, kTaps = 2 * kSide + 1, kValues = kLines + kBins;

    // Seeing: [bin][line][frames back]
    std::array<std::array<std::array<float, (std::size_t) kLong>, (std::size_t) kSpread>, (std::size_t) kBins> seeRe {}, seeIm {};
    // Filtering: [line around a bin][frame] and [bin][frame]
    std::array<std::array<float, (std::size_t) kTaps>, (std::size_t) (2 * kSide)> turnRe {}, turnIm {};
    std::array<std::array<float, (std::size_t) kTaps>, (std::size_t) kBins> binRe {}, binIm {};

    Lows()
    {
        double sum = 0.0;
        for (int j = 0; j < kLong; ++j)
            sum += std::sin (kPi * (j + 0.5) / kLong);
        for (int k = 0; k < kBins; ++k)
            for (int d = 0; d < kSpread; ++d)
                for (int j = 0; j < kLong; ++j)
                {
                    const double a = 0.5 * kPi * (k - 0.5 + (d + 0.5) / kSpread) * j, w = std::sin (kPi * (j + 0.5) / kLong) / sum;
                    seeRe[(std::size_t) k][(std::size_t) d][(std::size_t) j] = (float) (w * std::cos (a));
                    seeIm[(std::size_t) k][(std::size_t) d][(std::size_t) j] = (float) (w * std::sin (a));
                }
        for (int i = 0; i < kTaps; ++i)
        {
            const int n = i - kSide; // frames older than the answered one
            const double w = (n == kSide || n == -kSide ? 0.5 : 1.0) * (0.5 + 0.5 * std::cos (kPi * n / (kSide + 1))) / 16.0;
            for (int m = 0; m < 2 * kSide; ++m)
            {
                const double a = 0.5 * kPi * (m - kSide + 0.5) / 4.0 * n;
                turnRe[(std::size_t) m][(std::size_t) i] = (float) (w * std::cos (a));
                turnIm[(std::size_t) m][(std::size_t) i] = (float) (w * std::sin (a));
            }
            for (int k = 0; k < kBins; ++k)
            {
                binRe[(std::size_t) k][(std::size_t) i] = (float) std::cos (0.5 * kPi * k * n);
                binIm[(std::size_t) k][(std::size_t) i] = (float) std::sin (0.5 * kPi * k * n);
            }
        }
    }
    /** Made before any stream runs (prepare()): nothing is computed on the audio thread. */
    [[nodiscard]] static const Lows& tables()
    {
        static const Lows t;
        return t;
    }

    /** The filter of a bin: sum over the lines around it. gains: 64; hr, hi: 17 coefficients, the first for the newest frame. */
    void filter (const float* gains, int k, float* hr, float* hi) const noexcept
    {
        std::array<float, (std::size_t) kTaps> re {}, im {};
        for (int m = 0; m < 2 * kSide; ++m)
        {
            const float g = gains[std::clamp (4 * k + m - kSide + 2, 0, kLines - 1)];
            const auto &tr = turnRe[(std::size_t) m], &ti = turnIm[(std::size_t) m];
            for (std::size_t i = 0; i < (std::size_t) kTaps; ++i)
            {
                re[i] += g * tr[i];
                im[i] += g * ti[i];
            }
        }
        const auto &br = binRe[(std::size_t) k], &bi = binIm[(std::size_t) k];
        for (std::size_t i = 0; i < (std::size_t) kTaps; ++i)
        {
            hr[i] = re[i] * br[i] - im[i] * bi[i];
            hi[i] = re[i] * bi[i] + im[i] * br[i];
        }
    }
};

/** What a network hears of the lines: their level against the running loudness, as it was `late` steps ago, so that the sixteen frames lie around the answered one. */
class LowsView
{
public:
    static constexpr int kMaxLate = 8;

    void prepare() { (void) Lows::tables(); }
    void setLate (int steps) noexcept { late = std::clamp (steps, 0, kMaxLate); }
    void reset() noexcept
    {
        for (auto* v : { &re, &im })
            for (auto& f : *v)
                f.fill (0.0f);
        for (auto& v : seen)
            v.fill (-8.0f);
        at = 0;
    }
    /** One step. scale: from |X|^2 to the power of the features. */
    void push (const float* xr, const float* xi, float scale, float loudness) noexcept
    {
        const auto& t = Lows::tables();
        at = (at + 1) & (kKept - 1);
        std::copy (xr, xr + Lows::kBins, re[(std::size_t) at].begin());
        std::copy (xi, xi + Lows::kBins, im[(std::size_t) at].begin());
        std::array<float, (std::size_t) Lows::kLines> now;
        for (std::size_t k = 0; k < (std::size_t) Lows::kBins; ++k)
            for (std::size_t d = 0; d < (std::size_t) Lows::kSpread; ++d)
            {
                float a = 0.0f, b = 0.0f;
                for (int j = 0; j < Lows::kLong; ++j)
                {
                    const auto f = (std::size_t) ((at - j) & (kKept - 1));
                    const float x = re[f][k], y = im[f][k], c = t.seeRe[k][d][(std::size_t) j], s = t.seeIm[k][d][(std::size_t) j];
                    a += x * c - y * s;
                    b += x * s + y * c;
                }
                now[k * (std::size_t) Lows::kSpread + d] = (std::log10 ((a * a + b * b) * scale + 1.0e-12f) - loudness) / 1.5f;
            }
        for (int i = kMaxLate; i > 0; --i)
            seen[(std::size_t) i] = seen[(std::size_t) i - 1];
        seen[0] = now;
    }
    [[nodiscard]] const float* get() const noexcept { return seen[(std::size_t) late].data(); }

private:
    static constexpr int kKept = 32; // power of two, at least Lows::kLong
    std::array<std::array<float, (std::size_t) Lows::kBins>, (std::size_t) kKept> re {}, im {};
    std::array<std::array<float, (std::size_t) Lows::kLines>, (std::size_t) (kMaxLate + 1)> seen {}; // the newest first
    int at = 0, late = 0;
};
} // namespace zygote::repair
