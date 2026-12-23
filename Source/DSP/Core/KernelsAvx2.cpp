// Compiled with AVX2 and FMA enabled; called only after a check of the processor (Kernels.cpp). Nothing with external
// linkage except avx2Kernels() may live here: the linker could otherwise pick these versions for other files.
#include "DSP/Core/Kernels.h"

#include <cstddef>
#include <immintrin.h>

namespace zygote::repair
{
namespace
{
inline float sum (__m256 v) noexcept
{
    const __m128 s = _mm_add_ps (_mm256_castps256_ps128 (v), _mm256_extractf128_ps (v, 1));
    const __m128 t = _mm_add_ps (s, _mm_movehl_ps (s, s));
    return _mm_cvtss_f32 (_mm_add_ss (t, _mm_shuffle_ps (t, t, 1)));
}

float dotWide (const float* a, const float* b, int n)
{
    __m256 s0 = _mm256_setzero_ps(), s1 = s0;
    int i = 0;
    for (; i + 16 <= n; i += 16)
    {
        s0 = _mm256_fmadd_ps (_mm256_loadu_ps (a + i), _mm256_loadu_ps (b + i), s0);
        s1 = _mm256_fmadd_ps (_mm256_loadu_ps (a + i + 8), _mm256_loadu_ps (b + i + 8), s1);
    }
    for (; i + 8 <= n; i += 8)
        s0 = _mm256_fmadd_ps (_mm256_loadu_ps (a + i), _mm256_loadu_ps (b + i), s0);
    float r = sum (_mm256_add_ps (s0, s1));
    for (; i < n; ++i)
        r += a[i] * b[i];
    return r;
}

void multiplyWide (const float* w, int rows, int cols, int stride, const float* x, float* y)
{
    int r = 0;
    for (; r + 4 <= rows; r += 4)
    {
        const float* a = w + (std::ptrdiff_t) r * stride;
        const float *b = a + stride, *c = b + stride, *d = c + stride;
        __m256 s0 = _mm256_setzero_ps(), s1 = s0, s2 = s0, s3 = s0;
        int i = 0;
        for (; i + 8 <= cols; i += 8)
        {
            const __m256 v = _mm256_loadu_ps (x + i);
            s0 = _mm256_fmadd_ps (_mm256_loadu_ps (a + i), v, s0);
            s1 = _mm256_fmadd_ps (_mm256_loadu_ps (b + i), v, s1);
            s2 = _mm256_fmadd_ps (_mm256_loadu_ps (c + i), v, s2);
            s3 = _mm256_fmadd_ps (_mm256_loadu_ps (d + i), v, s3);
        }
        const __m256 t0 = _mm256_hadd_ps (s0, s1), t1 = _mm256_hadd_ps (s2, s3), t2 = _mm256_hadd_ps (t0, t1);
        __m128 q = _mm_add_ps (_mm256_castps256_ps128 (t2), _mm256_extractf128_ps (t2, 1));
        if (i < cols)
        {
            alignas (16) float e[4];
            _mm_store_ps (e, q);
            for (; i < cols; ++i)
            {
                e[0] += a[i] * x[i];
                e[1] += b[i] * x[i];
                e[2] += c[i] * x[i];
                e[3] += d[i] * x[i];
            }
            q = _mm_load_ps (e);
        }
        _mm_storeu_ps (y + r, q);
    }
    for (; r < rows; ++r)
        y[r] = dotWide (w + (std::ptrdiff_t) r * stride, x, cols);
}

/** As roundInputs() in Kernels.cpp: the same operations, so the same bits. */
float roundInputsWide (const float* x, int n, std::int16_t* q)
{
    const __m256 sign = _mm256_castsi256_ps (_mm256_set1_epi32 (0x7fffffff));
    __m256 m = _mm256_setzero_ps();
    int i = 0;
    for (; i + 8 <= n; i += 8)
        m = _mm256_max_ps (m, _mm256_and_ps (sign, _mm256_loadu_ps (x + i)));
    alignas (32) float lanes[8];
    _mm256_store_ps (lanes, m);
    float top = 0.0f;
    for (const float v : lanes)
        top = v > top ? v : top;
    for (; i < n; ++i)
    {
        const float v = x[i] < 0.0f ? -x[i] : x[i];
        top = v > top ? v : top;
    }
    if (! (top > 0.0f))
        return 0.0f;
    const __m256 k = _mm256_set1_ps (32767.0f / top);
    for (i = 0; i + 16 <= n; i += 16)
    {
        const __m256i p = _mm256_packs_epi32 (_mm256_cvtps_epi32 (_mm256_mul_ps (k, _mm256_loadu_ps (x + i))), _mm256_cvtps_epi32 (_mm256_mul_ps (k, _mm256_loadu_ps (x + i + 8))));
        _mm256_store_si256 (reinterpret_cast<__m256i*> (q + i), _mm256_permute4x64_epi64 (p, 0xd8));
    }
    for (; i < n; ++i)
        q[i] = (std::int16_t) _mm_cvtss_si32 (_mm_mul_ss (_mm256_castps256_ps128 (k), _mm_set_ss (x[i])));
    for (; (i & 15) != 0; ++i)
        q[i] = 0;
    return top / 32767.0f;
}

void multiplyBytesWide (const std::int8_t* w, const float* scale, int rows, int cols, int stride, const float* x, float* y)
{
    alignas (32) std::int16_t q[512];
    const float unit = roundInputsWide (x, cols, q);
    const int n = (cols + 15) & ~15;
    const auto product = [&q] (const std::int8_t* a, int i) {
        return _mm256_madd_epi16 (_mm256_cvtepi8_epi16 (_mm_loadu_si128 (reinterpret_cast<const __m128i*> (a + i))), _mm256_load_si256 (reinterpret_cast<const __m256i*> (q + i)));
    };
    int r = 0;
    for (; r + 4 <= rows; r += 4)
    {
        const std::int8_t* a = w + (std::ptrdiff_t) r * stride;
        const std::int8_t *b = a + stride, *c = b + stride, *d = c + stride;
        __m256i s0 = _mm256_setzero_si256(), s1 = s0, s2 = s0, s3 = s0;
        for (int i = 0; i < n; i += 16)
        {
            s0 = _mm256_add_epi32 (s0, product (a, i));
            s1 = _mm256_add_epi32 (s1, product (b, i));
            s2 = _mm256_add_epi32 (s2, product (c, i));
            s3 = _mm256_add_epi32 (s3, product (d, i));
        }
        const __m256i t = _mm256_hadd_epi32 (_mm256_hadd_epi32 (s0, s1), _mm256_hadd_epi32 (s2, s3));
        const __m128i sums = _mm_add_epi32 (_mm256_castsi256_si128 (t), _mm256_extracti128_si256 (t, 1));
        _mm_storeu_ps (y + r, _mm_mul_ps (_mm_cvtepi32_ps (sums), _mm_mul_ps (_mm_loadu_ps (scale + r), _mm_set1_ps (unit))));
    }
    for (; r < rows; ++r)
    {
        const std::int8_t* a = w + (std::ptrdiff_t) r * stride;
        __m256i s = _mm256_setzero_si256();
        for (int i = 0; i < n; i += 16)
            s = _mm256_add_epi32 (s, product (a, i));
        __m128i t = _mm_add_epi32 (_mm256_castsi256_si128 (s), _mm256_extracti128_si256 (s, 1));
        t = _mm_add_epi32 (t, _mm_shuffle_epi32 (t, 0x4e));
        t = _mm_add_epi32 (t, _mm_shuffle_epi32 (t, 0xb1));
        y[r] = (float) _mm_cvtsi128_si32 (t) * (scale[r] * unit);
    }
}

void accumulateWide (float* re, float* im, const float* xr, const float* xi, float k, float g, int n)
{
    alignas (32) static const int kMask[16] = { -1, -1, -1, -1, -1, -1, -1, -1, 0, 0, 0, 0, 0, 0, 0, 0 };
    const __m256 vk = _mm256_set1_ps (k);
    for (int row = 0; row < n; ++row)
    {
        const int count = row + 1;
        const __m256 va = _mm256_set1_ps (g * xr[row]), vb = _mm256_set1_ps (g * xi[row]);
        int j = 0;
        for (; j + 8 <= count; j += 8)
        {
            const __m256 vx = _mm256_loadu_ps (xr + j), vy = _mm256_loadu_ps (xi + j);
            _mm256_storeu_ps (re + j, _mm256_fmadd_ps (vk, _mm256_loadu_ps (re + j), _mm256_fmadd_ps (va, vx, _mm256_mul_ps (vb, vy))));
            _mm256_storeu_ps (im + j, _mm256_fmadd_ps (vk, _mm256_loadu_ps (im + j), _mm256_fmsub_ps (va, vy, _mm256_mul_ps (vb, vx))));
        }
        if (j < count)
        {
            const __m256i mask = _mm256_loadu_si256 (reinterpret_cast<const __m256i*> (kMask + 8 - (count - j)));
            const __m256 vx = _mm256_maskload_ps (xr + j, mask), vy = _mm256_maskload_ps (xi + j, mask);
            _mm256_maskstore_ps (re + j, mask, _mm256_fmadd_ps (vk, _mm256_maskload_ps (re + j, mask), _mm256_fmadd_ps (va, vx, _mm256_mul_ps (vb, vy))));
            _mm256_maskstore_ps (im + j, mask, _mm256_fmadd_ps (vk, _mm256_maskload_ps (im + j, mask), _mm256_fmsub_ps (va, vy, _mm256_mul_ps (vb, vx))));
        }
        re += count;
        im += count;
    }
}

inline __m256 exponential (__m256 x) noexcept
{
    x = _mm256_min_ps (_mm256_max_ps (x, _mm256_set1_ps (-80.0f)), _mm256_set1_ps (80.0f));
    const __m256 whole = _mm256_floor_ps (_mm256_fmadd_ps (x, _mm256_set1_ps (1.44269504f), _mm256_set1_ps (0.5f)));
    __m256 f = _mm256_fnmadd_ps (whole, _mm256_set1_ps (0.693359375f), x);
    f = _mm256_fmadd_ps (whole, _mm256_set1_ps (2.12194440e-4f), f);
    __m256 p = _mm256_set1_ps (1.9875691500e-4f);
    static constexpr float kNext[5] = { 1.3981999507e-3f, 8.3334519073e-3f, 4.1665795894e-2f, 1.6666665459e-1f, 5.0000001201e-1f };
    for (int i = 0; i < 5; ++i)
        p = _mm256_fmadd_ps (p, f, _mm256_set1_ps (kNext[i]));
    p = _mm256_add_ps (_mm256_fmadd_ps (_mm256_mul_ps (p, f), f, f), _mm256_set1_ps (1.0f));
    const __m256i e = _mm256_slli_epi32 (_mm256_add_epi32 (_mm256_cvtps_epi32 (whole), _mm256_set1_epi32 (127)), 23);
    return _mm256_mul_ps (p, _mm256_castsi256_ps (e));
}

template <typename F>
void each (float* x, int n, F f)
{
    int i = 0;
    for (; i + 8 <= n; i += 8)
        _mm256_storeu_ps (x + i, f (_mm256_loadu_ps (x + i)));
    if (i < n)
    {
        alignas (32) float t[8] {};
        for (int j = i; j < n; ++j)
            t[j - i] = x[j];
        _mm256_store_ps (t, f (_mm256_load_ps (t)));
        for (int j = i; j < n; ++j)
            x[j] = t[j - i];
    }
}

void tanhWide (float* x, int n)
{
    const __m256 one = _mm256_set1_ps (1.0f);
    each (x, n, [one] (__m256 v) {
        v = _mm256_min_ps (_mm256_max_ps (v, _mm256_set1_ps (-9.0f)), _mm256_set1_ps (9.0f));
        const __m256 e = exponential (_mm256_add_ps (v, v));
        return _mm256_div_ps (_mm256_sub_ps (e, one), _mm256_add_ps (e, one));
    });
}

void sigmoidWide (float* x, int n)
{
    const __m256 one = _mm256_set1_ps (1.0f);
    each (x, n, [one] (__m256 v) { return _mm256_div_ps (one, _mm256_add_ps (one, exponential (_mm256_sub_ps (_mm256_setzero_ps(), v)))); });
}
/** Rows x (8 Vectors) sums at once. Six rows of two vectors keep both multipliers busy: twelve sums, two inputs and a weight in
    registers. */
template <int Rows, int Vectors>
inline void spreadBlock (const float* w, const float* b, int cols, int parts, const float* x, float* y) noexcept
{
    __m256 s[Rows][Vectors];
    for (int r = 0; r < Rows; ++r)
        for (int i = 0; i < Vectors; ++i)
            s[r][i] = _mm256_set1_ps (b[r]);
    for (int c = 0; c < cols; ++c, x += parts)
    {
        __m256 u[Vectors];
        for (int i = 0; i < Vectors; ++i)
            u[i] = _mm256_loadu_ps (x + 8 * i);
        for (int r = 0; r < Rows; ++r)
        {
            const __m256 g = _mm256_broadcast_ss (w + (std::ptrdiff_t) r * cols + c);
            for (int i = 0; i < Vectors; ++i)
                s[r][i] = _mm256_fmadd_ps (g, u[i], s[r][i]);
        }
    }
    for (int r = 0; r < Rows; ++r)
        for (int i = 0; i < Vectors; ++i)
            _mm256_storeu_ps (y + (std::ptrdiff_t) r * parts + 8 * i, s[r][i]);
}

template <int Vectors>
inline void spreadStrip (const float* w, const float* b, int rows, int cols, int parts, const float* x, float* y) noexcept
{
    int r = 0;
    for (; r + 6 <= rows; r += 6)
        spreadBlock<6, Vectors> (w + (std::ptrdiff_t) r * cols, b + r, cols, parts, x, y + (std::ptrdiff_t) r * parts);
    for (; r + 2 <= rows; r += 2)
        spreadBlock<2, Vectors> (w + (std::ptrdiff_t) r * cols, b + r, cols, parts, x, y + (std::ptrdiff_t) r * parts);
    if (r < rows)
        spreadBlock<1, Vectors> (w + (std::ptrdiff_t) r * cols, b + r, cols, parts, x, y + (std::ptrdiff_t) r * parts);
}

void spreadWide (const float* w, const float* b, int rows, int cols, int parts, const float* x, float* y)
{
    int p = 0;
    for (; p + 16 <= parts; p += 16)
        spreadStrip<2> (w, b, rows, cols, parts, x + p, y + p);
    for (; p < parts; p += 8)
        spreadStrip<1> (w, b, rows, cols, parts, x + p, y + p);
}

template <int Vectors>
inline void columnsBlock (const float* w, int rows, int cols, const float* x, float* y) noexcept
{
    __m256 s[Vectors];
    for (int i = 0; i < Vectors; ++i)
        s[i] = _mm256_loadu_ps (y + 8 * i);
    for (int c = 0; c < cols; ++c, w += rows)
    {
        const __m256 g = _mm256_broadcast_ss (x + c);
        for (int i = 0; i < Vectors; ++i)
            s[i] = _mm256_fmadd_ps (g, _mm256_loadu_ps (w + 8 * i), s[i]);
    }
    for (int i = 0; i < Vectors; ++i)
        _mm256_storeu_ps (y + 8 * i, s[i]);
}

void columnsWide (const float* w, int rows, int cols, const float* x, float* y)
{
    int r = 0;
    while (r < rows)
    {
        const int left = rows - r;
        if (left >= 176 || left == 96)
        {
            columnsBlock<12> (w + r, rows, cols, x, y + r);
            r += 96;
        }
        else if (left >= 80)
        {
            columnsBlock<10> (w + r, rows, cols, x, y + r);
            r += 80;
        }
        else if (left >= 64)
        {
            columnsBlock<8> (w + r, rows, cols, x, y + r);
            r += 64;
        }
        else if (left >= 32)
        {
            columnsBlock<4> (w + r, rows, cols, x, y + r);
            r += 32;
        }
        else
        {
            columnsBlock<1> (w + r, rows, cols, x, y + r);
            r += 8;
        }
    }
}

/** See Kernels.h. */
void normaliseWide (const float* x, const float* scale, const float* shift, int width, int parts, float* out)
{
    const __m256 share = _mm256_set1_ps (1.0f / (float) width), least = _mm256_set1_ps (1.0e-5f), one = _mm256_set1_ps (1.0f);
    for (int p = 0; p < parts; p += 8)
    {
        __m256 m0 = _mm256_setzero_ps(), m1 = m0, v0 = m0, v1 = m0;
        const float* r = x + p;
        for (int c = 0; c + 2 <= width; c += 2, r += 2 * (std::ptrdiff_t) parts)
        {
            m0 = _mm256_add_ps (m0, _mm256_loadu_ps (r));
            m1 = _mm256_add_ps (m1, _mm256_loadu_ps (r + parts));
        }
        const __m256 mean = _mm256_mul_ps (_mm256_add_ps (m0, m1), share);
        r = x + p;
        for (int c = 0; c + 2 <= width; c += 2, r += 2 * (std::ptrdiff_t) parts)
        {
            const __m256 a = _mm256_sub_ps (_mm256_loadu_ps (r), mean), b = _mm256_sub_ps (_mm256_loadu_ps (r + parts), mean);
            v0 = _mm256_fmadd_ps (a, a, v0);
            v1 = _mm256_fmadd_ps (b, b, v1);
        }
        const __m256 g = _mm256_div_ps (one, _mm256_sqrt_ps (_mm256_fmadd_ps (_mm256_add_ps (v0, v1), share, least)));
        r = x + p;
        float* o = out + p;
        for (int c = 0; c < width; ++c, r += parts, o += parts)
            _mm256_storeu_ps (o, _mm256_fmadd_ps (_mm256_mul_ps (_mm256_sub_ps (_mm256_loadu_ps (r), mean), g), _mm256_broadcast_ss (scale + c), _mm256_broadcast_ss (shift + c)));
    }
}

void blendWide (const float* z, const float* n, float* h, int count)
{
    int i = 0;
    for (; i + 8 <= count; i += 8)
    {
        const __m256 v = _mm256_loadu_ps (n + i);
        _mm256_storeu_ps (h + i, _mm256_fmadd_ps (_mm256_loadu_ps (z + i), _mm256_sub_ps (_mm256_loadu_ps (h + i), v), v));
    }
    for (; i < count; ++i)
        h[i] = n[i] + z[i] * (h[i] - n[i]);
}

void transposeWide (const float* in, int rows, int cols, float* out)
{
    const std::ptrdiff_t across = cols, down = rows;
    for (int r = 0; r < rows; r += 8)
        for (int c = 0; c < cols; c += 8)
        {
            const float* a = in + r * across + c;
            const auto pair = [a, across] (int i, int at) { return _mm256_insertf128_ps (_mm256_castps128_ps256 (_mm_loadu_ps (a + i * across + at)), _mm_loadu_ps (a + (i + 4) * across + at), 1); };
            float* o = out + c * down + r;
            for (int half = 0; half < 2; ++half)
            {
                const __m256 v0 = pair (0, 4 * half), v1 = pair (1, 4 * half), v2 = pair (2, 4 * half), v3 = pair (3, 4 * half);
                const __m256 t0 = _mm256_unpacklo_ps (v0, v1), t1 = _mm256_unpackhi_ps (v0, v1), t2 = _mm256_unpacklo_ps (v2, v3), t3 = _mm256_unpackhi_ps (v2, v3);
                float* q = o + 4 * half * down;
                _mm256_storeu_ps (q, _mm256_shuffle_ps (t0, t2, 0x44));
                _mm256_storeu_ps (q + down, _mm256_shuffle_ps (t0, t2, 0xee));
                _mm256_storeu_ps (q + 2 * down, _mm256_shuffle_ps (t1, t3, 0x44));
                _mm256_storeu_ps (q + 3 * down, _mm256_shuffle_ps (t1, t3, 0xee));
            }
        }
}
} // namespace

const Kernels& avx2Kernels() noexcept
{
    static const Kernels k { "AVX2", multiplyWide, multiplyBytesWide, dotWide, accumulateWide, tanhWide, sigmoidWide, spreadWide, columnsWide, blendWide, transposeWide, normaliseWide };
    return k;
}
} // namespace zygote::repair
