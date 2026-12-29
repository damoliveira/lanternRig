#include "DSP/StereoReverb.h"
#include "DSP/ShimmerPitch.h"
#include "DSP/Hadamard.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
// Hermite 4-point circular ring read (used by SUPERNOVA MicroPitch, Tri-Harmonic Shimmer & Micro-Grains)
inline float readRingHermite(const float* buf, int mask, int writePos, float delaySamples) noexcept
{
    const float d  = std::clamp(delaySamples, 3.0f, static_cast<float>(mask - 4));
    const int   id = static_cast<int>(d);
    const float t  = d - static_cast<float>(id);
    const float ym1 = buf[(writePos - id + 1) & mask];
    const float y0  = buf[(writePos - id)     & mask];
    const float y1  = buf[(writePos - id - 1) & mask];
    const float y2  = buf[(writePos - id - 2) & mask];
    const float c1  = 0.5f * (y1 - ym1);
    const float c2  = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    const float c3  = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * t + c2) * t + c1) * t + y0;
}

} // namespace

void StereoReverb::prepare(double sampleRate, int maxBlockSize, bool spreadShimmer)
{
    fs       = std::max(8000.0, sampleRate);
    maxBlock = std::max(64, maxBlockSize);

    // Pre-delay up to 250 ms (+ safety headroom, power-of-2 ring buffer)
    // Maximum pre-delay plus the last hall reflection and interpolation guard.
    const int minPre = static_cast<int>(std::ceil(fs * 0.32)) + 2;
    int prePow2 = 1;
    while (prePow2 < minPre) prePow2 <<= 1;
    preDelayMask = prePow2 - 1;
    preDelayL.assign(static_cast<size_t>(prePow2), 0.0f);
    preDelayR.assign(static_cast<size_t>(prePow2), 0.0f);

    // Diffuser prime times (up to ~35 ms at any SR)
    const double srScale = fs / 48000.0;
    // Independent stereo diffusion before the late field. Delay lengths in samples at 48 kHz.
    constexpr int cloudLengthsL[] = { 283, 499, 827, 1301 };
    constexpr int cloudLengthsR[] = { 337, 571, 941, 1459 };
    constexpr float cloudRates[] = { 0.19f, 0.31f, 0.43f, 0.59f };
    for (size_t stage = 0; stage < cloudLeft.size(); ++stage)
    {
        const auto prepareCloudLine = [&](ModAllpassLine& line, int length, float phase)
        {
            line.baseDelay = static_cast<float>(length * srScale);
            line.modDepth = static_cast<float>((14.0 + 4.0 * stage) * srScale);
            line.lfoPhase = phase;
            line.lfoInc = static_cast<float>(cloudRates[stage] / fs);
            line.allocate(static_cast<int>(std::ceil(line.baseDelay + line.modDepth)));
        };
        const float phase = 0.17f * static_cast<float>(stage);
        prepareCloudLine(cloudLeft[stage], cloudLengthsL[stage], phase);
        prepareCloudLine(cloudRight[stage], cloudLengthsR[stage], phase + 0.25f);
    }
    const auto prepareReturn = [&](auto& lines, float scale)
    {
        constexpr float lengths[] = { 541, 733, 1217, 1597 };
        constexpr float rates[] = { .173f, .263f, .407f, .323f };
        for (size_t k = 0; k < lines.size(); ++k)
        {
            auto& line = lines[k];
            line.baseDelay = float(lengths[k] * srScale * scale);
            line.modDepth = float((22. + 6. * k) * srScale * scale);
            line.lfoPhase = .23f * float(k);
            line.lfoInc = float(rates[k] / fs);
            line.allocate(int(std::ceil(line.baseDelay + line.modDepth)));
        }
    };
    prepareReturn(cloudReturn, 1.35f);
    prepareReturn(shimmerReturn, .46f);
    constexpr float fieldLengths[]{353,557,809,1051};
    for(size_t k=0;k<shimmerField.size();++k)
    {
        auto& line=shimmerField[k];
        line.baseDelaySamples=fieldLengths[k]*float(srScale);
        line.allocate(int(std::ceil(line.baseDelaySamples)));
    }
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
    const int shimBlock    = std::max(512, int(std::round(fs*.032)));
    const int shimInterval = std::max(96, int(std::round(fs*.006)));
    shimmerQuantum = std::max(16,int(std::round(fs*.001)));
    // Split spectral work over a hop. The shortest return tap (7.35 ms)
    // must still be ahead of the resulting 6 ms write-back, even at low rates.
    const bool split = spreadShimmer && int(shimmerField.front().baseDelaySamples) > shimInterval;
    shimmerStretch.configure(1, shimBlock, shimInterval, split);
    shimmerStretchB.configure(1, shimBlock, shimInterval, split);
    shimmerControls.assign(split ? size_t(shimInterval) : 0, {});
    appliedShimmerCutoff = -1.f;
    // Half a hop separates the two expensive FFTs without increasing
    // analysis/synthesis latency or shortening the spectral window.
    shimmerSilence.assign(size_t(shimInterval / 2), 0.f);
    shimmerVoiceB.assign(std::max(shimmerSilence.size(), size_t(shimmerQuantum)), 0.f);
    voiceBalance.reset(fs, 0.035);
    shimmerRegen.reset(fs, 0.045);

    shimmerFeedBuf.assign(size_t(shimmerQuantum), 0.f);
    shimmerOutBuf.assign(size_t(shimmerQuantum), 0.f);

    shimmerHpf.setHighPass(fs, 165.0, 0.7071);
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
    supernovaBlendSmooth.reset(fs, 0.045);
    hexTank.prepare(fs);
    hexBlend.reset(fs,.060);
    codexTank.prepare(fs);
    codexBlend.reset(fs, 0.060);
    codexBlend.setCurrentAndTargetValue(0.0f);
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
    supernovaBlendSmooth.setCurrentAndTargetValue(0.0f);
    modSmooth.setCurrentAndTargetValue(0.35f);
    dripSmooth.setCurrentAndTargetValue(0.48f);

    // 8 uncorrelated LFO rates (0.42 .. 0.77 Hz) & evenly spread initial phases for lush 3D tank motion
    static constexpr float kLfoRates[kNumFdnLines] = { 0.43f, 0.51f, 0.59f, 0.67f, 0.47f, 0.55f, 0.63f, 0.74f };
    for (int k = 0; k < kNumFdnLines; ++k)
    {
        lfoPhase[static_cast<size_t>(k)] = juce::MathConstants<float>::twoPi * (static_cast<float>(k) / static_cast<float>(kNumFdnLines));
        lfoInc[static_cast<size_t>(k)]   = juce::MathConstants<float>::twoPi * kLfoRates[k] / static_cast<float>(fs);
    }

    // =========================================================================
    // EXCLUSIVE SUPERNOVA ENGINE PRE-ALLOCATION (ZERO RT ALLOCATIONS!)
    // =========================================================================
    // A1. Warm Upper-Mid Exciter (1.5-4.5 kHz) + 3D MicroPitch Halo (0-42 ms, +7c L / -7c R)
    snExciterHpL.setHighPass(fs, 1500.0, 0.7071);
    snExciterHpR.setHighPass(fs, 1500.0, 0.7071);
    snExciterLpL.setLowPass(fs,  4500.0, 0.7071);
    snExciterLpR.setLowPass(fs,  4500.0, 0.7071);

    const int minHalo = static_cast<int>(std::ceil(fs * 0.085));
    int haloPow2 = 1;
    while (haloPow2 < minHalo) haloPow2 <<= 1;
    snHaloMask = haloPow2 - 1;
    snHaloBufL.assign(static_cast<size_t>(haloPow2), 0.0f);
    snHaloBufR.assign(static_cast<size_t>(haloPow2), 0.0f);
    snHaloWrite = 0;

    snMpWinSmp  = static_cast<float>(fs * 0.028); // 28 ms Hann window
    snMpBaseSmp = static_cast<float>(fs * 0.004); // 4 ms base -> spans 4..32 ms (< 42 ms)
    snMpIncL    = 0.0040516f / std::max(64.0f, snMpWinSmp); // +7 cents = 2^(+7/1200) - 1
    snMpIncR    = 0.0040353f / std::max(64.0f, snMpWinSmp); // -7 cents = 1 - 2^(-7/1200)
    snMpPhaseL  = 0.0f;
    snMpPhaseR  = 0.25f;

    // 4-tap 3D Early Reflection constellation + cross-tap (8..41 ms)
    static constexpr float kErMsL[5] = { 8.3f, 16.7f, 27.1f, 39.4f, 13.5f };
    static constexpr float kErMsR[5] = { 11.1f, 21.3f, 31.9f, 41.2f, 15.9f };
    for (int t = 0; t < 5; ++t)
    {
        snErTapL[static_cast<size_t>(t)] = static_cast<float>(kErMsL[t] * 0.001 * fs);
        snErTapR[static_cast<size_t>(t)] = static_cast<float>(kErMsR[t] * 0.001 * fs);
    }

    // A2. Ultra-Dense 4-Stage Modulated Input Diffusion (0.35-0.75 Hz out-of-phase LFOs)
    static constexpr float kSnDiffBaseL[kNumDiffusers] = { 199.0f, 347.0f, 571.0f, 883.0f };
    static constexpr float kSnDiffBaseR[kNumDiffusers] = { 223.0f, 389.0f, 613.0f, 941.0f };
    static constexpr float kSnDiffRate[kNumDiffusers]  = { 0.37f,  0.49f,  0.61f,  0.73f  };
    static constexpr float kSnDiffDepth[kNumDiffusers] = { 8.0f,   10.5f,  13.0f,  15.5f  };
    for (int d = 0; d < kNumDiffusers; ++d)
    {
        const float lenL = static_cast<float>(kSnDiffBaseL[d] * srScale);
        const float lenR = static_cast<float>(kSnDiffBaseR[d] * srScale);
        const float dep  = static_cast<float>(kSnDiffDepth[d] * srScale);
        snDiffL[static_cast<size_t>(d)].allocate(static_cast<int>(std::ceil(lenL + dep * 2.0f + 16.0f)));
        snDiffR[static_cast<size_t>(d)].allocate(static_cast<int>(std::ceil(lenR + dep * 2.0f + 16.0f)));
        snDiffL[static_cast<size_t>(d)].baseDelay = lenL;
        snDiffR[static_cast<size_t>(d)].baseDelay = lenR;
        snDiffL[static_cast<size_t>(d)].modDepth  = dep;
        snDiffR[static_cast<size_t>(d)].modDepth  = dep;
        snDiffL[static_cast<size_t>(d)].lfoPhase  = static_cast<float>(d) * 0.17f;
        snDiffR[static_cast<size_t>(d)].lfoPhase  = static_cast<float>(d) * 0.17f + 0.25f;
        snDiffL[static_cast<size_t>(d)].lfoInc    = kSnDiffRate[d] / static_cast<float>(fs);
        snDiffR[static_cast<size_t>(d)].lfoInc    = (kSnDiffRate[d] * 1.04f) / static_cast<float>(fs);
    }

    // B1. Deeply Modulated 16-Channel Orthonormal Hadamard FDN Tank
    static constexpr float kSnPrimes[kNumSupernovaFdn] = {
        1637, 1907, 2203, 2521, 2857, 3209, 3583, 3989,
        4421, 4877, 5351, 5861, 6397, 6961, 7547, 8161
    };
    const int maxSnFdn = static_cast<int>(std::ceil(fs * 0.21));
    double snSumSec = 0.0;
    for (int k = 0; k < kNumSupernovaFdn; ++k)
    {
        auto& line = snFdn[static_cast<size_t>(k)];
        line.allocate(maxSnFdn);
        line.baseDelaySamples = line.oldBaseDelaySamples = static_cast<float>(kSnPrimes[k] * srScale);
        snSumSec += static_cast<double>(line.baseDelaySamples) / fs;

        // Layer 1: Slow lush chorale drift (0.18 - 0.38 Hz)
        const float slowHz = 0.18f + 0.20f * (static_cast<float>(k) / 15.0f);
        // Layer 2: Swirling shimmer-chorus (0.65 - 1.15 Hz, decorrelated prime order)
        const float fastHz = 0.65f + 0.50f * (static_cast<float>((k * 7 + 3) % 16) / 15.0f);
        snLfoSlowPhase[static_cast<size_t>(k)] = static_cast<float>(k) / 16.0f;
        snLfoFastPhase[static_cast<size_t>(k)] = static_cast<float>((k * 5 + 1) % 16) / 16.0f;
        snLfoSlowInc[static_cast<size_t>(k)]   = slowHz / static_cast<float>(fs);
        snLfoFastInc[static_cast<size_t>(k)]   = fastHz / static_cast<float>(fs);
    }
    snMeanLineSec = static_cast<float>(snSumSec / static_cast<double>(kNumSupernovaFdn));

    // B2. Imposing Tri-Harmonic Shimmer Core (+1 Oct, +5th, -1 Oct Sub-Foundation)
    const int minShim = static_cast<int>(std::ceil(fs * 0.18));
    int shimPow2 = 1;
    while (shimPow2 < minShim) shimPow2 <<= 1;
    snShimMask = shimPow2 - 1;
    snShimBuf.assign(static_cast<size_t>(shimPow2), 0.0f);
    snShimWrite = 0;

    snShimPreHpf.setHighPass(fs, 120.0, 0.7071);
    snShimPreLpf.setLowPass(fs, 6500.0, 0.7071);
    snOctUpHpfL.setHighPass(fs, 260.0, 0.7071);
    snOctUpHpfR.setHighPass(fs, 260.0, 0.7071);
    snFifthLpf.setLowPass(fs, 4600.0, 0.7071);
    snSubHpf.setHighPass(fs, 90.0, 0.7071);
    snSubLpf.setLowPass(fs, 380.0, 0.7071);
    snOctWinSmp    = static_cast<float>(fs * 0.058); // 58 ms
    snFifthWinSmp  = static_cast<float>(fs * 0.068); // 68 ms
    snSubWinSmp    = static_cast<float>(fs * 0.082); // 82 ms
    snCachedToneHz = -1.0f;

    // B3. Evolving Micro-Granular Sparkle Artifacts (4 staggered 45-110 ms Hann grains)
    const int minGrain = static_cast<int>(std::ceil(fs * 0.36));
    int grainPow2 = 1;
    while (grainPow2 < minGrain) grainPow2 <<= 1;
    snGrainMask = grainPow2 - 1;
    snGrainBufL.assign(static_cast<size_t>(grainPow2), 0.0f);
    snGrainBufR.assign(static_cast<size_t>(grainPow2), 0.0f);
    snGrainWrite = 0;

    static constexpr float kGrainMs[kNumSupernovaGrains]    = { 53.0f, 71.0f, 89.0f, 107.0f };
    static constexpr float kGrainRatio[kNumSupernovaGrains] = { 2.0000f, 2.0069f, 1.0046f, 0.9954f };
    static constexpr float kGrainPanHz[kNumSupernovaGrains] = { 0.19f, 0.27f, 0.34f, 0.43f };
    static constexpr float kGrainWt[kNumSupernovaGrains]    = { 0.40f, 0.38f, 0.28f, 0.28f };
    for (int g = 0; g < kNumSupernovaGrains; ++g)
    {
        auto& gr = snGrains[static_cast<size_t>(g)];
        gr.lenSamples = std::max(256.0f, static_cast<float>(kGrainMs[g] * 0.001 * fs));
        gr.phase      = static_cast<float>(g) * 0.25f;
        gr.phaseInc   = 1.0f / gr.lenSamples;
        gr.pitchRatio = kGrainRatio[g];
        gr.startDelay = std::max(gr.lenSamples * std::max(0.0f, gr.pitchRatio - 1.0f) + 32.0f,
                                 static_cast<float>((0.045 + 0.032 * g) * fs));
        gr.panPhase   = static_cast<float>(g) * 0.25f;
        gr.panInc     = kGrainPanHz[g] / static_cast<float>(fs);
        gr.gainWeight = kGrainWt[g];
        gr.useRightCh = (g & 1) != 0;
    }

    snGrainHpfL.setHighPass(fs, 420.0, 0.7071);
    snGrainHpfR.setHighPass(fs, 420.0, 0.7071);
    snCachedAirDb = -99.0f;

    freezeEngageStep  = 1.0f / std::max(1.0f, static_cast<float>(fs * 0.025));
    freezeReleaseStep = 1.0f / std::max(1.0f, static_cast<float>(fs * 0.040));
    freezeLevel = 0.0f;

    hexBlend.setCurrentAndTargetValue(0.f);
    activeModeInt = -1;
    clearedOnHardBypass = false;
    fieldDirty = springDirty = supernovaDirty = true;
    configureModeGeometry(ReverbMode::Hall, false);
    reset();
}

void StereoReverb::reset() noexcept
{
    hexTank.reset();
    codexTank.reset();
    std::fill(preDelayL.begin(), preDelayL.end(), 0.0f);
    std::fill(preDelayR.begin(), preDelayR.end(), 0.0f);
    preDelayWrite = 0;
    // Several engines may have run during a crossfade. Clear the union
    // since the last reset, including an outgoing engine even if now idle.
    if (fieldDirty)
    {
        for (auto& line : cloudLeft) line.clear();
        for (auto& line : cloudRight) line.clear();
        for (auto& line : cloudReturn) line.clear();
        for (auto& d : diffL) d.clear();
        for (auto& d : diffR) d.clear();
        for (auto& line : fdn) line.clear();
    }
    if (springDirty)
    {
        springInHpfL.reset();
        springInHpfR.reset();
        for (auto& s : springDispA) s.clear();
        for (auto& s : springDispB) s.clear();
        springLineA.clear();
        springLineB.clear();
    }

    // Shimmer clears both pitch engines, filters and returns on activation.
    // Its entire input quantum is overwritten before either FFT reads it.
    wetOutHpfL.reset();
    wetOutHpfR.reset();

    if (supernovaDirty)
    {
        // Clear SUPERNOVA buffers & filter states cleanly
        snExciterHpL.reset(); snExciterHpR.reset();
        snExciterLpL.reset(); snExciterLpR.reset();
        std::fill(snHaloBufL.begin(), snHaloBufL.end(), 0.0f);
        std::fill(snHaloBufR.begin(), snHaloBufR.end(), 0.0f);
        snHaloWrite = 0;
        for (auto& d : snDiffL) d.clear();
        for (auto& d : snDiffR) d.clear();
        for (auto& l : snFdn)   l.clear();
        std::fill(snShimBuf.begin(), snShimBuf.end(), 0.0f);
        snShimWrite = 0;
        snShimPreHpf.reset(); snShimPreLpf.reset();
        snOctUpHpfL.reset();  snOctUpHpfR.reset();
        snOctUpLpfL.reset();  snOctUpLpfR.reset();
        snFifthLpf.reset();
        snSubHpf.reset();     snSubLpf.reset();
        std::fill(snGrainBufL.begin(), snGrainBufL.end(), 0.0f);
        std::fill(snGrainBufR.begin(), snGrainBufR.end(), 0.0f);
        snGrainWrite = 0;
        snGrainHpfL.reset();  snGrainHpfR.reset();
        snAirShelfL.reset();  snAirShelfR.reset();
        snTankOutL = snTankOutR = 0.0f;
        snGrainRetL = snGrainRetR = 0.0f;
        snShimRetL = snShimRetR = 0.0f;
    }
    fieldDirty = springDirty = supernovaDirty = false;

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
    previousSpace = crossfadeFromCurrent ? currentSpace : mode;
    currentSpace = mode;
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

void StereoReverb::processShimmerQuantum(int pitchA, int pitchB) noexcept
{
    const bool unison = pitchA == pitchB;
    const auto process = [](auto& voice, float* src, float* dst, int size, int pitch)
    {
        if (voice.splitComputation())
            voice.process(ShimmerInput{src, pitch}, size, dst, size);
        else
            voice.process(&src, size, &dst, size);
    };
    float energy = 0;
    for (float x : shimmerFeedBuf) energy += x * x;
    // Match Signalsmith's energy floor, measured over the input quantum.
    const bool silent = energy < 1.e-15f;
    if (shimmerSleeping)
    {
        // Prime B during the silent lead-in if available. Discard this
        // output: both live voices consume exactly the same sample range.
        if (!shimmerBPrimed && !unison)
        {
            const auto offset = int(shimmerSilence.size());
            process(shimmerStretchB, shimmerSilence.data(), shimmerVoiceB.data(), offset, pitchB);
            juce::FloatVectorOperations::clear(shimmerVoiceB.data(), shimmerQuantum);
            shimmerBPrimed = true;
        }
        if (silent) return;
        // An edit during silence may have returned both voices to unison.
        if (unison && shimmerBPrimed) shimmerStretchB.reset();
        shimmerSleeping = false;
    }

    // Let both analysis windows drain before sleeping. Otherwise Stretch
    // restarts its two frame clocks together after a long pause.
    shimmerQuietSamples = silent ? shimmerQuietSamples + shimmerQuantum : 0;
    if (shimmerQuietSamples >= 2 * shimmerStretch.blockSamples())
    {
        shimmerStretch.reset();
        shimmerStretchB.reset();
        juce::FloatVectorOperations::clear(shimmerOutBuf.data(), shimmerQuantum);
        juce::FloatVectorOperations::clear(shimmerVoiceB.data(), shimmerQuantum);
        shimmerSleeping = true;
        shimmerBPrimed = false;
        return;
    }

    process(shimmerStretch, shimmerFeedBuf.data(), shimmerOutBuf.data(), shimmerQuantum, pitchA);
    process(shimmerStretchB, shimmerFeedBuf.data(), shimmerVoiceB.data(), shimmerQuantum, pitchB);
}

void StereoReverb::processStereo(float* left, float* right, int numSamples, RigState& state,
                                 const float* cleanSidechainEnv, AmbientHold* smartGain) noexcept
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

    const int  modeInt = std::clamp((secondarySlot ? state.reverb2Mode : state.reverbMode).load(std::memory_order_relaxed), 0, lastReverbMode);
    const auto mode    = static_cast<ReverbMode>(modeInt);
    const bool isHex = mode == ReverbMode::Hex;
    const bool firstDedicatedBlock = activeModeInt < 0 && (mode == ReverbMode::Codex || isHex);
    if (modeInt != activeModeInt)
    {
        const bool wasInitialized = (activeModeInt >= 0);
        activeModeInt = modeInt;
        // Codex and Supernova also set the shared pitch activity indicator.
        if (mode == ReverbMode::Shimmer)
            shimmerWasActive = false;
        if (wasInitialized && mode == ReverbMode::Cloud)
        {
            for (auto& line : cloudLeft) line.clear();
            for (auto& line : cloudRight) line.clear();
            for (auto& line : cloudReturn) line.clear();
        }
        if (mode == ReverbMode::Codex && codexBlend.getCurrentValue() == 0.0f)
            codexTank.reset();
        if (isHex && hexBlend.getCurrentValue()==0.f) hexTank.reset();
        if (!isHex && mode != ReverbMode::Supernova && mode != ReverbMode::Codex)
            configureModeGeometry(mode, wasInitialized);
        if (!wasInitialized)
        {
            springBlendSmooth.setCurrentAndTargetValue(mode == ReverbMode::Spring ? 1.0f : 0.0f);
            hexBlend.setCurrentAndTargetValue(isHex ? 1.f : 0.f);
            codexBlend.setCurrentAndTargetValue(mode == ReverbMode::Codex ? 1.0f : 0.0f);
            supernovaBlendSmooth.setCurrentAndTargetValue(mode == ReverbMode::Supernova ? 1.0f : 0.0f);
        }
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

    if (firstDedicatedBlock)
    {
        preDelaySmooth.setCurrentAndTargetValue(preMs * 0.001f * static_cast<float>(fs));
        mixSmooth.setCurrentAndTargetValue(mixN);
        modSmooth.setCurrentAndTargetValue(modN);
        shimmerSmooth.setCurrentAndTargetValue(shimN);
    }
    preDelaySmooth.setTargetValue(preMs * 0.001f * static_cast<float>(fs));
    mixSmooth.setTargetValue(mixN);
    modSmooth.setTargetValue(modN);
    dripSmooth.setTargetValue(dripN);
    springBlendSmooth.setTargetValue((mode == ReverbMode::Spring) ? 1.0f : 0.0f);
    supernovaBlendSmooth.setTargetValue((mode == ReverbMode::Supernova) ? 1.0f : 0.0f);
    hexBlend.setTargetValue(isHex ? 1.f : 0.f);
    codexBlend.setTargetValue(mode == ReverbMode::Codex ? 1.0f : 0.0f);
    const bool autoProtected = state.autoProtectTripped.load(std::memory_order_relaxed);
    const bool pitched = mode == ReverbMode::Shimmer || mode == ReverbMode::Supernova || mode == ReverbMode::Codex;
    shimmerSmooth.setTargetValue(pitched && !autoProtected ? shimN : 0.0f);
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
        case ReverbMode::Cloud:     minRt60 = 1.60f; maxRt60 = 22.0f; break;
        case ReverbMode::Shimmer:   minRt60 = 0.75f; maxRt60 = 20.0f; break;
        case ReverbMode::TightRoom: minRt60 = 0.22f; maxRt60 =  1.8f; break;
        case ReverbMode::Spring:    minRt60 = 0.45f; maxRt60 =  4.8f; break;
        case ReverbMode::Supernova: minRt60 = 1.20f; maxRt60 = 24.0f; break;
        default: break;
    }
    // Give the middle of the Supernova decay control more sustain at the same endpoints.
    const float decayLift = mode == ReverbMode::Cloud ? 0.53f
                          : mode == ReverbMode::Shimmer ? 0.74f
                          : mode == ReverbMode::Supernova ? 0.32f : 0.0f;
    const float decayCurve = decayN + decayLift * decayN * (1.0f - decayN);
    const float rt60Sec = minRt60 * std::pow(maxRt60 / minRt60, decayCurve);

    const float activeMeanSec = (mode == ReverbMode::Supernova) ? snMeanLineSec
                              : (mode == ReverbMode::Spring)    ? springMeanSec
                                                                : meanLineSeconds;
    const float maxSafeFb = (mode == ReverbMode::Shimmer)
        ? (0.9945f - 0.010f * shimN)
        : (mode == ReverbMode::Supernova)
            ? (0.9960f - 0.012f * shimN)
            : ((mode == ReverbMode::Spring) ? 0.975f : 0.9965f);
    const float targetFb = (!enabled && !trails)
        ? 0.0f
        : std::clamp(std::pow(10.0f, (-3.0f * activeMeanSec) / std::max(0.20f, rt60Sec)), 0.0f, maxSafeFb);
    decayFbSmooth.setTargetValue(targetFb);

    // Mode-tuned HF damping inside tank (Cloud silky warm, Plate crisp metallic, Spring vintage roll-off)
    const double minDampHz = (mode == ReverbMode::Plate)     ? 2600.0
                           : (mode == ReverbMode::TightRoom) ? 2400.0
                           : (mode == ReverbMode::Spring)    ? 1700.0
                           : (mode == ReverbMode::Cloud)     ? 1450.0
                           : (mode == ReverbMode::Shimmer)   ? 2100.0
                                                             : 1300.0;
    const double maxDampHz = (mode == ReverbMode::Plate)     ? 15500.0
                           : (mode == ReverbMode::TightRoom) ? 14000.0
                           : (mode == ReverbMode::Spring)    ?  7600.0
                           : (mode == ReverbMode::Cloud)     ? 11500.0
                           : (mode == ReverbMode::Shimmer)   ? 15000.0
                                                             : 12000.0;
    const double dampHz      = minDampHz * std::pow(maxDampHz / minDampHz, static_cast<double>(toneN));
    const float  targetDampA = static_cast<float>(std::exp(-2.0 * juce::MathConstants<double>::pi * dampHz / fs));
    dampSmooth.setTargetValue(targetDampA);

    const double targetTankHpHz = (mode == ReverbMode::TightRoom) ? 180.0
                                : (mode == ReverbMode::Plate)     ? 150.0
                                : (mode == ReverbMode::Spring)    ? 160.0
                                : (mode == ReverbMode::Cloud)     ?  68.0
                                : (mode == ReverbMode::Shimmer)   ?  78.0
                                : (mode == ReverbMode::Hall)      ?  96.0
                                : (mode == ReverbMode::Supernova) ?  76.0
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

    // Both voices share the same excitation and remain idle outside Shimmer.
    const int n = std::min(numSamples, maxBlock);
    const bool runShimmer = !autoProtected && (mode == ReverbMode::Shimmer)
        && (shimN > 0.005f || shimmerSmooth.getCurrentValue() > 0.005f);

    ShimmerSettings settings;
    if (runShimmer)
    {
        settings = (secondarySlot ? state.shimmer2 : state.shimmer).read();
        if (!shimmerStretch.splitComputation())
        {
            shimmerStretch.setTransposeSemitones(float(settings.pitchA), .18f);
            shimmerStretchB.setTransposeSemitones(float(settings.pitchB), .18f);
        }
        if (!shimmerWasActive)
        {
            shimmerStretch.reset();
            shimmerStretchB.reset();
            voiceBalance.setCurrentAndTargetValue(settings.balance);
            shimmerRegen.setCurrentAndTargetValue(settings.regen);
            shimmerCursor = 0;
            shimmerControlPos = 0;
            std::fill(shimmerControls.begin(), shimmerControls.end(), ShimmerReturnSettings{});
            shimmerQuietSamples = 0;
            shimmerSleeping = true;
            shimmerBPrimed = false;
            shimmerInputLpf.reset();
            for (auto& line : shimmerReturn) line.clear();
            for (auto& line : shimmerField) line.clear();
            shimmerHpf.reset();
            shimmerLpf.reset();
            juce::FloatVectorOperations::clear(shimmerOutBuf.data(), shimmerQuantum);
            juce::FloatVectorOperations::clear(shimmerVoiceB.data(), shimmerQuantum);
        }

        voiceBalance.setTargetValue(settings.balance);
        shimmerRegen.setTargetValue(settings.regen);
        const float shimCutHz = std::min(0.42f * static_cast<float>(fs),
                                         1900.0f * std::pow(4.6f, settings.colour));
        if (std::abs(shimCutHz - cachedShimmerLpfHz) > 15.0f)
        {
            shimmerInputLpf.setLowPass(fs, .66*shimCutHz, .7071);
            cachedShimmerLpfHz = shimCutHz;
        }

    }
    shimmerWasActive = runShimmer;

    const bool needSupernova = (mode == ReverbMode::Supernova || supernovaBlendSmooth.getCurrentValue() > 0.001f);
    const bool needSpring    = (mode == ReverbMode::Spring || springBlendSmooth.getCurrentValue() > 0.001f);
    const bool needCodex = mode == ReverbMode::Codex || codexBlend.getCurrentValue() > 0.0f;
    const bool needHex=isHex || hexBlend.getCurrentValue()>0.f;
    if (needHex)
    {
        const auto& hex=secondarySlot ? state.hex2 : state.hex;
        hexTank.setTargets(hex.read(),decayN,toneN,isHex && enabled ? hex.listen->load() : 0);
    }
    const bool needFdn = (!isHex && mode != ReverbMode::Spring && mode != ReverbMode::Supernova && mode != ReverbMode::Codex)
                      || (springBlendSmooth.getCurrentValue() < 0.999f && supernovaBlendSmooth.getCurrentValue() < 0.999f
                          && codexBlend.getCurrentValue() < 0.999f && hexBlend.getCurrentValue()<.999f);
    fieldDirty |= needFdn;
    springDirty |= needSpring;
    supernovaDirty |= needSupernova;
    if (needCodex)
    {
        const auto c = (secondarySlot ? state.codex2 : state.codex).read();
        codexTank.setTargets(c, decayN, toneN, autoProtected);
        if (mode == ReverbMode::Codex && !autoProtected && (shimN + c.fifth + c.sub) > 0.005f)
            shimmerWasActive = true;
    }

    if (needSupernova)
    {
        // Update SUPERNOVA shimmer warmth LPF & airy 5.5 kHz studio shelf only when Tone moves!
        const float octCutHz = 3800.0f + 2600.0f * toneN;
        if (std::abs(octCutHz - snCachedToneHz) > 15.0f)
        {
            snOctUpLpfL.setLowPass(fs, static_cast<double>(octCutHz), 0.7071);
            snOctUpLpfR.setLowPass(fs, static_cast<double>(octCutHz), 0.7071);
            snCachedToneHz = octCutHz;
        }
        const float airDb = 0.8f + 2.2f * toneN;
        if (std::abs(airDb - snCachedAirDb) > 0.05f)
        {
            snAirShelfL.setHighShelf(fs, 5500.0, static_cast<double>(airDb), 0.7071);
            snAirShelfR.setHighShelf(fs, 5500.0, static_cast<double>(airDb), 0.7071);
            snCachedAirDb = airDb;
        }
        if (mode == ReverbMode::Supernova && !autoProtected && shimN > 0.005f)
            shimmerWasActive = true;
    }

    std::array<float, kNumFdnLines> fdnRead;
    std::array<float, kNumSupernovaFdn> snFdnRead;
    const float snOctInc   = 1.0f       / std::max(64.0f, snOctWinSmp);
    const float snFifthInc = 0.498307f  / std::max(64.0f, snFifthWinSmp);
    const float snSubInc   = 0.500000f  / std::max(64.0f, snSubWinSmp);
    const float snGrainMinStart = static_cast<float>(0.022 * fs);
    const float snGrainSpan     = static_cast<float>(0.165 * fs);
    double wetSumSq     = 0.0;
    float  blockWetPeak = 0.0f;
    float  worstDuckGrDb = 0.0f;
    float minHexGain=1.f;
    const float maxPreSafe = static_cast<float>(preDelayMask - 2);
    const float srRatio    = static_cast<float>(fs / 48000.0);
    const float modeModSmp = srRatio * (mode == ReverbMode::Cloud ? 19.0f
                                      : mode == ReverbMode::Shimmer ? 15.0f
                                      : mode == ReverbMode::Hall ? 10.0f
                                      : mode == ReverbMode::Plate ? 5.0f : 3.0f);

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
        const float enabledGain = inputSendSmooth.getNextValue();
        const float sendG    = enabledGain * (1.0f - frzBlend);
        const float wetGateG = wetOutGateSmooth.getNextValue();
        const float fbVal    = decayFbSmooth.getNextValue();
        const float dampVal  = dampSmooth.getNextValue();
        const float diffG    = diffGSmooth.getNextValue();
        const float crossSin = crossSinSmooth.getNextValue();
        const float crossCos = std::sqrt(std::max(0.0f, 1.0f - crossSin * crossSin));
        const float modeXf   = modeXfadeSmooth.getNextValue();
        const float sprB     = springBlendSmooth.getNextValue();
        const float snB      = supernovaBlendSmooth.getNextValue();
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
        float snWetL  = 0.0f, snWetR  = 0.0f;

        // ---------------------------------------------------------------------
        // 2A. Shared diffuse field with mode-specific stereo pickups.
        // ---------------------------------------------------------------------
        if (needFdn)
        {
            const float cloudBlend = currentSpace == ReverbMode::Cloud ? modeXf
                                   : previousSpace == ReverbMode::Cloud ? 1.0f - modeXf : 0.0f;
            float sourceL = preL, sourceR = preR;
            if (cloudBlend > 0.0f)
            {
                float bloomL = preL, bloomR = preR;
                const float depth = modVal * (0.65f + 0.35f * modVal);
                for (size_t stage = 0; stage < cloudLeft.size(); ++stage)
                {
                    const float l = cloudLeft[stage].process(bloomL, 0.68f, depth);
                    const float r = cloudRight[stage].process(bloomR, 0.68f, depth);
                    // Alternate the stereo rotation to spread echoes without adding energy.
                    const float cross = (stage & 1) ? -0.28f : 0.28f;
                    bloomL = 0.96f * l + cross * r;
                    bloomR = 0.96f * r - cross * l;
                }
                sourceL += cloudBlend * (bloomL - preL);
                sourceR += cloudBlend * (bloomR - preR);
            }
            float diffInL = diffL[0].process(sourceL, diffG, modeXf);
            float diffInR = diffR[0].process(sourceR, diffG, modeXf);
            diffInL = diffL[1].process(diffInL, diffG, modeXf);
            diffInR = diffR[1].process(diffInR, diffG, modeXf);

            const float crossL = crossCos * diffInL + crossSin * diffInR;
            const float crossR = crossCos * diffInR - crossSin * diffInL;
            diffInL = diffL[2].process(crossL, diffG, modeXf);
            diffInR = diffR[2].process(crossR, diffG, modeXf);
            diffInL = diffL[3].process(diffInL, diffG, modeXf);
            diffInR = diffR[3].process(diffInR, diffG, modeXf);

            float haloL = 0.f, haloR = 0.f;
            const float regen=runShimmer ? shimmerRegen.getNextValue() : 0.f;
            if (runShimmer)
            {
                const auto pos=size_t(shimmerCursor);
                const int hop = int(shimmerControls.size());
                ShimmerReturnSettings control {voiceBalance.getNextValue(), shimAmt, cachedShimmerLpfHz, {}};
                for (size_t k = 0; k < shimmerReturn.size(); ++k)
                    control.delays[k] = shimmerReturn[k].nextDelay(modVal);
                if (hop)
                {
                    std::swap(control, shimmerControls[size_t(shimmerControlPos)]);
                    if (++shimmerControlPos == hop) shimmerControlPos = 0;
                }
                float seedL = 0.f, seedR = 0.f;
                if (control.cutoff > 0.f)
                {
                    if (appliedShimmerCutoff != control.cutoff)
                    {
                        shimmerLpf.setLowPass(fs, control.cutoff, 0.7071);
                        appliedShimmerCutoff = control.cutoff;
                    }
                    const float voices = shimmerOutBuf[pos]*std::sqrt(1.f-control.balance)
                                       + shimmerVoiceB[pos]*std::sqrt(control.balance);
                    const float sh = shimmerLpf.processSample(shimmerHpf.processSample(voices))*1.08f;
                    const float excess = std::max(0.f, std::abs(sh)-.5f);
                    const float pitchedSample = (sh-std::copysign(excess*excess/(.5f+excess),sh))*control.amount;
                    const float leftTap = shimmerReturn[0].processAtDelay(pitchedSample, .59f, control.delays[0]);
                    const float rightTap = shimmerReturn[1].processAtDelay(pitchedSample, .59f, control.delays[1]);
                    seedL = shimmerReturn[2].processAtDelay(leftTap, .54f, control.delays[2]);
                    seedR = shimmerReturn[3].processAtDelay(rightTap, .54f, control.delays[3]);
                }
                float taps[4],sum=0;
                for(size_t k=0;k<4;++k)
                {
                    auto& line=shimmerField[k];
                    const float sample=line.readFrac(line.baseDelaySamples);
                    line.dampState=flushDenormal(.76f*sample+.24f*line.dampState);
                    taps[k]=line.dampState;
                    sum+=taps[k];
                }
                haloL=.82f*(taps[0]+taps[2]);
                haloR=.82f*(taps[1]-taps[3]);
                const float seeds[]{seedL,seedR,-seedR,seedL};
                for(size_t k=0;k<4;++k)
                {
                    auto& line = shimmerField[k];
                    // Feedback stays on the original clock. Deposit each delayed
                    // seed in its own earlier slot before either tap reads it.
                    const auto slot = size_t((line.writePos - hop) & line.mask);
                    line.write((.52f+.19f*regen)*(taps[k]-.5f*sum));
                    line.buf[slot] += .56f*seeds[k];
                }
            }
            // Reserve loop headroom at long decays, including both voices at unison.
            // The audible pitch return stays independent of this feedback limit.
            const float haloSend = regen * std::min(.22f, 1.3f * (1.f - fbVal)) * (1.f - frzBlend);
            const float feedL = diffInL + haloSend * haloL;
            const float feedR = diffInR + haloSend * haloR;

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
            {
                // The shifters listen exclusively to the late field, never the pick.
                const float tail = .92f * (fdnWetL + fdnWetR);
                // Consume the previous quantum before replacing it. Keep partial
                // frames across callbacks so small buffers never wait for maxBlock.
                shimmerFeedBuf[size_t(shimmerCursor)] = shimmerInputLpf.processSample(tail);
                if (++shimmerCursor == shimmerQuantum)
                {
                    shimmerCursor=0;
                    processShimmerQuantum(settings.pitchA, settings.pitchB);
                }
            }

            float driftL = 0.f, driftR = 0.f;
            if (cloudBlend > 0.f)
            {
                const float a = cloudReturn[0].process(fdnWetL, .66f, modVal);
                const float b = cloudReturn[1].process(fdnWetR, .66f, modVal);
                driftL = cloudReturn[2].process(.96f*a + .28f*b, .61f, modVal);
                driftR = cloudReturn[3].process(.96f*b - .28f*a, .61f, modVal);
            }

            // Pickups sit outside both feedback paths. Read reflections relative
            // to the moving pre-delay so that zero and maximum settings both work.
            const auto pickup = [&](ReverbMode space, bool rightChannel)
            {
                const auto& nearEar = rightChannel ? preDelayR : preDelayL;
                const auto& farEar = rightChannel ? preDelayL : preDelayR;
                const auto reflection = [&](const auto& buffer, int samples48)
                {
                    const int offset = juce::roundToInt(samples48 * srRatio);
                    const float a = buffer[static_cast<size_t>((p0 - offset) & preDelayMask)];
                    const float b = buffer[static_cast<size_t>((p1 - offset) & preDelayMask)];
                    return a + pFr * (b - a);
                };
                const float field = rightChannel ? fdnWetR : fdnWetL;
                switch (space)
                {
                    case ReverbMode::TightRoom:
                        return 1.12f * field + 0.23f * reflection(nearEar, rightChannel ? 239 : 151)
                             - 0.13f * reflection(farEar, rightChannel ? 397 : 463)
                             + 0.09f * reflection(nearEar, rightChannel ? 809 : 677);
                    case ReverbMode::Hall:
                        return 1.93f * field + 0.15f * reflection(nearEar, rightChannel ? 911 : 727)
                             + 0.08f * reflection(farEar, rightChannel ? 1481 : 1699)
                             - 0.06f * reflection(nearEar, rightChannel ? 2719 : 2381);
                    case ReverbMode::Plate:
                        return 1.74f * field + 0.25f * (rightChannel ? diffInR : diffInL);
                    case ReverbMode::Cloud:
                        return 1.54f * field + 1.13f * (rightChannel ? driftR : driftL)
                             + 0.15f * (rightChannel ? diffInR : diffInL);
                    case ReverbMode::Shimmer:
                        return 2.03f * field + 1.72f * (rightChannel ? haloR : haloL);
                    default:
                        return field;
                }
            };
            const auto blendedPickup = [&](bool rightChannel)
            {
                const float next = pickup(currentSpace, rightChannel);
                if (modeXf >= 1.0f) return next;
                const float prior = pickup(previousSpace, rightChannel);
                return prior + modeXf * (next - prior);
            };
            const float returnL = blendedPickup(false);
            const float returnR = blendedPickup(true);
            fdnWetL = returnL;
            fdnWetR = returnR;

            reverbMix::hadamard(fdnRead);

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
            const float pickupDrip = 0.12f + 0.24f * dripVal;
            sprWetL = 1.05f * tapA + 1.24f * pickupDrip * dispA;
            sprWetR = 1.05f * tapB + 1.24f * pickupDrip * dispB;
        }

        // ---------------------------------------------------------------------
        // 2C. EXCLUSIVE SUPERNOVA ENGINE (First-Strum 3D MicroPitch Halo +
        //     4-Stage Modulated Diffusers + 16-Ch Multi-Phase Hadamard FDN +
        //     Tri-Harmonic [-1 Oct / +5th / +1 Oct] Shimmer + 4-Grain Sparkle)
        // ---------------------------------------------------------------------
        if (needSupernova)
        {
            const float snModScale = 0.65f + 0.55f * modVal; // Signature lush modulation floor + user MOD boost
            const float snShimG    = autoProtected ? 0.0f : shimAmt;

            // --- A1: Instant "First-Strum Impact" Input Stage ---
            // Warm upper-mid harmonic exciter (1.5 - 4.5 kHz)
            const float midL = snExciterLpL.processSample(snExciterHpL.processSample(preL));
            const float midR = snExciterLpR.processSample(snExciterHpR.processSample(preR));
            const float excL = preL + fastTanh(midL * 2.4f) * 0.20f;
            const float excR = preR + fastTanh(midR * 2.4f) * 0.20f;

            snHaloBufL[static_cast<size_t>(snHaloWrite)] = excL;
            snHaloBufR[static_cast<size_t>(snHaloWrite)] = excR;

            // Opposing +7c (L) / -7c (R) dual-head Hann-windowed MicroPitch Halo (4..32 ms)
            const float pLA  = snMpPhaseL;
            const float pLB  = (pLA + 0.5f >= 1.0f) ? (pLA - 0.5f) : (pLA + 0.5f);
            const float wLA  = 0.5f - 0.5f * fastCos01(pLA);
            const float mpL  = readRingHermite(snHaloBufL.data(), snHaloMask, snHaloWrite, snMpBaseSmp + (1.0f - pLA) * snMpWinSmp) * wLA
                             + readRingHermite(snHaloBufL.data(), snHaloMask, snHaloWrite, snMpBaseSmp + (1.0f - pLB) * snMpWinSmp) * (1.0f - wLA);
            snMpPhaseL += snMpIncL;
            if (snMpPhaseL >= 1.0f) snMpPhaseL -= 1.0f;

            const float pRA  = snMpPhaseR;
            const float pRB  = (pRA + 0.5f >= 1.0f) ? (pRA - 0.5f) : (pRA + 0.5f);
            const float wRA  = 0.5f - 0.5f * fastCos01(pRA);
            const float mpR  = readRingHermite(snHaloBufR.data(), snHaloMask, snHaloWrite, snMpBaseSmp + pRA * snMpWinSmp) * wRA
                             + readRingHermite(snHaloBufR.data(), snHaloMask, snHaloWrite, snMpBaseSmp + pRB * snMpWinSmp) * (1.0f - wRA);
            snMpPhaseR += snMpIncR;
            if (snMpPhaseR >= 1.0f) snMpPhaseR -= 1.0f;

            // 3D Early Reflection Constellation (8..41 ms)
            auto readHaloTap = [](const float* b, int m, int wp, float d) noexcept -> float
            {
                const int idx = (wp - static_cast<int>(d)) & m;
                return b[static_cast<size_t>(idx)];
            };
            const float erL = 0.42f * readHaloTap(snHaloBufL.data(), snHaloMask, snHaloWrite, snErTapL[0])
                            - 0.34f * readHaloTap(snHaloBufL.data(), snHaloMask, snHaloWrite, snErTapL[1])
                            + 0.28f * readHaloTap(snHaloBufL.data(), snHaloMask, snHaloWrite, snErTapL[2])
                            - 0.22f * readHaloTap(snHaloBufL.data(), snHaloMask, snHaloWrite, snErTapL[3])
                            + 0.18f * readHaloTap(snHaloBufR.data(), snHaloMask, snHaloWrite, snErTapL[4]);
            const float erR = 0.42f * readHaloTap(snHaloBufR.data(), snHaloMask, snHaloWrite, snErTapR[0])
                            - 0.34f * readHaloTap(snHaloBufR.data(), snHaloMask, snHaloWrite, snErTapR[1])
                            + 0.28f * readHaloTap(snHaloBufR.data(), snHaloMask, snHaloWrite, snErTapR[2])
                            - 0.22f * readHaloTap(snHaloBufR.data(), snHaloMask, snHaloWrite, snErTapR[3])
                            + 0.18f * readHaloTap(snHaloBufL.data(), snHaloMask, snHaloWrite, snErTapR[4]);
            snHaloWrite = (snHaloWrite + 1) & snHaloMask;

            const float haloL = 0.58f * mpL + 0.42f * erL;
            const float haloR = 0.58f * mpR + 0.42f * erR;

            // --- A2: Ultra-Dense 4-Stage Modulated Input Diffusion ---
            const float fbAttn = (1.0f - 0.74f * frzBlend);
            float dL = 0.62f * excL + 0.38f * haloL + (snShimRetL * 0.28f + snGrainRetL * 0.11f) * snShimG * fbAttn;
            float dR = 0.62f * excR + 0.38f * haloR + (snShimRetR * 0.28f + snGrainRetR * 0.11f) * snShimG * fbAttn;

            dL = snDiffL[0].process(dL, 0.72f, snModScale);
            dR = snDiffR[0].process(dR, 0.72f, snModScale);
            dL = snDiffL[1].process(dL, 0.72f, snModScale);
            dR = snDiffR[1].process(dR, 0.72f, snModScale);

            const float rotL = 0.933f * dL + 0.360f * dR;
            const float rotR = 0.933f * dR - 0.360f * dL;
            dL = snDiffL[2].process(rotL, 0.72f, snModScale);
            dR = snDiffR[2].process(rotR, 0.72f, snModScale);
            dL = snDiffL[3].process(dL,   0.72f, snModScale);
            dR = snDiffR[3].process(dR,   0.72f, snModScale);

            // --- B1: Deeply Modulated 16-Channel Orthonormal Hadamard FDN Tank ---
            const float slowDepth = 20.0f * srRatio * snModScale;
            const float fastDepth =  7.5f * srRatio * snModScale;
            for (int k = 0; k < kNumSupernovaFdn; ++k)
            {
                auto& line = snFdn[static_cast<size_t>(k)];
                const float mOff = fastSin01(snLfoSlowPhase[static_cast<size_t>(k)]) * slowDepth
                                 + fastSin01(snLfoFastPhase[static_cast<size_t>(k)]) * fastDepth;
                snLfoSlowPhase[static_cast<size_t>(k)] += snLfoSlowInc[static_cast<size_t>(k)];
                if (snLfoSlowPhase[static_cast<size_t>(k)] >= 1.0f)
                    snLfoSlowPhase[static_cast<size_t>(k)] -= 1.0f;
                snLfoFastPhase[static_cast<size_t>(k)] += snLfoFastInc[static_cast<size_t>(k)];
                if (snLfoFastPhase[static_cast<size_t>(k)] >= 1.0f)
                    snLfoFastPhase[static_cast<size_t>(k)] -= 1.0f;

                float tap = line.readHermite(line.baseDelaySamples + mOff);
                line.dampState = flushDenormal((1.0f - effDamp) * tap + effDamp * line.dampState);
                tap = line.dampState;

                const float hpOut = flushDenormal(tap - line.hpPrevIn + tankHpCoeff * line.hpState);
                line.hpPrevIn = tap;
                line.hpState  = hpOut;
                snFdnRead[k]  = hpOut + frzBlend * (tap - hpOut);
            }

            snTankOutL = (snFdnRead[0] + snFdnRead[2] - snFdnRead[4] + snFdnRead[6]
                        + snFdnRead[8] - snFdnRead[10] + snFdnRead[12] - snFdnRead[14]) * 0.30f;
            snTankOutR = (snFdnRead[1] - snFdnRead[3] + snFdnRead[5] + snFdnRead[7]
                        - snFdnRead[9] + snFdnRead[11] - snFdnRead[13] + snFdnRead[15]) * 0.30f;

            reverbMix::hadamard(snFdnRead);

            const float snInScale = 0.28f;
            for (int k = 0; k < kNumSupernovaFdn; ++k)
            {
                const float inj = ((k & 1) == 0 ? dL : dR) * snInScale;
                // Warm tape-like in-loop soft saturation keeps 16-ch cloud lush & runaway-proof
                const float wr = flushDenormal(fastTanh((snFdnRead[k] * effFb + inj) * 0.48f) * (1.0f / 0.48f));
                snFdn[static_cast<size_t>(k)].write(wr);
            }

            // --- B2: Imposing Tri-Harmonic Shimmer Core (+1 Oct, +5th, -1 Oct Sub-Foundation) ---
            const float shimMonoIn = snShimPreLpf.processSample(snShimPreHpf.processSample((snTankOutL + snTankOutR) * 0.5f));
            snShimBuf[static_cast<size_t>(snShimWrite)] = shimMonoIn;

            float triL = 0.0f, triR = 0.0f;
            if (snShimG > 0.002f)
            {
                // +1 Octave (+12 ST, dual stereo-offset Hann grain phases for wide sparkle)
                const float poA = snOctPhase;
                const float poB = (poA + 0.5f >= 1.0f) ? (poA - 0.5f) : (poA + 0.5f);
                const float woA = 0.5f - 0.5f * fastCos01(poA);
                float octL = readRingHermite(snShimBuf.data(), snShimMask, snShimWrite, 4.0f + (1.0f - poA) * snOctWinSmp) * woA
                           + readRingHermite(snShimBuf.data(), snShimMask, snShimWrite, 4.0f + (1.0f - poB) * snOctWinSmp) * (1.0f - woA);

                const float poRA = (poA + 0.25f >= 1.0f) ? (poA - 0.75f) : (poA + 0.25f);
                const float poRB = (poRA + 0.5f >= 1.0f) ? (poRA - 0.5f) : (poRA + 0.5f);
                const float woRA = 0.5f - 0.5f * fastCos01(poRA);
                float octR = readRingHermite(snShimBuf.data(), snShimMask, snShimWrite, 4.0f + (1.0f - poRA) * snOctWinSmp) * woRA
                           + readRingHermite(snShimBuf.data(), snShimMask, snShimWrite, 4.0f + (1.0f - poRB) * snOctWinSmp) * (1.0f - woRA);

                octL = snOctUpLpfL.processSample(snOctUpHpfL.processSample(octL));
                octR = snOctUpLpfR.processSample(snOctUpHpfR.processSample(octR));

                // +5th (+7 ST, lush cathedral choir harmonic ~35% blend)
                const float pfA = snFifthPhase;
                const float pfB = (pfA + 0.5f >= 1.0f) ? (pfA - 0.5f) : (pfA + 0.5f);
                const float wfA = 0.5f - 0.5f * fastCos01(pfA);
                float fifthV = readRingHermite(snShimBuf.data(), snShimMask, snShimWrite, 4.0f + (1.0f - pfA) * snFifthWinSmp) * wfA
                             + readRingHermite(snShimBuf.data(), snShimMask, snShimWrite, 4.0f + (1.0f - pfB) * snFifthWinSmp) * (1.0f - wfA);
                fifthV = snFifthLpf.processSample(fifthV);

                // -1 Octave (-12 ST, colossal sub-foundation strictly band-passed 90-380 Hz ~26% blend)
                const float psA = snSubPhase;
                const float psB = (psA + 0.5f >= 1.0f) ? (psA - 0.5f) : (psA + 0.5f);
                const float wsA = 0.5f - 0.5f * fastCos01(psA);
                float subV = readRingHermite(snShimBuf.data(), snShimMask, snShimWrite, 4.0f + psA * snSubWinSmp) * wsA
                           + readRingHermite(snShimBuf.data(), snShimMask, snShimWrite, 4.0f + psB * snSubWinSmp) * (1.0f - wsA);
                subV = snSubLpf.processSample(snSubHpf.processSample(subV));

                triL = flushDenormal(fastTanh((octL * 0.62f + fifthV * 0.36f + subV * 0.28f) * 0.92f));
                triR = flushDenormal(fastTanh((octR * 0.62f - fifthV * 0.36f + subV * 0.28f) * 0.92f));
            }
            snOctPhase   += snOctInc;   if (snOctPhase   >= 1.0f) snOctPhase   -= 1.0f;
            snFifthPhase += snFifthInc; if (snFifthPhase >= 1.0f) snFifthPhase -= 1.0f;
            snSubPhase   += snSubInc;   if (snSubPhase   >= 1.0f) snSubPhase   -= 1.0f;
            snShimWrite = (snShimWrite + 1) & snShimMask;
            snShimRetL = triL;
            snShimRetR = triR;

            // --- B3: Evolving Micro-Granular Sparkle Artifacts (4 staggered Hann grains) ---
            snGrainBufL[static_cast<size_t>(snGrainWrite)] = snTankOutL;
            snGrainBufR[static_cast<size_t>(snGrainWrite)] = snTankOutR;

            float gSumL = 0.0f, gSumR = 0.0f;
            for (int g = 0; g < kNumSupernovaGrains; ++g)
            {
                auto& gr = snGrains[static_cast<size_t>(g)];
                const float win = 0.5f - 0.5f * fastCos01(gr.phase);
                const float dRead = gr.startDelay - (gr.pitchRatio - 1.0f) * gr.phase * gr.lenSamples;
                const float* srcBuf = gr.useRightCh ? snGrainBufR.data() : snGrainBufL.data();
                const float sample  = readRingHermite(srcBuf, snGrainMask, snGrainWrite, dRead) * win * gr.gainWeight;

                const float pan01 = 0.125f + 0.105f * fastSin01(gr.panPhase); // maps [0.02..0.23] -> 7..83 deg stereo drift
                gSumL += sample * fastCos01(pan01);
                gSumR += sample * fastSin01(pan01);

                gr.panPhase += gr.panInc;
                if (gr.panPhase >= 1.0f)
                    gr.panPhase -= 1.0f;

                gr.phase += gr.phaseInc;
                if (gr.phase >= 1.0f)
                {
                    gr.phase -= 1.0f;
                    // Deterministic golden-ratio start-offset stepping (zero rand(), click-free at Hann=0!)
                    snGrainCursor += 0.61803398875f;
                    if (snGrainCursor >= 1.0f) snGrainCursor -= 1.0f;
                    const float minSafe = std::max(snGrainMinStart,
                                                   std::max(0.0f, gr.pitchRatio - 1.0f) * gr.lenSamples + 24.0f);
                    gr.startDelay = minSafe + snGrainCursor * snGrainSpan;
                }
            }
            snGrainWrite = (snGrainWrite + 1) & snGrainMask;

            const float grL = flushDenormal(fastTanh(snGrainHpfL.processSample(gSumL) * 0.90f));
            const float grR = flushDenormal(fastTanh(snGrainHpfR.processSample(gSumR) * 0.90f));
            snGrainRetL = grL;
            snGrainRetR = grR;

            // Sum First-Strum MicroPitch Halo + 16-ch Cloud Tank + Tri-Harmonic Shimmer + Micro-Grain Sparkles
            const float grainOutScale = 0.10f + 0.34f * snShimG;
            // Lift the diffuse return outside the feedback loop to preserve the early attack.
            constexpr float tankReturn = 2.32f;
            snWetL = snAirShelfL.processSample(snTankOutL * tankReturn + haloL * 0.30f + triL * (0.34f * snShimG) + grL * grainOutScale);
            snWetR = snAirShelfR.processSample(snTankOutR * tankReturn + haloR * 0.30f + triR * (0.34f * snShimG) + grR * grainOutScale);
        }

        float baseWetL = fdnWetL + sprB * (sprWetL - fdnWetL);
        float baseWetR = fdnWetR + sprB * (sprWetR - fdnWetR);
        float wetL = baseWetL + snB * (snWetL - baseWetL);
        float wetR = baseWetR + snB * (snWetR - baseWetR);

        if (needCodex)
        {
            float cl = preL, cr = preR;
            codexTank.process(cl, cr, modVal, shimAmt, frzBlend);
            const float blend = codexBlend.getNextValue();
            wetL += blend * (cl - wetL);
            wetR += blend * (cr - wetR);
        }

        if (needHex)
        {
            float hl=preL,hr=preR;
            hexTank.process(hl,hr,modVal,frzBlend,std::max(std::abs(inL),std::abs(inR)));
            const float blend=hexBlend.getNextValue();
            wetL+=blend*(hl-wetL);
            wetR+=blend*(hr-wetR);
        }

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

        if(needHex)
        {
            const float hexDuck=1.f-hexBlend.getCurrentValue()*(1.f-hexTank.duckGain());
            duckGain=std::min(duckGain,hexDuck);
            minHexGain=std::min(minHexGain,hexDuck);
        }
        if (smartGain) duckGain=std::min(duckGain,smartGain->duck()[i]);
        wetL = wetOutHpfL.processSample(wetL) * wetGateG * duckGain;
        wetR = wetOutHpfR.processSample(wetR) * wetGateG * duckGain;

        blockWetPeak = std::max(blockWetPeak, std::max(std::abs(wetL), std::abs(wetR)));
        wetSumSq += static_cast<double>(wetL * wetL + wetR * wetR) * 0.5;

        // Preserve floating-point headroom through the chain. The amp/cab may
        // exceed unity here; AudioEngine limits the output after master gain.
        const float solo=needHex ? hexTank.soloGain()*hexBlend.getCurrentValue()*enabledGain : 0.f;
        const float normDry = (1.f-solo)*(1.0f - enabledGain * std::max(0.0f, (mixVal - 0.5f) * 2.0f));
        const float normWet = mixVal<=.5f ? 2.f*mixVal+solo*(1.f-2.f*mixVal) : 1.f;

        const float macro=smartGain ? smartGain->wet(i) : 1.f;
        wetL*=macro;
        wetR*=macro;
        if (snB > 0.0001f)
        {
            const float effMix = computeSupernovaEffectiveMix(mixVal);
            const float snDry  = 1.0f - enabledGain * std::clamp((effMix - 0.80f) / 0.20f, 0.0f, 1.0f);
            const float snWet  = ((effMix <= 0.80f) ? (effMix / 0.80f) : 1.0f) * 1.18f;

            const float dryGain = normDry + snB * (snDry - normDry);
            const float wetGain = normWet + snB * (snWet - normWet);
            if (smartGain) smartGain->space(wetL*wetGain,wetR*wetGain);

            left[i]  = inL * dryGain + wetL * wetGain;
            right[i] = inR * dryGain + wetR * wetGain;
        }
        else
        {
            left[i]  = inL * normDry + wetL * normWet;
            if (smartGain) smartGain->space(wetL*normWet,wetR*normWet);
            right[i] = inR * normDry + wetR * normWet;
        }
    }

    const float blockRms = static_cast<float>(std::sqrt(wetSumSq / static_cast<double>(std::max(1, n))));
    tailEnergy = flushDenormal(0.85f * tailEnergy + 0.15f * blockRms);
    if (!secondarySlot)
        state.reverbDuckGrDb.store(std::min(worstDuckGrDb,juce::Decibels::gainToDecibels(minHexGain)), std::memory_order_relaxed);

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
