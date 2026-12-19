#include "DSP/ParallelCompressor.h"
#include <algorithm>
#include <cmath>

namespace worship
{

void ParallelCompressor::prepare(double sampleRate, int /*maxBlockSize*/) noexcept
{
    fs = std::max(8000.0, sampleRate);

    bypass.prepare(fs, 0.010);
    bypass.reset(false);

    sustainSmooth.reset(fs, 0.015);
    blendSmooth.reset(fs, 0.015);
    levelSmooth.reset(fs, 0.015);
    toneSmooth.reset(fs, 0.020);

    // Musical optical-inspired RMS window (~18 ms) and smooth release (~140 ms)
    rmsCoeff     = static_cast<float>(std::exp(-1.0 / (0.018 * fs)));
    releaseCoeff = static_cast<float>(std::exp(-1.0 / (0.140 * fs)));

    cachedToneDb = -999.0f;
    updateTiltFilterIfNeeded(0.0f);
    reset();
}

void ParallelCompressor::reset() noexcept
{
    peakEnv      = 0.0f;
    rmsEnvSq     = 0.0f;
    smoothedGrDb = 0.0f;
    tiltLowShelf.reset();
    tiltHighShelf.reset();
}

void ParallelCompressor::updateTiltFilterIfNeeded(float toneDb) noexcept
{
    const float clamped = std::clamp(toneDb, -6.0f, 6.0f);
    if (std::abs(clamped - cachedToneDb) > 0.08f)
    {
        // Classic gentle studio tilt: +tone boosts highs (+dB) and trims lows (-0.65*dB)
        tiltLowShelf.setLowShelf(fs, 420.0, static_cast<double>(-clamped * 0.65f), 0.7071);
        tiltHighShelf.setHighShelf(fs, 1800.0, static_cast<double>(clamped), 0.7071);
        cachedToneDb = clamped;
    }
}

void ParallelCompressor::process(float* monoSamples, int numSamples, RigState& state) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const bool enabled = state.compEnabled.load(std::memory_order_relaxed);
    bypass.setEngaged(enabled);

    if (bypass.isFullyBypassed())
    {
        currentlyActive = false;
        state.compReductionDb.store(0.0f, std::memory_order_relaxed);
        return;
    }
    currentlyActive = true;

    const float sustain = std::clamp(state.compSustain.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float attMs   = std::clamp(state.compAttackMs.load(std::memory_order_relaxed), 1.0f, 60.0f);
    const float toneDb  = std::clamp(state.compToneDb.load(std::memory_order_relaxed), -6.0f, 6.0f);
    const float blend   = std::clamp(state.compBlend.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float levelDb = std::clamp(state.compLevelDb.load(std::memory_order_relaxed), -12.0f, 18.0f);

    sustainSmooth.setTargetValue(sustain);
    blendSmooth.setTargetValue(blend);
    levelSmooth.setTargetValue(juce::Decibels::decibelsToGain(levelDb));
    toneSmooth.setTargetValue(toneDb);
    updateTiltFilterIfNeeded(toneSmooth.skip(numSamples));

    const float attackCoeff = static_cast<float>(std::exp(-1.0 / ((attMs * 0.001) * fs)));
    constexpr float kKneeDb = 6.0f;
    constexpr float kHalfKnee = kKneeDb * 0.5f;

    float worstGrDb = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float dry = monoSamples[i];
        const float sus = sustainSmooth.getNextValue();
        const float bld = blendSmooth.getNextValue();
        const float lvl = levelSmooth.getNextValue();
        const float wetGate = bypass.getNextWetGain();

        // Map Sustain [0..1] smoothly: Threshold -12 dB -> -38 dB, Ratio 2:1 -> 8:1, Auto-Makeup 0 -> +10 dB
        const float threshDb = -12.0f - sus * 26.0f;
        const float ratio    = 2.0f + sus * 6.0f;
        const float autoMkDb = sus * 9.5f;
        const float autoMkG  = juce::Decibels::decibelsToGain(autoMkDb);

        // Hybrid Peak + RMS sidechain detector (optical warmth + VCA transient catch)
        const float absIn = std::abs(dry);
        const float pkCoeff = (absIn > peakEnv) ? attackCoeff : releaseCoeff;
        peakEnv = absIn + pkCoeff * (peakEnv - absIn);

        rmsEnvSq = (dry * dry) + rmsCoeff * (rmsEnvSq - (dry * dry));
        const float rmsIn = std::sqrt(std::max(0.0f, rmsEnvSq));

        const float detectorLin = std::max(1.0e-5f, 0.55f * peakEnv + 0.45f * rmsIn);
        const float detectorDb  = 20.0f * std::log10(detectorLin);

        // Soft-knee gain computer
        float grDb = 0.0f;
        const float overDb = detectorDb - threshDb;
        if (overDb > kHalfKnee)
        {
            grDb = overDb * (1.0f / ratio - 1.0f);
        }
        else if (overDb > -kHalfKnee)
        {
            const float x = overDb + kHalfKnee;
            grDb = (1.0f / ratio - 1.0f) * (x * x) / (2.0f * kKneeDb);
        }
        grDb = std::clamp(grDb, -24.0f, 0.0f);

        // Smooth optical GR release to avoid pumping artifacts
        const float grSmoothCoeff = (grDb < smoothedGrDb) ? attackCoeff : releaseCoeff;
        smoothedGrDb = grDb + grSmoothCoeff * (smoothedGrDb - grDb);
        worstGrDb = std::min(worstGrDb, smoothedGrDb);

        const float compGain = juce::Decibels::decibelsToGain(smoothedGrDb) * autoMkG;
        float wet = dry * compGain;

        // Post-compression chime/warmth Tilt EQ
        wet = tiltHighShelf.processSample(tiltLowShelf.processSample(wet));

        // Parallel blend (Dry keeps crisp pick attack while Wet adds singing sustain!)
        const float blended = (dry * (1.0f - bld) + wet * bld) * lvl;
        monoSamples[i] = dry + wetGate * (blended - dry);
    }

    peakEnv      = flushDenormal(peakEnv);
    rmsEnvSq     = flushDenormal(rmsEnvSq);
    smoothedGrDb = flushDenormal(smoothedGrDb);
    state.compReductionDb.store(std::clamp(worstGrDb, -18.0f, 0.0f), std::memory_order_relaxed);
}

} // namespace worship
