#include "Support/AllocationCounter.h"
#include "Support/EngineHelpers.h"
#include "Support/Signals.h"

#include "DSP/Core/Fft.h"

#include <catch2/catch_test_macros.hpp>

#include <array>

using namespace zygote::test;

// De-Reverb on a voice in rooms whose response is known: the tail between the syllables has to go down, the direct sound
// has to stay, and a dry voice has to stay almost as it is.
namespace
{
/** Direct sound, then exponentially decaying noise from 6 ms on; ratio: direct to reverberant energy, dB. */
std::vector<float> response (double fs, double t60, double ratioDb, std::uint32_t seed)
{
    const int n = (int) (1.1 * t60 * fs);
    auto h = gaussian (n, seed, 1.0f);
    double energy = 1e-12;
    for (int i = 0; i < n; ++i)
    {
        h[(size_t) i] *= i < (int) (0.006 * fs) ? 0.0f : (float) std::pow (10.0, -3.0 * i / fs / t60);
        energy += (double) h[(size_t) i] * h[(size_t) i];
    }
    const float g = (float) std::sqrt (std::pow (10.0, -ratioDb / 10.0) / energy);
    for (auto& v : h)
        v *= g;
    h[0] = 1.0f;
    return h;
}

std::vector<float> convolve (const std::vector<float>& x, const std::vector<float>& h)
{
    int size = 32;
    while (size < (int) (x.size() + h.size()))
        size *= 2;
    zygote::repair::RealFft fft;
    fft.prepare (size);
    std::vector<float> a ((size_t) size, 0.0f), b ((size_t) size, 0.0f), ar ((size_t) size / 2 + 1), ai (ar), br (ar), bi (ar);
    std::copy (x.begin(), x.end(), a.begin());
    std::copy (h.begin(), h.end(), b.begin());
    fft.forward (a.data(), ar.data(), ai.data());
    fft.forward (b.data(), br.data(), bi.data());
    for (size_t k = 0; k < ar.size(); ++k)
    {
        const float r = ar[k] * br[k] - ai[k] * bi[k], i = ar[k] * bi[k] + ai[k] * br[k];
        ar[k] = r;
        ai[k] = i;
    }
    fft.inverse (ar.data(), ai.data(), a.data());
    a.resize (x.size());
    return a;
}

int samples (double seconds, double fs) { return (int) std::lround (seconds * fs); }

/** Level in the gaps between the syllables of voice(), dB; the last 70 ms of each gap of 100 ms. */
double gapDb (const std::vector<float>& x, double fs, double from)
{
    double e = 1e-30;
    int count = 0;
    for (int k = (int) (from / 0.32) + 1; (k + 1) * 0.32 * fs < (double) x.size(); ++k)
        for (int i = samples (0.32 * k + 0.25, fs); i < samples (0.32 * (k + 1), fs); ++i, ++count)
            e += (double) x[(size_t) i] * x[(size_t) i];
    return 10.0 * std::log10 (e / count);
}
}

TEST_CASE ("De-Reverb lowers the tail between the syllables and keeps the voice", "[dereverb]")
{
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
        for (const int quality : { 0, 1, 2 })
        {
            if (fs != 48000.0 && quality != 1)
                continue;
            const int n = samples (8.0, fs), from = samples (4.0, fs);
            const auto dry = voice (n, fs);
            const auto h = response (fs, 0.6, 0.0, 21);
            auto early = h;
            std::fill (early.begin() + samples (0.05, fs), early.end(), 0.0f);
            const auto wet = convolve (dry, h), target = convolve (dry, early);
            const auto out = render (with ({ { Param::ReverbOn, 1 }, { Param::Quality, quality }, { Param::ReverbLevel, 0 } }), wet, wet, fs);
            const double before = snrDb (target, wet, from, n), after = snrDb (target, out.left, from, n), fall = gapDb (wet, fs, 4.0) - gapDb (out.left, fs, 4.0);
            INFO (fs << " Hz, quality " << quality << ": " << before << " dB before, " << after << " dB after, gaps " << fall << " dB lower");
            CHECK (fall > 6.0);
            CHECK (after > before);
            CHECK (rmsDb (out.left, from, n) > rmsDb (wet, from, n) - 4.0);
            CHECK (out.left == out.right);
        }
}

TEST_CASE ("De-Reverb gives back the loudness that went with the room", "[dereverb]")
{
    const double fs = 48000.0;
    const int n = samples (12.0, fs), from = samples (6.0, fs);
    const auto dry = voice (n, fs), wet = convolve (dry, response (fs, 0.9, -5.0, 33)); // the room is louder than the voice
    for (const int quality : { 0, 1 })
    {
        const auto kept = render (with ({ { Param::ReverbOn, 1 }, { Param::ReverbAmount, 100 }, { Param::Quality, quality } }), wet, wet, fs);
        const auto bare = render (with ({ { Param::ReverbOn, 1 }, { Param::ReverbAmount, 100 }, { Param::Quality, quality }, { Param::ReverbLevel, 0 } }), wet, wet, fs);
        const auto then = render (with ({ { Param::ReverbOn, 1 }, { Param::ReverbAmount, 100 }, { Param::Quality, quality }, { Param::Networks, 3 } }), wet, wet, fs);
        // The syllables alone: between them there is less, and there should be.
        const auto loudness = [&] (const std::vector<float>& v) {
            double e = 1.0e-20;
            int count = 0;
            for (int k = (int) (6.0 / 0.32) + 1; 0.32 * k + 0.2 < 12.0; ++k)
                for (int i = samples (0.32 * k + 0.03, fs); i < samples (0.32 * k + 0.2, fs); ++i, ++count)
                    e += (double) v[(size_t) i] * v[(size_t) i];
            return 10.0 * std::log10 (e / count);
        };
        INFO ("quality " << quality << ": " << loudness (wet) << " dB came, " << loudness (bare.left) << " without, " << loudness (kept.left) << " with Keep Level");
        CHECK (loudness (bare.left) < loudness (wet) - 1.0);
        CHECK (std::abs (loudness (kept.left) - loudness (wet)) < 1.0);
        CHECK (then.left == bare.left); // sessions of version 0.3 knew nothing of it
        CHECK (snrDb (bare.left, kept.left, from, n) < 60.0);
        // One gain, no pumping: against each other both versions differ by a factor only.
        double xy = 0.0, xx = 0.0, yy = 0.0;
        for (int i = from; i < n; ++i)
        {
            xy += (double) bare.left[(size_t) i] * kept.left[(size_t) i];
            xx += (double) bare.left[(size_t) i] * bare.left[(size_t) i];
            yy += (double) kept.left[(size_t) i] * kept.left[(size_t) i];
        }
        CHECK (xy * xy / (xx * yy) > 0.9995);
    }
}

TEST_CASE ("De-Reverb: nobody hears the voice where only the room is asked for, and two microphones have a loudness each", "[dereverb]")
{
    using zygote::repair::Common;
    using zygote::repair::commonParam;
    using zygote::repair::ModuleId;
    const double fs = 48000.0;
    const int n = samples (12.0, fs), from = samples (6.0, fs);
    const auto dry = voice (n, fs), wet = convolve (dry, response (fs, 0.9, -5.0, 33));
    const auto run = [&] (std::initializer_list<std::pair<Param, double>> more, const std::vector<float>& l, const std::vector<float>& r) {
        auto p = with ({ { Param::ReverbOn, 1 }, { Param::ReverbAmount, 100 } });
        for (const auto& [k, v] : more)
            p.set (k, v);
        return render (p, l, r, fs);
    };
    // What was taken out is the same with Keep Level and without it.
    for (const auto& listening : { std::pair { commonParam (ModuleId::DeReverb, Common::Listen), 1.0 }, std::pair { Param::Delta, 1.0 } })
        CHECK (run ({ listening, { Param::ReverbLevel, 1 } }, wet, wet).left == run ({ listening, { Param::ReverbLevel, 0 } }, wet, wet).left);
    // A close microphone and a distant one in one file.
    const auto both = run ({ { commonParam (ModuleId::DeReverb, Common::Channels), 1 } }, dry, wet);
    const double close = rmsDb (both.left, from, n) - rmsDb (dry, from, n), distant = rmsDb (both.right, from, n) - rmsDb (wet, from, n);
    const double linked = rmsDb (run ({}, dry, wet).left, from, n) - rmsDb (dry, from, n);
    INFO ("the close one " << close << " dB louder (" << linked << " with one gain for both), the distant one " << distant);
    CHECK (std::abs (close) < 0.5);
    CHECK (std::abs (distant) < 1.5);
}

TEST_CASE ("De-Reverb hardly touches a dry voice and nothing at zero amount", "[dereverb]")
{
    const double fs = 48000.0;
    const int n = samples (6.0, fs), from = samples (2.0, fs);
    const auto dry = voice (n, fs);
    const auto out = render (with ({ { Param::ReverbOn, 1 } }), dry, dry, fs);
    INFO ("dry voice: " << snrDb (dry, out.left, from, n) << " dB");
    CHECK (snrDb (dry, out.left, from, n) > 14.0);
    const auto wet = convolve (dry, response (fs, 0.8, 0.0, 4));
    const auto none = render (with ({ { Param::ReverbOn, 1 }, { Param::ReverbAmount, 0 } }), wet, wet, fs);
    INFO ("amount 0: " << snrDb (wet, none.left, from, n) << " dB");
    CHECK (snrDb (wet, none.left, from, n) > 60.0);
}

TEST_CASE ("De-Reverb for music does not cancel held notes", "[dereverb][music]")
{
    // A note that is held follows from its past exactly, as an echo does. The linear prediction would take it out.
    const double fs = 48000.0;
    const int n = (int) (8.0 * fs), from = (int) (3.0 * fs);
    const auto notes = plucked (n, fs);
    const auto change = [&] (double content) {
        const auto y = render (with ({ { Param::ReverbOn, 1 }, { Param::Content, content } }), notes, notes, fs);
        return -snrDb (notes, y.left, from, n);
    };
    const double music = change (1), mixed = change (2);
    INFO ("change of dry chords: music " << music << " dB, mixed " << mixed << " dB, voice " << change (0) << " dB");
    CHECK (music < -12.0);
    CHECK (mixed < -12.0);
    CHECK (music < change (0) - 8.0);
}

TEST_CASE ("The bank of rooms tells short from long decays", "[dereverb]")
{
    const double fs = 48000.0;
    const int n = samples (10.0, fs);
    const auto dry = voice (n, fs);
    double last = 0.0;
    for (const double t60 : { 0.25, 0.6, 1.4 })
    {
        const auto wet = convolve (dry, response (fs, t60, 0.0, 8));
        zygote::repair::RepairEngine e;
        const auto p = with ({ { Param::ReverbOn, 1 }, { Param::ReverbMode, 1 } }); // Music: without the linear stage
        e.setParameters (p);
        e.prepare (fs, 512);
        (void) render (p, wet, wet, fs, 512, &e);
        const double seen = e.telemetry().value[(size_t) zygote::repair::ModuleId::DeReverb];
        INFO ("room " << t60 << " s, seen " << seen << " s");
        CHECK (seen > last);
        CHECK (seen > t60 / 2.2);
        CHECK (seen < t60 * 2.2);
        last = seen;
    }
}

TEST_CASE ("De-Reverb: width, modes, and no allocation", "[dereverb]")
{
    const double fs = 48000.0;
    const int n = samples (2.0, fs), block = 512;
    const auto dry = voice (n, fs);
    const auto l = convolve (dry, response (fs, 0.7, 0.0, 1)), r = convolve (dry, response (fs, 0.7, 0.0, 2));
    const auto narrow = render (with ({ { Param::ReverbOn, 1 }, { Param::ReverbWidth, 0 } }), l, r, fs);
    CHECK (snrDb (narrow.left, narrow.right, 0, n) > 80.0);

    zygote::repair::RepairEngine e;
    e.setParameters (with ({ { Param::ReverbOn, 1 } }));
    e.prepare (fs, block);
    std::vector<float> a ((size_t) block), b ((size_t) block);
    std::size_t made = 0;
    bool finite = true;
    for (int mode = 0; mode < 6; ++mode)
        for (const int quality : { 0, 1, 2 })
        {
            const auto p = with ({ { Param::ReverbOn, 1 }, { Param::ReverbMode, mode }, { Param::Quality, quality } });
            const ScopedAllocationCounter counter;
            e.setParameters (p);
            for (int k = 0; k < 40; ++k)
            {
                std::copy (l.begin() + k * block, l.begin() + (k + 1) * block, a.begin());
                std::copy (r.begin() + k * block, r.begin() + (k + 1) * block, b.begin());
                float* io[2] = { a.data(), b.data() };
                e.process (io, 2, nullptr, block);
                for (const float v : a)
                    finite = finite && std::isfinite (v) && std::abs (v) < 4.0f;
            }
            made += counter.allocations();
        }
    CHECK (made == 0);
    CHECK (finite);
}
