#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>

#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

#if defined(_MSC_VER)
    #pragma warning(push)
    #pragma warning(disable: 4244 4267 4305)
#endif
#include <signalsmith-stretch/signalsmith-stretch.h>
#if defined(_MSC_VER)
    #pragma warning(pop)
#endif

namespace worship
{

/**
 * Stage 6B: Zero-Modulation Worship Stereo Reverb (True Stereo, Post-Delay, Trails & Freeze/Pad).
 *
 * ZERO LFO / ZERO Pitch-Wobble Architecture:
 * - Fractional Stereo Pre-Delay (0 .. 250 ms)
 * - 6 Distinct Non-Modulated Worship Spaces:
 *   1. SPRING:  Hero dual-spring mechanical tank (150 Hz input HPF, 6-stage cascaded dispersive
 *               allpass chains per spring for authentic chirp/boing, progressive HF damping, DRIP control).
 *   2. CLOUD:   High-density 4-stage cross-coupled diffusion + 8-channel prime Walsh-Hadamard FDN
 *               with warm low-mid control and silky rolled-off highs (up to 20 s wash).
 *   3. SHIMMER: Pitch-locked +1 Octave Signalsmith Stretch (zero LFO drift) with 250 Hz HPF +
 *               warmth LPF + bounded soft saturation feeding the diffused FDN tank.
 *   4. PLATE:   Fast, dense metallic diffusion + crisp transient sheen + controlled low-end tail.
 *   5. HALL:    Cathedral/concert-hall stereo bloom with clean pre-delay separation.
 *   6. ROOM:    Tight, natural live-room / studio reflections with zero boxiness.
 * - Freeze / Pad: 25 ms engage / 40 ms release with RMS-stabilized unity servo.
 * - Trails ON/OFF: 15 ms ramps, 0% CPU auto-sleep after 500 ms below -90 dBFS.
 *
 * Strictly zero-allocation and lock-free inside processStereo().
 */
class StereoReverb
{
public:
    explicit StereoReverb(bool isSecondarySlot = false) noexcept : secondarySlot(isSecondarySlot) {}

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void processStereo(float* left, float* right, int numSamples, RigState& state,
                       const float* cleanSidechainEnv = nullptr) noexcept;
    bool isCurrentlyActive() const noexcept        { return currentlyActive; }
    bool isShimmerCurrentlyActive() const noexcept { return shimmerWasActive; }
    void markSleeping(RigState& state) noexcept
    {
        currentlyActive  = false;
        shimmerWasActive = false;
        if (!secondarySlot)
            state.reverbDuckGrDb.store(0.0f, std::memory_order_relaxed);
    }

private:
    static constexpr int kNumFdnLines    = 8;
    static constexpr int kNumDiffusers   = 4;
    static constexpr int kSpringDispStages = 6;

    struct AllpassLine
    {
        std::vector<float> buf;
        int mask { 0 };
        int writePos { 0 };
        int delayLen { 128 };
        int oldDelayLen { 128 };

        void allocate(int minLen)
        {
            int p2 = 1;
            while (p2 < minLen + 8) p2 <<= 1;
            buf.assign(static_cast<size_t>(p2), 0.0f);
            mask = p2 - 1;
            writePos = 0;
        }

        void clear() noexcept
        {
            std::fill(buf.begin(), buf.end(), 0.0f);
            writePos = 0;
        }

        inline float process(float x, float g, float xfade = 1.0f) noexcept
        {
            const int readNew = (writePos - delayLen) & mask;
            float delayed = buf[static_cast<size_t>(readNew)];
            if (xfade < 0.9999f)
            {
                const int readOld = (writePos - oldDelayLen) & mask;
                const float dOld = buf[static_cast<size_t>(readOld)];
                delayed = dOld + xfade * (delayed - dOld);
            }
            const float v = flushDenormal(x + g * delayed);
            buf[static_cast<size_t>(writePos)] = v;
            writePos = (writePos + 1) & mask;
            return delayed - g * v;
        }
    };

    struct FdnLine
    {
        std::vector<float> buf;
        int   mask { 0 };
        int   writePos { 0 };
        float baseDelaySamples    { 1000.0f };
        float oldBaseDelaySamples { 1000.0f };
        float dampState { 0.0f };
        float hpState   { 0.0f };
        float hpPrevIn  { 0.0f };

        void allocate(int maxLen)
        {
            int p2 = 1;
            while (p2 < maxLen + 64) p2 <<= 1;
            buf.assign(static_cast<size_t>(p2), 0.0f);
            mask = p2 - 1;
            writePos = 0;
        }

        void clear() noexcept
        {
            std::fill(buf.begin(), buf.end(), 0.0f);
            writePos = 0;
            dampState = 0.0f;
            hpState = 0.0f;
            hpPrevIn = 0.0f;
        }

        inline float readFrac(float delaySamples) const noexcept
        {
            const float d = std::clamp(delaySamples, 2.0f, static_cast<float>(mask - 3));
            const int   i0 = (writePos - static_cast<int>(d)) & mask;
            const int   i1 = (i0 - 1) & mask;
            const float frac = d - std::floor(d);
            return buf[static_cast<size_t>(i0)] + frac * (buf[static_cast<size_t>(i1)] - buf[static_cast<size_t>(i0)]);
        }

        inline void write(float x) noexcept
        {
            buf[static_cast<size_t>(writePos)] = x;
            writePos = (writePos + 1) & mask;
        }
    };

    void configureModeGeometry(ReverbMode mode, bool crossfadeFromCurrent) noexcept;

    double fs { 48000.0 };
    int    maxBlock { 4096 };

    // Pre-delay stereo lines (up to 260 ms + margin, fractional read)
    std::vector<float> preDelayL;
    std::vector<float> preDelayR;
    int                preDelayMask  { 0 };
    int                preDelayWrite { 0 };

    // 4-stage stereo input diffusers + 8-channel pitch-locked Walsh-Hadamard FDN tank
    std::array<AllpassLine, kNumDiffusers> diffL;
    std::array<AllpassLine, kNumDiffusers> diffR;
    std::array<FdnLine, kNumFdnLines>      fdn;

    // Dedicated Mechanical Dual-Spring Tank (ZERO LFO, cascaded dispersion allpasses)
    BiquadFilter springInHpfL, springInHpfR; // 150 Hz anti-mud input coupling HPF
    std::array<AllpassLine, kSpringDispStages> springDispA;
    std::array<AllpassLine, kSpringDispStages> springDispB;
    FdnLine springLineA; // ~31.4 ms mechanical spring A
    FdnLine springLineB; // ~42.8 ms mechanical spring B
    float   springMeanSec { 0.037f };

    // Dedicated Shimmer +1 Octave Pitch Shifter (pre-allocated, pitch-locked, zero LFO!)
    signalsmith::stretch::SignalsmithStretch<float> shimmerStretch;
    std::vector<float> shimmerFeedBuf;
    std::vector<float> shimmerOutBuf;
    BiquadFilter       shimmerHpf;
    BiquadFilter       shimmerLpf;
    float              cachedShimmerLpfHz { -1.0f };
    bool               shimmerWasActive   { false };

    // Output clarity HPF (110 Hz keeps ambient tail crystal clear)
    BiquadFilter wetOutHpfL;
    BiquadFilter wetOutHpfR;

    // Smoothers
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> preDelaySmooth    { 1344.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> decayFbSmooth     { 0.85f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> dampSmooth        { 0.45f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> diffGSmooth       { 0.56f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> crossSinSmooth    { 0.22f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modeXfadeSmooth   { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> springBlendSmooth { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modSmooth         { 0.35f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> dripSmooth        { 0.48f };

    // 8-voice uncorrelated FDN tank modulation LFOs (0% MOD = static tank, >0% = lush BigSky/Lexicon bloom)
    std::array<float, kNumFdnLines> lfoPhase {};
    std::array<float, kNumFdnLines> lfoInc   {};
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> mixSmooth         { 0.34f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> shimmerSmooth     { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> duckAmtSmooth     { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> inputSendSmooth   { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wetOutGateSmooth  { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tankHpCoeffSmooth { 0.984f };

    // Freeze / Pad asymmetric envelope & RMS energy servo
    float freezeLevel       { 0.0f };
    float freezeEngageStep  { 0.001f };
    float freezeReleaseStep { 0.0005f };
    float freezeTargetRms   { 0.10f };
    float freezeServoGain   { 0.9995f };
    bool  wasFrozen         { false };

    float meanLineSeconds       { 0.060f };
    int   activeModeInt         { -1 };
    float tailEnergy            { 0.0f };
    int   silentTailSamples     { 0 };
    int   sleepThresholdSamples { 24000 }; // 500 ms below -90 dBFS -> Trails Auto-Sleep (0% CPU!)
    bool  trailsAutoSleeping    { false };
    bool  clearedOnHardBypass   { false };
    bool  secondarySlot         { false };
    bool  currentlyActive       { false };

    // Clean-DI Dynamic Ducking Envelope Follower
    float duckEnv         { 0.0f };
    float duckAttackCoeff { 0.99f };
};

} // namespace worship
