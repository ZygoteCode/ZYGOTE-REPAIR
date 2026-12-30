#include "Support/AllocationCounter.h"
#include "Support/EngineHelpers.h"
#include "Support/Signals.h"

#include <catch2/catch_test_macros.hpp>

#include <numeric>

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
        // Without Keep Level: what that adds to the voice is not heard among what is taken out (ReverbTests).
        const auto wet = render (with ({ { commonParam (id, Common::On), 1 }, { Param::ReverbLevel, 0 } }), l, r, 48000.0);
        const auto removed = render (with ({ { commonParam (id, Common::On), 1 }, { commonParam (id, Common::Listen), 1 }, { Param::ReverbLevel, 0 } }), l, r, 48000.0);
        std::vector<float> sum (l.size());
        for (size_t i = 0; i < l.size(); ++i)
            sum[i] = wet.left[i] + removed.left[i];
        CHECK (snrDb (l, sum, 2000, 48000) > 90.0);
    }
}

TEST_CASE ("A silent channel changes nothing on the other one", "[engine][stereo]")
{
    // A voice on one side of a stereo track. Until version 0.3 De-Bleed took 6 dB from it, because the closed gain of the empty side counted half.
    auto x = voice (96000, 48000.0);
    const auto hiss = gaussian (96000, 4u, 0.003f), side = gaussian (96000, 5u, 0.05f);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] += hiss[i];
    const std::vector<float> nothing (x.size(), 0.0f);
    const auto compare = [&] (const ParamSet& p) {
        const auto both = render (p, x, x, 48000.0, 512, nullptr, &side), left = render (p, x, nothing, 48000.0, 512, nullptr, &side), right = render (p, nothing, x, 48000.0, 512, nullptr, &side);
        CHECK (snrDb (both.left, left.left, 4000, 90000) > 38.0);
        CHECK (snrDb (both.left, right.right, 4000, 90000) > 38.0);
        CHECK (rmsDb (left.right, 0, 90000) < -200.0);
        CHECK (rmsDb (right.left, 0, 90000) < -200.0);
    };
    for (int m = 0; m < kNumModules; ++m)
        if (const auto id = (ModuleId) m; available (id))
        {
            INFO (moduleName (id));
            compare (with ({ { commonParam (id, Common::On), 1 } }));
        }
    for (const int model : { 0, 1, 2 })
    {
        INFO ("De-Bleed, model " << model);
        compare (with ({ { Param::BleedOn, 1 }, { Param::BleedModel, model } }));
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

TEST_CASE ("At 44.1 kHz and its multiples the shared transform lasts as long as at 48 kHz", "[engine][latency]")
{
    for (const double fs : { 44100.0, 88200.0 })
    {
        const int octave = fs > 50000.0 ? 2 : 1, n = 48000 * octave;
        const auto l = voice (n, fs), r = noise (n, 9u, 0.05f);
        for (int q = 0; q < 3; ++q)
            for (const bool before : { false, true })
            {
                INFO (fs << " Hz, quality " << q << (before ? ", as version 0.1" : ""));
                const auto p = with ({ { Param::NoiseOn, 1 }, { Param::NoiseMix, 0 }, { Param::ReverbOn, 1 }, { Param::ReverbMix, 0 }, { Param::Quality, q }, { Param::Networks, before ? 1 : 0 } });
                RepairEngine e;
                e.setParameters (p);
                e.prepare (fs, 512);
                const int size = (before ? 1024 : 960) * octave;
                CHECK (e.latency() == (q == 0 ? size / 4 : (q == 1 ? size : 2 * size)));
                const auto out = render (p, l, r, fs, 333);
                CHECK (snrDb (l, out.left, 0, n) > 100.0);
                CHECK (snrDb (r, out.right, 0, n) > 100.0);
            }
    }
    // Switching while it runs: a new plan, nothing else.
    RepairEngine e;
    auto p = with ({ { Param::NoiseOn, 1 } });
    e.setParameters (p);
    e.prepare (44100.0, 512);
    CHECK (e.latency() == 960);
    p.set (Param::Networks, 1);
    e.setParameters (p);
    e.applyNow();
    CHECK (e.latency() == 1024);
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

TEST_CASE ("Controls that are dimmed have no effect", "[engine][controls]")
{
    const double fs = 48000.0;
    const int n = (int) (2.4 * fs);
    // A voice with something for every module: hiss, clicks, hum, strong sibilants, a breath, a clipped top.
    auto x = voice (n, fs);
    const auto hiss = gaussian (n, 3, 0.002f), sharp = gaussian (n, 4, 1.0f);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / fs, u = std::fmod (t, 0.32);
        x[(size_t) i] += hiss[(size_t) i] + (float) (0.01 * std::sin (2.0 * 3.14159265358979 * 100.0 * t));
        if (u > 0.23 && u < 0.31)
            x[(size_t) i] += (sharp[(size_t) i] - (i > 0 ? sharp[(size_t) i - 1] : 0.0f)) * 0.06f;
        if (i % 9000 == 4500)
            x[(size_t) i] += 0.4f;
        x[(size_t) i] = std::clamp (x[(size_t) i], -0.22f, 0.22f);
    }
    auto y = x;
    std::rotate (y.begin(), y.begin() + 11, y.end());
    struct Case
    {
        Param on, list;
        int choices;
    };
    int dimmed = 0;
    for (const auto& c : { Case { Param::ClipOn, Param::ClipMethod, 4 }, Case { Param::HumOn, Param::HumMode, 4 }, Case { Param::NoiseOn, Param::NoiseMode, 4 },
                           Case { Param::ReverbOn, Param::ReverbMode, 3 }, Case { Param::BreathOn, Param::BreathMode, 3 }, Case { Param::EssOn, Param::EssMode, 6 },
                           Case { Param::BleedOn, Param::BleedModel, 3 }, Case { Param::PlosiveOn, Param::PlosiveEngine, 2 } })
        for (int choice = 0; choice < c.choices; ++choice)
        {
            // Without networks the signal processing works in their place, with all of its controls: here it is chosen itself.
            auto p = with ({ { c.on, 1 }, { Param::ReverbEngine, 0 }, { c.list, choice } });
            const auto base = render (p, x, y, fs);
            for (int i = 0; i < kNumParams; ++i)
            {
                const auto q = (Param) i;
                if (paramInfo (q).module != paramInfo (c.on).module || inUse (q, p))
                    continue;
                for (const float v : { paramInfo (q).minimum, paramInfo (q).maximum })
                {
                    auto r = p;
                    r.set (q, v);
                    const auto other = render (r, x, y, fs);
                    ++dimmed;
                    INFO (paramInfo (q).id << " = " << v << " with " << paramInfo (c.list).id << " = " << choice << ": " << snrDb (base.left, other.left, 0, n) << " dB");
                    CHECK (snrDb (base.left, other.left, 0, n) > 110.0);
                }
            }
        }
    CHECK (dimmed > 60);
}

TEST_CASE ("A cut to digital silence stays silent, and the repair goes on after it", "[engine][silence]")
{
    // Edited recordings and gates: the noise, the hum and the bleed are gone at once. A model that goes on writes them into
    // the silence, and one that learns from the silence fails for seconds afterwards.
    const double fs = 48000.0;
    const int n = (int) (9.0 * fs), from = (int) (5.0 * fs), to = (int) (6.0 * fs);
    const auto speech = voice (n, fs), other = voice (n, fs, 210.0), hiss = gaussian (n, 3, 0.004f);
    auto x = speech;
    float low = 0.0f;
    const auto rumble = gaussian (n, 9, 1.0f);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / fs;
        low += 0.003f * (rumble[(size_t) i] - low); // wind
        x[(size_t) i] += hiss[(size_t) i] + 1.2f * low + 0.3f * other[(size_t) i]
                         + (float) (0.03 * std::sin (2.0 * 3.14159265358979 * 50.0 * t) + 0.02 * std::sin (2.0 * 3.14159265358979 * 150.0 * t + 1.0));
        if (i % 11000 == 5500)
            x[(size_t) i] += 0.5f;
    }
    std::fill (x.begin() + from, x.begin() + to, 0.0f);
    for (int m = 0; m < kNumModules; ++m)
    {
        const auto id = (ModuleId) m;
        const auto y = render (with ({ { commonParam (id, Common::On), 1 } }), x, x, fs, 512, nullptr, &other);
        INFO (moduleName (id) << ": level in the cut " << rmsDb (y.left, from + 2500, to - 500) << " dB, right after its beginning " << rmsDb (y.left, from, from + 2500) << " dB");
        // The bleed that is taken out of a frame half of which is silent reaches some milliseconds into the silence.
        CHECK (rmsDb (y.left, from + 2500, to - 500) < (id == ModuleId::DeBleed ? -95.0 : -100.0));
        CHECK (rmsDb (y.left, from, from + 2500) < -25.0);
    }
    // The hum is known before the cut and must be gone right after it.
    const auto left = [&] (Param on, double hz) {
        const auto y = render (with ({ { on, 1 } }), x, x, fs, 512, nullptr, &other);
        double re = 0.0, im = 0.0;
        for (int i = to + 2400; i < to + 2400 + 24000; ++i)
        {
            const double w = 2.0 * 3.14159265358979 * hz * i / fs;
            re += y.left[(size_t) i] * std::cos (w);
            im += y.left[(size_t) i] * std::sin (w);
        }
        return 20.0 * std::log10 (std::sqrt (re * re + im * im) / 12000.0 + 1e-9);
    };
    const double hum = left (Param::HumOn, 50.0), before = left (Param::GainMatch, 50.0);
    INFO ("50 Hz in the half second after the cut: " << before << " dB without, " << hum << " dB with De-Hum");
    CHECK (hum < before - 10.0); // the rumble has some of its own there
}

TEST_CASE ("A constant offset is told from gusts and disturbs no module", "[engine][offset]")
{
    const double fs = 48000.0;
    const int n = (int) (10.0 * fs), from = (int) (4.0 * fs);
    // Gusts, a hum and a voice are no offset: not one sample may change.
    {
        ConstantOffset offset;
        offset.prepare (fs);
        const auto speech = voice (n, fs), rumble = gaussian (n, 9, 1.0f);
        float low = 0.0f, changed = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            low += 0.0008f * (rumble[(size_t) i] - low);
            const float burst = i % 60000 < 6000 ? 0.3f * std::sin (3.14159265f * (float) (i % 60000) / 6000.0f) : 0.0f; // always to the same side
            const float x = speech[(size_t) i] + 2.0f * low + burst + 0.1f * (float) std::sin (2.0 * 3.14159265358979 * 50.0 * i / fs);
            changed = std::max (changed, std::abs (offset.process (x, true) - x));
        }
        CHECK (changed == 0.0f);
    }
    const auto speech = voice (n, fs), hiss = gaussian (n, 3, 0.004f);
    std::vector<float> plain (speech), shifted (speech);
    for (int i = 0; i < n; ++i)
    {
        plain[(size_t) i] += hiss[(size_t) i] + (i % 7001 == 3000 ? 0.4f : 0.0f);
        shifted[(size_t) i] = plain[(size_t) i] + 0.05f;
    }
    const auto mean = [&] (const std::vector<float>& v) { return std::accumulate (v.begin() + from, v.end(), 0.0) / (n - from); };
    for (const bool hum : { false, true })
    {
        const auto settings = with ({ { Param::ClickOn, 1 }, { Param::NoiseOn, 1 }, { Param::HumOn, hum ? 1.0 : 0.0 } });
        const auto a = render (settings, plain, plain, fs), b = render (settings, shifted, shifted, fs);
        const double left = mean (b.left);
        // Only De-Hum has been asked to take it out.
        CHECK (std::abs (left - (hum ? 0.0 : 0.05)) < 0.001);
        double difference = 0.0, repair = 0.0, largest = 0.0;
        int where = 0;
        for (int i = from; i < n; ++i)
        {
            const double d = b.left[(size_t) i] - left - a.left[(size_t) i];
            if (std::abs (d) > largest)
            {
                largest = std::abs (d);
                where = i;
            }
            difference += d * d;
            repair += std::pow (a.left[(size_t) i] - plain[(size_t) i], 2.0);
        }
        INFO ("the repairs with and without the offset differ by " << 10.0 * std::log10 (difference / repair) << " dB, most by " << largest << " at sample " << where % 7001 << " after a click");
        CHECK (difference < 0.001 * repair);
    }
}

TEST_CASE ("Quiet recordings and recordings on one side of a stereo track are repaired as well", "[engine][level]")
{
    const double fs = 48000.0;
    const int n = (int) (10.0 * fs), from = (int) (5.0 * fs);
    const auto speech = voice (n, fs), hiss = gaussian (n, 3, 0.004f), rumble = gaussian (n, 9, 1.0f);
    const std::vector<float> empty ((size_t) n, 0.0f);
    const auto damaged = [&] (ModuleId id) {
        auto x = speech;
        float low = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs, w = 2.0 * 3.14159265358979 * 50.0 * t, blast = std::fmod (t, 0.96) - 0.24;
            low += 0.003f * (rumble[(size_t) i] - low);
            x[(size_t) i] += hiss[(size_t) i];
            switch (id)
            {
                case ModuleId::DeHum: x[(size_t) i] += (float) (0.03 * std::sin (w) + 0.02 * std::sin (3.0 * w + 1.0) + 0.01 * std::sin (5.0 * w)); break;
                case ModuleId::DeWind: x[(size_t) i] += 1.5f * low * (float) (0.5 + 0.5 * std::sin (2.0 * 3.14159265358979 * 0.7 * t)); break;
                case ModuleId::DePlosive: x[(size_t) i] += blast > 0.0 && blast < 0.075 ? (float) (0.5 * std::min (1.0, blast / 0.004) * std::exp (-blast / 0.02) * std::sin (0.9 * w - 13.57 * std::floor (t / 0.96))) : 0.0f; break;
                case ModuleId::DeClick: x[(size_t) i] += i % 9001 == 4000 ? 0.4f : 0.0f; break;
                default: break;
            }
        }
        return x;
    };
    for (const auto id : { ModuleId::DeClick, ModuleId::DeHum, ModuleId::DeNoise, ModuleId::DeWind, ModuleId::DePlosive, ModuleId::DeReverb })
    {
        const auto x = damaged (id);
        auto quiet = x;
        for (auto& v : quiet)
            v *= 0.01f; // 40 dB lower
        const auto settings = with ({ { commonParam (id, Common::On), 1 } });
        const auto full = render (settings, x, x, fs), below = render (settings, quiet, quiet, fs), side = render (settings, x, empty, fs);
        double whole = 1.0e-12, level = 0.0, alone = 0.0, other = 0.0;
        for (int i = from; i < n; ++i)
        {
            const double r = full.left[(size_t) i] - x[(size_t) i];
            whole += r * r;
            level += std::pow (100.0 * below.left[(size_t) i] - full.left[(size_t) i], 2.0);
            alone += std::pow (side.left[(size_t) i] - full.left[(size_t) i], 2.0);
            other += side.right[(size_t) i] * side.right[(size_t) i];
        }
        INFO (moduleName (id) << ": what it does 40 dB lower differs by " << 10.0 * std::log10 (level / whole + 1.0e-12) << " dB, on one side only by "
                              << 10.0 * std::log10 (alone / whole + 1.0e-12) << " dB, relative to its effect of " << 10.0 * std::log10 (whole / (n - from)) << " dB");
        CHECK (whole / (n - from) > 1.0e-7);
        CHECK (level < 0.03 * whole);
        CHECK (alone < 0.05 * whole);
        CHECK (other < 1.0e-9);
    }
}

TEST_CASE ("A signal that runs away is cut off at once", "[engine][safety]")
{
    const double fs = 48000.0;
    const int n = 96000;
    const auto speech = voice (n, fs);
    // 72 dB of gain in three modules stand for a filter that has gone wrong.
    const auto settings = with ({ { Param::ClickOn, 1 }, { Param::ClickOut, 24 }, { Param::HumOn, 1 }, { Param::HumOut, 24 }, { Param::CrackleOn, 1 }, { Param::CrackleOut, 24 } });
    RepairEngine e;
    e.setParameters (settings);
    e.prepare (fs, 256);
    const auto out = render (settings, speech, speech, fs, 256, &e);
    const float loudest = *std::max_element (speech.begin(), speech.end());
    float peak = 0.0f;
    for (const float v : out.left)
        peak = std::max (peak, std::abs (v));
    INFO ("output peak " << peak << " from " << loudest << ", " << e.telemetry().restarts << " restarts");
    CHECK (e.telemetry().restarts > 0);
    CHECK (peak <= 16.0f);
}

TEST_CASE ("The detector of De-Reverb is never louder than the recording", "[engine][safety][dereverb]")
{
    // A filter learned from something faint meets something loud: its prediction is refused, and must not be heard either.
    const double fs = 48000.0;
    const int n = 288000;
    auto x = voice (n, fs);
    const auto hiss = gaussian (n, 7, 0.02f);
    for (int i = 0; i < n; ++i)
        x[(size_t) i] = (i < n / 2 ? 1.0e-4f : 1.0f) * (x[(size_t) i] + hiss[(size_t) i]);
    const auto out = render (with ({ { Param::ReverbOn, 1 }, { Param::ReverbListen, 2 }, { Param::ReverbEngine, 0 } }), x, x, fs);
    float in = 0.0f, peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        in = std::max (in, std::abs (x[(size_t) i]));
        peak = std::max (peak, std::abs (out.left[(size_t) i]));
    }
    INFO ("detector " << peak << ", recording " << in);
    CHECK (peak < 2.0f * in);
}
