#include "DSP/Neural/Grid.h"

#include "DSP/Core/Kernels.h"

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
void GridState::prepare (const GridModel& m)
{
    const auto d = (std::size_t) m.width, k = (std::size_t) m.parts, n = (std::size_t) m.blocks, s = (std::size_t) m.across;
    input.assign ((std::size_t) m.inputs(), 0.0f);
    picked.assign ((std::size_t) m.inputs(), 0.0f);
    for (auto* v : { &h, &aside, &turned, &y })
        v->assign (std::max (d, 2 * s) * k, 0.0f);
    a.assign (std::max (3 * d, 6 * s) * k, 0.0f);
    b.assign (std::max (3 * d, 6 * s) * k, 0.0f);
    side.assign (6 * s * k, 0.0f);
    joined.assign (2 * s * k, 0.0f);
    e.assign (2 * d * k, 0.0f);
    time.assign (n * d * k, 0.0f);
    past.assign (n * (std::size_t) m.look * d * k, 0.0f);
    held.assign ((std::size_t) (m.waitOfTops() * m.width * (m.parts - m.lowParts)), 0.0f);
    before.assign ((std::size_t) (m.pace * m.channels * GridModel::kLow), 0.0f);
    measured.assign ((std::size_t) ((m.pace - 1) * 3 * GridModel::kBands), 0.0f);
    reset();
}

void GridState::reset (int first) noexcept
{
    for (auto* v : { &time, &past, &held, &before, &measured })
        std::fill (v->begin(), v->end(), 0.0f);
    at = heldAt = 0;
    waiting = first;
}

bool GridState::run (const GridModel& m, const float* features, const float* pictureOfPitch, const float* low, float* outGains, float& outPresence, float* outFilter, float* outShares, float* outUntouched, const float* linesOfLows, float* outLines) noexcept
{
    const auto& f = kernels();
    const int d = m.width, s = m.across, l = m.channels * GridModel::kLow, most = d * m.parts;
    int k = m.parts, whole = d * k; // fewer after the first `tops` blocks

    // What the parts hear: this frame, and those that are kept from before it
    constexpr int kMeasures = 3 * GridModel::kBands;
    const bool complete = ++waiting >= m.pace;
    if (complete)
    {
        waiting = 0;
        auto to = std::copy (low, low + l, input.begin());
        to = std::copy (before.begin(), before.end(), to);
        to = std::copy (features, features + kMeasures, to);
        to = std::copy (measured.begin(), measured.end(), to);
        if (m.pitch > 0)
            to = pictureOfPitch != nullptr ? std::copy (pictureOfPitch, pictureOfPitch + GridModel::kPitches, to) : std::fill_n (to, GridModel::kPitches, 0.0f);
        if (m.fine > 0)
            to = linesOfLows != nullptr ? std::copy (linesOfLows, linesOfLows + Lows::kLines, to) : std::fill_n (to, Lows::kLines, 0.0f);
        *to = features[kMeasures];
    }
    if (m.pace > 1)
    {
        std::copy_backward (before.begin(), before.end() - l, before.end());
        std::copy (features, features + kMeasures, measured.begin()); // kMaxPace is 2: one frame of them
    }
    std::copy (low, low + l, before.begin());
    if (! complete)
        return false;
    std::copy (m.offset.begin(), m.offset.end(), turned.begin());
    for (int p = 0; p < k; ++p)
    {
        const auto& in = m.entrance[(std::size_t) p];
        const int n = (int) in.from.size();
        for (int i = 0; i < n; ++i)
            picked[(std::size_t) i] = input[(std::size_t) in.from[(std::size_t) i]];
        f.columns (in.w.data(), d, n, picked.data(), turned.data() + (std::ptrdiff_t) p * d);
    }
    f.transpose (turned.data(), k, d, h.data());

    for (int i = 0; i < m.blocks; ++i)
    {
        const auto& q = m.block[(std::size_t) i];
        if (m.partsOf (i) < k)
        {
            // The highest parts have got what they need: they wait, the lowest ones move together and go on.
            std::copy (h.begin(), h.begin() + whole, aside.begin());
            for (int c = 0; c < d; ++c)
                std::copy (aside.begin() + (std::ptrdiff_t) c * k, aside.begin() + (std::ptrdiff_t) c * k + m.lowParts, h.begin() + (std::ptrdiff_t) c * m.lowParts);
            if (const int wait = m.waitOfTops(); wait > 0)
            {
                const int highs = m.parts - m.lowParts;
                float* slot = held.data() + (std::ptrdiff_t) heldAt * d * highs;
                for (int c = 0; c < d; ++c)
                    std::swap_ranges (slot + (std::ptrdiff_t) c * highs, slot + (std::ptrdiff_t) (c + 1) * highs, aside.begin() + (std::ptrdiff_t) c * m.parts + m.lowParts);
                heldAt = (heldAt + 1) % wait;
            }
            k = m.lowParts;
            whole = d * k;
        }
        const float* z = h.data();
        if (m.lookOf (i) > 0)
        {
            // This block answers `look` frames later than the one before it, and hears a weighted sum of what came meanwhile.
            float* ring = past.data() + (std::ptrdiff_t) i * m.look * most;
            for (int c = 0; c < d; ++c)
                for (int p = 0; p < k; ++p)
                    y[(std::size_t) (c * k + p)] = h[(std::size_t) (c * k + p)] * q.ahead[(std::size_t) (m.look * d + c)];
            for (int j = 0; j < m.look; ++j)
            {
                const float* r = ring + (std::ptrdiff_t) ((at + j) % m.look) * whole;
                for (int c = 0; c < d; ++c)
                {
                    const float g = q.ahead[(std::size_t) (j * d + c)];
                    for (int p = 0; p < k; ++p)
                        y[(std::size_t) (c * k + p)] += g * r[c * k + p];
                }
            }
            float* oldest = ring + (std::ptrdiff_t) (at % m.look) * whole;
            std::swap_ranges (oldest, oldest + whole, h.begin()); // out: the frame `look` steps ago; in: this one
            z = y.data();
        }
        // Along time
        f.normalise (z, q.scale1.data(), q.shift1.data(), d, k, y.data());
        float* state = time.data() + (std::ptrdiff_t) i * most;
        f.spread (q.timeIn.data(), q.timeInB.data(), 3 * d, d, k, y.data(), a.data());
        f.spread (q.timeOn.data(), q.timeOnB.data(), 3 * d, d, k, state, b.data());
        for (int n = 0; n < 2 * whole; ++n)
            a[(std::size_t) n] += b[(std::size_t) n];
        f.sigmoid (a.data(), 2 * whole);
        float* fresh = a.data() + 2 * whole;
        for (int n = 0; n < whole; ++n)
            fresh[n] += a[(std::size_t) n] * b[(std::size_t) (2 * whole + n)];
        f.tanh (fresh, whole);
        f.blend (a.data() + whole, fresh, state, whole);
        f.spread (q.after.data(), q.afterB.data(), d, d, k, state, y.data());
        for (int n = 0; n < whole; ++n)
            h[(std::size_t) n] += y[(std::size_t) n];

        // Along the parts, up and down
        f.normalise (h.data(), q.scale2.data(), q.shift2.data(), d, k, y.data());
        f.spread (q.overIn.data(), q.overInB.data(), 6 * s, d, k, y.data(), a.data());
        f.transpose (a.data(), 6 * s, k, side.data());
        alignas (32) float now[256], r[768];
        for (int way = 0; way < 2; ++way)
        {
            const float* w = (way == 0 ? q.forward : q.backward).data();
            const auto& offset = way == 0 ? q.forwardB : q.backwardB;
            std::fill (now, now + s, 0.0f);
            for (int step = 0; step < k; ++step)
            {
                const int p = way == 0 ? step : k - 1 - step;
                float* u = side.data() + (std::ptrdiff_t) p * 6 * s + way * 3 * s;
                std::copy (offset.begin(), offset.end(), r);
                f.columns (w, 3 * s, s, now, r);
                for (int n = 0; n < 2 * s; ++n)
                    u[n] += r[n];
                f.sigmoid (u, 2 * s);
                for (int n = 0; n < s; ++n)
                    u[2 * s + n] += u[n] * r[2 * s + n];
                f.tanh (u + 2 * s, s);
                f.blend (u + s, u + 2 * s, now, s);
                std::copy (now, now + s, joined.begin() + (std::ptrdiff_t) p * 2 * s + way * s);
            }
        }
        f.transpose (joined.data(), k, 2 * s, a.data());
        f.spread (q.join.data(), q.joinB.data(), d, 2 * s, k, a.data(), y.data());
        for (int n = 0; n < whole; ++n)
            h[(std::size_t) n] += y[(std::size_t) n];
    }
    if (m.look > 0)
        at = (at + 1) % m.look;
    if (k < m.parts)
    {
        for (int c = 0; c < d; ++c)
            std::copy (h.begin() + (std::ptrdiff_t) c * k, h.begin() + (std::ptrdiff_t) (c + 1) * k, aside.begin() + (std::ptrdiff_t) c * m.parts);
        std::swap (h, aside);
        k = m.parts;
        whole = most;
    }

    f.normalise (h.data(), m.lastScale.data(), m.lastShift.data(), d, k, y.data());
    f.spread (m.wide.data(), m.wideB.data(), 2 * d, d, k, y.data(), a.data());
    f.tanh (a.data(), 2 * whole);
    f.transpose (a.data(), 2 * d, k, e.data()); // [part][2 width]

    const int taps = m.pace * m.coefficients();
    alignas (32) float values[2 * GridModel::kMaxPace * (GridModel::kMaxOrder + 2) * 8];
    for (int p = 0; p < m.lowParts; ++p)
    {
        const auto& part = m.low[(std::size_t) p];
        std::copy (part.b.begin(), part.b.end(), values);
        f.columns (part.w.data(), 2 * taps * part.bins, 2 * d, e.data() + (std::ptrdiff_t) p * 2 * d, values);
        for (int o = 0; o < 2 * taps; ++o)
            std::copy (values + o * part.bins, values + (o + 1) * part.bins, outFilter + (std::ptrdiff_t) o * GridModel::kLow + part.bin);
    }
    const auto perBand = [&] (const std::vector<float>& weights, const std::vector<float>& offsets, float* to) {
        const int n = m.pace * GridModel::kBands;
        for (int i = 0; i < n; ++i)
        {
            const float* w = weights.data() + (std::ptrdiff_t) i * 4 * d;
            to[i] = offsets[(std::size_t) i];
            for (int j = 0; j < 2; ++j)
                to[i] += f.dot (w + (std::ptrdiff_t) j * 2 * d, e.data() + (std::ptrdiff_t) m.near[(std::size_t) (2 * (i % GridModel::kBands) + j)] * 2 * d, 2 * d);
        }
        f.sigmoid (to, n);
    };
    perBand (m.gains, m.level, outGains);
    if (m.aid > 0)
        perBand (m.shares, m.even, outShares);
    if (m.untouched > 0)
        perBand (m.spared, m.sparing, outUntouched);
    if (m.fine > 0 && outLines != nullptr)
    {
        const int each = Lows::kLines / GridModel::kDeep, rows = m.pace * GridModel::kPerDeep;
        for (int p = 0; p < GridModel::kDeep; ++p)
            for (int n = 0; n < rows; ++n)
            {
                const auto row = (std::size_t) (p * rows + n);
                const int i = n % GridModel::kPerDeep;
                float* to = outLines + (std::ptrdiff_t) (n / GridModel::kPerDeep) * Lows::kValues;
                to[i < each ? p * each + i : Lows::kLines + p * (GridModel::kPerDeep - each) + i - each] = m.lining[row] + f.dot (m.lines.data() + (std::ptrdiff_t) row * 2 * d, e.data() + (std::ptrdiff_t) p * 2 * d, 2 * d);
            }
        f.sigmoid (outLines, m.pace * Lows::kValues);
    }
    float sum = 0.0f;
    for (int p = 0; p < k; ++p)
        sum += f.dot (m.presence.data(), e.data() + (std::ptrdiff_t) p * 2 * d, 2 * d);
    outPresence = sum / (float) k + m.presence[(std::size_t) (2 * d)];
    f.sigmoid (&outPresence, 1);
    return true;
}
} // namespace zygote::repair
