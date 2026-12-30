#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Assistant/AssistantSession.h"
#include "DSP/Engine/RepairEngine.h"
#include "Models/ModelStore.h"
#include "Parameters/ParameterLayout.h"
#include "Presets/PresetManager.h"
#include "Utilities/EditHistory.h"
#include "Utilities/TelemetryExchange.h"

#include <mutex>

namespace zygote
{
/** ZYGOTE REPAIR audio processor (JUCE side). All signal processing lives in the JUCE-independent
    zygote_repair_dsp library; this class adapts host callbacks, buses, parameters, state, presets and the data
    the editor displays.

    Layouts: mono -> mono, stereo -> stereo, mono -> stereo; optional side-chain (reference for De-Bleed). */
class ZygoteRepairProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    ZygoteRepairProcessor();
    ~ZygoteRepairProcessor() override;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "ZYGOTE REPAIR"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParameter; }

    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return state; }
    presets::PresetManager& getPresetManager();
    EditHistory& getEditHistory() noexcept { return history; }

    /** Message thread: latest engine telemetry (returns false if nothing new). */
    bool readTelemetry (repair::RepairEngine::Telemetry& out) noexcept { return telemetry.read (out); }
    /** Message thread: defect events since the last call. */
    int readEvents (repair::DefectEvent* out, int maxEvents) noexcept;
    /** Message thread: mono input and output at full rate. The output lags by the latency of the telemetry. */
    int readAudio (float* input, float* output, int maxSamples) noexcept;
    static constexpr int kAudioCapacity = 65536, kEventCapacity = 512;
    /** Without an open editor nothing is copied for the displays. */
    void setDisplayWanted (bool wanted) noexcept { displayWanted.store (wanted, std::memory_order_relaxed); }

    /** Z-ARA. Message thread only. */
    AssistantSession& getAssistant() noexcept { return assistant; }
    bool startAssistant() { return assistant.start (readSettings(), models->networks (wantedVersion())); }
    [[nodiscard]] repair::ParamSet readSettings() const;
    /** Takes over a proposal as one step for undo; the settings from before go into the other slot. */
    void applyProposal (const std::vector<repair::Suggestion>& suggestions);

    /** The networks, shared by all instances. Message thread only. */
    models::ModelStore& getModels() noexcept { return *models; }
    /** Whose networks and rules are in use (Param::Networks): a session saved with version 0.1, 0.2 or 0.3 sounds as it did. */
    [[nodiscard]] int wantedVersion() const noexcept { return (int) (networksWanted->load (std::memory_order_relaxed) + 0.5f); }

    [[nodiscard]] double getEngineSampleRate() const noexcept { return engine.sampleRate(); }
    /** What De-Noise and De-Bleed have learned; both are saved with the session. */
    [[nodiscard]] bool hasNoiseProfile();
    void clearNoiseProfile();
    [[nodiscard]] bool hasBleedProfile();
    void clearBleedProfile();

protected:
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

private:
    struct Learned
    {
        repair::DeNoise::Profile noise;
        repair::DeBleed::Profile bleed;
    };

    void timerCallback() override;
    void publishDisplay (const float* in, const juce::AudioBuffer<float>& out, int channels, int n) noexcept;
    void refreshLearned();
    void sendLearned();
    void giveToEngine (const Learned& l) noexcept;
    struct Networks
    {
        int seen = 0, version = 0; // ModelStore::generation(), and whose networks these are
        std::array<repair::NetworkSet, repair::kNumModules> weights;
    };
    [[nodiscard]] Networks takeNetworks() const;
    /** Only while the audio thread is out of the engine. */
    void giveNetworks (const Networks& n);
    void exchangeNetworks();
    std::atomic<float>* networksWanted = nullptr;
    int versionGiven = 0;

    juce::AudioProcessorValueTreeState state;
    EditHistory history;
    params::ParameterReader reader;
    repair::RepairEngine engine;
    repair::ParamSet current;
    juce::AudioParameterBool* bypassParameter = nullptr;
    std::unique_ptr<presets::PresetManager> presetManager;
    std::atomic<int> engineLatency { 0 };

    TripleBuffer<repair::RepairEngine::Telemetry> telemetry;
    std::atomic<bool> displayWanted { false };
    std::vector<float> monoInput;
    juce::AbstractFifo audioFifo { kAudioCapacity };
    std::vector<float> audioIn, audioOut;
    juce::AbstractFifo eventFifo { kEventCapacity };
    std::vector<repair::DefectEvent> eventBuffer;
    std::uint64_t eventsSent = 0;

    AssistantSession assistant;
    juce::SharedResourcePointer<models::ModelStore> models;
    int modelsSeen = -1;

    // Learned profiles: audio thread -> state, state -> audio thread.
    TripleBuffer<Learned> learnedOut, learnedIn;
    Learned audioLearned;
    bool wasLearning = false;
    std::mutex learnedLock;
    Learned stored;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZygoteRepairProcessor)
};

} // namespace zygote
