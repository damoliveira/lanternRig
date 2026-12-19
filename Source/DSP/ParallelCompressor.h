#pragma once

#include <JuceHeader.h>
#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Stage 1C: 4-Topology Studio & Stompbox Parallel Guitar Compressor.
 *
 * Calibrated specifically for guitar instrument levels (-36 dBFS to -6 dBFS):
 *  0. DYNA / OTA  (Ross / MXR Dyna Comp): punchy OTA snap/squish, non-linear release, warm even-harmonic bloom.
 *  1. OPTICAL     (Diamond / LA-2A):      two-stage program-dependent opto-cell release, 10 dB soft knee, silky highs.
 *  2. 1176 FET    (Cali76 / Urei 1176):   ultra-fast FET attack (down to 0.05 ms), 4:1->20:1 all-button feel, Class-A punch.
 *  3. VCA STUDIO  (Keeley Plus / DBX 160): clean high-precision RMS+Peak hybrid, crisp transient & tight lows.
 *
 * Includes 90 Hz internal sidechain HPF, Studio Tilt EQ (-6..+6 dB), Parallel Blend (0..100%),
 * smart auto-makeup + Level (-12..+18 dB), transparent -1.0 dBFS output safety soft-clipper,
 * 0% CPU sleep on bypass, and real-time GR telemetry (0 to -20 dB).
 * Strictly zero-allocation and lock-free inside process().
 */
class ParallelCompressor
{
public:
    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    void process(float* monoSamples, int numSamples, RigState& state) noexcept;

    bool isCurrentlyActive() const noexcept { return currentlyActive; }
    void markSleeping(RigState& state) noexcept
    {
        currentlyActive = false;
        meterGrDb       = 0.0f;
        state.compReductionDb.store(0.0f, std::memory_order_relaxed);
    }

private:
    void updateTiltFilterIfNeeded(float toneDb) noexcept;

    double fs { 48000.0 };

    BypassCrossfade bypass;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         sustainSmooth { 0.45f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         blendSmooth   { 0.65f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> levelSmooth   { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         toneSmooth    { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         autoMkSmooth  { 1.0f };

    // Internal 90 Hz Sidechain High-Pass Filter (keeps low-E chugs from choking detector)
    BiquadFilter sidechainHpf;

    // Topology-specific coloration filters (pre-allocated in prepare())
    BiquadFilter dcBlockHpf;       // 12 Hz DC blocker after asymmetric OTA / FET harmonic stages
    BiquadFilter optoSilkShelf;    // Gentle high-end silkiness for OPTICAL
    BiquadFilter fetMidPresence;   // Energetic 1.6 kHz presence for 1176 FET

    // Studio Tilt EQ (complementary Low Shelf + High Shelf)
    BiquadFilter tiltLowShelf;
    BiquadFilter tiltHighShelf;
    float        cachedToneDb    { -999.0f };

    // Single-stage detector & topology envelope states (zero double-attack lag!)
    float fastPeakEnv    { 0.0f };
    float rmsFastSq      { 0.0f };
    float rmsOptoSq      { 0.0f };
    float grEnvDb        { 0.0f }; // Primary GR envelope (dB, <= 0)
    float optoMemoryDb   { 0.0f }; // Second-stage slow LA-2A opto-cell memory tail (dB, <= 0)
    float autoRelCharge  { 0.0f }; // Program-dependent sustain charge (0..1)
    float meterGrDb      { 0.0f }; // Smooth UI GR meter readout (0 to -20 dB)

    // Pre-computed sample-rate time constants
    float fastPeakRelC   { 0.99f };
    float rmsFastC       { 0.99f };
    float rmsOptoC       { 0.99f };
    float optoMemAtkC    { 0.99f };
    float optoMemRelC    { 0.999f };
    float autoChargeAtkC { 0.99f };
    float autoChargeRelC { 0.999f };

    int  lastType        { -1 };
    bool currentlyActive { false };
};

} // namespace worship
