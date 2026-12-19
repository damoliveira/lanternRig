#pragma once

#include <JuceHeader.h>
#include <vector>

#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Stage 6A: True-Stereo Worship Delay (Post-Cab, Strymon Mix Taper, Spillover/Trails).
 *
 * - Uses juce::dsp::DelayLine<float, Lagrange3rd> pre-allocated for 3.0 seconds per channel.
 * - 4 Modes:
 *   1. Digital: crisp transparent stereo repeats with clean feedback filtering.
 *   2. Warm Tape: dual-LFO wow & flutter + warm tanh tape saturation + darker roll-off.
 *   3. Ping-Pong: mono-summed input bouncing L <-> R cleanly across stereo field.
 *   4. Dual Worship: Left = 1/4 note, Right = Dotted 1/8 note with ~16% stereo cross-bleed.
 * - Click-free dual-tap crossfade on tempo/subdivision jumps in Digital/Ping-Pong/Dual
 *   (and musical analog tape pitch-slew in Warm Tape mode).
 * - True Trails ON/OFF bypass (15 ms fade; clears buffers cleanly when Trails OFF completes).
 *
 * Strictly zero-allocation and lock-free inside processStereo().
 */
class StereoDelay
{
public:
    explicit StereoDelay(bool isSecondarySlot = false) noexcept : secondarySlot(isSecondarySlot) {}

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void processStereo(float* left, float* right, int numSamples, RigState& state,
                       const float* cleanSidechainEnv = nullptr) noexcept;
    bool isCurrentlyActive() const noexcept { return currentlyActive; }
    void markSleeping(RigState& state) noexcept
    {
        currentlyActive = false;
        if (!secondarySlot)
            state.delayDuckGrDb.store(0.0f, std::memory_order_relaxed);
    }

private:
    void updateFiltersIfNeeded(float smoothLoHz, float smoothHiHz, bool isTape) noexcept;

    double fs { 48000.0 };
    int    maxDelaySamples { 144000 }; // 3.0 s @ 48 kHz

    // Pre-allocated Lagrange 3rd-order fractional stereo delay lines (3.0 s each)
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> delayLineL { 144000 };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> delayLineR { 144000 };

    // Smooth tape-style slew smoothers (used in Warm Tape mode)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tapeDelaySlewL { 29189.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tapeDelaySlewR { 29189.0f };

    // Dual-tap crossfade state (click-free non-pitch-warping tempo/subdiv jumps in Digital/PingPong/Dual)
    float curTapSamplesL  { 29189.0f };
    float curTapSamplesR  { 29189.0f };
    float oldTapSamplesL  { 29189.0f };
    float oldTapSamplesR  { 29189.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tapXfade { 1.0f };

    // Parameter smoothers (zero zipper noise)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         feedbackSmooth { 0.42f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         mixSmooth      { 0.30f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         modDepthSmooth { 0.28f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         duckAmtSmooth  { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> loCutSmooth    { 150.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> hiCutSmooth    { 4500.0f };

    // Trails-aware bypass smoothers (15 ms)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> inputSendSmooth  { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wetOutGateSmooth { 1.0f };

    // Clickless 25 ms mode-topology crossfade smoothers (Digital / Tape / Ping-Pong / Dual)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tapeBlendSmooth     { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> pingPongBlendSmooth { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> dualBlendSmooth     { 0.0f };
    int prevModeInt { -1 };

    // Feedback tone shaping filters
    BiquadFilter lowCutL, lowCutR;
    BiquadFilter highCutL, highCutR;
    OnePoleLpf   tapeRollL, tapeRollR;
    float        cachedLowCutHz  { -1.0f };
    float        cachedHighCutHz { -1.0f };

    // Modulation LFO phases (wow + flutter)
    float lfoPhaseL    { 0.0f };
    float lfoPhaseR    { 0.25f };
    float flutterPhase { 0.0f };

    float tailEnergy             { 0.0f };
    int   silentTailSamples      { 0 };
    int   sleepThresholdSamples  { 24000 }; // 500 ms below -90 dBFS -> Trails Auto-Sleep (0% CPU!)
    bool  trailsAutoSleeping     { false };
    bool  clearedOnHardBypass    { false };
    bool  secondarySlot          { false };
    bool  currentlyActive        { false };

    // Independent Clean-DI Ducking Envelope Follower (5 ms attack, adjustable 50..400 ms release)
    float duckEnv         { 0.0f };
    float duckAttackCoeff { 0.99f };
};

} // namespace worship
