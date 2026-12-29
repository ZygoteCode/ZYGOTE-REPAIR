#pragma once

#include "DSP/Zyda/Analysis/SpectralFeatures.h"
#include "DSP/Zyda/Core/DelayLine.h"
#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Core/OnePole.h"
#include "DSP/Zyda/Filtering/Svf.h"
#include "DSP/Zyda/Engine/ZCFM/ConsonantFidelityMatrix.h"
#include "DSP/Zyda/Engine/ZDCE/DynamicControl.h"
#include "DSP/Zyda/Engine/ZIG/IntelligibilityGuard.h"
#include "DSP/Zyda/Engine/ZLPE/GainShaper.h"
#include "DSP/Zyda/Engine/ZNSE/NeuralEstimator.h"
#include "DSP/Zyda/Engine/ZSCE/SibilanceClassifier.h"
#include "DSP/Zyda/Engine/ZSCI/SibilanceProfile.h"
#include "DSP/Zyda/Engine/ZSCI/Telemetry.h"
#include "DSP/Zyda/Engine/ZSCI/ZydaParameters.h"
#include "DSP/Zyda/Engine/ZSLE/SibilanceLeveler.h"
#include "DSP/Zyda/Engine/ZSSE/DynamicFilters.h"
#include "DSP/Zyda/Engine/ZSSE/SpectralEngine.h"
#include "DSP/Zyda/Engine/ZTPE/EventTracker.h"
#include "DSP/Zyda/Engine/ZWSE/WhistleSuppressor.h"

#include <array>

namespace zygote::dsp
{
/** Block summary for the GUI (plain data, filled by every process() call). */
struct ZydaMeters
{
    float grSDb = 0.0f, grShDb = 0.0f, grStage2Db = 0.0f, grBroadbandDb = 0.0f, grTotalDb = 0.0f; // block maxima
    float sibilanceProbability = 0.0f, confidence = 0.0f;
    bool eventActive = false;
    int eventPhase = 0;
    float eventPeakHz = 0.0f, cutHzS = 0.0f, cutHzSh = 0.0f, splitHz = 4500.0f;
    std::array<float, kNumEventClasses> classes {};
    float cSib = 0.0f, cFric = 0.0f, cTrans = 0.0f, cHarm = 0.0f, cIntell = 1.0f, guardCost = 0.0f;
    float inputPeakDb = -120.0f, outputPeakDb = -120.0f, inputRmsDb = -120.0f, outputRmsDb = -120.0f, removedRmsDb = -120.0f;
    float outputCorrelation = 1.0f;
    float voiceDb = -120.0f, centroidHz = 0.0f, flatness = 0.0f, contrastDb = 0.0f, periodicity = 0.0f, zcrHz = 0.0f;
    float typicalSPeakHz = 0.0f, typicalShPeakHz = 0.0f, typicalRelDb = 0.0f, profileEvents = 0.0f;
    bool learning = false;
    float learnProgress = 0.0f;
    int latencySamples = 0;
    int processing = 0;           // effective Processing
    bool spectralActive = false, linearPhaseActive = false, spectralUnavailable = false;
    float autoGainDb = 0.0f;
    int blockSamples = 0;

    // S Leveler: gain now (signed, > 0 reduces), this voice's usual sibilant level and the last
    // finished sibilant (level re the voice as sung, gain it got); levelerEvents counts them.
    bool levelerOn = false;
    float levelerGainDb = 0.0f, levelerTypicalDb = 0.0f, levelerLastLevelDb = 0.0f, levelerLastGainDb = 0.0f;
    float levelerHz = 0.0f; // corner of its shelf
    int levelerEvents = 0;
    // De-Whistle: centre and depth of the narrow cuts (block maxima)
    bool whistleOn = false;
    std::array<float, WhistleTracker::kNotches> whistleHz {}, whistleDb {};
};

/** ZSCI - ZYGOTE Sibilance Coordination Intelligence: the complete ZYDA engine
    (docs/architecture/zyda_architecture.md). Owns the analysis channels (ZSCE features and
    classifier, ZTPE events, ZCFM, ZDCE demands), the processing lanes (ZLPE shaping, ZSSE/ZRPE
    IIR or STFT processing), stereo linking, sidechain, listening tools, profile and telemetry.
    prepare() allocates; process() is real-time safe (no allocation, no locks, no I/O). */
class ZydaProcessor
{
public:
    static constexpr int kMaxChannels = 2;

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset() noexcept;
    /** Starts again as a new engine would, keeping the settings and the Custom profile: nothing heard before is
        left, neither in the delay lines nor in what has been learnt about the voice. Real-time safe. */
    void restart() noexcept;

    /** Takes effect at the next process() call (audio thread). */
    void setParameters (const ZydaParameters& p) noexcept;

    /** In-place processing. sidechain may be null (internal detection). */
    void process (float* const* channels, int numChannels, int numSamples,
                  const float* const* sidechain = nullptr, int numSidechainChannels = 0) noexcept;

    /** Latency (samples) of the current settings, as reported to the host. */
    [[nodiscard]] int latencySamples() const noexcept { return config.latency + config.levelerDelay; }
    /** Latency of any settings at any rate (pure function: the plugin uses it to report). */
    [[nodiscard]] static int latencyFor (const ZydaParameters& p, double sampleRate) noexcept;

    /** Sibilance Profile learning: analyses `seconds` of voice, then freezes the Custom profile. */
    void startLearning (double seconds) noexcept;
    void cancelLearning() noexcept;
    [[nodiscard]] bool isLearning() const noexcept { return learning; }
    [[nodiscard]] bool hasCustomProfile() const noexcept { return customValid; }
    /** Learned Custom values (for saving with the session) and their restore. */
    struct CustomProfile { double sPeakHz = 6500.0, shPeakHz = 3500.0, typicalRelDb = -8.0, riseMs = 15.0, durationMs = 120.0; };
    [[nodiscard]] CustomProfile customProfile() const noexcept { return custom; }
    void setCustomProfile (const CustomProfile& c) noexcept { custom = c; customValid = true; }

    /** Telemetry for the offline harness: rows of kTelNumColumns floats, one every `decimation`
        samples, written until maxRows. Pass nullptr to disable. */
    void setTelemetry (float* data, int maxRows, int decimation) noexcept;
    [[nodiscard]] int telemetryRows() const noexcept { return telRows; }

    [[nodiscard]] const ZydaMeters& meters() const noexcept { return blockMeters; }
    [[nodiscard]] double sampleRate() const noexcept { return fs; }

private:
    struct Analysis
    {
        FeatureExtractor features;
        SibilanceClassifier classifier;
        NeuralEstimator neural;    // runs only with the Neural engine
        StudioEstimator studio;    // Neural engine with Listen Ahead
        bool studioDue = false;    // a new millisecond has been heard
        ClassProbabilities alignedProbs {}; // Neural: about the instant whose audio meets the gains computed now
        ConsonantVector alignedVector;
        DelayLine harmonicDelay, compactDelay; // control rate: what was measured at that instant
        EventTracker tracker;
        ConsonantFidelityMatrix zcfm;
        DynamicControl dynamics;
        Svf scLowCut, scHighCut;
        ClassProbabilities probs {};
        RegionDemands demands;
        double target = 0.0;       // sibilant target probability after Sensitivity / Selectivity
        double centreS = 7000.0, centreSh = 3400.0; // energy centroid of each region during sibilants (5 ms)
        SibilanceLeveler leveler;  // runs only while the S Leveler is on
        double shelfHz = 2800.0;   // corner of the leveler's shelf: below the energy of the sibilant
        double hfSignal = 0.0;     // >= 2 kHz band signal (adaptive link coherence)
        DelayLine detectorDelay;   // detection listen, aligned with the output
    };

    struct Lane
    {
        DelayLine audioDelay, preDelay;
        DelayLine peakDelay, centreSDelay, centreShDelay, transDelay, presenceDelay, severityDelay, voicingDelay;
        DelayLine guardDelay;      // Preserved monitor: guard minus request gain, aligned with the output
        DelayLine dropDelay;       // how far the high band is below the top of the event (dB)
        DelayLine postAudio, postProbe, postGate; // Listen Ahead: the lane output, monitor and burst gate, D later
        LevelShelf postShelf;
        double postShelfHz = 0.0, burstGate = 1.0, postGain = 0.0, postSmooth = 0.0;
        double hfDrop = 0.0;
        GainShaper shapeS, shapeSh, shapeStage2, shapeBroadband, shapeReqS, shapeReqSh;
        ShaperAnticipation anticipation; // shared by the six shapers
        int thresholdQuiet = 0;    // samples with the S Leveler on and nothing left in the threshold stages
        DynamicBandCut cutS, cutSh, cutStage2;
        DynamicSplit split;
        Svf probeIn, probeOut;
        SpectralEngine stftHq, stftUltra;
        // control-rate inputs of the lane (held between control steps)
        double demandS = 0.0, demandSh = 0.0, demandStage2 = 0.0, demandBroadband = 0.0;
        double requestS = 0.0, requestSh = 0.0;
        double peakHz = 6000.0, centreS = 7000.0, centreSh = 3400.0, voicing = 0.0, trans = 0.0, presence = 0.0, severity = 0.0, confidence = 0.0, eventActive = 0.0;
        double releaseScale = 1.0;
        bool over = false;         // Neural: no sibilant any more at the instant the gains are for
        double sounding = 0.0;     // Neural: probability of a sibilant there, without the caution of the gains
        double grS = 0.0, grSh = 0.0, grStage2 = 0.0, grBroadband = 0.0; // last shaped values
        double cutHzS = 7000.0, cutHzSh = 3400.0; // centres of the region cuts, aligned with the lookahead

        // S Leveler
        LevelShaper levelShaper;
        LevelShelf levelShelf;
        DelayLine levelHfDelay, levelHzDelay;
        DelayLine bodyDelay;       // both optional stages: how much low band a voice would explain
        double body = 1.0;
        double levelGain = 0.0, levelGate = 0.0, levelHf = kFloorDb, levelTop = kFloorDb, levelHz = 2800.0;
        double grLevel = 0.0;      // applied, signed (dB, > 0 reduces)

        // De-Whistle
        WhistleTracker whistle;
        DelayLine whistleLossDelay; // control rate: what the cuts take at the instant the network speaks about
        std::array<DynamicBandCut, WhistleTracker::kNotches> notch;
        std::array<DelayLine, WhistleTracker::kNotches> notchHzDelay, notchDepthDelay;
        std::array<WhistleTracker::Notch, WhistleTracker::kNotches> notchTarget {}, notchNow {};
        bool whistleCandidate = false, whistleActive = false;
        double whistleAgeMs = 0.0, whistleStrength = 0.0, whistleLoss = 0.0;
        double whistleGate = 1.0;  // Neural: 0 where the sound that meets the cuts is no sibilant
        [[nodiscard]] bool notchesOpen() const noexcept
        {
            for (const auto& w : notchNow)
                if (w.depthDb > 0.0)
                    return true;
            return false;
        }
    };

    /** Everything derived from the parameters (audio thread copy). */
    struct Config
    {
        ZydaParameters p;
        ModeStrategy strategy;
        Processing processing = Processing::Hybrid;
        bool spectral = false, linearPhase = false, spectralUnavailable = false, ultra = false;
        int lookahead = 0;        // shaper lookahead (samples)
        int extra = 0;            // pre-delay in front of the STFT
        int latency = 0;
        int fftSize = 512;
        int holdSamples = 0;
        int rampSamples = 0;
        bool autoLookahead = false;
        bool neural = false;      // 0.6.0: the ZNSE network finds the sibilants
        bool studio = false;      // and the studio network places those of Listen Ahead
        bool studioEngine = false; // Studio: that network answers for everything
        int studioWait = 0;       // milliseconds its answers wait for the ramp
        int aligned = 0;          // Neural: how many samples after an instant the network speaks about it (0 with Classic)
        int neuralLag = 0;        // index of the output it does that with
        double neuralShift = 0.0; // logit added by Sensitivity and Confidence Threshold
        double attackDoubt = 0.0; // Transient Protection: logit taken at an abrupt attack out of quiet
        EventTracker::Config tracker;
        DynamicControl::Config dynamics;
        double attackS = 0.001, releaseS = 0.04;
        double sensitivityBias = 0.0, selectivity = 0.5;
        double transientGate = 0.6;
        double characterQScale = 1.0, splitShelfOct = 1.0, splitShelfRatio = 0.5;
        double broadbandAssist = 0.0;
        double floorGain = 0.03;
        double harmonicProtection = 0.6;
        double vocalCharacter = 0.0;
        double sPrior = 6500.0, shPrior = 3500.0, relPrior = -8.0, risePrior = 15.0;
        double profileThresholdOffset = 0.0;
        double outputGain = 1.0, mix = 1.0;
        bool leveler = false, whistle = false;  // the two optional stages
        bool levelerLong = false;  // 0.5.0 Listen Ahead: the leveler gain is applied after the lanes, D later
        int levelerDelay = 0;      // D (samples); the reported latency is latency + D
        int levelerRampOut = 0;
        int thresholdMemory = 0;   // how far back the shapers remember (samples)
        SibilanceLeveler::Config level;
        double whistleAmount = 1.0;
        int whistleDelay = 0;     // how much older than the newest analysis the audio at the cuts is, beyond 10 ms
    };

    void applyConfig (const ZydaParameters& p) noexcept;
    void controlStep() noexcept;
    void listenClassic (Analysis& a) noexcept;
    void listenNeural (Analysis& a) noexcept;
    void configureShapers (Lane& lane) noexcept;
    double processLane (Lane& lane, double x, double dryAligned, double& probeIn, double& probeOut) noexcept;
    void writeTelemetry (double input, double output) noexcept;
    void updateProfileDerived() noexcept;

    // Optional stages: none of this runs while they are off (and at rest).
    void restartOptionalStages (bool levelerStarts, bool whistleStarts) noexcept;
    void levelerControl() noexcept;
    void laneLevelerControl (Lane& lane, const Analysis& own, const Analysis& other, double link) noexcept;
    void laneWhistleControl (Lane& lane, const Lane& otherLane, const Analysis& lead, double link) noexcept;
    double levelerSample (Lane& lane, double burstGate) noexcept;
    double longLevelSample (Lane& lane, int laneIndex, double y, double& probe) noexcept;
    void whistleSample (Lane& lane, double x) noexcept;
    [[nodiscard]] bool levelerRuns (const Lane& l) const noexcept { return config.leveler || ! l.levelShaper.idle(); }
    [[nodiscard]] bool whistleRuns (const Lane& l) const noexcept { return config.whistle || l.notchesOpen(); }

    /** What the analysis said at the last control steps, for the interface: it shows what was heard about the sound that is
        leaving, not about the one that has just come in (0.6.0: with Studio or Listen Ahead they are a syllable apart). */
    struct Heard
    {
        ClassProbabilities classes {};
        ConsonantVector vector;
        double sibilant = 0.0, confidence = 0.0, peakHz = 0.0;
        int phase = 0;
        bool active = false;
    };
    static constexpr int kHeard = 2048; // control steps of a quarter of a millisecond: 500 ms
    std::array<Heard, kHeard> heard {};
    int heardAt = 0;
    void remember() noexcept;

    double fs = 48000.0;
    int channels = 2, maxBlock = 512;
    int numAnalyses = 1, numLanes = 1; // running now
    // Twin channels (0.5.0): while both inputs have been the same, bit by bit, since the start (a mono voice
    // on a stereo track), one analysis and one lane do for both, half the work; the first sample that
    // differs copies their state to the second channel. The output is the same to the last bit.
    bool twins = false;
    int fullChannels = 1; // analyses and lanes the settings ask for
    void applyTwins() noexcept { numAnalyses = numLanes = twins ? 1 : fullChannels; }
    void splitTwins() noexcept;
    void restartThresholdStages() noexcept;
    std::array<Analysis, kMaxChannels> analyses;
    std::array<Lane, kMaxChannels> lanes;
    std::array<DelayLine, kMaxChannels> dryDelay;
    Config config;
    ZydaParameters pending;
    bool pendingValid = false;
    bool prepared = false;

    // declick when the topology or latency changes
    double switchGain = 1.0, switchStep = 0.0;
    std::int64_t sampleIndex = 0; // input samples processed since reset (the leveler timeline counts in them)
    double currentLink = 0.0;     // stereo link of the last control step
    bool switching = false;
    ZydaParameters switchTarget;

    // profile
    SibilanceProfile profile, learnProfile;
    bool learning = false, customValid = false;
    double learnRemaining = 0.0, learnTotal = 1.0;
    CustomProfile custom;
    static constexpr double kFirstSplitHz = 4500.0;
    double splitHz = kFirstSplitHz, typicalS = 6500.0, typicalSh = 3500.0, typicalRel = -8.0, typicalRise = 15.0;
    double sharedVoice = kFloorDb;

    // adaptive link coherence (on the >= 2 kHz band signals of the two analyses)
    double coLR = 0.0, coLL = 0.0, coRR = 0.0, aCoherence = 0.0, coherence = 1.0;
    double aCentre = 0.0; // 5 ms smoothing of the region centroids, control rate
    double aNotch = 0.0;  // 3 ms smoothing of the whistle cuts, per sample

    // auto gain
    double pDry = 0.0, pOut = 0.0, aLoud = 0.0, autoGainDb = 0.0, aAutoGain = 0.0;

    // telemetry
    float* telData = nullptr;
    int telMax = 0, telDecimation = 64, telRows = 0, telCounter = 0;

    // meters
    ZydaMeters blockMeters;
    double corrXY = 0.0, corrXX = 0.0, corrYY = 0.0;
};

} // namespace zygote::dsp
