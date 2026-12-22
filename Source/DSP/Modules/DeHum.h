#pragma once

#include "DSP/Core/Fft.h"
#include "DSP/Modules/Module.h"

#include <array>
#include <vector>

namespace zygote::repair
{
/** Z-DEHUM: mains hum taken off instead of notched out (docs/mathematics/dsp_formulation.md, section 5).

    Every harmonic of the hum is a slowly changing sinusoid A_h exp (j h phi). Its amplitude is read about every
    20 ms in a band of 10 Hz, together with what lies half-way to the neighbouring harmonics. That second value says
    how much voice there is at this moment, and the amplitudes are averaged with the inverse of it as weight: the
    model learns in the pauses and between the partials of the voice and holds still while the voice covers the hum.
    A deviation that keeps its phase is a real change of the hum and is followed; one that does not is a voice.
    The model is subtracted without latency; the common rotation of all harmonics steers the frequency. */
class DeHum final : public TimeModule
{
public:
    static constexpr int kMaxHarmonics = 48;

    void prepare (double sampleRate, int maxBlock) override;
    void reset() noexcept override;
    int configure (const ParamSet& p, Quality q, int freeLookahead) noexcept override;
    void process (float* const* x, int channels, int n, const ModuleContext& context) noexcept override;

    [[nodiscard]] double frequency() const noexcept { return found ? hz : 0.0; }

private:
    static constexpr int kHistory = 256; // steps, power of two
    struct alignas (16) Lines
    {
        std::array<float, kMaxHarmonics> re {}, im {};
    };
    struct Harmonic
    {
        double sumR = 0, sumI = 0, weight = 0, weightedPower = 0; // inverse-variance average
        double devR = 0, devI = 0, devPower = 0;                  // deviation from the model
        double modelR = 0, modelI = 0;
    };
    struct Channel
    {
        Lines model, slope, sum;                 // amplitudes in use, their change per sample, running demodulation
        std::vector<Lines> history;              // demodulated steps
        std::array<Harmonic, kMaxHarmonics> harmonic {};
    };

    void begin (double frequency) noexcept;      // starts a new model
    void endStep (int channels, const ParamSet& p) noexcept;
    void estimate (int channels, const ParamSet& p) noexcept;
    void detect (const ParamSet& p) noexcept;
    void loadOscillators() noexcept;
    void shapeWindow() noexcept;

    double fs = 48000.0;
    int step = 128, fill = 0, stepIndex = 0, stepsSince = 0, span = 60, harmonics = 16;
    std::array<Channel, kMaxChannels> channel;
    alignas (16) std::array<float, kMaxHarmonics> oscR {}, oscI {}, rotR {}, rotI {}, share {}, shareSlope {};
    std::array<float, kHistory> window {}, windowCos {}, windowSin {};
    double phase = 0.0, hz = 50.0, age = 0.0;
    bool found = false;

    // Detection of the fundamental: averaged spectrum of a decimated copy.
    static constexpr int kSpectrum = 4096, kTapsPerPhase = 12;
    int factor = 32, decimatorFill = 0, sinceSpectrum = 0, spectra = 0, agree = 0, missing = 0, received = 0;
    double lowRate = 1500.0, candidate = 0.0;
    std::vector<float> taps, history, ring, taper, scratch, re, im, average, sorted;
    int historyPos = 0, ringPos = 0;
    RealFft fft;
    int lastMode = -1;
    double lastManual = 0.0, removedPower = 0.0, inputPower = 0.0;
};

} // namespace zygote::repair
