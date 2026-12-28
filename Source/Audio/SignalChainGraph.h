#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace worship
{

/**
 * Every reorderable / addable / removable DSP processing block instance in the
 * pre-allocated LanternRig Free Multi-Instance & Multi-Split Signal Chain Pool.
 *
 * All unplaced instances strictly remain in SLEEP (0% CPU) with zero heap allocations!
 */
enum class ChainNodeType : uint8_t
{
    None = 0,
    Gate,
    Comp,
    Pog,
    Whammy,
    Wah,
    Ts8,       // Drive Slot 1 (TS8 / TS9)
    Bb,        // Drive Slot 2 (BB Preamp)
    AmpA,      // Amp Slot 1 (NAM / AC30 / Fender / Marshall / Fusion)
    AmpB,      // Amp Slot 2 (NAM / AC30 / Fender / Marshall / Fusion)
    CabA,      // Cab IR Slot 1
    CabB,      // Cab IR Slot 2
    SoloBoost, // Drive Slot 3 / Clean Solo Boost
    Mod,       // Modulation Slot 1 (Chorus / Phaser / Trem / MicroPitch)
    Delay,     // Stereo Delay Slot 1
    Reverb,    // Stereo Reverb Slot 1
    Mod2,      // Modulation Slot 2 (e.g., Phaser in parallel with Chorus!)
    Delay2,    // Stereo Delay Slot 2 (e.g., dual cascaded or parallel delays!)
    Reverb2,   // Stereo Reverb Slot 2
    Eq,
    Extra,
    Count = Extra + 16,
    Swell // Effect kind only. Each placement uses a pooled Extra slot.
};
inline constexpr int extraIndex(ChainNodeType n) { return int(n)-int(ChainNodeType::Extra); }
inline constexpr bool isExtra(ChainNodeType n) { return extraIndex(n)>=0 && n<ChainNodeType::Count; }
class ExtraProcessor;
class AmbienceBank;

/**
 * Per-Split Parallel Mixer Configuration (clickable directly on any Merge Junction!).
 */
struct ParallelMergeConfig
{
    float balance           { 0.50f }; // 0.0 (100% Top) .. 0.5 (50/50) .. 1.0 (100% Bottom)
    float panTop            { -0.60f };// -1.0 (L) .. 0.0 (C) .. +1.0 (R)
    float panBottom         { +0.60f };// -1.0 (L) .. 0.0 (C) .. +1.0 (R)
    float levelTopDb        { 0.0f };  // -24.0 .. +12.0 dB
    float levelBottomDb     { 0.0f };  // -24.0 .. +12.0 dB
    bool  phaseInvertBottom { false };
    float irDelayMs { 0 }; // positive delays B, negative delays A
    bool irFlipB { false }; // additional to manual merge polarity
    int irPair { 0 }; // no alignment for legacy graphs
};

/**
 * A single sequential stage along the main signal wire:
 * - Series Stage (isParallel == false): topNodes[0] runs in series on the main wire.
 * - Parallel Split Group (isParallel == true): topNodes[0..topCount-1] runs in true parallel
 *   with bottomNodes[0..bottomCount-1], merging cleanly back with its own ParallelMergeConfig!
 */
struct ChainStage
{
    static constexpr int kMaxPerLane = 16;

    bool                                        isParallel  { false };
    std::array<ChainNodeType, kMaxPerLane>      topNodes    {};
    int                                         topCount    { 0 };
    std::array<ChainNodeType, kMaxPerLane>      bottomNodes {};
    int                                         bottomCount { 0 };
    ParallelMergeConfig                         merge       {};

    bool contains(ChainNodeType node) const noexcept;
    int cabOrientation() const noexcept
    {
        if (!isParallel) return 0;
        const auto has = [](const auto& lane, int n, ChainNodeType node)
        { return std::find(lane.begin(), lane.begin() + n, node) != lane.begin() + n; };
        if (has(topNodes, topCount, ChainNodeType::CabA) && has(bottomNodes, bottomCount, ChainNodeType::CabB)) return 1;
        if (has(topNodes, topCount, ChainNodeType::CabB) && has(bottomNodes, bottomCount, ChainNodeType::CabA)) return -1;
        return 0;
    }
};

/**
 * Lightweight, fixed-capacity, trivially copyable Multi-Split execution plan for the RT audio thread.
 * ZERO heap allocations! Supports arbitrary reordering AND multiple independent parallel split groups
 * in the exact same signal chain (e.g. [CHORUS || PHASER] -> AMP -> CAB -> [DELAY 1 || REVERB] -> DELAY 2).
 */
struct ChainTopology
{
    static constexpr int kMaxStages = 16;
    std::array<ChainNodeType,16> kinds {};
    std::array<ExtraProcessor*,16> processors {};
    AmbienceBank* ambience = nullptr;
    uint64_t generation = 0;
    ChainNodeType kind(ChainNodeType n) const noexcept { return isExtra(n) ? kinds[extraIndex(n)] : n; }
    ChainNodeType available(ChainNodeType requested) const noexcept;
    juce::String label(ChainNodeType n) const;

    std::array<ChainStage, kMaxStages> stages     {};
    int                                stageCount { 0 };

    // Query helpers (O(16), lock-free & allocation-free)
    bool contains(ChainNodeType node) const noexcept;
    bool findNode(ChainNodeType node, int& outStageIdx, bool& outIsBottom, int& outLaneIdx) const noexcept;
    int  totalNodeCount() const noexcept;
    bool hasAnyParallelSplit() const noexcept;

    // Safe UI-thread mutation helpers (enforce uniqueness, bounds & auto-collapse)
    bool insertSeriesAt(ChainNodeType node, int stageIdx) noexcept;
    bool insertIntoParallelLane(ChainNodeType node, int stageIdx, bool bottomLane, int laneIdx) noexcept;
    bool splitStageWithParallel(int stageIdx, ChainNodeType parallelNode, bool placeNewOnBottom = true) noexcept;
    bool removeNode(ChainNodeType node) noexcept;
    bool moveNodeToSeries(ChainNodeType node, int targetStageIdx) noexcept;
    bool moveNodeToParallelWith(ChainNodeType dragged, ChainNodeType targetNode, bool dropOnBottom) noexcept;
    void syncDriveOrder(bool bbFirst) noexcept;

    // Factory chain templates (default: OD 1 [BB] -> OD 2 [TS8] -> AMP)
    static ChainTopology makeDefaultSeries(bool bbFirst = true) noexcept;
    static ChainTopology makeDualAmpStereo() noexcept;
    static ChainTopology makeParallelAmbience() noexcept;
    static ChainTopology makeReferenceMultiSplit() noexcept;

    // JSON serialization (auto-migrates legacy preSplit/pathA/pathB/postMerge cleanly!)
    juce::var toJsonVar() const;
    static bool fromJsonVar(const juce::var& v, ChainTopology& out);

    // Node display metadata
    static const char*   getNodeKey(ChainNodeType node) noexcept;
    static const char*   getNodeShortLabel(ChainNodeType node) noexcept;
    static const char*   getNodeFullName(ChainNodeType node) noexcept;
    static ChainNodeType nodeFromKey(const juce::String& key) noexcept;
    static bool          isStereoCapable(ChainNodeType node) noexcept;
    static bool          isRemovable(ChainNodeType node) noexcept;
};

// Single producer (message thread), single consumer (audio callback).
// The producer can replace a pending update, never the slot owned by the reader.
class SignalChainGraph
{
public:
    void publishTopology(const ChainTopology& newTopology) noexcept;
    ChainTopology getCurrentTopology() const noexcept { return uiTopology; }
    std::function<void(ChainTopology&)> bindInstances;
    bool fetchForAudioThread(ChainTopology& outTopology) noexcept;

private:
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    static constexpr unsigned pending = 4u;
    std::array<ChainTopology, 3> slots {};
    ChainTopology uiTopology { ChainTopology::makeDefaultSeries(true) };
    unsigned writer = 0;
    unsigned reader = 1;
    std::atomic<unsigned> middle { 2u };
};

} // namespace worship
