#include "DSP/StereoReverb.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
constexpr float kTwoPi          = juce::MathConstants<float>::twoPi;
constexpr float kHadamardScale  = 0.35355339059f; // 1 / sqrt(8)

// In-place orthonormal 8x8 Walsh-Hadamard mixing transform (zero allocations, maximally diffuse!)
inline void hadamard8(float v[8]) noexcept
{
    // Stage 1 (stride 1)
    for (int i = 0; i < 8; i += 2)
    {
        const float a = v[i], b = v[i + 1];
        v[i] = a + b;
        v[i + 1] = a - b;
    }
    // Stage 2 (stride 2)
    for (int i = 0; i < 8; i += 4)
    {
        for (int j = 0; j < 2; ++j)
        {
            const float a = v[i + j], b = v[i + j + 2];
            v[i + j] = a + b;
            v[i + j + 2] = a - b;
        }
    }
    // Stage 3 (stride 4)
    for (int j = 0; j < 4; ++j)
    {
        const float a = v[j], b = v[j + 4];
        v[j] = (a + b) * kHadamardScale;
        v[j + 4] = (a - b) * kHadamardScale;
    }
}
} // namespace

void StereoReverb::prepare(double sampleRate, int maxBlockSize)
{
    fs       = std::max(8000.0, sampleRate);
    maxBlock = std::max(64, maxBlockSize);

    // Pre-delay up to 150 ms (+ safety headroom, power-of-2 ring buffer)
    const int minPre = static_cast<int>(std::ceil(fs * 0.17));
    int prePow2 = 1;
    while (prePow2 < minPre) prePow2 <<= 1;
    preDelayMask = prePow2 - 1;
    preDelayL.assign(static_cast<size_t>(prePow2), 0.0f);
    preDelayR.assign(static_cast<size_t>(prePow2), 0.0f);

    // Diffuser prime times (up to ~35 ms at any SR)
    const double srScale = fs / 48000.0;
    const int maxDiffL[kNumDiffusers] = { 211, 353, 563, 887 };
    const int maxDiffR[kNumDiffusers] = { 229, 379, 599, 929 };
    for (int d = 0; d < kNumDiffusers; ++d)
    {
        diffL[static_cast<size_t>(d)].allocate(static_cast<int>(std::ceil(maxDiffL[d] * srScale * 1.8)));
        diffR[static_cast<size_t>(d)].allocate(static_cast<int>(std::ceil(maxDiffR[d] * srScale * 1.8)));
    }

    // FDN lines allocated generously up to ~200 ms (for huge Cloud / Shimmer tanks)
    const int maxFdnSamples = static_cast<int>(std::ceil(fs * 0.20));
    for (int k = 0; k < kNumFdnLines; ++k)
        fdn[static_cast<size_t>(k)].allocate(maxFdnSamples);

    // Shimmer +1 Octave Signalsmith Stretch (pre-allocated, 4x overlap radix-2/3 FFT -> -35% CPU!)
    const int shimBlock    = std::max(512, static_cast<int>(std::round(fs * (1536.0 / 48000.0))));
    const int shimInterval = std::max(128, static_cast<int>(std::round(fs * (384.0  / 48000.0))));
    shimmerStretch.configure(1, shimBlock, shimInterval, false);
    shimmerStretch.setTransposeSemitones(+12.0f, 0.28f);

    shimmerFeedBuf.assign(static_cast<size_t>(maxBlock), 0.0f);
    shimmerOutBuf.assign(static_cast<size_t>(maxBlock), 0.0f);

    // Shimmer warmth filters: 250 Hz HPF + 3.8..4.8 kHz LPF
    shimmerHpf.setHighPass(fs, 250.0, 0.7071);
    cachedShimmerLpfHz = -1.0f;
    shimmerWasActive = false;

    wetOutHpfL.setHighPass(fs, 110.0, 0.7071);
    wetOutHpfR.setHighPass(fs, 110.0, 0.7071);

    // Anti-mud 1-pole HPF inside the FDN feedback loop (120 Hz Hall/Cloud -> 180 Hz Tight Room)
    const float defaultTankHp = static_cast<float>(std::exp(-2.0 * juce::MathConstants<double>::pi * 120.0 / fs));
    tankHpCoeffSmooth.reset(fs, 0.040);
    tankHpCoeffSmooth.setCurrentAndTargetValue(defaultTankHp);
    duckAttackCoeff = static_cast<float>(std::exp(-1.0 / (0.005 * fs)));
    sleepThresholdSamples = std::max(1, static_cast<int>(std::round(0.500 * fs))); // 500 ms @ -90 dBFS

    preDelaySmooth.reset(fs, 0.020);
    decayFbSmooth.reset(fs, 0.040);
    dampSmooth.reset(fs, 0.040);
    diffGSmooth.reset(fs, 0.040);
    crossSinSmooth.reset(fs, 0.040);
    maxModSmooth.reset(fs, 0.040);
    modeXfadeSmooth.reset(fs, 0.045);
    mixSmooth.reset(fs, 0.015);
    modSmooth.reset(fs, 0.025);
    shimmerSmooth.reset(fs, 0.035);
    duckAmtSmooth.reset(fs, 0.015);
    inputSendSmooth.reset(fs, 0.015);
    wetOutGateSmooth.reset(fs, 0.015);

    preDelaySmooth.setCurrentAndTargetValue(static_cast<float>(fs * 0.028));
    inputSendSmooth.setCurrentAndTargetValue(1.0f);
    wetOutGateSmooth.setCurrentAndTargetValue(1.0f);
    decayFbSmooth.setCurrentAndTargetValue(0.85f);
    dampSmooth.setCurrentAndTargetValue(0.45f);
    diffGSmooth.setCurrentAndTargetValue(0.56f);
    crossSinSmooth.setCurrentAndTargetValue(0.22f);
    maxModSmooth.setCurrentAndTargetValue(static_cast<float>(fs) * 0.0014f);
    modeXfadeSmooth.setCurrentAndTargetValue(1.0f);

    // Asymmetric Freeze envelope: 25 ms engage / 40 ms release
    freezeEngageStep  = 1.0f / std::max(1.0f, static_cast<float>(fs * 0.025));
    freezeReleaseStep = 1.0f / std::max(1.0f, static_cast<float>(fs * 0.040));
    freezeLevel = 0.0f;

    activeModeInt = -1;
    clearedOnHardBypass = false;
    configureModeGeometry(ReverbMode::Hall, false);
    reset();
}

void StereoReverb::reset() noexcept
{
    std::fill(preDelayL.begin(), preDelayL.end(), 0.0f);
    std::fill(preDelayR.begin(), preDelayR.end(), 0.0f);
    preDelayWrite = 0;

    for (auto& d : diffL) d.clear();
    for (auto& d : diffR) d.clear();
    for (auto& line : fdn) line.clear();

    std::fill(shimmerFeedBuf.begin(), shimmerFeedBuf.end(), 0.0f);
    std::fill(shimmerOutBuf.begin(), shimmerOutBuf.end(), 0.0f);
    shimmerStretch.reset();
    shimmerHpf.reset();
    shimmerLpf.reset();
    wetOutHpfL.reset();
    wetOutHpfR.reset();

    shimmerWasActive   = false;
    tailEnergy         = 0.0f;
    silentTailSamples  = 0;
    trailsAutoSleeping = false;
    wasFrozen          = false;
    freezeLevel        = 0.0f;
    freezeServoGain    = 0.9995f;
    duckEnv            = 0.0f;
}

void StereoReverb::configureModeGeometry(ReverbMode mode, bool crossfadeFromCurrent) noexcept
{
    const double srScale = fs / 48000.0;

    // Carefully chosen mutually prime line lengths (at 48 kHz) per acoustic character
    static constexpr float kHallPrimes[8]      = { 1553, 1877, 2243, 2659, 3109, 3557, 4051, 4637 };
    static constexpr float kPlatePrimes[8]     = {  887, 1093, 1327, 1597, 1889, 2213, 2579, 2971 };
    static constexpr float kCloudPrimes[8]     = { 2477, 3011, 3613, 4271, 4987, 5741, 6553, 7411 };
    static constexpr float kShimmerPrimes[8]   = { 2111, 2609, 3137, 3727, 4391, 5081, 5839, 6679 };
    static constexpr float kTightRoomPrimes[8] = {  541,  653,  787,  919, 1087, 1277, 1499, 1747 };

    static constexpr int kBaseDiffL[4] = { 173, 293, 467, 733 };
    static constexpr int kBaseDiffR[4] = { 191, 317, 499, 769 };

    const float* primes = kHallPrimes;
    float diffScale = 1.0f;
    float lfoBaseHz = 0.42f;

    switch (mode)
    {
        case ReverbMode::Hall:      primes = kHallPrimes;      diffScale = 1.00f; lfoBaseHz = 0.40f; break;
        case ReverbMode::Plate:     primes = kPlatePrimes;     diffScale = 0.75f; lfoBaseHz = 0.55f; break;
        case ReverbMode::Cloud:     primes = kCloudPrimes;     diffScale = 1.45f; lfoBaseHz = 0.34f; break;
        case ReverbMode::Shimmer:   primes = kShimmerPrimes;   diffScale = 1.35f; lfoBaseHz = 0.38f; break;
        case ReverbMode::TightRoom: primes = kTightRoomPrimes; diffScale = 0.42f; lfoBaseHz = 0.28f; break;
    }

    for (int d = 0; d < kNumDiffusers; ++d)
    {
        auto& dl = diffL[static_cast<size_t>(d)];
        auto& dr = diffR[static_cast<size_t>(d)];
        const int newLenL = std::clamp(static_cast<int>(std::round(kBaseDiffL[d] * diffScale * srScale)), 16, dl.mask - 4);
        const int newLenR = std::clamp(static_cast<int>(std::round(kBaseDiffR[d] * diffScale * srScale)), 16, dr.mask - 4);
        dl.oldDelayLen = crossfadeFromCurrent ? dl.delayLen : newLenL;
        dr.oldDelayLen = crossfadeFromCurrent ? dr.delayLen : newLenR;
        dl.delayLen = newLenL;
        dr.delayLen = newLenR;
    }

    double sumSec = 0.0;
    for (int k = 0; k < kNumFdnLines; ++k)
    {
        auto& line = fdn[static_cast<size_t>(k)];
        const float newDelay = static_cast<float>(primes[k] * srScale);
        line.oldBaseDelaySamples = crossfadeFromCurrent ? line.baseDelaySamples : newDelay;
        line.baseDelaySamples = newDelay;
        // Preserve continuous LFO phase across live mode switches to prevent phase clicks!
        if (!crossfadeFromCurrent)
            line.lfoPhase = static_cast<float>(k) / static_cast<float>(kNumFdnLines);
        const float rateHz = lfoBaseHz * (0.78f + 0.087f * static_cast<float>(k));
        line.lfoInc = rateHz / static_cast<float>(fs);
        sumSec += static_cast<double>(line.baseDelaySamples) / fs;
    }
    meanLineSeconds = static_cast<float>(sumSec / static_cast<double>(kNumFdnLines));

    if (crossfadeFromCurrent)
    {
        modeXfadeSmooth.setCurrentAndTargetValue(0.0f);
        modeXfadeSmooth.setTargetValue(1.0f);
    }
    else
    {
        modeXfadeSmooth.setCurrentAndTargetValue(1.0f);
    }
}

void StereoReverb::processStereo(float* left, float* right, int numSamples, RigState& state,
                                 const float* cleanSidechainEnv) noexcept
{
    if (left == nullptr || right == nullptr || numSamples <= 0)
        return;

    const bool enabled = (secondarySlot ? state.reverb2Enabled : state.reverbEnabled).load(std::memory_order_relaxed);
    const bool trails  = (secondarySlot ? state.reverb2Trails  : state.reverbTrails).load(std::memory_order_relaxed);
    const bool frozen  = enabled && (secondarySlot ? state.reverb2Freeze : state.reverbFreeze).load(std::memory_order_relaxed);

    inputSendSmooth.setTargetValue(enabled ? 1.0f : 0.0f);
    wetOutGateSmooth.setTargetValue((enabled || trails) ? 1.0f : 0.0f);

    // True Trails OFF hard bypass cleanup + Trails ON Auto-Sleep (-90 dBFS sustained for 500 ms -> 0% CPU!)
    if (!enabled && !inputSendSmooth.isSmoothing() && !wetOutGateSmooth.isSmoothing())
    {
        if (!secondarySlot)
            state.reverbDuckGrDb.store(0.0f, std::memory_order_relaxed);
        if (!trails)
        {
            if (!clearedOnHardBypass)
            {
                reset();
                clearedOnHardBypass = true;
            }
            currentlyActive  = false;
            shimmerWasActive = false;
            return;
        }
        if (trailsAutoSleeping)
        {
            currentlyActive  = false;
            shimmerWasActive = false;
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

    const int  modeInt = std::clamp((secondarySlot ? state.reverb2Mode : state.reverbMode).load(std::memory_order_relaxed), 0, 4);
    const auto mode    = static_cast<ReverbMode>(modeInt);
    if (modeInt != activeModeInt)
    {
        const bool wasInitialized = (activeModeInt >= 0);
        activeModeInt = modeInt;
        configureModeGeometry(mode, wasInitialized);
    }

    const float preMs     = std::clamp((secondarySlot ? state.reverb2PreDelayMs : state.reverbPreDelayMs).load(std::memory_order_relaxed), 0.0f, 150.0f);
    const float decayN    = std::clamp((secondarySlot ? state.reverb2Decay : state.reverbDecay).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float toneN     = std::clamp((secondarySlot ? state.reverb2Tone : state.reverbTone).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float modN      = std::clamp((secondarySlot ? state.reverb2Mod : state.reverbMod).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float shimN     = std::clamp((secondarySlot ? state.reverb2Shimmer : state.reverbShimmer).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float mixN      = std::clamp((secondarySlot ? state.reverb2Mix : state.reverbMix).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float duckN     = std::clamp((secondarySlot ? state.reverb2Ducking : state.reverbDucking).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float duckRelMs = std::clamp((secondarySlot ? state.reverb2DuckReleaseMs : state.reverbDuckReleaseMs).load(std::memory_order_relaxed), 50.0f, 400.0f);
    const float duckRelCoeff = static_cast<float>(std::exp(-1.0 / ((duckRelMs * 0.001) * fs)));

    preDelaySmooth.setTargetValue(preMs * 0.001f * static_cast<float>(fs));
    mixSmooth.setTargetValue(mixN);
    modSmooth.setTargetValue(modN);
    shimmerSmooth.setTargetValue((mode == ReverbMode::Shimmer) ? shimN : 0.0f);
    duckAmtSmooth.setTargetValue(duckN);

    // Capture target RMS level on Freeze rising edge for steady infinite pad sustain
    if (frozen && !wasFrozen)
    {
        freezeTargetRms = std::clamp(tailEnergy, 0.025f, 0.30f);
        freezeServoGain = 0.9995f;
    }
    wasFrozen = frozen;

    // 5 distinct musical RT60 curves:
    // Hall: 0.55..9.5s | Plate: 0.50..5.5s | Cloud: 0.80..20.0s | Shimmer: 0.75..20.0s | Tight Room: 0.25..1.8s
    float minRt60 = 0.55f;
    float maxRt60 = 9.5f;
    switch (mode)
    {
        case ReverbMode::Hall:      minRt60 = 0.55f; maxRt60 =  9.5f; break;
        case ReverbMode::Plate:     minRt60 = 0.50f; maxRt60 =  5.5f; break;
        case ReverbMode::Cloud:     minRt60 = 0.80f; maxRt60 = 20.0f; break;
        case ReverbMode::Shimmer:   minRt60 = 0.75f; maxRt60 = 20.0f; break;
        case ReverbMode::TightRoom: minRt60 = 0.25f; maxRt60 =  1.8f; break;
    }
    const float rt60Sec = minRt60 * std::pow(maxRt60 / minRt60, decayN);

    // Per-line feedback gain g such that g^(rt60 / meanLineSeconds) = 10^(-3) (-60 dB)
    // In Shimmer mode, slightly tighten ceiling as shimmer increases to guarantee zero runaway
    const float maxSafeFb = (mode == ReverbMode::Shimmer)
        ? (0.9950f - 0.010f * shimN)
        : 0.9965f;
    const float targetFb = (!enabled && !trails)
        ? 0.0f
        : std::clamp(std::pow(10.0f, (-3.0f * meanLineSeconds) / std::max(0.20f, rt60Sec)), 0.0f, maxSafeFb);
    decayFbSmooth.setTargetValue(targetFb);

    // Mode-tuned HF damping inside FDN tank (Tight Room / Plate crisp, Cloud/Hall silky warm)
    const double minDampHz = (mode == ReverbMode::Plate || mode == ReverbMode::TightRoom) ? 2400.0 : 1300.0;
    const double maxDampHz = (mode == ReverbMode::Plate)     ? 15500.0
                           : (mode == ReverbMode::TightRoom) ? 14000.0
                                                             : 12000.0;
    const double dampHz    = minDampHz * std::pow(maxDampHz / minDampHz, static_cast<double>(toneN));
    const float  targetDampA = static_cast<float>(std::exp(-2.0 * juce::MathConstants<double>::pi * dampHz / fs));
    dampSmooth.setTargetValue(targetDampA);

    // Tight Room uses a cleaner 180 Hz tank HPF so funk chords stay punchy and dry in the pocket
    const double targetTankHpHz = (mode == ReverbMode::TightRoom) ? 180.0 : 120.0;
    tankHpCoeffSmooth.setTargetValue(static_cast<float>(std::exp(-2.0 * juce::MathConstants<double>::pi * targetTankHpHz / fs)));

    // Diffuser coefficient, stereo cross-coupling angle & modulation excursion (all smoothly ramped 40 ms)
    const float targetDiffG = (mode == ReverbMode::Cloud)     ? 0.72f
                            : (mode == ReverbMode::Shimmer)   ? 0.70f
                            : (mode == ReverbMode::Plate)     ? 0.63f
                            : (mode == ReverbMode::TightRoom) ? 0.44f
                                                              : 0.56f;
    const float targetCrossSin = (mode == ReverbMode::Cloud || mode == ReverbMode::Shimmer) ? 0.34f
                               : (mode == ReverbMode::TightRoom)                            ? 0.14f
                                                                                            : 0.22f;
    const float targetMaxMod   = static_cast<float>(fs) * ((mode == ReverbMode::Cloud)     ? 0.0030f
                                                         : (mode == ReverbMode::Shimmer)   ? 0.0023f
                                                         : (mode == ReverbMode::TightRoom) ? 0.00045f
                                                                                           : 0.0014f);
    diffGSmooth.setTargetValue(targetDiffG);
    crossSinSmooth.setTargetValue(targetCrossSin);
    maxModSmooth.setTargetValue(targetMaxMod);

    // Block-wise +1 Octave Shimmer generation ONLY when Mode == Shimmer AND Shimmer > 0.5% AND not Auto-Protected
    const int n = std::min(numSamples, maxBlock);
    const bool autoProtected = state.autoProtectTripped.load(std::memory_order_relaxed);
    if (autoProtected)
        shimmerSmooth.setTargetValue(0.0f);
    const bool runShimmer = !autoProtected && (mode == ReverbMode::Shimmer)
        && (shimN > 0.005f || shimmerSmooth.getCurrentValue() > 0.005f);

    if (runShimmer)
    {
        if (!shimmerWasActive)
        {
            // Allocation-free reset on wake prevents stale buffer burst
            shimmerStretch.reset();
            shimmerHpf.reset();
            shimmerLpf.reset();
            juce::FloatVectorOperations::clear(shimmerFeedBuf.data(), n);
            juce::FloatVectorOperations::clear(shimmerOutBuf.data(), n);
        }

        // Gentle warmth LPF strictly in the musical 3.8 kHz .. 4.8 kHz worship shimmer window
        const float shimCutHz = 3800.0f + 1000.0f * toneN;
        if (std::abs(shimCutHz - cachedShimmerLpfHz) > 15.0f)
        {
            shimmerLpf.setLowPass(fs, static_cast<double>(shimCutHz), 0.7071);
            cachedShimmerLpfHz = shimCutHz;
        }

        float* inArr[1]  = { shimmerFeedBuf.data() };
        float* outArr[1] = { shimmerOutBuf.data() };
        shimmerStretch.process(inArr, n, outArr, n);

        for (int i = 0; i < n; ++i)
        {
            float sh = shimmerHpf.processSample(shimmerOutBuf[static_cast<size_t>(i)]);
            sh = shimmerLpf.processSample(sh);
            // Soft saturation bounds harmonic energy even at 100% Decay + 100% Shimmer
            shimmerOutBuf[static_cast<size_t>(i)] = fastTanh(sh * 0.85f);
        }
    }
    else
    {
        juce::FloatVectorOperations::clear(shimmerOutBuf.data(), n);
    }
    shimmerWasActive = runShimmer;

    float fdnRead[kNumFdnLines];
    double wetSumSq     = 0.0;
    float  blockWetPeak = 0.0f;
    float worstDuckGrDb = 0.0f;
    const float maxPreSafe = static_cast<float>(preDelayMask - 2);

    for (int i = 0; i < n; ++i)
    {
        const float inL = left[i];
        const float inR = right[i];

        // Asymmetric Freeze ramp: 25 ms engage / 40 ms release
        if (frozen)
            freezeLevel = std::min(1.0f, freezeLevel + freezeEngageStep);
        else
            freezeLevel = std::max(0.0f, freezeLevel - freezeReleaseStep);

        const float frzBlend = freezeLevel;
        const float sendG    = inputSendSmooth.getNextValue() * (1.0f - frzBlend);
        const float wetGateG = wetOutGateSmooth.getNextValue();
        const float fbVal    = decayFbSmooth.getNextValue();
        const float dampVal  = dampSmooth.getNextValue();
        const float diffG    = diffGSmooth.getNextValue();
        const float crossSin = crossSinSmooth.getNextValue();
        const float crossCos = std::sqrt(std::max(0.0f, 1.0f - crossSin * crossSin));
        const float maxModSamples = maxModSmooth.getNextValue();
        const float modeXf   = modeXfadeSmooth.getNextValue();
        const float mixVal   = mixSmooth.getNextValue();
        const float modAmt   = modSmooth.getNextValue();
        const float shimAmt  = shimmerSmooth.getNextValue();
        const float duckAmt  = duckAmtSmooth.getNextValue();
        const float preSmp   = std::clamp(preDelaySmooth.getNextValue(), 0.0f, maxPreSafe);

        // 1. Fractional Stereo Pre-Delay (0 .. 150 ms, zero-zipper linear interpolation)
        preDelayL[static_cast<size_t>(preDelayWrite)] = inL * sendG;
        preDelayR[static_cast<size_t>(preDelayWrite)] = inR * sendG;

        const int   p0   = (preDelayWrite - static_cast<int>(preSmp)) & preDelayMask;
        const int   p1   = (p0 - 1) & preDelayMask;
        const float pFr  = preSmp - std::floor(preSmp);
        float diffInL = preDelayL[static_cast<size_t>(p0)] + pFr * (preDelayL[static_cast<size_t>(p1)] - preDelayL[static_cast<size_t>(p0)]);
        float diffInR = preDelayR[static_cast<size_t>(p0)] + pFr * (preDelayR[static_cast<size_t>(p1)] - preDelayR[static_cast<size_t>(p0)]);
        preDelayWrite = (preDelayWrite + 1) & preDelayMask;

        // 2. 4-Stage Stereo Cross-Coupled Allpass Input Diffusers (clickless 45 ms dual-tap on mode change)
        diffInL = diffL[0].process(diffInL, diffG, modeXf);
        diffInR = diffR[0].process(diffInR, diffG, modeXf);
        diffInL = diffL[1].process(diffInL, diffG, modeXf);
        diffInR = diffR[1].process(diffInR, diffG, modeXf);

        // Orthonormal stereo cross-coupling smears mono/stereo transients into a silky wide halo
        const float crossL = crossCos * diffInL + crossSin * diffInR;
        const float crossR = crossCos * diffInR - crossSin * diffInL;
        diffInL = diffL[2].process(crossL, diffG, modeXf);
        diffInR = diffR[2].process(crossR, diffG, modeXf);
        diffInL = diffL[3].process(diffInL, diffG, modeXf);
        diffInR = diffR[3].process(diffInR, diffG, modeXf);

        // Inject strictly-bounded +1 Octave Shimmer back into the diffused tank input
        const float shimInject = shimmerOutBuf[static_cast<size_t>(i)] * (shimAmt * 0.34f) * (1.0f - 0.78f * frzBlend);
        const float feedL = diffInL + shimInject;
        const float feedR = diffInR - shimInject; // decorrelated L/R shimmer polarity for angelic width

        // 3. Read 8 Modulated FDN Lines + Damping + Anti-Mud HPF (120 Hz Hall/Cloud -> 180 Hz Tight Room)
        // When Freeze is engaged: lock feedback to RMS-regulated unity and bypass damping & HPF drift
        const float effFb       = fbVal + frzBlend * (freezeServoGain - fbVal);
        const float effDamp     = dampVal * (1.0f - 0.97f * frzBlend);
        const float tankHpCoeff = tankHpCoeffSmooth.getNextValue();

        for (int k = 0; k < kNumFdnLines; ++k)
        {
            auto& line = fdn[static_cast<size_t>(k)];
            line.lfoPhase += line.lfoInc;
            if (line.lfoPhase >= 1.0f) line.lfoPhase -= 1.0f;

            const float modOffset = fastSin01(line.lfoPhase) * modAmt * maxModSamples;
            float tap = line.readFrac(line.baseDelaySamples + modOffset);
            if (modeXf < 0.9999f)
            {
                const float oldTap = line.readFrac(line.oldBaseDelaySamples + modOffset);
                tap = oldTap + modeXf * (tap - oldTap);
            }

            // 1-pole high-frequency damping + denormal flush (bypassed smoothly when frozen so pad stays lush forever)
            line.dampState = flushDenormal((1.0f - effDamp) * tap + effDamp * line.dampState);
            tap = line.dampState;

            // Anti-mud HPF inside tank + denormal flush (bypassed smoothly when frozen so bass warmth doesn't vanish)
            const float hpOut = flushDenormal(tap - line.hpPrevIn + tankHpCoeff * line.hpState);
            line.hpPrevIn = tap;
            line.hpState  = hpOut;
            tap = hpOut + frzBlend * (tap - hpOut);

            fdnRead[k] = tap;
        }

        // 4. Stereo decorrelated tap extraction before Hadamard write-back
        float wetL = (fdnRead[0] + fdnRead[2] - fdnRead[4] + fdnRead[6]) * 0.42f;
        float wetR = (fdnRead[1] - fdnRead[3] + fdnRead[5] + fdnRead[7]) * 0.42f;

        // Capture tank sum for next block's Shimmer +1 Octave pitch shifter
        if (runShimmer)
            shimmerFeedBuf[static_cast<size_t>(i)] = (wetL + wetR) * 0.55f;

        // 5. Orthonormal 8x8 Walsh-Hadamard mixing matrix + write back into FDN lines
        hadamard8(fdnRead);

        const float inScale = 0.36f;
        for (int k = 0; k < kNumFdnLines; ++k)
        {
            const float inj = ((k & 1) == 0 ? feedL : feedR) * inScale;
            // High-headroom soft safety ceiling + denormal flush protects against runaway shimmer/freeze buildup
            const float nextSample = flushDenormal(fastTanh((fdnRead[k] * effFb + inj) * 0.5f) * 2.0f);
            fdn[static_cast<size_t>(k)].write(nextSample);
        }

        // Clean-DI Dynamic Ducking on WET reverb only (5 ms attack, 50..400 ms adjustable release;
        // gently subdued by 65% during Freeze/Pad so pad stays supportive!)
        float duckGain = 1.0f;
        if (cleanSidechainEnv != nullptr)
        {
            const float rect = cleanSidechainEnv[i];
            const float dc   = (rect > duckEnv) ? duckAttackCoeff : duckRelCoeff;
            duckEnv = rect + dc * (duckEnv - rect);
            if (duckAmt > 0.001f)
            {
                const float over = std::max(0.0f, duckEnv - 0.010f);
                const float curve = over / (0.055f + over);
                const float effDuck = duckAmt * (1.0f - 0.65f * frzBlend);
                const float duckDb = -18.0f * effDuck * curve;
                worstDuckGrDb = std::min(worstDuckGrDb, duckDb);
                duckGain = juce::Decibels::decibelsToGain(duckDb);
            }
        }

        // Output clarity HPF (110 Hz) keeps stereo ambient wash crystal clear in a worship mix
        wetL = wetOutHpfL.processSample(wetL) * wetGateG * duckGain;
        wetR = wetOutHpfR.processSample(wetR) * wetGateG * duckGain;

        blockWetPeak = std::max(blockWetPeak, std::max(std::abs(wetL), std::abs(wetR)));
        wetSumSq += static_cast<double>(wetL * wetL + wetR * wetR) * 0.5;

        // Strymon/boutique parallel wet/dry taper:
        // 0%..50%: Dry stays 1.0, Wet ramps 0.0 -> 1.0
        // 50%..100%: Wet stays 1.0, Dry fades 1.0 -> 0.0 (Kill-Dry ambient swells)
        const float dryGain = (mixVal <= 0.5f) ? 1.0f : (1.0f - (mixVal - 0.5f) * 2.0f);
        const float wetGain = (mixVal <= 0.5f) ? (mixVal * 2.0f) : 1.0f;

        left[i]  = inL * dryGain + wetL * wetGain;
        right[i] = inR * dryGain + wetR * wetGain;
    }

    const float blockRms = static_cast<float>(std::sqrt(wetSumSq / static_cast<double>(std::max(1, n))));
    tailEnergy = flushDenormal(0.85f * tailEnergy + 0.15f * blockRms);
    if (!secondarySlot)
        state.reverbDuckGrDb.store(worstDuckGrDb, std::memory_order_relaxed);

    // Trails ON Auto-Sleep: once bypassed FDN wet tail stays below -90 dBFS (3.162e-5) for 500 ms -> SLEEP (0% CPU)!
    constexpr float kMinus90Dbfs = 3.16227766e-5f;
    if (!enabled && trails && !frozen && !inputSendSmooth.isSmoothing())
    {
        if (blockWetPeak < kMinus90Dbfs)
        {
            silentTailSamples += n;
            if (silentTailSamples >= sleepThresholdSamples)
            {
                reset();
                trailsAutoSleeping = true;
                currentlyActive    = false;
                shimmerWasActive   = false;
            }
        }
        else
        {
            silentTailSamples = 0;
        }
    }

    // Gentle RMS energy servo when Freeze / Pad is active keeps frozen sustain rock-steady indefinitely
    if (frozen && blockRms > 1.0e-5f)
    {
        const float ratio = std::sqrt(freezeTargetRms / blockRms);
        const float targetServo = std::clamp(ratio, 0.9970f, 1.0025f);
        freezeServoGain = 0.92f * freezeServoGain + 0.08f * targetServo;
    }
    else
    {
        freezeServoGain = 0.9995f;
    }
}

} // namespace worship
