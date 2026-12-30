#include "Support/AllocationCounter.h"
#include "Support/EngineHelpers.h"
#include "Support/Signals.h"

#include <catch2/catch_test_macros.hpp>

#include <array>

using namespace zygote::test;

// De-Wind and De-Bleed on signals whose clean part is known: the defect has to go down, and a signal without the defect
// has to pass as it is.
namespace
{
constexpr double kPi = 3.14159265358979323846;

std::vector<float> plus (std::vector<float> a, const std::vector<float>& b)
{
    for (size_t i = 0; i < a.size(); ++i)
        a[i] += b[i];
    return a;
}

/** Turbulence: noise falling 12 dB per octave above 40 Hz, in slow gusts. */
std::vector<float> wind (int n, double fs, std::uint32_t seed, float rms)
{
    auto w = gaussian (n, seed, 1.0f);
    const double a = std::exp (-2.0 * kPi * 40.0 / fs), b = std::exp (-2.0 * kPi * 12.0 / fs);
    double y1 = 0, y2 = 0, dc = 0, energy = 1e-12;
    for (int i = 0; i < n; ++i)
    {
        y1 = a * y1 + (1 - a) * w[(size_t) i];
        y2 = a * y2 + (1 - a) * y1;
        dc = b * dc + (1 - b) * y2;
        const double gust = 0.55 + 0.45 * std::sin (2.0 * kPi * 0.6 * i / fs + 1.0);
        w[(size_t) i] = (float) ((y2 - dc) * gust);
        energy += (double) w[(size_t) i] * w[(size_t) i];
    }
    const float g = rms / (float) std::sqrt (energy / n);
    for (auto& v : w)
        v *= g;
    return w;
}

/** The source heard across the room: a delay, a few reflections and a short tail. */
std::vector<float> across (const std::vector<float>& x, double fs, float level)
{
    std::vector<float> h ((size_t) (0.11 * fs), 0.0f);
    const auto r = gaussian ((int) h.size(), 77, 1.0f);
    for (size_t i = (size_t) (0.012 * fs); i < h.size(); ++i)
        h[i] = 0.012f * r[i] * (float) std::exp (-(double) i / fs * 6.9 / 0.16);
    h[(size_t) (0.004 * fs)] = 1.0f;
    h[(size_t) (0.011 * fs)] = -0.4f;
    h[(size_t) (0.019 * fs)] = 0.3f;
    std::vector<float> y (x.size(), 0.0f);
    for (size_t i = 0; i < x.size(); ++i)
    {
        double s = 0.0;
        for (size_t k = 0; k < std::min (h.size(), i + 1); ++k)
            s += h[k] * x[i - k];
        y[i] = level * (float) s;
    }
    return y;
}

/** Bursts of noise with a thump: a drum loop, 3 hits per second. */
std::vector<float> drums (int n, double fs, float level, float snare = 0.5f)
{
    std::vector<float> y ((size_t) n);
    const auto w = gaussian (n, 5, 1.0f);
    const int period = (int) (fs / 3.0);
    for (int i = 1; i < n; ++i)
    {
        const double t = (i % period) / fs;
        y[(size_t) i] = level * (float) (snare * (w[(size_t) i] - w[(size_t) i - 1]) * std::exp (-t / 0.05) + 0.8 * std::sin (2 * kPi * 62.0 * t) * std::exp (-t / 0.06));
    }
    return y;
}

int samples (double seconds, double fs) { return (int) std::lround (seconds * fs); }
}

TEST_CASE ("De-Wind lowers turbulence and keeps the voice", "[dewind]")
{
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
        for (const int quality : { 0, 1, 2 })
        {
            if (fs != 48000.0 && quality != 1)
                continue;
            const int n = samples (6.0, fs), from = samples (1.0, fs);
            const auto clean = voice (n, fs), w = wind (n, fs, 11, 0.08f), other = wind (n, fs, 12, 0.08f);
            const auto l = plus (clean, w), r = plus (clean, other);
            const auto on = with ({ { Param::WindOn, 1 }, { Param::Quality, quality } });
            const auto mono = render (on, l, l, fs), stereo = render (on, l, r, fs);
            const double before = snrDb (clean, l, from, n);
            INFO (fs << " Hz, quality " << quality << ": " << before << " dB before, " << snrDb (clean, mono.left, from, n) << " dB after, stereo " << snrDb (clean, stereo.left, from, n));
            CHECK (snrDb (clean, mono.left, from, n) > before + 8.0);
            CHECK (snrDb (clean, stereo.left, from, n) > before + 8.0);
            CHECK (snrDb (clean, stereo.right, from, n) > snrDb (clean, r, from, n) + 8.0);
        }
}

TEST_CASE ("De-Wind passes a voice and a bass line without wind", "[dewind]")
{
    const double fs = 48000.0;
    const int n = samples (5.0, fs);
    std::vector<float> bass ((size_t) n, 0.0f);
    const double notes[] = { 41.2, 55.0, 49.0, 73.4, 61.7 };
    for (int i = 0; i < n; ++i)
    {
        const double t = std::fmod (i / fs, 0.5), f = notes[(int) (i / fs / 0.5) % 5];
        for (int h = 1; h < 8; ++h)
            bass[(size_t) i] += (float) (0.12 / std::pow (h, 1.5) * std::sin (2 * kPi * f * h * t) * std::exp (-t / 0.4) * std::min (1.0, t / 0.004));
    }
    const std::pair<const char*, std::vector<float>> cases[] = { { "voice", voice (n, fs) }, { "bass", bass } };
    for (const auto& [name, x] : cases)
    {
        const auto out = render (with ({ { Param::WindOn, 1 } }), x, x, fs);
        INFO (name << ": " << snrDb (x, out.left, 0, n) << " dB");
        CHECK (snrDb (x, out.left, 0, n) > 40.0);
    }
}

TEST_CASE ("De-Bleed cancels a source it knows from the side-chain", "[debleed]")
{
    const double fs = 48000.0;
    const int n = samples (8.0, fs), from = samples (3.0, fs);
    const auto clean = voice (n, fs), other = voice (n, fs, 210.0);
    std::vector<float> source (other.size(), 0.0f); // a second speaker with other syllables
    for (int i = samples (0.17, fs); i < n; ++i)
        source[(size_t) i] = other[(size_t) (i - samples (0.17, fs))] + 0.02f * gaussian (1, (std::uint32_t) i, 1.0f)[0];
    const auto leak = across (source, fs, 0.4f), mix = plus (clean, leak);
    const double before = snrDb (clean, mix, from, n);
    for (const int quality : { 0, 1, 2 })
    {
        const auto out = render (with ({ { Param::BleedOn, 1 }, { Param::Quality, quality } }), mix, mix, fs, 512, nullptr, &source);
        INFO ("quality " << quality << ": " << before << " dB before, " << snrDb (clean, out.left, from, n) << " dB after");
        CHECK (snrDb (clean, out.left, from, n) > before + (quality == 0 ? 6.0 : 10.0));
    }
    // The side-chain plays, but nothing of it is in the signal.
    const auto same = render (with ({ { Param::BleedOn, 1 } }), clean, clean, fs, 512, nullptr, &source);
    INFO ("no bleed: " << snrDb (clean, same.left, from, n) << " dB");
    CHECK (snrDb (clean, same.left, from, n) > 26.0);
    // No side-chain at all.
    const auto alone = render (with ({ { Param::BleedOn, 1 } }), mix, mix, fs);
    CHECK (snrDb (mix, alone.left, 0, n) > 90.0);
}

TEST_CASE ("De-Bleed: of two microphones in one file each keeps what is known about its own path while it is cut", "[debleed][edited]")
{
    const double fs = 48000.0;
    const int n = samples (20.0, fs), off = samples (6.0, fs), on = samples (14.0, fs);
    const auto cleanLeft = voice (n, fs), cleanRight = voice (n, fs, 180.0), source = gaussian (n, 77, 0.08f);
    auto left = cleanLeft, right = cleanRight;
    for (int i = 0; i < n; ++i)
    {
        left[(size_t) i] += i < 200 ? 0.0f : 0.5f * source[(size_t) (i - 200)];
        right[(size_t) i] += i < 330 ? 0.0f : 0.35f * source[(size_t) (i - 330)];
    }
    auto cut = left, late = left;
    std::fill (cut.begin() + off, cut.begin() + on, 0.0f);
    std::fill (late.begin(), late.begin() + off, 0.0f);
    const auto p = with ({ { Param::BleedOn, 1 } });
    const auto whole = render (p, left, right, fs, 512, nullptr, &source), edited = render (p, cut, right, fs, 512, nullptr, &source), entering = render (p, late, right, fs, 512, nullptr, &source);
    // Right behind the cut the left one is as clean as if nothing had been cut, and the other one has not noticed it.
    const int a = on + samples (0.1, fs), b = on + samples (1.5, fs);
    INFO ("left behind the cut: " << snrDb (cleanLeft, cut, a, b) << " dB came, " << snrDb (cleanLeft, edited.left, a, b) << " after, " << snrDb (cleanLeft, whole.left, a, b) << " without the cut");
    CHECK (snrDb (cleanLeft, whole.left, a, b) > snrDb (cleanLeft, left, a, b) + 10.0);
    CHECK (snrDb (cleanLeft, edited.left, a, b) > snrDb (cleanLeft, whole.left, a, b) - 2.0);
    INFO ("right: " << snrDb (cleanRight, edited.right, off, n) << " dB, " << snrDb (cleanRight, whole.right, off, n) << " without the cut");
    CHECK (snrDb (cleanRight, edited.right, off, n) > snrDb (cleanRight, whole.right, off, n) - 1.5);
    // One that comes in later is known a second and a half later, not when all the time before it has been forgotten.
    const int c = off + samples (1.5, fs), d = off + samples (4.0, fs);
    INFO ("left, coming in at 6 s: " << snrDb (cleanLeft, entering.left, c, d) << " dB, " << snrDb (cleanLeft, whole.left, c, d) << " if it was there from the start");
    CHECK (snrDb (cleanLeft, entering.left, c, d) > snrDb (cleanLeft, whole.left, c, d) - 6.0);
    CHECK (snrDb (cleanLeft, entering.left, c, d) > snrDb (cleanLeft, late, c, d) + 8.0);
}

TEST_CASE ("De-Bleed learns the spectra of the bleed", "[debleed]")
{
    const double fs = 48000.0;
    const int n = samples (4.0, fs), block = 512;
    const auto bleed = drums (n, fs, 0.1f);
    const auto p = with ({ { Param::BleedOn, 1 }, { Param::BleedModel, 1 } });
    zygote::repair::RepairEngine e;
    e.setParameters (p);
    e.prepare (fs, block);
    CHECK (snrDb (bleed, render (p, bleed, bleed, fs, block, &e).left, 0, n) > 90.0); // nothing learned: nothing removed

    auto learning = p;
    learning.set (Param::BleedLearn, 1);
    e.setParameters (learning);
    std::vector<float> l (bleed.begin(), bleed.end()), r = l;
    for (int at = 0; at + block <= samples (2.0, fs); at += block)
    {
        float* io[2] = { l.data() + at, r.data() + at };
        e.process (io, 2, nullptr, block);
    }
    const auto out = render (p, bleed, bleed, fs, block, &e);
    INFO ("bleed alone: " << rmsDb (bleed, n / 4, n) << " dB before, " << rmsDb (out.left, n / 4, n) << " dB after");
    CHECK (rmsDb (out.left, n / 4, n) < rmsDb (bleed, n / 4, n) - 9.0);
    const auto clean = voice (n, fs);
    const auto kept = render (p, clean, clean, fs, block, &e);
    INFO ("voice alone: " << snrDb (clean, kept.left, 0, n) << " dB");
    CHECK (snrDb (clean, kept.left, 0, n) > 12.0);
}

TEST_CASE ("De-Bleed closes while the voice is silent, without a side-chain", "[debleed]")
{
    const double fs = 48000.0;
    const int n = samples (6.0, fs);
    auto clean = voice (n, fs);
    for (int i = samples (3.0, fs); i < samples (5.0, fs); ++i)
        clean[(size_t) i] = 0.0f;
    // A kick: hits that resemble consonants pass on purpose.
    const auto mix = plus (clean, drums (n, fs, 0.1f, 0.0f));
    const auto out = render (with ({ { Param::BleedOn, 1 }, { Param::BleedModel, 2 } }), mix, mix, fs);
    const int a = samples (3.6, fs), b = samples (4.9, fs);
    INFO (rmsDb (mix, a, b) << " dB before, " << rmsDb (out.left, a, b) << " dB after");
    CHECK (rmsDb (out.left, a, b) < rmsDb (mix, a, b) - 12.0);
    CHECK (snrDb (mix, out.left, samples (1.0, fs), samples (2.9, fs)) > 15.0);
}

TEST_CASE ("De-Wind and De-Bleed do not allocate while processing", "[dewind][debleed]")
{
    const double fs = 48000.0;
    const int n = 512;
    const auto x = plus (voice (n * 60, fs), wind (n * 60, fs, 3, 0.05f)), side = gaussian (n * 60, 9, 0.05f);
    std::vector<float> l ((size_t) n), r ((size_t) n), s ((size_t) n), s2 ((size_t) n);
    for (int quality = 0; quality < 3; ++quality)
        for (int model = 0; model < 3; ++model)
        {
            zygote::repair::RepairEngine e;
            auto p = with ({ { Param::WindOn, 1 }, { Param::BleedOn, 1 }, { Param::BleedModel, model }, { Param::Quality, quality } });
            e.setParameters (p);
            e.prepare (fs, n);
            const ScopedAllocationCounter counter;
            for (int b = 0; b < 60; ++b)
            {
                p.set (Param::BleedLearn, model == 1 && b < 30 ? 1.0 : 0.0);
                e.setParameters (p);
                std::copy (x.begin() + b * n, x.begin() + (b + 1) * n, l.begin());
                std::copy (x.begin() + b * n, x.begin() + (b + 1) * n, r.begin());
                std::copy (side.begin() + b * n, side.begin() + (b + 1) * n, s.begin());
                std::copy (side.rbegin() + b * n, side.rbegin() + (b + 1) * n, s2.begin());
                float* io[2] = { l.data(), r.data() };
                const float* sc[2] = { s.data(), s2.data() };
                e.process (io, 2, sc, n);
            }
            CHECK (counter.allocations() == 0);
        }
}
