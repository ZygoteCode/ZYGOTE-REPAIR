#pragma once

#include "DSP/Core/Fft.h"
#include "DSP/Neural/NeuralStage.h"

#include <array>
#include <vector>

namespace zygote::repair
{
/** A network at work for a module that has no transform of its own: segments of the sound through the window of Balanced, the network,
    and segments back, to be added up by the module. prepare() allocates; the rest runs on the audio thread. */
class NeuralLane
{
public:
    /** second: the networks hear two versions of the recording. */
    void prepare (double sampleRate, bool second)
    {
        fs = sampleRate;
        length = 1024; // as RepairEngine::layoutFor
        while (length * 48000.0 < 1024.0 * fs * 0.75)
            length *= 2;
        fft.prepare (length);
        window.resize ((std::size_t) length);
        time.assign ((std::size_t) length, 0.0f);
        for (int i = 0; i < length; ++i)
            window[(std::size_t) i] = (float) std::sqrt (0.5 - 0.5 * std::cos (kTwoPi * i / length));
        for (auto* group : { &firstRe, &firstIm })
            for (auto& v : *group)
                v.assign ((std::size_t) length / 2 + 1, 0.0f);
        for (auto* group : { &secondRe, &secondIm })
            for (auto& v : *group)
                v.assign (second ? (std::size_t) length / 2 + 1 : 0, 0.0f);
        stage.prepare (length / 2 + 1, second);
    }
    void setModels (const NetworkSet& set) { stage.setModels (set); }
    /** In Live a module keeps to what it can do within a few milliseconds. */
    [[nodiscard]] bool has (Quality q, bool music) const noexcept { return q != Quality::Live && stage.model (q, music) != nullptr; }
    void configure (Quality q, bool music) noexcept
    {
        SpectralLayout l;
        l.sampleRate = fs;
        l.size = l.latency = length;
        l.hop = length / 4;
        l.bins = length / 2 + 1;
        l.wanted = q;
        l.music = music;
        stage.configure (l);
    }
    void reset() noexcept { stage.reset(); }

    [[nodiscard]] int size() const noexcept { return length; }
    [[nodiscard]] int hop() const noexcept { return length / 4; }
    /** Samples between the end of a segment and the first sample that is complete when it has been added. */
    [[nodiscard]] int latency() const noexcept { return length + stage.lag() * hop(); }

    /** first: the newest size() samples of every channel; second: the same of the other version, or null. change (frame) may alter the answer in
        the spectrum; add (channel, samples, back) receives windowed samples for the segment that began `back` samples before this one. */
    template <typename Change, typename Add>
    void run (const std::array<const float*, kMaxChannels>& first, const std::array<const float*, kMaxChannels>* second, int channels, bool linked, const ModuleContext& context, Change&& change,
              Add&& add) noexcept
    {
        SpectralFrame frame;
        NeuralStage::Second other;
        ModuleContext own = context;
        own.linked = linked;
        frame.context = &own;
        frame.channels = channels;
        for (int c = 0; c < channels; ++c)
        {
            const auto i = (std::size_t) c;
            forward (first[i], firstRe[i], firstIm[i]);
            frame.re[i] = firstRe[i].data();
            frame.im[i] = firstIm[i].data();
            if (second != nullptr)
            {
                forward ((*second)[i], secondRe[i], secondIm[i]);
                other.re[i] = secondRe[i].data();
                other.im[i] = secondIm[i].data();
            }
        }
        stage.process (frame, 0.0f, second != nullptr ? &other : nullptr);
        change (frame, stage);
        for (int c = 0; c < channels; ++c)
        {
            fft.inverse (frame.re[(std::size_t) c], frame.im[(std::size_t) c], time.data());
            for (int k = 0; k < length; ++k)
                time[(std::size_t) k] *= 0.5f * window[(std::size_t) k]; // the squares of four overlapping windows sum to two
            add (c, time.data(), stage.lag() * hop());
        }
    }

private:
    void forward (const float* x, std::vector<float>& re, std::vector<float>& im) noexcept
    {
        for (int k = 0; k < length; ++k)
            time[(std::size_t) k] = x[k] * window[(std::size_t) k];
        fft.forward (time.data(), re.data(), im.data());
    }

    NeuralStage stage;
    RealFft fft;
    double fs = 48000.0;
    int length = 1024;
    std::vector<float> window, time;
    std::array<std::vector<float>, kMaxChannels> firstRe, firstIm, secondRe, secondIm;
};
} // namespace zygote::repair
