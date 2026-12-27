#include "DSP/Modules/DeWind.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Tune.h"
#include "DSP/Spectral/Harmonics.h"
#include "DSP/Spectral/LsaGain.h"

namespace zygote::repair
{
namespace
{
constexpr int kRatioWindow = 512; // values, 10.7 ms apart
}

void DeWind::prepare (double, int maxBinsIn)
{
    prepareNetwork (maxBinsIn, false, true);
    maxBins = maxBinsIn;
    const auto n = (std::size_t) maxBins;
    for (auto& c : state)
    {
        for (auto* v : { &c.average, &c.memoryRe, &c.memoryIm, &c.pastPower, &c.nowPower, &c.tonal, &c.wind, &c.gain, &c.clean, &c.now })
            v->assign (n, 0.0f);
        c.ratio.prepare (maxBins, kRatioWindow, -28.0f, 4.0f);
        c.historyRe.assign (n * kMaxLag, 0.0f);
        c.historyIm.assign (n * kMaxLag, 0.0f);
    }
    for (auto* v : { &weight, &position, &density, &harmonic, &possible, &chance, &work, &crossRe, &crossIm, &power0, &power1 })
        v->assign (n, 0.0f);
    prefix.assign (n + 1, 0.0f);
    (void) LsaTable::instance();
}

void DeWind::configure (const ParamSet& p, const SpectralLayout& l) noexcept
{
    stage.configure (l);
    const bool changed = l.size != layout.size || l.hop != layout.hop || l.latency != layout.latency || bins != l.bins;
    layout = l;
    bins = l.bins;
    norm = 1.0 / ((double) l.size * l.size);
    lag = std::clamp (l.size / l.hop, 1, kMaxLag);
    every = std::max (1, (int) std::lround (0.0107 / l.hopSeconds()));
    for (int k = 0; k < bins; ++k)
    {
        const double hz = std::max (k * l.binHz(), 0.5 * l.binHz());
        position[(std::size_t) k] = (float) std::log2 (std::max (hz, 40.0) / 100.0); // the line is level below 40 Hz
        density[(std::size_t) k] = 1.0f / (float) (k + 1);                           // equal weight per octave
    }
    focus = -1.0;
    (void) p;
    if (changed)
        reset();
}

void DeWind::reset() noexcept
{
    resetNetwork();
    for (auto& c : state)
    {
        for (auto* v : { &c.average, &c.memoryRe, &c.memoryIm, &c.pastPower, &c.nowPower, &c.historyRe, &c.historyIm, &c.tonal, &c.wind, &c.clean })
            std::fill (v->begin(), v->end(), 0.0f);
        std::fill (c.gain.begin(), c.gain.end(), 1.0f);
        c.slope = 3.0f;
        c.turbulent = c.scene = c.presence = c.level = 0.0f;
        c.low = c.usual = 0.0f;
        c.ratio.reset();
        c.since = -1;
    }
    std::fill (crossRe.begin(), crossRe.end(), 0.0f);
    std::fill (crossIm.begin(), crossIm.end(), 0.0f);
    std::fill (power0.begin(), power0.end(), 0.0f);
    std::fill (power1.begin(), power1.end(), 0.0f);
    historyAt = seen = waited = 0;
    talking = pitch = pause = heard = 0.0f;
    level = {};
}

/** Where in the spectrum a voice can be: nowhere below its fundamental, nowhere while the range that carries speech
    (1.2 - 5 kHz, where wind is weak) is at its floor, and only above some hundred hertz in unvoiced sounds. */
void DeWind::locateVoice (const VoiceFrame& voice) noexcept
{
    const float now = std::clamp (voice.voicing * voice.active * 1.4f, 0.0f, 1.0f) * std::clamp ((voice.partials - 1.05f) * 4.0f, 0.0f, 1.0f);
    float clear = 0.0f;
    for (int b = 6; b <= 9; ++b)
        clear = std::max (clear, voice.bandDb[(std::size_t) b] - voice.bandFloorDb[(std::size_t) b]);
    heard = (float) smoothstep (clear, ZR_TUNED (windHeard, 4.0), ZR_TUNED (windHeard, 4.0) + 8.0);
    if (now > 0.4f && voice.f0 > 60.0f)
        pitch = voice.f0;
    // Strong wind hides the pitch for moments: a voice lasts while the speech range is active.
    talking = std::max (now, talking * layout.coefficient (0.15) * heard);
    const float silent = (1.0f - heard) * (1.0f - std::min (1.0f, 2.0f * talking));
    pause = silent < pause ? silent : silent + layout.coefficient (ZR_TUNED (windPause, 0.08)) * (pause - silent);
    harmonicWeights (voice, layout, harmonic.data(), top);
    for (int k = 0; k < top; ++k)
    {
        const float f = (float) (k * layout.binHz());
        const float voiced = pitch > 0.0f ? std::clamp ((f / pitch - 0.5f) * 4.0f, 0.0f, 1.0f) : 1.0f;
        const float unvoiced = std::clamp ((f - 250.0f) / 450.0f, 0.0f, 1.0f) * heard;
        possible[(std::size_t) k] = unvoiced + talking * (std::max (voiced, unvoiced) - unvoiced);
    }
}

/** Wind power of one channel. */
void DeWind::analyse (Channel& c, const float* re, const float* im, const SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const auto& voice = frame.context->voice->at (frame.time);
    const double adaptive = p.unit (Param::WindAdaptive);
    const float a = layout.coefficient (ZR_TUNED (windAverage, 0.0319) * std::pow (0.3, adaptive));
    const float m = layout.coefficient (ZR_TUNED (windMemory, 0.09));
    const int upper = std::max (3, layout.bin (300.0) + 1), lowest = std::max (2, layout.bin (200.0) + 1);
    float* pastRe = c.historyRe.data() + (std::ptrdiff_t) historyAt * maxBins;
    float* pastIm = c.historyIm.data() + (std::ptrdiff_t) historyAt * maxBins;

    // 1. Power, and correlation with the frame one window earlier: close to one for anything that keeps its phase.
    for (int k = 0; k < top; ++k)
    {
        const auto i = (std::size_t) k;
        const float x = re[k], y = im[k], u = pastRe[k], v = pastIm[k], n = (float) norm;
        const float now = (x * x + y * y) * n + 1.0e-16f;
        c.average[i] = now + a * (c.average[i] - now);
        c.now[i] = now;
        const float cr = (x * u + y * v) * n, ci = (y * u - x * v) * n, before = (u * u + v * v) * n;
        c.memoryRe[i] = m * c.memoryRe[i] + (1.0f - m) * cr;
        c.memoryIm[i] = m * c.memoryIm[i] + (1.0f - m) * ci;
        c.nowPower[i] = m * c.nowPower[i] + (1.0f - m) * now;
        c.pastPower[i] = m * c.pastPower[i] + (1.0f - m) * before;
        pastRe[k] = x;
        pastIm[k] = y;
        const float r = (c.memoryRe[i] * c.memoryRe[i] + c.memoryIm[i] * c.memoryIm[i]) / (c.nowPower[i] * c.pastPower[i] + 1.0e-30f);
        c.tonal[i] = std::clamp ((r - (float) ZR_TUNED (windTonalFloor, 0.3)) * 1.7f, 0.0f, 1.0f);
    }

    // 2. Straight line through the logarithm of the turbulent part over log-frequency, voice and peaks counted little.
    const int first = 1, last = std::min (top, layout.bin (std::clamp (1.2 * p.get (Param::WindFocus), 300.0, 1500.0)) + 1);
    float line = 0.0f, slope = c.slope;
    for (int pass = 0; pass < 3; ++pass)
    {
        double sw = 1.0e-9, sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0;
        for (int k = first; k < last; ++k)
        {
            const auto i = (std::size_t) k;
            if (pass == 0)
                work[i] = fastLog2 (c.average[i] * (1.0f - 0.9f * c.tonal[i]) + 1.0e-14f);
            float w = density[i] * (1.0f - 0.97f * harmonic[i]) * (1.0f - 0.9f * c.tonal[i]) * (1.0f + 3.0f * (1.0f - possible[i]));
            if (pass > 0)
            {
                const float above = work[i] - (line - slope * position[i]);
                w *= above > 0.0f ? 1.0f / (1.0f + (float) ZR_TUNED (windRobust, 1.2) * above * above) : 1.0f;
            }
            sw += w;
            sx += w * position[i];
            sy += w * work[i];
            sxx += w * position[i] * position[i];
            sxy += w * position[i] * work[i];
        }
        const double mx = sx / sw, my = sy / sw, prior = ZR_TUNED (windPrior, 0.3) + ZR_TUNED (windPriorVoice, 20.0) * talking;
        const double vxx = sxx / sw - mx * mx, vxy = sxy / sw - mx * my;
        slope = (float) std::clamp ((-vxy + prior * c.slope) / (vxx + prior), 1.0, 5.0);
        line = (float) (my + slope * mx);
    }
    const float follow = layout.coefficient (0.4);
    c.slope = slope + (1.0f - (1.0f - follow) * c.presence * (1.0f - talking)) * (c.slope - slope); // learned while nobody speaks

    // 3. The wind: its level below 60 Hz times the shape of its spectrum.
    {
        const int edge = std::max (2, (int) (66.0 / layout.binHz()) + 1);
        float now = 1.0e-16f;
        for (int k = 1; k < edge; ++k)
            now += (re[k] * re[k] + im[k] * im[k]) * (float) norm / (float) (edge - 1);
        const float g = layout.coefficient (ZR_TUNED (windGust, 0.03091));
        c.low = now + g * (c.low - now);
        const float base = fastLog2 (c.low);
        // A digital silence has no shape: its zeros would fill the window and hide the wind for seconds.
        c.usual = std::max (c.usual * layout.coefficient (10.0), c.low);
        if (waited == 0 && now > 1.0e-5f * c.usual && now > 1.0e-3f * c.low)
        {
            for (int k = 0; k < top; ++k)
                work[(std::size_t) k] = fastLog2 (c.average[(std::size_t) k]) - base;
            c.ratio.push (work.data(), top, (int) (ZR_TUNED (windWindow, 3.583) / (every * layout.hopSeconds())), (float) ZR_TUNED (windQuantile, 0.02621));
        }
        // Until a second of it has been heard, no more than 9 dB less per octave above 47 Hz.
        const float known = std::min (1.0f, (float) c.ratio.size() / 60.0f);
        for (int k = 0; k < top; ++k)
        {
            const auto i = (std::size_t) k;
            const float seenShape = c.ratio.get (std::max (1, k)), usual = -3.0f * std::max (0.0f, position[i] + 1.09f);
            work[i] = known * seenShape + (1.0f - known) * std::min (seenShape, usual);
        }
        // Smoothed over a third of an octave.
        prefix[0] = 0.0f;
        for (int k = 0; k < top; ++k)
            prefix[(std::size_t) k + 1] = prefix[(std::size_t) k] + work[(std::size_t) k];
        const float bias = (float) ZR_TUNED (windBias, 2.367), mix = (float) ZR_TUNED (windLine, 0.0);
        for (int k = 0; k < top; ++k)
        {
            const auto i = (std::size_t) k;
            const int h = (int) ((float) k * 0.122f), lo = std::max (0, k - h), hi = std::min (top, k + h + 1);
            const float wind = base + (prefix[(std::size_t) hi] - prefix[(std::size_t) lo]) / (float) (hi - lo) + bias;
            c.wind[i] = fastExp2 (wind + mix * (line - slope * position[i] + 2.0f - wind));
        }
    }

    // 4. Is it wind? Loud enough against the voice, steep, and without phase memory: a bass note keeps its phase.
    double modelled = 1.0e-14, turbulent = 0.0, all = 1.0e-14;
    for (int k = 0; k < upper; ++k)
    {
        const auto i = (std::size_t) k;
        modelled += std::min (fastExp2 (line - slope * position[i]) + pause * std::max (0.0f, c.average[i] - fastExp2 (line - slope * position[i])), c.average[i]);
        if (k >= lowest || k * layout.binHz() < 35.0)
            continue; // around zero frequency a tone meets its own mirror image and has no steady phase
        // Right after an onset there is no earlier frame to compare with: no proof of turbulence.
        turbulent += std::min (c.nowPower[i], 1.5f * c.pastPower[i]) * (1.0f - c.tonal[i]);
        all += c.nowPower[i];
    }
    // Every note of a bass line begins without a memory and soon has one; wind never gets one.
    const float steady = 1.0f - (1.0f - layout.coefficient (ZR_TUNED (windShare, 0.2))) * (1.0f - 0.9f * talking);
    c.turbulent = (float) (turbulent / all) + steady * (c.turbulent - (float) (turbulent / all));
    c.level = (float) powerToDb (2.0 * modelled);
    const double sensitivity = p.unit (Param::WindDetection);
    const double threshold = voice.speechLevelDb + ZR_TUNED (windThreshold, -32.0) - 28.0 * (sensitivity - 0.5);
    double evidence = smoothstep (c.level - threshold, -5.0, 5.0) * smoothstep (slope, 1.0, 1.8) * smoothstep (c.turbulent, ZR_TUNED (windTurbulentLow, 0.36), ZR_TUNED (windTurbulentHigh, 0.56));
    // Moving air is strongest at the very bottom, a voice at its pitch, however low and rough it is.
    double bottom = 1.0e-13, above = 1.0e-13;
    const int split = std::max (1, (int) std::floor (62.0 / layout.binHz()));
    for (int k = 1; k < std::max (split + 2, layout.bin (260.0) + 1); ++k)
        (k <= split ? bottom : above) += c.average[(std::size_t) k];
    const double airy = clamp01 ((powerToDb (bottom) - powerToDb (above) - ZR_TUNED (windAiryFrom, -5.0)) / ZR_TUNED (windAiryWidth, 5.0));
    // In a pause any turbulence will do (recorders with a low cut); under a voice it is neither proof nor the opposite.
    const double unknown = (1.0 - pause) * (1.0 - airy);
    evidence *= 1.0 - unknown;
    // Wind belongs to the scene: it is believed after a moment and stays for more than a second.
    const float up = layout.coefficient (ZR_TUNED (windUp, 0.08)), down = layout.coefficient (ZR_TUNED (windDown, 1.0) * (1.0 + ZR_TUNED (windHold, 9.0) * unknown)), pace = evidence > c.scene ? up : down;
    const float s = 1.0f - (1.0f - pace) * (1.0f - 0.9f * talking); // a voice says little about the wind
    c.scene = (float) evidence + s * (c.scene - (float) evidence);
    c.presence = (float) smoothstep (c.scene, 0.2, 0.55);
}

/** Where the voice can be, as a prior probability for every bin. */
void DeWind::expectVoice (const ParamSet& p) noexcept
{
    const float trust = 0.4f + (float) p.unit (Param::WindVoice);
    const float onHarmonic = (float) ZR_TUNED (windHarmonic, 0.6631), between = (float) ZR_TUNED (windBetween, 0.01522), other = (float) ZR_TUNED (windUnvoiced, 0.6258);
    const float width = (float) ZR_TUNED (windWidth, 31.39), lowest = (float) ZR_TUNED (windLowest, 142.5), fade = (float) ZR_TUNED (windFade, 1473.0);
    const float idle = (float) ZR_TUNED (windIdle, 0.3587);
    const float v = pitch > 0.0f ? talking : 0.0f;
    for (int k = 0; k < top; ++k)
    {
        const float f = (float) (k * layout.binHz());
        float h = 0.0f;
        if (v > 0.0f && f > 0.6f * pitch)
        {
            const float d = (f - pitch * std::max (1.0f, std::floor (f / pitch + 0.5f))) / (width + 0.012f * f);
            h = fastExp2 (-0.7213475f * d * d);
            h += (1.0f - h) * 0.6f * std::clamp ((f - fade) * 0.001f, 0.0f, 1.0f); // the pitch is not exact enough up there
        }
        const float u = std::clamp (0.5f * fastLog2 (std::max (f, 1.0f) / lowest), 0.0f, 1.0f) * (idle + (1.0f - idle) * heard);
        const float q = v * (onHarmonic * h + between) + (1.0f - v) * other * u;
        chance[(std::size_t) k] = std::clamp (q * trust, 0.001f, 0.97f);
    }
}

/** Gain of one channel from the wind power in c.wind: log-spectral amplitude, weighted with the probability that a voice is
    there at all (Cohen and Berdugo 2001). */
void DeWind::computeGain (Channel& c, const SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const auto& voice = frame.context->voice->at (frame.time);
    const auto& lsa = LsaTable::instance();
    const float reduction = (float) p.get (Param::WindReduction);
    const float keep = std::pow ((float) ZR_TUNED (windPriorMemory, 0.985), (float) (layout.hopSeconds() / 0.0053333));
    const float bass = (float) p.unit (Param::WindBass), least = fastDbToPower ((float) ZR_TUNED (windXiMin, -31.79));
    const float transient = (float) p.unit (Param::WindTransient) * std::clamp (voice.onset / 9.0f - 0.2f, 0.0f, 1.0f) * heard; // the flutter of the wind is no attack
    const float attack = layout.coefficient (ZR_TUNED (windAttack, 0.0003311)), release = layout.coefficient (ZR_TUNED (windRelease, 0.002704) * std::pow (0.35, p.unit (Param::WindAdaptive) - 0.6));
    const int bassTop = layout.bin (180.0);
    const float bottom = 0.55f * (talking > 0.3f && pitch > 60.0f ? pitch : 110.0f); // no voice below it
    for (int k = 0; k < top; ++k)
    {
        const auto i = (std::size_t) k;
        const float w = c.wind[i] * c.presence * weight[i] + 1.0e-18f;
        const float gamma = std::min (c.now[i] / w, 1.0e6f), instant = gamma > 1.0f ? gamma - 1.0f : 0.0f;
        const float xi = std::max (keep * c.clean[i] / w + (1.0f - keep) * instant, least), s = xi / (1.0f + xi), v = std::max (s * gamma, 1.0e-4f);
        const float here = std::max (std::min (s * lsa.factor (v), 1.0f), 1.0e-4f);
        // Notes of a bass keep their phase as a voice does.
        const float q = std::max (chance[i], k <= bassTop ? bass * c.tonal[i] : 0.0f);
        const float present = 1.0f / (1.0f + (1.0f - q) / q * (1.0f + xi) * fastExp2 (-1.442695f * std::min (v, 60.0f)));
        const float f = (float) (k * layout.binHz()), depth = f < bottom ? 2.0f * reduction : reduction;
        float g = fastExp2 (present * fastLog2 (here) - (1.0f - present) * depth * 0.1660964f);
        g = std::max (g, fastDbToGain (-depth));
        g += (1.0f - g) * transient * std::clamp ((gamma - 1.0f) * 0.5f, 0.0f, 1.0f) * chance[i];
        const float a = g > c.gain[i] ? attack : release;
        c.gain[i] = g + a * (c.gain[i] - g);
        c.clean[i] = c.gain[i] * c.gain[i] * c.now[i];
    }
}

void DeWind::processFrame (SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const int engine = p.choice (Param::WindEngine);
    if (engine == 0 || ! stage.ready())
    {
        workAlone();
        repair (frame);
        return;
    }
    afterFamily (frame, bins, 1.0f / kNoisePrior, [&] { // only De-Noise can have worked before
        if (engine == 1 && networkAlone (layout))
        {
            answer (frame, bins, remains (p.get (Param::WindReduction), 40.0));
            meter.value.store (0.0f, std::memory_order_relaxed); // a network does not tell the level of the wind
            return;
        }
        const Shares shares { (float) ZR_TUNED (hyWindUnsure, 0.2), (float) ZR_TUNED (hyWindSure, 0.8), (float) ZR_TUNED (hyWindRange, 4.0) };
        beside (frame, bins, remains (p.get (Param::WindReduction), 40.0), stage.knowsAllVoices() ? trustedShares() : shares, [this] (SpectralFrame& f) { repair (f); });
    });
}

void DeWind::repair (SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const auto& voice = frame.context->voice->at (frame.time);
    if (p.get (Param::WindFocus) != focus)
    {
        focus = p.get (Param::WindFocus);
        top = std::min (bins, std::max (4, layout.bin (2.0 * focus) + 2));
        for (int k = 0; k < bins; ++k)
            weight[(std::size_t) k] = (float) (1.0 - smoothstep (std::log2 (std::max (1.0, k * layout.binHz()) / focus), 0.0, 1.0));
    }
    locateVoice (voice);
    expectVoice (p);

    const int channels = frame.channels;
    for (int d = 0; d < channels; ++d)
        analyse (state[(std::size_t) d], frame.re[(std::size_t) d], frame.im[(std::size_t) d], frame);
    historyAt = (historyAt + 1) % lag;
    waited = (waited + 1) % every;
    ++seen;

    // A recording on one side of a stereo track has nothing to compare: the empty side is no second capsule.
    int only = -1;
    if (channels == 2)
    {
        const float keep = layout.coefficient (0.3);
        for (int d = 0; d < 2; ++d)
        {
            float sum = 0.0f;
            for (int k = 1; k < bins; ++k)
                sum += frame.re[(std::size_t) d][k] * frame.re[(std::size_t) d][k] + frame.im[(std::size_t) d][k] * frame.im[(std::size_t) d][k];
            level[(std::size_t) d] = sum + keep * (level[(std::size_t) d] - sum);
        }
        only = level[1] < 1.0e-4f * level[0] ? 0 : (level[0] < 1.0e-4f * level[1] ? 1 : -1);
    }
    const float stereo = channels == 2 && only < 0 ? (float) p.unit (Param::WindStereo) : 0.0f;
    if (stereo > 0.0f)
    {
        // Two capsules hear the same voice and different turbulence: what they do not share is wind.
        const float m = layout.coefficient (0.06), n = (float) norm;
        const float* r0 = frame.re[0];
        const float* i0 = frame.im[0];
        const float* r1 = frame.re[1];
        const float* i1 = frame.im[1];
        for (int k = 0; k < top; ++k)
        {
            const auto i = (std::size_t) k;
            crossRe[i] = m * crossRe[i] + (1.0f - m) * (r0[k] * r1[k] + i0[k] * i1[k]) * n;
            crossIm[i] = m * crossIm[i] + (1.0f - m) * (i0[k] * r1[k] - r0[k] * i1[k]) * n;
            power0[i] = m * power0[i] + (1.0f - m) * (r0[k] * r0[k] + i0[k] * i0[k]) * n;
            power1[i] = m * power1[i] + (1.0f - m) * (r1[k] * r1[k] + i1[k] * i1[k]) * n;
            const float shared = std::sqrt ((crossRe[i] * crossRe[i] + crossIm[i] * crossIm[i]) / (power0[i] * power1[i] + 1.0e-30f));
            const float own = std::clamp ((0.92f - shared) * 1.4f, 0.0f, 1.0f) * stereo;
            state[0].wind[i] = std::max (state[0].wind[i], own * state[0].average[i]);
            state[1].wind[i] = std::max (state[1].wind[i], own * state[1].average[i]);
        }
    }
    for (int d = 0; d < channels; ++d)
        computeGain (state[(std::size_t) d], frame);
    if (channels == 2 && frame.context->linked)
    {
        // Linked: one gain. Wind differs between the capsules, so the stereo control moves towards one gain each.
        for (int k = 0; k < top; ++k)
        {
            const auto i = (std::size_t) k;
            const float g = only >= 0 ? state[(std::size_t) only].gain[i] : std::sqrt (state[0].gain[i] * state[1].gain[i]);
            work[i] = g;
        }
    }
    double removed = 0.0, before = 1.0e-20;
    for (int d = 0; d < channels; ++d)
    {
        auto& c = state[(std::size_t) d];
        const bool linked = channels == 2 && frame.context->linked;
        float* re = frame.re[(std::size_t) d];
        float* im = frame.im[(std::size_t) d];
        for (int k = 0; k < top; ++k)
        {
            const auto i = (std::size_t) k;
            const float g = linked ? work[i] + stereo * (c.gain[i] - work[i]) : c.gain[i];
            const float power = re[k] * re[k] + im[k] * im[k];
            removed += (1.0f - g * g) * power;
            before += power;
            re[k] *= g;
            im[k] *= g;
        }

        // Gusts for the defect graph.
        if (c.presence > 0.5f && c.since < 0)
        {
            c.since = frame.time;
            c.strongest = c.level;
        }
        if (c.since >= 0)
        {
            c.strongest = std::max (c.strongest, c.level);
            if (c.presence < 0.25f || frame.time - c.since > (std::int64_t) (2.0 * layout.sampleRate))
            {
                DefectEvent e;
                e.type = DefectType::Wind;
                e.start = c.since;
                e.length = (std::int32_t) (frame.time - c.since);
                e.severity = (float) clamp01 ((c.strongest - voice.speechLevelDb + 24.0) / 36.0);
                e.confidence = 0.8f;
                e.lowHz = 20.0f;
                e.highHz = (float) focus;
                e.channel = (std::uint8_t) (1 << d);
                e.repaired = true;
                frame.context->events->add (e);
                c.since = -1;
            }
        }
    }
    if (frame.wantDetector)
        for (int d = 0; d < channels; ++d)
            for (int k = 0; k < bins; ++k)
            {
                // The modelled wind: the input weighted by its share.
                const auto i = (std::size_t) k;
                const auto& c = state[(std::size_t) d];
                const float share = k < top ? std::sqrt (std::min (1.0f, c.wind[i] * c.presence * weight[i] / (c.average[i] + 1.0e-18f))) / std::max (c.gain[i], 0.01f) : 0.0f;
                frame.re[(std::size_t) d][k] *= share;
                frame.im[(std::size_t) d][k] *= share;
            }
    meter.reductionDb.store ((float) std::clamp (-powerToDb (std::max (1.0e-6, 1.0 - removed / before)), 0.0, 60.0), std::memory_order_relaxed);
    meter.activity.store (std::max (state[0].presence, channels == 2 ? state[1].presence : 0.0f), std::memory_order_relaxed);
    meter.value.store (state[0].level, std::memory_order_relaxed);
}

} // namespace zygote::repair
