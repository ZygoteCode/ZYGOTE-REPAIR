#pragma once

#include "DSP/Core/Tune.h"
#include "DSP/Modules/Module.h"
#include "DSP/Neural/Features.h"
#include "DSP/Neural/Network.h"
#include "DSP/Spectral/SpectrumRing.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace zygote::repair
{
/** A network at work inside a spectral module (docs/architecture/neural_inference.md).

    It listens to the mean of the channels, or to each of them when they are not linked (two microphones in one file), and answers
    once per 256 samples (at 48 kHz): a gain for each of 40 bands, and for every bin below 6 kHz a complex filter over a few
    frames. Both are applied to each channel, so the stereo image stays. In Balanced the answer belongs to the frame two steps
    before the newest one, 10.7 ms of look-ahead; in Studio it may lie further back; in Live it belongs to the newest frame and
    holds for the three after it. Every quality can have a network of its own. Everything runs on the audio thread; nothing is
    allocated after prepare() and setModels().

    A network that thinks once for two frames has two ways to pair them. The networks made for Studio go both ways at once: every frame is
    answered as the first of a step and as the second of another one, each time with other neighbours, and the mean of the two answers counts.
    The mistakes they do not share are halved: PESQ +0.05 with noise and +0.04 in rooms against one way alone, for twice the load of the
    network. The networks since 0.3 go one way: their small gains close, and the mean of an open and a closed answer is the veil they were made to avoid (estimated votes on 24 voices
    in noise: 3.68 one way, 3.46 to 3.59 for five ways to join two). */
class NeuralStage
{
public:
    /** second: room for a second version of the recording. */
    void prepare (int maxBinsIn, bool second = false);
    /** The networks of the three qualities (null: none). Allocates; never while process() may run. */
    void setModels (const NetworkSet& set);
    /** The network that works in a quality: its own; without one that of Balanced, if it can. For music only the one made for it. */
    [[nodiscard]] const NetworkModel* model (Quality q, bool music) const noexcept { return place (q, music) < 0 ? nullptr : nets[(std::size_t) place (q, music)][0].get(); }
    /** In the layout given to configure(). */
    [[nodiscard]] bool ready() const noexcept { return used != nullptr; }
    void configure (const SpectralLayout& l) noexcept;
    void reset() noexcept;
    /** From the next configure() on the networks for work without a side-chain are used, where there are some. Their delay is that of the others: nobody has to plan again. */
    void setWithoutReference (bool yes) noexcept { withoutReference = yes; }

    /** Frames of the layout between the newest frame and the one process() gives back. */
    [[nodiscard]] int delayFrames (Quality q, bool music) const noexcept { return model (q, music) == nullptr ? 0 : model (q, music)->delay (q == Quality::Live); }
    /** The network wants SpectralFrame::listenRe: it was not trained for the frames of Live. */
    [[nodiscard]] bool listens (Quality q, bool music) const noexcept { return q == Quality::Live && model (q, music) != nullptr && ! model (q, music)->live; }

    /** Takes a frame and replaces it by the network's version of the frame delayFrames() before it. `limit`: how much of the
        original always remains (amplitude, 0 = none), as a reduction in dB would leave it. `second`: the same frame of a second
        version of the recording, for a network that hears two (NetworkModel::hasAid). */
    struct Second
    {
        std::array<const float*, kMaxChannels> re { nullptr, nullptr }, im { nullptr, nullptr };
        const float* side = nullptr; // power of the lowest 128 bins of the side-chain, for a network that hears it (NetworkModel::hasGuide); to that one re and im are the recording before the filter
    };
    void process (SpectralFrame& frame, float limit, const Second* second = nullptr) noexcept;
    /** The delay of process() alone: gives back the frame it would have answered, as it came. The network hears nothing meanwhile. */
    void pass (SpectralFrame& frame) noexcept;
    /** The network that works now hears the side-chain, and what was taken out before it. */
    [[nodiscard]] bool hasGuide() const noexcept { return used != nullptr && (*used)[0].get()->hasGuide(); }
    /** The network that works now hears two versions. */
    [[nodiscard]] bool hasAid() const noexcept { return used != nullptr && (*used)[0].get()->hasAid(); }

    /** The frame that process() answered as it had come in. */
    [[nodiscard]] const float* originalRe (int channel) const noexcept { return frameRe (channel, delay); }
    [[nodiscard]] const float* originalIm (int channel) const noexcept { return frameIm (channel, delay); }
    /** Probability that a voice sounds in the answered frame, in one of the channels at least. */
    [[nodiscard]] float presence() const noexcept { return used == nullptr ? 0.0f : (apart && ! twins ? std::max ((*used)[0].presence(), (*used)[1].presence()) : (*used)[0].presence()); }
    /** The network was trained for this very quality of Live: it can work without the signal processing beside it. */
    [[nodiscard]] bool madeForLive() const noexcept { return used != nullptr && (*used)[0].get()->live; }
    /** It was trained with whispering, robots, laughter and very loud noise: nobody has to speak for it. */
    [[nodiscard]] bool knowsAllVoices() const noexcept { return used != nullptr && (*used)[0].get()->kind == NetworkModel::Kind::Grid; }
    /** Of the network that works now (NetworkModel::generation), 0 without one. */
    [[nodiscard]] int generation() const noexcept { return used == nullptr ? 0 : (*used)[0].get()->generation; }
    /** The channels were answered one by one. */
    [[nodiscard]] bool isApart() const noexcept { return apart; }
    /** The network that works now thinks about every frame twice. */
    [[nodiscard]] bool thinksTwice() const noexcept { return again != nullptr; }
    [[nodiscard]] int lag() const noexcept { return delay; }
    /** The same in samples. */
    [[nodiscard]] int lagSamples() const noexcept { return delay * layout.hop; }
    [[nodiscard]] float coefficient (double tauSeconds) const noexcept { return layout.coefficient (tauSeconds); }

private:
    static constexpr int kHistory = NetworkModel::kMaxDelay + NetworkModel::kMaxTaps / 2 + 1; // in Live four steps of four frames, and the newest
    static constexpr int kWays = 2; // to pair the frames

    using Pair = std::array<NetworkState, kMaxChannels>;
    [[nodiscard]] int place (Quality q, bool music) const noexcept
    {
        if (music)
            return q != Quality::Live && nets[kForMusic][0].ready() ? (int) kForMusic : -1;
        if (const std::size_t own = kWithoutReference + (q == Quality::Live ? 0 : 1); withoutReference && nets[own][0].ready())
            return (int) own;
        if (nets[(std::size_t) q][0].ready())
            return (int) q;
        const auto* balanced = nets[1][0].get();
        return balanced != nullptr && (q == Quality::Studio || balanced->kind != NetworkModel::Kind::Grid) ? 1 : -1;
    }

    /** The channels differ from now on: the second one goes on with everything the first has heard. */
    void part() noexcept;
    /** What the last answer of a network makes of the frame `back` frames before the newest one. with, share: the second version of the
        recording, or null. */
    void apply (const NetworkState& answer, const float* bandGain, const float* share, bool filtered, float limit, int channel, int back, float* yr, float* yi) const noexcept;

    /** What the network calls good already passes as it came. rest: how much of every bin; w: with two versions of the recording, the share of the
        first one in what passes, or null. */
    void spare (const float* rest, const float* w, float limit, int channel, float* yr, float* yi) const noexcept;

    /** The gain of a band is the mean of `voice` and `nothing`, each as likely as the network thinks. In a pause and between the partials that mean is what
        listeners hear: a veil under and after the words, 40 dB down. What is let through less than -10 dB is let through less once more, by the square. gain: per
        bin; limit: what always remains of the original. */
    void close (const float* gain, float limit, int channel, float* yr, float* yi) const noexcept;

    /** The lowest 16 bins once more, through seventeen frames (Lows.h), as far as the network trusts that answer. values: 64 gains and 16 shares. */
    void deepen (const float* values, float limit, int channel, float* yr, float* yi) const noexcept;

    [[nodiscard]] const float* frameRe (int channel, int back) const noexcept { return pastRe[(std::size_t) channel].data() + (std::ptrdiff_t) ((at + kHistory - back) % kHistory) * maxBins; }
    [[nodiscard]] const float* frameIm (int channel, int back) const noexcept { return pastIm[(std::size_t) channel].data() + (std::ptrdiff_t) ((at + kHistory - back) % kHistory) * maxBins; }

    SpectralLayout layout;
    std::array<NetworkFeatures, kMaxChannels> features; // the second set works only while the channels are apart
    std::array<Pair, std::tuple_size_v<NetworkSet>> nets;
    Pair shifted; // the network of Studio once more, for the other way to pair the frames
    Pair *used = nullptr, *again = nullptr;
    int maxBins = 0, at = 0, delay = 0, spacing = 1;
    bool apart = false, listening = false, withoutReference = false;
    bool twins = true; // both channels have been the same so far (one voice on a stereo track): one network answers for both
    std::array<bool, kMaxChannels> answered { false, false };
    std::array<std::vector<float>, kMaxChannels> pastRe, pastIm, secondRe, secondIm;
    std::array<std::array<std::vector<float>, kMaxChannels>, kWays> gain, share, rest; // the last answers, spread over the bins
    std::vector<float> midRe, midIm, otherRe, otherIm;
};


/** Base of the spectral modules that have a network. */
class NetworkModule : public SpectralModule
{
public:
    void setNetworks (const NetworkSet& set) override { stage.setModels (set); }
    [[nodiscard]] bool hasNetwork (Quality q, bool music) const noexcept override { return stage.model (q, music) != nullptr; }
    [[nodiscard]] int networkDelay (Quality q, bool music) const noexcept override { return stage.delayFrames (q, music); }
    [[nodiscard]] bool networkListens (Quality q, bool music) const noexcept override { return stage.listens (q, music); }
    [[nodiscard]] float voicePresence() const noexcept override { return stage.ready() ? stage.presence() : -1.0f; }
    [[nodiscard]] const float* heardRe (int channel) const noexcept override { return handsOn ? stage.originalRe (channel) : nullptr; }
    [[nodiscard]] const float* heardIm (int channel) const noexcept override { return handsOn ? stage.originalIm (channel) : nullptr; }

protected:
    /** In Live the answer of a network that was not trained for it comes 8 ms late, too late for the beginning of a sound: then the
        signal processing always works beside it. (Measured on 24 recordings: +5.4 dB together, +4.9 dB each alone.) */
    [[nodiscard]] bool networkAlone (const SpectralLayout& l) const noexcept { return l.quality != Quality::Live || stage.madeForLive(); }
    /** In prepare() and reset(). family: the module works after others of its family (afterFamily). */
    void prepareNetwork (int maxBinsIn, bool second = false, bool family = false);
    void resetNetwork() noexcept;
    /** A frame without the network, or with one that belongs to no family. */
    void workAlone() noexcept
    {
        handsOn = false;
        waiting = 0;
    }

    /** De-Wind, De-Plosive and De-Noise take sounds of one family: gusts, bursts, noise. The network of each knows those of the others as well. What
        the first of them leaves is no recording any more, and the next one takes the traces for something: with wind and noise together PESQ +1.09
        after each other, +1.31 for De-Noise alone. So the next network hears the recording as the one before had heard it, and of the two answers the
        smaller one counts: +1.35. (Defects of different kinds, a room and noise, are better off one after the other.)
        That was so until version 0.3, and PESQ was the judge. The smaller of two answers also counts wherever one of the two has taken voice for noise: over seven kinds of recordings with wind
        and noise 0.54 dB of the voice that could be heard went that way, against 0.33 dB one after the other, with the same votes (3.82 and 3.80) and the words as easy to understand (ESTOI
        0.903 and 0.905). The networks of today leave no traces that another one could take for something. Since version 0.4 they work in a row.
        work(): the module with its network, on the frame. prior: see joinBefore(). */
    template <typename Work>
    void afterFamily (SpectralFrame& frame, int bins, float prior, Work&& work) noexcept
    {
        const bool joined = takeBefore (frame, bins);
        handsOn = stage.knowsAllVoices();
        if (! joined)
        {
            work();
            return;
        }
        const bool detector = std::exchange (frame.wantDetector, false);
        work();
        frame.wantDetector = detector;
        joinBefore (frame, bins, prior);
        finish (frame, bins, { earlierRe (0), earlierRe (1) }, { earlierIm (0), earlierIm (1) });
    }
    /** If a network of the family has worked on this frame, its answer waits, and the recording as it had heard it takes the place of the frame. False if
        there was none, or if its answer to the frame that comes out now is not at hand yet. */
    bool takeBefore (SpectralFrame& frame, int bins) noexcept;
    /** The waiting answer, at the time of the frame that comes out now. */
    [[nodiscard]] const float* earlierRe (int channel) noexcept { return answers.re (channel, stage.lag()); }
    [[nodiscard]] const float* earlierIm (int channel) noexcept { return answers.im (channel, stage.lag()); }
    /** Where one of the two answers leaves clearly less it counts almost alone, where they agree their mean. Judged by the power of every bin over ten
        milliseconds: in a single frame, before any overlap, a bin fluctuates, and the smaller of two would always be too small.
        prior: how much more the answer of this module weighs than the one before where both leave the same. The network of De-Noise has heard every kind of
        noise for four hours; in a street or outdoors that of De-Wind only adds to its errors where it is not clearly ahead. */
    void joinBefore (SpectralFrame& frame, int bins, float prior) noexcept;
    static constexpr float kNoisePrior = 10.0f;
    /** How much of the recording always remains with a limit of `reductionDb` (amplitude). At the end of its range, `most`, the control means everything: a recording that stays
        under the answer at -40 dB is a veil of its own. (The networks before 0.3 left more than that themselves; for them the number is a number.) */
    [[nodiscard]] float remains (double reductionDb, double most) const noexcept
    {
        return stage.generation() >= 3 && reductionDb > most - 0.05 ? 0.0f : (float) std::pow (10.0, -reductionDb / 20.0);
    }
    /** The answer of the network replaces the frame; `limit`: see remains(). Meters, and the detector output if wanted. */
    void answer (SpectralFrame& frame, int bins, float limit) noexcept;

    /** Share of the DSP in the common answer: `unsure` where it takes away `range` dB or more, `sure` where it takes nothing. */
    struct Shares
    {
        float unsure = 0.2f, sure = 0.8f, range = 4.0f;
    };
    /** Beside a network of version 0.2 the signal processing has little to add: on 16 recordings the network alone gained 8.5 dB, with the shares
        that were best for the network of 0.1 only 7.0, with these 8.3. */
    [[nodiscard]] static Shares trustedShares() noexcept { return { (float) ZR_TUNED (hyTrustUnsure, 0.1), (float) ZR_TUNED (hyTrustSure, 0.1), 4.0f }; }
    /** Hybrid: network and DSP answer the same frame, and their errors have little in common. Where the DSP takes away next to
        nothing the voice stands clear of the defect, and its answer is the safer one; where it takes away much, the network
        knows better what belongs to a voice. repair (frame) is the DSP of the module. */
    template <typename Dsp>
    void beside (SpectralFrame& frame, int bins, float limit, const Shares& shares, Dsp&& repair) noexcept
    {
        const bool detector = frame.wantDetector;
        const auto time = frame.time;
        frame.wantDetector = false;
        stage.process (frame, limit);
        for (int c = 0; c < frame.channels; ++c)
        {
            float* re = frame.re[(std::size_t) c];
            float* im = frame.im[(std::size_t) c];
            std::copy (re, re + bins, netRe[(std::size_t) c].begin());
            std::copy (im, im + bins, netIm[(std::size_t) c].begin());
            std::copy (stage.originalRe (c), stage.originalRe (c) + bins, re);
            std::copy (stage.originalIm (c), stage.originalIm (c) + bins, im);
        }
        frame.time = time - stage.lagSamples();
        repair (frame);
        frame.time = time;
        frame.wantDetector = detector;
        combine (frame, bins, shares);
    }

    /** Hybrid for a defect that a linear stage can take out with its phase (reverberation that follows from the past): the network
        listens to the recording as it came and decides what is left of every bin; `linear` (frame) says how much of the bin was
        predictable. The answer is the product, with `share` of the linear part. */
    template <typename Linear>
    void onTopOf (SpectralFrame& frame, int bins, float limit, float share, Linear&& linear) noexcept
    {
        const bool detector = frame.wantDetector;
        const auto time = frame.time;
        frame.wantDetector = false;
        stage.process (frame, limit);
        for (int c = 0; c < frame.channels; ++c)
        {
            float* re = frame.re[(std::size_t) c];
            float* im = frame.im[(std::size_t) c];
            std::copy (re, re + bins, netRe[(std::size_t) c].begin());
            std::copy (im, im + bins, netIm[(std::size_t) c].begin());
            std::copy (stage.originalRe (c), stage.originalRe (c) + bins, re);
            std::copy (stage.originalIm (c), stage.originalIm (c) + bins, im);
        }
        frame.time = time - stage.lagSamples();
        linear (frame);
        frame.time = time;
        frame.wantDetector = detector;
        multiply (frame, bins, share);
    }

    /** Meters of the answer now in the frame against the frame as it had come in, and the difference if that is wanted. */
    void finish (SpectralFrame& frame, int bins) noexcept { finish (frame, bins, { stage.originalRe (0), stage.originalRe (1) }, { stage.originalIm (0), stage.originalIm (1) }); }
    void finish (SpectralFrame& frame, int bins, const std::array<const float*, kMaxChannels>& originalRe, const std::array<const float*, kMaxChannels>& originalIm) noexcept;

    NeuralStage stage;
    bool handsOn = false; // the next network of the family may hear what this one has heard

private:
    void multiply (SpectralFrame& frame, int bins, float share) noexcept;
    void combine (SpectralFrame& frame, int bins, const Shares& shares) noexcept;

    std::array<std::vector<float>, kMaxChannels> netRe, netIm;
    std::array<std::vector<float>, kMaxChannels> leftPower, fullPower; // power after and before the DSP, averaged over neighbours and the last frames
    std::vector<float> running;
    SpectrumRing answers; // of the network before, waiting for the one of this module
    std::array<std::vector<float>, kMaxChannels> answerPower, waitingPower;
    int waiting = 0; // frames in it, one after the other
};
} // namespace zygote::repair
