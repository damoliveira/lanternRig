#pragma once

#include <JuceHeader.h>
#include <array>
#include <functional>
#include <vector>
#include "Audio/AssignManager.h"
#include "Audio/RigState.h"
#include "Audio/SignalChainGraph.h"

namespace worship
{

/**
 * Gapless Scene / Snapshot inside a Patch (8 Scenes per Patch: Scene 1 .. Scene 8).
 *
 * CRITICAL GAPLESS RULE:
 * Switching Scenes NEVER reloads .nam or .wav files and NEVER resets Delay/Reverb buffers!
 * All parameter changes apply via atomics -> SmoothedValue in 0 ms with full Trails intact.
 */
struct SceneSnapshot
{
    static constexpr int kNumScenes = 8;

    juce::String name       { "Scene" };
    SceneColor    color      { SceneColor::Cyan };
    bool         configured { false };

    // Bypass states for every modular block
    bool gateEnabled   { true };
    bool compEnabled   { false };
    int fxMode { 0 };
    bool octaveEnabled { false };
    float octaveDry { 0.85f };
    float octaveSub { 0.70f };
    float octaveSub2 { 0.15f };
    float octaveTone { 0.45f };
    bool pogEnabled    { false };
    bool whammyEnabled { false };
    bool wahEnabled    { false };
    bool ts8Enabled    { false };
    bool bbEnabled     { true };
    bool ampEnabled    { true };
    bool ampBEnabled   { false };
    bool cabEnabled    { true };
    bool cabBEnabled   { true };
    bool modEnabled    { false };
    bool mod2Enabled   { false };
    bool delayEnabled  { true };
    bool delay2Enabled { false };
    bool reverbEnabled { true };
    bool reverb2Enabled{ false };
    bool reverbFreeze  { false };
    bool reverb2Freeze { false };

    // Pitch / Comp / Wah / Drives / Solo Boost
    float compSustain        { 0.45f };
    float compBlend          { 0.65f };
    float pogDry             { 1.0f };
    float pogSub2Oct         { 0.0f };
    float pogDetune          { 0.0f };
    float pogSubOct          { 0.35f };
    float pogOctUp           { 0.55f };
    float pogOct2Up          { 0.25f };
    float pogAttackMs        { 0.0f };
    float pogToneHz          { 0.0f }; // zero means a legacy scene inherits patch tone and routing
    bool  pogSwellAll        { false };
    int   whammyMode         { 0 };
    float whammyPosition     { 0.0f };
    float whammyMix          { 1.0f };
    int   wahMode            { static_cast<int>(WahMode::AutoWah) };
    float wahPosition        { 0.50f };
    float wahMix             { 0.85f };
    float ts8Drive           { 0.35f };
    float ts8Tone            { 0.55f };
    float ts8Level           { 0.60f };
    float bbGain             { 0.30f };
    float bbVolume           { 0.58f };
    float bbBassDb           { 1.5f };
    float bbTrebleDb         { 2.0f };
    bool hasOd2Eq {false};
    float od2BbGain {.5f}, od2BbVolume {.55f}, od2BbBassDb {.5f}, od2BbTrebleDb {1.5f};
    float soloBoostDb        { 0.0f };

    // Amp A channel/gain/EQ/master
    int   ampMode            { static_cast<int>(AmpMode::AC30) };
    float namInputDb         { 0.0f };
    float namOutputDb        { 0.0f };
    float ampGain            { 0.42f };
    float ampBass            { 0.52f };
    float ampMid             { 0.55f };
    float ampTreble          { 0.58f };
    float ampCutOrPresence   { 0.35f };
    bool  ampBright          { true };
    bool  ampFusionRock      { true };
    bool  ampFusionMidBoost  { true };
    float ampMaster          { 0.65f };

    // Amp B channel/gain/EQ/master (Dual Amp rigs)
    int   ampBMode           { static_cast<int>(AmpMode::Fender) };
    float namBInputDb        { 0.0f };
    float namBOutputDb       { 0.0f };
    float ampBGain           { 0.36f };
    float ampBBass           { 0.52f };
    float ampBMid            { 0.50f };
    float ampBTreble         { 0.60f };
    float ampBCutOrPresence  { 0.40f };
    bool  ampBBright         { true };
    bool  ampBFusionRock     { true };
    bool  ampBFusionMidBoost { true };
    float ampBMaster         { 0.65f };

    // Parallel Split / Merge balance
    float mergeBalance       { 0.50f };
    float mergePanA          { -0.75f };
    float mergePanB          { +0.75f };
    float mergeLevelADb      { 0.0f };
    float mergeLevelBDb      { 0.0f };
    bool  mergePhaseInvertB  { false };

    // Stereo Ambience (Mod 1/2, Delay 1/2, Reverb 1/2)
    bool modSync { false };
    float modRateHz { 0.65f };
    int modSubdiv { static_cast<int>(ModSubdivision::Quarter) };
    bool mod2Sync { false };
    float mod2RateHz { 0.45f };
    int mod2Subdiv { static_cast<int>(ModSubdivision::Quarter) };
    int   modMode            { static_cast<int>(ModMode::StereoChorus) };
    float modDepth           { 0.55f };
    float modMix             { 0.50f };
    int   mod2Mode           { static_cast<int>(ModMode::Phaser) };
    float mod2Depth          { 0.68f };
    float mod2Mix            { 0.55f };
    int   delayMode          { static_cast<int>(DelayMode::DualStereo) };
    int   delaySubdiv        { static_cast<int>(DelaySubdivision::Eighth) };
    int   delaySubdivB       { static_cast<int>(DelaySubdivision::TwoThirds) };
    bool delaySync { true };
    float delayTimeAMs { 375.0f }, delayTimeBMs { 500.0f };
    float delayFeedback      { 0.42f };
    float ambientLevel { 1.f };
    float delayMix           { 0.30f };
    float delayDucking       { 0.0f };
    int   delay2Mode         { static_cast<int>(DelayMode::Digital) };
    int   delay2Subdiv       { static_cast<int>(DelaySubdivision::Quarter) };
    int   delay2SubdivB      { static_cast<int>(DelaySubdivision::EighthDot) };
    bool delay2Sync { true };
    float delay2TimeAMs { 500.0f }, delay2TimeBMs { 375.0f };
    float delay2Feedback     { 0.36f };
    float delay2Mix          { 0.26f };
    CodexSettings codex, codex2;
    HexSettings hex, hex2;
    ShimmerSettings shimmer, shimmer2;
    int   reverbMode         { static_cast<int>(ReverbMode::Hall) };
    float reverbDecay        { 0.58f };
    float reverbTone         { 0.55f };
    float reverbShimmer      { 0.35f };
    float reverbMix          { 0.34f };
    float reverbDucking      { 0.0f };
    int   reverb2Mode        { static_cast<int>(ReverbMode::Cloud) };
    float reverb2Decay       { 0.75f };
    float reverb2Mix         { 0.38f };
    float reverb2Shimmer     { 0.30f };
    float reverbPreDelayMs { 28.0f };
    float reverbMod { 0.35f };
    float reverbDuckReleaseMs { 180.0f };
    bool  reverbTrails { true };
    float reverb2PreDelayMs { 35.0f };
    float reverb2Tone { 0.58f };
    float reverb2Mod { 0.40f };
    float reverb2Ducking { 0.0f };
    float reverb2DuckReleaseMs { 180.0f };
    bool  reverb2Trails { true };

    static SceneSnapshot captureFromState(const RigState& s, const juce::String& sceneName, SceneColor col) noexcept;
    static void applyToStateGapless(const SceneSnapshot& sc, RigState& s) noexcept;

    juce::var toJsonVar() const;
    static bool fromJsonVar(const juce::var& v, SceneSnapshot& out);
};

struct PresetData
{
    juce::String name;
    juce::File   file;
    bool         isFactory { false };

    // Phase 10: Free Modular Signal Chain Topology (Pre-Split -> [Path A || Path B] -> Post-Merge)
    ChainTopology chainTopology { ChainTopology::makeDefaultSeries(false) };

    // Section 1: Input & Gate
    float inputGainDb     { 0.0f };
    bool  hpf80Enabled    { true };
    bool  gateEnabled     { true };
    float gateThresholdDb { -52.0f };
    float gateHoldMs      { 60.0f };
    float gateReleaseMs   { 160.0f };

    bool  compEnabled        { false };
    int   compType           { static_cast<int>(CompType::DynaOta) };
    float compSustain        { 0.45f };
    float compAttackMs       { 15.0f };
    float compReleaseMs      { 140.0f };
    bool  compAutoRelease    { true };
    float compToneDb         { 0.0f };
    float compBlend          { 0.65f };
    float compLevelDb        { 0.0f };

    // Section 2: POG & Whammy
    int fxMode { 0 };
    bool octaveEnabled { false };
    float octaveDry { 0.85f };
    float octaveSub { 0.70f };
    float octaveSub2 { 0.15f };
    float octaveTone { 0.45f };
    bool  pogEnabled      { false };
    float pogDry          { 1.0f };
    float pogSub2Oct      { 0.0f };
    float pogDetune       { 0.0f };
    float pogSubOct       { 0.35f };
    float pogOctUp        { 0.55f };
    float pogOct2Up       { 0.25f };
    float pogToneHz       { 4500.0f };
    float pogAttackMs     { 0.0f };
    bool  pogSwellAll     { false };

    bool  whammyEnabled   { false };
    int   whammyMode      { 0 };
    float whammyPosition  { 0.0f };
    float whammyMix       { 1.0f };

    // Section 2B: Wah / Auto-Wah (Phase 8C)
    bool  wahEnabled       { false };
    int   wahMode          { static_cast<int>(WahMode::AutoWah) };
    int   wahVoice         { static_cast<int>(WahVoice::CryClassic) };
    bool  wahDirectionDown { false };
    float wahPosition      { 0.50f };
    float wahSensitivity   { 0.55f };
    float wahResonance     { 0.55f };
    float wahRange         { 0.65f };
    float wahMix           { 0.85f };
    bool  wahAutoEngage    { false };

    // Section 3: Unified OD Pool (Default: OD 1 [BB] -> OD 2 [TS8] -> AMP)
    bool  driveOrderBbFirst { true };
    struct OdNamPreset
    {
        float inputDb {0};
        float outputDb {0};
        float bass {0.5f};
        float mid {0.5f};
        float treble {0.5f};
        bool eq {true};
        juce::String path;
    };
    OdNamPreset odNam[2];
    int   od1Model          { static_cast<int>(OdModel::Bb) };
    int   od2Model          { static_cast<int>(OdModel::Ts8) };
    bool  ts8Enabled        { false };
    float ts8Drive          { 0.00f };
    float ts8Tone           { 0.50f };
    float ts8Level          { 1.00f };

    bool  bbEnabled         { true };
    float bbGain            { 0.50f };
    float bbVolume          { 0.55f };
    float bbBassDb          { 0.5f };
    float bbTrebleDb        { 1.5f };

    float od1Ts8Drive       { 0.00f };
    float od1Ts8Tone        { 0.50f };
    float od1Ts8Level       { 1.00f };
    float od2BbGain         { 0.50f };
    float od2BbVolume       { 0.55f };
    float od2BbBassDb       { 0.5f };
    float od2BbTrebleDb     { 1.5f };

    // Section 4A: Amp A
    bool  ampEnabled        { true };
    int   ampMode           { static_cast<int>(AmpMode::AC30) };
    float namInputDb        { 0.0f };
    float namOutputDb       { 0.0f };
    bool  namEqEnabled      { true };
    bool  namReference { false };
    bool  namCalibrated { false }, namBCalibrated { false };
    bool  namNormalize      { true };
    float namBass           { 0.5f };
    float namMid            { 0.5f };
    float namTreble         { 0.5f };
    juce::String namFilePath;

    float ampGain           { 0.42f };
    float ampBass           { 0.52f };
    float ampMid            { 0.55f };
    float ampTreble         { 0.58f };
    float ampCutOrPresence  { 0.35f };
    bool  ampBright         { true };
    bool  ampFusionRock     { true };
    bool  ampFusionMidBoost { true };
    float ampMaster         { 0.65f };

    // Section 4B: Independent Dual Amp B
    bool  ampBEnabled        { false };
    int   ampBMode           { static_cast<int>(AmpMode::Fender) };
    float namBInputDb        { 0.0f };
    float namBOutputDb       { 0.0f };
    bool  namBEqEnabled      { true };
    bool  namBNormalize      { true };
    float namBBass           { 0.5f };
    float namBMid            { 0.5f };
    float namBTreble         { 0.5f };
    juce::String namBFilePath;

    float ampBGain           { 0.36f };
    float ampBBass           { 0.52f };
    float ampBMid            { 0.50f };
    float ampBTreble         { 0.60f };
    float ampBCutOrPresence  { 0.40f };
    bool  ampBBright         { true };
    bool  ampBFusionRock     { true };
    bool  ampBFusionMidBoost { true };
    float ampBMaster         { 0.65f };

    // Section 4C: Parallel Split / Merge Controls
    float mergeBalance       { 0.50f };
    float mergePanA          { -0.75f };
    float mergePanB          { +0.75f };
    float mergeLevelADb      { 0.0f };
    float mergeLevelBDb      { 0.0f };
    bool  mergePhaseInvertB  { false };

    // Section 5: Independent Cab A and Cab B
    bool  cabEnabled        { true };
    bool  cabBEnabled       { true };
    bool  cabUseCustomIr    { true };
    bool  cabUseCustomIrB   { true };
    float cabIrBlend        { 0.50f };
    bool  cabIrBPhaseInvert { false };
    float cabIrBAlignMs     { 0.0f };
    bool  cabStereoSpread   { false };
    float cabLowCutHz       { 80.0f };
    float cabHighCutHz      { 8500.0f };
    float cabOutputDb       { 12.0f };
    float cabBLowCutHz      { 80.0f };
    float cabBHighCutHz     { 8500.0f };
    float cabBOutputDb      { 12.0f };
    juce::String cabIrPath;
    juce::String cabIrBPath;

    // Section 6A-0: Stereo Modulation (Slot 1 & Slot 2)
    bool  modEnabled        { false };
    int   modMode           { static_cast<int>(ModMode::StereoChorus) };
    bool  modSync           { false };
    float modRateHz         { 0.65f };
    int   modSubdiv         { static_cast<int>(ModSubdivision::Quarter) };
    float modDepth          { 0.55f };
    float modTone           { 0.60f };
    float modMix            { 0.50f };

    bool  mod2Enabled       { false };
    int   mod2Mode          { static_cast<int>(ModMode::Phaser) };
    bool  mod2Sync          { false };
    float mod2RateHz        { 0.45f };
    int   mod2Subdiv        { static_cast<int>(ModSubdivision::Quarter) };
    float mod2Depth         { 0.68f };
    float mod2Tone          { 0.55f };
    float mod2Mix           { 0.55f };

    // Section 6: Pure Pitch-Locked Stereo Delay (1 & 2) & Reverb (1 & 2)
    bool  delayEnabled      { true };
    int   delayMode         { static_cast<int>(DelayMode::DualStereo) };
    int   delaySubdiv       { static_cast<int>(DelaySubdivision::Eighth) };
    int   delaySubdivB      { static_cast<int>(DelaySubdivision::TwoThirds) };
    bool delaySync { true };
    float delayTimeAMs      { 375.0f };
    float delayTimeBMs      { 500.0f };
    float bpm               { 74.0f };
    float delayFeedback     { 0.42f };
    float ambientLevel { 1.f };
    float delayMix          { 0.30f };
    float delayMod          { 0.28f };
    float delaySpread       { 0.85f };
    float delayLowCutHz     { 140.0f };
    float delayHighCutHz    { 5500.0f };
    float delayDucking       { 0.0f };
    float delayDuckReleaseMs { 180.0f };
    bool  delayTrails        { true };

    bool  delay2Enabled       { false };
    int   delay2Mode          { static_cast<int>(DelayMode::Digital) };
    int   delay2Subdiv        { static_cast<int>(DelaySubdivision::Quarter) };
    int   delay2SubdivB       { static_cast<int>(DelaySubdivision::EighthDot) };
    bool delay2Sync { true };
    float delay2TimeAMs       { 500.0f };
    float delay2TimeBMs       { 375.0f };
    float delay2Feedback      { 0.36f };
    float delay2Mix           { 0.26f };
    float delay2Mod           { 0.25f };
    float delay2Spread        { 0.85f };
    float delay2LowCutHz      { 140.0f };
    float delay2HighCutHz     { 5500.0f };
    float delay2Ducking       { 0.0f };
    float delay2DuckReleaseMs { 180.0f };
    bool  delay2Trails        { true };

    bool  reverbEnabled       { true };
    CodexSettings codex, codex2;
    HexSettings hex, hex2;
    ShimmerSettings shimmer, shimmer2;
    int   reverbMode          { static_cast<int>(ReverbMode::Hall) };
    float reverbPreDelayMs    { 28.0f };
    float reverbDecay         { 0.58f };
    float reverbTone          { 0.55f };
    float reverbMod           { 0.35f };
    float reverbDrip          { 0.48f };
    float reverbShimmer       { 0.35f };
    float reverbMix           { 0.34f };
    float reverbDucking       { 0.0f };
    float reverbDuckReleaseMs { 180.0f };
    bool  reverbTrails        { true };

    bool  reverb2Enabled       { false };
    int   reverb2Mode          { static_cast<int>(ReverbMode::Cloud) };
    float reverb2PreDelayMs    { 35.0f };
    float reverb2Decay         { 0.75f };
    float reverb2Tone          { 0.58f };
    float reverb2Mod           { 0.40f };
    float reverb2Drip          { 0.48f };
    float reverb2Shimmer       { 0.30f };
    float reverb2Mix           { 0.38f };
    float reverb2Ducking       { 0.0f };
    float reverb2DuckReleaseMs { 180.0f };
    bool  reverb2Trails        { true };

    // Output, assignments and scenes
    float masterVolumeDb    { -18.0f };
    float presetTrimDb      { 0.f };
    ChainEqSettings chainEq;
    SceneMorphSettings sceneMorph;
    std::array<juce::var,16> instances;
    std::array<float, RigState::trimCount> blockTrimDb {};
    float soloBoostDb       { 0.0f };
    std::vector<AssignSlot> assigns;

    int                                                 activeSceneIndex { 0 };
    std::array<SceneSnapshot, SceneSnapshot::kNumScenes> scenes {};

    void ensureDefaultScenesPopulated();
    static PresetData makeBlankPatch(const juce::String& patchName);
};

struct BankData
{
    juce::String            name;
    juce::File              folder;
    std::vector<PresetData> patches;
};

/**
 * Phase 10 Pro Editor Library Manager: Banks -> Patches -> 8 Gapless Scenes.
 *
 * - Stores structured Banks as folders inside Library/ (auto-migrating any legacy
 *   Phase 6-9 Presets/*.json files into Bank 01 - Worship without deleting originals!).
 * - Backward-compatible getPresets()/getNumPresets()/savePreset()/deletePreset()
 *   operate seamlessly on the currently active Bank.
 * - Full Bank & Patch CRUD: Create, Rename, Duplicate, Copy/Paste, Delete, Import/Export JSON.
 */
class PresetManager
{
public:
    PresetManager(const juce::File& legacyPresetsDirectory, const juce::File& libraryDirectory = {});

    void ensureFactoryPresetsInstalled();
    void restoreFactoryPresets();
    enum class FactoryBank { Worship, Gospel };
    bool isFactoryBank(int bankIdx) const;
    int restoreMissingPresets(FactoryBank bank);
    void scanLibrary();
    void scanPresets() { scanLibrary(); }

    // -------------------------------------------------------------------------
    // 3-Tier Library API: Banks
    // -------------------------------------------------------------------------
    const std::vector<BankData>& getBanks() const noexcept { return banks; }
    int  getNumBanks() const noexcept { return static_cast<int>(banks.size()); }
    int  getActiveBankIndex() const noexcept { return activeBankIndex; }
    bool selectBank(int bankIdx);

    int  createBank(const juce::String& bankName);
    bool renameBank(int bankIdx, const juce::String& newName);
    int  duplicateBank(int bankIdx, const juce::String& newName);
    bool deleteBank(int bankIdx);
    bool exportBankToFile(int bankIdx, const juce::File& destJsonFile) const;
    int  importBankFromFile(const juce::File& srcJsonFile);

    // -------------------------------------------------------------------------
    // Patches inside Active Bank (and Bank-addressed helpers)
    // -------------------------------------------------------------------------
    const std::vector<PresetData>& getPresets() const noexcept;
    int  getNumPresets() const noexcept;
    const PresetData* getPatch(int bankIdx, int patchIdx) const noexcept;
    PresetData*       getPatchMutable(int bankIdx, int patchIdx) noexcept;

    bool savePreset(const juce::String& name, const RigState& state,
                    const AssignManager& assignManager,
                    const juce::File& currentNamFile,
                    const juce::File& currentIrFile,
                    const juce::File& currentIrFileB = {},
                    const ChainTopology* topology = nullptr,
                    const juce::File& currentNamFileB = {},
                    const std::array<SceneSnapshot, SceneSnapshot::kNumScenes>* scenesOverride = nullptr,
                    int activeSceneIdx = 0, const juce::File& overwriteFile = {});

    bool savePatchObject(int bankIdx, const PresetData& patch, const juce::File& overwriteFile = {});
    bool createBlankPatch(int bankIdx, const juce::String& name);
    bool renamePatch(int bankIdx, int patchIdx, const juce::String& newName);
    bool deletePatch(int bankIdx, int patchIdx);
    bool deletePreset(int index) { return deletePatch(activeBankIndex, index); }

    void copyPatchToClipboard(int bankIdx, int patchIdx);
    bool hasClipboardPatch() const noexcept { return clipboardValid; }
    bool pasteClipboardPatch(int bankIdx, const juce::String& overrideName = {});

    bool exportPatchToFile(int bankIdx, int patchIdx, const juce::File& destJsonFile) const;
    bool importPatchFromFile(int bankIdx, const juce::File& srcJsonFile);

    // -------------------------------------------------------------------------
    // Scene Clipboard Helpers (Copy Scene -> Paste Scene)
    // -------------------------------------------------------------------------
    void copySceneToClipboard(const SceneSnapshot& sc) { sceneClipboard = sc; sceneClipboardValid = true; }
    bool hasClipboardScene() const noexcept { return sceneClipboardValid; }
    const SceneSnapshot& getClipboardScene() const noexcept { return sceneClipboard; }

    // -------------------------------------------------------------------------
    // State Capture & Application (Full Patch + Gapless Scene)
    // -------------------------------------------------------------------------
    static PresetData captureFromState(const juce::String& name, const RigState& state,
                                       const AssignManager& assignManager,
                                       const juce::File& namFile,
                                       const juce::File& irFile,
                                       const juce::File& irFileB = {},
                                       const ChainTopology* topology = nullptr,
                                       const juce::File& namFileB = {});

    static void applyToState(const PresetData& preset,
                             RigState& state,
                             AssignManager& assignManager,
                             SignalChainGraph* chainGraph = nullptr,
                             bool revision = false, uint64_t retained = 0);

    static juce::var toJsonVar(const PresetData& p);
    static bool      fromJsonVar(const juce::var& v, PresetData& out);

private:
    void migrateLegacyPresetsIfNeeded();
    int writeNewBank(const juce::String& name, bool numberCopies,
                     const std::function<bool(const juce::File&)>& writeFiles);
    static std::vector<PresetData> buildFactoryPresets();
    static juce::String sanitizeFileName(const juce::String& name);

    juce::File            legacyPresetsDir;
    juce::File            libraryDir;
    std::vector<BankData> banks;
    int                   activeBankIndex { 0 };
    std::vector<PresetData> emptyFallback;

    PresetData    clipboardPatch;
    bool          clipboardValid { false };
    SceneSnapshot sceneClipboard;
    bool          sceneClipboardValid { false };
};

} // namespace worship
