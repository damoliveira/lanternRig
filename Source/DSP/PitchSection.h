#pragma once

#include <JuceHeader.h>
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
 * Stage 2: Polyphonic Pitch & Octave Section (ZERO Latency When Bypassed!).
 *
 * 1. POG (Worship Polyphonic Octave Generator):
 *    - Parallel zero-latency Dry + 3 spectral-coherent mono SignalsmithStretch<float> voices:
 *      Sub (-12 st, 42 Hz HPF + 1.8-3.2 kHz LPF), +1 Oct (+12.04 st, dedicated SVF LPF),
 *      +2 Oct (+23.94 st, anti-alias pre-LPF + darker SVF LPF).
 *    - Lazy voice gating (< 0.0005f skips stretcher & filter CPU, resets cleanly on wake).
 *    - Full bypass when all octave voices are at 0 (0 ms latency, 0% pitch-shifter CPU).
 *    - Click-free Slow Attack / Worship Swell envelope (0-800 ms, smoothed re-trigger).
 *    - Smoothed polyphonic gain staging + transparent soft-knee safety limiter.
 *
 * 2. Whammy (Continuous Polyphonic Pitch Bend + MIDI CC):
 *    - Dedicated low-latency mono SignalsmithStretch<float> (1024/256 at 48 kHz).
 *    - Modes: +1 Oct (+12), +2 Oct (+24), -1 Oct (-12), +5th (+7), Dive Bomb (-24).
 *    - Smooth 18 ms Treadle interpolation + Mix (0-100%) + live semitone readout.
 *
 * Strictly zero-allocation and lock-free inside process().
 */
class PitchSection
{
public:
    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void process(float* monoSamples, int numSamples, RigState& state) noexcept;
    void processPog(float* monoSamples, int numSamples, RigState& state) noexcept;
    void processWhammy(float* monoSamples, int numSamples, RigState& state) noexcept;

    void markPogSleeping() noexcept    { pogCurrentlyActive = false; pogWasBypassed = true; }
    void markWhammySleeping() noexcept { whammyCurrentlyActive = false; whammyShiftingNow = false; whammyWasBypassed = true; whammyHeelBypassed = true; }

    /** Returns exact Signalsmith Stretch internal STFT latency in ms when actively pitch-shifting. */
    float getPogVoiceLatencyMs() const noexcept;
    float getWhammyLatencyMs() const noexcept;

    bool isPogCurrentlyActive() const noexcept    { return pogCurrentlyActive; }
    bool isWhammyCurrentlyActive() const noexcept { return whammyCurrentlyActive; }
    bool isWhammyShiftingNow() const noexcept     { return whammyShiftingNow; }

    static float getWhammyMaxSemitones(WhammyMode mode) noexcept;

private:

    double fs { 48000.0 };
    int    maxBlock { 4096 };

    // POG: 3 polyphonic voices (Dry stays strictly parallel at 0.0 ms latency!)
    // Pre-allocated ULTRA (4x overlap) + BALANCED (3x overlap) instances -> zero-alloc live toggle
    signalsmith::stretch::SignalsmithStretch<float> pogSubStretch;
    signalsmith::stretch::SignalsmithStretch<float> pogUp1Stretch;
    signalsmith::stretch::SignalsmithStretch<float> pogUp2Stretch;
    signalsmith::stretch::SignalsmithStretch<float> pogSubStretchBal;
    signalsmith::stretch::SignalsmithStretch<float> pogUp1StretchBal;
    signalsmith::stretch::SignalsmithStretch<float> pogUp2StretchBal;

    // Whammy: dedicated low-latency continuous polyphonic pitch bender (ULTRA + BALANCED)
    signalsmith::stretch::SignalsmithStretch<float> whammyStretch;
    signalsmith::stretch::SignalsmithStretch<float> whammyStretchBal;

    // Pre-allocated scratch buffers (ZERO heap allocations inside process)
    std::vector<float> dryScratch;
    std::vector<float> preFilterScratch;
    std::vector<float> voiceScratch;
    std::vector<float> pitchedSumScratch;

    // Clickless 12 ms zero-latency bypass crossfaders
    BypassCrossfade pogBypass;
    BypassCrossfade whammyBypass;
    BypassCrossfade whammyShiftFade; // Clickless 10 ms zero-latency heel-bypass when Treadle = 0% (+0.0 st)

    // Lazy voice state flags (reset voice cleanly when waking from silence/bypass)
    bool pogWasBypassed        { true };
    bool subVoiceActive        { false };
    bool up1VoiceActive        { false };
    bool up2VoiceActive        { false };
    bool whammyWasBypassed     { true };
    bool whammyHeelBypassed    { true };
    bool pogUsingBalanced      { false };
    bool whammyUsingBalanced   { false };
    bool pogCurrentlyActive    { false };
    bool whammyCurrentlyActive { false };
    bool whammyShiftingNow     { false };

    // POG smoothers & per-voice band-shaping filters
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         pogDrySmooth    { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         pogSubSmooth    { 0.35f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         pogUp1Smooth    { 0.55f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         pogUp2Smooth    { 0.25f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> pogToneSmooth   { 4500.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         pogAttackSmooth { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         pogTrimSmooth   { 1.0f };

    // Anti-alias pre-LPFs (prevent upper-harmonic folding & pick click inside stretchers)
    BiquadFilter pogSubPreLpf;  // ~3.2 kHz Butterworth pre-LPF for Sub (-1 Oct)
    BiquadFilter pogUp1PreLpf;  // ~6.5 kHz Butterworth pre-LPF for +1 Oct
    BiquadFilter pogUp2PreLpf;  // ~4.2 kHz Butterworth pre-LPF for +2 Oct (keeps 4x < Nyquist!)

    // Per-voice musical post-shaping filters
    BiquadFilter pogSubHpf;     // 42 Hz 2nd-order Butterworth HPF (removes sub mud)
    BiquadFilter pogSubPostLpf; // 1.8-3.2 kHz musical LPF on Sub (-1 Oct)
    juce::dsp::StateVariableTPTFilter<float> pogUp1PostSvf; // Musical 2-pole LPF (Q=0.65) on +1 Oct
    juce::dsp::StateVariableTPTFilter<float> pogUp2PostSvf; // Darker 2-pole LPF (Q=0.62) on +2 Oct
    float lastAppliedToneHz { -1.0f };

    // Slow Attack / Worship Swell envelope state (click-free smoothed re-trigger)
    float swellFastEnv     { 0.0f };
    float swellSlowEnv     { 0.0f };
    float swellGain        { 1.0f };
    float swellOutSmooth   { 1.0f };
    float swellFastAtkC    { 0.0f };
    float swellFastRelC    { 0.0f };
    float swellSlowRelC    { 0.0f };
    float swellDownSlewC   { 0.0f };
    bool  swellNoteActive  { false };

    // Whammy smoothers
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> whammyPosSmooth { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> whammyMixSmooth { 1.0f };
};

} // namespace worship
