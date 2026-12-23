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
    pauses.assign ((std::size_t) (kSpectrum / 2 + 1), 0.0f);
    sorted.assign (64, 0.0f);
    local.assign ((std::size_t) kSpectrum, 0.0f);
    fft.prepare (kSpectrum);
    for (auto& c : channel)
    {
        c.history.assign ((std::size_t) kHistory, Lines {});
        c.reading.assign ((std::size_t) kMaxHarmonics, Readings {});
    }
    reset();
}

void DeHum::reset() noexcept
{
    for (auto& c : channel)
    {
        c.model = c.slope = c.sum = Lines {};
        c.harmonic.fill (Harmonic {});
        std::fill (c.history.begin(), c.history.end(), Lines {});
        c.inPower = c.humPower = 0.0f;
        c.present = 1.0f;
        c.zeros = 0;
    }
    fill = stepIndex = stepsSince = readings = readingPos = 0;
    phase = age = offset = 0.0;
    found = false;
    share.fill (0.0f);
    shareSlope.fill (0.0f);
    std::fill (history.begin(), history.end(), 0.0f);
    std::fill (ring.begin(), ring.end(), 0.0f);
    std::fill (average.begin(), average.end(), 0.0f);
    std::fill (pauses.begin(), pauses.end(), 0.0f);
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
    age = offset = 0.0;
    stepsSince = fill = readings = readingPos = 0;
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
    const float follow = (float) (1.0 - std::exp (-1.0 / (0.010 * fs))), leave = (float) (1.0 - std::exp (-1.0 / (0.0004 * fs))), come = (float) (1.0 - std::exp (-1.0 / (0.002 * fs)));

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
            const float hum = lane[0] + lane[1] + lane[2] + lane[3];
            float take = sub[0] + sub[1] + sub[2] + sub[3];
            // A recording that contains the hum is never much quieter than the hum.
            ch.zeros = std::abs (v) < 1.0e-6f ? ch.zeros + 1 : 0;
            ch.inPower += follow * (v * v - ch.inPower);
            ch.humPower += follow * (hum * hum - ch.humPower);
            const bool gone = ch.zeros > 8 || ch.inPower < 0.1f * ch.humPower;
            ch.present += gone ? -leave * ch.present : come * (1.0f - ch.present);
            take *= ch.present;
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
    // How much quieter the whole signal has become.
    meter.reductionDb.store (found ? (float) std::clamp (-powerToDb (std::max (1.0e-6, 1.0 - removedPower / std::max (inputPower, 1.0e-20))), 0.0, 60.0) : 0.0f, std::memory_order_relaxed);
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
        if (ch.present > 0.5f)
            for (int h = 0; h < kMaxHarmonics; ++h)
            {
                store.re[(std::size_t) h] = ch.sum.re[(std::size_t) h] * g;
                store.im[(std::size_t) h] = ch.sum.im[(std::size_t) h] * g;
            }
        else
            store = ch.model; // silence says nothing about the hum: what is known stays
        ch.sum = Lines {};
    }
    if (++stepsSince >= std::max (4, span / 8) && age * fs >= span * step)
    {
        estimate (channels, p);
        stepsSince = 0;
    }
    loadOscillators();
}

/** Iteratively reweighted average of the readings: weight = age / (voice around the harmonic + squared distance from
    the estimate), the maximum-likelihood location under errors with heavy tails. `support` counts the readings that
    agree with the result, `error` is its variance. */
DeHum::Fit DeHum::refine (const Readings& r, int count, double dynamic, double floor, double re0, double im0, int passes) const noexcept
{
    const int start = readingPos + kReadings - count; // oldest of the last `count`
    const float* yr = r.re.data() + start;
    const float* yi = r.im.data() + start;
    const float* v = r.around.data() + start;
    const float* d = decay.data() + kReadings - count;
    const __m128 k = _mm_set1_ps ((float) dynamic), f = _mm_set1_ps ((float) floor);
    Fit fit;
    fit.re = re0;
    fit.im = im0;
    const auto total = [] (__m128 x) {
        alignas (16) float t[4];
        _mm_store_ps (t, x);
        return (double) t[0] + t[1] + t[2] + t[3];
    };
    for (int pass = 0; pass < passes; ++pass)
    {
        const __m128 mr = _mm_set1_ps ((float) fit.re), mi = _mm_set1_ps ((float) fit.im);
        __m128 sr = _mm_setzero_ps(), si = sr, sw = sr, se = sr, ss = sr, sq = sr;
        for (int i = 0; i < count; i += 4) // count is a multiple of four
        {
            const __m128 a = _mm_loadu_ps (yr + i), b = _mm_loadu_ps (yi + i), near = _mm_loadu_ps (v + i), age4 = _mm_loadu_ps (d + i);
            const __m128 dr = _mm_sub_ps (a, mr), di = _mm_sub_ps (b, mi);
            const __m128 spread = _mm_add_ps (near, _mm_add_ps (_mm_mul_ps (dr, dr), _mm_mul_ps (di, di)));
            const __m128 w = _mm_div_ps (age4, _mm_add_ps (f, _mm_mul_ps (k, spread)));
            sr = _mm_add_ps (sr, _mm_mul_ps (w, a));
            si = _mm_add_ps (si, _mm_mul_ps (w, b));
            sw = _mm_add_ps (sw, w);
            sq = _mm_add_ps (sq, _mm_mul_ps (w, w));
            se = _mm_add_ps (se, _mm_mul_ps (_mm_mul_ps (w, w), spread));
            ss = _mm_add_ps (ss, _mm_div_ps (_mm_mul_ps (age4, near), spread));
        }
        fit.weight = total (sw) + 1.0e-30;
        fit.re = total (sr) / fit.weight;
        fit.im = total (si) / fit.weight;
        fit.error = total (se) / (fit.weight * fit.weight);
        fit.support = total (ss);
        fit.number = fit.weight * fit.weight / (total (sq) + 1.0e-30);
    }
    return fit;
}

/** New amplitudes, subtraction gains and frequency, about every 20 ms. */
void DeHum::estimate (int channels, const ParamSet& p) noexcept
{
    const int ramp = std::max (4, span / 8) * step; // the next estimate comes after this many samples
    const double t = ramp / fs;
    const double dynamic = p.unit (Param::HumDynamic);
    const double level = std::pow (1.0 - dynamic, ZR_TUNED (humDynPow, 4.0));
    const double memory = 1.0 / (kPi * p.get (Param::HumWidth));
    const double depth = 1.0 - dbToGain (-p.get (Param::HumReduction)), upper = p.unit (Param::HumTilt);
    const double overlap = std::max (1.0, 0.6 * span * step / ramp); // readings per independent reading
    const int used = std::min (harmonics, std::max (1, (int) (0.48 * fs / hz)));

    readingPos = (readingPos + 1) & (kReadings - 1);
    readings = std::min (readings + 1, kReadings);
    const int count = std::max (4, std::min ({ readings, kReadings, (int) std::ceil (4.0 * memory / t) }) & ~3);
    {
        const double forget = std::exp (-t / memory);
        double d = 1.0;
        for (int i = kReadings - 1; i >= kReadings - count; --i)
        {
            decay[(std::size_t) i] = (float) d;
            d *= forget;
        }
    }

    double error = 0.0, information = 0.0;
    std::array<double, kMaxHarmonics> shares {}, powers {};
    std::array<std::array<double, 2>, kMaxHarmonics> turn {};
    for (int h = 0; h < used; ++h)
        turn[(std::size_t) h] = { std::cos (offset * (h + 1)), std::sin (offset * (h + 1)) };
    const int slot = (readingPos + kReadings - 1) & (kReadings - 1);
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
        for (int h = 0; h < used; ++h)
        {
            const auto i = (std::size_t) h;
            auto& r = ch.reading[i];
            auto& m = ch.harmonic[i];
            const double ur = kr[i] - si[i], ui = ki[i] + sr[i], lr = kr[i] + si[i], li = ki[i] - sr[i];
            const double around = 0.5 * (ur * ur + ui * ui + lr * lr + li * li) + 1.0e-13;
            const double zr = cr[i] * turn[i][0] + ci[i] * turn[i][1], zi = ci[i] * turn[i][0] - cr[i] * turn[i][1];
            for (const int at : { slot, slot + kReadings })
            {
                r.re[(std::size_t) at] = (float) zr;
                r.im[(std::size_t) at] = (float) zi;
                r.around[(std::size_t) at] = (float) around;
            }
            // Rotation of the new reading against the model, in units of the fundamental's phase.
            const double power = m.re * m.re + m.im * m.im;
            if (m.valid && power > 1.0e-13)
            {
                const double deviation = (zr - m.re) * (zr - m.re) + (zi - m.im) * (zi - m.im);
                const double spread = around + 0.25 * deviation, number = h + 1.0;
                error += number * std::clamp ((zi * m.re - zr * m.im) / power, -0.8, 0.8) * power / spread;
                information += number * number * power / spread;
            }

            // Average level of the voice here: with Dynamic Detection at 0 every reading weighs the same.
            const int start = readingPos + kReadings - count;
            double mean = 0.0;
            for (int j = 0; j < count; j += 4)
                mean += r.around[(std::size_t) (start + j)];
            mean = mean * 4.0 / count;
            const double floor = level * (mean + power) + 1.0e-6 * power + 1.0e-13;
            Fit fit = m.valid ? refine (r, count, 1.0 - level, floor, m.re, m.im, 2) : Fit {};
            if (! m.valid || (readings + h) % 4 == 0)
            {
                // Other starting points: the clearest reading of the memory and the newest ones.
                int clearest = 0;
                for (int j = 1; j < count; ++j)
                    if (r.around[(std::size_t) (start + j)] < r.around[(std::size_t) (start + clearest)])
                        clearest = j;
                double nr = 0.0, ni = 0.0;
                const int newest = std::min (count, 8);
                for (int j = count - newest; j < count; ++j)
                {
                    nr += r.re[(std::size_t) (start + j)] / newest;
                    ni += r.im[(std::size_t) (start + j)] / newest;
                }
                const Fit a = refine (r, count, 1.0 - level, floor, r.re[(std::size_t) (start + clearest)], r.im[(std::size_t) (start + clearest)], 3);
                const Fit b = refine (r, count, 1.0 - level, floor, nr, ni, 3);
                if (! m.valid || a.support > 1.05 * fit.support)
                    fit = a;
                if (b.support > 1.05 * fit.support)
                    fit = b;
            }
            m.re = fit.re;
            m.im = fit.im;
            m.valid = true;

            // An amplitude that does not stand out of its own uncertainty is not hum: nothing is subtracted. A few
            // readings always agree with each other, so they prove less.
            const double independent = fit.number / overlap;
            const double certain = (m.re * m.re + m.im * m.im) / (overlap * fit.error + 1.0e-20) / (1.0 + ZR_TUNED (humFew, 8.0) / (independent * independent));
            const double trust = smoothstep (certain, ZR_TUNED (humSure0, 4.0), ZR_TUNED (humSure1, 12.0));
            const double tilt = h < 4 ? 1.0 : upper + (1.0 - upper) * std::max (0.0, 1.0 - (h - 3) / 6.0);
            // One share for both channels, by the hum each of them has: an empty channel has no say.
            const double hum = m.re * m.re + m.im * m.im + 1.0e-16;
            shares[i] += depth * tilt * trust * hum;
            powers[i] += hum;
        }
    }

    // Second-order loop, as fast as the readings are clear.
    const double tracking = p.unit (Param::HumTracking);
    if (tracking > 0.0 && information > 0.0 && age > 0.3)
    {
        const double e = std::clamp (error / information, -0.5, 0.5);
        const double clear = information / (information + ZR_TUNED (humClear, 30.0));
        const double natural = kTwoPi * ZR_TUNED (humLoop, 1.6) * tracking * clear * (age < 2.0 ? 1.6 : 1.0);
        offset += std::min (0.5, 1.6 * natural * t) * e;
        const double centre = candidate > 0.0 ? candidate : hz;
        hz = std::clamp (hz + natural * natural * t * e / kTwoPi, centre * 0.985, centre * 1.015);
    }

    for (int c = 0; c < channels; ++c)
    {
        auto& ch = channel[(std::size_t) c];
        for (int h = 0; h < kMaxHarmonics; ++h)
        {
            const auto i = (std::size_t) h;
            if (h >= used)
            {
                ch.harmonic[i] = Harmonic {};
                ch.model.re[i] = ch.model.im[i] = ch.slope.re[i] = ch.slope.im[i] = 0.0f;
                continue;
            }
            const auto& m = ch.harmonic[i];
            const double cr = std::cos (offset * (h + 1)), ci = std::sin (offset * (h + 1));
            ch.slope.re[i] = (float) ((m.re * cr - m.im * ci - ch.model.re[i]) / ramp);
            ch.slope.im[i] = (float) ((m.re * ci + m.im * cr - ch.model.im[i]) / ramp);
        }
    }
    for (int h = 0; h < kMaxHarmonics; ++h)
        shareSlope[(std::size_t) h] = (float) ((shares[(std::size_t) h] / std::max (powers[(std::size_t) h], 1.0e-30) - share[(std::size_t) h]) / ramp);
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
    ++spectra;
    const float keep = (float) std::min (0.93, 1.0 - 1.0 / spectra);
    const int bins = kSpectrum / 2 + 1;
    const auto add = [&] (std::vector<float>& to) {
        fft.forward (scratch.data(), re.data(), im.data());
        for (std::size_t i = 0; i < (std::size_t) bins; ++i)
            to[i] = keep * to[i] + (1.0f - keep) * (re[i] * re[i] + im[i] * im[i]) * (1.0f / (float) kSpectrum);
    };
    std::fill (scratch.begin(), scratch.end(), 0.0f);
    for (int i = 0; i < length; ++i)
        scratch[(std::size_t) i] = ring[(std::size_t) ((ringPos - length + i) & (kSpectrum - 1))] * taper[(std::size_t) (i * stride)] * (float) stride;
    add (average);
    // A second look. Hum goes on while the voice pauses. Every moment counts by the inverse of its power, so the pauses decide: a hum far
    // below the voice stands out of them, and what the voice does in between hardly matters.
    {
        const int reach = std::max (4, (int) std::lround (ZR_TUNED (humReach, 0.03) * lowRate));
        const auto at = [&] (int i) { return ring[(std::size_t) ((ringPos - length + i) & (kSpectrum - 1))]; };
        double sum = 0.0;
        for (int i = 0; i < reach; ++i)
            sum += (double) at (i) * at (i);
        for (int i = 0; i < length; ++i)
        {
            if (i + reach < length)
                sum += (double) at (i + reach) * at (i + reach);
            if (i - reach - 1 >= 0)
                sum -= (double) at (i - reach - 1) * at (i - reach - 1);
            local[(std::size_t) i] = (float) std::max (0.0, sum) / (float) (std::min (length, i + reach + 1) - std::max (0, i - reach));
        }
        for (int i = 0; i < 128; ++i)
            quietest[(std::size_t) i] = local[(std::size_t) (i * (length / 128))];
        std::nth_element (quietest.begin(), quietest.begin() + 16, quietest.end());
        const float base = quietest[16] * (float) ZR_TUNED (humBase, 1.0) + 1.0e-13f, power = (float) ZR_TUNED (humPower, 1.0);
        double weights = 0.0;
        for (int i = 0; i < length; ++i)
        {
            const float w = std::pow (base / (base + local[(std::size_t) i]), power) * taper[(std::size_t) (i * stride)];
            scratch[(std::size_t) i] = at (i) * w;
            weights += w;
        }
        const float level = (float) (0.42 * kSpectrum / std::max (weights, 1.0e-9));
        for (int i = 0; i < length; ++i)
            scratch[(std::size_t) i] *= level;
    }
    add (pauses);

    const double binHz = lowRate / kSpectrum;
    // Until the early short spectra have left the average a line is twice as wide.
    const int skirt = spectra > 30 ? 3 : 6;
    struct Finding
    {
        double hz = 0.0, top = 0.0;
        bool comb = false, present = false;
    };
    const auto search = [&] (const std::vector<float>& average) {
        const auto line = [&] (double f) {
            // Height of the peak near f over the median of its surroundings and over its own skirts, dB: hum is as narrow
            // as the window allows, a partial of a voice is not.
            int k = (int) std::lround (f / binHz);
            if (k < 20 || k + 19 >= bins)
                return 0.0;
            for (const int j : { k - 1, k + 1 })
                if (average[(std::size_t) j] > average[(std::size_t) k])
                    k = j;
            int count = 0;
            for (int j = 6; j <= 17; ++j)
            {
                sorted[(std::size_t) count++] = average[(std::size_t) (k - j)];
                sorted[(std::size_t) count++] = average[(std::size_t) (k + j)];
            }
            std::nth_element (sorted.begin(), sorted.begin() + count / 2, sorted.begin() + count);
            const double around = std::max (sorted[(std::size_t) (count / 2)], 0.5f * (average[(std::size_t) (k - skirt)] + average[(std::size_t) (k + skirt)]));
            return std::clamp (powerToDb ((double) average[(std::size_t) k] + 1.0e-16) - powerToDb (around + 1.0e-16) - 6.0, 0.0, 45.0);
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
        const bool comb = bestLines >= 2 && best > ZR_TUNED (humPresent, 10.0);
        const bool present = comb || bestTop > ZR_TUNED (humSingle, 16.0);
        if (present)
        {
            // Exact frequency from the interpolated peaks: one of the first three lines is the anchor, the one with which
            // most of the others agree.
            const auto peak = [&] (double f) {
                int k = (int) std::lround (f / binHz);
                for (const int j : { k - 1, k + 1 })
                    if (average[(std::size_t) j] > average[(std::size_t) k])
                        k = j;
                const double l = powerToDb (average[(std::size_t) (k - 1)] + 1.0e-20), m = powerToDb (average[(std::size_t) k] + 1.0e-20), r = powerToDb (average[(std::size_t) (k + 1)] + 1.0e-20);
                const double d = l - 2.0 * m + r;
                return (k + (d < -1.0e-6 ? std::clamp (0.5 * (l - r) / d, -0.5, 0.5) : 0.0)) * binHz;
            };
            const auto gather = [&] (double anchor, double& sum, double& weight) {
                double score = 0.0;
                for (int h = 1; h <= 12 && h * anchor < 0.38 * lowRate; ++h)
                {
                    const double v = line (h * anchor), at = peak (h * anchor);
                    if (v <= 6.0 || std::abs (at / h - anchor) > 0.03 + 0.1 / h)
                        continue;
                    score += v;
                    sum += v * h * at;
                    weight += v * h * h;
                }
                return score;
            };
            double sum = 0.0, weight = 0.0, score = 0.0;
            for (int h = 1; h <= 3; ++h)
            {
                double a = 0.0, b = 0.0;
                const double v = gather (peak (h * bestHz) / h, a, b) * (1.0 - 0.12 * (h - 1));
                if (v > score)
                {
                    score = v;
                    sum = a;
                    weight = b;
                }
            }
            if (weight > 0.0)
                bestHz = std::clamp (sum / weight, bestHz * 0.992, bestHz * 1.008);
        }
        return Finding { bestHz, bestTop, comb, present };
    };
    Finding now = search (average);
    // The pauses alone decide only while nothing else shows a hum: their short pieces blur the frequency a little.
    const bool fromPauses = ! now.present;
    if (fromPauses)
        now = search (pauses);
    // A bass note is steady as well, and its end is quiet: G sharp lies 1.9 Hz above 50 Hz, B flat 1.7 Hz below 60 Hz. The
    // mains never leave their frequency by that much; for a tape that runs at the wrong speed there is Manual.
    if (mode == 0 && std::min (std::abs (now.hz - 50.0), std::abs (now.hz - 60.0)) > (fromPauses ? 0.25 : ZR_TUNED (humMains, 0.6)))
        now.present = false;
    if (mode != 0)
    {
        if (now.present)
            candidate = now.hz;
        return;
    }
    const auto [bestHz, bestTop, comb, present] = now;
    // A single line must also stand still: hum does, to a few hundredths of a hertz; no voice does.
    if (present && std::abs (bestHz - candidate) < (comb ? 0.3 : 0.05))
        ++agree;
    else if (present)
    {
        candidate = bestHz;
        agree = 1;
    }
    missing = present ? 0 : missing + 1;
    if (present && agree >= (comb ? 3 : (bestTop > 28.0 ? 5 : 12)) && (! found || (! fromPauses && std::abs (bestHz - hz) > 0.8)))
        begin (bestHz);
    else if (found && missing > 80)
        found = false;
}

} // namespace zygote::repair
