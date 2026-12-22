#pragma once

#include <emmintrin.h>

namespace zygote::repair
{
/** Dot product of two float arrays (SSE2, part of every x64 processor). */
inline float dot (const float* a, const float* b, int n) noexcept
{
    __m128 s0 = _mm_setzero_ps(), s1 = s0, s2 = s0, s3 = s0;
    int i = 0;
    for (; i + 16 <= n; i += 16)
    {
        s0 = _mm_add_ps (s0, _mm_mul_ps (_mm_loadu_ps (a + i), _mm_loadu_ps (b + i)));
        s1 = _mm_add_ps (s1, _mm_mul_ps (_mm_loadu_ps (a + i + 4), _mm_loadu_ps (b + i + 4)));
        s2 = _mm_add_ps (s2, _mm_mul_ps (_mm_loadu_ps (a + i + 8), _mm_loadu_ps (b + i + 8)));
        s3 = _mm_add_ps (s3, _mm_mul_ps (_mm_loadu_ps (a + i + 12), _mm_loadu_ps (b + i + 12)));
    }
    s0 = _mm_add_ps (_mm_add_ps (s0, s1), _mm_add_ps (s2, s3));
    s0 = _mm_add_ps (s0, _mm_movehl_ps (s0, s0));
    s0 = _mm_add_ss (s0, _mm_shuffle_ps (s0, s0, 1));
    float r = _mm_cvtss_f32 (s0);
    for (; i < n; ++i)
        r += a[i] * b[i];
    return r;
}

/** y += k x. */
inline void addScaled (float* y, const float* x, float k, int n) noexcept
{
    const __m128 g = _mm_set1_ps (k);
    int i = 0;
    for (; i + 4 <= n; i += 4)
        _mm_storeu_ps (y + i, _mm_add_ps (_mm_loadu_ps (y + i), _mm_mul_ps (g, _mm_loadu_ps (x + i))));
    for (; i < n; ++i)
        y[i] += k * x[i];
}
} // namespace zygote::repair
