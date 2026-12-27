#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>
#include "Audio/AssignManager.h"
#include "Audio/RigState.h"

namespace worship
{

enum class MidiTarget : int
{
    None = 0,

    // Button / Footswitch / Action targets (Single Tap, Double-Tap, Long-Press, Toggle or Switch)
    PogBypass = 1,
    WhammyBypass,
    Ts8Bypass,
    BbBypass,
    DriveSwap,
    AmpBypass,
    AmpBBypass,
    CabBypass,
    CabBBypass,
    DelayBypass,
    ReverbBypass,
    ReverbFreeze,
    TunerToggle,
    TapTempo,
    PresetPrev,
    PresetNext,
    BankPrev,
    BankNext,
    Scene1,
    Scene2,
    Scene3,
    Scene4,
    Scene5,
    Scene6,
    Scene7,
    Scene8,
    ScenePrev,
    SceneNext,
    Ctrl1,
    Ctrl2,
    Ctrl3,
    Ctrl4,
    CompBypass,
    ModBypass,
    PadToggle,
    PadNextKey,
    GlobalEqProfileToggle,
    MetronomeToggle,
    WahBypass,
    SoloBoostToggle,

    // Continuous CC targets (0..127 -> smooth parameter range)
    ExpPedal,
    WhammyTreadle,
    WhammyMix,
    WahPosition,
    MasterVolume,
    InputTrim,
    PogDry,
    PogSub,
    PogUp1,
    PogUp2,
    PogAttack,
    Ts8Drive,
    BbGain,
    AmpGain,
    AmpBGain,
    MergeBalance,
    DelayFeedback,
    DelayMix,
    ReverbDecay,
    ReverbShimmer,
    ReverbMix,
    CompSustain,
    ModDepth,
    ModMix,
    PadLevel,
    PadTone,
    MetronomeVolume,
    PogSub2,
    PogDetune,
    SceneMorph,

    Count
};

enum class MidiTriggerMode : int
{
    Toggle = 0, // Each press (CC >= 64 rising edge) flips ON/OFF (momentary footswitches)
    Switch = 1  // CC < 64 = OFF, CC >= 64 = ON (latching switches)
};

struct MidiMappingEntry
{
    int             ccNumber        { -1 };
    MidiTarget      target          { MidiTarget::None }; // Single Tap (or Continuous target)
    MidiTarget      doubleTapTarget { MidiTarget::None }; // Double-Tap action
    MidiTarget      longPressTarget { MidiTarget::None }; // Long-Press hold action
    MidiTriggerMode triggerMode     { MidiTriggerMode::Toggle };
    bool            instantTap      { false };            // Fire Single Tap immediately even when Double-Tap is bound
};

/**
 * Phase 10 Lock-Free Gig-Ready MIDI Protocol Engine:
 * - Bank Select (CC 0 / CC 32) + Program Change (PC 0..127) -> Instant Bank + Patch recall
 * - Per-Footswitch Multi-Action Gestures: Single Tap, Double-Tap (200-450ms), Long-Press (400-1200ms)
 * - ZERO-LATENCY SMART TIMING:
 *     * Tap-only CC fires IMMEDIATELY on press (0 ms delay)!
 *     * Long-Press (without Double-Tap) fires Tap immediately on quick release, Long-Press on threshold!
 *     * Double-Tap supports standard clean disambiguation OR per-CC Instant Tap mode!
 * - Global MIDI Learn + Row CC Learn + Channel Filter (Omni / Ch 1..16)
 * - Persisted in midi_map.json (schema v2, 100% backward compatible with v1).
 *
 * ZERO heap allocations, ZERO mutexes, ZERO UI/file I/O inside processIncomingMidiMessage()!
 */
class MidiControllerManager
{
public:
    static constexpr int kNumCc = 128;

    MidiControllerManager();

    // Persistence (call ONLY from UI / message thread)
    void setMapFile(const juce::File& file);
    juce::File getMapFile() const { return mapFile; }
    void loadFromDisk();
    void saveToDisk() const;
    void resetDefaults();
    void clearAllMappings();

    // Channel filter (0 = Omni, 1..16) & Gesture Timing Windows
    void setChannelFilter(int ch) noexcept            { channelFilter.store(std::clamp(ch, 0, 16), std::memory_order_relaxed); }
    int  getChannelFilter() const noexcept            { return channelFilter.load(std::memory_order_relaxed); }
    bool pcScenes() const noexcept { return scenePrograms.load(); }
    void setPcScenes(bool on) noexcept { scenePrograms.store(on); }
    // Last events before the filter, including the channel and CC value.
    std::atomic<int> monitorCc{-1}, monitorPc{-1};
    static bool isGt100(const juce::String& name)
    {
        auto id=name.toUpperCase().removeCharacters("- _");
        const int pos=id.indexOf("GT100");
        return pos>=0 && !juce::CharacterFunctions::isDigit(id[pos+5]);
    }
    void setDoubleTapWindowMs(int ms) noexcept        { doubleTapWindowMs.store(std::clamp(ms, 200, 450), std::memory_order_relaxed); }
    int  getDoubleTapWindowMs() const noexcept        { return doubleTapWindowMs.load(std::memory_order_relaxed); }
    void setLongPressThresholdMs(int ms) noexcept     { longPressThresholdMs.store(std::clamp(ms, 400, 1200), std::memory_order_relaxed); }
    int  getLongPressThresholdMs() const noexcept     { return longPressThresholdMs.load(std::memory_order_relaxed); }

    // Global MIDI Learn controls
    void setGlobalLearnMode(bool active) noexcept;
    bool isGlobalLearnMode() const noexcept { return globalLearnMode.load(std::memory_order_relaxed); }

    void armTargetForLearn(MidiTarget target) noexcept;
    void armRawCcCapture() noexcept { rawCcLearnArmed.store(true, std::memory_order_release); }
    bool isRawCcCaptureArmed() const noexcept { return rawCcLearnArmed.load(std::memory_order_relaxed); }
    int  consumeCapturedRawCc() noexcept { return capturedRawCc.exchange(-1, std::memory_order_acq_rel); }
    void disarmLearn() noexcept
    {
        armedTarget.store(0, std::memory_order_relaxed);
        rawCcLearnArmed.store(false, std::memory_order_relaxed);
    }
    MidiTarget getArmedTarget() const noexcept { return static_cast<MidiTarget>(armedTarget.load(std::memory_order_relaxed)); }

    // Direct mapping management (UI thread)
    void setMapping(int ccNum, MidiTarget target, MidiTriggerMode mode = MidiTriggerMode::Toggle) noexcept;
    void setMultiMapping(const MidiMappingEntry& entry) noexcept;
    void clearCcMapping(int ccNum) noexcept;
    void clearTargetMapping(MidiTarget target) noexcept;
    void setCcTriggerMode(int ccNum, MidiTriggerMode mode) noexcept;

    int getCcForTarget(MidiTarget target) const noexcept;
    MidiMappingEntry getMappingForCc(int ccNum) const noexcept;
    std::vector<MidiMappingEntry> getAllMappings() const;

    // -------------------------------------------------------------------------
    // REAL-TIME MIDI CALLBACK (100% Lock-Free, Zero Allocation!)
    // -------------------------------------------------------------------------
    void processIncomingMidiMessage(const juce::MidiMessage& message,
                                    RigState& state,
                                    AssignManager* assignManager = nullptr) noexcept;

    // -------------------------------------------------------------------------
    // UI Message-Thread Gesture State Machine & Polling (called from 40-50 Hz UI timer)
    // -------------------------------------------------------------------------
    void tickGestureTimers(RigState& state) noexcept;

    int      consumePendingProgramChange() noexcept    { return pendingProgramChange.exchange(-1, std::memory_order_acq_rel); }
    bool     consumePendingBankAndPatch(int& outBank, int& outPatch) noexcept;
    int      consumePendingTapTempo() noexcept         { return pendingTapTempo.exchange(0, std::memory_order_acq_rel); }
    int      consumePendingPresetStep() noexcept       { return pendingPresetStep.exchange(0, std::memory_order_acq_rel); }
    int      consumePendingBankStep() noexcept         { return pendingBankStep.exchange(0, std::memory_order_acq_rel); }
    int      consumePendingSceneRecall() noexcept      { return pendingSceneRecall.exchange(-1, std::memory_order_acq_rel); }
    int      consumePendingSceneStep() noexcept        { return pendingSceneStep.exchange(0, std::memory_order_acq_rel); }
    bool     consumePendingTunerToggle() noexcept          { return pendingTunerToggle.exchange(false, std::memory_order_acq_rel); }
    bool     consumePendingGlobalEqProfileToggle() noexcept { return pendingGlobalEqProfileToggle.exchange(false, std::memory_order_acq_rel); }
    uint32_t consumePendingCtrlToggleMask() noexcept   { return pendingCtrlToggleMask.exchange(0u, std::memory_order_acq_rel); }
    uint32_t consumePendingCtrlSwitchMask() noexcept   { return pendingCtrlSwitchMask.exchange(0u, std::memory_order_acq_rel); }
    uint32_t consumePendingInternalTrigMask() noexcept { return pendingInternalTrigMask.exchange(0u, std::memory_order_acq_rel); }
    bool     consumeUiSyncDirty() noexcept             { return uiSyncDirty.exchange(false, std::memory_order_acq_rel); }
    bool     consumeMappingDirtyToSave() noexcept      { return mappingDirtyToSave.exchange(false, std::memory_order_acq_rel); }

    int        getLastLearnedCc() const noexcept     { return lastLearnedCc.load(std::memory_order_relaxed); }
    MidiTarget getLastLearnedTarget() const noexcept { return static_cast<MidiTarget>(lastLearnedTarget.load(std::memory_order_relaxed)); }

    // Metadata helpers
    static bool         isButtonTarget(MidiTarget target) noexcept;
    static bool         isActionOnlyTarget(MidiTarget target) noexcept;
    static juce::String getTargetDisplayName(MidiTarget target);
    static juce::String getTargetKey(MidiTarget target);
    static MidiTarget   targetFromKey(const juce::String& key);

private:
    struct MidiEdgeEvent
    {
        uint8_t cc      { 0 };
        uint8_t pressed { 0 };
        double  timeMs  { 0.0 };
    };

    struct GestureState
    {
        bool   isHeld           { false };
        bool   longFired        { false };
        bool   waitingSecondTap { false };
        bool   suppressRelease  { false };
        double pressTimeMs      { 0.0 };
        double firstPressMs     { 0.0 };
    };

    static uint64_t         packSlot(const MidiMappingEntry& e) noexcept;
    static MidiMappingEntry unpackSlot(int ccNum, uint64_t packed) noexcept;

    void pushGestureEdgeLockFree(uint8_t cc, bool pressed, double timeMs) noexcept;
    void applyContinuousTarget(MidiTarget target, float norm01, RigState& state) noexcept;
    void applyButtonTarget(MidiTarget target, bool isHigh, bool risingEdge, MidiTriggerMode mode, RigState& state) noexcept;

    juce::File mapFile;

    // Fixed lock-free 64-bit packed CC -> Multi-Action (Tap, Double-Tap, Long-Press, Mode, InstantTap) table
    std::array<std::atomic<uint64_t>, kNumCc> ccSlots;
    std::array<uint8_t, kNumCc>               prevCcValues {};

    // Lock-free SPSC queue carrying press/release edge timestamps for multi-action gesture CCs
    static constexpr int kGestureQueueSize = 64;
    juce::AbstractFifo                         gestureFifo { kGestureQueueSize };
    std::array<MidiEdgeEvent, kGestureQueueSize> gestureQueue {};
    std::array<GestureState, kNumCc>           gestureStates {};

    // MIDI Bank Select (CC 0 MSB / CC 32 LSB) tracking on MIDI thread
    int  midiBankSelected     { -1 };
    bool midiHasBankSelected  { false };

    std::atomic<bool> scenePrograms {false};
    std::atomic<int>  channelFilter        { 0 };   // 0 = Omni
    std::atomic<int>  doubleTapWindowMs    { 300 }; // 200 .. 450 ms
    std::atomic<int>  longPressThresholdMs { 600 }; // 400 .. 1200 ms
    std::atomic<bool> globalLearnMode      { false };
    std::atomic<int>  armedTarget          { 0 };
    std::atomic<bool> rawCcLearnArmed      { false };
    std::atomic<int>  capturedRawCc        { -1 };
    std::atomic<int>  lastLearnedCc        { -1 };
    std::atomic<int>  lastLearnedTarget    { 0 };

    std::atomic<int>      pendingProgramChange         { -1 };
    std::atomic<int>      pendingBankAndPatch          { -1 }; // ((bank + 1) << 8) | pc; bank=-1 -> current bank
    std::atomic<int>      pendingTapTempo              { 0 };
    std::atomic<int>      pendingPresetStep            { 0 };
    std::atomic<int>      pendingBankStep              { 0 };
    std::atomic<int>      pendingSceneRecall           { -1 }; // 0..7
    std::atomic<int>      pendingSceneStep             { 0 };  // -1 / +1
    std::atomic<bool>     pendingTunerToggle           { false };
    std::atomic<bool>     pendingGlobalEqProfileToggle { false };
    std::atomic<uint32_t> pendingCtrlToggleMask        { 0u };
    std::atomic<uint32_t> pendingCtrlSwitchMask        { 0u };
    std::atomic<uint32_t> pendingInternalTrigMask      { 0u };
    std::atomic<bool>     uiSyncDirty                  { false };
    std::atomic<bool>     mappingDirtyToSave           { false };
};

} // namespace worship
