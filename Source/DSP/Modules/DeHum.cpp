#include "DSP/Modules/DeHum.h"

#include "DSP/Core/Simd.h"
#include "DSP/Core/Tune.h"

#include <emmintrin.h>

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
void DeHum::prepare (double sampleRate, int)
{
    fs = sampleRate;
    step = std::max (64, (int) std::lround (128.0 * fs / 48000.0) / 4 * 4);
    factor = std::max (1, (int) std::lround (fs / 1500.0));
    lowRate = fs / factor;
    const int length = factor * kTapsPerPhase + 1;
    taps.assign ((std::size_t) length, 0.0f);
    double sum = 0.0;
    const double centre = 0.5 * (length - 1), cut = 0.40 / factor;
    for (int i = 0; i < length; ++i)
    {
        const double t = i - centre;
        const double sinc = std::abs (t) < 1.0e-9 ? 2.0 * cut : std::sin (kTwoPi * cut * t) / (kPi * t);
        const double w = 0.42 + 0.5 * std::cos (kPi * t / centre) + 0.08 * std::cos (2.0 * kPi * t / centre);
        taps[(std::size_t) i] = (float) (sinc * w);
        sum += sinc * w;
    }
    for (auto& t : taps)
        t = (float) (t / sum);
    history.assign ((std::size_t) (2 * length), 0.0f);
    ring.assign ((std::size_t) kSpectrum, 0.0f);
    taper.resize ((std::size_t) kSpectrum);
    for (int i = 0; i < kSpectrum; ++i)
        taper[(std::size_t) i] = (float) (0.42 - 0.5 * std::cos (kTwoPi * (i + 0.5) / kSpectrum) + 0.08 * std::cos (2.0 * kTwoPi * (i + 0.5) / kSpectrum));
    scratch.assign ((std::size_t) kSpectrum, 0.0f);
    re.assign ((std::size_t) (kSpectrum / 2 + 1), 0.0f);
    im.assign ((std::size_t) (kSpectrum / 2 + 1), 0.0f);
    average.assign ((std::size_t) (kSpectrum / 2 + 1), 0.0f);
    sorted.assign (64, 0.0f);
    fft.prepare (kSpectrum);
    for (auto& c : channel)
        c.history.assign ((std::size_t) kHistory, Lines {});
    reset();
}

void DeHum::reset() noexcept
{
    for (auto& c : channel)
    {
        c.model = c.slope = c.sum = Lines {};
        c.harmonic.fill (Harmonic {});
        std::fill (c.history.begin(), c.history.end(), Lines {});
    }
    fill = stepIndex = stepsSince = 0;
    phase = age = 0.0;
    found = false;
    share.fill (0.0f);
    shareSlope.fill (0.0f);
    std::fill (history.begin(), history.end(), 0.0f);
    std::fill (ring.begin(), ring.end(), 0.0f);
    std::fill (average.begin(), average.end(), 0.0f);
    historyPos = ringPos = decimatorFill = sinceSpectrum = spectra = agree = missing = received = 0;
    candidate = 0.0;
    lastMode = -1;
    removedPower = inputPower = 0.0;
    loadOscillators();
}

int DeHum::configure (const ParamSet&, Quality, int) noexcept
{
    reset();
    return 0;
}

void DeHum::begin (double frequency) noexcept
{
    hz = candidate = frequency;
    found = true;
    age = 0.0;
    stepsSince = 0;
    fill = 0;
    for (auto& c : channel)
    {
        c.model = c.slope = c.sum = Lines {};
        c.harmonic.fill (Harmonic {});
        std::fill (c.history.begin(), c.history.end(), Lines {});
    }
    share.fill (0.0f);
    shareSlope.fill (0.0f);
    shapeWindow();
    loadOscillators();
}

/** Eight periods of the hum under a Blackman window: the half-way points to the neighbours are 4 bins away. */
void DeHum::shapeWindow() noexcept
{
    span = std::clamp ((int) std::lround (std::clamp (8.0 / hz, 0.1, 0.4) * fs / step), 16, kHistory);
    double sum = 0.0;
    for (int i = 0; i < span; ++i)
    {
        const double t = (i + 0.5) / span;
        const double w = 0.42 - 0.5 * std::cos (kTwoPi * t) + 0.08 * std::cos (2.0 * kTwoPi * t);
        window[(std::size_t) i] = (float) w;
        sum += w;
    }
    const double bins = 0.5 * hz * span * step / fs;
    for (int i = 0; i < span; ++i)
    {
        const double w = window[(std::size_t) i] / sum, t = kTwoPi * bins * (i + 0.5) / span;
        window[(std::size_t) i] = (float) w;
        windowCos[(std::size_t) i] = (float) (w * std::cos (t));
        windowSin[(std::size_t) i] = (float) (w * std::sin (t));
    }
}

/** Oscillators exp (j h phi) and their rotation per sample, from the fundamental in double precision. */
void DeHum::loadOscillators() noexcept
{
    const double w = kTwoPi * hz / fs;
    const double zr = std::cos (phase), zi = std::sin (phase), dr = std::cos (w), di = std::sin (w);
    double ar = 1.0, ai = 0.0, br = 1.0, bi = 0.0;
    for (int h = 0; h < kMaxHarmonics; ++h)
    {
        const double nr = ar * zr - ai * zi, ni = ar * zi + ai * zr;
        const double mr = br * dr - bi * di, mi = br * di + bi * dr;
        ar = nr;
        ai = ni;
        br = mr;
        bi = mi;
        oscR[(std::size_t) h] = (float) ar;
        oscI[(std::size_t) h] = (float) ai;
        rotR[(std::size_t) h] = (float) br;
        rotI[(std::size_t) h] = (float) bi;
    }
}

void DeHum::process (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    harmonics = std::clamp ((int) std::lround (p.get (Param::HumHarmonics)), 1, kMaxHarmonics);
    const int length = (int) taps.size();
    double removed = 0.0, input = 1.0e-20;

    for (int i = 0; i < n; ++i)
    {
        // Decimated mono copy for the detection.
        const float mono = channels == 2 ? 0.5f * (x[0][i] + x[1][i]) : x[0][i];
        history[(std::size_t) historyPos] = history[(std::size_t) (historyPos + length)] = mono;
        historyPos = historyPos + 1 == length ? 0 : historyPos + 1;
        if (++decimatorFill >= factor)
        {
            decimatorFill = 0;
            ring[(std::size_t) ringPos] = dot (history.data() + historyPos, taps.data(), length);
            ringPos = (ringPos + 1) & (kSpectrum - 1);
            received = std::min (received + 1, kSpectrum);
            if (++sinceSpectrum >= kSpectrum / 16)
            {
                sinceSpectrum = 0;
                detect (p);
            }
        }
        if (! found)
            continue;

        const int used = (std::min (harmonics, std::max (1, (int) (0.48 * fs / hz))) + 3) & ~3;
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = channel[(std::size_t) c];
            __m128 full = _mm_setzero_ps(), out = _mm_setzero_ps();
            const float v = x[c][i];
            const __m128 e = _mm_set1_ps (v);
            for (int h = 0; h < used; h += 4)
            {
                const __m128 cr = _mm_load_ps (oscR.data() + h), ci = _mm_load_ps (oscI.data() + h);
                const __m128 ar = _mm_load_ps (ch.model.re.data() + h), ai = _mm_load_ps (ch.model.im.data() + h);
                const __m128 s = _mm_sub_ps (_mm_mul_ps (ar, cr), _mm_mul_ps (ai, ci));
                full = _mm_add_ps (full, s);
                out = _mm_add_ps (out, _mm_mul_ps (s, _mm_load_ps (share.data() + h)));
                _mm_store_ps (ch.model.re.data() + h, _mm_add_ps (ar, _mm_load_ps (ch.slope.re.data() + h)));
                _mm_store_ps (ch.model.im.data() + h, _mm_add_ps (ai, _mm_load_ps (ch.slope.im.data() + h)));
                _mm_store_ps (ch.sum.re.data() + h, _mm_add_ps (_mm_load_ps (ch.sum.re.data() + h), _mm_mul_ps (e, cr)));
                _mm_store_ps (ch.sum.im.data() + h, _mm_sub_ps (_mm_load_ps (ch.sum.im.data() + h), _mm_mul_ps (e, ci)));
            }
            alignas (16) float lane[4], sub[4];
            _mm_store_ps (lane, full);
            _mm_store_ps (sub, out);
            const float hum = lane[0] + lane[1] + lane[2] + lane[3], take = sub[0] + sub[1] + sub[2] + sub[3];
            x[c][i] = v - take;
            if (context.detector[(std::size_t) c] != nullptr)
                context.detector[(std::size_t) c][i] = hum;
            removed += (double) take * take;
            input += (double) v * v;
        }
        for (int h = 0; h < used; h += 4)
        {
            const __m128 cr = _mm_load_ps (oscR.data() + h), ci = _mm_load_ps (oscI.data() + h);
            const __m128 dr = _mm_load_ps (rotR.data() + h), di = _mm_load_ps (rotI.data() + h);
            _mm_store_ps (oscR.data() + h, _mm_sub_ps (_mm_mul_ps (cr, dr), _mm_mul_ps (ci, di)));
            _mm_store_ps (oscI.data() + h, _mm_add_ps (_mm_mul_ps (cr, di), _mm_mul_ps (ci, dr)));
            _mm_store_ps (share.data() + h, _mm_add_ps (_mm_load_ps (share.data() + h), _mm_load_ps (shareSlope.data() + h)));
        }
        if (++fill >= step)
            endStep (channels, p);
    }
    const double a = std::exp (-(double) n / (0.3 * fs));
    removedPower = a * removedPower + (1.0 - a) * removed / n;
    inputPower = a * inputPower + (1.0 - a) * input / n;
    meter.value.store (found ? (float) hz : 0.0f, std::memory_order_relaxed);
    meter.reductionDb.store ((float) std::clamp (powerToDb (removedPower + 1.0e-20) + 90.0, 0.0, 90.0) * (found ? 1.0f : 0.0f), std::memory_order_relaxed);
    meter.activity.store (found ? (float) clamp01 (std::sqrt (removedPower / std::max (inputPower, 1.0e-20))) : 0.0f, std::memory_order_relaxed);
}

void DeHum::endStep (int channels, const ParamSet& p) noexcept
{
    fill = 0;
    phase = std::fmod (phase + kTwoPi * hz * step / fs, kTwoPi);
    age += step / fs;
    stepIndex = (stepIndex + 1) & (kHistory - 1);
    for (int c = 0; c < channels; ++c)
    {
        auto& ch = channel[(std::size_t) c];
        auto& store = ch.history[(std::size_t) stepIndex];
        const float g = 2.0f / (float) step;
        for (int h = 0; h < kMaxHarmonics; ++h)
        {
            store.re[(std::size_t) h] = ch.sum.re[(std::size_t) h] * g;
            store.im[(std::size_t) h] = ch.sum.im[(std::size_t) h] * g;
        }
        ch.sum = Lines {};
    }
    if (++stepsSince >= std::max (4, span / 8) && age * fs >= span * step)
    {
        estimate (channels, p);
        stepsSince = 0;
    }
    loadOscillators();
}

/** New amplitudes, subtraction gains and frequency, about every 20 ms. */
void DeHum::estimate (int channels, const ParamSet& p) noexcept
{
    const double t = stepsSince * step / fs;
    const double trust0 = p.unit (Param::HumDynamic);
    const double memory = 1.0 / (kPi * p.get (Param::HumWidth));
    // Until the memory is filled every reading counts the same.
    const double forget = std::exp (-t / std::min (memory, std::max (0.1, age)));
    const double devSmooth = 1.0 - std::exp (-t / ZR_TUNED (humSteadyTime, 0.5));
    const double depth = 1.0 - dbToGain (-p.get (Param::HumReduction)), upper = p.unit (Param::HumTilt);
    const double overlap = (double) span * step / fs / t * 0.6;
    const int used = std::min (harmonics, std::max (1, (int) (0.48 * fs / hz)));
    const int ramp = std::max (4, span / 8) * step; // the next estimate comes after this many samples

    double error = 0.0, information = 0.0;
    std::array<double, kMaxHarmonics> shares {};
    std::array<Lines, kMaxChannels> reading {};
    std::array<std::array<double, kMaxHarmonics>, kMaxChannels> around {};
    for (int c = 0; c < channels; ++c)
    {
        auto& ch = channel[(std::size_t) c];
        alignas (16) std::array<float, kMaxHarmonics> cr {}, ci {}, kr {}, ki {}, sr {}, si {};
        for (int i = 0; i < span; ++i)
        {
            const auto& s = ch.history[(std::size_t) ((stepIndex - span + 1 + i) & (kHistory - 1))];
            const __m128 w = _mm_set1_ps (window[(std::size_t) i]), wc = _mm_set1_ps (windowCos[(std::size_t) i]), ws = _mm_set1_ps (windowSin[(std::size_t) i]);
            for (int h = 0; h < used; h += 4)
            {
                const __m128 a = _mm_load_ps (s.re.data() + h), b = _mm_load_ps (s.im.data() + h);
                _mm_store_ps (cr.data() + h, _mm_add_ps (_mm_load_ps (cr.data() + h), _mm_mul_ps (a, w)));
                _mm_store_ps (ci.data() + h, _mm_add_ps (_mm_load_ps (ci.data() + h), _mm_mul_ps (b, w)));
                _mm_store_ps (kr.data() + h, _mm_add_ps (_mm_load_ps (kr.data() + h), _mm_mul_ps (a, wc)));
                _mm_store_ps (ki.data() + h, _mm_add_ps (_mm_load_ps (ki.data() + h), _mm_mul_ps (b, wc)));
                _mm_store_ps (sr.data() + h, _mm_add_ps (_mm_load_ps (sr.data() + h), _mm_mul_ps (a, ws)));
                _mm_store_ps (si.data() + h, _mm_add_ps (_mm_load_ps (si.data() + h), _mm_mul_ps (b, ws)));
            }
        }
        reading[(std::size_t) c].re = cr;
        reading[(std::size_t) c].im = ci;
        for (int h = 0; h < used; ++h)
        {
            const auto i = (std::size_t) h;
            const double ur = kr[i] - si[i], ui = ki[i] + sr[i], lr = kr[i] + si[i], li = ki[i] - sr[i];
            around[(std::size_t) c][i] = 0.5 * (ur * ur + ui * ui + lr * lr + li * li) + 1.0e-13;
        }
        // Rotation of the readings against the model, in units of the fundamental's phase.
        for (int h = 0; h < used; ++h)
        {
            const auto& m = ch.harmonic[(std::size_t) h];
            const double power = m.modelR * m.modelR + m.modelI * m.modelI;
            if (m.weight <= 0.0 || power < 1.0e-13)
                continue;
            const double cross = ci[(std::size_t) h] * m.modelR - cr[(std::size_t) h] * m.modelI;
            const double deviation = (cr[(std::size_t) h] - m.modelR) * (cr[(std::size_t) h] - m.modelR) + (ci[(std::size_t) h] - m.modelI) * (ci[(std::size_t) h] - m.modelI);
            const double r = around[(std::size_t) c][(std::size_t) h] + 0.25 * deviation;
            const double number = h + 1.0;
            const double angle = std::clamp (cross / power, -0.8, 0.8);
            error += number * angle * power / r;
            information += number * number * power / r;
        }
    }

    // Second-order loop, as fast as the readings are clear.
    const double tracking = p.unit (Param::HumTracking);
    double turn = 0.0;
    if (tracking > 0.0 && information > 0.0 && age > 0.3)
    {
        const double e = std::clamp (error / information, -0.5, 0.5);
        const double clear = information / (information + ZR_TUNED (humClear, 30.0));
        const double natural = kTwoPi * ZR_TUNED (humLoop, 1.6) * tracking * clear * (age < 2.0 ? 1.6 : 1.0);
        turn = std::min (0.5, 1.6 * natural * t) * e;
        const double centre = candidate > 0.0 ? candidate : hz;
        hz = std::clamp (hz + natural * natural * t * e / kTwoPi, centre * 0.985, centre * 1.015);
    }

    for (int c = 0; c < channels; ++c)
    {
        auto& ch = channel[(std::size_t) c];
        for (int h = 0; h < kMaxHarmonics; ++h)
        {
            const auto i = (std::size_t) h;
            auto& m = ch.harmonic[i];
            if (h >= used)
            {
                m = Harmonic {};
                ch.model.re[i] = ch.model.im[i] = ch.slope.re[i] = ch.slope.im[i] = 0.0f;
                continue;
            }
            if (turn != 0.0)
            {
                const double cr = std::cos (turn * (h + 1)), ci = std::sin (turn * (h + 1));
                const auto rotate = [cr, ci] (double& a, double& b) {
                    const double r = a * cr - b * ci;
                    b = a * ci + b * cr;
                    a = r;
                };
                rotate (m.sumR, m.sumI);
                rotate (m.modelR, m.modelI);
                rotate (m.devR, m.devI);
            }
            const double zr = reading[(std::size_t) c].re[i], zi = reading[(std::size_t) c].im[i], near = around[(std::size_t) c][i];
            const double dr = zr - m.modelR, di = zi - m.modelI, dev = dr * dr + di * di;
            const double modelPower = m.modelR * m.modelR + m.modelI * m.modelI;
            m.devR += devSmooth * (dr - m.devR);
            m.devI += devSmooth * (di - m.devI);
            m.devPower += devSmooth * (dev - m.devPower);
            const double devMean = m.devR * m.devR + m.devI * m.devI;
            const double steady = age > 1.0 ? smoothstep (devMean / (m.devPower + 1.0e-20), 0.55, 0.85) : 0.0;
            // A reading far from the model without a constant phase is somebody singing on this harmonic.
            const double foreign = age > 0.6 ? dev * (1.0 - steady) : 0.0;
            const double variance = near + foreign + 1.0e-4 * modelPower;
            if (steady > 0.0 && devMean > 6.0 * near + 0.01 * modelPower)
            {
                // The hum itself has changed: the past counts less.
                const double keep = 1.0 - 0.35 * steady;
                m.sumR *= keep;
                m.sumI *= keep;
                m.weight *= keep;
                m.weightedPower *= keep * keep;
            }
            const double w = std::pow (variance, -trust0);
            m.sumR = forget * m.sumR + w * zr;
            m.sumI = forget * m.sumI + w * zi;
            m.weight = forget * m.weight + w;
            m.weightedPower = forget * forget * m.weightedPower + w * w * variance;
            m.modelR = m.sumR / m.weight;
            m.modelI = m.sumI / m.weight;
            const double power = m.modelR * m.modelR + m.modelI * m.modelI;
            const double doubt = overlap * m.weightedPower / (m.weight * m.weight);
            const double trust = std::max (0.0, 1.0 - ZR_TUNED (humDoubt, 2.0) * doubt / (power + 1.0e-20));
            const double tilt = h < 4 ? 1.0 : upper + (1.0 - upper) * std::max (0.0, 1.0 - (h - 3) / 6.0);
            shares[i] += depth * tilt * trust / channels;
            ch.slope.re[i] = (float) ((m.modelR - ch.model.re[i]) / ramp);
            ch.slope.im[i] = (float) ((m.modelI - ch.model.im[i]) / ramp);
        }
    }
    for (int h = 0; h < kMaxHarmonics; ++h)
        shareSlope[(std::size_t) h] = (float) ((shares[(std::size_t) h] - share[(std::size_t) h]) / ramp);
}

/** Fundamental from the averaged spectrum: the comb with the largest sum of lines above their surroundings. */
void DeHum::detect (const ParamSet& p) noexcept
{
    const int mode = p.choice (Param::HumMode);
    const double manual = p.get (Param::HumFrequency);
    if (mode != lastMode || (mode == 3 && std::abs (manual - lastManual) > 0.01))
    {
        lastMode = mode;
        lastManual = manual;
        agree = missing = 0;
        candidate = 0.0;
        found = false;
        if (mode != 0)
            begin (mode == 1 ? 50.0 : (mode == 2 ? 60.0 : manual));
    }
    // The first look after 1.4 s, then with the full window.
    const int length = received >= kSpectrum ? kSpectrum : kSpectrum / 2, stride = kSpectrum / length;
    if (received < length)
        return;
    std::fill (scratch.begin(), scratch.end(), 0.0f);
    for (int i = 0; i < length; ++i)
        scratch[(std::size_t) i] = ring[(std::size_t) ((ringPos - length + i) & (kSpectrum - 1))] * taper[(std::size_t) (i * stride)] * (float) stride;
    fft.forward (scratch.data(), re.data(), im.data());
    ++spectra;
    const float keep = (float) std::min (0.93, 1.0 - 1.0 / spectra);
    const int bins = kSpectrum / 2 + 1;
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        average[i] = keep * average[i] + (1.0f - keep) * (re[i] * re[i] + im[i] * im[i]) * (1.0f / (float) kSpectrum);
    }

    const double binHz = lowRate / kSpectrum;
    const auto line = [&] (double f) {
        // Height of the strongest bin near f over the median of its surroundings, dB.
        const int centre = (int) std::lround (f / binHz);
        if (centre < 20 || centre + 18 >= bins)
            return 0.0;
        float top = 0.0f;
        for (int k = centre - 1; k <= centre + 1; ++k)
            top = std::max (top, average[(std::size_t) k]);
        int count = 0;
        for (int k = 6; k <= 17; ++k)
        {
            sorted[(std::size_t) count++] = average[(std::size_t) (centre - k)];
            sorted[(std::size_t) count++] = average[(std::size_t) (centre + k)];
        }
        std::nth_element (sorted.begin(), sorted.begin() + count / 2, sorted.begin() + count);
        return std::clamp (powerToDb ((double) top + 1.0e-16) - powerToDb ((double) sorted[(std::size_t) (count / 2)] + 1.0e-16) - 6.0, 0.0, 24.0);
    };
    double best = 0.0, bestHz = 0.0, bestTop = 0.0;
    int bestLines = 0;
    // Auto looks for the two mains frequencies only: a held bass note must not be taken for hum.
    const double centres[2] = { mode == 0 || mode == 1 ? 50.0 : (mode == 2 ? 60.0 : manual), 60.0 };
    for (int k = 0; k < (mode == 0 ? 2 : 1); ++k)
        for (double f = centres[k] * 0.985; f <= centres[k] * 1.015; f += 0.04)
        {
            double sum = 0.0, top = 0.0;
            int lines = 0;
            for (int h = 1; h <= 12 && h * f < 0.38 * lowRate; ++h)
            {
                const double v = line (h * f);
                sum += v / (1.0 + 0.04 * h);
                lines += v > 4.0 ? 1 : 0;
                top = std::max (top, h <= 3 ? v : 0.0);
            }
            if (sum > best)
            {
                best = sum;
                bestHz = f;
                bestLines = lines;
                bestTop = top;
            }
        }
    // Two lines of the comb, or one of the first three standing 22 dB out of its surroundings.
    const bool comb = bestLines >= 2 && best > ZR_TUNED (humPresent, 18.0);
    const bool present = comb || bestTop > ZR_TUNED (humSingle, 16.0);
    if (present)
    {
        // Exact frequency from the interpolated peaks. The strongest of the first three lines is the anchor; the
        // others count only when they agree with it.
        const auto peak = [&] (double f) {
            int k = (int) std::lround (f / binHz);
            for (const int j : { k - 1, k + 1 })
                if (average[(std::size_t) j] > average[(std::size_t) k])
                    k = j;
            const double l = powerToDb (average[(std::size_t) (k - 1)] + 1.0e-20), m = powerToDb (average[(std::size_t) k] + 1.0e-20), r = powerToDb (average[(std::size_t) (k + 1)] + 1.0e-20);
            const double d = l - 2.0 * m + r;
            return (k + (d < -1.0e-6 ? std::clamp (0.5 * (l - r) / d, -0.5, 0.5) : 0.0)) * binHz;
        };
        int first = 1;
        for (int h = 2; h <= 3; ++h)
            if (line (h * bestHz) > line (first * bestHz))
                first = h;
        const double anchor = peak (first * bestHz) / first;
        double sum = 0.0, weight = 0.0;
        for (int h = 1; h <= 12 && h * anchor < 0.38 * lowRate; ++h)
        {
            const double v = line (h * anchor), at = peak (h * anchor);
            if (h != first && (v <= 6.0 || std::abs (at / h - anchor) > 0.03 + 0.1 / h))
                continue;
            sum += v * h * at;
            weight += v * h * h;
        }
        if (weight > 0.0)
            bestHz = std::clamp (sum / weight, bestHz * 0.992, bestHz * 1.008);
    }
    if (mode != 0)
    {
        if (present)
            candidate = bestHz;
        return;
    }
    // A single line must also stand still: hum does, to a few hundredths of a hertz; no voice does.
    if (present && std::abs (bestHz - candidate) < (comb ? 0.3 : 0.05))
        ++agree;
    else if (present)
    {
        candidate = bestHz;
        agree = 1;
    }
    missing = present ? 0 : missing + 1;
    if (present && agree >= (comb ? 3 : 12) && (! found || std::abs (bestHz - hz) > 0.8))
        begin (bestHz);
    else if (found && missing > 80)
        found = false;
}

} // namespace zygote::repair
