#pragma once

#include "DSP/Neural/Grid.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace zygote::repair
{
/** Weights of one byte with a scale per row; rows padded to 16 bytes. */
struct Matrix
{
    int rows = 0, cols = 0, stride = 0;
    std::vector<std::int8_t> w;
    std::vector<float> scale;
    void size (int r, int c);
    /** y = W x */
    void run (const float* x, float* y) const noexcept;
};

struct Dense
{
    Matrix w;
    std::vector<float> bias;
    /** y = W x + b */
    void run (const float* x, float* y) const noexcept;
};

/** One GRU of 128 units, PyTorch's equations. */
struct Gru
{
    Matrix input, hidden; // three blocks of rows: reset, update, new
    std::vector<float> biasInput, biasHidden;
    int units = 0;
    void run (const float* x, float* h, float* scratch) const noexcept;
};

/** Convolution over frequency (and one past frame), or its transposed form. */
struct Convolution
{
    int in = 0, out = 0, frames = 1, width = 0, stride = 1, pad = 0;
    bool transposed = false;
    std::vector<float> w, bias; // [out][in][frame][width], for the transposed form [in][out][1][width]
};

/** Weights and structure of one trained network, read once and shared by all instances (never changed afterwards).

    File format of the kinds Band and Voice: "ZRN1", length of the description, description (JSON: task, architecture, parameters, data and their
    licences, training, version), then the weights in the order of the architecture (matrices: a 32-bit scale for every row, then
    one byte per weight; everything else as 16-bit floats), then a check: input
    frames with the outputs the training environment computed for them, and an FNV-1a hash of everything before it. The kind Grid
    ("ZRN2", since 0.3 "ZRN3", since 0.4 "ZRN4") carries tables that say which inputs every part hears, and all its weights as 16-bit floats. */
struct NetworkModel
{
    enum class Kind
    {
        Band,  // 40 band gains and a presence value
        Voice, // band gains, then a complex filter over five frames for the bins below 6 kHz
        Grid   // the same outputs from a network with shared weights (Grid.h)
    };

    /** Returns null and a reason when the data is damaged, unknown, or its own check fails. Not for the audio thread. */
    [[nodiscard]] static std::shared_ptr<const NetworkModel> load (const void* data, std::size_t size, std::string& error);
    /** How many weights a file holds, without reading one of them; 0 if it is no network. */
    [[nodiscard]] static int weightsIn (const void* data, std::size_t size);

    Kind kind = Kind::Band;
    std::string task, description;
    int groups = 0, layers = 0, channels = 0, parameters = 0, bytes = 0; // bytes: of the weights

    Dense enter, gains, presence;
    std::vector<Gru> core; // layers x groups
    // Voice only
    Convolution c1, c2, c3, expand, last;
    Dense low, narrow, coefficients, alpha;
    std::vector<Gru> fine;
    GridModel grid;
    bool live = false; // trained for the frames of the Live quality, where its filter can be used as well

    /** Frames between the newest one and the one the answer belongs to. The older kinds answer for either of two. */
    [[nodiscard]] int delay (bool inLive) const noexcept { return kind == Kind::Grid ? grid.delay() : (inLive ? 0 : kAhead); }
    /** Coefficients of the filter per bin, and the frames between the newest one and the first it takes. */
    [[nodiscard]] int taps() const noexcept { return kind == Kind::Grid ? grid.order : (kind == Kind::Voice ? kOrder : 0); }
    [[nodiscard]] int firstTap() const noexcept { return kind == Kind::Grid ? (grid.delay() > grid.order / 2 ? grid.delay() - grid.order / 2 : 0) : 0; }
    /** It takes from a second version of the recording as well; the last coefficients of the filter are for that. */
    [[nodiscard]] bool hasAid() const noexcept { return kind == Kind::Grid && grid.aid > 0; }
    /** It hears how far every one of the lowest bins stands above its floor. */
    [[nodiscard]] bool hearsHeights() const noexcept { return kind == Kind::Grid && grid.heights > 0; }
    /** It hears a picture of the pitch. */
    [[nodiscard]] bool hearsPitch() const noexcept { return kind == Kind::Grid && grid.pitch > 0; }
    /** It hears how far the lowest bins turn, not where they stand. */
    [[nodiscard]] bool hearsTurns() const noexcept { return kind == Kind::Grid && grid.phases > 0; }
    /** It adds a part of its own to every low bin: the last coefficients. */
    [[nodiscard]] bool adds() const noexcept { return kind == Kind::Grid && grid.add > 0; }
    /** Every frame of its filter is turned back by what the partial in its bin turns from step to step. */
    [[nodiscard]] bool filterTurns() const noexcept { return kind == Kind::Grid && grid.rotor > 0; }
    /** It says of every band how much of it passes as it came. */
    [[nodiscard]] bool sparesBands() const noexcept { return kind == Kind::Grid && grid.untouched > 0; }
    /** It hears the lowest 750 Hz through sixteen frames, and gives a gain for each of their 64 lines (Lows.h). */
    [[nodiscard]] bool hearsLows() const noexcept { return kind == Kind::Grid && grid.fine > 0; }
    /** It hears how loud two other signals are in every low bin: the side-chain, and what a filter has taken out of the recording before. */
    [[nodiscard]] bool hasGuide() const noexcept { return kind == Kind::Grid && grid.guide > 0; }
    /** What its small gains let through closes altogether. */
    [[nodiscard]] bool closes() const noexcept { return kind == Kind::Grid && grid.law > 0; }
    /** Version of the family: 1 (0.1), 2 (0.2), 3 (0.3: dry targets, its room prediction begins after 21 ms). */
    int generation = 1;
    /** Channels of the lowest bins at the input: real, imaginary, level, perhaps the height above the floor, and those of further signals. */
    [[nodiscard]] int lowChannels() const noexcept { return kind == Kind::Grid ? grid.channels : (kind == Kind::Voice ? 2 : 0); }

    /** The quality it was made for: 0 Live, 1 Balanced, 2 Studio. */
    [[nodiscard]] int quality() const noexcept { return live ? 0 : (kind == Kind::Grid && grid.delay() > kAhead ? 2 : 1); }

    static constexpr int kMaxDelay = 16, kMaxTaps = GridModel::kMaxOrder, kMaxLowChannels = 9;
    static constexpr int kFeatures = 121, kBands = 40, kUnits = 128, kLow = 128, kOrder = 5;
    static constexpr int kAhead = 2; // frames by which the output may lie behind the newest frame
    [[nodiscard]] int width() const noexcept { return groups * kUnits; }
};

/** State of one stream through a network. prepare() allocates, run() does not. */
class NetworkState
{
public:
    void prepare (std::shared_ptr<const NetworkModel> m);
    /** turn: 1 to think in the other frames, if the network thinks in every second one only. */
    void reset (int turnOf = 0) noexcept;
    /** The recording begins here: nothing before it counts, but the frames in which it thinks stay the same. */
    void forget() noexcept;
    [[nodiscard]] bool ready() const noexcept { return model != nullptr; }
    [[nodiscard]] const NetworkModel* get() const noexcept { return model.get(); }

    /** One frame. features: 121 values, the last one 0 or 1: the output belongs to this frame, or to the one kAhead frames
        before it (Voice); low: 128 values for each of model->lowChannels(); pitch, lines: 64 values each, for a network that hears them. */
    void run (const float* features, const float* low, const float* pitch = nullptr, const float* lines = nullptr) noexcept;

    /** Results for the last frame. */
    [[nodiscard]] const float* bandGains() const noexcept { return outGains.data() + (std::ptrdiff_t) turn * NetworkModel::kBands; }
    [[nodiscard]] float presence() const noexcept { return outPresence; }
    /** Voice: filter coefficients [frame][re, im][bin], frame 0 = newest, and how much of the filter to use. */
    [[nodiscard]] const float* filter() const noexcept { return outFilter.data() + (std::ptrdiff_t) turn * filterSize; }
    [[nodiscard]] float amount() const noexcept { return outAmount; }
    /** With an aid: share of the first version of the recording in each of 40 bands. */
    [[nodiscard]] const float* shares() const noexcept { return outShares.data() + (std::ptrdiff_t) turn * NetworkModel::kBands; }
    /** Share of every band that passes as it came, if the network says so. */
    [[nodiscard]] const float* untouched() const noexcept { return outUntouched.data() + (std::ptrdiff_t) turn * NetworkModel::kBands; }

    /** 64 gains for the lines of the lows, and how much their answer counts in the lowest 16 bins. */
    [[nodiscard]] const float* lows() const noexcept { return outLines.data() + (std::ptrdiff_t) turn * Lows::kValues; }

private:
    void clear() noexcept;
    void runGroups (const std::vector<Gru>& cells, int groups, std::vector<float>& state, float* x) noexcept;
    std::shared_ptr<const NetworkModel> model;
    std::vector<float> h, coreState, fineState, scratch, shuffled, previousLow, e1, e2, e3, narrow, q0, q1, q2, outFilter;
    std::vector<float> outGains, outShares, outUntouched, outLines;
    GridState grid;
    int turn = 0, filterSize = 0; // which of the frames of a step the results are for
    float outPresence = 0.0f, outAmount = 0.0f;
};
} // namespace zygote::repair
