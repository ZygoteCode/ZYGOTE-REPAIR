#include "DSP/Core/Kernels.h"

#include "DSP/Core/Simd.h"

#include <bit>
#include <cmath>
#include <cstdint>

#if defined(_MSC_VER)
 #include <intrin.h>
#endif

namespace zygote::repair
{
#if defined(ZYGOTE_HAS_AVX2)
const Kernels& avx2Kernels() noexcept; // KernelsAvx2.cpp, compiled for AVX2
#endif

namespace
{
void multiply (const float* w, int rows, int cols, int stride, const float* x, float* y)
{
    for (int r = 0; r < rows; ++r)
        y[r] = dot (w + (std::ptrdiff_t) r * stride, x, cols);
}

float dotPlain (const float* a, const float* b, int n) { return dot (a, b, n); }

void accumulate (float* re, float* im, const float* xr, const float* xi, float k, float g, int n)
{
    const __m128 vk = _mm_set1_ps (k);
    for (int row = 0; row < n; ++row)
    {
        const int count = row + 1;
        const float a = g * xr[row], b = g * xi[row];
        const __m128 va = _mm_set1_ps (a), vb = _mm_set1_ps (b);
        int j = 0;
        for (; j + 4 <= count; j += 4)
        {
            const __m128 vx = _mm_loadu_ps (xr + j), vy = _mm_loadu_ps (xi + j);
            _mm_storeu_ps (re + j, _mm_add_ps (_mm_mul_ps (vk, _mm_loadu_ps (re + j)), _mm_add_ps (_mm_mul_ps (va, vx), _mm_mul_ps (vb, vy))));
            _mm_storeu_ps (im + j, _mm_add_ps (_mm_mul_ps (vk, _mm_loadu_ps (im + j)), _mm_sub_ps (_mm_mul_ps (va, vy), _mm_mul_ps (vb, vx))));
        }
        for (; j < count; ++j)
        {
            re[j] = k * re[j] + a * xr[j] + b * xi[j];
            im[j] = k * im[j] + a * xi[j] - b * xr[j];
        }
        re += count;
        im += count;
    }
}

/** e^x, relative error below 2e-7 for |x| < 80. */
inline float exponential (float x) noexcept
{
    x = x < -80.0f ? -80.0f : (x > 80.0f ? 80.0f : x);
    const float t = x * 1.44269504f, whole = std::floor (t + 0.5f);
    const float f = (x - whole * 0.693359375f) + whole * 2.12194440e-4f; // Cody and Waite reduction
    float p = 1.9875691500e-4f;
    p = p * f + 1.3981999507e-3f;
    p = p * f + 8.3334519073e-3f;
    p = p * f + 4.1665795894e-2f;
    p = p * f + 1.6666665459e-1f;
    p = p * f + 5.0000001201e-1f;
    p = p * f * f + f + 1.0f;
    return p * std::bit_cast<float> (((std::int32_t) whole + 127) << 23);
}

void tanhPlain (float* x, int n)
{
    for (int i = 0; i < n; ++i)
    {
        const float v = x[i] < -9.0f ? -9.0f : (x[i] > 9.0f ? 9.0f : x[i]), e = exponential (2.0f * v);
        x[i] = (e - 1.0f) / (e + 1.0f);
    }
}

void sigmoidPlain (float* x, int n)
{
    for (int i = 0; i < n; ++i)
        x[i] = 1.0f / (1.0f + exponential (-x[i]));
}

[[nodiscard]] bool hasAvx2() noexcept
{
#if defined(ZYGOTE_HAS_AVX2) && defined(_MSC_VER)
    int r[4];
    __cpuid (r, 0);
    if (r[0] < 7)
        return false;
    __cpuid (r, 1);
    const bool fma = (r[2] & (1 << 12)) != 0, saves = (r[2] & (1 << 27)) != 0, avx = (r[2] & (1 << 28)) != 0;
    if (! fma || ! saves || ! avx || (_xgetbv (0) & 6) != 6) // the system must save the wide registers
        return false;
    __cpuidex (r, 7, 0);
    return (r[1] & (1 << 5)) != 0;
#elif defined(ZYGOTE_HAS_AVX2)
    return __builtin_cpu_supports ("avx2") && __builtin_cpu_supports ("fma");
#else
    return false;
#endif
}
} // namespace

const Kernels& plainKernels() noexcept
{
    static const Kernels k { "SSE2", multiply, dotPlain, accumulate, tanhPlain, sigmoidPlain };
    return k;
}

const Kernels& kernels() noexcept
{
#if defined(ZYGOTE_HAS_AVX2)
    static const Kernels& chosen = hasAvx2() ? avx2Kernels() : plainKernels();
    return chosen;
#else
    return plainKernels();
#endif
}
} // namespace zygote::repair
