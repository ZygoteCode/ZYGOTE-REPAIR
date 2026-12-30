#pragma once

#include "DSP/Analysis/EventLog.h"
#include "DSP/Analysis/VoiceAnalyzer.h"
#include "DSP/Engine/Parameters.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace zygote::repair
{
inline constexpr int kMaxChannels = 2;

struct NetworkModel;
/** The networks of one module: one place for each quality (Live, Balanced, Studio), then the one for music, then two that De-Bleed uses when it works without a side-chain (in Live, and in the
    other qualities). All but the one for music were trained on voices and take anything else away. */
using NetworkSet = std::array<std::shared_ptr<const NetworkModel>, 6>;
inline constexpr std::size_t kForMusic = 3, kWithoutReference = 4;

/** Shared state handed to every module. Pointers stay valid for the duration of the call. */
struct ModuleContext
{
    double sampleRate = 48000.0;
    Quality quality = Quality::Balanced;
    const ParamSet* params = nullptr;
    const VoiceAnalyzer* voice = nullptr;
    EventLog* events = nullptr;
    std::int64_t inputTime = 0;              // input-clock time of the first sample entering the module
    bool linked = true;                      // channels share one detection
    std::array<float*, kMaxChannels> detector { nullptr, nullptr }; // filled with the detector signal when not null
};

/** What a module reports to the meters (written by the audio thread, read by the interface). */
struct ModuleMeter
{
    std::atomic<float> reductionDb { 0.0f }; // current attenuation or repair depth, dB (>= 0)
    std::atomic<float> activity { 0.0f };    // 0..1, how much of the recent audio was repaired
    std::atomic<float> value { 0.0f };       // module specific: hum frequency, noise floor, decay time ...
};

/** A repair that works on the time signal. All memory is allocated in prepare(); configure() and process()
    run on the audio thread. */
class TimeModule
{
public:
    virtual ~TimeModule() = default;
    virtual void prepare (double sampleRate, int maxBlock) = 0;
    virtual void reset() noexcept = 0;
    /** Structural settings (they may change the latency; the engine fades around the change). `freeLookahead`
        is how many samples ahead of the module's input the shared analysis already is.
        Returns the latency in samples. */
    virtual int configure (const ParamSet& p, Quality q, int freeLookahead) noexcept = 0;
    /** In place; the output is the input delayed by the configured latency plus the repair. */
    virtual void process (float* const* x, int channels, int n, const ModuleContext& context) noexcept = 0;
    /** As in SpectralModule. */
    virtual void setNetworks (const NetworkSet&) {}
    [[nodiscard]] virtual bool hasNetwork (Quality, bool) const noexcept { return false; }

    ModuleMeter meter;
};

/** Transform settings shared by the modules of one spectral group. */
struct SpectralLayout
{
    double sampleRate = 48000.0;
    int size = 1024, hop = 256, latency = 1024, bins = 513;
    Quality quality = Quality::Balanced; // of the transform
    Quality wanted = Quality::Balanced;  // as it was chosen: Studio takes the transform of Balanced where a network works
    bool music = false;                  // instruments, or a voice among them (Param::Content)
    int turn = 0;                        // networks that think once for two frames take turns, so that two of them never think in the same one: 0 or 1
    [[nodiscard]] double hopSeconds() const noexcept { return hop / sampleRate; }
    [[nodiscard]] double binHz() const noexcept { return sampleRate / size; }
    /** Per-frame coefficient of a one-pole smoother with time constant tau. */
    [[nodiscard]] float coefficient (double tauSeconds) const noexcept
    {
        return (float) (tauSeconds > 0.0 ? std::exp (-hopSeconds() / tauSeconds) : 0.0);
    }
    [[nodiscard]] int bin (double hz) const noexcept { return std::clamp ((int) std::lround (hz / binHz()), 0, bins - 1); }
};

/** One transform frame travelling through the spectral modules of a group. */
struct SpectralFrame
{
    int channels = 1;
    std::array<float*, kMaxChannels> re { nullptr, nullptr }, im { nullptr, nullptr };
    std::array<const float*, kMaxChannels> refRe { nullptr, nullptr }, refIm { nullptr, nullptr }; // side-chain
    bool hasReference = false;
    // Networks that were not trained for Live cannot use its lopsided window: every fourth frame they get the input of the group
    // through the window of Balanced. Null in all other frames, and where no such network works.
    std::array<const float*, kMaxChannels> listenRe { nullptr, nullptr }, listenIm { nullptr, nullptr };
    // As the network before this one had heard the frame, if it takes sounds of the same family (NetworkModule::afterFamily). Null otherwise.
    std::array<const float*, kMaxChannels> beforeRe { nullptr, nullptr }, beforeIm { nullptr, nullptr };
    std::int64_t time = 0;      // input-clock time of the centre of the synthesised segment
    const ModuleContext* context = nullptr;
    bool wantDetector = false;  // the module shall output its detector signal instead of the repair
};

/** A repair that works on short-time spectra. */
class SpectralModule
{
public:
    virtual ~SpectralModule() = default;
    virtual void prepare (double sampleRate, int maxBins) = 0;
    virtual void configure (const ParamSet& p, const SpectralLayout& layout) noexcept = 0;
    virtual void reset() noexcept = 0;
    /** Replaces the frame by its repaired version. A module that works with its network (usesNetwork) gives back the frame
        networkDelay() before it. */
    virtual void processFrame (SpectralFrame& frame) noexcept = 0;
    /** Weights for the modules that have a network. Allocates, never while the engine may process. */
    virtual void setNetworks (const NetworkSet&) {}
    /** One that can work in this quality, for voices or for music. */
    [[nodiscard]] virtual bool hasNetwork (Quality, bool) const noexcept { return false; }
    /** Frames by which the answer of the network lies behind the newest one. */
    [[nodiscard]] virtual int networkDelay (Quality, bool) const noexcept { return 0; }
    /** The network of this quality hears through SpectralFrame::listenRe. */
    [[nodiscard]] virtual bool networkListens (Quality, bool) const noexcept { return false; }
    /** After processFrame(): the frame it answered as its network had heard it, for the next network of the same family (SpectralFrame::beforeRe).
        Null: it belongs to none, or worked without a network. */
    [[nodiscard]] virtual const float* heardRe (int) const noexcept { return nullptr; }
    [[nodiscard]] virtual const float* heardIm (int) const noexcept { return nullptr; }
    /** Probability that a voice sounds now, as the network of the module hears it; below zero without one. */
    [[nodiscard]] virtual float voicePresence() const noexcept { return -1.0f; }

    ModuleMeter meter;
};

} // namespace zygote::repair
