#pragma once

#include "DSP/Core/Stft.h"
#include "DSP/Neural/NeuralStage.h"

#include <array>
#include <vector>

namespace zygote::repair
{
/** A network at work for a module that has no transform of its own: segments of the sound through the window of Balanced, the network,
    and segments back, to be added up by the module. In Live, for a network made for it, the windows of the engine in Live: a segment every 64 samples (at 48 kHz), of which
    only the newest 256 come back. prepare() allocates; the rest runs on the audio thread. */
class NeuralLane
{
public:
    /** second: the networks hear two versions of the recording. */
    void prepare (double sampleRate, bool second)
    {
        fs = sampleRate;
        length = transformSize (fs);
        fft.prepare (length);
        time.assign ((std::size_t) length, 0.0f);
        windows[0].design (length, length / 4, 0);
        windows[1].design (length, length / 16, length / 8);
        live = false;
        for (auto* group : { &firstRe, &firstIm })
            for (auto& v : *group)
                v.assign ((std::size_t) length / 2 + 1, 0.0f);
        for (auto* group : { &secondRe, &secondIm })
            for (auto& v : *group)
                v.assign (second ? (std::size_t) length / 2 + 1 : 0, 0.0f);
        stage.prepare (length / 2 + 1, second);
    }
    void setModels (const NetworkSet& set) { stage.setModels (set); }
    /** In Live only with a network that was made for it: the others look too far ahead. */
    [[nodiscard]] bool has (Quality q, bool music) const noexcept
    {
        const auto* m = stage.model (q, music);
        return m != nullptr && (q != Quality::Live || m->live);
    }
    void configure (Quality q, bool music) noexcept
    {
        SpectralLayout l;
        l.sampleRate = fs;
        live = q == Quality::Live;
        l.size = length;
        l.latency = window().latency;
        l.hop = window().hop;
        l.bins = length / 2 + 1;
        l.wanted = q;
        l.quality = live ? Quality::Live : Quality::Balanced;
        l.music = music;
        stage.configure (l);
    }
    void reset() noexcept { stage.reset(); }
    [[nodiscard]] int generation() const noexcept { return stage.generation(); }

    [[nodiscard]] int size() const noexcept { return length; }
    [[nodiscard]] int hop() const noexcept { return window().hop; }
    /** Samples between the end of a segment and the first sample that is complete when it has been added. */
    [[nodiscard]] int latency() const noexcept { return window().latency + stage.lag() * hop(); }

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
                time[(std::size_t) k] *= window().synthesis[(std::size_t) k];
            add (c, time.data(), stage.lag() * hop());
        }
    }

private:
    [[nodiscard]] const StftWindow& window() const noexcept { return windows[live ? 1 : 0]; }
    void forward (const float* x, std::vector<float>& re, std::vector<float>& im) noexcept
    {
        for (int k = 0; k < length; ++k)
            time[(std::size_t) k] = x[k] * window().analysis[(std::size_t) k];
        fft.forward (time.data(), re.data(), im.data());
    }

    NeuralStage stage;
    RealFft fft;
    double fs = 48000.0;
    int length = 1024;
    std::array<StftWindow, 2> windows; // of Balanced and of Live
    bool live = false;
    std::vector<float> time;
    std::array<std::vector<float>, kMaxChannels> firstRe, firstIm, secondRe, secondIm;
};
} // namespace zygote::repair
