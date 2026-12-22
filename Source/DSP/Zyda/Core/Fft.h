#pragma once

#include "DSP/Zyda/Core/MathUtils.h"

#include <complex>
#include <vector>

namespace zygote::dsp
{
/** Iterative radix-2 complex FFT (decimation in time) with precomputed twiddles and bit-reversal
    table. Sizes are powers of two; all memory is allocated in prepare(). forward(): X[k] =
    sum x[n] e^{-j 2 pi k n / N}; inverse() divides by N, so inverse(forward(x)) == x. */
class Fft
{
public:
    void prepare (int size)
    {
        n = 1;
        bits = 0;
        while (n < size)
        {
            n <<= 1;
            ++bits;
        }
        twiddle.resize ((std::size_t) n / 2);
        for (int k = 0; k < n / 2; ++k)
            twiddle[(std::size_t) k] = std::polar (1.0, -2.0 * kPi * k / n);
        reversed.resize ((std::size_t) n);
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                r |= ((i >> b) & 1) << (bits - 1 - b);
            reversed[(std::size_t) i] = r;
        }
    }

    [[nodiscard]] int size() const noexcept { return n; }

    void forward (std::complex<double>* data) const noexcept { transform (data, false); }

    void inverse (std::complex<double>* data) const noexcept
    {
        transform (data, true);
        const double scale = 1.0 / n;
        for (int i = 0; i < n; ++i)
            data[i] *= scale;
    }

private:
    void transform (std::complex<double>* data, bool inverse) const noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const int r = reversed[(std::size_t) i];
            if (r > i)
                std::swap (data[i], data[r]);
        }
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2;
            const int step = n / len;
            for (int start = 0; start < n; start += len)
            {
                for (int k = 0; k < half; ++k)
                {
                    std::complex<double> w = twiddle[(std::size_t) (k * step)];
                    if (inverse)
                        w = std::conj (w);
                    const std::complex<double> a = data[start + k];
                    const std::complex<double> b = data[start + k + half] * w;
                    data[start + k] = a + b;
                    data[start + k + half] = a - b;
                }
            }
        }
    }

    int n = 1, bits = 0;
    std::vector<std::complex<double>> twiddle;
    std::vector<int> reversed;
};

} // namespace zygote::dsp
