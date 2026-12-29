#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>
#include "Audio/RigState.h"

namespace worship
{

enum class AssignSourceType : int
{
    Ctrl1          = 0,
    Ctrl2          = 1,
    Ctrl3          = 2,
    Ctrl4          = 3,
    MidiCc         = 4,
    ExpPedal       = 5,
    InternalTs8    = 6,
    InternalBb     = 7,
    InternalPog    = 8,
    InternalWhammy = 9,
    InternalFreeze = 10,
    InternalComp   = 11,
    InternalMod    = 12,
    InternalWah    = 13,
    Count
};

enum class AssignTriggerMode : int
{
    Toggle     = 0,
    Momentary  = 1,
    Continuous = 2
};

enum class CtrlColor : int
{
    Gold    = 0,
    Crimson = 1,
    Cyan    = 2,
    Emerald = 3,
    Violet  = 4
};

enum class ParamValueKind : int
{
    Bool       = 0,
    Discrete   = 1,
    Continuous = 2
};

/**
 * Centralized targetable rig parameter IDs for Boss-Style Assign Matrix.
 * Covers all Boolean/Toggle, Discrete/Mode, and Continuous parameters across Phases 1-7.
 */
enum class RigParamId : int
{
    // Output / Solo Boost
    SoloBoostDb = 0,
    MasterVolumeDb,

    // Input & Gate
    InputGainDb,
    GateEnabled,

    // Parallel Compressor
    CompEnabled,
    CompSustain,
    CompBlend,
    CompLevelDb,

    // POG
    PogEnabled,
    PogDry,
    PogSubOct,
    PogOctUp,
    PogOct2Up,
    PogToneHz,
    PogAttackMs,
    PogSwellAll,

    // Whammy
    WhammyEnabled,
    WhammyMode,
    WhammyPosition,
    WhammyMix,

    // Wah / Auto-Wah (Phase 8C)
    WahEnabled,
    WahMode,
    WahVoice,
    WahPosition,
    WahSensitivity,
    WahMix,

    // Drives
    DriveOrderSwap,
    Ts8Enabled,
    Ts8Drive,
    Ts8Tone,
    Ts8Level,
    BbEnabled,
    BbGain,
    BbVolume,
    BbBassDb,
    BbTrebleDb,

    // Amp
    AmpEnabled,
    AmpMode,
    AmpGain,
    AmpMaster,
    AmpFusionRock,
    AmpFusionMidBoost,
    NamInputDb,
    NamOutputDb,

    // Cab (Dual IR Mixer)
    CabEnabled,
    CabIrBlend,
    CabStereoSpread,
    CabLowCutHz,
    CabHighCutHz,

    // Stereo Modulation
    ModEnabled,
    ModMode,
    ModSync,
    ModDepth,
    ModMix,

    // Stereo Delay
    DelayEnabled,
    DelayMode,
    DelaySubdiv,
    DelayFeedback,
    DelayMix,
    DelayMod,
    DelayHighCutHz,
    DelayDucking,
    DelayDuckReleaseMs,
    DelayTrails,

    // Stereo Reverb
    ReverbEnabled,
    ReverbMode,
    ReverbDecay,
    ReverbTone,
    ReverbMod,
    ReverbShimmer,
    ReverbMix,
    ReverbDucking,
    ReverbDuckReleaseMs,
    ReverbFreeze,
    ReverbTrails,

    // Worship Pad Drone Synth
    PadEnabled,
    PadLevelDb,
    PadTone,

    // Metronome
    MetroEnabled,
    MetroVolumeDb,
    MetroSwingPercent,
    PogSub2Oct,
    PogDetune,
    Hex1,
    Hex2 = Hex1 + int(HexSettings::Count),
    Od2Gain = Hex2 + int(HexSettings::Count),
    Od2Volume, Od2BassDb, Od2TrebleDb,
    AmpBGain, Od1Ts8Drive,
    Count
};

struct CtrlMacroConfig
{
    juce::String label     { "CTRL" }; // Up to 10 chars (e.g., "SOLO", "AMBIENT")
    CtrlColor    color     { CtrlColor::Gold };
    bool         momentary { false };  // false = Toggle, true = Momentary
};

enum class AssignCurve { Linear, Exponential, Logarithmic };

struct AssignSlot
{
    bool              enabled     { true };
    AssignSourceType  source      { AssignSourceType::Ctrl1 };
    int               midiCc      { 20 };  // Used when source == MidiCc (0..127)
    int               midiChannel { 0 };   // 0 = Omni, 1..16
    RigParamId        target      { RigParamId::SoloBoostDb };
    float             minValue    { 0.0f }; // Value when source = OFF / 0% (normalized 0..1 or discrete int)
    float             maxValue    { 1.0f }; // Value when source = ON / 100% (min > max supported!)
    AssignTriggerMode triggerMode { AssignTriggerMode::Toggle };
    AssignCurve curve { AssignCurve::Linear };
};

/**
 * Boss GT-1000 / GX-100 Style Multi-Parameter Assign Matrix Engine.
 *
 * - Up to 16 Assign Slots + 4 Programmable CTRL Macros per preset.
 * - Evaluates all matching Assigns atomically in one tight pass so drives, Solo Boost,
 *   Delay mode/mix, and Reverb mode/decay switch in lockstep with zero clicks.
 * - Pre-allocated lock-free atomic RT mirror allows MIDI_CC and EXP_PEDAL Assigns to
 *   fire directly on the real-time MIDI thread with ZERO allocations and ZERO locks!
 */
class AssignManager
{
public:
    static constexpr int kNumCtrlMacros  = 4;
    static constexpr int kMaxAssignSlots = 16;

    AssignManager();

    // Load / Export per-preset configuration (UI thread)
    void loadPresetConfig(const std::array<CtrlMacroConfig, kNumCtrlMacros>& macros,
                          const std::vector<AssignSlot>& slots,
                          RigState& state);
    void exportPresetConfig(std::array<CtrlMacroConfig, kNumCtrlMacros>& macrosOut,
                            std::vector<AssignSlot>& slotsOut) const;

    // CTRL Macro metadata accessors
    CtrlMacroConfig&       getCtrlMacro(int idx)       { return ctrlMacros[static_cast<size_t>(std::clamp(idx, 0, kNumCtrlMacros - 1))]; }
    const CtrlMacroConfig& getCtrlMacro(int idx) const { return ctrlMacros[static_cast<size_t>(std::clamp(idx, 0, kNumCtrlMacros - 1))]; }
    int                    countAssignsForCtrl(int ctrlIdx) const noexcept;

    // Assign Slots editing (UI thread — call syncToRtTable() after edits)
    std::vector<AssignSlot>&       getSlots()       { return assignSlots; }
    const std::vector<AssignSlot>& getSlots() const { return assignSlots; }
    bool                           addSlot(const AssignSlot& slot);
    void                           removeSlot(int index);
    void                           addQuickSoloCombo(int ctrlIdx = 0);
    void                           syncToRtTable() noexcept;

    // Simultaneous Multi-Parameter Evaluation (UI / Message Thread)
    bool toggleCtrl(int ctrlIdx, RigState& state);
    bool setCtrlState(int ctrlIdx, bool active, RigState& state);
    bool evaluateInternalTrigger(AssignSourceType internalSource, bool isActive, RigState& state);

    // Negative values are UI requests. The MIDI thread publishes one CC without touching the editor.
    void beginLearn() noexcept { learnCc.store(-2); }
    void cancelLearn() noexcept { learnCc.store(-1); }
    bool captureCc(int cc) noexcept
    {
        if (learnCc.load(std::memory_order_relaxed)==-1) return false;
        int armed = -2;
        return learnCc.compare_exchange_strong(armed,cc) || armed == cc;
    }
    int learnedCc() const noexcept { return learnCc.load(); }
    static float shape(float position, AssignCurve curve) noexcept;
    bool evaluateExpPedalUi(float norm01, RigState& state);

    // -------------------------------------------------------------------------
    // REAL-TIME LOCK-FREE MIDI EVALUATION (ZERO ALLOCATIONS, ZERO LOCKS!)
    // -------------------------------------------------------------------------
    bool processMidiCcLockFree(int ccNum, int ccVal, int midiCh, bool isExpPedalSource, RigState& state) noexcept;

    // Parameter Registry & Human-Readable Formatting
    static ParamValueKind   getParamValueKind(RigParamId id) noexcept;
    static juce::String     getParamDisplayName(RigParamId id);
    static juce::String     getParamGroupName(RigParamId id);
    static juce::String     getParamKey(RigParamId id);
    static RigParamId       paramFromKey(const juce::String& key);
    static juce::StringArray getDiscreteOptions(RigParamId id);
    static int              getDiscreteCount(RigParamId id) noexcept;
    static juce::String     formatParamValue(RigParamId id, float storedValue);
    static float            readParamFromState(RigParamId id, const RigState& state) noexcept;
    static void             writeParamToState(RigParamId id, float storedValue, RigState& state) noexcept;

    // Source / Color Metadata
    static juce::String     getSourceDisplayName(AssignSourceType src);
    static juce::String     getSourceKey(AssignSourceType src);
    static AssignSourceType sourceFromKey(const juce::String& key);
    static juce::Colour     getCtrlColour(CtrlColor col) noexcept;
    static juce::String     getCtrlColourName(CtrlColor col);
    static juce::String     getCtrlColourKey(CtrlColor col);
    static CtrlColor        ctrlColourFromKey(const juce::String& key);
    static juce::String     getTriggerModeKey(AssignTriggerMode m);
    static AssignTriggerMode triggerModeFromKey(const juce::String& key);

    // JSON helpers for PresetManager
    static std::array<CtrlMacroConfig, kNumCtrlMacros> makeDefaultCtrlMacros();
    static juce::var  ctrlMacrosToJson(const std::array<CtrlMacroConfig, kNumCtrlMacros>& macros);
    static void       ctrlMacrosFromJson(const juce::var& v, std::array<CtrlMacroConfig, kNumCtrlMacros>& out);
    static juce::var  assignSlotsToJson(const std::vector<AssignSlot>& slots);
    static void       assignSlotsFromJson(const juce::var& v, std::vector<AssignSlot>& out);

private:
    static void applyInterpolatedSlot(RigParamId target, float minV, float maxV, float t01, RigState& state) noexcept;

    struct RtAtomicSlot
    {
        std::atomic<bool>  enabled     { false };
        std::atomic<int>   source      { 0 };
        std::atomic<int>   midiCc      { 20 };
        std::atomic<int>   midiChannel { 0 };
        std::atomic<int>   target      { 0 };
        std::atomic<float> minValue    { 0.0f };
        std::atomic<float> maxValue    { 1.0f };
        std::atomic<int>   triggerMode { 0 };
        std::atomic<int>   curve { 0 };
    };

    std::array<CtrlMacroConfig, kNumCtrlMacros> ctrlMacros;
    std::atomic<int> learnCc {-1};
    std::vector<AssignSlot>                     assignSlots;
    bool                                        inEvaluateGuard { false };

    // Pre-allocated lock-free RT mirror (NEVER resized, ZERO locks in MIDI thread!)
    std::array<RtAtomicSlot, kMaxAssignSlots>   rtSlots;
    std::array<uint8_t, kMaxAssignSlots>        rtPrevCcVal {};
    std::array<bool, kMaxAssignSlots>           rtToggleState {};
};

} // namespace worship
