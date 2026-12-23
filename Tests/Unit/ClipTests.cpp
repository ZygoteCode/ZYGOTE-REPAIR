#include "Support/AllocationCounter.h"
#include "Support/EngineHelpers.h"
#include "Support/Signals.h"

#include "DSP/Analysis/VoiceAnalyzer.h"

#include <catch2/catch_test_macros.hpp>

#include <array>

using namespace zygote::test;

// De-Clip has to rebuild what was cut off, to touch nothing else, and to see that a flat top is not always clipping.
namespace
{
/** Level at which hard clipping leaves the given signal-to-distortion ratio. */
float levelFor (const std::vector<float>& x, double sdr)
{
    double low = 0.0, high = 0.0, energy = 0.0;
    for (const float v : x)
    {
        high = std::max (high, (double) std::abs (v));
        energy += (double) v * v;
    }
    for (int i = 0; i < 40; ++i)
    {
        const double t = 0.5 * (low + high);
        double e = 1e-30;
        for (const float v : x)
        {
            const double d = std::max (0.0, std::abs ((double) v) - t);
            e += d * d;
        }
        (10.0 * std::log10 (energy / e) < sdr ? low : high) = t;
    }
    return (float) high;
}

std::vector<float> clip (std::vector<float> x, float level)
{
    for (auto& v : x)
        v = std::clamp (v, -level, level);
    return x;
}

/** Signal-to-distortion ratio over the clipped samples only. */
double clippedSnr (const std::vector<float>& reference, const std::vector<float>& y, const std::vector<float>& input, float level)
{
    double e = 1e-30, r = 1e-30;
    for (size_t i = 0; i < reference.size(); ++i)
        if (std::abs (input[i]) >= level * 0.9999f)
        {
            const double d = (double) y[i] - reference[i];
            e += d * d;
            r += (double) reference[i] * reference[i];
        }
    return 10.0 * std::log10 (r / e);
}
}

TEST_CASE ("De-Clip rebuilds cut peaks with every method and changes nothing else", "[declip]")
{
    const double needed[4] = { 2.0, 8.0, 4.0, 8.0 }; // dB gained on the clipped samples
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
    {
        const int n = (int) (3.0 * fs);
        const auto clean = voice (n, fs);
        const float level = levelFor (clean, 10.0);
        const auto cut = clip (clean, level);
        const double before = clippedSnr (clean, cut, cut, level);
        for (int method = 0; method < 4; ++method)
        {
            if (fs != 48000.0 && method >= 2)
                continue; // same code at every rate
            const auto out = render (with ({ { Param::ClipOn, 1 }, { Param::ClipMethod, method } }), cut, cut, fs);
            const double after = clippedSnr (clean, out.left, cut, level);
            INFO (fs << " Hz, method " << method << ": " << before << " dB before, " << after << " dB after");
            CHECK (after > before + needed[method]);
            int changed = 0, lowered = 0;
            for (int i = 0; i < n; ++i)
            {
                if (std::abs (cut[(size_t) i]) < level * 0.96f && out.left[(size_t) i] != cut[(size_t) i])
                    ++changed;
                if (std::abs (out.left[(size_t) i]) < std::abs (cut[(size_t) i]))
                    ++lowered;
            }
            CHECK (changed == 0);
            CHECK (lowered == 0);
            CHECK (out.left == out.right);
        }
    }
}

TEST_CASE ("De-Clip finds the level by itself: 16-bit files, one polarity, low levels", "[declip]")
{
    const double fs = 48000.0;
    const int n = (int) (3.0 * fs);
    const auto clean = voice (n, fs);
    const float level = levelFor (clean, 12.0);

    SECTION ("rounded to 16 bits at -20 dB")
    {
        auto cut = clip (clean, level);
        std::vector<float> reference = clean;
        for (size_t i = 0; i < cut.size(); ++i)
        {
            cut[i] = std::round (cut[i] * 0.1f * 32768.0f) / 32768.0f;
            reference[i] *= 0.1f;
        }
        const auto out = render (with ({ { Param::ClipOn, 1 } }), cut, cut, fs);
        CHECK (clippedSnr (reference, out.left, cut, level * 0.1f * 0.999f) > clippedSnr (reference, cut, cut, level * 0.1f * 0.999f) + 6.0);
    }
    SECTION ("positive half only")
    {
        auto cut = clean;
        for (auto& v : cut)
            v = std::min (v, level);
        const auto out = render (with ({ { Param::ClipOn, 1 } }), cut, cut, fs);
        double before = 1e-30, after = 1e-30;
        bool below = false;
        for (int i = 0; i < n; ++i)
        {
            const auto k = (size_t) i;
            before += std::pow ((double) cut[k] - clean[k], 2.0);
            after += std::pow ((double) out.left[k] - clean[k], 2.0);
            below = below || (cut[k] < 0.0f && out.left[k] != cut[k]);
        }
        CHECK (after < 0.25 * before);
        CHECK_FALSE (below);
    }
}

TEST_CASE ("De-Clip leaves sound without clipping exactly as it is", "[declip]")
{
    const double fs = 48000.0;
    const int n = (int) (2.0 * fs);
    std::vector<float> square ((size_t) n), steps ((size_t) n), quiet ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        square[(size_t) i] = (i / 400) % 2 == 0 ? 0.5f : -0.5f;
        steps[(size_t) i] = std::round (0.3f * std::sin (0.004f * (float) i) * 128.0f) / 128.0f; // 8-bit converter
        quiet[(size_t) i] = std::round (3.0f * std::sin (0.05f * (float) i)) / 32768.0f;          // last bits of a 16-bit file
    }
    const std::pair<const char*, std::vector<float>> cases[] = { { "voice", voice (n, fs) },
                                                                { "noise", gaussian (n, 3, 0.1f) },
                                                                { "40 Hz sine", sine (n, 40.0, fs, 0.9f) },
                                                                { "1 kHz sine", sine (n, 1000.0, fs, 0.9f) },
                                                                { "60 Hz square wave", square },
                                                                { "8-bit steps", steps },
                                                                { "last bits", quiet },
                                                                { "silence", std::vector<float> ((size_t) n, 0.0f) } };
    for (const auto& [name, x] : cases)
        for (const int method : { 0, 1, 3 })
        {
            INFO (name << ", method " << method);
            const auto out = render (with ({ { Param::ClipOn, 1 }, { Param::ClipMethod, method } }), x, x, fs);
            CHECK (out.left == x);
        }
}

TEST_CASE ("De-Clip follows its controls", "[declip]")
{
    const double fs = 48000.0;
    const int n = (int) (2.0 * fs);
    const auto clean = voice (n, fs);
    const float level = levelFor (clean, 10.0);
    const auto cut = clip (clean, level);
    const double before = clippedSnr (clean, cut, cut, level);

    SECTION ("reconstruction at zero is the input")
    {
        CHECK (render (with ({ { Param::ClipOn, 1 }, { Param::ClipStrength, 0 } }), cut, cut, fs).left == cut);
    }
    SECTION ("make-up lowers the whole signal")
    {
        const auto a = render (with ({ { Param::ClipOn, 1 } }), cut, cut, fs), b = render (with ({ { Param::ClipOn, 1 }, { Param::ClipOutput, -6 } }), cut, cut, fs);
        CHECK (std::abs (rmsDb (a.left, 0, n) - rmsDb (b.left, 0, n) - 6.0) < 0.05);
    }
    SECTION ("a manual threshold needs no detection")
    {
        const auto out = render (with ({ { Param::ClipOn, 1 }, { Param::ClipAuto, 0 }, { Param::ClipThreshold, 20.0 * std::log10 (level) - 0.05 } }), cut, cut, fs);
        CHECK (clippedSnr (clean, out.left, cut, level) > before + 8.0);
        const auto above = render (with ({ { Param::ClipOn, 1 }, { Param::ClipAuto, 0 }, { Param::ClipThreshold, 0 } }), cut, cut, fs);
        CHECK (above.left == cut);
    }
    SECTION ("a longer look-ahead costs latency and never quality")
    {
        int last = 0;
        for (int length = 0; length < 3; ++length)
        {
            const auto out = render (with ({ { Param::ClipOn, 1 }, { Param::ClipLookahead, length } }), cut, cut, fs);
            CHECK (out.latency > last);
            last = out.latency;
            CHECK (clippedSnr (clean, out.left, cut, level) > before + 7.0);
        }
        CHECK (last <= 640);
    }
    SECTION ("the block size does not matter")
    {
        const auto a = render (with ({ { Param::ClipOn, 1 } }), cut, cut, fs, 512), b = render (with ({ { Param::ClipOn, 1 } }), cut, cut, fs, 37);
        CHECK (snrDb (a.left, b.left, 0, n) > 100.0);
    }
}

TEST_CASE ("De-Clip processes without allocating, also when the method changes", "[declip]")
{
    const double fs = 48000.0;
    const int n = 512;
    const auto cut = clip (voice (n * 40, fs), 0.06f);
    zygote::repair::RepairEngine e;
    e.setParameters (with ({ { Param::ClipOn, 1 } }));
    e.prepare (fs, n);
    std::array<ParamSet, 6> sets;
    for (int m = 0; m < 4; ++m)
        sets[(size_t) m] = with ({ { Param::ClipOn, 1 }, { Param::ClipMethod, m } });
    sets[4] = with ({ { Param::ClipOn, 1 }, { Param::ClipMethod, 2 }, { Param::ClipLookahead, 2 } });
    sets[5] = with ({ { Param::ClipOn, 1 }, { Param::ClipMethod, 3 }, { Param::ClipLookahead, 0 } });
    std::vector<float> l ((size_t) n), r ((size_t) n);
    std::size_t made = 0;
    for (const auto& s : sets)
    {
        const ScopedAllocationCounter counter;
        e.setParameters (s);
        for (int b = 0; b < 40; ++b)
        {
            std::copy (cut.begin() + b * n, cut.begin() + (b + 1) * n, l.begin());
            std::copy (cut.begin() + b * n, cut.begin() + (b + 1) * n, r.begin());
            float* io[2] = { l.data(), r.data() };
            e.process (io, 2, nullptr, n);
        }
        made += counter.allocations();
    }
    CHECK (made == 0);
}

TEST_CASE ("Rounded peaks: a saturation is undone from the levels alone, a clean voice stays", "[declip][rounded]")
{
    const double fs = 48000.0;
    const int n = (int) (14.0 * fs), from = (int) (5.0 * fs);
    const auto clean = voice (n, fs);
    const auto settings = with ({ { Param::ClipOn, 1 }, { Param::ClipShape, 1 } });
    float top = 0.0f;
    for (const float v : clean)
        top = std::max (top, std::abs (v));
    for (const double drive : { 6.0, 10.0 })
    {
        const float height = top * (float) std::pow (10.0, -drive / 20.0);
        auto bent = clean;
        for (auto& v : bent)
            v = height * std::tanh (v / height);
        const auto y = render (settings, bent, bent, fs);
        CHECK (y.latency == 0);
        // The level of the whole is free: the best common gain is taken out of both.
        const auto distance = [&] (const std::vector<float>& a) {
            double xy = 0.0, yy = 0.0;
            for (int i = from; i < n; ++i)
            {
                xy += (double) a[(size_t) i] * clean[(size_t) i];
                yy += (double) a[(size_t) i] * a[(size_t) i];
            }
            auto scaled = a;
            for (auto& v : scaled)
                v = (float) (v * xy / yy);
            return snrDb (clean, scaled, from, n);
        };
        INFO ("drive " << drive << " dB: " << distance (bent) << " dB before, " << distance (y.left) << " dB after");
        CHECK (distance (y.left) > distance (bent) + 5.0);
    }
    // Zeros, a single click and silence give the statistics nothing to work with.
    std::vector<float> odd ((size_t) n, 0.0f);
    odd[1000] = 0.9f;
    const auto y = render (settings, odd, odd, fs);
    CHECK (y.left == odd);
}

namespace
{
/** What a converter to a lower rate or an encoder leaves: nothing above `hz`. Linear phase, no delay. */
std::vector<float> lowPassed (const std::vector<float>& x, double hz, double fs)
{
    const int half = 400;
    std::vector<double> h ((size_t) half + 1);
    double sum = 0.0;
    for (int i = 0; i <= half; ++i)
    {
        const double w = 0.42 + 0.5 * std::cos (3.14159265358979 * i / (half + 1)) + 0.08 * std::cos (6.28318530717959 * i / (half + 1));
        h[(size_t) i] = w * (i == 0 ? 2.0 * hz / fs : std::sin (6.28318530717959 * hz * i / fs) / (3.14159265358979 * i));
        sum += (i == 0 ? 1.0 : 2.0) * h[(size_t) i];
    }
    std::vector<float> y (x.size());
    for (int i = 0; i < (int) x.size(); ++i)
    {
        double v = h[0] * x[(size_t) i];
        for (int k = 1; k <= half; ++k)
            v += h[(size_t) k] * ((i >= k ? x[(size_t) (i - k)] : 0.0f) + (i + k < (int) x.size() ? x[(size_t) (i + k)] : 0.0f));
        y[(size_t) i] = (float) (v / sum);
    }
    return y;
}
} // namespace

TEST_CASE ("De-Clip finds a level that a later filter has blurred", "[declip][blurred]")
{
    // Nearly every clipped file in the world was resampled or encoded afterwards. No two samples of a plateau are equal then, and
    // a search for flat tops finds nothing.
    const double fs = 48000.0;
    const int n = (int) (6.0 * fs), from = (int) (2.0 * fs);
    const auto clean = voice (n, fs);
    float peak = 0.0f;
    for (const float v : clean)
        peak = std::max (peak, std::abs (v));
    auto cut = clean;
    for (auto& v : cut)
        v = std::clamp (v, -0.35f * peak, 0.35f * peak);
    for (const double hz : { 16000.0, 11000.0, 7800.0 })
    {
        const auto x = lowPassed (cut, hz, fs), wanted = lowPassed (clean, hz, fs);
        const auto out = render (with ({ { Param::ClipOn, 1 } }), x, x, fs);
        const double before = snrDb (wanted, x, from, n), after = snrDb (wanted, out.left, from, n);
        INFO ("ends at " << hz << " Hz: " << before << " dB clipped, " << after << " dB repaired");
        CHECK (after > before + 2.5);
    }
    // The same voice without clipping, whole or filtered, passes bit for bit; a steady tone as well.
    for (const auto& x : { clean, lowPassed (clean, 7800.0, fs), sine (n, 220.0, fs, 0.3f) })
        CHECK (render (with ({ { Param::ClipOn, 1 } }), x, x, fs).left == x);
}

TEST_CASE ("The shared analysis knows where a recording ends", "[analysis][bandwidth]")
{
    const double fs = 48000.0;
    const int n = (int) (4.0 * fs);
    auto x = voice (n, fs);
    const auto room = gaussian (n, 3, 0.03f); // the test voice itself has no highs
    for (int i = 0; i < n; ++i)
        x[(size_t) i] += room[(size_t) i];
    const auto edge = [&] (const std::vector<float>& y) {
        zygote::repair::VoiceAnalyzer a;
        a.prepare (fs);
        a.process (y.data(), nullptr, n);
        return a.bandwidth();
    };
    CHECK (edge (x) == 0.0f);
    for (const double hz : { 16000.0, 11000.0, 7800.0, 3800.0 })
    {
        const float found = edge (lowPassed (x, hz, fs));
        INFO ("ends at " << hz << " Hz, found " << found);
        CHECK (found > 0.8 * hz);
        CHECK (found < 1.15 * hz);
    }
}
