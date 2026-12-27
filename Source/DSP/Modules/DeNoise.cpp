#include "DSP/Modules/DeNoise.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Tune.h"
#include "DSP/Spectral/LsaGain.h"

namespace zygote::repair
{
namespace
{
    constexpr int kSubWindows = 8;
    enum Mode
    {
        Spectral = 0,
        Voice,
        Broadband,
        Adaptive,
        Neural,
        Hybrid
    };
}

void DeNoise::prepare (double sampleRate, int maxBinsIn)
{
    prepareNetwork (maxBinsIn, false, true);
    fs = sampleRate;
    maxBins = maxBinsIn;
    const auto n = (std::size_t) maxBins;
    for (auto& c : state)
    {
        for (auto* v : { &c.lambda, &c.blockSum, &c.smoothPower, &c.currentMin, &c.floorMin, &c.cleanPrev, &c.gain, &c.learnSum, &c.learned, &c.lasting, &c.crossRe, &c.crossIm, &c.standing })
            v->assign (n, 0.0f);
        for (auto* v : { &c.coRe, &c.coIm, &c.coNow, &c.coThen })
            v->assign (n, 0.0f);
        c.lagRe.assign (n * kLagFrames, 0.0f);
        c.lagIm.assign (n * kLagFrames, 0.0f);
        c.pastRe.assign (n * kToneSteps, 0.0f);
        c.pastIm.assign (n * kToneSteps, 0.0f);
        c.subMin.assign ((std::size_t) kSubWindows, std::vector<float> (n, 1.0e30f));
        for (auto& b : c.block)
            b.assign (n, 0.0f);
    }
    for (auto* v : { &power, &loose, &noise, &work, &work2, &rangeWeight, &spread, &decayAbove, &decayBelow, &midRe, &midIm })
        v->assign (n, 0.0f);
    prefix.assign (n + 1, 0.0f);
    (void) LsaTable::instance();
    bins = maxBins;
    learnedValid = false;
    learnFrames = 0;
}

void DeNoise::configure (const ParamSet& p, const SpectralLayout& l) noexcept
{
    stage.configure (l);
    const bool changed = l.size != layout.size || l.hop != layout.hop || l.latency != layout.latency || bins != l.bins;
    if (changed && learnedValid && bins != l.bins)
    {
        // Resample the learned profile to the new resolution (power per bin of a normalised transform).
        for (auto& c : state)
        {
            std::copy (c.learned.begin(), c.learned.begin() + bins, work.begin());
            for (int k = 0; k < l.bins; ++k)
            {
                const double pos = (double) k * (bins - 1) / (l.bins - 1);
                const int i = std::min ((int) pos, bins - 2);
                const float f = (float) (pos - i);
                c.learned[(std::size_t) k] = work[(std::size_t) i] + f * (work[(std::size_t) i + 1] - work[(std::size_t) i]);
            }
        }
    }
    layout = l;
    bins = l.bins;
    normalise = 1.0 / l.size;
    blockFrames = std::max (1, (int) std::lround (0.0172 / l.hopSeconds()));
    // Spreading of the masking model: 12 dB per critical band upwards, 27 dB downwards.
    for (int k = 0; k < bins; ++k)
    {
        const double hz = k * l.binHz();
        const double width = 25.0 + 75.0 * std::pow (1.0 + 1.4e-6 * hz * hz, 0.69);
        decayAbove[(std::size_t) k] = (float) dbToPower (-12.0 * l.binHz() / width);
        decayBelow[(std::size_t) k] = (float) dbToPower (-27.0 * l.binHz() / width);
    }
    if (changed)
        reset();
    toneSpacing = std::max (1, (int) std::lround (0.0213 / l.hopSeconds()));
    // Time searched for the minimum: 3.4 s (slow) .. 0.9 s (fast), 1.76 s in the middle.
    subLength = std::max (2, (int) std::lround (0.425 * std::pow (0.27, p.unit (Param::NoiseAdaptive)) / (blockFrames * l.hopSeconds())));
}

void DeNoise::reset() noexcept
{
    resetNetwork();
    for (auto& c : state)
    {
        std::fill (c.lambda.begin(), c.lambda.end(), 0.0f);
        std::fill (c.blockSum.begin(), c.blockSum.end(), 0.0f);
        for (auto& b : c.block)
            std::fill (b.begin(), b.end(), 0.0f);
        std::fill (c.smoothPower.begin(), c.smoothPower.end(), 0.0f);
        std::fill (c.currentMin.begin(), c.currentMin.end(), 1.0e30f);
        std::fill (c.floorMin.begin(), c.floorMin.end(), 0.0f);
        std::fill (c.cleanPrev.begin(), c.cleanPrev.end(), 0.0f);
        std::fill (c.gain.begin(), c.gain.end(), 1.0f);
        for (auto* v : { &c.lasting, &c.pastRe, &c.pastIm, &c.crossRe, &c.crossIm, &c.standing, &c.coRe, &c.coIm, &c.coNow, &c.coThen, &c.lagRe, &c.lagIm })
            std::fill (v->begin(), v->end(), 0.0f);
        for (auto& s : c.subMin)
            std::fill (s.begin(), s.end(), 1.0e30f);
        c.level = 1.0f;
        c.previousFrame = 0.0f;
    }
    subIndex = subCount = tracked = blockFill = blockCount = 0;
    speaking = gated = 0.0f;
    heard = 1.0f;
    toneCount = toneAt = toneSeen = voicedFrames = subFrames = 0;
    settle = layout.size / std::max (1, layout.hop);
    resting = true;
}

/** Noise power estimate for one detection channel; `pw` is normalised power per bin.

    Two estimators check each other. The lower one is the smallest average over about 70 ms found in the last seconds:
    the average has a finite memory, so it is free of the voice as soon as a pause holds one such stretch. (A recursive
    average still carries the voice through a pause of 100 ms: +13 dB of error on dense speech.) The upper one is the
    presence-weighted recursion of Gerkmann & Hendriks (2012), which follows changes within tens of milliseconds; it may
    leave the lower one only by a factor that depends on whether somebody is speaking. */
void DeNoise::track (Channel& c, const float* pw, const ParamSet& p, float speech) noexcept
{
    const int mode = p.choice (Param::NoiseMode);
    const int content = p.choice (Param::Content);
    double speed = p.unit (Param::NoiseAdaptive);
    if (content == 1)
        speed *= 0.4; // the tail of a hall is incoherent as well: patience tells it from noise
    if (mode == Adaptive)
        speed = 0.5 + 0.5 * speed;
    const float an = layout.coefficient (ZR_TUNED (dnTrack, 0.997) * std::pow (0.07, speed)); // 450 ms .. 32 ms
    constexpr float xiH1 = 31.6228f;                                      // 15 dB, Gerkmann & Hendriks 2012
    constexpr float ratio = xiH1 / (1.0f + xiH1);
    const float logOnePlus = std::log2 (1.0f + xiH1);
    const bool first = tracked == 0;

    // Average over four blocks of about 17 ms and its minimum.
    const bool smear = layout.quality == Quality::Studio;
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        const float x = smear && k > 0 && k + 1 < bins ? 0.25f * (pw[i - 1] + pw[i + 1]) + 0.5f * pw[i] : pw[i];
        c.blockSum[i] += x + 1.0e-16f;
    }
    if (blockFill + 1 >= blockFrames)
    {
        auto& block = c.block[(std::size_t) (blockCount & 3)];
        const float scale = 1.0f / (float) blockFrames;
        for (int k = 0; k < bins; ++k)
        {
            block[(std::size_t) k] = c.blockSum[(std::size_t) k] * scale;
            c.blockSum[(std::size_t) k] = 0.0f;
        }
        if (blockCount >= 3)
        {
            // Mean over minimum of stationary noise, by the time searched (0.055, 0.11 .. 3.5 s) and the layout. Measured.
            static constexpr float kBias[3][7] = { { 1.20f, 1.47f, 1.82f, 2.16f, 2.54f, 2.92f, 3.32f },
                                                   { 1.22f, 1.59f, 1.97f, 2.40f, 2.87f, 3.38f, 3.94f },
                                                   { 1.19f, 1.54f, 1.89f, 2.30f, 2.74f, 3.23f, 3.77f } };
            const double blockSeconds = blockFrames * layout.hopSeconds();
            const double searched = std::min ((blockCount - 2) * blockSeconds, (kSubWindows * subLength + subCount) * blockSeconds);
            const float pos = std::clamp ((float) std::log2 (std::max (searched, 0.055) / 0.055), 0.0f, 5.999f);
            const auto& row = kBias[(std::size_t) layout.quality];
            const float bias = row[(int) pos] + (pos - (float) (int) pos) * (row[(int) pos + 1] - row[(int) pos]);
            for (int k = 0; k < bins; ++k)
            {
                const auto i = (std::size_t) k;
                const float mean = 0.25f * (c.block[0][i] + c.block[1][i] + c.block[2][i] + c.block[3][i]);
                c.currentMin[i] = std::min (c.currentMin[i], mean);
                c.smoothPower[i] = mean;
                c.floorMin[i] = c.currentMin[i];
            }
            for (const auto& s : c.subMin)
                for (int k = 0; k < bins; ++k)
                    c.floorMin[(std::size_t) k] = std::min (c.floorMin[(std::size_t) k], s[(std::size_t) k]);
            for (int k = 0; k < bins; ++k)
                c.floorMin[(std::size_t) k] *= bias;
        }
    }

    if (first)
    {
        // Playback may begin in the middle of a word. Noise fills the valleys between the harmonics as well as the peaks: the lowest
        // of nine neighbours (a ninth of the mean, for noise), averaged over thirteen.
        const int side = std::max (1, (int) std::lround (190.0 / layout.binHz()));
        for (int k = 0; k < bins; ++k)
        {
            float lowest = pw[(std::size_t) k];
            for (int j = std::max (0, k - side); j <= std::min (bins - 1, k + side); ++j)
                lowest = std::min (lowest, pw[(std::size_t) j]);
            work[(std::size_t) k] = lowest;
        }
        prefix[0] = 0.0f;
        for (int k = 0; k < bins; ++k)
            prefix[(std::size_t) k + 1] = prefix[(std::size_t) k] + work[(std::size_t) k];
        const float scale = (float) ZR_TUNED (dnBegin, 0.8) * (float) (2 * side + 1);
        for (int k = 0; k < bins; ++k)
        {
            const int lo = std::max (0, k - 3 * side / 2), hi = std::min (bins, k + 3 * side / 2 + 1);
            c.lambda[(std::size_t) k] = std::min (pw[(std::size_t) k], scale * (prefix[(std::size_t) hi] - prefix[(std::size_t) lo]) / (float) (hi - lo)) + 1.0e-16f;
        }
        return;
    }
    const float a = an * (tracked * layout.hopSeconds() < 0.35 ? 0.6f : 1.0f); // quicker convergence at the start
    // Digital silence between the words: the recording was edited or gated, a floor heard under the words alone is mostly voice.
    const double reach = ZR_TUNED (dnTalk, 7.364) + (1.5 - ZR_TUNED (dnTalk, 7.364)) * smoothstep (gated, 0.1, 0.5);
    const float talk = (float) (reach + 5.0 * speed), quiet = content == 1 ? talk : (float) (ZR_TUNED (dnQuiet, 3.632) + 25.0 * speed);
    const float room = quiet + (talk - quiet) * speech;                         // how far above the lower estimate
    const bool bounded = blockCount >= 4;
    // The minimum of a few hundred milliseconds of speech is speech: it holds the estimate up only after a while.
    const float least = 0.9f * (float) smoothstep (tracked * layout.hopSeconds(), ZR_TUNED (dnLeast0, 0.15), ZR_TUNED (dnLeast1, 0.8));
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        const float x = pw[i] + 1.0e-16f;
        const float l = c.lambda[i];
        const float g = std::min (x / l, 200.0f);
        const float pr = 1.0f / (1.0f + fastExp2 (logOnePlus - 1.442695f * g * ratio));
        float next = a * l + (1.0f - a) * (pr * l + (1.0f - pr) * x);
        if (bounded)
            next = std::max (std::min (next, c.floorMin[i] * room), c.floorMin[i] * least);
        c.lambda[i] = std::max (next, 1.0e-16f);
    }

    // Chords close together beat in one bin and look incoherent. Where they lie there is no telling; but noise does not rise towards
    // the bass faster than 6 dB per octave plus a little, and between 2.5 and 7 kHz it is often heard alone.
    if (content > 0)
    {
        const int from = layout.bin (2500.0), to = std::min (bins, layout.bin (7000.0));
        float sum = 0.0f;
        for (int k = from; k < to; ++k)
            sum += fastLog2 (c.lambda[(std::size_t) k]);
        const float reference = fastExp2 (sum / (float) std::max (1, to - from)) * fastDbToPower ((float) ZR_TUNED (dnSlopeMargin, 3.0));
        for (int k = 1; k < from; ++k)
        {
            const float ratioOf = (float) from / (float) k;
            auto& l = c.lambda[(std::size_t) k];
            l = std::min (l, reference * ratioOf * ratioOf);
        }
        c.lambda[0] = std::min (c.lambda[0], c.lambda[1]);
    }

    // Broadband prior: noise is smooth over frequency, so narrow peaks of the estimate are programme
    // (sustained notes) unless the mode is meant to catch tonal noise.
    float limit = 0.0f; // allowed excess over the smoothed spectrum
    if (mode == Broadband)
        limit = 1.6f;
    else if (mode == Voice || mode == Neural || mode == Hybrid)
        limit = content == 1 ? 2.5f : 6.0f;
    else if (content == 1)
        limit = 4.0f;
    const float music = (float) p.unit (Param::NoiseMusic);
    if (music > 0.0f)
        limit = limit > 0.0f ? limit * (1.0f - 0.5f * music) + 0.8f * music : 12.0f - 10.0f * music;
    if (limit > 0.0f)
    {
        const float patience = content == 1 || mode == Broadband ? 14.0f : 3.5f; // seconds
        const float stand = 1.0f - layout.coefficient (patience), fall = layout.coefficient (0.6);
        // Mean of the logarithm over +-1/6 octave (at least +-4 bins) through a prefix sum.
        prefix[0] = 0.0f;
        for (int k = 0; k < bins; ++k)
            prefix[(std::size_t) k + 1] = prefix[(std::size_t) k] + fastLog2 (c.lambda[(std::size_t) k]) * 0.0625f;
        for (int k = 0; k < bins; ++k)
        {
            const int half = 4 + k / 8;
            const int lo = std::max (0, k - half), hi = std::min (bins, k + half + 1);
            const float mean = (prefix[(std::size_t) hi] - prefix[(std::size_t) lo]) * 16.0f / (float) (hi - lo);
            // A peak stays in the estimate when it keeps its phase over half a second (the tone of a machine), or when it has
            // been standing for seconds although the lower estimate rests under held notes (a narrow band of noise).
            const float smooth = fastExp2 (mean);
            auto& l = c.lambda[(std::size_t) k];
            float& lasting = c.lasting[(std::size_t) k];
            const bool peak = bounded && l > limit * smooth && c.floorMin[(std::size_t) k] > 0.4f * l;
            lasting = peak ? lasting + stand * (1.0f - lasting) : lasting * fall;
            const float square = lasting * lasting, tone = content == 1 ? 0.0f : c.standing[(std::size_t) k];
            const float top = smooth * limit * (1.0f + 1000.0f * std::max (square * square, tone));
            if (l > top)
                l = top + 0.1f * (l - top);
        }
    }
}

/** Tones of machines. The phase of a bin is compared with its phase half a second earlier; the direction of the difference is
    averaged over two seconds, so loud words in between count no more than the pauses. A whine or a hum keeps the difference.
    A voice does not: a drift of its pitch by one hertz turns it by three radians. */
void DeNoise::findStandingTones (Channel& c, const float* re, const float* im) noexcept
{
    const int top = std::min (bins, (int) (9000.0 / layout.binHz()));
    const float a = (float) std::exp (-toneSpacing * layout.hopSeconds() / 2.0), b = 1.0f - a;
    float* pr = c.pastRe.data() + (std::ptrdiff_t) toneAt * maxBins;
    float* pi = c.pastIm.data() + (std::ptrdiff_t) toneAt * maxBins;
    // The averages have to hold a second and a half before they mean anything.
    const double seen = (toneSeen - kToneSteps) * toneSpacing * layout.hopSeconds();
    const float trust = (float) smoothstep (seen, 1.0, 2.0);
    for (int k = 1; k < top; ++k)
    {
        const auto i = (std::size_t) k;
        const float x = re[k], y = im[k], u = pr[k], v = pi[k];
        if (toneSeen >= kToneSteps)
        {
            const float w = b / std::sqrt ((x * x + y * y) * (u * u + v * v) + 1.0e-24f);
            c.crossRe[i] = a * c.crossRe[i] + w * (x * u + y * v);
            c.crossIm[i] = a * c.crossIm[i] + w * (y * u - x * v);
            const float steady = std::sqrt (c.crossRe[i] * c.crossRe[i] + c.crossIm[i] * c.crossIm[i]);
            c.standing[i] = trust * (float) smoothstep (steady, ZR_TUNED (dnTone0, 0.45), ZR_TUNED (dnTone1, 0.70));
        }
        pr[k] = x;
        pi[k] = y;
    }
}

/** Music has no pauses: its held and fading notes are the quietest thing there is, and would pass for noise. But a note keeps its
    phase from one window to the next one that shares no sample with it, and noise does not: only what is incoherent counts. */
void DeNoise::removeTones (Channel& c, const float* re, const float* im) noexcept
{
    const int lag = std::clamp (layout.size / layout.hop, 1, kLagFrames);
    const float a = layout.coefficient (ZR_TUNED (dnCoherence, 0.06)), b = 1.0f - a;
    c.lagAt = (c.lagAt + 1) % lag;
    float* pr = c.lagRe.data() + (std::ptrdiff_t) c.lagAt * maxBins;
    float* pi = c.lagIm.data() + (std::ptrdiff_t) c.lagAt * maxBins;
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        const float x = re[k], y = im[k], u = pr[k], v = pi[k];
        c.coRe[i] = a * c.coRe[i] + b * (x * u + y * v);
        c.coIm[i] = a * c.coIm[i] + b * (y * u - x * v);
        c.coNow[i] = a * c.coNow[i] + b * (x * x + y * y);
        c.coThen[i] = a * c.coThen[i] + b * (u * u + v * v);
        const float kept = (c.coRe[i] * c.coRe[i] + c.coIm[i] * c.coIm[i]) / (c.coNow[i] * c.coThen[i] + 1.0e-24f);
        // Squared: under a strong note the noise is hidden anyway, and may be underestimated.
        const float free = std::min (1.0f, (float) ZR_TUNED (dnLoose, 1.0) * (1.0f - std::min (kept, 1.0f)));
        loose[i] = power[i] * (free * free + 1.0e-6f);
        pr[k] = x;
        pi[k] = y;
    }
}

void DeNoise::computeGain (Channel& c, const float* pw, const SpectralFrame& frame) noexcept
{
    const ParamSet& p = *frame.context->params;
    const int profile = p.choice (Param::NoiseProfile);
    const auto& voice = frame.context->voice->at (frame.time);
    const float sensitivity = (float) p.unit (Param::NoiseSensitivity);
    const float threshold = fastDbToPower ((float) p.get (Param::NoiseThreshold));
    const float artifact = (float) p.unit (Param::NoiseArtifact);
    const float smoothing = (float) p.unit (Param::NoiseSmoothing);
    const float voiceKeep = (float) p.unit (Param::NoiseVoice);
    const float transientKeep = (float) p.unit (Param::NoiseTransient);
    const float reduction = (float) p.get (Param::NoiseReduction);

    // 1. Noise power in use: automatic, learned, or the learned shape at the tracked level.
    const bool useLearned = learnedValid && profile > 0;
    if (! useLearned)
        std::copy (c.lambda.begin(), c.lambda.begin() + bins, noise.begin());
    else if (profile == 1)
        std::copy (c.learned.begin(), c.learned.begin() + bins, noise.begin());
    else
    {
        double top = 0.0, bottom = 1.0e-20;
        for (int k = 2; k < bins; ++k)
        {
            const float r = std::min (c.lambda[(std::size_t) k] / (c.learned[(std::size_t) k] + 1.0e-18f), 16.0f);
            top += std::sqrt (r);
            bottom += 1.0;
        }
        const double ratio = std::clamp (top / bottom, 0.25, 4.0);
        const float a = layout.coefficient (0.5);
        c.level = a * c.level + (1.0f - a) * (float) (ratio * ratio);
        for (int k = 0; k < bins; ++k)
            noise[(std::size_t) k] = c.learned[(std::size_t) k] * c.level;
    }
    // The estimate is the mean noise power; the sensitivity moves the decision above it.
    const float over = threshold * (float) ZR_TUNED (dnOver, 0.9895) * (0.55f + 1.5f * sensitivity * sensitivity + 0.55f * sensitivity);
    for (int k = 0; k < bins; ++k)
        noise[(std::size_t) k] = noise[(std::size_t) k] * over + 1.0e-16f;

    // 2. Prior and posterior SNR, log-spectral amplitude gain with presence weighting.
    const auto& lsa = LsaTable::instance();
    const float add = std::pow ((float) ZR_TUNED (dnPrior, 0.91) + 0.088f * smoothing, (float) (layout.hopSeconds() / 0.008));
    const float xiMin = fastDbToPower ((float) ZR_TUNED (dnXiMin, -16.65) - 0.25f * reduction), second = (float) ZR_TUNED (dnSecond, 0.8384), absence = (float) ZR_TUNED (dnAbsent, 1.243);
    const float gMin = fastDbToGain (-reduction);
    const float gWork = fastDbToGain (-std::max (reduction, 12.0f) - 6.0f);
    double sumClean = 0.0, sumPower = 1.0e-20, rising = 0.0, risingTotal = 1.0e-20;
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        const float l = noise[i];
        const float gamma = std::min (pw[i] / l, 1.0e5f);
        const float instant = gamma > 1.0f ? gamma - 1.0f : 0.0f;
        const float previous = c.cleanPrev[i] / l;
        float xi = add * previous + (1.0f - add) * instant;
        // Second step (two-step noise reduction, Plapous et al. 2006): removes the one-frame lag of the prior.
        const float g1 = xi / (1.0f + xi);
        xi = std::max ((1.0f - second) * xi + second * g1 * g1 * gamma, xiMin);
        const float w = xi / (1.0f + xi);
        const float v = std::max (w * gamma, 1.0e-4f);
        float g = std::min (w * lsa.factor (v), 1.0f);
        // Presence probability with prior absence 0.35; absent bins go to the working floor.
        const float absent = absence * (1.0f + xi) * fastExp2 (-1.442695f * std::min (v, 60.0f));
        const float present = 1.0f / (1.0f + absent);
        g = fastExp2 (present * fastLog2 (std::max (g, 1.0e-4f)) + (1.0f - present) * fastLog2 (gWork));
        work[i] = g;
        sumClean += (double) g * g * pw[i];
        sumPower += pw[i];
        const float before = c.gain[i] * c.gain[i] * c.smoothPower[i];
        if (gamma > 6.0f && pw[i] > 5.0f * before)
            rising += pw[i];
        risingTotal += pw[i];
    }

    // 3. Musical-noise control: the gain is averaged over frequency where the frame holds little signal
    //    (Esch & Vary 2009), the averaging length grows as the signal-to-noise ratio falls.
    if (artifact > 0.0f)
    {
        const float zeta = (float) std::clamp (sumClean / sumPower, 0.0, 1.0);
        const float need = std::clamp (((float) ZR_TUNED (dnZeta, 0.4714) - zeta) / 0.45f, 0.0f, 1.0f) * artifact;
        const int base = 1 + (int) std::lround (artifact * 1.0f);
        const int half = base + (int) std::lround (need * ZR_TUNED (dnSmear, 557.6) / layout.binHz());
        prefix[0] = 0.0f;
        for (int k = 0; k < bins; ++k)
            prefix[(std::size_t) k + 1] = prefix[(std::size_t) k] + work[(std::size_t) k];
        for (int k = 0; k < bins; ++k)
        {
            const int h = std::min (half, 1 + k / 3);
            const int lo = std::max (0, k - h), hi = std::min (bins, k + h + 1);
            const float mean = (prefix[(std::size_t) hi] - prefix[(std::size_t) lo]) / (float) (hi - lo);
            // Peaks that carry signal keep their own gain.
            const float own = work[(std::size_t) k];
            const float solid = (float) ZR_TUNED (dnSolid, 0.7501), keep = own > solid ? 1.0f : own / solid;
            work2[(std::size_t) k] = own * keep + mean * (1.0f - keep);
        }
        std::copy (work2.begin(), work2.begin() + bins, work.begin());
    }

    // 4. Simultaneous masking: noise hidden by the kept signal need not be removed.
    if (voiceKeep > 0.0f)
    {
        float run = 0.0f;
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            run = std::max (run * decayAbove[i], work[i] * work[i] * pw[i]);
            spread[i] = run;
        }
        run = 0.0f;
        for (int k = bins - 1; k >= 0; --k)
        {
            const auto i = (std::size_t) k;
            run = std::max (run * decayBelow[i], work[i] * work[i] * pw[i]);
            spread[i] = std::max (spread[i], run);
        }
        const float offset = fastDbToPower ((float) ZR_TUNED (dnMask, -15.55) + 12.0f * voiceKeep);
        const float inverse = 1.0f / over;
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            const float allowed = std::sqrt (spread[i] * offset / (noise[i] * inverse + 1.0e-18f));
            work[i] = std::max (work[i], std::min (allowed, 1.0f) * voiceKeep);
        }
    }

    // 5. Transients: a broadband rise opens the gain for this frame.
    const float transient = (float) smoothstep (rising / risingTotal, 0.25, 0.75) * transientKeep * std::clamp (voice.onset / 9.0f, 0.0f, 1.0f);

    // 6. Floor, range, ballistics.
    const float attack = layout.coefficient (p.get (Param::NoiseAttack) * 0.001);
    const float release = layout.coefficient (p.get (Param::NoiseRelease) * 0.001);
    double removed = 0.0, before = 1.0e-20;
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        float g = std::max (work[i], gMin);
        if (transient > 0.0f && pw[i] > 3.0f * noise[i])
            g += (1.0f - g) * transient;
        g = 1.0f + (g - 1.0f) * rangeWeight[i];
        const float a = g > c.gain[i] ? attack : release;
        c.gain[i] = g + a * (c.gain[i] - g);
        const float used = c.gain[i];
        c.cleanPrev[i] = used * used * pw[i];
        removed += (double) (1.0f - used * used) * pw[i];
        before += pw[i];
    }
    meter.reductionDb.store ((float) std::clamp (-powerToDb (1.0 - removed / before), 0.0, 60.0), std::memory_order_relaxed);
}

void DeNoise::processFrame (SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const int mode = p.choice (Param::NoiseMode);
    const float reduction = remains (p.get (Param::NoiseReduction), 48.0);
    if (mode < Neural || ! stage.ready())
    {
        workAlone();
        repair (frame);
        return;
    }
    afterFamily (frame, bins, kNoisePrior, [&] {
        // To the network of version 0.1 a whisper is close to noise. The signal processing does not care about pitch: it takes over as soon as the
        // shared analysis knows that somebody whispers. The networks after it know whispers better than the signal processing does (+6.2 dB against
        // +2.9), and the analysis sometimes hears whispering in loud noise, which cost 2.7 dB there.
        const auto& voice = frame.context->voice->at (frame.time);
        const bool alone = mode == Neural && networkAlone (layout);
        // A long pause with nothing but typing looks like a whisper to the analysis, not to the network: it has to hear somebody.
        if (voice.active > 0.5f)
            heard += (1.0f - layout.coefficient (1.5)) * (stage.presence() - heard);
        const float whisper = stage.knowsAllVoices() ? 0.0f : (float) (ZR_TUNED (hyWhisper, 0.85) * voice.whisper * smoothstep (heard, ZR_TUNED (hyHeard0, 0.35), ZR_TUNED (hyHeard1, 0.55)));
        if (alone && whisper < 0.01f)
        {
            answer (frame, bins, reduction);
            meter.value.store (voice.noiseDb, std::memory_order_relaxed);
            return;
        }
        Shares shares { (float) ZR_TUNED (hyNoiseUnsure, 0.2), (float) ZR_TUNED (hyNoiseSure, 0.8), (float) ZR_TUNED (hyNoiseRange, 4.0) };
        if (stage.knowsAllVoices())
            shares = trustedShares();
        if (alone)
            shares.unsure = shares.sure = 0.0f;
        shares.unsure = std::max (shares.unsure, whisper);
        shares.sure = std::max (shares.sure, whisper);
        beside (frame, bins, reduction, shares, [this] (SpectralFrame& f) { repair (f); });
    });
}

void DeNoise::repair (SpectralFrame& frame) noexcept
{
    const ParamSet& p = *frame.context->params;
    const int detections = frame.channels == 2 && ! frame.context->linked ? 2 : 1;

    // Range weights (half an octave of transition).
    {
        const float low = (float) p.get (Param::NoiseLow), high = (float) p.get (Param::NoiseHigh);
        for (int k = 0; k < bins; ++k)
        {
            const float hz = std::max (1.0f, (float) (k * layout.binHz()));
            const float a = low <= 21.0f ? 1.0f : std::clamp ((fastLog2 (hz / low) + 0.25f) * 2.0f, 0.0f, 1.0f);
            const float b = high >= 23900.0f ? 1.0f : std::clamp ((fastLog2 (high / hz) + 0.25f) * 2.0f, 0.0f, 1.0f);
            rangeWeight[(std::size_t) k] = a * b;
        }
    }

    // Learning: the mean power while the control is held.
    const bool learn = p.on (Param::NoiseLearn);
    if (learn && ! learning)
    {
        learnFrames = 0;
        for (auto& c : state)
            std::fill (c.learnSum.begin(), c.learnSum.end(), 0.0f);
    }
    learning = learn;

    // Voiced speech within the last 0.35 s: the noise estimate may then rise only a little.
    {
        const auto& v = frame.context->voice->at (frame.time);
        const float now = (float) smoothstep (v.voicing * v.active, 0.25, 0.6);
        speaking = std::max (now, speaking * layout.coefficient (0.35));
        ++subFrames;
        voicedFrames += now > 0.5f && v.partials > 1.5f ? 1 : 0;
    }

    for (int d = 0; d < detections; ++d)
    {
        auto& c = state[(std::size_t) d];
        const float norm = (float) (normalise * normalise * (detections == 1 ? 1.0 / frame.channels : 1.0));
        for (int k = 0; k < bins; ++k)
            power[(std::size_t) k] = 0.0f;
        for (int ch = (detections == 2 ? d : 0); ch < (detections == 2 ? d + 1 : frame.channels); ++ch)
        {
            const float* re = frame.re[(std::size_t) ch];
            const float* im = frame.im[(std::size_t) ch];
            for (int k = 0; k < bins; ++k)
                power[(std::size_t) k] += (re[k] * re[k] + im[k] * im[k]) * norm;
        }
        // Digital silence says nothing about the noise, and the frames right after it are only partly filled: the
        // estimate rests until a whole window holds signal.
        if (d == 0)
        {
            double total = 0.0;
            for (int k = 1; k < bins; ++k)
                total += power[(std::size_t) k];
            gated *= layout.coefficient (3.0);
            if (total < 1.0e-11)
            {
                settle = layout.size / layout.hop;
                gated = 1.0f;
            }
            resting = settle > 0;
            settle = std::max (0, settle - 1);
        }
        if (! resting)
        {
            const bool music = p.choice (Param::Content) > 0;
            if (toneCount == 0 || music)
            {
                const int from = detections == 2 ? d : 0, to = detections == 2 ? d + 1 : frame.channels;
                for (int k = 0; k < bins; ++k)
                    midRe[(std::size_t) k] = midIm[(std::size_t) k] = 0.0f;
                for (int ch = from; ch < to; ++ch)
                    for (int k = 0; k < bins; ++k)
                    {
                        midRe[(std::size_t) k] += frame.re[(std::size_t) ch][k];
                        midIm[(std::size_t) k] += frame.im[(std::size_t) ch][k];
                    }
                if (toneCount == 0)
                    findStandingTones (c, midRe.data(), midIm.data());
            }
            if (music)
                removeTones (c, midRe.data(), midIm.data());
            track (c, music ? loose.data() : power.data(), p, speaking);
        }
        if (learning)
        {
            if (d == 0)
                ++learnFrames;
            for (int k = 0; k < bins; ++k)
                c.learnSum[(std::size_t) k] += power[(std::size_t) k];
            const float scale = 1.0f / (float) std::max (1, learnFrames);
            for (int k = 0; k < bins; ++k)
                c.learned[(std::size_t) k] = c.learnSum[(std::size_t) k] * scale;
            if (d == 0 && detections == 1)
                state[1].learned = c.learned;
            learnedValid = learnFrames * layout.hopSeconds() > 0.1;
        }
        computeGain (c, power.data(), frame);
        for (int ch = (detections == 2 ? d : 0); ch < (detections == 2 ? d + 1 : frame.channels); ++ch)
        {
            float* re = frame.re[(std::size_t) ch];
            float* im = frame.im[(std::size_t) ch];
            for (int k = 0; k < bins; ++k)
            {
                re[k] *= c.gain[(std::size_t) k];
                im[k] *= c.gain[(std::size_t) k];
            }
        }
    }

    if (! resting)
    {
        ++tracked;
        if (++toneCount >= toneSpacing)
        {
            toneCount = 0;
            toneAt = (toneAt + 1) % kToneSteps;
            ++toneSeen;
        }
        if (++blockFill >= blockFrames)
        {
            blockFill = 0;
            ++blockCount;
            if (blockCount >= 4 && ++subCount >= subLength)
            {
                subCount = 0;
                // A stretch that was voiced from end to end shows no noise between the sounds: a held note would pass for it.
                // The estimate may then rise by a quarter of a decibel only.
                const bool held = voicedFrames > (int) (0.92 * subFrames);
                voicedFrames = subFrames = 0;
                const float creep = fastDbToPower ((float) ZR_TUNED (dnCreep, 0.25));
                for (int d = 0; d < detections; ++d)
                {
                    auto& c = state[(std::size_t) d];
                    if (held)
                        for (int k = 0; k < bins; ++k)
                        {
                            float lowest = 1.0e30f;
                            for (const auto& m : c.subMin)
                                lowest = std::min (lowest, m[(std::size_t) k]);
                            if (lowest < 1.0e29f)
                                c.currentMin[(std::size_t) k] = std::min (c.currentMin[(std::size_t) k], lowest * creep);
                        }
                    std::copy (c.currentMin.begin(), c.currentMin.begin() + bins, c.subMin[(std::size_t) subIndex].begin());
                    std::copy (c.smoothPower.begin(), c.smoothPower.begin() + bins, c.currentMin.begin());
                }
                subIndex = (subIndex + 1) % kSubWindows;
            }
        }
    }
    double noiseTotal = 1.0e-16;
    for (int k = 1; k < bins; ++k)
        noiseTotal += state[0].lambda[(std::size_t) k];
    meter.value.store ((float) (powerToDb (noiseTotal * 2.0)), std::memory_order_relaxed);
    meter.activity.store (1.0f, std::memory_order_relaxed);
}

void DeNoise::exportProfile (Profile& out) const noexcept
{
    out.valid = learnedValid;
    for (int c = 0; c < kMaxChannels; ++c)
        for (int i = 0; i < kProfilePoints; ++i)
        {
            const double hz = 24000.0 * i / (kProfilePoints - 1);
            const double pos = std::min (hz / layout.binHz(), (double) (bins - 1));
            const int k = std::min ((int) pos, bins - 2);
            const float f = (float) (pos - k);
            const auto& l = state[(std::size_t) c].learned;
            out.power[(std::size_t) c][(std::size_t) i] = (l[(std::size_t) k] + f * (l[(std::size_t) k + 1] - l[(std::size_t) k])) * (float) (layout.size / 2048.0);
        }
}

void DeNoise::importProfile (const Profile& in) noexcept
{
    learnedValid = in.valid;
    for (int c = 0; c < kMaxChannels; ++c)
        for (int k = 0; k < bins; ++k)
        {
            const double pos = std::min (k * layout.binHz() / 24000.0 * (kProfilePoints - 1), (double) (kProfilePoints - 1));
            const int i = std::min ((int) pos, kProfilePoints - 2);
            const float f = (float) (pos - i);
            const auto& s = in.power[(std::size_t) c];
            state[(std::size_t) c].learned[(std::size_t) k] = (s[(std::size_t) i] + f * (s[(std::size_t) i + 1] - s[(std::size_t) i])) * (float) (2048.0 / layout.size);
        }
}

} // namespace zygote::repair
