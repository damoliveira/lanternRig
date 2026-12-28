#pragma once

#include <JuceHeader.h>
#include "Audio/RigState.h"
#include "DSP/DspUtils.h"
#include "DSP/Tuner.h"

namespace worship
{

/**
 * Stage 1: Input Conditioning optimized for Teyun Q12 (16-bit / 48 kHz).
 * Chain: Input Gain Trim -> Peak/RMS Meter + Clip LED -> DC Blocker ->
 *        Switchable 80 Hz Butterworth HPF -> Clean-DI-Keyed Smart Noise Gate.
 *
 * Strictly zero-allocation and lock-free inside process().
 */
class InputSection
{
public:
    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    /**
     * Anchored Stage 1A: Input Gain Trim -> Peak/RMS Meter + Clip LED -> DC Blocker ->
     * Chromatic Tuner Tap -> 80 Hz Butterworth HPF -> Clean Pre-Gate/Pre-Comp Sidechain Tap.
     */
    void processInputConditioning(float* monoSamples,
                                  int numSamples,
                                  RigState& state,
                                  ChromaticTuner* tuner = nullptr,
                                  float* cleanSidechainEnvOut = nullptr) noexcept;

    /**
     * Free Modular Block: Clean-DI-Keyed Smart Noise Gate (can sit anywhere in SignalChainGraph).
     */
    void processNoiseGate(float* monoSamples,
                          const float* cleanSidechainRect,
                          int numSamples,
                          RigState& state) noexcept;

    void markGateSleeping(RigState& state) noexcept
    {
        state.gateReductionDb.store(0.0f, std::memory_order_relaxed);
    }

    /** Convenience combined call (Input Conditioning + Smart Noise Gate). */
    void process(float* monoSamples,
                 int numSamples,
                 RigState& state,
                 ChromaticTuner* tuner = nullptr,
                 float* cleanSidechainEnvOut = nullptr) noexcept;

private:
    enum class GateState
    {
        Closed,
        Open,
        Hold
    };

    double fs { 48000.0 };

    // Input gain trim
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> globalGain { 1.0f };
    bool firstInputBlock=true;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inputGainSmoothed { 1.0f };

    // Input peak/RMS meter
    MeterBallistics inputMeter;

    // 1st-order DC blocker (~10 Hz)
    float dcCoeff { 0.9987f };
    float dcX1    { 0.0f };
    float dcY1    { 0.0f };

    // 2nd-order Butterworth 80 Hz HPF (Direct-Form II Transposed)
    float hpfB0 { 1.0f }, hpfB1 { 0.0f }, hpfB2 { 0.0f };
    float hpfA1 { 0.0f }, hpfA2 { 0.0f };
    float hpfZ1 { 0.0f }, hpfZ2 { 0.0f };
    BypassCrossfade hpfBypass;

    // Smart Noise Gate (keyed directly from post-HPF clean DI)
    BypassCrossfade gateBypass;
    GateState gateState       { GateState::Closed };
    float     envLevel        { 0.0f };
    float     envAttackCoeff  { 0.0f };
    float     envDecayCoeff   { 0.0f };
    float     gateOpenCoeff   { 0.0f };
    float     gateGain        { 1.0f };
    int       holdRemaining   { 0 };

    // Clean-DI Sidechain Ducking Envelope (~5 ms attack, ~220 ms release — feeds Delay & Reverb Ducking)
    float     duckEnv         { 0.0f };
    float     duckAttackCoeff { 0.0f };
    float     duckReleaseCoeff{ 0.0f };
};

} // namespace worship
