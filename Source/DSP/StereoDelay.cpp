#include "DSP/StereoDelay.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
inline float hannWindow(float phase01) noexcept
{
    return 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * std::clamp(phase01, 0.0f, 1.0f));
}
} // namespace

float StereoDelay::computeSubdivTimeSec(DelaySubdivision subdiv, float bpm,
                                        float manualMs, float refTimeASec) noexcept
{
    const float clampedBpm = std::clamp(bpm, 40.0f, 240.0f);
    const float q = 60.0f / clampedBpm; // 1 quarter-note beat in seconds

    switch (subdiv)
    {
        case DelaySubdivision::FreeMs:        return std::clamp(manualMs, 20.0f, 2000.0f) * 0.001f;
        case DelaySubdivision::Whole:         return q * 4.0f;
        case DelaySubdivision::HalfDot:       return q * 3.0f;
        case DelaySubdivision::Half:          return q * 2.0f;
        case DelaySubdivision::HalfTriplet:   return q * (4.0f / 3.0f);
        case DelaySubdivision::QuarterDot:    return q * 1.5f;
        case DelaySubdivision::Quarter:       return q * 1.0f;
        case DelaySubdivision::QuarterTrip:   return q * (2.0f / 3.0f);
        case DelaySubdivision::EighthDot:     return q * 0.75f;
        case DelaySubdivision::Eighth:        return q * 0.50f;
        case DelaySubdivision::EighthTrip:    return q * (1.0f / 3.0f);
        case DelaySubdivision::TwoThirds:     return q * (2.0f / 3.0f);
        case DelaySubdivision::SixteenthDot:  return q * 0.375f;
        case DelaySubdivision::Sixteenth:     return q * 0.25f;
        case DelaySubdivision::SixteenthTrip: return q * (1.0f / 6.0f);
        case DelaySubdivision::ThreeQuarters: return q * 0.75f;
        case DelaySubdivision::Golden:        return std::max(0.020f, refTimeASec * 0.61803399f);
        default:                              return q * 0.50f;
    }
}

void StereoDelay::prepare(double sampleRate, int maxBlockSize)
{
    fs = std::max(8000.0, sampleRate);

    // A whole note at the minimum global tempo (40 BPM) lasts six seconds.
    maxDelaySamples = static_cast<int>(std::ceil(fs * 6.05));

    delayLineL.setMaximumDelayInSamples(maxDelaySamples);
    delayLineR.setMaximumDelayInSamples(maxDelaySamples);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate       = fs;
    spec.maximumBlockSize = static_cast<juce::uint32>(std::max(64, maxBlockSize));
    spec.numChannels      = 1;
    delayLineL.prepare(spec);
    delayLineR.prepare(spec);

    // Pre-allocate circular buffers for pitch-locked Reverse mode
    revBufSize = maxDelaySamples + 16;
    revBufL.assign(static_cast<size_t>(revBufSize), 0.0f);
    revBufR.assign(static_cast<size_t>(revBufSize), 0.0f);
    revWritePos = 0;
    revPhase    = 0.0f;

    tapXfade.reset(fs, 0.024);
    tapXfade.setCurrentAndTargetValue(1.0f);

    feedbackSmooth.reset(fs, 0.015);
    mixSmooth.reset(fs, 0.015);
    modSmooth.reset(fs, 0.025);
    modSmooth.setCurrentAndTargetValue(0.28f);
    spreadSmooth.reset(fs, 0.018);
    spreadSmooth.setCurrentAndTargetValue(0.85f);
    lfoPhase     = 0.0f;
    flutterPhase = 0.0f;
    duckAmtSmooth.reset(fs, 0.015);
    loCutSmooth.reset(fs, 0.018);
    hiCutSmooth.reset(fs, 0.018);

    inputSendSmooth.reset(fs, 0.015);
    wetOutGateSmooth.reset(fs, 0.015);
    prevModeInt = -1;

    // Default initial taps: 74 BPM -> 1/8 (L) + 2/3 (R)
    const float initL = static_cast<float>(fs * computeSubdivTimeSec(DelaySubdivision::Eighth, 74.0f, 375.0f, 0.405f));
    const float initR = static_cast<float>(fs * computeSubdivTimeSec(DelaySubdivision::TwoThirds, 74.0f, 500.0f, 0.405f));
    curTapSamplesL = oldTapSamplesL = initL;
    curTapSamplesR = oldTapSamplesR = initR;

    loCutSmooth.setCurrentAndTargetValue(140.0f);
    hiCutSmooth.setCurrentAndTargetValue(5500.0f);
    inputSendSmooth.setCurrentAndTargetValue(1.0f);
    wetOutGateSmooth.setCurrentAndTargetValue(1.0f);

    // Circuit-specific static voicings (strictly pitch-locked, zero LFOs!)
    bbdDampL.setCutoff(fs, 2850.0);
    bbdDampR.setCutoff(fs, 2850.0);

    tapeHpfL.setHighPass(fs, 120.0, 0.7071);
    tapeHpfR.setHighPass(fs, 120.0, 0.7071);
    tapeWarmL.setPeak(fs, 1200.0, 0.75, 1.4);
    tapeWarmR.setPeak(fs, 1200.0, 0.75, 1.4);
    tapeRollL.setCutoff(fs, 4200.0);
    tapeRollR.setCutoff(fs, 4200.0);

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
    if (!revBufL.empty())
        std::fill(revBufL.begin(), revBufL.end(), 0.0f);
    if (!revBufR.empty())
        std::fill(revBufR.begin(), revBufR.end(), 0.0f);
    revWritePos = 0;
    revPhase    = 0.0f;

    lowCutL.reset();
    lowCutR.reset();
    highCutL.reset();
    highCutR.reset();
    bbdDampL.reset();
    bbdDampR.reset();
    tapeHpfL.reset();
    tapeHpfR.reset();
    tapeWarmL.reset();
    tapeWarmR.reset();
    tapeRollL.reset();
    tapeRollR.reset();

    tailEnergy         = 0.0f;
    silentTailSamples  = 0;
    trailsAutoSleeping = false;
    duckEnv            = 0.0f;
}

void StereoDelay::updateFiltersIfNeeded(float smoothLoHz, float smoothHiHz, DelayMode mode) noexcept
{
    const float loHz = std::clamp(smoothLoHz, 40.0f, 600.0f);
    float effHi      = std::clamp(smoothHiHz, 1500.0f, 16000.0f);
    if (mode == DelayMode::AnalogBbd)
        effHi = std::min(effHi, 3600.0f);
    else if (mode == DelayMode::TapeEcho)
        effHi = std::min(effHi, 5800.0f);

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
                                const float* cleanSidechainEnv, AmbientHold* smartGain) noexcept
{
    if (left == nullptr || right == nullptr || numSamples <= 0)
        return;

    const bool enabled = (secondarySlot ? state.delay2Enabled : state.delayEnabled).load(std::memory_order_relaxed);
    const bool trails  = (secondarySlot ? state.delay2Trails  : state.delayTrails).load(std::memory_order_relaxed);

    inputSendSmooth.setTargetValue(enabled ? 1.0f : 0.0f);
    wetOutGateSmooth.setTargetValue((enabled || trails) ? 1.0f : 0.0f);

    // True Trails OFF hard bypass cleanup + Trails ON Auto-Sleep (-90 dBFS for 500 ms -> 0% CPU!)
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

    const int  modeInt  = std::clamp((secondarySlot ? state.delay2Mode    : state.delayMode).load(std::memory_order_relaxed), 0, 7);
    const auto mode     = static_cast<DelayMode>(modeInt);
    const auto subdivA  = static_cast<DelaySubdivision>(std::clamp((secondarySlot ? state.delay2Subdiv  : state.delaySubdiv).load(std::memory_order_relaxed), 0, 16));
    const auto subdivB  = static_cast<DelaySubdivision>(std::clamp((secondarySlot ? state.delay2SubdivB : state.delaySubdivB).load(std::memory_order_relaxed), 0, 16));
    const float timeAMs = std::clamp((secondarySlot ? state.delay2TimeAMs : state.delayTimeAMs).load(std::memory_order_relaxed), 20.0f, 2000.0f);
    const float timeBMs = std::clamp((secondarySlot ? state.delay2TimeBMs : state.delayTimeBMs).load(std::memory_order_relaxed), 20.0f, 2000.0f);
    const float bpm     = std::clamp(state.bpm.load(std::memory_order_relaxed), 40.0f, 240.0f);
    const float fb      = std::clamp((secondarySlot ? state.delay2Feedback : state.delayFeedback).load(std::memory_order_relaxed), 0.0f, 0.95f);
    const float mix     = std::clamp((secondarySlot ? state.delay2Mix      : state.delayMix).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float modAmt  = std::clamp((secondarySlot ? state.delay2Mod      : state.delayMod).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float spread  = std::clamp((secondarySlot ? state.delay2Spread   : state.delaySpread).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float loHz    = std::clamp((secondarySlot ? state.delay2LowCutHz : state.delayLowCutHz).load(std::memory_order_relaxed), 40.0f, 600.0f);
    const float hiHz    = std::clamp((secondarySlot ? state.delay2HighCutHz: state.delayHighCutHz).load(std::memory_order_relaxed), 1500.0f, 16000.0f);
    const float duckRaw = std::clamp((secondarySlot ? state.delay2Ducking  : state.delayDucking).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float duckRelMs = std::clamp((secondarySlot ? state.delay2DuckReleaseMs : state.delayDuckReleaseMs).load(std::memory_order_relaxed), 50.0f, 400.0f);
    const float duckRelCoeff = static_cast<float>(std::exp(-1.0 / ((duckRelMs * 0.001) * fs)));

    // In dedicated DUCKING mode, ensure ducking is active & extra-responsive even at modest settings!
    const float effDuck = (mode == DelayMode::Ducking) ? std::max(0.55f, duckRaw) : duckRaw;
    duckAmtSmooth.setTargetValue(effDuck);

    loCutSmooth.setTargetValue(loHz);
    hiCutSmooth.setTargetValue(hiHz);
    updateFiltersIfNeeded(loCutSmooth.skip(numSamples), hiCutSmooth.skip(numSamples), mode);

    const bool sync = (secondarySlot ? state.delay2Sync : state.delaySync).load(std::memory_order_relaxed);
    const auto rhythmA = subdivA == DelaySubdivision::FreeMs ? DelaySubdivision::Eighth : subdivA;
    const auto rhythmB = subdivB == DelaySubdivision::FreeMs ? DelaySubdivision::Quarter : subdivB;
    const float timeSecL = computeSubdivTimeSec(sync ? rhythmA : DelaySubdivision::FreeMs,
                                                bpm, timeAMs, 60.0f / bpm);
    const float timeSecR = mode == DelayMode::DualStereo
        ? computeSubdivTimeSec(sync ? rhythmB : DelaySubdivision::FreeMs, bpm, timeBMs, timeSecL)
        : timeSecL;

    const float maxSafeSmp = static_cast<float>(maxDelaySamples - 64);
    const float targetSmpL = std::clamp(timeSecL * static_cast<float>(fs), 32.0f, maxSafeSmp);
    const float targetSmpR = std::clamp(timeSecR * static_cast<float>(fs), 32.0f, maxSafeSmp);

    const bool modeChanged = (prevModeInt >= 0 && modeInt != prevModeInt);
    prevModeInt = modeInt;

    // 100% PITCH-LOCKED time/mode transitions: click-free 24 ms dual-tap crossfade (zero pitch wobble!)
    if (modeChanged
        || (!tapXfade.isSmoothing()
            && (std::abs(targetSmpL - curTapSamplesL) > 2.0f || std::abs(targetSmpR - curTapSamplesR) > 2.0f)))
    {
        oldTapSamplesL = curTapSamplesL;
        oldTapSamplesR = curTapSamplesR;
        curTapSamplesL = targetSmpL;
        curTapSamplesR = targetSmpR;
        tapXfade.setCurrentAndTargetValue(0.0f);
        tapXfade.setTargetValue(1.0f);
    }

    feedbackSmooth.setTargetValue((!enabled && !trails) ? 0.0f : fb);
    mixSmooth.setTargetValue(mix);
    modSmooth.setTargetValue(modAmt);
    spreadSmooth.setTargetValue(spread);

    // Musical quadrature LFO rate & depth per delay model (0% MOD = 100% pitch-locked!)
    const float lfoRateHz = (mode == DelayMode::TapeEcho || mode == DelayMode::MultiHead) ? 0.55f
                          : (mode == DelayMode::AnalogBbd)                                ? 0.72f
                                                                                          : 0.62f;
    const float maxModMs  = (mode == DelayMode::TapeEcho || mode == DelayMode::MultiHead) ? 3.8f
                          : (mode == DelayMode::AnalogBbd)                                ? 3.4f
                                                                                          : 2.6f;
    const float lfoInc     = juce::MathConstants<float>::twoPi * lfoRateHz / static_cast<float>(fs);
    const float flutterInc = juce::MathConstants<float>::twoPi * 2.15f / static_cast<float>(fs);
    const float maxModSmp  = maxModMs * 0.001f * static_cast<float>(fs);
    const bool  isTapeMod  = (mode == DelayMode::TapeEcho || mode == DelayMode::MultiHead);

    const int revSliceLen = std::clamp(static_cast<int>(std::round(targetSmpL)), 512, std::max(512, revBufSize - 32));
    const float revInc    = 1.0f / static_cast<float>(revSliceLen);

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
        const float modVal   = modSmooth.getNextValue();
        const float spdVal   = spreadSmooth.getNextValue();
        const float duckAmt  = duckAmtSmooth.getNextValue();

        // Quadrature stereo modulation offset (L = sin, R = cos -> wide, musical 3D motion; 0% = strictly 0.0)
        float modOffL = 0.0f;
        float modOffR = 0.0f;
        if (modVal > 0.001f)
        {
            const float depthSmp = modVal * maxModSmp;
            float sL = std::sin(lfoPhase);
            float sR = std::cos(lfoPhase);
            if (isTapeMod)
            {
                sL = 0.82f * sL + 0.18f * std::sin(flutterPhase);
                sR = 0.82f * sR + 0.18f * std::cos(flutterPhase);
            }
            modOffL = sL * depthSmp;
            modOffR = sR * depthSmp;
        }
        lfoPhase += lfoInc;
        if (lfoPhase >= juce::MathConstants<float>::twoPi) lfoPhase -= juce::MathConstants<float>::twoPi;
        flutterPhase += flutterInc;
        if (flutterPhase >= juce::MathConstants<float>::twoPi) flutterPhase -= juce::MathConstants<float>::twoPi;

        const float dCurL = std::clamp(curTapSamplesL + modOffL, 8.0f, maxSafeSmp);
        const float dCurR = std::clamp(curTapSamplesR + modOffR, 8.0f, maxSafeSmp);

        float tapL = 0.0f;
        float tapR = 0.0f;

        // ---------------------------------------------------------------------
        // 1. Read strictly pitch-locked delay tap(s) (ZERO LFO / ZERO modulation!)
        // ---------------------------------------------------------------------
        if (mode == DelayMode::Reverse)
        {
            // Pitch-locked dual-head crossfaded backward echo
            const float prevRevL = revBufL[static_cast<size_t>(revWritePos)];
            const float prevRevR = revBufR[static_cast<size_t>(revWritePos)];
            (void) prevRevL; (void) prevRevR;

            const float pA = revPhase;
            const float pB = (revPhase + 0.5f >= 1.0f) ? (revPhase - 0.5f) : (revPhase + 0.5f);
            const float wA = hannWindow(pA);
            const float wB = hannWindow(pB);

            const int offA = static_cast<int>(pA * static_cast<float>(revSliceLen));
            const int offB = static_cast<int>(pB * static_cast<float>(revSliceLen));
            // Read backwards from current write head: as phase increases 0->1, read index steps backwards!
            int idxA = revWritePos - 1 - (offA * 2 % revSliceLen);
            int idxB = revWritePos - 1 - (offB * 2 % revSliceLen);
            while (idxA < 0) idxA += revBufSize;
            while (idxB < 0) idxB += revBufSize;
            idxA %= revBufSize;
            idxB %= revBufSize;

            tapL = revBufL[static_cast<size_t>(idxA)] * wA + revBufL[static_cast<size_t>(idxB)] * wB;
            tapR = revBufR[static_cast<size_t>(idxA)] * wA + revBufR[static_cast<size_t>(idxB)] * wB;

            revPhase += revInc;
            if (revPhase >= 1.0f) revPhase -= 1.0f;

            // Keep main delay lines advancing cleanly so mode switches stay seamless
            delayLineL.popSample(0, curTapSamplesL, true);
            delayLineR.popSample(0, curTapSamplesR, true);
            tapXfade.skip(1);
        }
        else if (mode == DelayMode::MultiHead)
        {
            // Binson Echorec 4-Head Drum Echo: 4 rhythmic tap heads (0.25x, 0.50x, 0.75x, 1.00x)
            const float dFullL = dCurL;
            const float dFullR = dCurR;
            const float h1L = delayLineL.popSample(0, std::max(4.0f, dFullL * 0.25f), false);
            const float h2L = delayLineL.popSample(0, std::max(4.0f, dFullL * 0.50f), false);
            const float h3L = delayLineL.popSample(0, std::max(4.0f, dFullL * 0.75f), false);
            const float h4L = delayLineL.popSample(0, std::max(4.0f, dFullL),         true);

            const float h1R = delayLineR.popSample(0, std::max(4.0f, dFullR * 0.25f), false);
            const float h2R = delayLineR.popSample(0, std::max(4.0f, dFullR * 0.50f), false);
            const float h3R = delayLineR.popSample(0, std::max(4.0f, dFullR * 0.75f), false);
            const float h4R = delayLineR.popSample(0, std::max(4.0f, dFullR),         true);

            // Stereo drum head weighting (percussive clarity + lush rhythmic cascade)
            tapL = 0.42f * h1L + 0.28f * h2L + 0.44f * h3L + 0.34f * h4L;
            tapR = 0.28f * h1R + 0.44f * h2R + 0.28f * h3R + 0.46f * h4R;
            tapXfade.skip(1);
        }
        else if (tapXfade.isSmoothing())
        {
            const float xf   = tapXfade.getNextValue();
            const float dOldL = std::clamp(oldTapSamplesL + modOffL, 8.0f, maxSafeSmp);
            const float dOldR = std::clamp(oldTapSamplesR + modOffR, 8.0f, maxSafeSmp);
            const float oldL = delayLineL.popSample(0, dOldL, false);
            const float newL = delayLineL.popSample(0, dCurL, true);
            const float oldR = delayLineR.popSample(0, dOldR, false);
            const float newR = delayLineR.popSample(0, dCurR, true);
            tapL = oldL * (1.0f - xf) + newL * xf;
            tapR = oldR * (1.0f - xf) + newR * xf;
        }
        else
        {
            tapL = delayLineL.popSample(0, dCurL, true);
            tapR = delayLineR.popSample(0, dCurR, true);
        }

        // ---------------------------------------------------------------------
        // 2. Feedback tone shaping & per-model circuit character (ZERO LFO!)
        // ---------------------------------------------------------------------
        float filtL = highCutL.processSample(lowCutL.processSample(tapL));
        float filtR = highCutR.processSample(lowCutR.processSample(tapR));

        switch (mode)
        {
            case DelayMode::Digital:
            case DelayMode::DualStereo:
            case DelayMode::PingPong:
            case DelayMode::Ducking:
            case DelayMode::Reverse:
                // Crystal-clear studio transparency with gentle runaway guard
                filtL = fastTanh(filtL * 0.75f) * (1.0f / 0.75f);
                filtR = fastTanh(filtR * 0.75f) * (1.0f / 0.75f);
                break;

            case DelayMode::AnalogBbd:
                // BOSS DM-2: dark progressive BBD damping (~2.85 kHz) + warm soft-saturation per repeat
                filtL = bbdDampL.processSample(fastTanh(filtL * 1.28f) * (1.0f / 1.18f));
                filtR = bbdDampR.processSample(fastTanh(filtR * 1.28f) * (1.0f / 1.18f));
                break;

            case DelayMode::TapeEcho:
                // EP-3 / RE-201: tight 120 Hz HPF + velvety upper-mid warmth + magnetic saturation (pitch-locked!)
                filtL = tapeRollL.processSample(tapeWarmL.processSample(tapeHpfL.processSample(
                            fastTanh(filtL * 1.35f) * (1.0f / 1.22f))));
                filtR = tapeRollR.processSample(tapeWarmR.processSample(tapeHpfR.processSample(
                            fastTanh(filtR * 1.35f) * (1.0f / 1.22f))));
                break;

            case DelayMode::MultiHead:
                // Binson Echorec magnetic drum sheen: punchy, slightly saturated harmonic sparkle
                filtL = fastTanh(filtL * 1.18f) * (1.0f / 1.12f);
                filtR = fastTanh(filtR * 1.18f) * (1.0f / 1.12f);
                break;

            default:
                break;
        }

        // ---------------------------------------------------------------------
        // 3. Feedback routing per topology
        // ---------------------------------------------------------------------
        float writeL = 0.0f;
        float writeR = 0.0f;

        if (mode == DelayMode::PingPong)
        {
            const float monoSend = 0.5f * (inL + inR) * sendG;
            writeL = monoSend + filtR * fbVal;
            writeR = filtL * fbVal;
        }
        else if (mode == DelayMode::DualStereo)
        {
            // Signature Dual Stereo: independent Line A (L) & Line B (R) with balanced decay
            const float monoOrL = inL * sendG;
            const float monoOrR = inR * sendG;
            writeL = monoOrL + filtL * fbVal;
            writeR = monoOrR + filtR * fbVal;
        }
        else
        {
            writeL = inL * sendG + filtL * fbVal;
            writeR = inR * sendG + filtR * fbVal;
        }

        // Runaway protection safety ceiling
        writeL = fastTanh(writeL * 0.70f) * (1.0f / 0.70f);
        writeR = fastTanh(writeR * 0.70f) * (1.0f / 0.70f);

        delayLineL.pushSample(0, writeL);
        delayLineR.pushSample(0, writeR);

        // Keep reverse circular buffer fed cleanly
        revBufL[static_cast<size_t>(revWritePos)] = writeL;
        revBufR[static_cast<size_t>(revWritePos)] = writeR;
        if (++revWritePos >= revBufSize) revWritePos = 0;

        // ---------------------------------------------------------------------
        // 4. Stereo Spread Matrix (0% = centered mono, 100% = full L/R width)
        // ---------------------------------------------------------------------
        const float midWet  = 0.5f * (filtL + filtR);
        const float sideWet = 0.5f * (filtL - filtR) * spdVal;
        float wetOutL = midWet + sideWet;
        float wetOutR = midWet - sideWet;

        // ---------------------------------------------------------------------
        // 5. Clean-DI Dynamic Ducking (ALL models; extra-responsive in DUCKING mode!)
        // ---------------------------------------------------------------------
        float duckGain = 1.0f;
        if (duckAmt > 0.001f)
        {
            const float envIn = (cleanSidechainEnv != nullptr)
                ? cleanSidechainEnv[i]
                : (0.5f * (std::abs(inL) + std::abs(inR)));
            const float c = (envIn > duckEnv) ? duckAttackCoeff : duckRelCoeff;
            duckEnv = envIn + c * (duckEnv - envIn);

            const float sens   = (mode == DelayMode::Ducking) ? 20.0f : 14.0f;
            const float normEnv = std::clamp(duckEnv * sens, 0.0f, 1.0f);
            const float grDb   = -18.0f * duckAmt * normEnv;
            worstDuckGrDb = std::min(worstDuckGrDb, grDb);
            duckGain = juce::Decibels::decibelsToGain(grDb);
        }
        else
        {
            duckEnv *= duckRelCoeff;
        }

        // Strymon/Boutique Mix taper: Dry stays 100% intact up to 50%, then gently yields
        const float dryGain = (mixVal <= 0.5f) ? 1.0f : (1.0f - (mixVal - 0.5f) * 2.0f);
        if (smartGain) duckGain=std::min(duckGain,smartGain->duck()[i]);
        const float wetGain = std::min(1.0f, mixVal * 2.0f) * wetGateG * duckGain * (smartGain ? smartGain->wet(i) : 1.f);

        const float outWetL = wetOutL * wetGain;
        const float outWetR = wetOutR * wetGain;
        blockWetPeak = std::max(blockWetPeak, std::max(std::abs(outWetL), std::abs(outWetR)));

        left[i]  = inL * dryGain + outWetL;
        right[i] = inR * dryGain + outWetR;
    }

    if (smartGain) smartGain->echo(blockWetPeak,lfoPhase);
    duckEnv = flushDenormal(duckEnv);
    if (!secondarySlot)
        state.delayDuckGrDb.store(std::clamp(worstDuckGrDb, -18.0f, 0.0f), std::memory_order_relaxed);

    // Trails Auto-Sleep detector: 500 ms below -90 dBFS -> 0% CPU sleep!
    if (!enabled && trails)
    {
        if (blockWetPeak < 3.162e-5f) // -90 dBFS
        {
            silentTailSamples += numSamples;
            if (silentTailSamples >= sleepThresholdSamples)
            {
                reset();
                trailsAutoSleeping = true;
                currentlyActive    = false;
            }
        }
        else
        {
            silentTailSamples = 0;
        }
    }
}

} // namespace worship
