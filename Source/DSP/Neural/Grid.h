#pragma once

#include "DSP/Neural/Lows.h"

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
    static constexpr int kLow = 128, kBands = 40, kMaxParts = 64, kMaxOrder = 9, kMaxPace = 2, kPitches = 64;

    int width = 0, blocks = 0, across = 0, look = 0, plain = 0, still = 0, parts = 0, lowParts = 0, channels = 3, order = 5;
    int pace = 1; // frames per step: with 2 the network thinks once for two frames and answers for both
    int aid = 0; // 1: takes from a second version of the recording as well: one more coefficient per bin, a share for every band
    int heights = 0, phases = 0; // what else it hears of the lowest bins, or instead (Features.h)
    int pitch = 0; // 1: every part also hears the picture of the pitch (PitchPicture.h)
    int add = 0; // 1: beside filtering the frames it may add something of its own to every low bin: one more coefficient
    int rotor = 0; // 1: its filter turns with the voice (NeuralStage::apply)
    int untouched = 0; // 1: it says of every band how much of it passes as it came (NeuralStage::spare)
    int law = 0; // 1: what a small gain lets through closes altogether (NeuralStage::close)
    int fine = 0; // 1: it hears the lowest 750 Hz through sixteen frames, and filters them through seventeen (Lows.h)
    int guide = 0; // 1: two more low channels, how loud the side-chain is and what a filter has taken out before (Features.h, addGuides)
    static constexpr int kDeep = 4, kPerDeep = Lows::kValues / kDeep; // parts below 750 Hz, four bins each: 16 lines and 4 shares
    int tops = 0; // so many blocks work on all parts, those after them on the lowest ones alone; 0: every block on all of them

    struct Entrance // of one part: some of the inputs
    {
        std::vector<int> from;     // positions in (low channels of the newest frame, of the one before .., measures likewise, pitch, flag)
        std::vector<float> w;      // [input][width]
    };
    struct Part // of the lowest bins
    {
        int bin = 0, bins = 0;
        std::vector<float> w, b; // [2 width][pace 2 coefficients() bins], and its offset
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
    std::vector<float> gains;   // [pace][40][2][2 width]
    std::vector<float> level;   // [pace][40]
    std::vector<float> presence; // 2 width and an offset
    std::vector<float> shares;   // as gains
    std::vector<float> even;     // as level
    std::vector<float> spared, sparing; // as gains and level
    std::vector<float> lines, lining;   // [kDeep][pace kPerDeep][2 width], and offsets

    [[nodiscard]] int inputs() const noexcept { return (pace + 1) * channels * kLow + pace * 3 * kBands + pitch * kPitches + fine * Lows::kLines + 1; }
    /** Complex coefficients for every low bin: the frames of the filter, the second version of the recording, the added part. */
    [[nodiscard]] int coefficients() const noexcept { return order + aid + add; }
    /** Frames between the newest one and the one the answer belongs to. */
    [[nodiscard]] int delay() const noexcept { return still + (blocks - plain) * look * pace; }
    /** Parts a block works on. */
    [[nodiscard]] int partsOf (int index) const noexcept { return tops == 0 || index < tops ? parts : lowParts; }
    /** Steps the highest parts have to wait for the lowest ones, whose later blocks look ahead. */
    [[nodiscard]] int waitOfTops() const noexcept { return tops == 0 ? 0 : (blocks - (tops > plain ? tops : plain)) * look; }
    /** Steps a block looks ahead: the first `plain` ones do not. */
    [[nodiscard]] int lookOf (int index) const noexcept { return index < plain ? 0 : look; }
};

/** State of one stream. prepare() allocates, run() does not. */
class GridState
{
public:
    void prepare (const GridModel& m);
    /** first: frames of the first step that count as heard (silence). */
    void reset (int first = 0) noexcept;
    /** The recording begins here: what was before it is forgotten, the place in the step is kept. */
    void forget() noexcept { reset (waiting); }
    /** One frame. features: 121 values; pictureOfPitch, linesOfLows: 64 each, if the network hears them; low: channels x 128. True when a step is complete: then there are new results for `pace` frames,
        the first for this moment and the others for those that follow: 40 gains each, [coefficients()][re, im][128] coefficients each, with
        an aid 40 shares of the first version each, 40 shares that pass untouched if it says so, 64 gains and 16 shares for the lows if it filters them, and a presence for all
        of them. */
    bool run (const GridModel& m, const float* features, const float* pictureOfPitch, const float* low, float* outGains, float& outPresence, float* outFilter, float* outShares, float* outUntouched, const float* linesOfLows = nullptr, float* outLines = nullptr) noexcept;

private:
    std::vector<float> input, picked, h, turned, y, a, b, side, joined, e, aside; // work
    std::vector<float> time;   // [block][width][parts]
    std::vector<float> past;   // [block][look][width][parts]
    std::vector<float> held;   // [waitOfTops][width][highest parts]
    std::vector<float> before, measured; // low channels and measures of the frames before, the newest first
    int at = 0, heldAt = 0, waiting = 0;
};
} // namespace zygote::repair
