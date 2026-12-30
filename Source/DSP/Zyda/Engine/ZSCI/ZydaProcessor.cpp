#include "DSP/Zyda/Engine/ZSCI/ZydaProcessor.h"

#include "DSP/Zyda/Engine/ZNSE/Models/NeuralModels.h"
#include "DSP/Zyda/Engine/ZSCI/ParameterSpecs.h"

#include <cmath>
#include <cstring>

namespace zygote::dsp
{
namespace
{
int fftSizeFor (PerformanceMode mode, double fs) noexcept
{
    int scale = 1;
    while (fs / (48000.0 * scale) > 1.5 && scale < 8)
        scale *= 2; // 44.1/48 kHz -> 1, 88.2/96 -> 2, 176.4/192 -> 4: the window stays ~10.7 / 21.3 ms
    return (mode == PerformanceMode::Ultra ? 1024 : 512) * scale;
}

bool highQuality (PerformanceMode m) noexcept { return m == PerformanceMode::HighQuality || m == PerformanceMode::Ultra; }

Processing effectiveProcessing (const ZydaParameters& p) noexcept
{
    const Processing proc = p.processing == Processing::Auto ? strategyFor (p.mode).processing : p.processing;
    if (proc == Processing::Spectral && ! highQuality (p.performance))
        return Processing::Multiband;
    return proc;
}

bool spectralFor (const ZydaParameters& p) noexcept
{
    if (! highQuality (p.performance))
        return false;
    const Processing proc = effectiveProcessing (p);
    return proc == Processing::Spectral || proc == Processing::Hybrid || p.phase == PhaseMode::Linear;
}

// Listen Ahead: ramps of a sibilant's gain at the output (linear in dB).
constexpr double kLevelerRampInMs = 1.5, kLevelerRampOutMs = 4.0;

bool levelerLongFor (const ZydaParameters& p) noexcept
{
    return p.leveler && p.levelerLookahead != LevelerLookahead::Off;
}

/** Zero Latency and Low Latency keep their promise with any engine. */
bool studioEngineFor (const ZydaParameters& p) noexcept
{
    return p.engine == DetectorEngine::Studio && p.performance != PerformanceMode::ZeroLatency && p.performance != PerformanceMode::LowLatency
           && models::liveWeights().valid && models::studioWeights().valid;
}

/** The studio network answers delay() milliseconds late; then the gain has up to this long to get there. The latency does not
    depend on the attack: a host would have to realign the tracks at every move of the knob. */
constexpr int kStudioRampMs = 8;

/** Logit that an abrupt attack out of quiet costs at the default Transient Protection (60 %). The live network tells most /t/ from
    an S by itself; a long, breathy one starts like an S for longer than 5 ms of lookahead can wait (neural_tune.py). */
constexpr double kAttackDoubt = 1.5;

/** Caution of the stages that have to know where a sibilant sounds more than how sure that is: the events, the S Leveler, the gate
    of the De-Whistle cuts. A cautious answer would break a sibilant in two, and their mistakes cost little: a sound that is no
    sibilant is softer than the level the S Leveler is asked for. The caution of the threshold is SibilanceEstimate::kCaution. */
constexpr double kPlaceCaution = -0.8;

/** Reference of the threshold, dB below the mean power of the voice. */
constexpr double kNeuralVoiceBelowDb = 9.2, kStudioVoiceBelowDb = 10.5;

int studioLookaheadSamples (double fs) noexcept
{
    const int hop = std::max (1, (int) std::lround (NeuralFrontEnd::kFrameSeconds * fs));
    return (models::studioWeights().delay() + 1 + kStudioRampMs) * hop;
}

int lookaheadSamplesFor (const ZydaParameters& p, double fs) noexcept
{
    if (studioEngineFor (p))
        return studioLookaheadSamples (fs);
    double ms = lookaheadMilliseconds (p.lookahead, p.lookaheadCustomMs);
    if (levelerLongFor (p)) // the latency is long anyway: De-Whistle gets the lookahead it works best with
        ms = std::max (ms, 15.0);
    ms = std::min (ms, maxLookaheadMilliseconds (p.performance));
    return (int) std::lround (std::max (0.0, ms) * 1.0e-3 * fs);
}

/** Listen Ahead: total latency = the chosen value; D = what the lanes do not already take. */
int levelerDelayFor (const ZydaParameters& p, double fs, int laneLatency) noexcept
{
    if (! levelerLongFor (p))
        return 0;
    return std::max (0, (int) std::lround (levelerLookaheadMilliseconds (p.levelerLookahead) * 1.0e-3 * fs) - laneLatency);
}

bool parametersDiffer (const ZydaParameters& a, const ZydaParameters& b) noexcept
{
    for (const auto& spec : parameterSpecs())
        if (spec.read (a) != spec.read (b))
            return true;
    return false;
}

double safeSplit (double split, double lowHz, double highHz) noexcept
{
    const double lo = lowHz * 1.1;
    return std::clamp (split, lo, std::max (lo, highHz * 0.8));
}

/** Frequency of the highest band of a predicted sibilant (parabola through its neighbours, third octaves). */
double expectedPeakHz (const SibilanceEstimate& e, const AnalysisFilterbank& bank) noexcept
{
    constexpr int kFirst = NeuralFrontEnd::kFirstHigh, n = SibilanceEstimate::kBands;
    const auto psd = [&e] (int b) { return e.bandDb[(std::size_t) b] - 10.0 / 3.0 * 0.30103 * b; }; // per hertz
    int best = 0;
    for (int b = 1; b < n; ++b)
        if (psd (b) > psd (best))
            best = b;
    double shift = 0.0;
    if (best > 0 && best < n - 1)
    {
        const double den = psd (best - 1) - 2.0 * psd (best) + psd (best + 1);
        if (den < -1.0e-9)
            shift = std::clamp (0.5 * (psd (best - 1) - psd (best + 1)) / den, -0.5, 0.5);
    }
    return bank.centreHz (std::min (kFirst + best, bank.size() - 1)) * std::pow (2.0, shift / 3.0);
}

double bandwidthOctaves (double q) noexcept
{
    return 2.0 * std::asinh (1.0 / (2.0 * std::max (q, 0.05))) / std::log (2.0);
}
} // namespace

int ZydaProcessor::latencyFor (const ZydaParameters& p, double sampleRate) noexcept
{
    const int look = lookaheadSamplesFor (p, sampleRate);
    int lane = look;
    if (spectralFor (p))
    {
        const int n = fftSizeFor (p.performance, sampleRate);
        const int shaped = std::max (n / 2, look);
        lane = (shaped - n / 2) + n;
    }
    return lane + levelerDelayFor (p, sampleRate, lane);
}

void ZydaProcessor::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    fs = sampleRate;
    channels = std::clamp (numChannels, 1, kMaxChannels);
    maxBlock = std::max (1, maxBlockSize);

    const int maxShortLook = (int) std::ceil (kMaxLookaheadMs * 1.0e-3 * fs) + 8;
    const int maxLook = std::max (maxShortLook, studioLookaheadSamples (fs) + 8);
    const int maxFft = fftSizeFor (PerformanceMode::Ultra, fs);
    const int maxLatency = maxLook + maxFft + 8;
    const int maxHold = (int) std::ceil (0.05 * fs) + 2;
    const int maxLeveler = (int) std::ceil (levelerLookaheadMilliseconds (LevelerLookahead::Ms300) * 1.0e-3 * fs) + 8;

    for (auto& a : analyses)
    {
        a.features.prepare (fs);
        const double controlRate = fs / a.features.controlInterval();
        a.tracker.prepare (controlRate);
        a.zcfm.prepare (controlRate);
        a.dynamics.prepare (a.features.filterbank());
        a.detectorDelay.prepare (maxLatency + maxLeveler);
        a.leveler.prepare (controlRate);
        a.neural.prepare (fs, a.features.filterbank(), models::liveWeights());
        a.studio.prepare (models::studioWeights());
        for (auto* d : { &a.harmonicDelay, &a.compactDelay })
            d->prepare (maxLook / a.features.controlInterval() + 2);
    }
    for (auto& l : lanes)
    {
        l.audioDelay.prepare (maxLook);
        l.preDelay.prepare (maxLook);
        for (auto* d : { &l.peakDelay, &l.centreSDelay, &l.centreShDelay, &l.transDelay, &l.presenceDelay, &l.severityDelay, &l.voicingDelay, &l.dropDelay })
            d->prepare (maxLook + maxFft);
        l.guardDelay.prepare (maxFft);
        for (auto* s : { &l.shapeS, &l.shapeSh, &l.shapeStage2, &l.shapeBroadband, &l.shapeReqS, &l.shapeReqSh })
            s->prepare (fs, maxLook + maxFft, maxHold, maxShortLook + maxFft, true);
        l.anticipation.prepare (fs, maxLook + maxFft);
        l.cutS.prepare (fs);
        l.cutSh.prepare (fs);
        l.cutStage2.prepare (fs);
        l.split.prepare (fs);
        l.stftHq.prepare (fs, fftSizeFor (PerformanceMode::HighQuality, fs));
        l.stftUltra.prepare (fs, fftSizeFor (PerformanceMode::Ultra, fs));
        l.levelShaper.prepare (fs, maxLook + maxFft);
        l.levelShelf.prepare (fs);
        l.levelHfDelay.prepare (maxLook + maxFft);
        l.levelHzDelay.prepare (maxLook + maxFft);
        l.bodyDelay.prepare (maxLook + maxFft);
        l.whistle.prepare (fs);
        l.whistleLossDelay.prepare (maxLook / analyses[0].features.controlInterval() + 2);
        for (auto& f : l.notch)
            f.prepare (fs);
        l.postAudio.prepare (maxLeveler);
        l.postProbe.prepare (maxLeveler);
        l.postGate.prepare (maxLeveler + maxLatency);
        l.postShelf.prepare (fs);
        for (auto* group : { &l.notchHzDelay, &l.notchDepthDelay })
            for (auto& d : *group)
                d.prepare (maxLook + maxFft);
    }
    for (auto& d : dryDelay)
        d.prepare (maxLatency + maxLeveler);

    aCoherence = onePoleCoefficient (0.03, fs);
    aCentre = onePoleCoefficient (0.005, 1.0 / analyses[0].features.controlPeriodSeconds());
    aNotch = onePoleCoefficient (0.003, fs);
    aLoud = onePoleCoefficient (2.0, fs);
    aAutoGain = onePoleCoefficient (0.5, fs);
    learnProfile.reset();
    prepared = true;
    restart();
}

void ZydaProcessor::restart() noexcept
{
    reset(); // idle lanes first: whatever adapts only at rest is free to change
    profile.reset();
    splitHz = kFirstSplitHz;
    config.autoLookahead = false; // no ramp to carry over
    applyConfig (pendingValid ? pending : config.p);
    pendingValid = false;
    reset();
}

void ZydaProcessor::reset() noexcept
{
    for (auto& a : analyses)
    {
        a.features.reset();
        a.neural.reset();
        a.studio.reset();
        a.studioDue = false;
        for (auto* d : { &a.harmonicDelay, &a.compactDelay })
            d->reset();
        a.alignedProbs = {};
        a.alignedVector = {};
        a.tracker.reset();
        a.zcfm.reset();
        a.scLowCut.reset();
        a.scHighCut.reset();
        a.detectorDelay.reset();
        a.probs = {};
        a.demands = {};
        a.centreS = typicalS;
        a.centreSh = typicalSh;
        a.target = a.hfSignal = 0.0;
    }
    for (auto& l : lanes)
    {
        for (auto* d : { &l.audioDelay, &l.preDelay, &l.peakDelay, &l.centreSDelay, &l.centreShDelay, &l.transDelay, &l.presenceDelay, &l.severityDelay, &l.voicingDelay, &l.guardDelay, &l.dropDelay })
            d->reset();
        for (auto* s : { &l.shapeS, &l.shapeSh, &l.shapeStage2, &l.shapeBroadband, &l.shapeReqS, &l.shapeReqSh })
            s->reset();
        l.anticipation.reset();
        l.thresholdQuiet = 0;
        l.cutS.reset();
        l.cutSh.reset();
        l.cutStage2.reset();
        l.split.reset();
        l.probeIn.reset();
        l.probeOut.reset();
        l.stftHq.reset();
        l.stftUltra.reset();
        l.demandS = l.demandSh = l.demandStage2 = l.demandBroadband = l.requestS = l.requestSh = 0.0;
        l.trans = l.presence = l.severity = l.voicing = l.hfDrop = 0.0;
        l.confidence = l.eventActive = 0.0; // the last sound may have stopped inside a sibilant
        l.body = 1.0;
        l.whistleCandidate = l.whistleActive = false;
        l.whistleAgeMs = l.whistleStrength = 0.0;
        l.whistleGate = 1.0;
        l.sounding = 0.0;
        l.peakHz = typicalS;
        l.centreS = l.cutHzS = typicalS;
        l.centreSh = l.cutHzSh = typicalSh;
        l.releaseScale = 1.0;
        l.over = false;
        l.grS = l.grSh = l.grStage2 = l.grBroadband = 0.0;
        l.levelShaper.reset();
        l.levelShelf.prepare (fs); // its corner, too: it moves only by steps, so an old one would stay for a while
        l.notchNow = {};
        l.grLevel = 0.0;
        for (auto* d : { &l.postAudio, &l.postProbe, &l.postGate })
            d->reset();
        l.postShelf.prepare (fs);
        l.postShelfHz = l.postGain = 0.0;
        l.burstGate = 1.0;
    }
    sampleIndex = 0;
    twins = channels == 2;
    applyTwins();
    restartOptionalStages (true, true);
    for (auto& d : dryDelay)
        d.reset();
    coLR = coLL = coRR = 0.0;
    coherence = 1.0;
    pDry = pOut = 0.0;
    autoGainDb = 0.0;
    corrXY = corrXX = corrYY = 0.0;
    switchGain = 1.0;
    switchStep = 0.0;
    switching = false;
    telCounter = 0;
    blockMeters = {};
    heard.fill ({});
    heardAt = 0;
}

void ZydaProcessor::setParameters (const ZydaParameters& p) noexcept
{
    pending = p;
    pendingValid = true;
}

void ZydaProcessor::startLearning (double seconds) noexcept
{
    learnProfile.reset();
    learnProfile.setDecay (1.0);
    learnTotal = std::max (1.0, seconds);
    learnRemaining = learnTotal;
    learning = true;
}

void ZydaProcessor::cancelLearning() noexcept { learning = false; }

void ZydaProcessor::setTelemetry (float* data, int maxRows, int decimation) noexcept
{
    telData = data;
    telMax = data != nullptr ? std::max (0, maxRows) : 0;
    telDecimation = std::max (1, decimation);
    telRows = 0;
    telCounter = 0;
}

void ZydaProcessor::applyConfig (const ZydaParameters& p) noexcept
{
    Config& c = config;
    const bool wasAuto = c.autoLookahead;
    const int previousLookahead = c.lookahead, previousRamp = c.rampSamples;
    const bool stage2Was = c.dynamics.stage2, preservedWas = c.p.listen == ListenMode::Preserved;
    const bool levelerWas = c.leveler, whistleWas = c.whistle, neuralWas = c.neural, studioWas = c.studio || c.studioEngine;
    c.p = p;
    c.neural = p.engine != DetectorEngine::Classic && models::liveWeights().valid;
    c.studioEngine = studioEngineFor (p);
    c.strategy = strategyFor (p.mode);
    const ModeStrategy& s = c.strategy;

    const Processing requested = p.processing == Processing::Auto ? s.processing : p.processing;
    c.spectralUnavailable = (requested == Processing::Spectral || p.phase == PhaseMode::Linear) && ! highQuality (p.performance);
    c.processing = effectiveProcessing (p);
    c.spectral = spectralFor (p);
    c.linearPhase = c.spectral;
    c.ultra = p.performance == PerformanceMode::Ultra;
    c.fftSize = fftSizeFor (p.performance, fs);

    const int look = lookaheadSamplesFor (p, fs);
    c.autoLookahead = p.lookahead == LookaheadChoice::Auto && look > 0 && ! c.neural;
    if (c.spectral)
    {
        c.lookahead = std::max (c.fftSize / 2, look);
        c.extra = c.lookahead - c.fftSize / 2;
        c.latency = c.extra + c.fftSize;
    }
    else
    {
        c.lookahead = look;
        c.extra = 0;
        c.latency = look;
    }

    // Profile priors (spec 9.1): frequency priors shift with Vocal Character.
    c.vocalCharacter = std::clamp (p.vocalCharacter / 100.0, -1.0, 1.0);
    double durationScale = 1.0, persistenceScale = 1.0, releaseScale = 1.0, adaptiveScale = 1.0;
    c.profileThresholdOffset = 0.0;
    c.sPrior = 6500.0 * std::pow (2.0, 0.25 * c.vocalCharacter);
    c.shPrior = 3500.0 * std::pow (2.0, 0.15 * c.vocalCharacter);
    c.relPrior = -8.0;
    c.risePrior = 15.0;
    switch (p.profile)
    {
        case SibilanceProfileType::Generic: break;
        case SibilanceProfileType::Bright: c.sPrior = 8000.0; c.shPrior = 4000.0; break;
        case SibilanceProfileType::Dark: c.sPrior = 5000.0; c.shPrior = 3000.0; break;
        case SibilanceProfileType::StrongSibilance: c.profileThresholdOffset = -3.0; adaptiveScale = 0.6; c.relPrior = -4.0; break;
        case SibilanceProfileType::SoftSibilance: c.profileThresholdOffset = 3.0; adaptiveScale = 1.3; c.relPrior = -12.0; break;
        case SibilanceProfileType::LongSibilance: durationScale = 1.5; persistenceScale = 2.0; releaseScale = 1.4; break;
        case SibilanceProfileType::ShortSibilance: durationScale = 0.7; persistenceScale = 0.5; releaseScale = 0.7; break;
        case SibilanceProfileType::Custom:
            if (customValid)
            {
                c.sPrior = custom.sPeakHz;
                c.shPrior = custom.shPeakHz;
                c.relPrior = custom.typicalRelDb;
                c.risePrior = custom.riseMs;
            }
            break;
    }

    // ZTPE
    c.tracker.onThreshold = std::clamp (0.2 + 0.6 * p.confidenceThreshold / 100.0 + s.onThresholdOffset, 0.1, 0.9);
    c.tracker.offThreshold = 0.6 * c.tracker.onThreshold;
    c.tracker.minDurationMs = std::max (1.0, p.eventDurationMs * s.durationScale * durationScale);
    c.tracker.persistenceMs = std::max (0.0, p.persistenceMs * s.persistenceScale * persistenceScale);
    c.tracker.transientSensitivity = clamp01 (p.transientSensitivity / 100.0);

    // ZDCE + ZIG
    auto& d = c.dynamics;
    d.thresholdDb = p.thresholdDb + s.thresholdOffsetDb + c.profileThresholdOffset;
    d.relative = ! p.absoluteThreshold;
    d.ratio = std::max (1.0, p.ratio);
    d.kneeDb = std::max (0.0, p.kneeDb);
    d.rangeDb = std::clamp (p.rangeDb, 0.0, s.rangeLimitDb);
    d.maxReductionDb = std::max (d.rangeDb, std::min (p.maxReductionDb, s.rangeLimitDb + 12.0));
    d.adaptiveReduction = clamp01 (p.adaptiveReduction / 100.0 * s.adaptiveScale * adaptiveScale);
    d.focus = std::clamp (p.focus / 100.0, -1.0, 1.0);
    d.naturalDb = s.naturalFloorEnabled ? p.naturalSibilanceDb + s.naturalOffsetDb : -200.0;
    d.brightness = clamp01 (p.vocalBrightness / 100.0 + 0.2 * std::max (0.0, c.vocalCharacter));
    auto w = IntelligibilityGuard::weightsFromControls (p.intelligibilityGuard / 100.0, p.consonantProtection / 100.0,
                                                        p.fricativeProtection / 100.0, p.transientProtection / 100.0,
                                                        p.harmonicPreservation / 100.0);
    const double gs = s.guardEnabled ? s.guardScale : 0.0;
    w.natural *= s.naturalFloorEnabled ? gs : 0.0;
    w.fricative *= gs;
    w.transient *= gs;
    w.harmonic *= gs;
    d.weights = w;
    d.stage2 = p.stage2 || s.forceStage2;
    // Optional shapers do not run while unused (processLane): restart them from rest when they
    // come back, instead of from the state they had when they stopped.
    const bool preservedNow = p.listen == ListenMode::Preserved;
    for (auto& l : lanes)
    {
        if (d.stage2 && ! stage2Was)
            l.shapeStage2.reset();
        if (preservedNow && ! preservedWas)
        {
            l.shapeReqS.reset();
            l.shapeReqSh.reset();
            l.guardDelay.reset();
        }
    }
    d.stage2OffsetDb = p.stage2ThresholdDb;
    d.stage2RangeDb = std::max (0.0, p.stage2RangeDb);
    d.lowHz = std::clamp (std::min (p.freqLowHz, p.freqHighHz * 0.8), 1000.0, 12000.0);
    d.highHz = std::clamp (std::max (p.freqHighHz, d.lowHz * 1.25), 2000.0, 20000.0);
    d.splitHz = safeSplit (splitHz, d.lowHz, d.highHz);

    // ZLPE
    c.attackS = std::max (0.0, p.attackMs) * 1.0e-3;
    c.releaseS = std::max (0.5, p.releaseMs) * 1.0e-3 * s.releaseScale * releaseScale;
    c.holdSamples = (int) std::lround (std::clamp (p.holdMs, 0.0, 50.0) * 1.0e-3 * fs);
    if (c.autoLookahead && wasAuto && c.lookahead == previousLookahead)
        c.rampSamples = previousRamp; // the Auto ramp only changes while idle (updateProfileDerived)
    else if (c.autoLookahead) // ramp at most half the lookahead: the rest serves event anticipation
        c.rampSamples = std::clamp ((int) std::lround (1.5 * typicalRise * 1.0e-3 * fs), 1, std::max (1, c.lookahead / 2));
    else
        c.rampSamples = std::min (c.lookahead, std::max (1, (int) std::lround (c.attackS * fs)));
    c.aligned = 0;
    if (c.neural)
    {
        // The lookahead is spent on certainty, all but the ramp: the network speaks about the instant k ms before its
        // newest millisecond, with the largest k that leaves the attack (at least a millisecond) to the ramp.
        const NeuralEstimator& n = analyses[0].neural;
        const int hop = n.frameSamples();
        const int ramp = c.lookahead > 0 ? std::clamp ((int) std::lround (c.attackS * fs), std::min (hop, c.lookahead), c.lookahead) : 0;
        c.neuralLag = n.findLag ((c.lookahead - ramp) / hop - 1);
        const int studioDelay = analyses[0].studio.delay();
        c.studioWait = std::clamp ((c.lookahead - ramp) / hop - 1 - studioDelay, 0, StudioEstimator::kKept - 1);
        for (auto& a : analyses)
        {
            if (! neuralWas)
                a.neural.reset();
            if (c.studioEngine)
                a.neural.setExternal (studioDelay + c.studioWait);
            else
                a.neural.setAlignedLag (c.neuralLag);
        }
        c.aligned = (n.alignedMilliseconds() + 1) * hop;
        c.rampSamples = std::max (0, c.lookahead - c.aligned);
    }

    // detection controls
    c.sensitivityBias = 4.0 * (clamp01 (p.sensitivity / 100.0) - 0.5);
    c.selectivity = clamp01 (p.selectivity / 100.0);
    c.attackDoubt = s.guardEnabled ? ZD_KNOB ("ZD_ATTACK", kAttackDoubt) * clamp01 (p.transientProtection / 100.0) / 0.6 : 0.0;
    c.neuralShift = c.sensitivityBias - 4.0 * (clamp01 (p.confidenceThreshold / 100.0) - 0.5) - 4.0 / 0.6 * s.onThresholdOffset;
    c.transientGate = s.guardEnabled ? clamp01 (p.transientProtection / 100.0) : 0.0;
    const double character = clamp01 (p.characterPreservation / 100.0);
    c.characterQScale = std::pow (2.0, 1.0 - 2.0 * character);
    c.splitShelfOct = 0.6 + 0.8 * character;
    c.splitShelfRatio = std::pow (2.0, -c.splitShelfOct);
    c.broadbandAssist = s.broadbandAssist;
    c.floorGain = dbToAmplitude (std::clamp (p.gainFloorDb, -60.0, -3.0));
    c.harmonicProtection = clamp01 (p.harmonicPreservation / 100.0);
    c.outputGain = dbToAmplitude (std::clamp (p.outputDb, -24.0, 24.0));
    c.mix = clamp01 (p.mix / 100.0);

    // Optional stages
    c.leveler = p.leveler;
    c.level.targetDb = std::clamp (p.levelerTargetDb, -20.0, 0.0);
    c.level.evenness = clamp01 (p.levelerEvenness / 100.0);
    c.level.liftDb = std::clamp (p.levelerLiftDb, 0.0, 6.0);
    c.level.maxReductionDb = d.maxReductionDb;
    c.whistle = p.whistle;
    c.whistleAmount = clamp01 (p.whistleAmount / 100.0);
    c.whistleDelay = std::max (0, c.lookahead - (int) std::lround (0.010 * fs));
    c.levelerDelay = levelerDelayFor (p, fs, c.latency);
    c.levelerLong = c.levelerDelay > 0;
    c.levelerRampOut = (int) std::lround (kLevelerRampOutMs * 1.0e-3 * fs);
    for (auto& l : lanes)
        l.postSmooth = onePoleCoefficient (0.001, fs);
    for (auto& a : analyses)
        a.leveler.setTimeline (c.levelerLong, (std::int64_t) c.latency + c.levelerDelay, (int) std::lround (0.003 * fs),
                               (int) std::lround (0.003 * fs), (int) std::lround (kLevelerRampInMs * 1.0e-3 * fs));
    c.studio = c.neural && c.levelerLong && models::studioWeights().valid;
    if ((c.studio || c.studioEngine) && ! studioWas)
        for (auto& a : analyses)
        {
            a.studio.reset();
            a.studioDue = false;
        }
    c.thresholdMemory = c.lookahead + c.rampSamples + c.holdSamples + 8;
    if (levelerWas && ! c.leveler)
        restartThresholdStages();
    restartOptionalStages (c.leveler && ! levelerWas, c.whistle && ! whistleWas);

    const bool stereo = channels == 2;
    const bool midSide = stereo && (p.stereo == StereoMode::MidOnly || p.stereo == StereoMode::SideOnly);
    fullChannels = stereo && ! midSide ? 2 : 1;
    applyTwins();

    for (auto& a : analyses)
    {
        a.features.setDetectionRange (d.lowHz, d.highHz);
        a.dynamics.configureBands (a.features.filterbank(), d.lowHz, d.splitHz, d.highHz);
        a.scLowCut.setParameters (std::clamp (p.scLowCutHz, 20.0, 0.4 * fs), 0.70710678, fs);
        a.scHighCut.setParameters (std::clamp (p.scHighCutHz, 200.0, 0.45 * fs), 0.70710678, fs);
    }
    for (auto& l : lanes)
        configureShapers (l);
    updateProfileDerived();
}

void ZydaProcessor::configureShapers (Lane& l) noexcept
{
    const Config& c = config;
    for (auto* s : { &l.shapeS, &l.shapeSh, &l.shapeStage2, &l.shapeBroadband, &l.shapeReqS, &l.shapeReqSh })
        s->configure (c.lookahead, c.rampSamples, c.neural ? std::max (0, c.holdSamples - (int) std::lround (0.005 * fs)) : c.holdSamples, c.attackS, c.releaseS);
    l.anticipation.configure (c.lookahead, c.rampSamples);
    // The leveler lets go faster than the threshold stages: its gain does not fade with the level.
    if (c.neural) // the gate is already about the audio that leaves a ramp from now
        l.levelShaper.configure (c.rampSamples, c.rampSamples, c.attackS, 0.002);
    else
        l.levelShaper.configure (c.lookahead, c.rampSamples, c.attackS, 0.3 * c.releaseS);
}

void ZydaProcessor::updateProfileDerived() noexcept
{
    const Config& c = config;
    if (c.p.profile == SibilanceProfileType::Custom && customValid)
    {
        typicalS = custom.sPeakHz;
        typicalSh = custom.shPeakHz;
        typicalRel = custom.typicalRelDb;
        typicalRise = custom.riseMs;
    }
    else
    {
        const double w = std::min (1.0, profile.eventCount() / 20.0);
        const double ws = std::min (1.0, profile.sEventCount() / 10.0);
        const double wsh = std::min (1.0, profile.shEventCount() / 10.0);
        typicalS = (1.0 - ws) * c.sPrior + ws * profile.medianSPeakHz (c.sPrior);
        typicalSh = (1.0 - wsh) * c.shPrior + wsh * profile.medianShPeakHz (c.shPrior);
        typicalRel = (1.0 - w) * c.relPrior + w * profile.medianLevelRelDb (c.relPrior);
        typicalRise = (1.0 - w) * c.risePrior + w * profile.medianRiseMs (c.risePrior);
    }
    const double newSplit = std::clamp (std::sqrt (typicalS * typicalSh), 3000.0, 6500.0);
    if (std::abs (newSplit - splitHz) > 0.03 * splitHz)
    {
        splitHz = newSplit;
        auto& d = config.dynamics;
        d.splitHz = safeSplit (splitHz, d.lowHz, d.highHz);
        for (auto& a : analyses)
            a.dynamics.configureBands (a.features.filterbank(), d.lowHz, d.splitHz, d.highHz);
    }
    if (config.autoLookahead)
    {
        const int ramp = std::clamp ((int) std::lround (1.5 * typicalRise * 1.0e-3 * fs), 1, std::max (1, config.lookahead / 2));
        bool idle = true;
        for (int i = 0; i < numLanes; ++i)
            idle = idle && lanes[(std::size_t) i].grS < 0.05 && lanes[(std::size_t) i].grSh < 0.05;
        if (ramp != config.rampSamples && idle)
        {
            config.rampSamples = ramp;
            for (auto& l : lanes)
                configureShapers (l);
        }
    }
}

void ZydaProcessor::listenClassic (Analysis& a) noexcept
{
    const Config& c = config;
    const SibilanceFeatures& f = a.features.current();
    ClassProbabilities probs = a.classifier.classify (f);
    if (c.sensitivityBias != 0.0)
    {
        probs[kClassSibilant] *= std::exp (c.sensitivityBias);
        double sum = 0.0;
        for (const double v : probs)
            sum += v;
        for (auto& v : probs)
            v /= sum;
    }
    a.probs = probs;
    // Spectral Selectivity: high = only compact-spectrum sibilants; low = any high-band frication.
    const double compact = smoothstep (f.contrastDb, 10.0, 22.0);
    a.target = clamp01 (probs[kClassSibilant] * (1.0 - c.selectivity * (1.0 - compact))
                        + std::max (0.0, 0.5 - c.selectivity) * probs[kClassNonSibilant]);
    ClassProbabilities trackerInput = probs;
    trackerInput[kClassSibilant] = a.target;
    a.tracker.update (trackerInput, f, c.tracker);
    a.zcfm.update (probs, f);
}

void ZydaProcessor::remember() noexcept
{
    const Analysis& a = analyses[0];
    heardAt = (heardAt + 1) % kHeard;
    Heard& h = heard[(std::size_t) heardAt];
    h.classes = config.neural ? a.alignedProbs : a.probs;
    h.vector = config.neural ? a.alignedVector : a.zcfm.vector();
    h.sibilant = config.neural ? a.alignedProbs[kClassSibilant] : a.target;
    h.active = config.neural ? h.sibilant > 0.5 : a.tracker.isActive();
    h.confidence = config.neural ? h.sibilant : a.tracker.confidence();
    h.phase = (int) a.tracker.currentPhase();
    h.peakHz = a.tracker.eventPeakHz();
}

/** Neural engine: the network's answers take the place of the classifier. `probs` speaks about the newest millisecond and
    feeds events, display and profile; `alignedProbs` about the instant that meets the gains computed now. */
void ZydaProcessor::listenNeural (Analysis& a) noexcept
{
    const Config& c = config;
    const SibilanceFeatures& f = a.features.current();
    // Spectral Selectivity: neutral in the middle; above it only compact spectra count, below it any frication does.
    const int ago = std::max (0, a.neural.alignedMilliseconds() * a.neural.frameSamples() / a.features.controlInterval()); // control steps
    a.compactDelay.push (1.0 - smoothstep (f.average8ms[1], 10.0, 22.0));
    const double strict = std::max (0.0, 2.0 * c.selectivity - 1.0), open = std::max (0.0, 0.5 - c.selectivity);
    const auto classes = [&] (const SibilanceEstimate& e, double shift, double loose)
    {
        ClassProbabilities q {};
        const double p = e.presence (shift);
        q[kClassSibilant] = clamp01 (p * (1.0 - strict * loose) + open * (1.0 - p) * e.kind[0]);
        for (int k = 0; k < SibilanceEstimate::kKinds; ++k)
            q[(std::size_t) (kClassNonSibilant + k)] = (1.0 - q[kClassSibilant]) * e.kind[(std::size_t) k];
        return q;
    };
    const AttackDetector& attack = a.neural.frontEnd().attack();
    const double caution = ZD_KNOB ("ZD_CAUTION", SibilanceEstimate::kCaution);
    a.probs = classes (a.neural.now(), c.sensitivityBias + ZD_KNOB ("ZD_NOW", kPlaceCaution) - c.attackDoubt * attack.doubt (0), a.compactDelay.read (0));
    a.alignedProbs = classes (a.neural.aligned(), c.neuralShift + caution - c.attackDoubt * attack.doubt (a.neural.alignedMilliseconds()), a.compactDelay.read (ago));
    a.target = a.probs[kClassSibilant];
    a.tracker.update (a.probs, f, c.tracker);
    a.zcfm.update (a.probs, f);
    a.alignedVector = a.zcfm.vector();
    a.harmonicDelay.push (a.alignedVector.harm);
    a.alignedVector.harm = a.harmonicDelay.read (ago);
    a.alignedVector.sib = a.alignedProbs[kClassSibilant];
    a.alignedVector.fric = a.alignedProbs[kClassNonSibilant];
    a.alignedVector.trans = a.alignedProbs[kClassPlosive];
    a.alignedVector.harm *= 1.0 - a.alignedProbs[kClassSibilant];
}

void ZydaProcessor::controlStep() noexcept
{
    const Config& c = config;
    for (int ai = 0; ai < numAnalyses; ++ai)
    {
        Analysis& a = analyses[(std::size_t) ai];
        if (c.neural)
            listenNeural (a);
        else
            listenClassic (a);
        if (ai == 0 && a.tracker.justFinished()) // one profile per voice: events of the first analysis
        {
            profile.addEvent (a.tracker.summary(), splitHz);
            if (learning)
                learnProfile.addEvent (a.tracker.summary(), splitHz);
            updateProfileDerived();
        }
    }

    // Voice reference: shared by linked channels, own in Dual Mono. Neural: the mean power, which stays much closer to the
    // vowels around a sibilant; below it by so much that with the default settings the sibilants of ten voices lose as much as with
    // Classic: a threshold means the same with every engine.
    const double below = c.studioEngine ? ZD_KNOB ("ZD_BELOW_STUDIO", kStudioVoiceBelowDb) : ZD_KNOB ("ZD_BELOW", kNeuralVoiceBelowDb);
    const auto voiceOf = [&c, below] (const Analysis& a) { return c.neural ? a.neural.frontEnd().voicePowerDb() - below : a.features.current().voiceDb; };
    const double voice0 = voiceOf (analyses[0]);
    const double voice1 = numAnalyses > 1 ? voiceOf (analyses[1]) : voice0;
    sharedVoice = std::max (voice0, voice1);
    for (int ai = 0; ai < numAnalyses; ++ai)
    {
        Analysis& a = analyses[(std::size_t) ai];
        const double voice = (c.p.stereo == StereoMode::DualMono || numAnalyses == 1) ? voiceOf (a) : sharedVoice;
        if (c.neural)
            a.demands = a.dynamics.computeExpected (a.neural.aligned(), a.alignedProbs[kClassSibilant], a.alignedProbs[kClassVoiced],
                                                    a.tracker.eventPeakHz(), a.alignedVector, a.neural.usualLevel() + below, voice,
                                                    a.features.current().levelDb, c.dynamics);
        else
            a.demands = a.dynamics.compute (a.features.current(), a.probs, a.tracker.eventPeakHz(), a.zcfm.vector(),
                                            a.features.filterbank(), typicalRel, voice, c.dynamics);
        if ((c.neural ? a.alignedProbs : a.probs)[kClassSibilant] > 0.4)
        {
            a.centreS = a.demands.centreSHz + aCentre * (a.centreS - a.demands.centreSHz);
            a.centreSh = a.demands.centreShHz + aCentre * (a.centreSh - a.demands.centreShHz);
        }
    }
    if (c.leveler)
        levelerControl();

    double link = 0.0;
    switch (c.p.stereo)
    {
        case StereoMode::Linked: link = clamp01 (c.p.stereoLink / 100.0); break;
        case StereoMode::AdaptiveLink: link = clamp01 (c.p.stereoLink / 100.0) * smoothstep (coherence, 0.2, 0.7); break;
        default: link = 0.0; break;
    }
    currentLink = link;

    const double floorDb = -amplitudeToDb (c.floorGain);
    const double ar = clamp01 (c.p.adaptiveRelease / 100.0);
    const double aa = clamp01 (c.p.adaptiveAttack / 100.0);
    for (int li = 0; li < numLanes; ++li)
    {
        Lane& l = lanes[(std::size_t) li];
        const Analysis& own = analyses[(std::size_t) li];
        const Analysis& other = analyses[(std::size_t) (numAnalyses > 1 ? 1 - li : li)];
        const auto mixLink = [link] (double mine, double theirs) { return link * std::max (mine, theirs) + (1.0 - link) * mine; };
        const RegionDemands& dm = own.demands;
        const RegionDemands& dt = other.demands;
        // Neural: the demand of a sibilant times the share its probability deserves (SibilanceEstimate::presence); Classic
        // leaves the confidence to the shapers.
        const double wm = c.neural ? own.alignedProbs[kClassSibilant] : 1.0, wt = c.neural ? other.alignedProbs[kClassSibilant] : 1.0;
        l.demandS = std::min (mixLink (wm * dm.s, wt * dt.s), floorDb);
        l.demandSh = std::min (mixLink (wm * dm.sh, wt * dt.sh), floorDb);
        l.demandStage2 = std::min (mixLink (wm * dm.stage2, wt * dt.stage2), floorDb);
        l.demandBroadband = std::min (mixLink (wm * dm.broadband, wt * dt.broadband), c.dynamics.maxReductionDb);
        l.requestS = std::min (mixLink (wm * dm.requestS, wt * dt.requestS), floorDb);
        l.requestSh = std::min (mixLink (wm * dm.requestSh, wt * dt.requestSh), floorDb);

        const bool otherDominates = link > 0.5 && std::max (dt.s, dt.sh) > std::max (dm.s, dm.sh);
        const Analysis& lead = otherDominates ? other : own;
        if (lead.tracker.isActive() || lead.tracker.confidence() > 0.05)
        {
            l.peakHz = lead.tracker.eventPeakHz();
            l.centreS = lead.centreS;
            l.centreSh = lead.centreSh;
        }
        l.trans = std::max (own.zcfm.vector().trans, link * other.zcfm.vector().trans);
        l.voicing = smoothstep (lead.features.current().periodicity, 0.6, 0.85);
        l.presence = std::max (own.tracker.confidence(), link * other.tracker.confidence());
        l.confidence = l.presence;
        l.eventActive = lead.tracker.isActive() ? 1.0 : 0.0;
        l.severity = std::max (dm.severity, link * dt.severity);
        if (c.neural)
        {
            l.presence = std::max (wm, link * wt);
            const double shift = c.neuralShift + ZD_KNOB ("ZD_WHISTLE", kPlaceCaution);
            l.sounding = std::max (own.neural.aligned().presence (shift), link * other.neural.aligned().presence (shift));
            l.trans = std::max (own.alignedVector.trans, link * other.alignedVector.trans);
            if (lead.alignedProbs[kClassSibilant] > 0.2)
            {
                l.peakHz = expectedPeakHz (lead.neural.aligned(), lead.features.filterbank());
                l.centreS = lead.centreS;
                l.centreSh = lead.centreSh;
            }
        }

        // Adaptive release: faster into the next vowel, slower inside long sibilants.
        double r = 1.0;
        const EventTracker& t = lead.tracker;
        if (t.isActive())
        {
            if (t.currentPhase() == EventPhase::Transition || t.currentPhase() == EventPhase::Decay)
                r *= 1.0 - 0.6 * ar;
            if (t.ageMilliseconds() > 150.0)
                r *= c.strategy.longEventRelease * (1.0 + 0.5 * ar);
        }
        else
        {
            r *= 1.0 - 0.5 * ar * lead.probs[kClassVoiced];
        }
        // Into the vowel: once the audio leaving the plug-in is 4-10 dB below the top of the
        // sibilant, the release gets up to 30 times faster. The attack and the sibilant itself are
        // not touched; the reduction no longer spills into the vowel that follows.
        l.hfDrop = std::max (0.0, t.peakLevel() - lead.features.current().hfDb);
        r *= 1.0 - 0.97 * smoothstep (l.dropDelay.read (c.lookahead), 4.0, 10.0);
        if (c.neural) // the network knows when the sibilant is over: until then the user's release, then nothing
        {
            r = 1.0;
            l.over = l.presence < 0.5;
        }
        l.releaseScale = r;
        // One exponential for the six shapers, and only when the scale moves.
        if (l.shapeS.setReleaseScale (r))
            for (auto* s : { &l.shapeSh, &l.shapeStage2, &l.shapeBroadband, &l.shapeReqS, &l.shapeReqSh })
                s->copyRelease (l.shapeS);

        // Adaptive attack (no-lookahead path): sharper onsets are met faster.
        const double attackScale = 1.0 - 0.7 * aa * smoothstep (lead.features.current().onsetDb, 4.0, 12.0);
        if (c.lookahead == 0 && l.shapeS.setAttackScale (attackScale))
            for (auto* s : { &l.shapeSh, &l.shapeStage2, &l.shapeBroadband, &l.shapeReqS, &l.shapeReqSh })
                s->copyAttack (l.shapeS);

        // Filter geometry follows the event, aligned with the output. A wide cut sits on the energy
        // centroid of its region; a narrow one (high Q) on the event peak when that is in its region.
        const int toOutput = c.lookahead - c.aligned; // Neural: the lanes are told about the instant c.aligned samples ago
        const double peakAligned = l.peakDelay.read (toOutput);
        const double lo = c.dynamics.lowHz, hi = c.dynamics.highHz, split = c.dynamics.splitHz;
        const double qS = std::clamp (c.strategy.cutQ * c.characterQScale, 0.3, 8.0);
        const double narrow = smoothstep (qS, 1.4, 2.4);
        const auto centre = [&] (double centroid, bool peakInside)
        {
            centroid = std::max (centroid, 100.0); // the delay lines start from 0
            const double target = peakInside ? peakAligned : centroid;
            return std::clamp (centroid * std::pow (target / centroid, narrow), lo, hi);
        };
        l.cutHzS = centre (l.centreSDelay.read (toOutput), peakAligned >= split);
        l.cutHzSh = centre (l.centreShDelay.read (toOutput), peakAligned < split);
        l.cutS.setBand (l.cutHzS, qS);
        l.cutSh.setBand (l.cutHzSh, 0.8 * qS);
        l.cutStage2.setBand (std::clamp (peakAligned, lo, hi), 4.0);
        l.split.setFrequency (std::max (lo, std::min (peakAligned, typicalS) * c.splitShelfRatio));
        // Monitor probes listen to the output, which the STFT modes delay by N/2 more than the gains.
        const double peakOut = std::clamp (l.peakDelay.read (c.latency - c.aligned), lo, hi);
        l.probeIn.setParameters (peakOut, 1.4, fs);
        l.probeOut.setParameters (peakOut, 1.4, fs);

        if (levelerRuns (l) || whistleRuns (l))
        {
            // A strong whistle looks periodic to the pitch tracker, but a voice also has a body: 95 % of
            // the voiced sibilant frames measured have their low band less than 21 dB below the voice.
            const SibilanceFeatures& f = lead.features.current();
            l.body = smoothstep (f.lfDb - f.voiceDb, -26.0, -16.0);
        }
        if (levelerRuns (l))
            laneLevelerControl (l, own, other, link);
        if (whistleRuns (l))
            laneWhistleControl (l, lanes[(std::size_t) (numLanes > 1 ? 1 - li : li)], lead, link);
        if (c.levelerLong && c.whistle) // what the cuts take from a sibilant needs no levelling
            analyses[(std::size_t) std::min (li, numAnalyses - 1)].leveler.addWhistleLoss (l.whistleLoss);
    }

    remember();

    if (learning)
    {
        const SibilanceFeatures& f = analyses[0].features.current();
        if (f.levelDb > f.hfFloorDb + 10.0)
            learnRemaining -= analyses[0].features.controlPeriodSeconds();
        if (learnRemaining <= 0.0)
        {
            custom.sPeakHz = learnProfile.medianSPeakHz (typicalS);
            custom.shPeakHz = learnProfile.medianShPeakHz (typicalSh);
            custom.typicalRelDb = learnProfile.medianLevelRelDb (typicalRel);
            custom.riseMs = learnProfile.medianRiseMs (typicalRise);
            custom.durationMs = learnProfile.medianDurationMs (120.0);
            customValid = true;
            learning = false;
            updateProfileDerived();
        }
    }
}

/** The S Leveler has gone off: threshold stages that were at rest start from nothing, not from what they
    heard before the leveler came. */
void ZydaProcessor::restartThresholdStages() noexcept
{
    for (auto& l : lanes)
    {
        if (l.thresholdQuiet > 0)
        {
            for (auto* s : { &l.shapeS, &l.shapeSh, &l.shapeStage2, &l.shapeBroadband, &l.shapeReqS, &l.shapeReqSh })
                s->reset();
            l.anticipation.reset();
            for (auto* cut : { &l.cutS, &l.cutSh, &l.cutStage2 })
                cut->reset();
            l.split.reset();
        }
        l.thresholdQuiet = 0;
    }
}

void ZydaProcessor::restartOptionalStages (bool levelerStarts, bool whistleStarts) noexcept
{
    // The delay of `body` serves both stages: neutral at the start, untouched if one is already running.
    const bool running = (config.leveler && ! levelerStarts) || (config.whistle && ! whistleStarts);
    if ((levelerStarts || whistleStarts) && ! running)
        for (auto& l : lanes)
            l.bodyDelay.reset (1.0);
    if (levelerStarts)
    {
        for (auto& a : analyses)
        {
            a.leveler.reset();
            a.shelfHz = 2800.0;
        }
        for (auto& l : lanes)
        {
            l.levelGain = l.levelGate = 0.0;
            l.levelHf = l.levelTop = kFloorDb;
            l.levelHz = 2800.0;
            l.levelHfDelay.reset();
            l.levelHzDelay.reset (l.levelHz);
            if (l.levelShaper.idle()) // switched on again while the last gain fades: keep the filter running
                l.levelShelf.reset();
        }
    }
    if (whistleStarts)
        for (auto& l : lanes)
        {
            l.whistle.reset();
            l.whistleLoss = 0.0;
            l.whistleLossDelay.reset();
            l.notchTarget = {};
            for (auto* group : { &l.notchHzDelay, &l.notchDepthDelay })
                for (auto& d : *group)
                    d.reset();
            if (! l.notchesOpen())
                for (auto& f : l.notch)
                    f.reset();
        }
}

/** S Leveler, analysis side: voice levels, event gains; the threshold stages rest. */
void ZydaProcessor::levelerControl() noexcept
{
    const Config& c = config;
    constexpr double kVoiceRangeDb = 22.0; // speech does not stay softer than this, against its mean power, for long
    double shared = 0.0;
    for (int ai = 0; ai < numAnalyses; ++ai)
    {
        Analysis& a = analyses[(std::size_t) ai];
        a.leveler.trackVoice (a.features.current(), c.neural ? a.neural.frontEnd().voicePowerDb() - kVoiceRangeDb : -1.0e9);
        shared = std::max (shared, a.leveler.voicePowerMean());
    }
    for (int ai = 0; ai < numAnalyses; ++ai)
    {
        Analysis& a = analyses[(std::size_t) ai];
        const bool own = c.p.stereo == StereoMode::DualMono || numAnalyses == 1;
        a.leveler.update (a.features.current(), a.tracker, own ? a.leveler.voicePowerMean() : shared, c.level, a.probs[kClassPlosive]);
        if (! c.studio)
            a.leveler.stepTimeline (sampleIndex, a.shelfHz, c.level);
        else if (a.studioDue)
        {
            a.studioDue = false;
            const SibilanceEstimate& e = a.studio.estimate();
            const double voicePower = own ? a.leveler.voicePowerMean() : shared;
            a.leveler.stepStudio (sampleIndex, a.neural.frameSamples(), a.studio.delay(),
                                  { dbToPower (a.neural.frontEnd().highBandDb()), a.leveler.voicedPowerNow(), voicePower,
                                    c.whistle ? lanes[(std::size_t) std::min (ai, numLanes - 1)].whistleLoss : 0.0, 0.0 },
                                  e.presence (c.neuralShift + ZD_KNOB ("ZD_STUDIO", kPlaceCaution)), e.levelDb, a.shelfHz, c.level);
        }
        if ((c.neural ? a.alignedProbs : a.probs)[kClassSibilant] > 0.4)
        {
            // The shelf starts below the energy of the sibilant: below the /sh/ region when that one
            // carries part of it, below the /s/ region otherwise.
            const double w = smoothstep (a.demands.shRelDb - a.demands.sRelDb, -12.0, -3.0);
            const double hz = std::clamp (0.45 * a.centreS * std::pow (a.centreSh / a.centreS, w), 1200.0, 6000.0);
            a.shelfHz = hz + aCentre * (a.shelfHz - hz);
        }
        auto& d = a.demands;
        d.s = d.sh = d.stage2 = d.broadband = d.requestS = d.requestSh = 0.0;
    }
}

/** S Leveler, lane side: linked channels take the gain of the channel where the sibilant is louder,
    so the image does not move. */
void ZydaProcessor::laneLevelerControl (Lane& l, const Analysis& own, const Analysis& other, double link) noexcept
{
    if (config.leveler)
    {
        const SibilanceLeveler& mine = own.leveler;
        const SibilanceLeveler& theirs = other.leveler;
        const bool follow = &own != &other && theirs.gate() > 0.0 && (mine.gate() <= 0.0 || theirs.plateauDb() > mine.plateauDb());
        const double k = follow ? link : 0.0;
        // Measured before the whistle is cut: what the cuts take away needs no reduction.
        const double excess = (1.0 - k) * mine.excessDb() + k * theirs.excessDb();
        l.levelGain = SibilanceLeveler::limited (excess - (config.whistle ? l.whistleLoss : 0.0), config.level);
        l.levelGate = (1.0 - k) * mine.gate() + k * theirs.gate();
        const Analysis& lead = k > 0.5 ? other : own;
        l.levelTop = lead.leveler.plateauDb();
        l.levelHf = lead.features.current().hfDb;
        l.levelHz = lead.shelfHz;
        if (config.neural && ! config.levelerLong)
        {
            // The network says how loud the whole sibilant is: one gain from its first sample. Linked channels follow the
            // one where it is louder; raising it needs certainty; between sibilants the last gain waits behind a closed gate.
            const SibilanceEstimate& em = own.neural.aligned(); const SibilanceEstimate& et = other.neural.aligned();
            const double shift = config.neuralShift + ZD_KNOB ("ZD_LEVEL", kPlaceCaution);
            const double pm = em.presence (shift - config.attackDoubt * own.neural.frontEnd().attack().doubt (own.neural.alignedMilliseconds()));
            const double pt = et.presence (shift - config.attackDoubt * other.neural.frontEnd().attack().doubt (other.neural.alignedMilliseconds()));
            const double kn = &own != &other && pt > 0.3 && (pm <= 0.3 || et.plainDb > em.plainDb) ? link : 0.0;
            const double p = (1.0 - kn) * pm + kn * pt;
            const bool alone = config.p.stereo == StereoMode::DualMono || numAnalyses == 1;
            const double vm = alone ? mine.voicePowerMean() : std::max (mine.voicePowerMean(), theirs.voicePowerMean());
            if (p > 0.3 && vm > 0.0)
            {
                // The change wanted for the expected level, split into what may have to come down and what may have to go up:
                // the more the level is in doubt, the less it is raised, because a sibilant made louder by mistake is worse.
                const double lost = config.whistle ? l.whistleLossDelay.read (own.neural.alignedMilliseconds() * own.neural.frameSamples() / own.features.controlInterval()) : 0.0;
                const double wanted = (1.0 - kn) * mine.excessOf (em.plainDb, vm, config.level) + kn * theirs.excessOf (et.plainDb, vm, config.level) - lost;
                const double doubt = ZD_KNOB ("ZD_DOUBT", 0.5) * ((1.0 - kn) * em.scaleDb + kn * et.scaleDb);
                const double sure = smoothstep (p, 0.5, 0.9) * (1.0 - smoothstep (doubt, 1.5, 3.0));
                l.levelGain = std::min (expectedExcess (wanted, doubt, 0.0), config.level.maxReductionDb)
                              - sure * std::min (expectedExcess (-wanted, doubt, 0.0), config.level.liftDb);
            }
            l.levelGate = vm > 0.0 ? p : 0.0;
            l.levelHz = (kn > 0.5 ? other : own).shelfHz;
        }
    }
    else
    {
        l.levelGate = 0.0; // switched off: the last gain fades out
    }
    l.levelShelf.setFrequency (std::max (500.0, l.levelHzDelay.read (config.lookahead - config.aligned)));
}

double ZydaProcessor::levelerSample (Lane& l, double burstGate) noexcept
{
    l.levelHfDelay.push (l.levelHf);
    l.levelHzDelay.push (l.levelHz);
    // Classic: whether the audio leaving now is at the level of the sibilant; the network has already said so.
    const double presence = config.neural ? 1.0 : smoothstep (l.levelHfDelay.read (config.lookahead) - l.levelTop, -18.0, -8.0);
    return l.levelShaper.process (l.levelGain, l.levelGate, presence) * burstGate;
}

/** Listen Ahead (0.5.0): the lane output waits D samples more. By then the leveler has heard each
    sibilant to its end and the segment of that sibilant holds one exact gain, applied here with short
    ramps; linked channels follow the louder sibilant, a stop burst still passes. */
double ZydaProcessor::longLevelSample (Lane& l, int laneIndex, double y, double& probe) noexcept
{
    const Config& c = config;
    const int d = c.levelerDelay;
    l.postAudio.push (y);
    l.postProbe.push (probe);
    l.postGate.push (l.burstGate);
    const double yd = l.postAudio.read (d);
    probe = l.postProbe.read (d);
    const double burst = l.postGate.read (d + c.latency - c.lookahead);
    const std::int64_t q = sampleIndex - c.latency - d; // input sample leaving now
    const int own = std::min (laneIndex, numAnalyses - 1);
    double plateau = kFloorDb, hz = l.postShelfHz > 0.0 ? l.postShelfHz : 3000.0;
    double g = analyses[(std::size_t) own].leveler.gainAt (q, c.levelerRampOut, plateau, hz);
    if (numAnalyses > 1 && currentLink > 0.0)
    {
        double otherPlateau = kFloorDb, otherHz = hz;
        const double go = analyses[(std::size_t) (1 - own)].leveler.gainAt (q, c.levelerRampOut, otherPlateau, otherHz);
        if (go != 0.0 && (g == 0.0 || otherPlateau > plateau))
        {
            g = (1.0 - currentLink) * g + currentLink * go;
            hz = otherHz;
        }
    }
    const double target = g * burst;
    g = target + l.postSmooth * (l.postGain - target);
    if (target == 0.0 && std::abs (g) < 1.0e-4)
        g = 0.0; // as in LevelShaper: a decay never ends, and the vowel has to pass untouched
    l.postGain = g;
    l.grLevel = g;
    if (std::abs (hz - l.postShelfHz) > 1.0)
    {
        l.postShelfHz = hz;
        l.postShelf.setFrequency (std::max (500.0, hz));
    }
    if (c.processing == Processing::WideBand)
        return g == 0.0 ? yd : yd * dbToAmplitude (-g);
    return l.postShelf.process (yd, g);
}

/** De-Whistle, lane side. Linked channels share the cuts of the channel that whistles more. */
void ZydaProcessor::laneWhistleControl (Lane& l, const Lane& otherLane, const Analysis& lead, double link) noexcept
{
    const Config& c = config;
    l.whistleCandidate = c.whistle && lead.tracker.smoothedProbability() > 0.25;
    l.whistleActive = lead.tracker.isActive();
    l.whistleAgeMs = lead.tracker.ageMilliseconds();
    l.whistleStrength = c.whistleAmount * (1.0 - l.voicing * l.body); // in a voiced /z/ the peaks may be harmonics
    const Lane& from = link > 0.5 && otherLane.whistle.totalDepthDb() > l.whistle.totalDepthDb() ? otherLane : l;
    l.notchTarget = from.whistle.targets();
    l.whistleLoss = from.whistle.lossDb();
    l.whistleLossDelay.push (l.whistleLoss);
    // The peaks of an /f/ or a long /t/ whistle too: whether a sibilant meets the cuts is for the network to say.
    l.whistleGate = c.neural ? smoothstep (l.sounding, 0.3, 0.7) : 1.0;
    if (! c.whistle)
        for (auto& w : l.notchTarget)
            w.depthDb = 0.0;
    for (std::size_t k = 0; k < l.notch.size(); ++k)
        l.notch[k].setBand (l.notchNow[k].hz, WhistleTracker::kNotchQ);
}

void ZydaProcessor::whistleSample (Lane& l, double x) noexcept
{
    l.whistle.push (x);
    if (l.whistle.due())
        l.whistle.analyse (l.whistleCandidate, l.whistleActive, l.whistleAgeMs, l.whistleStrength);
    for (std::size_t k = 0; k < l.notchNow.size(); ++k)
    {
        l.notchHzDelay[k].push (l.notchTarget[k].hz);
        l.notchDepthDelay[k].push (l.notchTarget[k].depthDb);
        const double hz = l.notchHzDelay[k].read (config.whistleDelay), depth = l.whistleGate * l.notchDepthDelay[k].read (config.whistleDelay);
        auto& now = l.notchNow[k];
        if (depth > 0.0) // a closed cut opens where the whistle is; an open one follows it
            now.hz = now.depthDb < 0.5 ? hz : hz + aNotch * (now.hz - hz);
        now.depthDb = depth + aNotch * (now.depthDb - depth);
        if (depth == 0.0 && now.depthDb < 1.0e-3)
            now.depthDb = 0.0;
    }
}

double ZydaProcessor::processLane (Lane& l, double x, double dryAligned, double& probeInOut, double& probeOutOut) noexcept
{
    const Config& c = config;
    // Only the shapers the current settings need run (stage 2, broadband and the Preserved monitor
    // are optional); the others hold their state.
    // While the S Leveler takes the place of the threshold every demand is zero: once the shapers and
    // what they remember are zero too, they rest (restartThresholdStages() when the leveler goes off).
    double grS = 0.0, grSh = 0.0, gr2 = 0.0, grBb = 0.0, reqS = 0.0, reqSh = 0.0;
    const bool thresholdRests = c.leveler && l.thresholdQuiet > c.thresholdMemory;
    if (c.neural && ! thresholdRests)
    {
        grS = l.shapeS.processAligned (l.demandS, l.over);
        grSh = l.shapeSh.processAligned (l.demandSh, l.over);
        gr2 = c.dynamics.stage2 ? l.shapeStage2.processAligned (l.demandStage2, l.over) : 0.0;
        grBb = c.processing == Processing::WideBand ? l.shapeBroadband.processAligned (l.demandBroadband, l.over) : 0.0;
        if (c.p.listen == ListenMode::Preserved)
        {
            reqS = l.shapeReqS.processAligned (l.requestS, l.over);
            reqSh = l.shapeReqSh.processAligned (l.requestSh, l.over);
        }
        l.thresholdQuiet = c.leveler && std::max ({ grS, grSh, gr2, grBb, reqS, reqSh }) == 0.0 ? l.thresholdQuiet + 1 : 0;
    }
    else if (! thresholdRests)
    {
        l.anticipation.process (l.confidence, l.eventActive);
        const ShaperAnticipation& ahead = l.anticipation;
        grS = l.shapeS.process (l.demandS, ahead);
        grSh = l.shapeSh.process (l.demandSh, ahead);
        gr2 = c.dynamics.stage2 ? l.shapeStage2.process (l.demandStage2, ahead) : 0.0;
        grBb = c.processing == Processing::WideBand ? l.shapeBroadband.process (l.demandBroadband, ahead) : 0.0;
        if (c.p.listen == ListenMode::Preserved)
        {
            reqS = l.shapeReqS.process (l.requestS, ahead);
            reqSh = l.shapeReqSh.process (l.requestSh, ahead);
        }
        l.thresholdQuiet = c.leveler && std::max ({ grS, grSh, gr2, grBb, reqS, reqSh }) == 0.0 ? l.thresholdQuiet + 1 : 0;
    }

    l.peakDelay.push (l.peakHz);
    l.centreSDelay.push (l.centreS);
    l.centreShDelay.push (l.centreSh);
    l.transDelay.push (l.trans);
    l.presenceDelay.push (l.presence);
    l.dropDelay.push (l.hfDrop);
    l.severityDelay.push (l.severity);
    l.voicingDelay.push (l.voicing);
    const double transA = l.transDelay.read (c.lookahead - c.aligned);
    // Read where they are used: severity by the Hybrid assist, presence by the monitors (aligned with the output).
    const auto severityNow = [&] { return l.severityDelay.read (c.lookahead - c.aligned); };

    // Transient protection: a burst aligned with the output passes even under a lookahead ramp.
    // (Neural: bursts have a low probability already, and the first milliseconds of a sibilant, when a burst is still
    // possible, must not lose their share of the reduction a second time.)
    const double gate = c.neural ? 1.0 : 1.0 - c.transientGate * clamp01 (transA);
    l.burstGate = gate;
    grS *= gate;
    grSh *= gate;
    gr2 *= gate;
    grBb *= gate;
    l.grS = grS;
    l.grSh = grSh;
    l.grStage2 = gr2;
    l.grBroadband = grBb;

    // Optional stages: S Leveler (one signed gain per sibilant) and De-Whistle (narrow cuts).
    const bool levelling = levelerRuns (l) && ! c.levelerLong, whistling = whistleRuns (l);
    l.grLevel = levelling ? levelerSample (l, gate) : 0.0;
    if (whistling)
        whistleSample (l, x);
    if (levelling || whistling)
        l.bodyDelay.push (l.body);

    double y = 0.0;
    if (c.spectral)
    {
        l.preDelay.push (x);
        const double xin = l.preDelay.read (c.extra);
        SpectralEngine& engine = c.ultra ? l.stftUltra : l.stftHq;
        SpectralEngine::Mask mask;
        if (engine.frameDue()) // the mask is read once per frame
        {
            // Harmonics exist only while the voice is voiced: in an unvoiced /s/ the stable peaks are its
            // own whistles and resonances, exactly what must be reduced.
            mask.harmonicProtection = c.harmonicProtection * l.voicingDelay.read (c.lookahead);
            mask.floorGain = c.floorGain;
            const double peakA = l.peakDelay.read (c.lookahead - c.aligned);
            const double qS = std::clamp (c.strategy.cutQ * c.characterQScale, 0.3, 8.0);
            const double widthS = 2.0 * bandwidthOctaves (qS), widthSh = 2.0 * bandwidthOctaves (0.8 * qS);
            const double lo = c.dynamics.lowHz, hi = c.dynamics.highHz;
            double assist = 0.0;
            switch (c.processing)
            {
                case Processing::WideBand:
                    mask.bands[0] = { dbToAmplitude (-std::min (grBb + gr2, c.dynamics.maxReductionDb)), 1000.0, 1.0,
                                      SpectralEngine::Shape::Flat };
                    mask.numBands = 1;
                    mask.harmonicProtection = 0.0;
                    break;
                case Processing::SplitBand:
                {
                    const double edge = std::max (lo, std::min (peakA, typicalS) * c.splitShelfRatio);
                    mask.bands[0] = { dbToAmplitude (-std::min (std::max (grS, grSh) + gr2, c.dynamics.maxReductionDb)), edge, 0.5,
                                      SpectralEngine::Shape::HighShelf };
                    mask.numBands = 1;
                    break;
                }
                default:
                {
                    if (c.processing == Processing::Hybrid)
                        assist = c.broadbandAssist * smoothstep (severityNow(), 0.6, 1.0) * std::max (grS, grSh);
                    mask.bands[0] = { dbToAmplitude (-std::max (0.0, grS - assist)), l.cutHzS, widthS };
                    mask.bands[1] = { dbToAmplitude (-std::max (0.0, grSh - assist)), l.cutHzSh, widthSh };
                    mask.bands[2] = { dbToAmplitude (-gr2), std::clamp (peakA, lo, hi), 0.6 };
                    mask.numBands = 3;
                    if (assist > 0.0) // broadband part inside the frame, so it stays time-aligned
                        mask.bands[mask.numBands++] = { dbToAmplitude (-assist), 1000.0, 1.0, SpectralEngine::Shape::Flat };
                    break;
                }
            }
            if (levelling || whistling)
                mask.harmonicProtection *= l.bodyDelay.read (c.lookahead);
            if (l.grLevel != 0.0)
            {
                const bool flat = c.processing == Processing::WideBand;
                mask.bands[mask.numBands++] = { dbToAmplitude (-l.grLevel), 1.2 * l.levelHz, 0.5,
                                                flat ? SpectralEngine::Shape::Flat : SpectralEngine::Shape::HighShelf };
            }
            if (whistling)
                for (const auto& w : l.notchNow)
                    if (w.depthDb > 0.0) // as wide as the IIR cut: twice its -3 dB bandwidth
                        mask.bands[mask.numBands + mask.numOverProtection++] = { dbToAmplitude (-w.depthDb), w.hz,
                                                                                 2.0 * bandwidthOctaves (WhistleTracker::kNotchQ) };
        }
        y = engine.process (xin, mask);
    }
    else
    {
        l.audioDelay.push (x);
        double xd = l.audioDelay.read (c.lookahead);
        if (whistling)
            for (std::size_t k = 0; k < l.notch.size(); ++k)
                xd = l.notch[k].process (xd, reductionToGain (l.notchNow[k].depthDb));
        if (thresholdRests)
            y = xd;
        else switch (c.processing)
        {
            case Processing::WideBand:
                y = xd * reductionToGain (std::min (grBb + gr2, c.dynamics.maxReductionDb));
                break;
            case Processing::SplitBand:
                y = l.split.process (xd, reductionToGain (std::min (std::max (grS, grSh) + gr2, c.dynamics.maxReductionDb)));
                break;
            default:
            {
                double assist = 0.0;
                if (c.processing == Processing::Hybrid)
                    assist = c.broadbandAssist * smoothstep (severityNow(), 0.6, 1.0) * std::max (grS, grSh);
                y = l.cutS.process (xd, reductionToGain (std::max (0.0, grS - assist)));
                y = l.cutSh.process (y, reductionToGain (std::max (0.0, grSh - assist)));
                y = l.cutStage2.process (y, reductionToGain (gr2));
                if (assist > 0.0)
                    y *= reductionToGain (assist);
                break;
            }
        }
        if (levelling)
            y = c.processing == Processing::WideBand ? y * dbToAmplitude (-l.grLevel) : l.levelShelf.process (y, l.grLevel);
    }

    // Monitors (band probes around the aligned event peak).
    const ListenMode lm = c.p.listen;
    if (lm == ListenMode::Preserved || lm == ListenMode::SibilanceOnly || lm == ListenMode::Residual)
    {
        const double bandIn = l.probeIn.process (dryAligned).bpNormalised;
        const double bandOut = l.probeOut.process (y).bpNormalised;
        const double gGuard = reductionToGain (std::max (grS, grSh));
        const double gReq = reductionToGain (std::max (reqS * gate, reqSh * gate));
        const double presA = l.presenceDelay.read (c.latency - c.aligned);
        switch (lm)
        {
            case ListenMode::Preserved:
                // The gains are aligned with the lookahead; the output (and bandIn) is c.latency -
                // c.lookahead later: 0 in the IIR modes, N/2 in the STFT modes.
                l.guardDelay.push (gGuard - gReq);
                probeInOut = l.guardDelay.read (c.latency - c.lookahead) * bandIn;
                break;
            case ListenMode::SibilanceOnly: probeInOut = bandIn * presA; break;
            default: probeInOut = bandOut * presA; break;
        }
        probeOutOut = bandOut;
    }
    return y;
}

void ZydaProcessor::writeTelemetry (double input, double output) noexcept
{
    if (telData == nullptr || telRows >= telMax)
        return;
    if (++telCounter < telDecimation)
        return;
    telCounter = 0;
    const Analysis& a = analyses[0];
    const Lane& l = lanes[0];
    const SibilanceFeatures& f = a.features.current();
    const ConsonantVector& cv = a.zcfm.vector();
    float* r = telData + (std::size_t) telRows * kTelNumColumns;
    const double v[kTelAverage8ms] = {
        f.levelDb, f.lfDb, f.hfDb, f.hfRatioDb, f.centroidHz, f.spreadHz, f.skewness, f.kurtosis,
        f.flatness, f.peakHz, f.contrastDb, f.sRatioDb, f.zcrHz, f.periodicity, f.onsetDb, f.voiceDb,
        f.relHfDb, f.snrHfDb, f.runMs, f.preRunDb,
        a.probs[0], a.probs[1], a.probs[2], a.probs[3], a.probs[4], a.probs[5],
        a.tracker.isActive() ? 1.0 : 0.0, (double) (int) a.tracker.currentPhase(), a.tracker.confidence(), a.tracker.eventPeakHz(),
        cv.sib, cv.fric, cv.trans, cv.harm, std::min (a.demands.guardS.intelligibility, a.demands.guardSh.intelligibility),
        a.demands.requestS, a.demands.requestSh, l.demandS, l.demandSh, l.demandStage2, a.demands.severity,
        a.demands.guardS.cost + a.demands.guardSh.cost,
        l.grS, l.grSh, l.grStage2, l.grBroadband, l.cutS.centreHz(), l.cutSh.centreHz(), splitHz,
        input, output
    };
    for (int i = 0; i < kTelAverage8ms; ++i)
        r[i] = (float) v[i];
    for (int i = 0; i < kNumAveraged; ++i)
    {
        r[kTelAverage8ms + i] = (float) f.average8ms[(std::size_t) i];
        r[kTelAverage30ms + i] = (float) f.average30ms[(std::size_t) i];
    }
    const auto& deeper = *std::max_element (l.notchNow.begin(), l.notchNow.end(), [] (const auto& a, const auto& b) { return a.depthDb < b.depthDb; });
    r[kTelLevelerGain] = (float) l.grLevel;
    r[kTelLevelerLevel] = (float) a.leveler.levelDb();
    r[kTelLevelerVoice] = (float) powerToDb (a.leveler.voicePowerMean());
    r[kTelWhistleHz] = (float) deeper.hz;
    r[kTelWhistleDepth] = (float) deeper.depthDb;
    r[kTelAlignedP] = (float) (config.neural ? a.alignedProbs[kClassSibilant] : 0.0);
    r[kTelExpectedDb] = (float) (config.neural ? a.neural.aligned().levelDb : kFloorDb);
    r[kTelExpectedScale] = (float) (config.neural ? a.neural.aligned().scaleDb : 0.0);
    ++telRows;
}

void ZydaProcessor::splitTwins() noexcept
{
    twins = false;
    analyses[1] = analyses[0]; // same sizes since prepare(): copies, no allocation
    lanes[1] = lanes[0];
    applyTwins();
}

void ZydaProcessor::process (float* const* io, int numChannels, int numSamples, const float* const* sidechain,
                             int numSidechainChannels) noexcept
{
    if (! prepared || numSamples <= 0)
        return;
    const int nc = std::clamp (numChannels, 1, channels);

    if (pendingValid && ! switching && ! parametersDiffer (pending, config.p))
        pendingValid = false; // the host sends the parameters every block: nothing changed
    if (pendingValid && sampleIndex == 0)
    {
        // Nothing has been heard since the start: these settings are simply the settings, as if they had
        // been there in prepare(). A host that restores a session after activating gets no fade at the start.
        applyConfig (pending);
        pendingValid = false;
        reset();
    }
    if (pendingValid && ! switching)
    {
        const ZydaParameters& p = pending;
        const bool topology = latencyFor (p, fs) != config.latency + config.levelerDelay || spectralFor (p) != config.spectral
                              || effectiveProcessing (p) != config.processing || p.performance != config.p.performance
                              || p.stereo != config.p.stereo || p.engine != config.p.engine;
        if (topology)
        {
            switchTarget = p;
            switching = true;
            switchStep = -1.0 / (0.005 * fs);
        }
        else
        {
            applyConfig (p);
        }
        pendingValid = false;
    }

    if (twins)
    {
        const auto differ = [numSamples] (const float* const* x) { return std::memcmp (x[0], x[1], (std::size_t) numSamples * sizeof (float)) != 0; };
        if (nc < 2 || differ (io) || (sidechain != nullptr && numSidechainChannels > 1 && differ (sidechain)))
            splitTwins();
    }

    const Config& c = config;
    bool midSide = false, haveSc = false, lowCut = false, highCut = false, needCoherence = false;
    double scAmount = 1.0;
    // Block-level switches; refreshed if a topology change is applied in the middle of the block.
    auto refreshLocals = [&]
    {
        midSide = fullChannels == 1 && nc == 2;
        haveSc = sidechain != nullptr && numSidechainChannels > 0 && c.p.sidechain != SidechainSource::Internal;
        scAmount = clamp01 (c.p.sidechainAmount / 100.0);
        lowCut = c.p.scLowCutHz > 20.5;
        highCut = c.p.scHighCutHz < 19999.0;
        needCoherence = c.p.stereo == StereoMode::AdaptiveLink && fullChannels == 2;
    };
    refreshLocals();

    ZydaMeters m;
    m.latencySamples = c.latency + c.levelerDelay;
    double sumIn = 0.0, sumOut = 0.0, sumRemoved = 0.0, peakIn = 0.0, peakOut = 0.0;
    int hiBandFrom = analyses[0].features.filterbank().firstBandAtOrAbove (2000.0);

    for (int i = 0; i < numSamples; ++i)
    {
        ++sampleIndex; // index of the input sample being processed (the leveler timeline counts in them)
        double x[kMaxChannels] { 0.0, 0.0 };
        for (int ch = 0; ch < nc; ++ch)
            x[ch] = sanitise ((double) io[ch][i]);

        double dry[kMaxChannels] { 0.0, 0.0 }, dryLane[kMaxChannels] { 0.0, 0.0 };
        for (int ch = 0; ch < nc; ++ch)
        {
            dryDelay[(std::size_t) ch].push (x[ch]);
            dryLane[ch] = dryDelay[(std::size_t) ch].read (c.latency);
            dry[ch] = c.levelerLong ? dryDelay[(std::size_t) ch].read (c.latency + c.levelerDelay) : dryLane[ch];
        }

        // Detection inputs.
        double laneInput[kMaxChannels] { x[0], x[1] };
        double base[kMaxChannels] { x[0], x[1] }, ext[kMaxChannels] { x[0], x[1] };
        if (midSide)
        {
            const bool mid = c.p.stereo == StereoMode::MidOnly;
            laneInput[0] = mid ? 0.5 * (x[0] + x[1]) : 0.5 * (x[0] - x[1]);
            base[0] = laneInput[0];
            if (haveSc)
            {
                const double e0 = sidechain[0][i];
                const double e1 = numSidechainChannels > 1 ? sidechain[1][i] : e0;
                ext[0] = mid ? 0.5 * (e0 + e1) : 0.5 * (e0 - e1);
            }
            else
                ext[0] = base[0];
        }
        else if (haveSc)
        {
            for (int a = 0; a < numAnalyses; ++a)
                ext[a] = sidechain[std::min (a, numSidechainChannels - 1)][i];
        }

        bool refreshed = false;
        for (int a = 0; a < numAnalyses; ++a)
        {
            Analysis& an = analyses[(std::size_t) a];
            double det = base[a];
            if (haveSc)
                det = c.p.sidechain == SidechainSource::External ? ext[a] : (1.0 - scAmount) * base[a] + scAmount * ext[a];
            if (lowCut)
                det = an.scLowCut.process (det).hp;
            if (highCut)
                det = an.scHighCut.process (det).lp;
            refreshed = an.features.process (det) || refreshed;
            if (config.neural && an.neural.process (an.features.filterbank()) && (config.studio || config.studioEngine))
            {
                an.studio.process (an.neural.frontEnd());
                an.studioDue = true;
                if (config.studioEngine)
                    an.neural.adopt (an.studio.estimate (config.studioWait));
            }
            an.detectorDelay.push (det);
            if (needCoherence)
            {
                double hf = 0.0;
                const auto& bank = an.features.filterbank();
                for (int b = hiBandFrom; b < bank.size(); ++b)
                    hf += bank.bandSignal (b);
                an.hfSignal = hf;
            }
        }
        if (needCoherence)
        {
            const double l0 = analyses[0].hfSignal, r0 = analyses[twins ? 0 : 1].hfSignal;
            coLR = l0 * r0 + aCoherence * (coLR - l0 * r0);
            coLL = l0 * l0 + aCoherence * (coLL - l0 * l0);
            coRR = r0 * r0 + aCoherence * (coRR - r0 * r0);
            coherence = coLR / std::sqrt (coLL * coRR + 1.0e-24);
        }
        if (refreshed)
            controlStep();

        // Processing lanes and output assembly.
        double out[kMaxChannels] { 0.0, 0.0 };
        double wet[kMaxChannels] { 0.0, 0.0 };
        double probeA[kMaxChannels] { 0.0, 0.0 }, probeB[kMaxChannels] { 0.0, 0.0 };
        if (midSide)
        {
            const bool mid = c.p.stereo == StereoMode::MidOnly;
            const double dm = 0.5 * (dry[0] + dry[1]), ds = 0.5 * (dry[0] - dry[1]);
            const double lm = 0.5 * (dryLane[0] + dryLane[1]), ls = 0.5 * (dryLane[0] - dryLane[1]);
            double y = processLane (lanes[0], laneInput[0], mid ? lm : ls, probeA[0], probeB[0]);
            if (c.levelerLong)
                y = longLevelSample (lanes[0], 0, y, probeA[0]);
            const double mm = mid ? y : dm, ss = mid ? ds : y;
            wet[0] = mm + ss;
            wet[1] = mm - ss;
            probeA[1] = probeA[0];
        }
        else
        {
            for (int ch = 0; ch < (twins ? 1 : nc); ++ch)
            {
                wet[ch] = processLane (lanes[(std::size_t) ch], laneInput[ch], dryLane[ch], probeA[ch], probeB[ch]);
                if (c.levelerLong)
                    wet[ch] = longLevelSample (lanes[(std::size_t) ch], ch, wet[ch], probeA[ch]);
            }
            if (twins)
            {
                wet[1] = wet[0];
                probeA[1] = probeA[0];
                probeB[1] = probeB[0];
            }
        }

        // Auto gain (gain-matched A/B): long-term level match of the processed output.
        if (c.p.autoGain)
        {
            double eDry = 0.0, eWet = 0.0;
            for (int ch = 0; ch < nc; ++ch)
            {
                const double mixed = dry[ch] + c.mix * (wet[ch] - dry[ch]);
                eDry += dry[ch] * dry[ch];
                eWet += mixed * mixed;
            }
            if (eDry > 1.0e-8)
            {
                pDry = eDry + aLoud * (pDry - eDry);
                pOut = eWet + aLoud * (pOut - eWet);
                const double target = std::clamp (10.0 * std::log10 ((pDry + 1.0e-20) / (pOut + 1.0e-20)), 0.0, 6.0);
                autoGainDb = target + aAutoGain * (autoGainDb - target);
            }
        }
        const double makeup = c.p.autoGain ? dbToAmplitude (autoGainDb) : 1.0;

        for (int ch = 0; ch < nc; ++ch)
        {
            double o = 0.0;
            switch (c.p.listen)
            {
                case ListenMode::Output: o = (dry[ch] + c.mix * (wet[ch] - dry[ch])) * makeup * c.outputGain; break;
                case ListenMode::Input: o = dry[ch]; break;
                case ListenMode::Removed: o = dry[ch] - wet[ch]; break;
                case ListenMode::Preserved:
                case ListenMode::SibilanceOnly:
                case ListenMode::Residual: o = probeA[ch]; break;
                case ListenMode::Detection:
                    o = analyses[(std::size_t) std::min (ch, numAnalyses - 1)].detectorDelay.read (c.latency + c.levelerDelay);
                    break;
            }
            out[ch] = o;
        }

        // Declick of topology / latency changes: fade out, switch, wait for the new path, fade in.
        if (switching || switchGain < 1.0)
        {
            switchGain += switchStep;
            if (switching && switchGain <= 0.0)
            {
                switchGain = 0.0;
                applyConfig (switchTarget);
                for (auto& l : lanes)
                {
                    for (auto* s : { &l.shapeS, &l.shapeSh, &l.shapeStage2, &l.shapeBroadband, &l.shapeReqS, &l.shapeReqSh })
                        s->reset();
                    l.anticipation.reset();
                    l.stftHq.reset();
                    l.stftUltra.reset();
                    l.levelShaper.reset();
                }
                switching = false;
                refreshLocals();
                const int wait = config.latency + (config.spectral ? config.fftSize : 0);
                switchStep = 1.0 / (0.005 * fs);
                switchGain = -(double) wait * switchStep; // stays silent while the new path fills
            }
            else if (! switching && switchGain >= 1.0)
            {
                switchGain = 1.0;
                switchStep = 0.0;
            }
            const double g = clamp01 (switchGain);
            for (int ch = 0; ch < nc; ++ch)
                out[ch] *= g;
        }

        for (int ch = 0; ch < nc; ++ch)
        {
            io[ch][i] = (float) out[ch];
            sumIn += dry[ch] * dry[ch];
            sumOut += out[ch] * out[ch];
            const double removed = dry[ch] - wet[ch];
            sumRemoved += removed * removed;
            peakIn = std::max (peakIn, std::abs (dry[ch]));
            peakOut = std::max (peakOut, std::abs (out[ch]));
        }
        if (nc == 2)
        {
            corrXY = out[0] * out[1] + aCoherence * (corrXY - out[0] * out[1]);
            corrXX = out[0] * out[0] + aCoherence * (corrXX - out[0] * out[0]);
            corrYY = out[1] * out[1] + aCoherence * (corrYY - out[1] * out[1]);
        }

        const Lane& l0 = lanes[0];
        m.grSDb = std::max (m.grSDb, (float) l0.grS);
        m.grShDb = std::max (m.grShDb, (float) l0.grSh);
        m.grStage2Db = std::max (m.grStage2Db, (float) l0.grStage2);
        m.grBroadbandDb = std::max (m.grBroadbandDb, (float) l0.grBroadband);
        if (l0.grLevel != 0.0 && std::abs (l0.grLevel) > std::abs (m.levelerGainDb))
            m.levelerGainDb = (float) l0.grLevel;
        if (whistleRuns (l0))
            for (std::size_t k = 0; k < m.whistleDb.size(); ++k)
                if ((float) l0.notchNow[k].depthDb > m.whistleDb[k])
                {
                    m.whistleDb[k] = (float) l0.notchNow[k].depthDb;
                    m.whistleHz[k] = (float) l0.notchNow[k].hz;
                }
        writeTelemetry (dry[0], out[0]);
    }

    // Block meters.
    const Analysis& a0 = analyses[0];
    const SibilanceFeatures& f = a0.features.current();
    const int late = (c.latency + c.levelerDelay - c.aligned) / a0.features.controlInterval();
    const Heard& h = heard[(std::size_t) ((heardAt - std::clamp (late, 0, kHeard - 1) + kHeard) % kHeard)];
    const ConsonantVector& cv = h.vector;
    const Lane& l0 = lanes[0];
    double total = std::max (m.grSDb, m.grShDb);
    if (c.processing == Processing::WideBand)
        total = m.grBroadbandDb;
    total += std::max (0.0f, m.levelerGainDb);
    m.levelerOn = c.leveler;
    m.whistleOn = c.whistle;
    if (c.leveler)
    {
        const SibilanceLeveler& s = a0.leveler;
        m.levelerTypicalDb = (float) s.typicalLevel();
        m.levelerLastLevelDb = (float) s.lastLevelDb();
        m.levelerLastGainDb = (float) s.lastGainDb();
        m.levelerEvents = s.finishedEvents();
        m.levelerHz = (float) l0.levelShelf.frequency();
    }
    m.grTotalDb = (float) std::min (total + m.grStage2Db, c.dynamics.maxReductionDb);
    m.sibilanceProbability = (float) h.sibilant;
    m.confidence = (float) h.confidence;
    m.eventActive = h.active;
    m.eventPhase = h.phase;
    m.eventPeakHz = (float) h.peakHz;
    m.cutHzS = (float) l0.cutS.centreHz();
    m.cutHzSh = (float) l0.cutSh.centreHz();
    m.splitHz = (float) splitHz;
    for (int k = 0; k < kNumEventClasses; ++k)
        m.classes[(std::size_t) k] = (float) h.classes[(std::size_t) k];
    m.cSib = (float) cv.sib;
    m.cFric = (float) cv.fric;
    m.cTrans = (float) cv.trans;
    m.cHarm = (float) cv.harm;
    m.cIntell = (float) std::min (a0.demands.guardS.intelligibility, a0.demands.guardSh.intelligibility);
    m.guardCost = (float) (a0.demands.guardS.cost + a0.demands.guardSh.cost);
    const double norm = 1.0 / (double) (numSamples * nc);
    m.inputRmsDb = (float) powerToDb (sumIn * norm);
    m.outputRmsDb = (float) powerToDb (sumOut * norm);
    m.removedRmsDb = (float) powerToDb (sumRemoved * norm);
    m.inputPeakDb = (float) amplitudeToDb (peakIn);
    m.outputPeakDb = (float) amplitudeToDb (peakOut);
    m.outputCorrelation = nc == 2 ? (float) (corrXY / std::sqrt (corrXX * corrYY + 1.0e-24)) : 1.0f;
    m.voiceDb = (float) f.voiceDb;
    m.centroidHz = (float) f.centroidHz;
    m.flatness = (float) f.flatness;
    m.contrastDb = (float) f.contrastDb;
    m.periodicity = (float) f.periodicity;
    m.zcrHz = (float) f.zcrHz;
    m.typicalSPeakHz = (float) typicalS;
    m.typicalShPeakHz = (float) typicalSh;
    m.typicalRelDb = (float) typicalRel;
    m.profileEvents = (float) profile.eventCount();
    m.learning = learning;
    m.learnProgress = learning ? (float) clamp01 (1.0 - learnRemaining / learnTotal) : (customValid ? 1.0f : 0.0f);
    m.processing = (int) c.processing;
    m.spectralActive = c.spectral;
    m.linearPhaseActive = c.linearPhase;
    m.spectralUnavailable = c.spectralUnavailable;
    m.autoGainDb = (float) (c.p.autoGain ? autoGainDb : 0.0);
    m.blockSamples = numSamples;
    blockMeters = m;
}

} // namespace zygote::dsp
