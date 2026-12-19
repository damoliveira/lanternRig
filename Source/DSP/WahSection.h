#pragma once

#include <JuceHeader.h>
#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Phase 8C — Stage 2B: Musical Wah-Wah & Auto-Wah Envelope Filter (Pre-Drive).
 *
 * - Built on zero-delay-feedback juce::dsp::StateVariableTPTFilter<float> (resonant
 *   Bandpass blended with warm Lowpass vocal body for authentic inductor wah tone).
 * - 2 Operating Modes:
 *   1. Auto-Wah: dynamic envelope follower keyed directly from the clean PRE-COMPRESSOR
 *      signal tap so funk accents and double-stops snap open even under heavy compression.
 *      Supports Up (funk quack) and Down (synth/vocal) sweep directions.
 *   2. Manual Wah: continuous heel-to-toe sweep (320 Hz .. 2.2+ kHz) driven by UI, mouse
 *      scroll, MIDI CC, or Boss Assign EXP_PEDAL, with optional Fractal/Helix-style
 *      Auto-Engage (>5% auto-engages clicklessly; <4% for 400 ms auto-bypasses).
 * - 3 Inductor/Envelope Voices: Cry Classic | Vox Vocal | Funk Envelope.
 * - Parallel Mix / Blend keeps funk rhythm chords tight and punchy.
 *
 * Strictly zero-allocation and lock-free inside process().
 */
class WahSection
{
public:
    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    /**
     * Processes mono audio in-place right after Pitch (POG/Whammy) and before 4x Drives.
     * cleanPreCompRect: optional pre-Compressor rectified clean DI sidechain buffer.
     */
    void process(float* monoSamples,
                 const float* cleanPreCompRect,
                 int numSamples,
                 RigState& state) noexcept;

    bool isCurrentlyActive() const noexcept { return currentlyActive; }
    void markSleeping(RigState& state) noexcept
    {
        currentlyActive = false;
        state.wahAutoEngagedLive.store(false, std::memory_order_relaxed);
    }

private:
    double fs { 48000.0 };

    // Zero-delay-feedback TPT State Variable Filters (resonant bandpass + warm vocal body LP)
    juce::dsp::StateVariableTPTFilter<float> bpFilter;
    juce::dsp::StateVariableTPTFilter<float> lpBodyFilter;

    // Clickless bypass + smoothers
    BypassCrossfade bypass;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cutoffSmooth { 850.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         qSmooth      { 3.5f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         mixSmooth    { 0.85f };

    // Auto-Wah envelope detector state
    float envFast   { 0.0f };
    float envSlow   { 0.0f };
    float atkCoeff  { 0.99f };
    float relCoeff  { 0.999f };
    int   cachedVoice { -1 };

    // Manual Wah Auto-Engage state (>5% on, <4% held 400 ms off)
    bool  autoEngageActive  { false };
    bool  wasAutoEngageMode { false };
    bool  currentlyActive   { false };
    int   heelHoldSamples   { 0 };
    int   heelBypassThresh  { 19200 }; // 400 ms @ 48 kHz
};

} // namespace worship
