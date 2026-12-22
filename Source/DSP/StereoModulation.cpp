#include "DSP/StereoModulation.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
}

void StereoModulation::prepare(double sampleRate, int maxBlockSize)
{
    fs = std::max(8000.0, sampleRate);

    const int maxChorusSmp = static_cast<int>(std::ceil(fs * 0.032));
    chorusDelayL.setMaximumDelayInSamples(maxChorusSmp);
    chorusDelayR.setMaximumDelayInSamples(maxChorusSmp);

    const int maxMicroSmp = static_cast<int>(std::ceil(fs * 0.120));
    microDelayL.setMaximumDelayInSamples(maxMicroSmp);
    microDelayR.setMaximumDelayInSamples(maxMicroSmp);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate       = fs;
    spec.maximumBlockSize = static_cast<juce::uint32>(std::max(64, maxBlockSize));
    spec.numChannels      = 1;
    chorusDelayL.prepare(spec);
    chorusDelayR.prepare(spec);
    microDelayL.prepare(spec);
    microDelayR.prepare(spec);

    // Phase-coherent Linkwitz-Riley 4th-order crossover @ 800 Hz (two cascaded Q=0.7071 Butterworth stages)
    constexpr double kXoverHz = 800.0;
    lrLoL1.setLowPass(fs, kXoverHz, 0.7071);
    lrLoL2.setLowPass(fs, kXoverHz, 0.7071);
    lrLoR1.setLowPass(fs, kXoverHz, 0.7071);
    lrLoR2.setLowPass(fs, kXoverHz, 0.7071);

    lrHiL1.setHighPass(fs, kXoverHz, 0.7071);
    lrHiL2.setHighPass(fs, kXoverHz, 0.7071);
    lrHiR1.setHighPass(fs, kXoverHz, 0.7071);
    lrHiR2.setHighPass(fs, kXoverHz, 0.7071);

    bypass.prepare(fs, 0.012);
    bypass.reset(false);

    detuneSync.reset(fs, 0.020);
    rateSmooth.reset(fs, 0.020);
    spreadSmooth.reset(fs, 0.025);
    depthSmooth.reset(fs, 0.015);
    mixSmooth.reset(fs, 0.015);
    chorusBlend.reset(fs, 0.025);
    harmBlend.reset(fs, 0.025);
    microBlend.reset(fs, 0.025);
    phaserBlend.reset(fs, 0.025);

    cachedToneN = -1.0f;
    prevModeInt = -1;
    updateToneFilterIfNeeded(0.60f);
    reset();
}

void StereoModulation::reset() noexcept
{
    chorusDelayL.reset();
    chorusDelayR.reset();
    microDelayL.reset();
    microDelayR.reset();
    lrLoL1.reset(); lrLoL2.reset(); lrLoR1.reset(); lrLoR2.reset();
    lrHiL1.reset(); lrHiL2.reset(); lrHiR1.reset(); lrHiR2.reset();
    toneLpfL.reset(); toneLpfR.reset();
    microToneLpfL.reset(); microToneLpfR.reset();
    for (int i = 0; i < 4; ++i) { apL[i] = 0.0f; apR[i] = 0.0f; }
    phaserFbL = 0.0f;
    phaserFbR = 0.0f;
    lfoPhase = 0.0f;
    mpPhaseL = 0.0f;
    mpPhaseR = 0.25f;
}

void StereoModulation::updateToneFilterIfNeeded(float toneN) noexcept
{
    const float t = std::clamp(toneN, 0.0f, 1.0f);
    if (std::abs(t - cachedToneN) > 0.01f)
    {
        // Tone 0 = warm BBD dark (~2.8 kHz), Tone 0.6 = classic CE-2 (~7.2 kHz), Tone 1.0 = crystal (16 kHz)
        const double hz = 2800.0 * std::pow(16000.0 / 2800.0, static_cast<double>(t));
        toneLpfL.setLowPass(fs, hz, 0.7071);
        toneLpfR.setLowPass(fs, hz, 0.7071);

        // MicroPitch wet sheen LPF: 6 kHz (warm studio) .. 14 kHz (glossy H3000 sparkle)
        const double mpHz = 6000.0 * std::pow(14000.0 / 6000.0, static_cast<double>(t));
        microToneLpfL.setLowPass(fs, mpHz, 0.7071);
        microToneLpfR.setLowPass(fs, mpHz, 0.7071);
        cachedToneN = t;
    }
}

void StereoModulation::processStereo(float* left, float* right, int numSamples, RigState& state) noexcept
{
    if (left == nullptr || right == nullptr || numSamples <= 0)
        return;

    const bool enabled = (secondarySlot ? state.mod2Enabled : state.modEnabled).load(std::memory_order_relaxed);
    bypass.setEngaged(enabled);
    if (bypass.isFullyBypassed())
    {
        currentlyActive = false;
        return;
    }
    currentlyActive = true;

    const int  modeInt = std::clamp((secondarySlot ? state.mod2Mode : state.modMode).load(std::memory_order_relaxed), 0, 4);
    const auto mode    = static_cast<ModMode>(modeInt);
    const bool syncOn  = (secondarySlot ? state.mod2Sync : state.modSync).load(std::memory_order_relaxed);
    const float freeHz = std::clamp((secondarySlot ? state.mod2RateHz : state.modRateHz).load(std::memory_order_relaxed), 0.15f, 8.0f);
    const auto subdiv  = static_cast<ModSubdivision>(std::clamp((secondarySlot ? state.mod2Subdiv : state.modSubdiv).load(std::memory_order_relaxed), 0, 4));
    const float bpm    = std::clamp(state.bpm.load(std::memory_order_relaxed), 40.0f, 240.0f);
    const float depth  = std::clamp((secondarySlot ? state.mod2Depth : state.modDepth).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float tone   = std::clamp((secondarySlot ? state.mod2Tone : state.modTone).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float mix    = std::clamp((secondarySlot ? state.mod2Mix : state.modMix).load(std::memory_order_relaxed), 0.0f, 1.0f);

    float targetHz = freeHz;
    if (syncOn)
    {
        const float quarterHz = bpm / 60.0f;
        switch (subdiv)
        {
            case ModSubdivision::Half:      targetHz = quarterHz * 0.5f;         break;
            case ModSubdivision::Quarter:   targetHz = quarterHz;                break;
            case ModSubdivision::Eighth:    targetHz = quarterHz * 2.0f;         break;
            case ModSubdivision::Dotted8th: targetHz = quarterHz / 0.75f;        break;
            case ModSubdivision::Sixteenth: targetHz = quarterHz * 4.0f;         break;
        }
    }

    // In MicroPitch mode, Rate smoothly maps logarithmically to stereo micro-delay spread (4 ms .. 25 ms)
    const float rateNormLog   = std::clamp(std::log(freeHz / 0.15f) / std::log(8.0f / 0.15f), 0.0f, 1.0f);
    const float targetSpreadMs = 4.0f + rateNormLog * 21.0f;

    if (prevModeInt < 0)
    {
        chorusBlend.setCurrentAndTargetValue(mode == ModMode::StereoChorus ? 1.0f : 0.0f);
        harmBlend.setCurrentAndTargetValue(mode == ModMode::HarmonicTrem ? 1.0f : 0.0f);
        microBlend.setCurrentAndTargetValue(mode == ModMode::MicroPitch ? 1.0f : 0.0f);
        phaserBlend.setCurrentAndTargetValue(mode == ModMode::Phaser ? 1.0f : 0.0f);
        spreadSmooth.setCurrentAndTargetValue(targetSpreadMs);
    }
    else
    {
        chorusBlend.setTargetValue(mode == ModMode::StereoChorus ? 1.0f : 0.0f);
        harmBlend.setTargetValue(mode == ModMode::HarmonicTrem ? 1.0f : 0.0f);
        microBlend.setTargetValue(mode == ModMode::MicroPitch ? 1.0f : 0.0f);
        phaserBlend.setTargetValue(mode == ModMode::Phaser ? 1.0f : 0.0f);
        spreadSmooth.setTargetValue(targetSpreadMs);
    }
    prevModeInt = modeInt;

    detuneSync.setTargetValue(syncOn ? 1.f : 0.f);
    rateSmooth.setTargetValue(targetHz);
    depthSmooth.setTargetValue(depth);
    mixSmooth.setTargetValue(mix);
    updateToneFilterIfNeeded(tone);

    const float invFs       = 1.0f / static_cast<float>(fs);
    const float baseDelay   = static_cast<float>(fs) * 0.0090f; // 9.0 ms center (sweeps 4..14 ms)
    const float maxSweep    = static_cast<float>(fs) * 0.0050f; // ±5.0 ms
    const float maxSafeSmp  = static_cast<float>(fs) * 0.028f;
    const float mpWindowSmp = static_cast<float>(fs) * 0.040f;  // 40 ms Hann crossfade window (H3000 style)
    const float invMpWin    = 1.0f / std::max(64.0f, mpWindowSmp);
    const float maxMpSafe   = static_cast<float>(fs) * 0.112f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float inL = left[i];
        const float inR = right[i];

        const float syncGain = detuneSync.getNextValue();
        const float rateHz   = rateSmooth.getNextValue();
        const float spreadMs = spreadSmooth.getNextValue();
        const float dep      = depthSmooth.getNextValue();
        const float mixV     = mixSmooth.getNextValue();
        const float wetG     = bypass.getNextWetGain();
        const float chB      = chorusBlend.getNextValue();
        const float hmB      = harmBlend.getNextValue();
        const float mpB      = microBlend.getNextValue();
        const float phB      = phaserBlend.getNextValue();
        const float optB     = std::max(0.0f, 1.0f - chB - hmB - mpB - phB);

        lfoPhase += rateHz * invFs;
        if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;

        const float sinL = fastSin01(lfoPhase);
        const float cosR = fastSin01(lfoPhase + 0.25f >= 1.0f ? lfoPhase - 0.75f : lfoPhase + 0.25f); // 90° quadrature stereo offset

        // Always push into delay lines so live Boss Assign mode switches are 100% clickless
        chorusDelayL.pushSample(0, inL);
        chorusDelayR.pushSample(0, inR);
        microDelayL.pushSample(0, inL);
        microDelayR.pushSample(0, inR);

        // 1. Stereo Chorus path
        float chorL = inL;
        float chorR = inR;
        if (chB > 0.0005f)
        {
            const float dL = std::clamp(baseDelay + sinL * dep * maxSweep, 4.0f, maxSafeSmp);
            const float dR = std::clamp(baseDelay + cosR * dep * maxSweep, 4.0f, maxSafeSmp);
            chorL = toneLpfL.processSample(chorusDelayL.popSample(0, dL, true));
            chorR = toneLpfR.processSample(chorusDelayR.popSample(0, dR, true));
        }
        else
        {
            (void) chorusDelayL.popSample(0, baseDelay, true);
            (void) chorusDelayR.popSample(0, baseDelay, true);
        }

        // 2. Harmonic Tremolo path (Linkwitz-Riley 800 Hz crossover, Low & High modulated 180° out of phase!)
        float harmL = inL;
        float harmR = inR;
        if (hmB > 0.0005f)
        {
            const float loL = lrLoL2.processSample(lrLoL1.processSample(inL));
            const float hiL = lrHiL2.processSample(lrHiL1.processSample(inL));
            const float loR = lrLoR2.processSample(lrLoR1.processSample(inR));
            const float hiR = lrHiR2.processSample(lrHiR1.processSample(inR));

            // 90° stereo swirl between L and R with 180° opposition between Low & High bands
            const float lfoPosL = 0.5f + 0.5f * sinL;
            const float lfoPosR = 0.5f + 0.5f * fastSin01(lfoPhase + 0.16f);

            const float loGainL = 1.0f - dep * 0.88f * lfoPosL;
            const float hiGainL = 1.0f - dep * 0.88f * (1.0f - lfoPosL);
            const float loGainR = 1.0f - dep * 0.88f * lfoPosR;
            const float hiGainR = 1.0f - dep * 0.88f * (1.0f - lfoPosR);

            // Slight makeup (+1.5 dB @ full depth) so engaging Harmonic Trem never drops perceived volume
            const float mk = 1.0f + dep * 0.22f;
            harmL = (loL * loGainL + hiL * hiGainL) * mk;
            harmR = (loR * loGainR + hiR * hiGainR) * mk;
        }

        // 3. Optical Tremolo path (smooth asymmetric photo-cell bulb response + subtle stereo bias)
        float optL = inL;
        float optR = inR;
        if (optB > 0.0005f)
        {
            // Asymmetric rounded photocell curve (x^1.5, NaN-proof & fast)
            const float rawL  = std::max(0.0f, 0.5f + 0.5f * sinL);
            const float rawR  = std::max(0.0f, 0.5f + 0.5f * fastSin01(lfoPhase + 0.08f));
            const float cellL = rawL * std::sqrt(rawL);
            const float cellR = rawR * std::sqrt(rawR);
            const float gL = 1.0f - dep * 0.88f * cellL;
            const float gR = 1.0f - dep * 0.88f * cellR;
            const float mk = 1.0f + dep * 0.16f;
            optL = inL * gL * mk;
            optR = inR * gR * mk;
        }

        // 4. Eventide H3000-Style MicroPitch Detune (L detuned DOWN -cents, R detuned UP +cents, zero FFT smearing!)
        float mpL = inL;
        float mpR = inR;
        if (mpB > 0.0005f)
        {
            // Fast 2nd-order exp approximation for small pitch detune (±2..25 cents: accuracy < 0.0002 cents!)
            // Sync moves the detune between unison and the chosen depth once
            // per subdivision. Free mode keeps the original fixed detune.
            const float detuneCents = (2.0f + dep * 23.0f) * (1.f - 0.5f * syncGain * (1.f - sinL));
            const float ln2x = detuneCents * (0.69314718f / 1200.0f);
            const float ratioL = 1.0f - ln2x + 0.5f * ln2x * ln2x;
            const float ratioR = 1.0f + ln2x + 0.5f * ln2x * ln2x;

            const float deltaL = 1.0f - ratioL; // > 0 (read delay grows -> pitch DOWN)
            const float deltaR = 1.0f - ratioR; // < 0 (read delay shrinks -> pitch UP)

            mpPhaseL += deltaL * invMpWin;
            if (mpPhaseL >= 1.0f) mpPhaseL -= 1.0f;
            else if (mpPhaseL < 0.0f) mpPhaseL += 1.0f;

            mpPhaseR += deltaR * invMpWin;
            if (mpPhaseR >= 1.0f) mpPhaseR -= 1.0f;
            else if (mpPhaseR < 0.0f) mpPhaseR += 1.0f;

            const float pLA = mpPhaseL;
            const float pLB = (pLA >= 0.5f) ? (pLA - 0.5f) : (pLA + 0.5f);
            const float wLA = 0.5f * (1.0f - fastSin01(pLA + 0.25f));
            const float wLB = 1.0f - wLA;

            const float pRA = mpPhaseR;
            const float pRB = (pRA >= 0.5f) ? (pRA - 0.5f) : (pRA + 0.5f);
            const float wRA = 0.5f * (1.0f - fastSin01(pRA + 0.25f));
            const float wRB = 1.0f - wRA;

            // Asymmetric studio stereo micro-delay spread (e.g. L ~8.5 ms, R ~13.5 ms @ 11 ms)
            const float baseL = (spreadMs * 0.78f * 0.001f) * static_cast<float>(fs);
            const float baseR = (spreadMs * 1.22f * 0.001f) * static_cast<float>(fs);

            const float dLA = std::clamp(baseL + pLA * mpWindowSmp, 4.0f, maxMpSafe);
            const float dLB = std::clamp(baseL + pLB * mpWindowSmp, 4.0f, maxMpSafe);
            const float dRA = std::clamp(baseR + pRA * mpWindowSmp, 4.0f, maxMpSafe);
            const float dRB = std::clamp(baseR + pRB * mpWindowSmp, 4.0f, maxMpSafe);

            const float tapLA = microDelayL.popSample(0, dLA, false);
            const float tapLB = microDelayL.popSample(0, dLB, true);
            const float tapRA = microDelayR.popSample(0, dRA, false);
            const float tapRB = microDelayR.popSample(0, dRB, true);

            mpL = microToneLpfL.processSample(wLA * tapLA + wLB * tapLB);
            mpR = microToneLpfR.processSample(wRA * tapRA + wRB * tapRB);
        }
        else
        {
            (void) microDelayL.popSample(0, 64.0f, true);
            (void) microDelayR.popSample(0, 64.0f, true);
        }

        // 5. Classic 4-Stage Stereo Allpass Phaser (MXR Phase 90 / Small Stone inspired)
        float phL = inL;
        float phR = inR;
        if (phB > 0.0005f)
        {
            const float fbAmt = 0.12f + tone * 0.56f; // Tone controls phaser resonance/feedback (0.12..0.68)
            const float modL  = 0.5f + 0.5f * sinL;
            const float modR  = 0.5f + 0.5f * cosR;
            // Sweep allpass pole frequency ~240 Hz .. ~2600 Hz
            const float freqL = 240.0f + dep * modL * 2360.0f;
            const float freqR = 240.0f + dep * modR * 2360.0f;
            const float cL    = std::clamp(freqL * invFs * 2.0f, 0.005f, 0.45f);
            const float cR    = std::clamp(freqR * invFs * 2.0f, 0.005f, 0.45f);
            const float aL    = (1.0f - cL) / (1.0f + cL);
            const float aR    = (1.0f - cR) / (1.0f + cR);

            float yL = inL + phaserFbL * fbAmt;
            float yR = inR + phaserFbR * fbAmt;
            for (int st = 0; st < 4; ++st)
            {
                const float outStL = -aL * yL + apL[st];
                apL[st] = flushDenormal(yL + aL * outStL);
                yL = outStL;

                const float outStR = -aR * yR + apR[st];
                apR[st] = flushDenormal(yR + aR * outStR);
                yR = outStR;
            }
            phaserFbL = flushDenormal(fastTanh(yL));
            phaserFbR = flushDenormal(fastTanh(yR));
            phL = 0.5f * (inL + yL);
            phR = 0.5f * (inR + yR);
        }

        const float modeWetL = chB * chorL + hmB * harmL + optB * optL + mpB * mpL + phB * phL;
        const float modeWetR = chB * chorR + hmB * harmR + optB * optR + mpB * mpR + phB * phR;

        // Parallel zero-latency Dry + Studio Wet blend
        const float mixedL = inL * (1.0f - mixV) + modeWetL * mixV;
        const float mixedR = inR * (1.0f - mixV) + modeWetR * mixV;

        left[i]  = inL + wetG * (mixedL - inL);
        right[i] = inR + wetG * (mixedR - inR);
    }
}

} // namespace worship
