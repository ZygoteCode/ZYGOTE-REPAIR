#include "DSP/Engine/RepairEngine.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Engine/ModuleFactory.h"
#include "DSP/Neural/NeuralStage.h"

#include <chrono>

namespace zygote::repair
{
namespace
{
    using Clock = std::chrono::steady_clock;
    [[nodiscard]] double secondsSince (Clock::time_point t) noexcept { return std::chrono::duration<double> (Clock::now() - t).count(); }

    /** Parameters whose change alters the processing plan or a latency. */
    constexpr Param kStructural[] = {
        Param::Quality,        Param::SplitMode,   Param::SplitFrequency,   Param::CeilingOn,       Param::ClipShape,    Param::ClipMethod,   Param::ClipLookahead,
        Param::ClickMode,      Param::ClickSize,   Param::CrackleMode,      Param::PlosiveLookahead, Param::MouthSize,   Param::BreathMode,
        Param::BreathMinimum,  Param::EssMode,     Param::EssLookahead,     Param::EssAhead,        Param::PlosiveEngine, Param::WindEngine,
        Param::BleedModel,     Param::NoiseMode,   Param::ReverbEngine,     Param::Content,         Param::Networks,     Param::EssEngine,
    };
}

// ---- BandSplit ------------------------------------------------------------------------------------------

void BandSplit::prepare()
{
    coefficients.assign ((std::size_t) kMaxTaps, 0.0f);
    history.assign ((std::size_t) (2 * kMaxTaps), 0.0f);
    pos = 0;
}

void BandSplit::reset() noexcept
{
    std::fill (history.begin(), history.end(), 0.0f);
    pos = 0;
}

void BandSplit::configure (double hz, double fs) noexcept
{
    taps = std::clamp ((int) std::lround (3.2 * fs / std::max (hz, 20.0)) | 1, 63, kMaxTaps);
    const double centre = 0.5 * (taps - 1), cut = std::clamp (hz / fs, 1.0e-4, 0.49);
    double sum = 0.0;
    for (int i = 0; i < taps; ++i)
    {
        const double t = i - centre;
        const double sinc = std::abs (t) < 1.0e-9 ? 2.0 * cut : std::sin (kTwoPi * cut * t) / (kPi * t);
        const double w = 0.42 + 0.5 * std::cos (kPi * t / (centre + 1.0)) + 0.08 * std::cos (2.0 * kPi * t / (centre + 1.0));
        coefficients[(std::size_t) i] = (float) (sinc * w);
        sum += sinc * w;
    }
    for (int i = 0; i < taps; ++i)
        coefficients[(std::size_t) i] = (float) (coefficients[(std::size_t) i] / sum);
    reset();
}

void BandSplit::process (const float* x, float* low, float* high, int n) noexcept
{
    const int half = (taps - 1) / 2;
    for (int i = 0; i < n; ++i)
    {
        history[(std::size_t) pos] = history[(std::size_t) (pos + taps)] = x[i];
        pos = pos + 1 == taps ? 0 : pos + 1;
        const float* h = history.data() + pos;
        float s0 = 0.0f, s1 = 0.0f, s2 = 0.0f, s3 = 0.0f;
        int k = 0;
        for (; k + 4 <= taps; k += 4)
        {
            s0 += coefficients[(std::size_t) k] * h[k];
            s1 += coefficients[(std::size_t) k + 1] * h[k + 1];
            s2 += coefficients[(std::size_t) k + 2] * h[k + 2];
            s3 += coefficients[(std::size_t) k + 3] * h[k + 3];
        }
        for (; k < taps; ++k)
            s0 += coefficients[(std::size_t) k] * h[k];
        const float centre = h[half];
        low[i] = s0 + s1 + s2 + s3;
        high[i] = centre - low[i];
    }
}

// ---- Ceiling --------------------------------------------------------------------------------------------

void Ceiling::prepare (double fs)
{
    length = std::max (16, (int) std::lround (0.0015 * fs));
    gains.assign ((std::size_t) length, 1.0f);
    minima.assign ((std::size_t) length, 1.0f);
    for (auto& d : delay)
    {
        d.prepare (length + 8);
        d.setDelay (length);
    }
    release = onePoleCoefficient (0.06, fs);
    reset();
}

void Ceiling::reset() noexcept
{
    std::fill (gains.begin(), gains.end(), 1.0f);
    std::fill (minima.begin(), minima.end(), 1.0f);
    for (auto& d : delay)
        d.reset();
    envelope = 1.0;
    sum = length;
    pos = 0;
}

void Ceiling::process (float* const* x, int channels, int n, double ceilingDb) noexcept
{
    const float top = (float) dbToGain (ceilingDb);
    for (int i = 0; i < n; ++i)
    {
        float peak = 0.0f;
        for (int c = 0; c < channels; ++c)
            peak = std::max (peak, std::abs (x[c][i]));
        gains[(std::size_t) pos] = peak > top ? top / peak : 1.0f;
        float lowest = 1.0f;
        for (const float g : gains)
            lowest = std::min (lowest, g);
        envelope = lowest < envelope ? lowest : lowest + release * (envelope - lowest);
        // The moving average reaches the needed gain exactly when the peak leaves the delay line.
        sum += envelope - minima[(std::size_t) pos];
        minima[(std::size_t) pos] = (float) envelope;
        pos = pos + 1 == length ? 0 : pos + 1;
        const float g = (float) std::min (1.0, sum / length);
        for (int c = 0; c < channels; ++c)
        {
            float y = 0.0f;
            delay[(std::size_t) c].process (&x[c][i], &y, 1);
            x[c][i] = std::clamp (y * g, -top, top);
        }
    }
}

// ---- Engine ---------------------------------------------------------------------------------------------

struct RepairEngine::Slot
{
    std::array<SampleDelay, kMaxChannels> dry;
    SpectrumRing spectra; // input of a module that answers some frames late
    Smoothed mix, in, out, listen, active;
    int latency = 0;
};

RepairEngine::RepairEngine()
{
    for (int m = 0; m < kNumModules; ++m)
    {
        timeModules[(std::size_t) m] = createTimeModule ((ModuleId) m);
        spectralModules[(std::size_t) m] = createSpectralModule ((ModuleId) m);
        slots[(std::size_t) m] = std::make_unique<Slot>();
    }
}

RepairEngine::~RepairEngine() = default;

DeBleed& RepairEngine::debleed() noexcept { return static_cast<DeBleed&> (*spectralModules[(std::size_t) ModuleId::DeBleed]); }
DeNoise& RepairEngine::denoise() noexcept { return static_cast<DeNoise&> (*spectralModules[(std::size_t) ModuleId::DeNoise]); }

void RepairEngine::setNetworks (ModuleId m, const NetworkSet& set)
{
    networks[(std::size_t) m] = set;
    if (auto& t = timeModules[(std::size_t) m])
        t->setNetworks (set);
    if (auto& s = spectralModules[(std::size_t) m])
        s->setNetworks (set);
    built = false;
}

void RepairEngine::setNetwork (ModuleId m, std::shared_ptr<const NetworkModel> weights, int place)
{
    auto set = weights == nullptr ? NetworkSet {} : networks[(std::size_t) m];
    if (weights != nullptr)
        set[(std::size_t) (place < 0 ? weights->quality() : place)] = std::move (weights);
    setNetworks (m, set);
}

bool RepairEngine::hasNetwork (ModuleId m) const noexcept
{
    const auto& s = spectralModules[(std::size_t) m];
    const auto& t = timeModules[(std::size_t) m];
    const auto q = (Quality) params.choice (Param::Quality);
    const bool music = params.choice (Param::Content) != 0;
    return (s != nullptr && s->hasNetwork (q, music)) || (t != nullptr && t->hasNetwork (q, music));
}

float RepairEngine::voicePresence (ModuleId m) const noexcept
{
    const auto& s = spectralModules[(std::size_t) m];
    return s != nullptr ? s->voicePresence() : -1.0f;
}

bool RepairEngine::worksWithNetwork (ModuleId m) const noexcept { return usesNetwork (m, params) && hasNetwork (m); }

bool RepairEngine::worksOnSpectra (ModuleId m) const noexcept { return usesSpectrum (m, params); }

bool RepairEngine::isStructural (Param p) noexcept
{
    for (const auto s : kStructural)
        if (s == p)
            return true;
    for (int m = 0; m < kNumModules; ++m)
        for (const auto c : { Common::On, Common::Lane, Common::Order })
            if (commonParam ((ModuleId) m, c) == p)
                return true;
    return false;
}

SpectralLayout RepairEngine::layoutFor (Quality q, bool classic) const noexcept
{
    const int base = transformSize (fs, classic);
    SpectralLayout l;
    l.sampleRate = fs;
    l.quality = l.wanted = q;
    l.size = q == Quality::Studio ? 2 * base : base;
    l.hop = q == Quality::Live ? base / 16 : base / 4;
    l.latency = q == Quality::Live ? base / 4 : l.size;
    l.bins = l.size / 2 + 1;
    return l;
}

void RepairEngine::prepare (double sampleRate, int maxBlockIn)
{
    fs = sampleRate;
    maxBlock = std::max (1, maxBlockIn);
    analyzer.prepare (fs);
    log.reset();

    int maxSize = 0;
    for (int i = 0; i < 6; ++i)
    {
        const int q = i % 3;
        const auto l = layoutFor ((Quality) q, i >= 3);
        windows[(std::size_t) i].design (l.size, l.hop, q == 0 ? l.latency / 2 : 0);
        ffts[(std::size_t) i].prepare (l.size);
        maxSize = std::max (maxSize, l.size);
    }
    const int bins = maxSize / 2 + 1;
    for (auto& b : banks)
    {
        b.prepare (maxSize, 4, 2);
        b.configure (windows[1], ffts[1]);
    }
    const int maxLatency = (int) (0.75 * fs) + 8192;
    for (auto& b : sideDelay)
        for (auto& d : b)
            d.prepare (maxLatency);
    for (int c = 0; c < kMaxChannels; ++c)
    {
        copyRe[(std::size_t) c].assign ((std::size_t) bins, 0.0f);
        copyIm[(std::size_t) c].assign ((std::size_t) bins, 0.0f);
        split[(std::size_t) c].prepare();
        splitDry[(std::size_t) c].prepare (maxLatency);
        for (auto& lane : laneDelay)
            lane[(std::size_t) c].prepare (maxLatency);
        dry[(std::size_t) c].prepare (maxLatency);
        offsetDelay[(std::size_t) c].prepare (maxLatency);
        for (auto* v : { &rawBuffer, &dryBuffer, &wetBuffer, &sideBuffer, &detectorBuffer, &offsetBuffer, &splitDryBuffer, &moduleDry })
            (*v)[(std::size_t) c].assign ((std::size_t) kChunk, 0.0f);
    }
    for (auto& ring : referenceRing)
        ring.prepare (bins, 5 * NetworkModel::kMaxDelay + 1);
    for (auto* set : { &listenRe, &listenIm, &turnedRe, &turnedIm })
        for (auto& v : *set)
            v.assign ((std::size_t) bins, 0.0f);
    curveIn.assign ((std::size_t) bins, 0.0f);
    curveOut.assign ((std::size_t) bins, 0.0f);
    for (auto& v : laneBuffer)
        v.assign ((std::size_t) kChunk, 0.0f);
    ceiling.prepare (fs);
    for (auto& o : offset)
        o.prepare (fs);
    for (int m = 0; m < kNumModules; ++m)
    {
        if (auto& t = timeModules[(std::size_t) m])
            t->prepare (fs, kChunk);
        if (auto& s = spectralModules[(std::size_t) m])
            s->prepare (fs, bins);
        auto& slot = *slots[(std::size_t) m];
        for (auto& d : slot.dry)
            d.prepare ((int) (0.25 * fs) + 4096);
        slot.spectra.prepare (bins, spectralModules[(std::size_t) m] != nullptr ? NetworkModel::kMaxDelay + 1 : 1);
        for (auto* s : { &slot.mix, &slot.in, &slot.out, &slot.listen, &slot.active })
            s->prepare (0.008, fs);
    }
    for (auto* s : { &inGain, &outGain, &mix, &bypassFade, &deltaFade })
        s->prepare (0.01, fs);
    built = false;
    applyNow();
    reset();
}

void RepairEngine::reset() noexcept
{
    analyzer.reset();
    clock = 0;
    for (auto& o : offset)
        o.reset();
    offsetBack = 1.0f;
    for (int m = 0; m < kNumModules; ++m)
    {
        if (auto& t = timeModules[(std::size_t) m])
            t->reset();
        if (auto& s = spectralModules[(std::size_t) m])
            s->reset();
        for (auto& d : slots[(std::size_t) m]->dry)
            d.reset();
    }
    for (auto& b : banks)
        b.reset();
    for (auto& b : sideDelay)
        for (auto& d : b)
            d.reset();
    for (int c = 0; c < kMaxChannels; ++c)
    {
        split[(std::size_t) c].reset();
        splitDry[(std::size_t) c].reset();
        dry[(std::size_t) c].reset();
        offsetDelay[(std::size_t) c].reset();
        for (auto& lane : laneDelay)
            lane[(std::size_t) c].reset();
    }
    std::fill (curveIn.begin(), curveIn.end(), 0.0f);
    std::fill (curveOut.begin(), curveOut.end(), 0.0f);
    heldPeak = 0.0f;
    ceiling.reset();
    transition = Transition::None;
    wetAmount = 1.0;
    transitionCount = 0;
    latencyFade = 1 << 20;
    matchDry = matchWet = matchPeak = 0.0;
    matchGain = 1.0;
    levelIn = levelOut = peakIn = peakOut = 0.0;
    curveTime = 0;
    loadSeconds.fill (0.0);
    listening = false;
}

void RepairEngine::applyNow() noexcept
{
    params = pending;
    buildPlan();
    configureModules();
    built = true;
    oldLatency = plan.latency;
    latencyFade = 1 << 20;
    transition = Transition::None;
    wetAmount = 1.0;
    for (int m = 0; m < kNumModules; ++m)
    {
        auto& s = *slots[(std::size_t) m];
        const auto id = (ModuleId) m;
        s.mix.snap (params.unit (commonParam (id, Common::Mix)));
        s.in.snap (dbToGain (params.get (commonParam (id, Common::In))));
        s.out.snap (dbToGain (params.get (commonParam (id, Common::Out))));
        s.listen.snap (params.choice (commonParam (id, Common::Listen)) > 0 ? 1.0 : 0.0);
        s.active.snap (params.on (commonParam (id, Common::Bypass)) ? 0.0 : 1.0);
    }
    inGain.snap (dbToGain (params.get (Param::InputGain)));
    outGain.snap (dbToGain (params.get (Param::OutputGain)));
    mix.snap (params.unit (Param::GlobalMix));
    bypassFade.snap (params.on (Param::Bypass) ? 1.0 : 0.0);
    deltaFade.snap (params.on (Param::Delta) ? 1.0 : 0.0);
}

/** Splits an ordered module list into stages: neighbouring spectral modules share one transform. */
void RepairEngine::buildChain (Chain& chain, const ModuleId* list, int count, int upstream, int& bank) noexcept
{
    chain.count = 0;
    chain.latency = 0;
    const auto quality = (Quality) params.choice (Param::Quality);
    const bool music = params.choice (Param::Content) != 0;
    for (int i = 0; i < count;)
    {
        auto& s = chain.stages[(std::size_t) chain.count++];
        s = Stage {};
        s.spectral = worksOnSpectra (list[i]);
        s.upstream = upstream + chain.latency;
        if (s.spectral)
        {
            bool network = false, listens = false;
            for (; i < count && worksOnSpectra (list[i]); ++i)
            {
                const bool mine = worksWithNetwork (list[i]);
                const auto& module = *spectralModules[(std::size_t) list[i]];
                s.lag[(std::size_t) s.count] = mine ? module.networkDelay (quality, music) : 0;
                s.modules[(std::size_t) s.count++] = list[i];
                network = network || mine;
                listens = listens || (mine && module.networkListens (quality, music));
            }
            // The networks know one resolution: Studio uses the window of Balanced when one of them is in the group.
            s.window = network && quality == Quality::Studio ? (int) Quality::Balanced : (int) quality;
            s.layout = layoutFor ((Quality) s.window);
            s.layout.wanted = quality;
            s.layout.music = music;
            s.listens = listens;
            s.bank = std::min (bank++, kMaxBanks - 1);
            s.latency = s.layout.latency;
            for (int j = 0; j < s.count; ++j)
                s.latency += s.lag[(std::size_t) j] * s.layout.hop;
        }
        else
        {
            const auto id = list[i++];
            s.count = 1;
            s.modules[0] = id;
            s.latency = timeModules[(std::size_t) id]->configure (params, quality, s.upstream - analyzer.delay());
        }
        chain.latency += s.latency;
    }
}

void RepairEngine::buildPlan() noexcept
{
    // Active modules in processing order (ties resolved by the default order).
    std::array<ModuleId, kNumModules> order {};
    int count = 0;
    for (int m = 0; m < kNumModules; ++m)
    {
        const auto id = (ModuleId) m;
        const bool available = worksOnSpectra (id) ? spectralModules[(std::size_t) m] != nullptr : timeModules[(std::size_t) m] != nullptr;
        if (available && params.on (commonParam (id, Common::On)))
            order[(std::size_t) count++] = id;
    }
    const auto position = [this] (ModuleId id) { return params.choice (commonParam (id, Common::Order)) * kNumModules + (int) id; };
    for (int i = 1; i < count; ++i)
        for (int j = i; j > 0 && position (order[(std::size_t) j]) < position (order[(std::size_t) (j - 1)]); --j)
            std::swap (order[(std::size_t) j], order[(std::size_t) (j - 1)]);

    std::array<ModuleId, kNumModules> before {}, a {}, b {}, after {};
    int nBefore = 0, nA = 0, nB = 0, nAfter = 0;
    for (int i = 0; i < count; ++i)
    {
        const auto id = order[(std::size_t) i];
        const auto lane = (Lane) params.choice (commonParam (id, Common::Lane));
        if (lane == Lane::A)
            a[(std::size_t) nA++] = id;
        else if (lane == Lane::B)
            b[(std::size_t) nB++] = id;
        else if (nA + nB == 0)
            before[(std::size_t) nBefore++] = id;
        else
            after[(std::size_t) nAfter++] = id;
    }
    int bank = 0;
    plan = Plan {};
    plan.parallel = nA + nB > 0;
    plan.split = (SplitKind) params.choice (Param::SplitMode);
    if (activeChannels < 2 && (plan.split == SplitKind::MidSide || plan.split == SplitKind::LeftRight))
        plan.split = SplitKind::Full;
    buildChain (plan.before, before.data(), nBefore, 0, bank);
    int latency = plan.before.latency;
    if (plan.parallel)
    {
        plan.splitUpstream = latency;
        if (plan.split == SplitKind::Bands)
        {
            for (auto& s : split)
                s.configure (params.get (Param::SplitFrequency), fs);
            plan.splitLatency = split[0].latency();
        }
        buildChain (plan.laneA, a.data(), nA, latency + plan.splitLatency, bank);
        buildChain (plan.laneB, b.data(), nB, latency + plan.splitLatency, bank);
        plan.laneLatency = std::max (plan.laneA.latency, plan.laneB.latency);
        for (int c = 0; c < kMaxChannels; ++c)
        {
            laneDelay[0][(std::size_t) c].setDelay (plan.laneLatency - plan.laneA.latency);
            laneDelay[1][(std::size_t) c].setDelay (plan.laneLatency - plan.laneB.latency);
            splitDry[(std::size_t) c].setDelay (plan.laneLatency);
        }
        latency += plan.splitLatency + plan.laneLatency;
    }
    buildChain (plan.after, after.data(), nAfter, latency, bank);
    latency += plan.after.latency;
    for (auto& d : offsetDelay)
        d.setDelay (latency);
    plan.ceiling = params.on (Param::CeilingOn);
    if (plan.ceiling)
        latency += ceiling.latency();
    plan.latency = latency;
    for (auto& d : dry)
        d.setDelay (latency);
}

void RepairEngine::configureModules() noexcept
{
    analyzer.setEarlier (params.version() < 3);
    tele.active.fill (false);
    for (auto* chain : { &plan.before, &plan.laneA, &plan.laneB, &plan.after })
        for (int i = 0; i < chain->count; ++i)
        {
            auto& s = chain->stages[(std::size_t) i];
            int thinking = 0;
            for (int j = 0; j < s.count; ++j)
            {
                const auto m = (std::size_t) s.modules[(std::size_t) j];
                auto& slot = *slots[m];
                slot.latency = s.latency;
                for (auto& d : slot.dry)
                {
                    d.reset();
                    d.setDelay (s.spectral ? 0 : s.latency);
                }
                if (s.spectral)
                {
                    auto own = s.layout;
                    own.turn = worksWithNetwork ((ModuleId) m) ? thinking++ % 2 : 0;
                    spectralModules[m]->configure (params, own);
                    slot.spectra.reset();
                }
                tele.active[m] = true;
                tele.spectral[m] = s.spectral;
                const bool live = (Quality) params.choice (Param::Quality) == Quality::Live && ((ModuleId) m == ModuleId::DeClip || (ModuleId) m == ModuleId::MouthDeClick);
                tele.alone[m] = ! usesNetwork ((ModuleId) m, params) || hasNetwork ((ModuleId) m) ? Alone::No : (params.choice (Param::Content) != 0 ? Alone::OtherContent : (live ? Alone::LiveQuality : Alone::NoModel));
                tele.moduleLatency[m] = s.spectral ? (j == 0 ? s.layout.latency : 0) + s.lag[(std::size_t) j] * s.layout.hop : s.latency;
                tele.upstream[m] = s.upstream;
            }
            if (s.spectral)
            {
                banks[(std::size_t) s.bank].configure (windows[windowOf (s.window)], ffts[windowOf (s.window)]);
                referenceRing[(std::size_t) s.bank].reset();
                listenPhase[(std::size_t) s.bank] = 0;
                for (auto& d : sideDelay[(std::size_t) s.bank])
                    d.setDelay (s.upstream);
            }
        }
    ceiling.reset();
    std::fill (curveIn.begin(), curveIn.end(), 0.0f);
    std::fill (curveOut.begin(), curveOut.end(), 0.0f);
    tele.latency = plan.latency;
}

void RepairEngine::process (float* const* io, int channels, const float* const* sidechain, int numSamples) noexcept
{
    channels = std::clamp (channels, 1, kMaxChannels);
    if (channels != activeChannels)
    {
        activeChannels = channels;
        built = false;
    }
    if (! built)
        applyNow();

    int done = 0;
    while (done < numSamples)
    {
        // Structural changes: fade to the aligned dry signal, rebuild, let the new chain fill, fade back.
        if (transition == Transition::None || transition == Transition::ToWet)
        {
            bool structural = false;
            for (int i = 0; i < kNumParams && ! structural; ++i)
                structural = pending.values[(std::size_t) i] != params.values[(std::size_t) i] && isStructural ((Param) i);
            if (structural)
            {
                transition = Transition::ToDry;
                // Continue from the current mix.
                transitionCount = (int) ((1.0 - wetAmount) * 0.006 * fs);
            }
            else
                params = pending;
        }
        const int n = std::min (numSamples - done, kChunk);
        std::array<float*, kMaxChannels> x { io[0] + done, channels > 1 ? io[1] + done : nullptr };
        std::array<const float*, kMaxChannels> side { nullptr, nullptr };
        if (sidechain != nullptr)
            for (int c = 0; c < kMaxChannels; ++c)
                side[(std::size_t) c] = sidechain[c] != nullptr ? sidechain[c] + done : nullptr;
        processChunk (x.data(), channels, side[0] != nullptr ? side.data() : nullptr, n);
        done += n;
    }
}

void RepairEngine::processChunk (float* const* io, int channels, const float* const* sidechain, int n) noexcept
{
    inGain.setTarget (dbToGain (params.get (Param::InputGain)));
    outGain.setTarget (dbToGain (params.get (Param::OutputGain)));
    mix.setTarget (params.unit (Param::GlobalMix));
    bypassFade.setTarget (params.on (Param::Bypass) ? 1.0 : 0.0);
    deltaFade.setTarget (params.on (Param::Delta) ? 1.0 : 0.0);

    // Input stage: raw delayed copy for bypass, gained copy for the chain.
    double energyIn = 0.0;
    float peak = 0.0f;
    int fadeAt = latencyFade;
    for (int c = 0; c < channels; ++c)
    {
        fadeAt = latencyFade;
        dry[(std::size_t) c].processCrossfade (io[c], rawBuffer[(std::size_t) c].data(), n, oldLatency, fadeAt, (int) (0.006 * fs));
    }
    latencyFade = fadeAt;
    const bool working = plan.before.count + plan.laneA.count + plan.laneB.count + plan.after.count > 0;
    for (int i = 0; i < n; ++i)
    {
        const float g = (float) inGain.next();
        for (int c = 0; c < channels; ++c)
        {
            const float v = offset[(std::size_t) c].process (std::isfinite (io[c][i]) ? io[c][i] * g : 0.0f, working);
            offsetBuffer[(std::size_t) c][(std::size_t) i] = offset[(std::size_t) c].current();
            wetBuffer[(std::size_t) c][(std::size_t) i] = v;
            if (! std::isfinite (rawBuffer[(std::size_t) c][(std::size_t) i]))
                rawBuffer[(std::size_t) c][(std::size_t) i] = 0.0f;
            dryBuffer[(std::size_t) c][(std::size_t) i] = rawBuffer[(std::size_t) c][(std::size_t) i] * g;
            energyIn += (double) v * v;
            peak = std::max (peak, std::abs (v));
        }
    }
    analyzer.process (wetBuffer[0].data(), channels > 1 ? wetBuffer[1].data() : nullptr, n);
    clock += n;

    std::array<float*, kMaxChannels> x { wetBuffer[0].data(), channels > 1 ? wetBuffer[1].data() : nullptr };
    listening = false;
    runChain (plan.before, x.data(), channels, n, sidechain);

    if (plan.parallel)
    {
        std::array<float*, kMaxChannels> a { laneBuffer[0].data(), laneBuffer[1].data() }, b { laneBuffer[2].data(), laneBuffer[3].data() };
        int laneChannels = channels;
        const bool sum = plan.split == SplitKind::Full && params.choice (Param::MergeMode) == 1;
        switch (plan.split)
        {
            case SplitKind::Full:
                for (int c = 0; c < channels; ++c)
                {
                    std::copy (x[(std::size_t) c], x[(std::size_t) c] + n, a[(std::size_t) c]);
                    std::copy (x[(std::size_t) c], x[(std::size_t) c] + n, b[(std::size_t) c]);
                    splitDry[(std::size_t) c].process (x[(std::size_t) c], splitDryBuffer[(std::size_t) c].data(), n);
                }
                break;
            case SplitKind::Bands:
                for (int c = 0; c < channels; ++c)
                    split[(std::size_t) c].process (x[(std::size_t) c], a[(std::size_t) c], b[(std::size_t) c], n);
                break;
            case SplitKind::MidSide:
                laneChannels = 1;
                for (int i = 0; i < n; ++i)
                {
                    a[0][i] = 0.5f * (x[0][i] + x[1][i]);
                    b[0][i] = 0.5f * (x[0][i] - x[1][i]);
                }
                break;
            case SplitKind::LeftRight:
                laneChannels = 1;
                std::copy (x[0], x[0] + n, a[0]);
                std::copy (x[1], x[1] + n, b[0]);
                break;
        }
        const bool before = listening;
        runChain (plan.laneA, a.data(), laneChannels, n, sidechain);
        const bool listenA = listening;
        listening = before;
        runChain (plan.laneB, b.data(), laneChannels, n, sidechain);
        const bool listenB = listening;
        for (int c = 0; c < laneChannels; ++c)
        {
            laneDelay[0][(std::size_t) c].process (a[(std::size_t) c], a[(std::size_t) c], n);
            laneDelay[1][(std::size_t) c].process (b[(std::size_t) c], b[(std::size_t) c], n);
        }
        // Listening inside one lane: only that lane is heard.
        const float ga = listenB && ! listenA ? 0.0f : 1.0f, gb = listenA && ! listenB ? 0.0f : 1.0f;
        listening = listenA || listenB;
        const float blend = (float) params.unit (Param::LaneBlend);
        switch (plan.split)
        {
            case SplitKind::Full:
                for (int c = 0; c < channels; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        const float va = a[(std::size_t) c][i] * ga, vb = b[(std::size_t) c][i] * gb;
                        x[(std::size_t) c][i] = listening ? va + vb : (sum ? va + vb - splitDryBuffer[(std::size_t) c][(std::size_t) i] : va + blend * (vb - va));
                    }
                break;
            case SplitKind::Bands:
                for (int c = 0; c < channels; ++c)
                    for (int i = 0; i < n; ++i)
                        x[(std::size_t) c][i] = a[(std::size_t) c][i] * ga + b[(std::size_t) c][i] * gb;
                break;
            case SplitKind::MidSide:
                for (int i = 0; i < n; ++i)
                {
                    const float m = a[0][i] * ga, s = b[0][i] * gb;
                    x[0][i] = m + s;
                    x[1][i] = m - s;
                }
                break;
            case SplitKind::LeftRight:
                for (int i = 0; i < n; ++i)
                {
                    x[0][i] = a[0][i] * ga;
                    x[1][i] = b[0][i] * gb;
                }
                break;
        }
    }
    runChain (plan.after, x.data(), channels, n, sidechain);
    std::array<double, kMaxChannels> gone {};
    {
        const float goal = params.on (Param::HumOn) || listening ? 0.0f : 1.0f, step = (float) (1.0 - std::exp (-1.0 / (0.05 * fs)));
        const float start = offsetBack;
        for (int c = 0; c < channels; ++c)
        {
            auto* o = offsetBuffer[(std::size_t) c].data();
            offsetDelay[(std::size_t) c].process (o, o, n);
            offsetBack = start;
            for (int i = 0; i < n; ++i)
            {
                offsetBack += step * (goal - offsetBack);
                x[(std::size_t) c][i] += o[i] * offsetBack;
            }
            gone[(std::size_t) c] = o[n - 1] * (1.0 - offsetBack);
        }
    }
    // A filter that runs away must never reach a loudspeaker: the original is heard at once, and the chain starts again. No sensible
    // setting amplifies as much as this.
    heldPeak = std::max (peak, heldPeak * (float) std::exp (-n / (2.0 * fs)));
    if (transition == Transition::None || transition == Transition::ToWet)
    {
        float worst = 0.0f;
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i)
                worst = std::max (worst, std::isfinite (x[(std::size_t) c][i]) ? std::abs (x[(std::size_t) c][i]) : 1.0e30f);
        if (worst > 16.0f && worst > 32.0f * heldPeak)
        {
            for (int c = 0; c < channels; ++c)
                std::copy (dryBuffer[(std::size_t) c].begin(), dryBuffer[(std::size_t) c].begin() + n, x[(std::size_t) c]);
            listening = false;
            wetAmount = 0.0;
            configureModules();
            transition = Transition::Warm;
            transitionCount = plan.latency + (int) (0.03 * fs);
            ++tele.restarts;
        }
    }
    if (plan.ceiling)
        ceiling.process (x.data(), channels, n, params.get (Param::Ceiling));

    // Gain match: the loud passages of the repaired signal are brought to the level of the input.
    {
        double d = 1.0e-12, w = 1.0e-12;
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i)
            {
                const double before = dryBuffer[(std::size_t) c][(std::size_t) i] - gone[(std::size_t) c];
                d += before * before;
                w += (double) x[(std::size_t) c][i] * x[(std::size_t) c][i];
            }
        const double seconds = n / fs;
        matchPeak = std::max (matchPeak * std::exp (-seconds / 4.0), w / n);
        if (w / n > 0.1 * matchPeak && w / n > 1.0e-7)
        {
            const double r = std::exp (-seconds / 1.2);
            matchDry = r * matchDry + (1.0 - r) * d / n;
            matchWet = r * matchWet + (1.0 - r) * w / n;
        }
        const double goal = params.on (Param::GainMatch) && ! listening && matchWet > 0.0 ? std::clamp (std::sqrt (matchDry / matchWet), 0.5, 2.0) : 1.0;
        const double r = std::exp (-seconds / 0.25);
        matchGain = r * matchGain + (1.0 - r) * goal;
    }

    // Output: transition, mix, delta, gain, bypass.
    const double fadeStep = 1.0 / (0.006 * fs), wetStep = 1.0 / (0.012 * fs);
    double energyOut = 0.0;
    float peakO = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        switch (transition)
        {
            case Transition::ToDry: wetAmount = std::max (0.0, wetAmount - fadeStep); break;
            case Transition::ToWet: wetAmount = std::min (1.0, wetAmount + wetStep); break;
            case Transition::None:
            case Transition::Warm: break;
        }
        const float w = (float) (mix.next() * wetAmount), g = (float) outGain.next(), b = (float) bypassFade.next(), dl = (float) deltaFade.next();
        const float m = (float) matchGain;
        for (int c = 0; c < channels; ++c)
        {
            const float d = dryBuffer[(std::size_t) c][(std::size_t) i];
            const float wet = x[(std::size_t) c][i];
            const float normal = listening ? d + (float) wetAmount * (wet - d) : d + w * (wet * m - d);
            const float removed = (float) wetAmount * (d - wet);
            const float y = (normal + dl * ((listening ? wet : removed) - normal)) * g;
            const float out = y + b * (rawBuffer[(std::size_t) c][(std::size_t) i] - y);
            io[c][i] = std::isfinite (out) ? out : 0.0f;
            energyOut += (double) out * out;
            peakO = std::max (peakO, std::abs (out));
        }
    }
    if (transition == Transition::ToDry && wetAmount <= 0.0)
    {
        oldLatency = plan.latency;
        params = pending;
        buildPlan();
        configureModules();
        latencyFade = 0;
        transition = Transition::Warm;
        transitionCount = plan.latency + (int) (0.03 * fs);
    }
    else if (transition == Transition::Warm)
    {
        transitionCount -= n;
        if (transitionCount <= 0)
            transition = Transition::ToWet;
    }
    else if (transition == Transition::ToWet && wetAmount >= 1.0)
        transition = Transition::None;

    // Meters.
    const double seconds = n / fs, r = std::exp (-seconds / 0.1), pr = std::exp (-seconds / 0.4);
    levelIn = r * levelIn + (1.0 - r) * energyIn / (n * channels);
    levelOut = r * levelOut + (1.0 - r) * energyOut / (n * channels);
    peakIn = std::max ((double) peak, peakIn * pr);
    peakOut = std::max ((double) peakO, peakOut * pr);
    const auto& v = analyzer.newest();
    tele.time = clock;
    tele.inputDb = (float) powerToDb (levelIn);
    tele.outputDb = (float) powerToDb (levelOut);
    tele.inputPeak = (float) peakIn;
    tele.outputPeak = (float) peakOut;
    tele.speechDb = v.speechLevelDb;
    tele.noiseDb = v.noiseDb;
    tele.snrDb = v.speechLevelDb - v.noiseDb;
    tele.voicing = v.voicing;
    tele.f0 = v.f0;
    tele.bandwidth = analyzer.bandwidth();
    tele.gainMatchDb = (float) gainToDb (matchGain);
    const double lr = std::exp (-seconds / 0.5);
    for (int m = 0; m < kNumModules; ++m)
    {
        const auto i = (std::size_t) m;
        const ModuleMeter* meter = nullptr;
        if (tele.active[i])
            meter = tele.spectral[i] ? &spectralModules[i]->meter : &timeModules[i]->meter;
        tele.reductionDb[i] = meter != nullptr ? meter->reductionDb.load (std::memory_order_relaxed) : 0.0f;
        tele.activity[i] = meter != nullptr ? meter->activity.load (std::memory_order_relaxed) : 0.0f;
        tele.value[i] = meter != nullptr ? meter->value.load (std::memory_order_relaxed) : 0.0f;
        tele.load[i] = (float) (lr * tele.load[i] + (1.0 - lr) * loadSeconds[i] / seconds);
        loadSeconds[i] = 0.0;
    }
}

void RepairEngine::runChain (Chain& chain, float* const* x, int channels, int n, const float* const* sidechain) noexcept
{
    for (int i = 0; i < chain.count; ++i)
    {
        auto& s = chain.stages[(std::size_t) i];
        if (s.spectral)
            runSpectral (s, x, channels, n, sidechain);
        else
            runTime (s, x, channels, n);
    }
}

namespace
{
    bool anySolo (const ParamSet& p) noexcept
    {
        for (int m = 0; m < kNumModules; ++m)
            if (p.on (commonParam ((ModuleId) m, Common::Solo)) && p.on (commonParam ((ModuleId) m, Common::On)))
                return true;
        return false;
    }
}

void RepairEngine::runTime (Stage& s, float* const* x, int channels, int n) noexcept
{
    const auto started = Clock::now();
    const auto id = s.modules[0];
    const auto m = (std::size_t) id;
    auto& slot = *slots[m];
    const auto channelMode = channels == 2 ? (ChannelMode) params.choice (commonParam (id, Common::Channels)) : ChannelMode::Linked;
    const auto listen = (Listen) params.choice (commonParam (id, Common::Listen));
    const bool soloed = ! anySolo (params) || params.on (commonParam (id, Common::Solo));
    slot.in.setTarget (dbToGain (params.get (commonParam (id, Common::In))));
    slot.out.setTarget (dbToGain (params.get (commonParam (id, Common::Out))));
    slot.mix.setTarget (params.unit (commonParam (id, Common::Mix)));
    slot.active.setTarget (! listening && soloed && ! params.on (commonParam (id, Common::Bypass)) ? 1.0 : 0.0);
    slot.listen.setTarget (listen != Listen::Off && ! listening ? 1.0 : 0.0);

    const bool encode = channelMode >= ChannelMode::MidSide;
    if (encode)
        for (int i = 0; i < n; ++i)
        {
            const float l = x[0][i], r = x[1][i];
            x[0][i] = 0.5f * (l + r);
            x[1][i] = 0.5f * (l - r);
        }
    const bool plainIn = slot.in.settled() && std::abs (slot.in.goal() - 1.0) < 1.0e-9;
    if (! plainIn)
        for (int i = 0; i < n; ++i)
        {
            const float g = (float) slot.in.next();
            for (int c = 0; c < channels; ++c)
                x[c][i] *= g;
        }
    for (int c = 0; c < channels; ++c)
        slot.dry[(std::size_t) c].process (x[c], moduleDry[(std::size_t) c].data(), n);

    ModuleContext context;
    context.sampleRate = fs;
    context.quality = (Quality) params.choice (Param::Quality);
    context.params = &params;
    context.voice = &analyzer;
    context.events = &log;
    context.inputTime = clock - n - s.upstream;
    context.linked = channelMode == ChannelMode::Linked;
    std::array<float*, kMaxChannels> in { x[0], channels > 1 ? x[1] : nullptr };
    int processed = channels, firstChannel = 0;
    if (channelMode == ChannelMode::MidOnly || channelMode == ChannelMode::SideOnly)
    {
        firstChannel = channelMode == ChannelMode::MidOnly ? 0 : 1;
        in[0] = x[firstChannel];
        processed = 1;
    }
    if (listen == Listen::Detector)
        for (int c = 0; c < processed; ++c)
        {
            context.detector[(std::size_t) c] = detectorBuffer[(std::size_t) c].data();
            std::fill (detectorBuffer[(std::size_t) c].begin(), detectorBuffer[(std::size_t) c].begin() + n, 0.0f);
        }
    timeModules[m]->process (in.data(), processed, n, context);
    if (processed < channels)
        std::copy (moduleDry[(std::size_t) (1 - firstChannel)].begin(), moduleDry[(std::size_t) (1 - firstChannel)].begin() + n, x[1 - firstChannel]);

    const bool simple = slot.mix.settled() && slot.active.settled() && slot.listen.settled() && slot.out.settled() && slot.mix.goal() >= 1.0
                        && slot.active.goal() >= 1.0 && slot.listen.goal() <= 0.0 && std::abs (slot.out.goal() - 1.0) < 1.0e-9;
    if (! simple)
        for (int i = 0; i < n; ++i)
        {
            const float active = (float) slot.active.next(), w = (float) slot.mix.next() * active, g = (float) slot.out.next(), l = (float) slot.listen.next();
            for (int c = 0; c < channels; ++c)
            {
                const float d = moduleDry[(std::size_t) c][(std::size_t) i], wet = x[c][i];
                float y = (d + w * (wet - d)) * (1.0f + active * (g - 1.0f));
                if (l > 0.0f)
                {
                    const bool inside = processed == channels || c == firstChannel;
                    const float other = listen == Listen::Detector ? (inside ? detectorBuffer[(std::size_t) (processed == channels ? c : 0)][(std::size_t) i] : 0.0f) : d - wet;
                    y += l * (other - y);
                }
                x[c][i] = y;
            }
        }
    if (encode)
        for (int i = 0; i < n; ++i)
        {
            const float mid = x[0][i], side = x[1][i];
            x[0][i] = mid + side;
            x[1][i] = mid - side;
        }
    if (listen != Listen::Off)
        listening = true;
    loadSeconds[m] += secondsSince (started);
}

void RepairEngine::runSpectral (Stage& s, float* const* x, int channels, int n, const float* const* sidechain) noexcept
{
    auto started = Clock::now();
    auto& bank = banks[(std::size_t) s.bank];
    const auto& layout = s.layout;
    bool needsSide = false;
    for (int j = 0; j < s.count; ++j)
        needsSide = needsSide || s.modules[(std::size_t) j] == ModuleId::DeBleed;
    const int model = params.choice (Param::BleedModel);
    if (needsSide && (model == 0 || model == 4))
        tele.alone[(std::size_t) ModuleId::DeBleed] = sidechain != nullptr ? Alone::No : Alone::NoReference;
    needsSide = needsSide && sidechain != nullptr && (model == 0 || model == 4);

    std::array<const float*, 4> in { x[0], channels > 1 ? x[1] : nullptr, nullptr, nullptr };
    if (needsSide)
        for (int c = 0; c < kMaxChannels; ++c)
        {
            const float* source = sidechain[c] != nullptr ? sidechain[c] : sidechain[0];
            sideDelay[(std::size_t) s.bank][(std::size_t) c].process (source, sideBuffer[(std::size_t) c].data(), n);
            in[(std::size_t) (2 + c)] = sideBuffer[(std::size_t) c].data();
        }
    std::array<float*, 2> out { x[0], channels > 1 ? x[1] : nullptr };

    ModuleContext context;
    context.sampleRate = fs;
    context.quality = layout.quality;
    context.params = &params;
    context.voice = &analyzer;
    context.events = &log;
    const std::int64_t first = clock - n - s.upstream;
    const bool solo = anySolo (params);
    const bool listeningBefore = listening;
    const int bins = layout.bins;
    double moduleSeconds = 0.0;

    bank.process (in.data(), out.data(), n, needsSide ? 4 : channels, channels, [&] (int consumed) {
        SpectralFrame frame;
        frame.context = &context;
        frame.time = first + consumed - layout.latency / 2;
        for (int c = 0; c < channels; ++c)
        {
            const auto i = (std::size_t) c;
            std::copy (bank.inRe[i].begin(), bank.inRe[i].begin() + bins, bank.outRe[i].begin());
            std::copy (bank.inIm[i].begin(), bank.inIm[i].begin() + bins, bank.outIm[i].begin());
        }
        const bool hear = s.listens && ++listenPhase[(std::size_t) s.bank] == 4;
        if (hear)
        {
            listenPhase[(std::size_t) s.bank] = 0;
            for (int c = 0; c < channels; ++c)
                bank.listen (windows[windowOf ((int) Quality::Balanced)].analysis, c, listenRe[(std::size_t) c].data(), listenIm[(std::size_t) c].data()); // of the same size
            if (channels == 2)
                for (int k = 0; k < bins; ++k)
                {
                    const auto i = (std::size_t) k;
                    turnedRe[0][i] = 0.5f * (listenRe[0][i] + listenRe[1][i]);
                    turnedIm[0][i] = 0.5f * (listenIm[0][i] + listenIm[1][i]);
                    turnedRe[1][i] = 0.5f * (listenRe[0][i] - listenRe[1][i]);
                    turnedIm[1][i] = 0.5f * (listenIm[0][i] - listenIm[1][i]);
                }
        }
        auto& reference = referenceRing[(std::size_t) s.bank];
        if (needsSide)
        {
            frame.hasReference = true;
            reference.advance();
            for (int c = 0; c < kMaxChannels; ++c)
            {
                std::copy (bank.inRe[(std::size_t) (2 + c)].begin(), bank.inRe[(std::size_t) (2 + c)].begin() + bins, reference.re (c));
                std::copy (bank.inIm[(std::size_t) (2 + c)].begin(), bank.inIm[(std::size_t) (2 + c)].begin() + bins, reference.im (c));
            }
        }
        int late = 0; // frames by which the signal lies behind the newest one
        bool stop = listeningBefore;
        for (int j = 0; j < s.count; ++j)
        {
            const auto t0 = Clock::now();
            const auto id = s.modules[(std::size_t) j];
            const auto m = (std::size_t) id;
            const auto mode = channels == 2 ? (ChannelMode) params.choice (commonParam (id, Common::Channels)) : ChannelMode::Linked;
            const auto listen = (Listen) params.choice (commonParam (id, Common::Listen));
            const bool active = ! stop && ! params.on (commonParam (id, Common::Bypass)) && (! solo || params.on (commonParam (id, Common::Solo)));
            const float w = active ? (float) params.unit (commonParam (id, Common::Mix)) : 0.0f;
            const float gi = (float) dbToGain (params.get (commonParam (id, Common::In)));
            const float go = (float) dbToGain (params.get (commonParam (id, Common::Out)));
            const bool encode = mode >= ChannelMode::MidSide;
            std::array<float*, kMaxChannels> re { bank.outRe[0].data(), bank.outRe[1].data() }, im { bank.outIm[0].data(), bank.outIm[1].data() };
            const auto rotate = [&] (float a) {
                for (auto* v : { &re, &im })
                    for (int k = 0; k < bins; ++k)
                    {
                        const float l = (*v)[0][k], r = (*v)[1][k];
                        (*v)[0][k] = a * (l + r);
                        (*v)[1][k] = a * (l - r);
                    }
            };
            if (encode)
                rotate (0.5f);
            for (int c = 0; c < channels; ++c)
            {
                if (gi != 1.0f)
                    for (int k = 0; k < bins; ++k)
                    {
                        re[(std::size_t) c][k] *= gi;
                        im[(std::size_t) c][k] *= gi;
                    }
                std::copy (re[(std::size_t) c], re[(std::size_t) c] + bins, copyRe[(std::size_t) c].begin());
                std::copy (im[(std::size_t) c], im[(std::size_t) c] + bins, copyIm[(std::size_t) c].begin());
            }
            frame.channels = channels;
            frame.re = re;
            frame.im = im;
            context.linked = mode == ChannelMode::Linked;
            if (hear)
                for (std::size_t c = 0; c < (std::size_t) channels; ++c)
                {
                    frame.listenRe[c] = (encode ? turnedRe : listenRe)[c].data();
                    frame.listenIm[c] = (encode ? turnedIm : listenIm)[c].data();
                }
            if (mode == ChannelMode::MidOnly || mode == ChannelMode::SideOnly)
            {
                const auto only = (std::size_t) (mode == ChannelMode::MidOnly ? 0 : 1);
                frame.channels = 1;
                frame.re[0] = re[only];
                frame.im[0] = im[only];
                frame.listenRe[0] = frame.listenRe[only];
                frame.listenIm[0] = frame.listenIm[only];
            }
            frame.wantDetector = listen == Listen::Detector;
            if (needsSide)
                for (int c = 0; c < kMaxChannels; ++c)
                {
                    frame.refRe[(std::size_t) c] = reference.re (c, late);
                    frame.refIm[(std::size_t) c] = reference.im (c, late);
                }
            // A module that answers late: what it is mixed and compared with has to wait as well.
            const int lag = s.lag[(std::size_t) j];
            auto& waiting = slots[m]->spectra;
            if (lag > 0)
            {
                waiting.advance();
                for (int c = 0; c < channels; ++c)
                {
                    std::copy (copyRe[(std::size_t) c].begin(), copyRe[(std::size_t) c].begin() + bins, waiting.re (c));
                    std::copy (copyIm[(std::size_t) c].begin(), copyIm[(std::size_t) c].begin() + bins, waiting.im (c));
                }
            }
            // What a network before this one had heard is on the scale of its own input, left and right.
            if (gi != 1.0f || encode)
                frame.beforeRe = frame.beforeIm = { nullptr, nullptr };
            // The module always runs, so its estimates stay current while it is bypassed.
            spectralModules[m]->processFrame (frame);
            late += lag;
            frame.time -= lag * layout.hop;
            for (int c = 0; c < channels; ++c)
            {
                float* yr = re[(std::size_t) c];
                float* yi = im[(std::size_t) c];
                const float* dr = lag > 0 ? waiting.re (c, lag) : copyRe[(std::size_t) c].data();
                const float* di = lag > 0 ? waiting.im (c, lag) : copyIm[(std::size_t) c].data();
                // A channel the module did not work on (Mid Only, Side Only) waits too.
                if (lag > 0 && frame.channels < channels && frame.re[0] != yr)
                {
                    std::copy (dr, dr + bins, yr);
                    std::copy (di, di + bins, yi);
                }
                if (listen == Listen::Removed && ! stop)
                    for (int k = 0; k < bins; ++k)
                    {
                        yr[k] = dr[k] - yr[k];
                        yi[k] = di[k] - yi[k];
                    }
                else if (listen == Listen::Detector && ! stop)
                    continue;
                else if (w < 1.0f || go != 1.0f)
                {
                    const float g = active ? go : 1.0f;
                    for (int k = 0; k < bins; ++k)
                    {
                        yr[k] = (dr[k] + w * (yr[k] - dr[k])) * g;
                        yi[k] = (di[k] + w * (yi[k] - di[k])) * g;
                    }
                }
            }
            // For the next network of the family, if this module gave its answer whole.
            const bool whole = w == 1.0f && gi == 1.0f && go == 1.0f && ! encode && listen == Listen::Off;
            for (int c = 0; c < kMaxChannels; ++c)
            {
                frame.beforeRe[(std::size_t) c] = whole && c < channels ? spectralModules[m]->heardRe (c) : nullptr;
                frame.beforeIm[(std::size_t) c] = whole && c < channels ? spectralModules[m]->heardIm (c) : nullptr;
            }
            if (encode)
                rotate (1.0f);
            if (listen != Listen::Off && ! stop)
            {
                stop = true;
                listening = true;
            }
            const double spent = secondsSince (t0);
            loadSeconds[m] += spent;
            moduleSeconds += spent;
        }
        // Smoothed input and output spectra of the group, for the attenuation curve.
        const float a = layout.coefficient (0.12);
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            float pi = 0.0f, po = 0.0f;
            for (int c = 0; c < channels; ++c)
            {
                pi += bank.inRe[(std::size_t) c][i] * bank.inRe[(std::size_t) c][i] + bank.inIm[(std::size_t) c][i] * bank.inIm[(std::size_t) c][i];
                po += bank.outRe[(std::size_t) c][i] * bank.outRe[(std::size_t) c][i] + bank.outIm[(std::size_t) c][i] * bank.outIm[(std::size_t) c][i];
            }
            curveIn[i] = a * curveIn[i] + (1.0f - a) * pi;
            curveOut[i] = a * curveOut[i] + (1.0f - a) * po;
        }
    });
    if (clock - curveTime > (std::int64_t) (fs / 30.0))
    {
        curveTime = clock;
        updateCurves (s);
    }
    // The transform itself is booked to the first module of the group.
    loadSeconds[(std::size_t) s.modules[0]] += std::max (0.0, secondsSince (started) - moduleSeconds);
}

void RepairEngine::updateCurves (const Stage& s) noexcept
{
    const auto layout = layoutFor ((Quality) params.choice (Param::Quality));
    bool hasNoise = false;
    for (int j = 0; j < s.count; ++j)
        hasNoise = hasNoise || s.modules[(std::size_t) j] == ModuleId::DeNoise;
    const auto& noise = denoise().noisePower();
    for (int i = 0; i < kCurvePoints; ++i)
    {
        const double lo = curveFrequency (i) * 0.979, hi = curveFrequency (i) * 1.022;
        const int a = std::clamp ((int) (lo / layout.binHz()), 1, layout.bins - 1);
        const int b = std::clamp ((int) std::ceil (hi / layout.binHz()), a + 1, layout.bins);
        double pi = 1.0e-20, po = 1.0e-20, pn = 0.0;
        for (int k = a; k < b; ++k)
        {
            pi += curveIn[(std::size_t) k];
            po += curveOut[(std::size_t) k];
            pn += noise[(std::size_t) k];
        }
        tele.gainCurve[(std::size_t) i] = (float) std::clamp (powerToDb (po) - powerToDb (pi), -60.0, 24.0);
        // Level of a sine that would give this bin power with the analysis window (4 / N |X|, Hann amplitude).
        tele.noiseCurve[(std::size_t) i] = hasNoise ? (float) (powerToDb (pn / (b - a)) + 9.0) : -140.0f;
    }
    tele.curvesValid = true;
}

} // namespace zygote::repair
