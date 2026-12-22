#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace zygote::test
{
/** Deterministic white noise in [-a, a]. */
inline std::vector<float> noise (int n, std::uint32_t seed, float a = 0.3f)
{
    std::vector<float> v ((size_t) n);
    std::uint32_t s = seed * 2654435761u + 1u;
    for (auto& x : v)
    {
        s = s * 1664525u + 1013904223u;
        x = a * ((float) (s >> 8) / 8388608.0f - 1.0f); // uniform in [-a, a)
    }
    return v;
}

inline std::vector<float> sine (int n, double hz, double fs, float a = 0.3f, double phase = 0.0)
{
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i)
        v[(size_t) i] = a * (float) std::sin (2.0 * 3.14159265358979323846 * hz * i / fs + phase);
    return v;
}

/** Gaussian-like noise (sum of four uniform variates) with the given RMS. */
inline std::vector<float> gaussian (int n, std::uint32_t seed, float rms)
{
    std::vector<float> v ((size_t) n);
    std::uint32_t s = seed * 2654435761u + 1u;
    for (auto& x : v)
    {
        float g = 0.0f;
        for (int k = 0; k < 4; ++k)
        {
            s = s * 1664525u + 1013904223u;
            g += (float) (s >> 8) / 16777216.0f - 0.5f;
        }
        x = g * 1.7320508f * rms;
    }
    return v;
}

/** Voice-like test signal: harmonics of a gliding fundamental through three formants, syllables of 220 ms
    separated by gaps, level about -20 dBFS. */
inline std::vector<float> voice (int n, double fs, double f0 = 130.0)
{
    std::vector<float> v ((size_t) n, 0.0f);
    constexpr double pi = 3.14159265358979323846;
    double phase = 0.0;
    const double formant[3][3] = { { 700, 1220, 2600 }, { 300, 2200, 2900 }, { 450, 900, 2400 } };
    for (int i = 0; i < n; ++i)
    {
        const double t = i / fs;
        const double cycle = std::fmod (t, 0.32);
        const int syllable = (int) (t / 0.32) % 3;
        const double env = cycle < 0.22 ? std::sin (pi * cycle / 0.22) : 0.0;
        const double f = f0 * (1.0 + 0.08 * std::sin (2.0 * pi * 0.7 * t) + 0.01 * std::sin (2.0 * pi * 5.2 * t));
        phase += 2.0 * pi * f / fs;
        if (env <= 0.0)
            continue;
        double s = 0.0;
        for (int h = 1; h * f < 5000.0 && h * f < 0.45 * fs; ++h)
        {
            double a = 0.0;
            for (int k = 0; k < 3; ++k)
            {
                const double d = (h * f - formant[syllable][k]) / (60.0 + 0.06 * formant[syllable][k]);
                a += std::pow (0.6, k) / (1.0 + d * d);
            }
            s += (a + 0.02) * std::sin (h * phase + 0.4 * h * h);
        }
        v[(size_t) i] = (float) (0.13 * env * s);
    }
    return v;
}

inline double rmsDb (const std::vector<float>& x, int from, int to)
{
    double e = 0;
    for (int i = from; i < to; ++i)
        e += (double) x[(size_t) i] * x[(size_t) i];
    return 10.0 * std::log10 (e / std::max (1, to - from) + 1e-30);
}

/** 10 log10 of reference energy over error energy in [from, to). */
inline double snrDb (const std::vector<float>& reference, const std::vector<float>& x, int from, int to)
{
    double e = 1e-30, r = 1e-30;
    for (int i = from; i < to; ++i)
    {
        const double d = (double) x[(size_t) i] - reference[(size_t) i];
        e += d * d;
        r += (double) reference[(size_t) i] * reference[(size_t) i];
    }
    return 10.0 * std::log10 (r / e);
}

} // namespace zygote::test
