#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace nam { class DSP; }

namespace worship
{

/**
 * Stage 4: Switchable Amp Section (NAM + 3 Built-In 4x-Oversampled Tube Amps).
 *
 * - Mode A (NAM): NeuralAmpModelerCore with async background loading + prewarm,
 *   lock-free atomic slot swap, pre-allocated double-precision I/O scratch buffers,
 *   zero-overhead native 48 kHz execution (plus band-limited resampling + SR badge on mismatch),
 *   optional loudness normalization, and clickless post-NAM 3-band EQ (+/- 12 dB).
 *
 * - Mode B (Built-In DSP Amps, 4x minimum-phase polyphase IIR oversampling):
 *   1. Vox AC30 Top Boost (multi-stage Class-A, dynamic cathode bias, Top Boost EQ + passive Cut)
 *   2. Fender Blackface (high headroom, Bright cap, pre-clip mid-scooped TMB, 6L6 power stage)
 *   3. Marshall Plexi / JTM (tight coupling HPFs, upper-mid bark, cold-clipper V2, EL34 + Presence)
 *
 * Strictly zero-allocation and lock-free inside process().
 */
enum class AmpSlotId : uint8_t
{
    AmpA = 0,
    AmpB = 1
};

class AmpSection
{
public:
    explicit AmpSection(AmpSlotId slot = AmpSlotId::AmpA);
    ~AmpSection();

    AmpSection(const AmpSection&) = delete;
    AmpSection& operator=(const AmpSection&) = delete;

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    /** Real-time mono processing (zero allocations, zero locks). */
    void process(float* monoSamples, int numSamples, RigState& state) noexcept;

    /** Marks amp sleeping at 0% CPU when removed from active SignalChainGraph. */
    void markSleeping(RigState& state) noexcept;

    AmpSlotId getSlotId() const noexcept { return slotId; }

    /** Loads and pre-warms a .nam file asynchronously on a dedicated background worker thread. */
    void loadNamFileAsync(const juce::File& file);

    /** Unloads current .nam model cleanly (message thread). */
    void clearNamModel();
    void processOd(float* samples, int count, RigState& state, int index, bool on) noexcept;

    /** Called periodically from UI timer to free retired NAM models safely off the RT thread. */
    int collectRetiredModels();

    bool isFullRigActive() const noexcept;
    float resamplingLatencyMs() const noexcept; // audio thread only
    bool isNamCurrentlyActive() const noexcept    { return namRunningNow; }
    bool isDspAmpCurrentlyActive() const noexcept { return dspAmpRunningNow; }

    /** Thread-safe UI status strings (never accessed by audio thread). */
    struct CaptureInfo
    {
        juce::String type;
        double rate = 0;
        float input = RigState::noCalibration, output = RigState::noCalibration;
        bool normalized = false, resampled = false;
    };
    CaptureInfo captureInfo() const;
    float readPeak(bool output) noexcept { return (output ? outputPeak : inputPeak).exchange(0.f); }
    juce::String getNamStatusText() const;
    juce::File   getCurrentNamFile() const;

private:
    struct NamSlot;

    void retireSlotFromAudioThread(NamSlot* slot) noexcept;
    void reconfigureOversampledRates(int factor) noexcept;
    bool consumePendingModel() noexcept;
    void processNamPath(float* samples, int numSamples, RigState& state, const OdNamControls* od = nullptr) noexcept;
    void processDspAmpPath(float* samples, int numSamples, AmpMode mode, RigState& state) noexcept;

    void processAc30Oversampled(float* os, int osNumSamples,
                                float gainStart, float gainEnd,
                                float masterStart, float masterEnd) noexcept;
    void processFenderOversampled(float* os, int osNumSamples,
                                  float gainStart, float gainEnd,
                                  float masterStart, float masterEnd) noexcept;
    void processMarshallOversampled(float* os, int osNumSamples,
                                    float gainStart, float gainEnd,
                                    float masterStart, float masterEnd) noexcept;
    void processFusionOversampled(float* os, int osNumSamples,
                                  float gainStart, float gainEnd,
                                  float masterStart, float masterEnd,
                                  bool midBoostOn) noexcept;

    void updateAmpFiltersIfNeeded(AmpMode mode, const RigState& state) noexcept;
    void updateNamEqIfNeeded(const RigState& state, const OdNamControls* od) noexcept;

    AmpSlotId slotId { AmpSlotId::AmpA };
    double fs { 48000.0 };
    double osFs { 192000.0 };
    int    maxBlock { 4096 };

    // Lock-free NAM model lifecycle via AudioObjectReaper (ZERO leaks, ZERO RT delete!)
    NamSlot*                       activeNamSlot  { nullptr };
    std::atomic<NamSlot*>          pendingNamSlot { nullptr };
    std::atomic<bool>              clearNamFlag   { false };
    AudioObjectReaper<NamSlot, 16> namReaper;

    juce::ThreadPool               loaderPool { juce::ThreadPoolOptions().withNumberOfThreads(1).withThreadName("WorshipRigNamLoader").withDesiredThreadPriority(juce::Thread::Priority::low) };
    mutable juce::CriticalSection  uiMetaLock; // UI + loader thread ONLY (NEVER touched by RT thread)
    CaptureInfo info;
    std::atomic<float> inputPeak { 0 }, outputPeak { 0 };
    juce::File                     currentNamFile;
    juce::String                   namStatusText { "No .nam loaded (Models/)" };
    std::atomic<uint64_t>          loadGeneration { 0 };

    // Scratch buffer for dry bypass crossfade (allocated in prepare)
    std::vector<float>             dryScratch;

    // Pre-allocated 4x (ULTRA) & 2x (BALANCED) oversamplers for built-in DSP amps (zero RT alloc!)
    juce::dsp::Oversampling<float> oversampler4x { 1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false };
    juce::dsp::Oversampling<float> oversampler2x { 1, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false };
    int                            activeOsFactor   { 4 };
    bool                           namRunningNow    { false };
    bool                           dspAmpRunningNow { false };

    // Bypass & clickless 4-slot mode-switch crossfade
    BypassCrossfade                ampBypass;
    BypassCrossfade                namEqBypass;
    int                            lastAmpMode { static_cast<int>(AmpMode::AC30) };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modeSwitchFade { 1.0f };
    float                          lastOutSample { 0.0f };
    float                          switchTailSample { 0.0f };
    float                          switchTailDecayCoeff { 0.99f };

    // NAM gain smoothers & post-NAM 3-band EQ (+/- 12 dB)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> namInGain { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> namOutGain { 1.0f };
    BiquadFilter namLowShelf, namMidPeak, namHighShelf;
    float lastNamBass { -1.0f }, lastNamMid { -1.0f }, lastNamTreble { -1.0f };

    // DSP Amp parameter smoothers (interpolated cleanly per sample inside 4x OS)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> ampGainSmooth { 0.42f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> ampMasterSmooth { 0.65f };

    // Multi-stage tube amp filters (all zero-allocation DF2T biquads / 1-pole at 4x OS)
    BiquadFilter preInputHpf;       // Input coupling cap HPF
    BiquadFilter preInputShaperEq;  // AC30 sparkle / Fender Bright cap / Marshall upper-mid bark
    BiquadFilter interstageHpf1;    // Coupling cap between V1 and V2 (prevents flubby bass)
    BiquadFilter interstageHpf2;    // Coupling cap between V2 and power stage (removes asymmetric DC)
    BiquadFilter toneBass;          // Tone stack Bass
    BiquadFilter toneMid;           // Tone stack Mid
    BiquadFilter toneTreble;        // Tone stack Treble
    BiquadFilter powerPresence;     // Marshall Presence / Fender Air
    OnePoleLpf   voxCutFilter;      // Authentic Vox AC30 post-PI passive Cut
    BiquadFilter postDcBlocker;     // Base-rate output DC guard

    // Dynamic cathode-bias shift & power-amp supply sag envelopes (at 4x OS)
    float cathodeEnv         { 0.0f };
    float cathodeAttackCoeff { 0.0f };
    float cathodeRelCoeff    { 0.0f };

    float sagEnv             { 0.0f };
    float sagAttackCoeff     { 0.0f };
    float sagReleaseCoeff    { 0.0f };

    // Cached filter parameters so coefficients only recompute when user moves a knob
    int   cachedFilterMode { -1 };
    float cachedGain { -1.0f }, cachedBass { -1.0f }, cachedMid { -1.0f };
    float cachedTreble { -1.0f }, cachedCutPres { -1.0f };
    bool  cachedBright { false };
    bool  cachedFusionRock { true };
    bool  cachedFusionMidBoost { true };
};

} // namespace worship
