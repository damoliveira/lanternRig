#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>

#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Stage 3: Unified 4x-Oversampled Overdrive (OD) Pool — 2 Independent Slots (OD 1 & OD 2).
 *
 * - Each pre-allocated OD slot can independently select:
 *     * TS8 (Ibanez TS808/TS9): unity clean-blend + 720 Hz HPF / 4.5 kHz LPF band-limited
 *       1N914 soft silicon diode clipping, 700-3500 Hz Tone, up to +18 dB Level boost.
 *     * BB  (Xotic BB Preamp): open 65 Hz sub-bass HPF, touch-sensitive dynamic soft-clipping,
 *       post-clipping Active Baxandall 2-Band EQ (+/- 15 dB Bass @ 110 Hz, Treble @ 2.8 kHz),
 *       and up to +22 dB Volume boost.
 * - Eight additional drive voices share the gain, volume and two-band EQ controls.
 * - Adjacent native drives share one oversampling pass.
 * - Unused or bypassed OD slots sleep at 0% CPU with zero latency contribution.
 * - Strictly zero-allocation and lock-free inside process().
 */
class DriveSection
{
public:
    static constexpr int kOdSlot1 = 0; // ChainNodeType::Bb  (default model: BB)
    static constexpr int kOdSlot2 = 1; // ChainNodeType::Ts8 (default model: TS8)

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void process(float* monoSamples, int numSamples, RigState& state) noexcept;

    /** Unified OD Pool Entry Points (free placement anywhere in SignalChainGraph). */
    void processOdSlot(int slotIdx, float* monoSamples, int numSamples, RigState& state) noexcept;
    void processStackedOdPair(float* monoSamples, int numSamples, RigState& state,
                              int firstSlotIdx, int secondSlotIdx) noexcept;

    /** Backward-compatible wrappers (OD 1 = Bb slot, OD 2 = Ts8 slot). */
    void processSingleBb(float* monoSamples, int numSamples, RigState& state) noexcept  { processOdSlot(kOdSlot1, monoSamples, numSamples, state); }
    void processSingleTs8(float* monoSamples, int numSamples, RigState& state) noexcept { processOdSlot(kOdSlot2, monoSamples, numSamples, state); }
    void processStackedPair(float* monoSamples, int numSamples, RigState& state, bool bbFirstOrder) noexcept
    {
        processStackedOdPair(monoSamples, numSamples, state,
                             bbFirstOrder ? kOdSlot1 : kOdSlot2,
                             bbFirstOrder ? kOdSlot2 : kOdSlot1);
    }

    void markOdSlotSleeping(int slotIdx) noexcept
    {
        if (slotIdx >= 0 && slotIdx < 2)
            odSlots[static_cast<size_t>(slotIdx)].runningNow = false;
        currentlyActive = odSlots[0].runningNow || odSlots[1].runningNow;
    }
    void markBbSleeping() noexcept  { markOdSlotSleeping(kOdSlot1); }
    void markTs8Sleeping() noexcept { markOdSlotSleeping(kOdSlot2); }
    void markAllSleeping() noexcept
    {
        odSlots[0].runningNow = false;
        odSlots[1].runningNow = false;
        currentlyActive       = false;
    }

    bool isCurrentlyActive() const noexcept { return currentlyActive || odSlots[0].runningNow || odSlots[1].runningNow; }

private:
    struct OdSlotDsp
    {
        // Pre-allocated 4x (ULTRA) & 2x (BALANCED) oversamplers (zero RT alloc!)
        juce::dsp::Oversampling<float> os4x { 1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false };
        juce::dsp::Oversampling<float> os2x { 1, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false };

        BypassCrossfade bypass;
        bool runningNow { false };
        int  lastModel  { -1 };

        // Smoothed parameters (zero zipper noise)
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> ts8DriveSmooth { 0.00f };
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> ts8ToneSmooth  { 0.50f };
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> ts8LevelSmooth { 1.00f };

        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bbGainSmooth   { 0.50f };
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bbVolSmooth    { 0.55f };
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bbBassSmooth   { 0.5f };
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bbTrebleSmooth { 1.5f };

        // TS8 filters (at active OS rate)
        BiquadFilter ts8LowTight;
        BiquadFilter ts8PreHpf;
        OnePoleLpf   ts8PreLpf;
        BiquadFilter ts8MidBody;
        BiquadFilter ts8PostDc;
        OnePoleLpf   ts8ToneLpf;
        BiquadFilter ts8ToneTilt;
        float        cachedTs8Tone { -1.0f };

        // BB Preamp filters & dynamic feel (at active OS rate)
        BiquadFilter bbInputHpf;
        BiquadFilter bbPostDc;
        BiquadFilter bbActiveBass;
        BiquadFilter bbActiveTreble;
        OnePoleLpf   bbSmoothAir;
        float        bbDynEnv       { 0.0f };
        float        cachedBbBass   { -99.0f };
        float        cachedBbTreble { -99.0f };

        // Per-slot state, running at the active oversampled rate.
        OnePoleLpf split, interstage, contour, air;
        BiquadFilter body;
        struct AveragedClip
        {
            float previous = 0, root = 1;
            float process(float v) noexcept
            {
                // First-order antiderivative antialiasing of v/sqrt(1+v^2).
                // Rationalised difference quotient stays stable at v == previous.
                const float next = std::sqrt(1.f+v*v);
                const float result = (v+previous)/(next+root);
                previous = v;
                root = next;
                return result;
            }
        } firstClip, secondClip;
        float lastWet = 0, switchFrom = 0, switchMix = 0;
        void configureVoice(OdModel model, double rate) noexcept;
        float voice(OdModel model, float x, float gain, float attack, float release) noexcept;

        void init(double baseFs, int maxBlk);
        void reconfigureOs(double newOsFs) noexcept;
        void resetFilters() noexcept;
        void updateTs8FiltersIfNeeded(double activeOsFs, float smoothTone) noexcept;
        void updateBbFiltersIfNeeded(double activeOsFs, float smoothBassDb, float smoothTrebleDb) noexcept;
    };

    void reconfigureOversampledRates(int factor) noexcept;
    void processSlotOversampled(OdSlotDsp& slot, int slotIdx, float* os, int osSamples,
                                int baseSamples, const RigState& state) noexcept;

    double fs   { 48000.0 };
    double osFs { 192000.0 };
    int    maxBlock { 4096 };
    int    activeOsFactor { 4 };
    bool   currentlyActive { false };

    float bbEnvAtkCoeff { 0.0f };
    float bbEnvRelCoeff { 0.0f };

    std::array<OdSlotDsp, 2> odSlots {};

    std::vector<float> baseDryScratch;  // Pre-allocated base-rate scratch
    std::vector<float> pedalDryScratch; // Pre-allocated 4x-rate scratch

    BypassCrossfade sectionBypass;
    bool            lastFirstWasSlot0 { true };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> orderSwapFade { 1.0f };
    float           lastOutSample        { 0.0f };
    float           switchTailSample     { 0.0f };
    float           switchTailDecayCoeff { 0.99f };
};

} // namespace worship
