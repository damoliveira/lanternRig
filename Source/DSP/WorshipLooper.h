#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>
#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Phase 8B-1: Pre/Post Stereo 60-Second Worship Looper with Instant O(1) Undo/Redo.
 *
 * - 100% pre-allocated in prepare() (60s stereo x 2 layers + generation tag) -> ZERO RT allocations!
 * - Mode PRE (Tone Lab): sits right after Smart Noise Gate (mono DI) feeding Transpose -> Comp ->
 *   POG -> Drives -> Amp -> Dual Cab -> Mod -> Delay -> Reverb for hands-free tone tweaking!
 * - Mode POST (Stereo Jam): sits right after Stereo Worship Reverb (true stereo) so you can record
 *   an ambient chord bed, switch presets to a Lead tone, and solo over top!
 * - Clickless 7 ms loop-seam crossfade + smooth start/stop/undo ramps.
 * - Optional BPM Beat-1 quantization when synced to WorshipMetronome.
 */
class WorshipLooper
{
public:
    static constexpr double kMaxLoopSeconds = 60.0;

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    // Lock-free commands callable from UI, Keyboard, MIDI, or Web Remote
    void triggerRecPlayDub() noexcept;
    void triggerStop() noexcept;
    void triggerUndoRedo() noexcept;
    void triggerClear() noexcept;

    /** Called right after Smart Noise Gate (mono DI). Active ONLY when !state.looperPostMode. */
    void processPreMono(float* monoSamples, int numSamples, RigState& state, int beatOneOffset) noexcept;

    /** Called right after Stereo Worship Reverb (stereo). Active ONLY when state.looperPostMode. */
    void processPostStereo(float* left, float* right, int numSamples, RigState& state, int beatOneOffset) noexcept;

    bool isCurrentlyActive() const noexcept
    {
        return (looperState != LooperState::Empty && looperState != LooperState::Stopped) || playFade > 1.0e-5f;
    }

private:
    enum CmdBit : uint32_t
    {
        kCmdRecPlayDub = 1u << 0,
        kCmdStop       = 1u << 1,
        kCmdUndoRedo   = 1u << 2,
        kCmdClear      = 1u << 3
    };

    void handleModeAndCommands(RigState& state, bool isPostCall) noexcept;
    void finalizeRecordingSeam() noexcept;
    void beginOverdubLayer() noexcept;
    void clearInternal() noexcept;
    void publishTelemetry(RigState& state) noexcept;

    double fs { 48000.0 };
    int    maxLoopSamples { 48000 * 60 };

    // Two pre-allocated 60s stereo buffers + generation tag for O(1) zero-spike Undo/Redo
    std::array<std::vector<float>, 2> bufL;
    std::array<std::vector<float>, 2> bufR;
    std::vector<uint32_t>             sampleGen;

    int      activeBuf     { 0 };   // Current top layer (0 or 1)
    int      backupBuf     { 1 };   // Previous layer preserved for Undo
    uint32_t editGen       { 1 };
    bool     hasBackup     { false };
    bool     isUndone      { false };

    LooperState looperState { LooperState::Empty };
    bool     lastPostMode   { false };
    bool     pendingRecEndAtBeat1 { false };
    int      loopLength     { 0 };
    int      playPos        { 0 };

    // Smooth clickless playback gate & level smoother
    float    playFade       { 0.0f };
    float    fadeStep       { 0.0025f }; // ~8 ms ramp
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> levelSmooth { 1.0f };

    std::atomic<uint32_t> pendingCmdMask { 0u };
};

} // namespace worship
