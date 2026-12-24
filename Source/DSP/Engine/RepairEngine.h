#pragma once

#include "DSP/Analysis/EventLog.h"
#include "DSP/Analysis/VoiceAnalyzer.h"
#include "DSP/Core/Buffers.h"
#include "DSP/Core/ConstantOffset.h"
#include "DSP/Core/Stft.h"
#include "DSP/Engine/Parameters.h"
#include "DSP/Modules/DeBleed.h"
#include "DSP/Modules/DeNoise.h"
#include "DSP/Modules/Module.h"

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace zygote::repair
{
/** The last spectra of up to two channels. */
class SpectrumRing
{
public:
    void prepare (int maxBinsIn, int framesIn)
    {
        maxBins = maxBinsIn;
        frames = framesIn;
        data.assign ((std::size_t) (4 * maxBins * frames), 0.0f);
        at = 0;
    }
    void reset() noexcept { std::fill (data.begin(), data.end(), 0.0f); }
    /** Starts a new frame. */
    void advance() noexcept { at = (at + 1) % frames; }
    [[nodiscard]] float* re (int channel, int back = 0) noexcept { return data.data() + (std::ptrdiff_t) (4 * ((at + frames - back) % frames) + 2 * channel) * maxBins; }
    [[nodiscard]] float* im (int channel, int back = 0) noexcept { return re (channel, back) + maxBins; }

private:
    std::vector<float> data;
    int maxBins = 0, frames = 1, at = 0;
};

/** Linear-phase complementary split: low = FIR low-pass, high = delayed input minus low. */
class BandSplit
{
public:
    static constexpr int kMaxTaps = 1023;
    void prepare();
    void reset() noexcept;
    void configure (double hz, double sampleRate) noexcept;
    [[nodiscard]] int latency() const noexcept { return (taps - 1) / 2; }
    void process (const float* x, float* low, float* high, int n) noexcept;

private:
    int taps = 255, pos = 0;
    std::vector<float> coefficients, history;
};

/** Look-ahead peak limiter of the output stage (off by default). */
class Ceiling
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    [[nodiscard]] int latency() const noexcept { return length; }
    void process (float* const* x, int channels, int n, double ceilingDb) noexcept;

private:
    int length = 48, pos = 0;
    double release = 0.0, envelope = 1.0, sum = 0.0;
    std::vector<float> gains, minima;
    std::array<SampleDelay, kMaxChannels> delay;
};

/** Coordinated restoration engine (Z-CORE): orders the modules, fuses neighbouring spectral modules into one
    transform, aligns parallel lanes, shares the forensic analysis and reports the exact latency.
    prepare() allocates; process() never allocates, locks or waits. */
class RepairEngine
{
public:
    static constexpr int kCurvePoints = 160; // log-spaced 20 Hz .. 20 kHz

    /** Values for the interface; copied by the owner after process(). */
    enum class Alone
    {
        No,
        NoModel,
        OtherContent, // the networks know voices
        NoReference,  // De-Bleed waits for a side-chain
        LiveQuality   // the networks of De-Clip and Mouth De-Click would need more latency than Live allows
    };
    struct Telemetry
    {
        float inputDb = -120.0f, outputDb = -120.0f, inputPeak = 0.0f, outputPeak = 0.0f;
        float speechDb = -60.0f, noiseDb = -120.0f, snrDb = 0.0f, voicing = 0.0f, f0 = 0.0f, gainMatchDb = 0.0f;
        float bandwidth = 0.0f; // Hz, where the recording ends; 0: it uses the whole band
        int latency = 0;
        std::array<float, kNumModules> reductionDb {}, activity {}, value {}, load {};
        std::array<int, kNumModules> moduleLatency {}, upstream {};
        std::array<bool, kNumModules> active {}, spectral {};
        std::array<Alone, kNumModules> alone {}; // set to a network, but the signal processing works, and why
        std::array<float, kCurvePoints> noiseCurve {}, gainCurve {};
        bool curvesValid = false;
        std::int64_t time = 0; // input-clock time of the last input sample
        int restarts = 0;      // times the chain had to start again because a filter ran away
    };

    RepairEngine();
    ~RepairEngine();

    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    /** Copies the parameters; structural changes are applied inside process() behind a short crossfade. */
    void setParameters (const ParamSet& p) noexcept { pending = p; }
    /** Applies a structural change at once (offline use and before playback starts). */
    void applyNow() noexcept;

    /** Latency of the current parameters in samples. */
    [[nodiscard]] int latency() const noexcept { return plan.latency; }
    [[nodiscard]] double sampleRate() const noexcept { return fs; }

    /** In place, 1 or 2 channels; sidechain may be null. */
    void process (float* const* io, int channels, const float* const* sidechain, int numSamples) noexcept;

    [[nodiscard]] const Telemetry& telemetry() const noexcept { return tele; }
    [[nodiscard]] const EventLog& events() const noexcept { return log; }
    [[nodiscard]] const VoiceAnalyzer& voice() const noexcept { return analyzer; }
    /** Gives a module the weights of its networks. Allocates and starts the plan again: only while process() cannot run. */
    void setNetworks (ModuleId m, const NetworkSet& set);
    /** One network, in the place of the quality it was made for; null takes all of them away. */
    void setNetwork (ModuleId m, std::shared_ptr<const NetworkModel> weights, int place = -1);
    /** In the quality that is set now. */
    [[nodiscard]] bool hasNetwork (ModuleId m) const noexcept;
    /** Probability that a voice sounds, as the network of a running module hears it; below zero without one. For the thread that
        calls process(). */
    [[nodiscard]] float voicePresence (ModuleId m) const noexcept;
    [[nodiscard]] DeNoise& denoise() noexcept;
    [[nodiscard]] DeBleed& debleed() noexcept;

    static double curveFrequency (int i) noexcept { return 20.0 * std::pow (1000.0, (double) i / (kCurvePoints - 1)); }
    [[nodiscard]] static bool isStructural (Param p) noexcept;

private:
    static constexpr int kChunk = 256; // internal processing block

    enum class SplitKind
    {
        Full = 0,
        Bands,
        MidSide,
        LeftRight
    };

    /** One processing step of the plan: a time module, or a group of fused spectral modules. */
    struct Stage
    {
        bool spectral = false;
        int count = 0;
        std::array<ModuleId, kNumModules> modules {};
        int latency = 0, upstream = 0, bank = 0;
        // Spectral groups
        SpectralLayout layout;
        int window = 0;                           // which of the three window pairs
        bool listens = false;                     // Live with a network: it needs a window of its own
        std::array<int, kNumModules> lag {};      // frames each module gives back late (its network listens ahead)
    };
    struct Chain
    {
        int count = 0, latency = 0;
        std::array<Stage, kNumModules> stages {};
    };
    /** Main modules before the first lane module, the two aligned lanes, the remaining main modules. */
    struct Plan
    {
        Chain before, laneA, laneB, after;
        bool parallel = false, ceiling = false;
        SplitKind split = SplitKind::Full;
        int splitLatency = 0, splitUpstream = 0, laneLatency = 0, latency = 0;
    };
    struct Slot; // per-module processing state (delays for mix, listen, bypass)

    void buildPlan() noexcept;
    void buildChain (Chain& chain, const ModuleId* list, int count, int upstream, int& bank) noexcept;
    void configureModules() noexcept;
    void processChunk (float* const* io, int channels, const float* const* sidechain, int n) noexcept;
    void runChain (Chain& chain, float* const* x, int channels, int n, const float* const* sidechain) noexcept;
    void runTime (Stage& s, float* const* x, int channels, int n) noexcept;
    void runSpectral (Stage& s, float* const* x, int channels, int n, const float* const* sidechain) noexcept;
    void updateCurves (const Stage& s) noexcept;
    [[nodiscard]] static bool isSpectral (ModuleId m, const ParamSet& p) noexcept;
    [[nodiscard]] SpectralLayout layoutFor (Quality q) const noexcept { return layoutFor (q, asBefore()); }
    [[nodiscard]] SpectralLayout layoutFor (Quality q, bool classic) const noexcept;
    /** A session of version 0.1: its networks, and at 44.1 kHz its transform. */
    [[nodiscard]] bool asBefore() const noexcept { return params.choice (Param::Networks) == 1; }
    /** Where the window and the transform of a quality are. */
    [[nodiscard]] std::size_t windowOf (int quality) const noexcept { return (std::size_t) (quality + (asBefore() ? 3 : 0)); }
    [[nodiscard]] bool worksOnSpectra (ModuleId m) const noexcept;
    [[nodiscard]] bool worksWithNetwork (ModuleId m) const noexcept;

    double fs = 48000.0;
    int maxBlock = 512;
    ParamSet pending, params;
    Plan plan;
    bool built = false;
    int activeChannels = 2;

    VoiceAnalyzer analyzer;
    EventLog log;
    std::int64_t clock = 0; // input samples received
    std::array<std::unique_ptr<TimeModule>, kNumModules> timeModules;
    std::array<std::unique_ptr<SpectralModule>, kNumModules> spectralModules;
    std::array<std::unique_ptr<Slot>, kNumModules> slots;

    std::array<StftWindow, 6> windows; // of the three qualities, then as version 0.1 had them
    std::array<RealFft, 6> ffts;
    std::array<NetworkSet, kNumModules> networks {};
    static constexpr int kMaxBanks = 6;
    std::array<StftBank, kMaxBanks> banks;
    std::array<std::array<SampleDelay, kMaxChannels>, kMaxBanks> sideDelay;
    std::array<std::vector<float>, kMaxChannels> copyRe, copyIm;
    std::array<SpectrumRing, kMaxBanks> referenceRing;
    std::array<int, kMaxBanks> listenPhase {}; // Live: frames since the networks listened
    std::array<std::vector<float>, kMaxChannels> listenRe, listenIm, turnedRe, turnedIm; // left and right; middle and side
    std::vector<float> curveIn, curveOut;

    std::array<BandSplit, kMaxChannels> split;
    std::array<std::array<SampleDelay, kMaxChannels>, 2> laneDelay;
    std::array<SampleDelay, kMaxChannels> splitDry;
    std::array<std::vector<float>, 2 * kMaxChannels> laneBuffer;
    std::array<std::vector<float>, kMaxChannels> splitDryBuffer, moduleDry;

    std::array<SampleDelay, kMaxChannels> dry, offsetDelay;
    std::array<std::vector<float>, kMaxChannels> rawBuffer, dryBuffer, wetBuffer, sideBuffer, detectorBuffer, offsetBuffer;
    int oldLatency = 0, latencyFade = 0;
    Ceiling ceiling;
    Smoothed inGain, outGain, mix, bypassFade, deltaFade;

    enum class Transition
    {
        None,
        ToDry,
        Warm,
        ToWet
    };
    Transition transition = Transition::None;
    int transitionCount = 0;
    double wetAmount = 1.0;

    double matchDry = 0.0, matchWet = 0.0, matchGain = 1.0, matchPeak = 0.0;
    double levelIn = 0.0, levelOut = 0.0, peakIn = 0.0, peakOut = 0.0;
    float heldPeak = 0.0f; // loudest input of the last seconds
    std::int64_t curveTime = 0;
    std::array<double, kNumModules> loadSeconds {};
    std::array<ConstantOffset, kMaxChannels> offset;
    float offsetBack = 1.0f; // the modules never see an offset; it is only gone for good when De-Hum is on
    bool listening = false; // a module earlier in the chain replaced the signal by what it removed
    Telemetry tele;
};

} // namespace zygote::repair
