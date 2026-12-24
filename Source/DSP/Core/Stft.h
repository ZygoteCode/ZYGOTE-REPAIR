#pragma once

#include "DSP/Core/Fft.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace zygote::repair
{
/** Length of the common transform: 21.3 ms, as the networks learned it at 48 kHz. At 44.1 kHz and its multiples a power of two lasts
    9 % too long, and a network hears every voice slower and every partial in another place; 15/16 of it are 2 % off.
    powerOfTwo: as in version 0.1, for sessions that have to sound as they did. */
[[nodiscard]] inline int transformSize (double sampleRate, bool powerOfTwo = false) noexcept
{
    int size = 1024;
    while (size * 48000.0 < 1024.0 * sampleRate * 0.75)
        size *= 2;
    const int shorter = size / 16 * 15;
    return powerOfTwo || std::abs (shorter * 48000.0 / (1024.0 * sampleRate) - 1.0) > 0.03 ? size : shorter;
}

/** Analysis / synthesis window pair with perfect reconstruction.
    shortHalf = 0: symmetric square-root Hann windows, latency = size.
    shortHalf = M: asymmetric pair (Mauler & Martin 2007): a long analysis window that keeps the
    frequency resolution of `size` and a synthesis window that only covers the newest 2M samples,
    so the latency is 2M samples instead of `size`. */
struct StftWindow
{
    int size = 0, hop = 0, latency = 0;
    std::vector<float> analysis, synthesis;

    void design (int sizeIn, int hopIn, int shortHalf)
    {
        size = sizeIn;
        hop = hopIn;
        analysis.assign ((std::size_t) size, 0.0f);
        synthesis.assign ((std::size_t) size, 0.0f);
        const auto hann = [] (int length, int i) { return 0.5 - 0.5 * std::cos (kTwoPi * i / length); };
        if (shortHalf <= 0)
        {
            const double scale = 2.0 * hop / size; // sum of Hann windows at this hop = size / (2 hop)
            for (int i = 0; i < size; ++i)
            {
                const double w = std::sqrt (hann (size, i));
                analysis[(std::size_t) i] = (float) w;
                synthesis[(std::size_t) i] = (float) (w * scale);
            }
            latency = size;
            return;
        }
        const int M = shortHalf, rise = size - M;
        const double scale = (double) hop / M;
        for (int i = 0; i < size; ++i)
        {
            const double a = i < rise ? std::sqrt (hann (2 * rise, i)) : std::sqrt (hann (2 * M, i - (size - 2 * M)));
            const double product = i >= size - 2 * M ? hann (2 * M, i - (size - 2 * M)) : 0.0;
            analysis[(std::size_t) i] = (float) a;
            synthesis[(std::size_t) i] = (float) (a > 1.0e-9 ? product / a * scale : 0.0);
        }
        latency = 2 * M;
    }
};

/** Streaming multi-channel STFT with overlap-add. The number of analysed inputs and synthesised outputs
    can differ (side-chain inputs, separate "removed signal" outputs). */
class StftBank
{
public:
    static constexpr int kMaxIn = 4, kMaxOut = 4;

    void prepare (int maxSize, int inputs, int outputs)
    {
        numIn = std::clamp (inputs, 1, kMaxIn);
        numOut = std::clamp (outputs, 1, kMaxOut);
        capacity = maxSize;
        for (int c = 0; c < kMaxIn; ++c)
        {
            const auto s = (std::size_t) (c < numIn ? maxSize : 0);
            ring[(std::size_t) c].assign (s, 0.0f);
            inRe[(std::size_t) c].assign (c < numIn ? s / 2 + 1 : 0, 0.0f);
            inIm[(std::size_t) c].assign (c < numIn ? s / 2 + 1 : 0, 0.0f);
        }
        for (int c = 0; c < kMaxOut; ++c)
        {
            const auto s = (std::size_t) (c < numOut ? maxSize : 0);
            ola[(std::size_t) c].assign (s, 0.0f);
            outRe[(std::size_t) c].assign (c < numOut ? s / 2 + 1 : 0, 0.0f);
            outIm[(std::size_t) c].assign (c < numOut ? s / 2 + 1 : 0, 0.0f);
        }
        frame.assign ((std::size_t) maxSize, 0.0f);
    }

    /** Selects a window pair and a matching FFT (both owned by the caller) and clears the state. */
    void configure (const StftWindow& w, RealFft& f) noexcept
    {
        window = &w;
        fft = &f;
        reset();
    }

    void reset() noexcept
    {
        for (auto& r : ring)
            std::fill (r.begin(), r.end(), 0.0f);
        for (auto& r : ola)
            std::fill (r.begin(), r.end(), 0.0f);
        pos = 0;
        filled = 0;
    }

    [[nodiscard]] int latency() const noexcept { return window != nullptr ? window->latency : 0; }
    [[nodiscard]] int numBins() const noexcept { return window->size / 2 + 1; }

    std::array<std::vector<float>, kMaxIn> inRe, inIm;    // spectra of the current frame
    std::array<std::vector<float>, kMaxOut> outRe, outIm; // to be filled by the frame callback

    /** in[c] (numIn pointers, null = silence), out[c] (numOut pointers, null = not wanted). In-place use is
        allowed. onFrame (consumed) is called once per hop, after the inputs were transformed; `consumed` is the
        number of samples of this block that the frame already contains. */
    template <typename OnFrame>
    void process (const float* const* in, float* const* out, int numSamples, int activeInputs, int activeOutputs, OnFrame&& onFrame) noexcept
    {
        const int size = window->size, hop = window->hop, tail = size - window->latency;
        int done = 0;
        while (done < numSamples)
        {
            const int n = std::min (numSamples - done, hop - filled);
            // `pos` is where the oldest sample of the ring sits; the newest hop is being written there.
            for (int i = 0; i < n; ++i)
            {
                const int w = pos + filled + i;
                std::array<float, kMaxIn> x {};
                for (int c = 0; c < numIn; ++c)
                    x[(std::size_t) c] = in[c] != nullptr ? in[c][done + i] : 0.0f;
                for (int c = 0; c < numOut; ++c)
                    if (out[c] != nullptr)
                    {
                        int r = w + tail;
                        if (r >= size)
                            r -= size;
                        out[c][done + i] = ola[(std::size_t) c][(std::size_t) r];
                    }
                for (int c = 0; c < numIn; ++c)
                    ring[(std::size_t) c][(std::size_t) w] = x[(std::size_t) c];
            }
            filled += n;
            done += n;
            if (filled == hop)
            {
                filled = 0;
                advance (size, hop, activeInputs, activeOutputs, done, onFrame);
            }
        }
    }

    /** Spectrum of an input through another window of the same size, for the frame at hand: only inside onFrame. */
    void listen (const std::vector<float>& other, int input, float* re, float* im) noexcept
    {
        const int size = window->size, first = size - pos;
        const float* r = ring[(std::size_t) input].data();
        for (int i = 0; i < size; ++i)
            frame[(std::size_t) i] = r[i < first ? pos + i : i - first] * other[(std::size_t) i];
        fft->forward (frame.data(), re, im);
    }

private:
    template <typename OnFrame>
    void advance (int size, int hop, int activeInputs, int activeOutputs, int consumed, OnFrame&& onFrame) noexcept
    {
        // The consumed output segment becomes the far end of the overlap-add buffer.
        const int tail = size - window->latency;
        for (int c = 0; c < numOut; ++c)
            for (int i = 0; i < hop; ++i)
            {
                int r = pos + i + tail;
                if (r >= size)
                    r -= size;
                ola[(std::size_t) c][(std::size_t) r] = 0.0f;
            }
        pos += hop;
        if (pos >= size)
            pos = 0;

        for (int c = 0; c < std::min (numIn, activeInputs); ++c)
        {
            const float* r = ring[(std::size_t) c].data();
            const int first = size - pos;
            const float* w = window->analysis.data();
            for (int i = 0; i < first; ++i)
                frame[(std::size_t) i] = r[pos + i] * w[i];
            for (int i = first; i < size; ++i)
                frame[(std::size_t) i] = r[i - first] * w[i];
            fft->forward (frame.data(), inRe[(std::size_t) c].data(), inIm[(std::size_t) c].data());
        }
        onFrame (consumed);
        for (int c = 0; c < std::min (numOut, activeOutputs); ++c)
        {
            fft->inverse (outRe[(std::size_t) c].data(), outIm[(std::size_t) c].data(), frame.data());
            float* o = ola[(std::size_t) c].data();
            const float* w = window->synthesis.data();
            const int start = size - window->latency, first = size - pos;
            for (int i = start; i < size; ++i)
                o[i < first ? pos + i : i - first] += frame[(std::size_t) i] * w[i];
        }
    }

    const StftWindow* window = nullptr;
    RealFft* fft = nullptr;
    int numIn = 1, numOut = 1, capacity = 0, pos = 0, filled = 0;
    std::array<std::vector<float>, kMaxIn> ring;
    std::array<std::vector<float>, kMaxOut> ola;
    std::vector<float> frame;
};

} // namespace zygote::repair
