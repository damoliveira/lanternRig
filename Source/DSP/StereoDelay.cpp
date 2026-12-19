#include "DSP/StereoDelay.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
}

void StereoDelay::prepare(double sampleRate, int maxBlockSize)
{
    fs = std::max(8000.0, sampleRate);

    // Pre-allocate 3.0 seconds + modulation safety margin per channel (ZERO RT allocations)
    maxDelaySamples = static_cast<int>(std::ceil(fs * 3.05));

    delayLineL.setMaximumDelayInSamples(maxDelaySamples);
    delayLineR.setMaximumDelayInSamples(maxDelaySamples);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate       = fs;
    spec.maximumBlockSize = static_cast<juce::uint32>(std::max(64, maxBlockSize));
    spec.numChannels      = 1;
    delayLineL.prepare(spec);
    delayLineR.prepare(spec);

    tapeDelaySlewL.reset(fs, 0.055);
    tapeDelaySlewR.reset(fs, 0.055);
    tapXfade.reset(fs, 0.024);
    tapXfade.setCurrentAndTargetValue(1.0f);

    feedbackSmooth.reset(fs, 0.015);
    mixSmooth.reset(fs, 0.015);
    modDepthSmooth.reset(fs, 0.020);
    duckAmtSmooth.reset(fs, 0.015);
    loCutSmooth.reset(fs, 0.018);
    hiCutSmooth.reset(fs, 0.018);

    // Smooth 15 ms Trails-aware bypass ramps + 25 ms clickless mode-topology crossfades
    inputSendSmooth.reset(fs, 0.015);
    wetOutGateSmooth.reset(fs, 0.015);
    tapeBlendSmooth.reset(fs, 0.025);
    pingPongBlendSmooth.reset(fs, 0.025);
    dualBlendSmooth.reset(fs, 0.025);
    prevModeInt = -1;

    const float initDelay = static_cast<float>(fs * (60.0 / 74.0) * 0.75); // 74 BPM dotted 1/8
    tapeDelaySlewL.setCurrentAndTargetValue(initDelay);
    tapeDelaySlewR.setCurrentAndTargetValue(initDelay);
    curTapSamplesL = oldTapSamplesL = initDelay;
    curTapSamplesR = oldTapSamplesR = initDelay;

    loCutSmooth.setCurrentAndTargetValue(150.0f);
    hiCutSmooth.setCurrentAndTargetValue(4500.0f);
    inputSendSmooth.setCurrentAndTargetValue(1.0f);
    wetOutGateSmooth.setCurrentAndTargetValue(1.0f);

    tapeRollL.setCutoff(fs, 4800.0);
    tapeRollR.setCutoff(fs, 4800.0);

    cachedLowCutHz  = -1.0f;
    cachedHighCutHz = -1.0f;
    duckAttackCoeff = static_cast<float>(std::exp(-1.0 / (0.005 * fs)));
    sleepThresholdSamples = std::max(1, static_cast<int>(std::round(0.500 * fs))); // 500 ms @ -90 dBFS

    reset();
}

void StereoDelay::reset() noexcept
{
    delayLineL.reset();
    delayLineR.reset();
    lowCutL.reset();
    lowCutR.reset();
    highCutL.reset();
    highCutR.reset();
    tapeRollL.reset();
    tapeRollR.reset();
    lfoPhaseL         = 0.0f;
    lfoPhaseR         = 0.25f;
    flutterPhase      = 0.0f;
    tailEnergy        = 0.0f;
    silentTailSamples = 0;
    trailsAutoSleeping = false;
    duckEnv           = 0.0f;
}

void StereoDelay::updateFiltersIfNeeded(float smoothLoHz, float smoothHiHz, bool isTape) noexcept
{
    const float loHz  = std::clamp(smoothLoHz, 20.0f, 800.0f);
    const float effHi = isTape ? std::min(std::clamp(smoothHiHz, 1200.0f, 16000.0f), 6200.0f)
                               : std::clamp(smoothHiHz, 1200.0f, 16000.0f);

    if (std::abs(loHz - cachedLowCutHz) > 0.5f)
    {
        lowCutL.setHighPass(fs, static_cast<double>(loHz), 0.7071);
        lowCutR.setHighPass(fs, static_cast<double>(loHz), 0.7071);
        cachedLowCutHz = loHz;
    }
    if (std::abs(effHi - cachedHighCutHz) > 5.0f)
    {
        highCutL.setLowPass(fs, static_cast<double>(effHi), 0.7071);
        highCutR.setLowPass(fs, static_cast<double>(effHi), 0.7071);
        cachedHighCutHz = effHi;
    }
}

void StereoDelay::processStereo(float* left, float* right, int numSamples, RigState& state,
                                const float* cleanSidechainEnv) noexcept
{
    if (left == nullptr || right == nullptr || numSamples <= 0)
        return;

    const bool enabled = (secondarySlot ? state.delay2Enabled : state.delayEnabled).load(std::memory_order_relaxed);
    const bool trails  = (secondarySlot ? state.delay2Trails  : state.delayTrails).load(std::memory_order_relaxed);

    inputSendSmooth.setTargetValue(enabled ? 1.0f : 0.0f);
    wetOutGateSmooth.setTargetValue((enabled || trails) ? 1.0f : 0.0f);

    // True Trails OFF hard bypass cleanup + Trails ON Auto-Sleep (-90 dBFS sustained for 500 ms -> 0% CPU!)
    if (!enabled && !inputSendSmooth.isSmoothing() && !wetOutGateSmooth.isSmoothing())
    {
        if (!secondarySlot)
            state.delayDuckGrDb.store(0.0f, std::memory_order_relaxed);
        if (!trails)
        {
            if (!clearedOnHardBypass)
            {
                reset();
                clearedOnHardBypass = true;
            }
            currentlyActive = false;
            return;
        }
        if (trailsAutoSleeping)
        {
            currentlyActive = false;
            return;
        }
    }
    else
    {
        silentTailSamples  = 0;
        trailsAutoSleeping = false;
    }
    clearedOnHardBypass = false;
    currentlyActive = true;

    const auto  mode   = static_cast<DelayMode>(std::clamp((secondarySlot ? state.delay2Mode : state.delayMode).load(std::memory_order_relaxed), 0, 3));
    const auto  subdiv = static_cast<DelaySubdivision>(std::clamp((secondarySlot ? state.delay2Subdiv : state.delaySubdiv).load(std::memory_order_relaxed), 0, 3));
    const float bpm    = std::clamp(state.bpm.load(std::memory_order_relaxed), 40.0f, 240.0f);
    const float fb     = std::clamp((secondarySlot ? state.delay2Feedback : state.delayFeedback).load(std::memory_order_relaxed), 0.0f, 0.95f);
    const float mix    = std::clamp((secondarySlot ? state.delay2Mix : state.delayMix).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float mod    = std::clamp((secondarySlot ? state.delay2Mod : state.delayMod).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float loHz   = std::clamp((secondarySlot ? state.delay2LowCutHz : state.delayLowCutHz).load(std::memory_order_relaxed), 20.0f, 800.0f);
    const float hiHz   = std::clamp((secondarySlot ? state.delay2HighCutHz : state.delayHighCutHz).load(std::memory_order_relaxed), 1200.0f, 16000.0f);
    const float duckN  = std::clamp((secondarySlot ? state.delay2Ducking : state.delayDucking).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float duckRelMs = std::clamp((secondarySlot ? state.delay2DuckReleaseMs : state.delayDuckReleaseMs).load(std::memory_order_relaxed), 50.0f, 400.0f);
    const float duckRelCoeff = static_cast<float>(std::exp(-1.0 / ((duckRelMs * 0.001) * fs)));
    duckAmtSmooth.setTargetValue(duckN);

    const bool isTape     = (mode == DelayMode::WarmTape);
    const bool isPingPong = (mode == DelayMode::PingPong);
    const bool isDual     = (mode == DelayMode::DualWorship) || (subdiv == DelaySubdivision::DualQuarterDot8);
    const int  curModeInt = static_cast<int>(mode);
    const bool modeJustChanged = (prevModeInt >= 0 && curModeInt != prevModeInt);

    if (prevModeInt < 0)
    {
        tapeBlendSmooth.setCurrentAndTargetValue(isTape ? 1.0f : 0.0f);
        pingPongBlendSmooth.setCurrentAndTargetValue(isPingPong ? 1.0f : 0.0f);
        dualBlendSmooth.setCurrentAndTargetValue(isDual ? 1.0f : 0.0f);
    }
    else
    {
        tapeBlendSmooth.setTargetValue(isTape ? 1.0f : 0.0f);
        pingPongBlendSmooth.setTargetValue(isPingPong ? 1.0f : 0.0f);
        dualBlendSmooth.setTargetValue(isDual ? 1.0f : 0.0f);
    }
    prevModeInt = curModeInt;

    loCutSmooth.setTargetValue(loHz);
    hiCutSmooth.setTargetValue(hiHz);
    updateFiltersIfNeeded(loCutSmooth.skip(numSamples), hiCutSmooth.skip(numSamples), isTape);

    const float quarterSec = 60.0f / bpm;
    float timeSecL = quarterSec;
    float timeSecR = quarterSec;

    if (isDual)
    {
        // Signature Worship Dual Delay: Left = 1/4 note, Right = Dotted 1/8 note!
        timeSecL = quarterSec;
        timeSecR = quarterSec * 0.75f;
    }
    else
    {
        switch (subdiv)
        {
            case DelaySubdivision::Quarter:   timeSecL = timeSecR = quarterSec;         break;
            case DelaySubdivision::Eighth:    timeSecL = timeSecR = quarterSec * 0.50f; break;
            case DelaySubdivision::Dotted8th: timeSecL = timeSecR = quarterSec * 0.75f; break;
            default:                          timeSecL = quarterSec; timeSecR = quarterSec * 0.75f; break;
        }
        // Subtle 2.5 ms stereo Haas widening on Digital / Warm Tape when L == R
        if (!isPingPong)
            timeSecR += 0.0025f;
    }

    const float maxSafeSmp = static_cast<float>(maxDelaySamples - 512);
    const float targetSmpL = std::clamp(timeSecL * static_cast<float>(fs), 64.0f, maxSafeSmp);
    const float targetSmpR = std::clamp(timeSecR * static_cast<float>(fs), 64.0f, maxSafeSmp);

    // Clickless transition: on ANY mode switch (including Dual Worship <-> Warm Tape),
    // trigger a clean 24 ms dual-tap crossfade and sync tape slew to avoid pitch glitches or pops!
    if (modeJustChanged)
    {
        oldTapSamplesL = curTapSamplesL;
        oldTapSamplesR = curTapSamplesR;
        curTapSamplesL = targetSmpL;
        curTapSamplesR = targetSmpR;
        tapeDelaySlewL.setCurrentAndTargetValue(targetSmpL);
        tapeDelaySlewR.setCurrentAndTargetValue(targetSmpR);
        tapXfade.setCurrentAndTargetValue(0.0f);
        tapXfade.setTargetValue(1.0f);
    }
    else
    {
        tapeDelaySlewL.setTargetValue(targetSmpL);
        tapeDelaySlewR.setTargetValue(targetSmpR);

        if (!isTape && !tapXfade.isSmoothing()
            && (std::abs(targetSmpL - curTapSamplesL) > 2.0f || std::abs(targetSmpR - curTapSamplesR) > 2.0f))
        {
            oldTapSamplesL = curTapSamplesL;
            oldTapSamplesR = curTapSamplesR;
            curTapSamplesL = targetSmpL;
            curTapSamplesR = targetSmpR;
            tapXfade.setCurrentAndTargetValue(0.0f);
            tapXfade.setTargetValue(1.0f);
        }
        else if (isTape && !tapXfade.isSmoothing())
        {
            curTapSamplesL = oldTapSamplesL = tapeDelaySlewL.getCurrentValue();
            curTapSamplesR = oldTapSamplesR = tapeDelaySlewR.getCurrentValue();
        }
    }

    feedbackSmooth.setTargetValue((!enabled && !trails) ? 0.0f : fb);
    mixSmooth.setTargetValue(mix);
    modDepthSmooth.setTargetValue(mod);

    // LFO rates: dual wow + flutter for Warm Tape, smooth choral drift for Digital/PingPong/Dual
    const float wowRateHz     = isTape ? 0.50f : 0.72f;
    const float flutterRateHz = 5.6f;
    const float lfoIncL       = wowRateHz / static_cast<float>(fs);
    const float lfoIncR       = (wowRateHz * 1.14f) / static_cast<float>(fs);
    const float flutterInc    = flutterRateHz / static_cast<float>(fs);
    const float maxModSamples = static_cast<float>(fs) * (isTape ? 0.0038f : 0.0024f);

    float blockWetPeak  = 0.0f;
    float worstDuckGrDb = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float inL = left[i];
        const float inR = right[i];

        const float sendG    = inputSendSmooth.getNextValue();
        const float wetGateG = wetOutGateSmooth.getNextValue();
        const float fbVal    = feedbackSmooth.getNextValue();
        const float mixVal   = mixSmooth.getNextValue();
        const float modAmt   = modDepthSmooth.getNextValue();
        const float duckAmt  = duckAmtSmooth.getNextValue();
        const float tapeB    = tapeBlendSmooth.getNextValue();
        const float ppB      = pingPongBlendSmooth.getNextValue();
        const float dualB    = dualBlendSmooth.getNextValue();

        lfoPhaseL += lfoIncL;
        if (lfoPhaseL >= 1.0f) lfoPhaseL -= 1.0f;
        lfoPhaseR += lfoIncR;
        if (lfoPhaseR >= 1.0f) lfoPhaseR -= 1.0f;
        flutterPhase += flutterInc;
        if (flutterPhase >= 1.0f) flutterPhase -= 1.0f;

        const float flutter = tapeB * (0.20f * fastSin01(flutterPhase));
        const float modL = (fastSin01(lfoPhaseL) + flutter) * modAmt * maxModSamples;
        const float modR = (fastSin01(lfoPhaseR) - flutter) * modAmt * maxModSamples;

        float tapL = 0.0f;
        float tapR = 0.0f;

        if (tapXfade.isSmoothing())
        {
            tapeDelaySlewL.skip(1);
            tapeDelaySlewR.skip(1);
            const float xf  = tapXfade.getNextValue();
            const float dLO = std::clamp(oldTapSamplesL + modL, 4.0f, maxSafeSmp);
            const float dRO = std::clamp(oldTapSamplesR + modR, 4.0f, maxSafeSmp);
            const float dLN = std::clamp(curTapSamplesL + modL, 4.0f, maxSafeSmp);
            const float dRN = std::clamp(curTapSamplesR + modR, 4.0f, maxSafeSmp);
            // Strictly sequence multi-tap reads: peek old tap (false), then read new tap and advance readPos once (true)
            const float oldL = delayLineL.popSample(0, dLO, false);
            const float newL = delayLineL.popSample(0, dLN, true);
            const float oldR = delayLineR.popSample(0, dRO, false);
            const float newR = delayLineR.popSample(0, dRN, true);
            tapL = oldL * (1.0f - xf) + newL * xf;
            tapR = oldR * (1.0f - xf) + newR * xf;
        }
        else if (isTape)
        {
            const float dL = std::clamp(tapeDelaySlewL.getNextValue() + modL, 4.0f, maxSafeSmp);
            const float dR = std::clamp(tapeDelaySlewR.getNextValue() + modR, 4.0f, maxSafeSmp);
            tapL = delayLineL.popSample(0, dL, true);
            tapR = delayLineR.popSample(0, dR, true);
        }
        else
        {
            tapeDelaySlewL.skip(1);
            tapeDelaySlewR.skip(1);
            const float dL = std::clamp(curTapSamplesL + modL, 4.0f, maxSafeSmp);
            const float dR = std::clamp(curTapSamplesR + modR, 4.0f, maxSafeSmp);
            tapL = delayLineL.popSample(0, dL, true);
            tapR = delayLineR.popSample(0, dR, true);
        }

        // Feedback tone shaping (Low-Cut + High-Cut) + clickless Digital <-> Warm Tape saturation blend
        const float rawFiltL = highCutL.processSample(lowCutL.processSample(tapL));
        const float rawFiltR = highCutR.processSample(lowCutR.processSample(tapR));

        const float cleanL = fastTanh(rawFiltL * 0.80f) * (1.0f / 0.80f);
        const float cleanR = fastTanh(rawFiltR * 0.80f) * (1.0f / 0.80f);
        const float tapeL  = tapeRollL.processSample(fastTanh(rawFiltL * 1.32f) * (1.0f / 1.22f));
        const float tapeR  = tapeRollR.processSample(fastTanh(rawFiltR * 1.32f) * (1.0f / 1.22f));

        const float filtL = cleanL + tapeB * (tapeL - cleanL);
        const float filtR = cleanR + tapeB * (tapeR - cleanR);

        // Clickless blended feedback routing across Stereo / Ping-Pong / Dual Worship topologies
        const float stereoWriteL = inL * sendG + filtL * fbVal;
        const float stereoWriteR = inR * sendG + filtR * fbVal;

        const float monoSend     = 0.5f * (inL + inR) * sendG;
        const float ppWriteL     = monoSend + filtR * fbVal;
        const float ppWriteR     = filtL * fbVal;

        const float fbRMatched   = fbVal * (1.16f - 0.16f * fbVal);
        const float dualWriteL   = inL * sendG + filtL * (fbVal * 0.82f) + filtR * (fbVal * 0.16f);
        const float dualWriteR   = inR * sendG + filtR * (fbRMatched * 0.82f) + filtL * (fbRMatched * 0.16f);

        const float stereoW = std::max(0.0f, 1.0f - ppB - dualB);
        const float writeValL = flushDenormal(stereoW * stereoWriteL + ppB * ppWriteL + dualB * dualWriteL);
        const float writeValR = flushDenormal(stereoW * stereoWriteR + ppB * ppWriteR + dualB * dualWriteR);

        delayLineL.pushSample(0, writeValL);
        delayLineR.pushSample(0, writeValR);

        // Clean-DI Dynamic Ducking (ducks WET delay only — 5 ms attack / adjustable 50..400 ms release!)
        float duckGain = 1.0f;
        if (cleanSidechainEnv != nullptr)
        {
            const float rect = cleanSidechainEnv[i];
            const float dc   = (rect > duckEnv) ? duckAttackCoeff : duckRelCoeff;
            duckEnv = rect + dc * (duckEnv - rect);
            if (duckAmt > 0.001f)
            {
                const float over = std::max(0.0f, duckEnv - 0.010f);
                const float curve = over / (0.055f + over); // Smooth 0..1 saturation curve
                const float duckDb = -18.0f * duckAmt * curve;
                worstDuckGrDb = std::min(worstDuckGrDb, duckDb);
                duckGain = juce::Decibels::decibelsToGain(duckDb);
            }
        }

        const float wetOutL = filtL * wetGateG * duckGain;
        const float wetOutR = filtR * wetGateG * duckGain;

        blockWetPeak = std::max(blockWetPeak, std::max(std::abs(wetOutL), std::abs(wetOutR)));

        // Strymon/boutique parallel wet/dry taper:
        // 0%..50%: Dry stays 1.0, Wet ramps 0.0 -> 1.0
        // 50%..100%: Wet stays 1.0, Dry fades 1.0 -> 0.0 (Kill-Dry swell capable)
        const float dryGain = (mixVal <= 0.5f) ? 1.0f : (1.0f - (mixVal - 0.5f) * 2.0f);
        const float wetGain = (mixVal <= 0.5f) ? (mixVal * 2.0f) : 1.0f;

        left[i]  = inL * dryGain + wetOutL * wetGain;
        right[i] = inR * dryGain + wetOutR * wetGain;
    }

    tailEnergy = flushDenormal(0.85f * tailEnergy + 0.15f * blockWetPeak);
    if (!secondarySlot)
        state.delayDuckGrDb.store(worstDuckGrDb, std::memory_order_relaxed);

    // Trails ON Auto-Sleep: once bypassed wet tail stays below -90 dBFS (3.162e-5) for 500 ms -> SLEEP (0% CPU)!
    constexpr float kMinus90Dbfs = 3.16227766e-5f;
    if (!enabled && trails && !inputSendSmooth.isSmoothing())
    {
        if (blockWetPeak < kMinus90Dbfs)
        {
            silentTailSamples += numSamples;
            if (silentTailSamples >= sleepThresholdSamples)
            {
                reset();
                trailsAutoSleeping = true;
                currentlyActive = false;
            }
        }
        else
        {
            silentTailSamples = 0;
        }
    }
}

} // namespace worship
