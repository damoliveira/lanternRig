#pragma once

#include <JuceHeader.h>
#include <cstdint>
#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Phase 8B-3: Sample-Accurate BPM-Synced Practice Metronome.
 *
 * - Locked sample-by-sample to Global BPM (Tap Tempo / Spacebar).
 * - Time Signatures: 4/4, 3/4, 6/8, 2/4.
 * - Subdivisions: 1/4, 1/8, Dotted 1/8 (worship groove!), Triplets.
 * - 3 Zero-Allocation Synthesized Musical Click Voices:
 *     1. Woodblock (warm resonant band-passed wooden click — in-ear worship feel)
 *     2. Digital (crisp studio pitched sine blip)
 *     3. Shaker / Hat (crisp high-passed short noise pulse)
 * - Outputs exact sample offset of Beat 1 within the current block (or -1) so
 *   WorshipLooper can quantize Start/End cleanly to Beat 1!
 *
 * Strictly zero-allocation and lock-free inside renderBlock().
 */
class WorshipMetronome
{
public:
    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    /**
     * Renders metronome audio into outL/outR (overwrites) and returns the sample index
     * of Beat 1 within [0, numSamples) if a Beat 1 occurs in this block, else -1.
     */
    int renderBlock(float* outL, float* outR, int numSamples, RigState& state) noexcept;

    static int getBeatsPerBar(MetroTimeSig sig) noexcept;

private:
    enum class ClickKind : int
    {
        Beat1Accent = 0,
        MainBeat    = 1,
        Subdivision = 2
    };

    void triggerVoice(ClickKind kind, MetroSound sound) noexcept;
    float renderVoiceSample() noexcept;
    float nextWhiteNoise() noexcept;

    double fs { 48000.0 };

    // Sample-accurate phase clock
    double beatPhase       { 0.0 }; // 0.0 .. 1.0 within current beat
    double subPhase        { 0.0 }; // tracks continuous dotted-8th / triplet triggers
    int    beatSubStep     { 0 };   // tracks swung off-beat steps inside current beat (1/8 & 1/16)
    int    beatIndex       { 0 };   // 0 .. beatsPerBar-1
    bool   wasEnabled      { false };
    float  pulseEnvelope   { 0.0f };

    // Click voice synthesizer (zero-allocation, pure resonant/sine/filtered-noise)
    bool       voiceActive    { false };
    MetroSound activeSound    { MetroSound::Woodblock };
    float      voiceAmp       { 0.0f };
    float      voiceEnv       { 0.0f };
    float      voiceDecay     { 0.995f };
    double     oscPhase       { 0.0 };
    double     oscInc         { 0.0 };
    double     oscPhase2      { 0.0 };
    double     oscInc2        { 0.0 };
    BiquadFilter clickFilter;
    uint32_t   rngState       { 0x13579BDFu };

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> volSmooth { 0.4f };
};

} // namespace worship
