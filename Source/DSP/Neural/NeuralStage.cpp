#include "DSP/Neural/NeuralStage.h"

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
    features.configure (l);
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
    if (features.push (listenRe, listenIm))
    {
        net.run (features.get(), features.low());
        features.bands().spread (net.bandGains(), gain.data());
        answered = true;
    }

    const float wet = 1.0f - limit;
    const bool filtered = answered && net.get() != nullptr && net.get()->kind == NetworkModel::Kind::Voice;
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

void NetworkModule::answer (SpectralFrame& frame, int bins, double reductionDb) noexcept
{
    stage.process (frame, (float) std::pow (10.0, -reductionDb / 20.0));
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
