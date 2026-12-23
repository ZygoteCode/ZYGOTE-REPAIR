#pragma once

#include <cstdint>

namespace zygote::repair
{
/** Inner loops that profit from wide vectors, chosen once at start-up for the processor the plug-in runs on: SSE2 (every
    x64 processor) or AVX2 with FMA. The two differ by rounding only. */
struct Kernels
{
    const char* name;
    /** y = W x; rows are `stride` floats apart. */
    void (*multiply) (const float* w, int rows, int cols, int stride, const float* x, float* y);
    /** The same for weights of one byte: w[r][c] = bytes * scale[r]. Rows are `stride` bytes apart, a multiple of 16, filled up
        with zeros; at most 512 columns. x is rounded to 16 bits and everything is summed in integers, so both sets of
        kernels give the same bits. A quarter of the memory traffic of the version above. */
    void (*multiplyBytes) (const std::int8_t* w, const float* scale, int rows, int cols, int stride, const float* x, float* y);
    float (*dot) (const float* a, const float* b, int n);
    /** M = k M + g conj (x) x^T for the packed lower triangle of a Hermitian matrix (rows of 1, 2, .. n entries). */
    void (*accumulate) (float* re, float* im, const float* xr, const float* xi, float k, float g, int n);
    void (*tanh) (float* x, int n);
    void (*sigmoid) (float* x, int n);
    /** Y = W X + b for `parts` vectors that lie side by side: x[c * parts + p], y[r * parts + p], w[r * cols + c]. Parts are a
        multiple of 8. Every weight is loaded once for all of them: this is what makes small shared layers fast. */
    void (*spread) (const float* w, const float* b, int rows, int cols, int parts, const float* x, float* y);
    /** y += W x, weights column by column: w[c * rows + r]. Rows are a multiple of 8. */
    void (*columns) (const float* w, int rows, int cols, const float* x, float* y);
    /** h = (1 - z) n + z h */
    void (*blend) (const float* z, const float* n, float* h, int count);
    /** out[c * rows + r] = in[r * cols + c]; both are multiples of 8. */
    void (*transpose) (const float* in, int rows, int cols, float* out);
    /** Every part to mean 0 and variance 1 over its channels, then the learnt scale and shift of each channel: x[channel * parts + part].
        Channels are even in number, parts a multiple of 8. */
    void (*normalise) (const float* x, const float* scale, const float* shift, int width, int parts, float* out);
};

[[nodiscard]] const Kernels& kernels() noexcept;
/** The plain set, for comparisons in the tests. */
[[nodiscard]] const Kernels& plainKernels() noexcept;
} // namespace zygote::repair
