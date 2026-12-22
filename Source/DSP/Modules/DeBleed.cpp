#include "DSP/Modules/DeBleed.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Simd.h"
#include "DSP/Core/Tune.h"
#include "DSP/Spectral/Harmonics.h"
#include "DSP/Spectral/LsaGain.h"

namespace zygote::repair
{
namespace
{
    [[nodiscard]] constexpr int at (int row, int column) noexcept { return row * (row + 1) / 2 + column; }
    enum Target
    {
        Voice = 0,
        Drums,
        Instrument
    };
}

void DeBleed::prepare (double, int maxBinsIn)
{
    maxBins = maxBinsIn;
    const auto n = (std::size_t) maxBins;
    for (auto& c : state)
    {
        for (auto* v : { &c.filterRe, &c.filterIm, &c.crossRe, &c.crossIm })
            v->assign (n * kMaxUnknowns, 0.0f);
        for (auto* v : { &c.total, &c.evidence, &c.trust, &c.bleedPower, &c.restPower, &c.tail, &c.ratioDb, &c.gain, &c.clean, &c.bleed })
            v->assign (n, 0.0f);
    }
    for (auto* set : { &pastRe, &pastIm })
        for (auto& v : *set)
            v.assign (n * kMaxSpan, 0.0f);
    covarianceRe.assign (n * kTriangle, 0.0f);
    covarianceIm.assign (n * kTriangle, 0.0f);
    for (auto* v : { &outputWeight, &power, &harmonic, &work })
        v->assign (n, 0.0f);
    prefix.assign (n + 1, 0.0f);
    map.prepare (maxBins);
    (void) LsaTable::instance();
    learned = {};
    members = {};
}

void DeBleed::configure (const ParamSet&, const SpectralLayout& l) noexcept
{
    const bool changed = l.size != layout.size || l.hop != layout.hop || l.latency != layout.latency || bins != l.bins;
    layout = l;
    bins = l.bins;
    norm = 1.0 / ((double) l.size * l.size);
    spacing = std::max (1, (int) std::lround (0.0053333 / l.hopSeconds())); // taps 5.3 ms apart in every layout
    map.configure (l.binHz(), bins);
    const double edges[kGroups] = { 3000.0, 8000.0, 20000.0, 1.0e9 };
    const int count[kGroups] = { kMaxUnknowns, 14, 8, 2 };
    for (int g = 0, from = 0; g < kGroups; ++g)
    {
        auto& group = groups[(std::size_t) g];
        group.first = from;
        group.last = g + 1 == kGroups ? bins : std::min (bins, l.bin (edges[g]) + 1);
        group.unknowns = count[g];
        from = group.last;
    }
    if (changed)
        reset();
}

void DeBleed::reset() noexcept
{
    for (auto& c : state)
    {
        for (auto* v : { &c.filterRe, &c.filterIm, &c.crossRe, &c.crossIm, &c.total, &c.evidence, &c.trust, &c.bleedPower, &c.restPower, &c.tail, &c.clean, &c.bleed })
            std::fill (v->begin(), v->end(), 0.0f);
        std::fill (c.ratioDb.begin(), c.ratioDb.end(), -12.0f);
        std::fill (c.gain.begin(), c.gain.end(), 1.0f);
        c.usual.fill (-90.0f);
        c.envelope.fill (-120.0f);
        c.hold.fill (0);
        c.fit.fill (0.0f);
        c.presence = c.spoke = 0.0f;
        c.fresh = 1.0f;
        c.stay = 0;
        c.atom = 0;
    }
    for (auto* set : { &pastRe, &pastIm })
        for (auto& v : *set)
            std::fill (v.begin(), v.end(), 0.0f);
    std::fill (covarianceRe.begin(), covarianceRe.end(), 0.0f);
    std::fill (covarianceIm.begin(), covarianceIm.end(), 0.0f);
    std::fill (outputWeight.begin(), outputWeight.end(), 0.0f);
    historyAt = slow = solveAt = 0;
    weightCount = 0.0;
    refDifference = refSum = 0.0f;
    sources = 1;
}

/** Solves the weighted normal equations of one bin for every channel (complex Cholesky factorisation by rows). */
void DeBleed::solve (int bin, int n, int channels) noexcept
{
    const float* mr = covarianceRe.data() + (std::ptrdiff_t) bin * kTriangle;
    const float* mi = covarianceIm.data() + (std::ptrdiff_t) bin * kTriangle;
    float lr[kTriangle], li[kTriangle], inverse[kMaxUnknowns];
    double trace = 0.0;
    for (int i = 0; i < n; ++i)
        trace += mr[at (i, i)];
    bool good = trace > 1.0e-18;
    const float mean = (float) (trace / n);
    const int taps = n / sources;
    for (int i = 0; i < n && good; ++i)
    {
        float* ri = lr + at (i, 0);
        float* ii = li + at (i, 0);
        for (int j = 0; j <= i; ++j)
        {
            const float* rj = lr + at (j, 0);
            const float* ij = li + at (j, 0);
            // entry (i, j) of the matrix minus the product of row i and the conjugate of row j
            const float sr = mr[at (i, j)] - dot (ri, rj, j) - dot (ii, ij, j);
            const float si = mi[at (i, j)] - dot (ii, rj, j) + dot (ri, ij, j);
            if (i == j)
            {
                const float d2 = sr + mean * loading[(std::size_t) (i % taps)];
                if (! (d2 > 0.0f))
                {
                    good = false;
                    break;
                }
                ri[i] = std::sqrt (d2);
                ii[i] = 0.0f;
                inverse[i] = 1.0f / ri[i];
            }
            else
            {
                ri[j] = sr * inverse[j];
                ii[j] = si * inverse[j];
            }
        }
    }
    const float frames = (float) (std::max (1.0, weightCount) * spacing * layout.hop / (0.6 * layout.size));
    for (int c = 0; c < channels; ++c)
    {
        auto& ch = state[(std::size_t) c];
        float* hr = ch.filterRe.data() + (std::ptrdiff_t) bin * kMaxUnknowns;
        float* hi = ch.filterIm.data() + (std::ptrdiff_t) bin * kMaxUnknowns;
        if (! good)
        {
            std::fill (hr, hr + kMaxUnknowns, 0.0f);
            std::fill (hi, hi + kMaxUnknowns, 0.0f);
            ch.evidence[(std::size_t) bin] = 1.0f;
            continue;
        }
        const float* pr = ch.crossRe.data() + (std::ptrdiff_t) bin * kMaxUnknowns;
        const float* pi = ch.crossIm.data() + (std::ptrdiff_t) bin * kMaxUnknowns;
        float yr[kMaxUnknowns], yi[kMaxUnknowns];
        float explained = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float* ri = lr + at (i, 0);
            const float* ii = li + at (i, 0);
            yr[i] = (pr[i] - dot (ri, yr, i) + dot (ii, yi, i)) * inverse[i];
            yi[i] = (pi[i] - dot (ri, yi, i) - dot (ii, yr, i)) * inverse[i];
            explained += yr[i] * yr[i] + yi[i] * yi[i];
        }
        for (int i = n - 1; i >= 0; --i)
        {
            // conjugate transpose of the factor, by columns
            yr[i] *= inverse[i];
            yi[i] *= inverse[i];
            const float* ri = lr + at (i, 0);
            const float* ii = li + at (i, 0);
            for (int k = 0; k < i; ++k)
            {
                yr[k] -= ri[k] * yr[i] + ii[k] * yi[i];
                yi[k] -= ri[k] * yi[i] - ii[k] * yr[i];
            }
        }
        // Even unrelated signals explain a share of about unknowns / frames. F statistic of the regression: about 1 then.
        const float share = std::clamp (explained / (ch.total[(std::size_t) bin] + 1.0e-20f), 0.0f, 0.9999f);
        ch.evidence[(std::size_t) bin] = std::min (share / (1.0f - share) * std::max (frames - (float) n, 1.0f) / (float) n, 100.0f);
        std::copy (yr, yr + n, hr);
        std::copy (yi, yi + n, hi);
    }
}

/** Trust in the estimated path. One bin cannot tell a weak path from chance; its neighbourhood can, because a real path
    shows in many bins. */
void DeBleed::judge (Channel& c) noexcept
{
    prefix[0] = 0.0f;
    for (int k = 0; k < bins; ++k)
        prefix[(std::size_t) k + 1] = prefix[(std::size_t) k] + c.evidence[(std::size_t) k];
    const int half = std::max (4, layout.bin (600.0));
    const float chance = (float) ZR_TUNED (bleedChance, 0.6);
    for (int k = 0; k < bins; ++k)
    {
        const int lo = std::max (0, k - half), hi = std::min (bins, k + half + 1);
        const float mean = (prefix[(std::size_t) hi] - prefix[(std::size_t) lo]) / (float) (hi - lo);
        const float f = std::sqrt (std::max (mean, 1.0e-6f) * std::max (c.evidence[(std::size_t) k], 1.0e-6f));
        c.trust[(std::size_t) k] = std::clamp (1.0f - chance / f, 0.0f, 1.0f);
    }
}

/** Identifies the path, subtracts the estimated bleed, and leaves the power of the remaining bleed in c.bleed. */
void DeBleed::reference (SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const int channels = frame.channels, span = spacing * kMaxUnknowns + 1;
    // History of the reference: mid and side, so that a mono side-chain needs one set of unknowns only.
    float* mr = pastRe[0].data() + (std::ptrdiff_t) historyAt * maxBins;
    float* mi = pastIm[0].data() + (std::ptrdiff_t) historyAt * maxBins;
    float* sr = pastRe[1].data() + (std::ptrdiff_t) historyAt * maxBins;
    float* si = pastIm[1].data() + (std::ptrdiff_t) historyAt * maxBins;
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
    if (sources == 1 && refDifference > 1.0e-4f * refSum && refSum > 0.0f)
    {
        sources = 2; // a real stereo side-chain: half of the taps for each
        std::fill (covarianceRe.begin(), covarianceRe.end(), 0.0f);
        std::fill (covarianceIm.begin(), covarianceIm.end(), 0.0f);
        for (auto& c : state)
            for (auto* v : { &c.crossRe, &c.crossIm, &c.total, &c.evidence, &c.trust, &c.filterRe, &c.filterIm })
                std::fill (v->begin(), v->end(), 0.0f);
        weightCount = 0.0;
    }

    const auto past = [&] (int source, int tap, bool imaginary) {
        const int row = (historyAt - tap * spacing + span) % span;
        return (imaginary ? pastIm : pastRe)[(std::size_t) source].data() + (std::ptrdiff_t) row * maxBins;
    };
    const bool update = slow == 0;
    slow = (slow + 1) % spacing;
    const float phase = (float) p.unit (Param::BleedCoherence), amount = fastDbToGain ((float) p.get (Param::BleedAmount));
    const float subtract = phase * std::min (amount, 1.0f), hidden = (1.0f - subtract) * (1.0f - subtract);
    const float smooth = layout.coefficient (ZR_TUNED (bleedSmooth, 0.020)), decay = layout.coefficient (0.35 / 6.9), rise = (float) (layout.hopSeconds() * 24.0);
    const float quantile = (float) ZR_TUNED (bleedRestQuantile, 0.3);
    const float forget = (float) std::exp (-0.0053333 / ZR_TUNED (bleedMemory, 10.0));
    // Later parts of the path are weaker (a room of about 0.4 s is assumed): the constraint grows with the delay.
    for (int i = 0; i < kMaxUnknowns; ++i)
        loading[(std::size_t) i] = (float) (ZR_TUNED (bleedLoad, 3.0e-5) * std::pow (10.0, 0.08 * ZR_TUNED (bleedLoadGrowth, 1.0) * i)) + 1.0e-9f;
    float a = 0.0f;
    if (update)
    {
        weightCount = std::min (weightCount + 1.0, 1.0 / (1.0 - forget));
        a = (float) (1.0 - 1.0 / weightCount);
    }
    const float n2 = (float) norm, settle = layout.coefficient (0.030);
    for (const auto& group : groups)
    for (int k = group.first; k < group.last; ++k)
    {
        const auto ki = (std::size_t) k;
        const int unknowns = group.unknowns, taps = unknowns / sources;
        float xr[kMaxUnknowns], xi[kMaxUnknowns];
        for (int i = 0; i < unknowns; ++i)
        {
            xr[i] = past (i / taps, i % taps, false)[k];
            xi[i] = past (i / taps, i % taps, true)[k];
        }
        float rest = 0.0f, whole = 0.0f;
        float yr[kMaxChannels] {}, yi[kMaxChannels] {};
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = state[(std::size_t) c];
            const float* hr = ch.filterRe.data() + (std::ptrdiff_t) k * kMaxUnknowns;
            const float* hi = ch.filterIm.data() + (std::ptrdiff_t) k * kMaxUnknowns;
            const float sure = ch.trust[ki];
            const float br = sure * (dot (hr, xr, unknowns) - dot (hi, xi, unknowns)), bi = sure * (dot (hr, xi, unknowns) + dot (hi, xr, unknowns));
            float& zr = frame.re[(std::size_t) c][k];
            float& zi = frame.im[(std::size_t) c][k];
            yr[c] = zr;
            yi[c] = zi;
            const float er = zr - br, ei = zi - bi;
            rest += (er * er + ei * ei) * n2;
            whole += (zr * zr + zi * zi) * n2;
            const float bp = (br * br + bi * bi) * n2, ep = (er * er + ei * ei) * n2;
            ch.bleedPower[ki] = bp + smooth * (ch.bleedPower[ki] - bp);
            ch.restPower[ki] = ep + smooth * (ch.restPower[ki] - ep);
            // What the subtraction leaves, relative to the estimate: a low quantile over time, because the wanted
            // source can only add to it.
            if (ch.bleedPower[ki] > 1.0e-10f && ch.bleedPower[ki] > 0.003f * ch.restPower[ki])
            {
                const float z = fastPowerToDb (ch.restPower[ki] / ch.bleedPower[ki]);
                float& q = ch.ratioDb[ki];
                q = std::clamp (q + (z < q ? -1.0f + quantile : quantile) * rise, -30.0f, 0.0f);
            }
            const float left = fastDbToPower (ch.ratioDb[ki]) * ch.bleedPower[ki];
            ch.tail[ki] = std::max (ch.tail[ki] * decay, left);
            ch.bleed[ki] = amount * amount * (hidden * ch.bleedPower[ki] + ch.tail[ki]);
            if (frame.wantDetector)
            {
                ch.clean[ki] = br; // the detector plays the estimated bleed
                work[ki] = bi;
            }
            zr -= subtract * br;
            zi -= subtract * bi;
            if (frame.wantDetector)
            {
                zr = br;
                zi = bi;
            }
        }
        if (! update)
            continue;
        outputWeight[ki] = rest + settle * (outputWeight[ki] - rest);
        const float w = 1.0f / (outputWeight[ki] + 1.0e-3f * whole + 1.0e-15f);
        const float g = (1.0f - a) * w * n2;
        for (int i = 0; i < unknowns; ++i)
        {
            // conj (x_i) x_j
            float* er = covarianceRe.data() + (std::ptrdiff_t) k * kTriangle + at (i, 0);
            float* ei = covarianceIm.data() + (std::ptrdiff_t) k * kTriangle + at (i, 0);
            const float gr = g * xr[i], gi = g * xi[i];
            for (int j = 0; j <= i; ++j)
            {
                er[j] = a * er[j] + gr * xr[j] + gi * xi[j];
                ei[j] = a * ei[j] + gr * xi[j] - gi * xr[j];
            }
        }
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = state[(std::size_t) c];
            float* pr = ch.crossRe.data() + (std::ptrdiff_t) k * kMaxUnknowns;
            float* pi = ch.crossIm.data() + (std::ptrdiff_t) k * kMaxUnknowns;
            ch.total[ki] = a * ch.total[ki] + g * (yr[c] * yr[c] + yi[c] * yi[c]);
            for (int i = 0; i < unknowns; ++i)
            {
                pr[i] = a * pr[i] + g * (xr[i] * yr[c] + xi[i] * yi[c]);
                pi[i] = a * pi[i] + g * (xr[i] * yi[c] - xi[i] * yr[c]);
            }
        }
    }
    if (update && weightCount > 6.0)
    {
        // The filters are solved in turn: every one ten times a second.
        constexpr int kTurns = 19;
        for (const auto& group : groups)
            for (int k = group.first; k < group.last; ++k)
                if (k % kTurns == solveAt)
                    solve (k, group.unknowns, channels);
        solveAt = (solveAt + 1) % kTurns;
        for (int c = 0; c < channels; ++c)
            judge (state[(std::size_t) c]);
    }
    historyAt = (historyAt + 1) % span;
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
    const float attack = layout.coefficient (target == Drums ? 0.001 : 0.004), release = layout.coefficient (p.choice (Param::BleedModel) == 0 ? 0.012 : 0.002);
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

void DeBleed::processFrame (SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const int model = p.choice (Param::BleedModel), channels = frame.channels;
    const auto& voice = frame.context->voice->at (frame.time);
    const float n2 = (float) norm;
    if (model == 0 && ! frame.hasReference)
    {
        // Without a side-chain there is nothing to remove.
        meter.reductionDb.store (0.0f, std::memory_order_relaxed);
        meter.activity.store (0.0f, std::memory_order_relaxed);
        return;
    }
    if (p.choice (Param::BleedTarget) == Voice)
        harmonicWeights (voice, layout, harmonic.data(), bins);
    double before = 1.0e-20, after = 1.0e-20;
    for (int c = 0; c < channels; ++c)
        for (int k = 0; k < bins; ++k)
            before += (frame.re[(std::size_t) c][k] * frame.re[(std::size_t) c][k] + frame.im[(std::size_t) c][k] * frame.im[(std::size_t) c][k]) * n2;
    if (model == 0)
    {
        reference (frame);
        if (frame.wantDetector)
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
        if (model == 2)
            gate (ch, frame);
        else
            suppress (ch, frame);
    }

    // Stereo preservation: both channels move towards their common gain.
    const float together = channels == 2 && frame.context->linked ? 1.0f : (float) (channels == 2 ? p.unit (Param::BleedStereo) : 0.0);
    for (int c = 0; c < channels; ++c)
    {
        auto& ch = state[(std::size_t) c];
        const auto& other = state[(std::size_t) (channels - 1 - c)];
        float* re = frame.re[(std::size_t) c];
        float* im = frame.im[(std::size_t) c];
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            const float g = ch.gain[i] + 0.5f * together * (other.gain[i] - ch.gain[i]);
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
}

} // namespace zygote::repair
