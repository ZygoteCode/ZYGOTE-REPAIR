#pragma once

#include "DSP/Neural/Network.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

/** Networks for the tests, made by hand: what they answer is known beforehand. */
namespace zygote::test
{
using namespace zygote::repair;

/** A network that answers every frame with the same gain: enough to see where the answer goes. */
inline std::shared_ptr<const NetworkModel> constantNetwork (float gain, float presence = 0.5f)
{
    auto m = std::make_shared<NetworkModel>();
    m->kind = NetworkModel::Kind::Band;
    m->task = "noise";
    m->groups = m->layers = 1;
    const int w = NetworkModel::kUnits;
    const auto dense = [] (Dense& d, int rows, int cols, float bias) {
        d.w.size (rows, cols);
        d.bias.assign ((size_t) rows, bias);
    };
    dense (m->enter, w, NetworkModel::kFeatures, 0.0f);
    dense (m->gains, NetworkModel::kBands, w, std::log (gain / (1.0f - gain)));
    dense (m->presence, 1, w, std::log (presence / (1.0f - presence)));
    m->core.resize (1);
    auto& g = m->core[0];
    g.units = w;
    g.input.size (3 * w, w);
    g.hidden.size (3 * w, w);
    g.biasInput.assign ((size_t) (3 * w), 0.0f);
    g.biasHidden.assign ((size_t) (3 * w), 0.0f);
    return m;
}
/** A network of the kind Grid whose weights are zero: whatever it hears, it answers `take the frame as it is`, of the first version of the
    recording or of the second. Or `the mean of all frames of the filter`, which may turn with the voice. */
enum class Filter
{
    One,
    Mean,
    TurningMean
};
inline std::shared_ptr<const NetworkModel> passingNetwork (bool live, int look, int pace, bool aid, bool second = false, Filter filter = Filter::One)
{
    auto m = std::make_shared<NetworkModel>();
    m->kind = NetworkModel::Kind::Grid;
    m->task = "noise";
    m->live = live;
    auto& g = m->grid;
    g.width = g.across = 8;
    g.blocks = 2;
    g.look = look;
    g.plain = look > 1 ? 1 : 0; // the first block looks at nothing but the present
    g.still = live ? 0 : 2;
    g.pace = pace;
    g.aid = aid ? 1 : 0;
    g.channels = aid ? 5 : 3;
    g.rotor = filter == Filter::TurningMean ? 1 : 0;
    g.parts = 24;
    g.lowParts = 16;
    const auto d = (size_t) g.width, k = (size_t) g.parts;
    const auto zeros = [] (std::vector<float>& v, size_t n) { v.assign (n, 0.0f); };
    g.entrance.resize (k);
    for (auto& e : g.entrance)
    {
        e.from.assign (8, 0);
        zeros (e.w, 8 * d);
    }
    zeros (g.offset, k * d);
    g.block.resize ((size_t) g.blocks);
    for (auto& b : g.block)
    {
        zeros (b.ahead, look > 0 ? (size_t) (look + 1) * d : 0);
        for (auto* v : { &b.scale1, &b.shift1, &b.scale2, &b.shift2, &b.afterB, &b.joinB })
            zeros (*v, d);
        for (auto* v : { &b.timeIn, &b.timeOn, &b.forward, &b.backward })
            zeros (*v, 3 * d * d);
        for (auto* v : { &b.timeInB, &b.timeOnB, &b.forwardB, &b.backwardB })
            zeros (*v, 3 * d);
        zeros (b.after, d * d);
        zeros (b.overIn, 6 * d * d);
        zeros (b.overInB, 6 * d);
        zeros (b.join, 2 * d * d);
    }
    zeros (g.lastScale, d);
    zeros (g.lastShift, d);
    zeros (g.wide, 2 * d * d);
    zeros (g.wideB, 2 * d);
    const int taps = g.coefficients(), answered = second ? g.order : g.delay() - m->firstTap();
    for (int p = 0; p < g.lowParts; ++p)
    {
        GridModel::Part part;
        part.bin = 8 * p;
        part.bins = 8;
        zeros (part.w, (size_t) (pace * 2 * taps * 8) * 2 * d);
        zeros (part.b, (size_t) (pace * 2 * taps * 8));
        for (int f = 0; f < pace; ++f)
            for (int i = 0; i < 8; ++i)
                for (int o = 0; o < g.order; ++o)
                    if (filter != Filter::One)
                        part.b[(size_t) ((f * taps + o) * 2 * 8 + i)] = 1.0f / (float) g.order;
                    else if (o == 0)
                        part.b[(size_t) ((f * taps + answered) * 2 * 8 + i)] = 1.0f;
        g.low.push_back (std::move (part));
    }
    const auto bands = (size_t) (pace * GridModel::kBands);
    g.near.assign (2 * GridModel::kBands, 0);
    zeros (g.gains, bands * 4 * d);
    g.level.assign (bands, 30.0f); // a gain of one
    zeros (g.presence, 2 * d + 1);
    zeros (g.shares, aid ? bands * 4 * d : 0);
    g.even.assign (aid ? bands : 0, second ? -30.0f : 30.0f);
    return m;
}

/** passingNetwork for De-Clip in the manner of version 0.3, for Balanced: everything below 6 kHz comes out twice as loud, or `times` as loud. odds: of its opinion that something was
    cut off or bent. */
inline std::shared_ptr<NetworkModel> doublingNetwork (float odds, int generation = 3, float times = 2.0f)
{
    auto m = std::make_shared<NetworkModel> (*passingNetwork (false, 0, 2, true));
    for (auto& part : m->grid.low)
        for (auto& v : part.b)
            v *= times;
    m->grid.presence.back() = odds;
    m->generation = generation;
    return m;
}
} // namespace zygote::test
