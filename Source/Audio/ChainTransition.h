#pragma once

#include "Audio/SignalChainGraph.h"
#include <algorithm>

namespace worship
{
// DSP instances are shared between routings. Render each sample exactly once,
// switching routes at zero gain rather than replaying a held DC sample.
class ChainTransition
{
public:
    void prepare(double sampleRate) noexcept
    {
        if (switching)
            active = next;
        switching = false;
        length = std::max(1, juce::roundToInt(0.004 * sampleRate));
        position = length;
    }

    void poll(SignalChainGraph& graph) noexcept
    {
        if (!graph.fetchForAudioThread(next))
            return;

        // Repeated changes during a fade replace its destination, not its progress.
        switching = !sameRouting(active, next);
        if (!switching)
            active = next;
        else if (position == 0)
            commit();
    }

    const ChainTopology& current() const noexcept { return active; }
    bool changingPreset() const noexcept { return switching && active.ambience != next.ambience; }
    float remainingGain() const noexcept { return float(position) / float(length); }
    void setInitial(const ChainTopology& graph) noexcept { active=next=graph; switching=false; position=length; }

    int chunkSize(int available) const noexcept
    {
        return switching ? std::min(available, position) : available;
    }

    // The caller limits n with chunkSize so no chunk crosses the switch.
    bool apply(float* left, float* right, int n) noexcept
    {
        for (int i = 0; i < n && (switching || position < length); ++i)
        {
            position += switching ? -1 : 1;
            const float x = static_cast<float>(position) / static_cast<float>(length);
            const float gain = x * x * (3.0f - 2.0f * x);
            left[i] *= gain;
            right[i] *= gain;
        }
        if (!switching || position != 0)
            return false;
        commit();
        return true;
    }

private:
    void commit() noexcept
    {
        active = next;
        switching = false;
    }

    static bool sameRouting(const ChainTopology& a, const ChainTopology& b) noexcept
    {
        if (a.stageCount != b.stageCount || a.processors != b.processors || a.ambience!=b.ambience) return false;
        for (int i = 0; i < a.stageCount; ++i)
        {
            const auto& x = a.stages[static_cast<size_t>(i)];
            const auto& y = b.stages[static_cast<size_t>(i)];
            if (x.isParallel != y.isParallel || x.topCount != y.topCount || x.bottomCount != y.bottomCount
                || !std::equal(x.topNodes.begin(), x.topNodes.begin() + x.topCount, y.topNodes.begin())
                || !std::equal(x.bottomNodes.begin(), x.bottomNodes.begin() + x.bottomCount, y.bottomNodes.begin()))
                return false;
        }
        return true;
    }

    ChainTopology active { ChainTopology::makeDefaultSeries(true) }, next {};
    int position = 1, length = 1;
    bool switching = false;
};

// One gain matrix per parallel stage. Pan, balance and polarity edits do not
// change routing and must not fade the whole rig to silence.
struct MergeGains
{
    std::array<juce::SmoothedValue<float>, 4> gains {};
    bool initialized = false;

    void prepare(double sampleRate) noexcept
    {
        for (auto& gain : gains)
            gain.reset(sampleRate, 0.010);
        initialized = false;
    }

    void mix(float* l, float* r, const float* bl, const float* br, int n,
             std::array<float, 4> targets) noexcept
    {
        for (size_t j = 0; j < gains.size(); ++j)
        {
            if (initialized) gains[j].setTargetValue(targets[j]);
            else gains[j].setCurrentAndTargetValue(targets[j]);
        }
        initialized = true;
        for (int i = 0; i < n; ++i)
        {
            l[i] = l[i] * gains[0].getNextValue() + bl[i] * gains[2].getNextValue();
            r[i] = r[i] * gains[1].getNextValue() + br[i] * gains[3].getNextValue();
        }
    }
};
} // namespace worship
