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
 * Stage 6B: Boutique Worship Stereo Reverb (True Stereo, Post-Delay, Trails & Freeze/Pad).
 *
 * Engine Architecture (Custom 8-Channel FDN — NO Freeverb):
 * - Fractional Stereo Pre-Delay (0 .. 150 ms)
 * - 4-Stage Stereo Cross-Coupled Allpass Input Diffusers (mutually prime lengths)
 * - 8-Channel Modulated Walsh-Hadamard FDN Tank with quadrature LFOs,
 *   per-line high-frequency damping, 120 Hz anti-mud tank HPF, and safety soft-limiter
 * - Modes:
 *   1. Hall:    natural balanced sanctuary (0.5 s - 9 s, 1.5-8 s sweet spot)
 *   2. Plate:   tighter, brighter, dense studio plate (0.5 s - 5.5 s)
 *   3. Cloud:   ultra-high diffusion, extended prime lines, choral mod, up to 20 s wash
 *   4. Shimmer: FDN tank feeding pre-allocated +1 Octave Signalsmith Stretch
 *               (250 Hz HPF + 3.8-4.8 kHz warmth LPF, bounded feedback safety)
 * - Freeze / Pad: 25 ms engage / 40 ms release, locks tank at RMS-stabilized unity
 *   with damping drift bypassed while live guitar + Delay pass cleanly over top
 * - Trails ON/OFF: 15 ms input send / wet gate ramps, clears tank cleanly on Trails OFF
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
    static constexpr int kNumFdnLines   = 8;
    static constexpr int kNumDiffusers  = 4;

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
            const float v = x + g * delayed;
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
        float lfoPhase  { 0.0f };
        float lfoInc    { 0.0f };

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

    // Pre-delay stereo lines (up to 160 ms + margin, fractional read)
    std::vector<float> preDelayL;
    std::vector<float> preDelayR;
    int preDelayMask { 0 };
    int preDelayWrite { 0 };

    // 4-stage stereo cross-coupled input allpass diffusers
    std::array<AllpassLine, kNumDiffusers> diffL;
    std::array<AllpassLine, kNumDiffusers> diffR;

    // 8-channel Modulated Walsh-Hadamard FDN tank
    std::array<FdnLine, kNumFdnLines> fdn;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> tankHpCoeffSmooth { 0.985f };
    float meanLineSeconds { 0.06f };

    // Shimmer +1 Octave Pitch Shifter (block-based feedback loop, lazy-gated)
    signalsmith::stretch::SignalsmithStretch<float> shimmerStretch;
    std::vector<float> shimmerFeedBuf;
    std::vector<float> shimmerOutBuf;
    BiquadFilter       shimmerHpf;
    BiquadFilter       shimmerLpf;
    float              cachedShimmerLpfHz { -1.0f };
    bool               shimmerWasActive { false };

    // Output clarity HPF (120 Hz)
    BiquadFilter wetOutHpfL, wetOutHpfR;

    // Smoothers (all continuous parameters + clickless 40-45 ms mode transitions)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> preDelaySmooth   { 1344.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> decayFbSmooth    { 0.85f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> dampSmooth       { 0.45f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> diffGSmooth      { 0.56f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> crossSinSmooth   { 0.22f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> maxModSmooth     { 67.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modeXfadeSmooth  { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> mixSmooth        { 0.34f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modSmooth        { 0.38f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> shimmerSmooth    { 0.35f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> duckAmtSmooth    { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> inputSendSmooth  { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wetOutGateSmooth { 1.0f };

    // Asymmetric Freeze envelope: 25 ms engage / 40 ms release
    float freezeLevel      { 0.0f };
    float freezeEngageStep { 0.00083f };
    float freezeReleaseStep{ 0.00052f };

    int   activeModeInt       { -1 };
    float tailEnergy          { 0.0f };
    int   silentTailSamples   { 0 };
    int   sleepThresholdSamples { 24000 }; // 500 ms below -90 dBFS -> FDN Trails Auto-Sleep (0% CPU!)
    bool  trailsAutoSleeping  { false };
    bool  wasFrozen           { false };
    bool  clearedOnHardBypass { false };
    bool  secondarySlot       { false };
    bool  currentlyActive     { false };
    float freezeTargetRms     { 0.08f };
    float freezeServoGain     { 0.9995f };

    // Independent Clean-DI Ducking Envelope Follower (5 ms attack, adjustable 50..400 ms release)
    float duckEnv             { 0.0f };
    float duckAttackCoeff     { 0.99f };
};

} // namespace worship
