#pragma once

#include <JuceHeader.h>
#include <vector>

#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Stage 3: Unified 4x-Oversampled Worship Drive Section (Zero Inter-Pedal Aliasing).
 *
 * - Single shared 4x minimum-phase IIR oversampler (filterHalfBandPolyphaseIIR):
 *   when BOTH TS8 and BB are bypassed, oversampling is bypassed completely (0 latency, 0 CPU)
 *   via a clickless base-rate crossfade.
 * - Order Swap Switch: TS8 -> BB  OR  BB -> TS8 with 15 ms clickless crossfade.
 * - TS8 (Ibanez TS808): authentic unity clean-blend + 720 Hz HPF / 4.5 kHz LPF band-limited
 *   1N914 soft silicon diode clipping, 700-3500 Hz Tone, up to +18 dB Level boost.
 * - BB Preamp (Xotic BB Preamp): open 65 Hz sub-bass HPF, touch-sensitive dynamic soft-clipping,
 *   post-clipping Active Baxandall 2-Band EQ (+/- 15 dB Bass @ 110 Hz, Treble @ 2.8 kHz, flat at 0 dB),
 *   and up to +22 dB Volume boost.
 *
 * Strictly zero-allocation and lock-free inside process().
 */
class DriveSection
{
public:
    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void process(float* monoSamples, int numSamples, RigState& state) noexcept;

    /** Phase 10 Modular Single-Pedal Entry Points (allow free placement anywhere in SignalChainGraph). */
    void processSingleTs8(float* monoSamples, int numSamples, RigState& state) noexcept;
    void processSingleBb(float* monoSamples, int numSamples, RigState& state) noexcept;
    void processStackedPair(float* monoSamples, int numSamples, RigState& state, bool bbFirstOrder) noexcept;

    void markTs8Sleeping() noexcept { ts8RunningNow = false; currentlyActive = bbRunningNow; }
    void markBbSleeping() noexcept  { bbRunningNow  = false; currentlyActive = ts8RunningNow; }
    void markAllSleeping() noexcept { ts8RunningNow = false; bbRunningNow = false; currentlyActive = false; }

    bool isCurrentlyActive() const noexcept { return currentlyActive || ts8RunningNow || bbRunningNow; }

private:
    void reconfigureOversampledRates(int factor) noexcept;
    void updateTs8FiltersIfNeeded(float smoothTone) noexcept;
    void updateBbFiltersIfNeeded(float smoothBassDb, float smoothTrebleDb) noexcept;

    void processTs8Oversampled(float* os, int osSamples,
                               float driveStart, float driveEnd,
                               float levelStart, float levelEnd) noexcept;
    void processBbOversampled(float* os, int osSamples,
                              float gainStart, float gainEnd,
                              float volStart, float volEnd) noexcept;

    double fs   { 48000.0 };
    double osFs { 192000.0 };
    int    maxBlock { 4096 };

    // Pre-allocated 4x (ULTRA) & 2x (BALANCED) minimum-phase polyphase IIR oversamplers (zero RT alloc!)
    // Dedicated pair for BB so TS8 & BB can sit independently anywhere in SignalChainGraph (even Path A vs Path B!)
    juce::dsp::Oversampling<float> oversampler4x   { 1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false };
    juce::dsp::Oversampling<float> oversampler2x   { 1, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false };
    juce::dsp::Oversampling<float> bbOversampler4x { 1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false };
    juce::dsp::Oversampling<float> bbOversampler2x { 1, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false };
    int  activeOsFactor  { 4 };
    bool currentlyActive { false };
    bool ts8RunningNow   { false };
    bool bbRunningNow    { false };

    std::vector<float> baseDryScratch;  // Allocated in prepare (base rate, for section bypass crossfade)
    std::vector<float> pedalDryScratch; // Allocated in prepare (4x rate, for per-pedal clickless bypass)

    // Clickless bypass & 15 ms order-swap crossfaders
    BypassCrossfade sectionBypass;
    BypassCrossfade ts8Bypass;
    BypassCrossfade bbBypass;
    bool            lastOrderBbFirst { false };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> orderSwapFade { 1.0f };
    float           lastOutSample { 0.0f };
    float           switchTailSample { 0.0f };
    float           switchTailDecayCoeff { 0.99f };

    // All continuous parameters smoothed via juce::SmoothedValue (zero zipper noise)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> ts8DriveSmooth { 0.35f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> ts8ToneSmooth  { 0.55f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> ts8LevelSmooth { 0.60f };

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bbGainSmooth   { 0.30f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bbVolSmooth    { 0.58f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bbBassSmooth   { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bbTrebleSmooth { 0.0f };

    // TS8 filters (4x OS)
    BiquadFilter ts8PreHpf;       // ~720 Hz HPF before clipping stage
    OnePoleLpf   ts8PreLpf;       // ~4.5 kHz anti-fizz pre-clip LPF
    BiquadFilter ts8MidBody;      // Subtle 720 Hz woody resonance
    BiquadFilter ts8PostDc;       // Removes asymmetric diode DC offset
    OnePoleLpf   ts8ToneLpf;      // Classic passive Tone (700 Hz .. 3.5 kHz)
    BiquadFilter ts8ToneTilt;     // Gentle high-end chime contour when Tone > 50%
    float        cachedTs8Tone { -1.0f };

    // BB Preamp filters & dynamic feel (4x OS)
    BiquadFilter bbInputHpf;      // Gentle 65 Hz sub-bass cleanup (full, open low end)
    BiquadFilter bbPostDc;        // Removes subtle asymmetric DC offset
    BiquadFilter bbActiveBass;    // Active Baxandall +/- 15 dB @ 110 Hz (flat at 0 dB)
    BiquadFilter bbActiveTreble;  // Active Baxandall +/- 15 dB @ 2.8 kHz (flat at 0 dB)
    OnePoleLpf   bbSmoothAir;     // Gentle 10 kHz analog top rounding
    float        bbDynEnv       { 0.0f };
    float        bbEnvAtkCoeff  { 0.0f };
    float        bbEnvRelCoeff  { 0.0f };
    float        cachedBbBass   { -99.0f };
    float        cachedBbTreble { -99.0f };
};

} // namespace worship
