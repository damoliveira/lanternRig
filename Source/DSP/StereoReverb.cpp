#include "DSP/StereoReverb.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
constexpr float kHadamardScale = 0.35355339059f; // 1 / sqrt(8)

// In-place orthonormal 8x8 Walsh-Hadamard mixing transform (zero allocations, maximally diffuse!)
inline void hadamard8(float v[8]) noexcept
{
    for (int i = 0; i < 8; i += 2)
    {
        const float a = v[i], b = v[i + 1];
        v[i] = a + b;
        v[i + 1] = a - b;
    }
    for (int i = 0; i < 8; i += 4)
    {
        for (int j = 0; j < 2; ++j)
        {
            const float a = v[i + j], b = v[i + j + 2];
            v[i + j] = a + b;
            v[i + j + 2] = a - b;
        }
    }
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

    // Pre-delay up to 250 ms (+ safety headroom, power-of-2 ring buffer)
    const int minPre = static_cast<int>(std::ceil(fs * 0.27));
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

    // Dedicated Mechanical Dual-Spring Tank (6-stage dispersion allpasses per spring + dual delay lines)
    springInHpfL.setHighPass(fs, 150.0, 0.7071);
    springInHpfR.setHighPass(fs, 150.0, 0.7071);

    static constexpr int kSpringDispLenA[kSpringDispStages] = { 67, 83, 101, 113, 131, 149 };
    static constexpr int kSpringDispLenB[kSpringDispStages] = { 73, 89, 107, 127, 139, 157 };
    for (int s = 0; s < kSpringDispStages; ++s)
    {
        const int lenA = std::max(8, static_cast<int>(std::round(kSpringDispLenA[s] * srScale)));
        const int lenB = std::max(8, static_cast<int>(std::round(kSpringDispLenB[s] * srScale)));
        springDispA[static_cast<size_t>(s)].allocate(lenA + 8);
        springDispB[static_cast<size_t>(s)].allocate(lenB + 8);
        springDispA[static_cast<size_t>(s)].delayLen = springDispA[static_cast<size_t>(s)].oldDelayLen = lenA;
        springDispB[static_cast<size_t>(s)].delayLen = springDispB[static_cast<size_t>(s)].oldDelayLen = lenB;
    }

    const int maxSpringLen = static_cast<int>(std::ceil(fs * 0.065));
    springLineA.allocate(maxSpringLen);
    springLineB.allocate(maxSpringLen);
    springLineA.baseDelaySamples = springLineA.oldBaseDelaySamples = static_cast<float>(1507.0 * srScale); // ~31.4 ms
    springLineB.baseDelaySamples = springLineB.oldBaseDelaySamples = static_cast<float>(2053.0 * srScale); // ~42.8 ms
    springMeanSec = static_cast<float>((springLineA.baseDelaySamples + springLineB.baseDelaySamples) * 0.5 / fs);

    // Shimmer +1 Octave Signalsmith Stretch (pre-allocated, pitch-locked, zero LFO!)
    const int shimBlock    = std::max(512, static_cast<int>(std::round(fs * (1536.0 / 48000.0))));
    const int shimInterval = std::max(128, static_cast<int>(std::round(fs * (384.0  / 48000.0))));
    shimmerStretch.configure(1, shimBlock, shimInterval, false);
    shimmerStretch.setTransposeSemitones(+12.0f, 0.18f);

    shimmerFeedBuf.assign(static_cast<size_t>(maxBlock), 0.0f);
    shimmerOutBuf.assign(static_cast<size_t>(maxBlock), 0.0f);

    shimmerHpf.setHighPass(fs, 250.0, 0.7071);
    cachedShimmerLpfHz = -1.0f;
    shimmerWasActive = false;

    wetOutHpfL.setHighPass(fs, 110.0, 0.7071);
    wetOutHpfR.setHighPass(fs, 110.0, 0.7071);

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
    modeXfadeSmooth.reset(fs, 0.045);
    springBlendSmooth.reset(fs, 0.045);
    modSmooth.reset(fs, 0.025);
    dripSmooth.reset(fs, 0.020);
    mixSmooth.reset(fs, 0.015);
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
    modeXfadeSmooth.setCurrentAndTargetValue(1.0f);
    springBlendSmooth.setCurrentAndTargetValue(0.0f);
    modSmooth.setCurrentAndTargetValue(0.35f);
    dripSmooth.setCurrentAndTargetValue(0.48f);

    // 8 uncorrelated LFO rates (0.42 .. 0.77 Hz) & evenly spread initial phases for lush 3D tank motion
    static constexpr float kLfoRates[kNumFdnLines] = { 0.43f, 0.51f, 0.59f, 0.67f, 0.47f, 0.55f, 0.63f, 0.74f };
    for (int k = 0; k < kNumFdnLines; ++k)
    {
        lfoPhase[static_cast<size_t>(k)] = juce::MathConstants<float>::twoPi * (static_cast<float>(k) / static_cast<float>(kNumFdnLines));
        lfoInc[static_cast<size_t>(k)]   = juce::MathConstants<float>::twoPi * kLfoRates[k] / static_cast<float>(fs);
    }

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

    springInHpfL.reset();
    springInHpfR.reset();
    for (auto& s : springDispA) s.clear();
    for (auto& s : springDispB) s.clear();
    springLineA.clear();
    springLineB.clear();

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

    // Mutually prime FDN line lengths (at 48 kHz) tuned per acoustic space (ZERO LFO!)
    static constexpr float kHallPrimes[8]      = { 1553, 1877, 2243, 2659, 3109, 3557, 4051, 4637 };
    static constexpr float kPlatePrimes[8]     = {  887, 1093, 1327, 1597, 1889, 2213, 2579, 2971 };
    static constexpr float kCloudPrimes[8]     = { 2477, 3011, 3613, 4271, 4987, 5741, 6553, 7411 };
    static constexpr float kShimmerPrimes[8]   = { 2111, 2609, 3137, 3727, 4391, 5081, 5839, 6679 };
    static constexpr float kTightRoomPrimes[8] = {  541,  653,  787,  919, 1087, 1277, 1499, 1747 };

    static constexpr int kBaseDiffL[4] = { 173, 293, 467, 733 };
    static constexpr int kBaseDiffR[4] = { 191, 317, 499, 769 };

    const float* primes = kHallPrimes;
    float diffScale = 1.0f;

    switch (mode)
    {
        case ReverbMode::Hall:      primes = kHallPrimes;      diffScale = 1.05f; break;
        case ReverbMode::Plate:     primes = kPlatePrimes;     diffScale = 0.72f; break;
        case ReverbMode::Cloud:     primes = kCloudPrimes;     diffScale = 1.50f; break;
        case ReverbMode::Shimmer:   primes = kShimmerPrimes;   diffScale = 1.38f; break;
        case ReverbMode::TightRoom: primes = kTightRoomPrimes; diffScale = 0.42f; break;
        case ReverbMode::Spring:    primes = kPlatePrimes;     diffScale = 0.65f; break;
        default: break;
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

    // True Trails OFF hard bypass cleanup + Trails ON Auto-Sleep (-90 dBFS for 500 ms -> 0% CPU!)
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

    const int  modeInt = std::clamp((secondarySlot ? state.reverb2Mode : state.reverbMode).load(std::memory_order_relaxed), 0, 5);
    const auto mode    = static_cast<ReverbMode>(modeInt);
    if (modeInt != activeModeInt)
    {
        const bool wasInitialized = (activeModeInt >= 0);
        activeModeInt = modeInt;
        configureModeGeometry(mode, wasInitialized);
        if (!wasInitialized)
            springBlendSmooth.setCurrentAndTargetValue(mode == ReverbMode::Spring ? 1.0f : 0.0f);
    }

    const float preMs     = std::clamp((secondarySlot ? state.reverb2PreDelayMs : state.reverbPreDelayMs).load(std::memory_order_relaxed), 0.0f, 250.0f);
    const float decayN    = std::clamp((secondarySlot ? state.reverb2Decay      : state.reverbDecay).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float toneN     = std::clamp((secondarySlot ? state.reverb2Tone       : state.reverbTone).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float modN      = std::clamp((secondarySlot ? state.reverb2Mod        : state.reverbMod).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float dripN     = std::clamp((secondarySlot ? state.reverb2Drip       : state.reverbDrip).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float shimN     = std::clamp((secondarySlot ? state.reverb2Shimmer    : state.reverbShimmer).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float mixN      = std::clamp((secondarySlot ? state.reverb2Mix        : state.reverbMix).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float duckN     = std::clamp((secondarySlot ? state.reverb2Ducking    : state.reverbDucking).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float duckRelMs = std::clamp((secondarySlot ? state.reverb2DuckReleaseMs : state.reverbDuckReleaseMs).load(std::memory_order_relaxed), 50.0f, 400.0f);
    const float duckRelCoeff = static_cast<float>(std::exp(-1.0 / ((duckRelMs * 0.001) * fs)));

    preDelaySmooth.setTargetValue(preMs * 0.001f * static_cast<float>(fs));
    mixSmooth.setTargetValue(mixN);
    modSmooth.setTargetValue(modN);
    dripSmooth.setTargetValue(dripN);
    springBlendSmooth.setTargetValue((mode == ReverbMode::Spring) ? 1.0f : 0.0f);
    shimmerSmooth.setTargetValue((mode == ReverbMode::Shimmer) ? shimN : 0.0f);
    duckAmtSmooth.setTargetValue(duckN);

    if (frozen && !wasFrozen)
    {
        freezeTargetRms = std::clamp(tailEnergy, 0.025f, 0.30f);
        freezeServoGain = 0.9995f;
    }
    wasFrozen = frozen;

    // 6 distinct musical RT60 curves (zero LFO!)
    float minRt60 = 0.55f;
    float maxRt60 = 10.5f;
    switch (mode)
    {
        case ReverbMode::Hall:      minRt60 = 0.55f; maxRt60 = 10.5f; break;
        case ReverbMode::Plate:     minRt60 = 0.45f; maxRt60 =  5.5f; break;
        case ReverbMode::Cloud:     minRt60 = 0.85f; maxRt60 = 20.0f; break;
        case ReverbMode::Shimmer:   minRt60 = 0.75f; maxRt60 = 20.0f; break;
        case ReverbMode::TightRoom: minRt60 = 0.22f; maxRt60 =  1.8f; break;
        case ReverbMode::Spring:    minRt60 = 0.45f; maxRt60 =  4.8f; break;
        default: break;
    }
    const float rt60Sec = minRt60 * std::pow(maxRt60 / minRt60, decayN);

    const float activeMeanSec = (mode == ReverbMode::Spring) ? springMeanSec : meanLineSeconds;
    const float maxSafeFb = (mode == ReverbMode::Shimmer)
        ? (0.9945f - 0.010f * shimN)
        : ((mode == ReverbMode::Spring) ? 0.975f : 0.9965f);
    const float targetFb = (!enabled && !trails)
        ? 0.0f
        : std::clamp(std::pow(10.0f, (-3.0f * activeMeanSec) / std::max(0.20f, rt60Sec)), 0.0f, maxSafeFb);
    decayFbSmooth.setTargetValue(targetFb);

    // Mode-tuned HF damping inside tank (Cloud silky warm, Plate crisp metallic, Spring vintage roll-off)
    const double minDampHz = (mode == ReverbMode::Plate)     ? 2600.0
                           : (mode == ReverbMode::TightRoom) ? 2400.0
                           : (mode == ReverbMode::Spring)    ? 1700.0
                           : (mode == ReverbMode::Cloud)     ? 1100.0
                                                             : 1300.0;
    const double maxDampHz = (mode == ReverbMode::Plate)     ? 15500.0
                           : (mode == ReverbMode::TightRoom) ? 14000.0
                           : (mode == ReverbMode::Spring)    ?  7600.0
                           : (mode == ReverbMode::Cloud)     ?  9500.0
                                                             : 12000.0;
    const double dampHz      = minDampHz * std::pow(maxDampHz / minDampHz, static_cast<double>(toneN));
    const float  targetDampA = static_cast<float>(std::exp(-2.0 * juce::MathConstants<double>::pi * dampHz / fs));
    dampSmooth.setTargetValue(targetDampA);

    const double targetTankHpHz = (mode == ReverbMode::TightRoom) ? 180.0
                                : (mode == ReverbMode::Plate)     ? 150.0
                                : (mode == ReverbMode::Spring)    ? 160.0
                                : (mode == ReverbMode::Cloud)     ? 135.0
                                                                  : 120.0;
    tankHpCoeffSmooth.setTargetValue(static_cast<float>(std::exp(-2.0 * juce::MathConstants<double>::pi * targetTankHpHz / fs)));

    // Diffuser density & stereo cross-coupling (zero LFO!)
    const float targetDiffG = (mode == ReverbMode::Cloud)     ? 0.74f
                            : (mode == ReverbMode::Shimmer)   ? 0.71f
                            : (mode == ReverbMode::Plate)     ? 0.65f
                            : (mode == ReverbMode::TightRoom) ? 0.44f
                                                              : 0.58f;
    const float targetCrossSin = (mode == ReverbMode::Cloud)   ? 0.38f
                               : (mode == ReverbMode::Shimmer) ? 0.35f
                               : (mode == ReverbMode::Plate)   ? 0.28f
                               : (mode == ReverbMode::TightRoom)? 0.14f
                                                               : 0.24f;
    diffGSmooth.setTargetValue(targetDiffG);
    crossSinSmooth.setTargetValue(targetCrossSin);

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
            shimmerStretch.reset();
            shimmerHpf.reset();
            shimmerLpf.reset();
            juce::FloatVectorOperations::clear(shimmerFeedBuf.data(), n);
            juce::FloatVectorOperations::clear(shimmerOutBuf.data(), n);
        }

        // Musical worship shimmer tone window (3.6 kHz .. 5.2 kHz warmth LPF)
        const float shimCutHz = 3600.0f + 1600.0f * toneN;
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
            shimmerOutBuf[static_cast<size_t>(i)] = fastTanh(sh * 0.85f);
        }
    }
    else
    {
        juce::FloatVectorOperations::clear(shimmerOutBuf.data(), n);
    }
    shimmerWasActive = runShimmer;

    const bool needSpring = (mode == ReverbMode::Spring || springBlendSmooth.getCurrentValue() > 0.001f);
    const bool needFdn    = (mode != ReverbMode::Spring || springBlendSmooth.getCurrentValue() < 0.999f);

    float fdnRead[kNumFdnLines];
    double wetSumSq     = 0.0;
    float  blockWetPeak = 0.0f;
    float  worstDuckGrDb = 0.0f;
    const float maxPreSafe = static_cast<float>(preDelayMask - 2);
    const float srRatio    = static_cast<float>(fs / 48000.0);
    const float modeModSmp = (mode == ReverbMode::Cloud || mode == ReverbMode::Shimmer) ? (18.0f * srRatio)
                           : (mode == ReverbMode::Hall  || mode == ReverbMode::Plate)   ? (13.0f * srRatio)
                           : (mode == ReverbMode::TightRoom)                            ? (6.0f  * srRatio)
                                                                                        : (3.0f  * srRatio);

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
        const float modeXf   = modeXfadeSmooth.getNextValue();
        const float sprB     = springBlendSmooth.getNextValue();
        const float modVal   = modSmooth.getNextValue();
        const float dripVal  = dripSmooth.getNextValue();
        const float mixVal   = mixSmooth.getNextValue();
        const float shimAmt  = shimmerSmooth.getNextValue();
        const float duckAmt  = duckAmtSmooth.getNextValue();
        const float preSmp   = std::clamp(preDelaySmooth.getNextValue(), 0.0f, maxPreSafe);
        const float tankHpCoeff = tankHpCoeffSmooth.getNextValue();

        // 1. Fractional Stereo Pre-Delay (0 .. 250 ms, zero-zipper linear interpolation)
        preDelayL[static_cast<size_t>(preDelayWrite)] = inL * sendG;
        preDelayR[static_cast<size_t>(preDelayWrite)] = inR * sendG;

        const int   p0   = (preDelayWrite - static_cast<int>(preSmp)) & preDelayMask;
        const int   p1   = (p0 - 1) & preDelayMask;
        const float pFr  = preSmp - std::floor(preSmp);
        const float preL = preDelayL[static_cast<size_t>(p0)] + pFr * (preDelayL[static_cast<size_t>(p1)] - preDelayL[static_cast<size_t>(p0)]);
        const float preR = preDelayR[static_cast<size_t>(p0)] + pFr * (preDelayR[static_cast<size_t>(p1)] - preDelayR[static_cast<size_t>(p0)]);
        preDelayWrite = (preDelayWrite + 1) & preDelayMask;

        const float effFb   = fbVal + frzBlend * (freezeServoGain - fbVal);
        const float effDamp = dampVal * (1.0f - 0.97f * frzBlend);

        float fdnWetL = 0.0f, fdnWetR = 0.0f;
        float sprWetL = 0.0f, sprWetR = 0.0f;

        // ---------------------------------------------------------------------
        // 2A. 8-Channel Zero-Modulation FDN Tank (CLOUD / SHIMMER / PLATE / HALL / ROOM)
        // ---------------------------------------------------------------------
        if (needFdn)
        {
            float diffInL = diffL[0].process(preL, diffG, modeXf);
            float diffInR = diffR[0].process(preR, diffG, modeXf);
            diffInL = diffL[1].process(diffInL, diffG, modeXf);
            diffInR = diffR[1].process(diffInR, diffG, modeXf);

            const float crossL = crossCos * diffInL + crossSin * diffInR;
            const float crossR = crossCos * diffInR - crossSin * diffInL;
            diffInL = diffL[2].process(crossL, diffG, modeXf);
            diffInR = diffR[2].process(crossR, diffG, modeXf);
            diffInL = diffL[3].process(diffInL, diffG, modeXf);
            diffInR = diffR[3].process(diffInR, diffG, modeXf);

            const float shimInject = shimmerOutBuf[static_cast<size_t>(i)] * (shimAmt * 0.34f) * (1.0f - 0.78f * frzBlend);
            const float feedL = diffInL + shimInject;
            const float feedR = diffInR - shimInject;

            const float modDepthSmp = modVal * modeModSmp;
            for (int k = 0; k < kNumFdnLines; ++k)
            {
                auto& line = fdn[static_cast<size_t>(k)];
                float modOff = 0.0f;
                if (modDepthSmp > 0.01f)
                    modOff = std::sin(lfoPhase[static_cast<size_t>(k)]) * modDepthSmp;
                lfoPhase[static_cast<size_t>(k)] += lfoInc[static_cast<size_t>(k)];
                if (lfoPhase[static_cast<size_t>(k)] >= juce::MathConstants<float>::twoPi)
                    lfoPhase[static_cast<size_t>(k)] -= juce::MathConstants<float>::twoPi;

                float tap = line.readFrac(line.baseDelaySamples + modOff);
                if (modeXf < 0.9999f)
                {
                    const float oldTap = line.readFrac(line.oldBaseDelaySamples + modOff);
                    tap = oldTap + modeXf * (tap - oldTap);
                }

                line.dampState = flushDenormal((1.0f - effDamp) * tap + effDamp * line.dampState);
                tap = line.dampState;

                const float hpOut = flushDenormal(tap - line.hpPrevIn + tankHpCoeff * line.hpState);
                line.hpPrevIn = tap;
                line.hpState  = hpOut;
                tap = hpOut + frzBlend * (tap - hpOut);

                fdnRead[k] = tap;
            }

            fdnWetL = (fdnRead[0] + fdnRead[2] - fdnRead[4] + fdnRead[6]) * 0.42f;
            fdnWetR = (fdnRead[1] - fdnRead[3] + fdnRead[5] + fdnRead[7]) * 0.42f;

            if (runShimmer)
                shimmerFeedBuf[static_cast<size_t>(i)] = (fdnWetL + fdnWetR) * 0.55f;

            hadamard8(fdnRead);

            const float inScale = 0.36f;
            for (int k = 0; k < kNumFdnLines; ++k)
            {
                const float inj = ((k & 1) == 0 ? feedL : feedR) * inScale;
                const float nextSample = flushDenormal(fastTanh((fdnRead[k] * effFb + inj) * 0.5f) * 2.0f);
                fdn[static_cast<size_t>(k)].write(nextSample);
            }
        }

        // ---------------------------------------------------------------------
        // 2B. Hero Mechanical Dual-Spring Tank (ZERO LFO, 6-Stage Dispersion!)
        // ---------------------------------------------------------------------
        if (needSpring)
        {
            // 150 Hz input coupling HPF keeps low-E chugs from muddying the springs
            const float spInL = springInHpfL.processSample(preL);
            const float spInR = springInHpfR.processSample(preR);

            // DRIP / TANK scales dispersion allpass coefficient (0.42 -> 0.72) & inter-spring splash
            const float dispG      = 0.42f + 0.30f * dripVal;
            const float splashGain = 0.55f + 0.40f * dripVal;

            // Read dual spring lines with optional subtle mechanical tension modulation (0% MOD = static)
            float sprModA = 0.0f, sprModB = 0.0f;
            if (modVal > 0.001f)
            {
                const float sprDepth = modVal * (2.5f * srRatio);
                sprModA = std::sin(lfoPhase[0]) * sprDepth;
                sprModB = std::cos(lfoPhase[1]) * sprDepth;
                if (!needFdn)
                {
                    lfoPhase[0] += lfoInc[0];
                    if (lfoPhase[0] >= juce::MathConstants<float>::twoPi) lfoPhase[0] -= juce::MathConstants<float>::twoPi;
                    lfoPhase[1] += lfoInc[1];
                    if (lfoPhase[1] >= juce::MathConstants<float>::twoPi) lfoPhase[1] -= juce::MathConstants<float>::twoPi;
                }
            }
            float tapA = springLineA.readFrac(springLineA.baseDelaySamples + sprModA);
            float tapB = springLineB.readFrac(springLineB.baseDelaySamples + sprModB);

            // Progressive HF damping + anti-mud HPF inside spring tank
            springLineA.dampState = flushDenormal((1.0f - effDamp) * tapA + effDamp * springLineA.dampState);
            springLineB.dampState = flushDenormal((1.0f - effDamp) * tapB + effDamp * springLineB.dampState);
            tapA = springLineA.dampState;
            tapB = springLineB.dampState;

            const float hpA = flushDenormal(tapA - springLineA.hpPrevIn + tankHpCoeff * springLineA.hpState);
            springLineA.hpPrevIn = tapA; springLineA.hpState = hpA;
            const float hpB = flushDenormal(tapB - springLineB.hpPrevIn + tankHpCoeff * springLineB.hpState);
            springLineB.hpPrevIn = tapB; springLineB.hpState = hpB;

            tapA = hpA + frzBlend * (tapA - hpA);
            tapB = hpB + frzBlend * (tapB - hpB);

            // Cascaded 6-stage dispersive allpass chain -> authentic mechanical spring chirp/boing!
            float dispA = spInL * splashGain + (0.86f * tapA - 0.14f * tapB) * effFb;
            float dispB = spInR * splashGain + (0.86f * tapB + 0.14f * tapA) * effFb;

            for (int s = 0; s < kSpringDispStages; ++s)
            {
                dispA = springDispA[static_cast<size_t>(s)].process(dispA, dispG);
                dispB = springDispB[static_cast<size_t>(s)].process(dispB, dispG);
            }

            // Warm mechanical tank soft saturation (prevents harsh metallic ringing)
            const float writeA = flushDenormal(fastTanh(dispA * 0.85f) * (1.0f / 0.85f));
            const float writeB = flushDenormal(fastTanh(dispB * 0.85f) * (1.0f / 0.85f));
            springLineA.write(writeA);
            springLineB.write(writeB);

            // Stereo dual-spring pickup extraction
            sprWetL = (0.78f * tapA + 0.22f * dispA) * 0.88f;
            sprWetR = (0.78f * tapB + 0.22f * dispB) * 0.88f;
        }

        float wetL = fdnWetL + sprB * (sprWetL - fdnWetL);
        float wetR = fdnWetR + sprB * (sprWetR - fdnWetR);

        // 3. Clean-DI Dynamic Ducking on WET reverb only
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

        wetL = wetOutHpfL.processSample(wetL) * wetGateG * duckGain;
        wetR = wetOutHpfR.processSample(wetR) * wetGateG * duckGain;

        blockWetPeak = std::max(blockWetPeak, std::max(std::abs(wetL), std::abs(wetR)));
        wetSumSq += static_cast<double>(wetL * wetL + wetR * wetR) * 0.5;

        // Dry-preserving stereo balance
        const float dryGain = (mixVal <= 0.5f) ? 1.0f : (1.0f - (mixVal - 0.5f) * 2.0f);
        const float wetGain = (mixVal <= 0.5f) ? (mixVal * 2.0f) : 1.0f;

        left[i]  = inL * dryGain + wetL * wetGain;
        right[i] = inR * dryGain + wetR * wetGain;
    }

    const float blockRms = static_cast<float>(std::sqrt(wetSumSq / static_cast<double>(std::max(1, n))));
    tailEnergy = flushDenormal(0.85f * tailEnergy + 0.15f * blockRms);
    if (!secondarySlot)
        state.reverbDuckGrDb.store(worstDuckGrDb, std::memory_order_relaxed);

    // Trails ON Auto-Sleep: 500 ms below -90 dBFS -> 0% CPU sleep!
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

    // Gentle RMS energy servo when Freeze / Pad is active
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
