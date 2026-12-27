#include "Support/EngineHelpers.h"
#include "Support/Signals.h"

#include <catch2/catch_test_macros.hpp>

#include <random>

#include <algorithm>

using namespace zygote::repair;
using namespace zygote::test;

namespace
{
    /** Adds decaying clicks every `spacing` samples; returns the positions. */
    std::vector<int> addClicks (std::vector<float>& x, int spacing, int length, float amplitude, std::uint32_t seed)
    {
        std::vector<int> at;
        const auto rnd = noise (4096, seed, 1.0f);
        int k = 0;
        for (int i = 6000; i + 4000 < (int) x.size(); i += spacing + (int) (rnd[(size_t) (k % 4096)] * 0.3f * (float) spacing))
        {
            const float sign = rnd[(size_t) ((k * 7 + 3) % 4096)] > 0 ? 1.0f : -1.0f;
            for (int j = 0; j < length; ++j)
                x[(size_t) (i + j)] += sign * amplitude * std::exp (-4.0f * (float) j / (float) length) * (j % 2 == 0 || length < 4 ? 1.0f : -0.6f);
            at.push_back (i);
            ++k;
        }
        return at;
    }
}

TEST_CASE ("De-Click removes clicks from a voice and leaves the rest alone", "[declick]")
{
    const double fs = 48000.0;
    const int n = 240000;
    const auto clean = voice (n, fs);
    for (const int length : { 1, 8, 40 })
    {
        INFO ("click length " << length);
        auto damaged = clean;
        const auto at = addClicks (damaged, 6000, length, 0.25f, 11u);
        const auto out = render (with ({ { Param::ClickOn, 1 } }), damaged, damaged, fs);
        double before = 0.0, after = 0.0;
        for (const int c : at)
            for (int i = c - 4; i < c + length + 8; ++i)
            {
                before += std::pow ((double) damaged[(size_t) i] - clean[(size_t) i], 2.0);
                after += std::pow ((double) out.left[(size_t) i] - clean[(size_t) i], 2.0);
            }
        const double improvement = 10.0 * std::log10 (before / (after + 1e-30));
        INFO ("improvement " << improvement << " dB on " << at.size() << " clicks");
        CHECK (improvement > (length > 20 ? 12.0 : 20.0));
    }
    // A clean voice passes unchanged.
    const auto same = render (with ({ { Param::ClickOn, 1 } }), clean, clean, fs);
    const double fidelity = snrDb (clean, same.left, 0, n);
    INFO ("clean voice " << fidelity << " dB");
    CHECK (fidelity > 45.0);
}

TEST_CASE ("De-Click keeps percussive onsets", "[declick][transient]")
{
    const double fs = 48000.0;
    const int n = 192000;
    // Drum-like hits: noise burst plus a decaying low sine.
    std::vector<float> x ((size_t) n, 0.0f);
    const auto rnd = gaussian (n, 21u, 1.0f);
    for (int hit = 6000; hit + 20000 < n; hit += 16000)
        for (int i = 0; i < 16000; ++i)
        {
            const double t = i / fs;
            x[(size_t) (hit + i)] += (float) (0.35 * std::exp (-t / 0.02) * 0.4 * rnd[(size_t) (hit + i)] + 0.4 * std::exp (-t / 0.12) * std::sin (2 * kPi * 70.0 * t + 1.2));
        }
    const auto out = render (with ({ { Param::ClickOn, 1 } }), x, x, fs);
    const double fidelity = snrDb (x, out.left, 0, n);
    INFO ("fidelity " << fidelity << " dB");
    CHECK (fidelity > 35.0);
}

TEST_CASE ("De-Click tells the release of a stop consonant from a click", "[declick][transient]")
{
    // Silence, a pulse of 1.5 ms, breath noise, voice: a P. The same pulse in a pause with nothing after it: a click.
    const double fs = 48000.0;
    const int n = 240000;
    const auto spoken = voice (n, fs);
    auto x = gaussian (n, 5u, 0.0002f);
    auto breathNoise = gaussian (n, 6u, 0.5f); // dark, as it sounds behind closed lips
    for (int pass = 0; pass < 3; ++pass)
        for (int i = 1; i < n; ++i)
            breathNoise[(size_t) i] = breathNoise[(size_t) i - 1] + 0.12f * (breathNoise[(size_t) i] - breathNoise[(size_t) i - 1]);
    const auto pulse = [&x] (int at) {
        for (int i = 0; i < 72; ++i)
            x[(size_t) (at + i)] += 1.0f * (float) (std::exp (-i / 20.0) * std::cos (i * 0.12));
    };
    std::vector<int> consonants, clicks;
    for (int k = 1; k < 12; k += 3)
    {
        const int from = 15360 * k + 5000, to = 15360 * k + 10560; // a syllable without its beginning
        for (int i = from; i < to; ++i)
            x[(size_t) i] += spoken[(size_t) i];
        for (int i = from - 900; i < from; ++i)
            x[(size_t) i] += breathNoise[(size_t) i];
        pulse (from - 972);
        consonants.push_back (from - 972);
        pulse (to + 15000);
        clicks.push_back (to + 15000);
    }
    const auto out = render (with ({ { Param::ClickOn, 1 } }), x, x, fs);
    for (const int c : consonants)
    {
        INFO ("consonant at " << c << ": change " << -snrDb (x, out.left, c - 10, c + 100) << " dB");
        CHECK (snrDb (x, out.left, c - 10, c + 100) > 30.0);
    }
    for (const int c : clicks)
    {
        INFO ("click at " << c << ": left " << rmsDb (out.left, c - 10, c + 100) << " of " << rmsDb (x, c - 10, c + 100) << " dB");
        CHECK (rmsDb (out.left, c - 10, c + 100) < rmsDb (x, c - 10, c + 100) - 30.0);
    }
}

TEST_CASE ("De-Crackle lowers dense crackle on music-like tones", "[decrackle]")
{
    const double fs = 48000.0;
    const int n = 192000;
    std::vector<float> clean ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / fs;
        clean[(size_t) i] = (float) (0.15 * std::sin (2 * kPi * 220 * t) + 0.08 * std::sin (2 * kPi * 331 * t) + 0.04 * std::sin (2 * kPi * 1330 * t));
    }
    const auto hiss = gaussian (n, 31u, 0.0005f);
    for (int i = 0; i < n; ++i)
        clean[(size_t) i] += hiss[(size_t) i];
    auto damaged = clean;
    const auto rnd = noise (n, 41u, 1.0f);
    for (int i = 3000; i < n - 3000; ++i)
        if (rnd[(size_t) i] > 0.992f) // about 190 ticks per second
        {
            const float a = 0.05f * rnd[(size_t) (n - 1 - i)];
            damaged[(size_t) i] += a;
            damaged[(size_t) i + 1] -= 0.5f * a;
        }
    const auto out = render (with ({ { Param::CrackleOn, 1 } }), damaged, damaged, fs);
    const double before = snrDb (clean, damaged, 4000, n - 4000), after = snrDb (clean, out.left, 4000, n - 4000);
    INFO ("SNR " << before << " -> " << after << " dB");
    CHECK (after > before + 10.0);
}

TEST_CASE ("De-Crackle takes the ticks out of a voice, also where they stand close together", "[decrackle]")
{
    const double fs = 48000.0;
    const int n = 336000;
    const auto clean = voice (n, fs);
    const auto when = noise (4000, 21u, 1.0f), height = noise (4000, 22u, 1.0f);
    auto x = clean;
    for (int k = 0, at = 500; at + 40 < n; ++k)
    {
        const float a = 0.02f / (0.06f + std::abs (height[(size_t) k])) * (height[(size_t) k] > 0 ? 1.0f : -1.0f); // a few large ones, many small
        const int length = 3 + k % 14;
        for (int i = 0; i < length; ++i)
            x[(size_t) (at + i)] += a * std::exp (-3.0f * (float) i / (float) length) * std::cos (3.1f * (float) i / (float) length);
        at += 40 + (int) (900.0f * (1.0f + when[(size_t) k])); // 40 to 1840 samples: some almost touch
    }
    const auto out = render (with ({ { Param::CrackleOn, 1 } }), x, x, fs);
    const double before = snrDb (clean, x, 24000, n), after = snrDb (clean, out.left, 24000, n);
    INFO ("voice over crackle " << before << " dB before, " << after << " dB after");
    CHECK (after > before + 7.0);
}

TEST_CASE ("A tick alone in digital silence goes, a word there stays", "[declick][decrackle][silence]")
{
    // After a gate or an edit there is nothing around a tick. Every threshold is zero there, and until 0.2.1 the tick everybody hears was the one that stayed.
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
        for (const bool crackle : { false, true })
        {
            const int n = (int) (3.0 * fs), from = (int) (1.0 * fs), word = (int) (2.0 * fs);
            // Syllables without a constant offset (voice() has one, and what the engine does about that is another story).
            std::vector<float> speech ((size_t) n), clean ((size_t) n, 0.0f);
            for (int i = 0; i < n; ++i)
            {
                const double t = i / fs, cycle = std::fmod (t, 0.32), w = kTwoPi * 150.0 * t;
                speech[(size_t) i] = cycle < 0.22 ? (float) (0.1 * std::pow (std::sin (kPi * cycle / 0.22), 2.0) * (std::sin (w) + 0.6 * std::sin (2.0 * w) + 0.4 * std::sin (5.0 * w))) : 0.0f;
            }
            std::copy (speech.begin(), speech.begin() + from - (int) (0.05 * fs), clean.begin()); // ends in a gap between two syllables
            std::copy (speech.begin(), speech.begin() + (int) (0.22 * fs), clean.begin() + word);
            auto x = clean;
            int at = from + (int) (0.1 * fs);
            for (const int length : { 1, 3, 9, (int) (0.0004 * fs) })
            {
                for (int i = 0; i < length; ++i)
                    x[(size_t) (at + i)] = 0.2f * std::exp (-3.0f * (float) i / (float) length) * (i % 5 == 4 ? -0.5f : 1.0f);
                at += (int) (0.13 * fs);
            }
            const auto on = crackle ? Param::CrackleOn : Param::ClickOn;
            const auto now = render (with ({ { on, 1 } }), x, x, fs), before = render (with ({ { on, 1 }, { Param::Networks, 2 } }), x, x, fs);
            double left = 0.0, came = 0.0, old = 0.0;
            for (int i = from; i < word - 200; ++i)
            {
                left += std::pow ((double) now.left[(size_t) i], 2.0);
                old += std::pow ((double) before.left[(size_t) i], 2.0);
                came += std::pow ((double) x[(size_t) i], 2.0);
            }
            INFO (fs << " Hz, " << (crackle ? "De-Crackle" : "De-Click") << ": left " << 10.0 * std::log10 (left / came + 1.0e-20) << " dB, in version 0.2 " << 10.0 * std::log10 (old / came + 1.0e-20));
            CHECK (left < (fs > 88200.0 ? 1.0e-3 : 1.0e-6) * came); // at the high rates both work on half of them, and a filter lies before and behind
            CHECK (snrDb (clean, now.left, word, word + (int) (0.22 * fs)) > 40.0);
        }
}

TEST_CASE ("De-Crackle: where many ticks stand that nobody can doubt, the weak ones between them go as well", "[decrackle]")
{
    const double fs = 48000.0;
    const int n = (int) (8.0 * fs), from = (int) (3.0 * fs);
    const auto clean = gaussian (n, 31, 0.002f); // the groove of a record between two pieces
    // Sixty strong ones a second, and behind each of them a weak one, eight times as high as the hiss.
    const auto run = [&] (int version) {
        auto x = clean;
        std::vector<int> weak;
        for (int at = 3000, k = 0; at + 1000 < n; at += 800, ++k)
        {
            const float sign = k % 2 == 0 ? 1.0f : -1.0f;
            for (int i = 0; i < 12; ++i)
            {
                x[(size_t) (at + i)] += sign * 0.3f * std::exp (-0.3f * (float) i);
                x[(size_t) (at + 400 + i)] += sign * 0.016f * std::exp (-0.3f * (float) i);
            }
            weak.push_back (at + 400);
        }
        const auto out = render (with ({ { Param::CrackleOn, 1 }, { Param::Networks, version } }), x, x, fs);
        double left = 1.0e-20, came = 1.0e-20;
        for (const int at : weak)
            for (int i = at - 2; at > from && i < at + 14; ++i)
            {
                left += std::pow ((double) out.left[(size_t) i] - clean[(size_t) i], 2.0);
                came += std::pow ((double) x[(size_t) i] - clean[(size_t) i], 2.0);
            }
        return 10.0 * std::log10 (left / came);
    };
    const double now = run (0), before = run (2);
    INFO ("weak ticks between strong ones: " << now << " dB left, in version 0.2 " << before);
    CHECK (now < before - 2.0);
    // A clean voice does not know any of this.
    const auto speech = voice (n, fs);
    const auto same = render (with ({ { Param::CrackleOn, 1 } }), speech, speech, fs), old = render (with ({ { Param::CrackleOn, 1 }, { Param::Networks, 2 } }), speech, speech, fs);
    INFO ("clean voice " << snrDb (speech, same.left, from, n) << " dB, in version 0.2 " << snrDb (speech, old.left, from, n));
    CHECK (snrDb (speech, same.left, from, n) > snrDb (speech, old.left, from, n) - 1.0);
}

TEST_CASE ("Thump mode takes out long low-frequency clicks and nothing else", "[declick][thump]")
{
    const double fs = 48000.0;
    const int n = 192000;
    const auto clean = voice (n, fs);
    const auto settings = with ({ { Param::ClickOn, 1 }, { Param::ClickMode, 3 }, { Param::ClickSize, 14 } });
    // Thumps in the pauses (250 ms into every 320 ms cycle) and on the syllables.
    for (const double offset : { 0.25, 0.1 })
    {
        auto damaged = clean;
        double before = 0.0, after = 0.0;
        for (int cycle = 1; cycle < 11; cycle += 2)
        {
            const int at = (int) ((cycle * 0.32 + offset) * fs);
            for (int i = 0; i < 480; ++i)
                damaged[(size_t) (at + i)] += (float) (0.5 * std::sin (kPi * i / 480.0) * std::sin (2 * kPi * i / 480.0));
        }
        const auto out = render (settings, damaged, damaged, fs);
        for (int cycle = 1; cycle < 11; cycle += 2)
        {
            const int at = (int) ((cycle * 0.32 + offset) * fs);
            for (int i = at - 100; i < at + 700; ++i)
            {
                before += std::pow ((double) damaged[(size_t) i] - clean[(size_t) i], 2.0);
                after += std::pow ((double) out.left[(size_t) i] - clean[(size_t) i], 2.0);
            }
        }
        const double improvement = 10.0 * std::log10 (before / after);
        INFO ("offset " << offset << " improvement " << improvement << " dB");
        CHECK (improvement > (offset > 0.2 ? 15.0 : 4.0));
    }
    const auto same = render (settings, clean, clean, fs);
    CHECK (snrDb (clean, same.left, 0, n) > 50.0);
}

TEST_CASE ("Clicks and crackle are repaired at 96 and 176.4 kHz as well as at 48", "[declick][decrackle][rates]")
{
    for (const double fs : { 48000.0, 96000.0, 176400.0 })
    for (const bool crackle : { false, true })
    {
        const int n = (int) (3.0 * fs);
        const auto settings = with ({ { crackle ? Param::CrackleOn : Param::ClickOn, 1 } });
        INFO (fs << " Hz, " << (crackle ? "De-Crackle" : "De-Click"));
        // Nothing to repair: the very same samples, whatever the block size.
        const auto hiss = gaussian (n, 5u, 0.05f);
        const auto idle = render (settings, hiss, hiss, fs, 333);
        CHECK (idle.left == hiss);
        // An oversampled voice, as every 48 kHz recording in a 96 kHz session, with short clicks.
        const auto clean = voice (n, fs);
        auto x = clean;
        std::vector<int> at;
        const int length = (int) (0.0002 * fs), spacing = (int) ((crackle ? 0.011 : 0.13) * fs);
        for (int k = 0, i = (int) (0.3 * fs); i + spacing < n; i += spacing + (int) (0.3 * spacing * std::sin (1.7 * k)), ++k)
        {
            for (int j = 0; j < length; ++j)
                x[(size_t) (i + j)] += (k % 2 == 0 ? 0.2f : -0.15f) * std::exp (-3.0f * (float) j / (float) length) * std::cos (5.0f * (float) j / (float) length);
            at.push_back (i);
        }
        RepairEngine e;
        e.setParameters (settings);
        e.prepare (fs, 512);
        const auto out = render (settings, x, x, fs, 512, &e);
        const double before = snrDb (clean, x, (int) fs, n), after = snrDb (clean, out.left, (int) fs, n);
        INFO ("voice over clicks " << before << " dB before, " << after << " dB after");
        CHECK (after > before + (crackle ? 8.0 : 6.0));
        // The events are where the clicks are.
        if (! crackle)
        {
            int found = 0;
            std::vector<DefectEvent> events;
            for (std::uint64_t i = 0; i < e.events().total(); ++i)
                events.push_back (e.events().at (i));
            for (const int i : at)
                found += std::any_of (events.begin(), events.end(), [&] (const DefectEvent& d) { return std::abs ((double) (d.start - i)) < 0.0004 * fs; }) ? 1 : 0;
            INFO (found << " of " << at.size() << " clicks reported where they are, " << events.size() << " events");
            CHECK (found > 0.75 * (double) at.size());
        }
    }
}

TEST_CASE ("Clicks and crackle are found in recordings that end at 16, 8 or 4 kHz", "[declick][decrackle][bandwidth]")
{
    // At 48 kHz such a recording is predictable to its last bits, clicks included: nothing at all was found in them.
    const double fs = 48000.0;
    const int n = (int) (6.0 * fs), from = (int) (2.0 * fs);
    auto clean = voice (n, fs); // has no highs of its own
    const auto breath = gaussian (n, 11, 0.004f);
    for (int i = 0; i < n; ++i)
        clean[(size_t) i] += breath[(size_t) i];
    auto clicks = clean, ticks = clean;
    std::mt19937 random (5);
    for (int i = 5000; i + 40 < n; i += 9000 + (int) (random() % 9000))
        for (int k = 0; k < 6; ++k)
            clicks[(size_t) (i + k)] += (k % 2 == 0 ? 0.9f : -0.6f) * std::exp (-0.4f * (float) k);
    for (int i = 900; i + 4 < n; i += 300 + (int) (random() % 900))
        ticks[(size_t) i] += (random() % 2 == 0 ? 1.0f : -1.0f) * (0.1f + 0.2f * (float) (random() % 1000) / 1000.0f);
    for (const double hz : { 16000.0, 7800.0, 3800.0 })
    {
        const auto wanted = lowPassed (clean, hz, fs);
        for (const bool crackle : { false, true })
        {
            const auto x = lowPassed (crackle ? ticks : clicks, hz, fs);
            const auto out = render (with ({ { crackle ? Param::CrackleOn : Param::ClickOn, 1 } }), x, x, fs);
            const double before = snrDb (wanted, x, from, n), after = snrDb (wanted, out.left, from, n);
            INFO ((crackle ? "crackle" : "clicks") << ", ends at " << hz << " Hz: " << before << " dB, " << after << " dB repaired");
            CHECK (after > before + (hz > 10000.0 ? 5.0 : (hz > 5000.0 ? 1.8 : 0.5)));
        }
    }
    // One latency, whatever the recording turns out to be.
    const auto x = lowPassed (clicks, 7800.0, fs);
    CHECK (render (with ({ { Param::ClickOn, 1 } }), x, x, fs).latency == render (with ({ { Param::ClickOn, 1 } }), clicks, clicks, fs).latency);
}
