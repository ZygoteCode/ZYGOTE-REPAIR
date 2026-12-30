#include "Support/AllocationCounter.h"
#include "DSP/Impulse/ImpulseRepair.h"
#include "DSP/Modules/SmackFinder.h"
#include "DSP/Zyda/Engine/ZNSE/Models/NeuralModels.h"
#include "DSP/Zyda/Engine/ZNSE/NeuralFrontEnd.h"
#include "Support/EngineHelpers.h"
#include "Support/Signals.h"
#include "Support/ZnseGolden.h"
#include "Support/ZydaGolden.h"

#include <catch2/catch_test_macros.hpp>

using namespace zygote::test;

// Events of a voice recording: plosives, sibilants, breaths, mouth clicks. Every module has to take out most of the
// defect and to leave a voice without it exactly as it was.
namespace
{
constexpr double kPi = 3.14159265358979323846;

std::vector<float> plus (std::vector<float> a, const std::vector<float>& b)
{
    for (size_t i = 0; i < a.size(); ++i)
        a[i] += b[i];
    return a;
}

int samples (double seconds, double fs) { return (int) std::lround (seconds * fs); }

/** The syllables of voice() last 220 ms and start every 320 ms: pause k starts at 0.32 k + 0.22 s. */
double pause (int k) { return 0.32 * k + 0.22; }
}

TEST_CASE ("De-Plosive takes the air blast out of a voice and nothing else", "[deplosive]")
{
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
    for (const float engine : { 0.0f, 1.0f }) // spectral, filter
    {
        const int n = samples (6.0, fs);
        const auto clean = voice (n, fs);
        std::vector<float> blast ((size_t) n, 0.0f);
        const int length = samples (0.075, fs);
        for (const int k : { 5, 9, 13, 16 })
            for (int i = 0; i < length; ++i)
            {
                const double t = i / fs;
                blast[(size_t) (samples (pause (k) + 0.02, fs) + i)] += (float) (0.5 * std::min (1.0, t / 0.004) * std::exp (-t / 0.02) * std::sin (2.0 * kPi * 45.0 * t));
            }
        const auto noisy = plus (clean, blast);
        const auto settings = with ({ { Param::PlosiveOn, 1 }, { Param::PlosiveEngine, engine } });
        const auto out = render (settings, noisy, noisy, fs);
        for (const int k : { 5, 9, 13, 16 })
        {
            const int a = samples (pause (k) + 0.01, fs), b = a + length + samples (0.02, fs);
            INFO (fs << " Hz, engine " << engine << ", event " << k << ": " << rmsDb (noisy, a, b) << " dB before, " << rmsDb (out.left, a, b) << " dB after");
            CHECK (rmsDb (out.left, a, b) < rmsDb (noisy, a, b) - 10.0);
        }
        // Without a burst: the filter returns the very same samples, the spectrum the rounding of its transforms.
        const auto same = render (settings, clean, clean, fs);
        std::vector<float> change ((size_t) n);
        for (int i = 0; i < n; ++i)
            change[(size_t) i] = same.left[(size_t) i] - clean[(size_t) i];
        CHECK (rmsDb (change, 0, n) < (engine > 0.0f ? -190.0 : -120.0));
    }
}

TEST_CASE ("De-Ess lowers strong sibilants in every mode and spares normal ones", "[deess]")
{
    const double fs = 48000.0;
    const int n = samples (5.0, fs);
    const auto clean = voice (n, fs);
    std::vector<float> strong ((size_t) n, 0.0f), soft ((size_t) n, 0.0f);
    for (int k = 3; k < 14; k += 2)
    {
        burst (strong, samples (pause (k) + 0.002, fs), samples (0.095, fs), 6500.0, 2500.0, fs, 0.32f, (std::uint32_t) k);
        burst (soft, samples (pause (k) + 0.002, fs), samples (0.095, fs), 6500.0, 2500.0, fs, 0.025f, (std::uint32_t) k);
    }
    for (int mode = 0; mode < 6; ++mode)
    {
        // Noise from a formula is no S to a network that has only heard people: the detector of rules and descriptors is asked here.
        const auto p = with ({ { Param::EssOn, 1 }, { Param::EssMode, mode }, { Param::EssEngine, 2 } });
        const auto x = plus (clean, strong), y = plus (clean, soft);
        const auto a = render (p, x, x, fs), b = render (p, y, y, fs);
        const int from = samples (pause (5) + 0.02, fs), to = samples (pause (5) + 0.08, fs);
        INFO ("mode " << mode << ": strong " << rmsDb (x, from, to) << " -> " << rmsDb (a.left, from, to) << ", soft " << rmsDb (y, from, to) << " -> " << rmsDb (b.left, from, to));
        CHECK (rmsDb (a.left, from, to) < rmsDb (x, from, to) - (mode == 1 ? 3.0 : 5.0)); // Adaptive is the careful one
        CHECK (rmsDb (b.left, from, to) > rmsDb (y, from, to) - 1.0);
        // The vowel after the sibilant.
        const int va = samples (0.32 * 6 + 0.08, fs), vb = samples (0.32 * 6 + 0.2, fs);
        CHECK (snrDb (x, a.left, va, vb) > 35.0);
        if (mode < 4 && mode != 1)
            CHECK (a.latency == samples (0.005, fs));
    }
}

TEST_CASE ("The sibilance engine gives the output of ZYGOTE DEESS", "[deess]")
{
    // The signal of Analysis/Python/zyda_golden.py: vowels of 0.3 s and hisses of 0.12 s.
    const int n = 96000, step = 251;
    std::vector<float> x ((size_t) n);
    std::uint64_t state = 12345;
    double before = 0.0;
    for (int i = 0; i < n; ++i)
    {
        state = (state * 1103515245ull + 12345ull) % (1ull << 31);
        const double noise = (double) state / (double) (1 << 30) - 1.0, t = i / 48000.0, u = std::fmod (t, 0.45);
        double v = 0.0;
        if (u < 0.3)
        {
            for (int k = 1; k <= 20; ++k)
                v += std::sin (2.0 * kPi * 130.0 * k * t) / k;
            v *= 0.08 * std::sin (kPi * u / 0.3);
        }
        else if (u > 0.31 && u < 0.43)
            v = 0.16 * (noise - before) * std::sin (kPi * (u - 0.31) / 0.12);
        x[(size_t) i] = (float) v;
        before = noise;
    }
    const auto check = [&] (int mode, const float* golden, int count) {
        const auto p = with ({ { Param::EssOn, 1 }, { Param::EssMode, mode }, { Param::EssEngine, 2 } }); // Classic
        const auto out = render (p, x, x, 48000.0);
        double worst = 0.0, loudest = 0.0;
        for (int k = 0; k < count && k * step < n; ++k)
        {
            worst = std::max (worst, (double) std::abs (out.left[(size_t) (k * step)] - golden[k]));
            loudest = std::max (loudest, (double) std::abs (golden[k]));
        }
        INFO ("mode " << mode << ": largest difference " << worst << ", largest sample " << loudest << ", change " << -snrDb (x, out.left, 0, n) << " dB");
        CHECK (loudest > 0.05);
        CHECK (worst < 2.0e-5);
        CHECK (snrDb (x, out.left, 0, n) < 40.0); // it did something
    };
    check (0, kZydaLeveler, (int) std::size (kZydaLeveler));
    check (1, kZydaAdaptive, (int) std::size (kZydaAdaptive));
}

TEST_CASE ("De-Ess: three detectors, and sessions of version 0.3 keep theirs", "[deess]")
{
    const double fs = 48000.0;
    const int n = samples (5.0, fs);
    const auto clean = voice (n, fs);
    std::vector<float> strong ((size_t) n, 0.0f);
    for (int k = 3; k < 14; k += 2)
        burst (strong, samples (pause (k) + 0.002, fs), samples (0.095, fs), 6500.0, 2500.0, fs, 0.32f, (std::uint32_t) k);
    const auto x = plus (clean, strong);
    std::array<Rendered, 3> out;
    for (int engine = 0; engine < 3; ++engine) // Neural, Studio, Classic
    {
        out[(size_t) engine] = render (with ({ { Param::EssOn, 1 }, { Param::EssEngine, engine } }), x, x, fs);
        const auto& y = out[(size_t) engine];
        const int from = samples (pause (7) + 0.02, fs), to = samples (pause (7) + 0.08, fs), va = samples (0.32 * 8 + 0.08, fs), vb = samples (0.32 * 8 + 0.2, fs);
        INFO ("detector " << engine << ": " << rmsDb (x, from, to) << " -> " << rmsDb (y.left, from, to) << " dB, " << y.latency << " samples of latency");
        if (engine == 2) // the networks have only heard people, and leave noise from a formula alone; on people they are measured by examsibilants (docs/validation/module_results.md)
            CHECK (rmsDb (y.left, from, to) < rmsDb (x, from, to) - 3.0);
        CHECK (snrDb (x, y.left, va, vb) > 35.0);
    }
    CHECK (out[0].latency == out[2].latency);         // Neural costs no time
    CHECK (out[1].latency > samples (0.12, fs));      // Studio hears every sibilant to its end
    CHECK (out[1].latency < samples (0.20, fs));
    for (const int engine : { 0, 1 })
    {
        const auto then = render (with ({ { Param::EssOn, 1 }, { Param::EssEngine, engine }, { Param::Networks, 3 } }), x, x, fs);
        CHECK (then.left == out[2].left);
        CHECK (then.latency == out[2].latency);
    }
}

TEST_CASE ("De-Ess: the networks give the numbers they gave where they were trained", "[deess][neural]")
{
    // The input of ZYGOTE DEESS, Research/Python/zn/export.py: a generator behind slow averages. The answers are those of PyTorch.
    namespace dsp = zygote::dsp;
    const auto worst = [] (const dsp::TemporalWeights& w, int lag, const double (&expected)[3][28]) {
        dsp::TemporalNet net;
        net.prepare (w);
        std::uint32_t v = 1;
        std::array<double, dsp::NeuralFrontEnd::kInputs> state {};
        std::array<float, dsp::NeuralFrontEnd::kInputs> x {};
        double error = 0.0;
        size_t row = 0;
        for (int t = 0; t < ::golden::kFrames; ++t)
        {
            for (size_t i = 0; i < state.size(); ++i)
            {
                v = 1664525u * v + 1013904223u;
                state[i] += 0.2 * ((double) (v >> 8) / 8388608.0 - 1.0 - state[i]);
                x[i] = (float) (2.0 * state[i]);
            }
            net.advance (x.data());
            if (t == 300 || t == 511 || t == 639)
            {
                std::array<float, 32> o {};
                net.read (lag, o.data());
                for (size_t i = 0; i < 28; ++i)
                    error = std::max (error, std::abs (o[i] - expected[row][i]));
                ++row;
            }
        }
        return error;
    };
    REQUIRE (dsp::models::liveWeights().valid);
    REQUIRE (dsp::models::studioWeights().valid);
    CHECK (worst (dsp::models::liveWeights(), ::golden::kLiveLag, ::golden::kLive) < 2.0e-3);
    CHECK (worst (dsp::models::studioWeights(), ::golden::kStudioLag, ::golden::kStudio) < 2.0e-3);
}

TEST_CASE ("De-Breath: natural, controlled and removed breaths", "[debreath]")
{
    const double fs = 48000.0;
    const int n = samples (9.0, fs);
    auto clean = voice (n, fs);
    // Phrases of 1.6 s with pauses of 0.9 s; a breath of 0.4 s in each pause.
    for (int i = 0; i < n; ++i)
        if (std::fmod (i / fs, 2.5) > 1.58)
            clean[(size_t) i] = 0.0f;
    const auto room = gaussian (n, 5, 3.0e-5f);
    std::vector<float> breath ((size_t) n, 0.0f);
    for (int k = 0; k < 3; ++k)
        burst (breath, samples (2.5 * k + 1.85, fs), samples (0.4, fs), 1700.0, 1800.0, fs, 0.05f, (std::uint32_t) (k + 1));
    const auto x = plus (plus (clean, room), breath), y = plus (clean, room);
    const int from = samples (2.5 + 1.95, fs), to = samples (2.5 + 2.15, fs);
    const double before = rmsDb (x, from, to);
    for (int quality = 0; quality < 3; ++quality)
        for (int mode = 0; mode < 3; ++mode)
        {
            const auto p = with ({ { Param::BreathOn, 1 }, { Param::BreathMode, mode }, { Param::Quality, quality } });
            const auto out = render (p, x, x, fs);
            const double after = rmsDb (out.left, from, to);
            INFO ("quality " << quality << ", mode " << mode << ": " << before << " -> " << after << " dB, latency " << out.latency);
            CHECK (after < before - (mode == 0 ? 3.0 : (mode == 1 ? 9.0 : 20.0)));
            // No hole: a removed breath leaves the tone of the room.
            CHECK (after > rmsDb (room, from, to) - 8.0);
            const auto same = render (p, y, y, fs);
            CHECK (snrDb (y, same.left, 0, n) > 50.0);
        }
}

TEST_CASE ("De-Breath takes the breath before the first word, also after the rumble of a studio", "[debreath][start]")
{
    const double fs = 48000.0;
    const int n = samples (4.0, fs), begin = samples (1.2, fs);
    const auto speech = voice (n - begin, fs);
    std::vector<float> clean ((size_t) n, 0.0f);
    std::copy (speech.begin(), speech.end(), clean.begin() + begin);
    // Rumble at 65 Hz, 40 dB below the voice: with a pitch of its own it passed for a quiet voice, and the breath for something louder than it.
    const auto rumble = sine (n, 65.0, fs, 0.0014f);
    clean = plus (clean, rumble);
    auto x = clean;
    burst (x, samples (0.7, fs), samples (0.4, fs), 1600.0, 2600.0, fs, 0.03f, 5);
    const auto y = render (with ({ { Param::BreathOn, 1 } }), x, x, fs);
    const int a = samples (0.76, fs), b = samples (1.04, fs);
    INFO ("breath " << rmsDb (x, a, b) << " -> " << rmsDb (y.left, a, b) << " dB; the voice after it " << snrDb (clean, y.left, begin + samples (0.05, fs), n));
    CHECK (rmsDb (y.left, a, b) < rmsDb (x, a, b) - 12.0);
    CHECK (snrDb (clean, y.left, begin + samples (0.05, fs), n) > 35.0);
}

TEST_CASE ("De-Breath: from the first breath on nothing goes below the level of the room", "[debreath][room]")
{
    // A recording that begins with the tone of its room, 60 dB below the voice, and with a breath after 0.3 s: nobody has had the time to record that tone. Until now it left a hole
    // of 12 to 40 dB, and a hole is heard as well as a breath.
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
        for (const int quality : { 0, 1, 2 })
        {
            const int n = samples (4.0, fs), begin = samples (1.1, fs);
            const auto speech = voice (n - begin, fs);
            const auto room = gaussian (n, 21, 1.2e-4f);
            auto clean = room;
            for (int i = begin; i < n; ++i)
                clean[(size_t) i] += speech[(size_t) (i - begin)];
            auto x = clean;
            burst (x, samples (0.3, fs), samples (0.42, fs), 1600.0, 2200.0, fs, 0.02f, 4);
            const auto y = render (with ({ { Param::BreathOn, 1 }, { Param::Quality, quality } }), x, x, fs);
            const int step = samples (0.02, fs);
            const double floor = rmsDb (room, 0, begin);
            double lowest = 0.0;
            for (int i = samples (0.1, fs); i + step < begin; i += step)
                lowest = std::min (lowest, rmsDb (y.left, i, i + step));
            const int a = samples (0.42, fs), b = samples (0.62, fs);
            INFO (fs << " Hz, quality " << quality << ": room " << floor << " dB, breath " << rmsDb (x, a, b) << " -> " << rmsDb (y.left, a, b) << ", the quietest 20 ms " << lowest);
            CHECK (lowest > floor - (fs > 88200.0 ? 8.0 : 5.0)); // half of that noise lies above 20 kHz, where no level is taken
            CHECK (rmsDb (y.left, a, b) < (quality == 0 ? rmsDb (x, a, b) - 12.0 : floor + 8.0));
            CHECK (snrDb (clean, y.left, begin + samples (0.05, fs), n) > 35.0);
        }
}

TEST_CASE ("De-Breath: the tail of a word in a room is not the tone of the room", "[debreath]")
{
    // Phrases of 1.5 s, half a second between them, never silent: the room rings on. Only the first second and a half is quiet.
    const double fs = 48000.0;
    const int n = samples (8.0, fs), quiet = samples (1.5, fs);
    auto x = voice (n, fs);
    const auto room = gaussian (n, 5, 1.0e-4f), ringing = gaussian (n, 6, 0.012f);
    std::vector<float> breath ((size_t) n, 0.0f);
    for (int i = 0; i < n; ++i)
    {
        const double t = std::fmod (i / fs - 1.5 + 2.0, 2.0);
        x[(size_t) i] = (i < quiet || t > 1.5 ? 0.0f : x[(size_t) i]) + room[(size_t) i] + (i < quiet ? 0.0f : ringing[(size_t) i]);
    }
    for (int k = 0; k < 3; ++k)
        burst (breath, samples (1.5 + 2.0 * k + 1.56, fs), samples (0.36, fs), 1700.0, 1800.0, fs, 0.06f, (std::uint32_t) (k + 1));
    x = plus (x, breath);
    const int from = samples (5.16, fs), to = samples (5.36, fs);
    const auto now = render (with ({ { Param::BreathOn, 1 }, { Param::BreathMode, 1 }, { Param::BreathReduction, 18 } }), x, x, fs);
    const auto then = render (with ({ { Param::BreathOn, 1 }, { Param::BreathMode, 1 }, { Param::BreathReduction, 18 }, { Param::Networks, 1 } }), x, x, fs);
    const double before = rmsDb (x, from, to), after = rmsDb (now.left, from, to), old = rmsDb (then.left, from, to);
    INFO (before << " -> " << after << " dB, with the rule of version 0.1 " << old << " dB");
    CHECK (after < before - 7.0);
    CHECK (old > before - 5.0); // sessions of that version keep their sound
}

TEST_CASE ("The finder of smacks answers like the network that was trained", "[mouth][smack]")
{
    // Levels out of a generator that every language has; the answers are those of ML/zygote_ml/smack.py (PyTorch).
    struct Row
    {
        bool live;
        std::array<float, 6> expected;
    };
    for (const auto& row : { Row { true, { -7.4381f, -5.9128f, -9.7444f, -7.0787f, -6.952f, -11.731f } }, Row { false, { -5.1752f, -5.5471f, -7.996f, -6.9876f, -7.0815f, -7.5071f } } })
    {
        zygote::repair::SmackFinder finder;
        finder.use (row.live);
        finder.reset();
        std::uint64_t seed = 12345;
        int step = 0;
        size_t at = 0;
        for (int f = 0; f < 800; ++f)
        {
            std::array<float, 12> levels;
            for (auto& l : levels)
            {
                seed = (1103515245ull * seed + 12345ull) % (1ull << 31);
                l = (float) (-90.0 + 30.0 * ((double) seed / (double) (1ull << 31)) + ((f / 40) % 5 == 2 ? 30.0 : 0.0));
            }
            if (! finder.push (levels.data(), 32.0 / 48000.0))
                continue;
            // The answer belongs to the step ahead() steps before the newest one, and so does that of the other network.
            for (const int k : { 60, 85, 110, 135, 160, 199 })
                if (step == k)
                {
                    INFO ("step " << k << (row.live ? ", Live" : ", Balanced and Studio"));
                    CHECK (std::abs (finder.answer() - row.expected[at]) < 0.02f);
                    ++at;
                }
            ++step;
        }
        CHECK (step == 200);
    }
}

TEST_CASE ("Mouth De-Click takes a whole smack down to the room, and nothing of the words", "[mouth][smack]")
{
    // Lips that open: two spikes, noise for 60 ms between them. Too long and too loose to be rebuilt sample by sample. (Noise from a formula is not what the network has learned from: it
    // is asked to suspect everything. What is tested here is where the sound goes, not whether it is found; that is measured on people, see ML/zygote_ml/smack.py.)
    const double fs = 48000.0;
    const int n = samples (8.0, fs), quiet = samples (0.7, fs);
    auto x = voice (n, fs);
    const auto room = gaussian (n, 9, 1.0e-4f), noise = gaussian (n, 4, 1.0f);
    std::vector<double> places { 3.0, 5.0, 7.0 };
    for (int i = 0; i < n; ++i)
    {
        const double t = i / fs;
        for (const double p : places)
            if (t > p - 0.35 && t < p + 0.35)
                x[(size_t) i] = 0.0f;
        x[(size_t) i] += room[(size_t) i];
    }
    const auto clean = x;
    for (const double p : places)
        for (int i = 0; i < samples (0.065, fs); ++i)
        {
            const double t = i / fs;
            const double envelope = std::exp (-t / 0.0015) + 0.12 * std::sin (kPi * t / 0.065) + (t > 0.045 ? 0.8 * std::exp (-(t - 0.045) / 0.002) : 0.0);
            x[(size_t) (samples (p, fs) + i)] += (float) (0.03 * envelope * noise[(size_t) (samples (p, fs) + i)]);
        }
    for (int quality = 0; quality < 3; ++quality)
    {
        const auto out = render (with ({ { Param::MouthOn, 1 }, { Param::Quality, quality }, { Param::MouthSensitivity, 100 } }), x, x, fs);
        const auto old = render (with ({ { Param::MouthOn, 1 }, { Param::Quality, quality }, { Param::MouthSensitivity, 100 }, { Param::Networks, 3 } }), x, x, fs);
        for (const double p : places)
        {
            const int a = samples (p - 0.001, fs), b = samples (p + 0.066, fs);
            INFO ("quality " << quality << ", at " << p << " s: " << rmsDb (x, a, b) << " -> " << rmsDb (out.left, a, b) << " dB, the room " << rmsDb (clean, a, b) << ", version 0.3 " << rmsDb (old.left, a, b));
            CHECK (rmsDb (out.left, a, b) < rmsDb (clean, a, b) + 6.0);
            CHECK (rmsDb (out.left, a, b) > rmsDb (clean, a, b) - 4.0); // no hole either
        }
        CHECK (snrDb (clean, out.left, quiet, samples (2.6, fs)) > 35.0);
    }
}

TEST_CASE ("What is laid in the place of a click is never louder than what was there", "[mouth][given]")
{
    // The release of a T: a spike, and behind it next to nothing before the vowel. Told to repair what comes after the spike, the model took the spike for a part of the voice and swung
    // as far as the spike itself: a thump of 0.7 where there had been silence.
    const double fs = 48000.0;
    const int n = 48000, at = 30000;
    const auto hiss = gaussian (n, 3, 1.0e-4f);
    double loudest = 0.0;
    int repaired = 0;
    for (int kind = 0; kind < 12; ++kind)
    {
        auto x = hiss;
        for (int i = 0; i < 400; ++i)
            x[(size_t) (at + i)] += (float) (0.35 * std::exp (-i / (3.0 + kind)) * std::cos (0.02 * (1 + kind) * i) + 0.02 * std::exp (-i / 150.0) * std::sin ((2.0 * kPi) * 180.0 * i / fs));
        for (int i = at + 600; i < n; ++i)
            x[(size_t) i] += (float) (0.2 * std::sin ((2.0 * kPi) * 120.0 * (i - at - 600) / fs) * std::min (1.0, (i - at - 600) / 400.0));
        zygote::repair::ImpulseRepair engine;
        engine.prepare (fs, 64, 2049, 800, 4000, 721);
        zygote::repair::ImpulseSettings s;
        s.given = true;
        s.order = 48;
        s.window = 1536;
        s.history = 720;
        s.hop = 32;
        s.maxGap = 481;
        s.after = 672;
        s.threshold = 1.0f;
        s.replace = 0.5f;
        engine.configure (s);
        auto y = x;
        const int from = at + 8 + 4 * kind, length = 150;
        for (int i = 0; i < n; i += 32)
        {
            if (i == at + 320 - at % 32)
                engine.give (0, from, length);
            float* io[1] = { y.data() + i };
            engine.process (io, 1, 32, [] (int) { return 0; }, [&] (const zygote::repair::ImpulseEvent&, int) { ++repaired; });
        }
        const int late = s.latency();
        double was = 1.0e-12, is = 0.0;
        for (int i = from - 60; i < from + length + 60; ++i)
        {
            was = std::max (was, (double) std::abs (x[(size_t) i]));
            is = std::max (is, (double) std::abs (y[(size_t) (i + late)]));
        }
        loudest = std::max (loudest, is / was);
    }
    INFO ("loudest answer against what was there: " << loudest << ", " << repaired << " of 12 repaired");
    CHECK (loudest <= 1.05);
}

TEST_CASE ("Mouth De-Click removes clicks in the pauses and keeps the voice", "[mouth]")
{
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
    {
        const int n = samples (6.0, fs);
        const auto clean = plus (voice (n, fs), gaussian (n, 9, 1.0e-4f));
        std::vector<float> clicks ((size_t) n, 0.0f);
        const int length = samples (0.003, fs);
        for (const int k : { 5, 8, 11, 14 })
            for (int i = 0; i < length; ++i)
            {
                const double t = i / fs;
                clicks[(size_t) (samples (pause (k) + 0.045, fs) + i)] += (float) (0.03 * std::exp (-t / 0.0007) * std::sin (2.0 * kPi * 3100.0 * t));
            }
        const auto x = plus (clean, clicks);
        for (int quality = 0; quality < 3; ++quality)
        {
            const auto p = with ({ { Param::MouthOn, 1 }, { Param::Quality, quality } });
            const auto out = render (p, x, x, fs);
            for (const int k : { 5, 8, 11, 14 })
            {
                const int a = samples (pause (k) + 0.044, fs), b = a + length + samples (0.001, fs);
                INFO (fs << " Hz, quality " << quality << ", click " << k << ": " << rmsDb (x, a, b) << " -> " << rmsDb (out.left, a, b) << " dB");
                CHECK (rmsDb (out.left, a, b) < rmsDb (x, a, b) - 12.0);
            }
            const auto same = render (p, clean, clean, fs);
            CHECK (snrDb (clean, same.left, 0, n) > 45.0);
            // Neural Repair only touches the samples of a click: 20 ms further on every one is what came in.
            if (fs < 50000.0)
            {
                bool untouched = true;
                for (int i = samples (pause (8) + 0.075, fs), end = samples (pause (8) + 0.095, fs); i < end; ++i)
                    untouched = untouched && out.left[(size_t) i] == x[(size_t) i];
                CHECK (untouched);
            }
        }
    }
}

TEST_CASE ("Mouth De-Click: a cut in the tone of the room is not the room, and behind a gate silence is", "[mouth][smack][edited]")
{
    const double fs = 48000.0;
    const int n = samples (8.0, fs), length = samples (0.065, fs);
    const double at = 5.0;
    const auto speech = voice (n, fs), room = gaussian (n, 9, 1.0e-3f), noise = gaussian (n, 4, 1.0f); // -60 dBFS: a hole in it can be heard
    const auto make = [&] (bool gated) {
        std::vector<float> x ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs;
            const bool pause = t > at - 0.6 && t < at + 0.6;
            x[(size_t) i] = pause ? (gated ? 0.0f : room[(size_t) i]) : speech[(size_t) i] + room[(size_t) i];
            if (! gated && t > at - 0.25 && t < at - 0.21) // two regions that do not touch
                x[(size_t) i] = 0.0f;
        }
        return x;
    };
    for (const bool gated : { false, true })
    {
        const auto clean = make (gated);
        auto x = clean;
        for (int i = 0; i < length; ++i)
        {
            const double t = i / fs, envelope = std::exp (-t / 0.0015) + 0.12 * std::sin (kPi * t / 0.065) + (t > 0.045 ? 0.8 * std::exp (-(t - 0.045) / 0.002) : 0.0);
            x[(size_t) (samples (at, fs) + i)] += (float) (0.06 * envelope * noise[(size_t) (samples (at, fs) + i)]);
        }
        for (int quality = 0; quality < 3; ++quality)
        {
            const auto out = render (with ({ { Param::MouthOn, 1 }, { Param::Quality, quality }, { Param::MouthSensitivity, 100 } }), x, x, fs);
            const int a = samples (at + 0.003, fs), b = samples (at + 0.062, fs);
            INFO ("quality " << quality << (gated ? ", behind a gate: " : ", a cut before it: ") << rmsDb (x, a, b) << " -> " << rmsDb (out.left, a, b) << " dB, the room " << rmsDb (clean, a, b));
            if (gated)
                CHECK (rmsDb (out.left, a, b) < rmsDb (x, a, b) - 20.0);
            else
            {
                CHECK (rmsDb (out.left, a, b) < rmsDb (clean, a, b) + 6.0);
                CHECK (rmsDb (out.left, a, b) > rmsDb (clean, a, b) - 4.0);
            }
        }
    }
}

TEST_CASE ("De-Click and Mouth De-Click share the work: together they do no less than the better one", "[mouth][declick][chain]")
{
    const double fs = 48000.0;
    const int n = samples (6.0, fs), length = samples (0.004, fs);
    const auto clean = plus (voice (n, fs), gaussian (n, 9, 1.0e-4f));
    auto x = clean;
    const std::vector<int> mouth { 5, 8, 11, 14 }, ticks { 6, 9, 12, 15 };
    for (const int k : mouth) // rings for some milliseconds
        for (int i = 0; i < length; ++i)
            x[(size_t) (samples (pause (k) + 0.045, fs) + i)] += (float) (0.05 * std::exp (-i / fs / 0.0012) * std::sin (2.0 * kPi * 2600.0 * i / fs));
    for (const int k : ticks) // three samples: no mouth does that
        for (int i = 0; i < 3; ++i)
            x[(size_t) (samples (pause (k) + 0.045, fs) + i)] += i == 1 ? 0.25f : -0.12f;
    const auto left = [&] (const std::vector<float>& y, const std::vector<int>& places) {
        double e = 1.0e-20;
        for (const int k : places)
            for (int i = samples (pause (k) + 0.044, fs); i < samples (pause (k) + 0.051, fs); ++i)
                e += std::pow ((double) y[(size_t) i] - clean[(size_t) i], 2.0);
        return 10.0 * std::log10 (e);
    };
    const auto both = render (with ({ { Param::ClickOn, 1 }, { Param::MouthOn, 1 } }), x, x, fs), alone = render (with ({ { Param::MouthOn, 1 } }), x, x, fs), click = render (with ({ { Param::ClickOn, 1 } }), x, x, fs);
    INFO ("clicks of the mouth: " << left (x, mouth) << " dB came, Mouth De-Click leaves " << left (alone.left, mouth) << ", both " << left (both.left, mouth) << "; ticks: " << left (x, ticks) << " came, De-Click leaves " << left (click.left, ticks) << ", both "
                                  << left (both.left, ticks));
    CHECK (left (both.left, mouth) < left (alone.left, mouth) + 1.0);
    CHECK (left (both.left, ticks) < left (click.left, ticks) + 1.0);
    CHECK (left (both.left, mouth) < left (x, mouth) - 12.0);
    CHECK (left (both.left, ticks) < left (x, ticks) - 12.0);
}

TEST_CASE ("Mouth De-Click tells the release of a consonant from a click", "[mouth]")
{
    // Both begin with a spike out of silence. That of the consonant is the beginning of a noise that goes on for 40 ms.
    const double fs = 48000.0;
    const int n = samples (6.0, fs), length = samples (0.0015, fs);
    const auto clean = plus (voice (n, fs), gaussian (n, 9, 1.0e-4f));
    const auto hiss = gaussian (n, 21, 0.03f);
    auto x = clean;
    const std::array<int, 3> consonants { 5, 8, 11 }, clicks { 6, 9, 14 };
    const auto spike = [&] (int at) {
        for (int i = 0; i < length; ++i)
            x[(size_t) (at + i)] += (float) (0.06 * std::exp (-i / fs / 0.0004) * std::sin (2.0 * kPi * 3600.0 * i / fs));
    };
    for (const int k : clicks)
        spike (samples (pause (k) + 0.03, fs));
    for (const int k : consonants)
    {
        const int at = samples (pause (k) + 0.03, fs);
        spike (at);
        for (int i = 0; i < samples (0.04, fs); ++i)
            x[(size_t) (at + i)] += (hiss[(size_t) (at + i)] - 0.9f * hiss[(size_t) (at + i - 1)]) * (float) std::min (1.0, i / (0.0005 * fs));
    }
    for (int quality = 0; quality < 3; ++quality)
    {
        const auto y = render (with ({ { Param::MouthOn, 1 }, { Param::Quality, quality } }), x, x, fs);
        for (const int k : clicks)
        {
            const int a = samples (pause (k) + 0.0295, fs), b = a + length;
            INFO ("quality " << quality << ", click " << k << ": " << rmsDb (x, a, b) << " -> " << rmsDb (y.left, a, b) << " dB");
            CHECK (rmsDb (y.left, a, b) < rmsDb (x, a, b) - 15.0);
        }
        for (const int k : consonants)
        {
            const int a = samples (pause (k) + 0.0295, fs), b = a + samples (0.02, fs);
            INFO ("quality " << quality << ", consonant " << k << ": " << snrDb (x, y.left, a, b) << " dB");
            CHECK (snrDb (x, y.left, a, b) > 20.0);
        }
    }
}

TEST_CASE ("The voice event modules do not allocate while processing", "[deplosive][deess][debreath][mouth]")
{
    const double fs = 48000.0;
    for (int mode = 0; mode < 4; ++mode)
    {
        zygote::repair::RepairEngine e;
        e.setParameters (with ({ { Param::PlosiveOn, 1 }, { Param::EssOn, 1 }, { Param::EssMode, mode }, { Param::BreathOn, 1 }, { Param::BreathMode, 2 }, { Param::MouthOn, 1 } }));
        e.prepare (fs, 256);
        auto x = plus (voice (samples (2.0, fs), fs), noise (samples (2.0, fs), 3, 0.02f));
        float* io[2] = { nullptr, nullptr };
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
}

TEST_CASE ("A whisper is no row of breaths, and its consonants are no sharp S", "[debreath][deess][whisper]")
{
    const double fs = 48000.0;
    const int n = samples (9.0, fs), from = samples (3.0, fs);
    const auto whisper = whispered (n, fs);
    const auto change = [&] (const std::vector<float>& x, Param on) {
        const auto y = render (with ({ { on, 1 } }), x, x, fs);
        std::vector<float> d ((size_t) n);
        for (int i = 0; i < n; ++i)
            d[(size_t) i] = y.left[(size_t) i] - x[(size_t) i];
        return rmsDb (d, from, n) - rmsDb (x, from, n);
    };
    const double breath = change (whisper, Param::BreathOn), ess = change (whisper, Param::EssOn);
    INFO ("change of the whisper: De-Breath " << breath << " dB, De-Ess " << ess << " dB");
    CHECK (breath < -60.0);
    CHECK (ess < -10.0);
}
