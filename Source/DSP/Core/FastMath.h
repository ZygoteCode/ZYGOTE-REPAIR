#pragma once

#include <bit>
#include <cmath>
#include <cstdint>

namespace zygote::repair
{
/** Branch-free approximations for per-bin work (positive finite arguments): log2 within 1.5e-4 absolute,
    exp2 within 2e-4 relative. Written so that the compiler can vectorise the loops that use them. */
[[nodiscard]] inline float fastLog2 (float x) noexcept
{
    const auto bits = std::bit_cast<std::int32_t> (x);
    const float e = (float) ((bits >> 23) - 127);
    const float m = std::bit_cast<float> ((bits & 0x007fffff) | 0x3f800000); // [1, 2)
    // Minimax fit of log2 (m) = (m - 1) q (m), exact at both ends so octaves join without a step.
    return e + (m - 1.0f) * (((-0.082130642f * m + 0.56758075f) * m - 1.5665535f) * m + 2.5198291f);
}
[[nodiscard]] inline float fastExp2 (float x) noexcept
{
    x = x < -126.0f ? -126.0f : (x > 126.0f ? 126.0f : x);
    const float shifted = x + 12582912.0f; // round to nearest integer in the low mantissa bits
    const float whole = shifted - 12582912.0f;
    const float f = x - whole;              // [-0.5, 0.5]
    const float p = (((0.0096181f * f + 0.0555041f) * f + 0.2402265f) * f + 0.6931472f) * f + 1.0f;
    const auto i = (std::int32_t) whole;
    return std::bit_cast<float> (std::bit_cast<std::int32_t> (p) + (i << 23));
}
[[nodiscard]] inline float fastPowerToDb (float p) noexcept { return 3.0102999566f * fastLog2 (p + 1.0e-24f); }
[[nodiscard]] inline float fastDbToPower (float db) noexcept { return fastExp2 (db * 0.3321928095f); }
[[nodiscard]] inline float fastDbToGain (float db) noexcept { return fastExp2 (db * 0.1660964047f); }
/** x^y for x > 0. */
[[nodiscard]] inline float fastPow (float x, float y) noexcept { return fastExp2 (y * fastLog2 (x)); }

} // namespace zygote::repair
