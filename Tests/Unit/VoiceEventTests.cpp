#include "Support/AllocationCounter.h"
#include "Support/EngineHelpers.h"
#include "Support/Signals.h"

#include <catch2/catch_test_macros.hpp>

using namespace zygote::test;

// Events of a voice recording: plosives, sibilants, breaths, mouth clicks. Every module has to take out most of the
// defect and to leave a voice without it exactly as it was.
namespace
{
constexpr double kPi = 3.14159265358979323846;

std::vector<float> plus (std::vector<float> a, const std::vector<float>& b)
{
    for (size_t i = 0; i < a.size(); ++i)
        a[i] += b[i];
    return a;
}

/** Noise bursts shaped by a raised cosine: centre frequency through a two-pole resonance. */
void burst (std::vector<float>& x, int at, int length, double hz, double width, double fs, float peak, std::uint32_t seed)
{
    const auto w = gaussian (length, seed, 1.0f);
    const double r = std::exp (-kPi * width / fs), a1 = -2.0 * r * std::cos (2.0 * kPi * hz / fs), a2 = r * r;
    double y1 = 0, y2 = 0, top = 1e-9;
    std::vector<double> s ((size_t) length);
    for (int i = 0; i < length; ++i)
    {
        const double y = w[(size_t) i] - a1 * y1 - a2 * y2;
        y2 = y1;
        y1 = y;
        s[(size_t) i] = y * std::pow (std::sin (kPi * (i + 0.5) / length), 0.5);
        top = std::max (top, std::abs (s[(size_t) i]));
    }
    for (int i = 0; i < length; ++i)
        x[(size_t) (at + i)] += (float) (peak * s[(size_t) i] / top);
}

int samples (double seconds, double fs) { return (int) std::lround (seconds * fs); }

/** The syllables of voice() last 220 ms and start every 320 ms: pause k starts at 0.32 k + 0.22 s. */
double pause (int k) { return 0.32 * k + 0.22; }
}

TEST_CASE ("De-Plosive takes the air blast out of a voice and nothing else", "[deplosive]")
{
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
    {
        const int n = samples (6.0, fs);
        const auto clean = voice (n, fs);
        std::vector<float> blast ((size_t) n, 0.0f);
        const int length = samples (0.075, fs);
        for (const int k : { 5, 9, 13, 16 })
            for (int i = 0; i < length; ++i)
            {
                const double t = i / fs;
                blast[(size_t) (samples (pause (k) + 0.02, fs) + i)] += (float) (0.5 * std::min (1.0, t / 0.004) * std::exp (-t / 0.02) * std::sin (2.0 * kPi * 45.0 * t));
            }
        const auto noisy = plus (clean, blast);
        const auto out = render (with ({ { Param::PlosiveOn, 1 } }), noisy, noisy, fs);
        for (const int k : { 5, 9, 13, 16 })
        {
            const int a = samples (pause (k) + 0.01, fs), b = a + length + samples (0.02, fs);
            INFO (fs << " Hz, event " << k << ": " << rmsDb (noisy, a, b) << " dB before, " << rmsDb (out.left, a, b) << " dB after");
            CHECK (rmsDb (out.left, a, b) < rmsDb (noisy, a, b) - 10.0);
        }
        const auto same = render (with ({ { Param::PlosiveOn, 1 } }), clean, clean, fs);
        CHECK (same.left == clean);
    }
}

TEST_CASE ("De-Ess lowers strong sibilants in every mode and spares normal ones", "[deess]")
{
    const double fs = 48000.0;
    const int n = samples (5.0, fs);
    const auto clean = voice (n, fs);
    std::vector<float> strong ((size_t) n, 0.0f), soft ((size_t) n, 0.0f);
    for (int k = 3; k < 14; k += 2)
    {
        burst (strong, samples (pause (k) + 0.002, fs), samples (0.095, fs), 6500.0, 2500.0, fs, 0.32f, (std::uint32_t) k);
        burst (soft, samples (pause (k) + 0.002, fs), samples (0.095, fs), 6500.0, 2500.0, fs, 0.025f, (std::uint32_t) k);
    }
    for (int mode = 0; mode < 4; ++mode)
    {
        const auto p = with ({ { Param::EssOn, 1 }, { Param::EssMode, mode } });
        const auto x = plus (clean, strong), y = plus (clean, soft);
        const auto a = render (p, x, x, fs), b = render (p, y, y, fs);
        const int from = samples (pause (5) + 0.02, fs), to = samples (pause (5) + 0.08, fs);
        INFO ("mode " << mode << ": strong " << rmsDb (x, from, to) << " -> " << rmsDb (a.left, from, to) << ", soft " << rmsDb (y, from, to) << " -> " << rmsDb (b.left, from, to));
        CHECK (rmsDb (a.left, from, to) < rmsDb (x, from, to) - 5.0);
        CHECK (rmsDb (b.left, from, to) > rmsDb (y, from, to) - 1.0);
        // The vowel after the sibilant.
        const int va = samples (0.32 * 6 + 0.08, fs), vb = samples (0.32 * 6 + 0.2, fs);
        CHECK (snrDb (x, a.left, va, vb) > 35.0);
        if (mode < 2)
            CHECK (a.latency == samples (0.002, fs));
    }
}

TEST_CASE ("De-Breath: natural, controlled and removed breaths", "[debreath]")
{
    const double fs = 48000.0;
    const int n = samples (9.0, fs);
    auto clean = voice (n, fs);
    // Phrases of 1.6 s with pauses of 0.9 s; a breath of 0.4 s in each pause.
    for (int i = 0; i < n; ++i)
        if (std::fmod (i / fs, 2.5) > 1.58)
            clean[(size_t) i] = 0.0f;
    const auto room = gaussian (n, 5, 3.0e-5f);
    std::vector<float> breath ((size_t) n, 0.0f);
    for (int k = 0; k < 3; ++k)
        burst (breath, samples (2.5 * k + 1.85, fs), samples (0.4, fs), 1700.0, 1800.0, fs, 0.05f, (std::uint32_t) (k + 1));
    const auto x = plus (plus (clean, room), breath), y = plus (clean, room);
    const int from = samples (2.5 + 1.95, fs), to = samples (2.5 + 2.15, fs);
    const double before = rmsDb (x, from, to);
    for (int quality = 0; quality < 3; ++quality)
        for (int mode = 0; mode < 3; ++mode)
        {
            const auto p = with ({ { Param::BreathOn, 1 }, { Param::BreathMode, mode }, { Param::Quality, quality } });
            const auto out = render (p, x, x, fs);
            const double after = rmsDb (out.left, from, to);
            INFO ("quality " << quality << ", mode " << mode << ": " << before << " -> " << after << " dB, latency " << out.latency);
            CHECK (after < before - (mode == 0 ? 3.0 : (mode == 1 ? 9.0 : 20.0)));
            // No hole: a removed breath leaves the tone of the room.
            CHECK (after > rmsDb (room, from, to) - 8.0);
            const auto same = render (p, y, y, fs);
            CHECK (snrDb (y, same.left, 0, n) > 50.0);
        }
}

TEST_CASE ("Mouth De-Click removes clicks in the pauses and keeps the voice", "[mouth]")
{
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
    {
        const int n = samples (6.0, fs);
        const auto clean = plus (voice (n, fs), gaussian (n, 9, 1.0e-4f));
        std::vector<float> clicks ((size_t) n, 0.0f);
        const int length = samples (0.003, fs);
        for (const int k : { 5, 8, 11, 14 })
            for (int i = 0; i < length; ++i)
            {
                const double t = i / fs;
                clicks[(size_t) (samples (pause (k) + 0.045, fs) + i)] += (float) (0.03 * std::exp (-t / 0.0007) * std::sin (2.0 * kPi * 3100.0 * t));
            }
        const auto x = plus (clean, clicks);
        for (int quality = 0; quality < 3; ++quality)
        {
            const auto p = with ({ { Param::MouthOn, 1 }, { Param::Quality, quality } });
            const auto out = render (p, x, x, fs);
            for (const int k : { 5, 8, 11, 14 })
            {
                const int a = samples (pause (k) + 0.044, fs), b = a + length + samples (0.001, fs);
                INFO (fs << " Hz, quality " << quality << ", click " << k << ": " << rmsDb (x, a, b) << " -> " << rmsDb (out.left, a, b) << " dB");
                CHECK (rmsDb (out.left, a, b) < rmsDb (x, a, b) - 8.0);
            }
            const auto same = render (p, clean, clean, fs);
            CHECK (snrDb (clean, same.left, 0, n) > 45.0);
        }
    }
}

TEST_CASE ("The voice event modules do not allocate while processing", "[deplosive][deess][debreath][mouth]")
{
    const double fs = 48000.0;
    for (int mode = 0; mode < 4; ++mode)
    {
        zygote::repair::RepairEngine e;
        e.setParameters (with ({ { Param::PlosiveOn, 1 }, { Param::EssOn, 1 }, { Param::EssMode, mode }, { Param::BreathOn, 1 }, { Param::BreathMode, 2 }, { Param::MouthOn, 1 } }));
        e.prepare (fs, 256);
        auto x = plus (voice (samples (2.0, fs), fs), noise (samples (2.0, fs), 3, 0.02f));
        float* io[2] = { nullptr, nullptr };
        std::size_t count = 0;
        {
            ScopedAllocationCounter counter;
            for (int at = 0; at + 256 <= (int) x.size(); at += 256)
            {
                io[0] = x.data() + at;
                e.process (io, 1, nullptr, 256);
            }
            count = counter.allocations();
        }
        CHECK (count == 0);
    }
}
