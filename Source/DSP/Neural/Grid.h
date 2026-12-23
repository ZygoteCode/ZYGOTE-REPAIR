#pragma once

#include <cstddef>
#include <vector>

namespace zygote::repair
{
/** Network with two paths through the plane of time and frequency (ML/zygote_ml/nets.py, class Grid). The frame is cut into parts;
    in every block one small GRU, the same for all parts, runs along time, and a pair of them along the parts. All parts are
    computed side by side, and the weights stay in the first cache: several times more operations for the same load than with
    wide layers. */
struct GridModel
{
    static constexpr int kLow = 128, kBands = 40, kMaxParts = 64, kMaxOrder = 9;

    int width = 0, blocks = 0, across = 0, look = 0, still = 0, parts = 0, lowParts = 0, channels = 3, order = 5;
    int aid = 0; // 1: takes from a second version of the recording as well: one more coefficient per bin, a share for every band

    struct Entrance // of one part: some of the inputs
    {
        std::vector<int> from;     // positions in (low channels now, low channels one frame before, measures)
        std::vector<float> w;      // [input][width]
    };
    struct Part // of the lowest bins
    {
        int bin = 0, bins = 0;
        std::vector<float> w, b; // [2 width][2 (order + aid) bins], and its offset
    };
    struct Block
    {
        std::vector<float> ahead;                                 // [look + 1][width]
        std::vector<float> scale1, shift1, scale2, shift2;        // of the two normalisations
        std::vector<float> timeIn, timeInB, timeOn, timeOnB;      // [3 width][width]
        std::vector<float> after, afterB;                         // [width][width]
        std::vector<float> overIn, overInB;                       // [6 across][width], both directions
        std::vector<float> forward, forwardB, backward, backwardB; // [across][3 across]
        std::vector<float> join, joinB;                           // [width][2 across]
    };

    std::vector<Entrance> entrance;
    std::vector<float> offset; // [parts][width]
    std::vector<Block> block;
    std::vector<float> lastScale, lastShift, wide, wideB; // [2 width][width]
    std::vector<Part> low;
    std::vector<int> near;      // [40][2]
    std::vector<float> gains;   // [40][2][2 width]
    std::vector<float> level;   // [40]
    std::vector<float> presence; // 2 width and an offset
    std::vector<float> shares;   // [40][2][2 width]
    std::vector<float> even;     // [40]

    [[nodiscard]] int inputs() const noexcept { return 2 * channels * kLow + 3 * kBands + 1; }
    /** Frames between the newest one and the one the answer belongs to. */
    [[nodiscard]] int delay() const noexcept { return still + blocks * look; }
};

/** State of one stream. prepare() allocates, run() does not. */
class GridState
{
public:
    void prepare (const GridModel& m);
    void reset() noexcept;
    /** features: 121 values; low: channels x 128. Results: 40 gains, a presence, [order + aid][re, im][128] coefficients, and with an
        aid 40 shares of the first version. */
    void run (const GridModel& m, const float* features, const float* low, float* outGains, float& outPresence, float* outFilter, float* outShares) noexcept;

private:
    void normalise (const float* x, const std::vector<float>& scale, const std::vector<float>& shift, int width, int parts, float* y) noexcept;

    std::vector<float> input, picked, h, turned, y, a, b, side, joined, e; // work
    std::vector<float> time;   // [block][width][parts]
    std::vector<float> past;   // [block][look][width][parts]
    std::vector<float> before; // low channels one frame before
    int at = 0;
};
} // namespace zygote::repair
