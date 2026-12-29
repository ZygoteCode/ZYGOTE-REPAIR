#pragma once

namespace zygote::dsp
{
/** De-essing modes (spec section 7). Each one is a strategy (ModeStrategy), not a preset. */
enum class DeessMode : int
{
    NaturalVocal = 0, PrecisionSibilance, WideControl, SplitBand, FullBand,
    IntelligentHybrid, Broadcast, Singing, AggressiveRepair, Creative
};

/** Performance modes (spec 13.2): distinct engines with measured latency. */
enum class PerformanceMode : int { ZeroLatency = 0, LowLatency, Balanced, HighQuality, Ultra };

/** Processing topology. Auto lets the mode choose. */
enum class Processing : int { Auto = 0, WideBand, SplitBand, Multiband, Spectral, Hybrid };

enum class PhaseMode : int { Minimum = 0, Linear };

enum class StereoMode : int { Linked = 0, Independent, AdaptiveLink, MidOnly, SideOnly, DualMono };

enum class SidechainSource : int { Internal = 0, External, Blend };

/** Listening tools (spec 9.4 / 11.6); all aligned with the reported latency. */
enum class ListenMode : int { Output = 0, Input, Removed, Preserved, SibilanceOnly, Residual, Detection };

enum class SibilanceProfileType : int { Generic = 0, Bright, Dark, StrongSibilance, SoftSibilance, LongSibilance, ShortSibilance, Custom };

enum class LookaheadChoice : int { Off = 0, Ms1, Ms2, Ms5, Ms10, Ms15, Ms20, Ms30, Custom, Auto };

/** Who finds the sibilants (0.6.0). Classic: descriptors and the small classifier of 0.5.0, bit for bit. Neural: the live ZNSE
    network, which also says how loud each sibilant will be, so that it gets one reduction from its first sample, at any latency.
    Studio: the network that hears every sibilant to its end before it is reduced (about 170 ms of latency whatever the Lookahead;
    Zero Latency and Low Latency keep their promise and use the live network). */
enum class DetectorEngine : int { Classic = 0, Neural, Studio };

/** S Leveler lookahead (0.5.0): extra delay that lets the leveler hear each sibilant to its end. */
enum class LevelerLookahead : int { Off = 0, Ms300 };
[[nodiscard]] double levelerLookaheadMilliseconds (LevelerLookahead l) noexcept;

/** Every user-facing control of ZYGOTE DEESS (JUCE-independent). Percentages are 0..100. */
struct ZydaParameters
{
    DeessMode mode = DeessMode::NaturalVocal;
    PerformanceMode performance = PerformanceMode::Balanced;

    // Detection
    double thresholdDb = -12.0;        // relative to the voice level (or dBFS if absolute)
    bool absoluteThreshold = false;
    double sensitivity = 50.0;         // shifts the event decision
    double freqLowHz = 2000.0;         // detection / processing frequency range
    double freqHighHz = 16000.0;
    double scLowCutHz = 20.0;          // sidechain EQ
    double scHighCutHz = 20000.0;
    double selectivity = 50.0;         // spectral-shape requirement of the detector
    double focus = 0.0;                // -100 (/sh/) .. +100 (/s/)
    double vocalCharacter = 0.0;       // -100 dark .. +100 bright
    double transientSensitivity = 50.0;
    double eventDurationMs = 15.0;
    double confidenceThreshold = 50.0;

    // Dynamics
    double rangeDb = 8.0;
    double ratio = 4.0;
    double kneeDb = 6.0;
    double attackMs = 1.0;
    double releaseMs = 40.0;
    double holdMs = 5.0;
    double maxReductionDb = 18.0;
    double adaptiveAttack = 50.0;
    double adaptiveRelease = 50.0;
    double persistenceMs = 15.0;
    double gainFloorDb = -30.0;

    // Lookahead
    LookaheadChoice lookahead = LookaheadChoice::Ms5;
    double lookaheadCustomMs = 5.0;

    // Preservation
    double consonantProtection = 50.0;
    double fricativeProtection = 60.0;
    double transientProtection = 60.0;
    double harmonicPreservation = 60.0;
    double vocalBrightness = 50.0;
    double intelligibilityGuard = 60.0;
    double characterPreservation = 50.0;
    double naturalSibilanceDb = -14.0;
    double adaptiveReduction = 40.0;

    // Processing
    Processing processing = Processing::Auto;
    PhaseMode phase = PhaseMode::Minimum;

    // Multi-stage
    bool stage2 = false;
    double stage2ThresholdDb = 3.0;
    double stage2RangeDb = 6.0;

    // Profile
    SibilanceProfileType profile = SibilanceProfileType::Generic;

    // Stereo and sidechain
    StereoMode stereo = StereoMode::Linked;
    double stereoLink = 100.0;
    SidechainSource sidechain = SidechainSource::Internal;
    double sidechainAmount = 100.0;

    // Output
    double outputDb = 0.0;
    double mix = 100.0;
    bool autoGain = false;
    ListenMode listen = ListenMode::Output;

    // S Leveler (ZSLE): replaces the threshold stages with one gain per sibilant. Off by default.
    bool leveler = false;
    double levelerTargetDb = -12.0;    // wanted level of the sibilants re the voice
    double levelerEvenness = 100.0;    // 100: every sibilant on the target; 0: only the typical one
    double levelerLiftDb = 3.0;        // most a soft sibilant may be raised
    LevelerLookahead levelerLookahead = LevelerLookahead::Off; // 0.5.0: exact gain per sibilant, more latency

    // De-Whistle (ZWSE): narrow cuts that follow the whistle inside a sibilant. Off by default.
    bool whistle = false;
    double whistleAmount = 100.0;

    DetectorEngine engine = DetectorEngine::Classic;
};

/** What a mode changes in the engine logic (docs/architecture/zyda_architecture.md, section 7).
    Combined with the user controls in ZydaProcessor::setParameters(). */
struct ModeStrategy
{
    Processing processing = Processing::Hybrid; // used when the user leaves Processing on Auto
    double guardScale = 1.0;          // multiplies every guard weight
    double naturalOffsetDb = 0.0;     // added to Natural Sibilance
    double adaptiveScale = 1.0;       // multiplies Adaptive Reduction
    double thresholdOffsetDb = 0.0;
    double onThresholdOffset = 0.0;   // event decision threshold shift
    double durationScale = 1.0;       // event duration expectations
    double releaseScale = 1.0;
    double persistenceScale = 1.0;
    double cutQ = 1.2;                // dynamic cut Q before Character Preservation
    double broadbandAssist = 0.0;     // share of very harsh events moved to broadband gain
    double rangeLimitDb = 24.0;       // hard limit on Range
    double longEventRelease = 1.0;    // release scale for events longer than 150 ms
    bool forceStage2 = false;
    bool guardEnabled = true;
    bool naturalFloorEnabled = true;
};

ModeStrategy strategyFor (DeessMode mode) noexcept;

/** Lookahead in milliseconds for a choice (Auto -> the fixed Auto latency). */
double lookaheadMilliseconds (LookaheadChoice choice, double customMs) noexcept;

/** Largest lookahead a performance mode allows (ms). */
double maxLookaheadMilliseconds (PerformanceMode mode) noexcept;

inline constexpr double kAutoLookaheadMs = 10.0;
inline constexpr double kMaxLookaheadMs = 30.0;

} // namespace zygote::dsp
