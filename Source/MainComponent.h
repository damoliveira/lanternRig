#pragma once

#include <JuceHeader.h>
#include <array>
#include <functional>
#include <memory>
#include <vector>
#include "Audio/AudioEngine.h"
#include "Audio/PresetManager.h"
#include "Audio/RigState.h"
#include "Audio/PatchHistory.h"
#include "Audio/BlockLocks.h"
#include "Audio/SceneMorph.h"
#include "Network/WebRemoteServer.h"
#include "UI/AmpFaceplateComponent.h"
#include "UI/ChainEditorView.h"
#include "UI/CorpsThemeManager.h"
#include "UI/GlobalBpmCheckBox.h"
#include "UI/CodexPanel.h"
#include "UI/HexPanel.h"
#include "UI/LibraryManagerDialog.h"
#include "UI/LevelMatchWindow.h"
#include "UI/SetlistWindow.h"
#include "UI/PixelArtAssets.h"
#include "UI/PixelHeroLookAndFeel.h"
#include "UI/UnifiedFootswitchDock.h"

namespace worship
{

/** RPG HP-Style segmented pixel energy meter (Green -> Gold -> Crimson Red). */
class MeterWidget final : public juce::Component
{
public:
    explicit MeterWidget(bool isStereoMeter);

    void setLevels(float peakL, float rmsL, float peakR = 0.0f, float rmsR = 0.0f);
    void paint(juce::Graphics& g) override;

private:
    static float linearToNorm(float lin) noexcept;
    void drawBar(juce::Graphics& g, juce::Rectangle<int> area, float peakLin, float rmsLin) const;

    bool  stereo { false };
    float pL { 0.0f }, rL { 0.0f };
    float pR { 0.0f }, rR { 0.0f };
};

/** Pixel-segmented Smart Noise Gate gain reduction meter. */
class GateGrMeter final : public juce::Component
{
public:
    void setReductionDb(float grDb);
    void paint(juce::Graphics& g) override;

private:
    float reductionDb { 0.0f };
};

/** Compact pixel-segmented GR / Ducking Activity Bar (0 to -maxDbRange dB). */
class PixelGrBar final : public juce::Component
{
public:
    PixelGrBar(float maxDbRange, juce::Colour accentColour);

    void setReductionDb(float grDb);
    void paint(juce::Graphics& g) override;

private:
    float        maxDb { 18.0f };
    juce::Colour accent;
    float        reductionDb { 0.0f };
};

/** Animated horizontal pixel Filter Sweep Meter for Wah / Auto-Wah. */
class WahSweepBar final : public juce::Component
{
public:
    void setSweep(float norm01, bool engaged);
    void paint(juce::Graphics& g) override;

private:
    float sweep   { 0.5f };
    bool  active  { false };
};

/** Battle-Gauge Chromatic Tuner HUD widget with Emerald+Gold sparkles when in tune (±3c). */
class TunerDisplayWidget final : public juce::Component
{
public:
    explicit TunerDisplayWidget(const PixelArtAssets& artAssets);

    void setActive(bool isActive);
    void setResult(const TunerResult& res, int animTick);
    void paint(juce::Graphics& g) override;

private:
    const PixelArtAssets& assets;
    bool        active { false };
    int         sparkleTick { 0 };
    TunerResult result;
};

/** Neon pulsing pixel beat crystal synced to BPM & Tap Tempo. */
class BeatLedWidget final : public juce::Component
{
public:
    void setBrightness(float b);
    void paint(juce::Graphics& g) override;

private:
    float brightness { 0.0f };
};

/**
 * Prominent Freeze / Pad button supporting both Latch (click on/off)
 * and Hold (momentary sustain while mouse button is held down).
 */
class FreezePadButton final : public juce::TextButton
{
public:
    explicit FreezePadButton(const juce::String& text);

    void setLatchMode(bool shouldLatch);
    bool isLatchMode() const noexcept { return latchMode; }
    void setFrozenVisual(bool isFrozen);

    std::function<void(bool)> onFreezeChanged;

protected:
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

private:
    bool latchMode { true };
};

/**
 * High-Bit Pixel Art Gapless Scene Slot Button (S1..S8, Shortcuts F1..F8).
 * Left-click = 0 ms gapless Scene recall; Right-click = Save / Rename / Copy / Paste Scene.
 */
class SceneSlotButton final : public juce::Component,
                              public juce::SettableTooltipClient
{
public:
    SceneSlotButton(const PixelArtAssets& artAssets, int sceneIdx);

    void configure(const SceneSnapshot& snap, bool isActive);
    void paint(juce::Graphics& g) override;
    void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override  { hovered = false; repaint(); }
    void mouseDown(const juce::MouseEvent& e) override;

    std::function<void()> onSelect;
    std::function<void()> onRightClickMenu;

private:
    const PixelArtAssets& assets;
    int                   index   { 0 };
    juce::String          label   { "Scene" };
    CtrlColor             color   { CtrlColor::Cyan };
    bool                  active  { false };
    bool                  hovered { false };
};

/**
 * Programmable High-Bit Pixel Art CTRL Macro Button ([Q]/[W]/[E]/[R]).
 * Supports both Toggle and Momentary behavior, glowing accent fill, assign count pill,
 * and pixel sparkle stars when active.
 */
class CtrlMacroButton final : public juce::Component,
                              public juce::SettableTooltipClient
{
public:
    CtrlMacroButton(const PixelArtAssets& artAssets, const juce::String& shortcutKey);

    void configure(const CtrlMacroConfig& cfg, int assignCount, bool isActive);
    void setAnimTick(int tick);
    void paint(juce::Graphics& g) override;
    void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override  { hovered = false; pressed = false; repaint(); }
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    std::function<void()>     onToggleTrigger;
    std::function<void(bool)> onMomentaryState;

private:
    const PixelArtAssets& assets;
    juce::String          keyTag;
    CtrlMacroConfig       config;
    int                   numAssigns { 0 };
    bool                  active     { false };
    bool                  hovered    { false };
    bool                  pressed    { false };
    int                   animTick   { 0 };
};

struct MidiLearnRegion
{
    juce::Component* component { nullptr };
    MidiTarget       target    { MidiTarget::None };
};

/**
 * Transparent overlay active ONLY during Global MIDI LEARN mode.
 * Draws pulsing gold pixel borders & live CC tags over every mappable control
 * and captures clicks to arm the chosen control without altering audio state.
 */
class MidiLearnOverlay final : public juce::Component
{
public:
    MidiLearnOverlay(const PixelArtAssets& artAssets,
                     MidiControllerManager& midiMgr,
                     std::vector<MidiLearnRegion>& learnRegions,
                     std::vector<juce::Component*> passThroughControls);

    void setPulsePhase(float phase);
    bool hitTest(int x, int y) override;
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;

private:
    const PixelArtAssets&         assets;
    MidiControllerManager&        midiManager;
    std::vector<MidiLearnRegion>& regions;
    std::vector<juce::Component*> passThrough;
    float                         pulsePhase { 0.0f };
};

class MainComponent final : public juce::Component,
                            public juce::FileDragAndDropTarget,
                            private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void parentHierarchyChanged() override;
    bool keyPressed(const juce::KeyPress& key) override;
    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

    // Drag-and-drop NAM models onto the main window.
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    void timerCallback() override;
    void configureRotary(juce::Slider& slider,
                         juce::Label& label,
                         const juce::String& name,
                         double minVal,
                         double maxVal,
                         double defaultVal,
                         const juce::String& suffix,
                         int decimals,
                         juce::Colour accentColour,
                         std::function<void(float)> onChange);
    void configureFader(juce::Slider& slider,
                        juce::Label& label,
                        const juce::String& name,
                        double defaultVal,
                        juce::Colour accentColour,
                        std::function<void(float)> onChange);
    void drawCardFrame(juce::Graphics& g,
                       juce::Rectangle<int> area,
                       const juce::String& title,
                       juce::Colour accent,
                       bool engaged,
                       const juce::Image* emblemSprite) const;
    void drawFlowArrow(juce::Graphics& g, int x1, int y, int x2) const;

    void refreshNamFileList();
    void refreshIrFileList();
    void selectNamInBox(const juce::File& file);
    void selectIrInBox(juce::ComboBox& box, const juce::File& file);
    void saveLastSessionState();
    void restoreLastSessionOnStartup();
    void showAssetStatusToast(const juce::String& message, bool isWarning = false);
    void selectAmpMode(int modeIdx);
    void updateCabBypassButtonVisual();
    void updateWahModeVisibility();
    void updateModSyncVisibility();
    void updateStageHudVisuals();
    void toggleGlobalEqProfile();
    void cycleTextSizeMode();
    void applyTextSizeMode(int mode, bool saveToDisk);
    void openWorshipPadDialog();
    void openGlobalEqDialog();
    void openSystemTelemetryDialog();
    void openCorpsSelectorDialog();
    void applyCorpsVisualSettings(const CorpsVisualConfig& cfg, bool saveSession);
    void refreshCorpsThemeWidgets();
    void pollProcessMemoryUsageMb();
    void toggleStudioDeckWindow();
    void updateStudioMiniPills();
    void refreshBankList();
    void refreshPresetList(const juce::String& selectName = {});
    void loadPresetByIndex(int index, const PresetData* revision = nullptr);
    PresetData captureRevision();
    void resetHistory();
    void flushHistory();
    void performHistory(int action);
    void stepPreset(int delta);
    void selectBankByIndex(int bankIdx);
    void stepBank(int delta);
    void selectSceneByIndex(int sceneIdx);
    void openSceneMorph(juce::Rectangle<int> anchor);
    void refreshMorphControls();
    void stepScene(int delta);
    void refreshSceneBarVisuals();
    void showSceneContextMenu(int sceneIdx);
    void markPatchDirty();
    void updateDirtyAndPatchButtons();
    void saveCurrentPatchInPlace();
    void revertCurrentPatch();
    void openLibraryManagerDialog();
    void setViewMode(bool showChainEditor);
    void setAllInOneBoardVisible(bool show);
    void openAmpFaceplatePopup(AmpSlotId slot);
    void promptSavePreset();
    void deleteCurrentPreset();
    void syncUiFromRigState();
    void updateAmpModeVisibility();
    void updateDelayModeVisuals();
    void updateReverbModeVisuals();
    void openCodex(bool second, std::shared_ptr<RigState> instance = {});
    void updatePresetPcBadge();
    void refreshCtrlDeckVisuals();
    void pushPresetListToRemote();
    void pushCtrlMetaToRemote();
    void triggerCtrlMacro(int ctrlIdx);
    void setCtrlMacroState(int ctrlIdx, bool active);
    void notifyInternalPedalChanged(AssignSourceType src, bool isNowActive);
    void openAssignMatrixDialog(RigParamId focus = RigParamId::Count);
    void handleRemoteCommand(const RemoteCommand& cmd);
    void registerMidiLearnTargets();
    void browseNamFile();
    void browseIrFile();
    void toggleTuner();
    void toggleReverbFreeze();
    void toggleGlobalMidiLearn();
    void registerTapTempo();
    void setBpmValue(float newBpm);

    PixelArtAssets                   pixelAssets;
    PixelHeroLookAndFeel             pixelLnf { pixelAssets };
    juce::TooltipWindow              tooltipWindow { this, 420 };

    RigState                         rigState;
    AudioEngine                      audioEngine;
    std::unique_ptr<PresetManager>   presetManager;
    std::unique_ptr<WebRemoteServer> webRemote;
    int                              currentBankIndex   { 0 };
    int                              currentPresetIndex { 0 };
    int                              currentSceneIndex  { 0 };
    bool                             patchDirty         { false };
    bool                             chainEditorMode    { false };
    PresetData                       workingPatch;
    PatchHistory history;
    BlockLocks blockLocks;
    SceneMorph morph;
    unsigned patchGeneration=0;
    double morphUiDue=0;
    bool historyPending = false, restoringRevision = false;
    std::unique_ptr<ChainEditorView>       chainEditorView;
    std::unique_ptr<UnifiedFootswitchDock> footswitchDock;

    std::unique_ptr<juce::FileChooser> activeFileChooser;
    juce::File lastNamDir;
    juce::File lastIrDir;
    bool       restoringSession { false };
    juce::Array<juce::File> namFolderFiles;
    juce::Array<juce::File> irFolderFiles;

    std::array<double, 4> tapTimesMs {};
    int    tapCount     { 0 };
    double beatAnchorMs { 0.0 };
    int    lastNonDualSubdivId { 3 }; // Default Dotted 1/8 when returning from Dual Worship

    // Lightweight animation states (strictly updated at 25 Hz, repaint only when dirty!)
    int   animFrameCounter { 0 };
    int   lastTubeFrame    { 1 };
    int   lastCabFrame     { 0 };
    float learnPulsePhase  { 0.0f };
    int   midiStatusHoldTicks { 0 };

    // Top Command HUD Bar controls
    class CorpsBrandButton final : public juce::Button
    {
    public:
        explicit CorpsBrandButton(const PixelArtAssets& artAssets)
            : juce::Button("RigDosLanternaBrand"), assets(artAssets)
        {
            setWantsKeyboardFocus(false);
            setMouseCursor(juce::MouseCursor::PointingHandCursor);
            setTooltip(juce::String::fromUTF8(
                "Tropa & Visual \xE2\x80\x94 Clique para escolher entre as 9 Tropas dos Lanternas e o \xC3\x8D" "cone (Lanterna ou Anel)"));
        }

        void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override
        {
            const auto bounds = getLocalBounds().toFloat().reduced(1.0f);
            if (shouldDrawButtonAsHighlighted || shouldDrawButtonAsDown)
            {
                g.setColour(LanternUI::deepTint.withAlpha(shouldDrawButtonAsDown ? 0.92f : 0.72f));
                g.fillRoundedRectangle(bounds, 7.0f);
                g.setColour(LanternUI::hover.withAlpha(0.70f));
                g.drawRoundedRectangle(bounds, 7.0f, 1.0f);
            }

            const auto iconBox = juce::Rectangle<float>(4.0f, (bounds.getHeight() - 36.0f) * 0.5f + 1.0f, 36.0f, 36.0f);
            g.setColour(juce::Colour(0xFF101317).withAlpha(0.78f));
            g.fillRoundedRectangle(iconBox, 7.0f);
            g.setColour((shouldDrawButtonAsHighlighted ? LanternUI::hover : LanternUI::mint)
                            .withAlpha(shouldDrawButtonAsHighlighted ? 0.88f : 0.42f));
            g.drawRoundedRectangle(iconBox, 7.0f, 1.0f);

            const auto& iconImg = CorpsThemeManager::instance().getActiveHeaderIcon36();
            if (iconImg.isValid())
            {
                juce::Graphics::ScopedSaveState ss(g);
                g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
                g.drawImageWithin(iconImg,
                                  juce::roundToInt(iconBox.getX() + 2.0f),
                                  juce::roundToInt(iconBox.getY() + 2.0f),
                                  32, 32,
                                  juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize,
                                  false);
            }
            else
            {
                LanternUI::mark(g, iconBox);
            }

            auto textArea = getLocalBounds().withTrimmedLeft(46).withTrimmedRight(4);
            const bool compact = textArea.getWidth() < 154;
            g.setFont(assets.makeFont(compact ? 16.5f : 18.2f, true));
            g.setColour(shouldDrawButtonAsHighlighted ? LanternUI::hover : LanternUI::mint);
            g.drawFittedText("Rig Dos Lanterna",
                             textArea.withTrimmedRight(14),
                             juce::Justification::centredLeft,
                             1,
                             0.82f);

            const float cx = static_cast<float>(getWidth() - 10);
            const float cy = bounds.getCentreY() + 1.0f;
            juce::Path chev;
            chev.startNewSubPath(cx - 3.5f, cy - 2.0f);
            chev.lineTo(cx, cy + 2.0f);
            chev.lineTo(cx + 3.5f, cy - 2.0f);
            g.setColour(shouldDrawButtonAsHighlighted ? LanternUI::hover : PixelPalette::textMuted);
            g.strokePath(chev, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

    private:
        const PixelArtAssets& assets;
    };

    CorpsBrandButton   corpsBrandButton { pixelAssets };
    juce::Label        titleLabel;
    juce::TextButton   viewAllInOneButton   { "BOARD" };
    juce::TextButton   viewChainButton      { "CHAIN" };
    juce::Label        driverBadgeLabel;
    juce::TextButton   globalTrimButton{"TRIM 0.0 dB"};
    juce::TextButton   tunerButton      { "TUNER" };
    juce::ToggleButton tunerMuteButton  { "MUTE" };
    juce::ComboBox     tunerRefA4Box;
    TunerDisplayWidget tunerDisplay     { pixelAssets };
    juce::TextButton   tapTempoButton   { "TAP" };
    BeatLedWidget      beatLed;
    juce::Label        bpmTopLabel;
    MeterWidget        inputMeter       { false };
    juce::TextButton   clipLedButton    { "CLIP!" };
    MeterWidget        outputMeter      { true };
    juce::Label        limiterLedLabel;
    juce::TextButton   cpuTelemetryButton  { "CPU 0.0%" };
    juce::Label        latencyLabel;
    juce::TextButton   textSizeButton      { "A" };
    juce::TextButton   audioSettingsButton { "Audio" };

    // Pokémon RPG Bank / Patch / Library & MIDI / Phone Remote Sub-Bar
    juce::ComboBox     bankBox;
    juce::TextButton   presetPrevButton     { "<" };
    juce::ComboBox     presetBox;
    juce::TextButton   presetNextButton     { ">" };
    juce::Label        presetPcBadge;
    juce::TextButton   presetSaveButton     { "SAVE" };
    juce::TextButton   presetSaveAsButton   { "AS.." };
    juce::TextButton   presetRevertButton   { "REV" };
    juce::TextButton   libraryManagerButton { "LIB" };
    juce::TextButton   presetDelButton      { "DEL" };
    juce::TextButton   padHudButton     { "PAD: OFF" };
    juce::TextButton   studioDeckButton { "CLICK" };
    juce::TextButton   outProfileButton { "PHONES" };
    juce::TextButton   globalEqButton   { "EQ" };
    juce::TextButton   midiLearnButton  { "MIDI LEARN" };
    juce::TextButton   midiMapButton    { "MIDI MAP" };
    juce::TextButton   phoneRemoteButton{ "PHONE" };
    void toggleInfiniteFreeze();
    juce::TextButton   stageMenuButton  { "MIDI" };
    juce::TextButton   patchEditButton { "EDIT A" }, captureButton { "NAM/IR" }, matchButton { "MATCH" };
    juce::TextButton   morphButton { "MORPH" }, ambientButton { "AMBIENT" };
    juce::TextButton   callModeButton   { "CALL" };
    juce::Label        hudStatusLabel;

    // Dedicated Horizontal 8-Scene Gapless Bar (F1..F8)
    juce::Label                                                       sceneBarLabel;
    std::array<std::unique_ptr<SceneSlotButton>, SceneSnapshot::kNumScenes> sceneButtons;

    // Boss-Style COMBO / CTRL DECK Bar ([Q] [W] [E] [R] + Studio Mini Pills + Assign Matrix + Solo Boost)
    juce::Label        ctrlDeckLabel;
    std::array<std::unique_ptr<CtrlMacroButton>, AssignManager::kNumCtrlMacros> ctrlButtons;
    juce::TextButton   metroMiniPill    { "CLICK" };
    juce::TextButton   assignMatrixButton { "ASSIGN MATRIX" };
    juce::TextButton   soloBoostBadge     { "SOLO +0.0 DB" };

    std::unique_ptr<juce::DocumentWindow> studioDeckWindow;
    juce::TextButton setlistButton { "SETLIST" };
    std::unique_ptr<SetlistWindow> setlistWindow;
    std::unique_ptr<LevelMatchWindow> levelMatchWindow;

    // Section 1: Input & Smart Noise Gate
    juce::TextButton   ch1Button { "IN 1" };
    juce::TextButton   ch2Button { "IN 2" };
    juce::ToggleButton hpf80Button { "80HZ" };
    juce::ToggleButton gateEnableButton { "GATE" };
    juce::Slider       inputGainSlider, gateThreshSlider, gateHoldSlider, gateReleaseSlider;
    juce::Label        inputGainLabel,  gateThreshLabel,  gateHoldLabel,  gateReleaseLabel;
    GateGrMeter        gateGrMeter;
    juce::Label        gateGrLabel;

    // Section 1C: Parallel Compressor (4-Topology Electric Sky Blue)
    juce::ToggleButton compEnableButton { "ON" };
    juce::ComboBox     compTypeBox;
    juce::ToggleButton compAutoRelButton { "AUTO" };
    juce::Slider       compSustainSlider, compAttackSlider, compReleaseSlider, compToneSlider, compBlendSlider, compLevelSlider;
    juce::Label        compSustainLabel,  compAttackLabel,  compReleaseLabel,  compToneLabel,  compBlendLabel,  compLevelLabel;
    PixelGrBar         compGrBar { 20.0f, PixelPalette::compSkyBlue };
    juce::Label        compGrLabel;

    // Section 2A: POG
    juce::ToggleButton pogEnableButton    { "ON" };
    juce::TextButton   pogSwellModeButton { "WET" };
    juce::Slider       pogDrySlider, pogSub2Slider, pogSubSlider, pogUp1Slider, pogUp2Slider;
    juce::Label        pogDryLabel,  pogSub2Label, pogSubLabel,  pogUp1Label,  pogUp2Label;
    juce::Slider       pogToneSlider, pogDetuneSlider, pogAttackSlider;
    juce::Label        pogToneLabel,  pogDetuneLabel, pogAttackLabel;

    // Section 2B: Whammy
    juce::ToggleButton whammyEnableButton    { "ON" };
    juce::ComboBox     whammyModeBox;
    juce::Slider       whammyTreadleSlider;
    juce::Label        whammyTreadleLabel;
    juce::Label        whammySemitoneLabel;
    juce::Slider       whammyMixSlider;
    juce::Label        whammyMixLabel;
    juce::TextButton   whammyMidiLearnButton { "LEARN" };
    juce::Label        whammyMidiCcBadge;
    juce::TextButton   whammyMidiClearButton { "CLR" };

    // Section 2C: Wah / Auto-Wah Envelope Filter (Funk Sonic Wave — Electric Lime & Magenta)
    juce::ToggleButton wahEnableButton { "ON" };
    juce::TextButton   wahModeButton   { "AUTO" };
    juce::ComboBox     wahVoiceBox;
    juce::TextButton   wahAuxButton    { "UP" }; // UP/DOWN in Auto-Wah, A-ENG in Manual Wah
    WahSweepBar        wahSweepBar;
    juce::Slider       wahPosSlider, wahSensSlider, wahResSlider, wahRangeSlider, wahMixSlider;
    juce::Label        wahPosLabel,  wahSensLabel,  wahResLabel,  wahRangeLabel,  wahMixLabel;

    // Section 3: Drives (TS8 + BB Preamp + Order Swap)
    juce::TextButton   driveSwapButton { "SWAP: TS8 > BB" };
    juce::ToggleButton ts8EnableButton { "ON" };
    juce::Slider       ts8DriveSlider, ts8ToneSlider, ts8LevelSlider;
    juce::Label        ts8DriveLabel,  ts8ToneLabel,  ts8LevelLabel;

    juce::ToggleButton bbEnableButton { "ON" };
    juce::Slider       bbGainSlider, bbVolSlider, bbBassSlider, bbTrebleSlider;
    juce::Label        bbGainLabel,  bbVolLabel,  bbBassLabel,  bbTrebleLabel;

    // Section 4: Amp Command Deck
    juce::ToggleButton ampEnableButton   { "ON" };
    juce::TextButton   ampFaceplateBtn   { "FACE" };
    juce::TextButton   ampTabNam      { "NAM" };
    juce::TextButton   ampTabAc30     { "AC30" };
    juce::TextButton   ampTabFender   { "FEND" };
    juce::TextButton   ampTabMarshall { "MARSH" };
    juce::TextButton   ampTabFusion   { "FUSN" };
    juce::ComboBox     namFileBox;
    juce::TextButton   namBrowseButton  { "LOAD" };
    juce::TextButton   namRefreshButton { "REF" };
    juce::Label        namStatusLabel;
    juce::Label        namSrBadgeLabel;
    juce::TextButton odEdit[2];
    void syncOdCards();
    juce::ToggleButton namEqButton   { "EQ" };
    juce::TextButton namSetupButton { "SETUP" };
    juce::Slider       namInSlider, namOutSlider, namBassSlider, namMidSlider, namTrebleSlider;
    juce::Label        namInLabel,  namOutLabel,  namBassLabel,  namMidLabel,  namTrebleLabel;
    juce::ToggleButton ampBrightButton { "BRIGHT" };
    juce::TextButton   ampFusionVoiceButton { "ROCK" };
    juce::ToggleButton ampFusionPabButton   { "PAB" };
    juce::Slider       ampGainSlider, ampBassSlider, ampMidSlider, ampTrebleSlider, ampCutPresSlider, ampMasterSlider;
    juce::Label        ampGainLabel,  ampBassLabel,  ampMidLabel,  ampTrebleLabel,  ampCutPresLabel,  ampMasterLabel;

    // Section 5: Cab A
    juce::TextButton   cabBypassButton  { "CAB ON" };
    juce::ComboBox     cabIrBox;
    juce::TextButton   cabBrowseButton  { "LOAD IR" };
    juce::TextButton   cabRefreshButton { "REF" };
    juce::TextButton   cabBuiltInButton { "2X12" };
    juce::Label        cabStatusLabel;
    juce::Slider       cabLowCutSlider, cabHighCutSlider, cabLevelSlider;
    juce::Label        cabLowCutLabel,  cabHighCutLabel,  cabLevelLabel;

    // Section 6A-0: Stereo Modulation (Neon Magenta)
    juce::ToggleButton modEnableButton { "ON" };
    juce::ComboBox     modModeBox;
    GlobalBpmCheckBox  modSyncButton;
    juce::ComboBox     modSubdivBox;
    juce::Slider       modRateSlider, modDepthSlider, modToneSlider, modMixSlider;
    juce::Label        modRateLabel,  modDepthLabel,  modToneLabel,  modMixLabel;

    // Section 6A: Worship Stereo Delay
    juce::ToggleButton delayEnableButton { "ON" };
    juce::ToggleButton delayTrailsButton { "TRAILS" };
    juce::ComboBox     delayModeBox;
    GlobalBpmCheckBox  delaySyncButton;
    juce::ComboBox     delaySubdivBox;
    juce::ComboBox     delaySubdivBBox;
    juce::Label        delayDuckLabel;
    juce::Slider       delayDuckSlider;
    juce::Label        delayDuckRelLabel;
    juce::Slider       delayDuckRelSlider;
    PixelGrBar         delayDuckBar { 18.0f, PixelPalette::delayNeon };
    juce::Slider       delayTimeA, delayTimeB, delayFdbkSlider, delayMixSlider, delayModSlider, delayLoCutSlider, delayHiCutSlider;
    juce::Label        delayTimeALabel, delayTimeBLabel,  delayFdbkLabel,  delayMixLabel,  delayModLabel,  delayLoCutLabel,  delayHiCutLabel;

    // Section 6B: Worship Stereo Reverb
    juce::ToggleButton reverbEnableButton { "ON" };
    juce::ToggleButton reverbTrailsButton { "TRAILS" };
    juce::ComboBox     reverbModeBox;
    juce::TextButton   codexButton { "CODEX +" };
    std::shared_ptr<RigState> codexInstance;
    HexComparisons hexComparisons;
    std::unique_ptr<ReverbEditor> codexPanel;
    FreezePadButton    reverbFreezeButton     { "FREEZE / PAD" };
    juce::TextButton   reverbFreezeModeButton { "LATCH" };
    juce::Label        reverbDuckLabel;
    juce::Slider       reverbDuckSlider;
    juce::Label        reverbDuckRelLabel;
    juce::Slider       reverbDuckRelSlider;
    PixelGrBar         reverbDuckBar { 18.0f, PixelPalette::reverbStar };
    juce::Slider       reverbPreSlider, reverbDecaySlider, reverbToneSlider, reverbModSlider, reverbShimSlider, reverbMixSlider;
    juce::Label        reverbPreLabel,  reverbDecayLabel,  reverbToneLabel,  reverbModLabel,  reverbShimLabel,  reverbMixLabel;

    // Section 7: Output & Safety
    juce::Slider       masterVolSlider;
    juce::Label        masterVolLabel;
    juce::Label        limiterStatusLabel;
    juce::Label        sanitizerStatusLabel;

    // Global MIDI Learn Overlay
    std::vector<MidiLearnRegion>      midiLearnRegions;
    std::unique_ptr<MidiLearnOverlay> midiLearnOverlay;

    // Layout rects
    juce::Rectangle<int> topBarBounds;
    juce::Rectangle<int> subBarBounds;
    juce::Rectangle<int> sceneBarBounds;
    juce::Rectangle<int> ctrlBarBounds;
    juce::Rectangle<int> dockAreaBounds;
    juce::Rectangle<int> boardAreaBounds;
    juce::Rectangle<int> inputCardBounds;
    juce::Rectangle<int> compCardBounds;
    juce::Rectangle<int> pogCardBounds;
    juce::Rectangle<int> whammyCardBounds;
    juce::Rectangle<int> wahCardBounds;
    juce::Rectangle<int> ts8CardBounds;
    juce::Rectangle<int> bbCardBounds;
    juce::Rectangle<int> ampCardBounds;
    juce::Rectangle<int> cabCardBounds;
    juce::Rectangle<int> modCardBounds;
    juce::Rectangle<int> delayCardBounds;
    juce::Rectangle<int> reverbCardBounds;
    juce::Rectangle<int> outputCardBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};

} // namespace worship
