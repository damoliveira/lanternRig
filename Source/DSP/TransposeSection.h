#pragma once

#include <JuceHeader.h>
#include <vector>

#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

#if defined(_MSC_VER)
    #pragma warning(push)
    #pragma warning(disable: 4244 4267 4305)
#endif
#include <signalsmith-stretch/signalsmith-stretch.h>
#if defined(_MSC_VER)
    #pragma warning(pop)
#endif

namespace worship
{

/**
 * Stage 1B: Virtual Capo / Polyphonic Transpose (-12 to +12 Semitones).
 *
 * - Powered by pre-allocated mono SignalsmithStretch<float> tuned for minimal live latency.
 * - CRITICAL ZERO-LATENCY RULE: When Transpose == 0 st, bypasses the stretcher completely
 *   (0 samples latency, 0% CPU) with a smooth 15 ms crossfade when engaging/disengaging.
 * - Strictly zero-allocation and lock-free inside process().
 */
class TransposeSection
{
public:
    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void process(float* monoSamples, int numSamples, RigState& state) noexcept;

    bool  isCurrentlyActive() const noexcept { return currentlyActive; }
    float getLatencyMs() const noexcept;
    void  markSleeping() noexcept            { currentlyActive = false; wasActive = false; }

    static juce::String formatSemitoneBadge(int semitones);

private:
    double fs { 48000.0 };
    int    maxBlock { 4096 };

    signalsmith::stretch::SignalsmithStretch<float> stretch;
    signalsmith::stretch::SignalsmithStretch<float> stretchBal;
    std::vector<float> dryScratch;
    std::vector<float> wetScratch;

    BypassCrossfade activeCrossfade;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> semiSmooth { 0.0f };
    bool wasActive       { false };
    bool usingBalanced   { false };
    bool currentlyActive { false };
};

} // namespace worship
