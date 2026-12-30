#include "DSP/Modules/DeBleed.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Tune.h"
#include "DSP/Spectral/Harmonics.h"
#include "DSP/Spectral/LsaGain.h"

#include <utility>

namespace zygote::repair
{
namespace
{
    enum Target
    {
        Voice = 0,
        Drums,
        Instrument
    };
}

void DeBleed::prepare (double, int maxBinsIn)
{
    prepareNetwork (maxBinsIn);
    maxBins = maxBinsIn;
    const auto n = (std::size_t) maxBins;
    for (auto* set : { &cameRe, &cameIm })
        for (auto& v : *set)
            v.assign (n * (std::size_t) (NetworkModel::kMaxDelay + 1), 0.0f);
    for (auto& c : state)
    {
        for (auto* v : { &c.bleedPower, &c.restPower, &c.tail, &c.ratioDb, &c.gain, &c.clean, &c.bleed })
            v->assign (n, 0.0f);
    }
    path.prepare (maxBins, 4 * FramePredictor::kMaxUnknowns + 1); // taps up to four frames apart
    for (auto* set : { &estimateRe, &estimateIm })
        for (auto& v : *set)
            v.assign (n, 0.0f);
    for (auto* v : { &outputWeight, &power, &harmonic, &work, &weight })
        v->assign (n, 0.0f);
    prefix.assign (n + 1, 0.0f);
    map.prepare (maxBins);
    (void) LsaTable::instance();
    learned = {};
    members = {};
}

void DeBleed::configure (const ParamSet& p, const SpectralLayout& l) noexcept
{
    stage.setWithoutReference (p.choice (Param::BleedModel) == 3);
    stage.configure (l);
    const bool changed = l.size != layout.size || l.hop != layout.hop || l.latency != layout.latency || bins != l.bins;
    layout = l;
    bins = l.bins;
    norm = 1.0 / ((double) l.size * l.size);
    map.configure (l.binHz(), bins);
    FramePredictor::Settings path_;
    path_.spacing = (int) std::lround (0.0053333 / l.hopSeconds()); // taps 5.3 ms apart in every layout: 128 ms of path
    // With as many frames as unknowns a path explains everything, the voice as well. 24 scenes: error -15.4 dB instead of -13.7, and where nothing leaks -53 instead of -34.
    path_.patience = p.version() >= 4 ? ZR_TUNED (bleedPatience, 0.5) : 0.0;
    path.configure (l, path_);
    if (changed)
        reset();
}

void DeBleed::reset() noexcept
{
    stage.reset();
    for (auto& c : state)
    {
        for (auto* v : { &c.bleedPower, &c.restPower, &c.tail, &c.clean, &c.bleed })
            std::fill (v->begin(), v->end(), 0.0f);
        std::fill (c.ratioDb.begin(), c.ratioDb.end(), -12.0f);
        std::fill (c.gain.begin(), c.gain.end(), 1.0f);
        c.usual.fill (-90.0f);
        c.envelope.fill (-120.0f);
        c.fit.fill (0.0f);
        c.presence = c.spoke = 0.0f;
        c.fresh = 1.0f;
        c.stay = 0;
        c.atom = 0;
    }
    path.reset();
    asCame.fill (0.0f);
    asLeft.fill (0.0f);
    leak.fill (0.0f);
    std::fill (outputWeight.begin(), outputWeight.end(), 0.0f);
    refDifference = refSum = 0.0f;
    edits.fill ({});
    still = 0;
    loudest = 0.0f;
    for (auto* set : { &cameRe, &cameIm })
        for (auto& v : *set)
            std::fill (v.begin(), v.end(), 0.0f);
    cameAt = 0;
}

/** Identifies the path, subtracts the estimated bleed, and leaves the power of the remaining bleed in c.bleed. */
void DeBleed::reference (SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const int channels = frame.channels;
    // The reference as mid and side, so that a mono side-chain needs one set of unknowns only.
    float* mr = path.inputRe (0);
    float* mi = path.inputIm (0);
    float* sr = path.inputRe (1);
    float* si = path.inputIm (1);
    float mid = 0.0f, side = 0.0f;
    for (int k = 0; k < bins; ++k)
    {
        const float lr = frame.refRe[0][k], li = frame.refIm[0][k], rr = frame.refRe[1][k], ri = frame.refIm[1][k];
        mr[k] = 0.5f * (lr + rr);
        mi[k] = 0.5f * (li + ri);
        sr[k] = 0.5f * (lr - rr);
        si[k] = 0.5f * (li - ri);
        mid += mr[k] * mr[k] + mi[k] * mi[k];
        side += sr[k] * sr[k] + si[k] * si[k];
    }
    refSum += mid;
    refDifference += side;
    if (path.inputs() == 1 && refDifference > 1.0e-4f * refSum && refSum > 0.0f)
        path.setInputs (2); // a real stereo side-chain: half of the taps for each

    const float phase = (float) p.unit (Param::BleedCoherence), amount = fastDbToGain ((float) p.get (Param::BleedAmount));
    const float subtract = phase * std::min (amount, 1.0f), hidden = (1.0f - subtract) * (1.0f - subtract);
    const float smooth = layout.coefficient (ZR_TUNED (bleedSmooth, 0.020)), decay = layout.coefficient (0.35 / 6.9), rise = (float) (layout.hopSeconds() * 24.0);
    const float quantile = (float) ZR_TUNED (bleedRestQuantile, 0.3);
    const float n2 = (float) norm, settle = layout.coefficient (0.030);
    std::array<float, kMaxChannels> heard {}, expected {};
    for (int c = 0; c < channels; ++c)
    {
        auto& er = estimateRe[(std::size_t) c];
        auto& ei = estimateIm[(std::size_t) c];
        path.predict (c, er.data(), ei.data());
        // What the microphone does not contain cannot be taken out of it: behind a gate or a cut the path still predicts the
        // bleed. Around every bin the prediction may hold at most twice the power that is there.
        float sound = 0.0f;
        float* here = work.data();
        float* there = weight.data(); // filled again below before it is used
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            here[k] = frame.re[(std::size_t) c][k] * frame.re[(std::size_t) c][k] + frame.im[(std::size_t) c][k] * frame.im[(std::size_t) c][k];
            there[k] = er[i] * er[i] + ei[i] * ei[i];
            sound += here[k];
            expected[(std::size_t) c] += there[k];
        }
        heard[(std::size_t) c] = sound;
        if (p.version() >= 4 && sound * n2 < 1.0e-13f) // in digital silence nothing is taken out, not even what a sum in single precision leaves of nothing
        {
            std::fill (er.begin(), er.end(), 0.0f);
            std::fill (ei.begin(), ei.end(), 0.0f);
            continue;
        }
        constexpr int kSide = 5;
        float a = 0.0f, b = 0.0f;
        for (int k = -kSide; k < bins; ++k)
        {
            if (k + kSide < bins)
            {
                a += here[k + kSide];
                b += there[k + kSide];
            }
            if (k - kSide - 1 >= 0)
            {
                a -= here[k - kSide - 1];
                b -= there[k - kSide - 1];
            }
            if (k < 0)
                continue;
            const float limit = std::sqrt (std::clamp (2.0f * std::max (a, 0.0f) / (std::max (b, 0.0f) + 1.0e-20f), 0.0f, 1.0f));
            er[(std::size_t) k] *= limit;
            ei[(std::size_t) k] *= limit;
        }
    }
    // An edit says nothing about the path. Where the recording was cut to silence, or a gate has closed before it came here, the other source goes on in the side-chain, and `nothing arrives` would be
    // learned: with the weight of a silent frame, which is that of all others together, for minutes. That is what happened until version 0.3. The faint noise of a silent track in front says the same.
    const float slowly = layout.coefficient (26.0); // 10 dB in a minute
    const int fade = (int) std::ceil (0.1 / layout.hopSeconds());
    std::array<bool, kMaxChannels> absent {};
    bool silent = false;
    if (p.version() >= 4)
    {
        bool begins = false;
        const std::array<bool, kMaxChannels> before { edits[0].begun, edits[1].begun };
        for (int c = 0; c < channels; ++c)
        {
            auto& e = edits[(std::size_t) c];
            const float level = 4.0f * heard[(std::size_t) c] * n2;
            // A channel that comes in later than the other one has a path nobody has heard yet, and its share of what is known would grow as slowly as everything is forgotten.
            const bool later = ! e.begun && level >= 1.0e-12f && channels == 2 && before[(std::size_t) (1 - c)];
            e.begun = e.begun || level >= 1.0e-12f;
            const bool here = e.beginning.push (level) || later;
            begins = begins || here;
            e.loudest = std::max (level, e.loudest * slowly);
            if (level < std::max (1.0e-12f, 1.0e-6f * e.loudest))
                e.cut = ++e.mute * layout.hopSeconds() > 0.3 ? fade : (layout.size + layout.hop - 1) / layout.hop; // the frames that still hold a part of it, and the fade behind an edit
            else
            {
                e.mute = 0;
                e.cut = here ? fade : std::max (0, e.cut - 1);
            }
            e.closed = heard[(std::size_t) c] < 0.01f * expected[(std::size_t) c] ? e.closed + 1 : 0;
            absent[(std::size_t) c] = e.cut > 0 || (e.closed > 0 && e.closed * layout.hopSeconds() < 20.0);
        }
        if (begins)
        {
            path.forget();
            std::fill (outputWeight.begin(), outputWeight.end(), 0.0f);
        }
        // A pause of the side-chain says nothing either: while its line only hisses, the path would be forgotten.
        const float given = mid + side;
        loudest = std::max (given, loudest * slowly);
        still = given <= 1.0e-5f * loudest ? still + 1 : 0;
        silent = still * layout.hopSeconds() > 0.13 || (absent[0] && (channels == 1 || absent[1]));
    }
    if (path.updates() && ! silent)
    {
        // Every frame counts with the inverse power of what the path does not explain: silence of the wanted source decides.
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            float rest = 0.0f, whole = 0.0f;
            for (int c = 0; c < channels; ++c)
            {
                const auto ci = (std::size_t) c;
                if (absent[ci])
                    continue;
                const float yr = frame.re[ci][k], yi = frame.im[ci][k], er = yr - estimateRe[ci][i], ei = yi - estimateIm[ci][i];
                rest += (er * er + ei * ei) * n2;
                whole += (yr * yr + yi * yi) * n2;
            }
            outputWeight[i] = rest + settle * (outputWeight[i] - rest);
            weight[i] = 1.0f / (outputWeight[i] + 1.0e-3f * whole + 1.0e-15f);
        }
        const float* re[kMaxChannels] = { frame.re[0], frame.re[1] };
        const float* im[kMaxChannels] = { frame.im[0], frame.im[1] };
        path.update (re, im, channels, weight.data(), n2, absent);
    }
    path.advance();

    for (int c = 0; c < channels; ++c)
    {
        auto& ch = state[(std::size_t) c];
        float* re = frame.re[(std::size_t) c];
        float* im = frame.im[(std::size_t) c];
        const float* eRe = estimateRe[(std::size_t) c].data();
        const float* eIm = estimateIm[(std::size_t) c].data();
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            const float br = eRe[k], bi = eIm[k], er = re[k] - br, ei = im[k] - bi;
            const float bp = (br * br + bi * bi) * n2, ep = (er * er + ei * ei) * n2;
            ch.bleedPower[i] = bp + smooth * (ch.bleedPower[i] - bp);
            ch.restPower[i] = ep + smooth * (ch.restPower[i] - ep);
            // What the subtraction leaves, relative to the estimate: a low quantile over time, because the wanted
            // source can only add to it.
            if (ch.bleedPower[i] > 1.0e-10f && ch.bleedPower[i] > 0.003f * ch.restPower[i])
            {
                const float z = fastPowerToDb (ch.restPower[i] / ch.bleedPower[i]);
                float& q = ch.ratioDb[i];
                q = std::clamp (q + (z < q ? -1.0f + quantile : quantile) * rise, -30.0f, 0.0f);
            }
            const float left = fastDbToPower (ch.ratioDb[i]) * ch.bleedPower[i];
            ch.tail[i] = std::max (ch.tail[i] * decay, left);
            ch.bleed[i] = amount * amount * (hidden * ch.bleedPower[i] + ch.tail[i]);
            re[k] = frame.wantDetector ? br : re[k] - subtract * br;
            im[k] = frame.wantDetector ? bi : im[k] - subtract * bi;
        }
    }
}

/** Collects the spectra of the bleed: a frame joins the nearest one or starts a new one. */
void DeBleed::learn (const float* band) noexcept
{
    float sum = 0.0f;
    for (int b = 0; b < kBands; ++b)
        sum += band[b];
    if (sum < 1.0e-9f)
        return;
    std::array<float, (std::size_t) kBands> x {};
    for (int b = 0; b < kBands; ++b)
        x[(std::size_t) b] = band[b] / sum;
    int best = -1;
    float nearest = 0.0f;
    for (int a = 0; a < learned.count; ++a)
    {
        float s = 0.0f; // Bhattacharyya coefficient: 1 for equal shapes
        for (int b = 0; b < kBands; ++b)
            s += std::sqrt (x[(std::size_t) b] * learned.atom[(std::size_t) a][(std::size_t) b]);
        if (s > nearest)
        {
            nearest = s;
            best = a;
        }
    }
    if ((best < 0 || nearest < (float) ZR_TUNED (bleedAtomDistance, 0.95)) && learned.count < kAtoms)
    {
        learned.atom[(std::size_t) learned.count] = x;
        members[(std::size_t) learned.count++] = 1;
        return;
    }
    auto& m = members[(std::size_t) best];
    m = std::min (m + 1, 400);
    for (int b = 0; b < kBands; ++b)
    {
        auto& v = learned.atom[(std::size_t) best][(std::size_t) b];
        v += (x[(std::size_t) b] - v) / (float) m;
    }
}

/** Bleed power from the learned spectra: the one that explains most of the frame while staying below it. */
void DeBleed::profileBleed (Channel& c, const ParamSet& p) noexcept
{
    if (learned.count == 0)
    {
        std::fill (c.bleed.begin(), c.bleed.begin() + bins, 0.0f);
        return;
    }
    const float keep = layout.coefficient (ZR_TUNED (bleedAtomMemory, 0.02));
    std::array<float, (std::size_t) kAtoms> scale {};
    float total = 1.0e-20f;
    for (const float v : c.band)
        total += v;
    // Does the frame look like one of the learned spectra (then only the bleed is heard and half of the bands lie below
    // its level) or is something else on top (then only the lowest bands show the level of the bleed)?
    float likeness = 0.0f;
    for (int a = 0; a < learned.count; ++a)
    {
        float s = 0.0f;
        for (int b = 0; b < kBands; ++b)
            s += std::sqrt (c.band[(std::size_t) b] / total * learned.atom[(std::size_t) a][(std::size_t) b]);
        likeness = std::max (likeness, s);
    }
    const float alone = (float) smoothstep (likeness, ZR_TUNED (bleedAlikeLow, 0.80), ZR_TUNED (bleedAlikeHigh, 0.93));
    const float quantile = (float) (ZR_TUNED (bleedQuantileBusy, 0.2) + (ZR_TUNED (bleedQuantileFree, 0.6) - ZR_TUNED (bleedQuantileBusy, 0.2)) * alone);
    for (int a = 0; a < learned.count; ++a)
    {
        const auto& s = learned.atom[(std::size_t) a];
        // Quantile of the ratio, bands counted by their share of the spectrum.
        std::array<std::pair<float, float>, (std::size_t) kBands> r;
        int n = 0;
        for (int b = 0; b < kBands; ++b)
            if (s[(std::size_t) b] > 1.0e-4f)
                r[(std::size_t) n++] = { c.band[(std::size_t) b] / s[(std::size_t) b], std::sqrt (s[(std::size_t) b]) };
        std::sort (r.begin(), r.begin() + n);
        float sum = 0.0f, run = 0.0f;
        for (int i = 0; i < n; ++i)
            sum += r[(std::size_t) i].second;
        float q = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            run += r[(std::size_t) i].second;
            q = r[(std::size_t) i].first;
            if (run >= quantile * sum)
                break;
        }
        scale[(std::size_t) a] = q;
        float explained = 0.0f;
        for (int b = 0; b < kBands; ++b)
            explained += std::min (c.band[(std::size_t) b], q * s[(std::size_t) b]);
        c.fit[(std::size_t) a] = keep * c.fit[(std::size_t) a] + (1.0f - keep) * explained / total;
    }
    c.atom = 0;
    for (int a = 1; a < learned.count; ++a)
        if (c.fit[(std::size_t) a] > c.fit[(std::size_t) c.atom])
            c.atom = a;
    std::array<float, (std::size_t) kBands> b {};
    const float amount = fastDbToPower ((float) p.get (Param::BleedAmount)) * scale[(std::size_t) c.atom];
    for (int i = 0; i < kBands; ++i)
        b[(std::size_t) i] = learned.atom[(std::size_t) c.atom][(std::size_t) i] * amount;
    map.spread (b.data(), c.bleed.data());
}

/** Band gates that know the usual level of the wanted source. Writes the gain into c.gain directly. */
void DeBleed::gate (Channel& c, const SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const auto& voice = frame.context->voice->at (frame.time);
    const int target = p.choice (Param::BleedTarget);
    const float hop = (float) layout.hopSeconds(), strength = (float) p.unit (Param::BleedStrength), preserve = (float) p.unit (Param::BleedPreserve);
    const float depth = (float) p.get (Param::BleedLeakage), offset = (float) p.get (Param::BleedAmount);

    // Is the wanted source heard? Speech: from the voice analysis, against its own level. Others: from the bands.
    float here = 0.0f;
    if (target == Voice)
    {
        // Cymbals and snares look like sibilants: these count only next to a voice.
        const float voiced = voice.f0 > 70.0f && voice.lowRatioDb < 10.0f ? std::clamp (voice.voicing * 1.6f - 0.3f, 0.0f, 1.0f) * std::clamp ((voice.partials - 1.05f) * 4.0f, 0.0f, 1.0f) : 0.0f;
        c.spoke = std::max (voiced, c.spoke * layout.coefficient (0.25));
        here = voice.active * std::clamp ((voice.levelDb - voice.speechLevelDb + 20.0f) / 8.0f, 0.0f, 1.0f) * std::max (voiced, std::max (voice.sibilance, voice.breath) * c.spoke);
    }
    else
    {
        float up = 0.0f;
        for (int b = 0; b < kBands; ++b)
            up += c.band[(std::size_t) b] > 0.0f && fastPowerToDb (c.band[(std::size_t) b]) > c.usual[(std::size_t) b] - 12.0f ? 1.0f : 0.0f;
        here = std::clamp ((up / kBands - 0.2f) * 4.0f, 0.0f, 1.0f);
    }
    const float open = layout.coefficient (target == Drums ? 0.002 : 0.006), close = layout.coefficient (target == Instrument ? 0.25 : (target == Drums ? 0.06 : 0.12));
    // Consonants between two voices are part of the speech: the gate waits before it closes.
    if (here > 0.5f)
        c.stay = (int) std::lround (ZR_TUNED (gateStay, 0.12) / layout.hopSeconds());
    else if (c.stay > 0)
        --c.stay;
    if (here > c.presence || c.stay == 0 || target != Voice)
        c.presence = here + (here > c.presence ? open : close) * (c.presence - here);

    std::array<float, (std::size_t) kBands> g {};
    const float fall = hop * (target == Drums ? 160.0f : (target == Voice ? 90.0f : 45.0f)); // dB per frame
    // How far below the usual level a band has to be to go down. Speech is recognised by its voice, so while nobody
    // speaks everything goes down; other sources are recognised by their level alone.
    const float present = 30.0f - 18.0f * strength + 10.0f * preserve;
    const float absent = target == Voice ? -200.0f : 30.0f - 24.0f * strength;
    const float below = absent + (present - absent) * c.presence - offset;
    if (here > 0.6f)
        c.fresh *= layout.coefficient (0.5);
    for (int b = 0; b < kBands; ++b)
    {
        const auto i = (std::size_t) b;
        const float level = fastPowerToDb (c.band[i] + 1.0e-14f);
        c.envelope[i] = std::max (level, c.envelope[i] - fall);
        // Usual level: a high quantile (85 %) of the level while the source is there.
        if (here > 0.6f && level > -110.0f)
            c.usual[i] += (level > c.usual[i] ? 0.85f : -0.15f) * hop * (60.0f + 240.0f * c.fresh);
        const float under = c.usual[i] - below - c.envelope[i];
        float down = std::clamp (under * (1.0f + 2.0f * strength), 0.0f, depth);
        down *= 1.0f - (0.35f + 0.65f * preserve) * c.presence;
        if (target == Voice && BandMap::centres()[i] > 2000.0) // may be the consonant before a voice
        {
            const float above = c.envelope[i] - c.usual[i];
            down *= 1.0f - std::clamp ((above + 4.0f + 12.0f * preserve) / 6.0f, 0.0f, 1.0f) * std::clamp ((18.0f - above) / 6.0f, 0.0f, 1.0f);
        }
        g[i] = fastDbToGain (-down);
    }
    map.spread (g.data(), work.data());
    const float attack = layout.coefficient (target == Drums ? 0.001 : 0.004), release = layout.coefficient (0.004 + 0.03 * p.unit (Param::BleedArtifact));
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        c.gain[i] = work[i] + (work[i] > c.gain[i] ? attack : release) * (c.gain[i] - work[i]);
    }
}

/** Gain against the remaining bleed power c.bleed. */
void DeBleed::suppress (Channel& c, const SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const auto& voice = frame.context->voice->at (frame.time);
    const auto& lsa = LsaTable::instance();
    const int target = p.choice (Param::BleedTarget);
    const float strength = (float) p.unit (Param::BleedStrength), preserve = (float) p.unit (Param::BleedPreserve), artifact = (float) p.unit (Param::BleedArtifact);
    const float over = (float) ZR_TUNED (bleedOver, 1.0) * (0.3f + 3.2f * strength * strength), floor = fastDbToGain (-(float) p.get (Param::BleedLeakage));
    const float memory = std::pow (0.86f + 0.11f * artifact, (float) (layout.hopSeconds() / 0.008));
    // Bleed can start as suddenly as the wanted source: the gain closes at once, the smoothing lies in the prior.
    const float attack = layout.coefficient (target == Drums ? 0.001 : 0.004), release = layout.coefficient (p.choice (Param::BleedModel) % 4 == 0 ? 0.012 : 0.002);
    const float hit = target == Drums ? std::clamp (voice.onset / 8.0f, 0.0f, 1.0f) * preserve : 0.0f;
    double clean = 0.0, total = 1.0e-20;
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        const float b = c.bleed[i] * over + 1.0e-18f, gamma = std::min (power[i] / b, 1.0e6f), instant = gamma > 1.0f ? gamma - 1.0f : 0.0f;
        const float xi = std::max (memory * c.clean[i] / b + (1.0f - memory) * instant, 0.003f), q = xi / (1.0f + xi);
        const float g = std::max (std::min (q * lsa.factor (std::max (q * gamma, 1.0e-4f)), 1.0f), floor);
        work[i] = g;
        clean += (double) g * g * power[i];
        total += power[i];
    }
    // Averaged over frequency where little of the frame is wanted signal (against musical noise).
    if (artifact > 0.0f)
    {
        const float need = std::clamp ((0.5f - (float) (clean / total)) * 2.0f, 0.0f, 1.0f) * artifact;
        const int half = 1 + (int) std::lround (need * 300.0 / layout.binHz());
        prefix[0] = 0.0f;
        for (int k = 0; k < bins; ++k)
            prefix[(std::size_t) k + 1] = prefix[(std::size_t) k] + work[(std::size_t) k];
        for (int k = 0; k < bins; ++k)
        {
            const int h = std::min (half, 1 + k / 3), lo = std::max (0, k - h), hi = std::min (bins, k + h + 1);
            const float mean = (prefix[(std::size_t) hi] - prefix[(std::size_t) lo]) / (float) (hi - lo), own = prefix[(std::size_t) k + 1] - prefix[(std::size_t) k];
            const float keep = std::min (own / 0.7f, 1.0f);
            work[(std::size_t) k] = own * keep + mean * (1.0f - keep);
        }
    }
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        const float sure = std::clamp ((power[i] / (c.bleed[i] + 1.0e-18f) - 2.0f) / 6.0f, 0.0f, 1.0f);
        float g = work[i];
        g += (1.0f - g) * std::max (preserve * sure * (target == Voice ? std::max (0.4f, harmonic[i]) : 0.6f), hit * sure);
        c.gain[i] = g + (g > c.gain[i] ? attack : release) * (c.gain[i] - g);
        c.clean[i] = c.gain[i] * c.gain[i] * power[i];
    }
}

/** Power per band, all channels together, over about 30 ms. */
void DeBleed::weigh (const SpectralFrame& frame, std::array<float, (std::size_t) kBands>& level) noexcept
{
    std::fill (work.begin(), work.begin() + bins, 1.0e-16f);
    for (int c = 0; c < frame.channels; ++c)
        for (int k = 0; k < bins; ++k)
            work[(std::size_t) k] += (frame.re[(std::size_t) c][k] * frame.re[(std::size_t) c][k] + frame.im[(std::size_t) c][k] * frame.im[(std::size_t) c][k]) * (float) norm;
    std::array<float, (std::size_t) kBands> now {};
    map.gather (work.data(), now.data());
    const float a = layout.coefficient (0.03);
    for (int b = 0; b < kBands; ++b)
        level[(std::size_t) b] = now[(std::size_t) b] + a * (level[(std::size_t) b] - now[(std::size_t) b]);
}

/** The network was trained to keep the close, clear source. A voice in a room, or on a telephone, is neither, and would be taken
    for the other one. But here the filter knows whether anything leaks at all, and where: only there the network has a say. */
void DeBleed::trustWhereItLeaks (const SpectralFrame& frame) noexcept
{
    weigh (frame, asLeft);
    const float fade = layout.coefficient (ZR_TUNED (leakHold, 0.2));
    std::array<float, (std::size_t) kBands> trust {};
    for (int b = 0; b < kBands; ++b)
    {
        const auto i = (std::size_t) b;
        const float share = std::max (0.0f, 1.0f - asLeft[i] / (asCame[i] + 1.0e-20f));
        leak[i] = std::max (share, leak[i] * fade);
        trust[i] = (float) smoothstep (leak[i], ZR_TUNED (leakLow, 0.02), ZR_TUNED (leakHigh, 0.2));
    }
    map.spread (trust.data(), weight.data());
}

void DeBleed::together (SpectralFrame& frame, double reductionDb, bool filter) noexcept
{
    constexpr int kFrames = NetworkModel::kMaxDelay + 1;
    const bool detector = std::exchange (frame.wantDetector, false);
    cameAt = (cameAt + 1) % kFrames;
    const int lag = stage.lag();
    NeuralStage::Second came;
    std::array<const float*, kMaxChannels> re {}, im {}; // the microphone at the time of the frame that comes out now
    for (int c = 0; c < frame.channels; ++c)
    {
        const auto i = (std::size_t) c;
        const auto place = [this] (std::vector<float>& v, int at) { return v.data() + (std::ptrdiff_t) at * maxBins; };
        std::copy (frame.re[i], frame.re[i] + bins, place (cameRe[i], cameAt));
        std::copy (frame.im[i], frame.im[i] + bins, place (cameIm[i], cameAt));
        came.re[i] = place (cameRe[i], cameAt);
        came.im[i] = place (cameIm[i], cameAt);
        re[i] = place (cameRe[i], (cameAt + kFrames - lag) % kFrames);
        im[i] = place (cameIm[i], (cameAt + kFrames - lag) % kFrames);
    }
    if (filter && frame.hasReference)
    {
        for (int k = 0; k < NetworkModel::kLow; ++k)
        {
            float p = 0.0f;
            for (std::size_t c = 0; c < kMaxChannels; ++c)
                p += 0.5f * (frame.refRe[c][k] * frame.refRe[c][k] + frame.refIm[c][k] * frame.refIm[c][k]);
            sidePower[(std::size_t) k] = p;
        }
        came.side = sidePower.data();
    }
    // A network that hears the side-chain and what was taken out knows by itself whether anything leaks. The others have to be told; and without a side-chain nothing is known to leak:
    // then all of it passes, as late as the plan says.
    const bool doubted = filter && (! stage.hasGuide() || ! frame.hasReference);
    if (doubted)
        weigh (frame, asCame);
    if (filter && frame.hasReference)
        reference (frame);
    if (doubted)
    {
        if (! frame.hasReference)
            leak.fill (0.0f);
        trustWhereItLeaks (frame);
    }
    stage.process (frame, 0.0f, &came);
    frame.wantDetector = detector;
    const float limit = remains (reductionDb, 40.0), wet = 1.0f - limit;
    for (int c = 0; c < frame.channels; ++c)
    {
        const auto i = (std::size_t) c;
        const float* xr = stage.originalRe (c);
        const float* xi = stage.originalIm (c);
        for (int k = 0; k < bins; ++k)
        {
            const float t = doubted ? std::clamp (weight[(std::size_t) k], 0.0f, 1.0f) : 1.0f;
            // The limit counts from what the filter has left, as it always did: what the filter knows it takes out whole.
            frame.re[i][k] = xr[k] + wet * t * (frame.re[i][k] - xr[k]);
            frame.im[i][k] = xi[k] + wet * t * (frame.im[i][k] - xi[k]);
        }
    }
    finish (frame, bins, re, im);
}

void DeBleed::answerWhereItLeaks (SpectralFrame& frame, double reductionDb) noexcept
{
    trustWhereItLeaks (frame);
    stage.process (frame, stage.generation() >= 3 ? remains (reductionDb, 40.0) : fastDbToGain ((float) -reductionDb));
    for (int c = 0; c < frame.channels; ++c)
    {
        const float* xr = stage.originalRe (c);
        const float* xi = stage.originalIm (c);
        float* re = frame.re[(std::size_t) c];
        float* im = frame.im[(std::size_t) c];
        for (int k = 0; k < bins; ++k)
        {
            const float t = std::clamp (weight[(std::size_t) k], 0.0f, 1.0f);
            re[k] = xr[k] + t * (re[k] - xr[k]);
            im[k] = xi[k] + t * (im[k] - xi[k]);
        }
    }
    finish (frame, bins);
}

void DeBleed::processFrame (SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const int choice = p.choice (Param::BleedModel), channels = frame.channels;
    const bool network = choice >= 3 && stage.ready();
    if (network && p.version() >= 4)
        return together (frame, p.get (Param::BleedLeakage), choice == 4);
    if (network && choice == 3)
        return answer (frame, bins, remains (p.get (Param::BleedLeakage), 40.0));
    // With both, the reference comes first and the network cleans what its filter left.
    const int model = choice == 4 ? 0 : choice;
    const bool detector = frame.wantDetector;
    frame.wantDetector = detector && ! network;
    const auto& voice = frame.context->voice->at (frame.time);
    const float n2 = (float) norm;
    if (model == 0 && ! frame.hasReference)
    {
        // Without a side-chain nothing is known to leak. The frame still leaves as late as the plan says.
        if (network)
        {
            leak.fill (0.0f);
            weigh (frame, asCame);
            asLeft = asCame;
            answerWhereItLeaks (frame, 0.0);
        }
        meter.reductionDb.store (0.0f, std::memory_order_relaxed);
        meter.activity.store (0.0f, std::memory_order_relaxed);
        return;
    }
    if (p.choice (Param::BleedTarget) == Voice)
        harmonicWeights (voice, layout, harmonic.data(), bins);
    if (network)
        weigh (frame, asCame);
    double before = 1.0e-20, after = 1.0e-20;
    std::array<double, kMaxChannels> came {};
    for (int c = 0; c < channels; ++c)
    {
        double& sum = came[(std::size_t) c];
        for (int k = 0; k < bins; ++k)
            sum += (frame.re[(std::size_t) c][k] * frame.re[(std::size_t) c][k] + frame.im[(std::size_t) c][k] * frame.im[(std::size_t) c][k]) * n2;
        before += sum;
    }
    if (model == 0)
    {
        reference (frame);
        if (frame.wantDetector || ZR_TUNED (bleedLinearOnly, 0) > 0.5) // for ML/zygote_ml/pairs.py
            return;
    }

    const bool learnNow = model == 1 && p.on (Param::BleedLearn);
    if (learnNow && ! learning)
    {
        learned = {};
        members = {};
    }
    learning = learnNow;
    for (int c = 0; c < channels; ++c)
    {
        auto& ch = state[(std::size_t) c];
        const float* re = frame.re[(std::size_t) c];
        const float* im = frame.im[(std::size_t) c];
        for (int k = 0; k < bins; ++k)
            power[(std::size_t) k] = (re[k] * re[k] + im[k] * im[k]) * n2 + 1.0e-18f;
        if (model != 0)
        {
            std::array<float, (std::size_t) kBands> now {};
            map.gather (power.data(), now.data());
            const float a = layout.coefficient (0.012);
            for (int b = 0; b < kBands; ++b)
                ch.band[(std::size_t) b] = std::max (now[(std::size_t) b], now[(std::size_t) b] + a * (ch.band[(std::size_t) b] - now[(std::size_t) b]));
        }
        if (model == 1)
        {
            if (learnNow)
            {
                learn (ch.band.data());
                std::fill (ch.gain.begin(), ch.gain.begin() + bins, 1.0f);
                continue;
            }
            profileBleed (ch, p);
        }
        if (model >= 2)
            gate (ch, frame);
        else
            suppress (ch, frame);
    }

    // Stereo preservation: both channels move towards their common gain.
    const float together = channels == 2 && frame.context->linked ? 1.0f : (float) (channels == 2 ? p.unit (Param::BleedStereo) : 0.0);
    // A channel in which there is nothing has no say in it: until version 0.3 its closed gain took 6 dB from a voice that was recorded on the other channel alone.
    const auto nothing = [&] (int c) { return p.version() >= 4 && channels == 2 && came[(std::size_t) c] < 1.0e-4 * came[(std::size_t) (1 - c)]; };
    for (int c = 0; c < channels; ++c)
    {
        auto& ch = state[(std::size_t) c];
        const auto& other = state[(std::size_t) (channels - 1 - c)];
        float* re = frame.re[(std::size_t) c];
        float* im = frame.im[(std::size_t) c];
        const float share = nothing (c) ? together : (nothing (channels - 1 - c) ? 0.0f : 0.5f * together);
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            const float g = ch.gain[i] + share * (other.gain[i] - ch.gain[i]);
            if (frame.wantDetector)
            {
                re[k] *= 1.0f - g;
                im[k] *= 1.0f - g;
                continue;
            }
            re[k] *= g;
            im[k] *= g;
            after += (re[k] * re[k] + im[k] * im[k]) * n2;
        }
    }
    const float reduction = (float) std::clamp (powerToDb (before / after), 0.0, 60.0);
    meter.reductionDb.store (reduction, std::memory_order_relaxed);
    meter.activity.store (std::clamp (reduction / 12.0f, 0.0f, 1.0f), std::memory_order_relaxed);
    meter.value.store (model == 1 ? (float) learned.count : 0.0f, std::memory_order_relaxed);
    if (network)
    {
        frame.wantDetector = detector;
        answerWhereItLeaks (frame, p.get (Param::BleedLeakage));
        meter.reductionDb.store (std::min (60.0f, reduction + meter.reductionDb.load (std::memory_order_relaxed)), std::memory_order_relaxed);
    }
}

} // namespace zygote::repair
