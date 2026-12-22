#pragma once

#include <JuceHeader.h>
#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Stage 6A-0: True-Stereo Worship Modulation (Post-Cab / Pre-Delay).
 *
 * 4 Distinct Modes:
 *  1. Stereo Chorus (Boss CE-2 / Dimension inspired): quadrature-modulated Lagrange3rd
 *     fractional delay lines (4-14 ms) + warm BBD-style high-end roll-off (~7 kHz).
 *  2. Harmonic Tremolo (Strymon Flint / Brownface inspired): phase-coherent Linkwitz-Riley
 *     ~800 Hz crossover modulating Low and High bands 180° out of phase with subtle stereo swirl.
 *  3. Optical Tremolo: smooth asymmetric photo-cell sine amplitude modulation with stereo bias.
 *  4. MicroPitch Detune (Eventide H3000 style): dual overlapping Hann-windowed fractional
 *     delay lines (40 ms window, zero FFT smearing), L detuned DOWN (-cents) & R detuned UP (+cents)
 *     with asymmetric stereo micro-delay spread (4-25 ms) and parallel zero-latency Dry.
 *
 * Supports Free Hz (0.15..8.0 Hz) OR BPM Sync (1/2, 1/4, 1/8, .1/8, 1/16).
 * Strictly zero-allocation and lock-free inside processStereo().
 */
class StereoModulation
{
public:
    explicit StereoModulation(bool isSecondarySlot = false) noexcept : secondarySlot(isSecondarySlot) {}

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void processStereo(float* left, float* right, int numSamples, RigState& state) noexcept;

    bool isCurrentlyActive() const noexcept { return currentlyActive; }
    void markSleeping() noexcept            { currentlyActive = false; }

private:
    void updateToneFilterIfNeeded(float toneN) noexcept;

    double fs { 48000.0 };

    // Pre-allocated Lagrange3rd stereo chorus delay lines (up to 30 ms)
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> chorusDelayL { 2048 };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> chorusDelayR { 2048 };

    // Pre-allocated Lagrange3rd Eventide H3000-style MicroPitch dual-tap delay lines (up to 120 ms)
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> microDelayL { 8192 };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> microDelayR { 8192 };

    // Phase-coherent 4th-order Linkwitz-Riley (2 cascaded 2nd-order Butterworth) ~800 Hz crossover for Harmonic Tremolo
    BiquadFilter lrLoL1, lrLoL2, lrLoR1, lrLoR2;
    BiquadFilter lrHiL1, lrHiL2, lrHiR1, lrHiR2;

    // Warm BBD / analog tone shaping LPF + MicroPitch wet sheen LPF (6..14 kHz)
    BiquadFilter toneLpfL, toneLpfR;
    BiquadFilter microToneLpfL, microToneLpfR;
    float        cachedToneN { -1.0f };

    // Smoothers & clickless bypass
    BypassCrossfade bypass;
    juce::SmoothedValue<float> detuneSync { 0.f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> rateSmooth   { 0.65f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> spreadSmooth { 11.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> depthSmooth  { 0.55f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> mixSmooth    { 0.50f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> chorusBlend  { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> harmBlend    { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> microBlend   { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> phaserBlend  { 0.0f };

    // 4-Stage Stereo Allpass Phaser (classic MXR Phase 90 / Small Stone vocal sweep)
    float apL[4] { 0.0f, 0.0f, 0.0f, 0.0f };
    float apR[4] { 0.0f, 0.0f, 0.0f, 0.0f };
    float phaserFbL { 0.0f };
    float phaserFbR { 0.0f };

    float lfoPhase  { 0.0f };
    float mpPhaseL  { 0.0f };
    float mpPhaseR  { 0.25f };
    int   prevModeInt { -1 };
    bool  secondarySlot   { false };
    bool  currentlyActive { false };
};

} // namespace worship
