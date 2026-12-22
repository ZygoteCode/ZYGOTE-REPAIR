#include "DSP/Core/Kernels.h"
#include "DSP/Neural/Features.h"
#include "DSP/Neural/Network.h"
#include "Support/AllocationCounter.h"
#include "Support/Signals.h"

#include <catch2/catch_test_macros.hpp>

#include <cstring>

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
        return std::vector<float> (f.get(), f.get() + NetworkFeatures::kCount);
    };
    NetworkFeatures a, b, c;
    for (auto* f : { &a, &b, &c })
        f->prepare (1025);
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
    INFO ("largest change with the level " << same << ", mean difference between the layouts " << layouts);
    CHECK (same < 0.05); // the floor of the logarithm shows in empty bands
    CHECK (layouts < 0.35);
}
