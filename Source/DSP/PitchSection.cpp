#include "DSP/PitchSection.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
constexpr float kVoiceActiveThreshold = 0.0005f;
}

void PitchSection::prepare(double sampleRate, int maxBlockSize)
{
    fs       = std::max(8000.0, sampleRate);
    maxBlock = std::max(64, maxBlockSize);

    dryScratch.assign(static_cast<size_t>(maxBlock), 0.0f);
    voiceScratch.assign(static_cast<size_t>(maxBlock), 0.0f);
    pitchedSumScratch.assign(static_cast<size_t>(maxBlock), 0.0f);

    // Ultra-low-latency live guitar polyphony tuning (native fast radix-2/3/5 FFT sizes):
    // At 48 kHz:
    //   POG    ULTRA -> block=1024, interval=256 (21.3 ms wet bloom; Dry is ALWAYS 0.0 ms!)
    //   POG BALANCED -> block=768,  interval=256 (16.0 ms wet bloom, 50% snappier!)
    //   Whammy ULTRA -> block=640,  interval=160 (13.3 ms active bend; 0.0 ms at heel +0.0 st!)
    //   Whammy   BAL -> block=512,  interval=160 (10.7 ms active bend — 50% less latency!)
    const double srScale        = fs / 48000.0;
    const int pogBlock          = std::max(512, static_cast<int>(std::round(1024.0 * srScale)));
    const int pogBlockBal       = std::max(512, static_cast<int>(std::round(768.0  * srScale)));
    const int pogInterval       = std::max(128, static_cast<int>(std::round(256.0  * srScale)));
    const int pogIntervalBal    = std::max(128, static_cast<int>(std::round(256.0  * srScale)));
    const int whammyBlock       = std::max(384, static_cast<int>(std::round(640.0  * srScale)));
    const int whammyBlockBal    = std::max(384, static_cast<int>(std::round(512.0  * srScale)));
    const int whammyInterval    = std::max(96,  static_cast<int>(std::round(160.0  * srScale)));
    const int whammyIntervalBal = std::max(96,  static_cast<int>(std::round(160.0  * srScale)));

    pogSubStretch.configure(1, pogBlock, pogInterval, false);
    pogUp1Stretch.configure(1, pogBlock, pogInterval, false);
    pogUp2Stretch.configure(1, pogBlock, pogInterval, false);
    pogSubStretchBal.configure(1, pogBlockBal, pogIntervalBal, false);
    pogUp1StretchBal.configure(1, pogBlockBal, pogIntervalBal, false);
    pogUp2StretchBal.configure(1, pogBlockBal, pogIntervalBal, false);

    pogSubStretch.setTransposeSemitones(-12.0f, 0.25f);
    pogUp1Stretch.setTransposeSemitones(+12.0f, 0.25f);
    pogUp2Stretch.setTransposeSemitones(+24.0f, 0.25f);
    pogSubStretchBal.setTransposeSemitones(-12.0f, 0.25f);
    pogUp1StretchBal.setTransposeSemitones(+12.0f, 0.25f);
    pogUp2StretchBal.setTransposeSemitones(+24.0f, 0.25f);

    whammyStretch.configure(1, whammyBlock, whammyInterval, false);
    whammyStretch.setTransposeSemitones(0.0f, 0.25f);
    whammyStretchBal.configure(1, whammyBlockBal, whammyIntervalBal, false);
    whammyStretchBal.setTransposeSemitones(0.0f, 0.25f);

    // Clickless 12 ms bypass crossfades + 10 ms zero-shift heel bypass crossfade
    pogBypass.prepare(fs, 0.012);
    whammyBypass.prepare(fs, 0.012);
    whammyShiftFade.prepare(fs, 0.010);
    whammyShiftFade.reset(false);

    pogDrySmooth.reset(fs, 0.015);
    pogSubSmooth.reset(fs, 0.015);
    pogUp1Smooth.reset(fs, 0.015);
    pogUp2Smooth.reset(fs, 0.015);
    pogToneSmooth.reset(fs, 0.018);
    pogToneSmooth.setCurrentAndTargetValue(4500.0f);

    whammyPosSmooth.reset(fs, 0.018);
    whammyMixSmooth.reset(fs, 0.015);

    // Sub (-1 Oct) tight low-end guard (55 Hz Butterworth HPF)
    pogSubHpf.setHighPass(fs, 55.0, 0.7071);

    // Musical 2-pole (12 dB/oct) StateVariableTPTFilter LPF on summed wet octaves
    juce::dsp::ProcessSpec svfSpec;
    svfSpec.sampleRate       = fs;
    svfSpec.maximumBlockSize = static_cast<juce::uint32>(maxBlock);
    svfSpec.numChannels      = 1;
    pogToneSvf.prepare(svfSpec);
    pogToneSvf.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
    pogToneSvf.setResonance(0.7071f);
    pogToneSvf.setCutoffFrequency(4500.0f);

    // Swell onset detector time constants
    swellFastAtkC = static_cast<float>(std::exp(-1.0 / (0.003 * fs)));
    swellFastRelC = static_cast<float>(std::exp(-1.0 / (0.045 * fs)));
    swellSlowRelC = static_cast<float>(std::exp(-1.0 / (0.280 * fs)));

    reset();
}

void PitchSection::reset() noexcept
{
    pogSubStretch.reset();
    pogUp1Stretch.reset();
    pogUp2Stretch.reset();
    pogSubStretchBal.reset();
    pogUp1StretchBal.reset();
    pogUp2StretchBal.reset();
    whammyStretch.reset();
    whammyStretchBal.reset();

    pogSubHpf.reset();
    pogToneSvf.reset();

    pogWasBypassed        = true;
    subVoiceActive        = false;
    up1VoiceActive        = false;
    up2VoiceActive        = false;
    whammyWasBypassed     = true;
    whammyHeelBypassed    = true;
    pogUsingBalanced      = false;
    whammyUsingBalanced   = false;
    pogCurrentlyActive    = false;
    whammyCurrentlyActive = false;
    whammyShiftingNow     = false;
    whammyShiftFade.reset(false);

    swellFastEnv    = 0.0f;
    swellSlowEnv    = 0.0f;
    swellGain       = 1.0f;
    swellNoteActive = false;
}

float PitchSection::getPogVoiceLatencyMs() const noexcept
{
    const auto& st = pogUsingBalanced ? pogSubStretchBal : pogSubStretch;
    const int samples = st.inputLatency() + st.outputLatency();
    return static_cast<float>((static_cast<double>(samples) / std::max(8000.0, fs)) * 1000.0);
}

float PitchSection::getWhammyLatencyMs() const noexcept
{
    if (!whammyShiftingNow)
        return 0.0f;
    const auto& st = whammyUsingBalanced ? whammyStretchBal : whammyStretch;
    const int samples = st.inputLatency() + st.outputLatency();
    return static_cast<float>((static_cast<double>(samples) / std::max(8000.0, fs)) * 1000.0);
}

float PitchSection::getWhammyMaxSemitones(WhammyMode mode) noexcept
{
    switch (mode)
    {
        case WhammyMode::Up1Oct:   return +12.0f;
        case WhammyMode::Up2Oct:   return +24.0f;
        case WhammyMode::Down1Oct: return -12.0f;
        case WhammyMode::Up5th:    return +7.0f;
        case WhammyMode::DiveBomb: return -24.0f;
        default:                   return +12.0f;
    }
}

void PitchSection::processPog(float* monoSamples, int numSamples, RigState& state) noexcept
{
    const bool autoProtect = state.autoProtectTripped.load(std::memory_order_relaxed);
    const bool enabled = state.pogEnabled.load(std::memory_order_relaxed) && !autoProtect;
    pogBypass.setEngaged(enabled);

    // CRITICAL ZERO-LATENCY BYPASS: 0 samples latency, 0% pitch-shifter CPU
    if (pogBypass.isFullyBypassed())
    {
        pogWasBypassed     = true;
        pogCurrentlyActive = false;
        return;
    }

    pogCurrentlyActive = true;
    const bool wantBalanced = (state.audioQualityMode.load(std::memory_order_relaxed) == static_cast<int>(AudioQualityMode::Balanced));
    auto& subStretch = wantBalanced ? pogSubStretchBal : pogSubStretch;
    auto& up1Stretch = wantBalanced ? pogUp1StretchBal : pogUp1Stretch;
    auto& up2Stretch = wantBalanced ? pogUp2StretchBal : pogUp2Stretch;

    if (pogWasBypassed || wantBalanced != pogUsingBalanced)
    {
        pogWasBypassed   = false;
        pogUsingBalanced = wantBalanced;
        subStretch.reset();
        up1Stretch.reset();
        up2Stretch.reset();
        pogSubHpf.reset();
        pogToneSvf.reset();
        subVoiceActive = false;
        up1VoiceActive = false;
        up2VoiceActive = false;
    }

    const int n = std::min(numSamples, maxBlock);
    juce::FloatVectorOperations::copy(dryScratch.data(), monoSamples, n);

    const float dryTarget  = std::clamp(state.pogDry.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float subTarget  = std::clamp(state.pogSubOct.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float up1Target  = std::clamp(state.pogOctUp.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float up2Target  = std::clamp(state.pogOct2Up.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float toneHz     = std::clamp(state.pogToneHz.load(std::memory_order_relaxed), 800.0f, 14000.0f);
    const float attackMs   = std::clamp(state.pogAttackMs.load(std::memory_order_relaxed), 0.0f, 800.0f);
    const bool  swellAll   = state.pogSwellAll.load(std::memory_order_relaxed);

    pogDrySmooth.setTargetValue(dryTarget);
    pogSubSmooth.setTargetValue(subTarget);
    pogUp1Smooth.setTargetValue(up1Target);
    pogUp2Smooth.setTargetValue(up2Target);
    pogToneSmooth.setTargetValue(toneHz);

    juce::FloatVectorOperations::clear(pitchedSumScratch.data(), n);

    float* inArr[1]  = { dryScratch.data() };
    float* outArr[1] = { voiceScratch.data() };

    // Voice 1: Sub Octave (-12 st) + 55 Hz tight low-end HPF (lazy CPU gating < 0.0005f)
    const bool wantSub = (subTarget >= kVoiceActiveThreshold || pogSubSmooth.getCurrentValue() >= kVoiceActiveThreshold);
    if (wantSub)
    {
        if (!subVoiceActive)
        {
            subStretch.reset();
            pogSubHpf.reset();
            subVoiceActive = true;
        }
        subStretch.process(inArr, n, outArr, n);
        for (int i = 0; i < n; ++i)
        {
            const float tightSub = pogSubHpf.processSample(voiceScratch[static_cast<size_t>(i)]);
            pitchedSumScratch[static_cast<size_t>(i)] += tightSub * pogSubSmooth.getNextValue() * 0.72f;
        }
    }
    else
    {
        subVoiceActive = false;
        pogSubSmooth.skip(n);
    }

    // Voice 2: Octave Up (+12 st)
    const bool wantUp1 = (up1Target >= kVoiceActiveThreshold || pogUp1Smooth.getCurrentValue() >= kVoiceActiveThreshold);
    if (wantUp1)
    {
        if (!up1VoiceActive)
        {
            up1Stretch.reset();
            up1VoiceActive = true;
        }
        up1Stretch.process(inArr, n, outArr, n);
        for (int i = 0; i < n; ++i)
            pitchedSumScratch[static_cast<size_t>(i)] += voiceScratch[static_cast<size_t>(i)] * pogUp1Smooth.getNextValue() * 0.72f;
    }
    else
    {
        up1VoiceActive = false;
        pogUp1Smooth.skip(n);
    }

    // Voice 3: +2 Octave (+24 st)
    const bool wantUp2 = (up2Target >= kVoiceActiveThreshold || pogUp2Smooth.getCurrentValue() >= kVoiceActiveThreshold);
    if (wantUp2)
    {
        if (!up2VoiceActive)
        {
            up2Stretch.reset();
            up2VoiceActive = true;
        }
        up2Stretch.process(inArr, n, outArr, n);
        for (int i = 0; i < n; ++i)
            pitchedSumScratch[static_cast<size_t>(i)] += voiceScratch[static_cast<size_t>(i)] * pogUp2Smooth.getNextValue() * 0.48f;
    }
    else
    {
        up2VoiceActive = false;
        pogUp2Smooth.skip(n);
    }

    // Sensible gain staging so stacking Dry + Sub + +1 + +2 never unexpectedly slams downstream drives
    const float wetWeight = subTarget * 0.72f + up1Target * 0.72f + up2Target * 0.48f;
    const float sumTrim   = 1.0f / std::sqrt(std::max(1.0f, dryTarget * dryTarget + 0.55f * wetWeight * wetWeight));

    // Musical Slow Attack / Worship Swell Envelope (0..800 ms, concave/S-curve)
    const bool  swellActive   = (attackMs > 5.0f);
    const float swellStep     = swellActive ? (1.0f / std::max(1.0f, static_cast<float>(attackMs * 0.001 * fs))) : 1.0f;
    constexpr float kOnsetAbs = 0.0042f; // ~ -47.5 dBFS note trigger threshold
    constexpr float kQuietAbs = 0.0014f; // ~ -57 dBFS re-arm threshold

    const bool toneMoving = pogToneSmooth.isSmoothing();
    if (!toneMoving)
        pogToneSvf.setCutoffFrequency(pogToneSmooth.getCurrentValue());

    for (int i = 0; i < n; ++i)
    {
        const float dry = dryScratch[static_cast<size_t>(i)];

        // 2-pole (12 dB/oct) StateVariableTPTFilter LPF on wet octave sum ONLY (keeps Dry 0 ms & sparkling!)
        // Update SVF cutoff at control-rate (every 8 samples) ONLY while knob is moving (0 std::tan() when static!)
        if (toneMoving && ((i & 7) == 0))
            pogToneSvf.setCutoffFrequency(pogToneSmooth.skip(std::min(8, n - i)));
        const float pitched = pogToneSvf.processSample(0, pitchedSumScratch[static_cast<size_t>(i)]);

        float envGain = 1.0f;
        if (swellActive)
        {
            const float rect = std::abs(dry);
            const float fc   = (rect > swellFastEnv) ? swellFastAtkC : swellFastRelC;
            swellFastEnv = rect + fc * (swellFastEnv - rect);
            swellSlowEnv = rect + swellSlowRelC * (swellSlowEnv - rect);

            if (!swellNoteActive && swellFastEnv > kOnsetAbs)
            {
                swellNoteActive = true;
                swellGain = 0.0f;
            }
            else if (swellNoteActive && swellFastEnv > kOnsetAbs * 2.4f && swellFastEnv > swellSlowEnv * 2.3f && swellGain > 0.65f)
            {
                // New chord strum while previous sustain still rings -> smoothly re-swell
                swellGain = 0.0f;
            }
            else if (swellNoteActive && swellFastEnv < kQuietAbs)
            {
                swellNoteActive = false;
            }

            if (swellNoteActive)
                swellGain = std::min(1.0f, swellGain + swellStep);
            else
                swellGain *= 0.9992f;

            // Smooth S-curve violin/pad swell shape (zero-trig cubic Hermite smoothstep!)
            envGain = swellGain * swellGain * (3.0f - 2.0f * swellGain);
        }
        else
        {
            swellGain = 1.0f;
            swellNoteActive = false;
        }

        const float dryLvl = pogDrySmooth.getNextValue();
        // Swell Mode: Wet Only (default: instant pick attack on Dry + blooming octave pad!) vs All (auto-volume violin swell)
        const float pogOut = swellAll
            ? ((dry * dryLvl + pitched) * envGain * sumTrim)
            : ((dry * dryLvl + pitched * envGain) * sumTrim);

        const float bypassWet = pogBypass.getNextWetGain();
        monoSamples[i] = dry + bypassWet * (pogOut - dry);
    }

    swellFastEnv = flushDenormal(swellFastEnv);
    swellSlowEnv = flushDenormal(swellSlowEnv);
    swellGain    = flushDenormal(swellGain);
}

void PitchSection::processWhammy(float* monoSamples, int numSamples, RigState& state) noexcept
{
    const auto  mode    = static_cast<WhammyMode>(std::clamp(state.whammyMode.load(std::memory_order_relaxed), 0, 4));
    const float maxSemi = getWhammyMaxSemitones(mode);
    const float pos     = std::clamp(state.whammyPosition.load(std::memory_order_relaxed), 0.0f, 1.0f);

    const bool autoProtect = state.autoProtectTripped.load(std::memory_order_relaxed);
    const bool enabled = state.whammyEnabled.load(std::memory_order_relaxed) && !autoProtect;
    whammyBypass.setEngaged(enabled);

    // CRITICAL ZERO-LATENCY BYPASS: 0 samples latency, 0% pitch-shifter CPU
    if (whammyBypass.isFullyBypassed())
    {
        whammyWasBypassed     = true;
        whammyHeelBypassed    = true;
        whammyCurrentlyActive = false;
        whammyShiftingNow     = false;
        whammyShiftFade.reset(false);
        whammyPosSmooth.setCurrentAndTargetValue(pos);
        state.whammySemitones.store(pos * maxSemi, std::memory_order_relaxed);
        return;
    }

    const int n = std::min(numSamples, maxBlock);
    const float mix = std::clamp(state.whammyMix.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float targetSemi = pos * maxSemi;
    const float curSmoothSemi = whammyPosSmooth.getCurrentValue() * maxSemi;

    // SMART ZERO-SHIFT HEEL BYPASS:
    // When Whammy is ON but Treadle is parked at 0% (+0.0 st) or Mix == 0%,
    // smoothly crossfade to 0-latency dry passthrough (0.0 ms added latency, 0% FFT CPU)!
    const bool wantShift = whammyHeelBypassed
        ? (std::abs(targetSemi) >= 0.05f && mix >= 0.005f)
        : (std::abs(targetSemi) >= 0.02f || std::abs(curSmoothSemi) >= 0.03f) && (mix >= 0.005f);
    whammyShiftFade.setEngaged(wantShift);

    if (whammyShiftFade.isFullyBypassed())
    {
        whammyHeelBypassed    = true;
        whammyCurrentlyActive = false;
        whammyShiftingNow     = false;
        whammyBypass.skip(n);
        whammyPosSmooth.setCurrentAndTargetValue(pos);
        whammyMixSmooth.setCurrentAndTargetValue(mix);
        state.whammySemitones.store(targetSemi, std::memory_order_relaxed);
        return;
    }

    whammyCurrentlyActive = true;
    whammyShiftingNow     = true;
    const bool wantBalanced = (state.audioQualityMode.load(std::memory_order_relaxed) == static_cast<int>(AudioQualityMode::Balanced));
    auto& activeWhammy = wantBalanced ? whammyStretchBal : whammyStretch;

    if (whammyWasBypassed || whammyHeelBypassed || wantBalanced != whammyUsingBalanced)
    {
        whammyWasBypassed   = false;
        whammyHeelBypassed  = false;
        whammyUsingBalanced = wantBalanced;
        activeWhammy.reset();
    }

    juce::FloatVectorOperations::copy(dryScratch.data(), monoSamples, n);

    whammyPosSmooth.setTargetValue(pos);
    whammyMixSmooth.setTargetValue(mix);

    // Sub-block updates (64 samples = 1.33 ms @ 48 kHz) make expression/wheel sweeps liquid smooth
    constexpr int kSubBlock = 64;
    int offset = 0;
    float lastSemitones = targetSemi;
    while (offset < n)
    {
        const int sub = std::min(n - offset, kSubBlock);
        const float smoothPos = whammyPosSmooth.skip(sub);
        lastSemitones = smoothPos * maxSemi;

        activeWhammy.setTransposeSemitones(lastSemitones, 0.25f);

        float* inArr[1]  = { dryScratch.data() + offset };
        float* outArr[1] = { voiceScratch.data() + offset };
        activeWhammy.process(inArr, sub, outArr, sub);

        offset += sub;
    }

    state.whammySemitones.store(lastSemitones, std::memory_order_relaxed);

    for (int i = 0; i < n; ++i)
    {
        const float dry       = dryScratch[static_cast<size_t>(i)];
        const float wetSig    = voiceScratch[static_cast<size_t>(i)];
        const float m         = whammyMixSmooth.getNextValue();
        const float shiftWet  = whammyShiftFade.getNextWetGain();
        const float bypassWet = whammyBypass.getNextWetGain();
        const float effWet    = m * shiftWet * bypassWet;
        monoSamples[i] = dry + effWet * (wetSig - dry);
    }
}

void PitchSection::process(float* monoSamples, int numSamples, RigState& state) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    processPog(monoSamples, numSamples, state);
    processWhammy(monoSamples, numSamples, state);
}

} // namespace worship
