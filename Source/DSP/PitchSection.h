#pragma once

#include <JuceHeader.h>
#include <vector>

#include "Audio/RigState.h"
#include "DSP/DspUtils.h"
#include "DSP/PolyOctave.h"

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
 * 1. POG: parallel dry + four polyphonic voices sharing a dual-resolution analyser.
 *    Only the generated octaves incur analysis latency.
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
    void processOctave(float* samples, int count, RigState& state) noexcept;
    void resetOctave() noexcept { divider = {}; octaveBypass.reset(false); }
    void processPog(float* monoSamples, int numSamples, RigState& state) noexcept;
    void processWhammy(float* monoSamples, int numSamples, RigState& state) noexcept;

    void markPogSleeping() noexcept    { pogCurrentlyActive = false; pogWasBypassed = true; }
    void markWhammySleeping() noexcept { whammyCurrentlyActive = false; whammyShiftingNow = false; whammyWasBypassed = true; whammyHeelBypassed = true; }

    /** Longest nominal wet-path analysis latency, in milliseconds. */
    float getPogVoiceLatencyMs() const noexcept;
    float getWhammyLatencyMs() const noexcept;

    bool isPogCurrentlyActive() const noexcept    { return pogCurrentlyActive; }
    bool isWhammyCurrentlyActive() const noexcept { return whammyCurrentlyActive; }
    bool isWhammyShiftingNow() const noexcept     { return whammyShiftingNow; }

    static float getWhammyMaxSemitones(WhammyMode mode) noexcept;

private:

    double fs { 48000.0 };
    int    maxBlock { 4096 };

    PolyOctave octaves;
    std::vector<PolyOctave::Frame> octaveBuffer;
    bool bankRunning = false;
    float nextSwell(float dry, float attackMs) noexcept;

    // Whammy: dedicated low-latency continuous polyphonic pitch bender (ULTRA + BALANCED)
    signalsmith::stretch::SignalsmithStretch<float> whammyStretch;
    signalsmith::stretch::SignalsmithStretch<float> whammyStretchBal;

    // Pre-allocated scratch buffers (ZERO heap allocations inside process)
    std::vector<float> dryScratch;
    std::vector<float> voiceScratch;

    // Clickless 12 ms zero-latency bypass crossfaders
    struct Divider
    {
        float low = 0, fundamental = 0, envelope = 0, wet = 0, dc = 0;
        unsigned phase = 0;
        bool armed = false;
    } divider;
    BypassCrossfade octaveBypass;
    juce::SmoothedValue<float> directLevel, subLevel, deepLevel, toneCoeff;

    BypassCrossfade pogBypass;
    BypassCrossfade whammyBypass;
    BypassCrossfade whammyShiftFade; // Clickless 10 ms zero-latency heel-bypass when Treadle = 0% (+0.0 st)

    // Lazy voice state flags (reset voice cleanly when waking from silence/bypass)
    bool pogWasBypassed        { true };
    bool whammyWasBypassed     { true };
    bool whammyHeelBypassed    { true };
    bool whammyUsingBalanced   { false };
    bool pogCurrentlyActive    { false };
    bool whammyCurrentlyActive { false };
    bool whammyShiftingNow     { false };

    // POG smoothers & per-voice band-shaping filters
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         pogDrySmooth    { 1.0f };
    std::array<juce::SmoothedValue<float>, 4> pogLevel;
    juce::SmoothedValue<float> pogAllSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> pogToneSmooth   { 4500.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         pogAttackSmooth { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         pogTrimSmooth   { 1.0f };

    std::array<BiquadFilter, 4> pogHp, pogLp;
    float lastAppliedToneHz { -1.0f };

    // Slow Attack / Worship Swell envelope state (click-free smoothed re-trigger)
    float swellFastEnv     { 0.0f };
    float swellPeak        { 0.0f };
    float swellGain        { 1.0f };
    float swellOutSmooth   { 1.0f };
    float swellFastAtkC    { 0.0f };
    float swellFastRelC    { 0.0f };
    float swellSlowRelC    { 0.0f };
    float swellDownSlewC   { 0.0f };
    int   swellCooldown { 0 };
    bool  swellArmed { true };
    bool  swellNoteActive  { false };

    // Whammy smoothers
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> whammyPosSmooth { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> whammyMixSmooth { 1.0f };
};

} // namespace worship
