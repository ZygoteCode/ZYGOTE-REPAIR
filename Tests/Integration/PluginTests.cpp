// Plug-in integration: bus layouts, parameters, latency, state, bypass, A/B, presets, stability.
#include "PluginProcessor/PluginProcessor.h"
#include "Support/Signals.h"

#if __has_include(<ZygoteRepairModels.h>)
 #include <ZygoteRepairModels.h>
 #define ZYGOTE_TEST_MODELS 1
#endif

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <memory>

using zygote::ZygoteRepairProcessor;
using zygote::repair::Param;
namespace params = zygote::params;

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
        setParam (p, Param::NoiseMode, 1); // the network has nothing to learn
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

TEST_CASE ("A preset of an earlier version means what it meant then, also where it says nothing", "[plugin][presets]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    ZygoteRepairProcessor p;
    auto& pm = p.getPresetManager();
    // A copy of a factory preset holds only what differs from the defaults.
    const auto text = [] (int schema) { return R"({"schema":"zygote-repair-preset","schemaVersion":)" + juce::String (schema) + R"(,"name":"Copy","parameters":{"noiseOn":1,"breathOn":1,"humOn":1,"humHarmonics":20}})"; };
    // Schema 1: until 0.2. Schema 2: 0.3. Schema 3: since 0.4.
    const std::pair<Param, std::array<float, 3>> changed[] { { Param::WindReduction, { 36, 40, 40 } }, { Param::NoiseReduction, { 40, 48, 48 } }, { Param::MouthReduction, { 24, 40, 40 } }, { Param::BreathMode, { 0, 2, 2 } },
                                                             { Param::EssEngine, { 2, 2, 0 } },       { Param::ReverbLevel, { 0, 0, 1 } },     { Param::BleedLeakage, { 36, 36, 40 } } };
    for (const int schema : { 1, 2, 3 })
    {
        REQUIRE (pm.applyJson (text (schema), {}).wasOk());
        for (const auto& [param, values] : changed)
        {
            INFO (zygote::params::idOf (param) << ", schema " << schema);
            CHECK_THAT (getParam (p, param), Catch::Matchers::WithinAbs (values[(size_t) schema - 1], 1e-3));
        }
        CHECK_THAT (getParam (p, Param::HumHarmonics), Catch::Matchers::WithinAbs (20.0, 1e-3)); // what it says counts
        CHECK (getParam (p, Param::NoiseOn) > 0.5f);
    }
    CHECK (pm.applyJson (text (4), {}).failed()); // from a later version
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

TEST_CASE ("The assistant hears the input, and its proposal is one step that can be undone and compared", "[plugin][assistant]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    ZygoteRepairProcessor p;
    const double fs = 48000.0;
    p.setPlayConfigDetails (2, 2, fs, 512);
    setParam (p, Param::NoiseReduction, 9.0f);
    p.prepareToPlay (fs, 512);
    CHECK_FALSE (p.getAssistant().isListening());
    CHECK_FALSE (p.startAssistant()); // nothing heard yet
    p.getAssistant().listen();

    auto x = zygote::test::voice ((int) (7.0 * fs), fs);
    const auto hum = zygote::test::sine ((int) x.size(), 60.0, fs, 0.03f);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> io (2, 512);
    for (int at = 0; at + 512 <= (int) x.size(); at += 512)
    {
        for (int i = 0; i < 512; ++i)
            for (int c = 0; c < 2; ++c)
                io.setSample (c, i, x[(size_t) (at + i)] + hum[(size_t) (at + i)]);
        p.processBlock (io, midi);
    }
    // A stopped transport sends zeros: they do not push the recording out.
    for (int k = 0; k < 400; ++k)
    {
        io.clear();
        p.processBlock (io, midi);
    }
    CHECK (p.getAssistant().secondsHeard() > 6.5);
    CHECK (p.getAssistant().secondsHeard() < 8.0);
    REQUIRE (p.startAssistant());
    CHECK_FALSE (p.startAssistant()); // one at a time
    for (int k = 0; k < 1200 && p.getAssistant().isRunning(); ++k)
        juce::Thread::sleep (50);
    const auto report = p.getAssistant().takeReport();
    REQUIRE (report != nullptr);
    CHECK (p.getAssistant().takeReport() == nullptr); // handed over once
    CHECK (getParam (p, Param::HumOn) < 0.5f);          // nothing has been applied so far

    const int steps = p.getEditHistory().getNumUndoSteps();
    p.applyProposal (report->suggestions);
    CHECK (getParam (p, Param::HumOn) > 0.5f);
    CHECK_THAT (getParam (p, Param::HumMode), Catch::Matchers::WithinAbs (2.0, 1e-3));
    CHECK (p.getEditHistory().getNumUndoSteps() == steps + 1);
    p.getEditHistory().selectSlot (1); // the settings from before
    CHECK (getParam (p, Param::HumOn) < 0.5f);
    CHECK_THAT (getParam (p, Param::NoiseReduction), Catch::Matchers::WithinAbs (9.0, 1e-3));
    p.getEditHistory().selectSlot (0);
    CHECK (getParam (p, Param::HumOn) > 0.5f);
    for (int k = 0; k < 3; ++k)
        p.getEditHistory().undo();
    CHECK (getParam (p, Param::HumOn) < 0.5f);

    // Closing in the middle of an analysis must neither hang nor crash.
    REQUIRE (p.startAssistant());
    juce::Thread::sleep (30);
}

TEST_CASE ("Sessions of versions 0.1 to 0.3 keep their networks and rules, new ones take the present ones", "[plugin][models][state]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    ZygoteRepairProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    CHECK (p.wantedVersion() == 0);
    juce::MemoryBlock now;
    p.getStateInformation (now);
    const auto id = params::idOf (Param::Networks);
    const auto windowSays = [&p] (const juce::String& text) {
        const std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
        for (auto* c : editor->getChildren())
            if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->getButtonText() == text)
                return true;
        return false;
    };
    CHECK (windowSays ("MODELS"));

    for (const int saved : { 1, 2, 3 })
    {
        // What version 0.1 wrote: the same tree without the new parameter. Version 0.2 wrote it, and `Current` meant its own networks.
        auto tree = juce::ValueTree::fromXml (*juce::AudioProcessor::getXmlFromBinary (now.getData(), (int) now.getSize()));
        tree.setProperty ("stateVersion", saved, nullptr);
        for (int i = tree.getNumChildren(); --i >= 0;)
            if (saved == 1 && tree.getChild (i).getProperty ("id").toString() == id)
                tree.removeChild (i, nullptr);
        juce::MemoryBlock old;
        juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), old);
        p.setStateInformation (old.getData(), (int) old.getSize());
        CHECK (p.wantedVersion() == saved);
        CHECK (windowSays ("SOUND OF 0." + juce::String (saved))); // or nobody would know why an update changes nothing
        // Saved again it stays as it is, until somebody switches.
        juce::MemoryBlock again;
        p.getStateInformation (again);
        p.setStateInformation (now.getData(), (int) now.getSize());
        CHECK (p.wantedVersion() == 0);
        p.setStateInformation (again.getData(), (int) again.getSize());
        CHECK (p.wantedVersion() == saved);
        // A session of version 0.2 that already used the networks of 0.1 goes on with them.
        if (saved > 1)
        {
            for (auto child : tree)
                if (child.getProperty ("id").toString() == id)
                    child.setProperty ("value", 1.0, nullptr);
            juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), old);
            p.setStateInformation (old.getData(), (int) old.getSize());
            CHECK (p.wantedVersion() == 1);
        }
    }
    // A preset is no session: it leaves the choice alone.
    CHECK (params::isExcludedFromPresets (id));
}

TEST_CASE ("A choice that has grown keeps the positions hosts have written into automation", "[plugin][parameters]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    ZygoteRepairProcessor p;
    auto* method = p.getValueTreeState().getParameter (params::idOf (Param::ClipMethod));
    REQUIRE (method != nullptr);
    const juce::StringArray old { "Smooth", "Autoregressive", "Sparse", "Hybrid" };
    for (int i = 0; i < old.size(); ++i)
    {
        method->setValueNotifyingHost ((float) i / 3.0f);
        CHECK (method->getCurrentValueAsText() == old[i]);
        CHECK (juce::roundToInt (method->convertFrom0to1 (method->getValue())) == i);
    }
    // The list box steps evenly through the items in the order of their positions.
    const auto items = params::choicesOf (*method);
    REQUIRE (items.size() == 5);
    for (int i = 0; i < items.size(); ++i)
    {
        method->setValueNotifyingHost ((float) i / 4.0f);
        CHECK (method->getCurrentValueAsText() == items[i]);
        CHECK (params::valueOfChoice (*method, items[i]) == juce::roundToInt (method->convertFrom0to1 (method->getValue())));
        CHECK (juce::roundToInt (method->getValue() * 4.0f) == i);
    }
    CHECK (items[2] == "Neural");
}

#ifdef ZYGOTE_TEST_MODELS
TEST_CASE ("Every network inside the plug-in reaches its module, and the versions do not mix", "[plugin][models]")
{
    using zygote::models::ModelStore;
    using zygote::models::Place;
    using zygote::repair::ModuleId;
    juce::ScopedJuceInitialiser_GUI juce;
    ModelStore::setFolderOverride (juce::File::createTempFile ("zyrepair-models")); // nothing is installed there
    {
        const ModelStore store;
        // Nothing is read before a session asks, and then only what it needs: the present networks, and those of version 0.2 that De-Plosive and De-Bleed keep.
        CHECK (store.inMemory() == 0);
        const auto today = store.networks (ModelStore::kCurrent);
        const int now = store.inMemory();
        CHECK (now == (int) std::count_if (store.entries().begin(), store.entries().end(), [] (const auto& e) { return e.place != Place::Classic && e.task != "mouth"; })
                          + (int) std::count_if (store.earlier().begin(), store.earlier().end(), [] (const auto& e) { return (e.task == "wind" || e.task == "bleed") && e.generation == 2; }));
        {
            const auto once = store.networks (ModelStore::kCurrent); // a second instance shares them
            CHECK (once == today);
            CHECK (store.inMemory() == now);
        }
        const auto first = store.networks (ModelStore::kVersion01), third = store.networks (ModelStore::kVersion03);
        for (const auto& e : store.entries())
        {
            bool there = false;
            const auto weights = store.weightsOf (e);
            REQUIRE (weights != nullptr);
            // The large network of Mouth De-Click is there for sessions of 0.2 and 0.3 only.
            for (const auto& set : e.place == Place::Classic ? first : (e.task == "mouth" ? third : today))
                there = there || std::find (set.begin(), set.end(), weights) != set.end();
            INFO (e.task << ", " << zygote::models::nameOf (e.place));
            CHECK (there);
        }
        // What the head of a file says is what its weights are. (weightsOf() checks the sum, the structure and the test frames of each.)
        for (const auto* some : { &store.entries(), &store.earlier() })
            for (const auto& e : *some)
            {
                INFO (e.task << ", " << zygote::models::nameOf (e.place) << ", generation " << e.generation);
                const auto weights = store.weightsOf (e);
                REQUIRE (weights != nullptr);
                CHECK (juce::String (weights->task) == e.task);
                CHECK (weights->generation == e.generation);
                CHECK (weights->parameters == e.parameters);
                CHECK ((weights->kind == zygote::repair::NetworkModel::Kind::Grid ? (Place) weights->quality() : Place::Classic) == e.place);
            }

        // De-Plosive keeps what 0.2 had for wind, De-Wind has its successors where there are some.
        CHECK (today[(std::size_t) ModuleId::DePlosive] == store.networks (ModelStore::kVersion02)[(std::size_t) ModuleId::DePlosive]);
        CHECK (today[(std::size_t) ModuleId::DePlosive][1] != nullptr);
        // De-Bleed has two more, for work without a side-chain, and the plan of the engine does not ask which of them works: they are equally late.
        for (const std::size_t k : { 0, 1 })
        {
            const auto &with = today[(std::size_t) ModuleId::DeBleed][k], &without = today[(std::size_t) ModuleId::DeBleed][zygote::repair::kWithoutReference + k];
            REQUIRE (with != nullptr);
            REQUIRE (without != nullptr);
            CHECK (with->hasGuide());
            CHECK (! without->hasGuide());
            CHECK (without == store.networks (ModelStore::kVersion02)[(std::size_t) ModuleId::DeBleed][k]);
            CHECK (without->delay (k == 0) == with->delay (k == 0));
            CHECK (without->live == with->live);
            for (const int version : { ModelStore::kVersion01, ModelStore::kVersion02, ModelStore::kVersion03 })
                CHECK (store.networks (version)[(std::size_t) ModuleId::DeBleed][zygote::repair::kWithoutReference + k] == nullptr);
        }

        // What version 0.2.1 had in Live, Balanced and Studio, and for music: neither more nor less.
        struct Had
        {
            ModuleId module;
            std::array<bool, 4> places;
        };
        const auto old = store.networks (ModelStore::kVersion02);
        for (const auto& h : { Had { ModuleId::DeNoise, { true, true, true, false } }, Had { ModuleId::DeReverb, { true, true, true, true } }, Had { ModuleId::DeWind, { true, true, false, false } },
                               Had { ModuleId::DePlosive, { true, true, false, false } }, Had { ModuleId::DeBleed, { true, true, false, false } }, Had { ModuleId::DeClip, { false, true, false, false } },
                               Had { ModuleId::MouthDeClick, { false, true, false, false } } })
            for (std::size_t k = 0; k < h.places.size(); ++k)
            {
                const auto& n = old[(std::size_t) h.module][k];
                INFO (zygote::repair::moduleName (h.module) << ", place " << k);
                CHECK ((n != nullptr) == h.places[k]);
                CHECK ((n == nullptr || n->generation <= 2));
            }

        // What version 0.3 had: a network of its own for nine places, those of 0.2 for the others, and nothing that came later.
        struct Generation
        {
            ModuleId module;
            std::array<int, 4> of; // 0: none
        };
        for (const auto& h : { Generation { ModuleId::DeNoise, { 3, 3, 3, 0 } }, Generation { ModuleId::DeReverb, { 3, 3, 3, 2 } }, Generation { ModuleId::DeWind, { 2, 3, 3, 0 } }, Generation { ModuleId::DePlosive, { 2, 2, 0, 0 } },
                               Generation { ModuleId::DeBleed, { 2, 2, 0, 0 } }, Generation { ModuleId::DeClip, { 3, 3, 0, 0 } }, Generation { ModuleId::MouthDeClick, { 0, 2, 0, 0 } } })
            for (std::size_t k = 0; k < h.of.size(); ++k)
            {
                const auto& n = third[(std::size_t) h.module][k];
                INFO (zygote::repair::moduleName (h.module) << " in version 0.3, place " << k);
                CHECK ((n == nullptr ? 0 : n->generation) == h.of[k]);
            }

        // And they are the same files, known by the checksum at their end: sessions of that version have to sound as they did.
        std::vector<std::uint64_t> inside;
        for (int i = 0; i < ZygoteRepairModels::namedResourceListSize; ++i)
        {
            int size = 0;
            const char* data = ZygoteRepairModels::getNamedResource (ZygoteRepairModels::namedResourceList[i], size);
            REQUIRE (size > 8);
            std::memcpy (&inside.emplace_back(), data + size - 8, 8);
        }
        for (const std::uint64_t sum : { 0xb2ee8e5c2095ca4dull, 0x0f9eca078f84cfdaull, 0x1b4202df713af8e3ull, 0x79cd2a4dbc4a1cc5ull, 0xc5e4db389b11dc16ull, 0x9e2fbbf9dae9d7bcull, 0x6a971bbc1d99db00ull, 0xe2d32c8f8fa6c3b6ull,
                                         0x3d2d43972d1231d6ull, 0x29e73f971027ccc7ull, 0x6f14fe53dbc6425full, 0x528ebe7cc629ec47ull, 0x315e7eb689dd8e7cull, 0xc8da533e97ee5151ull, 0x416a88ef2404ee29ull, 0x78a51adf15c333b1ull,
                                         0x3801b324642afbd8ull,
                                         // those of 0.3
                                         0x1358c1088f84cbc9ull, 0x2f8c3c1cf383e0f3ull, 0x51deee83635ec6adull, 0x286f70b76ab746a2ull, 0xfaa185997a3773dbull, 0x62dc4a3b403ca537ull, 0x981e6e4b405fa71bull, 0xb8ac125b19aa1e6dull,
                                         0xd894b849e5ffd23full, 0x825b4ff5928c9330ull })
        {
            INFO (juce::String::toHexString ((juce::int64) sum));
            CHECK (std::find (inside.begin(), inside.end(), sum) != inside.end());
        }

        CHECK (today[(std::size_t) ModuleId::MouthDeClick][1] == nullptr);
        // In sessions of version 0.3 the large network of Mouth De-Click works beside the small one, and its latency says so. The present way needs a quarter less.
        for (const auto& [version, latency] : { std::pair { 3, 1536 }, std::pair { 0, 1137 } })
        {
            ZygoteRepairProcessor p;
            p.setPlayConfigDetails (2, 2, 48000.0, 512);
            setParam (p, Param::MouthOn, 1);
            setParam (p, Param::Networks, (float) version);
            p.prepareToPlay (48000.0, 512);
            CHECK (p.getLatencySamples() == latency);
        }
    }
    ModelStore::setFolderOverride ({});
}

// Not part of the suite: zyrepair_plugin_tests.exe [load]
TEST_CASE ("How long the networks take to open", "[.][load]")
{
    using zygote::models::ModelStore;
    juce::ScopedJuceInitialiser_GUI juce;
    ModelStore::setFolderOverride (juce::File::createTempFile ("zyrepair-models"));
    const auto ms = [] (auto&& work) {
        const auto from = std::chrono::steady_clock::now();
        work();
        return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - from).count();
    };
    std::unique_ptr<ModelStore> store;
    const double heads = ms ([&] { store = std::make_unique<ModelStore>(); });
    decltype (store->networks (0)) today;
    const double present = ms ([&] { today = store->networks (ModelStore::kCurrent); });
    const int needed = store->inMemory();
    today = {};
    // What the first plug-in of a host did when it opened, until version 0.3: read all it had, one after the other. All of those files are still there.
    std::vector<std::shared_ptr<const zygote::repair::NetworkModel>> had;
    std::size_t bytes = 0;
    const double before = ms ([&] {
        for (const auto* some : { &store->entries(), &store->earlier() })
            for (const auto& e : *some)
                if (e.generation <= 3)
                {
                    had.push_back (store->weightsOf (e));
                    bytes += (std::size_t) e.bytes;
                }
    });
    WARN ("heads of " << store->entries().size() + store->earlier().size() << " networks: " << heads << " ms; the " << needed << " of today: " << present << " ms; the " << had.size() << " of version 0.3 (" << (double) bytes / 1048576.0
                      << " MB), one after the other: " << before << " ms");
    ModelStore::setFolderOverride ({});
}

TEST_CASE ("Models: a newer network from a file leaves the earlier one within reach, an older one is refused", "[plugin][models]")
{
    using zygote::models::ModelStore;
    using zygote::models::Place;
    using zygote::repair::ModuleId;
    juce::ScopedJuceInitialiser_GUI juce;
    const auto folder = juce::File::createTempFile ("zyrepair-models");
    ModelStore::setFolderOverride (folder);
    const auto inside = [] (const char* name) {
        for (int i = 0; i < ZygoteRepairModels::namedResourceListSize; ++i)
            if (juce::String (ZygoteRepairModels::originalFilenames[i]) == name)
            {
                int size = 0;
                const char* data = ZygoteRepairModels::getNamedResource (ZygoteRepairModels::namedResourceList[i], size);
                return juce::MemoryBlock (data, (size_t) size);
            }
        return juce::MemoryBlock();
    };
    const auto file = juce::File::createTempFile (".zrn");
    {
        // A newer network for De-Reverb with music, where the plug-in has one of the second generation: that of De-Noise under another name.
        auto data = inside ("noise-balanced.zrn");
        REQUIRE (data.getSize() > 1000);
        auto* bytes = static_cast<unsigned char*> (data.getData());
        std::int32_t words = 0;
        std::memcpy (&words, bytes + 4, 4);
        REQUIRE (std::memcmp (bytes + 12 + words, "noise", 5) == 0);
        std::memcpy (bytes + 12 + words, "music", 5);
        std::uint64_t sum = 14695981039346656037ull;
        for (size_t i = 0; i < data.getSize() - 8; ++i)
            sum = (sum ^ bytes[i]) * 1099511628211ull;
        std::memcpy (bytes + data.getSize() - 8, &sum, 8);
        file.replaceWithData (data.getData(), data.getSize());

        ModelStore store;
        const auto music = [&store] (int version) { return store.networks (version)[(size_t) ModuleId::DeReverb][zygote::repair::kForMusic]; };
        const auto before = music (ModelStore::kVersion02);
        REQUIRE (before != nullptr);
        REQUIRE (before->generation == 2);
        const auto result = store.install (file);
        INFO (result.getErrorMessage());
        REQUIRE (result.wasOk());
        const auto now = music (ModelStore::kCurrent);
        REQUIRE (now != nullptr);
        CHECK (now->generation >= 3);
        CHECK (music (ModelStore::kVersion02) == before); // sessions of 0.2 sound as they did
        CHECK (music (ModelStore::kVersion03) == (now->generation == 3 ? now : before));
        store.restore ("music", Place::Balanced);
        CHECK (music (ModelStore::kCurrent) == before);
    }
    {
        const auto old = inside ("noise-balanced-0.2.zrn");
        file.replaceWithData (old.getData(), old.getSize());
        ModelStore store;
        const auto result = store.install (file);
        CHECK (result.failed());
        CHECK (result.getErrorMessage().contains ("older"));
        CHECK_FALSE (folder.getChildFile ("noise-balanced.zrn").existsAsFile());
    }
    file.deleteFile();
    folder.deleteRecursively();
    ModelStore::setFolderOverride ({});
}

TEST_CASE ("Models: built in, installed from a file, refused when damaged, restored", "[plugin][models]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    const auto folder = juce::File::createTempFile ("zyrepair-models");
    zygote::models::ModelStore::setFolderOverride (folder);
    {
        zygote::models::ModelStore store;
        const auto files = std::count_if (ZygoteRepairModels::originalFilenames, ZygoteRepairModels::originalFilenames + ZygoteRepairModels::namedResourceListSize, [] (const char* f) {
            return ! juce::String (f).endsWith ("-0.2.zrn") && ! juce::String (f).endsWith ("-0.3.zrn"); // a network of an earlier version with a successor is there for old sessions and not listed
        });
        REQUIRE (store.entries().size() == (size_t) files);
        for (const auto& e : store.entries())
        {
            INFO (e.task << " " << e.error);
            CHECK (e.isReady());
            CHECK_FALSE (e.installed);
            CHECK (e.licence.isNotEmpty());
            CHECK (e.data.isNotEmpty());
        }
        const auto task = store.entries().front().task;
        const auto place = store.entries().front().place;
        const auto hash = store.entries().front().hash;
        const auto name = place == zygote::models::Place::Classic ? task + ".zrn" : task + "-" + juce::String (zygote::models::nameOf (place)).toLowerCase() + ".zrn";
        int size = 0;
        const char* data = nullptr;
        for (int i = 0; i < ZygoteRepairModels::namedResourceListSize; ++i)
            if (juce::String (ZygoteRepairModels::originalFilenames[i]) == name)
                data = ZygoteRepairModels::getNamedResource (ZygoteRepairModels::namedResourceList[i], size);
        REQUIRE (data != nullptr);

        const auto file = juce::File::createTempFile (".zrn");
        juce::MemoryBlock damaged (data, (size_t) size);
        static_cast<char*> (damaged.getData())[size / 2] ^= 1;
        file.replaceWithData (damaged.getData(), damaged.getSize());
        const int before = store.generation();
        CHECK (store.install (file).failed());
        file.replaceWithData (data, (size_t) size / 3);
        CHECK (store.install (file).failed());
        CHECK (store.generation() == before);
        CHECK_FALSE (folder.getChildFile (name).existsAsFile());

        file.replaceWithData (data, (size_t) size);
        CHECK (store.install (file).wasOk());
        CHECK (store.generation() > before);
        CHECK (store.entries().front().installed);
        CHECK (store.entries().front().hash == hash);
        // A file that goes bad on the disk does not take the built-in model away.
        folder.getChildFile (name).replaceWithData (damaged.getData(), damaged.getSize());
        zygote::models::ModelStore again;
        CHECK (again.entries().front().isReady());
        CHECK_FALSE (again.entries().front().installed);
        CHECK (again.entries().front().error.isNotEmpty());
        again.restore (task, place);
        CHECK (again.entries().front().error.isEmpty());
        file.deleteFile();
    }
    // The engine of the plug-in works with them. Studio has a network of its own, which looks further ahead.
    for (const auto& [quality, latency] : { std::pair { 0, 256 }, std::pair { 1, 1536 }, std::pair { 2, 4096 } })
    {
        ZygoteRepairProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        setParam (p, Param::Quality, (float) quality);
        setParam (p, Param::NoiseOn, 1);
        setParam (p, Param::NoiseMode, 4);
        p.prepareToPlay (48000.0, 512);
        INFO ("quality " << quality);
        CHECK (p.getLatencySamples() == latency);
        const auto voice = zygote::test::voice (96000, 48000.0);
        const auto hiss = zygote::test::gaussian (96000, 3, 0.01f);
        juce::MidiBuffer midi;
        double in = 0.0, out = 0.0;
        for (int at = 0; at + 512 <= 96000; at += 512)
        {
            juce::AudioBuffer<float> io (2, 512);
            for (int i = 0; i < 512; ++i)
                for (int c = 0; c < 2; ++c)
                    io.setSample (c, i, hiss[(size_t) (at + i)] + (at < 48000 ? voice[(size_t) (at + i)] : 0.0f));
            p.processBlock (io, midi);
            if (at > 72000)
                for (int i = 0; i < 512; ++i)
                {
                    in += hiss[(size_t) (at + i)] * hiss[(size_t) (at + i)];
                    out += io.getSample (0, i) * io.getSample (0, i);
                }
        }
        INFO ("noise in the pause: " << 10.0 * std::log10 (out / in) << " dB");
        CHECK (out < 0.1 * in);
    }
    folder.deleteRecursively();
    zygote::models::ModelStore::setFolderOverride ({});
}
#endif
