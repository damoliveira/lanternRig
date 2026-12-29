#pragma once
#include "Audio/AmbientHold.h"

#include <JuceHeader.h>
#include <array>
#include <vector>

#include "Audio/RigState.h"
#include "DSP/DspUtils.h"
#include "DSP/CodexTank.h"
#include "DSP/HexTank.h"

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

    // The unsplit schedule is retained for reference renders and short delay lines.
    void prepare(double sampleRate, int maxBlockSize, bool spreadShimmer = true);
    void reset() noexcept;

    void processStereo(float* left, float* right, int numSamples, RigState& state,
                       const float* cleanSidechainEnv = nullptr, AmbientHold* smartGain = nullptr) noexcept;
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
    static constexpr int kNumFdnLines       = 8;
    static constexpr int kNumSupernovaFdn   = 16;
    static constexpr int kNumDiffusers      = 4;
    static constexpr int kSpringDispStages  = 6;
    static constexpr int kNumSupernovaGrains = 4;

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

        // 4-point Catmull-Rom Cubic Hermite interpolation for silky modulated reads (SUPERNOVA)
        inline float readHermite(float delaySamples) const noexcept
        {
            const float d = std::clamp(delaySamples, 3.0f, static_cast<float>(mask - 4));
            const int   id = static_cast<int>(d);
            const float t  = d - static_cast<float>(id);
            const float ym1 = buf[static_cast<size_t>((writePos - id + 1) & mask)];
            const float y0  = buf[static_cast<size_t>((writePos - id)     & mask)];
            const float y1  = buf[static_cast<size_t>((writePos - id - 1) & mask)];
            const float y2  = buf[static_cast<size_t>((writePos - id - 2) & mask)];
            const float c1  = 0.5f * (y1 - ym1);
            const float c2  = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
            const float c3  = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
            return ((c3 * t + c2) * t + c1) * t + y0;
        }

        inline void write(float x) noexcept
        {
            buf[static_cast<size_t>(writePos)] = x;
            writePos = (writePos + 1) & mask;
        }
    };

    // Fast branch-light C1 sine/cosine for normalized phase in [0, 1) (max error < 0.001, exact 0/1/-1 at quadrants)
    static inline float fastSin01(float p) noexcept
    {
        const float x = p * 2.0f - 1.0f;
        const float y = -4.0f * x * (1.0f - std::abs(x));
        return y * (0.775f + 0.225f * std::abs(y));
    }

    static inline float fastCos01(float p) noexcept
    {
        const float q = (p >= 0.75f) ? (p - 0.75f) : (p + 0.25f);
        return fastSin01(q);
    }

    // Modulated fractional allpass diffuser shared by Cloud and Supernova.
    struct ModAllpassLine
    {
        std::vector<float> buf;
        int   mask      { 0 };
        int   writePos  { 0 };
        float baseDelay { 200.0f };
        float modDepth  { 10.0f };
        float lfoPhase  { 0.0f }; // normalized [0, 1)
        float lfoInc    { 0.0f };

        void allocate(int minLen)
        {
            int p2 = 1;
            while (p2 < minLen + 64) p2 <<= 1;
            buf.assign(static_cast<size_t>(p2), 0.0f);
            mask = p2 - 1;
            writePos = 0;
        }

        void clear() noexcept
        {
            std::fill(buf.begin(), buf.end(), 0.0f);
            writePos = 0;
        }

        inline float nextDelay(float modScale) noexcept
        {
            const float d = std::clamp(baseDelay + fastSin01(lfoPhase) * (modDepth * modScale),
                                       4.0f, static_cast<float>(mask - 4));
            lfoPhase += lfoInc;
            if (lfoPhase >= 1.0f)
                lfoPhase -= 1.0f;
            return d;
        }

        inline float process(float x, float g, float modScale) noexcept
        {
            return processAtDelay(x, g, nextDelay(modScale));
        }

        inline float processAtDelay(float x, float g, float d) noexcept
        {
            const int   i0   = (writePos - static_cast<int>(d)) & mask;
            const int   i1   = (i0 - 1) & mask;
            const float frac = d - std::floor(d);
            const float delayed = buf[static_cast<size_t>(i0)] + frac * (buf[static_cast<size_t>(i1)] - buf[static_cast<size_t>(i0)]);

            const float v = flushDenormal(x + g * delayed);
            buf[static_cast<size_t>(writePos)] = v;
            writePos = (writePos + 1) & mask;
            return delayed - g * v;
        }
    };

    // Pre-allocated overlapping stereo micro-grain reader (used exclusively by SUPERNOVA!)
    struct SupernovaMicroGrain
    {
        float phase      { 0.0f };
        float phaseInc   { 0.0003f };
        float lenSamples { 3000.0f };
        float startDelay { 4000.0f };
        float pitchRatio { 2.0f };
        float panPhase   { 0.0f };
        float panInc     { 0.0f };
        float gainWeight { 0.35f };
        bool  useRightCh { false };
    };

    void configureModeGeometry(ReverbMode mode, bool crossfadeFromCurrent) noexcept;
    void processShimmerQuantum(int pitchA, int pitchB) noexcept;

    double fs { 48000.0 };
    int    maxBlock { 4096 };

    // Pre-delay stereo lines (up to 260 ms + margin, fractional read)
    std::vector<float> preDelayL;
    std::vector<float> preDelayR;
    int                preDelayMask  { 0 };
    int                preDelayWrite { 0 };
    ReverbMode previousSpace { ReverbMode::Hall };
    ReverbMode currentSpace { ReverbMode::Hall };
    std::array<ModAllpassLine, kNumDiffusers> cloudLeft, cloudRight;
    // Independent moving returns, outside the recirculating network.
    std::array<ModAllpassLine, 4> cloudReturn, shimmerReturn;
    std::array<FdnLine,4> shimmerField;
    // Controls follow their pitch samples across the extra analysis hop.
    struct ShimmerReturnSettings { float balance, amount, cutoff; std::array<float,4> delays; };
    std::vector<ShimmerReturnSettings> shimmerControls;
    int shimmerControlPos = 0;
    float appliedShimmerCutoff = -1.f;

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

    // Two pitch voices, fed by the same late field.
    signalsmith::stretch::SignalsmithStretch<float> shimmerStretch;
    signalsmith::stretch::SignalsmithStretch<float> shimmerStretchB;
    juce::SmoothedValue<float> voiceBalance, shimmerRegen;
    std::vector<float> shimmerVoiceB;
    // A small, fixed processing quantum independent of the host's maximum block.
    int shimmerQuantum = 0;
    int shimmerCursor = 0;
    int shimmerQuietSamples = 0;
    bool shimmerSleeping = true, shimmerBPrimed = false;
    std::vector<float> shimmerSilence;
    std::vector<float> shimmerFeedBuf;
    std::vector<float> shimmerOutBuf;
    BiquadFilter       shimmerHpf;
    BiquadFilter       shimmerInputLpf;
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
    HexTank hexTank;
    juce::SmoothedValue<float> hexBlend{0.f};
    CodexTank codexTank;
    juce::SmoothedValue<float> codexBlend { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> supernovaBlendSmooth { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modSmooth         { 0.35f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> dripSmooth        { 0.48f };

    // 8-voice uncorrelated FDN tank modulation LFOs (existing modes)
    std::array<float, kNumFdnLines> lfoPhase {};
    std::array<float, kNumFdnLines> lfoInc   {};

    // =========================================================================
    // EXCLUSIVE SUPERNOVA ENGINE (Strictly pre-allocated, 0% CPU when inactive!)
    // =========================================================================
    // A1. Warm Upper-Mid Exciter (1.5-4.5 kHz) + 3D MicroPitch Halo Early Reflections (0-42 ms)
    BiquadFilter       snExciterHpL, snExciterHpR;
    BiquadFilter       snExciterLpL, snExciterLpR;
    std::vector<float> snHaloBufL, snHaloBufR;
    int                snHaloMask    { 0 };
    int                snHaloWrite   { 0 };
    float              snMpPhaseL    { 0.0f };
    float              snMpPhaseR    { 0.0f };
    float              snMpWinSmp    { 1344.0f };
    float              snMpBaseSmp   { 192.0f };
    float              snMpIncL      { 0.0f };
    float              snMpIncR      { 0.0f };
    std::array<float, 5> snErTapL    {};
    std::array<float, 5> snErTapR    {};

    // A2. Ultra-Dense 4-Stage Modulated Input Diffusion
    std::array<ModAllpassLine, kNumDiffusers> snDiffL;
    std::array<ModAllpassLine, kNumDiffusers> snDiffR;

    // B1. Deeply Modulated 16-Channel Orthonormal Hadamard FDN Tank
    std::array<FdnLine, kNumSupernovaFdn> snFdn;
    std::array<float,   kNumSupernovaFdn> snLfoSlowPhase {};
    std::array<float,   kNumSupernovaFdn> snLfoSlowInc   {};
    std::array<float,   kNumSupernovaFdn> snLfoFastPhase {};
    std::array<float,   kNumSupernovaFdn> snLfoFastInc   {};
    float                                 snMeanLineSec  { 0.093f };
    float                                 snTankOutL     { 0.0f };
    float                                 snTankOutR     { 0.0f };

    // B2. Imposing Tri-Harmonic Shimmer Core (+1 Oct, +5th, -1 Oct Sub-Foundation)
    std::vector<float> snShimBuf;
    int                snShimMask     { 0 };
    int                snShimWrite    { 0 };
    BiquadFilter       snShimPreHpf, snShimPreLpf; // 120 Hz - 6.5 kHz band-limited feedback send
    BiquadFilter       snOctUpHpfL, snOctUpHpfR;   // 260 Hz HPF on +1 Oct
    BiquadFilter       snOctUpLpfL, snOctUpLpfR;   // Tone-tracked warmth LPF on +1 Oct
    BiquadFilter       snFifthLpf;                 // Warm 4.5 kHz LPF on +5th choir voice
    BiquadFilter       snSubHpf, snSubLpf;         // Strict 90 Hz - 380 Hz sub-foundation pocket
    float              snOctPhase     { 0.0f };
    float              snFifthPhase   { 0.0f };
    float              snSubPhase     { 0.0f };
    float              snOctWinSmp    { 2784.0f };
    float              snFifthWinSmp  { 3264.0f };
    float              snSubWinSmp    { 3936.0f };
    float              snCachedToneHz { -1.0f };

    // B3. Evolving Micro-Granular Sparkle Artifacts (4 staggered overlapping Hann grains)
    std::vector<float> snGrainBufL, snGrainBufR;
    int                snGrainMask    { 0 };
    int                snGrainWrite   { 0 };
    std::array<SupernovaMicroGrain, kNumSupernovaGrains> snGrains;
    float              snGrainCursor  { 0.137f };
    BiquadFilter       snGrainHpfL, snGrainHpfR;
    BiquadFilter       snAirShelfL, snAirShelfR;   // Airy 5.5 kHz studio sparkle shelf
    float              snCachedAirDb  { -99.0f };
    float              snGrainRetL    { 0.0f };
    float              snGrainRetR    { 0.0f };
    float              snShimRetL     { 0.0f };
    float              snShimRetR     { 0.0f };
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
    bool fieldDirty = false, springDirty = false, supernovaDirty = false;

    // Clean-DI Dynamic Ducking Envelope Follower
    float duckEnv         { 0.0f };
    float duckAttackCoeff { 0.99f };
};

} // namespace worship
