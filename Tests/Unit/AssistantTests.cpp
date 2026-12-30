#include "DSP/Assistant/RepairAssistant.h"
#include "Support/Networks.h"
#include "Support/Signals.h"

#include <catch2/catch_test_macros.hpp>

using namespace zygote::repair;
using namespace zygote::test;

namespace
{
AssistantReport examine (const std::vector<float>& left, const std::vector<float>& right, double fs, const std::vector<float>* side = nullptr)
{
    const float* x[2] { left.data(), right.data() };
    const float* s[2] { side != nullptr ? side->data() : nullptr, side != nullptr ? side->data() : nullptr };
    return RepairAssistant().run (x, 2, (int) left.size(), fs, side != nullptr ? s : nullptr, {});
}
const Suggestion* suggestionFor (const AssistantReport& r, ModuleId m)
{
    for (const auto& s : r.suggestions)
        if (s.module == m)
            return &s;
    return nullptr;
}
/** The test voice with syllables of different strength, as people speak. */
std::vector<float> spoken (int n, double fs)
{
    auto x = voice (n, fs);
    const float strength[] = { 1.0f, 0.42f, 0.7f, 0.33f, 0.85f, 0.5f, 0.28f, 0.6f, 0.38f, 0.75f, 0.45f };
    for (int i = 0; i < n; ++i)
        x[(size_t) i] *= strength[(size_t) (i / fs / 0.32) % std::size (strength)];
    return x;
}
std::string readings (const AssistantReport& r)
{
    std::string t;
    for (int m = 0; m < kNumModules; ++m)
    {
        const auto& q = r.before[(size_t) m];
        t += std::string (moduleName ((ModuleId) m)) + ": severity " + std::to_string (q.severity) + ", after " + std::to_string (r.after[(size_t) m].severity) + ", removed " + std::to_string (q.removedDb) + " dB, "
             + std::to_string (q.perMinute) + " per minute, strong " + std::to_string (q.strong) + ", value " + std::to_string (q.value) + "\n";
    }
    return t;
}
bool used (const AssistantReport& r, ModuleId m)
{
    const auto* s = suggestionFor (r, m);
    return s != nullptr && s->use;
}
}

TEST_CASE ("The assistant finds hum, clicks and clipping, and nothing of that in a clean voice", "[assistant]")
{
    const double fs = 48000.0;
    const int n = (int) (9.0 * fs);
    const auto clean = spoken (n, fs);
    {
        const auto r = examine (clean, clean, fs);
        INFO (readings (r));
        REQUIRE (r.valid);
        for (const auto m : { ModuleId::DeClip, ModuleId::DeClick, ModuleId::DeCrackle, ModuleId::DeHum, ModuleId::DePlosive, ModuleId::DeWind })
        {
            INFO (moduleName (m) << " severity " << r.before[(size_t) m].severity);
            CHECK_FALSE (used (r, m));
        }
        CHECK (suggestionFor (r, ModuleId::DeBleed) == nullptr); // without a side-chain nothing can be said about bleed
        CHECK_FALSE (r.before[(size_t) ModuleId::DeBleed].measured);
        CHECK (r.voice.spoken > 0.3f);
    }
    {
        auto x = clean;
        const auto a = sine (n, 50.0, fs, 0.02f), b = sine (n, 150.0, fs, 0.012f, 1.0), c = sine (n, 250.0, fs, 0.006f, 2.0);
        for (int i = 0; i < n; ++i)
            x[(size_t) i] += a[(size_t) i] + b[(size_t) i] + c[(size_t) i];
        for (int i = 9000; i + 100 < n; i += 24000)
            for (int j = 0; j < 12; ++j)
                x[(size_t) (i + j)] += 0.4f * std::exp (-0.4f * (float) j) * (j % 2 == 0 ? 1.0f : -0.7f);
        const auto r = examine (x, x, fs);
        INFO (readings (r));
        REQUIRE (r.valid);
        CHECK (used (r, ModuleId::DeHum));
        CHECK (std::abs (r.before[(size_t) ModuleId::DeHum].value - 50.0f) < 0.1f);
        CHECK (used (r, ModuleId::DeClick));
        // The proposal, put to the test on the same recording, has to work.
        CHECK (r.after[(size_t) ModuleId::DeHum].severity < 0.1f);
        CHECK (r.before[(size_t) ModuleId::DeClick].severity > 0.6f);
        CHECK (r.after[(size_t) ModuleId::DeClick].severity < 0.3f);
        CHECK (r.latency > 0);
        CHECK (r.load > 0.0);

        const auto p = RepairAssistant::applied ({}, r.suggestions);
        CHECK (p.on (Param::HumOn));
        CHECK (p.choice (Param::HumMode) == 1);
        CHECK (p.on (Param::ClickOn));
        CHECK_FALSE (p.on (Param::ClipOn));
    }
    {
        auto x = clean;
        for (auto& v : x)
            v = std::clamp (v, -0.12f, 0.12f);
        const auto r = examine (x, x, fs);
        INFO (readings (r));
        REQUIRE (r.valid);
        CHECK (used (r, ModuleId::DeClip));
        CHECK (r.after[(size_t) ModuleId::DeClip].severity < 0.05f);
    }
}

TEST_CASE ("The assistant tells rounded peaks from flat ones", "[assistant]")
{
    const double fs = 48000.0;
    auto x = spoken ((int) (9.0 * fs), fs);
    for (auto& v : x)
        v = 0.12f * std::tanh (v / 0.12f);
    const auto r = examine (x, x, fs);
    INFO (readings (r) << "spread " << r.before[(size_t) ModuleId::DeClip].spread << " -> " << r.after[(size_t) ModuleId::DeClip].spread);
    REQUIRE (r.valid);
    CHECK (used (r, ModuleId::DeClip));
    const auto p = RepairAssistant::applied ({}, r.suggestions);
    CHECK (p.choice (Param::ClipShape) == 1);
    CHECK (r.after[(size_t) ModuleId::DeClip].spread > r.before[(size_t) ModuleId::DeClip].spread + 1.0f);
}

TEST_CASE ("The assistant fixes a clipping level that a filter has blurred", "[assistant][blurred]")
{
    const double fs = 48000.0;
    const int n = (int) (9.0 * fs);
    auto cut = voice (n, fs);
    float peak = 0.0f;
    for (const float v : cut)
        peak = std::max (peak, std::abs (v));
    const float level = 0.35f * peak;
    for (auto& v : cut)
        v = std::clamp (v, -level, level);
    const auto intact = examine (cut, cut, fs);
    REQUIRE (used (intact, ModuleId::DeClip));
    CHECK (RepairAssistant::applied ({}, intact.suggestions).on (Param::ClipAuto));
    const auto coded = lowPassed (cut, 11000.0, fs);
    const auto r = examine (coded, coded, fs);
    INFO (readings (r));
    REQUIRE (used (r, ModuleId::DeClip));
    const auto p = RepairAssistant::applied ({}, r.suggestions);
    CHECK_FALSE (p.on (Param::ClipAuto));
    const double wanted = 20.0 * std::log10 (level);
    INFO ("level " << wanted << " dB, threshold " << p.get (Param::ClipThreshold));
    CHECK (p.get (Param::ClipThreshold) < wanted);
    CHECK (p.get (Param::ClipThreshold) > wanted - 3.0);
}

TEST_CASE ("The assistant asks the network of De-Clip where no flat top is left", "[assistant][blurred]")
{
    // Cut off, and then through the high-pass of an interface: no two samples of a plateau are equal, and the loudest samples lie far apart again.
    const double fs = 48000.0;
    auto x = spoken ((int) (9.0 * fs), fs);
    float peak = 0.0f, low = 0.0f, last = 0.0f;
    for (const float v : x)
        peak = std::max (peak, std::abs (v));
    for (auto& v : x)
    {
        const float cut = std::clamp (v, -0.3f * peak, 0.3f * peak);
        low = 0.97f * (low + cut - last);
        last = cut;
        v = low;
    }
    const auto run = [&] (float odds, int generation) {
        RepairAssistant assistant;
        assistant.networks[(size_t) ModuleId::DeClip][(size_t) Quality::Balanced] = doublingNetwork (odds, generation);
        const float* both[2] { x.data(), x.data() };
        return assistant.run (both, 2, (int) x.size(), fs, nullptr, {});
    };
    const auto sure = run (6.0f, 3), unsure = run (-6.0f, 3), before = run (6.0f, 2);
    const auto& r = sure.before[(size_t) ModuleId::DeClip];
    INFO (readings (sure) << "changed by " << r.removedDb << " dB, peaks " << r.raised << " dB higher");
    REQUIRE (sure.valid);
    CHECK (r.heard);
    CHECK (r.raised > 3.0f);
    CHECK (used (sure, ModuleId::DeClip));
    const auto p = RepairAssistant::applied ({}, sure.suggestions);
    CHECK (p.choice (Param::ClipMethod) == 4);
    CHECK (p.choice (Param::ClipShape) == 0);
    CHECK (p.on (Param::ClipAuto));
    CHECK_FALSE (unsure.before[(size_t) ModuleId::DeClip].heard);
    CHECK_FALSE (before.before[(size_t) ModuleId::DeClip].heard); // the networks of 0.2 know flat tops only
}

TEST_CASE ("The assistant tells blasts of P and B from wind", "[assistant][plosive]")
{
    const double fs = 48000.0;
    const int n = (int) (9.0 * fs);
    auto x = voice (n, fs);
    for (int k = 0; k < 7; ++k)
        burst (x, (int) ((1.3 + 1.05 * k) * fs), (int) (0.07 * fs), 45.0, 60.0, fs, 0.5f, 20u + (std::uint32_t) k);
    const auto r = examine (x, x, fs);
    INFO (readings (r));
    REQUIRE (used (r, ModuleId::DePlosive)); // before the wind is looked for, which would take the blasts away
    CHECK (r.before[(size_t) ModuleId::DePlosive].perMinute > 25.0f);
}

TEST_CASE ("The assistant hears a mouth that clicks, and leaves one that does not", "[assistant][mouth]")
{
    const double fs = 48000.0;
    const int n = (int) (9.6 * fs);
    const auto room = gaussian (n, 9, 1.0e-4f);
    auto clean = voice (n, fs);
    for (int i = 0; i < n; ++i)
        clean[(size_t) i] += room[(size_t) i];
    const auto quiet = examine (clean, clean, fs);
    INFO (readings (quiet));
    CHECK_FALSE (used (quiet, ModuleId::MouthDeClick));

    auto x = clean;
    for (int k = 2; k < 29; ++k) // one in every pause
        for (int i = 0; i < 144; ++i)
            x[(size_t) ((int) ((0.32 * k + 0.265) * fs) + i)] += (float) (0.05 * std::exp (-i / (0.0007 * fs)) * std::sin (2.0 * 3.14159265358979 * 3100.0 * i / fs));
    const auto r = examine (x, x, fs);
    INFO (readings (r));
    REQUIRE (used (r, ModuleId::MouthDeClick));
    CHECK (r.before[(size_t) ModuleId::MouthDeClick].heard);
    CHECK (r.before[(size_t) ModuleId::MouthDeClick].perMinute > 100.0f);
    CHECK (r.before[(size_t) ModuleId::MouthDeClick].perMinute < 230.0f); // 169 a minute were put in: one that is in both channels is one
}

TEST_CASE ("The assistant does not look for a mouth in music", "[assistant][music]")
{
    const double fs = 48000.0;
    const int n = (int) (9.0 * fs);
    const auto clean = plucked (n, fs);
    ParamSet base;
    base.set (Param::Content, 1);
    const auto examineMusic = [&] (const std::vector<float>& x) {
        const float* in[2] { x.data(), x.data() };
        return RepairAssistant().run (in, 2, n, fs, nullptr, base);
    };
    const auto none = examineMusic (clean);
    INFO (readings (none));
    REQUIRE (none.valid);
    CHECK (none.voice.music);
    for (const auto& s : none.suggestions)
    {
        INFO (moduleName (s.module) << ": " << s.found);
        CHECK_FALSE (s.use);
    }
    for (const auto m : { ModuleId::DeWind, ModuleId::DePlosive, ModuleId::DeReverb, ModuleId::MouthDeClick, ModuleId::DeBreath, ModuleId::DeEss })
        CHECK (suggestionFor (none, m) == nullptr);

    auto noisy = clean;
    const auto hiss = gaussian (n, 8, (float) std::pow (10.0, (rmsDb (clean, 0, n) - 26.0) / 20.0));
    for (int i = 0; i < n; ++i)
        noisy[(size_t) i] += hiss[(size_t) i];
    const auto r = examineMusic (noisy);
    INFO (readings (r));
    REQUIRE (used (r, ModuleId::DeNoise));
    CHECK (r.before[(size_t) ModuleId::DeNoise].value > 22.0f);
    CHECK (r.before[(size_t) ModuleId::DeNoise].value < 30.0f);
    CHECK (r.after[(size_t) ModuleId::DeNoise].value > r.before[(size_t) ModuleId::DeNoise].value + 4.0f);
    // The proposal carries the content with it, wherever it is applied.
    CHECK (RepairAssistant::applied ({}, r.suggestions).choice (Param::Content) == 1);
}

TEST_CASE ("The assistant tells two microphones from a stereo recording", "[assistant][channels]")
{
    const double fs = 48000.0;
    const int n = (int) (10.0 * fs);
    // Two people take turns, each with a hum of its own room.
    const auto a = spoken (n, fs);
    std::vector<float> left (a), right ((size_t) n), wide ((size_t) n);
    const auto hum = sine (n, 50.0, fs, 0.02f), third = sine (n, 150.0, fs, 0.012f, 1.0);
    for (int i = 0; i < n; ++i)
    {
        const bool first = std::fmod (i / fs, 3.0) < 1.6;
        left[(size_t) i] = (first ? 1.0f : 0.02f) * a[(size_t) i] + hum[(size_t) i] + third[(size_t) i];
        right[(size_t) i] = (first ? 0.02f : 1.0f) * a[(size_t) ((i + n / 3) % n)];
        wide[(size_t) i] = 0.7f * a[(size_t) std::max (0, i - 200)]; // a second microphone 1.4 m further away
    }
    const auto two = examine (left, right, fs), one = examine (a, wide, fs);
    INFO (readings (two));
    REQUIRE (two.valid);
    CHECK (two.voice.separate);
    CHECK_FALSE (one.voice.separate);
    REQUIRE (used (two, ModuleId::DeHum));
    const auto p = RepairAssistant::applied ({}, two.suggestions);
    CHECK (p.choice (Param::HumChannels) == (int) ChannelMode::DualMono);
    CHECK (RepairAssistant::applied ({}, one.suggestions).choice (Param::HumChannels) == (int) ChannelMode::Linked);
}

TEST_CASE ("The assistant knows a whisper", "[assistant][whisper]")
{
    const double fs = 48000.0;
    const int n = (int) (9.0 * fs);
    auto x = whispered (n, fs);
    const auto hiss = gaussian (n, 3, 0.00003f);
    for (int i = 0; i < n; ++i)
        x[(size_t) i] += hiss[(size_t) i];
    const auto r = examine (x, x, fs);
    INFO (readings (r) << "voice " << r.voice.voiceDb << " dB, pauses " << r.voice.noiseDb << " dB");
    REQUIRE (r.valid);
    CHECK (r.voice.whispered);
    CHECK (r.voice.voiceDb > r.voice.noiseDb + 30.0f);
    CHECK_FALSE (used (r, ModuleId::DeBreath));
    CHECK_FALSE (used (r, ModuleId::DeEss));
    CHECK_FALSE (used (r, ModuleId::DeNoise));
}

TEST_CASE ("The assistant keeps the settings it is not asked about, can be stopped, and refuses too little sound", "[assistant]")
{
    const double fs = 44100.0;
    const int n = (int) (4.0 * fs);
    const auto x = voice (n, fs);
    const float* io[2] { x.data(), x.data() };
    RepairAssistant assistant;
    CHECK_FALSE (assistant.run (io, 2, (int) (1.0 * fs), fs, nullptr, {}).valid);
    // It asks often enough to stop within a fraction of a second, and never again after a no.
    int calls = 0;
    CHECK_FALSE (assistant.run (io, 2, n, fs, nullptr, {}, [&calls] (float) { return ++calls < 30; }).valid);
    CHECK (calls == 30);

    ParamSet base;
    base.set (Param::OutputGain, 3.0);
    base.set (Param::NoiseOn, 1.0);
    base.set (Param::Quality, 2.0);
    std::vector<Suggestion> s (1);
    s[0].module = ModuleId::DeWind;
    s[0].shown = s[0].use = true;
    s[0].settings = { { Param::WindReduction, 28.0f } };
    const auto p = RepairAssistant::applied (base, s);
    CHECK (p[Param::OutputGain] == 3.0f);
    CHECK (p.choice (Param::Quality) == 2);
    CHECK_FALSE (p.on (Param::NoiseOn)); // the proposal replaces the chain
    CHECK (p.on (Param::WindOn));
    CHECK (p[Param::WindReduction] == 28.0f);
}
