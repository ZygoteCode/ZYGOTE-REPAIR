#pragma once

#include <algorithm>
#include <cmath>
#include <emmintrin.h>
#include <vector>

namespace zygote::repair
{
/** Dot product in double precision (SSE2). */
inline double dot (const double* a, const double* b, int n) noexcept
{
    __m128d s0 = _mm_setzero_pd(), s1 = s0;
    int i = 0;
    for (; i + 4 <= n; i += 4)
    {
        s0 = _mm_add_pd (s0, _mm_mul_pd (_mm_loadu_pd (a + i), _mm_loadu_pd (b + i)));
        s1 = _mm_add_pd (s1, _mm_mul_pd (_mm_loadu_pd (a + i + 2), _mm_loadu_pd (b + i + 2)));
    }
    s0 = _mm_add_pd (s0, s1);
    double r = _mm_cvtsd_f64 (_mm_add_sd (s0, _mm_unpackhi_pd (s0, s0)));
    for (; i < n; ++i)
        r += a[i] * b[i];
    return r;
}

/** Symmetric positive definite system with a band of variable width: Cholesky factorisation by rows.
    Row i holds the entries from first[i] to i. Memory is allocated by prepare() only. */
class BandedSolver
{
public:
    void prepare (int maxUnknowns, int maxBand)
    {
        size = maxUnknowns;
        band = maxBand + 1;
        rows.assign ((std::size_t) size * (std::size_t) band, 0.0);
        first.assign ((std::size_t) size, 0);
        inverse.assign ((std::size_t) size, 0.0);
    }
    [[nodiscard]] int capacity() const noexcept { return size; }
    void setFirst (int row, int column) noexcept { first[(std::size_t) row] = std::max (column, row - band + 1); }
    [[nodiscard]] int firstOf (int row) const noexcept { return first[(std::size_t) row]; }
    /** Entry (row, column), column in [first(row), row]. */
    [[nodiscard]] double& at (int row, int column) noexcept { return pointer (row)[column]; }

    /** Factorises the matrix (it is overwritten) and solves for b, which becomes the solution. */
    bool solve (int n, double* b) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            double* li = pointer (i);
            const int fi = first[(std::size_t) i];
            for (int j = fi; j < i; ++j)
            {
                const double* lj = pointer (j);
                const int from = std::max (fi, first[(std::size_t) j]);
                li[j] = (li[j] - dot (li + from, lj + from, j - from)) * inverse[(std::size_t) j];
            }
            const double d = li[i] - dot (li + fi, li + fi, i - fi);
            if (! (d > 0.0))
                return false;
            inverse[(std::size_t) i] = 1.0 / std::sqrt (d);
            b[i] = (b[i] - dot (li + fi, b + fi, i - fi)) * inverse[(std::size_t) i];
        }
        for (int i = n - 1; i >= 0; --i)
        {
            const double* li = pointer (i);
            b[i] *= inverse[(std::size_t) i];
            for (int j = first[(std::size_t) i]; j < i; ++j)
                b[j] -= li[j] * b[i];
        }
        return true;
    }

private:
    /** Pointer that can be indexed with the column number. */
    [[nodiscard]] double* pointer (int row) noexcept { return rows.data() + (std::ptrdiff_t) row * band + (band - 1 - row); }

    int size = 0, band = 1;
    std::vector<double> rows, inverse;
    std::vector<int> first;
};
} // namespace zygote::repair
