#pragma once

#include "DSP/Core/Ar.h"
#include "DSP/Core/Buffers.h"
#include "DSP/Core/Filters.h"

#include <array>
#include <functional>

namespace zygote::repair
{
/** Settings of the impulse detector and interpolator, in samples of the rate it runs at. */
struct ImpulseSettings
{
    int order = 32;          // detection model
    int window = 1024;       // model window
    int history = 0;         // older samples kept for the pitch-aware interpolation, 0 = off
    int hop = 128;           // processing step
    int maxGap = 96;         // longest event
    int after = 144;         // context examined after an event
    float threshold = 8.0f;  // in robust standard deviations of the residual
    float edge = 2.4f;       // extent threshold
    float density = 0.1f;    // largest fraction of samples repaired in a step
    float transient = 0.5f;  // onset protection
    bool consonants = false; // tells the release of a P, T or K from a click (single clicks only: ticks stand too close)
    float standOut = 0.0f;   // how much more a long event has to stand out than a short one, 0 = no more
    float periodic = 0.5f;   // protection of regularly repeated pulses (glottal closures, brass)
    float link = 0.0f;       // lower threshold where the other channel has an event
    float reduction = 1.0f;
    float texture = 0.0f;    // excitation added to the interpolation
    float replace = 0.0f;    // 0 = the disturbance is estimated and taken off, 1 = the samples are replaced
    float smoothing = 0.0f;  // time smoothing of the residual scale
    float widen = 0.0f;      // extension of the repaired region
    int mergeGap = 4;
    bool refine = true;      // re-estimate the model around each event
    double lowHz = 0.0, highHz = 0.0; // detection focus, 0 = off
    bool level = false;      // detect on the level of the focus band instead of the model residual (thumps)
    int levelDelay = 0;      // delay of the focus filters, compensated in that mode
    float crowd = 0.0f;      // how much less is asked of an event, as a share, where many that nobody could doubt come every second
    float crowdLoud = 0.0f;  // the same where somebody speaks or plays: that covers the small ones, and consonants look like them
    bool silence = false;    // what stands alone in digital silence is an event as well, though no model can say so
    bool given = false;      // somebody else finds the events (ImpulseRepair::give): nothing is looked for here
    [[nodiscard]] int lookahead() const noexcept { return maxGap + std::max (order + 8, after) + levelDelay; }
    [[nodiscard]] int latency() const noexcept { return hop + lookahead(); }
};

/** One repaired event, reported relative to the first sample of the current step. */
struct ImpulseEvent
{
    int start = 0, length = 0, channel = 0;
    float excess = 0.0f;   // peak over the threshold
    float evidence = 0.0f; // log-likelihood ratio of click against no click
};

/** Streaming detection and repair of impulsive defects on one or two channels
    (docs/mathematics/dsp_formulation.md, section 2). Autoregressive whitening, matched filter on the forward
    and on the backward residual, robust scale, extent from both residuals, least-squares interpolation. */
class ImpulseRepair
{
public:
    static constexpr int kMaxEvents = 256;

    void prepare (double sampleRate, int maxOrder, int maxWindow, int maxGap, int maxLatency, int maxHistory = 0);
    void reset() noexcept;
    void configure (const ImpulseSettings& s) noexcept;   // structural and detection settings
    [[nodiscard]] const ImpulseSettings& settings() const noexcept { return set; }
    void update (const ImpulseSettings& s) noexcept;      // detection settings only (sizes unchanged)
    /** With ImpulseSettings::given: an event to repair. start: number of the sample since reset(), as it came in. It has to be told before the step that holds
        it is worked on, that is while fewer than lookahead() - kLead samples have come after it. */
    void give (int c, std::int64_t start, int length) noexcept
    {
        for (auto& g : channel[(std::size_t) c].given)
            if (g.length == 0)
            {
                g = { start, length };
                return;
            }
    }
    static constexpr int kLead = 48; // samples in front of a given event that the search for its true borders may reach
    /** Where the recording ends, as a share of the sampling rate; 0: it uses the whole band. */
    void setBand (double share) noexcept { band = share; }

    /** x[c]: n samples in place, delayed by settings().latency(). f0At (offset) gives the pitch period in
        samples around a sample of the current step (0 = none). onEvent is called for every repair. */
    template <typename PeriodAt, typename OnEvent>
    void process (float* const* x, int channels, int n, PeriodAt&& periodAt, OnEvent&& onEvent, float* const* detector = nullptr) noexcept
    {
        int done = 0;
        while (done < n)
        {
            const int m = std::min (n - done, set.hop - fill);
            for (int c = 0; c < channels; ++c)
            {
                auto& ch = channel[(std::size_t) c];
                for (int i = 0; i < m; ++i)
                {
                    const float in = x[c][done + i];
                    x[c][done + i] = ch.output[(std::size_t) (fill + i)];
                    if (detector != nullptr && detector[c] != nullptr)
                        detector[c][done + i] = ch.listen[(std::size_t) (fill + i)];
                    ch.input[(std::size_t) (fill + i)] = in;
                }
            }
            fill += m;
            done += m;
            if (fill == set.hop)
            {
                fill = 0;
                step (channels);
                const int period = periodAt (n - done);
                numEvents = 0;
                if (set.given)
                    repairGiven (channels);
                else
                    detectAndRepair (channels, period);
                for (int e = 0; e < numEvents; ++e)
                    onEvent (events[(std::size_t) e], n - done);
            }
        }
    }

    /** Fraction of the last step that was repaired. */
    [[nodiscard]] float repairedFraction() const noexcept { return repaired; }

private:
    struct Channel
    {
        std::vector<float> x, det, e, eb, m, input, output, listen;
        Svf highPass, lowPass, lowPass2;
        double sigma = 0.0, levelScale = 0.0;
        float budget = 0.0f;   // samples that may still be repaired
        float clicky = 0.0f;   // undoubted clicks of the last seconds
        float quietest = 0.0f; // residual of the quietest moment of the last half minute, 0: not known yet
        int repairedUntil = 0; // index into x: events that start before are already repaired
        struct Given
        {
            std::int64_t start = 0;
            int length = 0; // 0: this place is free
        };
        std::array<Given, 32> given {};
    };

    void step (int channels) noexcept;
    void detectAndRepair (int channels, int period) noexcept;
    [[nodiscard]] int clearSilence (int k, int begin, int end) noexcept;
    void repairGiven (int channels) noexcept;
    double repair (Channel& c, int& start, int& length, float scale, double needed) noexcept;
    double fallback (Channel& c, int start, int length) noexcept;
    void apply (Channel& c, int start, int length) noexcept;
    void bridge (const float* x, int start, int length, double* out) const noexcept;
    ArModel& prepareModel (Channel& c, int low, int count, int eventLength) noexcept;
    bool periodicExcitation (const float* x, int start, int length, const ArModel& a) noexcept;
    [[nodiscard]] int total() const noexcept { return set.history + set.window + set.hop + set.lookahead(); }

    ImpulseSettings set;
    double fs = 48000.0;
    int fill = 0, capacity = 0, numEvents = 0;
    std::int64_t received = 0; // samples in the buffers since reset()
    float repaired = 0.0f;
    bool focus = false, excited = false;
    double band = 0.0;
    float standsOut = 0.0f;   // the event in hand: its peak over the threshold
    float loud = 1.0f; // 0: this step is about as quiet as the recording gets, 1: something sounds
    double unexplained = 1.0; // part of the residual power left after the pitch prediction
    std::array<Channel, 2> channel;
    std::array<ImpulseEvent, kMaxEvents> events {};
    ArModel model, local;
    OrderStatistics stats;
    std::vector<double> solution, kept;
    std::vector<float> excitation, residue, scratch, observed;
    std::vector<double> energy;
    std::uint32_t random = 0x1234567u;
    std::array<ArModel, 2> models;
};

} // namespace zygote::repair
