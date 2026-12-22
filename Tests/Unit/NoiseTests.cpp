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
