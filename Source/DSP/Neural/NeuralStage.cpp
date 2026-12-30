#include "DSP/Neural/NeuralStage.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Tune.h"

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
void NeuralStage::prepare (int maxBinsIn, bool second)
{
    maxBins = maxBinsIn;
    for (auto* group : { &secondRe, &secondIm })
        for (auto& v : *group)
            v.assign (second ? (std::size_t) maxBins * kHistory : 0, 0.0f);
    for (auto& way : share)
        for (auto& v : way)
            v.assign (second ? (std::size_t) maxBins : 0, 1.0f);
    for (auto* group : { &gain, &rest })
        for (auto& way : *group)
            for (auto& v : way)
                v.assign ((std::size_t) maxBins, 0.0f);
    for (auto& f : features)
        f.prepare (maxBins);
    for (auto* group : { &pastRe, &pastIm })
        for (auto& v : *group)
            v.assign ((std::size_t) maxBins * kHistory, 0.0f);
    for (auto* v : { &midRe, &midIm, &otherRe, &otherIm })
        v->assign ((std::size_t) maxBins, 0.0f);
    reset();
}

void NeuralStage::setModels (const NetworkSet& set)
{
    for (std::size_t q = 0; q < nets.size(); ++q)
        if (nets[q][0].get() != set[q].get())
            for (auto& n : nets[q])
                n.prepare (set[q]);
    const auto& studio = set[(std::size_t) Quality::Studio];
    const auto twice = studio != nullptr && studio->kind == NetworkModel::Kind::Grid && studio->grid.pace == kWays && ! studio->closes() ? studio : nullptr;
    if (shifted[0].get() != twice.get())
        for (auto& n : shifted)
            n.prepare (twice);
    used = again = nullptr; // until configure()
}

void NeuralStage::configure (const SpectralLayout& l) noexcept
{
    const bool changed = l.size != layout.size || l.hop != layout.hop || l.quality != layout.quality || l.turn != layout.turn;
    layout = l;
    const int p = place (l.wanted, l.music);
    auto* const before = used;
    used = p < 0 ? nullptr : &nets[(std::size_t) p];
    again = p == (int) Quality::Studio && shifted[0].ready() && ZR_TUNED (nnTwice, 1.0) > 0.5 ? &shifted : nullptr;
    listening = listens (l.wanted, l.music);
    // In Live such a network gets frames of its own, one per step (SpectralFrame::listenRe).
    auto heard = l;
    if (listening)
        heard.hop *= 4;
    for (auto& f : features)
        f.configure (heard, used != nullptr && (*used)[0].get()->kind == NetworkModel::Kind::Grid);
    spacing = std::clamp ((int) std::lround (0.0053333 / l.hopSeconds()), 1, (kHistory - 1) / (NetworkModel::kOrder - 1));
    delay = delayFrames (l.wanted, l.music);
    for (auto& f : features)
    {
        f.setAhead (delay > 0);
        f.setHeights (used != nullptr && (*used)[0].get()->hearsHeights());
        f.setTurns (used != nullptr && (*used)[0].get()->hearsTurns());
        f.setPitch (used != nullptr && (*used)[0].get()->hearsPitch());
        f.setLows (used != nullptr && (*used)[0].get()->hearsLows(), delay - Lows::kSide);
    }
    if (changed || before != used)
        reset();
}

void NeuralStage::reset() noexcept
{
    for (auto& f : features)
        f.reset();
    for (auto& pair : nets)
        for (auto& n : pair)
            n.reset (layout.turn);
    for (auto& n : shifted)
        n.reset (1 - layout.turn);
    for (auto* group : { &pastRe, &pastIm, &secondRe, &secondIm })
        for (auto& v : *group)
            std::fill (v.begin(), v.end(), 0.0f);
    for (auto& way : rest)
        for (auto& v : way)
            std::fill (v.begin(), v.end(), 0.0f);
    for (auto* group : { &gain, &share })
        for (auto& way : *group)
            for (auto& g : way)
                std::fill (g.begin(), g.end(), 1.0f);
    at = 0;
    answered = { false, false };
    apart = false;
    twins = true;
}

void NeuralStage::part() noexcept
{
    twins = false;
    features[1] = features[0]; // the sizes are the same: nothing is allocated
    (*used)[1] = (*used)[0];
    if (again != nullptr)
        (*again)[1] = (*again)[0];
    for (auto* group : { &gain, &share, &rest })
        for (auto& way : *group)
            way[1] = way[0];
    answered[1] = answered[0];
}

void NeuralStage::process (SpectralFrame& frame, float limit, const Second* second) noexcept
{
    if (used == nullptr)
        return;
    const std::array<Pair*, kWays> pairs { used, again };
    const std::size_t ways = again != nullptr ? kWays : 1;
    const bool two = hasAid() && second != nullptr && ! secondRe[0].empty(), told = second != nullptr && (*used)[0].get()->hasGuide();
    const int bins = layout.bins;
    at = (at + 1) % kHistory;
    for (int c = 0; c < frame.channels; ++c)
    {
        std::copy (frame.re[(std::size_t) c], frame.re[(std::size_t) c] + bins, pastRe[(std::size_t) c].begin() + (std::ptrdiff_t) at * maxBins);
        std::copy (frame.im[(std::size_t) c], frame.im[(std::size_t) c] + bins, pastIm[(std::size_t) c].begin() + (std::ptrdiff_t) at * maxBins);
        if (two)
        {
            std::copy (second->re[(std::size_t) c], second->re[(std::size_t) c] + bins, secondRe[(std::size_t) c].begin() + (std::ptrdiff_t) at * maxBins);
            std::copy (second->im[(std::size_t) c], second->im[(std::size_t) c] + bins, secondIm[(std::size_t) c].begin() + (std::ptrdiff_t) at * maxBins);
        }
    }
    // Through the window of Balanced there is something to hear in every fourth frame of Live only.
    const auto& hearRe = listening ? frame.listenRe : std::array<const float*, kMaxChannels> { frame.re[0], frame.re[1] };
    const auto& hearIm = listening ? frame.listenIm : std::array<const float*, kMaxChannels> { frame.im[0], frame.im[1] };
    apart = frame.channels == 2 && frame.context != nullptr && ! frame.context->linked;
    if (! apart)
        twins = true;
    else if (twins && hearRe[0] != nullptr)
    {
        const auto same = [bins] (const std::array<const float*, kMaxChannels>& v) { return std::equal (v[0], v[0] + bins, v[1]); };
        if (! same (hearRe) || ! same (hearIm) || ((two || told) && (! same (second->re) || ! same (second->im))))
            part();
    }
    const bool both = apart && ! twins, careful = frame.context != nullptr && frame.context->params != nullptr && frame.context->params->version() >= 4;
    for (auto& f : features)
        f.setCareful (careful);
    if (hearRe[0] != nullptr)
        for (std::size_t d = 0; d < (both ? 2u : 1u); ++d)
        {
            const float* re = hearRe[d];
            const float* im = hearIm[d];
            if (frame.channels == 2 && ! apart)
            {
                for (int k = 0; k < bins; ++k)
                {
                    midRe[(std::size_t) k] = 0.5f * (hearRe[0][k] + hearRe[1][k]);
                    midIm[(std::size_t) k] = 0.5f * (hearIm[0][k] + hearIm[1][k]);
                }
                re = midRe.data();
                im = midIm.data();
            }
            const bool step = features[d].push (re, im);
            if (features[d].begins()) // the faint noise of a silent track was no recording
                for (std::size_t w = 0; w < ways; ++w)
                    (*pairs[w])[d].forget();
            if (step)
            {
                if (two)
                {
                    const float* a = second->re[d];
                    const float* b = second->im[d];
                    if (frame.channels == 2 && ! apart)
                    {
                        for (int k = 0; k < NetworkModel::kLow; ++k)
                        {
                            midRe[(std::size_t) k] = 0.5f * (second->re[0][k] + second->re[1][k]);
                            midIm[(std::size_t) k] = 0.5f * (second->im[0][k] + second->im[1][k]);
                        }
                        a = midRe.data();
                        b = midIm.data();
                    }
                    features[d].addFurther (0, a, b);
                }
                if (told)
                {
                    static constexpr std::array<float, (std::size_t) NetworkModel::kLow> kSilence {};
                    std::array<float, (std::size_t) NetworkModel::kLow> gone;
                    const bool middle = frame.channels == 2 && ! apart;
                    for (int k = 0; k < NetworkModel::kLow; ++k)
                    {
                        const float x = (middle ? 0.5f * (second->re[0][k] + second->re[1][k]) : second->re[d][k]) - re[k], y = (middle ? 0.5f * (second->im[0][k] + second->im[1][k]) : second->im[d][k]) - im[k];
                        gone[(std::size_t) k] = x * x + y * y;
                    }
                    features[d].addGuides (second->side != nullptr ? second->side : kSilence.data(), gone.data());
                }
                for (std::size_t w = 0; w < ways; ++w)
                {
                    auto& net = (*pairs[w])[d];
                    net.run (features[d].get(), features[d].low(), features[d].pitchPicture(), features[d].linesOfLows());
                    features[d].bands().spread (net.bandGains(), gain[w][d].data());
                    if (two)
                        features[d].bands().spread (net.shares(), share[w][d].data());
                    if (net.get()->sparesBands())
                        features[d].bands().spread (net.untouched(), rest[w][d].data());
                }
                answered[d] = true;
            }
        }

    for (int c = 0; c < frame.channels; ++c)
    {
        const auto d = (std::size_t) (both ? c : 0);
        // The filter over some frames fits only the window it was trained with.
        const bool filtered = ! listening && answered[d];
        float* yr = frame.re[(std::size_t) c];
        float* yi = frame.im[(std::size_t) c];
        for (std::size_t w = 0; w < ways; ++w)
        {
            const auto& net = (*pairs[w])[d];
            const float* part = two ? share[w][d].data() : nullptr;
            float* re = w == 0 ? yr : otherRe.data();
            float* im = w == 0 ? yi : otherIm.data();
            apply (net, gain[w][d].data(), part, filtered, limit, c, delay, re, im);
            if (filtered && net.get()->hearsLows())
                deepen (net.lows(), limit, c, re, im);
            if (net.get()->sparesBands())
                spare (rest[w][d].data(), part, limit, c, re, im);
            if (net.get()->closes())
                close (gain[w][d].data(), limit, c, re, im);
        }
        if (ways > 1)
            for (int k = 0; k < bins; ++k)
            {
                yr[k] = 0.5f * (yr[k] + otherRe[(std::size_t) k]);
                yi[k] = 0.5f * (yi[k] + otherIm[(std::size_t) k]);
            }
    }
}

void NeuralStage::pass (SpectralFrame& frame) noexcept
{
    if (used == nullptr)
        return;
    at = (at + 1) % kHistory;
    for (int c = 0; c < frame.channels; ++c)
    {
        const auto i = (std::size_t) c;
        float* re = frame.re[i];
        float* im = frame.im[i];
        std::copy (re, re + layout.bins, pastRe[i].begin() + (std::ptrdiff_t) at * maxBins);
        std::copy (im, im + layout.bins, pastIm[i].begin() + (std::ptrdiff_t) at * maxBins);
        std::copy (frameRe (c, delay), frameRe (c, delay) + layout.bins, re);
        std::copy (frameIm (c, delay), frameIm (c, delay) + layout.bins, im);
    }
}

void NeuralStage::spare (const float* r, const float* w, float limit, int c, float* yr, float* yi) const noexcept
{
    const float* xr = frameRe (c, delay);
    const float* xi = frameIm (c, delay);
    if (w == nullptr)
    {
        for (int k = 0; k < layout.bins; ++k)
        {
            yr[k] += r[k] * (xr[k] - yr[k]);
            yi[k] += r[k] * (xi[k] - yi[k]);
        }
        return;
    }
    const auto place = (std::ptrdiff_t) ((at + kHistory - delay) % kHistory) * maxBins;
    const float* sr = secondRe[(std::size_t) c].data() + place;
    const float* si = secondIm[(std::size_t) c].data() + place;
    for (int k = 0; k < layout.bins; ++k)
    {
        // `limit` of the first version always remains, as in the answer itself.
        const float a = limit + (1.0f - limit) * w[k], b = 1.0f - a;
        yr[k] += r[k] * (a * xr[k] + b * sr[k] - yr[k]);
        yi[k] += r[k] * (a * xi[k] + b * si[k] - yi[k]);
    }
}

void NeuralStage::deepen (const float* values, float limit, int c, float* yr, float* yi) const noexcept
{
    const auto& t = Lows::tables();
    const float wet = 1.0f - limit;
    std::array<float, (std::size_t) Lows::kTaps> hr, hi;
    const float* xr = frameRe (c, delay);
    const float* xi = frameIm (c, delay);
    for (int k = 0; k < Lows::kBins; ++k)
    {
        t.filter (values, k, hr.data(), hi.data());
        float a = 0.0f, b = 0.0f;
        for (int i = 0; i < Lows::kTaps; ++i)
        {
            const float x = frameRe (c, delay - Lows::kSide + i)[k], y = frameIm (c, delay - Lows::kSide + i)[k];
            a += hr[(std::size_t) i] * x - hi[(std::size_t) i] * y;
            b += hr[(std::size_t) i] * y + hi[(std::size_t) i] * x;
        }
        const float trust = values[Lows::kLines + k];
        yr[k] += trust * (limit * xr[k] + wet * a - yr[k]);
        yi[k] += trust * (limit * xi[k] + wet * b - yi[k]);
    }
}

void NeuralStage::close (const float* g, float limit, int c, float* yr, float* yi) const noexcept
{
    constexpr float kKnee = 0.3f; // chain.py, KNEE
    const float* xr = frameRe (c, delay);
    const float* xi = frameIm (c, delay);
    for (int k = 0; k < layout.bins; ++k)
    {
        const float r = std::min (1.0f, g[k] * (1.0f / kKnee)), s = r * r, ar = limit * xr[k], ai = limit * xi[k];
        yr[k] = ar + s * (yr[k] - ar);
        yi[k] = ai + s * (yi[k] - ai);
    }
}

void NeuralStage::apply (const NetworkState& answer, const float* g40, const float* w, bool filtered, float limit, int c, int back, float* yr, float* yi) const noexcept
{
    constexpr int kLow = NetworkModel::kLow;
    const int bins = layout.bins, taps = answer.get()->taps(), tap = answer.get()->firstTap();
    const float wet = 1.0f - limit, a = filtered && taps > 0 ? answer.amount() : 0.0f, b = 1.0f - a;
    const int low = filtered && taps > 0 ? std::min (kLow, bins) : 0;
    const bool two = w != nullptr;
    const float* xr = frameRe (c, back);
    const float* xi = frameIm (c, back);
    const float* const sr = two ? secondRe[(std::size_t) c].data() + (std::ptrdiff_t) ((at + kHistory - back) % kHistory) * maxBins : nullptr;
    const float* const si = two ? secondIm[(std::size_t) c].data() + (std::ptrdiff_t) ((at + kHistory - back) % kHistory) * maxBins : nullptr;
    if (two)
        for (int k = low; k < bins; ++k)
        {
            const float g = wet * g40[k], u = w[k], v = 1.0f - u;
            yr[k] = limit * xr[k] + g * (u * xr[k] + v * sr[k]);
            yi[k] = limit * xi[k] + g * (u * xi[k] + v * si[k]);
        }
    else
        for (int k = low; k < bins; ++k)
        {
            const float g = limit + wet * g40[k];
            yr[k] = g * xr[k];
            yi[k] = g * xi[k];
        }
    if (low == 0)
        return;
    // Bins below 6 kHz: the filter, mixed with the band gain.
    for (int k = 0; k < low; ++k)
    {
        const float g = limit + wet * b * g40[k];
        yr[k] = g * xr[k];
        yi[k] = g * xi[k];
    }
    // A partial of a voice goes on turning from step to step, by an angle that depends on its exact frequency. The phase of the sum of all
    // products of a frame with the one before it is the best estimate of that angle for one partial in noise.
    const bool turning = answer.get()->filterTurns();
    // What no filter can make of these frames the network may add, on their scale. If it knows phases only against each other, against the
    // phase of the frames, turned to the answered one and added up.
    const bool adding = answer.get()->adds();
    alignas (32) float ur[kLow], ui[kLow], tr[kLow], ti[kLow], size[kLow], er[kLow], ei[kLow];
    if (adding)
        for (auto* v : { size, er, ei })
            std::fill (v, v + low, 0.0f);
    if (turning)
    {
        std::fill (ur, ur + low, 0.0f);
        std::fill (ui, ui + low, 0.0f);
        for (int i = 0; i < taps; ++i)
        {
            const float *pr = frameRe (c, (tap + i) * spacing), *pi = frameIm (c, (tap + i) * spacing), *qr = frameRe (c, (tap + i + 1) * spacing), *qi = frameIm (c, (tap + i + 1) * spacing);
            for (int k = 0; k < low; ++k)
            {
                ur[k] += pr[k] * qr[k] + pi[k] * qi[k];
                ui[k] += pi[k] * qr[k] - pr[k] * qi[k];
            }
        }
        for (int k = 0; k < low; ++k)
        {
            const float g = 1.0f / std::max (std::sqrt (ur[k] * ur[k] + ui[k] * ui[k]), 1.0e-9f);
            ur[k] *= g;
            ui[k] *= g;
        }
    }
    for (int i = 0; i < taps + (two ? 1 : 0); ++i)
    {
        const float* qr = answer.filter() + (std::ptrdiff_t) (2 * i) * kLow;
        const float* qi = qr + kLow;
        const float* pr = i < taps ? frameRe (c, (tap + i) * spacing) : sr;
        const float* pi = i < taps ? frameIm (c, (tap + i) * spacing) : si;
        const float s = wet * a;
        const int older = tap + i - answer.get()->delay (false); // steps before the answered frame
        if (turning && i < taps && older != 0)
        {
            std::copy (pr, pr + low, tr);
            std::copy (pi, pi + low, ti);
            const float way = older > 0 ? 1.0f : -1.0f;
            for (int j = 0; j < std::abs (older); ++j)
                for (int k = 0; k < low; ++k)
                {
                    const float x = tr[k], y = ti[k], v = way * ui[k];
                    tr[k] = x * ur[k] - y * v;
                    ti[k] = x * v + y * ur[k];
                }
            pr = tr;
            pi = ti;
        }
        for (int k = 0; k < low; ++k)
        {
            yr[k] += s * (qr[k] * pr[k] - qi[k] * pi[k]);
            yi[k] += s * (qr[k] * pi[k] + qi[k] * pr[k]);
        }
        if (adding && i < taps)
            for (int k = 0; k < low; ++k)
            {
                size[k] += pr[k] * pr[k] + pi[k] * pi[k];
                er[k] += pr[k];
                ei[k] += pi[k];
            }
    }
    if (adding)
    {
        const float* qr = answer.filter() + (std::ptrdiff_t) (2 * (taps + (two ? 1 : 0))) * kLow;
        const float* qi = qr + kLow;
        const float s = wet * a, part = 1.0f / (float) taps;
        for (int k = 0; k < low; ++k)
        {
            const float g = s * std::sqrt (size[k] * part + 1.0e-9f), h = turning ? g / std::max (std::sqrt (er[k] * er[k] + ei[k] * ei[k]), 1.0e-9f) : g;
            const float u = turning ? er[k] * h : h, v = turning ? ei[k] * h : 0.0f;
            yr[k] += qr[k] * u - qi[k] * v;
            yi[k] += qr[k] * v + qi[k] * u;
        }
    }
}

void NetworkModule::prepareNetwork (int maxBinsIn, bool second, bool family)
{
    answers.prepare (family ? maxBinsIn : 0, NetworkModel::kMaxDelay + 1);
    for (auto* group : { &answerPower, &waitingPower })
        for (auto& v : *group)
            v.assign ((std::size_t) (family ? maxBinsIn : 0), 0.0f);
    stage.prepare (maxBinsIn, second);
    for (auto* group : { &netRe, &netIm })
        for (auto& v : *group)
            v.assign ((std::size_t) maxBinsIn, 0.0f);
    for (auto* group : { &leftPower, &fullPower })
        for (auto& v : *group)
            v.assign ((std::size_t) maxBinsIn, 0.0f);
    running.assign ((std::size_t) (2 * maxBinsIn + 2), 0.0f);
}

void NetworkModule::resetNetwork() noexcept
{
    stage.reset();
    answers.reset();
    for (auto* group : { &answerPower, &waitingPower })
        for (auto& v : *group)
            std::fill (v.begin(), v.end(), 0.0f);
    workAlone();
}

bool NetworkModule::takeBefore (SpectralFrame& frame, int bins) noexcept
{
    const bool inARow = frame.context->params->version() >= 4 && ZR_TUNED (familyRow, 1.0) > 0.5; // see afterFamily()
    if (inARow || frame.beforeRe[0] == nullptr || ! stage.knowsAllVoices())
    {
        waiting = 0;
        return false;
    }
    answers.advance();
    for (int c = 0; c < frame.channels; ++c)
    {
        const auto i = (std::size_t) c;
        std::copy (frame.re[i], frame.re[i] + bins, answers.re (c));
        std::copy (frame.im[i], frame.im[i] + bins, answers.im (c));
        std::copy (frame.beforeRe[i], frame.beforeRe[i] + bins, frame.re[i]);
        std::copy (frame.beforeIm[i], frame.beforeIm[i] + bins, frame.im[i]);
    }
    waiting = std::min (waiting + 1, 1 << 20);
    return waiting > stage.lag();
}

void NetworkModule::joinBefore (SpectralFrame& frame, int bins, float prior) noexcept
{
    const float keep = stage.coefficient (0.0104), fresh = 1.0f - keep;
    const bool apart = stage.isApart();
    for (int d = 0; d < (apart ? 2 : 1); ++d)
    {
        const int from = apart ? d : 0, to = apart ? d + 1 : frame.channels;
        float* mine = answerPower[(std::size_t) d].data();
        float* other = waitingPower[(std::size_t) d].data();
        for (int k = 0; k < bins; ++k)
        {
            float a = 0.0f, b = 0.0f;
            for (int c = from; c < to; ++c)
            {
                const float yr = frame.re[(std::size_t) c][k], yi = frame.im[(std::size_t) c][k], lr = earlierRe (c)[k], li = earlierIm (c)[k];
                a += yr * yr + yi * yi;
                b += lr * lr + li * li;
            }
            mine[k] = keep * mine[k] + fresh * a;
            other[k] = keep * other[k] + fresh * b;
        }
        for (int c = from; c < to; ++c)
        {
            float* re = frame.re[(std::size_t) c];
            float* im = frame.im[(std::size_t) c];
            const float* lr = earlierRe (c);
            const float* li = earlierIm (c);
            for (int k = 0; k < bins; ++k)
            {
                const float m = mine[k] + 1.0e-20f, o = other[k] + 1.0e-20f, r = m / o, w = r * r / (prior + r * r); // share of the answer before
                re[k] += w * (lr[k] - re[k]);
                im[k] += w * (li[k] - im[k]);
            }
        }
    }
}

void NetworkModule::answer (SpectralFrame& frame, int bins, float limit) noexcept
{
    stage.process (frame, limit);
    finish (frame, bins);
}

void NetworkModule::combine (SpectralFrame& frame, int bins, const Shares& shares) noexcept
{
    // How much the DSP left, around every bin: three neighbours on each side, and the frames before with half the weight. Channels
    // that are not linked have a share each.
    constexpr int kSide = 3;
    const bool apart = stage.isApart();
    for (int d = 0; d < (apart ? 2 : 1); ++d)
    {
        const int from = apart ? d : 0, to = apart ? d + 1 : frame.channels;
        auto& leftOver = leftPower[(std::size_t) d];
        auto& full = fullPower[(std::size_t) d];
        float* after = running.data();
        float* before = after + bins + 1;
        after[0] = before[0] = 0.0f;
        for (int k = 0; k < bins; ++k)
        {
            float a = 0.0f, b = 0.0f;
            for (int c = from; c < to; ++c)
            {
                const float yr = frame.re[(std::size_t) c][k], yi = frame.im[(std::size_t) c][k], xr = stage.originalRe (c)[k], xi = stage.originalIm (c)[k];
                a += yr * yr + yi * yi;
                b += xr * xr + xi * xi;
            }
            after[k + 1] = after[k] + a;
            before[k + 1] = before[k] + b;
        }
        const float scale = 3.0103f / shares.range;
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            const int lo = std::max (0, k - kSide), hi = std::min (bins, k + kSide + 1);
            // Differences of running sums lose digits far below a loud bin; both suffer in the same way and never fall below zero.
            leftOver[i] = 0.5f * leftOver[i] + 0.5f * std::max (0.0f, after[hi] - after[lo]);
            full[i] = 0.5f * full[i] + 0.5f * std::max (0.0f, before[hi] - before[lo]);
            const float left = fastLog2 ((leftOver[i] + 1.0e-20f) / (full[i] + 1.0e-20f)) * scale + 1.0f;
            const float w = shares.unsure + (shares.sure - shares.unsure) * std::clamp (left, 0.0f, 1.0f);
            for (int c = from; c < to; ++c)
            {
                float& re = frame.re[(std::size_t) c][k];
                float& im = frame.im[(std::size_t) c][k];
                re = w * re + (1.0f - w) * netRe[(std::size_t) c][i];
                im = w * im + (1.0f - w) * netIm[(std::size_t) c][i];
            }
        }
    }
    finish (frame, bins);
}

/** frame: what the linear stage left of the original. */
void NetworkModule::multiply (SpectralFrame& frame, int bins, float share) noexcept
{
    for (int c = 0; c < frame.channels; ++c)
    {
        const float* xr = stage.originalRe (c);
        const float* xi = stage.originalIm (c);
        const float* nr = netRe[(std::size_t) c].data();
        const float* ni = netIm[(std::size_t) c].data();
        float* re = frame.re[(std::size_t) c];
        float* im = frame.im[(std::size_t) c];
        for (int k = 0; k < bins; ++k)
        {
            // Ratio of the two; a linear stage never raises a bin, so its magnitude stays below one.
            const float g = share / (xr[k] * xr[k] + xi[k] * xi[k] + 1.0e-20f);
            const float a = 1.0f - share + g * (re[k] * xr[k] + im[k] * xi[k]), b = g * (im[k] * xr[k] - re[k] * xi[k]);
            re[k] = nr[k] * a - ni[k] * b;
            im[k] = nr[k] * b + ni[k] * a;
        }
    }
    finish (frame, bins);
}

/** Meters, and the difference to the original when that is wanted. */
void NetworkModule::finish (SpectralFrame& frame, int bins, const std::array<const float*, kMaxChannels>& originalRe, const std::array<const float*, kMaxChannels>& originalIm) noexcept
{
    double before = 1.0e-20, after = 1.0e-20;
    for (int c = 0; c < frame.channels; ++c)
    {
        const float* xr = originalRe[(std::size_t) c];
        const float* xi = originalIm[(std::size_t) c];
        float* yr = frame.re[(std::size_t) c];
        float* yi = frame.im[(std::size_t) c];
        for (int k = 0; k < bins; ++k)
        {
            before += xr[k] * xr[k] + xi[k] * xi[k];
            after += yr[k] * yr[k] + yi[k] * yi[k];
        }
        if (frame.wantDetector)
            for (int k = 0; k < bins; ++k)
            {
                yr[k] = xr[k] - yr[k];
                yi[k] = xi[k] - yi[k];
            }
    }
    const float removed = (float) std::clamp (10.0 * std::log10 (before / after), 0.0, 60.0);
    meter.reductionDb.store (removed, std::memory_order_relaxed);
    meter.activity.store (std::min (1.0f, removed / 6.0f), std::memory_order_relaxed);
}
} // namespace zygote::repair
