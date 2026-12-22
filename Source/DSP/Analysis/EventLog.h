#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace zygote::repair
{
/** Defect classes measured by the forensic analysis and written to the defect graph. */
enum class DefectType : std::uint8_t
{
    Clip = 0,
    Click,
    Crackle,
    Hum,
    Plosive,
    Wind,
    Bleed,
    Noise,
    Reverb,
    Mouth,
    Breath,
    Sibilance
};
inline constexpr int kNumDefects = 12;

/** One node of the defect graph (Z-DGM). Times are in samples of the engine's input clock. */
struct DefectEvent
{
    std::int64_t start = 0;
    std::int32_t length = 0;
    float severity = 0.0f;    // 0..1
    float confidence = 0.0f;  // 0..1
    float lowHz = 0.0f, highHz = 0.0f;
    DefectType type = DefectType::Click;
    std::uint8_t channel = 0; // bit mask
    bool repaired = false;    // a module changed the audio here
};

/** Ring of the most recent defect events. Written by the audio thread only; modules query it to avoid
    treating the same event twice, the editor copies new events through a sequence counter without
    ever blocking the writer. */
class EventLog
{
public:
    static constexpr int kCapacity = 1024;

    void reset() noexcept { count.store (0, std::memory_order_release); }

    void add (const DefectEvent& e) noexcept
    {
        const auto n = count.load (std::memory_order_relaxed);
        ring[(std::size_t) (n % kCapacity)] = e;
        count.store (n + 1, std::memory_order_release);
    }

    [[nodiscard]] std::uint64_t total() const noexcept { return count.load (std::memory_order_acquire); }

    /** Event number `index` (0 = first ever); valid while index >= total() - kCapacity. */
    [[nodiscard]] const DefectEvent& at (std::uint64_t index) const noexcept { return ring[(std::size_t) (index % kCapacity)]; }

    /** True when an event of `type` overlaps [start, start + length) (looks at the last `depth` events). */
    [[nodiscard]] bool overlaps (DefectType type, std::int64_t start, std::int64_t length, int depth = 64) const noexcept
    {
        const auto n = count.load (std::memory_order_relaxed);
        for (int i = 0; i < depth && (std::uint64_t) i < n; ++i)
        {
            const auto& e = ring[(std::size_t) ((n - 1 - (std::uint64_t) i) % kCapacity)];
            if (e.type == type && e.start < start + length && start < e.start + e.length)
                return true;
        }
        return false;
    }

private:
    std::array<DefectEvent, kCapacity> ring {};
    std::atomic<std::uint64_t> count { 0 };
};

} // namespace zygote::repair
