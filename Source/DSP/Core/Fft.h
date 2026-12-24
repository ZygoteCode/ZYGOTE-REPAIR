#pragma once

#include "DSP/Core/MathUtils.h"

#include <utility>
#include <vector>

namespace zygote::repair
{
/** Real FFT in single precision: Stockham autosort radix-4 (with one radix-2 pass when needed, then radix 3 and 5) on split
    real / imaginary arrays, half-size complex transform for real data. prepare() allocates, the
    transforms do not. Sizes: multiples of 4 from 32 with no prime factor above 5. */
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
        const auto next = [&] (int radix) {
            std::swap (xr, yr);
            std::swap (xi, yi);
            len /= radix;
            stride *= radix;
        };
        while (len % 4 == 0)
        {
            pass4 (len, stride, xr, xi, yr, yi);
            next (4);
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
            return { xr, xi };
        }
        if (len % 2 == 0)
        {
            pass2 (len, stride, xr, xi, yr, yi);
            next (2);
        }
        while (len % 3 == 0)
        {
            pass3 (len, stride, xr, xi, yr, yi);
            next (3);
        }
        while (len % 5 == 0)
        {
            pass5 (len, stride, xr, xi, yr, yi);
            next (5);
        }
        return { xr, xi };
    }

    /** r + j i, turned by the twiddle number `index`, to (outR, outI). */
    void turn (float r, float i, std::size_t index, float& outR, float& outI) const noexcept
    {
        const float c = cosT[index], s = sinT[index];
        outR = c * r - s * i;
        outI = c * i + s * r;
    }

    void pass2 (int len, int s, const float* __restrict xr, const float* __restrict xi, float* __restrict yr, float* __restrict yi) const noexcept
    {
        const int far = s * (len / 2);
        for (int p = 0; p < len / 2; ++p)
        {
            const auto w = (std::size_t) (p * s);
            const int from = s * p, to = 2 * s * p;
            for (int q = 0; q < s; ++q)
            {
                const int a = from + q, b = a + far, o = to + q;
                const float r0 = xr[a], i0 = xi[a], r1 = xr[b], i1 = xi[b];
                yr[o] = r0 + r1;
                yi[o] = i0 + i1;
                turn (r0 - r1, i0 - i1, w, yr[o + s], yi[o + s]);
            }
        }
    }

    void pass3 (int len, int s, const float* __restrict xr, const float* __restrict xi, float* __restrict yr, float* __restrict yi) const noexcept
    {
        constexpr float sine = 0.866025403784438647f; // of a third of a turn
        const int far = s * (len / 3);
        for (int p = 0; p < len / 3; ++p)
        {
            const auto w = (std::size_t) (p * s);
            const int from = s * p, to = 3 * s * p;
            for (int q = 0; q < s; ++q)
            {
                const int a = from + q, b = a + far, c = b + far, o = to + q;
                const float sumR = xr[b] + xr[c], sumI = xi[b] + xi[c], difR = sine * (xr[b] - xr[c]), difI = sine * (xi[b] - xi[c]);
                const float midR = xr[a] - 0.5f * sumR, midI = xi[a] - 0.5f * sumI;
                yr[o] = xr[a] + sumR;
                yi[o] = xi[a] + sumI;
                turn (midR + difI, midI - difR, w, yr[o + s], yi[o + s]);
                turn (midR - difI, midI + difR, 2 * w, yr[o + 2 * s], yi[o + 2 * s]);
            }
        }
    }

    void pass5 (int len, int s, const float* __restrict xr, const float* __restrict xi, float* __restrict yr, float* __restrict yi) const noexcept
    {
        constexpr float c1 = 0.309016994374947424f, c2 = -0.809016994374947424f, s1 = 0.951056516295153572f, s2 = 0.587785252292473129f; // one and two fifths of a turn
        const int far = s * (len / 5);
        for (int p = 0; p < len / 5; ++p)
        {
            const auto w = (std::size_t) (p * s);
            const int from = s * p, to = 5 * s * p;
            for (int q = 0; q < s; ++q)
            {
                const int a = from + q, b = a + far, c = b + far, d = c + far, e = d + far, o = to + q;
                const float outR = xr[b] + xr[e], outI = xi[b] + xi[e], inR = xr[c] + xr[d], inI = xi[c] + xi[d];
                const float odR = xr[b] - xr[e], odI = xi[b] - xi[e], idR = xr[c] - xr[d], idI = xi[c] - xi[d];
                const float m1R = xr[a] + c1 * outR + c2 * inR, m1I = xi[a] + c1 * outI + c2 * inI;
                const float m2R = xr[a] + c2 * outR + c1 * inR, m2I = xi[a] + c2 * outI + c1 * inI;
                const float n1R = s1 * odR + s2 * idR, n1I = s1 * odI + s2 * idI;
                const float n2R = s2 * odR - s1 * idR, n2I = s2 * odI - s1 * idI;
                yr[o] = xr[a] + outR + inR;
                yi[o] = xi[a] + outI + inI;
                turn (m1R + n1I, m1I - n1R, w, yr[o + s], yi[o + s]);
                turn (m2R + n2I, m2I - n2R, 2 * w, yr[o + 2 * s], yi[o + 2 * s]);
                turn (m2R - n2I, m2I + n2R, 3 * w, yr[o + 3 * s], yi[o + 3 * s]);
                turn (m1R - n1I, m1I + n1R, 4 * w, yr[o + 4 * s], yi[o + 4 * s]);
            }
        }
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
