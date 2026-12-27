#pragma once

#include "DSP/Core/Buffers.h"
#include "DSP/Core/Fft.h"

#include <array>
#include <cstdint>
#include <vector>

namespace zygote::repair
{
/** Measurements of one analysis frame (hop about 5.3 ms). Levels are dBFS of the mono sum. */
struct VoiceFrame
{
    static constexpr int kBands = 14;
    float levelDb = -120.0f;                 // broadband RMS, 21 ms window
    float speechLevelDb = -30.0f;            // slow level of voiced frames
    float noiseDb = -90.0f;                  // broadband noise floor
    float snrDb = 0.0f;                      // broadband level over the floor
    float voicing = 0.0f;                    // 0..1, normalised autocorrelation peak
    float f0 = 0.0f;                         // Hz, 0 when unvoiced
    float centroid = 1000.0f;                // Hz, of the noise-compensated spectrum above 300 Hz
    float flatness = 0.0f;                   // 0..1, 500 Hz .. 8 kHz, noise-compensated
    float sibilance = 0.0f;                  // 0..1
    float breath = 0.0f;                     // 0..1, frame evidence (duration is judged by the module)
    float active = 0.0f;                     // 0..1, something above the floor
    float onset = 0.0f;                      // dB rise of 300 Hz .. 6 kHz over the previous 25 ms
    float lowRatioDb = 0.0f;                 // 20 .. 160 Hz against 200 Hz .. 4 kHz
    float coherenceLow = 1.0f;               // inter-channel coherence below 400 Hz (1 for mono)
    float partials = 0.0f;                   // effective number of harmonics below 3.4 kHz: 1 for a drum, 4 .. 15 for a voice
    float whisper = 0.0f;                    // 0..1, somebody speaks, but hardly ever with a pitch (slow)
    std::array<float, kBands> bandDb {};     // band levels
    std::array<float, kBands> bandFloorDb {};// band noise floors
    float heard = 0.0f;                      // 0..1, a voice has been heard: until then speechLevelDb is a guess
};

/** Shared voice / defect analysis (real-time part of Z-AFE). Runs once on the engine input; every module
    reads the same frames on the engine's input clock, so modules placed after a delay get look-ahead
    from the shared analysis without adding latency of their own. */
class VoiceAnalyzer
{
public:
    static constexpr int kBands = VoiceFrame::kBands;

    void prepare (double sampleRate);
    void reset() noexcept;
    /** The rules of version 0.2 and before, for sessions that were made with them. */
    void setEarlier (bool shall) noexcept { earlier = shall; }
    /** Feeds input samples (right may be null). */
    void process (const float* left, const float* right, int numSamples) noexcept;

    /** Frame whose window is centred closest to the input-clock sample `time`; the newest frame when `time`
        is not analysed yet. */
    [[nodiscard]] const VoiceFrame& at (std::int64_t time) const noexcept
    {
        std::int64_t f = (time + centreOffset - hop / 2) / hop;
        const std::int64_t newest = frames - 1;
        if (f > newest)
            f = newest;
        if (f < newest - (kHistory - 2))
            f = newest - (kHistory - 2);
        if (f < 0)
            f = 0;
        return ring[(std::size_t) (f & (kHistory - 1))];
    }
    [[nodiscard]] const VoiceFrame& newest() const noexcept { return ring[(std::size_t) ((frames > 0 ? frames - 1 : 0) & (kHistory - 1))]; }
    [[nodiscard]] int hopSize() const noexcept { return hop; }
    /** Samples between the newest input sample and the centre of the newest complete frame (worst case). */
    [[nodiscard]] int delay() const noexcept { return size / 2 + hop; }
    [[nodiscard]] std::int64_t frameCount() const noexcept { return frames; }
    [[nodiscard]] static float bandEdge (int i) noexcept;
    /** Highest frequency of the recording in Hz, 0 if it uses the whole band. A file that was once sampled at 16 kHz, or went
        through an encoder, ends with a cliff: beyond it there is less than any room or preamplifier leaves. */
    [[nodiscard]] float bandwidth() const noexcept { return edgeHz; }

private:
    static constexpr int kHistory = 4096; // power of two, about 21 s
    bool earlier = false;
    static constexpr int kSubWindows = 8;
    static constexpr int kAverage = 8;    // frames, power of two

    void analyse() noexcept;
    void findBandwidth (double whole) noexcept;
    void estimatePitch (VoiceFrame& f, double broadbandPower) noexcept;

    double fs = 48000.0;
    int size = 1024, hop = 256, centreOffset = 512, fill = 0;
    std::int64_t frames = 0;
    RealFft fft, pitchFft;
    SlidingWindow mono, leftWindow, rightWindow;
    std::vector<float> window, pitchWindow, scratch, re, im, re2, im2, power, acf, acfWindow, pre;
    std::array<int, kBands + 1> bandBins {};
    std::vector<VoiceFrame> ring;

    // Band noise floors: minima of the averaged band power over sub-windows (Martin-style).
    std::array<std::array<double, kAverage>, kBands> recent {};
    std::array<double, kBands> smooth {}, currentMin {}, floorPower {};
    std::array<std::array<double, kSubWindows>, kBands> subMin {};
    int subIndex = 0, subCount = 0, subLength = 40, warm = 0, voicedFrames = 0, gatedFrames = 0, spokenFrames = 0;
    double speechLevel = -30.0, firstLevel = -120.0, voicedLevel = -120.0; // slow level of the voice; loudest frame of its first tenth of a second; level when it last had a pitch
    double cohXX = 0.0, cohYY = 0.0, cohXY = 0.0;
    bool stereo = false;
    double speechHold = 0.0;
    std::vector<float> usual, highest, levels; // spectrum of the last seconds: mean, loudest moment
    int spectra = 0;
    float edgeHz = 0.0f;
    double activeTime = 0.0, voicedTime = 0.0; // seconds, with a memory of eight active ones
};

} // namespace zygote::repair
