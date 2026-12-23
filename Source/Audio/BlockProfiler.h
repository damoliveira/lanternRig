#pragma once
#include "Audio/SignalChainGraph.h"
#include <algorithm>
#include <array>
#include <atomic>

namespace worship
{
// One writer (audio thread). UI reads a complete one-second window or keeps
// its last snapshot. Slot None represents the single stacked OD processing call.
class BlockProfiler
{
public:
    static constexpr size_t count = static_cast<size_t>(ChainNodeType::Count);
    struct Row
    {
        float average = 0, peak = 0;
    };
    struct Snapshot
    {
        std::array<Row, count> rows {};
        unsigned serial = 0;
    };

    void reset() noexcept
    {
        ticks.fill(0);
        total.fill(0);
        peaks.fill(0);
        seconds = 0;
        running = false;
    }

    void record(ChainNodeType node, juce::int64 elapsed) noexcept
    {
        const auto i = static_cast<size_t>(node);
        if (i < count) ticks[i] += elapsed;
    }

    void finish(bool enabled, double budget, double ticksPerSecond) noexcept
    {
        if (!enabled || budget <= 0 || ticksPerSecond <= 0)
        {
            if (running || enabled) reset();
            return;
        }
        running = true;
        seconds += budget;
        const double scale = 100. / (budget * ticksPerSecond);
        for (size_t i = 0; i < count; ++i)
        {
            total[i] += ticks[i];
            peaks[i] = std::max(peaks[i], float(ticks[i] * scale));
            ticks[i] = 0;
        }
        if (seconds < 1.) return;
        serial.fetch_add(1);
        for (size_t i = 0; i < count; ++i)
        {
            average[i].store(float(100. * total[i] / (seconds * ticksPerSecond)));
            peak[i].store(peaks[i]);
        }
        serial.fetch_add(1);
        reset();
    }

    bool read(Snapshot& result) const noexcept
    {
        const auto start = serial.load();
        if (start == 0 || (start & 1) || start == result.serial) return false;
        Snapshot next;
        next.serial = start;
        for (size_t i = 0; i < count; ++i)
            next.rows[i] = {average[i].load(), peak[i].load()};
        if (serial.load() != start) return false;
        result = next;
        return true;
    }

private:
    static_assert(std::atomic<float>::is_always_lock_free);
    std::array<juce::int64, count> ticks {}, total {};
    std::array<float, count> peaks {};
    std::array<std::atomic<float>, count> average {}, peak {};
    std::atomic<unsigned> serial { 0 };
    double seconds = 0;
    bool running = false;
};
}
