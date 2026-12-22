#include "DSP/Zyda/Engine/ZSCI/ZydaParameters.h"

#include <algorithm>

namespace zygote::dsp
{
ModeStrategy strategyFor (DeessMode mode) noexcept
{
    ModeStrategy s;
    switch (mode)
    {
        case DeessMode::NaturalVocal:
            // Moderate, character first: typical sibilants of the voice are spared, reductions
            // saturate early above the natural level, wide shape-preserving cuts.
            s.processing = Processing::Hybrid;
            s.guardScale = 1.3;
            s.adaptiveScale = 1.4;
            s.naturalOffsetDb = 2.0;
            s.cutQ = 0.9;
            s.rangeLimitDb = 12.0;
            break;
        case DeessMode::PrecisionSibilance:
            // Only the most evident sibilants, narrow cut that follows the event peak.
            s.processing = Processing::Multiband;
            s.thresholdOffsetDb = 3.0;
            s.onThresholdOffset = 0.12;
            s.cutQ = 2.4;
            s.durationScale = 0.8;
            break;
        case DeessMode::WideControl:
            // Broader control of the sibilant range and harsh high band (wide shelf).
            s.processing = Processing::SplitBand;
            s.onThresholdOffset = -0.1;
            s.guardScale = 0.8;
            s.cutQ = 0.7;
            break;
        case DeessMode::SplitBand:
            s.processing = Processing::SplitBand;
            break;
        case DeessMode::FullBand:
            s.processing = Processing::WideBand;
            s.rangeLimitDb = 12.0;
            s.releaseScale = 1.2;
            break;
        case DeessMode::IntelligentHybrid:
            // Per event: narrow for compact /s/, wider for broad /sh/, broadband help for
            // extreme events (a deep narrow notch is what produces the lisp).
            s.processing = Processing::Hybrid;
            s.broadbandAssist = 0.5;
            s.cutQ = 1.4;
            break;
        case DeessMode::Broadcast:
            // Speech: consistent, plosive-safe, firm on long sibilants.
            s.processing = Processing::Multiband;
            s.guardScale = 1.1;
            s.durationScale = 0.8;
            s.releaseScale = 0.8;
            s.longEventRelease = 1.3;
            s.adaptiveScale = 0.7;
            break;
        case DeessMode::Singing:
            // Sung vowels and transitions: harmonics protected, long sibilants handled with a
            // slower, distributed release, no fluttering inside sustained notes.
            s.processing = Processing::Hybrid;
            s.guardScale = 1.2;
            s.durationScale = 1.4;
            s.releaseScale = 1.3;
            s.persistenceScale = 1.6;
            s.longEventRelease = 1.6;
            s.cutQ = 1.0;
            break;
        case DeessMode::AggressiveRepair:
            // Extremely problematic recordings: deep range, two stages, wider bands, lower floor.
            s.processing = Processing::Hybrid;
            s.forceStage2 = true;
            s.guardScale = 0.6;
            s.naturalOffsetDb = -6.0;
            s.onThresholdOffset = -0.12;
            s.broadbandAssist = 0.6;
            s.cutQ = 0.9;
            break;
        case DeessMode::Creative:
            // Deliberately extreme and controlled: no guard, no natural floor, up to 40 dB.
            s.processing = Processing::Multiband;
            s.guardEnabled = false;
            s.naturalFloorEnabled = false;
            s.adaptiveScale = 0.0;
            s.rangeLimitDb = 40.0;
            s.cutQ = 1.6;
            break;
    }
    return s;
}

double lookaheadMilliseconds (LookaheadChoice choice, double customMs) noexcept
{
    switch (choice)
    {
        case LookaheadChoice::Off: return 0.0;
        case LookaheadChoice::Ms1: return 1.0;
        case LookaheadChoice::Ms2: return 2.0;
        case LookaheadChoice::Ms5: return 5.0;
        case LookaheadChoice::Ms10: return 10.0;
        case LookaheadChoice::Ms15: return 15.0;
        case LookaheadChoice::Ms20: return 20.0;
        case LookaheadChoice::Ms30: return 30.0;
        case LookaheadChoice::Custom: return std::clamp (customMs, 0.0, kMaxLookaheadMs);
        case LookaheadChoice::Auto: return kAutoLookaheadMs;
    }
    return 0.0;
}

double levelerLookaheadMilliseconds (LevelerLookahead l) noexcept
{
    switch (l)
    {
        case LevelerLookahead::Off: return 0.0;
        case LevelerLookahead::Ms300: return 300.0;
    }
    return 0.0;
}

double maxLookaheadMilliseconds (PerformanceMode mode) noexcept
{
    switch (mode)
    {
        case PerformanceMode::ZeroLatency: return 0.0;
        case PerformanceMode::LowLatency: return 5.0;
        case PerformanceMode::Balanced: return 15.0;
        case PerformanceMode::HighQuality:
        case PerformanceMode::Ultra: return kMaxLookaheadMs;
    }
    return 0.0;
}

} // namespace zygote::dsp
