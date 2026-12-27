#pragma once

#include "DSP/Core/Fft.h"
#include "DSP/Modules/Module.h"

#include <array>
#include <vector>

namespace zygote::repair
{
/** Z-DEHUM: mains hum taken off instead of notched out (docs/mathematics/dsp_formulation.md, section 5).

    Every harmonic of the hum is a slowly changing sinusoid A_h exp (j h phi). It is read about every 20 ms in a band
    of 10 Hz, together with what lies half-way to the neighbouring harmonics: that second value says how much voice
    there is at this moment. The amplitude is the value on which the readings of the last seconds agree, a location
    estimate with heavy-tailed errors whose scale is the measured voice: the pauses and the gaps between the partials
    of a voice count, a partial that lies on the harmonic does not. The model is subtracted without latency; the
    common rotation of all harmonics steers the frequency. */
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
    static constexpr int kHistory = 256;  // demodulated steps, power of two
    static constexpr int kReadings = 256; // readings per harmonic, power of two (about 5 s)
    struct alignas (16) Lines
    {
        std::array<float, kMaxHarmonics> re {}, im {};
    };
    struct Readings // written twice, so that the last kReadings are always contiguous
    {
        std::array<float, 2 * kReadings> re {}, im {}, around {};
    };
    struct Fit
    {
        double re = 0, im = 0, weight = 0, error = 0, support = 0, number = 0;
    };
    struct Harmonic
    {
        double re = 0, im = 0; // amplitude in the coordinates of the hum
        bool valid = false;
    };
    struct Channel
    {
        Lines model, slope, sum;       // amplitudes in use, their change per sample, running demodulation
        std::vector<Lines> history;    // demodulated steps
        std::vector<Readings> reading; // one set per harmonic
        std::array<Harmonic, kMaxHarmonics> harmonic {};
        // Is the hum still there? A gate or a cut takes it away at once; the model would then put it into the silence.
        float inPower = 0.0f, humPower = 0.0f, present = 1.0f;
        int zeros = 0;
    };

    [[nodiscard]] Fit refine (const Readings& r, int count, double dynamic, double floor, double re, double im, int passes) const noexcept;
    void begin (double frequency) noexcept;      // starts a new model
    void endStep (int channels, const ParamSet& p) noexcept;
    void estimate (int channels, const ParamSet& p) noexcept;
    void detect (const ParamSet& p) noexcept;
    [[nodiscard]] double quickLook (int mode, double manual) noexcept; // Hz, 0 if nothing is certain yet
    void catchUp (int channels, const ParamSet& p) noexcept;           // a new model hears what has been played already
    void loadOscillators() noexcept;
    void shapeWindow() noexcept;

    double fs = 48000.0;
    int step = 128, fill = 0, stepIndex = 0, stepsSince = 0, span = 60, harmonics = 16;
    std::array<Channel, kMaxChannels> channel;
    alignas (16) std::array<float, kMaxHarmonics> oscR {}, oscI {}, rotR {}, rotI {}, share {}, shareSlope {};
    std::array<float, kHistory> window {}, windowCos {}, windowSin {};
    std::array<float, kReadings> decay {}; // weight of the age of a reading, oldest first
    double phase = 0.0, hz = 50.0, age = 0.0;
    double offset = 0.0; // phase of the hum against the oscillators, in units of the fundamental
    int readings = 0, readingPos = 0;
    bool found = false;
    // The last quarter of a second. Whoever has found a hum knows it from there on, not only from the next readings.
    std::array<std::vector<float>, kMaxChannels> recent;
    int recentPos = 0, sinceLook = 0, provisional = 0; // provisional: slow looks that have not confirmed a quick find yet
    bool quickly = false;                              // the model began with a quick find

    // Detection of the fundamental: averaged spectrum of a decimated copy.
    static constexpr int kSpectrum = 4096, kTapsPerPhase = 12;
    static constexpr int kQuick = 360, kQuickLines = 10; // samples of the quick look (0.24 s), lines it looks at
    std::array<float, kQuick> quickWindow {}, quickHalf {};
    int factor = 32, decimatorFill = 0, sinceSpectrum = 0, spectra = 0, agree = 0, missing = 0, received = 0;
    double lowRate = 1500.0, candidate = 0.0;
    std::vector<float> taps, history, ring, taper, scratch, re, im, average, pauses, sorted, local;
    std::array<float, 128> quietest {};
    int historyPos = 0, ringPos = 0;
    RealFft fft;
    int lastMode = -1;
    double lastManual = 0.0, removedPower = 0.0, inputPower = 0.0;
};

} // namespace zygote::repair
