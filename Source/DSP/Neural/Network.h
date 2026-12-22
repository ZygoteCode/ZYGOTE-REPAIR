#pragma once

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

    File format: "ZRN1", length of the description, description (JSON: task, architecture, parameters, data and their
    licences, training, version), then the weights in the order of the architecture (matrices: a 32-bit scale for every row, then
    one byte per weight; everything else as 16-bit floats), then a check: input
    frames with the outputs the training environment computed for them, and an FNV-1a hash of everything before it. */
struct NetworkModel
{
    enum class Kind
    {
        Band, // 40 band gains and a presence value
        Voice // band gains, then a complex filter over five frames for the bins below 6 kHz
    };

    /** Returns null and a reason when the data is damaged, unknown, or its own check fails. Not for the audio thread. */
    [[nodiscard]] static std::shared_ptr<const NetworkModel> load (const void* data, std::size_t size, std::string& error);

    Kind kind = Kind::Band;
    std::string task, description;
    int groups = 0, layers = 0, channels = 0, parameters = 0, bytes = 0; // bytes: of the weights

    Dense enter, gains, presence;
    std::vector<Gru> core; // layers x groups
    // Voice only
    Convolution c1, c2, c3, expand, last;
    Dense low, narrow, coefficients, alpha;
    std::vector<Gru> fine;

    static constexpr int kFeatures = 121, kBands = 40, kUnits = 128, kLow = 128, kOrder = 5;
    static constexpr int kAhead = 2; // frames by which the output may lie behind the newest frame
    [[nodiscard]] int width() const noexcept { return groups * kUnits; }
};

/** State of one stream through a network. prepare() allocates, run() does not. */
class NetworkState
{
public:
    void prepare (std::shared_ptr<const NetworkModel> m);
    void reset() noexcept;
    [[nodiscard]] bool ready() const noexcept { return model != nullptr; }
    [[nodiscard]] const NetworkModel* get() const noexcept { return model.get(); }

    /** One frame. features: 121 values, the last one 0 or 1: the output belongs to this frame, or to the one kAhead frames
        before it; low: 2 x 128 values (real, imaginary) for the Voice kind. */
    void run (const float* features, const float* low) noexcept;

    /** Results of the last frame. */
    [[nodiscard]] const float* bandGains() const noexcept { return outGains.data(); }
    [[nodiscard]] float presence() const noexcept { return outPresence; }
    /** Voice: filter coefficients [frame][re, im][bin], frame 0 = newest, and how much of the filter to use. */
    [[nodiscard]] const float* filter() const noexcept { return outFilter.data(); }
    [[nodiscard]] float amount() const noexcept { return outAmount; }

private:
    void runGroups (const std::vector<Gru>& cells, int groups, std::vector<float>& state, float* x) noexcept;
    std::shared_ptr<const NetworkModel> model;
    std::vector<float> h, coreState, fineState, scratch, shuffled, previousLow, e1, e2, e3, narrow, q0, q1, q2, outFilter;
    std::vector<float> outGains;
    float outPresence = 0.0f, outAmount = 0.0f;
};
} // namespace zygote::repair
