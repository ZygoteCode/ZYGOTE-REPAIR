#include "DSP/Analysis/VoiceAnalyzer.h"
#include "DSP/Core/Ar.h"
#include "DSP/Core/FastMath.h"
#include "DSP/Core/Stft.h"
#include "DSP/Engine/Parameters.h"
#include "DSP/Spectral/LsaGain.h"
#include "Support/Signals.h"

#include "DSP/Core/SlidingQuantile.h"

#include <catch2/catch_test_macros.hpp>

#include <complex>
#include <set>
#include <string>

using namespace zygote::repair;
using namespace zygote::test;

TEST_CASE ("Real FFT equals the discrete Fourier transform and inverts exactly", "[core][fft]")
{
    for (const int n : { 32, 64, 128, 256, 1024, 2048, 4096, 48, 60, 480, 900, 960, 1920, 3840 })
    {
        INFO ("size " << n);
        RealFft fft;
        fft.prepare (n);
        const auto x = noise (n, 7u + (std::uint32_t) n, 0.8f);
        std::vector<float> re ((size_t) n / 2 + 1), im ((size_t) n / 2 + 1), y ((size_t) n);
        fft.forward (x.data(), re.data(), im.data());
        double worst = 0.0;
        for (const int k : { 0, 1, 2, 3, 5, n / 8 + 1, n / 5, n / 4, n / 3, n / 2 - 2, n / 2 - 1, n / 2 })
        {
            std::complex<double> s;
            for (int i = 0; i < n; ++i)
                s += (double) x[(size_t) i] * std::polar (1.0, -kTwoPi * (double) k * i / n);
            worst = std::max (worst, std::abs (s - std::complex<double> (re[(size_t) k], im[(size_t) k])));
        }
        CHECK (worst < 2.0e-4 * std::sqrt ((double) n));
        fft.inverse (re.data(), im.data(), y.data());
        double error = 0.0;
        for (int i = 0; i < n; ++i)
            error = std::max (error, (double) std::abs (x[(size_t) i] - y[(size_t) i]));
        CHECK (error < 2.0e-6);
    }
}

TEST_CASE ("Short-time transform reconstructs perfectly at its declared latency", "[core][stft]")
{
    struct Case
    {
        int size, hop, half;
    };
    for (const auto c : { Case { 1024, 256, 0 }, Case { 2048, 256, 0 }, Case { 1024, 64, 128 }, Case { 1024, 128, 128 }, Case { 2048, 128, 256 }, Case { 960, 240, 0 }, Case { 960, 60, 120 }, Case { 1920, 480, 0 },
                          Case { 1920, 120, 240 } })
    {
        StftWindow w;
        w.design (c.size, c.hop, c.half);
        CHECK (w.latency == (c.half > 0 ? 2 * c.half : c.size));
        RealFft fft;
        fft.prepare (c.size);
        StftBank bank;
        bank.prepare (c.size, 1, 1);
        bank.configure (w, fft);
        const int n = 16000;
        const auto x = noise (n, 3u, 0.5f);
        std::vector<float> y ((size_t) n);
        for (int at = 0, block = 1; at < n; at += block, block = block % 700 + 37)
        {
            const int m = std::min (block, n - at);
            const float* in[1] = { x.data() + at };
            float* out[1] = { y.data() + at };
            bank.process (in, out, m, 1, 1, [&] (int) {
                bank.outRe[0] = bank.inRe[0];
                bank.outIm[0] = bank.inIm[0];
            });
        }
        double error = 0.0;
        for (int i = c.size + w.latency; i < n; ++i)
            error = std::max (error, (double) std::abs (y[(size_t) i] - x[(size_t) (i - w.latency)]));
        CHECK (error < 3.0e-6);
    }
}

TEST_CASE ("The common transform is as long at every sample rate as the networks learned it", "[core][stft]")
{
    for (const auto& [rate, size, before] : { std::array { 44100, 960, 1024 }, std::array { 48000, 1024, 1024 }, std::array { 88200, 1920, 2048 }, std::array { 96000, 2048, 2048 },
                                              std::array { 176400, 3840, 4096 }, std::array { 192000, 4096, 4096 } })
    {
        INFO (rate << " Hz");
        CHECK (transformSize (rate) == size);
        CHECK (transformSize (rate, true) == before); // sessions of version 0.1
        CHECK (std::abs (size * 48000.0 / (1024.0 * rate) - 1.0) < 0.021);
    }
}

TEST_CASE ("Fast math stays within its documented error", "[core][math]")
{
    double worstLog = 0.0, worstExp = 0.0;
    for (int i = 0; i < 20000; ++i)
    {
        const float x = std::pow (10.0f, -12.0f + 18.0f * (float) i / 20000.0f);
        worstLog = std::max (worstLog, (double) std::abs (fastLog2 (x) - std::log2 (x)));
        const float e = -40.0f + 80.0f * (float) i / 20000.0f;
        worstExp = std::max (worstExp, (double) std::abs (fastExp2 (e) / std::exp2 (e) - 1.0f));
    }
    CHECK (worstLog < 1.5e-4);
    CHECK (worstExp < 2.0e-4);
}

TEST_CASE ("Log-spectral amplitude table equals the exponential integral formula", "[core][lsa]")
{
    CHECK (std::abs (LsaTable::expIntegral (1.0) - 0.219383934395520) < 1.0e-9);
    CHECK (std::abs (LsaTable::expIntegral (0.1) - 1.822923958419391) < 1.0e-9);
    CHECK (std::abs (LsaTable::expIntegral (5.0) - 0.001148295591275) < 1.0e-9);
    const auto& t = LsaTable::instance();
    for (double v = 1.0e-3; v < 20.0; v *= 1.31)
    {
        const double exact = std::exp (0.5 * LsaTable::expIntegral (v));
        CHECK (std::abs (t.factor ((float) v) / exact - 1.0) < 2.0e-3);
    }
}

TEST_CASE ("Autoregressive model recovers its own coefficients and bridges a gap", "[core][ar]")
{
    // Two resonances driven by noise.
    const int n = 8192;
    const auto e = gaussian (n, 5u, 0.01f);
    std::vector<float> x ((size_t) n, 0.0f);
    const double r1 = 0.985, r2 = 0.95, w1 = 0.12, w2 = 0.6;
    const double a1[3] = { 1.0, -2 * r1 * std::cos (w1), r1 * r1 }, a2[3] = { 1.0, -2 * r2 * std::cos (w2), r2 * r2 };
    double a[5] = {};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            a[i + j] += a1[i] * a2[j];
    for (int i = 4; i < n; ++i)
    {
        double s = e[(size_t) i];
        for (int j = 1; j <= 4; ++j)
            s -= a[j] * x[(size_t) (i - j)];
        x[(size_t) i] = (float) s;
    }
    ArModel m;
    m.prepare (64, n, 256);
    REQUIRE (m.estimate (x.data() + 1000, 4096, 4));
    for (int j = 0; j <= 4; ++j)
        CHECK (std::abs (m.coefficients()[j] - a[j]) < 0.06);

    // Interpolation of 40 samples: far better than a straight line.
    const int at = 4000, gap = 40;
    std::vector<double> y ((size_t) gap);
    REQUIRE (m.estimate (x.data() + 2500, 1500, 32));
    auto damaged = x;
    for (int i = 0; i < gap; ++i)
        damaged[(size_t) (at + i)] = 0.0f;
    REQUIRE (m.interpolate (damaged.data() + at, gap, y.data()));
    double error = 0.0, line = 0.0, energy = 0.0;
    for (int i = 0; i < gap; ++i)
    {
        const double t = (i + 1.0) / (gap + 1.0), l = x[(size_t) at - 1] * (1 - t) + x[(size_t) (at + gap)] * t;
        error += std::pow (y[(size_t) i] - x[(size_t) (at + i)], 2.0);
        line += std::pow (l - x[(size_t) (at + i)], 2.0);
        energy += std::pow ((double) x[(size_t) (at + i)], 2.0);
    }
    // The excitation inside the gap is unknowable, so part of the energy cannot be recovered.
    CHECK (error < 0.6 * line);
    CHECK (error < 0.6 * energy);

    // A sum of sines is predictable: the gap is bridged almost exactly.
    std::vector<float> tone ((size_t) n);
    for (int i = 0; i < n; ++i)
        tone[(size_t) i] = (float) (0.3 * std::sin (0.031 * i) + 0.2 * std::sin (0.093 * i + 1.0) + 0.1 * std::sin (0.41 * i + 2.0)) + 0.0002f * e[(size_t) i];
    REQUIRE (m.estimate (tone.data() + 2000, 4000, 40));
    damaged = tone;
    for (int i = 0; i < gap; ++i)
        damaged[(size_t) (at + i)] = 0.0f;
    REQUIRE (m.interpolate (damaged.data() + at, gap, y.data()));
    error = energy = 0.0;
    for (int i = 0; i < gap; ++i)
    {
        error += std::pow (y[(size_t) i] - tone[(size_t) (at + i)], 2.0);
        energy += std::pow ((double) tone[(size_t) (at + i)], 2.0);
    }
    CHECK (error < 1.0e-3 * energy);
}

TEST_CASE ("Parameter table is consistent", "[core][parameters]")
{
    std::set<std::string> ids;
    for (int i = 0; i < kNumParams; ++i)
    {
        const auto& p = paramInfo ((Param) i);
        INFO (p.id);
        CHECK (ids.insert (p.id).second);
        CHECK (p.maximum > p.minimum);
        CHECK (p.defaultValue >= p.minimum);
        CHECK (p.defaultValue <= p.maximum);
        CHECK (findParam (p.id) == (Param) i);
        if (p.mid != 0.0f)
        {
            CHECK (p.mid > p.minimum);
            CHECK (p.mid < p.maximum);
        }
    }
    CHECK (findParam ("nothing") == Param::Count);
    for (int m = 0; m < kNumModules; ++m)
        CHECK (std::string (paramInfo (commonParam ((ModuleId) m, Common::Order)).name) == "Order");
}

TEST_CASE ("A recording begins with the first sound that is none of the faint ones in front of it", "[core][beginning]")
{
    // Frames of white noise at a level, one stretch after the other; in which frame the recording begins, -1 if it was there from the start.
    const auto beginsAt = [] (std::initializer_list<std::pair<int, double>> stretches) {
        Beginning b;
        int t = 0;
        for (const auto& [frames, dB] : stretches)
            for (int i = 0; i < frames; ++i, ++t)
                if (b.push (dB < -500.0 ? 0.0f : (float) std::pow (10.0, dB / 10.0)))
                    return t;
        return -1;
    };
    CHECK (beginsAt ({ { 200, -96.0 }, { 50, -30.0 } }) == 200);                    // the dither of a silent track
    CHECK (beginsAt ({ { 200, -85.0 }, { 50, -30.0 } }) == 200);                    // the model of a preamplifier
    CHECK (beginsAt ({ { 100, -109.0 }, { 200, -85.0 }, { 50, -30.0 } }) == 300);   // silence, then that model: it is as little a recording as before
    CHECK (beginsAt ({ { 100, -1000.0 }, { 200, -85.0 }, { 50, -30.0 } }) == 300);
    CHECK (beginsAt ({ { 200, -60.0 }, { 50, -20.0 } }) == -1);                     // a quiet room belongs to it
    CHECK (beginsAt ({ { 100, -1000.0 }, { 50, -30.0 } }) == -1);                   // of digital zero nothing was learned
    CHECK (beginsAt ({ { 200, -96.0 }, { 50, -30.0 }, { 400, -96.0 }, { 50, -30.0 } }) == 200); // and only once
}

TEST_CASE ("Sliding quantile equals the sorted window", "[core]")
{
    constexpr int series = 5, window = 64;
    zygote::repair::SlidingQuantile q;
    q.prepare (series, window, -8.0f, 8.0f);
    const auto x = gaussian (series * 600, 3, 2.0f);
    for (int t = 0; t < 600; ++t)
    {
        q.push (x.data() + t * series, series, 50, 0.1f);
        if (t % 37 != 0 && t != 599)
            continue;
        for (int s = 0; s < series; ++s)
        {
            std::vector<float> v;
            for (int j = std::max (0, t - 49); j <= t; ++j)
                v.push_back (x[(size_t) (j * series + s)]);
            std::sort (v.begin(), v.end());
            // Between the neighbours of the exact place, to one level.
            const int place = (int) (0.1f * (float) v.size());
            INFO ("value " << t << ", series " << s);
            CHECK (q.get (s) > v[(size_t) std::max (0, place - 1)] - 0.13f);
            CHECK (q.get (s) < v[(size_t) std::min ((int) v.size() - 1, place + 1)] + 0.13f);
        }
    }
    CHECK (q.size() == 50);
}
