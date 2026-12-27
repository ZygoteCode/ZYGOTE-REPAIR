#include "Support/AllocationCounter.h"
#include "Support/EngineHelpers.h"
#include "Support/Signals.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <numeric>
#include <string>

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

namespace
{
/** What is left of the hum, or was added, against the hum itself: dB for every quarter of a second. */
std::vector<double> remains (const std::vector<float>& clean, const std::vector<float>& noisy, const std::vector<float>& out, double fs)
{
    std::vector<double> v;
    const int piece = (int) (0.25 * fs);
    for (int a = 0; a + piece <= (int) clean.size(); a += piece)
    {
        double left = 1.0e-20, hum = 1.0e-20;
        for (int i = a; i < a + piece; ++i)
        {
            left += std::pow ((double) out[(size_t) i] - clean[(size_t) i], 2.0);
            hum += std::pow ((double) noisy[(size_t) i] - clean[(size_t) i], 2.0);
        }
        v.push_back (10.0 * std::log10 (left / hum));
    }
    return v;
}
}

TEST_CASE ("De-Hum finds a hum under a voice that speaks from the first sample on, and never makes it worse", "[dehum][start]")
{
    // Nowhere stands the hum alone for a quarter of a second. Until 0.2.1 it was found after two to four seconds, and the first readings took the voice for a part of it.
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
        for (const double hz : { 49.95, 60.06 })
            for (const int mode : { 0, hz < 55.0 ? 1 : 2 })
            {
                const int n = (int) (5.0 * fs);
                const auto clean = voice (n, fs, 117.0);
                auto noisy = hum (n, hz, fs, 0.012f);
                for (size_t i = 0; i < noisy.size(); ++i)
                    noisy[i] += clean[i];
                const auto out = render (with ({ { Param::HumOn, 1 }, { Param::HumMode, mode } }), noisy, noisy, fs);
                const auto left = remains (clean, noisy, out.left, fs);
                std::string text;
                for (const double v : left)
                    text += " " + std::to_string ((int) std::lround (v));
                INFO (fs << " Hz, hum " << hz << " Hz, mode " << mode << ":" << text);
                CHECK (*std::max_element (left.begin(), left.end()) < 1.0);
                CHECK (*std::max_element (left.begin() + 6, left.end()) < -12.0); // from 1.5 s on
                CHECK (*std::max_element (left.begin() + 12, left.end()) < -20.0);
            }
}

TEST_CASE ("De-Hum knows a hum that stands still the better the longer it lasts, and follows one that changes", "[dehum]")
{
    const double fs = 48000.0;
    const int n = (int) (16.0 * fs), change = (int) (9.0 * fs);
    auto clean = voice (n, fs, 117.0);
    const auto hiss = gaussian (n, 71, 0.01f); // the synthetic voice has gaps of complete silence; no recording has
    for (size_t i = 0; i < clean.size(); ++i)
        clean[i] += hiss[i];
    auto noisy = hum (n, 49.97, fs, 0.01f);
    for (int i = 0; i < n; ++i)
        noisy[(size_t) i] = (i < change ? 1.0f : 2.0f) * noisy[(size_t) i] + clean[(size_t) i];
    const auto run = [&] (int version) {
        const auto out = render (with ({ { Param::HumOn, 1 }, { Param::Networks, version } }), noisy, noisy, fs);
        return remains (clean, noisy, out.left, fs);
    };
    const auto today = run (0), before = run (2);
    const auto mean = [] (const std::vector<double>& v, double a, double b) { return std::accumulate (v.begin() + (int) (4 * a), v.begin() + (int) (4 * b), 0.0) / (4.0 * (b - a)); };
    INFO ("steady, 6 to 9 s: " << mean (today, 6, 9) << " dB, version 0.2 " << mean (before, 6, 9) << "; two seconds after it has become twice as loud: " << mean (today, 11, 12) << ", version 0.2 " << mean (before, 11, 12));
    CHECK (mean (today, 6, 9) < mean (before, 6, 9) - 3.0);
    CHECK (mean (today, 11, 12) < -18.0);
}

TEST_CASE ("De-Hum leaves sung notes near a multiple of the mains frequency alone from the first moment on", "[dehum][start]")
{
    const double fs = 48000.0;
    const int n = (int) (6.0 * fs);
    for (const double f0 : { 100.0, 150.2, 200.0, 249.8, 300.3 })
    {
        // Held as singers hold without vibrato: a quarter of a semitone up and down in a few seconds, a little trembling, and a level that breathes.
        std::vector<float> note ((size_t) n);
        double phase = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs;
            phase += zygote::repair::kTwoPi * f0 * (1.0 + 0.006 * std::sin (zygote::repair::kTwoPi * 5.4 * t) + 0.007 * std::sin (zygote::repair::kTwoPi * 0.4 * t)) / fs;
            double v = 0.0;
            for (int h = 1; h * f0 < 5000.0; ++h)
                v += std::sin (h * phase + h) / h;
            note[(size_t) i] = (float) (0.08 * (1.0 + 0.2 * std::sin (zygote::repair::kTwoPi * 0.6 * t)) * v);
        }
        const auto out = render (with ({ { Param::HumOn, 1 } }), note, note, fs), old = render (with ({ { Param::HumOn, 1 }, { Param::Networks, 2 } }), note, note, fs);
        INFO (f0 << " Hz: changed by " << -snrDb (note, out.left, 0, n) << " dB, in version 0.2 by " << -snrDb (note, old.left, 0, n));
        CHECK (snrDb (note, out.left, 0, n) > 40.0);
    }
}

TEST_CASE ("De-Hum knows the ripple of a rectifier, which has every second line only", "[dehum][start]")
{
    for (const double fs : { 48000.0, 44100.0 })
        for (const double hz : { 100.04, 119.95 })
        {
            const int n = (int) (6.0 * fs);
            const auto clean = voice (n, fs, 141.0);
            auto noisy = hum (n, hz, fs, 0.012f);
            for (size_t i = 0; i < noisy.size(); ++i)
                noisy[i] += clean[i];
            const auto now = render (with ({ { Param::HumOn, 1 } }), noisy, noisy, fs), before = render (with ({ { Param::HumOn, 1 }, { Param::Networks, 2 } }), noisy, noisy, fs);
            const auto a = remains (clean, noisy, now.left, fs), b = remains (clean, noisy, before.left, fs);
            std::string text;
            for (size_t i = 0; i < a.size(); ++i)
                text += " " + std::to_string ((int) std::lround (a[i])) + "/" + std::to_string ((int) std::lround (b[i]));
            INFO (fs << " Hz, ripple " << hz << " Hz, now/version 0.2 per quarter of a second:" << text);
            CHECK (*std::max_element (a.begin() + 10, a.end()) < -15.0);
            CHECK (std::accumulate (a.begin(), a.end(), 0.0) < std::accumulate (b.begin(), b.end(), 0.0) + 12.0); // no later than before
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
