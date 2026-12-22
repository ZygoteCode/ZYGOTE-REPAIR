#pragma once

#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Core/OnePole.h"
#include "DSP/Zyda/Filtering/Svf.h"

#include <array>

#if defined(_M_X64) || defined(__SSE2__)
    #include <emmintrin.h>
    #define ZYGOTE_FILTERBANK_SSE2 1
#endif

namespace zygote::dsp
{
/** Causal, zero-latency analysis filterbank used by every ZYDA detector (docs/mathematics/
    dsp_formulation.md, section 2).

    Third-octave bands at the IEC 61260 nominal centres from 125 Hz up to min(16 kHz, 0.42 fs),
    each a 4th-order band-pass: two cascaded trapezoidal SVF band-passes normalised to unity gain
    at the centre, Q = 4.32 * 0.6436 = 2.78 each, so that the cascade is -3 dB at the third-octave
    edges (|H|^2 = 1 / (1 + Q^2 x^2)^2 = 1/2 at Q x = 0.6436) with 12 dB/oct skirts. A 2nd-order
    bank was tried first: its 6 dB/oct skirts smeared a pure 6.3 kHz tone over the neighbouring
    bands (flatness 0.26, sibilance index 22 dB) and blurred the descriptors that separate
    sibilants from flat fricatives. Band power is the squared band signal smoothed by a
    one-pole with tau_b = max(tau_min, 1.5 / f_b): short enough to follow a sibilant onset in the
    high bands (2 ms by default), long enough to remove the 2 f_b ripple of the squared output in
    the low bands. Because band power is approximately PSD(f_b) * bandwidth_b, power-weighted
    sums over the band centres approximate the linear-frequency spectral moments of the PSD.

    Per sample: two SVFs, one square and one one-pole per band (22 bands at 44.1 kHz and above),
    two bands per SSE2 instruction: the same operations in the same order as Svf::process, so
    the results are identical to the last bit. No allocation, no latency. */
class AnalysisFilterbank
{
public:
    static constexpr int kMaxBands = 24;

    void prepare (double sampleRate, double minSmoothingSeconds = 0.002) noexcept
    {
        static constexpr double kNominal[] = { 125.0, 160.0, 200.0, 250.0, 315.0, 400.0, 500.0, 630.0, 800.0,
                                               1000.0, 1250.0, 1600.0, 2000.0, 2500.0, 3150.0, 4000.0, 5000.0,
                                               6300.0, 8000.0, 10000.0, 12500.0, 16000.0 };
        fs = sampleRate;
        const double fMax = std::min (16000.0, 0.42 * fs);
        const double q = 1.0 / (std::pow (2.0, 1.0 / 6.0) - std::pow (2.0, -1.0 / 6.0)); // third-octave Q
        bands = 0;
        for (const double f : kNominal)
        {
            if (f > fMax + 1.0 || bands >= kMaxBands)
                break;
            const auto b = (std::size_t) bands;
            centre[b] = f;
            bandwidth[b] = f / q;
            Svf first, second;
            first.setParameters (f, q * 0.6436, fs);
            second.setParameters (f, q * 0.6436, fs);
            const auto c1 = first.coefficients(), c2 = second.coefficients();
            stage[0].a1[b] = c1.a1, stage[0].a2[b] = c1.a2, stage[0].a3[b] = c1.a3, stage[0].k[b] = c1.k;
            stage[1].a1[b] = c2.a1, stage[1].a2[b] = c2.a2, stage[1].a3[b] = c2.a3, stage[1].k[b] = c2.k;
            smoothing[b] = onePoleCoefficient (std::max (minSmoothingSeconds, 1.5 / f), fs);
            ++bands;
        }
        reset();
    }

    void reset() noexcept
    {
        for (auto& st : stage)
        {
            st.ic1.fill (0.0);
            st.ic2.fill (0.0);
        }
        power.fill (0.0);
        last.fill (0.0);
    }

    /** Runs every band on one input sample. */
    void process (double x) noexcept
    {
        int b = 0;
#if ZYGOTE_FILTERBANK_SSE2
        const __m128d v0 = _mm_set1_pd (x), two = _mm_set1_pd (2.0);
        for (; b + 1 < bands; b += 2)
        {
            const __m128d u = svf (stage[0], b, v0, two);
            const __m128d y = svf (stage[1], b, u, two);
            _mm_store_pd (&last[(std::size_t) b], y);
            const __m128d p = _mm_mul_pd (y, y);
            const __m128d previous = _mm_load_pd (&power[(std::size_t) b]);
            _mm_store_pd (&power[(std::size_t) b], _mm_add_pd (p, _mm_mul_pd (_mm_load_pd (&smoothing[(std::size_t) b]), _mm_sub_pd (previous, p))));
        }
#endif
        for (; b < bands; ++b)
        {
            const auto i = (std::size_t) b;
            const double y = svf (stage[1], i, svf (stage[0], i, x));
            last[i] = y;
            const double p = y * y;
            power[i] = p + smoothing[i] * (power[i] - p);
        }
    }

    [[nodiscard]] int size() const noexcept { return bands; }
    [[nodiscard]] double centreHz (int b) const noexcept { return centre[(std::size_t) b]; }
    [[nodiscard]] double bandwidthHz (int b) const noexcept { return bandwidth[(std::size_t) b]; }
    /** Smoothed band power (linear). */
    [[nodiscard]] double bandPower (int b) const noexcept { return power[(std::size_t) b]; }
    /** Power spectral density estimate at the band centre: band power / bandwidth. */
    [[nodiscard]] double bandPsd (int b) const noexcept { return power[(std::size_t) b] / bandwidth[(std::size_t) b]; }
    /** Last band-pass output sample (unity gain at the centre). */
    [[nodiscard]] double bandSignal (int b) const noexcept { return last[(std::size_t) b]; }
    /** Index of the first band whose centre is at or above f (size() if none). */
    [[nodiscard]] int firstBandAtOrAbove (double f) const noexcept
    {
        for (int b = 0; b < bands; ++b)
            if (centre[(std::size_t) b] >= f - 1.0e-6)
                return b;
        return bands;
    }

private:
    /** One SVF per band, the bands side by side (Svf::process, normalised band-pass output). */
    struct Stage
    {
        alignas (16) std::array<double, kMaxBands> a1 {}, a2 {}, a3 {}, k {}, ic1 {}, ic2 {};
    };

    static double svf (Stage& s, std::size_t b, double v0) noexcept
    {
        const double v3 = v0 - s.ic2[b];
        const double v1 = s.a1[b] * s.ic1[b] + s.a2[b] * v3;
        const double v2 = s.ic2[b] + s.a2[b] * s.ic1[b] + s.a3[b] * v3;
        s.ic1[b] = 2.0 * v1 - s.ic1[b];
        s.ic2[b] = 2.0 * v2 - s.ic2[b];
        return s.k[b] * v1;
    }

#if ZYGOTE_FILTERBANK_SSE2
    static __m128d svf (Stage& s, int b, __m128d v0, __m128d two) noexcept
    {
        const auto i = (std::size_t) b;
        const __m128d ic1 = _mm_load_pd (&s.ic1[i]), ic2 = _mm_load_pd (&s.ic2[i]);
        const __m128d a1 = _mm_load_pd (&s.a1[i]), a2 = _mm_load_pd (&s.a2[i]), a3 = _mm_load_pd (&s.a3[i]);
        const __m128d v3 = _mm_sub_pd (v0, ic2);
        const __m128d v1 = _mm_add_pd (_mm_mul_pd (a1, ic1), _mm_mul_pd (a2, v3));
        const __m128d v2 = _mm_add_pd (_mm_add_pd (ic2, _mm_mul_pd (a2, ic1)), _mm_mul_pd (a3, v3));
        _mm_store_pd (&s.ic1[i], _mm_sub_pd (_mm_mul_pd (two, v1), ic1));
        _mm_store_pd (&s.ic2[i], _mm_sub_pd (_mm_mul_pd (two, v2), ic2));
        return _mm_mul_pd (_mm_load_pd (&s.k[i]), v1);
    }
#endif

    double fs = 48000.0;
    int bands = 0;
    std::array<Stage, 2> stage {};
    alignas (16) std::array<double, kMaxBands> smoothing {}, power {}, last {};
    std::array<double, kMaxBands> centre {}, bandwidth {};
};

} // namespace zygote::dsp
