#pragma once

#include "DSP/Core/FastMath.h"
#include "DSP/Core/MathUtils.h"

#include <array>

namespace zygote::repair
{
/** Factor exp (E1 (v) / 2) of the log-spectral-amplitude estimator (Ephraim & Malah 1985), tabulated over
    log2 v. The estimator is G = xi / (1 + xi) * factor (v), v = gamma xi / (1 + xi). */
class LsaTable
{
public:
    LsaTable() noexcept
    {
        for (int i = 0; i < kSize; ++i)
        {
            const double v = std::exp2 (kLow + (double) i / kPerOctave);
            table[(std::size_t) i] = (float) std::exp (0.5 * expIntegral (v));
        }
    }
    [[nodiscard]] float factor (float v) const noexcept
    {
        float pos = (fastLog2 (v < 1.0e-5f ? 1.0e-5f : v) - (float) kLow) * (float) kPerOctave;
        pos = pos < 0.0f ? 0.0f : (pos > (float) (kSize - 2) ? (float) (kSize - 2) : pos);
        const int i = (int) pos;
        const float f = pos - (float) i;
        return table[(std::size_t) i] + f * (table[(std::size_t) i + 1] - table[(std::size_t) i]);
    }
    static const LsaTable& instance() noexcept
    {
        static const LsaTable t;
        return t;
    }

    /** E1(x) = integral from x to infinity of exp (-t) / t dt (series below 1, continued fraction above). */
    static double expIntegral (double x) noexcept
    {
        if (x <= 1.0)
        {
            double sum = -0.57721566490153286061 - std::log (x), term = 1.0;
            for (int k = 1; k < 40; ++k)
            {
                term *= -x / k;
                sum -= term / k;
            }
            return sum;
        }
        double b = x + 1.0, c = 1.0e30, d = 1.0 / b, h = d;
        for (int i = 1; i < 100; ++i)
        {
            const double an = -(double) i * i;
            b += 2.0;
            d = 1.0 / (an * d + b);
            c = b + an / c;
            const double del = c * d;
            h *= del;
            if (std::abs (del - 1.0) < 1.0e-12)
                break;
        }
        return h * std::exp (-x);
    }

private:
    static constexpr double kLow = -14.0;
    static constexpr int kPerOctave = 16, kSize = 20 * kPerOctave;
    std::array<float, (std::size_t) kSize> table {};
};

} // namespace zygote::repair
