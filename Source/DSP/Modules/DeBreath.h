#pragma once

#include "DSP/Modules/Module.h"

#include <array>
#include <vector>

namespace zygote::repair
{
/** Z-DEBREATH: finds breaths as events and turns them down (docs/mathematics/dsp_formulation.md, section 11).

    A breath is a noise-like, unvoiced stretch well below the voice and above the room, longer than a consonant and
    shorter than a passage of noise. Natural brings loud breaths to a level under the voice, Controlled lowers all of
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

    void decide (const VoiceFrame& v, std::int64_t frame, const ModuleContext& context) noexcept;
    void finish (std::int64_t end, bool intoVoice, const ModuleContext& context) noexcept;
    void captureRoomTone (const float* const* x, int channels, const VoiceFrame& v) noexcept;

    double fs = 48000.0;
    int hop = 256, latency = 0, lookahead = 0;
    std::array<float, kFrames> plan {};  // wanted reduction of each analysis frame, dB
    std::int64_t decided = 0;            // next analysis frame to look at
    std::int64_t start = -1, last = -1;  // running candidate
    double levelSum = 0.0, noiseSum = 0.0, sureSum = 0.0;
    double sinceVoice = 1.0, followsVoice = 0.0; // seconds since the last voiced frame; 0..1 at the start of the event
    int members = 0;
    bool confirmed = false, rejected = false;
    float wantedDb = 0.0f;

    std::array<std::vector<float>, kMaxChannels> line, tone;
    int pos = 0, toneLength = 0, toneWrite = 0, toneRead = 0, quiet = 0;
    bool toneReady = false;
    double reduction = 0.0, toneGain = 0.0, activity = 0.0;
};

} // namespace zygote::repair
