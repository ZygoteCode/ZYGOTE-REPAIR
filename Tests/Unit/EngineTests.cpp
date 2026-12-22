#include "Support/AllocationCounter.h"
#include "Support/EngineHelpers.h"
#include "Support/Signals.h"

#include <catch2/catch_test_macros.hpp>

using namespace zygote::repair;
using namespace zygote::test;

namespace
{
    bool available (ModuleId m)
    {
        // Modules that report themselves in the telemetry once switched on.
        RepairEngine e;
        ParamSet p;
        p.set (commonParam (m, Common::On), 1);
        e.setParameters (p);
        e.prepare (48000.0, 512);
        std::vector<float> l (512, 0.0f), r (512, 0.0f);
        float* io[2] = { l.data(), r.data() };
        e.process (io, 2, nullptr, 512);
        return e.telemetry().active[(size_t) m];
    }
}

TEST_CASE ("Engine without modules is transparent and has no latency", "[engine]")
{
    const auto l = noise (20000, 1u), r = noise (20000, 2u);
    const auto out = render (ParamSet(), l, r, 48000.0);
    CHECK (out.latency == 0);
    CHECK (out.left == l);
    CHECK (out.right == r);
}

TEST_CASE ("Every module is sample-aligned with its dry signal at the reported latency", "[engine][latency]")
{
    const auto l = voice (48000, 48000.0), r = noise (48000, 9u, 0.05f);
    for (int m = 0; m < kNumModules; ++m)
        for (int q = 0; q < 3; ++q)
        {
            const auto id = (ModuleId) m;
            if (! available (id))
                continue;
            INFO (moduleName (id) << " quality " << q);
            // Dry / wet at zero: the output must be the input, delayed by exactly the reported latency.
            const auto out = render (with ({ { commonParam (id, Common::On), 1 }, { commonParam (id, Common::Mix), 0 }, { Param::Quality, q } }), l, r, 48000.0, 333);
            CHECK (snrDb (l, out.left, 0, 48000) > 100.0);
            CHECK (snrDb (r, out.right, 0, 48000) > 100.0);
        }
}

TEST_CASE ("Removed plus repaired equals the input for every module", "[engine][delta]")
{
    const auto l = voice (48000, 48000.0), r = gaussian (48000, 4u, 0.01f);
    for (int m = 0; m < kNumModules; ++m)
    {
        const auto id = (ModuleId) m;
        if (! available (id))
            continue;
        INFO (moduleName (id));
        const auto wet = render (with ({ { commonParam (id, Common::On), 1 } }), l, r, 48000.0);
        const auto removed = render (with ({ { commonParam (id, Common::On), 1 }, { commonParam (id, Common::Listen), 1 } }), l, r, 48000.0);
        std::vector<float> sum (l.size());
        for (size_t i = 0; i < l.size(); ++i)
            sum[i] = wet.left[i] + removed.left[i];
        CHECK (snrDb (l, sum, 2000, 48000) > 90.0);
    }
}

TEST_CASE ("Neighbouring spectral modules share one transform and one latency", "[engine][fusion]")
{
    RepairEngine e;
    auto p = with ({ { Param::NoiseOn, 1 } });
    e.setParameters (p);
    e.prepare (48000.0, 512);
    const int one = e.latency();
    CHECK (one == 1024);
    if (available (ModuleId::DeReverb) && available (ModuleId::DeWind))
    {
        p.set (Param::ReverbOn, 1);
        p.set (Param::WindOn, 1);
        e.setParameters (p);
        e.applyNow();
        CHECK (e.latency() == one);
    }
    p.set (Param::Quality, 0);
    e.setParameters (p);
    e.applyNow();
    CHECK (e.latency() == 256);
}

TEST_CASE ("Parallel lanes stay aligned whatever their latencies", "[engine][routing]")
{
    const auto l = voice (48000, 48000.0), r = noise (48000, 5u, 0.1f);
    for (int split = 0; split < 4; ++split)
    {
        INFO ("split " << split);
        // Lane A holds a spectral module, lane B an impulse module: very different latencies, both at zero mix.
        auto p = with ({ { Param::NoiseOn, 1 }, { Param::NoiseMix, 0 }, { Param::NoiseLane, 1 }, { Param::ClickOn, 1 }, { Param::ClickMix, 0 }, { Param::ClickLane, 2 },
                         { Param::SplitMode, split }, { Param::SplitFrequency, 700 } });
        auto out = render (p, l, r, 48000.0);
        CHECK (snrDb (l, out.left, 0, 48000) > 90.0);
        CHECK (snrDb (r, out.right, 0, 48000) > 90.0);
        p.set (Param::MergeMode, 1);
        out = render (p, l, r, 48000.0);
        CHECK (snrDb (l, out.left, 0, 48000) > 90.0);
    }
}

TEST_CASE ("Output does not depend on the block size", "[engine][determinism]")
{
    const auto l = voice (40000, 48000.0), r = gaussian (40000, 6u, 0.02f);
    ParamSet p;
    for (int m = 0; m < kNumModules; ++m)
        p.set (commonParam ((ModuleId) m, Common::On), 1);
    const auto a = render (p, l, r, 48000.0, 256);
    const auto b = render (p, l, r, 48000.0, 512);
    CHECK (a.latency == b.latency);
    CHECK (snrDb (a.left, b.left, 0, 40000) > 100.0);
    // Odd blocks move the internal block boundaries: control smoothing may differ, the repair may not.
    const auto c = render (p, l, r, 48000.0, 97);
    CHECK (snrDb (a.left, c.left, 0, 40000) > 45.0);
}

TEST_CASE ("Processing never allocates, also across structural changes", "[engine][realtime]")
{
    RepairEngine e;
    ParamSet p;
    for (int m = 0; m < kNumModules; ++m)
        p.set (commonParam ((ModuleId) m, Common::On), 1);
    e.setParameters (p);
    e.prepare (48000.0, 512);
    auto l = voice (512 * 60, 48000.0), r = noise (512 * 60, 3u, 0.1f);
    std::size_t allocations = 0;
    {
        ScopedAllocationCounter counter;
        for (int b = 0; b < 60; ++b)
        {
            if (b == 15)
                p.set (Param::Quality, 0);
            if (b == 30)
                p.set (Param::NoiseLane, 1);
            if (b == 40)
                p.set (Param::ClickOrder, 12);
            e.setParameters (p);
            float* io[2] = { l.data() + b * 512, r.data() + b * 512 };
            const float* side[2] = { r.data() + b * 512, r.data() + b * 512 };
            e.process (io, 2, side, 512);
        }
        allocations = counter.allocations();
    }
    CHECK (allocations == 0);
}

TEST_CASE ("Structural changes fade through the dry signal without clicks", "[engine][transitions]")
{
    const double fs = 48000.0;
    const int n = 96000;
    auto l = sine (n, 220.0, fs, 0.25f), r = l;
    RepairEngine e;
    ParamSet p;
    e.setParameters (p);
    e.prepare (fs, 256);
    for (int at = 0; at + 256 <= n; at += 256)
    {
        p.set (Param::NoiseOn, at > 20000 && at < 60000 ? 1 : 0);
        p.set (Param::NoiseReduction, 0);
        p.set (Param::Quality, at > 40000 ? 2 : 1);
        e.setParameters (p);
        float* io[2] = { l.data() + at, r.data() + at };
        e.process (io, 2, nullptr, 256);
    }
    double step = 0.0;
    for (int i = 5000; i < 95000; ++i)
        step = std::max (step, (double) std::abs (l[(size_t) i] - l[(size_t) i - 1]));
    CHECK (step < 0.02); // the sine itself moves 0.0072 per sample
}

TEST_CASE ("Bad input samples never reach the output", "[engine][safety]")
{
    auto l = voice (48000, 48000.0), r = l;
    l[10000] = std::numeric_limits<float>::quiet_NaN();
    r[20000] = std::numeric_limits<float>::infinity();
    l[30000] = 1.0e20f;
    ParamSet p;
    for (int m = 0; m < kNumModules; ++m)
        p.set (commonParam ((ModuleId) m, Common::On), 1);
    const auto out = render (p, l, r, 48000.0);
    bool finite = true;
    for (size_t i = 0; i < out.left.size(); ++i)
        finite = finite && std::isfinite (out.left[i]) && std::isfinite (out.right[i]);
    CHECK (finite);
    CHECK (rmsDb (out.left, 44000, 48000) < 0.0);
}

TEST_CASE ("Ceiling holds the peaks and nothing else", "[engine][ceiling]")
{
    auto l = sine (48000, 200.0, 48000.0, 0.3f);
    for (int i = 20000; i < 20400; ++i)
        l[(size_t) i] *= 5.0f;
    const auto out = render (with ({ { Param::CeilingOn, 1 }, { Param::Ceiling, -6 } }), l, l, 48000.0);
    float peak = 0.0f;
    for (const float v : out.left)
        peak = std::max (peak, std::abs (v));
    CHECK (peak <= 0.5012f);
    CHECK (snrDb (l, out.left, 0, 19000) > 90.0);
}
