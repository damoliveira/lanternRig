#include "DSP/PitchSection.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
constexpr float kVoiceActiveThreshold = 0.0005f;
constexpr float kPogTonalityLimit     = 0.18f;

// Transparent soft-knee safety limiter: strictly linear (unity) below +/-0.85,
// smoothly approaching +/-0.98 ceiling so stacked polyphonic chords never digitally clip.
inline float softSafetyLimit(float x) noexcept
{
    constexpr float kKnee = 0.85f;
    constexpr float kHead = 0.13f;
    const float a = std::abs(x);
    if (a <= kKnee)
        return x;
    const float limited = kKnee + kHead * std::tanh((a - kKnee) / kHead);
    return (x >= 0.0f) ? limited : -limited;
}

inline double computeSubPostLpfHz(float toneHz) noexcept
{
    // Maps pogToneHz (800..14000 Hz) musically into 1800..3200 Hz for tight, non-flubby Sub (-1 Oct)
    const float t = std::clamp((toneHz - 800.0f) / (14000.0f - 800.0f), 0.0f, 1.0f);
    return 1800.0 + 1400.0 * static_cast<double>(t);
}
}

void PitchSection::prepare(double sampleRate, int maxBlockSize)
{
    fs       = std::max(8000.0, sampleRate);
    maxBlock = std::max(64, maxBlockSize);

    dryScratch.assign(static_cast<size_t>(maxBlock), 0.0f);
    preFilterScratch.assign(static_cast<size_t>(maxBlock), 0.0f);
    voiceScratch.assign(static_cast<size_t>(maxBlock), 0.0f);
    pitchedSumScratch.assign(static_cast<size_t>(maxBlock), 0.0f);

    // Spectral-coherent polyphonic guitar STFT sizing (Dry ALWAYS stays at 0.0 ms latency!):
    // At 48 kHz:
    //   POG    ULTRA -> block=2048, interval=512 (23.4 Hz bin resolution -> clean chords & low E!)
    //   POG BALANCED -> block=1536, interval=384 (31.25 Hz bin resolution -> snappy & stable!)
    //   Whammy ULTRA -> block=640,  interval=160 (13.3 ms active bend; 0.0 ms at heel +0.0 st!)
    //   Whammy   BAL -> block=512,  interval=160 (10.7 ms active bend — 50% less latency!)
    const double srScale        = fs / 48000.0;
    const int pogBlock          = std::max(1024, static_cast<int>(std::round(2048.0 * srScale)));
    const int pogBlockBal       = std::max(768,  static_cast<int>(std::round(1536.0 * srScale)));
    const int pogInterval       = std::max(256,  static_cast<int>(std::round(512.0  * srScale)));
    const int pogIntervalBal    = std::max(192,  static_cast<int>(std::round(384.0  * srScale)));
    const int whammyBlock       = std::max(384,  static_cast<int>(std::round(640.0  * srScale)));
    const int whammyBlockBal    = std::max(384,  static_cast<int>(std::round(512.0  * srScale)));
    const int whammyInterval    = std::max(96,   static_cast<int>(std::round(160.0  * srScale)));
    const int whammyIntervalBal = std::max(96,   static_cast<int>(std::round(160.0  * srScale)));

    pogSubStretch.configure(1, pogBlock, pogInterval, false);
    pogUp1Stretch.configure(1, pogBlock, pogInterval, false);
    pogUp2Stretch.configure(1, pogBlock, pogInterval, false);
    pogSubStretchBal.configure(1, pogBlockBal, pogIntervalBal, false);
    pogUp1StretchBal.configure(1, pogBlockBal, pogIntervalBal, false);
    pogUp2StretchBal.configure(1, pogBlockBal, pogIntervalBal, false);

    // Subtle organic POG2-style detune on upper octaves (+4c on +1 Oct, -6c on +2 Oct)
    // eliminates sterile phase-locking/comb-filtering against dry harmonics while keeping Sub dead-on!
    pogSubStretch.setTransposeSemitones(-12.0f, kPogTonalityLimit);
    pogUp1Stretch.setTransposeSemitones(+12.04f, kPogTonalityLimit);
    pogUp2Stretch.setTransposeSemitones(+23.94f, kPogTonalityLimit);
    pogSubStretchBal.setTransposeSemitones(-12.0f, kPogTonalityLimit);
    pogUp1StretchBal.setTransposeSemitones(+12.04f, kPogTonalityLimit);
    pogUp2StretchBal.setTransposeSemitones(+23.94f, kPogTonalityLimit);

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
    pogAttackSmooth.reset(fs, 0.020);
    pogAttackSmooth.setCurrentAndTargetValue(0.0f);
    pogTrimSmooth.reset(fs, 0.015);
    pogTrimSmooth.setCurrentAndTargetValue(1.0f);

    whammyPosSmooth.reset(fs, 0.018);
    whammyMixSmooth.reset(fs, 0.015);

    // Anti-alias pre-LPFs (prevent upper-harmonic folding & pick click inside STFT voices)
    pogSubPreLpf.setLowPass(fs, 3200.0, 0.7071);
    pogUp1PreLpf.setLowPass(fs, 6500.0, 0.7071);
    pogUp2PreLpf.setLowPass(fs, 4200.0, 0.7071);

    // Sub (-1 Oct) tight band shaping: 42 Hz HPF (no sub mud) + 1.8-3.2 kHz musical LPF
    pogSubHpf.setHighPass(fs, 42.0, 0.7071);
    pogSubPostLpf.setLowPass(fs, computeSubPostLpfHz(4500.0f), 0.7071);

    // Per-voice musical 2-pole (12 dB/oct) StateVariableTPTFilter LPFs on +1 Oct & +2 Oct
    juce::dsp::ProcessSpec svfSpec;
    svfSpec.sampleRate       = fs;
    svfSpec.maximumBlockSize = static_cast<juce::uint32>(maxBlock);
    svfSpec.numChannels      = 1;

    pogUp1PostSvf.prepare(svfSpec);
    pogUp1PostSvf.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
    pogUp1PostSvf.setResonance(0.65f);
    pogUp1PostSvf.setCutoffFrequency(4500.0f);

    pogUp2PostSvf.prepare(svfSpec);
    pogUp2PostSvf.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
    pogUp2PostSvf.setResonance(0.62f);
    pogUp2PostSvf.setCutoffFrequency(3240.0f);
    lastAppliedToneHz = 4500.0f;

    // Swell onset detector & click-free downward re-trigger slew (~4 ms)
    swellFastAtkC  = static_cast<float>(std::exp(-1.0 / (0.003 * fs)));
    swellFastRelC  = static_cast<float>(std::exp(-1.0 / (0.045 * fs)));
    swellSlowRelC  = static_cast<float>(std::exp(-1.0 / (0.280 * fs)));
    swellDownSlewC = static_cast<float>(std::exp(-1.0 / (0.004 * fs)));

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

    pogSubPreLpf.reset();
    pogUp1PreLpf.reset();
    pogUp2PreLpf.reset();
    pogSubHpf.reset();
    pogSubPostLpf.reset();
    pogUp1PostSvf.reset();
    pogUp2PostSvf.reset();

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
    swellOutSmooth  = 1.0f;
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

    const int n = std::min(numSamples, maxBlock);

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
    pogAttackSmooth.setTargetValue(attackMs);

    const bool wantSub = (subTarget >= kVoiceActiveThreshold || pogSubSmooth.getCurrentValue() >= kVoiceActiveThreshold);
    const bool wantUp1 = (up1Target >= kVoiceActiveThreshold || pogUp1Smooth.getCurrentValue() >= kVoiceActiveThreshold);
    const bool wantUp2 = (up2Target >= kVoiceActiveThreshold || pogUp2Smooth.getCurrentValue() >= kVoiceActiveThreshold);
    const bool anyVoiceActive = wantSub || wantUp1 || wantUp2;

    // ZERO-LATENCY ALL-OCTAVES-OFF BYPASS:
    // If all 3 octave sliders are at 0 and Dry Swell is off, skip all STFT & filter work (0% pitch-shifter CPU!)
    if (!anyVoiceActive && (!swellAll || (attackMs <= 5.0f && pogAttackSmooth.getCurrentValue() <= 5.0f)))
    {
        subVoiceActive = false;
        up1VoiceActive = false;
        up2VoiceActive = false;
        pogSubSmooth.skip(n);
        pogUp1Smooth.skip(n);
        pogUp2Smooth.skip(n);
        pogToneSmooth.skip(n);
        pogAttackSmooth.skip(n);
        pogTrimSmooth.setTargetValue(1.0f);
        pogTrimSmooth.skip(n);

        if (!pogBypass.isSmoothing() && !pogDrySmooth.isSmoothing() && std::abs(dryTarget - 1.0f) < 1.0e-5f)
        {
            pogCurrentlyActive = false;
            return;
        }

        pogCurrentlyActive = true;
        for (int i = 0; i < n; ++i)
        {
            const float dry       = monoSamples[i];
            const float dryLvl    = pogDrySmooth.getNextValue();
            const float bypassWet = pogBypass.getNextWetGain();
            monoSamples[i] = dry + bypassWet * (dry * dryLvl - dry);
        }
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
        pogSubPreLpf.reset();
        pogUp1PreLpf.reset();
        pogUp2PreLpf.reset();
        pogSubHpf.reset();
        pogSubPostLpf.reset();
        pogUp1PostSvf.reset();
        pogUp2PostSvf.reset();
        subVoiceActive    = false;
        up1VoiceActive    = false;
        up2VoiceActive    = false;
        lastAppliedToneHz = -1.0f;
    }

    juce::FloatVectorOperations::copy(dryScratch.data(), monoSamples, n);
    juce::FloatVectorOperations::clear(pitchedSumScratch.data(), n);

    const float toneStartHz = pogToneSmooth.getCurrentValue();
    const bool  toneMoving  = pogToneSmooth.isSmoothing();
    const float toneEndHz   = pogToneSmooth.skip(n);
    const float toneMidHz   = 0.5f * (toneStartHz + toneEndHz);

    // Update per-voice post-filter cutoffs ONLY when tone changed (0 trig calls when static!)
    const bool toneNeedsUpdate = toneMoving || (std::abs(toneEndHz - lastAppliedToneHz) > 0.5f);
    if (toneNeedsUpdate)
    {
        pogSubPostLpf.setLowPass(fs, computeSubPostLpfHz(toneMidHz), 0.7071);
        pogUp1PostSvf.setCutoffFrequency(std::min(toneMidHz, 7800.0f));
        pogUp2PostSvf.setCutoffFrequency(std::min(toneMidHz * 0.72f, 5600.0f));
        lastAppliedToneHz = toneEndHz;
    }

    float* preInArr[1] = { preFilterScratch.data() };
    float* outArr[1]   = { voiceScratch.data() };

    // Voice 1: Sub Octave (-12 st) — pre-LPF (3.2 kHz) -> STFT -> 42 Hz HPF + 1.8-3.2 kHz LPF
    if (wantSub)
    {
        if (!subVoiceActive)
        {
            subStretch.reset();
            pogSubPreLpf.reset();
            pogSubHpf.reset();
            pogSubPostLpf.reset();
            subVoiceActive = true;
        }
        for (int i = 0; i < n; ++i)
            preFilterScratch[static_cast<size_t>(i)] = pogSubPreLpf.processSample(dryScratch[static_cast<size_t>(i)]);

        subStretch.process(preInArr, n, outArr, n);

        for (int i = 0; i < n; ++i)
        {
            float s = pogSubHpf.processSample(voiceScratch[static_cast<size_t>(i)]);
            s = pogSubPostLpf.processSample(s);
            pitchedSumScratch[static_cast<size_t>(i)] += s * pogSubSmooth.getNextValue() * 0.72f;
        }
    }
    else
    {
        subVoiceActive = false;
        pogSubSmooth.skip(n);
    }

    // Voice 2: +1 Octave (+12.04 st, +4c POG2 shimmer) — pre-LPF (6.5 kHz) -> STFT -> 2-pole SVF LPF (Q=0.65)
    if (wantUp1)
    {
        if (!up1VoiceActive)
        {
            up1Stretch.reset();
            pogUp1PreLpf.reset();
            pogUp1PostSvf.reset();
            up1VoiceActive = true;
        }
        for (int i = 0; i < n; ++i)
            preFilterScratch[static_cast<size_t>(i)] = pogUp1PreLpf.processSample(dryScratch[static_cast<size_t>(i)]);

        up1Stretch.process(preInArr, n, outArr, n);

        for (int i = 0; i < n; ++i)
        {
            const float s = pogUp1PostSvf.processSample(0, voiceScratch[static_cast<size_t>(i)]);
            pitchedSumScratch[static_cast<size_t>(i)] += s * pogUp1Smooth.getNextValue() * 0.72f;
        }
    }
    else
    {
        up1VoiceActive = false;
        pogUp1Smooth.skip(n);
    }

    // Voice 3: +2 Octave (+23.94 st, -6c organ warmth) — anti-alias pre-LPF (4.2 kHz) -> STFT -> darker SVF LPF (Q=0.62)
    if (wantUp2)
    {
        if (!up2VoiceActive)
        {
            up2Stretch.reset();
            pogUp2PreLpf.reset();
            pogUp2PostSvf.reset();
            up2VoiceActive = true;
        }
        for (int i = 0; i < n; ++i)
            preFilterScratch[static_cast<size_t>(i)] = pogUp2PreLpf.processSample(dryScratch[static_cast<size_t>(i)]);

        up2Stretch.process(preInArr, n, outArr, n);

        for (int i = 0; i < n; ++i)
        {
            const float s = pogUp2PostSvf.processSample(0, voiceScratch[static_cast<size_t>(i)]);
            pitchedSumScratch[static_cast<size_t>(i)] += s * pogUp2Smooth.getNextValue() * 0.46f;
        }
    }
    else
    {
        up2VoiceActive = false;
        pogUp2Smooth.skip(n);
    }

    // Smoothed polyphonic gain staging so stacking Dry + Sub + +1 + +2 never slams downstream drives
    const float wetWeight = subTarget * 0.72f + up1Target * 0.72f + up2Target * 0.46f;
    const float targetTrim = 1.0f / std::sqrt(std::max(1.0f, dryTarget * dryTarget + 0.58f * wetWeight * wetWeight));
    pogTrimSmooth.setTargetValue(targetTrim);

    // Musical Slow Attack / Worship Swell Envelope (0..800 ms, zipper-free & click-free re-trigger!)
    constexpr float kOnsetAbs = 0.0042f; // ~ -47.5 dBFS note trigger threshold
    constexpr float kQuietAbs = 0.0014f; // ~ -57 dBFS re-arm threshold

    for (int i = 0; i < n; ++i)
    {
        const float dry     = dryScratch[static_cast<size_t>(i)];
        const float pitched = pitchedSumScratch[static_cast<size_t>(i)];
        const float curAtkMs = pogAttackSmooth.getNextValue();

        float targetEnvGain = 1.0f;
        if (curAtkMs > 5.0f)
        {
            const float swellStep = 1.0f / std::max(1.0f, static_cast<float>(curAtkMs * 0.001 * fs));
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
                // New chord strum while previous sustain still rings -> smoothly re-swell (no hard pop!)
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
            targetEnvGain = swellGain * swellGain * (3.0f - 2.0f * swellGain);
        }
        else
        {
            swellGain = 1.0f;
            swellNoteActive = false;
            targetEnvGain = 1.0f;
        }

        // Click-free envelope output smoother: ~4 ms slew on downward re-trigger, smooth follow upward
        if (targetEnvGain < swellOutSmooth)
            swellOutSmooth = targetEnvGain + swellDownSlewC * (swellOutSmooth - targetEnvGain);
        else
            swellOutSmooth = targetEnvGain + swellFastAtkC * (swellOutSmooth - targetEnvGain);

        const float dryLvl = pogDrySmooth.getNextValue();
        const float trim   = pogTrimSmooth.getNextValue();

        // Clean phase-coherent Dry (never double-summed) + voice-shaped wet octaves
        const float rawPogOut = swellAll
            ? ((dry * dryLvl + pitched) * swellOutSmooth * trim)
            : ((dry * dryLvl + pitched * swellOutSmooth) * trim);

        // Transparent soft-knee safety limiter prevents digital clipping on big polyphonic chords
        const float pogOut = softSafetyLimit(rawPogOut);

        const float bypassWet = pogBypass.getNextWetGain();
        monoSamples[i] = dry + bypassWet * (pogOut - dry);
    }

    swellFastEnv   = flushDenormal(swellFastEnv);
    swellSlowEnv   = flushDenormal(swellSlowEnv);
    swellGain      = flushDenormal(swellGain);
    swellOutSmooth = flushDenormal(swellOutSmooth);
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
