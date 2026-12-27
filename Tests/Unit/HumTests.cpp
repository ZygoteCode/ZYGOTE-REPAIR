#include "Support/AllocationCounter.h"
#include "Support/EngineHelpers.h"
#include "Support/Signals.h"

#include <catch2/catch_test_macros.hpp>

using namespace zygote::test;

namespace
{
std::vector<float> hum (int n, double hz, double fs, float level)
{
    std::vector<float> v ((size_t) n, 0.0f);
    for (int h = 1; h <= 10; ++h)
    {
        const auto s = sine (n, h * hz, fs, level / (float) h, 0.7 * h);
        for (size_t i = 0; i < v.size(); ++i)
            v[i] += s[i];
    }
    return v;
}
}

TEST_CASE ("De-Hum finds and removes mains hum under a voice", "[dehum]")
{
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
        for (const double hz : { 50.0, 60.0 })
        {
            const int n = (int) (7.0 * fs), from = (int) (4.5 * fs);
            const auto clean = voice (n, fs);
            const auto noisy = [&] {
                auto x = hum (n, hz, fs, 0.02f);
                for (size_t i = 0; i < x.size(); ++i)
                    x[i] += clean[i];
                return x;
            }();
            const auto out = render (with ({ { Param::HumOn, 1 } }), noisy, noisy, fs);
            INFO (fs << " Hz, hum " << hz << " Hz, before " << snrDb (clean, noisy, from, n) << " dB, after " << snrDb (clean, out.left, from, n) << " dB");
            CHECK (out.latency == 0);
            CHECK (snrDb (clean, out.left, from, n) > snrDb (clean, noisy, from, n) + 12.0);
        }
}

// Until 0.2.1 a hum that was there from the first sample on stayed for two seconds, and the lines above the sixteenth for ever. The figures of the module
// tables left the first second out; a listener does not.
TEST_CASE ("De-Hum needs a quarter of a second where a hum stands alone, and takes all of its lines", "[dehum][start]")
{
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
        for (const double hz : { 49.96, 60.04 })
        {
            const int n = (int) (4.0 * fs), begin = (int) (0.6 * fs);
            const auto speech = voice (n - begin, fs);
            std::vector<float> clean ((size_t) n, 0.0f), noisy;
            std::copy (speech.begin(), speech.end(), clean.begin() + begin);
            noisy = clean;
            for (int h = 1; h <= 40; ++h)
            {
                const auto s = sine (n, h * hz, fs, 0.02f / (float) std::sqrt ((double) h), 0.7 * h);
                for (size_t i = 0; i < noisy.size(); ++i)
                    noisy[i] += s[i];
            }
            const auto out = render (with ({ { Param::HumOn, 1 } }), noisy, noisy, fs);
            std::vector<float> left ((size_t) n), hum ((size_t) n);
            for (size_t i = 0; i < left.size(); ++i)
            {
                left[i] = out.left[i] - clean[i];
                hum[i] = noisy[i] - clean[i];
            }
            const int a = (int) (0.35 * fs), b = (int) (0.6 * fs), c = (int) (1.5 * fs);
            INFO (fs << " Hz, hum " << hz << " Hz: " << rmsDb (hum, 0, n) << " dB; left before the first word " << rmsDb (left, a, b) << ", under it " << rmsDb (left, b, c) << ", later " << rmsDb (left, c, n));
            CHECK (rmsDb (left, a, b) < rmsDb (hum, 0, n) - 25.0);
            CHECK (rmsDb (left, b, c) < rmsDb (hum, 0, n) - 15.0);
            CHECK (rmsDb (left, c, n) < rmsDb (hum, 0, n) - 20.0);
        }
}

TEST_CASE ("De-Hum leaves a voice without hum untouched and does not allocate", "[dehum]")
{
    const double fs = 48000.0;
    const auto clean = voice ((int) (6.0 * fs), fs);
    const auto out = render (with ({ { Param::HumOn, 1 } }), clean, clean, fs);
    CHECK (snrDb (clean, out.left, 0, (int) clean.size()) > 90.0);

    zygote::repair::RepairEngine e;
    e.setParameters (with ({ { Param::HumOn, 1 }, { Param::HumMode, 1 } }));
    e.prepare (fs, 256);
    auto x = hum ((int) fs, 50.0, fs, 0.1f);
    float* io[2] = { x.data(), x.data() };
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

TEST_CASE ("De-Hum leaves plucked bass notes beside the mains frequencies alone", "[dehum]")
{
    const double fs = 48000.0;
    const int n = (int) (9.0 * fs);
    const auto speech = voice (n, fs);
    for (const double note : { 49.0, 51.91, 58.27, 61.74 }) // G, G sharp, B flat, B
    {
        auto x = speech;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs, u = std::fmod (t, 3.0), w = 2.0 * 3.14159265358979323846 * note * t;
            x[(size_t) i] += (float) (0.1 * (std::sin (w) + 0.5 * std::sin (2.0 * w) + 0.33 * std::sin (3.0 * w)) * (1.0 - std::exp (-u / 0.02)) * std::exp (-u / 2.0));
        }
        const auto y = render (with ({ { Param::HumOn, 1 } }), x, x, fs);
        INFO (note << " Hz: change " << -snrDb (x, y.left, 0, n) << " dB");
        CHECK (snrDb (x, y.left, 0, n) > 100.0);
    }
}
