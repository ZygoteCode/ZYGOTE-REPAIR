#include "Support/EngineHelpers.h"
#include "Support/Signals.h"

#include <catch2/catch_test_macros.hpp>

using namespace zygote::repair;
using namespace zygote::test;

TEST_CASE ("De-Noise lowers stationary noise by the set amount and improves the voice SNR", "[denoise]")
{
    const double fs = 48000.0;
    const int n = 288000;
    const auto clean = voice (n, fs);
    const auto hiss = gaussian (n, 77u, 0.004f);
    auto noisy = clean;
    for (int i = 0; i < n; ++i)
        noisy[(size_t) i] += hiss[(size_t) i];
    for (int q = 0; q < 3; ++q)
        for (const int mode : { 0, 1, 2, 3 })
        {
            const auto out = render (with ({ { Param::NoiseOn, 1 }, { Param::NoiseMode, mode }, { Param::Quality, q } }), noisy, noisy, fs);
            // Pauses of the synthetic voice: 230 .. 310 ms of every 320 ms cycle.
            double before = 0.0, after = 0.0;
            for (int cycle = 6; cycle < 18; ++cycle)
            {
                const int from = (int) ((cycle * 0.32 + 0.255) * fs), to = (int) ((cycle * 0.32 + 0.305) * fs);
                before += rmsDb (noisy, from, to) / 12.0;
                after += rmsDb (out.left, from, to) / 12.0;
            }
            const double snrBefore = snrDb (clean, noisy, 96000, n), snrAfter = snrDb (clean, out.left, 96000, n);
            INFO ("quality " << q << " mode " << mode << ": noise " << before - after << " dB lower, SNR " << snrBefore << " -> " << snrAfter);
            CHECK (before - after > 8.0);
            CHECK (before - after < 18.0);
            CHECK (snrAfter > snrBefore + 2.0);
        }
}

TEST_CASE ("A learned profile is stored, restored and used", "[denoise][profile]")
{
    const double fs = 48000.0;
    const int n = 192000;
    const auto clean = voice (n, fs);
    auto noisy = gaussian (n, 13u, 0.006f);
    const auto lead = noisy;
    for (int i = 48000; i < n; ++i)
        noisy[(size_t) i] += clean[(size_t) i];

    RepairEngine e;
    auto p = with ({ { Param::NoiseOn, 1 }, { Param::NoiseProfile, 1 }, { Param::NoiseLearn, 1 } });
    e.setParameters (p);
    e.prepare (fs, 512);
    auto l = lead, r = lead;
    l.resize (48000);
    r.resize (48000);
    for (int at = 0; at + 512 <= 48000; at += 512)
    {
        float* io[2] = { l.data() + at, r.data() + at };
        e.process (io, 2, nullptr, 512);
    }
    REQUIRE (e.denoise().hasProfile());
    DeNoise::Profile stored;
    e.denoise().exportProfile (stored);

    RepairEngine other;
    p.set (Param::NoiseLearn, 0);
    p.set (Param::Quality, 2);
    other.setParameters (p);
    other.prepare (fs, 512);
    other.denoise().importProfile (stored);
    const auto out = render (p, noisy, noisy, fs, 512, &other);
    const double before = rmsDb (noisy, 20000, 46000), after = rmsDb (out.left, 20000, 46000);
    INFO ("noise " << before << " -> " << after);
    CHECK (before - after > 11.0);
}

TEST_CASE ("De-Noise leaves a clean voice almost untouched", "[denoise][fidelity]")
{
    const double fs = 48000.0;
    const int n = 192000;
    const auto clean = voice (n, fs);
    const auto out = render (with ({ { Param::NoiseOn, 1 } }), clean, clean, fs);
    const double fidelity = snrDb (clean, out.left, 48000, n);
    INFO ("fidelity " << fidelity << " dB");
    CHECK (fidelity > 20.0);
}

TEST_CASE ("De-Noise: a held note stays, the whine of a machine goes", "[denoise]")
{
    const double fs = 48000.0;
    const int n = (int) (8.0 * fs);
    // A sung note of seven seconds without vibrato: its pitch still wanders by a few cents.
    std::vector<float> note ((size_t) n, 0.0f);
    {
        const auto drift = gaussian (n / 4800 + 2, 21, 1.0f);
        double phase = 0.0, slow = 0.0;
        for (int i = (int) fs; i < n; ++i)
        {
            const double u = (double) i / 4800.0, f = u - std::floor (u);
            const double target = (1.0 - f) * drift[(size_t) u] + f * drift[(size_t) u + 1];
            slow += (target - slow) * 0.0004;
            phase += 2.0 * 3.14159265358979323846 * 220.0 * (1.0 + 0.007 * slow) / fs;
            double v = 0.0;
            for (int h = 1; h <= 14; ++h)
                v += std::sin (h * phase) / h;
            note[(size_t) i] = (float) (0.08 * v * std::min (1.0, (i - fs) / 2400.0));
        }
    }
    const auto hiss = gaussian (n, 5, 4.0e-4f);
    auto sung = note;
    for (int i = 0; i < n; ++i)
        sung[(size_t) i] += hiss[(size_t) i];

    // Speech with pauses over a whine at 3215 Hz.
    auto spoken = voice (n, fs);
    std::vector<float> whine ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        whine[(size_t) i] = (float) (0.004 * std::sin (2.0 * 3.14159265358979323846 * 3215.0 * i / fs));
        spoken[(size_t) i] += whine[(size_t) i] + hiss[(size_t) i];
    }
    const auto tone = [&] (const std::vector<float>& x, int from, int to) {
        double c = 0.0, s = 0.0;
        for (int i = from; i < to; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * (i - from) / (to - from)), a = 2.0 * 3.14159265358979323846 * 3215.0 * i / fs;
            c += w * x[(size_t) i] * std::cos (a);
            s += w * x[(size_t) i] * std::sin (a);
        }
        return 20.0 * std::log10 (4.0 * std::sqrt (c * c + s * s) / (to - from) + 1.0e-12);
    };
    for (int quality = 0; quality < 3; ++quality)
    {
        const auto p = with ({ { Param::NoiseOn, 1 }, { Param::Quality, quality } });
        const auto a = render (p, sung, sung, fs), b = render (p, spoken, spoken, fs);
        const int from = (int) (6.5 * fs), to = (int) (7.9 * fs);
        const double kept = rmsDb (a.left, from, to) - rmsDb (sung, from, to), left = tone (b.left, from, to) - tone (spoken, from, to);
        INFO ("quality " << quality << ": the note after six seconds " << kept << " dB, the whine " << left << " dB");
        CHECK (kept > -1.0);
        CHECK (left < -4.0); // measured through the words as well, where the voice covers it
    }
}

TEST_CASE ("Music: held and fading notes are no noise", "[denoise][music]")
{
    // Plucked chords without a pause, and hiss 36 dB below them. The minimum of a chord is the chord: before notes were told from
    // noise by their phase, the module did ten times more damage than the hiss.
    const double fs = 48000.0;
    const int n = (int) (10.0 * fs), from = (int) (4.0 * fs);
    std::vector<float> notes ((size_t) n, 0.0f);
    static constexpr double kNotes[] { 110.0, 146.8, 164.8, 196.0, 220.0, 293.7 };
    for (int k = 0; k * 0.27 * fs < n; ++k)
        for (const double f : { kNotes[k % 6], kNotes[(k * 5 + 2) % 6] })
            for (int i = (int) (k * 0.27 * fs); i < std::min (n, (int) ((k * 0.27 + 1.4) * fs)); ++i)
            {
                const double t = i / fs - k * 0.27;
                for (int h = 1; h < 9; ++h)
                    notes[(size_t) i] += (float) (0.06 / h * std::exp (-t * (1.2 + 0.6 * h)) * std::sin (2.0 * 3.14159265358979 * f * h * t));
            }
    auto x = notes;
    const double level = std::pow (10.0, (rmsDb (notes, 0, n) - 36.0) / 20.0);
    const auto hiss = gaussian (n, 5, (float) level);
    for (int i = 0; i < n; ++i)
        x[(size_t) i] += hiss[(size_t) i];
    for (const double content : { 1.0, 2.0 })
    {
        const auto y = render (with ({ { Param::NoiseOn, 1 }, { Param::Content, content }, { Param::NoiseReduction, 12 } }), x, x, fs);
        const double before = snrDb (notes, x, from, n), after = snrDb (notes, y.left, from, n);
        INFO ("content " << content << ": music over the error " << before << " dB before, " << after << " dB after");
        CHECK (after > before + 3.0);
    }
}
