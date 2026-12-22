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
