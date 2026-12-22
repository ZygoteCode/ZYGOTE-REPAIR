#pragma once

#include "DSP/Zyda/Filtering/Svf.h"

#include <algorithm>
#include <array>

#if defined(_M_X64) || defined(__SSE2__)
    #include <emmintrin.h>
    #define ZYGOTE_PITCH_SSE2 1
#endif
#include <cmath>
#include <cstdint>

namespace zygote::dsp
{
/** Deterministic fundamental-frequency and periodicity tracker: YIN (de Cheveigné & Kawahara,
    JASA 2002) on a decimated copy of the input. (Shared with ZYGOTE COMP, where it was written and
    tested; here the window and hop are parameters.)

      - anti-alias: two cascaded TPT low-pass sections at 900 Hz (Butterworth Q), then one sample
        every M = round(fs / 8000) on the global sample grid (block-size invariant);
      - every 10 ms: difference function d(tau) over a 25 ms window for lags of 1 ms .. 1/55 s,
        cumulative-mean normalisation d'(tau), the first lag below 0.15 followed down to its local
        minimum (else the global minimum), parabolic interpolation;
      - outputs, held between analyses: f0 (Hz), periodicity 1 - d'(tau*) in [0, 1] (about 1 for a
        clean voiced vowel, near 0 for noise, breaths and fricatives).
    Range 55 Hz .. 1 kHz (speech and most singing). Fixed-size storage, no allocation; about
    3 million multiply-adds per second. */
class PitchTracker
{
public:
    static constexpr int kMaxWindow = 256, kMaxLag = 256, kRing = 512;

    /** windowSeconds: YIN integration window (25 ms in ZYGOTE COMP; ZYDA uses 15 ms so that a
        voiced/unvoiced change is seen within one syllable onset); hopSeconds: analysis period. */
    void prepare (double sampleRate, double windowSeconds = 0.025, double hopSeconds = 0.010) noexcept
    {
        decimation = std::max (1, (int) std::lround (sampleRate / 8000.0));
        fsd = sampleRate / decimation;
        window = std::clamp ((int) std::lround (windowSeconds * fsd), 16, kMaxWindow);
        lagMax = std::min (kMaxLag - 2, (int) std::lround (fsd / 55.0));
        lagMin = std::max (2, (int) std::lround (fsd / 1000.0));
        hop = std::max (1, (int) std::lround (hopSeconds * fsd));
        lp1.setParameters (900.0, 0.70710678118654752440, sampleRate);
        lp2.setParameters (900.0, 0.70710678118654752440, sampleRate);
        reset();
    }

    void reset() noexcept
    {
        ring.fill (0.0);
        write = filled = hopCount = 0;
        f0Hz = 0.0;
        periodicityValue = 0.0;
        lp1.reset();
        lp2.reset();
    }

    /** Feeds one input sample; sampleIndex is the processor's global sample counter. */
    void push (double x, std::uint64_t sampleIndex) noexcept
    {
        const double y = lp2.process (lp1.process (x).lp).lp;
        if (sampleIndex % (std::uint64_t) decimation != 0)
            return;
        ring[(std::size_t) write] = y;
        write = (write + 1) % kRing;
        filled = std::min (filled + 1, kRing);
        if (++hopCount >= hop)
        {
            hopCount = 0;
            if (filled >= window + lagMax + 1)
                analyse();
        }
    }

    [[nodiscard]] double f0() const noexcept { return f0Hz; }
    [[nodiscard]] double periodicity() const noexcept { return periodicityValue; }

private:
    void analyse() noexcept
    {
        // Frame: the latest window + lagMax + 1 decimated samples, oldest first.
        const int n = window + lagMax + 1;
        std::array<double, kRing> frame {};
        double energy = 0.0;
        for (int i = 0; i < n; ++i)
        {
            frame[(std::size_t) i] = ring[(std::size_t) ((write - n + i + kRing) % kRing)];
            if (i < window)
                energy += frame[(std::size_t) i] * frame[(std::size_t) i];
        }
        if (energy < 1.0e-12 * window)
        {
            periodicityValue = 0.0;
            return;
        }

        std::array<double, kMaxLag> dPrime {};
        dPrime[0] = 1.0;
        // Difference function, four lags at a time: four independent sums, each in the order j = 0,
        // 1, 2... as before, so every value is the same to the last bit, about three times sooner.
        std::array<double, kMaxLag> diff {};
        int lag = 1;
        for (; lag + 3 <= lagMax; lag += 4)
        {
            const double* a = frame.data();
            const double* b = frame.data() + lag;
#if ZYGOTE_PITCH_SSE2
            __m128d d01 = _mm_setzero_pd(), d23 = _mm_setzero_pd(); // lanes: lags lag, lag + 1 | lag + 2, lag + 3
            for (int j = 0; j < window; ++j)
            {
                const __m128d x = _mm_set1_pd (a[j]);
                const __m128d e01 = _mm_sub_pd (x, _mm_loadu_pd (b + j)), e23 = _mm_sub_pd (x, _mm_loadu_pd (b + j + 2));
                d01 = _mm_add_pd (d01, _mm_mul_pd (e01, e01));
                d23 = _mm_add_pd (d23, _mm_mul_pd (e23, e23));
            }
            _mm_storeu_pd (&diff[(std::size_t) lag], d01);
            _mm_storeu_pd (&diff[(std::size_t) lag + 2], d23);
#else
            double d0 = 0.0, d1 = 0.0, d2 = 0.0, d3 = 0.0;
            for (int j = 0; j < window; ++j)
            {
                const double x = a[j];
                const double e0 = x - b[j], e1 = x - b[j + 1], e2 = x - b[j + 2], e3 = x - b[j + 3];
                d0 += e0 * e0;
                d1 += e1 * e1;
                d2 += e2 * e2;
                d3 += e3 * e3;
            }
            diff[(std::size_t) lag] = d0;
            diff[(std::size_t) lag + 1] = d1;
            diff[(std::size_t) lag + 2] = d2;
            diff[(std::size_t) lag + 3] = d3;
#endif
        }
        for (; lag <= lagMax; ++lag)
        {
            double d = 0.0;
            for (int j = 0; j < window; ++j)
            {
                const double e = frame[(std::size_t) j] - frame[(std::size_t) (j + lag)];
                d += e * e;
            }
            diff[(std::size_t) lag] = d;
        }
        double running = 0.0;
        for (lag = 1; lag <= lagMax; ++lag)
        {
            const double d = diff[(std::size_t) lag];
            running += d;
            dPrime[(std::size_t) lag] = (running > 0.0) ? d * lag / running : 1.0;
        }

        int best = -1;
        for (int tau = lagMin; tau < lagMax; ++tau)
            if (dPrime[(std::size_t) tau] < kThreshold)
            {
                while (tau + 1 < lagMax && dPrime[(std::size_t) (tau + 1)] < dPrime[(std::size_t) tau])
                    ++tau;
                best = tau;
                break;
            }
        if (best < 0)
        {
            best = lagMin;
            for (int tau = lagMin + 1; tau < lagMax; ++tau)
                if (dPrime[(std::size_t) tau] < dPrime[(std::size_t) best])
                    best = tau;
        }

        // Parabolic interpolation of the minimum.
        double shift = 0.0;
        if (best > lagMin && best < lagMax - 1)
        {
            const double a = dPrime[(std::size_t) (best - 1)], b = dPrime[(std::size_t) best], c = dPrime[(std::size_t) (best + 1)];
            const double den = a - 2.0 * b + c;
            if (den > 1.0e-12)
                shift = std::clamp (0.5 * (a - c) / den, -0.5, 0.5);
        }
        periodicityValue = std::clamp (1.0 - dPrime[(std::size_t) best], 0.0, 1.0);
        f0Hz = fsd / (best + shift);
    }

    static constexpr double kThreshold = 0.15;

    Svf lp1, lp2;
    std::array<double, kRing> ring {};
    int decimation = 6, window = 200, lagMax = 145, lagMin = 8, hop = 80;
    double fsd = 8000.0;
    int write = 0, filled = 0, hopCount = 0;
    double f0Hz = 0.0, periodicityValue = 0.0;
};

} // namespace zygote::dsp
