#include "DSP/Modules/DeReverb.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Tune.h"
#include "DSP/Spectral/Harmonics.h"
#include "DSP/Spectral/LsaGain.h"

namespace zygote::repair
{
namespace
{
    constexpr double kT60[DeReverb::kTimes] = { 0.12, 0.2, 0.32, 0.5, 0.8, 1.25, 2.0 };
    constexpr double kRatioDb[DeReverb::kRatios] = { 0.0, -3.0, -6.0, -9.0, -12.0, -16.0 };
    enum Mode
    {
        Voice = 0,
        Music,
        Room,
        Ambience,
        Hybrid,
        Extreme
    };
}

void DeReverb::prepare (double, int maxBinsIn)
{
    prepareNetwork (maxBinsIn, true);
    maxBins = maxBinsIn;
    for (auto* group : { &cameRe, &cameIm })
        for (auto& v : *group)
            v.assign ((std::size_t) maxBins * (NetworkModel::kMaxDelay + 1), 0.0f);
    const auto n = (std::size_t) maxBins;
    for (auto& c : state)
    {
        for (auto* v : { &c.average, &c.sum, &c.tail, &c.late, &c.clean, &c.gain })
            v->assign (n, 0.0f);
        c.history.assign (n * kMaxDelay, 0.0f);
    }
    for (auto* v : { &power, &harmonic, &work, &weight, &calm, &usual, &decayBin, &ratioBin, &delayedBin, &shape, &crossRe, &crossIm, &power0, &power1, &diffuse })
        v->assign (n, 0.0f);
    prefix.assign (n + 1, 0.0f);
    for (auto* set : { &estimateRe, &estimateIm })
        for (auto& v : *set)
            v.assign (n, 0.0f);
    map.prepare (maxBins);
    self.prepare (maxBins, 4 * (2 * FramePredictor::kMaxUnknowns + 16) + 1);
    (void) LsaTable::instance();
}

void DeReverb::configure (const ParamSet& p, const SpectralLayout& l) noexcept
{
    stage.configure (l);
    const bool changed = l.size != layout.size || l.hop != layout.hop || l.latency != layout.latency || bins != l.bins;
    layout = l;
    bins = l.bins;
    norm = 1.0 / ((double) l.size * l.size);
    spacing = std::max (1, (int) std::lround (0.0053333 / l.hopSeconds()));
    stepSeconds = spacing * l.hopSeconds();
    map.configure (l.binHz(), bins);

    const int mode = p.choice (Param::ReverbMode);
    configuredMode = mode;
    // Held notes follow from their past just as an echo does: the prediction would cancel them. A voice never stands still.
    // A held note follows from its past as much as an echo does: with music the prediction works only for a network that hears both and decides.
    linear = l.music ? stage.ready() && p.choice (Param::ReverbEngine) == 2 : mode != Music && mode != Ambience;
    FramePredictor::Settings s;
    s.spacing = spacing;
    // Networks since 0.3 want the voice dry, not with the first 50 ms of the room: for them the prediction begins as soon as two windows share no sample. (12 voices in
    // measured rooms: the error against the dry voice 4.6 dB below it instead of 3.5; one frame sooner the voice itself suffers.)
    s.delay = stage.generation() >= 3 && p.choice (Param::ReverbEngine) != 0 ? (int) ZR_TUNED (revDryDelay, 4.0) : (int) ZR_TUNED (revLinearDelay, 9.0);
    s.memory = ZR_TUNED (revMemory, 37.62);
    s.loading = ZR_TUNED (revLoad, 4.558e-05);
    s.growth = ZR_TUNED (revGrowth, 0.09913);
    s.dense = (int) ZR_TUNED (revDense, 5.0);
    s.chance = ZR_TUNED (revChance, 0.07193);
    s.unknowns = { (int) ZR_TUNED (revTaps, 24.0), (int) (ZR_TUNED (revTapsMid, 0.7082) * ZR_TUNED (revTaps, 24.0)), 6, 2 };
    if (mode == Extreme)
        s.unknowns = { 24, 16, 8, 2 };
    self.configure (l, s);

    for (int t = 0; t < kTimes; ++t)
        for (int r = 0; r < kRatios; ++r)
        {
            const auto i = (std::size_t) (t * kRatios + r);
            decay[i] = (float) std::pow (10.0, -6.0 * stepSeconds / kT60[t]);
            ratio[i] = (float) dbToPower (kRatioDb[r]);
            logDecayOf[i] = std::log2 (decay[i]);
            logRatioOf[i] = std::log2 (ratio[i]);
        }
    // Spread of the measured band power around its mean: many bins average it out.
    {
        const auto& c = BandMap::centres();
        for (int b = 0; b < kBands; ++b)
        {
            const double width = (c[(std::size_t) std::min (b + 1, kBands - 1)] - c[(std::size_t) std::max (b - 1, 0)]) * 0.5;
            spreadDb[(std::size_t) b] = (float) std::sqrt (5.6 * 5.6 / std::max (1.0, width / l.binHz() / 1.6) + 1.5 * 1.5);
        }
    }
    if (changed)
        reset();
}

void DeReverb::reset() noexcept
{
    stage.reset();
    beginning.reset();
    for (auto* group : { &cameRe, &cameIm })
        for (auto& v : *group)
            std::fill (v.begin(), v.end(), 0.0f);
    for (auto& c : state)
    {
        for (auto& b : c.energy)
            b.fill (0.0f);
        for (auto& b : c.score)
            b.fill (0.0f);
        c.evidence.fill (0.0f);
        for (auto& s : c.past)
            for (auto& b : s)
                b.fill (0.0f);
        for (auto& m : c.minima)
            m.fill (1.0e30f);
        c.lowest.fill (1.0e30f);
        c.slow.fill (0.0f);
        c.band.fill (0.0f);
        c.time.fill (0.5f);
        c.logDecay.fill ((float) (std::log2 (10.0) * -6.0 * stepSeconds / 0.5));
        c.logRatio.fill (-2.0f);
        for (auto* v : { &c.average, &c.sum, &c.tail, &c.late, &c.clean, &c.history })
            std::fill (v->begin(), v->end(), 0.0f);
        std::fill (c.gain.begin(), c.gain.end(), 1.0f);
    }
    for (auto* v : { &crossRe, &crossIm, &power0, &power1, &diffuse, &weight, &usual })
        std::fill (v->begin(), v->end(), 0.0f);
    self.reset();
    phase = step = steps = minimumCount = minimumAt = 0;
    midPower = sidePower = 0.0f;
    levels.fill ({});
    recent = {};
    reported = 0;
    heardLate = heardAll = 0.0;
}

/** One step of the bank of rooms on the band powers in c.band.

    Two posteriors use the same predictions. The one that controls the gain has constants chosen for the sound: it leans
    towards long decays, which a low weight of the late power makes up for. Its decay times are therefore no measurement. The
    second one has neutral constants and serves the reading alone. */
void DeReverb::listen (Channel& c) noexcept
{
    // Noise floor of the bands: smallest average over 43 ms within the last 2 s.
    for (int b = 0; b < kBands; ++b)
    {
        const auto i = (std::size_t) b;
        c.slow[i] += 0.12f * (c.band[i] - c.slow[i]);
        c.lowest[i] = std::min (c.lowest[i], steps < 12 ? 1.0e30f : c.slow[i]);
    }

    const float forget = (float) std::exp (-stepSeconds / ZR_TUNED (roomMemory, 5.068));
    const float only = (float) ZR_TUNED (roomOnly, 0.8841);          // share of moments without direct sound
    const float reach = 1.0f / (float) ZR_TUNED (roomExcess, 14.81); // direct sound lies this far above the tail, dB (mean)
    const auto& now = c.past[(std::size_t) ((step + kMaxDelay - (delay - 1)) % kMaxDelay)];
    for (int b = 0; b < kBands; ++b)
    {
        const auto i = (std::size_t) b;
        float floor = c.lowest[i];
        for (const auto& m : c.minima)
            floor = std::min (floor, m[i]);
        floor = (floor < 1.0e29f ? 1.4f * floor : 0.0f) + 1.0e-14f;
        const float inverse = 1.0f / spreadDb[i], peak = only * 0.39894f * inverse, level = fastPowerToDb (c.band[i] + 1.0e-16f);
        const float direct = (1.0f - only) * reach, none = fastLog2 (direct * 0.35f + 1.0e-4f);
        const double centre = BandMap::centres()[i];
        const bool read = centre > 300.0 && centre < 4000.0;
        const float kShare = (float) ZR_TUNED (readShare, 0.4), kReach = 1.0f / (float) ZR_TUNED (readReach, 15.0), kWeight = (float) ZR_TUNED (readWeight, 0.03);
        const float peakRead = kShare * 0.39894f * inverse, directRead = (1.0f - kShare) * kReach, noneRead = fastLog2 (directRead * 0.35f + 1.0e-4f);
        for (int j = 0; j < kRooms; ++j)
        {
            const auto r = (std::size_t) j;
            const float late = delayed[r] * now[i][r];
            float gained = 0.0f;
            if (late > 2.0f * floor)
            {
                const float e = level - fastPowerToDb (late + floor), z = e * inverse;
                const float density = peak * fastExp2 (-0.7213475f * z * z) + (e > 0.0f ? direct * fastExp2 (-1.442695f * e * reach) : 0.0f) + 1.0e-4f;
                gained = fastLog2 (density) - none;
                if (read)
                    c.evidence[r] += kWeight * (fastLog2 (peakRead * fastExp2 (-0.7213475f * z * z) + (e > 0.0f ? directRead * fastExp2 (-1.442695f * e * kReach) : 0.0f) + 1.0e-4f) - noneRead);
            }
            c.score[i][r] = forget * c.score[i][r] + gained;
            c.energy[i][r] = decay[r] * (c.energy[i][r] + ratio[r] * (c.band[i] - c.energy[i][r]));
        }
    }
    c.past[(std::size_t) step] = c.energy;
    const float fade = (float) std::exp (-stepSeconds / 8.0);
    for (auto& e : c.evidence)
        e *= fade;

    // Weights: neighbouring bands share their evidence, frames that overlap count a quarter.
    const float sharp = (float) ZR_TUNED (roomSharp, 0.1683), widen = (float) ZR_TUNED (roomWiden, 2.202);
    std::array<float, 9> kernel {};
    for (int d = 0; d < 9; ++d)
        kernel[(std::size_t) d] = std::exp (-0.5f * (float) ((d - 4) * (d - 4)) / (widen * widen));
    const float follow = layout.coefficient (0.1 / spacing);
    for (int b = 0; b < kBands; ++b)
    {
        std::array<float, (std::size_t) kRooms> w {};
        for (int d = -4; d <= 4; ++d)
        {
            const int n = std::clamp (b + d, 0, kBands - 1);
            const float g = kernel[(std::size_t) (d + 4)] * sharp;
            for (int j = 0; j < kRooms; ++j)
                w[(std::size_t) j] += g * c.score[(std::size_t) n][(std::size_t) j];
        }
        float top = -1.0e30f;
        for (int j = 0; j < kRooms; ++j)
        {
            w[(std::size_t) j] += prior[(std::size_t) j];
            top = std::max (top, w[(std::size_t) j]);
        }
        float sum = 0.0f, a = 0.0f, k = 0.0f;
        for (int j = 0; j < kRooms; ++j)
        {
            const float v = fastExp2 (std::max (w[(std::size_t) j] - top, -40.0f));
            sum += v;
            a += v * logDecayOf[(std::size_t) j];
            k += v * logRatioOf[(std::size_t) j];
        }
        c.logDecay[(std::size_t) b] = a / sum + follow * (c.logDecay[(std::size_t) b] - a / sum);
        c.logRatio[(std::size_t) b] = k / sum + follow * (c.logRatio[(std::size_t) b] - k / sum);
        c.time[(std::size_t) b] = (float) (-6.0 * stepSeconds * 3.3219281 / c.logDecay[(std::size_t) b]);
    }
}

/** Decay time for the display: mean over the rooms, weighted by the neutral posterior; seconds. */
float DeReverb::decayTime (const Channel& c) const noexcept
{
    std::array<double, (std::size_t) kRooms> w {};
    double top = -1.0e30, sum = 0.0, time = 0.0;
    for (int j = 0; j < kRooms; ++j)
    {
        const double t = std::log (kT60[j / kRatios] / 0.5) / 0.9, r = (kRatioDb[j % kRatios] - ZR_TUNED (readRatio, -6.0)) / 8.0;
        w[(std::size_t) j] = c.evidence[(std::size_t) j] - 0.7213475 * (t * t + r * r);
        top = std::max (top, w[(std::size_t) j]);
    }
    for (int j = 0; j < kRooms; ++j)
    {
        const double v = std::exp2 (w[(std::size_t) j] - top);
        sum += v;
        time += v * std::log (kT60[j / kRatios]);
    }
    return (float) std::exp (time / sum);
}

/** Late reverberation power per bin: the recursion of the weighted room, per bin. */
void DeReverb::predictLate (Channel& c) noexcept
{
    map.spread (c.logDecay.data(), decayBin.data());
    map.spread (c.logRatio.data(), ratioBin.data());
    float* now = c.history.data() + (std::ptrdiff_t) step * maxBins;
    const float* then = c.history.data() + (std::ptrdiff_t) ((step + kMaxDelay - (delay - 1)) % kMaxDelay) * maxBins;
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        const float a = fastExp2 (decayBin[i]), r = fastExp2 (ratioBin[i]);
        c.late[i] = fastExp2 (decayBin[i] * (float) (delay - 1)) * then[k];
        c.tail[i] = a * (c.tail[i] + r * (c.average[i] - c.tail[i]));
        now[k] = c.tail[i];
    }
}

void DeReverb::computeGain (Channel& c, const SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const auto& voice = frame.context->voice->at (frame.time);
    const auto& lsa = LsaTable::instance();
    const int mode = p.choice (Param::ReverbMode);
    const float amount = (float) p.unit (Param::ReverbAmount), direct = (float) p.unit (Param::ReverbDirect), artifact = (float) p.unit (Param::ReverbArtifact);
    const float focus = (float) p.unit (Param::ReverbVoice);
    float over = (float) ZR_TUNED (revOver, 0.3228) * (amount < 0.6f ? amount / 0.6f : 1.0f + 3.0f * (amount - 0.6f));
    float depth = (float) p.get (Param::ReverbTail);
    if (mode == Extreme)
    {
        over *= 1.6f;
        depth *= 1.5f;
    }
    else if (mode == Music)
        over *= 0.7f;
    depth *= std::min (1.0f, amount / 0.3f);
    const float floor = fastDbToGain (-depth);
    const float memory = (float) std::pow (ZR_TUNED (revPrior, 0.8557) + 0.05 * (artifact - 0.6), layout.hopSeconds() / 0.0053333);
    const float attack = layout.coefficient (ZR_TUNED (revAttack, 0.001744)), release = layout.coefficient (ZR_TUNED (revRelease, 0.02002) * (0.4 + artifact));
    const float onset = direct * std::clamp (voice.onset / 9.0f - 0.2f, 0.0f, 1.0f);
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        const float l = (c.late[i] * shape[i] + diffuse[i]) * over + 1.0e-18f;
        const float gamma = std::min (c.average[i] / l, 1.0e6f), instant = gamma > 1.0f ? gamma - 1.0f : 0.0f;
        const float xi = std::max (memory * c.clean[i] / l + (1.0f - memory) * instant, 0.003f), q = xi / (1.0f + xi);
        float g = std::max (std::min (q * lsa.factor (std::max (q * gamma, 1.0e-4f)), 1.0f), floor);
        work[i] = g;
    }
    // Smoothed over frequency; more where little direct sound is left.
    {
        const float side = (float) ZR_TUNED (revSmooth, 0.3233) * std::min (1.0f, artifact / 0.6f);
        prefix[0] = work[0];
        for (int k = 1; k + 1 < bins; ++k)
            prefix[(std::size_t) k] = side * (work[(std::size_t) k - 1] + work[(std::size_t) k + 1]) + (1.0f - 2.0f * side) * work[(std::size_t) k];
        prefix[(std::size_t) bins - 1] = work[(std::size_t) bins - 1];
    }
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        const float l = c.late[i] * shape[i] + diffuse[i] + 1.0e-18f;
        const float above = std::clamp ((c.average[i] / l - 2.0f) * 0.125f, 0.0f, 1.0f);
        float g = prefix[i];
        g += (1.0f - g) * std::max (above * std::max (focus * harmonic[i], (float) ZR_TUNED (revDirect, 0.07302) * direct), onset * above);
        const float s = g > c.gain[i] ? attack : release;
        c.gain[i] = g + s * (c.gain[i] - g);
        c.clean[i] = c.gain[i] * c.gain[i] * c.average[i];
    }
}

double DeReverb::spokenPower (const float* re, const float* im) const noexcept
{
    const int lo = std::max (1, (int) (200.0 / layout.binHz())), hi = std::min (bins, (int) (8000.0 / layout.binHz()) + 1);
    float s = 0.0f;
    for (int k = lo; k < hi; ++k)
        s += re[k] * re[k] + im[k] * im[k];
    return s;
}

std::array<double, kMaxChannels> DeReverb::spokenPower (const SpectralFrame& frame) const noexcept
{
    std::array<double, kMaxChannels> s {};
    for (int c = 0; c < frame.channels; ++c)
        s[(std::size_t) c] = spokenPower (frame.re[(std::size_t) c], frame.im[(std::size_t) c]);
    return s;
}

void DeReverb::keepLevel (SpectralFrame& frame, std::array<double, kMaxChannels> before) noexcept
{
    const auto& p = *frame.context->params;
    if (p.version() < 4 || ! p.on (Param::ReverbLevel))
    {
        for (auto& l : levels)
            l.makeup = 1.0;
        return;
    }
    if (frame.wantDetector)
        return; // what is heard there is what was taken out: it says nothing about the voice
    auto after = spokenPower (frame);
    const bool apart = frame.channels == 2 && (ChannelMode) p.choice (commonParam (ModuleId::DeReverb, Common::Channels)) == ChannelMode::DualMono;
    if (! apart)
    {
        before[0] += before[1];
        after[0] += after[1];
    }
    // Somebody who listens to the difference wants to hear the room. A voice that has become louder would be in it as well.
    const bool compared = p.on (Param::Delta) || (Listen) p.choice (commonParam (ModuleId::DeReverb, Common::Listen)) != Listen::Off;
    for (int d = 0; d < (apart ? 2 : 1); ++d)
    {
        auto& l = levels[(std::size_t) d];
        const double was = before[(std::size_t) d], is = after[(std::size_t) d];
        l.loudest = std::max (is, l.loudest * layout.coefficient (4.0));
        if (is > 0.01 * l.loudest && is * norm > 1.0e-10)
        {
            // A mean of everything at first, then of the last three seconds of speech.
            const double a = std::min ((double) layout.coefficient (3.0), 1.0 - 1.0 / (double) ++l.spoken);
            l.spoken = std::min (l.spoken, 1 << 20);
            l.in = was + a * (l.in - was);
            l.out = is + a * (l.out - is);
        }
        double goal = 1.0;
        if (l.spoken * layout.hopSeconds() > 0.1 && l.out > 0.0)
            goal = std::clamp (std::sqrt (l.in / l.out), 1.0, 2.8184); // 9 dB
        l.makeup = goal + layout.coefficient (0.4) * (l.makeup - goal);
        if (! compared)
            for (int c = d; c < (apart ? d + 1 : frame.channels); ++c)
                for (int k = 0; k < bins; ++k)
                {
                    frame.re[(std::size_t) c][k] *= (float) l.makeup;
                    frame.im[(std::size_t) c][k] *= (float) l.makeup;
                }
    }
}

void DeReverb::processFrame (SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const int engine = p.choice (Param::ReverbEngine);
    const double reduction = p.get (Param::ReverbTail) * std::min (1.0, p.unit (Param::ReverbAmount) / 0.3);
    const float remaining = remains (reduction, 40.0);
    if (ZR_TUNED (revLinearOnly, 0.0) > 0.5) // tuning builds: makes the recordings the network is trained on
        linearStage (frame);
    else if (engine == 0 || ! stage.ready())
    {
        const auto before = spokenPower (frame);
        repair (frame);
        keepLevel (frame, before);
    }
    else if (stage.hasAid())
        together (frame, reduction, engine == 2);
    else if (engine == 1 && networkAlone (layout))
    {
        answer (frame, bins, remaining);
        meter.value.store (0.0f, std::memory_order_relaxed); // a network has no decay time
    }
    else
        // First what follows from the past is taken out, with its phase; then the network cleans what no prediction reaches. The
        // statistical stage still runs, because the prediction needs its idea of the direct sound: with neutral settings.
        onTopOf (frame, bins, remaining, (float) (networkAlone (layout) ? ZR_TUNED (hyRoomLinear, 0.7) : ZR_TUNED (hyRoomLive, 1.0)), [this] (SpectralFrame& f) { linearStage (f); });
}

/** The linear prediction works first, on the newest frame; the network hears its result and the recording as it came, and takes from
    both. Without the prediction it hears the recording twice. */
void DeReverb::together (SpectralFrame& frame, double reductionDb, bool predict) noexcept
{
    constexpr int kFrames = NetworkModel::kMaxDelay + 1;
    const bool detector = frame.wantDetector;
    frame.wantDetector = false;
    cameAt = (cameAt + 1) % kFrames;
    const int lag = stage.lag();
    NeuralStage::Second came;
    std::array<const float*, kMaxChannels> re {}, im {};
    for (int c = 0; c < frame.channels; ++c)
    {
        const auto i = (std::size_t) c;
        float* r = cameRe[i].data() + (std::ptrdiff_t) cameAt * maxBins;
        float* q = cameIm[i].data() + (std::ptrdiff_t) cameAt * maxBins;
        std::copy (frame.re[i], frame.re[i] + bins, r);
        std::copy (frame.im[i], frame.im[i] + bins, q);
        came.re[i] = r;
        came.im[i] = q;
        re[i] = cameRe[i].data() + (std::ptrdiff_t) ((cameAt + kFrames - lag) % kFrames) * maxBins;
        im[i] = cameIm[i].data() + (std::ptrdiff_t) ((cameAt + kFrames - lag) % kFrames) * maxBins;
    }
    if (predict)
        linearStage (frame);
    else
        meter.value.store (0.0f, std::memory_order_relaxed); // a network has no decay time
    stage.process (frame, 0.0f, &came);
    frame.wantDetector = detector;
    const float limit = stage.generation() >= 3 ? remains (reductionDb, 40.0) : (float) dbToGain (-reductionDb), wet = 1.0f - limit;
    for (int c = 0; c < frame.channels; ++c)
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) c;
            frame.re[i][k] = limit * re[i][k] + wet * frame.re[i][k];
            frame.im[i][k] = limit * im[i][k] + wet * frame.im[i][k];
        }
    std::array<double, kMaxChannels> before {};
    for (int c = 0; c < frame.channels; ++c)
        before[(std::size_t) c] = spokenPower (re[(std::size_t) c], im[(std::size_t) c]);
    finish (frame, bins, re, im); // the meter shows what was taken out, whatever is given back
    keepLevel (frame, before);
}

/** What follows from the past, taken out with its phase, at neutral settings. */
void DeReverb::linearStage (SpectralFrame& f) noexcept
{
    auto context = *f.context;
    neutral = *context.params;
    for (int q = (int) Param::ReverbCharacter; q <= (int) Param::ReverbArtifact; ++q)
        neutral.set ((Param) q, paramInfo ((Param) q).defaultValue);
    neutral.set (Param::Content, 0.0); // the networks for music learnt from the prediction as it works on voices
    context.params = &neutral;
    const auto* before = f.context;
    f.context = &context;
    repair (f, true);
    f.context = before;
}

void DeReverb::repair (SpectralFrame& frame, bool predictedOnly) noexcept
{
    const auto& p = *frame.context->params;
    const auto& voice = frame.context->voice->at (frame.time);
    const int channels = frame.channels, mode = p.choice (Param::ReverbMode);
    const int detections = channels == 2 && ! frame.context->linked ? 2 : 1;
    const float n2 = (float) norm, amount = (float) p.unit (Param::ReverbAmount);

    // Settings of the block. A new mode needs other filters, not another plan: nothing is allocated here.
    if (mode != configuredMode)
        configure (p, layout);
    delay = std::clamp ((int) std::lround ((ZR_TUNED (revDelay, 0.06541) - 0.045 * (p.unit (Param::ReverbEarly) - 0.3)) / stepSeconds), 3, kMaxDelay - 1);
    {
        const bool automatic = p.on (Param::ReverbAuto);
        const double wanted = std::log (automatic ? ZR_TUNED (roomPriorTime, 0.8051) : p.get (Param::ReverbDecay)), width = automatic ? 0.9 : 0.12;
        for (int j = 0; j < kRooms; ++j)
        {
            const double t = (std::log (kT60[j / kRatios]) - wanted) / width, r = (kRatioDb[j % kRatios] - ZR_TUNED (roomPriorRatio, -15.43)) / 8.0;
            prior[(std::size_t) j] = (float) (-0.7213475 * (t * t + r * r));
            delayed[(std::size_t) j] = std::pow (decay[(std::size_t) j], (float) (delay - 1));
        }
        const float low = (float) p.unit (Param::ReverbLowShape), high = (float) p.unit (Param::ReverbHighShape), tilt = (float) (p.get (Param::ReverbCharacter) * 0.01);
        for (int k = 0; k < bins; ++k)
        {
            const float octave = fastLog2 (std::max (1.0f, (float) (k * layout.binHz())) / 1000.0f), t = std::clamp (0.5f + octave * 0.25f, 0.0f, 1.0f);
            shape[(std::size_t) k] = (low + t * (high - low)) * fastDbToPower (3.0f * tilt * std::clamp (octave, -3.0f, 3.0f));
        }
    }
    harmonicWeights (voice, layout, harmonic.data(), bins);

    // 1. What follows from the past.
    double before = 1.0e-20, after = 1.0e-20;
    for (int c = 0; c < channels; ++c)
        for (int k = 0; k < bins; ++k)
            before += (frame.re[(std::size_t) c][k] * frame.re[(std::size_t) c][k] + frame.im[(std::size_t) c][k] * frame.im[(std::size_t) c][k]) * n2;
    const float cancel = linear ? std::min (1.0f, amount / 0.4f) * (float) ZR_TUNED (revLinear, 1.0) : 0.0f;
    if (linear)
    {
        float* mr = self.inputRe (0);
        float* mi = self.inputIm (0);
        float* sr = self.inputRe (1);
        float* si = self.inputIm (1);
        const float* r0 = frame.re[0];
        const float* i0 = frame.im[0];
        const float* r1 = channels == 2 ? frame.re[1] : r0;
        const float* i1 = channels == 2 ? frame.im[1] : i0;
        if (channels == 2)
        {
            // A recording on one side of a stereo track is mono: middle and side would be the same signal twice.
            const float keep = layout.coefficient (0.3);
            for (int c = 0; c < 2; ++c)
            {
                float sum = 0.0f;
                for (int k = 1; k < bins; ++k)
                    sum += frame.re[(std::size_t) c][k] * frame.re[(std::size_t) c][k] + frame.im[(std::size_t) c][k] * frame.im[(std::size_t) c][k];
                recent[(std::size_t) c] = sum + keep * (recent[(std::size_t) c] - sum);
            }
            if (recent[1] < 1.0e-4f * recent[0])
            {
                r1 = r0;
                i1 = i0;
            }
            else if (recent[0] < 1.0e-4f * recent[1])
            {
                r0 = r1;
                i0 = i1;
            }
        }
        float mid = 0.0f, side = 0.0f;
        for (int k = 0; k < bins; ++k)
        {
            mr[k] = 0.5f * (r0[k] + r1[k]);
            mi[k] = 0.5f * (i0[k] + i1[k]);
            sr[k] = 0.5f * (r0[k] - r1[k]);
            si[k] = 0.5f * (i0[k] - i1[k]);
            mid += mr[k] * mr[k] + mi[k] * mi[k];
            side += sr[k] * sr[k] + si[k] * si[k];
        }
        if (p.version() >= 4 && beginning.push (4.0f * (mid + side) * n2))
            self.forget();
        midPower += mid;
        sidePower += side;
        if (self.inputs() == 1 && sidePower > 1.0e-3f * midPower && midPower > 0.0f)
            self.setInputs (2);
        for (int c = 0; c < channels; ++c)
            self.predict (c, estimateRe[(std::size_t) c].data(), estimateIm[(std::size_t) c].data());
        const float* re[kMaxChannels] = { frame.re[0], channels == 2 ? frame.re[1] : nullptr };
        const float* im[kMaxChannels] = { frame.im[0], channels == 2 ? frame.im[1] : nullptr };
        if (self.updates())
        {
            // The weight comes from the frame before. When a sound begins it is far too large: what arrives then is the direct
            // sound, and must not decide about the room.
            const float onset = (float) ZR_TUNED (revOnset, 0.01) * n2 / (float) channels;
            for (int k = 0; k < bins; ++k)
            {
                float now = 0.0f;
                for (int c = 0; c < channels; ++c)
                    now += re[c][k] * re[c][k] + im[c][k] * im[c][k];
                const float w = weight[(std::size_t) k];
                calm[(std::size_t) k] = w / (1.0f + w * onset * now);
            }
            self.update (re, im, channels, calm.data(), n2);
        }
        self.advance();
        if (cancel > 0.0f)
            for (int c = 0; c < channels; ++c)
            {
                float* yr = frame.re[(std::size_t) c];
                float* yi = frame.im[(std::size_t) c];
                for (int k = 0; k < bins; ++k)
                {
                    const float zr = yr[k] - cancel * estimateRe[(std::size_t) c][(std::size_t) k], zi = yi[k] - cancel * estimateIm[(std::size_t) c][(std::size_t) k];
                    // Reverberation adds energy: a subtraction that raises the power is a wrong guess.
                    if (zr * zr + zi * zi < yr[k] * yr[k] + yi[k] * yi[k])
                    {
                        yr[k] = zr;
                        yi[k] = zi;
                    }
                    else
                        estimateRe[(std::size_t) c][(std::size_t) k] = estimateIm[(std::size_t) c][(std::size_t) k] = 0.0f; // nor is it heard in the detector
                }
            }
    }

    // 2. Diffuse part: what the channels do not share.
    const float ambience = channels == 2 ? (mode == Ambience ? 1.0f : (mode == Hybrid || mode == Extreme ? 0.6f : (mode == Room ? 0.4f : (float) ZR_TUNED (revDiffuse, 0.0)))) : 0.0f;
    if (ambience > 0.0f)
    {
        const float m = layout.coefficient (0.05);
        const float* r0 = frame.re[0];
        const float* i0 = frame.im[0];
        const float* r1 = frame.re[1];
        const float* i1 = frame.im[1];
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            crossRe[i] = m * crossRe[i] + (1.0f - m) * (r0[k] * r1[k] + i0[k] * i1[k]) * n2;
            crossIm[i] = m * crossIm[i] + (1.0f - m) * (i0[k] * r1[k] - r0[k] * i1[k]) * n2;
            power0[i] = m * power0[i] + (1.0f - m) * (r0[k] * r0[k] + i0[k] * i0[k]) * n2;
            power1[i] = m * power1[i] + (1.0f - m) * (r1[k] * r1[k] + i1[k] * i1[k]) * n2;
            const float shared = (crossRe[i] * crossRe[i] + crossIm[i] * crossIm[i]) / (power0[i] * power1[i] + 1.0e-30f);
            diffuse[i] = ambience * std::clamp (1.0f - 1.1f * shared, 0.0f, 1.0f) * 0.5f * (power0[i] + power1[i]);
        }
    }
    else
        std::fill (diffuse.begin(), diffuse.begin() + bins, 0.0f);

    // 3. Bank of rooms and gain.
    const float fast = layout.coefficient (ZR_TUNED (revAverage, 0.00362));
    const bool stepNow = ++phase >= spacing;
    for (int d = 0; d < detections; ++d)
    {
        auto& c = state[(std::size_t) d];
        std::fill (power.begin(), power.begin() + bins, 0.0f);
        const int from = detections == 2 ? d : 0, to = detections == 2 ? d + 1 : channels;
        const float scale = n2 / (float) (to - from);
        for (int ch = from; ch < to; ++ch)
            for (int k = 0; k < bins; ++k)
                power[(std::size_t) k] += (frame.re[(std::size_t) ch][k] * frame.re[(std::size_t) ch][k] + frame.im[(std::size_t) ch][k] * frame.im[(std::size_t) ch][k]) * scale;
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            c.average[i] = power[i] + fast * (c.average[i] - power[i]);
        }
        if (stepNow)
        {
            map.gather (c.average.data(), c.band.data());
            listen (c);
            predictLate (c);
        }
        computeGain (c, frame);
    }
    if (stepNow)
    {
        phase = 0;
        step = (step + 1) % kMaxDelay;
        ++steps;
        if (++minimumCount >= (int) (0.25 / stepSeconds))
        {
            minimumCount = 0;
            for (int d = 0; d < detections; ++d)
            {
                auto& c = state[(std::size_t) d];
                c.minima[(std::size_t) minimumAt] = c.lowest;
                c.lowest = c.slow;
            }
            minimumAt = (minimumAt + 1) % kMinima;
        }
    }

    // 4. Output, and the weight of this frame for the prediction: inverse power of the direct sound that was kept.
    const float width = channels == 2 && mode != Music ? (float) p.unit (Param::ReverbWidth) : 1.0f;
    for (int ch = 0; ch < channels; ++ch)
    {
        const auto& c = state[(std::size_t) (detections == 2 ? ch : 0)];
        float* re = frame.re[(std::size_t) ch];
        float* im = frame.im[(std::size_t) ch];
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            const float g = c.gain[i];
            if (frame.wantDetector)
            {
                // The reverberation as the module sees it: the predicted part and the late share of the rest.
                const float share = std::min (1.0f, std::sqrt ((c.late[i] * shape[i] + diffuse[i]) / (c.average[i] + 1.0e-18f)));
                re[k] = re[k] * share + cancel * estimateRe[(std::size_t) ch][i];
                im[k] = im[k] * share + cancel * estimateIm[(std::size_t) ch][i];
                continue;
            }
            if (! predictedOnly)
            {
                re[k] *= g;
                im[k] *= g;
            }
            after += (re[k] * re[k] + im[k] * im[k]) * n2;
        }
    }
    if (width < 1.0f)
        for (int k = 0; k < bins; ++k)
        {
            const float a = 0.5f * (1.0f + width), b = 0.5f * (1.0f - width);
            for (auto* v : { &frame.re, &frame.im })
            {
                const float l = (*v)[0][k], r = (*v)[1][k];
                (*v)[0][k] = a * l + b * r;
                (*v)[1][k] = b * l + a * r;
            }
        }
    if (linear)
    {
        const auto& c0 = state[0];
        const auto& c1 = state[(std::size_t) (detections - 1)];
        const float slow = layout.coefficient (ZR_TUNED (revWeight, 0.001206));
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            work[i] = 0.5f * (c0.clean[i] + c1.clean[i]);
        }
        const float fall = layout.coefficient (ZR_TUNED (revUsual, 10.0)), least = fastDbToPower ((float) ZR_TUNED (revLeast, -25.0));
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            const float around = (work[(std::size_t) std::max (0, k - 1)] + work[i] + work[(std::size_t) std::min (bins - 1, k + 1)]) / 3.0f;
            // Never far below the usual level of the bin: after a digital silence a few faint frames would outweigh everything
            // that follows for half a minute.
            usual[i] = std::max (usual[i] * fall, c0.average[i]);
            const float now = around + 1.0e-3f * c0.average[i] + least * usual[i] + 1.0e-15f, old = weight[i] > 0.0f ? 1.0f / weight[i] : now;
            weight[i] = 1.0f / (now + slow * (old - now));
        }
    }

    const float reduction = (float) std::clamp (powerToDb (before / after), 0.0, 60.0);
    meter.reductionDb.store (reduction, std::memory_order_relaxed);
    float late = 1.0e-20f, whole = 1.0e-20f;
    for (int k = layout.bin (300.0); k < layout.bin (4000.0); ++k)
    {
        late += state[0].late[(std::size_t) k];
        whole += state[0].average[(std::size_t) k];
    }
    meter.value.store (decayTime (state[0]), std::memory_order_relaxed);
    meter.activity.store (std::clamp (late / whole, 0.0f, 1.0f), std::memory_order_relaxed);

    // One entry in the defect graph for every two seconds with audible reverberation.
    heardLate += late;
    heardAll += whole;
    if (reported == 0)
        reported = frame.time;
    if (frame.time - reported > (std::int64_t) (2.0 * layout.sampleRate))
    {
        const double share = powerToDb (heardLate / std::max (heardAll, 1.0e-20));
        if (share > -20.0 && heardAll > 1.0e-6)
        {
            DefectEvent e;
            e.type = DefectType::Reverb;
            e.start = reported;
            e.length = (std::int32_t) (frame.time - reported);
            e.severity = (float) clamp01 ((share + 20.0) / 17.0);
            e.confidence = 0.6f;
            e.lowHz = 100.0f;
            e.highHz = 8000.0f;
            e.channel = 3;
            e.repaired = amount > 0.0f;
            frame.context->events->add (e);
        }
        reported = frame.time;
        heardLate = heardAll = 0.0;
    }
}

} // namespace zygote::repair
