#pragma once

#include "DSP/Modules/Module.h"

#include <array>
#include <vector>

namespace zygote::repair
{
/** Z-BreathNet: probability that a frame of the shared voice analysis belongs to a breath. 37 values of a frame go through
    48 units, the results of frames up to 245 ms back (and, when the look-ahead allows it, 21 ms ahead) through 96 more.
    Trained by ML/zygote_ml/breath.py; the weights are in BreathModel.h. Some 100 000 multiplications per frame of 5.3 ms. The smaller networks of versions
    0.1 to 0.3 stay for the sessions of those versions. */
class BreathNet
{
public:
    static constexpr int kAhead = 4; // frames

    void reset() noexcept;
    /** ParamSet::version(): the network of an earlier version, 1 to 3 (0.1 to 0.3), or the present one. */
    void use (int version) noexcept;
    void push (const VoiceFrame& v) noexcept;
    /** Of the newest frame, from what came before it. */
    [[nodiscard]] float now() const noexcept;
    /** Of the frame `kAhead` frames ago. */
    [[nodiscard]] float ahead() const noexcept;

private:
    static constexpr int kInner = 48, kHistory = 64;
    int used = ParamSet::kNow;
    std::array<std::array<float, kInner>, kHistory> before {}, wide {}; // first layer of the two versions
    int count = 0;
};

/** Z-DEBREATH: finds breaths as events and turns them down (docs/mathematics/dsp_formulation.md, section 11).

    A small network tells breaths from consonants, room and voice frame by frame; an event is a stretch of such frames
    longer than the set minimum and shorter than a passage of noise. Natural brings loud breaths to a level under the voice, Controlled lowers all of
    them by the same amount, Remove replaces them with the tone of the room recorded in the same take. Edges next to
    the voice belong to the voice. Outside a breath the output is the delayed input, bit for bit. */
class DeBreath final : public TimeModule
{
public:
    void prepare (double sampleRate, int maxBlock) override;
    void reset() noexcept override;
    int configure (const ParamSet& p, Quality q, int freeLookahead) noexcept override;
    void process (float* const* x, int channels, int n, const ModuleContext& context) noexcept override;

private:
    static constexpr int kFrames = 1024; // power of two, about 5 s of decisions
    static constexpr float kUnknown = 1.0e9f;

    void decide (const VoiceFrame& v, double probability, std::int64_t frame, const ModuleContext& context) noexcept;
    /** end: the first frame after the candidate; frame: the newest one. */
    void finish (std::int64_t end, std::int64_t frame, bool intoVoice, const ModuleContext& context) noexcept;
    void captureRoomTone (const float* const* x, int channels, const VoiceFrame& v, float leastDb) noexcept;
    /** Level of the room when nobody makes a sound. level: of this frame, dB. */
    [[nodiscard]] double roomLevel (const VoiceFrame& v, double level, int version) noexcept;

    double fs = 48000.0;
    int hop = 256, latency = 0, lookahead = 0;
    int lag = 0; // frames between the newest one and the one that is decided
    std::array<float, kFrames> plan {};  // wanted reduction of each analysis frame, dB
    std::array<float, kFrames> above {}; // its level over that of the room, dB
    std::int64_t decided = 0;            // next analysis frame to look at
    std::int64_t start = -1, last = -1;  // running candidate
    std::int64_t opening = -1;           // frame in which the sound after a breath began
    int pitched = 0;                     // frames in a row with a pitch
    double levelSum = 0.0, noiseSum = 0.0, roomSum = 0.0, sureSum = 0.0;
    BreathNet net;
    std::array<float, 16> opinions {}; // of the network on the last frames, as they came
    int members = 0;
    bool confirmed = false, rejected = false;
    float wantedDb = 0.0f;
    std::array<float, 8> quietest {}; // noise floor of the shared analysis, lowest of every second
    int second = 0, inSecond = 0, whole = 0; // whole: frames since the recording began or came back
    int silent = 0, sinceCut = 1 << 20, sinceEarlier = 1 << 20; // frames of silence in a row; frames since the last stretch of it, and since the one before
    std::array<double, 8> levels {}; // power of the last frames
    std::array<float, 8> past {};    // their level, dB

    std::array<std::vector<float>, kMaxChannels> line, tone;
    int pos = 0, toneLength = 0, toneWrite = 0, toneRead = 0, quiet = 0;
    bool toneReady = false;
    double reduction = 0.0, toneGain = 0.0, activity = 0.0;
};

} // namespace zygote::repair
