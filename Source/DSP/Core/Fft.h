#pragma once

#include "DSP/Core/MathUtils.h"

#include <utility>
#include <vector>

namespace zygote::repair
{
/** Real FFT in single precision: Stockham autosort radix-4 (with one radix-2 pass when needed) on split
    real / imaginary arrays, half-size complex transform for real data. prepare() allocates, the
    transforms do not. Sizes: powers of two from 32. */
class RealFft
{
public:
    void prepare (int size)
    {
        n = size;
        m = n / 2;
        cosT.resize ((std::size_t) m);
        sinT.resize ((std::size_t) m);
        for (int k = 0; k < m; ++k)
        {
            cosT[(std::size_t) k] = (float) std::cos (kTwoPi * k / m);
            sinT[(std::size_t) k] = (float) -std::sin (kTwoPi * k / m);
        }
        realC.resize ((std::size_t) (m / 2 + 1));
        realS.resize ((std::size_t) (m / 2 + 1));
        for (int k = 0; k <= m / 2; ++k)
        {
            realC[(std::size_t) k] = (float) std::cos (kTwoPi * k / n);
            realS[(std::size_t) k] = (float) -std::sin (kTwoPi * k / n);
        }
        for (auto* v : { &ar, &ai, &br, &bi })
            v->assign ((std::size_t) m, 0.0f);
    }

    [[nodiscard]] int size() const noexcept { return n; }
    [[nodiscard]] int numBins() const noexcept { return m + 1; }

    /** x: size() samples; re, im: numBins() values (unscaled). */
    void forward (const float* x, float* re, float* im) noexcept
    {
        for (int i = 0; i < m; ++i)
        {
            ar[(std::size_t) i] = x[2 * i];
            ai[(std::size_t) i] = x[2 * i + 1];
        }
        const auto z = complexFft (ar.data(), ai.data(), br.data(), bi.data());
        const float* zr = z.first;
        const float* zi = z.second;
        re[0] = zr[0] + zi[0];
        im[0] = 0.0f;
        re[m] = zr[0] - zi[0];
        im[m] = 0.0f;
        for (int k = 1; k <= m / 2; ++k)
        {
            const int j = m - k;
            const float er = 0.5f * (zr[k] + zr[j]), ei = 0.5f * (zi[k] - zi[j]);
            const float orr = 0.5f * (zi[k] + zi[j]), oi = -0.5f * (zr[k] - zr[j]);
            const float c = realC[(std::size_t) k], s = realS[(std::size_t) k];
            const float tr = c * orr - s * oi, ti = c * oi + s * orr;
            re[k] = er + tr;
            im[k] = ei + ti;
            re[j] = er - tr;
            im[j] = ti - ei;
        }
    }

    /** Inverse of forward(), scaled so that inverse (forward (x)) = x. */
    void inverse (const float* re, const float* im, float* x) noexcept
    {
        ar[0] = 0.5f * (re[0] + re[m]);
        ai[0] = 0.5f * (re[0] - re[m]);
        for (int k = 1; k <= m / 2; ++k)
        {
            const int j = m - k;
            const float er = 0.5f * (re[k] + re[j]), ei = 0.5f * (im[k] - im[j]);
            const float dr = 0.5f * (re[k] - re[j]), di = 0.5f * (im[k] + im[j]);
            const float c = realC[(std::size_t) k], s = -realS[(std::size_t) k];
            const float orr = c * dr - s * di, oi = c * di + s * dr;
            ar[(std::size_t) k] = er - oi;
            ai[(std::size_t) k] = ei + orr;
            ar[(std::size_t) j] = er + oi;
            ai[(std::size_t) j] = orr - ei;
        }
        // Inverse transform through the swapped forward one.
        const auto z = complexFft (ai.data(), ar.data(), bi.data(), br.data());
        const float scale = 1.0f / (float) m;
        for (int i = 0; i < m; ++i)
        {
            x[2 * i] = z.second[i] * scale;
            x[2 * i + 1] = z.first[i] * scale;
        }
    }

private:
    /** Forward complex FFT of length m; the input arrays are overwritten. Returns where the result is. */
    std::pair<const float*, const float*> complexFft (float* xr, float* xi, float* yr, float* yi) noexcept
    {
        int len = m, stride = 1;
        while (len >= 4)
        {
            pass4 (len, stride, xr, xi, yr, yi);
            std::swap (xr, yr);
            std::swap (xi, yi);
            len >>= 2;
            stride <<= 2;
        }
        if (len == 2)
        {
            const int s = stride;
            for (int q = 0; q < s; ++q)
            {
                const float r0 = xr[q], i0 = xi[q], r1 = xr[q + s], i1 = xi[q + s];
                yr[q] = r0 + r1;
                yi[q] = i0 + i1;
                yr[q + s] = r0 - r1;
                yi[q + s] = i0 - i1;
            }
            std::swap (xr, yr);
            std::swap (xi, yi);
        }
        return { xr, xi };
    }

    void pass4 (int len, int s, const float* __restrict xr, const float* __restrict xi,
                float* __restrict yr, float* __restrict yi) const noexcept
    {
        const int q1 = len / 4;
        for (int p = 0; p < q1; ++p)
        {
            const float c1 = cosT[(std::size_t) (p * s)], s1 = sinT[(std::size_t) (p * s)];
            const float c2 = cosT[(std::size_t) (2 * p * s)], s2 = sinT[(std::size_t) (2 * p * s)];
            const float c3 = cosT[(std::size_t) (3 * p * s)], s3 = sinT[(std::size_t) (3 * p * s)];
            const float* __restrict ar0 = xr + s * p;
            const float* __restrict ai0 = xi + s * p;
            const float* __restrict ar1 = ar0 + s * q1;
            const float* __restrict ai1 = ai0 + s * q1;
            const float* __restrict ar2 = ar1 + s * q1;
            const float* __restrict ai2 = ai1 + s * q1;
            const float* __restrict ar3 = ar2 + s * q1;
            const float* __restrict ai3 = ai2 + s * q1;
            float* __restrict r0 = yr + s * 4 * p;
            float* __restrict i0 = yi + s * 4 * p;
            float* __restrict r1 = r0 + s;
            float* __restrict i1 = i0 + s;
            float* __restrict r2 = r1 + s;
            float* __restrict i2 = i1 + s;
            float* __restrict r3 = r2 + s;
            float* __restrict i3 = i2 + s;
            for (int q = 0; q < s; ++q)
            {
                const float apcR = ar0[q] + ar2[q], apcI = ai0[q] + ai2[q];
                const float amcR = ar0[q] - ar2[q], amcI = ai0[q] - ai2[q];
                const float bpdR = ar1[q] + ar3[q], bpdI = ai1[q] + ai3[q];
                const float jbdR = -(ai1[q] - ai3[q]), jbdI = ar1[q] - ar3[q]; // j (b - d)
                const float t1R = amcR - jbdR, t1I = amcI - jbdI;
                const float t2R = apcR - bpdR, t2I = apcI - bpdI;
                const float t3R = amcR + jbdR, t3I = amcI + jbdI;
                r0[q] = apcR + bpdR;
                i0[q] = apcI + bpdI;
                r1[q] = c1 * t1R - s1 * t1I;
                i1[q] = c1 * t1I + s1 * t1R;
                r2[q] = c2 * t2R - s2 * t2I;
                i2[q] = c2 * t2I + s2 * t2R;
                r3[q] = c3 * t3R - s3 * t3I;
                i3[q] = c3 * t3I + s3 * t3R;
            }
        }
    }

    int n = 0, m = 0;
    std::vector<float> cosT, sinT, realC, realS;
    std::vector<float> ar, ai, br, bi;
};

} // namespace zygote::repair
