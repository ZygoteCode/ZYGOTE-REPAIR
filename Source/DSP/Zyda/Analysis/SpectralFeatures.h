#pragma once

#include "DSP/Zyda/Analysis/PitchTracker.h"
#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Core/MinStatistics.h"
#include "DSP/Zyda/Core/OnePole.h"
#include "DSP/Zyda/Filtering/AnalysisFilterbank.h"

#include <array>
#include <cstdint>

namespace zygote::dsp
{
/** Descriptors that are also averaged over time for the classifier (transformed as in classifierInput()). */
inline constexpr int kNumAveraged = 6; // hf ratio, contrast, periodicity, level re voice, flatness, log ZCR

/** Acoustic descriptors of the detector signal (docs/mathematics/dsp_formulation.md, section 3).
    All levels in dB; frequencies in Hz. Updated at the control rate (about 4 kHz). */
struct SibilanceFeatures
{
    double levelDb = kFloorDb;     // total band power, 125 Hz .. 16 kHz
    double lfDb = kFloorDb;        // 125 Hz .. 1.25 kHz (voicing, first formant)
    double hfDb = kFloorDb;        // bands >= 2 kHz
    double hfRatioDb = 0.0;        // hfDb - lfDb (level independent)
    double centroidHz = 0.0;       // spectral moments over bands >= 1 kHz, linear frequency,
    double spreadHz = 0.0;         //   weights = band power (approximates the PSD moments M1..M4
    double skewness = 0.0;         //   of Forrest et al. 1988 / Jongman et al. 2000)
    double kurtosis = 0.0;         // excess kurtosis
    double flatness = 0.0;         // PSD flatness over bands >= 2 kHz, 0..1
    double peakHz = 0.0;           // PSD maximum inside the detection range (parabolic, log-frequency)
    double sDb = kFloorDb;         // fixed /s/ region: bands from 5 kHz up (5 .. 16 kHz)
    double shDb = kFloorDb;        // fixed /sh/ region: 2 .. 4 kHz
    double sRatioDb = 0.0;         // sDb - shDb
    double contrastDb = 0.0;       // sibilance index (Koenig et al. 2013): highest PSD 2.5-12.5 kHz
                                   //   minus lowest PSD 0.8-2.5 kHz; 20-45 dB in adult sibilants,
                                   //   small for the flat non-sibilant fricatives
    double zcrHz = 0.0;            // zero crossings per second (count per control step, 4 ms average)
    double periodicity = 0.0;      // YIN periodicity of the low band (voicing), 0..1
    double f0Hz = 0.0;
    double onsetDb = 0.0;          // fast (1 ms) minus slow (20 ms) high-band level, >= 0
    double voiceDb = kFloorDb;     // running level of voiced frames (1 s)
    double relHfDb = 0.0;          // hfDb - voiceDb: high-band level relative to the voice
    double hfFloorDb = kFloorDb;   // minimum statistics of hfDb over 4 s
    double snrHfDb = 0.0;          // hfDb - hfFloorDb
    double runMs = 0.0;            // duration of the current high-band-dominant run
    double preRunDb = 0.0;         // highest level 50..5 ms before the run started, re voiceDb
    std::array<double, kNumAveraged> average8ms {};  // short memory: one-pole averages, 8 ms and
    std::array<double, kNumAveraged> average30ms {}; // 30 ms (what came just before this instant)
};

/** Computes SibilanceFeatures from one detector channel. Per sample: the analysis filterbank,
    the zero-crossing counter and the YIN tracker; every `controlInterval()` samples: moments,
    flatness, peak, regions, running voice level, noise floor and run tracking.
    Zero latency, no allocation after prepare(). */
class FeatureExtractor
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        bank.prepare (fs);
        pitch.prepare (fs, 0.015, 0.005);
        interval = std::max (1, (int) std::lround (fs / 4000.0));
        controlDt = interval / fs;
        aZcr = onePoleCoefficient (0.004, fs / interval);
        aHfFast = onePoleCoefficient (0.001, fs);
        aHfSlow = onePoleCoefficient (0.020, fs);
        aVoice = onePoleCoefficient (1.0, fs / interval);
        aShort = onePoleCoefficient (0.008, fs / interval);
        aLong = onePoleCoefficient (0.030, fs / interval);
        hfFloor.prepare (fs / interval, 4.0);
        bandFrom1k = bank.firstBandAtOrAbove (1000.0);
        bandFrom2k = bank.firstBandAtOrAbove (2000.0);
        bandLfEnd = bank.firstBandAtOrAbove (1600.0); // lf = 125 .. 1250 Hz
        sFrom = bank.firstBandAtOrAbove (5000.0);
        shFrom = bandFrom2k;
        shTo = bank.firstBandAtOrAbove (5000.0);      // sh = 2000 .. 4000 Hz
        historyLength = std::min (kHistory, (int) std::lround (0.064 / controlDt) + 1);
        contrastLoFrom = bank.firstBandAtOrAbove (800.0);
        contrastLoTo = bank.firstBandAtOrAbove (2500.0);
        contrastHiFrom = contrastLoTo;
        contrastHiTo = std::min (bank.size(), bank.firstBandAtOrAbove (13000.0));
        setDetectionRange (2000.0, 16000.0);
        reset();
    }

    void reset() noexcept
    {
        bank.reset();
        pitch.reset();
        counter = 0;
        sampleIndex = 0;
        previous = 0.0;
        zcrState = hfFast = hfSlow = 0.0;
        crossings = 0;
        hfFloor.reset();
        voiceValid = false;
        runActive = false;
        gapMs = 0.0;
        history.fill (kFloorDb);
        historyWrite = 0;
        features = {};
    }

    /** Frequency range searched for the sibilant peak (the "Frequency Range" control). */
    void setDetectionRange (double lowHz, double highHz) noexcept
    {
        detFrom = bank.firstBandAtOrAbove (std::max (1000.0, lowHz * 0.89));
        detTo = std::max (detFrom + 1, bank.firstBandAtOrAbove (highHz * 1.12));
        detTo = std::min (detTo, bank.size());
    }

    /** Feeds one detector sample; returns true when the features were refreshed. */
    bool process (double x) noexcept
    {
        x = sanitise (x);
        bank.process (x);
        pitch.push (x, sampleIndex++);

        const bool crossing = (x >= 0.0) != (previous >= 0.0) && std::abs (x - previous) > 1.0e-7;
        previous = x;
        crossings += crossing ? 1 : 0;

        double hf = 0.0;
        for (int b = bandFrom2k; b < bank.size(); ++b)
            hf += bank.bandPower (b);
        hfFast = hf + aHfFast * (hfFast - hf);
        hfSlow = hf + aHfSlow * (hfSlow - hf);

        if (++counter < interval)
            return false;
        counter = 0;
        update();
        return true;
    }

    [[nodiscard]] const SibilanceFeatures& current() const noexcept { return features; }
    [[nodiscard]] const AnalysisFilterbank& filterbank() const noexcept { return bank; }
    [[nodiscard]] int controlInterval() const noexcept { return interval; }
    [[nodiscard]] double controlPeriodSeconds() const noexcept { return controlDt; }

private:
    void update() noexcept
    {
        auto& f = features;
        const int n = bank.size();

        double total = 0.0, lf = 0.0, hf = 0.0, s = 0.0, sh = 0.0;
        for (int b = 0; b < n; ++b)
        {
            const double p = bank.bandPower (b);
            total += p;
            if (b < bandLfEnd)
                lf += p;
            if (b >= bandFrom2k)
                hf += p;
            if (b >= sFrom)
                s += p;
            if (b >= shFrom && b < shTo)
                sh += p;
        }
        f.levelDb = powerToDb (total);
        f.lfDb = powerToDb (lf);
        f.hfDb = powerToDb (hf);
        f.hfRatioDb = f.hfDb - f.lfDb;
        f.sDb = powerToDb (s);
        f.shDb = powerToDb (sh);
        f.sRatioDb = f.sDb - f.shDb;
        {
            double hi = 1.0e-30, lo = 1.0e30;
            for (int b = contrastHiFrom; b < contrastHiTo; ++b)
                hi = std::max (hi, bank.bandPsd (b));
            for (int b = contrastLoFrom; b < contrastLoTo; ++b)
                lo = std::min (lo, bank.bandPsd (b));
            f.contrastDb = powerToDb (hi) - powerToDb (std::max (lo, 1.0e-30));
        }

        // Spectral moments over bands >= 1 kHz (linear frequency, band-power weights).
        double w = 0.0, m1 = 0.0;
        for (int b = bandFrom1k; b < n; ++b)
        {
            const double p = bank.bandPower (b);
            w += p;
            m1 += p * bank.centreHz (b);
        }
        if (w > kMinPower)
        {
            const double c = m1 / w;
            double m2 = 0.0, m3 = 0.0, m4 = 0.0;
            for (int b = bandFrom1k; b < n; ++b)
            {
                const double d = bank.centreHz (b) - c;
                const double p = bank.bandPower (b) / w;
                const double d2 = d * d;
                m2 += p * d2;
                m3 += p * d2 * d;
                m4 += p * d2 * d2;
            }
            const double sd = std::sqrt (std::max (m2, 1.0));
            f.centroidHz = c;
            f.spreadHz = sd;
            f.skewness = m3 / (sd * sd * sd);
            f.kurtosis = m4 / (m2 * m2 + 1.0e-30) - 3.0;
        }

        // PSD flatness over bands >= 2 kHz.
        double logSum = 0.0, linSum = 0.0;
        int count = 0;
        for (int b = bandFrom2k; b < n; ++b)
        {
            const double psd = std::max (bank.bandPsd (b), 1.0e-20);
            logSum += std::log (psd);
            linSum += psd;
            ++count;
        }
        f.flatness = count > 0 ? clamp01 (std::exp (logSum / count) / (linSum / count + 1.0e-30)) : 0.0;

        // Spectral peak inside the detection range (parabolic interpolation in log2 f).
        int best = detFrom;
        for (int b = detFrom + 1; b < detTo; ++b)
            if (bank.bandPsd (b) > bank.bandPsd (best))
                best = b;
        double peak = bank.centreHz (best);
        if (best > 0 && best < n - 1)
        {
            const double a = powerToDb (bank.bandPsd (best - 1)), c0 = powerToDb (bank.bandPsd (best)),
                         c1 = powerToDb (bank.bandPsd (best + 1));
            const double den = a - 2.0 * c0 + c1;
            if (den < -1.0e-9)
            {
                const double shift = std::clamp (0.5 * (a - c1) / den, -0.5, 0.5);
                peak *= std::pow (2.0, shift / 3.0); // third-octave spacing
            }
        }
        f.peakHz = peak;

        // Zero crossings: count per control interval, averaged over 4 ms (rate in crossings/s).
        const double rate = crossings / controlDt;
        crossings = 0;
        zcrState = rate + aZcr * (zcrState - rate);
        f.zcrHz = zcrState;
        f.periodicity = pitch.periodicity();
        f.f0Hz = pitch.f0();
        f.onsetDb = std::max (0.0, powerToDb (hfFast) - powerToDb (hfSlow));

        // Running voice level: dB average of voiced frames (starts from the first voiced frame).
        if (f.periodicity > 0.6 && f.levelDb > f.hfFloorDb + 10.0)
        {
            if (! voiceValid)
            {
                f.voiceDb = f.levelDb;
                voiceValid = true;
            }
            f.voiceDb = f.levelDb + aVoice * (f.voiceDb - f.levelDb);
        }
        const double voice = voiceValid ? f.voiceDb : f.levelDb;
        f.relHfDb = f.hfDb - voice;

        f.hfFloorDb = hfFloor.process (f.hfDb);
        f.snrHfDb = f.hfDb - f.hfFloorDb;

        // Run tracking: a run of high-band-dominant frames (fricatives, bursts, breaths).
        history[(std::size_t) historyWrite] = f.levelDb;
        historyWrite = (historyWrite + 1) % historyLength;
        const bool dominant = f.hfRatioDb > -6.0 && f.snrHfDb > 8.0;
        const double stepMs = controlDt * 1000.0;
        if (dominant)
        {
            if (! runActive)
            {
                runActive = true;
                f.runMs = 0.0;
                f.preRunDb = levelBefore (0.005, 0.050) - voice;
            }
            f.runMs += stepMs;
            gapMs = 0.0;
        }
        else if (runActive)
        {
            gapMs += stepMs;
            if (gapMs > 4.0)
            {
                runActive = false;
                f.runMs = 0.0;
            }
        }

        const std::array<double, kNumAveraged> now { std::clamp (f.hfRatioDb, -60.0, 40.0),
                                                     std::clamp (f.contrastDb, -10.0, 80.0),
                                                     f.periodicity,
                                                     std::clamp (f.relHfDb, -60.0, 20.0),
                                                     f.flatness,
                                                     std::log10 (1.0 + std::max (f.zcrHz, 0.0)) };
        for (std::size_t i = 0; i < now.size(); ++i)
        {
            f.average8ms[i] = now[i] + aShort * (f.average8ms[i] - now[i]);
            f.average30ms[i] = now[i] + aLong * (f.average30ms[i] - now[i]);
        }
    }

    /** Highest level between `fromS` and `toS` seconds ago (history at the control rate). */
    [[nodiscard]] double levelBefore (double fromS, double toS) const noexcept
    {
        const int from = std::max (1, (int) std::lround (fromS / controlDt));
        const int to = std::min (historyLength - 1, (int) std::lround (toS / controlDt));
        double m = kFloorDb;
        for (int k = from; k <= to; ++k)
            m = std::max (m, history[(std::size_t) ((historyWrite - 1 - k + 2 * historyLength) % historyLength)]);
        return m;
    }

    static constexpr int kHistory = 1024;

    double fs = 48000.0, controlDt = 0.00025;
    AnalysisFilterbank bank;
    PitchTracker pitch;
    MinStatistics hfFloor;
    int interval = 12, counter = 0;
    std::uint64_t sampleIndex = 0;
    int bandFrom1k = 0, bandFrom2k = 0, bandLfEnd = 0, sFrom = 0, shFrom = 0, shTo = 0, detFrom = 0, detTo = 1;
    int contrastLoFrom = 0, contrastLoTo = 1, contrastHiFrom = 1, contrastHiTo = 2;
    double previous = 0.0, zcrState = 0.0, aZcr = 0.0;
    int crossings = 0;
    double hfFast = 0.0, hfSlow = 0.0, aHfFast = 0.0, aHfSlow = 0.0;
    double aVoice = 0.0, aShort = 0.0, aLong = 0.0;
    bool voiceValid = false, runActive = false;
    double gapMs = 0.0;
    std::array<double, kHistory> history {};
    int historyWrite = 0, historyLength = 256;
    SibilanceFeatures features;
};

} // namespace zygote::dsp
