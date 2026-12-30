#include "DSP/Spectral/FramePredictor.h"

#include "DSP/Core/Kernels.h"
#include "DSP/Core/Simd.h"

namespace zygote::repair
{
namespace
{
    [[nodiscard]] constexpr int at (int row, int column) noexcept { return row * (row + 1) / 2 + column; }
    constexpr int kTurns = 19; // every filter is solved once in this many updates: ten times a second
}

void FramePredictor::prepare (int maxBinsIn, int maxFramesIn)
{
    maxBins = maxBinsIn;
    maxFrames = std::max (2, maxFramesIn);
    const auto n = (std::size_t) maxBins;
    for (auto& o : state)
    {
        for (auto* v : { &o.filterRe, &o.filterIm, &o.crossRe, &o.crossIm })
            v->assign (n * kMaxUnknowns, 0.0f);
        for (auto* v : { &o.total, &o.evidence, &o.share, &o.trust })
            v->assign (n, 0.0f);
    }
    for (auto* h : { &historyRe, &historyIm })
        for (auto& v : *h)
            v.assign (n * (std::size_t) maxFrames, 0.0f);
    covarianceRe.assign (n * kTriangle, 0.0f);
    covarianceIm.assign (n * kTriangle, 0.0f);
    prefix.assign (n + 1, 0.0f);
    span = 1;
    reset();
}

void FramePredictor::configure (const SpectralLayout& l, const Settings& s) noexcept
{
    layout = l;
    settings = s;
    bins = l.bins;
    settings.spacing = std::max (1, s.spacing);
    span = std::min (maxFrames, settings.spacing * (position (kMaxUnknowns - 1) + 1) + 1);
    for (int g = 0, from = 0; g < kGroups; ++g)
    {
        auto& group = groups[(std::size_t) g];
        group.first = from;
        group.last = g + 1 == kGroups ? bins : std::clamp (l.bin (settings.edges[(std::size_t) g]) + 1, from, bins);
        group.unknowns = std::min (settings.unknowns[(std::size_t) g], kMaxUnknowns);
        from = group.last;
    }
    // Later parts of a path are weaker: the constraint grows with the delay.
    for (int i = 0; i < kMaxUnknowns; ++i)
        loading[(std::size_t) i] = (float) (settings.loading * std::pow (10.0, settings.growth * (position (i) - settings.delay))) + 1.0e-9f;
}

void FramePredictor::clearStatistics() noexcept
{
    // Only the bins in use: this also happens while the audio runs, and all of them are megabytes. Whoever changes the layout calls reset() behind configure().
    const int n = std::min (bins, maxBins);
    for (auto* v : { &covarianceRe, &covarianceIm })
        std::fill_n (v->begin(), (std::ptrdiff_t) n * kTriangle, 0.0f);
    for (auto& o : state)
    {
        for (auto* v : { &o.filterRe, &o.filterIm, &o.crossRe, &o.crossIm })
            std::fill_n (v->begin(), (std::ptrdiff_t) n * kMaxUnknowns, 0.0f);
        for (auto* v : { &o.total, &o.evidence, &o.share, &o.trust })
            std::fill_n (v->begin(), n, 0.0f);
    }
    count = 0.0;
    solveAt = 0;
}

void FramePredictor::reset() noexcept
{
    for (auto* h : { &historyRe, &historyIm })
        for (auto& v : *h)
            std::fill (v.begin(), v.end(), 0.0f);
    clearStatistics();
    historyAt = phase = 0;
    sources = 1;
}

void FramePredictor::setInputs (int n) noexcept
{
    n = std::clamp (n, 1, kMaxInputs);
    if (n == sources)
        return;
    sources = n;
    clearStatistics();
}

void FramePredictor::gatherRows (const float** re, const float** im, int unknowns) const noexcept
{
    const int taps = unknowns / sources;
    for (int i = 0; i < taps * sources; ++i)
    {
        const int frame = (historyAt - position (i % taps) * settings.spacing + 2 * span) % span;
        re[i] = historyRe[(std::size_t) (i / taps)].data() + (std::ptrdiff_t) frame * maxBins;
        im[i] = historyIm[(std::size_t) (i / taps)].data() + (std::ptrdiff_t) frame * maxBins;
    }
}

void FramePredictor::predict (int output, float* re, float* im) const noexcept
{
    const auto& o = state[(std::size_t) output];
    for (const auto& group : groups)
    {
        const int n = group.unknowns / sources * sources;
        const float* xRe[kMaxUnknowns];
        const float* xIm[kMaxUnknowns];
        gatherRows (xRe, xIm, n);
        for (int k = group.first; k < group.last; ++k)
        {
            const float sure = o.trust[(std::size_t) k];
            if (sure <= 0.0f)
            {
                re[k] = im[k] = 0.0f;
                continue;
            }
            float xr[kMaxUnknowns], xi[kMaxUnknowns];
            for (int i = 0; i < n; ++i)
            {
                xr[i] = xRe[i][k];
                xi[i] = xIm[i][k];
            }
            const float* hr = o.filterRe.data() + (std::ptrdiff_t) k * kMaxUnknowns;
            const float* hi = o.filterIm.data() + (std::ptrdiff_t) k * kMaxUnknowns;
            re[k] = sure * (dot (hr, xr, n) - dot (hi, xi, n));
            im[k] = sure * (dot (hr, xi, n) + dot (hi, xr, n));
        }
    }
}

void FramePredictor::update (const float* const* re, const float* const* im, int outputs, const float* weight, float scale, const std::array<bool, kMaxChannels>& absent) noexcept
{
    if (phase != 0)
        return;
    const double forget = std::exp (-settings.spacing * layout.hopSeconds() / settings.memory);
    count = std::min (count + 1.0, 1.0 / (1.0 - forget));
    const float a = (float) (1.0 - 1.0 / count);
    const auto& fast = kernels();
    for (const auto& group : groups)
    {
        const int n = group.unknowns / sources * sources;
        const float* xRe[kMaxUnknowns];
        const float* xIm[kMaxUnknowns];
        gatherRows (xRe, xIm, n);
        for (int k = group.first; k < group.last; ++k)
        {
            float xr[kMaxUnknowns], xi[kMaxUnknowns];
            for (int i = 0; i < n; ++i)
            {
                xr[i] = xRe[i][k];
                xi[i] = xIm[i][k];
            }
            const float g = (1.0f - a) * weight[k] * scale;
            fast.accumulate (covarianceRe.data() + (std::ptrdiff_t) k * kTriangle, covarianceIm.data() + (std::ptrdiff_t) k * kTriangle, xr, xi, a, g, n);
            for (int c = 0; c < outputs; ++c)
            {
                auto& o = state[(std::size_t) c];
                float yr = re[c][k], yi = im[c][k];
                float* pr = o.crossRe.data() + (std::ptrdiff_t) k * kMaxUnknowns;
                float* pi = o.crossIm.data() + (std::ptrdiff_t) k * kMaxUnknowns;
                if (absent[(std::size_t) c])
                {
                    const float* hr = o.filterRe.data() + (std::ptrdiff_t) k * kMaxUnknowns;
                    const float* hi = o.filterIm.data() + (std::ptrdiff_t) k * kMaxUnknowns;
                    yr = dot (hr, xr, n) - dot (hi, xi, n);
                    yi = dot (hr, xi, n) + dot (hi, xr, n);
                    // As much that the filter does not explain as there was: nobody becomes surer of it by silence.
                    o.total[(std::size_t) k] = a * o.total[(std::size_t) k] + g * (yr * yr + yi * yi) / std::max (o.share[(std::size_t) k], 0.01f);
                }
                else
                    o.total[(std::size_t) k] = a * o.total[(std::size_t) k] + g * (yr * yr + yi * yi);
                for (int i = 0; i < n; ++i)
                {
                    pr[i] = a * pr[i] + g * (xr[i] * yr + xi[i] * yi);
                    pi[i] = a * pi[i] + g * (xr[i] * yi - xi[i] * yr);
                }
            }
        }
    }
    if (count <= 6.0)
        return;
    for (const auto& group : groups)
        for (int k = group.first + (solveAt - group.first % kTurns + kTurns) % kTurns; k < group.last; k += kTurns)
            solve (k, group.unknowns / sources * sources, outputs);
    solveAt = (solveAt + 1) % kTurns;
    for (int c = 0; c < outputs; ++c)
        judge (state[(std::size_t) c]);
}

void FramePredictor::advance() noexcept
{
    phase = (phase + 1) % settings.spacing;
    historyAt = (historyAt + 1) % span;
}

/** Solves the normal equations of one bin for every output (complex Cholesky factorisation by rows). */
void FramePredictor::solve (int bin, int n, int outputs) noexcept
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
    const float frames = (float) (std::max (1.0, count) * settings.spacing * layout.hop / (0.6 * layout.size));
    for (int c = 0; c < outputs; ++c)
    {
        auto& o = state[(std::size_t) c];
        float* hr = o.filterRe.data() + (std::ptrdiff_t) bin * kMaxUnknowns;
        float* hi = o.filterIm.data() + (std::ptrdiff_t) bin * kMaxUnknowns;
        if (! good)
        {
            std::fill (hr, hr + kMaxUnknowns, 0.0f);
            std::fill (hi, hi + kMaxUnknowns, 0.0f);
            o.evidence[(std::size_t) bin] = 1.0f;
            o.share[(std::size_t) bin] = 0.0f;
            continue;
        }
        const float* pr = o.crossRe.data() + (std::ptrdiff_t) bin * kMaxUnknowns;
        const float* pi = o.crossIm.data() + (std::ptrdiff_t) bin * kMaxUnknowns;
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
        const float share = std::clamp (explained / (o.total[(std::size_t) bin] + 1.0e-20f), 0.0f, 0.9999f);
        o.share[(std::size_t) bin] = share;
        o.evidence[(std::size_t) bin] = std::min (share / (1.0f - share) * std::max (frames - (float) n, 1.0f) / (float) n, 100.0f);
        std::copy (yr, yr + n, hr);
        std::copy (yi, yi + n, hi);
    }
}

/** Trust in the filters. One bin cannot tell a weak path from chance; its neighbourhood can, because a real path shows in
    many bins. */
void FramePredictor::judge (Output& o) noexcept
{
    prefix[0] = 0.0f;
    for (int k = 0; k < bins; ++k)
        prefix[(std::size_t) k + 1] = prefix[(std::size_t) k] + o.evidence[(std::size_t) k];
    const int half = std::max (4, layout.bin (600.0));
    const float chance = (float) settings.chance;
    for (int k = 0; k < bins; ++k)
    {
        const int lo = std::max (0, k - half), hi = std::min (bins, k + half + 1);
        const float mean = (prefix[(std::size_t) hi] - prefix[(std::size_t) lo]) / (float) (hi - lo);
        const float f = std::sqrt (std::max (mean, 1.0e-6f) * std::max (o.evidence[(std::size_t) k], 1.0e-6f));
        o.trust[(std::size_t) k] = std::clamp (1.0f - chance / f, 0.0f, 1.0f);
    }
    if (settings.patience > 0.0)
        for (const auto& group : groups)
        {
            const double frames = count * settings.spacing * layout.hop / (0.6 * layout.size), n = group.unknowns / sources * sources;
            if (const float ready = (float) std::clamp ((frames / n - 1.0) / settings.patience, 0.0, 1.0); ready < 1.0f)
                for (int k = group.first; k < group.last; ++k)
                    o.trust[(std::size_t) k] *= ready;
        }
}

} // namespace zygote::repair
