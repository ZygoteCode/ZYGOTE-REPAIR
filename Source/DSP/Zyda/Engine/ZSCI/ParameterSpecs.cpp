#include "DSP/Zyda/Engine/ZSCI/ParameterSpecs.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace zygote::dsp
{
namespace
{
using K = ParamSpec::Kind;

constexpr std::array<const char*, 10> kModes { "Natural Vocal", "Precision Sibilance", "Wide Control", "Split-Band", "Full-Band",
                                               "Intelligent Hybrid", "Broadcast", "Singing", "Aggressive Repair", "Creative" };
constexpr std::array<const char*, 5> kPerformance { "Zero Latency", "Low Latency", "Balanced", "High Quality", "Ultra" };
constexpr std::array<const char*, 2> kThresholdModes { "Relative", "Absolute" };
constexpr std::array<const char*, 10> kLookahead { "Off", "1 ms", "2 ms", "5 ms", "10 ms", "15 ms", "20 ms", "30 ms", "Custom", "Auto" };
constexpr std::array<const char*, 6> kProcessing { "Auto", "Wide Band", "Split Band", "Multiband", "Spectral", "Hybrid" };
constexpr std::array<const char*, 2> kPhase { "Minimum", "Linear" };
constexpr std::array<const char*, 8> kProfiles { "Generic", "Bright", "Dark", "Strong Sibilance", "Soft Sibilance", "Long Sibilance",
                                                 "Short Sibilance", "Custom" };
constexpr std::array<const char*, 6> kStereo { "Linked", "Independent", "Adaptive Link", "Mid Only", "Side Only", "Dual Mono" };
constexpr std::array<const char*, 3> kSidechain { "Internal", "External", "Blend" };
constexpr std::array<const char*, 7> kListen { "Output", "Input", "Removed (Delta)", "Preserved", "Sibilance Only", "Residual", "Detection" };
constexpr std::array<const char*, 2> kLevelerLookahead { "Off", "300 ms" };
constexpr std::array<const char*, 3> kEngines { "Classic", "Neural", "Studio" };
constexpr std::array<const char*, 0> kNone {};

template <typename E>
E toEnum (double v, int count) noexcept
{
    return (E) std::clamp ((int) std::lround (v), 0, count - 1);
}

#define ZD_FLOAT(ID, NAME, GROUP, MIN, MAX, DEF, CENTRE, UNIT, FIELD)                                          \
    ParamSpec { ID, NAME, GROUP, K::Float, MIN, MAX, DEF, CENTRE, UNIT, kNone,                                 \
                [] (ZydaParameters& p, double v) { p.FIELD = v; }, [] (const ZydaParameters& p) { return (double) p.FIELD; } }
#define ZD_CHOICE(ID, NAME, GROUP, LIST, DEF, TYPE, FIELD)                                                    \
    ParamSpec { ID, NAME, GROUP, K::Choice, 0.0, (double) (LIST.size() - 1), DEF, 0.0, "", LIST,               \
                [] (ZydaParameters& p, double v) { p.FIELD = toEnum<TYPE> (v, (int) LIST.size()); },          \
                [] (const ZydaParameters& p) { return (double) (int) p.FIELD; } }
#define ZD_SWITCH(ID, NAME, GROUP, DEF, FIELD)                                                                 \
    ParamSpec { ID, NAME, GROUP, K::Switch, 0.0, 1.0, DEF, 0.0, "", kNone,                                     \
                [] (ZydaParameters& p, double v) { p.FIELD = v >= 0.5; }, [] (const ZydaParameters& p) { return p.FIELD ? 1.0 : 0.0; } }

const std::array kSpecs {
    ZD_CHOICE ("mode", "Mode", "Global", kModes, 0.0, DeessMode, mode),
    ZD_CHOICE ("performance", "Performance", "Global", kPerformance, 2.0, PerformanceMode, performance),

    ZD_FLOAT ("threshold", "Threshold", "Detection", -60.0, 10.0, -12.0, 0.0, "dB", thresholdDb),
    ParamSpec { "thresholdMode", "Threshold Mode", "Detection", K::Choice, 0.0, 1.0, 0.0, 0.0, "", kThresholdModes,
                [] (ZydaParameters& p, double v) { p.absoluteThreshold = v >= 0.5; },
                [] (const ZydaParameters& p) { return p.absoluteThreshold ? 1.0 : 0.0; } },
    ZD_FLOAT ("sensitivity", "Sensitivity", "Detection", 0.0, 100.0, 50.0, 0.0, "%", sensitivity),
    ZD_FLOAT ("freqLow", "Frequency Low", "Detection", 1000.0, 12000.0, 2000.0, 3500.0, "Hz", freqLowHz),
    ZD_FLOAT ("freqHigh", "Frequency High", "Detection", 2000.0, 20000.0, 16000.0, 8000.0, "Hz", freqHighHz),
    ZD_FLOAT ("scLowCut", "Sidechain Low Cut", "Detection", 20.0, 8000.0, 20.0, 500.0, "Hz", scLowCutHz),
    ZD_FLOAT ("scHighCut", "Sidechain High Cut", "Detection", 1000.0, 20000.0, 20000.0, 8000.0, "Hz", scHighCutHz),
    ZD_FLOAT ("selectivity", "Spectral Selectivity", "Detection", 0.0, 100.0, 50.0, 0.0, "%", selectivity),
    ZD_FLOAT ("focus", "Detection Focus", "Detection", -100.0, 100.0, 0.0, 0.0, "", focus),
    ZD_FLOAT ("vocalCharacter", "Vocal Character", "Detection", -100.0, 100.0, 0.0, 0.0, "", vocalCharacter),
    ZD_FLOAT ("transientSensitivity", "Transient Sensitivity", "Detection", 0.0, 100.0, 50.0, 0.0, "%", transientSensitivity),
    ZD_FLOAT ("eventDuration", "Event Duration", "Detection", 5.0, 80.0, 15.0, 0.0, "ms", eventDurationMs),
    ZD_FLOAT ("confidenceThreshold", "Confidence Threshold", "Detection", 0.0, 100.0, 50.0, 0.0, "%", confidenceThreshold),

    ZD_FLOAT ("range", "Range", "Dynamics", 0.0, 40.0, 8.0, 0.0, "dB", rangeDb),
    ZD_FLOAT ("ratio", "Ratio", "Dynamics", 1.0, 20.0, 4.0, 4.0, ":1", ratio),
    ZD_FLOAT ("knee", "Knee", "Dynamics", 0.0, 24.0, 6.0, 0.0, "dB", kneeDb),
    ZD_FLOAT ("attack", "Attack", "Dynamics", 0.0, 20.0, 1.0, 3.0, "ms", attackMs),
    ZD_FLOAT ("release", "Release", "Dynamics", 5.0, 500.0, 40.0, 60.0, "ms", releaseMs),
    ZD_FLOAT ("hold", "Hold", "Dynamics", 0.0, 50.0, 5.0, 0.0, "ms", holdMs),
    ZD_FLOAT ("maxReduction", "Maximum Reduction", "Dynamics", 0.0, 40.0, 18.0, 0.0, "dB", maxReductionDb),
    ZD_FLOAT ("adaptiveAttack", "Adaptive Attack", "Dynamics", 0.0, 100.0, 50.0, 0.0, "%", adaptiveAttack),
    ZD_FLOAT ("adaptiveRelease", "Adaptive Release", "Dynamics", 0.0, 100.0, 50.0, 0.0, "%", adaptiveRelease),
    ZD_FLOAT ("persistence", "Event Persistence", "Dynamics", 0.0, 100.0, 15.0, 0.0, "ms", persistenceMs),
    ZD_FLOAT ("gainFloor", "Gain Floor", "Dynamics", -60.0, -3.0, -30.0, 0.0, "dB", gainFloorDb),

    ZD_CHOICE ("lookahead", "Lookahead", "Lookahead", kLookahead, 3.0, LookaheadChoice, lookahead),
    ZD_FLOAT ("lookaheadCustom", "Lookahead Custom", "Lookahead", 0.0, 30.0, 5.0, 0.0, "ms", lookaheadCustomMs),

    ZD_FLOAT ("consonantProtection", "Consonant Protection", "Preservation", 0.0, 100.0, 50.0, 0.0, "%", consonantProtection),
    ZD_FLOAT ("fricativeProtection", "Fricative Protection", "Preservation", 0.0, 100.0, 60.0, 0.0, "%", fricativeProtection),
    ZD_FLOAT ("transientProtection", "Transient Protection", "Preservation", 0.0, 100.0, 60.0, 0.0, "%", transientProtection),
    ZD_FLOAT ("harmonicPreservation", "Harmonic Preservation", "Preservation", 0.0, 100.0, 60.0, 0.0, "%", harmonicPreservation),
    ZD_FLOAT ("vocalBrightness", "Vocal Brightness", "Preservation", 0.0, 100.0, 50.0, 0.0, "%", vocalBrightness),
    ZD_FLOAT ("intelligibilityGuard", "Intelligibility Guard", "Preservation", 0.0, 100.0, 60.0, 0.0, "%", intelligibilityGuard),
    ZD_FLOAT ("characterPreservation", "Character Preservation", "Preservation", 0.0, 100.0, 50.0, 0.0, "%", characterPreservation),
    ZD_FLOAT ("naturalSibilance", "Natural Sibilance", "Preservation", -30.0, 0.0, -14.0, 0.0, "dB", naturalSibilanceDb),
    ZD_FLOAT ("adaptiveReduction", "Adaptive Reduction", "Preservation", 0.0, 100.0, 40.0, 0.0, "%", adaptiveReduction),

    ZD_CHOICE ("processing", "Processing", "Processing", kProcessing, 0.0, Processing, processing),
    ZD_CHOICE ("phase", "Phase", "Processing", kPhase, 0.0, PhaseMode, phase),
    ZD_SWITCH ("stage2", "Stage 2", "Processing", 0.0, stage2),
    ZD_FLOAT ("stage2Threshold", "Stage 2 Threshold", "Processing", -6.0, 12.0, 3.0, 0.0, "dB", stage2ThresholdDb),
    ZD_FLOAT ("stage2Range", "Stage 2 Range", "Processing", 0.0, 18.0, 6.0, 0.0, "dB", stage2RangeDb),
    ZD_CHOICE ("profile", "Sibilance Profile", "Processing", kProfiles, 0.0, SibilanceProfileType, profile),

    ZD_CHOICE ("stereoMode", "Stereo Mode", "Stereo", kStereo, 0.0, StereoMode, stereo),
    ZD_FLOAT ("stereoLink", "Stereo Link", "Stereo", 0.0, 100.0, 100.0, 0.0, "%", stereoLink),
    ZD_CHOICE ("sidechain", "Sidechain", "Sidechain", kSidechain, 0.0, SidechainSource, sidechain),
    ZD_FLOAT ("sidechainAmount", "Sidechain Amount", "Sidechain", 0.0, 100.0, 100.0, 0.0, "%", sidechainAmount),

    ZD_FLOAT ("output", "Output", "Output", -24.0, 24.0, 0.0, 0.0, "dB", outputDb),
    ZD_FLOAT ("mix", "Mix", "Output", 0.0, 100.0, 100.0, 0.0, "%", mix),
    ZD_SWITCH ("autoGain", "Auto Gain", "Output", 0.0, autoGain),
    ZD_CHOICE ("listen", "Listen", "Output", kListen, 0.0, ListenMode, listen),

    // Added in 0.3.0, after everything that existed before.
    ZD_SWITCH ("leveler", "S Leveler", "Leveler", 0.0, leveler),
    ZD_FLOAT ("levelerTarget", "S Level", "Leveler", -20.0, 0.0, -12.0, 0.0, "dB", levelerTargetDb),
    ZD_FLOAT ("levelerEvenness", "S Evenness", "Leveler", 0.0, 100.0, 100.0, 0.0, "%", levelerEvenness),
    ZD_FLOAT ("levelerLift", "Lift Soft S", "Leveler", 0.0, 6.0, 3.0, 0.0, "dB", levelerLiftDb),
    ZD_SWITCH ("whistle", "De-Whistle", "Whistle", 0.0, whistle),
    ZD_FLOAT ("whistleAmount", "Whistle Amount", "Whistle", 0.0, 100.0, 100.0, 0.0, "%", whistleAmount),

    // Added in 0.5.0, after everything that existed before.
    ZD_CHOICE ("levelerLookahead", "Listen Ahead", "Leveler", kLevelerLookahead, 0.0, LevelerLookahead, levelerLookahead),

    // Added in 0.6.0, after everything that existed before.
    ZD_CHOICE ("engine", "Engine", "Global", kEngines, 0.0, DetectorEngine, engine),
};

#undef ZD_FLOAT
#undef ZD_CHOICE
#undef ZD_SWITCH
} // namespace

std::span<const ParamSpec> parameterSpecs() noexcept { return { kSpecs.data(), kSpecs.size() }; }

const ParamSpec* findParameter (std::string_view id) noexcept
{
    for (const auto& s : kSpecs)
        if (id == s.id)
            return &s;
    return nullptr;
}

bool setParameter (ZydaParameters& p, std::string_view id, double value) noexcept
{
    const ParamSpec* s = findParameter (id);
    if (s == nullptr || ! std::isfinite (value))
        return false;
    s->apply (p, std::clamp (value, s->min, s->max));
    return true;
}

bool replacedByLeveler (std::string_view id) noexcept
{
    // Measured (every control at both ends, six set-ups) and guarded by OptionalStagesTests.
    static constexpr std::array<std::string_view, 19> kReplaced {
        "threshold", "thresholdMode", "focus", "range", "ratio", "knee", "hold", "adaptiveAttack", "adaptiveRelease",
        "intelligibilityGuard", "naturalSibilance", "consonantProtection", "fricativeProtection", "vocalBrightness",
        "characterPreservation", "adaptiveReduction", "stage2", "stage2Threshold", "stage2Range" };
    return std::find (kReplaced.begin(), kReplaced.end(), id) != kReplaced.end();
}

} // namespace zygote::dsp
