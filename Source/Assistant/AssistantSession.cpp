#include "Assistant/AssistantSession.h"

namespace zygote
{
void AssistantSession::prepare (double sampleRate)
{
    const juce::ScopedLock guard (lock); // the host may call this from another thread than listen()
    if (std::abs (sampleRate - fs) > 0.5 && owned != nullptr)
    {
        ring.store (nullptr, std::memory_order_release);
        owned = std::make_unique<Ring> ((int) (kSeconds * 1.05 * sampleRate));
        ring.store (owned.get(), std::memory_order_release);
    }
    else if (owned != nullptr)
        owned->written.store (0, std::memory_order_release);
    fs = sampleRate;
    silent = 0;
}

void AssistantSession::listen()
{
    const juce::ScopedLock guard (lock);
    if (owned == nullptr)
    {
        owned = std::make_unique<Ring> ((int) (kSeconds * 1.05 * fs));
        ring.store (owned.get(), std::memory_order_release); // the audio thread sees it complete or not at all
    }
}

void AssistantSession::push (const float* const* in, int channels, const float* const* side, int n) noexcept
{
    auto* r = ring.load (std::memory_order_acquire);
    if (r == nullptr)
        return;
    float top = 0.0f;
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < n; ++i)
            top = std::max (top, std::abs (in[c][i]));
    silent = top < 1.0e-6f ? std::min (silent + n, 1 << 30) : 0;
    if (silent > (int) (0.5 * fs))
        return;
    const auto at = r->written.load (std::memory_order_relaxed);
    const float* source[4] = { in[0], in[channels > 1 ? 1 : 0], side != nullptr ? side[0] : nullptr, side != nullptr ? side[1] : nullptr };
    for (int c = 0; c < 4; ++c)
    {
        float* out = r->samples.data() + (std::ptrdiff_t) c * r->capacity;
        for (int i = 0; i < n; ++i)
            std::atomic_ref<float> (out[(at + i) % r->capacity]).store (source[c] != nullptr ? source[c][i] : 0.0f, std::memory_order_relaxed);
    }
    r->stereo.store (channels > 1, std::memory_order_relaxed);
    r->side.store (side != nullptr, std::memory_order_relaxed);
    r->written.store (at + n, std::memory_order_release);
}

double AssistantSession::secondsHeard() const noexcept
{
    const juce::ScopedLock guard (lock); // prepare() may replace the ring
    const auto* r = ring.load (std::memory_order_acquire);
    return r == nullptr ? 0.0 : std::min (kSeconds, (double) r->written.load (std::memory_order_acquire) / fs);
}

bool AssistantSession::start (const repair::ParamSet& settings, const Networks& networks)
{
    const juce::ScopedLock guard (lock);
    auto* r = ring.load (std::memory_order_acquire);
    if (r == nullptr || isThreadRunning() || secondsHeard() < kLeast)
        return false;
    const auto total = r->written.load (std::memory_order_acquire);
    // A twentieth of the ring is left out: the audio thread may be writing there meanwhile.
    const int n = (int) std::min<std::int64_t> (total, (std::int64_t) (kSeconds * fs));
    for (int c = 0; c < 4; ++c)
    {
        auto& a = audio[(std::size_t) c];
        a.resize ((std::size_t) n);
        float* in = r->samples.data() + (std::ptrdiff_t) c * r->capacity;
        for (int i = 0; i < n; ++i)
            a[(std::size_t) i] = std::atomic_ref<float> (in[(total - n + i) % r->capacity]).load (std::memory_order_relaxed);
    }
    audioStereo = r->stereo.load (std::memory_order_relaxed);
    audioSide = r->side.load (std::memory_order_relaxed) && std::any_of (audio[2].begin(), audio[2].end(), [] (float v) { return std::abs (v) > 1.0e-5f; });
    audioRate = fs;
    base = settings;
    assistant.networks = networks;
    assistant.threads = juce::jlimit (1, 4, juce::SystemStats::getNumCpus() / 3);
    done.store (0.0f);
    report = nullptr;
    return startThread (juce::Thread::Priority::low);
}

void AssistantSession::cancel()
{
    signalThreadShouldExit();
    stopThread (4000);
}

void AssistantSession::run()
{
    const float* x[2] { audio[0].data(), audio[1].data() };
    const float* s[2] { audio[2].data(), audio[3].data() };
    auto r = std::make_unique<repair::AssistantReport> (assistant.run (x, audioStereo ? 2 : 1, (int) audio[0].size(), audioRate, audioSide ? s : nullptr, base, [this] (float p) {
        done.store (p, std::memory_order_relaxed);
        return ! threadShouldExit();
    }));
    if (r->valid)
    {
        const juce::ScopedLock guard (lock);
        report = std::move (r);
    }
}

std::unique_ptr<repair::AssistantReport> AssistantSession::takeReport()
{
    const juce::ScopedLock guard (lock);
    return std::move (report);
}

} // namespace zygote
