#pragma once

#include "DSP/Assistant/RepairAssistant.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>
#include <vector>

namespace zygote
{
/** Runs the repair assistant beside the plug-in: keeps the last seconds of the input, and analyses a copy of them on a
    thread of its own. Nothing here waits for the audio thread or makes it wait. */
class AssistantSession final : private juce::Thread
{
public:
    static constexpr double kSeconds = 12.0, kLeast = 5.0; // kept, and needed at least
    using Networks = std::array<std::shared_ptr<const repair::NetworkModel>, repair::kNumModules>;

    AssistantSession() : juce::Thread ("ZYGOTE REPAIR assistant") {}
    ~AssistantSession() override { cancel(); }

    /** Before playback (never beside push): forgets what was heard. */
    void prepare (double sampleRate);
    /** Message thread: from now on the input is kept. Until then nothing is stored. */
    void listen();
    [[nodiscard]] bool isListening() const noexcept { return ring.load (std::memory_order_acquire) != nullptr; }
    /** Audio thread. Leaves out silence longer than half a second (a stopped transport). */
    void push (const float* const* in, int channels, const float* const* side, int n) noexcept;
    [[nodiscard]] double secondsHeard() const noexcept;

    /** Message thread: starts an analysis of what was heard; false when that is not enough or one is running. */
    bool start (const repair::ParamSet& settings, const Networks& networks);
    void cancel();
    [[nodiscard]] bool isRunning() const { return isThreadRunning(); }
    [[nodiscard]] float progress() const noexcept { return done.load (std::memory_order_relaxed); }
    /** The result, once, when it is ready. */
    [[nodiscard]] std::unique_ptr<repair::AssistantReport> takeReport();

private:
    /** Two channels of input and two of the side-chain. The samples are atomics: the copy may overlap the writing. */
    struct Ring
    {
        explicit Ring (int size) : capacity (size), samples ((std::size_t) (4 * size), 0.0f) {}
        const int capacity;
        std::vector<float> samples;
        std::atomic<std::int64_t> written { 0 };
        std::atomic<bool> stereo { false }, side { false };
    };
    void run() override;

    double fs = 48000.0;
    std::unique_ptr<Ring> owned;
    std::atomic<Ring*> ring { nullptr };
    int silent = 0;

    // For the analysis; owned by its thread while it runs.
    std::array<std::vector<float>, 4> audio;
    bool audioStereo = false, audioSide = false;
    double audioRate = 48000.0;
    repair::ParamSet base;
    repair::RepairAssistant assistant;
    std::atomic<float> done { 0.0f };
    juce::CriticalSection lock;
    std::unique_ptr<repair::AssistantReport> report;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AssistantSession)
};

} // namespace zygote
