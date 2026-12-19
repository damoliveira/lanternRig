#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <vector>

#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Stage 5: Pro Dual Cabinet IR Mixer + Built-In 2x12 Alnico Blue Fallback + Post-Cab Shaping.
 *
 * - Two simultaneous non-blocking juce::dsp::Convolution engines (Slot A & Slot B).
 * - If only Slot A (or only B) is loaded, runs single IR cleanly with zero wasted CPU on the empty slot.
 * - If both slots are empty (and Cab ON), uses the musically voiced Built-In 2x12 Alnico Blue fallback.
 * - If both A & B are loaded: equal-power Blend (A <-> B), Phase Invert (Ø) on IR B,
 *   Micro-Align fractional Delay (0.0..5.0 ms) on IR B, and Mono Blend OR Stereo Spread (A=L, B=R)!
 * - Post-Cab stereo Low-Cut (20-250 Hz) & High-Cut (3-18 kHz) Butterworth filters.
 *
 * Strictly zero-allocation and lock-free inside processStereo().
 */
class CabSection
{
public:
    CabSection();

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    /** Real-time Mono-In -> Stereo-Out processing (combined Dual-IR mode when Cab B isn't a separate node). */
    void processStereo(const float* monoIn, float* outL, float* outR, int numSamples, RigState& state) noexcept;

    /** Phase 10 Independent Dual-Amp Cab nodes: process Slot A (on Path A) & Slot B (on Path B) separately! */
    void processMonoSlotA(float* monoSamples, int numSamples, RigState& state) noexcept;
    void processMonoSlotB(float* monoSamples, int numSamples, RigState& state) noexcept;

    void markSleeping() noexcept { currentlyActive = false; cabARunningNow = false; cabBRunningNow = false; }

    /** Non-blocking background IR loads via juce::dsp::Convolution. */
    void loadIrFile(const juce::File& wavFile);   // Slot A
    void loadIrFileB(const juce::File& wavFile);  // Slot B

    void selectBuiltInCab(); // Clears Slot A (and reverts to Built-In if B is also empty)
    void clearIrB();         // Clears Slot B
    void setFullIrLengthMode(bool fullLength);
    bool isFullIrLengthMode() const noexcept { return fullIrLengthFlag.load(std::memory_order_relaxed); }

    juce::String getIrStatusText() const;
    juce::String getIrAStatusText() const;
    juce::String getIrBStatusText() const;
    juce::File   getCurrentIrFile() const;
    juce::File   getCurrentIrFileB() const;
    bool         hasCustomIrLoaded() const noexcept  { return irALoadedFlag.load(std::memory_order_relaxed); }
    bool         hasCustomIrBLoaded() const noexcept { return irBLoadedFlag.load(std::memory_order_relaxed); }
    bool         isCurrentlyActive() const noexcept  { return currentlyActive || cabARunningNow || cabBRunningNow; }

private:
    void configureBuiltInAlnicoCab() noexcept;
    void loadTrimmedIrIntoConvolver(juce::dsp::Convolution& conv, const juce::File& wavFile);
    void updateSameIrFlag() noexcept;
    void updatePostFiltersIfNeeded(const RigState& state) noexcept;
    void processBuiltInCab(float* samples, int numSamples) noexcept;
    void processBuiltInCabB(float* samples, int numSamples) noexcept;

    double fs { 48000.0 };
    int    maxBlock { 4096 };

    // Dual zero-latency partitioned convolution engines (async background IR swap)
    juce::dsp::Convolution convolutionA;
    juce::dsp::Convolution convolutionB;
    std::atomic<bool>      irALoadedFlag    { false };
    std::atomic<bool>      irBLoadedFlag    { false };
    std::atomic<bool>      sameIrLoadedFlag { false };
    std::atomic<bool>      fullIrLengthFlag { false };

    // Fractional 0..5 ms micro-align delay line on IR B (Lagrange 3rd-order)
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> irBAlignDelay { 512 };

    mutable juce::CriticalSection uiMetaLock;
    juce::File                    currentIrFileA;
    juce::File                    currentIrFileB;
    juce::String                  irAStatusText { "Built-In 2x12" };
    juce::String                  irBStatusText { "Empty" };

    // Pre-allocated scratch buffers (ZERO allocation in processStereo)
    std::vector<float> bufA;
    std::vector<float> bufB;
    std::vector<float> builtInBuf;

    // Built-in 2x12 Alnico Blue speaker EQ curve (Path A) + warm 2x12 Greenback/Alnico curve (independent Path B)
    BiquadFilter alnicoHpf;
    BiquadFilter alnicoThumpPeak;
    BiquadFilter alnicoBoxDip;
    BiquadFilter alnicoChimePeak;
    BiquadFilter alnicoFizzNotch;
    BiquadFilter alnicoLpf1;
    BiquadFilter alnicoLpf2;

    BiquadFilter cabBHpf;
    BiquadFilter cabBThumpPeak;
    BiquadFilter cabBBoxDip;
    BiquadFilter cabBChimePeak;
    BiquadFilter cabBFizzNotch;
    BiquadFilter cabBLpf1;
    BiquadFilter cabBLpf2;

    // Stereo Post-cab mix-ready Low-Cut (20-250 Hz) & High-Cut (3-18 kHz)
    BiquadFilter postLowCutL, postLowCutR;
    BiquadFilter postHighCutL, postHighCutR;
    float        cachedLowCutHz  { -1.0f };
    float        cachedHighCutHz { -1.0f };

    // Smoothers & clickless crossfaders
    BypassCrossfade cabBypass;
    BypassCrossfade cabBBypass;
    BypassCrossfade anyCustomIrMix; // 0 = Built-In 2x12 Alnico, 1 = Custom IR (A, B, or A+B)
    BypassCrossfade customIrBMix;   // 0 = Built-In 2x12 B, 1 = Custom IR B (for independent Cab B node)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         blendSmooth   { 0.50f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         alignSmooth   { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         phaseBSmooth  { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         spreadSmooth  { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cabOutGain    { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cabBOutGain   { 1.0f };
    bool currentlyActive { false };
    bool cabARunningNow  { false };
    bool cabBRunningNow  { false };
};

} // namespace worship
