// Plug-in integration: bus layouts, parameters, latency, state, bypass, A/B, presets, stability.
#include "PluginProcessor/PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using zygote::ZygoteRepairProcessor;
using zygote::repair::Param;

namespace
{
juce::AudioBuffer<float> noiseBuffer (int channels, int samples, int seed, float level = 0.3f)
{
    juce::AudioBuffer<float> b (channels, samples);
    juce::Random r (seed);
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < samples; ++i)
            b.setSample (c, i, level * (r.nextFloat() * 2.0f - 1.0f));
    return b;
}

void setParam (ZygoteRepairProcessor& p, Param which, float value)
{
    auto* prm = p.getValueTreeState().getParameter (zygote::params::idOf (which));
    REQUIRE (prm != nullptr);
    prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

float getParam (ZygoteRepairProcessor& p, Param which)
{
    return p.getValueTreeState().getRawParameterValue (zygote::params::idOf (which))->load();
}
} // namespace

TEST_CASE ("Bus layouts: mono, stereo, mono to stereo, optional side-chain", "[plugin]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    ZygoteRepairProcessor p;
    using S = juce::AudioChannelSet;
    const auto layout = [] (S in, S out, S side = S::disabled()) {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (in);
        l.inputBuses.add (side);
        l.outputBuses.add (out);
        return l;
    };
    CHECK (p.checkBusesLayoutSupported (layout (S::stereo(), S::stereo())));
    CHECK (p.checkBusesLayoutSupported (layout (S::stereo(), S::stereo(), S::stereo())));
    CHECK (p.checkBusesLayoutSupported (layout (S::stereo(), S::stereo(), S::mono())));
    CHECK (p.checkBusesLayoutSupported (layout (S::mono(), S::mono())));
    CHECK (p.checkBusesLayoutSupported (layout (S::mono(), S::stereo())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (S::stereo(), S::mono())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (S::create5point1(), S::create5point1())));
}

TEST_CASE ("Default settings pass audio through exactly and without latency", "[plugin]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    ZygoteRepairProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    CHECK (p.getLatencySamples() == 0);
    const auto in = noiseBuffer (2, 512, 1);
    auto io = in;
    juce::MidiBuffer midi;
    p.processBlock (io, midi);
    bool same = true;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < 512; ++i)
            same = same && io.getSample (c, i) == in.getSample (c, i);
    CHECK (same);
}

TEST_CASE ("The reported latency is the real one, also after the host bypasses", "[plugin][latency]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    ZygoteRepairProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    setParam (p, Param::NoiseOn, 1);
    setParam (p, Param::ClickOn, 1);
    p.prepareToPlay (48000.0, 512);
    const int latency = p.getLatencySamples();
    CHECK (latency > 0);
    setParam (p, Param::Bypass, 1);
    juce::MidiBuffer midi;
    const auto source = noiseBuffer (2, 512 * 40, 5);
    juce::AudioBuffer<float> out (2, 512 * 40);
    for (int b = 0; b < 40; ++b)
    {
        juce::AudioBuffer<float> io (2, 512);
        for (int c = 0; c < 2; ++c)
            io.copyFrom (c, 0, source, c, b * 512, 512);
        p.processBlock (io, midi);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, b * 512, io, c, 0, 512);
    }
    double error = 0.0;
    for (int i = 8000; i < 512 * 40; ++i)
        error = std::max (error, (double) std::abs (out.getSample (0, i) - source.getSample (0, i - latency)));
    CHECK (error < 1.0e-5);
}

TEST_CASE ("State round trip restores parameters, A/B slots and what was learned", "[plugin][state]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    juce::MemoryBlock saved;
    {
        ZygoteRepairProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        setParam (p, Param::NoiseReduction, 21.0f);
        p.getEditHistory().selectSlot (1);
        setParam (p, Param::NoiseReduction, 7.0f);
        setParam (p, Param::ClickMode, 2);
        setParam (p, Param::NoiseOn, 1);
        setParam (p, Param::NoiseLearn, 1);
        setParam (p, Param::BleedOn, 1);
        setParam (p, Param::BleedModel, 1);
        setParam (p, Param::BleedLearn, 1);
        p.prepareToPlay (48000.0, 512);
        juce::MidiBuffer midi;
        for (int b = 0; b < 60; ++b)
        {
            auto io = noiseBuffer (2, 512, b + 1, 0.01f);
            p.processBlock (io, midi);
        }
        setParam (p, Param::NoiseLearn, 0);
        setParam (p, Param::BleedLearn, 0);
        auto io = noiseBuffer (2, 512, 99, 0.01f);
        p.processBlock (io, midi);
        REQUIRE (p.hasNoiseProfile());
        REQUIRE (p.hasBleedProfile());
        p.getStateInformation (saved);
    }
    ZygoteRepairProcessor q;
    q.setStateInformation (saved.getData(), (int) saved.getSize());
    CHECK_THAT (getParam (q, Param::NoiseReduction), Catch::Matchers::WithinAbs (7.0, 1e-3));
    CHECK_THAT (getParam (q, Param::ClickMode), Catch::Matchers::WithinAbs (2.0, 1e-3));
    CHECK (q.getEditHistory().getActiveSlot() == 1);
    CHECK (q.hasNoiseProfile());
    CHECK (q.hasBleedProfile());
    q.getEditHistory().selectSlot (0);
    CHECK_THAT (getParam (q, Param::NoiseReduction), Catch::Matchers::WithinAbs (21.0, 1e-3));
    q.clearNoiseProfile();
    CHECK_FALSE (q.hasNoiseProfile());
    CHECK (q.hasBleedProfile());
    q.clearBleedProfile();
    CHECK_FALSE (q.hasBleedProfile());

    // Damaged session data must not crash or change anything.
    juce::MemoryBlock broken (saved.getData(), saved.getSize() / 2);
    q.setStateInformation (broken.getData(), (int) broken.getSize());
    q.setStateInformation (nullptr, 0);
}

TEST_CASE ("Parameters: unique identifiers, text round trip, every factory preset loads", "[plugin][presets]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    ZygoteRepairProcessor p;
    juce::StringArray ids, names;
    juce::Random random (3);
    for (auto* prm : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            INFO (r->getParameterID() << " / " << r->getName (100));
            CHECK_FALSE (ids.contains (r->getParameterID()));
            CHECK_FALSE (names.contains (r->getName (100)));
            ids.add (r->getParameterID());
            names.add (r->getName (100));
            for (int k = 0; k < 4; ++k)
            {
                const float v = k == 0 ? 0.0f : (k == 1 ? 1.0f : random.nextFloat());
                const auto text = r->getText (v, 64);
                const float back = r->getValueForText (text);
                INFO (text << " -> " << back << " expected " << v);
                CHECK (r->getText (back, 64) == text);
            }
        }
    // The middle of a frequency control is the geometric mean, and its text has no stray decimals.
    auto* focus = dynamic_cast<juce::RangedAudioParameter*> (p.getValueTreeState().getParameter ("windFocus"));
    REQUIRE (focus != nullptr);
    CHECK_THAT (focus->convertFrom0to1 (0.5f), Catch::Matchers::WithinRel (std::sqrt (200.0f * 20000.0f), 1e-3f));
    CHECK (focus->getText (focus->convertTo0to1 (204.4f), 64) == "204 Hz");
    CHECK (ids.size() == p.getParameters().size());
    CHECK (ids.size() == zygote::repair::kNumParams);
    auto& pm = p.getPresetManager();
    for (int i = 0; i < (int) pm.getPresets().size(); ++i)
        if (pm.getPresets()[(size_t) i].factory)
            CHECK (pm.load (i));
}

TEST_CASE ("Random settings, block sizes, sample rates and resets stay finite", "[plugin][stability]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    juce::Random random (11);
    for (const double fs : { 44100.0, 96000.0 })
    {
        ZygoteRepairProcessor p;
        p.setPlayConfigDetails (2, 2, fs, 512);
        p.prepareToPlay (fs, 512);
        juce::MidiBuffer midi;
        bool finite = true;
        float peak = 0.0f;
        for (int round = 0; round < 40; ++round)
        {
            for (int k = 0; k < 12; ++k)
            {
                auto* prm = p.getParameters()[random.nextInt (p.getParameters().size())];
                if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm); r != nullptr && ! r->getParameterID().endsWith ("In") && ! r->getParameterID().endsWith ("Out")
                                                                               && ! r->getParameterID().endsWith ("Gain"))
                    r->setValueNotifyingHost (random.nextFloat());
            }
            for (int b = 0; b < 6; ++b)
            {
                const int n = 1 + random.nextInt (512);
                auto io = noiseBuffer (2, n, round * 10 + b, b == 3 ? 0.0f : 0.3f);
                p.processBlock (io, midi);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        finite = finite && std::isfinite (io.getSample (c, i));
                        peak = std::max (peak, std::abs (io.getSample (c, i)));
                    }
            }
            if (round % 13 == 12)
                p.reset();
        }
        INFO ("sample rate " << fs << " peak " << peak);
        CHECK (finite);
        CHECK (peak < 40.0f);
    }
}

TEST_CASE ("The editor opens and closes while audio runs", "[plugin][editor]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    ZygoteRepairProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 256);
    p.prepareToPlay (48000.0, 256);
    juce::MidiBuffer midi;
    for (int k = 0; k < 3; ++k)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
        REQUIRE (editor != nullptr);
        auto io = noiseBuffer (2, 256, k);
        p.processBlock (io, midi);
    }
}
