#include "DSP/Neural/NeuralStage.h"

#include "DSP/Core/FastMath.h"

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
void NeuralStage::prepare (int maxBinsIn)
{
    maxBins = maxBinsIn;
    features.prepare (maxBins);
    for (auto* group : { &pastRe, &pastIm })
        for (auto& v : *group)
            v.assign ((std::size_t) maxBins * kHistory, 0.0f);
    for (auto* v : { &midRe, &midIm, &gain })
        v->assign ((std::size_t) maxBins, 0.0f);
    reset();
}

void NeuralStage::setModel (std::shared_ptr<const NetworkModel> m) { net.prepare (std::move (m)); }

void NeuralStage::configure (const SpectralLayout& l) noexcept
{
    const bool changed = l.size != layout.size || l.hop != layout.hop || l.quality != layout.quality;
    layout = l;
    // In Live the network gets frames of its own, one per step (SpectralFrame::listenRe).
    auto heard = l;
    if (l.quality == Quality::Live)
        heard.hop *= 4;
    features.configure (heard);
    spacing = std::clamp ((int) std::lround (0.0053333 / l.hopSeconds()), 1, (kHistory - 1) / (NetworkModel::kOrder - 1));
    delay = delayFrames (l.quality);
    features.setAhead (delay > 0);
    if (changed)
        reset();
}

void NeuralStage::reset() noexcept
{
    features.reset();
    net.reset();
    for (auto* group : { &pastRe, &pastIm })
        for (auto& v : *group)
            std::fill (v.begin(), v.end(), 0.0f);
    std::fill (gain.begin(), gain.end(), 1.0f);
    at = 0;
    answered = false;
}

void NeuralStage::process (SpectralFrame& frame, float limit) noexcept
{
    const int bins = layout.bins;
    at = (at + 1) % kHistory;
    for (int c = 0; c < frame.channels; ++c)
    {
        std::copy (frame.re[(std::size_t) c], frame.re[(std::size_t) c] + bins, pastRe[(std::size_t) c].begin() + (std::ptrdiff_t) at * maxBins);
        std::copy (frame.im[(std::size_t) c], frame.im[(std::size_t) c] + bins, pastIm[(std::size_t) c].begin() + (std::ptrdiff_t) at * maxBins);
    }
    const float* listenRe = frame.re[0];
    const float* listenIm = frame.im[0];
    if (frame.channels == 2)
    {
        for (int k = 0; k < bins; ++k)
        {
            midRe[(std::size_t) k] = 0.5f * (frame.re[0][k] + frame.re[1][k]);
            midIm[(std::size_t) k] = 0.5f * (frame.im[0][k] + frame.im[1][k]);
        }
        listenRe = midRe.data();
        listenIm = midIm.data();
    }
    if (delay == 0)
    {
        listenRe = frame.listenRe;
        listenIm = frame.listenIm;
    }
    if (listenRe != nullptr && features.push (listenRe, listenIm))
    {
        net.run (features.get(), features.low());
        features.bands().spread (net.bandGains(), gain.data());
        answered = true;
    }

    const float wet = 1.0f - limit;
    // The filter over five frames fits the window it was trained with: gains alone in Live.
    const bool filtered = delay > 0 && answered && net.get() != nullptr && net.get()->kind == NetworkModel::Kind::Voice;
    constexpr int kLow = NetworkModel::kLow, kOrder = NetworkModel::kOrder;
    const float a = filtered ? net.amount() : 0.0f, b = 1.0f - a;
    const int low = filtered ? std::min (kLow, bins) : 0;
    for (int c = 0; c < frame.channels; ++c)
    {
        const float* xr = frameRe (c, delay);
        const float* xi = frameIm (c, delay);
        float* yr = frame.re[(std::size_t) c];
        float* yi = frame.im[(std::size_t) c];
        for (int k = low; k < bins; ++k)
        {
            const float g = limit + wet * gain[(std::size_t) k];
            yr[k] = g * xr[k];
            yi[k] = g * xi[k];
        }
        if (low == 0)
            continue;
        // Bins below 6 kHz: the filter over five frames, mixed with the band gain.
        for (int k = 0; k < low; ++k)
        {
            const float g = limit + wet * b * gain[(std::size_t) k];
            yr[k] = g * xr[k];
            yi[k] = g * xi[k];
        }
        for (int i = 0; i < kOrder; ++i)
        {
            const float* qr = net.filter() + (std::ptrdiff_t) (2 * i) * kLow;
            const float* qi = qr + kLow;
            const float* pr = frameRe (c, i * spacing);
            const float* pi = frameIm (c, i * spacing);
            const float s = wet * a;
            for (int k = 0; k < low; ++k)
            {
                yr[k] += s * (qr[k] * pr[k] - qi[k] * pi[k]);
                yi[k] += s * (qr[k] * pi[k] + qi[k] * pr[k]);
            }
        }
    }
}

void NetworkModule::prepareNetwork (int maxBinsIn)
{
    stage.prepare (maxBinsIn);
    for (auto* group : { &netRe, &netIm })
        for (auto& v : *group)
            v.assign ((std::size_t) maxBinsIn, 0.0f);
    for (auto* v : { &leftPower, &fullPower })
        v->assign ((std::size_t) maxBinsIn, 0.0f);
    running.assign ((std::size_t) (2 * maxBinsIn + 2), 0.0f);
}

void NetworkModule::answer (SpectralFrame& frame, int bins, double reductionDb) noexcept
{
    stage.process (frame, (float) std::pow (10.0, -reductionDb / 20.0));
    finish (frame, bins);
}

void NetworkModule::combine (SpectralFrame& frame, int bins, const Shares& shares) noexcept
{
    // How much the DSP left, around every bin: three neighbours on each side, and the frames before with half the weight.
    constexpr int kSide = 3;
    float* after = running.data();
    float* before = after + bins + 1;
    after[0] = before[0] = 0.0f;
    for (int k = 0; k < bins; ++k)
    {
        float a = 0.0f, b = 0.0f;
        for (int c = 0; c < frame.channels; ++c)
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
        leftPower[i] = 0.5f * leftPower[i] + 0.5f * std::max (0.0f, after[hi] - after[lo]);
        fullPower[i] = 0.5f * fullPower[i] + 0.5f * std::max (0.0f, before[hi] - before[lo]);
        const float left = fastLog2 ((leftPower[i] + 1.0e-20f) / (fullPower[i] + 1.0e-20f)) * scale + 1.0f;
        const float w = shares.unsure + (shares.sure - shares.unsure) * std::clamp (left, 0.0f, 1.0f);
        for (int c = 0; c < frame.channels; ++c)
        {
            float& re = frame.re[(std::size_t) c][k];
            float& im = frame.im[(std::size_t) c][k];
            re = w * re + (1.0f - w) * netRe[(std::size_t) c][i];
            im = w * im + (1.0f - w) * netIm[(std::size_t) c][i];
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
void NetworkModule::finish (SpectralFrame& frame, int bins) noexcept
{
    double before = 1.0e-20, after = 1.0e-20;
    for (int c = 0; c < frame.channels; ++c)
    {
        const float* xr = stage.originalRe (c);
        const float* xi = stage.originalIm (c);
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
