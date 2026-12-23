#pragma once

#include "DSP/Core/MathUtils.h"
#include "DSP/Core/Tune.h"

#include <algorithm>
#include <vector>

namespace zygote::repair
{
/** Autoregressive (linear prediction) tools of the impulse stage, docs/mathematics/dsp_formulation.md
    section 2. Model: sum_{j=0..p} a_j x[n - j] = e[n], a_0 = 1. Storage is allocated by prepare(). */
class ArModel
{
public:
    void prepare (int maxOrderIn, int maxWindow, int maxGapIn)
    {
        maxOrder = maxOrderIn;
        maxGap = maxGapIn;
        const auto o = (std::size_t) (maxOrder + 1);
        a.assign (o, 0.0);
        tmp.assign (o, 0.0);
        r.assign (o, 0.0);
        c.assign (o, 0.0);
        windowed.assign ((std::size_t) maxWindow, 0.0);
        taper.assign ((std::size_t) maxWindow, 0.0);
        taperLength = 0;
        const auto g = (std::size_t) (maxGap + 1);
        toe.assign (g, 0.0);
        f.assign (g, 0.0);
        fPrev.assign (g, 0.0);
        rhs.assign (g, 0.0);
        inverse.assign (g, 0.0);
        mixed.assign (g, 0.0);
        a[0] = 1.0;
        order = 0;
    }

    [[nodiscard]] int currentOrder() const noexcept { return order; }
    [[nodiscard]] const double* coefficients() const noexcept { return a.data(); }
    /** Residual variance of the model over the estimation window (per sample). */
    [[nodiscard]] double residualVariance() const noexcept { return variance; }

    /** Autocorrelation method on `length` samples (Hann-tapered ends of 1/8), diagonal loading
        `loading` (relative) for robustness. Returns false for silence.
        `band`: where the recording ends, as a share of the sampling rate (0: it uses all of it). An empty band makes everything
        predictable, a click as well. The model therefore gets a recording that goes on beyond its edge as it ends there: noise of
        that density is added to the correlations, not to the sound. */
    bool estimate (const float* x, int length, int wantedOrder, double loading = 1.0e-9, double band = 0.0) noexcept
    {
        length = std::min (length, (int) windowed.size());
        order = std::clamp (wantedOrder, 1, std::min (maxOrder, length / 4));
        if (taperLength != length)
        {
            taperLength = length;
            const int edge = std::max (1, length / 8);
            for (int i = 0; i < length; ++i)
            {
                const int d = std::min (i, length - 1 - i);
                taper[(std::size_t) i] = d >= edge ? 1.0 : 0.5 - 0.5 * std::cos (kPi * (d + 0.5) / edge);
            }
        }
        for (int i = 0; i < length; ++i)
            windowed[(std::size_t) i] = (double) x[i] * taper[(std::size_t) i];
        for (int lag = 0; lag <= order; ++lag)
        {
            const double* p = windowed.data();
            const double* q = p + lag;
            const int count = length - lag;
            double s0 = 0.0, s1 = 0.0, s2 = 0.0, s3 = 0.0;
            int i = 0;
            for (; i + 4 <= count; i += 4)
            {
                s0 += p[i] * q[i];
                s1 += p[i + 1] * q[i + 1];
                s2 += p[i + 2] * q[i + 2];
                s3 += p[i + 3] * q[i + 3];
            }
            for (; i < count; ++i)
                s0 += p[i] * q[i];
            r[(std::size_t) lag] = s0 + s1 + s2 + s3;
        }
        if (r[0] <= 1.0e-18 * length)
        {
            std::fill (a.begin(), a.end(), 0.0);
            a[0] = 1.0;
            variance = 0.0;
            return false;
        }
        r[0] *= 1.0 + loading;
        r[0] += 1.0e-18 * length;

        double err = solve();
        if (band > 0.0 && band < 0.48)
        {
            double level = 0.0;
            for (const double part : { 0.65, 0.75, 0.85, 0.95 })
            {
                double re = 0.0, im = 0.0;
                for (int j = 0; j <= order; ++j)
                {
                    re += a[(std::size_t) j] * std::cos (kTwoPi * part * band * j);
                    im += a[(std::size_t) j] * std::sin (kTwoPi * part * band * j);
                }
                level += 0.25 * std::log (std::max (err, 1.0e-300) / (re * re + im * im + 1.0e-300));
            }
            const double fill = std::exp (level) * ZR_TUNED (arFill, 0.5);
            r[0] += fill * (1.0 - 2.0 * band);
            order = std::clamp (wantedOrder, 1, std::min (maxOrder, length / 4));
            for (int lag = 1; lag <= order; ++lag)
                r[(std::size_t) lag] -= fill * std::sin (kTwoPi * band * lag) / (kPi * lag);
            err = solve();
        }
        variance = std::max (err, 0.0) / length;
        // Autocorrelation of the coefficients: the kernel of the least-squares interpolator.
        coefficientEnergy = 0.0;
        for (int lag = 0; lag <= order; ++lag)
        {
            double s = 0.0;
            for (int j = 0; j + lag <= order; ++j)
                s += a[(std::size_t) j] * a[(std::size_t) (j + lag)];
            c[(std::size_t) lag] = s;
        }
        coefficientEnergy = c[0];
        return true;
    }

private:
    /** Levinson-Durbin on r: fills a, returns the energy of the prediction error. */
    double solve() noexcept
    {
        std::fill (a.begin(), a.end(), 0.0);
        a[0] = 1.0;
        double err = r[0];
        for (int m = 1; m <= order; ++m)
        {
            double acc = r[(std::size_t) m];
            for (int j = 1; j < m; ++j)
                acc += a[(std::size_t) j] * r[(std::size_t) (m - j)];
            const double k = -acc / err;
            for (int j = 1; j < m; ++j)
                tmp[(std::size_t) j] = a[(std::size_t) j] + k * a[(std::size_t) (m - j)];
            for (int j = 1; j < m; ++j)
                a[(std::size_t) j] = tmp[(std::size_t) j];
            a[(std::size_t) m] = k;
            err *= 1.0 - k * k;
            if (err <= 1.0e-14 * r[0])
            {
                order = m;
                break;
            }
        }
        return err;
    }

public:

    /** e[i] = prediction error at x[i], i = 0 .. count - 1; needs `order` samples before x[0]. */
    void residual (const float* x, int count, float* e) const noexcept
    {
        const int p = order;
        for (int i = 0; i < count; ++i)
        {
            double s = x[i];
            const float* h = x + i;
            for (int j = 1; j <= p; ++j)
                s += a[(std::size_t) j] * h[-j];
            e[i] = (float) s;
        }
    }

    /** Backward prediction error at x[i]: needs `order` samples after x[count - 1]. Its response to a click ends
        exactly where the click ends, as the forward one starts exactly where the click starts. */
    void backwardResidual (const float* x, int count, float* e) const noexcept
    {
        const int p = order;
        for (int i = 0; i < count; ++i)
        {
            double s = x[i];
            const float* h = x + i;
            for (int j = 1; j <= p; ++j)
                s += a[(std::size_t) j] * h[j];
            e[i] = (float) s;
        }
    }

    /** Matched filter for a single-sample impulse: m[i] = sum_j a_j e[i + j] / ||a||. The gain over the
        plain residual is ||a|| (Vaseghi & Rayner). Values past the end of e count as 0. */
    void matchedFilter (const float* e, int count, float* out) const noexcept
    {
        const double norm = 1.0 / std::sqrt (std::max (coefficientEnergy, 1.0e-12));
        for (int i = 0; i < count; ++i)
        {
            const int top = std::min (order, count - 1 - i);
            double s = 0.0;
            for (int j = 0; j <= top; ++j)
                s += a[(std::size_t) j] * e[i + j];
            out[i] = (float) (s * norm);
        }
    }

    /** Least-squares AR interpolation (Janssen, Veldhuis & Vries 1986) of x[0 .. gap - 1]; needs `order`
        valid samples on both sides. The normal equations of one contiguous gap are Toeplitz, solved by
        Levinson recursion. The result is written to `out` (gap values). `excitation` (gap + order values,
        may be null) is a residual to be reproduced: with noise of the local residual variance the result is a
        sample of the model instead of its smoothest member (Rayner & Godsill), which keeps the texture. */
    bool interpolate (const float* x, int gap, double* out, const float* excitation = nullptr) noexcept
    {
        gap = std::min (gap, maxGap);
        if (! buildSystem (x, gap, excitation))
            return false;
        toe[0] = c[0] * (1.0 + 1.0e-10);
        return solveToeplitz (gap, rhs.data(), out);
    }

    /** Additive-burst estimate of x[0 .. gap - 1]: the samples under a click are not lost, they are the signal plus a
        disturbance. With the residual variance of the signal (`signalVariance`) and a disturbance of unknown
        variance, the posterior mean lies between the observation and the interpolation; the disturbance variance is
        found by expectation-maximisation. A constant variance over the event keeps the system Toeplitz. `out` holds the
        plain interpolation on entry and the estimate on return. `replace` in [0, 1]: 1 ignores the observation.
        Returns the estimated disturbance variance, or a negative value when the system could not be solved. */
    double estimateBurst (const float* x, int gap, double* out, const float* excitation, double signalVariance, double replace = 0.0, int iterations = 6) noexcept
    {
        gap = std::min (gap, maxGap);
        if (! buildSystem (x, gap, excitation) || signalVariance <= 0.0)
            return -1.0;
        double departure = 0.0, spread = 0.0;
        for (int i = 0; i < gap; ++i)
        {
            departure += (x[i] - out[i]) * (x[i] - out[i]);
            spread += inverse[(std::size_t) i];
        }
        departure /= gap;
        spread /= gap;
        double burst = std::max (departure - signalVariance * spread, 1.0e-3 * departure);
        if (burst <= 0.0)
            return 0.0;
        for (int k = 0; k < iterations; ++k)
        {
            lambda = (1.0 - replace) * signalVariance / burst;
            toe[0] = c[0] * (1.0 + 1.0e-10) + lambda;
            for (int i = 0; i < gap; ++i)
                mixed[(std::size_t) i] = rhs[(std::size_t) i] + lambda * x[i];
            if (! solveToeplitz (gap, mixed.data(), out))
                return -1.0;
            departure = spread = 0.0;
            for (int i = 0; i < gap; ++i)
            {
                departure += (x[i] - out[i]) * (x[i] - out[i]);
                spread += inverse[(std::size_t) i];
            }
            const double next = departure / gap + signalVariance * spread / gap;
            const bool settled = std::abs (next - burst) < 0.02 * burst;
            burst = std::max (next, 1.0e-20);
            if (settled)
                break;
        }
        return burst;
    }

    /** Log determinant of the last solved matrix and the noise ratio used by estimateBurst(). */
    [[nodiscard]] double lastLogDeterminant() const noexcept { return logDeterminant; }
    [[nodiscard]] double lastRatio() const noexcept { return lambda; }

    /** Variance of the last interpolation at sample i, in units of the residual variance (exact, from the
        Gohberg-Semencul form of the inverse of the normal matrix). */
    [[nodiscard]] double interpolationVariance (int i) const noexcept { return inverse[(std::size_t) i]; }

private:
    /** Normal equations of the interpolation: right-hand side and first row of the Toeplitz matrix. */
    bool buildSystem (const float* x, int gap, const float* excitation) noexcept
    {
        if (gap <= 0 || order < 1)
            return false;
        const int p = order;
        for (int i = 0; i < gap; ++i)
        {
            double s = 0.0;
            for (int lag = i + 1; lag <= p; ++lag)          // samples before the gap: index i - lag < 0
                s += c[(std::size_t) lag] * x[i - lag];
            for (int lag = gap - i; lag <= p; ++lag)        // samples after the gap: index i + lag >= gap
                s += c[(std::size_t) lag] * x[i + lag];
            rhs[(std::size_t) i] = -s;
        }
        if (excitation != nullptr)
            for (int i = 0; i < gap; ++i)
            {
                double s = 0.0;
                for (int j = 0; j <= p; ++j)
                    s += a[(std::size_t) j] * excitation[i + j];
                rhs[(std::size_t) i] += s;
            }
        for (int i = 0; i < gap; ++i)
            toe[(std::size_t) i] = i <= p ? c[(std::size_t) i] : 0.0;
        return true;
    }

    /** Symmetric positive definite Toeplitz system with a general right-hand side, O(n^2). */
    bool solveToeplitz (int n, const double* b, double* out) noexcept
    {
        double* fw = f.data();
        double* pv = fPrev.data();
        const double t0 = toe[0];
        if (t0 <= 0.0)
            return false;
        fw[0] = 1.0;                                    // prediction polynomial, fw[0] = 1
        double err = t0;
        logDeterminant = std::log (t0);
        out[0] = b[0] / t0;
        for (int m = 1; m < n; ++m)
        {
            double acc = toe[(std::size_t) m];
            for (int j = 1; j < m; ++j)
                acc += fw[j] * toe[(std::size_t) (m - j)];
            const double k = -acc / err;
            for (int j = 1; j < m; ++j)
                pv[j] = fw[j] + k * fw[m - j];
            for (int j = 1; j < m; ++j)
                fw[j] = pv[j];
            fw[m] = k;
            err *= 1.0 - k * k;
            if (! (err > 1.0e-14 * t0))
                return false;
            logDeterminant += std::log (err);
            double q = b[m];
            for (int j = 0; j < m; ++j)
                q -= out[j] * toe[(std::size_t) (m - j)];
            const double g = q / err;
            for (int j = 0; j < m; ++j)
                out[j] += g * fw[m - j];                 // backward predictor = reversed forward one
            out[m] = g;
        }
        double d = 1.0 / err;
        inverse[0] = d;
        for (int i = 1; i < n; ++i)
        {
            d += (fw[i] * fw[i] - fw[n - i] * fw[n - i]) / err;
            inverse[(std::size_t) i] = std::max (d, 0.0);
        }
        return true;
    }

    int maxOrder = 0, maxGap = 0, order = 0, taperLength = 0;
    double variance = 0.0, coefficientEnergy = 1.0, logDeterminant = 0.0, lambda = 0.0;
    std::vector<double> a, tmp, r, c, windowed, taper, toe, f, fPrev, rhs, inverse, mixed;
};

/** Robust statistics on small windows: selection on a scratch copy, no allocation after prepare(). */
class OrderStatistics
{
public:
    void prepare (int maxCount) { scratch.assign ((std::size_t) maxCount, 0.0f); }

    /** Loads |x| of `count` samples, subsampled by `step`. */
    void loadAbs (const float* x, int count, int step = 1) noexcept
    {
        used = 0;
        for (int i = 0; i < count && used < (int) scratch.size(); i += step)
            scratch[(std::size_t) used++] = std::abs (x[i]);
    }
    void load (const float* x, int count) noexcept
    {
        used = std::min (count, (int) scratch.size());
        std::copy (x, x + used, scratch.begin());
    }

    /** Quantile q in [0, 1] of the loaded values. */
    [[nodiscard]] float quantile (double q) noexcept
    {
        if (used <= 0)
            return 0.0f;
        const int k = std::clamp ((int) (q * (used - 1) + 0.5), 0, used - 1);
        std::nth_element (scratch.begin(), scratch.begin() + k, scratch.begin() + used);
        return scratch[(std::size_t) k];
    }

private:
    std::vector<float> scratch;
    int used = 0;
};

} // namespace zygote::repair
