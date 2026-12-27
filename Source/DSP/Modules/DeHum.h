#pragma once

#include "DSP/Core/Fft.h"
#include "DSP/Core/Tune.h"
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
    of a voice count, a partial that lies on the harmonic does not. How many seconds count is decided anew each time: as many
    as agree with the last one within its own uncertainty. A hum that stands still is known to a fiftieth, one that changes is
    followed as before. The model is subtracted without latency; the common rotation of all harmonics steers the frequency. */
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
    static constexpr int kReadings = 512; // readings per harmonic, power of two (about 10 s)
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
        double longRe = 0, longIm = 0; // the same over five seconds
        bool valid = false;
    };
    struct Channel
    {
        Lines model, slope, sum;       // amplitudes in use, their change per sample, running demodulation
        std::vector<Lines> history;    // demodulated steps
        std::vector<Readings> reading; // one set per harmonic
        std::array<Harmonic, kMaxHarmonics> harmonic {};
        std::array<std::array<double, 3>, kMaxHarmonics> newest {}; // the last reading: re, im, around
        // Is the hum still there? A gate or a cut takes it away at once; the model would then put it into the silence.
        float inPower = 0.0f, humPower = 0.0f, present = 1.0f;
        int zeros = 0;
    };

    using Ages = std::array<float, kReadings>; // weight of the age of a reading, oldest first
    [[nodiscard]] Fit refine (const Readings& r, const Ages& ages, int count, double dynamic, double floor, double re, double im, int passes) const noexcept;
    /** Eight periods of the hum under a window: what stands on a harmonic, and half-way to its neighbours. */
    struct Shape
    {
        int span = 60; // steps
        std::array<float, kHistory> flat {}, cosine {}, sine {};
        void design (double hz, double fs, int step) noexcept;
        /** The next estimate comes after this many steps. */
        [[nodiscard]] int every() const noexcept { return span / 8 > 4 ? span / 8 : 4; }
    };
    /** Demodulation at one of the two frequencies of the mains, from the first sample on: when a hum has been found, it is known already. */
    struct Prelude
    {
        double hz = 50.0, phase = 0.0;
        Lines osc, rot; // oscillators and their rotation per sample
        std::array<Lines, kMaxChannels> sum {};
        std::array<std::vector<Lines>, kMaxChannels> steps; // ring of kPast
    };

    void begin (double frequency) noexcept;      // starts a new model
    void endStep (int channels, const ParamSet& p) noexcept;
    void listen (int channels) noexcept;         // one reading of every harmonic from the last steps
    void estimate (int channels, const ParamSet& p) noexcept;
    /** Which of the lines 1, 2, 3 .. are there. A hum of the mains has lines of every kind. If all of them, or all but one, are multiples of the same number, it may as well be a sung
        note, or the ripple of a rectifier. */
    struct Family
    {
        std::array<int, 8> outside {}; // how many are no multiple of 2, 3 .. 7
        void add (int number) noexcept
        {
            for (int d = 2; d < 8; ++d)
                outside[(std::size_t) d] += number % d != 0 ? 1 : 0;
        }
        [[nodiscard]] bool mixed() const noexcept
        {
            for (int d = 2; d < 8; ++d)
                if (outside[(std::size_t) d] < 2)
                    return false;
            return true;
        }
    };
    void startListening() noexcept;                                                   // the prelude begins anew
    void hearEarly (const float* const* x, int channels, int i) noexcept;             // one sample, before anything is found
    struct Standing // of a line that is taken for one of the hum
    {
        double certain = 0.0, power = 0.0;
        double agree = 0.0; // share of the readings that do not contradict the mean
        /** It keeps its phase: not a few readings close together do, but nearly all. */
        [[nodiscard]] bool still() const noexcept { return certain > ZR_TUNED (humStill, 25.0) && agree > ZR_TUNED (humAgree, 0.85); }
    };
    [[nodiscard]] int readEarly (int k, int channels) noexcept;
    [[nodiscard]] Standing standing (int k, int h, double off, int number) const noexcept;
    [[nodiscard]] double judgeEarly (int mode, int channels, int& which) noexcept;    // Hz, 0 if nothing is certain yet
    [[nodiscard]] bool keepsPhase (double frequency, int channels) noexcept;
    void adopt (Prelude& from, double frequency, int channels, const ParamSet& p) noexcept; // a model that knows what the prelude has heard
    void detect (int channels, const ParamSet& p) noexcept;
    [[nodiscard]] double quickLook (int mode, double manual) noexcept; // Hz, 0 if nothing is certain yet
    void catchUp (int channels, const ParamSet& p) noexcept;           // a new model hears what has been played already
    static void turnOn (double hz, double fs, double phase, float* oscR, float* oscI, float* rotR, float* rotI) noexcept;
    void loadOscillators() noexcept { turnOn (hz, fs, phase, oscR.data(), oscI.data(), rotR.data(), rotI.data()); }

    double fs = 48000.0;
    int step = 128, fill = 0, stepIndex = 0, stepsSince = 0, harmonics = 16;
    std::array<Channel, kMaxChannels> channel;
    alignas (16) std::array<float, kMaxHarmonics> oscR {}, oscI {}, rotR {}, rotI {}, share {}, shareSlope {};
    Shape shape;
    Ages decay {}, slowly {};
    double phase = 0.0, hz = 50.0, age = 0.0;
    double offset = 0.0; // phase of the hum against the oscillators, in units of the fundamental
    int readings = 0, readingPos = 0;
    bool found = false;
    // The last quarter of a second. Whoever has found a hum knows it from there on, not only from the next readings.
    std::array<std::vector<float>, kMaxChannels> recent;
    int recentPos = 0, sinceLook = 0, provisional = 0; // provisional: slow looks that have not confirmed a quick find yet
    bool quickly = false;                              // the model began with a quick find

    // Before that: both frequencies of the mains, from the first sample on and for as long as nothing has been found.
    static constexpr int kPast = 768, kEarlyLines = 16; // steps kept (2 s), harmonics that decide
    std::array<Prelude, 2> prelude;
    std::array<Shape, 2> preludeShape; // their windows
    int early = 0, earlyFill = 0; // steps heard; samples of the running one
    bool listening = false;
    std::vector<float> earlyRe, earlyIm, earlyAround; // [harmonic][reading]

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
