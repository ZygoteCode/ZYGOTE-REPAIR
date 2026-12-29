#pragma once

#include "DSP/Zyda/Core/Experiments.h"
#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Filtering/AnalysisFilterbank.h"

#include <array>
#include <cmath>

namespace zygote::dsp
{
/** Running mean with a prior and a limited memory, in dB. The first observations correct the prior quickly, later ones
    count as in an exponential average:

        c += w dt,   m += w dt / (min(c, memory) + prior weight) (x - m)

    With w dt the time an observation counts for, m is the posterior mean of a Gaussian level whose prior is worth
    `priorMs` of observations, and which forgets what is older than about `memoryMs` of them. */
struct BayesianMean
{
    double value = 0.0, seenMs = 0.0;

    void reset (double prior) noexcept
    {
        value = prior;
        seenMs = 0.0;
    }

    [[nodiscard]] static double step (double& seen, double weightMs, double priorMs, double memoryMs) noexcept
    {
        seen = std::min (seen + weightMs, 1.0e6);
        return weightMs / (std::min (seen, memoryMs) + priorMs);
    }

    void add (double x, double weightMs, double priorMs, double memoryMs) noexcept
    {
        value += step (seenMs, weightMs, priorMs, memoryMs) * (x - value);
    }
};

/** Abrupt attacks out of quiet, the way a stop consonant starts. Measured on 10 real voices: quiet before (the last 25 to 6 ms
    more than 18 dB below the voice) and a rise of more than 14 dB within 4 ms are found in 71 % of the strong bursts and in
    8 % of the starts of sibilants. An attack is not proof, so it only adds a doubt, which fades while the noise goes on:

        doubt = strength exp (-t / 30 ms),   t = time since the attack

    After digital silence every sound starts like that, because it was cut: there an attack says nothing.                    */
class AttackDetector
{
public:
    static constexpr double kFallMs = 30.0;

    void reset() noexcept
    {
        whole.fill (0.0);
        high.fill (0.0);
        at = 0;
        strength = 0.0;
        sinceMs = 1.0e6;
    }

    /** One millisecond: powers (whole band, from 2 kHz) and the power of the voice. */
    void process (double wholePower, double highPower, double voicePower) noexcept
    {
        at = (at + 1) & (kSize - 1);
        whole[(std::size_t) at] = wholePower;
        high[(std::size_t) at] = highPower;
        const double v = std::max (voicePower, kMinPower);
        const double quiet = powerToDb (mean (whole, 7, 25) / v), before = powerToDb (mean (high, 5, 9) / v), now = powerToDb (highPower / v);
        const double a = smoothstep (-quiet, 14.0, 22.0) * (1.0 - smoothstep (-quiet, 70.0, 85.0)) * smoothstep (now - before, 10.0, 18.0)
                         * smoothstep (now, -34.0, -26.0);
        sinceMs += 1.0;
        if (sinceMs > 90.0)
            strength = 0.0;
        if (sinceMs > 12.0 ? a > strength + 0.05 : a > strength)
        {
            if (sinceMs > 12.0)
                sinceMs = 0.0;
            strength = a;
        }
    }

    /** Doubt (0..1) about an instant k milliseconds before the newest one; none about what came before the attack. */
    [[nodiscard]] double doubt (int k) const noexcept
    {
        return strength > 0.0 && sinceMs - k >= -2.0 ? strength * std::exp (-sinceMs / kFallMs) : 0.0;
    }

private:
    static constexpr int kSize = 32;
    [[nodiscard]] double mean (const std::array<double, 32>& p, int from, int to) const noexcept
    {
        double s = 0.0;
        for (int i = from; i <= to; ++i)
            s += p[(std::size_t) ((at - i + kSize) & (kSize - 1))];
        return s / (to - from + 1);
    }
    std::array<double, kSize> whole {}, high {};
    int at = 0;
    double strength = 0.0, sinceMs = 1.0e6;
};

/** What the ZNSE networks hear (docs/mathematics/neural_formulation.md, section 2). Every millisecond:

      22 band levels    mean power of each band of the analysis filterbank over the millisecond, not smoothed, in dB
                        against the level of this voice
      10 memory levels  the same bands from 2 kHz up, averaged over the sibilant-like sounds heard so far: how the
                        sibilants of this voice usually look and how loud they are
      1  trust          how much of that memory is observation and how much is prior

    The level of the voice is an average of its own, from the bands alone (no pitch tracker): sounds dominated by the
    low band and close to the loudest level heard. Everything is in dB differences, so the input gain cancels out.

    What sounds all the time is the room, not the voice. A sound counts if over 20 ms it stands 10 dB out of the softest
    level heard lately, or if it is not much softer than the voice (a mix has no pauses). Without this rule the noise of a
    long pause becomes "the voice" after some seconds, and the first sibilant of the next verse loses 5 dB instead of 2.

    The networks learned at 48 kHz. The trapezoidal filters of the bank narrow a band as it comes near half the sample
    rate, so the same hiss would reach them softer at 44.1 kHz and louder at 96 kHz (band of 16 kHz: -0.9 and +3.0 dB).
    What a band keeps of its analogue width is sin a / a with a = 2 pi f / fs, within 0.1 dB of the integral, and
    every band is weighted by the ratio of the two rates: the networks hear at any rate what they heard in training.
    Runs on the band signals the filterbank has already computed. No allocation, no latency beyond the millisecond. */
class NeuralFrontEnd
{
public:
    static constexpr int kBands = 22;
    static constexpr int kHigh = 10;                       // bands from 2 kHz
    static constexpr int kFirstHigh = kBands - kHigh;
    static constexpr int kLowEnd = 11;                     // low band: 125 Hz .. 1.25 kHz
    static constexpr int kInputs = kBands + kHigh + 1;
    static constexpr double kFrameSeconds = 0.001;
    static constexpr double kLearnedRate = 48000.0;
    static constexpr double kOffsetDb = 25.0, kScaleDb = 20.0; // input = (dB re voice + offset) / scale

    static constexpr double kVoicePriorDb = -25.0, kVoicePriorMs = 30.0, kVoiceMemoryMs = 1000.0;
    static constexpr double kSilenceDb = -80.0;            // softer than this nothing is said about anything
    static constexpr double kSteadyMs = 20.0;              // time constant of the level compared with the room
    static constexpr double kRoomPriorDb = -60.0, kRoomRiseDb = 0.002, kAboveRoomDb = 10.0; // the room: dBFS, dB per ms, dB
    static constexpr double kNearVoiceDb = 18.0;           // sounds this much softer than the voice still count
    static constexpr double kUnlikelyDb = 15.0, kUnlikely = 0.05; // softer than that they count little: mouth noises, steps
    static constexpr double kUnsureDb = 6.0;               // more than that while little has been heard of the voice
    static constexpr double kPersistsMs = 60.0, kConvincesMs = 250.0; // unless no voice was ever heard and they go on
    static constexpr double kOtherSoundDb = 25.0;          // an average this far below the loudest sound was no voice
    static constexpr double kSibilantPriorMs = 60.0, kSibilantMemoryMs = 250.0;
    /** Mean spectrum of the sibilants of the training voices, dB re the voice (extract_neural.py --prior). */
    static constexpr std::array<double, kHigh> kSibilantPrior { -33.0, -30.0, -27.0, -24.0, -22.0, -22.0, -23.0, -26.0, -31.0, -40.0 };

    void prepare (double sampleRate, const AnalysisFilterbank& bank) noexcept
    {
        hop = std::max (1, (int) std::lround (sampleRate * kFrameSeconds));
        available = std::min (kBands, bank.size());
        for (int b = 0; b < available; ++b)
            weight[(std::size_t) b] = widthKept (bank.centreHz (b), kLearnedRate) / widthKept (bank.centreHz (b), sampleRate);
        reset();
    }

    void reset() noexcept
    {
        sum.fill (0.0);
        count = 0;
        levels.fill (kFloorDb);
        loudest = kFloorDb;
        steady = steadyMs = softMs = 0.0;
        roomDb = kRoomPriorDb;
        voice.reset (kVoicePriorDb);
        memory = kSibilantPrior;
        memoryMs = 0.0;
        inputs.fill (0.0f);
        highDb = kFloorDb;
        voicedPower = voicedWeight = 0.0;
        voiceKnown = false;
        attacks.reset();
    }

    /** After every AnalysisFilterbank::process(). True when a millisecond is complete and inputs() is new. */
    bool process (const AnalysisFilterbank& bank) noexcept
    {
        for (int b = 0; b < available; ++b)
        {
            const double y = bank.bandSignal (b);
            sum[(std::size_t) b] += y * y;
        }
        if (++count < hop)
            return false;
        finishFrame();
        return true;
    }

    [[nodiscard]] const std::array<float, kInputs>& inputVector() const noexcept { return inputs; }
    [[nodiscard]] double voiceDb() const noexcept { return voice.value; }
    /** Mean POWER of the voice over about a second, dB: what the sibilants are compared with. It stays about half as far from the
        level of the vowels around a sibilant as the average in dB of the Classic engine (Research/Python/zn/judge.py --voice). */
    [[nodiscard]] double voicePowerDb() const noexcept { return voiceKnown ? powerToDb (voicedPower / voicedWeight) : voice.value + kPowerOverMeanDb; }
    [[nodiscard]] const AttackDetector& attack() const noexcept { return attacks; }
    /** Level of the last millisecond in band b, dB (absolute). */
    [[nodiscard]] double bandDb (int b) const noexcept { return levels[(std::size_t) b]; }
    /** Level of the last millisecond above 2 kHz, dB (absolute). */
    [[nodiscard]] double highBandDb() const noexcept { return highDb; }
    /** Usual level of the sibilants of this voice in high band k, dB re the voice. */
    [[nodiscard]] double memoryDb (int k) const noexcept { return memory[(std::size_t) k]; }
    [[nodiscard]] double trust() const noexcept { return memoryMs / (memoryMs + kSibilantPriorMs); }
    [[nodiscard]] int frameSamples() const noexcept { return hop; }

private:
    static double logistic (double x) noexcept { return 1.0 / (1.0 + std::exp (-x)); }
    /** Part of its analogue width that a band around f keeps at this sample rate. */
    static double widthKept (double f, double sampleRate) noexcept
    {
        const double a = 2.0 * kPi * f / sampleRate;
        return std::sin (a) / a;
    }

    void finishFrame() noexcept
    {
        double low = 0.0, high = 0.0, total = 0.0;
        for (int b = 0; b < available; ++b)
        {
            const double e = sum[(std::size_t) b] / count * weight[(std::size_t) b];
            total += e;
            if (b < kLowEnd)
                low += e;
            if (b >= kFirstHigh)
                high += e;
            levels[(std::size_t) b] = powerToDb (e);
        }
        for (int b = available; b < kBands; ++b) // rates below 38 kHz: bands that do not exist follow the last one, softer and softer
            levels[(std::size_t) b] = std::max (kFloorDb, levels[(std::size_t) (b - 1)] - 8.0);
        sum.fill (0.0);
        count = 0;

        const double lowDb = powerToDb (low), totalDb = powerToDb (total);
        highDb = powerToDb (high);
        if (totalDb > kSilenceDb)
        {
            hearVoice (total, totalDb, lowDb - highDb);
        }
        else
        {
            if (loudest > kFloorDb) // a pause this silent after a sound: so is the room, and a very soft voice stands out of it
                roomDb = std::min (roomDb, kSilenceDb);
            steadyMs = 0.0;
        }

        const bool voiced = totalDb > kSilenceDb && lowDb > highDb && totalDb > voice.value - 14.0;
        const double forget = ZD_KNOB ("ZD_FORGET", kForget);
        if (voiced || voicedWeight > kVoicedEnough) // a long pause says nothing about the voice: the level heard last stays
        {
            voicedPower += forget * ((voiced ? total : 0.0) - voicedPower);
            voicedWeight += forget * ((voiced ? 1.0 : 0.0) - voicedWeight);
        }
        voiceKnown = voiceKnown || voicedWeight > kVoicedEnough;
        attacks.process (total, high, dbToPower (voicePowerDb()));

        const double sibilant = totalDb > kSilenceDb ? logistic (0.5 * (highDb - lowDb - 3.0)) * logistic (0.5 * (highDb - voice.value + 22.0)) : 0.0;
        const double a = BayesianMean::step (memoryMs, sibilant, kSibilantPriorMs, kSibilantMemoryMs);
        for (int k = 0; k < kHigh; ++k)
        {
            double& m = memory[(std::size_t) k];
            m += a * (levels[(std::size_t) (kFirstHigh + k)] - voice.value - m);
        }

        for (int b = 0; b < kBands; ++b)
            inputs[(std::size_t) b] = scaled (levels[(std::size_t) b] - voice.value);
        for (int k = 0; k < kHigh; ++k)
            inputs[(std::size_t) (kBands + k)] = scaled (memory[(std::size_t) k]);
        inputs[kInputs - 1] = (float) trust();
    }

    /** One more millisecond for the level of the voice. */
    void hearVoice (double total, double totalDb, double lowOverHighDb) noexcept
    {
        steady = steadyMs > 0.0 ? steady + kSteadyStep * (total - steady) : total;
        steadyMs += 1.0;
        const double now = powerToDb (steady);
        if (steadyMs > kSteadyMs) // before that the filters of the bank are still filling
            roomDb = std::min (now, roomDb + kRoomRiseDb);
        const double counts = std::max (logistic (now - roomDb - kAboveRoomDb), logistic (now - voice.value + kNearVoiceDb));
        loudest = std::max (totalDb, loudest - 0.004 * counts); // a pause does not make it forget
        voice.seenMs = std::min (voice.seenMs, kVoiceMemoryMs * logistic (0.5 * (voice.value - loudest + kOtherSoundDb)));
        const double like = counts * logistic (0.5 * (lowOverHighDb - 3.0)) * logistic (0.5 * (totalDb - loudest + 12.0)); // a voice
        const double unsure = kVoicePriorMs / (voice.seenMs + kVoicePriorMs);
        const double near = logistic (0.5 * (now - voice.value + kUnlikelyDb + kUnsureDb * unsure));                      // this voice
        if (! voiceKnown)
            softMs += like * (1.0 - near);
        const double doubted = voiceKnown ? kUnlikely : std::max (kUnlikely, smoothstep (softMs, kPersistsMs, kConvincesMs));
        voice.add (totalDb, like * std::max (doubted, near), kVoicePriorMs, kVoiceMemoryMs);
    }

    static float scaled (double db) noexcept { return (float) std::clamp ((db + kOffsetDb) / kScaleDb, -3.0, 3.0); }

    static constexpr double kForget = 0.0009995; // 1 - exp (-1 ms / 1 s)
    static constexpr double kSteadyStep = 0.0487706; // 1 - exp (-1 ms / kSteadyMs)
    static constexpr double kVoicedEnough = 0.03; // 30 ms of voice in the last second
    static constexpr double kPowerOverMeanDb = 1.5; // mean power of a voice above the mean of its dB, 10 real voices
    double voicedPower = 0.0, voicedWeight = 0.0;
    bool voiceKnown = false;
    AttackDetector attacks;
    int hop = 48, available = kBands, count = 0;
    std::array<double, kBands> sum {}, levels {}, weight {};
    double loudest = kFloorDb, highDb = kFloorDb;
    double steady = 0.0, steadyMs = 0.0, softMs = 0.0, roomDb = kRoomPriorDb;
    BayesianMean voice;
    std::array<double, kHigh> memory = kSibilantPrior;
    double memoryMs = 0.0;
    std::array<float, kInputs> inputs {};
};

} // namespace zygote::dsp
