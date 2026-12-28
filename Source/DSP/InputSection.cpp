#include "DSP/InputSection.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
constexpr float kClipThresholdLinear = 0.96605088f; // -0.3 dBFS
constexpr float kGateFloorLinear     = 1.0e-4f;     // -80 dB
constexpr float kGateHysteresisDb    = 3.5f;
}

void InputSection::prepare(double sampleRate, int /*maxBlockSize*/) noexcept
{
    fs = std::max(8000.0, sampleRate);

    inputGainSmoothed.reset(fs, 0.015);
    globalGain.reset(fs,0.015);
    firstInputBlock=true;
    inputGainSmoothed.setCurrentAndTargetValue(1.0f);

    // 10 Hz DC blocker coefficient
    dcCoeff = static_cast<float>(std::exp(-2.0 * juce::MathConstants<double>::pi * 10.0 / fs));

    // 2nd-order Butterworth 80 Hz High-Pass Filter (Q = 1 / sqrt(2))
    const double w0    = 2.0 * juce::MathConstants<double>::pi * 80.0 / fs;
    const double cosW0 = std::cos(w0);
    const double sinW0 = std::sin(w0);
    const double alpha = sinW0 / std::sqrt(2.0);
    const double a0    = 1.0 + alpha;

    hpfB0 = static_cast<float>(((1.0 + cosW0) * 0.5) / a0);
    hpfB1 = static_cast<float>((-(1.0 + cosW0)) / a0);
    hpfB2 = static_cast<float>(((1.0 + cosW0) * 0.5) / a0);
    hpfA1 = static_cast<float>((-2.0 * cosW0) / a0);
    hpfA2 = static_cast<float>((1.0 - alpha) / a0);

    hpfBypass.prepare(fs, 0.006);
    gateBypass.prepare(fs, 0.006);

    // Detector ballistics: 0.3 ms attack, 30 ms decay; gate re-open ramp: 1.2 ms
    envAttackCoeff = static_cast<float>(std::exp(-1.0 / (0.0003 * fs)));
    envDecayCoeff  = static_cast<float>(std::exp(-1.0 / (0.030  * fs)));
    gateOpenCoeff  = static_cast<float>(std::exp(-1.0 / (0.0012 * fs)));

    // Clean-DI Ducking sidechain envelope: 5 ms attack, 220 ms musical release
    duckAttackCoeff  = static_cast<float>(std::exp(-1.0 / (0.005 * fs)));
    duckReleaseCoeff = static_cast<float>(std::exp(-1.0 / (0.220 * fs)));

    reset();
}

void InputSection::reset() noexcept
{
    inputMeter.reset();
    dcX1 = dcY1 = 0.0f;
    hpfZ1 = hpfZ2 = 0.0f;

    gateState     = GateState::Closed;
    envLevel      = 0.0f;
    gateGain      = 1.0f;
    holdRemaining = 0;
    duckEnv       = 0.0f;
}

void InputSection::processInputConditioning(float* monoSamples,
                                            int numSamples,
                                            RigState& state,
                                            ChromaticTuner* tuner,
                                            float* cleanSidechainEnvOut) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    // 1. Read atomic parameters once per block
    const float gainDb = std::clamp(state.inputGainDb.load(std::memory_order_relaxed), -12.0f, 24.0f);
    inputGainSmoothed.setTargetValue(juce::Decibels::decibelsToGain(gainDb));

    const bool hpfOn = !state.namReferenceActive.load() && state.hpf80Enabled.load(std::memory_order_relaxed);
    hpfBypass.setEngaged(hpfOn);

    // 2. Apply Input Gain Trim & inspect for input clipping
    const float gain=juce::Decibels::decibelsToGain(state.globalInputDb.load(std::memory_order_relaxed));
    if(firstInputBlock) globalGain.setCurrentAndTargetValue(gain);
    else globalGain.setTargetValue(gain);
    firstInputBlock=false;
    float rawPeak=0, trimmedPeak=0;
    bool clippedThisBlock = false;
    for (int i = 0; i < numSamples; ++i)
    {
        const float g = inputGainSmoothed.getNextValue();
        rawPeak=std::max(rawPeak,std::abs(monoSamples[i]));
        const float trimmed=monoSamples[i]*globalGain.getNextValue();
        trimmedPeak=std::max(trimmedPeak,std::abs(trimmed));
        const float s = trimmed * g;
        monoSamples[i] = s;
        if (std::abs(s) >= kClipThresholdLinear)
            clippedThisBlock = true;
    }

    // One audio writer, one UI reader which clears the peak at each refresh.
    auto publish=[](std::atomic<float>& meter,float peak)
    {
        if(peak>meter.load(std::memory_order_relaxed)) meter.store(peak,std::memory_order_relaxed);
    };
    publish(state.rawInputPeak,rawPeak);
    publish(state.trimmedInputPeak,trimmedPeak);
    // Update Input Peak/RMS telemetry right after Input Gain Trim
    inputMeter.update(monoSamples, numSamples, fs);
    state.inputPeakLinear.store(inputMeter.peak, std::memory_order_relaxed);
    state.inputRmsLinear.store(inputMeter.rms, std::memory_order_relaxed);
    if (clippedThisBlock)
        state.inputClipped.store(true, std::memory_order_relaxed);

    // 3. Always-on DC Blocker -> tap clean DI into Chromatic Tuner when active
    for (int i = 0; i < numSamples; ++i)
    {
        const float in = monoSamples[i];
        const float dcOut = in - dcX1 + dcCoeff * dcY1;
        dcX1 = in;
        dcY1 = flushDenormal(dcOut);
        monoSamples[i] = dcOut;
    }

    const bool tunerOn = state.tunerEnabled.load(std::memory_order_relaxed);
    if (tuner != nullptr && tunerOn)
        tuner->pushSamplesFromAudioThread(monoSamples, numSamples);

    // 4. Switchable 80 Hz HPF -> Clean-DI Sidechain Rectified Tap (post-HPF, pre-gate & pre-comp!)
    for (int i = 0; i < numSamples; ++i)
    {
        const float dcOut = monoSamples[i];

        const float hpfOut = hpfB0 * dcOut + hpfZ1;
        hpfZ1 = flushDenormal(hpfB1 * dcOut - hpfA1 * hpfOut + hpfZ2);
        hpfZ2 = flushDenormal(hpfB2 * dcOut - hpfA2 * hpfOut);

        const float hpfWet  = hpfBypass.getNextWetGain();
        const float cleanDi = dcOut + hpfWet * (hpfOut - dcOut);
        monoSamples[i] = cleanDi;

        if (cleanSidechainEnvOut != nullptr)
            cleanSidechainEnvOut[i] = std::abs(cleanDi);
    }
}

void InputSection::processNoiseGate(float* monoSamples,
                                    const float* cleanSidechainRect,
                                    int numSamples,
                                    RigState& state) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const bool gateOn = state.gateEnabled.load(std::memory_order_relaxed);
    gateBypass.setEngaged(gateOn);

    if (gateBypass.isFullyBypassed())
    {
        state.gateReductionDb.store(0.0f, std::memory_order_relaxed);
        return;
    }

    const float threshDb  = std::clamp(state.gateThresholdDb.load(std::memory_order_relaxed), -80.0f, -10.0f);
    const float holdMs    = std::clamp(state.gateHoldMs.load(std::memory_order_relaxed), 0.0f, 500.0f);
    const float releaseMs = std::clamp(state.gateReleaseMs.load(std::memory_order_relaxed), 10.0f, 1000.0f);

    const float openThreshLinear  = juce::Decibels::decibelsToGain(threshDb);
    const float closeThreshLinear = juce::Decibels::decibelsToGain(threshDb - kGateHysteresisDb);
    const int   holdSamples       = static_cast<int>(std::round((holdMs * 0.001) * fs));
    const float gateReleaseCoeff  = static_cast<float>(std::exp(-1.0 / ((releaseMs * 0.001) * fs)));

    float minEffectiveGateGain = 1.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float rect = (cleanSidechainRect != nullptr) ? cleanSidechainRect[i] : std::abs(monoSamples[i]);

        const float detCoeff = (rect > envLevel) ? envAttackCoeff : envDecayCoeff;
        envLevel = flushDenormal(rect + detCoeff * (envLevel - rect));

        if (envLevel >= openThreshLinear)
        {
            gateState = GateState::Open;
            holdRemaining = holdSamples;
        }
        else if (gateState == GateState::Open && envLevel < closeThreshLinear)
        {
            if (holdRemaining > 0)
                gateState = GateState::Hold;
            else
                gateState = GateState::Closed;
        }
        else if (gateState == GateState::Hold)
        {
            if (holdRemaining > 0)
                --holdRemaining;
            else
                gateState = GateState::Closed;
        }

        const float targetGateGain = (gateState == GateState::Closed) ? kGateFloorLinear : 1.0f;
        const float smoothCoeff = (targetGateGain > gateGain) ? gateOpenCoeff : gateReleaseCoeff;
        gateGain = targetGateGain + smoothCoeff * (gateGain - targetGateGain);

        const float gateWet = gateBypass.getNextWetGain();
        const float effectiveGain = 1.0f + gateWet * (gateGain - 1.0f);

        if (effectiveGain < minEffectiveGateGain)
            minEffectiveGateGain = effectiveGain;

        monoSamples[i] *= effectiveGain;
    }

    const float grDb = (minEffectiveGateGain >= 0.9999f)
        ? 0.0f
        : juce::Decibels::gainToDecibels(minEffectiveGateGain, -80.0f);
    state.gateReductionDb.store(grDb, std::memory_order_relaxed);
}

void InputSection::process(float* monoSamples,
                           int numSamples,
                           RigState& state,
                           ChromaticTuner* tuner,
                           float* cleanSidechainEnvOut) noexcept
{
    processInputConditioning(monoSamples, numSamples, state, tuner, cleanSidechainEnvOut);
    processNoiseGate(monoSamples, cleanSidechainEnvOut, numSamples, state);
}

} // namespace worship
