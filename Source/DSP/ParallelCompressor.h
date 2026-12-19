#pragma once

#include <JuceHeader.h>
#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Stage 1C: Parallel Worship Compressor (Strymon Compadre / Keeley / Cali76 Inspired).
 *
 * - Feed-forward optical/VCA hybrid RMS+Peak detector with smooth 6 dB soft knee.
 * - Musical auto-makeup compensation + Tilt Tone (-6..+6 dB) + Parallel Blend (0..100%).
 * - Clickless bypass crossfade and live Gain Reduction telemetry (0 to -18 dB).
 * - Strictly zero-allocation and lock-free inside process().
 */
class ParallelCompressor
{
public:
    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    void process(float* monoSamples, int numSamples, RigState& state) noexcept;

    bool isCurrentlyActive() const noexcept { return currentlyActive; }
    void markSleeping(RigState& state) noexcept
    {
        currentlyActive = false;
        state.compReductionDb.store(0.0f, std::memory_order_relaxed);
    }

private:
    void updateTiltFilterIfNeeded(float toneDb) noexcept;

    double fs { 48000.0 };

    BypassCrossfade bypass;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         sustainSmooth { 0.45f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         blendSmooth   { 0.65f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> levelSmooth   { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         toneSmooth    { 0.0f };

    // Hybrid optical/VCA envelope detector states
    float peakEnv       { 0.0f };
    float rmsEnvSq      { 0.0f };
    float smoothedGrDb  { 0.0f };
    float rmsCoeff      { 0.995f };
    float releaseCoeff  { 0.9995f };

    // Tilt EQ (complementary Low Shelf + High Shelf @ ~950 Hz for sparkle compensation)
    BiquadFilter tiltLowShelf;
    BiquadFilter tiltHighShelf;
    float        cachedToneDb    { -999.0f };
    bool         currentlyActive { false };
};

} // namespace worship
