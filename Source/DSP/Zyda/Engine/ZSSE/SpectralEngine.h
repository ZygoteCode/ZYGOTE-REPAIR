#pragma once

#include "DSP/Zyda/Core/Fft.h"
#include "DSP/Zyda/Core/MathUtils.h"

#include <complex>
#include <vector>

namespace zygote::dsp
{
/** ZSSE methods B + C (harmonic/noise-aware time-frequency masking), used by the High Quality and
    Ultra performance modes (docs/mathematics/dsp_formulation.md, section 7).

    Weighted overlap-add STFT: periodic sqrt-Hann analysis and synthesis windows, hop N/4 (the
    squared window is a periodic Hann, whose 75 %-overlap sum is exactly 2: COLA, and NOLA holds),
    so with every bin gain at 1 the output is the input delayed by exactly N samples.
    Per frame:
      harmonic map  H(k) = S(prominence_k; 8, 14) for local maxima (k +- 2) whose level exceeds
                    the dB mean of k +- 6 bins, kept only if a peak was within +-1 bin in the
                    previous frame (harmonics persist, noise peaks rarely do: for Rayleigh-
                    distributed noise magnitudes an excursion 9 dB above the median has a
                    probability of ~0.4 %, about 1 % above the dB mean used here; with 75 %
                    overlap consecutive frames are correlated, so persistence is a heuristic)
      region mask   m_r(f) = 1 - (1 - g_r) w_r(f),  w_r a raised-cosine window in log2 f around
                    the region centre (width in octaves)
      bin gain      g(k) = max(prod_r m_r(f_k), floor) + (1 - ...) * protection * H(k)
    Real gains: zero phase per frame, constant group delay (linear phase). No allocation after
    prepare(). */
class SpectralEngine
{
public:
    /** Bell: raised-cosine window in log2 f (centre, full width in octaves). Flat: every bin.
        HighShelf: 0 below the edge (centreHz), raised-cosine rise over widthOct, 1 above. */
    enum class Shape { Bell, Flat, HighShelf };

    struct Band
    {
        double gain;      // linear gain at the centre (or above the edge)
        double centreHz;
        double widthOct;
        Shape shape;      // Bell when left out of the braces
    };

    static constexpr int kMaxBands = 8;

    struct Mask
    {
        Band bands[kMaxBands];           // written by whoever adds them: a mask is built at every sample
        int numBands = 0;
        int numOverProtection = 0;       // more bands, after the first numBands, applied after the
                                         // harmonic protection, which therefore cannot undo them
        double harmonicProtection = 0.5; // 0..1
        double floorGain = 0.03;         // per-bin floor (Gain Floor)
    };

    void prepare (double sampleRate, int fftSize)
    {
        fs = sampleRate;
        fft.prepare (fftSize);
        n = fft.size();
        hop = n / 4;
        window.resize ((std::size_t) n);
        for (int i = 0; i < n; ++i)
            window[(std::size_t) i] = std::sqrt (0.5 * (1.0 - std::cos (2.0 * kPi * i / n)));
        input.assign ((std::size_t) n, 0.0);
        accumulator.assign ((std::size_t) (2 * n), 0.0);
        frame.assign ((std::size_t) n, {});
        magnitudeDb.assign ((std::size_t) (n / 2 + 1), 0.0);
        harmonic.assign ((std::size_t) (n / 2 + 1), 0.0);
        previousPeak.assign ((std::size_t) (n / 2 + 1), char (0));
        currentPeak.assign ((std::size_t) (n / 2 + 1), char (0));
        gains.assign ((std::size_t) (n / 2 + 1), 1.0);
        prefix.assign ((std::size_t) (n / 2 + 2), 0.0);
        reset();
    }

    void reset() noexcept
    {
        std::fill (input.begin(), input.end(), 0.0);
        std::fill (accumulator.begin(), accumulator.end(), 0.0);
        std::fill (previousPeak.begin(), previousPeak.end(), char (0));
        std::fill (harmonic.begin(), harmonic.end(), 0.0);
        std::fill (gains.begin(), gains.end(), 1.0);
        time = 0;
    }

    [[nodiscard]] int latencySamples() const noexcept { return n; }
    [[nodiscard]] int fftSize() const noexcept { return n; }

    /** Pushes one sample; the mask is read when a frame is due (every hop). Returns the output
        sample, delayed by exactly N samples. */
    double process (double x, const Mask& mask) noexcept
    {
        input[(std::size_t) (time & (n - 1))] = x;
        if (frameDue())
            computeFrame (mask);
        const auto readPos = (std::size_t) ((time + n) & (2 * n - 1));
        const double y = accumulator[readPos];
        accumulator[readPos] = 0.0;
        ++time;
        return y;
    }

    /** True when the next process() call works on a frame, the only one that reads the mask. */
    [[nodiscard]] bool frameDue() const noexcept { return ((time + 1) & (hop - 1)) == 0; }

    /** Mean bin gain over the last frame, weighted by bin energy (display / telemetry). */
    [[nodiscard]] double lastFrameEnergyGain() const noexcept { return lastEnergyGain; }

private:
    /** Product of the gains of the bands [from, to) at frequency f. */
    static double gainOf (const Mask& mask, int from, int to, double f) noexcept
    {
        double g = 1.0;
        for (int b = from; b < to; ++b)
        {
            const Band& band = mask.bands[b];
            if (band.gain == 1.0)
                continue; // no logarithm for a band that does nothing (most of the time)
            double w = 1.0;
            if (band.shape == Shape::Bell)
            {
                const double d = std::abs (std::log2 (f / band.centreHz)) / std::max (band.widthOct * 0.5, 1.0e-3);
                w = d < 1.0 ? 0.5 * (1.0 + std::cos (kPi * d)) : 0.0;
            }
            else if (band.shape == Shape::HighShelf)
            {
                const double t = std::log2 (f / band.centreHz) / std::max (band.widthOct, 1.0e-3) + 0.5;
                w = t <= 0.0 ? 0.0 : t >= 1.0 ? 1.0 : 0.5 * (1.0 - std::cos (kPi * t));
            }
            g *= 1.0 - (1.0 - band.gain) * w;
        }
        return g;
    }

    void computeFrame (const Mask& mask) noexcept
    {
        // Frame = the latest N input samples, oldest first.
        for (int i = 0; i < n; ++i)
        {
            const double v = input[(std::size_t) ((time + 1 + i) & (n - 1))];
            frame[(std::size_t) i] = { v * window[(std::size_t) i], 0.0 };
        }
        fft.forward (frame.data());

        const int bins = n / 2 + 1;
        for (int k = 0; k < bins; ++k)
            magnitudeDb[(std::size_t) k] = powerToDb (std::norm (frame[(std::size_t) k]) + 1.0e-30);

        // Harmonic map: prominent local maxima that persist across frames.
        prefix[0] = 0.0;
        for (int k = 0; k < bins; ++k)
            prefix[(std::size_t) k + 1] = prefix[(std::size_t) k] + magnitudeDb[(std::size_t) k];
        std::fill (currentPeak.begin(), currentPeak.end(), char (0));
        std::fill (harmonic.begin(), harmonic.end(), 0.0);
        for (int k = 2; k < bins - 2; ++k)
        {
            const double m = magnitudeDb[(std::size_t) k];
            if (m <= magnitudeDb[(std::size_t) k - 1] || m <= magnitudeDb[(std::size_t) k + 1]
                || m <= magnitudeDb[(std::size_t) k - 2] || m <= magnitudeDb[(std::size_t) k + 2])
                continue;
            const int lo = std::max (0, k - 6), hi = std::min (bins - 1, k + 6);
            const double mean = (prefix[(std::size_t) hi + 1] - prefix[(std::size_t) lo]) / (hi - lo + 1);
            const double h = smoothstep (m - mean, 8.0, 14.0);
            if (h <= 0.0)
                continue;
            currentPeak[(std::size_t) k] = 1;
            const bool persisted = previousPeak[(std::size_t) k - 1] || previousPeak[(std::size_t) k] || previousPeak[(std::size_t) k + 1];
            if (! persisted)
                continue;
            for (int j = k - 1; j <= k + 1; ++j)
                harmonic[(std::size_t) j] = std::max (harmonic[(std::size_t) j], h);
        }
        std::swap (previousPeak, currentPeak);

        // Bin gains.
        double eIn = 0.0, eOut = 0.0;
        for (int k = 0; k < bins; ++k)
        {
            const double f = std::max (1.0, k * fs / n);
            double g = std::max (gainOf (mask, 0, mask.numBands, f), mask.floorGain);
            g += (1.0 - g) * clamp01 (mask.harmonicProtection) * harmonic[(std::size_t) k];
            if (mask.numOverProtection > 0)
                g = std::max (g * gainOf (mask, mask.numBands, mask.numBands + mask.numOverProtection, f), mask.floorGain);
            gains[(std::size_t) k] = g;
            const double e = std::norm (frame[(std::size_t) k]);
            eIn += e;
            eOut += e * g * g;
        }
        lastEnergyGain = eIn > 1.0e-30 ? std::sqrt (eOut / eIn) : 1.0;

        for (int k = 0; k < bins; ++k)
            frame[(std::size_t) k] *= gains[(std::size_t) k];
        for (int k = 1; k < n / 2; ++k)
            frame[(std::size_t) (n - k)] = std::conj (frame[(std::size_t) k]);
        fft.inverse (frame.data());

        // Overlap-add: the frame covers input times [time - N + 1, time]; 0.5 = 1 / sum(Hann).
        const long long start = time - n + 1;
        for (int i = 0; i < n; ++i)
        {
            const auto pos = (std::size_t) ((start + i) & (2 * n - 1)); // also for the first frames, where start < 0
            accumulator[pos] += 0.5 * frame[(std::size_t) i].real() * window[(std::size_t) i];
        }
    }

    double fs = 48000.0;
    Fft fft;
    int n = 512, hop = 128;
    long long time = 0;
    std::vector<double> window, input, accumulator, magnitudeDb, harmonic, gains, prefix;
    std::vector<std::complex<double>> frame;
    std::vector<char> previousPeak, currentPeak;
    double lastEnergyGain = 1.0;
};

} // namespace zygote::dsp
