#include "Support/AllocationCounter.h"
#include "Support/EngineHelpers.h"
#include "Support/Signals.h"

#include <catch2/catch_get_random_seed.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>

using namespace zygote::repair;
using namespace zygote::test;

// Hours of use in a minute: any settings, any block sizes, all sample rates, damaged input, silence, side-chain, networks. Hidden,
// because it takes as long as it is told to:
//     ZYREPAIR_SOAK=60 (seconds)  ZYREPAIR_NETS=file.zrn;file.zrn (noise, reverb, wind, bleed)  zyrepair_tests [soak] --rng-seed 1
#if defined(_MSC_VER)
 #pragma warning(disable : 4996) // getenv
#endif
TEST_CASE ("Any settings at any time: finite, bounded, no allocation", "[.][soak]")
{
    const char* limit = std::getenv ("ZYREPAIR_SOAK");
    const char* only = std::getenv ("ZYREPAIR_ONLY"); // names of modules: the others stay off, everything else happens as before
    const double seconds = limit != nullptr ? std::atof (limit) : 20.0;
    const auto started = std::chrono::steady_clock::now();
    const auto elapsed = [&] { return std::chrono::duration<double> (std::chrono::steady_clock::now() - started).count(); };
    std::mt19937 random (Catch::getSeed());
    const auto unit = [&] { return std::uniform_real_distribution<double> (0.0, 1.0) (random); };

    std::vector<std::shared_ptr<const NetworkModel>> nets;
    if (const char* files = std::getenv ("ZYREPAIR_NETS"))
    {
        std::string list (files), why;
        for (std::size_t at = 0; at < list.size();)
        {
            const auto end = std::min (list.find (';', at), list.size());
            std::ifstream f (list.substr (at, end - at), std::ios::binary);
            const std::vector<char> bytes ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
            nets.push_back (NetworkModel::load (bytes.data(), bytes.size(), why));
            INFO (why);
            REQUIRE (nets.back() != nullptr);
            at = end + 1;
        }
    }

    int engines = 0, changes = 0;
    double audio = 0.0;
    while (elapsed() < seconds)
    {
        static constexpr double kRates[] { 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };
        const double fs = kRates[random() % std::size (kRates)];
        const int largest = 1 << (random() % 12);
        RepairEngine e;
        e.prepare (fs, largest);
        if (! nets.empty())
            for (const auto id : { ModuleId::DeNoise, ModuleId::DeReverb, ModuleId::DeWind, ModuleId::DePlosive, ModuleId::DeBleed })
                e.setNetwork (id, nets[random() % nets.size()]);
        ++engines;
        ParamSet p;
        const int length = (int) (3.0 * fs);
        auto speech = voice (length, fs), hiss = gaussian (length, (std::uint32_t) random(), 0.02f);
        if (engines % 2 == 0 && fs > 40000.0 && fs < 100000.0) // a call, an old file: the engines of the impulses change their rate
        {
            static constexpr double kEnds[] { 3800.0, 7800.0, 11000.0, 16000.0 };
            const double end = kEnds[random() % std::size (kEnds)];
            speech = lowPassed (speech, end, fs);
            hiss = lowPassed (hiss, end, fs);
        }
        std::vector<float> left ((size_t) largest), right ((size_t) largest), sideL ((size_t) largest), sideR ((size_t) largest);
        std::size_t allocations = 0;
        bool finite = true;
        float peak = 0.0f, loudest = 1.0e-3f;
        std::string what;
        const auto bounded = [&] { return peak < 16.0f * loudest; };
        for (int round = 0; round < 8 && finite && bounded() && elapsed() < seconds + 5.0; ++round)
        {
            // Some modules on, some controls anywhere; gains stay where a loud result would be the user's wish.
            what = "round " + std::to_string (round) + ", on: ";
            for (int m = 0; m < kNumModules; ++m)
            {
                const bool on = unit() < 0.4 && (only == nullptr || std::strstr (only, moduleName ((ModuleId) m)) != nullptr);
                p.set (commonParam ((ModuleId) m, Common::On), on ? 1.0 : 0.0);
                what += on ? std::string (moduleName ((ModuleId) m)) + ", " : "";
            }
            for (int k = 0; k < 40; ++k)
            {
                const auto id = (Param) (random() % (unsigned) Param::Count);
                const auto& info = paramInfo (id);
                const std::string name (info.id);
                if (name.ends_with ("In") || name.ends_with ("Out") || name.ends_with ("Gain") || name.ends_with ("On"))
                    continue;
                double v = info.minimum + unit() * (info.maximum - info.minimum);
                if (info.labels != nullptr || info.unit == Unit::Toggle)
                    v = std::floor (unit() * (info.maximum - info.minimum + 0.999)) + info.minimum;
                p.set (id, v);
            }
            // What is worth knowing if this goes wrong: every control of a module at work that is not where it usually is.
            for (int k = 0; k < kNumParams; ++k)
                if (const auto& info = paramInfo ((Param) k); p[(Param) k] != info.defaultValue && (info.module == ModuleId::Global || p.on (commonParam (info.module, Common::On))))
                    what += std::string (info.id) + "=" + std::to_string (p[(Param) k]).substr (0, 6) + " ";
            e.setParameters (p);
            ++changes;
            const int kind = (int) (random() % 6), n = (int) ((0.2 + 0.8 * unit()) * fs);
            const float gain = kind == 1 ? 1.0e-4f : (kind == 2 ? 6.0f : 1.0f);
            what += "| signal " + std::to_string (kind);
            for (int at = 0; at < n && bounded();)
            {
                const int size = std::min (n - at, random() % 3 == 0 ? largest : 1 + (int) (random() % (unsigned) largest));
                for (int i = 0; i < size; ++i)
                {
                    const auto j = (size_t) ((at + i) % length);
                    float x = gain * (speech[j] + hiss[j]);
                    if (kind == 3)
                        x = 0.0f;
                    if (kind == 4)
                        x = std::clamp (4.0f * x, -0.5f, 0.5f) + (random() % 4000 == 0 ? 0.8f : 0.0f);
                    if (kind == 5 && random() % 9000 == 0)
                        x = random() % 2 == 0 ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
                    left[(size_t) i] = x;
                    right[(size_t) i] = round % 3 == 0 ? 0.0f : 0.7f * x + 0.3f * gain * hiss[(size_t) ((at + i + 777) % length)];
                    sideL[(size_t) i] = hiss[j];
                    sideR[(size_t) i] = speech[(size_t) ((at + i + 5000) % length)];
                    for (const float v : { left[(size_t) i], right[(size_t) i], hiss[j], speech[j] * (kind == 3 ? 0.0f : 1.0f) })
                        loudest = std::isfinite (v) ? std::max (loudest, std::abs (v)) : loudest;
                }
                float* io[2] { left.data(), right.data() };
                const float* side[2] { sideL.data(), sideR.data() };
                {
                    const ScopedAllocationCounter counter;
                    e.process (io, 1 + (engines & 1), random() % 2 == 0 ? side : nullptr, size);
                    allocations += counter.allocations();
                }
                for (int c = 0; c < 1 + (engines & 1); ++c)
                    for (int i = 0; i < size; ++i)
                    {
                        finite = finite && std::isfinite (io[c][i]);
                        peak = std::max (peak, std::abs (io[c][i]));
                    }
                at += size;
                audio += size / fs;
            }
            if (unit() < 0.1)
                e.reset();
        }
        INFO (fs << " Hz, blocks up to " << largest << ", peak " << peak << " from " << loudest << ", " << allocations << " allocations, settings: " << what);
        CHECK (finite);
        CHECK (bounded());
        CHECK (allocations == 0);
        CHECK (e.telemetry().restarts == 0);
    }
    WARN (engines << " engines, " << changes << " changes of settings, " << audio << " s of audio");
}
