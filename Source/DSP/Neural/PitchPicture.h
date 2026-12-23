#pragma once

#include "DSP/Core/Fft.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace zygote::repair
{
/** A picture of the pitch, for networks (ML/zygote_ml/features.py, class Pitch; change both or none): how alike the recording is to itself
    2 to 15 ms ago, in 64 equal steps of the pitch between 500 and 65 Hz. One partial is hard to find in noise, the period that all of them
    share is not. Autocorrelation of the compressed spectrum (after Tolonen & Karjalainen 2000) of the last eight frames added up again, below
    3 kHz. Works on the frames of the network: 1024 values of 48 kHz, whatever the rate of the host, 256 apart. */
class PitchPicture
{
public:
    static constexpr int kValues = 64;

    /** Allocates. */
    void prepare()
    {
        shortFft.prepare (kSize);
        longFft.prepare (kLong);
        frame.assign (kLong, 0.0f);
        spectrumRe.assign (kLong / 2 + 1, 0.0f);
        spectrumIm.assign (kLong / 2 + 1, 0.0f);
        for (auto* v : { &pastRe, &pastIm })
            v->assign ((std::size_t) (kFrames * kBins), 0.0f);
        window.resize (kSize);
        for (int n = 0; n < kSize; ++n)
            window[(std::size_t) n] = (float) std::sin (kPi * (n + 0.5) / kSize);
        for (int b = 0; b < kBins; ++b)
        {
            const double hz = b * 48000.0 / kLong;
            weight[(std::size_t) b] = (float) (std::clamp ((hz - 40.0) / 40.0, 0.0, 1.0) * std::clamp ((3000.0 - hz) / 600.0, 0.0, 1.0));
        }
        for (int i = 0; i < 16; ++i)
        {
            cosine[(std::size_t) i] = (float) std::cos (2.0 * kPi * i / 16.0);
            sine[(std::size_t) i] = (float) std::sin (2.0 * kPi * i / 16.0);
        }
        for (int i = 0; i <= kValues; ++i)
            edge[(std::size_t) i] = (int) std::nearbyint (96.0 * std::pow (500.0 / 65.0, i / (double) kValues));
        reset();
    }

    void reset() noexcept
    {
        std::fill (pastRe.begin(), pastRe.end(), 0.0f);
        std::fill (pastIm.begin(), pastIm.end(), 0.0f);
        at = 0;
    }

    /** The spectrum of a frame, seen through the sine window. bins: values of it; above 24 kHz nothing is taken. */
    void push (const float* re, const float* im, int bins) noexcept
    {
        const int n = std::min (bins, kSize / 2 + 1);
        std::copy (re, re + n, spectrumRe.begin());
        std::copy (im, im + n, spectrumIm.begin());
        std::fill (spectrumRe.begin() + n, spectrumRe.begin() + kSize / 2 + 1, 0.0f);
        std::fill (spectrumIm.begin() + n, spectrumIm.begin() + kSize / 2 + 1, 0.0f);
        spectrumIm[0] = spectrumIm[kSize / 2] = 0.0f;
        std::fill (frame.begin(), frame.end(), 0.0f);
        shortFft.inverse (spectrumRe.data(), spectrumIm.data(), frame.data());
        for (int i = 0; i < kSize; ++i)
            frame[(std::size_t) i] *= 0.5f * window[(std::size_t) i];
        longFft.forward (frame.data(), spectrumRe.data(), spectrumIm.data());
        at = (at + 1) % kFrames;
        std::copy (spectrumRe.begin(), spectrumRe.begin() + kBins, pastRe.begin() + (std::ptrdiff_t) at * kBins);
        std::copy (spectrumIm.begin(), spectrumIm.begin() + kBins, pastIm.begin() + (std::ptrdiff_t) at * kBins);
    }

    /** 64 values from the frames so far. */
    void compute (float* out) noexcept
    {
        std::fill (spectrumRe.begin(), spectrumRe.end(), 0.0f);
        std::fill (spectrumIm.begin(), spectrumIm.end(), 0.0f);
        for (int j = 0; j < kFrames; ++j) // the oldest frame begins at 0, every following one 256 samples later: a sixteenth of the long transform
        {
            const float* re = pastRe.data() + (std::ptrdiff_t) ((at + 1 + j) % kFrames) * kBins;
            const float* im = pastIm.data() + (std::ptrdiff_t) ((at + 1 + j) % kFrames) * kBins;
            for (int b = 0; b < kBins; ++b)
            {
                const float c = cosine[(std::size_t) ((b * j) & 15)], s = -sine[(std::size_t) ((b * j) & 15)];
                spectrumRe[(std::size_t) b] += re[b] * c - im[b] * s;
                spectrumIm[(std::size_t) b] += re[b] * s + im[b] * c;
            }
        }
        for (int b = 0; b < kBins; ++b)
        {
            const float p = spectrumRe[(std::size_t) b] * spectrumRe[(std::size_t) b] + spectrumIm[(std::size_t) b] * spectrumIm[(std::size_t) b];
            spectrumRe[(std::size_t) b] = std::cbrt (p + 1.0e-12f) * weight[(std::size_t) b];
            spectrumIm[(std::size_t) b] = 0.0f;
        }
        longFft.inverse (spectrumRe.data(), spectrumIm.data(), frame.data());
        const float scale = 5.0f / std::max (frame[0], 1.0e-9f);
        for (int i = 0; i < kValues; ++i)
        {
            float top = -5.0f;
            for (int n = edge[(std::size_t) i]; n < edge[(std::size_t) i + 1]; ++n)
                top = std::max (top, frame[(std::size_t) n] * scale);
            out[i] = top;
        }
    }

private:
    static constexpr int kSize = 1024, kLong = 4096, kBins = 256, kFrames = 8;
    static constexpr double kPi = 3.14159265358979323846;

    RealFft shortFft, longFft;
    std::vector<float> frame, spectrumRe, spectrumIm, pastRe, pastIm, window;
    std::array<float, (std::size_t) kBins> weight {};
    std::array<float, 16> cosine {}, sine {};
    std::array<int, (std::size_t) (kValues + 1)> edge {};
    int at = 0;
};
} // namespace zygote::repair
