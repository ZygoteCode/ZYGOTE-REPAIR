#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#if defined(_M_X64) || defined(__SSE2__)
    #include <xmmintrin.h>
    #define ZYGOTE_NEURAL_SSE 1
#endif

namespace zygote::dsp
{
/** y = W x + b in float. The rows are stored in groups of 16, column by column, so that four SSE registers hold the sums
    of a group while the inputs go by. Every machine does the same operations in the same order: same bits everywhere. */
class DenseMatrix
{
public:
    static constexpr int kGroup = 16;

    void resize (int rowCount, int columnCount)
    {
        rows = rowCount;
        columns = columnCount;
        groups = (rows + kGroup - 1) / kGroup;
        weights.assign ((std::size_t) (groups * kGroup * columns), 0.0f);
        bias.assign ((std::size_t) (groups * kGroup), 0.0f);
    }

    void set (int r, int c, float v) noexcept { weights[(std::size_t) ((r / kGroup) * kGroup * columns + c * kGroup + r % kGroup)] = v; }
    void setBias (int r, float v) noexcept { bias[(std::size_t) r] = v; }

    [[nodiscard]] int paddedRows() const noexcept { return groups * kGroup; }
    [[nodiscard]] int rowCount() const noexcept { return rows; }
    [[nodiscard]] int columnCount() const noexcept { return columns; }

    /** The columns come in `parts` blocks of the same length (the steps of a convolution); out: paddedRows() values. */
    void multiply (const float* const* x, int parts, float* out) const noexcept
    {
        const int each = columns / parts;
        const float* w = weights.data();
        for (int g = 0; g < groups; ++g)
        {
            const float* b = bias.data() + g * kGroup;
            float* o = out + g * kGroup;
#if ZYGOTE_NEURAL_SSE
            __m128 s0 = _mm_loadu_ps (b), s1 = _mm_loadu_ps (b + 4), s2 = _mm_loadu_ps (b + 8), s3 = _mm_loadu_ps (b + 12);
            for (int p = 0; p < parts; ++p)
                for (int c = 0; c < each; ++c, w += kGroup)
                {
                    const __m128 v = _mm_set1_ps (x[p][c]);
                    s0 = _mm_add_ps (s0, _mm_mul_ps (v, _mm_loadu_ps (w)));
                    s1 = _mm_add_ps (s1, _mm_mul_ps (v, _mm_loadu_ps (w + 4)));
                    s2 = _mm_add_ps (s2, _mm_mul_ps (v, _mm_loadu_ps (w + 8)));
                    s3 = _mm_add_ps (s3, _mm_mul_ps (v, _mm_loadu_ps (w + 12)));
                }
            _mm_storeu_ps (o, s0);
            _mm_storeu_ps (o + 4, s1);
            _mm_storeu_ps (o + 8, s2);
            _mm_storeu_ps (o + 12, s3);
#else
            for (int i = 0; i < kGroup; ++i)
                o[i] = b[i];
            for (int p = 0; p < parts; ++p)
                for (int c = 0; c < each; ++c, w += kGroup)
                    for (int i = 0; i < kGroup; ++i)
                        o[i] += x[p][c] * w[i];
#endif
        }
    }

private:
    int rows = 0, columns = 0, groups = 0;
    std::vector<float> weights, bias;
};

/** The weights of a ZNSE network (written by Research/Python/zn/export.py): read once, shared, never changed. */
struct TemporalWeights
{
    int inputs = 0, width = 0, kernel = 0, ahead = 0, hidden = 0, outputs = 0;
    int slowRate = 0, slowWidth = 0; // 0: no slow stack
    int maps = 0;                    // of the band detector in front, 0: none
    static constexpr int kStemBands = 5, kStemSteps = 3, kBands = 22;
    std::vector<int> dilations, lags, slowDilations, afterDilations;
    DenseMatrix enter, leave, down, up;
    std::vector<DenseMatrix> stem, layers, slowLayers, afterLayers, heads; // stem: one per band; heads: one per lag
    bool valid = false;

    /** Milliseconds between the newest input and the instant the network speaks about. */
    [[nodiscard]] int delay() const noexcept
    {
        int fast = 0, slowSteps = 0;
        for (const auto* v : { &dilations, &afterDilations })
            for (const int d : *v)
                fast += ahead * d;
        for (const int d : slowDilations)
            slowSteps += ahead * d;
        return fast + (slowRate > 0 && ahead > 0 ? slowSteps * slowRate + slowRate - 1 : 0);
    }

    /** data: 32-bit words. False (and valid == false) if they do not describe a network. */
    bool read (const std::uint32_t* data, std::size_t words)
    {
        valid = false;
        std::size_t at = 0;
        const auto next = [&]() -> std::int32_t { return at < words ? (std::int32_t) data[at++] : 0; };
        if (next() != 0x334E535A) // "ZSN3"
            return false;
        inputs = next();
        width = next();
        kernel = next();
        ahead = next();
        hidden = next();
        outputs = next();
        const int layerCount = next(), lagCount = next();
        slowRate = next();
        slowWidth = next();
        const int slowCount = next(), afterCount = next();
        maps = next();
        const auto sane = [] (int v, int top) { return v > 0 && v <= top; };
        if (! sane (inputs, 256) || ! sane (width, 512) || ! sane (kernel, 8) || ahead < 0 || ahead >= kernel || ! sane (hidden, 512)
            || maps < 0 || maps > 32 || inputs < kBands || ! sane (outputs, 128) || ! sane (layerCount, 32) || ! sane (lagCount, 64) || slowRate < 0 || slowRate > 16
            || (slowRate > 0 ? ! sane (slowWidth, 512) || ! sane (slowCount, 32) || afterCount < 0 || afterCount > 32 : slowCount != 0 || afterCount != 0))
            return false;
        const auto list = [&] (std::vector<int>& v, int count)
        {
            v.resize ((std::size_t) count);
            for (auto& d : v)
                d = next();
        };
        list (dilations, layerCount);
        list (lags, lagCount);
        list (slowDilations, slowCount);
        list (afterDilations, afterCount);
        for (const auto* v : { &dilations, &slowDilations, &afterDilations })
            for (const int d : *v)
                if (! sane (d, 4096))
                    return false;
        // A matrix: one bias and one scale per row, then the row as 16-bit integers, two in a word.
        const auto matrix = [&] (DenseMatrix& m, int rows, int columns)
        {
            m.resize (rows, columns);
            for (int r = 0; r < rows; ++r)
            {
                float bias = 0.0f, scale = 0.0f;
                if (at + 2 + (std::size_t) (columns + 1) / 2 > words)
                    return false;
                std::memcpy (&bias, data + at++, 4);
                std::memcpy (&scale, data + at++, 4);
                m.setBias (r, bias);
                for (int c = 0; c < columns; ++c)
                {
                    const std::uint32_t w = data[at + (std::size_t) (c / 2)];
                    m.set (r, c, scale * (float) (std::int16_t) (std::uint16_t) (c % 2 == 0 ? w & 0xffffu : w >> 16));
                }
                at += (std::size_t) (columns + 1) / 2;
            }
            return true;
        };
        layers.resize ((std::size_t) layerCount);
        slowLayers.resize ((std::size_t) slowCount);
        afterLayers.resize ((std::size_t) afterCount);
        heads.resize ((std::size_t) lagCount);
        stem.resize (maps > 0 ? (std::size_t) kBands : 0);
        bool ok = true;
        for (auto& m : stem)
            ok = ok && matrix (m, 2 * maps, kStemBands * kStemSteps);
        ok = ok && matrix (enter, width, inputs + maps * kBands);
        for (auto& l : layers)
            ok = ok && matrix (l, 2 * width, kernel * width);
        if (slowRate > 0)
        {
            ok = ok && matrix (down, 2 * slowWidth, slowRate * width);
            for (auto& l : slowLayers)
                ok = ok && matrix (l, 2 * slowWidth, kernel * slowWidth);
            ok = ok && matrix (up, slowRate * 2 * width, slowWidth);
            for (auto& l : afterLayers)
                ok = ok && matrix (l, 2 * width, kernel * width);
        }
        ok = ok && matrix (leave, 2 * hidden, width);
        for (auto& h : heads)
            ok = ok && matrix (h, outputs, hidden);
        valid = ok && at == words;
        return valid;
    }
};

/** Runs a ZNSE network one millisecond at a time. A layer is a dilated convolution with a rational gate and a residual:

        (a, b) = W0 h[t - 2 d] + W1 h[t - d] + W2 h[t] + c,     h'[t] = h[t - ahead d] + a (1 + b / (1 + |b|)) / 2

    Its memory is a ring of past inputs. A layer with `ahead` > 0 speaks about an earlier instant. In front, a small detector may
    look at every group of five neighbouring bands over three milliseconds. Between two groups of layers a slow stack may take
    one step every slowRate milliseconds; its answer, a scale and an addition for every channel and each of the milliseconds to
    come, tells the fast layers after it how to read the detail. delay() is the distance between the newest input and the
    instant the hidden state speaks about.
    No allocation after prepare(); copies of a prepared network do not allocate either. */
class TemporalNet
{
public:
    void prepare (const TemporalWeights& w)
    {
        weights = &w;
        widest = std::max ({ w.enter.paddedRows(), w.leave.paddedRows(), w.down.paddedRows(), w.up.paddedRows(), 64 });
        for (const auto& m : w.stem)
            widest = std::max (widest, m.paddedRows());
        bandHistory.resize (TemporalWeights::kStemSteps, w.maps > 0 ? TemporalWeights::kBands + TemporalWeights::kStemBands - 1 : 0);
        front.assign ((std::size_t) (w.inputs + w.maps * TemporalWeights::kBands), 0.0f);
        for (const auto& h : w.heads)
            widest = std::max (widest, h.paddedRows());
        totalDelay = prepareStack (before, w.layers, w.dilations, w.width);
        // The blocks of the slow stack start where they did in training: at multiples of the rate of the instants spoken about.
        firstPhase = w.slowRate > 0 ? (w.slowRate - totalDelay % w.slowRate) % w.slowRate : 0;
        const int slowDelay = prepareStack (slow, w.slowLayers, w.slowDilations, w.slowWidth);
        const int wait = w.slowRate > 0 && w.ahead > 0 ? slowDelay * w.slowRate + w.slowRate - 1 : 0;
        totalDelay += wait + prepareStack (after, w.afterLayers, w.afterDilations, w.width);
        residual.resize (wait + 1, w.slowRate > 0 ? w.width : 0);
        block.assign ((std::size_t) (w.slowRate * w.width), 0.0f);
        held.assign ((std::size_t) std::max (widest, 1), 0.0f);
        slowState.assign ((std::size_t) std::max (widest, 1), 0.0f);
        state.assign ((std::size_t) widest, 0.0f);
        sum.assign ((std::size_t) widest, 0.0f);
        reset();
    }

    void reset() noexcept
    {
        for (auto* stack : { &before, &slow, &after })
            for (auto& r : *stack)
                r.clear();
        residual.clear();
        bandHistory.clear();
        std::fill (block.begin(), block.end(), 0.0f);
        std::fill (held.begin(), held.end(), 0.0f);
        phase = firstPhase;
    }

    [[nodiscard]] bool ready() const noexcept { return weights != nullptr && weights->valid; }
    /** Milliseconds between the newest input and the instant the hidden state speaks about. */
    [[nodiscard]] int delay() const noexcept { return totalDelay; }
    [[nodiscard]] const TemporalWeights& model() const noexcept { return *weights; }

    /** One more millisecond of input (model().inputs values). */
    void advance (const float* x) noexcept
    {
        const TemporalWeights& w = *weights;
        const float* in[1] { x };
        if (w.maps > 0)
        {
            detectBands (x);
            in[0] = front.data();
        }
        w.enter.multiply (in, 1, state.data());
        run (before, w.layers, w.dilations, w.width, state.data());
        if (w.slowRate > 0)
        {
            std::memcpy (block.data() + (std::size_t) (phase * w.width), state.data(), (std::size_t) w.width * sizeof (float));
            if (++phase == w.slowRate)
            {
                phase = 0;
                const float* all[1] { block.data() };
                w.down.multiply (all, 1, sum.data());
                gated (sum.data(), sum.data() + w.slowWidth, w.slowWidth, nullptr, slowState.data());
                run (slow, w.slowLayers, w.slowDilations, w.slowWidth, slowState.data());
                const float* top[1] { slowState.data() };
                w.up.multiply (top, 1, held.data());
            }
            residual.push (state.data());
            const float* old = residual.back (residual.length - 1);
            // phase = 0 when the slow stack has just answered: the first of its slowRate milliseconds.
            const float* add = held.data() + (std::size_t) (phase * 2 * w.width);
            const float* scale = add + w.width;
            for (int i = 0; i < w.width; ++i)
                state[(std::size_t) i] = old[i] * (1.0f + scale[i] / (1.0f + std::abs (scale[i]))) + add[i];
            run (after, w.afterLayers, w.afterDilations, w.width, state.data());
        }
        const float* last[1] { state.data() };
        w.leave.multiply (last, 1, sum.data());
        gated (sum.data(), sum.data() + w.hidden, w.hidden, nullptr, state.data());
    }

    /** What the network says with the head of one lag (an index into model().lags): model().outputs values. */
    void read (int lag, float* out) noexcept
    {
        const TemporalWeights& w = *weights;
        const float* hidden[1] { state.data() };
        w.heads[(std::size_t) std::clamp (lag, 0, (int) w.heads.size() - 1)].multiply (hidden, 1, sum.data());
        std::memcpy (out, sum.data(), (std::size_t) w.outputs * sizeof (float));
    }

private:
    /** The last `length` vectors of `width` values. */
    struct Ring
    {
        std::vector<float> values;
        int length = 1, width = 0, now = 0;
        void resize (int steps, int size)
        {
            length = steps;
            width = size;
            values.assign ((std::size_t) length * (std::size_t) width, 0.0f);
        }
        void clear() noexcept
        {
            std::fill (values.begin(), values.end(), 0.0f);
            now = 0;
        }
        void push (const float* x) noexcept
        {
            now = now + 1 == length ? 0 : now + 1;
            std::memcpy (values.data() + (std::size_t) now * (std::size_t) width, x, (std::size_t) width * sizeof (float));
        }
        [[nodiscard]] const float* back (int steps) const noexcept
        {
            const int i = now >= steps ? now - steps : now - steps + length;
            return values.data() + (std::size_t) i * (std::size_t) width;
        }
    };

    /** Returns the delay of the stack in its own steps. */
    int prepareStack (std::vector<Ring>& rings, const std::vector<DenseMatrix>& layers, const std::vector<int>& dilations, int width)
    {
        rings.assign (layers.size(), {});
        int delay = 0;
        for (std::size_t i = 0; i < rings.size(); ++i)
        {
            rings[i].resize ((weights->kernel - 1) * dilations[i] + 1, width);
            widest = std::max (widest, layers[i].paddedRows());
            delay += weights->ahead * dilations[i];
        }
        return delay;
    }

    void run (std::vector<Ring>& rings, const std::vector<DenseMatrix>& layers, const std::vector<int>& dilations, int width, float* h) noexcept
    {
        const int kernel = weights->kernel, ahead = weights->ahead;
        for (std::size_t i = 0; i < rings.size(); ++i)
        {
            Ring& r = rings[i];
            r.push (h);
            const float* steps[8];
            for (int k = 0; k < kernel; ++k)
                steps[k] = r.back ((kernel - 1 - k) * dilations[i]);
            layers[i].multiply (steps, kernel, sum.data());
            gated (sum.data(), sum.data() + width, width, r.back (ahead * dilations[i]), h);
        }
    }

    /** front = the inputs, then the maps of every band: five bands (zero beyond the ends) x three milliseconds each. */
    void detectBands (const float* x) noexcept
    {
        constexpr int bands = TemporalWeights::kBands, wide = TemporalWeights::kStemBands, steps = TemporalWeights::kStemSteps;
        const TemporalWeights& w = *weights;
        std::array<float, bands + wide - 1> padded {};
        std::memcpy (padded.data() + wide / 2, x, bands * sizeof (float));
        bandHistory.push (padded.data());
        std::memcpy (front.data(), x, (std::size_t) w.inputs * sizeof (float));
        for (int b = 0; b < bands; ++b)
        {
            const float* parts[steps];
            for (int k = 0; k < steps; ++k)
                parts[k] = bandHistory.back (steps - 1 - k) + b;
            w.stem[(std::size_t) b].multiply (parts, steps, sum.data());
            gated (sum.data(), sum.data() + w.maps, w.maps, nullptr, front.data() + w.inputs + b * w.maps);
        }
    }

    /** out = base + a (1 + b / (1 + |b|)) / 2 */
    static void gated (const float* a, const float* b, int n, const float* base, float* out) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = 0.5f + 0.5f * (b[i] / (1.0f + std::abs (b[i])));
            out[i] = (base != nullptr ? base[i] : 0.0f) + a[i] * g;
        }
    }

    const TemporalWeights* weights = nullptr;
    std::vector<Ring> before, slow, after;
    Ring residual, bandHistory;
    std::vector<float> front, block, held, slowState, state, sum;
    int totalDelay = 0, widest = 64, phase = 0, firstPhase = 0;
};

} // namespace zygote::dsp
