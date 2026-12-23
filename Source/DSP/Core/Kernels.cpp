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

/** Largest magnitude of x, and x as 16-bit integers relative to it, filled up to a multiple of 16. */
float roundInputs (const float* x, int n, std::int16_t* q)
{
    const __m128 sign = _mm_castsi128_ps (_mm_set1_epi32 (0x7fffffff));
    __m128 m = _mm_setzero_ps();
    int i = 0;
    for (; i + 4 <= n; i += 4)
        m = _mm_max_ps (m, _mm_and_ps (sign, _mm_loadu_ps (x + i)));
    alignas (16) float lanes[4];
    _mm_store_ps (lanes, m);
    float top = lanes[0] > lanes[1] ? lanes[0] : lanes[1];
    top = lanes[2] > top ? lanes[2] : top;
    top = lanes[3] > top ? lanes[3] : top;
    for (; i < n; ++i)
        top = std::abs (x[i]) > top ? std::abs (x[i]) : top;
    if (! (top > 0.0f))
        return 0.0f;
    const __m128 k = _mm_set1_ps (32767.0f / top);
    for (i = 0; i + 8 <= n; i += 8)
        _mm_store_si128 (reinterpret_cast<__m128i*> (q + i), _mm_packs_epi32 (_mm_cvtps_epi32 (_mm_mul_ps (k, _mm_loadu_ps (x + i))), _mm_cvtps_epi32 (_mm_mul_ps (k, _mm_loadu_ps (x + i + 4)))));
    for (; i < n; ++i)
        q[i] = (std::int16_t) _mm_cvtss_si32 (_mm_mul_ss (k, _mm_set_ss (x[i])));
    for (; (i & 15) != 0; ++i)
        q[i] = 0;
    return top / 32767.0f;
}

void multiplyBytes (const std::int8_t* w, const float* scale, int rows, int cols, int stride, const float* x, float* y)
{
    alignas (32) std::int16_t q[512];
    const float unit = roundInputs (x, cols, q);
    const int n = (cols + 15) & ~15;
    for (int r = 0; r < rows; ++r)
    {
        const std::int8_t* a = w + (std::ptrdiff_t) r * stride;
        __m128i s = _mm_setzero_si128();
        for (int i = 0; i < n; i += 16)
        {
            const __m128i v = _mm_loadu_si128 (reinterpret_cast<const __m128i*> (a + i));
            const __m128i low = _mm_srai_epi16 (_mm_unpacklo_epi8 (v, v), 8), high = _mm_srai_epi16 (_mm_unpackhi_epi8 (v, v), 8);
            s = _mm_add_epi32 (s, _mm_madd_epi16 (low, _mm_load_si128 (reinterpret_cast<const __m128i*> (q + i))));
            s = _mm_add_epi32 (s, _mm_madd_epi16 (high, _mm_load_si128 (reinterpret_cast<const __m128i*> (q + i + 8))));
        }
        s = _mm_add_epi32 (s, _mm_shuffle_epi32 (s, 0x4e));
        s = _mm_add_epi32 (s, _mm_shuffle_epi32 (s, 0xb1));
        y[r] = (float) _mm_cvtsi128_si32 (s) * (scale[r] * unit);
    }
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

void spread (const float* w, const float* b, int rows, int cols, int parts, const float* x, float* y)
{
    for (int r = 0; r < rows; ++r)
        for (int p = 0; p < parts; p += 8)
        {
            __m128 s0 = _mm_set1_ps (b[r]), s1 = s0;
            const float* v = x + p;
            const float* a = w + (std::ptrdiff_t) r * cols;
            for (int c = 0; c < cols; ++c, v += parts)
            {
                const __m128 g = _mm_set1_ps (a[c]);
                s0 = _mm_add_ps (s0, _mm_mul_ps (g, _mm_loadu_ps (v)));
                s1 = _mm_add_ps (s1, _mm_mul_ps (g, _mm_loadu_ps (v + 4)));
            }
            _mm_storeu_ps (y + (std::ptrdiff_t) r * parts + p, s0);
            _mm_storeu_ps (y + (std::ptrdiff_t) r * parts + p + 4, s1);
        }
}

void columns (const float* w, int rows, int cols, const float* x, float* y)
{
    for (int r = 0; r < rows; r += 8)
    {
        __m128 s0 = _mm_loadu_ps (y + r), s1 = _mm_loadu_ps (y + r + 4);
        const float* a = w + r;
        for (int c = 0; c < cols; ++c, a += rows)
        {
            const __m128 g = _mm_set1_ps (x[c]);
            s0 = _mm_add_ps (s0, _mm_mul_ps (g, _mm_loadu_ps (a)));
            s1 = _mm_add_ps (s1, _mm_mul_ps (g, _mm_loadu_ps (a + 4)));
        }
        _mm_storeu_ps (y + r, s0);
        _mm_storeu_ps (y + r + 4, s1);
    }
}

void blend (const float* z, const float* n, float* h, int count)
{
    for (int i = 0; i < count; ++i)
        h[i] = n[i] + z[i] * (h[i] - n[i]);
}

void transpose (const float* in, int rows, int cols, float* out)
{
    for (int r = 0; r < rows; r += 4)
        for (int c = 0; c < cols; c += 4)
        {
            const float* a = in + (std::ptrdiff_t) r * cols + c;
            __m128 v0 = _mm_loadu_ps (a), v1 = _mm_loadu_ps (a + cols), v2 = _mm_loadu_ps (a + 2 * (std::ptrdiff_t) cols), v3 = _mm_loadu_ps (a + 3 * (std::ptrdiff_t) cols);
            _MM_TRANSPOSE4_PS (v0, v1, v2, v3);
            float* o = out + (std::ptrdiff_t) c * rows + r;
            _mm_storeu_ps (o, v0);
            _mm_storeu_ps (o + rows, v1);
            _mm_storeu_ps (o + 2 * (std::ptrdiff_t) rows, v2);
            _mm_storeu_ps (o + 3 * (std::ptrdiff_t) rows, v3);
        }
}

void normalise (const float* x, const float* scale, const float* shift, int width, int parts, float* out)
{
    const float share = 1.0f / (float) width;
    for (int p = 0; p < parts; p += 4)
    {
        __m128 m = _mm_setzero_ps(), v = m;
        for (int c = 0; c < width; ++c)
            m = _mm_add_ps (m, _mm_loadu_ps (x + (std::ptrdiff_t) c * parts + p));
        m = _mm_mul_ps (m, _mm_set1_ps (share));
        for (int c = 0; c < width; ++c)
        {
            const __m128 a = _mm_sub_ps (_mm_loadu_ps (x + (std::ptrdiff_t) c * parts + p), m);
            v = _mm_add_ps (v, _mm_mul_ps (a, a));
        }
        const __m128 g = _mm_div_ps (_mm_set1_ps (1.0f), _mm_sqrt_ps (_mm_add_ps (_mm_mul_ps (v, _mm_set1_ps (share)), _mm_set1_ps (1.0e-5f))));
        for (int c = 0; c < width; ++c)
            _mm_storeu_ps (out + (std::ptrdiff_t) c * parts + p, _mm_add_ps (_mm_mul_ps (_mm_mul_ps (_mm_sub_ps (_mm_loadu_ps (x + (std::ptrdiff_t) c * parts + p), m), g), _mm_set1_ps (scale[c])), _mm_set1_ps (shift[c])));
    }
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
    static const Kernels k { "SSE2", multiply, multiplyBytes, dotPlain, accumulate, tanhPlain, sigmoidPlain, spread, columns, blend, transpose, normalise };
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
