#pragma once

// Loudness/dynamics history on the project timeline: one slot per 100 ms,
// up to 60 minutes. The audio thread writes, the GUI reads; every value is an
// atomic so there is no locking. Unwritten slots are NaN.

#include <atomic>
#include <cmath>
#include <limits>
#include <memory>

namespace lupp
{

class TimelineHistory
{
public:
    static constexpr int kSlotsPerSecond = 10;
    static constexpr int kMaxSlots = 60 * 60 * kSlotsPerSecond;
    enum Series { Momentary = 0, ShortTerm, Psr, Peak, kNumSeries };

    TimelineHistory()
    {
        for (auto& s : series)
            s = std::make_unique<std::atomic<float>[]> ((size_t) kMaxSlots);
        clear();
    }

    void clear()
    {
        for (auto& s : series)
            for (int i = 0; i < kMaxSlots; ++i)
                s[(size_t) i].store (std::numeric_limits<float>::quiet_NaN(), std::memory_order_relaxed);
        lastSlot.store (-1);
    }

    static int slotFor (double seconds) { return (int) std::floor (seconds * kSlotsPerSecond); }

    void write (int slot, Series s, float value)
    {
        if (slot < 0 || slot >= kMaxSlots) return;
        series[(size_t) s][(size_t) slot].store (value, std::memory_order_relaxed);
        if (slot > lastSlot.load (std::memory_order_relaxed))
            lastSlot.store (slot, std::memory_order_relaxed);
    }

    float read (int slot, Series s) const
    {
        if (slot < 0 || slot >= kMaxSlots) return std::numeric_limits<float>::quiet_NaN();
        return series[(size_t) s][(size_t) slot].load (std::memory_order_relaxed);
    }

    int lastWrittenSlot() const { return lastSlot.load (std::memory_order_relaxed); }

private:
    std::unique_ptr<std::atomic<float>[]> series[kNumSeries];
    std::atomic<int> lastSlot { -1 };
};

} // namespace lupp
