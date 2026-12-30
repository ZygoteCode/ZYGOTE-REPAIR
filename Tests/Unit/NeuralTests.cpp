#include "DSP/Core/Kernels.h"
#include "DSP/Neural/Features.h"
#include "DSP/Neural/Network.h"
#include "DSP/Neural/NeuralStage.h"
#include "Support/AllocationCounter.h"
#include "Support/EngineHelpers.h"
#include "Support/Networks.h"
#include "Support/Signals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <numeric>
#include <sstream>

using namespace zygote::repair;
using namespace zygote::test;

TEST_CASE ("Wide and plain vector kernels agree", "[kernels]")
{
    const auto& a = plainKernels();
    const auto& b = kernels();
    INFO ("this processor: " << b.name);
    for (const int n : { 1, 3, 7, 8, 15, 24, 40, 129 })
    {
        const auto x = gaussian (n, 1, 1.0f), y = gaussian (n, 2, 1.0f);
        CHECK (std::abs (a.dot (x.data(), y.data(), n) - b.dot (x.data(), y.data(), n)) < 1.0e-4f);

        const int rows = 13, stride = (n + 7) & ~7;
        const auto w = gaussian (rows * stride, 3, 1.0f);
        std::vector<float> p ((size_t) rows), q ((size_t) rows);
        a.multiply (w.data(), rows, n, stride, x.data(), p.data());
        b.multiply (w.data(), rows, n, stride, x.data(), q.data());
        for (int r = 0; r < rows; ++r)
            CHECK (std::abs (p[(size_t) r] - q[(size_t) r]) < 1.0e-4f);

        // Weights of one byte: both sets give the same bits, and the product they stand for.
        const int wide = (n + 15) & ~15;
        std::vector<std::int8_t> bytes ((size_t) (rows * wide), 0);
        std::vector<float> scale ((size_t) rows);
        const auto z = gaussian (rows * n, 9, 40.0f);
        for (int r = 0; r < rows; ++r)
        {
            scale[(size_t) r] = 0.001f * (float) (r + 1);
            for (int c = 0; c < n; ++c)
                bytes[(size_t) (r * wide + c)] = (std::int8_t) std::clamp (z[(size_t) (r * n + c)], -127.0f, 127.0f);
        }
        a.multiplyBytes (bytes.data(), scale.data(), rows, n, wide, x.data(), p.data());
        b.multiplyBytes (bytes.data(), scale.data(), rows, n, wide, x.data(), q.data());
        for (int r = 0; r < rows; ++r)
        {
            double want = 0.0;
            for (int c = 0; c < n; ++c)
                want += (double) bytes[(size_t) (r * wide + c)] * scale[(size_t) r] * x[(size_t) c];
            CHECK (p[(size_t) r] == q[(size_t) r]);
            CHECK (std::abs (p[(size_t) r] - want) < 1.0e-3);
        }

        auto t = gaussian (n, 4, 3.0f), u = t, s = t, v = t;
        a.tanh (t.data(), n);
        b.tanh (u.data(), n);
        a.sigmoid (s.data(), n);
        b.sigmoid (v.data(), n);
        const auto in = gaussian (n, 4, 3.0f);
        for (int i = 0; i < n; ++i)
        {
            const auto k = (size_t) i;
            CHECK (std::abs (t[k] - std::tanh (in[k])) < 1.0e-6f);
            CHECK (std::abs (u[k] - std::tanh (in[k])) < 1.0e-6f);
            CHECK (std::abs (s[k] - 1.0f / (1.0f + std::exp (-in[k]))) < 1.0e-6f);
            CHECK (std::abs (v[k] - 1.0f / (1.0f + std::exp (-in[k]))) < 1.0e-6f);
        }
    }
    // Layers shared by several vectors, and their transposed form.
    for (const int parts : { 8, 24, 32, 40 })
        for (const int width : { 2, 8, 96 })
        {
            const auto x = gaussian (width * parts, 31, 3.0f), scale = gaussian (width, 32, 1.0f), shift = gaussian (width, 33, 1.0f);
            std::vector<float> p (x.size()), q (x.size());
            a.normalise (x.data(), scale.data(), shift.data(), width, parts, p.data());
            b.normalise (x.data(), scale.data(), shift.data(), width, parts, q.data());
            for (int i = 0; i < parts; ++i)
            {
                double mean = 0.0, power = 0.0;
                for (int c = 0; c < width; ++c)
                    mean += x[(size_t) (c * parts + i)] / (double) width;
                for (int c = 0; c < width; ++c)
                    power += std::pow (x[(size_t) (c * parts + i)] - mean, 2.0) / width;
                for (int c = 0; c < width; ++c)
                {
                    const auto k = (size_t) (c * parts + i);
                    const double want = (x[k] - mean) / std::sqrt (power + 1.0e-5) * scale[(size_t) c] + shift[(size_t) c];
                    REQUIRE (std::abs (p[k] - want) < 1.0e-4);
                    REQUIRE (std::abs (q[k] - want) < 1.0e-4);
                }
            }
        }
    for (const int parts : { 8, 24, 32, 40 })
        for (const int rows : { 1, 6, 15, 96 })
        {
            const int cols = 24, tall = rows == 15 ? 144 : 24 * ((rows + 23) / 24);
            const auto w = gaussian (tall * cols, 21, 1.0f), x = gaussian (cols * parts, 22, 1.0f), off = gaussian (tall, 23, 1.0f);
            std::vector<float> p ((size_t) (rows * parts)), q (p.size());
            a.spread (w.data(), off.data(), rows, cols, parts, x.data(), p.data());
            b.spread (w.data(), off.data(), rows, cols, parts, x.data(), q.data());
            for (int r = 0; r < rows; ++r)
                for (int i = 0; i < parts; ++i)
                {
                    double want = off[(size_t) r];
                    for (int c = 0; c < cols; ++c)
                        want += (double) w[(size_t) (r * cols + c)] * x[(size_t) (c * parts + i)];
                    REQUIRE (std::abs (p[(size_t) (r * parts + i)] - want) < 1.0e-4);
                    REQUIRE (std::abs (q[(size_t) (r * parts + i)] - want) < 1.0e-4);
                }
            auto u = off, v = off;
            a.columns (w.data(), tall, cols, x.data(), u.data());
            b.columns (w.data(), tall, cols, x.data(), v.data());
            for (int r = 0; r < tall; ++r)
            {
                double want = off[(size_t) r];
                for (int c = 0; c < cols; ++c)
                    want += (double) w[(size_t) (c * tall + r)] * x[(size_t) c];
                REQUIRE (std::abs (u[(size_t) r] - want) < 1.0e-4);
                REQUIRE (std::abs (v[(size_t) r] - want) < 1.0e-4);
            }
            std::vector<float> t ((size_t) (cols * parts)), back (t.size());
            for (const auto* k : { &a, &b })
            {
                k->transpose (x.data(), cols, parts, t.data());
                k->transpose (t.data(), parts, cols, back.data());
                CHECK (back == x);
                CHECK (t[(size_t) (3 * cols + 5)] == x[(size_t) (5 * parts + 3)]);
            }
            auto h1 = gaussian (cols * parts, 24, 1.0f), h2 = h1;
            const auto z = gaussian (cols * parts, 25, 0.3f);
            a.blend (z.data(), x.data(), h1.data(), cols * parts - 3);
            b.blend (z.data(), x.data(), h2.data(), cols * parts - 3);
            for (size_t i = 0; i < h1.size(); ++i)
                REQUIRE (std::abs (h1[i] - h2[i]) < 1.0e-5f);
        }
    for (const int n : { 1, 2, 8, 14, 24 })
    {
        const auto size = (size_t) (n * (n + 1) / 2);
        const auto x = gaussian (n, 5, 1.0f), y = gaussian (n, 6, 1.0f);
        // One value too many: nothing beyond the triangle may be touched.
        auto r1 = gaussian ((int) size + 1, 7, 1.0f), i1 = gaussian ((int) size + 1, 8, 1.0f), r2 = r1, i2 = i1;
        a.accumulate (r1.data(), i1.data(), x.data(), y.data(), 0.9f, 0.3f, n);
        b.accumulate (r2.data(), i2.data(), x.data(), y.data(), 0.9f, 0.3f, n);
        for (size_t k = 0; k <= size; ++k)
        {
            CHECK (std::abs (r1[k] - r2[k]) < 1.0e-5f);
            CHECK (std::abs (i1[k] - i2[k]) < 1.0e-5f);
        }
        CHECK (r1[size] == r2[size]);
        // Diagonal: k M + g |x|^2, imaginary part k M.
        const auto old = gaussian ((int) size + 1, 7, 1.0f);
        CHECK (std::abs (r1[0] - (0.9f * old[0] + 0.3f * (x[0] * x[0] + y[0] * y[0]))) < 1.0e-5f);
    }
}

namespace
{
std::string environment (const char* name)
{
#ifdef _MSC_VER
    char* value = nullptr;
    std::size_t size = 0;
    if (_dupenv_s (&value, &size, name) != 0 || value == nullptr)
        return {};
    const std::string s (value);
    std::free (value);
    return s;
#else
    const char* value = std::getenv (name);
    return value != nullptr ? value : "";
#endif
}
} // namespace

/** ZYREPAIR_NETWORKS=a.zrn;b.zrn: loads the files and says how long a frame takes. */
TEST_CASE ("How long a frame of a network takes", "[.speed]")
{
    std::stringstream names (environment ("ZYREPAIR_NETWORKS"));
    REQUIRE_FALSE (names.str().empty());
    std::string name;
    while (std::getline (names, name, ';'))
    {
        std::ifstream f (name, std::ios::binary);
        const std::vector<char> data { std::istreambuf_iterator<char> (f), std::istreambuf_iterator<char>() };
        std::string why;
        const auto m = NetworkModel::load (data.data(), data.size(), why);
        INFO (name << ": " << why);
        REQUIRE (m != nullptr);
        NetworkState s;
        s.prepare (m);
        const auto x = gaussian (NetworkModel::kFeatures * 64, 1, 0.5f), low = gaussian (std::max (1, m->lowChannels()) * NetworkModel::kLow * 64, 2, 1.0f);
        std::vector<double> times;
        for (int i = 0; i < 1500; ++i)
        {
            const auto t = std::chrono::steady_clock::now();
            s.run (x.data() + (i % 64) * NetworkModel::kFeatures, low.data() + (i % 64) * m->lowChannels() * NetworkModel::kLow);
            times.push_back (std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t).count());
        }
        const double mean = std::accumulate (times.begin(), times.end(), 0.0) / (double) times.size(); // some frames complete a step, others only wait for it
        std::sort (times.begin(), times.end());
        std::printf ("%s: %d weights, %.0f us per frame in the mean = %.1f %% of a core, %.0f in the slowest hundredth\n", name.c_str(), m->parameters, mean, mean / 53.333, times[1485]);
    }
}

TEST_CASE ("Damaged or foreign network files are refused with a reason", "[neural]")
{
    std::string why;
    CHECK (NetworkModel::load (nullptr, 0, why) == nullptr);
    CHECK_FALSE (why.empty());
    std::vector<unsigned char> junk (4000);
    for (size_t i = 0; i < junk.size(); ++i)
        junk[i] = (unsigned char) (i * 37 + 11);
    CHECK (NetworkModel::load (junk.data(), junk.size(), why) == nullptr);
    // A correct hash does not make it a network.
    std::uint64_t hash = 14695981039346656037ull;
    for (size_t i = 0; i + 8 < junk.size(); ++i)
        hash = (hash ^ junk[i]) * 1099511628211ull;
    std::memcpy (junk.data() + junk.size() - 8, &hash, 8);
    CHECK (NetworkModel::load (junk.data(), junk.size(), why) == nullptr);
    CHECK (why == "not a network of this plug-in");
}

TEST_CASE ("Network features: level does not matter, layouts agree, no allocation", "[neural]")
{
    const auto layoutOf = [] (int size, int hop) {
        SpectralLayout l;
        l.size = size;
        l.hop = hop;
        l.bins = size / 2 + 1;
        return l;
    };
    const auto frames = [] (NetworkFeatures& f, const SpectralLayout& l, float gain) {
        RealFft fft;
        fft.prepare (l.size);
        const int n = 48000 * 2;
        auto x = voice (n, 48000.0);
        const auto hiss = gaussian (n, 3, 0.003f);
        std::vector<float> w ((size_t) l.size), re ((size_t) l.bins), im ((size_t) l.bins), last;
        const ScopedAllocationCounter counter;
        for (int at = 0; at + l.size <= n; at += l.hop)
        {
            for (int i = 0; i < l.size; ++i)
                w[(size_t) i] = gain * (x[(size_t) (at + i)] + hiss[(size_t) (at + i)]) * (float) std::sin (3.14159265358979 * (i + 0.5) / l.size);
            fft.forward (w.data(), re.data(), im.data());
            (void) f.push (re.data(), im.data());
        }
        CHECK (counter.allocations() == 0);
        std::vector<float> all (f.get(), f.get() + NetworkFeatures::kCount);
        all.insert (all.end(), f.low() + 3 * NetworkFeatures::kLow, f.low() + 4 * NetworkFeatures::kLow); // heights of the lowest bins
        return all;
    };
    NetworkFeatures a, b, c;
    for (auto* f : { &a, &b, &c })
    {
        f->prepare (1025);
        f->setHeights (true);
    }
    const auto one = layoutOf (1024, 256), two = layoutOf (2048, 256);
    a.configure (one);
    b.configure (one);
    c.configure (two);
    const auto loud = frames (a, one, 1.0f), quiet = frames (b, one, 0.05f), fine = frames (c, two, 1.0f);
    double same = 0.0, layouts = 0.0;
    for (int i = 0; i < NetworkFeatures::kBands; ++i)
    {
        same = std::max (same, (double) std::abs (loud[(size_t) i] - quiet[(size_t) i]));
        layouts += std::abs (loud[(size_t) i] - fine[(size_t) i]) / NetworkFeatures::kBands;
    }
    double heights = 0.0, sameHeight = 0.0;
    for (size_t i = (size_t) NetworkFeatures::kCount; i < loud.size(); ++i)
    {
        sameHeight = std::max (sameHeight, (double) std::abs (loud[i] - quiet[i]));
        heights = std::max (heights, (double) loud[i]);
    }
    CHECK (sameHeight < 0.12); // a single bin of the hiss comes closer to the floor of the logarithm than a band does
    CHECK (heights > 0.5); // a voice stands above the hiss
    CHECK (heights <= 4.0);
    INFO ("largest change with the level " << same << ", mean difference between the layouts " << layouts);
    CHECK (same < 0.05); // the floor of the logarithm shows in empty bands
    CHECK (layouts < 0.35);
}

TEST_CASE ("Network features: how loud the side-chain is, as the networks learned it", "[neural][features][debleed]")
{
    // Power of 128 bins out of a generator that every language has, silence at the beginning and in the middle; the values are those of ML/zygote_ml/features.py, Front.guide.
    const std::array<float, 128> none {};
    NetworkFeatures f;
    f.prepare (513);
    SpectralLayout l;
    l.size = 1024;
    l.hop = 256;
    l.sampleRate = 48000.0;
    l.bins = 513;
    f.configure (l);
    f.reset();
    struct Row
    {
        int frame;
        std::array<float, 4> expected; // of bins 0, 5, 40 and 127
    };
    const std::vector<Row> rows { { 0, { -2.6667f, -2.6667f, -2.6667f, -2.6667f } }, { 10, { -2.6667f, -2.6667f, -2.6667f, -2.6667f } }, { 25, { -0.6837f, 0.1426f, -0.7049f, 0.6508f } }, { 100, { 0.6098f, -1.0965f, -1.0417f, -0.2512f } },
                                  { 155, { -4.0f, -4.0f, -4.0f, -4.0f } }, { 170, { -0.4628f, -1.1289f, -1.3199f, -1.2213f } }, { 299, { -1.5126f, -1.5014f, -1.2172f, -0.0993f } } };
    std::uint64_t seed = 12345;
    std::array<float, 128> power;
    size_t at = 0;
    for (int t = 0; t < 300; ++t)
    {
        for (auto& p : power)
        {
            seed = (1103515245ull * seed + 12345ull) % (1ull << 31);
            const bool silent = t < 20 || (t >= 150 && t < 160);
            p = silent ? 0.0f : (float) (std::pow (10.0, -5.0 + 3.0 * (double) seed / (double) (1ull << 31) - 0.02 * (t % 50)) * 1024.0 * 1024.0);
        }
        f.addGuides (power.data(), none.data());
        if (at < rows.size() && rows[at].frame == t)
        {
            const float* o = f.low() + f.own() * NetworkFeatures::kLow;
            CHECK (o[NetworkFeatures::kLow] == -6.0f); // nothing was taken out
            INFO ("frame " << t);
            for (size_t k = 0; k < 4; ++k)
                CHECK (std::abs (o[std::array { 0, 5, 40, 127 }[k]] - rows[at].expected[k]) < 0.002f);
            ++at;
        }
    }
    CHECK (at == rows.size());
}

TEST_CASE ("Network features: 960 samples at 44.1 kHz stand for 1024 at 48 kHz", "[neural][rates]")
{
    // The same frames bin by bin: a network has to hear the same numbers, although the bins lie 2 % closer together, and its answer has to
    // reach the same bins. With bands at exact frequencies the lowest ones, one or two bins wide, held other partials than in the training.
    NetworkFeatures at48, at44;
    SpectralLayout one, two;
    one.size = 1024;
    one.hop = 256;
    one.sampleRate = 48000.0;
    two.size = 960;
    two.hop = 240;
    two.sampleRate = 44100.0;
    for (auto* l : { &one, &two })
        l->bins = l->size / 2 + 1;
    constexpr int kCommon = 470; // nothing above: 480 bins are all there is at 44.1 kHz
    for (auto* f : { &at48, &at44 })
    {
        f->prepare (513);
        f->setHeights (true);
        f->setTurns (true);
    }
    at48.configure (one, true);
    at44.configure (two, true);
    std::vector<float> re (513), im (513), smallRe (513), smallIm (513);
    double worst = 0.0;
    for (int t = 0; t < 200; ++t)
    {
        const auto r = gaussian (2 * kCommon, 100 + t, 1.0f);
        const float loud = t % 40 < 25 ? 1.0f : 0.2f; // words and pauses
        for (int k = 0; k < kCommon; ++k)
        {
            const float g = loud * 30.0f / (1.0f + 0.05f * (float) k);
            re[(size_t) k] = g * r[(size_t) (2 * k)];
            im[(size_t) k] = g * r[(size_t) (2 * k + 1)];
            smallRe[(size_t) k] = re[(size_t) k] * 960.0f / 1024.0f; // a shorter transform of the same level
            smallIm[(size_t) k] = im[(size_t) k] * 960.0f / 1024.0f;
        }
        REQUIRE (at48.push (re.data(), im.data()));
        REQUIRE (at44.push (smallRe.data(), smallIm.data()));
        for (int i = 0; i < NetworkFeatures::kCount; ++i)
            worst = std::max (worst, (double) std::abs (at48.get()[i] - at44.get()[i]));
        for (int i = 0; i < at48.own() * NetworkFeatures::kLow; ++i)
            worst = std::max (worst, (double) std::abs (at48.low()[i] - at44.low()[i]));
    }
    CHECK (worst < 2.0e-3);

    std::array<float, NetworkFeatures::kBands> answer {};
    for (int i = 0; i < NetworkFeatures::kBands; ++i)
        answer[(size_t) i] = i % 3 == 0 ? 0.1f : 0.9f;
    std::vector<float> full (513), small (513);
    at48.bands().spread (answer.data(), full.data());
    at44.bands().spread (answer.data(), small.data());
    for (int k = 0; k < kCommon; ++k)
        CHECK (std::abs (full[(size_t) k] - small[(size_t) k]) < 1.0e-5f);
}

TEST_CASE ("Network features: at 96 kHz ultrasound tells a network nothing, but gets its answer", "[neural][rates]")
{
    SpectralLayout l;
    l.sampleRate = 96000.0;
    l.size = 2048;
    l.hop = 512;
    l.bins = 1025;
    NetworkFeatures plain, loud;
    for (auto* f : { &plain, &loud })
    {
        f->prepare (1025);
        f->setHeights (true);
        f->setTurns (true);
        f->configure (l, true);
    }
    std::vector<float> re (1025), im (1025);
    double worst = 0.0;
    for (int t = 0; t < 60; ++t)
    {
        const auto r = gaussian (2 * 1025, 300 + t, 1.0f);
        for (int k = 0; k < 1025; ++k)
        {
            re[(size_t) k] = k < 513 ? r[(size_t) (2 * k)] : 0.0f;
            im[(size_t) k] = k < 513 ? r[(size_t) (2 * k + 1)] : 0.0f;
        }
        REQUIRE (plain.push (re.data(), im.data()));
        for (int k = 513; k < 1025; ++k) // the hiss of a converter that shapes its noise
            re[(size_t) k] = 100.0f * r[(size_t) (2 * k)];
        REQUIRE (loud.push (re.data(), im.data()));
        for (int i = 0; i < NetworkFeatures::kCount; ++i)
            worst = std::max (worst, (double) std::abs (plain.get()[i] - loud.get()[i]));
    }
    CHECK (worst == 0.0);
    std::array<float, NetworkFeatures::kBands> answer {};
    answer.fill (1.0f);
    answer[(size_t) NetworkFeatures::kBands - 1] = 0.25f;
    std::vector<float> gain (1025);
    loud.bands().spread (answer.data(), gain.data());
    CHECK (gain[700] == 0.25f);
    CHECK (gain[1024] == 0.25f);
}

TEST_CASE ("Network features: what was known before a cut is known after it", "[neural][silence]")
{
    SpectralLayout l;
    l.size = 1024;
    l.hop = 256;
    l.bins = 513;
    const int from = 256 * 500, gap = 256 * 400, n = 256 * 1000;
    const auto speech = voice (n, 48000.0), hiss = gaussian (n, 3, 0.003f), dither = gaussian (gap, 4, 0.00002f);
    // The same recording as it is, with two seconds of zeros in the middle, and with two seconds of dither.
    const auto run = [&] (int kind) {
        std::vector<float> x;
        for (int i = 0; i < n; ++i)
        {
            if (i == from && kind > 0)
                for (int j = 0; j < gap; ++j)
                    x.push_back (kind == 1 ? 0.0f : dither[(size_t) j]);
            x.push_back (speech[(size_t) i] + hiss[(size_t) i]);
        }
        NetworkFeatures f;
        f.prepare (513);
        f.setHeights (true);
        f.configure (l);
        RealFft fft;
        fft.prepare (l.size);
        std::vector<float> w ((size_t) l.size), re ((size_t) l.bins), im ((size_t) l.bins);
        std::vector<std::vector<float>> all, low;
        int steps = 0;
        for (int at = 0; at + l.size <= (int) x.size(); at += l.hop)
        {
            for (int i = 0; i < l.size; ++i)
                w[(size_t) i] = x[(size_t) (at + i)] * (float) std::sin (3.14159265358979 * (i + 0.5) / l.size);
            fft.forward (w.data(), re.data(), im.data());
            steps += f.push (re.data(), im.data()) ? 1 : 0;
            all.emplace_back (f.get(), f.get() + NetworkFeatures::kCount);
            low.emplace_back (f.low() + 3 * NetworkFeatures::kLow, f.low() + 4 * NetworkFeatures::kLow);
        }
        CHECK (steps > n / 256 - 8);
        CHECK (steps < n / 256 + 4); // none during the silence
        return std::pair (all, low);
    };
    const auto [plain, plainLow] = run (0);
    for (const int kind : { 1, 2 })
    {
        const auto [cut, cutLow] = run (kind);
        float worst = 0.0f, worstLow = 0.0f;
        for (size_t t = from / 256 + 60; t < plain.size(); ++t)
            for (size_t i = 0; i < (size_t) (2 * NetworkFeatures::kBands); ++i)
                worst = std::max (worst, std::abs (plain[t][i] - cut[t + (size_t) (gap / 256)][i]));
        INFO ((kind == 1 ? "zeros" : "dither") << ": largest difference of a level or a height above the floor, 0.3 s after the cut: " << 15.0f * worst << " dB");
        CHECK (worst < 0.2f);
        for (size_t t = from / 256 + 60; t < plainLow.size(); ++t)
            for (size_t i = 0; i < plainLow[t].size(); ++i)
                worstLow = std::max (worstLow, std::abs (plainLow[t][i] - cutLow[t + (size_t) (gap / 256)][i]));
        INFO ("largest difference of the height of a single bin " << 15.0f * worstLow << " dB");
        CHECK (worstLow < 0.35f);
    }
}

TEST_CASE ("Neural and hybrid: the answer belongs to the frame the latency says", "[neural][engine]")
{
    const double fs = 48000.0;
    const int n = 96000;
    const auto clean = voice (n, fs);
    const auto run = [&] (ParamSet p, int& latency) {
        RepairEngine engine;
        p.set (Param::NoiseOn, 1.0);
        p.set (Param::NoiseReduction, 20.0);
        engine.setParameters (p);
        engine.prepare (fs, 256);
        engine.setNetwork (ModuleId::DeNoise, constantNetwork (0.5f));
        engine.applyNow();
        engine.reset();
        latency = engine.latency();
        auto left = clean, right = clean;
        const ScopedAllocationCounter counter;
        for (int at = 0; at + 256 <= n; at += 256)
        {
            float* io[2] { left.data() + at, right.data() + at };
            engine.process (io, 2, nullptr, 256);
        }
        CHECK (counter.allocations() == 0);
        return left;
    };
    // Level of the output against the input delayed by the latency, and what is left after taking that out.
    const auto compare = [&] (const std::vector<float>& y, int latency, double& gain) {
        double xy = 0.0, xx = 0.0, yy = 0.0;
        for (int i = 24000; i < n; ++i)
        {
            const double a = clean[(size_t) (i - latency)], b = y[(size_t) i];
            xy += a * b;
            xx += a * a;
            yy += b * b;
        }
        gain = xy / xx;
        return 10.0 * std::log10 ((yy - gain * xy) / yy + 1e-20);
    };
    for (const int quality : { 0, 1 })
    {
        int latency = 0;
        double gain = 0.0;
        // Alone: the reduction limits the network, 20 dB leave a tenth of the input everywhere.
        const auto neural = run (with ({ { Param::NoiseMode, 4 }, { Param::Quality, quality } }), latency);
        const double rest = compare (neural, latency, gain);
        INFO ("quality " << quality << ", latency " << latency << ", gain " << gain << ", rest " << rest << " dB");
        CHECK (latency == (quality == 0 ? 256 : 1536));
        if (quality > 0)
        {
            CHECK (std::abs (gain - (0.1 + 0.9 * 0.5)) < 0.01);
            CHECK (rest < -50.0);
        }
        // Together with the signal processing, which finds nothing to do on a clean voice: its share is four fifths.
        const auto hybrid = run (with ({ { Param::NoiseMode, 5 }, { Param::Quality, quality } }), latency);
        CHECK ((hybrid == neural) == (quality == 0)); // in Live a network never works alone
        const double other = compare (hybrid, latency, gain);
        INFO ("hybrid: gain " << gain << ", rest " << other << " dB");
        CHECK (gain > 0.78);
        CHECK (gain < 0.96);
        CHECK (other < -14.0); // between the harmonics the shares differ
    }
}

TEST_CASE ("Every kind of network answers for the frame the latency says", "[neural][engine][grid]")
{
    const int n = 48000;
    const auto clean = voice (n, 48000.0);
    struct Kind
    {
        int quality, look, pace, latency;
    };
    // Balanced: the window and two frames. Studio: four more, or eight. Live: its own short window.
    for (const auto& k : { Kind { 0, 0, 1, 256 }, Kind { 1, 0, 1, 1536 }, Kind { 1, 0, 2, 1536 }, Kind { 2, 1, 1, 2048 }, Kind { 2, 1, 2, 2560 }, Kind { 2, 2, 2, 2560 } })
        for (const int module : { 0, 1, 2 }) // De-Noise; De-Reverb, which hears two versions: the prediction's and its input
        {
            RepairEngine engine;
            const auto id = module == 0 ? ModuleId::DeNoise : ModuleId::DeReverb;
            if (module == 0)
                engine.setParameters (with ({ { Param::NoiseOn, 1 }, { Param::NoiseMode, 4 }, { Param::NoiseReduction, 48 }, { Param::Quality, k.quality } }));
            else // the second version is the recording itself; without the prediction the first one is as well
                engine.setParameters (with ({ { Param::ReverbOn, 1 }, { Param::ReverbEngine, module }, { Param::ReverbTail, 40 }, { Param::ReverbAmount, 100 }, { Param::Quality, k.quality } }));
            engine.prepare (48000.0, 256);
            engine.setNetwork (id, passingNetwork (k.quality == 0, k.look, k.pace, module > 0, module == 2));
            engine.applyNow();
            engine.reset();
            INFO ("quality " << k.quality << ", look " << k.look << ", pace " << k.pace << ", module " << module);
            REQUIRE (engine.latency() == k.latency);
            auto left = clean, right = clean;
            {
                const ScopedAllocationCounter counter;
                for (int at = 0; at + 256 <= n; at += 256)
                {
                    float* io[2] { left.data() + at, right.data() + at };
                    engine.process (io, 2, nullptr, 256);
                }
                CHECK (counter.allocations() == 0);
            }
            double error = 0.0, power = 1.0e-20;
            for (int i = 12000; i < 47000; ++i)
            {
                error += std::pow ((double) left[(size_t) i] - clean[(size_t) (i - k.latency)], 2.0);
                power += std::pow ((double) clean[(size_t) (i - k.latency)], 2.0);
            }
            CHECK (10.0 * std::log10 (error / power + 1.0e-20) < -80.0);
        }
}

TEST_CASE ("Networks that think in every second frame take turns, and the chain stays aligned", "[neural][engine][grid]")
{
    // The answer for the first of its two frames comes in the frame in which a network thinks.
    const auto model = passingNetwork (false, 0, 2, false);
    std::array<NetworkState, 2> states;
    const std::vector<float> silence (5 * NetworkModel::kLow, 0.0f);
    for (int turn = 0; turn < 2; ++turn)
    {
        states[(size_t) turn].prepare (model);
        states[(size_t) turn].reset (turn);
    }
    const float* start[2] { states[0].bandGains(), states[1].bandGains() };
    for (int frame = 0; frame < 12; ++frame)
        for (int turn = 0; turn < 2; ++turn)
        {
            auto& s = states[(size_t) turn];
            s.run (silence.data(), silence.data());
            CHECK ((s.bandGains() == start[turn]) == (frame % 2 != turn));
        }
    // Three of them one after the other: everything passes, at the latency that is reported.
    const int n = 48000;
    const auto clean = voice (n, 48000.0);
    RepairEngine engine;
    engine.setParameters (with ({ { Param::WindOn, 1 }, { Param::WindEngine, 1 }, { Param::NoiseOn, 1 }, { Param::NoiseMode, 4 }, { Param::NoiseReduction, 48 }, { Param::ReverbOn, 1 }, { Param::ReverbEngine, 1 }, { Param::ReverbAmount, 100 } }));
    engine.prepare (48000.0, 256);
    engine.setNetwork (ModuleId::DeWind, model);
    engine.setNetwork (ModuleId::DeNoise, model);
    engine.setNetwork (ModuleId::DeReverb, passingNetwork (false, 0, 2, true));
    engine.applyNow();
    engine.reset();
    REQUIRE (engine.latency() == 1024 + 3 * 512);
    auto left = clean, right = clean;
    for (int at = 0; at + 256 <= n; at += 256)
    {
        float* io[2] { left.data() + at, right.data() + at };
        engine.process (io, 2, nullptr, 256);
    }
    double error = 0.0, power = 1.0e-20;
    for (int i = 12000; i < 47000; ++i)
    {
        error += std::pow ((double) left[(size_t) i] - clean[(size_t) (i - 2560)], 2.0);
        power += std::pow ((double) clean[(size_t) (i - 2560)], 2.0);
    }
    CHECK (10.0 * std::log10 (error / power + 1.0e-20) < -80.0);
}

TEST_CASE ("A network whose small gains close answers once in Studio, too", "[neural][grid][studio]")
{
    for (const int law : { 0, 1 })
    {
        const auto m = std::make_shared<NetworkModel> (*passingNetwork (false, 1, 2, false));
        m->grid.law = law;
        NetworkSet set;
        set[(size_t) Quality::Studio] = m;
        NeuralStage stage;
        stage.prepare (513);
        stage.setModels (set);
        SpectralLayout l;
        l.wanted = Quality::Studio;
        stage.configure (l);
        CHECK (stage.thinksTwice() == (law == 0));
    }
}

TEST_CASE ("The networks made for Studio pair the frames both ways, and the mean of the two answers counts", "[neural][grid][studio]")
{
    // A network with weights that mean nothing: what it answers depends on everything it hears, and on which frame of a step is asked for.
    const auto base = std::make_shared<NetworkModel> (*passingNetwork (false, 1, 2, false));
    {
        auto& g = base->grid;
        int seed = 500;
        const auto fill = [&seed] (std::vector<float>& v, float size) {
            const auto r = gaussian ((int) v.size(), ++seed, size);
            for (size_t i = 0; i < v.size(); ++i)
                v[i] += r[i];
        };
        for (size_t p = 0; p < g.entrance.size(); ++p)
        {
            for (size_t i = 0; i < g.entrance[p].from.size(); ++i)
                g.entrance[p].from[i] = (int) ((p * 97 + i * 61) % (size_t) g.inputs());
            fill (g.entrance[p].w, 0.3f);
        }
        for (auto& b : g.block)
            for (auto* v : { &b.ahead, &b.scale1, &b.scale2, &b.timeIn, &b.timeOn, &b.after, &b.overIn, &b.forward, &b.backward, &b.join })
                fill (*v, 0.3f);
        fill (g.lastScale, 1.0f);
        fill (g.wide, 0.5f);
        for (auto& p : g.low)
            fill (p.w, 0.2f);
        fill (g.gains, 0.3f);
        for (auto& v : g.level)
            v = 0.0f;
    }
    const std::shared_ptr<const NetworkModel> model = base;
    constexpr int bins = 513, frames = 60;
    const auto noise = gaussian (4 * bins * frames, 77, 1.0f);
    // apart: two channels that are not linked and become different after a while.
    const auto run = [&] (Quality place, int turn, bool apart) {
        NetworkSet set;
        set[(size_t) place] = model;
        NeuralStage stage;
        stage.prepare (bins);
        stage.setModels (set);
        SpectralLayout l;
        l.wanted = place;
        l.turn = turn;
        stage.configure (l);
        stage.reset();
        CHECK (stage.thinksTwice() == (place == Quality::Studio));
        ModuleContext context;
        context.linked = ! apart;
        std::array<std::vector<float>, 4> v;
        for (auto& x : v)
            x.resize (bins);
        std::vector<float> out;
        out.reserve ((size_t) (4 * bins * frames));
        const ScopedAllocationCounter counter;
        for (int t = 0; t < frames; ++t)
        {
            for (size_t i = 0; i < 4; ++i)
            {
                const size_t from = apart && t < 20 ? i % 2 : i; // re, im of the left channel, then of the right one
                std::copy_n (noise.data() + ((size_t) t * 4 + from) * bins, bins, v[i].data());
            }
            SpectralFrame f;
            f.context = &context;
            f.channels = 2;
            f.re = { v[0].data(), v[2].data() };
            f.im = { v[1].data(), v[3].data() };
            stage.process (f, 0.1f);
            for (const auto& x : v)
                out.insert (out.end(), x.begin(), x.end());
        }
        CHECK (counter.allocations() == 0);
        return out;
    };
    for (const bool apart : { false, true })
    {
        const auto both = run (Quality::Studio, 0, apart), one = run (Quality::Balanced, 0, apart), other = run (Quality::Balanced, 1, apart);
        double differ = 0.0;
        bool mean = true;
        for (size_t i = 0; i < both.size(); ++i)
        {
            mean = mean && both[i] == 0.5f * (one[i] + other[i]);
            differ = std::max (differ, (double) std::abs (one[i] - other[i]));
        }
        CHECK (mean);
        CHECK (differ > 0.1); // the two ways do not say the same
        CHECK (both == run (Quality::Studio, 1, apart)); // whichever of them comes first
    }
}

TEST_CASE ("Networks of one family work in a row; in sessions of 0.2 and 0.3 they hear the same recording, and the smaller answer counts", "[neural][engine][grid]")
{
    const int n = 48000;
    const auto clean = voice (n, 48000.0);
    // Networks that lower everything alike, of the kind of today.
    const auto lowering = [] (int quality, float gain, int look = 0) {
        const auto m = std::make_shared<NetworkModel> (*passingNetwork (quality == 0, look, quality == 0 ? 1 : 2, false));
        for (auto& part : m->grid.low)
            for (auto& v : part.b)
                v *= gain;
        std::fill (m->grid.level.begin(), m->grid.level.end(), std::log (gain / (1.0f - gain)));
        return std::shared_ptr<const NetworkModel> (m);
    };
    using Networks = std::vector<std::pair<ModuleId, std::shared_ptr<const NetworkModel>>>;
    struct Result
    {
        double gain, rest;
        int latency;
    };
    const auto run = [&] (const ParamSet& p, const Networks& nets) {
        RepairEngine engine;
        engine.setParameters (p);
        engine.prepare (48000.0, 256);
        for (const auto& [module, model] : nets)
            engine.setNetwork (module, model);
        engine.applyNow();
        engine.reset();
        auto left = clean, right = clean;
        {
            const ScopedAllocationCounter counter;
            for (int at = 0; at + 256 <= n; at += 256)
            {
                float* io[2] { left.data() + at, right.data() + at };
                engine.process (io, 2, nullptr, 256);
            }
            CHECK (counter.allocations() == 0);
        }
        double xy = 0.0, xx = 0.0, yy = 0.0;
        for (int i = 12000; i < 47000; ++i)
        {
            const double x = clean[(size_t) (i - engine.latency())], y = left[(size_t) i];
            xy += x * y;
            xx += x * x;
            yy += y * y;
        }
        return Result { xy / xx, 10.0 * std::log10 (std::max (0.0, (yy - xy * xy / xx) / yy) + 1.0e-20), engine.latency() };
    };
    const double windLeft = 0.01 + 0.99 * 0.5, noiseLeft = std::pow (10.0, -48.0 / 20.0) * 0.75 + 0.25;
    for (const int round : { 0, 1, 2, 3, 4, 5, 6, 7 }) // every fourth one: De-Noise has a network of its own for Studio, which looks further ahead and answers twice
    {
        const int quality = std::min (round % 4, 2), look = round % 4 == 3 ? 1 : 0;
        const bool before = round >= 4; // a session of version 0.3
        INFO ("quality " << quality << ", look " << look << (before ? ", version 0.3" : ""));
        const Networks both { { ModuleId::DeWind, lowering (quality, 0.5f) }, { ModuleId::DeNoise, lowering (quality, 0.25f, look) } };
        const auto chain = [&] (double windMix, double noiseOrder) {
            return with ({ { Param::Networks, before ? 3 : 0 }, { Param::Quality, quality }, { Param::WindOn, 1 }, { Param::WindEngine, 1 }, { Param::WindReduction, 40 }, { commonParam (ModuleId::DeWind, Common::Mix), windMix }, { Param::NoiseOn, 1 }, { Param::NoiseMode, 4 },
                           { Param::NoiseReduction, 48 }, { commonParam (ModuleId::DeNoise, Common::Order), noiseOrder } });
        };
        const int alone = quality == 0 ? 256 : 1024 + 512 + look * 1024, one = quality == 0 ? 0 : 512;
        const auto joined = run (chain (100.0, 9.0), both);
        CHECK (joined.latency == alone + one);
        CHECK (joined.rest < -50.0); // both answers belong to the same moment
        const double r = std::pow (noiseLeft / windLeft, 2.0), w = r * r / (10.0 + r * r); // De-Noise weighs ten times as much
        CHECK (std::abs (joined.gain - (before ? noiseLeft + w * (windLeft - noiseLeft) : windLeft * noiseLeft)) < 0.004);
        // The other way round the answer is the same.
        CHECK (std::abs (run (chain (100.0, 4.0), both).gain - joined.gain) < 0.004);
        // What is mixed with the recording is no answer: De-Noise hears it as it is, and lowers it further.
        const auto mixed = run (chain (90.0, 9.0), both);
        CHECK (std::abs (mixed.gain - (0.1 + 0.9 * windLeft) * noiseLeft) < 0.004);
        CHECK (mixed.latency == joined.latency);
        // De-Plosive has nothing left to do after De-Wind, and hands on its answer, or what it has heard.
        Networks three = both;
        three.push_back ({ ModuleId::DePlosive, lowering (quality, 0.001f) });
        auto p = chain (100.0, 9.0);
        p.set (Param::PlosiveOn, 1);
        p.set (Param::PlosiveEngine, 2);
        const auto passed = run (p, three);
        CHECK (passed.latency == joined.latency + one);
        CHECK (passed.rest < -50.0);
        CHECK (std::abs (passed.gain - joined.gain) < 0.004);
    }
    // The networks of version 0.1 work after each other, as they did.
    const auto old = run (with ({ { Param::WindOn, 1 }, { Param::WindEngine, 1 }, { Param::WindReduction, 40 }, { Param::NoiseOn, 1 }, { Param::NoiseMode, 4 }, { Param::NoiseReduction, 48 } }),
                          { { ModuleId::DeWind, constantNetwork (0.5f) }, { ModuleId::DeNoise, constantNetwork (0.25f) } });
    CHECK (std::abs (old.gain - windLeft * noiseLeft) < 0.004);
}

TEST_CASE ("A filter that turns with the voice adds up the frames of a partial, whatever its pitch", "[neural][engine][grid]")
{
    const int n = 48000;
    for (const int quality : { 0, 1, 2 })
        for (const double hz : { 200.0, 215.0, 234.375, 250.0, 1010.0, 4333.0 })
        {
            std::vector<float> tone ((size_t) n);
            for (int i = 0; i < n; ++i)
                tone[(size_t) i] = 0.1f * (float) std::sin (2.0 * 3.14159265358979 * hz * i / 48000.0);
            double level[2] {};
            for (const bool turning : { false, true })
            {
                RepairEngine engine;
                engine.setParameters (with ({ { Param::NoiseOn, 1 }, { Param::NoiseMode, 4 }, { Param::NoiseReduction, 48 }, { Param::Quality, quality } }));
                engine.prepare (48000.0, 256);
                engine.setNetwork (ModuleId::DeNoise, passingNetwork (quality == 0, quality == 2 ? 1 : 0, quality == 0 ? 1 : 2, false, false, turning ? Filter::TurningMean : Filter::Mean));
                engine.applyNow();
                engine.reset();
                auto left = tone, right = tone;
                const ScopedAllocationCounter counter;
                for (int at = 0; at + 256 <= n; at += 256)
                {
                    float* io[2] { left.data() + at, right.data() + at };
                    engine.process (io, 2, nullptr, 256);
                }
                CHECK (counter.allocations() == 0);
                double out = 1.0e-20, in = 1.0e-20;
                for (int i = 20000; i < 44000; ++i)
                {
                    out += std::pow ((double) left[(size_t) i], 2.0);
                    in += std::pow ((double) tone[(size_t) i], 2.0);
                }
                level[turning ? 1 : 0] = 10.0 * std::log10 (out / in);
            }
            INFO ("quality " << quality << ", " << hz << " Hz: with equal weights " << level[0] << " dB, turning " << level[1] << " dB");
            CHECK (std::abs (level[1]) < 0.15);
            CHECK (level[0] < -1.0); // still frames of a partial cancel each other
        }
}

TEST_CASE ("What a network calls good already passes as it came", "[neural][engine][grid]")
{
    const int n = 48000;
    const auto clean = voice (n, 48000.0);
    // Its filter and its gains take everything away; `sure` says what it thinks of the recording, `second` which version it would keep.
    const auto muting = [] (int quality, bool aid, bool second, float sure) {
        const auto m = std::make_shared<NetworkModel> (*passingNetwork (quality == 0, quality == 2 ? 1 : 0, quality == 0 ? 1 : 2, aid, second));
        auto& g = m->grid;
        for (auto& part : g.low)
            std::fill (part.b.begin(), part.b.end(), 0.0f);
        std::fill (g.level.begin(), g.level.end(), -30.0f);
        g.untouched = 1;
        g.spared.assign (g.gains.size(), 0.0f);
        g.sparing.assign (g.level.size(), sure);
        return std::shared_ptr<const NetworkModel> (m);
    };
    const auto run = [&] (ModuleId id, int quality, std::shared_ptr<const NetworkModel> network, int& latency) {
        RepairEngine engine;
        if (id == ModuleId::DeNoise)
            engine.setParameters (with ({ { Param::NoiseOn, 1 }, { Param::NoiseMode, 4 }, { Param::NoiseReduction, 48 }, { Param::Quality, quality } }));
        else // the first version is what the prediction leaves, the second one the recording
            engine.setParameters (with ({ { Param::ReverbOn, 1 }, { Param::ReverbEngine, 2 }, { Param::ReverbTail, 40 }, { Param::ReverbAmount, 100 }, { Param::Quality, quality } }));
        engine.prepare (48000.0, 256);
        engine.setNetwork (id, std::move (network));
        engine.applyNow();
        engine.reset();
        latency = engine.latency();
        auto left = clean, right = clean;
        const ScopedAllocationCounter counter;
        for (int at = 0; at + 256 <= n; at += 256)
        {
            float* io[2] { left.data() + at, right.data() + at };
            engine.process (io, 2, nullptr, 256);
        }
        CHECK (counter.allocations() == 0);
        return left;
    };
    const auto level = [&] (const std::vector<float>& y, const std::vector<float>& x, int latency) { // of the difference, against the voice
        double error = 0.0, power = 1.0e-20;
        for (int i = 12000; i < 47000; ++i)
        {
            error += std::pow ((double) y[(size_t) i] - x[(size_t) (i - latency)], 2.0);
            power += std::pow ((double) clean[(size_t) (i - latency)], 2.0);
        }
        return 10.0 * std::log10 (error / power + 1.0e-20);
    };
    const std::vector<float> nothing ((size_t) n, 0.0f);
    for (const int quality : { 0, 1, 2 })
    {
        INFO ("quality " << quality);
        int latency = 0;
        const auto kept = run (ModuleId::DeNoise, quality, muting (quality, false, false, 30.0f), latency);
        CHECK (level (kept, clean, latency) < -80.0);
        const auto lost = run (ModuleId::DeNoise, quality, muting (quality, false, false, -30.0f), latency);
        CHECK (level (lost, nothing, latency) < -47.0); // the largest reduction the module allows
        const auto half = run (ModuleId::DeNoise, quality, muting (quality, false, false, 0.0f), latency);
        CHECK (std::abs (level (half, nothing, latency) - 20.0 * std::log10 (0.5 + 0.5 * std::pow (10.0, -48.0 / 20.0))) < 0.1);

        const auto original = run (ModuleId::DeReverb, quality, muting (quality, true, true, 30.0f), latency);
        CHECK (level (original, clean, latency) < -80.0);
        const auto predicted = run (ModuleId::DeReverb, quality, muting (quality, true, false, 30.0f), latency), same = run (ModuleId::DeReverb, quality, passingNetwork (quality == 0, quality == 2 ? 1 : 0, quality == 0 ? 1 : 2, true, false), latency);
        CHECK (level (predicted, clean, latency) > -60.0); // the prediction takes something of every voice
        double worst = 0.0;
        for (int i = 12000; i < 47000; ++i)
            worst = std::max (worst, (double) std::abs (predicted[(size_t) i] - same[(size_t) i]));
        CHECK (worst < 1.0e-5);
    }
}

TEST_CASE ("De-Bleed: a network of version 0.4 works on what the filter leaves, and hears the side-chain and what was taken out", "[neural][engine][debleed]")
{
    const double fs = 48000.0;
    const int n = 48000 * 10, from = 48000 * 6;
    const auto clean = voice (n, fs), source = gaussian (n, 77, 0.08f);
    auto mix = clean;
    for (int i = 200; i < n; ++i)
        mix[(size_t) i] += 0.5f * source[(size_t) (i - 200)] + (i < 700 ? 0.0f : 0.2f * source[(size_t) (i - 700)]);
    // As people send their takes: silent in front, and three seconds cut out, while the side-chain plays on.
    auto edited = mix;
    std::fill (edited.begin(), edited.begin() + 48000, 0.0f);
    std::fill (edited.begin() + 48000 * 5, edited.begin() + 48000 * 8, 0.0f);
    for (const int quality : { 0, 1 })
    {
        const auto run = [&] (int model, bool side, int networks, const std::vector<float>& x, int leakage = 40) {
            auto m = std::make_shared<NetworkModel> (*passingNetwork (quality == 0, 0, quality == 0 ? 1 : 2, false));
            m->generation = 4;
            m->grid.guide = 1;
            m->grid.channels = 5;
            RepairEngine e;
            const auto p = with ({ { Param::BleedOn, 1 }, { Param::BleedModel, model }, { Param::BleedLeakage, leakage }, { Param::Quality, quality }, { Param::Networks, networks } });
            e.setParameters (p);
            e.prepare (fs, 512);
            e.setNetwork (ModuleId::DeBleed, m);
            return render (p, x, x, fs, 512, &e, side ? &source : nullptr).left;
        };
        // This network passes what it gets: the bleed that follows from the side-chain is gone, and nothing else, because no gain stands between filter and network.
        const auto now = run (4, true, 0, mix), then = run (4, true, 3, mix);
        const double came = snrDb (clean, mix, from, n), filtered = snrDb (clean, now, from, n), before = snrDb (clean, then, from, n);
        INFO ("quality " << quality << ": " << came << " dB came, " << filtered << " after the filter, " << before << " in the manner of version 0.3");
        const double enough = came + (quality == 0 ? 8.0 : 12.0); // the short frames of Live see less of the path
        CHECK (filtered > enough);
        CHECK (now != then);
        // Leakage Reduction limits what the network takes, not what the filter knows: it has always been so.
        CHECK (snrDb (now, run (4, true, 0, mix, 14), from, n) > 60.0);
        // Silence in the recording is no path through which nothing arrives: what was known before a cut is known behind it. Version 0.3 took out nothing more from the first one on.
        const auto after = run (4, true, 0, edited), blind = run (4, true, 3, edited);
        const double ahead = snrDb (clean, after, 48000 * 3, 48000 * 5), behind = snrDb (clean, after, 48000 * 8 + 4800, 48000 * 9), then2 = snrDb (clean, blind, 48000 * 8 + 4800, 48000 * 9);
        INFO ("before a cut " << ahead << " dB, behind it " << behind << " dB, with version 0.3 " << then2 << " dB");
        CHECK (ahead > enough);
        CHECK (behind > enough);
        CHECK (then2 < came + 3.0); // sessions of version 0.3 keep even that
        // Without a side-chain, or with Neural alone, it works on the microphone.
        CHECK (snrDb (mix, run (4, false, 0, mix), from, n) > 60.0);
        CHECK (snrDb (mix, run (3, true, 0, mix), from, n) > 60.0);
        // Where there is a network for work without a side-chain, Neural uses that one, and Reference + Neural does not.
        const auto pass = std::make_shared<NetworkModel> (*passingNetwork (quality == 0, 0, quality == 0 ? 1 : 2, false)), half = std::make_shared<NetworkModel> (*pass);
        for (auto& part : half->grid.low)
            for (auto& v : part.b)
                v *= 0.5f;
        std::fill (half->grid.level.begin(), half->grid.level.end(), 0.0f);
        NetworkSet both;
        both[(size_t) quality] = pass;
        both[kWithoutReference + (size_t) quality] = half;
        auto lowered = mix;
        for (auto& v : lowered)
            v *= 0.5f;
        RepairEngine e;
        auto p = with ({ { Param::BleedOn, 1 }, { Param::BleedModel, 4 }, { Param::BleedLeakage, 40 }, { Param::Quality, quality } });
        e.setParameters (p);
        e.prepare (fs, 512);
        e.setNetworks (ModuleId::DeBleed, both);
        CHECK (snrDb (mix, render (p, mix, mix, fs, 512, &e).left, from, n) > 60.0);
        const int late = e.latency();
        p.set (Param::BleedModel, 3);
        CHECK (snrDb (lowered, render (p, mix, mix, fs, 512, &e).left, from, n) > 39.0); // 40 dB of Leakage Reduction leave a hundredth, with a network of this kind
        CHECK (e.latency() == late);
        p.set (Param::BleedModel, 4);
        CHECK (snrDb (mix, render (p, mix, mix, fs, 512, &e).left, from, n) > 60.0);
    }
}

TEST_CASE ("De-Clip with a network that changes nothing gives the autoregressive result, later", "[neural][engine][declip]")
{
    const double fs = GENERATE (48000.0, 44100.0);
    const int n = 96000, window = transformSize (fs);
    INFO (fs << " Hz");
    const auto clean = voice (n, fs);
    auto cut = clean;
    float top = 0.0f;
    for (const float v : clean)
        top = std::max (top, std::abs (v));
    for (auto& v : cut)
        v = std::clamp (v, -0.3f * top, 0.3f * top);
    // Beside a network the autoregressive solution looks twice as far ahead, and takes less below the level for cut off.
    const auto run = [&] (int method, int quality, int look, int lookahead, int& latency) {
        RepairEngine engine;
        engine.setParameters (with ({ { Param::ClipOn, 1 }, { Param::ClipMethod, method }, { Param::Quality, quality }, { Param::ClipLookahead, lookahead }, { Param::ClipSeverity, 0 } }));
        engine.prepare (fs, 512);
        engine.setNetwork (ModuleId::DeClip, passingNetwork (false, look, 2, true));
        engine.applyNow();
        engine.reset();
        latency = engine.latency();
        auto left = cut, right = cut;
        const ScopedAllocationCounter counter;
        for (int at = 0; at + 512 <= n; at += 512)
        {
            float* io[2] { left.data() + at, right.data() + at };
            engine.process (io, 2, nullptr, 512);
        }
        CHECK (counter.allocations() == 0);
        return left;
    };
    int plain = 0, late = 0, later = 0, live = 0;
    const auto a = run (1, 1, 0, 2, plain), b = run (4, 1, 0, 1, late), c = run (4, 2, 1, 1, later), d = run (4, 0, 0, 2, live);
    CHECK (late == plain + 3 * window / 2);
    CHECK (later == plain + 5 * window / 2);
    CHECK (live == plain); // in Live only a network that was made for it
    CHECK (d == a);
    double worst = 0.0, changed = 0.0;
    for (int i = 24000; i < 90000; ++i)
    {
        const int far = 5 * window / 2;
        const double want = a[(size_t) (i - far)];
        worst = std::max ({ worst, std::abs (b[(size_t) (i - window)] - want), std::abs (c[(size_t) i] - want) });
        changed = std::max (changed, std::abs (want - cut[(size_t) (i - far - plain)]));
    }
    CHECK (changed > 0.05);
    CHECK (worst < 2.0e-4);
}

TEST_CASE ("De-Clip in Live: a network made for it hears and answers through its own windows, 5.3 ms later", "[neural][engine][declip]")
{
    const double fs = GENERATE (48000.0, 44100.0);
    const float odds = GENERATE (-6.0f, 6.0f); // whether it calls the recording bent: a network that changes nothing gives the same either way
    const int n = 96000, window = transformSize (fs);
    INFO (fs << " Hz, odds " << odds);
    auto cut = voice (n, fs);
    float top = 0.0f;
    for (const float v : cut)
        top = std::max (top, std::abs (v));
    for (auto& v : cut)
        v = std::clamp (v, -0.3f * top, 0.3f * top);
    const auto m = std::make_shared<NetworkModel> (*passingNetwork (true, 0, 1, true));
    m->generation = 3;
    m->grid.presence.back() = odds;
    NetworkSet set;
    set[(size_t) Quality::Live] = m;
    const auto run = [&] (int method, int& latency) {
        RepairEngine engine;
        engine.setParameters (with ({ { Param::ClipOn, 1 }, { Param::ClipMethod, method }, { Param::Quality, 0 }, { Param::ClipSeverity, 0 } }));
        engine.prepare (fs, 512);
        engine.setNetworks (ModuleId::DeClip, set);
        engine.applyNow();
        engine.reset();
        latency = engine.latency();
        auto left = cut, right = cut;
        const ScopedAllocationCounter counter;
        for (int at = 0; at + 512 <= n; at += 512)
        {
            float* io[2] { left.data() + at, right.data() + at };
            engine.process (io, 2, nullptr, 512);
        }
        CHECK (counter.allocations() == 0);
        return left;
    };
    int plain = 0, late = 0;
    const auto a = run (1, plain), b = run (4, late);
    CHECK (late == plain + window / 4);
    double worst = 0.0, changed = 0.0;
    for (int i = 24000; i < 90000; ++i)
    {
        const double want = a[(size_t) (i - window / 4)];
        worst = std::max (worst, std::abs (b[(size_t) i] - want));
        changed = std::max (changed, std::abs (want - cut[(size_t) (i - late)]));
    }
    CHECK (changed > 0.05);
    CHECK (worst < 2.0e-4);
}

TEST_CASE ("The lines of the lows: a tone lights up the one it belongs to, and stands still there", "[neural][lows]")
{
    // Line i lies at (i - 1.5) / 4 bins.
    constexpr int size = 1024, hop = 256, line = 14;
    const double f = (line - 1.5) / 4.0 * 48000.0 / size;
    RealFft fft;
    fft.prepare (size);
    StftWindow w;
    w.design (size, hop, 0);
    LowsView view;
    view.prepare();
    view.setLate (0);
    view.reset();
    std::vector<float> x ((size_t) size), re ((size_t) size / 2 + 1), im (re.size());
    float least = 100.0f, most = -100.0f;
    for (int t = 0; t < 80; ++t)
    {
        for (int i = 0; i < size; ++i)
            x[(size_t) i] = 0.1f * (float) std::sin (kTwoPi * f * (t * hop + i) / 48000.0) * w.analysis[(size_t) i];
        fft.forward (x.data(), re.data(), im.data());
        view.push (re.data(), im.data(), 1.0f / ((float) size * (float) size), 0.0f);
        if (t < 20)
            continue;
        const float* v = view.get();
        for (int i = 0; i < Lows::kLines; ++i)
        {
            INFO ("frame " << t << ", line " << i);
            if (i != line)
                CHECK (v[line] > v[i]);
            if (std::abs (i - line) >= 4)
                CHECK (v[line] - v[i] > 1.2f); // 18 dB
        }
        least = std::min (least, v[line]);
        most = std::max (most, v[line]);
    }
    CHECK (most - least < 0.01f);
    // The same, as it was some steps ago.
    LowsView now, before;
    for (auto* p : { &now, &before })
        p->reset();
    before.setLate (5);
    std::vector<std::vector<float>> seen;
    const auto noise = gaussian (2 * Lows::kBins * 40, 91, 1.0f);
    for (int t = 0; t < 40; ++t)
    {
        const float* r = noise.data() + 2 * t * Lows::kBins;
        for (auto* p : { &now, &before })
            p->push (r, r + Lows::kBins, 1.0f, 0.0f);
        seen.emplace_back (now.get(), now.get() + Lows::kLines);
        if (t >= 5)
            CHECK (std::equal (seen[(size_t) t - 5].begin(), seen[(size_t) t - 5].end(), before.get()));
    }
}

TEST_CASE ("The lines of the lows filter what one frame cannot tell apart, and what is good passes exactly", "[neural][engine][lows]")
{
    // A network of Studio, twelve frames late, whose lowest 750 Hz go through the lines alone. All gains at one, or none for the four lines around 140.6 Hz.
    const int n = 96000;
    const auto network = [] (bool hole) {
        const auto m = std::make_shared<NetworkModel> (*passingNetwork (false, 2, 2, false));
        auto& g = m->grid;
        g.still = 8;
        g.fine = 1;
        const auto rows = (size_t) (GridModel::kDeep * g.pace * GridModel::kPerDeep);
        g.lines.assign (rows * 2 * (size_t) g.width, 0.0f);
        g.lining.assign (rows, 30.0f);
        if (hole)
            for (int f = 0; f < g.pace; ++f)
                for (int i = 12; i < 16; ++i)
                    g.lining[(size_t) (f * GridModel::kPerDeep + i)] = -30.0f;
        return m;
    };
    const auto run = [&] (bool hole, const std::vector<float>& x) {
        RepairEngine engine;
        engine.setParameters (with ({ { Param::NoiseOn, 1 }, { Param::NoiseMode, 4 }, { Param::NoiseReduction, 48 }, { Param::Quality, 2 } }));
        engine.prepare (48000.0, 256);
        engine.setNetwork (ModuleId::DeNoise, network (hole));
        engine.applyNow();
        engine.reset();
        REQUIRE (engine.latency() == 4096); // 85 ms, as every network of Studio
        auto left = x, right = x;
        const ScopedAllocationCounter counter;
        for (int at = 0; at + 256 <= n; at += 256)
        {
            float* io[2] { left.data() + at, right.data() + at };
            engine.process (io, 2, nullptr, 256);
        }
        CHECK (counter.allocations() == 0);
        return left;
    };
    const auto clean = voice (n, 48000.0);
    const auto same = run (false, clean);
    double error = 0.0, power = 1.0e-20;
    for (int i = 12000; i < 95000; ++i)
    {
        error += std::pow ((double) same[(size_t) i] - clean[(size_t) (i - 4096)], 2.0);
        power += std::pow ((double) clean[(size_t) (i - 4096)], 2.0);
    }
    CHECK (10.0 * std::log10 (error / power + 1.0e-20) < -80.0);

    // Two tones one bin apart: a frame of 21 ms has both in the same bins.
    std::vector<float> tones ((size_t) n);
    for (int i = 0; i < n; ++i)
        tones[(size_t) i] = 0.1f * (float) (std::sin (kTwoPi * 140.625 * i / 48000.0) + std::sin (kTwoPi * 187.5 * i / 48000.0));
    const auto left = run (true, tones);
    const auto size = [&] (double f) {
        double a = 0.0, b = 0.0;
        for (int i = 24000; i < 24000 + 61440; ++i) // whole periods of both
        {
            a += left[(size_t) i] * std::cos (kTwoPi * f * i / 48000.0);
            b += left[(size_t) i] * std::sin (kTwoPi * f * i / 48000.0);
        }
        return 20.0 * std::log10 (std::sqrt (a * a + b * b) * 2.0 / 61440.0 / 0.1 + 1.0e-12);
    };
    CHECK (size (140.625) < -30.0);
    CHECK (std::abs (size (187.5)) < 0.2);
}

TEST_CASE ("De-Clip since 0.3: without flat tops the network may change every sample, if it says that something was bent", "[neural][engine][declip]")
{
    const int n = 96000;
    auto cut = voice (n, 48000.0);
    float top = 0.0f, low = 0.0f, last = 0.0f;
    for (const float v : cut)
        top = std::max (top, std::abs (v));
    for (auto& v : cut) // cut off, and then through the high-pass of an interface: no two samples of a plateau are equal
    {
        const float x = std::clamp (v, -0.3f * top, 0.3f * top);
        low = 0.97f * (low + x - last);
        last = x;
        v = low;
    }
    const auto run = [&] (float odds, int version) {
        const auto twice = doublingNetwork (odds, version);
        RepairEngine engine;
        engine.setParameters (with ({ { Param::ClipOn, 1 }, { Param::ClipMethod, 4 }, { Param::Quality, 1 } }));
        engine.prepare (48000.0, 512);
        engine.setNetwork (ModuleId::DeClip, twice);
        engine.applyNow();
        engine.reset();
        const int latency = engine.latency();
        auto left = cut, right = cut;
        const ScopedAllocationCounter counter;
        for (int at = 0; at + 512 <= n; at += 512)
        {
            float* io[2] { left.data() + at, right.data() + at };
            engine.process (io, 2, nullptr, 512);
        }
        CHECK (counter.allocations() == 0);
        int touched = 0;
        double sum = 0.0, power = 0.0;
        for (int i = 24000; i < 90000; ++i)
        {
            const float x = cut[(size_t) (i - latency)], y = left[(size_t) i];
            touched += y != x ? 1 : 0;
            sum += (double) x * y;
            power += (double) x * x;
        }
        return std::pair { touched, sum / power };
    };
    const auto sure = run (6.0f, 3), unsure = run (-6.0f, 3), before = run (6.0f, 2);
    CHECK (sure.second > 1.9); // (what lies above 6 kHz stays)
    CHECK (unsure.first == 0);
    CHECK (before.first == 0); // the networks of 0.2 keep to the samples at the level, and nothing is at a level here
}

TEST_CASE ("De-Clip since 0.3: only what has a pitch may open it, and what hardly changes is no event", "[neural][engine][declip]")
{
    // A second of silence, a breath, and a voice. The network is sure from the first frame on that everything was bent, and doubles it.
    const int n = 192000, breath = 48000, words = 96000;
    const auto air = gaussian (words - breath, 5, 0.02f), speech = voice (n - words, 48000.0);
    std::vector<float> x ((size_t) n, 0.0f);
    std::copy (air.begin(), air.end(), x.begin() + breath);
    std::copy (speech.begin(), speech.end(), x.begin() + words);
    const auto run = [&] (bool voiced, float& reduction) {
        auto in = x;
        if (! voiced)
            std::fill (in.begin() + words, in.end(), 0.0f);
        RepairEngine e;
        const auto p = with ({ { Param::ClipOn, 1 }, { Param::ClipMethod, 4 }, { Param::Quality, 1 } });
        e.setParameters (p);
        e.prepare (48000.0, 512);
        e.setNetwork (ModuleId::DeClip, doublingNetwork (6.0f, 3));
        const auto y = render (p, in, in, 48000.0, 512, &e).left;
        reduction = e.telemetry().reductionDb[(size_t) ModuleId::DeClip];
        int touched = 0, last = 0;
        for (int i = 0; i < words; ++i)
            if (y[(size_t) i] != in[(size_t) i])
                ++touched, last = i;
        INFO (touched << " samples before the first word changed, the last at " << last / 48.0 << " ms; " << e.events().total() << " events, reduction " << reduction << " dB");
        CHECK (touched == 0);
        CHECK (std::isfinite (reduction));
        if (! voiced)
            CHECK (e.events().total() == 0);
        return rmsDb (y, words + 24000, n - 4096) - rmsDb (in, words + 24000, n - 4096);
    };
    float reduction = 0.0f;
    run (false, reduction);
    CHECK (reduction == 0.0f);
    CHECK (run (true, reduction) > 5.0); // the voice opens it
}

TEST_CASE ("De-Clip: network and model answer together, and leave no step beside a gap", "[neural][engine][declip]")
{
    // A network that is 8 % too loud everywhere. Whoever takes its answer as it is puts a step at both ends of every gap; the voice has nothing above 5 kHz, a step has.
    const int n = 96000;
    const auto clean = voice (n, 48000.0);
    float top = 0.0f;
    for (const float v : clean)
        top = std::max (top, std::abs (v));
    auto cut = clean;
    for (auto& v : cut)
        v = std::clamp (v, -0.35f * top, 0.35f * top);
    const auto wrong = doublingNetwork (6.0f, 3, 1.08f);
    struct Result
    {
        double error = 0.0, steps = 0.0;
        int touched = 0, latency = 0;
    };
    const auto run = [&] (int version) {
        RepairEngine engine;
        engine.setParameters (with ({ { Param::ClipOn, 1 }, { Param::ClipMethod, 4 }, { Param::Quality, 1 }, { Param::Networks, version } }));
        engine.prepare (48000.0, 512);
        engine.setNetwork (ModuleId::DeClip, wrong);
        engine.applyNow();
        engine.reset();
        Result r;
        r.latency = engine.latency();
        auto left = cut, right = cut;
        const ScopedAllocationCounter counter;
        for (int at = 0; at + 512 <= n; at += 512)
        {
            float* io[2] { left.data() + at, right.data() + at };
            engine.process (io, 2, nullptr, 512);
        }
        CHECK (counter.allocations() == 0);
        for (int i = 24000; i < 90000; ++i)
        {
            const auto e = [&] (int j) { return (double) left[(size_t) (i - j + r.latency)] - clean[(size_t) (i - j)]; };
            const double d = e (0) - 4.0 * e (1) + 6.0 * e (2) - 4.0 * e (3) + e (4); // falls by 24 dB per octave towards the voice
            r.error += e (0) * e (0);
            r.steps += d * d;
            r.touched += std::abs (cut[(size_t) i]) < 0.34f * top && left[(size_t) (i + r.latency)] != cut[(size_t) i] ? 1 : 0;
        }
        return r;
    };
    const auto together = run (0), before = run (2);
    INFO ("steps " << 10.0 * std::log10 (together.steps) << " dB, as in 0.2 " << 10.0 * std::log10 (before.steps) << "; error " << 10.0 * std::log10 (together.error) << " and " << 10.0 * std::log10 (before.error));
    CHECK (together.latency == before.latency); // it costs no time
    CHECK (together.touched == 0);
    CHECK (10.0 * std::log10 (before.steps / together.steps) > 15.0);
    CHECK (together.error < before.error);
}

TEST_CASE ("De-Clip: in a session of 0.2 a network may raise every sample that was cut off, and no other one", "[neural][engine][declip]")
{
    const int n = 96000;
    const auto clean = voice (n, 48000.0);
    float top = 0.0f;
    for (const float v : clean)
        top = std::max (top, std::abs (v));
    const float level = 0.08f * top; // so deep that the autoregressive solution leaves many samples at the level
    auto cut = clean;
    for (auto& v : cut)
        v = std::clamp (v, -level, level);
    const auto loud = doublingNetwork (0.0f, 1);
    const auto run = [&] (int method, int& latency) {
        RepairEngine engine;
        engine.setParameters (with ({ { Param::ClipOn, 1 }, { Param::ClipMethod, method }, { Param::Quality, 1 }, { Param::Networks, 2 } }));
        engine.prepare (48000.0, 512);
        engine.setNetwork (ModuleId::DeClip, loud);
        engine.applyNow();
        engine.reset();
        latency = engine.latency();
        auto left = cut, right = cut;
        for (int at = 0; at + 512 <= n; at += 512)
        {
            float* io[2] { left.data() + at, right.data() + at };
            engine.process (io, 2, nullptr, 512);
        }
        return left;
    };
    int plain = 0, late = 0;
    const auto solved = run (1, plain), raised = run (4, late);
    int off = 0, resting = 0, higher = 0, touched = 0;
    for (int i = 24000; i < 90000; ++i)
    {
        const float x = cut[(size_t) i], a = solved[(size_t) (i + plain)], b = raised[(size_t) (i + late)];
        if (std::abs (x) < 0.97f * level) // what comes so near counts as cut off
            touched += b != x ? 1 : 0;
        else if (std::abs (x) >= level)
        {
            ++off;
            resting += a == x ? 1 : 0;
            higher += std::abs (b) > 1.05f * std::abs (x) ? 1 : 0;
        }
    }
    INFO (off << " samples cut off, " << resting << " of them left at the level by the autoregressive solution, " << higher << " raised by the network, " << touched << " others touched");
    CHECK (off > 10000);
    CHECK (resting > off / 50);
    CHECK (higher > off * 97 / 100);
    CHECK (touched == 0);
}

TEST_CASE ("De-Plosive: noise that wavers is no burst, a burst in it leaves no hole, and the first sound may be one", "[neural][engine][deplosive]")
{
    // The network takes nine tenths of everything out, all the time. It is of the kind of today, which answers for all frequencies.
    const double fs = 48000.0;
    const int quality = GENERATE (0, 1), n = 240000, at = 144000, length = 4800;
    const bool today = GENERATE (true, false);
    INFO ("quality " << quality << (today ? ", current" : ", version 0.2"));
    auto hiss = gaussian (n, 3, 0.004f);
    {
        // A street: most of it lies at the bottom, and it comes and goes.
        const auto w = gaussian (n, 4, 0.0035f);
        float low = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            low = 0.985f * low + w[(size_t) i];
            hiss[(size_t) i] += low * (float) (1.0 + 0.4 * std::sin (2.0 * 3.14159265358979 * 2.3 * i / fs));
        }
    }
    const auto blast = [&] (std::vector<float>& x, int from) {
        for (int i = 0; i < length; ++i)
            x[(size_t) (from + i)] += (float) (0.5 * std::min (1.0, i / 200.0) * std::exp (-i / 1200.0) * std::sin (2.0 * 3.14159265358979 * 75.0 * i / fs));
    };
    const auto lowering = [&] {
        const auto m = std::make_shared<NetworkModel> (*passingNetwork (quality == 0, 0, quality == 0 ? 1 : 2, false));
        for (auto& part : m->grid.low)
            for (auto& v : part.b)
                v *= 0.1f;
        std::fill (m->grid.level.begin(), m->grid.level.end(), std::log (0.1f / 0.9f));
        return std::shared_ptr<const NetworkModel> (m);
    }();
    const auto run = [&] (const std::vector<float>& x, std::vector<std::int64_t>& starts) {
        const auto p = with ({ { Param::PlosiveOn, 1 }, { Param::PlosiveEngine, 2 }, { Param::PlosiveReduction, 40 }, { Param::Quality, quality }, { Param::Networks, today ? 0 : 2 } });
        RepairEngine e;
        e.setParameters (p);
        e.prepare (fs, 512);
        e.setNetwork (ModuleId::DePlosive, lowering);
        const auto y = render (p, x, x, fs, 512, &e).left;
        starts.clear();
        for (std::uint64_t i = 0; i < e.events().total(); ++i)
            starts.push_back (e.events().at (i).start);
        return y;
    };
    // Above some kilohertz there is nothing but the noise.
    const auto top = [] (const std::vector<float>& x, int from, int to) {
        double e = 1.0e-30;
        for (int i = from; i < to; ++i)
            e += std::pow ((double) x[(size_t) i] - 2.0 * x[(size_t) i - 1] + x[(size_t) i - 2], 2.0);
        return 10.0 * std::log10 (e / (to - from));
    };
    std::vector<std::int64_t> starts;
    const auto quiet = run (hiss, starts);
    const double kept = snrDb (hiss, quiet, 48000, n - 4096);
    INFO ("noise alone: " << starts.size() << " events, the first at " << (starts.empty() ? -1.0 : (double) starts.front() / fs) << " s, " << kept << " dB");
    if (! today)
    {
        CHECK (kept < 40.0); // what this test is for
        return;
    }
    CHECK (kept > 80.0);
    auto x = hiss;
    blast (x, at);
    const auto y = run (x, starts);
    const double gone = rmsDb (x, at + 200, at + 2400) - rmsDb (y, at + 200, at + 2400), hole = top (y, at + 200, at + 2400) - top (hiss, at + 200, at + 2400);
    INFO ("the burst goes down by " << gone << " dB, the noise over it by " << -hole << ", " << starts.size() << " events");
    CHECK (std::count_if (starts.begin(), starts.end(), [&] (std::int64_t s) { return s > at - 2400 && s < at + length; }) == 1);
    CHECK (gone > 14.0);
    CHECK (hole > -2.5);
    // A word that begins with a P right at the start, in a quiet room.
    std::vector<float> first ((size_t) n, 0.0f);
    blast (first, 4000);
    const auto z = run (first, starts);
    INFO (starts.size() << " events for one burst");
    CHECK (starts.size() == 1);
    CHECK (rmsDb (first, 4200, 6400) - rmsDb (z, 4200, 6400) > 14.0);
}

TEST_CASE ("Mouth De-Click: what the network is not sure of stays bit for bit, and what it is sure of goes", "[neural][engine][mouth]")
{
    const double fs = GENERATE (48000.0, 44100.0);
    const int n = 96000;
    INFO (fs << " Hz");
    const auto clean = voice (n, fs);
    const auto run = [&] (float presence, float gain, int& latency) {
        RepairEngine engine;
        engine.setParameters (with ({ { Param::MouthOn, 1 }, { Param::MouthEngine, 2 }, { Param::MouthReduction, 40 }, { Param::Networks, 2 } })); // since 0.3 it works in another way
        engine.prepare (fs, 512);
        engine.setNetwork (ModuleId::MouthDeClick, constantNetwork (gain, presence));
        engine.applyNow();
        engine.reset();
        latency = engine.latency();
        auto left = clean, right = clean;
        const ScopedAllocationCounter counter;
        for (int at = 0; at + 512 <= n; at += 512)
        {
            float* io[2] { left.data() + at, right.data() + at };
            engine.process (io, 2, nullptr, 512);
        }
        CHECK (counter.allocations() == 0);
        return left;
    };
    int latency = 0;
    const auto none = run (0.001f, 0.5f, latency);
    REQUIRE (latency == 3 * transformSize (fs) / 2);
    bool same = true;
    for (int i = latency; i < 95000; ++i)
        same = same && none[(size_t) i] == clean[(size_t) (i - latency)];
    CHECK (same);
    // Half of everything is a click, and there is one everywhere: half is left, and a hundredth of the rest.
    const auto all = run (0.95f, 0.5f, latency);
    double xy = 0.0, xx = 0.0;
    for (int i = 24000; i < 95000; ++i)
    {
        xy += (double) all[(size_t) i] * clean[(size_t) (i - latency)];
        xx += std::pow ((double) clean[(size_t) (i - latency)], 2.0);
    }
    CHECK (std::abs (xy / xx - (0.5 + 0.5 * 0.01)) < 0.01);
}

TEST_CASE ("Mouth De-Click in sessions of version 0.3: clicks that hang together go to the network, as far as Reduction lets them, and are seen", "[neural][engine][mouth]")
{
    const double fs = 48000.0;
    const int n = 144000, from = (int) (fs * (0.32 * 5 + 0.22 + 0.03)), length = (int) (0.048 * fs); // in a pause of voice()
    const auto hiss = gaussian (n, 9, 1.0e-4f);
    auto x = voice (n, fs);
    for (int i = 0; i < n; ++i)
        x[(size_t) i] += hiss[(size_t) i];
    for (const double at : { 0.0, 0.004, 0.009, 0.013, 0.019, 0.024, 0.028, 0.034, 0.039, 0.045 })
        for (int i = 0; i < 144; ++i)
            x[(size_t) (from + (int) (at * fs) + i)] += (float) (0.03 * std::exp (-i / (0.0007 * fs)) * std::sin (2.0 * 3.14159265358979 * 3100.0 * i / fs));
    const auto level = [&] (const std::vector<float>& s) {
        double e = 1.0e-20;
        for (int i = from; i < from + length; ++i)
            e += (double) s[(size_t) i] * s[(size_t) i];
        return 10.0 * std::log10 (e / length);
    };
    const auto run = [&] (double reduction, int& seen) {
        const auto p = with ({ { Param::MouthOn, 1 }, { Param::MouthEngine, 2 }, { Param::MouthReduction, reduction }, { Param::Networks, 3 } });
        RepairEngine e;
        e.setParameters (p);
        e.prepare (fs, 512);
        e.setNetwork (ModuleId::MouthDeClick, constantNetwork (0.5f, 0.95f)); // whoever asks it hears that half of everything is a click
        const auto y = render (p, x, x, fs, 512, &e).left;
        seen = 0;
        for (std::uint64_t i = 0; i < e.events().total(); ++i)
        {
            const auto q = e.events().at (i);
            seen += q.type == DefectType::Mouth && q.start < from + length && q.start + q.length > from ? 1 : 0;
        }
        return level (x) - level (y);
    };
    int all = 0, some = 0;
    const double most = run (40.0, all), less = run (6.0, some);
    INFO (most << " dB less, with 6 dB of Reduction " << less << "; " << all << " and " << some << " events");
    CHECK (most > 4.5);
    CHECK (less < 0.6 * most);
    CHECK (less > 1.0);
    CHECK (all > 0);
    CHECK (some > 0);
}

TEST_CASE ("With music the networks stay out: the signal processing works, with its own latency", "[neural][engine][content]")
{
    const double fs = 48000.0;
    const int n = 96000;
    const auto clean = voice (n, fs);
    const auto run = [&] (std::initializer_list<std::pair<Param, double>> settings, int& latency) {
        RepairEngine e;
        e.prepare (fs, 512);
        for (const auto id : { ModuleId::DeNoise, ModuleId::DeReverb, ModuleId::DeWind })
            e.setNetwork (id, constantNetwork (0.5f));
        const auto out = render (with (settings), clean, clean, fs, 512, &e);
        latency = out.latency;
        return out.left;
    };
    int a = 0, b = 0, c = 0;
    // The same engine settings, one with the networks chosen and one without.
    const auto music = run ({ { Param::Content, 1 }, { Param::NoiseOn, 1 }, { Param::NoiseMode, 4 }, { Param::ReverbOn, 1 }, { Param::ReverbEngine, 2 }, { Param::WindOn, 1 }, { Param::WindEngine, 1 } }, a);
    const auto plain = run ({ { Param::Content, 1 }, { Param::NoiseOn, 1 }, { Param::NoiseMode, 1 }, { Param::ReverbOn, 1 }, { Param::ReverbEngine, 0 }, { Param::WindOn, 1 }, { Param::WindEngine, 0 } }, b);
    CHECK (a == b);
    CHECK (music == plain);
    (void) run ({ { Param::Content, 0 }, { Param::NoiseOn, 1 }, { Param::NoiseMode, 4 } }, c);
    CHECK (c > 1024);
}

TEST_CASE ("Controls that are dimmed have no effect beside a network either", "[neural][engine][controls]")
{
    const double fs = 48000.0;
    const int n = 24000;
    auto x = voice (n, fs);
    const auto hiss = gaussian (n, 3, 0.004f);
    for (int i = 0; i < n; ++i)
        x[(size_t) i] = std::clamp (x[(size_t) i] + hiss[(size_t) i] + (i % 9000 == 4500 ? 0.3f : 0.0f), -0.22f, 0.22f);
    auto y = x;
    std::rotate (y.begin(), y.begin() + 11, y.end());
    struct Case
    {
        ModuleId module;
        Param on, list;
        int choice;
        bool two; // its networks hear two versions of the recording
    };
    int dimmed = 0;
    for (const auto& c : { Case { ModuleId::DeNoise, Param::NoiseOn, Param::NoiseMode, 4, false }, Case { ModuleId::DeNoise, Param::NoiseOn, Param::NoiseMode, 5, false }, Case { ModuleId::DeReverb, Param::ReverbOn, Param::ReverbEngine, 1, true },
                           Case { ModuleId::DeReverb, Param::ReverbOn, Param::ReverbEngine, 2, true }, Case { ModuleId::DeWind, Param::WindOn, Param::WindEngine, 1, false }, Case { ModuleId::DeWind, Param::WindOn, Param::WindEngine, 2, false },
                           Case { ModuleId::DePlosive, Param::PlosiveOn, Param::PlosiveEngine, 2, false }, Case { ModuleId::DeBleed, Param::BleedOn, Param::BleedModel, 3, false }, Case { ModuleId::DeClip, Param::ClipOn, Param::ClipMethod, 4, true },
                           Case { ModuleId::MouthDeClick, Param::MouthOn, Param::MouthEngine, 2, false } })
        for (const int quality : { 0, 1 })
            for (const int content : { 0, 1 })
                for (const int before : { 0, 1, 2 })
                {
                    if ((before == 1 && (c.module == ModuleId::DeClip || c.module == ModuleId::MouthDeClick)) || (before == 2 && c.module != ModuleId::MouthDeClick))
                        continue; // version 0.1 had no networks for them; from 0.2 to 0.3 the controls in use differ in one module only
                    const auto run = [&] (const ParamSet& p) {
                        RepairEngine e;
                        e.setParameters (p);
                        e.prepare (fs, 512);
                        if (before == 1)
                            e.setNetwork (c.module, constantNetwork (0.5f));
                        else
                        {
                            e.setNetwork (c.module, passingNetwork (false, 0, 2, c.two, false, Filter::Mean));
                            if (c.module != ModuleId::DeClip && c.module != ModuleId::MouthDeClick)
                                e.setNetwork (c.module, passingNetwork (true, 0, 1, c.two, false, Filter::Mean));
                            if (c.module == ModuleId::DeReverb)
                                e.setNetwork (c.module, passingNetwork (false, 0, 2, true, false, Filter::Mean), (int) kForMusic);
                        }
                        return render (p, x, y, fs, 512, &e);
                    };
                    const auto p = with ({ { c.on, 1 }, { c.list, c.choice }, { Param::Quality, quality }, { Param::Content, content }, { Param::Networks, before } });
                    std::vector<Param> idle;
                    for (int i = 0; i < kNumParams; ++i)
                        if (paramInfo ((Param) i).module == paramInfo (c.on).module && ! inUse ((Param) i, p))
                            idle.push_back ((Param) i);
                    if (idle.empty())
                        continue;
                    const auto base = run (p);
                    for (const bool top : { false, true })
                    {
                        auto all = p;
                        for (const auto q : idle)
                            all.set (q, top ? paramInfo (q).maximum : paramInfo (q).minimum);
                        const auto other = run (all);
                        dimmed += (int) idle.size();
                        const bool same = snrDb (base.left, other.left, 0, n) > 110.0;
                        INFO (paramInfo (c.list).id << " = " << c.choice << ", quality " << quality << ", content " << content << ", networks " << before << (top ? ", all at the top" : ", all at the bottom"));
                        CHECK (same);
                        if (! same) // which one was it
                            for (const auto q : idle)
                            {
                                auto one = p;
                                one.set (q, top ? paramInfo (q).maximum : paramInfo (q).minimum);
                                INFO (paramInfo (q).id);
                                CHECK (snrDb (base.left, run (one).left, 0, n) > 110.0);
                            }
                    }
                }
    CHECK (dimmed > 200);
}

TEST_CASE ("De-Reverb: a network made for music works with music, and only then", "[neural][engine][dereverb][content]")
{
    const int n = 48000;
    const auto clean = voice (n, 48000.0);
    const auto run = [&] (int content, int engine, bool forMusic, int& latency) {
        RepairEngine e;
        e.setParameters (with ({ { Param::ReverbOn, 1 }, { Param::ReverbEngine, engine }, { Param::ReverbTail, 40 }, { Param::ReverbAmount, 100 }, { Param::Content, content } }));
        e.prepare (48000.0, 256);
        if (forMusic)
            e.setNetwork (ModuleId::DeReverb, passingNetwork (false, 0, 2, true, true), (int) kForMusic); // gives back the recording as it came
        e.applyNow();
        e.reset();
        latency = e.latency();
        auto left = clean, right = clean;
        for (int at = 0; at + 256 <= n; at += 256)
        {
            float* io[2] { left.data() + at, right.data() + at };
            e.process (io, 2, nullptr, 256);
        }
        return left;
    };
    int latency = 0, plain = 0;
    for (const int engine : { 1, 2 })
    {
        const auto y = run (1, engine, true, latency);
        CHECK (latency == 1536);
        double error = 0.0, power = 1.0e-20;
        for (int i = 12000; i < 47000; ++i)
        {
            error += std::pow ((double) y[(size_t) i] - clean[(size_t) (i - latency)], 2.0);
            power += std::pow ((double) clean[(size_t) (i - latency)], 2.0);
        }
        CHECK (10.0 * std::log10 (error / power + 1.0e-20) < -80.0);
    }
    // The signal processing stays what it was, for music and for voices.
    for (const int content : { 0, 1, 2 })
        for (const int engine : { 0, 2 })
        {
            if (content > 0 && engine > 0)
                continue;
            const auto with = run (content, engine, true, latency), without = run (content, engine, false, plain);
            CHECK (latency == plain);
            CHECK (with == without);
        }
}

TEST_CASE ("A whisper goes to the signal processing, a noise in a long pause does not", "[neural][engine][whisper]")
{
    // To the shared analysis both are active sound without a pitch. What decides is whether the network hears somebody.
    const double fs = 48000.0;
    const int n = (int) (9.0 * fs), from = (int) (5.0 * fs);
    const auto sound = whispered (n, fs);
    const auto level = [&] (float presence, bool speech) {
        const auto x = speech ? voice (n, fs) : sound;
        RepairEngine e;
        e.prepare (fs, 512);
        e.setNetwork (ModuleId::DeNoise, constantNetwork (0.2f, presence));
        const auto y = render (with ({ { Param::NoiseOn, 1 }, { Param::NoiseMode, 4 }, { Param::NoiseReduction, 48 } }), x, x, fs, 512, &e);
        return rmsDb (y.left, from, n) - rmsDb (x, from, n);
    };
    const double somebody = level (0.9f, false), nobody = level (0.1f, false), voiced = level (0.9f, true);
    INFO ("whisper " << somebody << " dB, noise without anybody " << nobody << " dB, voice " << voiced << " dB");
    CHECK (somebody > nobody + 6.0); // the signal processing has most of the say
    CHECK (nobody < -13.0);  // the network alone: a gain of 0.2
    CHECK (voiced < -13.0);
}

TEST_CASE ("De-Reverb: network and prediction multiply, and nothing is lost on the way", "[neural][engine][dereverb]")
{
    // A network that lets everything pass leaves the work of the prediction; one that halves everything halves that.
    const double fs = 48000.0;
    const int n = (int) (6.0 * fs), from = (int) (3.0 * fs);
    const auto dry = voice (n, fs);
    std::vector<float> wet (dry);
    const auto noise = gaussian ((int) (0.8 * fs), 5, 1.0f);
    for (int i = (int) (0.02 * fs); i < (int) (0.8 * fs); i += 97) // a sparse room, 0.8 s
    {
        const float g = 0.12f * noise[(size_t) i] * (float) std::exp (-6.9 * i / (0.8 * fs));
        for (int k = i; k < n; ++k)
            wet[(size_t) k] += g * dry[(size_t) (k - i)];
    }
    const auto run = [&] (float gain, double quality) {
        RepairEngine e;
        e.prepare (fs, 512);
        e.setNetwork (ModuleId::DeReverb, constantNetwork (gain));
        return render (with ({ { Param::ReverbOn, 1 }, { Param::ReverbEngine, 2 }, { Param::ReverbTail, 40 }, { Param::Quality, quality } }), wet, wet, fs, 512, &e).left;
    };
    for (const double quality : { 0.0, 1.0 })
    {
        const auto whole = run (0.999f, quality), half = run (0.5f, quality);
        INFO ("quality " << quality << ": level against the input " << rmsDb (whole, from, n) - rmsDb (wet, from, n) << " dB, half " << rmsDb (half, from, n) - rmsDb (whole, from, n) << " dB");
        CHECK (rmsDb (whole, from, n) < rmsDb (wet, from, n) - 0.05);
        CHECK (rmsDb (whole, from, n) > rmsDb (wet, from, n) - 6.0);
        CHECK (std::abs (rmsDb (half, from, n) - rmsDb (whole, from, n) + 6.0) < 0.6);
        CHECK (snrDb (dry, whole, from, n) > snrDb (dry, wet, from, n));
    }
}

TEST_CASE ("De-Bleed: the reference first, then the network, and only where something leaks", "[neural][engine][bleed]")
{
    const double fs = 48000.0;
    const int n = (int) (6.0 * fs), from = (int) (3.0 * fs);
    const auto wanted = voice (n, fs), other = voice (n, fs, 210.0);
    std::vector<float> x (wanted);
    for (int i = 40; i < n; ++i)
        x[(size_t) i] += 0.4f * other[(size_t) (i - 40)];
    const auto run = [&] (double model, bool side) {
        RepairEngine e;
        e.prepare (fs, 512);
        e.setNetwork (ModuleId::DeBleed, constantNetwork (0.5f));
        return render (with ({ { Param::BleedOn, 1 }, { Param::BleedModel, model }, { Param::BleedLeakage, 40 } }), x, x, fs, 512, &e, side ? &other : nullptr).left;
    };
    const auto reference = run (0, true), both = run (4, true), alone = run (4, false);
    CHECK (snrDb (wanted, reference, from, n) > snrDb (wanted, x, from, n) + 3.0);
    // Nothing is known to leak: this network would halve everything, and has no say.
    CHECK (snrDb (x, alone, from, n) > 100.0);
    // Where both sources sound the network works on what the filter left; its half is found in the level.
    const double lowered = rmsDb (both, from, n) - rmsDb (reference, from, n);
    INFO ("the network lowers what the reference left by " << lowered << " dB");
    CHECK (lowered < -1.5);
    CHECK (lowered > -6.5);
}

TEST_CASE ("Two microphones in one file: channels that are not linked have a network each", "[neural][engine][channels]")
{
    // A network with random weights answers every input differently: any leak between the channels would show.
    const auto m = std::make_shared<NetworkModel> (*constantNetwork (0.5f));
    std::uint32_t seed = 7;
    const auto fill = [&seed] (Matrix& w, float size) {
        const auto r = gaussian ((int) w.w.size(), ++seed, 40.0f);
        for (size_t i = 0; i < w.w.size(); ++i)
            w.w[i] = (std::int8_t) std::clamp (r[i], -127.0f, 127.0f);
        std::fill (w.scale.begin(), w.scale.end(), size / 40.0f);
    };
    fill (m->enter.w, 0.2f);
    fill (m->gains.w, 0.4f);
    for (auto& g : m->core)
    {
        fill (g.input, 0.1f);
        fill (g.hidden, 0.05f);
    }
    const double fs = 48000.0;
    const int n = (int) (3.0 * fs);
    const auto a = voice (n, fs), b = voice (n, fs, 190.0);
    const auto run = [&] (const std::vector<float>& l, const std::vector<float>& r, double channels) {
        RepairEngine e;
        e.prepare (fs, 512);
        e.setNetwork (ModuleId::DeNoise, m);
        return render (with ({ { Param::NoiseOn, 1 }, { Param::NoiseMode, 4 }, { Param::NoiseChannels, channels } }), l, r, fs, 512, &e);
    };
    const auto left = run (a, a, 0), right = run (b, b, 0), apart = run (a, b, 1), linked = run (a, b, 0);
    CHECK (apart.left == left.left);
    CHECK (apart.right == right.right);
    CHECK_FALSE (linked.left == left.left);
    CHECK (rmsDb (left.left, 48000, n) < rmsDb (a, 48000, n) - 1.0);

    // The same voice on both sides at first: one network answers for both. When the sides part, the second one knows all that was before.
    auto later = a;
    std::copy (b.begin() + 60000, b.end(), later.begin() + 60000);
    const auto alone = run (later, later, 0), parted = run (a, later, 1);
    CHECK (parted.left == left.left);
    CHECK (parted.right == alone.right);
    RepairEngine e;
    e.setParameters (with ({ { Param::NoiseOn, 1 }, { Param::NoiseMode, 4 }, { Param::NoiseChannels, 1 } }));
    e.prepare (fs, 512);
    e.setNetwork (ModuleId::DeNoise, m);
    e.applyNow();
    e.reset();
    auto l = a, r = later;
    const ScopedAllocationCounter counter;
    for (int at = 0; at + 512 <= n; at += 512)
    {
        float* io[2] { l.data() + at, r.data() + at };
        e.process (io, 2, nullptr, 512);
    }
    CHECK (counter.allocations() == 0);
}
