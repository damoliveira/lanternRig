#pragma once

#include <JuceHeader.h>
#include <vector>

#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Stage 6A: Pure Pitch-Locked Stereo Delay Engine (ZERO Modulation, 8 Classic Models).
 *
 * - 100% pitch-locked: ZERO LFOs, ZERO vibrato, ZERO wow/flutter, ZERO pitch-slew!
 *   Every tempo/subdivision change uses a click-free 24 ms dual-tap crossfade.
 * - Full 17-entry Rhythmic Subdivision Matrix for BOTH Delay Line A and Delay Line B
 *   (FREE ms, 1/1, 1/2., 1/2, 1/2T, 1/4., 1/4, 1/4T, 1/8., 1/8, 1/8T, 2/3, 1/16., 1/16, 1/16T, 3/4, GOLDEN).
 * - 8 Classic Pitch-Locked Delay Models:
 *   0. Dual Stereo (DEFAULT: Line A = 1/8, Line B = 2/3, Spread 85%)
 *   1. Digital (Studio 2290 pristine transparent repeats)
 *   2. Analog BBD (BOSS DM-2 dark progressive roll-off + soft saturation, zero LFO)
 *   3. Tape Echo (EP-3 / RE-201 warm saturation + 120 Hz HPF + upper-mid warmth, zero wow/flutter)
 *   4. Multi-Head (Binson Echorec 4-head rhythmic drum echo)
 *   5. Ping-Pong (Wide stereo L <-> R cross-bounce)
 *   6. Ducking (Extra-responsive dynamic studio delay)
 *   7. Reverse (Pitch-locked dual-head crossfaded backward echo)
 * - Clean-DI dynamic ducking across ALL models + Trails ON/OFF with 0% CPU auto-sleep.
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

    /** Resolves a DelaySubdivision into seconds for a given BPM (or manualMs if FreeMs). */
    static float computeSubdivTimeSec(DelaySubdivision subdiv, float bpm,
                                      float manualMs, float refTimeASec) noexcept;

private:
    void updateFiltersIfNeeded(float smoothLoHz, float smoothHiHz, DelayMode mode) noexcept;

    double fs { 48000.0 };
    int    maxDelaySamples { 242400 }; // 5.05 s @ 48 kHz (fits 1/1 @ 50 BPM cleanly!)

    // Pre-allocated Lagrange 3rd-order fractional stereo delay lines (5.05 s each)
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> delayLineL { 242400 };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> delayLineR { 242400 };

    // Pre-allocated circular reverse buffers for pitch-locked Reverse mode (ZERO RT allocs)
    std::vector<float> revBufL;
    std::vector<float> revBufR;
    int   revWritePos { 0 };
    int   revBufSize  { 0 };
    float revPhase    { 0.0f };

    // Click-free 24 ms pitch-locked dual-tap crossfade on tempo/subdiv/mode changes
    float curTapSamplesL  { 19459.0f };
    float curTapSamplesR  { 25946.0f };
    float oldTapSamplesL  { 19459.0f };
    float oldTapSamplesR  { 25946.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tapXfade { 1.0f };

    // Parameter smoothers (zero zipper noise)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         feedbackSmooth { 0.42f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         mixSmooth      { 0.30f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         modSmooth      { 0.28f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         spreadSmooth   { 0.85f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         duckAmtSmooth  { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> loCutSmooth    { 140.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> hiCutSmooth    { 5500.0f };

    // Quadrature stereo modulation LFO (0% MOD = 100% pitch-locked, >0% = musical chorus/tape life)
    float lfoPhase        { 0.0f };
    float flutterPhase    { 0.0f };

    // Trails-aware bypass smoothers (15 ms)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> inputSendSmooth  { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wetOutGateSmooth { 1.0f };

    // Feedback & circuit-voicing filters (zero modulation)
    BiquadFilter lowCutL, lowCutR;
    BiquadFilter highCutL, highCutR;
    OnePoleLpf   bbdDampL, bbdDampR;       // Analog BBD progressive dark damping (~2.8 kHz)
    BiquadFilter tapeHpfL, tapeHpfR;       // Tape Echo tight 120 Hz low-end roll-off
    BiquadFilter tapeWarmL, tapeWarmR;     // Tape Echo velvety upper-mid warmth (~1.2 kHz)
    OnePoleLpf   tapeRollL, tapeRollR;     // Tape Echo soft top roll-off (~4.2 kHz)

    float cachedLowCutHz  { -1.0f };
    float cachedHighCutHz { -1.0f };
    int   prevModeInt     { -1 };

    float tailEnergy             { 0.0f };
    int   silentTailSamples      { 0 };
    int   sleepThresholdSamples  { 24000 }; // 500 ms below -90 dBFS -> Trails Auto-Sleep (0% CPU!)
    bool  trailsAutoSleeping     { false };
    bool  clearedOnHardBypass    { false };
    bool  secondarySlot          { false };
    bool  currentlyActive        { false };

    // Clean-DI Dynamic Ducking Envelope Follower (5 ms attack, adjustable 50..400 ms release)
    float duckEnv         { 0.0f };
    float duckAttackCoeff { 0.99f };
};

} // namespace worship
