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

/** Noise bursts shaped by a raised cosine: centre frequency through a two-pole resonance. */
inline void burst (std::vector<float>& x, int at, int length, double hz, double width, double fs, float peak, std::uint32_t seed)
{
    const auto w = gaussian (length, seed, 1.0f);
    const double r = std::exp (-3.14159265358979323846 * width / fs), a1 = -2.0 * r * std::cos (2.0 * 3.14159265358979323846 * hz / fs), a2 = r * r;
    double y1 = 0, y2 = 0, top = 1e-9;
    std::vector<double> s ((size_t) length);
    for (int i = 0; i < length; ++i)
    {
        const double y = w[(size_t) i] - a1 * y1 - a2 * y2;
        y2 = y1;
        y1 = y;
        s[(size_t) i] = y * std::pow (std::sin (3.14159265358979323846 * (i + 0.5) / length), 0.5);
        top = std::max (top, std::abs (s[(size_t) i]));
    }
    for (int i = 0; i < length; ++i)
        x[(size_t) (at + i)] += (float) (peak * s[(size_t) i] / top);
}

/** A whisper: syllables of noise around two formants, some with a bright beginning, and nothing with a pitch. */
inline std::vector<float> whispered (int n, double fs)
{
    std::vector<float> x ((size_t) n, 0.0f);
    const auto samples = [fs] (double seconds) { return (int) std::lround (seconds * fs); };
    for (int k = 0; samples (0.32 * k + 0.25) < n; ++k)
    {
        const int at = samples (0.32 * k + 0.02);
        burst (x, at, samples (0.2), 700.0 + 150.0 * (k % 4), 500.0, fs, 0.05f, (std::uint32_t) (100 + k));
        burst (x, at, samples (0.2), 1900.0 + 200.0 * (k % 3), 900.0, fs, 0.04f, (std::uint32_t) (200 + k));
        if (k % 3 == 0)
            burst (x, at, samples (0.09), 6000.0, 2500.0, fs, 0.08f, (std::uint32_t) (300 + k));
    }
    return x;
}

/** Plucked chords that ring into each other: music without a pause and without a voice. */
inline std::vector<float> plucked (int n, double fs)
{
    std::vector<float> y ((std::size_t) n, 0.0f);
    static constexpr double kNotes[] { 110.0, 146.8, 164.8, 196.0, 220.0, 293.7 };
    for (int k = 0; k * 0.27 * fs < n; ++k)
        for (const double f : { kNotes[k % 6], kNotes[(k * 5 + 2) % 6] })
            for (int i = (int) (k * 0.27 * fs); i < std::min (n, (int) ((k * 0.27 + 1.4) * fs)); ++i)
            {
                const double t = i / fs - k * 0.27;
                for (int j = 1; j < 9; ++j)
                    y[(std::size_t) i] += (float) (0.06 / j * std::min (1.0, t / 0.003) * std::exp (-t * (1.2 + 0.6 * j)) * std::sin (2.0 * 3.14159265358979 * f * j * t));
            }
    return y;
}

/** What a converter to a lower rate or an encoder leaves: nothing above `hz`. Linear phase, no delay. */
inline std::vector<float> lowPassed (const std::vector<float>& x, double hz, double fs)
{
    const int half = 400;
    std::vector<double> h ((std::size_t) half + 1);
    double sum = 0.0;
    for (int i = 0; i <= half; ++i)
    {
        const double w = 0.42 + 0.5 * std::cos (3.14159265358979 * i / (half + 1)) + 0.08 * std::cos (6.28318530717959 * i / (half + 1));
        h[(std::size_t) i] = w * (i == 0 ? 2.0 * hz / fs : std::sin (6.28318530717959 * hz * i / fs) / (3.14159265358979 * i));
        sum += (i == 0 ? 1.0 : 2.0) * h[(std::size_t) i];
    }
    std::vector<float> y (x.size());
    for (int i = 0; i < (int) x.size(); ++i)
    {
        double v = h[0] * x[(std::size_t) i];
        for (int k = 1; k <= half; ++k)
            v += h[(std::size_t) k] * ((i >= k ? x[(std::size_t) (i - k)] : 0.0f) + (i + k < (int) x.size() ? x[(std::size_t) (i + k)] : 0.0f));
        y[(std::size_t) i] = (float) (v / sum);
    }
    return y;
}

} // namespace zygote::test
