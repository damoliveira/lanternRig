#pragma once

#include <JuceHeader.h>
#include <array>
#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Stage 6C: Built-In 12-Key Worship Pad / Ambient Drone Synth (AutoPad / Sunday Keys Inspired).
 *
 * - Summed POST-Tuner-Mute so pads smoothly hold the sanctuary atmosphere while silently tuning!
 * - Completely independent of guitar presets (switching presets NEVER interrupts an active pad).
 * - Dual-Voice 2.5-second Equal-Power Crossfade Engine (Voice A <-> Voice B) for silky
 *   key transitions (e.g., G -> D) and gentle 2.5s fade-in / fade-out on ON/OFF.
 * - Warm band-limited/sine-triangle drone voicing (Sub-Root, Stereo Detuned Unison, Fifth,
 *   Stereo Detuned Octave + Shimmer/Air +2 Oct/Fifth overtones) routed through a stereo
 *   animated 2-pole SVF warm LPF modulated by two slow unsynced LFOs (0.071 Hz & 0.113 Hz).
 * - Strictly zero-allocation and lock-free inside processAndSumStereo().
 */
class WorshipPadSynth
{
public:
    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    /** Generates warm lush pad drone and sums directly into stereo output buffers (L & R). */
    void processAndSumStereo(float* outL, float* outR, int numSamples, const RigState& state) noexcept;

    bool isCurrentlyActive() const noexcept { return currentlyActive; }

    static const char* getKeyName(int keyIdx) noexcept;

private:
    struct DroneVoice
    {
        int   keyIndex   { 7 };     // 0=C .. 11=B
        float fadeEnv    { 0.0f };  // 0.0 .. 1.0 linear ramp -> equal-power sin(pi/2 * fadeEnv)
        float targetFade { 0.0f };  // 0.0 or 1.0

        // 8 phase accumulators: SubRoot, RootL, RootR, Fifth, OctL, OctR, AirOct2, AirFifth2
        std::array<double, 8> phase {};
        std::array<double, 8> inc   {};

        void setKey(int key, double sampleRate) noexcept;
        void resetPhases() noexcept { phase.fill(0.0); }
        void renderSample(float shimmerAmt, float& outL, float& outR) noexcept;
    };

    double fs { 48000.0 };
    float  fadeStepPerSample { 0.0f }; // 1 / (2.5 s * fs)

    DroneVoice voiceA;
    DroneVoice voiceB;
    int        activeVoiceIdx { 0 }; // 0 = A, 1 = B
    int        lastKey        { -1 };
    bool       lastEnabled    { false };

    // Animated stereo warm Low-Pass Filters (250 Hz .. 2800 Hz + slow unsynced breathing LFOs)
    juce::dsp::StateVariableTPTFilter<float> lpfL;
    juce::dsp::StateVariableTPTFilter<float> lpfR;
    BiquadFilter subRumbleHpfL, subRumbleHpfR;

    float lfoPhaseL { 0.0f };
    float lfoPhaseR { 0.37f };
    float lfoIncL   { 0.0f };
    float lfoIncR   { 0.0f };

    // Subtle built-in stereo width chorus micro-LFO
    float chorusPhase { 0.0f };
    float chorusInc   { 0.0f };

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> levelSmooth   { 0.20f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         toneSmooth    { 0.40f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         shimmerSmooth { 0.35f };
    bool currentlyActive { false };
};

} // namespace worship
