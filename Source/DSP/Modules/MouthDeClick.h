#pragma once

#include "DSP/Core/Buffers.h"
#include "DSP/Core/Fft.h"
#include "DSP/Impulse/BaseRateRepair.h"
#include "DSP/Modules/Module.h"
#include "DSP/Modules/MouthFinder.h"
#include "DSP/Modules/SmackFinder.h"
#include "DSP/Neural/NeuralLane.h"

#include <array>
#include <vector>

namespace zygote::repair
{
/** Z-MOUTH DECLICK: lip smacks, saliva and tongue clicks (docs/mathematics/dsp_formulation.md, section 10).

    A mouth click is a burst of a few milliseconds above 1 kHz that takes back all of its rise: after it the sound is
    what it was before. That is the test: in 2.7 ms frames the level of eleven bands is compared with the upper
    quartile of both sides at two distances (clicks and longer smacks), next to a voice also with the frames one pitch
    period away. A consonant rises and stays up, a glottal pulse returns every period, so both fail the test. The
    excess, and only the excess, is taken out band by band; without a click the output is the delayed input, bit for
    bit.

    Neural Repair: the small network says where a click is, and the samples there are rebuilt from the voice on both sides: least squares under an autoregressive
    model with the pitch of the voice, in the region that explains the recording best (Impulse/ImpulseRepair.h). Clicks that hang together for longer than anybody can rebuild, and those
    that hardly stand above the voice, go to the large network, which acts nowhere but there. A frame that is made quieter keeps the click inside it, and the voice
    of the same 21 ms goes down with it; a sample that is rebuilt has never heard the click. On 798 clicks in 16 voices: in pauses -24 dB (0.2: -14), up to 20 dB over the
    voice -15 (-7).

    Since version 0.4 a second small network finds whole smacks (SmackFinder.h): as long as one lasts, every band goes down to the level the room has when nobody makes a sound. Of 229 smacks
    that people marked in dialogues, the click detector and the large network of version 0.3 took 10 dB off 26 in 100, and touched the words a hundred times a minute. The large network is gone, and
    with it 8 ms of latency.

    Version 0.2 of Neural Repair: a large network says what the voice was like without the click, and how sure it is that there was one. Only the difference is taken out, and only where
    it is sure. */
class MouthDeClick final : public TimeModule
{
public:
    void prepare (double sampleRate, int maxBlock) override;
    void reset() noexcept override;
    int configure (const ParamSet& p, Quality q, int freeLookahead) noexcept override;
    void process (float* const* x, int channels, int n, const ModuleContext& context) noexcept override;
    void setNetworks (const NetworkSet& set) override { lane.setModels (set); }
    [[nodiscard]] bool hasNetwork (Quality q, bool music) const noexcept override { return restoring || lane.has (q, music); }

private:
    static constexpr int kBands = 11, kFrames = 256; // frames kept, power of two (170 ms)
    static constexpr int kSteps = 64;                // steps of the finder of smacks

    struct Channel
    {
        SlidingWindow input;
        std::vector<float> fix;       // removed signal, ring of the size of the delay line
        std::vector<float> re, im;    // kFrames spectra
        std::vector<float> band;      // kFrames x (kBands + 1) levels in dB, the last one is 250 Hz .. 1 kHz
        std::vector<float> score;     // kFrames
        double usual = 0.0;           // how high the score usually gets
        std::int64_t eventStart = -1;
        std::int64_t eventEnd = -1;
        float eventPeak = 0.0f;
        // Neural Repair: the stretch of frames that belong to one click, as far as it has come
        std::int64_t firstOn = -1, lastOn = -1;
        bool tooLong = false; // more than can be rebuilt: a smack that is only lowered
        bool passed = false;  // it goes on after that, too: no smack
        MouthFinder finder;
        float odds = -20.0f; // of the frame that is judged now
        float best = 0.0f;   // highest score of the stretch
        std::vector<float> high; // kFrames levels of everything above 1 kHz, dB
        std::vector<float> other; // what the large network would take out, ring like `fix`
        std::vector<float> left;  // 1: that sample is the network's; 0: it is rebuilt
        float gate = 0.0f;        // how far the network may act where it is now
        // Whole smacks (0.4)
        SmackFinder smack;
        std::array<float, kSteps> opinion {};           // log-odds of the steps as they were judged
        std::array<bool, kFrames> rebuilt {};           // frames that touch a click whose samples are rebuilt: nothing is left to lower there
        std::array<bool, kFrames> stretched {};         // frames of a click that is too long for that
        std::array<std::array<float, kBands + 1>, 2> block {}; // power of every band in the last 16 frames, and in those that come
        int blocks = -1;                                // how many of them without silence
        Beginning beginning;
        std::array<std::array<float, kBands + 1>, 9> still {}; // lowest of them in every half second, dB, and in the one that runs; 200: none
        std::array<float, kBands + 1> came {};          // level of every band before the smack began, dB
        bool alone = false;                             // before it there was digital silence: a gate has opened for it
        std::int64_t since = -1;                        // frame in which it began
    };
    /** Lowers frame f to the room, as far as the opinions about it say; returns the depth in dB (<= 0). */
    float quieten (int c, std::int64_t f, float open, float deepest, float strength, const VoiceFrame& v) noexcept;
    /** How sure it is that frame f belongs to a smack, 0 to 1. */
    [[nodiscard]] float smacking (const Channel& c, std::int64_t f, const VoiceFrame& v) const noexcept;
    void listen (Channel& c) noexcept;
    void rebuild (float* const* x, int channels, int n, const ModuleContext& context) noexcept;
    void restore (float* const* x, int channels, int n, const ModuleContext& context) noexcept;
    /** The large network beside it: what the voice was like without a click, for the places where nothing can be rebuilt. share: of the difference that may go. */
    void help (int channels, const ModuleContext& context, float share) noexcept;
    void setThresholds (const ParamSet& p) noexcept;
    void score (int channels, std::int64_t judged, const VoiceFrame& v, bool adaptive) noexcept;
    /** The release of a T, a K or a P begins with the same spike as a click, but something as loud goes on behind it. How loud against the stretch, dB, 3 to 14 ms later. (A click right
        before something louder is hardly heard: nothing is lost by leaving it.) */
    [[nodiscard]] float goesOn (const Channel& c, std::int64_t newest) const noexcept;
    /** What was there 3 to 14 ms before the stretch, against its peak, dB. */
    [[nodiscard]] float cameBefore (const Channel& c) const noexcept;
    /** The score of the stretch is enough for what is around it. */
    [[nodiscard]] bool isOver (const Channel& c, std::int64_t newest) const noexcept;
    /** Lowers one frame to the level around it, as far as `open` says; returns the depth in dB (<= 0). */
    float lower (Channel& c, std::int64_t frame, float open, float deepest, float strength, float texture, bool& any) noexcept;
    void analyse (Channel& c) noexcept;
    float judge (const Channel& c, std::int64_t frame, const VoiceFrame& v) const noexcept;
    /** Log-odds of a network against what the controls ask for: above zero it is a click. */
    [[nodiscard]] float beyond (const Channel& c, std::int64_t frame, const VoiceFrame& v, float odds) const noexcept;
    /** Z-MouthNet: log-odds that the frame belongs to a click, from the level of every band now, before and after. */
    float ask (const Channel& c, std::int64_t frame, const VoiceFrame& v, double time) const noexcept;
    /** low: gain of everything below the first band, dB. */
    void repair (Channel& c, std::int64_t frame, const std::array<float, kBands>& gainDb, float low = 0.0f) noexcept;
    [[nodiscard]] const float* levels (const Channel& c, std::int64_t frame) const noexcept
    {
        return c.band.data() + (std::size_t) (frame & (kFrames - 1)) * (kBands + 1);
    }

    double fs = 48000.0;
    int size = 128, hop = 32, bins = 65, latency = 0, ahead = 8, behind = 27, fill = 0, ringSize = 0;
    std::int64_t frames = 0, clock = 0;
    double thresholdClick = 8, thresholdMouth = 8, thresholdSmack = 0, consonant = 0.6, breathing = 0.5;
    bool smacks = false; // whole smacks are found, too (0.4)
    int half = 0, inHalf = 0; // which half second runs, and its frames
    int lagging = 31, more = 0; // frames between the newest one and the one that is lowered; steps it knows beyond the next one
    bool network = true;
    RealFft fft;
    std::vector<float> window, scratch, workRe, workIm, gainCurve;
    std::array<int, kBands + 1> edges {};
    int bodyLow = 1, bodyHigh = 3;
    std::array<Channel, kMaxChannels> channel;
    double activity = 0.0;
    NeuralLane lane;
    bool rebuilding = false, restoring = false, helped = false;
    int wait = 0, laneFill = 0; // helped: samples the repair is held back to meet the network
    BaseRateRepair samples; // Neural Repair
    int longest = 480;      // samples of the longest event that is rebuilt
    float sure = 0.0f; // how open the gate of the last frame was
};

} // namespace zygote::repair
