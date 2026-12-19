#include "DSP/WahSection.h"
#include <algorithm>
#include <cmath>

namespace worship
{

void WahSection::prepare(double sampleRate, int maxBlockSize)
{
    fs = std::max(8000.0, sampleRate);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate       = fs;
    spec.maximumBlockSize = static_cast<juce::uint32>(std::max(64, maxBlockSize));
    spec.numChannels      = 1;

    bpFilter.prepare(spec);
    bpFilter.setType(juce::dsp::StateVariableTPTFilterType::bandpass);
    bpFilter.setCutoffFrequency(850.0f);
    bpFilter.setResonance(3.5f);

    lpBodyFilter.prepare(spec);
    lpBodyFilter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
    lpBodyFilter.setCutoffFrequency(850.0f);
    lpBodyFilter.setResonance(1.1f);

    bypass.prepare(fs, 0.010);

    cutoffSmooth.reset(fs, 0.004); // Snappy 4 ms sweep response, zero zipper noise
    cutoffSmooth.setCurrentAndTargetValue(850.0f);

    qSmooth.reset(fs, 0.012);
    qSmooth.setCurrentAndTargetValue(3.5f);

    mixSmooth.reset(fs, 0.012);
    mixSmooth.setCurrentAndTargetValue(0.85f);

    heelBypassThresh = std::max(1, static_cast<int>(std::round(0.400 * fs)));
    cachedVoice = -1;

    reset();
}

void WahSection::reset() noexcept
{
    bpFilter.reset();
    lpBodyFilter.reset();
    envFast = 0.0f;
    envSlow = 0.0f;
    heelHoldSamples = 0;
}

void WahSection::process(float* monoSamples,
                         const float* cleanPreCompRect,
                         int numSamples,
                         RigState& state) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const bool  manualOn   = state.wahEnabled.load(std::memory_order_relaxed);
    const auto  mode       = static_cast<WahMode>(std::clamp(state.wahMode.load(std::memory_order_relaxed), 0, 1));
    const int   voiceInt   = std::clamp(state.wahVoice.load(std::memory_order_relaxed), 0, 2);
    const auto  voice      = static_cast<WahVoice>(voiceInt);
    const bool  dirDown    = state.wahDirectionDown.load(std::memory_order_relaxed);
    const float pos        = std::clamp(state.wahPosition.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float sens       = std::clamp(state.wahSensitivity.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float resNorm    = std::clamp(state.wahResonance.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float rangeNorm  = std::clamp(state.wahRange.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float mixNorm    = std::clamp(state.wahMix.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const bool  autoEngage = state.wahAutoEngage.load(std::memory_order_relaxed);

    // Fractal / Helix-style Auto-Engage in Manual Wah mode
    bool effectiveEngaged = manualOn;
    const bool inAutoEngageMode = (mode == WahMode::ManualWah && autoEngage);
    if (inAutoEngageMode)
    {
        if (!wasAutoEngageMode)
        {
            // Entering Manual+Auto-Engage (e.g. preset load): obey current treadle position immediately!
            autoEngageActive = (pos > 0.05f);
            heelHoldSamples  = autoEngageActive ? 0 : heelBypassThresh;
        }
        else if (pos > 0.05f)
        {
            autoEngageActive = true;
            heelHoldSamples  = 0;
        }
        else if (pos < 0.04f)
        {
            heelHoldSamples += numSamples;
            if (heelHoldSamples >= heelBypassThresh)
            {
                autoEngageActive = false;
                heelHoldSamples  = heelBypassThresh;
            }
        }
        effectiveEngaged = autoEngageActive;
    }
    else
    {
        autoEngageActive = manualOn;
        heelHoldSamples  = 0;
    }
    wasAutoEngageMode = inAutoEngageMode;

    state.wahAutoEngagedLive.store(effectiveEngaged, std::memory_order_relaxed);

    // Update Auto-Wah ballistics when voice changes (zero allocations)
    if (voiceInt != cachedVoice)
    {
        cachedVoice = voiceInt;
        const double atkSec = (voice == WahVoice::FunkEnvelope) ? 0.0035
                            : (voice == WahVoice::VoxVocal)     ? 0.0095
                                                                : 0.0060;
        const double relSec = (voice == WahVoice::FunkEnvelope) ? 0.105
                            : (voice == WahVoice::VoxVocal)     ? 0.195
                                                                : 0.145;
        atkCoeff = static_cast<float>(std::exp(-1.0 / (atkSec * fs)));
        relCoeff = static_cast<float>(std::exp(-1.0 / (relSec * fs)));
    }

    bypass.setEngaged(effectiveEngaged);
    if (bypass.isFullyBypassed())
    {
        currentlyActive = false;
        state.wahSweepNorm.store((mode == WahMode::ManualWah) ? pos : 0.0f, std::memory_order_relaxed);
        return;
    }
    currentlyActive = true;

    // Voice-tuned heel/toe sweep frequencies, vocal Q range, and inductor LP body blend
    float minHz = 340.0f;
    float maxHz = 2050.0f;
    float qMin  = 1.8f;
    float qMax  = 7.2f;
    float bodyMix = 0.22f;

    if (voice == WahVoice::VoxVocal)
    {
        minHz   = 380.0f;
        maxHz   = 2300.0f;
        qMin    = 1.5f;
        qMax    = 5.8f;
        bodyMix = 0.28f;
    }
    else if (voice == WahVoice::FunkEnvelope)
    {
        minHz   = 265.0f;
        maxHz   = 2750.0f;
        qMin    = 2.2f;
        qMax    = 9.2f;
        bodyMix = 0.14f;
    }

    // Range knob scales the upper sweep ceiling smoothly (dark 0.52x .. bright 1.30x)
    const float rangeScale = 0.52f + rangeNorm * 0.78f;
    const float effMaxHz   = std::clamp(maxHz * rangeScale, minHz + 250.0f, static_cast<float>(fs * 0.36));
    const float freqRatio  = effMaxHz / minHz;

    const float targetQ = qMin + resNorm * (qMax - qMin);
    qSmooth.setTargetValue(targetQ);
    mixSmooth.setTargetValue(mixNorm);

    // Sensitivity maps exponentially so low-output single-coils and hot humbuckers both snap cleanly
    const float envDrive = 2.0f * std::pow(18.0f, sens);
    constexpr float kNoiseFloor = 0.0022f; // ~ -53 dBFS quiet floor

    float lastSweepNorm = (mode == WahMode::ManualWah) ? pos : 0.0f;

    // Control-rate SVF coefficient update (every 8 samples = 0.167 ms @ 48 kHz:
    // 100% audibly identical, eliminates 87.5% of std::pow() + std::tan() trig calls!)
    const float logFreqRatio = std::log(std::max(1.001f, freqRatio));
    float curFc = cutoffSmooth.getCurrentValue();
    float curQ  = qSmooth.getCurrentValue();

    for (int i = 0; i < numSamples; ++i)
    {
        const float dry = monoSamples[i];

        float sweep = pos;
        if (mode == WahMode::AutoWah)
        {
            const float detIn = (cleanPreCompRect != nullptr) ? cleanPreCompRect[i] : std::abs(dry);
            const float above = std::max(0.0f, detIn - kNoiseFloor);
            const float c = (above > envFast) ? atkCoeff : relCoeff;
            envFast = above + c * (envFast - above);

            // Soft compressive mapping: ghost notes stay warm, accented hits open the filter wide
            const float scaled = envFast * envDrive;
            const float envNorm = scaled / (1.0f + scaled);
            sweep = dirDown ? (1.0f - envNorm) : envNorm;
            lastSweepNorm = sweep;
        }
        else
        {
            // Keep Auto-Wah detector gently decaying so switching modes mid-song is seamless
            envFast *= relCoeff;
        }

        const float mix = mixSmooth.getNextValue();
        if ((i & 7) == 0)
        {
            const float targetHz = minHz * std::exp(logFreqRatio * std::clamp(sweep, 0.0f, 1.0f));
            cutoffSmooth.setTargetValue(targetHz);
            const int stepN = std::min(8, numSamples - i);
            curFc = cutoffSmooth.skip(stepN);
            curQ  = qSmooth.skip(stepN);
            bpFilter.setCutoffFrequency(curFc);
            bpFilter.setResonance(curQ);
            lpBodyFilter.setCutoffFrequency(curFc * 0.92f);
        }

        // Resonant bandpass + warm inductor body lowpass + mild level-compensated presence
        const float bpOut   = bpFilter.processSample(0, dry);
        const float lpOut   = lpBodyFilter.processSample(0, dry);
        const float qMakeup = 1.15f + 0.10f * std::min(curQ, 8.0f);
        // Subtle analog inductor saturation for thick funk quack without digital harshness
        const float wahRaw  = bpOut * qMakeup * (1.0f - bodyMix) + lpOut * (bodyMix * 1.15f);
        const float wahTone = fastTanh(wahRaw * 0.85f) * (1.0f / 0.85f);

        const float blended = dry + mix * (wahTone - dry);
        const float wetGate = bypass.getNextWetGain();
        monoSamples[i] = dry + wetGate * (blended - dry);
    }

    envFast = flushDenormal(envFast);
    envSlow = flushDenormal(envSlow);
    state.wahSweepNorm.store(std::clamp(lastSweepNorm, 0.0f, 1.0f), std::memory_order_relaxed);
}

} // namespace worship
