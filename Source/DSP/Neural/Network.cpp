#include "DSP/Neural/Network.h"

#include "DSP/Core/Kernels.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace zygote::repair
{
void Matrix::size (int r, int c)
{
    rows = r;
    cols = c;
    stride = (c + 15) & ~15;
    w.assign ((std::size_t) rows * (std::size_t) stride, 0);
    scale.assign ((std::size_t) rows, 0.0f);
}

void Matrix::run (const float* x, float* y) const noexcept { kernels().multiplyBytes (w.data(), scale.data(), rows, cols, stride, x, y); }

void Dense::run (const float* x, float* y) const noexcept
{
    w.run (x, y);
    for (int i = 0; i < w.rows; ++i)
        y[i] += bias[(std::size_t) i];
}

/** scratch: 6 x units. */
void Gru::run (const float* x, float* h, float* scratch) const noexcept
{
    const auto& k = kernels();
    const int n = units;
    float* a = scratch;           // input part: reset, update, new
    float* b = scratch + 3 * n;   // recurrent part
    input.run (x, a);
    hidden.run (h, b);
    for (int i = 0; i < 3 * n; ++i)
    {
        a[i] += biasInput[(std::size_t) i];
        b[i] += biasHidden[(std::size_t) i];
    }
    for (int i = 0; i < 2 * n; ++i)
        a[i] += b[i];
    k.sigmoid (a, 2 * n);
    float* fresh = a + 2 * n;
    for (int i = 0; i < n; ++i)
        fresh[i] += a[i] * b[2 * n + i];
    k.tanh (fresh, n);
    for (int i = 0; i < n; ++i)
        h[i] = (1.0f - a[n + i]) * fresh[i] + a[n + i] * h[i];
}

namespace
{
/** x[in][bins] of the current frame, `before` of the previous one (only for two-frame kernels). */
void convolve (const Convolution& c, const float* x, const float* before, int bins, float* y) noexcept
{
    const int length = (bins + 2 * c.pad - c.width) / c.stride + 1;
    std::fill (y, y + c.out * length, 0.0f);
    for (int o = 0; o < c.out; ++o)
    {
        float* row = y + o * length;
        for (int i = 0; i < c.in; ++i)
            for (int f = 0; f < c.frames; ++f)
            {
                const float* k = c.w.data() + (((std::size_t) o * (std::size_t) c.in + (std::size_t) i) * (std::size_t) c.frames + (std::size_t) f) * (std::size_t) c.width;
                const float* s = (f == c.frames - 1 ? x : before) + i * bins;
                for (int t = 0; t < c.width; ++t)
                {
                    // Bins for which position t of the kernel lies inside the input.
                    const float g = k[t];
                    const int shift = t - c.pad;
                    const int first = shift >= 0 ? 0 : (-shift + c.stride - 1) / c.stride;
                    const int last = std::min (length, (bins - 1 - shift) / c.stride + 1);
                    const float* p = s + shift;
                    if (c.stride == 1)
                        for (int n = first; n < last; ++n)
                            row[n] += g * p[n];
                    else
                        for (int n = first; n < last; ++n)
                            row[n] += g * p[n * c.stride];
                }
            }
        for (int n = 0; n < length; ++n)
            row[n] += c.bias[(std::size_t) o];
    }
}

void expandWith (const Convolution& c, const float* x, int bins, float* y) noexcept
{
    const int length = (bins - 1) * c.stride - 2 * c.pad + c.width;
    for (int o = 0; o < c.out; ++o)
        std::fill (y + o * length, y + (o + 1) * length, c.bias[(std::size_t) o]);
    for (int i = 0; i < c.in; ++i)
    {
        const float* s = x + i * bins;
        for (int o = 0; o < c.out; ++o)
        {
            const float* k = c.w.data() + ((std::size_t) i * (std::size_t) c.out + (std::size_t) o) * (std::size_t) c.width;
            float* row = y + o * length;
            for (int t = 0; t < c.width; ++t)
            {
                const float g = k[t];
                const int shift = t - c.pad;
                for (int n = shift < 0 ? 1 : 0; n < bins; ++n)
                {
                    const int at = n * c.stride + shift;
                    if (at >= length)
                        break;
                    row[at] += g * s[n];
                }
            }
        }
    }
}

float half (std::uint16_t v) noexcept
{
    const std::uint32_t sign = (std::uint32_t) (v & 0x8000u) << 16, exponent = (v >> 10) & 31u, mantissa = v & 1023u;
    if (exponent == 0)
        return (sign != 0 ? -1.0f : 1.0f) * (float) mantissa * 5.9604645e-8f;
    return std::bit_cast<float> (sign | ((exponent + 112u) << 23) | (mantissa << 13));
}

struct Reader
{
    const unsigned char* p;
    const unsigned char* end;
    bool good = true, counting = false; // counting: weights are passed over, only their number is wanted
    int count = 0;                      // weights

    void pass (std::size_t n)
    {
        good = good && (std::size_t) (end - p) >= n;
        p += good ? n : 0;
    }
    bool take (void* out, std::size_t n)
    {
        if (! good || (std::size_t) (end - p) < n)
            return good = false;
        std::memcpy (out, p, n);
        p += n;
        return true;
    }
    float weight()
    {
        std::uint16_t v = 0;
        take (&v, 2);
        const float f = half (v);
        ++count;
        good = good && std::isfinite (f);
        return f;
    }
    void read (std::vector<float>& v, std::size_t n)
    {
        if (counting)
        {
            pass (2 * n);
            count += (int) n;
            return;
        }
        v.resize (n);
        for (auto& x : v)
            x = weight();
    }
    void read (Matrix& m, int rows, int cols)
    {
        if (counting)
        {
            pass ((std::size_t) rows * (sizeof (float) + (std::size_t) cols));
            count += rows * cols;
            return;
        }
        m.size (rows, cols);
        take (m.scale.data(), (std::size_t) rows * sizeof (float));
        for (const float v : m.scale)
            good = good && std::isfinite (v) && v >= 0.0f;
        for (int r = 0; r < rows; ++r)
            take (m.w.data() + (std::ptrdiff_t) r * m.stride, (std::size_t) cols);
        count += rows * cols;
    }
    int whole (int lowest, int highest)
    {
        std::int32_t v = 0;
        take (&v, 4);
        good = good && v >= lowest && v <= highest;
        return good ? v : lowest;
    }
    void read (std::vector<int>& v, std::size_t n, int highest)
    {
        if (counting)
            return pass (2 * n);
        v.resize (n);
        for (auto& x : v)
        {
            std::uint16_t w = 0;
            take (&w, 2);
            good = good && (int) w <= highest;
            x = good ? (int) w : 0;
        }
    }
    void read (GridModel& m, int generation)
    {
        m.width = whole (8, 192);
        m.blocks = whole (1, 12);
        m.across = whole (8, 128);
        m.look = whole (0, 8);
        m.plain = whole (0, m.blocks);
        m.still = whole (0, 8);
        m.parts = whole (8, GridModel::kMaxParts);
        m.lowParts = whole (1, GridModel::kMaxParts);
        m.channels = whole (3, NetworkModel::kMaxLowChannels);
        m.order = whole (1, GridModel::kMaxOrder);
        m.aid = whole (0, 1);
        m.pace = whole (1, GridModel::kMaxPace);
        m.tops = whole (0, m.blocks);
        m.heights = whole (0, 1);
        m.phases = whole (0, 1);
        m.rotor = whole (0, 1);
        m.pitch = whole (0, 1);
        m.add = whole (0, 1);
        m.untouched = whole (0, 1);
        m.law = generation >= 3 ? whole (0, 1) : 0;
        m.fine = generation >= 3 ? whole (0, 1) : 0;
        m.guide = generation >= 4 ? whole (0, 1) : 0;
        good = good && m.width % 8 == 0 && m.across % 8 == 0 && m.parts % 8 == 0 && m.lowParts <= m.parts && m.delay() <= NetworkModel::kMaxDelay;
        good = good && (m.tops == 0 || m.lowParts % 8 == 0);
        if (! good)
            return;
        const auto d = (std::size_t) m.width, s = (std::size_t) m.across;
        m.entrance.resize ((std::size_t) m.parts);
        for (auto& e : m.entrance)
        {
            const int n = whole (1, m.inputs());
            read (e.from, (std::size_t) n, m.inputs() - 1);
            read (e.w, (std::size_t) n * d);
        }
        read (m.offset, (std::size_t) m.parts * d);
        m.block.resize ((std::size_t) m.blocks);
        for (int i = 0; i < m.blocks; ++i)
        {
            auto& b = m.block[(std::size_t) i];
            read (b.ahead, m.lookOf (i) > 0 ? (std::size_t) (m.look + 1) * d : 0);
            for (auto* v : { &b.scale1, &b.shift1 })
                read (*v, d);
            for (auto* v : { &b.timeIn, &b.timeOn })
                read (*v, 3 * d * d);
            for (auto* v : { &b.timeInB, &b.timeOnB })
                read (*v, 3 * d);
            read (b.after, d * d);
            read (b.afterB, d);
            for (auto* v : { &b.scale2, &b.shift2 })
                read (*v, d);
            read (b.overIn, 6 * s * d);
            read (b.overInB, 6 * s);
            read (b.forward, 3 * s * s);
            read (b.forwardB, 3 * s);
            read (b.backward, 3 * s * s);
            read (b.backwardB, 3 * s);
            read (b.join, d * 2 * s);
            read (b.joinB, d);
        }
        read (m.lastScale, d);
        read (m.lastShift, d);
        read (m.wide, 2 * d * d);
        read (m.wideB, 2 * d);
        m.low.resize ((std::size_t) m.lowParts);
        for (auto& part : m.low)
        {
            part.bin = whole (0, GridModel::kLow - 1);
            part.bins = whole (4, 8);
            good = good && part.bins % 4 == 0 && part.bin + part.bins <= GridModel::kLow;
            const auto rows = (std::size_t) (m.pace * 2 * m.coefficients() * part.bins);
            read (part.w, rows * 2 * d);
            read (part.b, rows);
        }
        read (m.near, 2 * GridModel::kBands, m.parts - 1);
        const auto bands = (std::size_t) (m.pace * GridModel::kBands);
        read (m.gains, bands * 4 * d);
        read (m.level, bands);
        read (m.presence, 2 * d + 1);
        read (m.shares, m.aid > 0 ? bands * 4 * d : 0);
        read (m.even, m.aid > 0 ? bands : 0);
        read (m.spared, m.untouched > 0 ? bands * 4 * d : 0);
        read (m.sparing, m.untouched > 0 ? bands : 0);
        const auto deep = (std::size_t) (m.fine * GridModel::kDeep * m.pace * GridModel::kPerDeep);
        read (m.lines, deep * 2 * d);
        read (m.lining, deep);
        if (m.fine > 0) // its lowest parts have to be the four bins the lines belong to, and eight frames have to come after the answered one
        {
            good = good && m.lowParts >= GridModel::kDeep && m.delay() >= Lows::kSide && m.delay() - Lows::kSide <= LowsView::kMaxLate && m.delay() + Lows::kSide <= NetworkModel::kMaxDelay + NetworkModel::kMaxTaps / 2;
            for (int part = 0; good && part < GridModel::kDeep; ++part)
                good = m.low[(std::size_t) part].bin == 4 * part && m.low[(std::size_t) part].bins == 4;
        }
        good = good && m.channels == 3 + 2 * m.phases + m.heights + 2 * m.aid + 2 * m.guide;
    }
    void read (Dense& d, int in, int out)
    {
        read (d.w, out, in);
        read (d.bias, (std::size_t) out);
    }
    void read (Gru& g, int in, int units)
    {
        g.units = units;
        read (g.input, 3 * units, in);
        read (g.hidden, 3 * units, units);
        read (g.biasInput, (std::size_t) (3 * units));
        read (g.biasHidden, (std::size_t) (3 * units));
    }
    void read (Convolution& c, int in, int out, int frames, int width, int stride, int pad, bool transposed)
    {
        c.in = in;
        c.out = out;
        c.frames = frames;
        c.width = width;
        c.stride = stride;
        c.pad = pad;
        c.transposed = transposed;
        read (c.w, (std::size_t) in * (std::size_t) out * (std::size_t) frames * (std::size_t) width);
        read (c.bias, (std::size_t) out);
    }
};
/** The network has to give the results it gave where it was trained. */
std::shared_ptr<const NetworkModel> check (const std::shared_ptr<NetworkModel>& m, Reader& r, std::string& error)
{
    using Kind = NetworkModel::Kind;
    constexpr int kFeatures = NetworkModel::kFeatures, kBands = NetworkModel::kBands, kLow = NetworkModel::kLow;
    const auto fail = [&error] (const char* why) {
        error = why;
        return std::shared_ptr<const NetworkModel>();
    };
    std::int32_t frames = 0;
    r.take (&frames, 4);
    if (! r.good || frames < 8 || frames > 2000)
        return fail ("no check data");
    const int first = m->kind == Kind::Grid ? m->grid.pace - 1 : 0; // before it a stream has no answer
    NetworkState s;
    s.prepare (m);
    const std::size_t extra = (std::size_t) (m->lowChannels() * kLow), filters = (std::size_t) ((m->kind == Kind::Grid ? m->grid.coefficients() : m->taps()) * 2 * kLow);
    // Behind the filter: how much of it to use, or the shares of the two versions, what passes untouched, and the lines of the lows.
    const std::size_t shares = m->hasAid() ? kBands : (m->kind == Kind::Voice ? 1 : 0), spared = shares + (m->sparesBands() ? kBands : 0), behind = spared + (m->hearsLows() ? (std::size_t) Lows::kValues : 0);
    std::vector<float> in ((std::size_t) kFeatures), lines (m->hearsLows() ? (std::size_t) Lows::kLines : 0), pitch (m->hearsPitch() ? (std::size_t) GridModel::kPitches : 0), lowIn (extra), want ((std::size_t) kBands + 1), wantFilter (filters + behind);
    float worst = 0.0f;
    for (int f = 0; f < frames; ++f)
    {
        r.take (in.data(), (in.size() - 1) * 4);
        if (! pitch.empty())
            r.take (pitch.data(), pitch.size() * 4);
        if (! lines.empty())
            r.take (lines.data(), lines.size() * 4);
        r.take (&in.back(), 4);
        if (extra > 0)
            r.take (lowIn.data(), extra * 4);
        r.take (want.data(), want.size() * 4);
        if (filters > 0)
            r.take (wantFilter.data(), wantFilter.size() * 4);
        if (! r.good)
            return fail ("check data is incomplete");
        s.run (in.data(), lowIn.data(), pitch.data(), lines.data());
        if (f < first)
            continue;
        for (int b = 0; b < kBands; ++b)
            worst = std::max (worst, std::abs (s.bandGains()[b] - want[(std::size_t) b]));
        worst = std::max (worst, std::abs (s.presence() - want[(std::size_t) kBands]));
        for (std::size_t i = 0; i < filters; ++i)
            worst = std::max (worst, std::abs (s.filter()[i] - wantFilter[i]));
        for (std::size_t i = 0; i < behind; ++i)
            worst = std::max (worst, std::abs ((i >= spared ? s.lows()[i - spared] : i >= shares ? s.untouched()[i - shares] : (m->hasAid() ? s.shares()[i] : s.amount())) - wantFilter[filters + i]));
    }
    if (! (worst < 0.004f))
        return fail ("the check failed: results differ from the training environment");
    if (r.p != r.end)
        return fail ("unexpected data at the end");
    return m;
}
} // namespace

namespace
{
/** Description, structure and weights, everything between the first byte and the check data. Returns null, or what is wrong. */
const char* parse (Reader& r, NetworkModel& m)
{
    using Kind = NetworkModel::Kind;
    constexpr int kUnits = NetworkModel::kUnits, kFeatures = NetworkModel::kFeatures, kBands = NetworkModel::kBands, kLow = NetworkModel::kLow, kOrder = NetworkModel::kOrder;
    char magic[4] {};
    std::int32_t length = 0, shape[4] {};
    r.take (magic, 4);
    const bool fourth = std::memcmp (magic, "ZRN4", 4) == 0, third = fourth || std::memcmp (magic, "ZRN3", 4) == 0, second = third || std::memcmp (magic, "ZRN2", 4) == 0;
    if (! second && std::memcmp (magic, "ZRN1", 4) != 0)
        return "not a network of this plug-in";
    r.take (&length, 4);
    if (length < 0 || length > 100000)
        return "bad description";
    m.description.resize ((std::size_t) length);
    r.take (m.description.data(), (std::size_t) length);
    std::int32_t nameLength = 0;
    r.take (&nameLength, 4);
    if (nameLength < 0 || nameLength > 64)
        return "bad name";
    m.task.resize ((std::size_t) nameLength);
    r.take (m.task.data(), (std::size_t) nameLength);
    if (second)
    {
        m.kind = Kind::Grid;
        m.live = r.whole (0, 1) == 1;
        m.generation = fourth ? 4 : (third ? 3 : 2); // ZRN4: one number more, the guide
        const int start = (int) (r.end - r.p);
        r.read (m.grid, m.generation);
        if (! r.good)
            return "weights are missing or not finite";
        m.bytes = start - (int) (r.end - r.p);
        m.parameters = r.count;
        return nullptr;
    }
    r.take (shape, sizeof (shape));
    if (! r.good || shape[0] < 0 || shape[0] > 1 || shape[1] < 1 || shape[1] > 8 || shape[2] < 1 || shape[2] > 8 || shape[3] < 0 || shape[3] > 128)
        return "unknown architecture";
    m.kind = (Kind) shape[0];
    m.groups = shape[1];
    m.layers = shape[2];
    m.channels = shape[3];
    const int w = m.width(), c = m.channels, before = (int) (r.end - r.p);

    r.read (m.enter, kFeatures, w);
    if (m.kind == Kind::Voice)
    {
        r.read (m.c1, 2, c, 2, 5, 2, 2, false);
        r.read (m.c2, c, c, 1, 5, 2, 2, false);
        r.read (m.c3, c, c, 1, 3, 2, 1, false);
        r.read (m.low, c * 16, w);
    }
    m.core.resize ((std::size_t) (m.layers * m.groups));
    for (auto& g : m.core)
        r.read (g, kUnits, kUnits);
    r.read (m.gains, w, kBands);
    r.read (m.presence, w, 1);
    if (m.kind == Kind::Voice)
    {
        m.fine.resize (2);
        for (auto& g : m.fine)
            r.read (g, kUnits, kUnits);
        r.read (m.narrow, w, 2 * kUnits);
        r.read (m.coefficients, 2 * kUnits, kLow * kOrder * 2 / 4);
        r.read (m.expand, kOrder * 2 + c, kOrder * 2, 1, 4, 2, 1, true);
        r.read (m.last, kOrder * 2 + c, kOrder * 2, 1, 4, 2, 1, true);
        r.read (m.alpha, 2 * kUnits, 1);
    }
    if (! r.good)
        return "weights are missing or not finite";
    m.bytes = before - (int) (r.end - r.p);
    m.parameters = r.count;
    return nullptr;
}
} // namespace

int NetworkModel::weightsIn (const void* data, std::size_t size)
{
    if (data == nullptr || size < 40)
        return 0;
    const auto* bytes = static_cast<const unsigned char*> (data);
    Reader r { bytes, bytes + size - 8 };
    r.counting = true;
    NetworkModel m;
    return parse (r, m) == nullptr ? m.parameters : 0;
}

std::shared_ptr<const NetworkModel> NetworkModel::load (const void* data, std::size_t size, std::string& error)
{
    const auto fail = [&error] (const char* why) {
        error = why;
        return std::shared_ptr<const NetworkModel>();
    };
    if (data == nullptr || size < 40)
        return fail ("too short");
    const auto* bytes = static_cast<const unsigned char*> (data);
    std::uint64_t hash = 14695981039346656037ull, stored = 0;
    for (std::size_t i = 0; i + 8 < size; ++i)
        hash = (hash ^ bytes[i]) * 1099511628211ull;
    std::memcpy (&stored, bytes + size - 8, 8);
    if (hash != stored)
        return fail ("the file is damaged");
    Reader r { bytes, bytes + size - 8 };
    auto m = std::make_shared<NetworkModel>();
    if (const char* why = parse (r, *m))
        return fail (why);
    return check (m, r, error);
}

void NetworkState::prepare (std::shared_ptr<const NetworkModel> m)
{
    model = std::move (m);
    if (model == nullptr)
        return;
    outGains.assign ((std::size_t) NetworkModel::kBands, 1.0f);
    if (model->kind == NetworkModel::Kind::Grid)
    {
        grid.prepare (model->grid);
        const auto pace = (std::size_t) model->grid.pace;
        filterSize = model->grid.coefficients() * 2 * NetworkModel::kLow;
        outFilter.assign (pace * (std::size_t) filterSize, 0.0f);
        outShares.assign (pace * (std::size_t) NetworkModel::kBands, 1.0f);
        outUntouched.assign (pace * (std::size_t) NetworkModel::kBands, 0.0f);
        outLines.assign (model->hearsLows() ? pace * (std::size_t) Lows::kValues : 0, 0.0f);
        outGains.assign (pace * (std::size_t) NetworkModel::kBands, 1.0f);
        reset();
        return;
    }
    const auto w = (std::size_t) model->width();
    constexpr auto units = (std::size_t) NetworkModel::kUnits;
    h.assign (w, 0.0f);
    shuffled.assign (std::max (w, 2 * units), 0.0f);
    scratch.assign (6 * units, 0.0f);
    coreState.assign ((std::size_t) model->layers * w, 0.0f);
    outGains.assign ((std::size_t) NetworkModel::kBands, 1.0f);
    if (model->kind == NetworkModel::Kind::Voice)
    {
        const auto c = (std::size_t) model->channels;
        constexpr auto low = (std::size_t) NetworkModel::kLow, order = (std::size_t) NetworkModel::kOrder;
        fineState.assign (2 * units, 0.0f);
        previousLow.assign (2 * low, 0.0f);
        e1.assign (c * low / 2, 0.0f);
        e2.assign (c * low / 4, 0.0f);
        e3.assign (std::max (c * low / 8, w), 0.0f);
        narrow.assign (2 * units, 0.0f);
        q0.assign ((order * 2 + c) * low / 4, 0.0f);
        q1.assign ((order * 2 + c) * low / 2, 0.0f);
        outFilter.assign (order * 2 * low, 0.0f);
        q2.assign (std::max (w, order * 2 * low / 2), 0.0f);
    }
    reset();
}

void NetworkState::reset (int turnOf) noexcept
{
    if (model != nullptr && model->kind == NetworkModel::Kind::Grid)
        grid.reset (turnOf);
    clear();
}

void NetworkState::forget() noexcept
{
    grid.forget();
    clear();
}

void NetworkState::clear() noexcept
{
    turn = 0;
    std::fill (coreState.begin(), coreState.end(), 0.0f);
    std::fill (fineState.begin(), fineState.end(), 0.0f);
    std::fill (previousLow.begin(), previousLow.end(), 0.0f);
    std::fill (outGains.begin(), outGains.end(), 1.0f);
    std::fill (outUntouched.begin(), outUntouched.end(), 0.0f);
    std::fill (outFilter.begin(), outFilter.end(), 0.0f);
    std::fill (outLines.begin(), outLines.end(), 0.0f);
    outPresence = outAmount = 0.0f;
}

/** x += shuffle (GRU_g (x_g)) for every layer. */
void NetworkState::runGroups (const std::vector<Gru>& cells, int groups, std::vector<float>& state, float* x) noexcept
{
    constexpr int units = NetworkModel::kUnits;
    const int layers = (int) cells.size() / groups;
    for (int l = 0; l < layers; ++l)
    {
        float* s = state.data() + (std::ptrdiff_t) l * groups * units;
        for (int g = 0; g < groups; ++g)
            cells[(std::size_t) (l * groups + g)].run (x + g * units, s + g * units, scratch.data());
        if (groups == 1)
            for (int i = 0; i < units; ++i)
                x[i] += s[i];
        else
            for (int u = 0; u < units; ++u)
                for (int g = 0; g < groups; ++g)
                    x[u * groups + g] += s[g * units + u];
    }
}

void NetworkState::run (const float* features, const float* low, const float* pitch, const float* lines) noexcept
{
    if (model == nullptr)
        return;
    const auto& m = *model;
    if (m.kind == NetworkModel::Kind::Grid)
    {
        turn = grid.run (m.grid, features, pitch, low, outGains.data(), outPresence, outFilter.data(), outShares.data(), outUntouched.data(), lines, outLines.data()) ? 0 : std::min (turn + 1, m.grid.pace - 1);
        outAmount = 1.0f;
        return;
    }
    const auto& k = kernels();
    const int w = m.width();
    m.enter.run (features, h.data());
    if (m.kind == NetworkModel::Kind::Voice)
    {
        constexpr int bins = NetworkModel::kLow;
        const auto rectify = [] (std::vector<float>& v, int n) {
            for (int i = 0; i < n; ++i)
                v[(std::size_t) i] = std::max (0.0f, v[(std::size_t) i]);
        };
        convolve (m.c1, low, previousLow.data(), bins, e1.data());
        rectify (e1, m.channels * bins / 2);
        convolve (m.c2, e1.data(), nullptr, bins / 2, e2.data());
        rectify (e2, m.channels * bins / 4);
        convolve (m.c3, e2.data(), nullptr, bins / 4, e3.data());
        rectify (e3, m.channels * bins / 8);
        std::copy (low, low + 2 * bins, previousLow.begin());
        m.low.run (e3.data(), q2.data());
        for (int i = 0; i < w; ++i)
            h[(std::size_t) i] += q2[(std::size_t) i];
    }
    k.tanh (h.data(), w);
    runGroups (m.core, m.groups, coreState, h.data());
    m.gains.run (h.data(), outGains.data());
    k.sigmoid (outGains.data(), NetworkModel::kBands);
    m.presence.run (h.data(), &outPresence);
    k.sigmoid (&outPresence, 1);
    if (m.kind != NetworkModel::Kind::Voice)
        return;

    constexpr int channels = NetworkModel::kOrder * 2, bins = NetworkModel::kLow;
    m.narrow.run (h.data(), narrow.data());
    k.tanh (narrow.data(), 2 * NetworkModel::kUnits);
    runGroups (m.fine, 2, fineState, narrow.data());
    m.coefficients.run (narrow.data(), q0.data());
    std::copy (e2.begin(), e2.begin() + m.channels * bins / 4, q0.begin() + channels * bins / 4);
    expandWith (m.expand, q0.data(), bins / 4, q1.data());
    k.tanh (q1.data(), channels * bins / 2);
    std::copy (e1.begin(), e1.begin() + m.channels * bins / 2, q1.begin() + channels * bins / 2);
    expandWith (m.last, q1.data(), bins / 2, outFilter.data());
    k.tanh (outFilter.data(), channels * bins);
    m.alpha.run (narrow.data(), &outAmount);
    k.sigmoid (&outAmount, 1);
}
} // namespace zygote::repair
