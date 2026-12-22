#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace zygote::repair
{
inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTwoPi = 2.0 * kPi;
inline constexpr double kSqrtHalf = 0.70710678118654752440;
inline constexpr double kSqrt2 = 1.41421356237309504880;
inline constexpr double kButterworthQ = 0.70710678118654752440;

[[nodiscard]] inline double dbToGain (double db) noexcept { return std::pow (10.0, db / 20.0); }
[[nodiscard]] inline double gainToDb (double g) noexcept { return g > 1.0e-12 ? 20.0 * std::log10 (g) : -240.0; }
[[nodiscard]] inline double powerToDb (double p) noexcept { return p > 1.0e-24 ? 10.0 * std::log10 (p) : -240.0; }
[[nodiscard]] inline double dbToPower (double db) noexcept { return std::pow (10.0, db / 10.0); }
[[nodiscard]] inline double clamp01 (double x) noexcept { return std::clamp (x, 0.0, 1.0); }

/** Cubic Hermite step: 0 below lo, 1 above hi, smooth in between. */
[[nodiscard]] inline double smoothstep (double x, double lo, double hi) noexcept
{
    const double t = clamp01 ((x - lo) / (hi - lo));
    return t * t * (3.0 - 2.0 * t);
}

/** Replaces NaN and infinities with 0 (inputs from a host are not always finite). */
[[nodiscard]] inline double sanitise (double x) noexcept { return std::isfinite (x) ? x : 0.0; }

/** Coefficient a of y += (1 - a)(x - y) for a time constant tau (63 % convention). */
[[nodiscard]] inline double onePoleCoefficient (double tauSeconds, double sampleRate) noexcept
{
    return (tauSeconds > 0.0 && sampleRate > 0.0) ? std::exp (-1.0 / (tauSeconds * sampleRate)) : 0.0;
}

/** Cents to frequency ratio. */
[[nodiscard]] inline double centsToRatio (double cents) noexcept { return std::pow (2.0, cents / 1200.0); }

/** Equal-power pan gains for p in [-1, 1] (-1 = left, 0 = centre with -3 dB, +1 = right). */
inline void equalPowerPan (double p, double& gl, double& gr) noexcept
{
    const double a = (std::clamp (p, -1.0, 1.0) + 1.0) * 0.25 * kPi;
    gl = std::cos (a);
    gr = std::sin (a);
}

/** Flushes values that would become denormal in recursive filters. */
[[nodiscard]] inline double flushTiny (double x) noexcept { return std::abs (x) < 1.0e-30 ? 0.0 : x; }

} // namespace zygote::repair
