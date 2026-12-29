#pragma once

#include <JuceHeader.h>
#include "UI/TextInputFocus.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>
#include "Audio/AudioEngine.h"
#include "Audio/RigState.h"
#include "Audio/BlockSettings.h"
#include "Audio/SignalChainGraph.h"
#include "UI/AmpFaceplateComponent.h"
#include "UI/GlobalBpmCheckBox.h"
#include "UI/PixelArtAssets.h"
#include "UI/CorpsThemeManager.h"
#include "UI/RealisticAmpHeadView.h"
#include "UI/ChainEqView.h"

namespace worship
{

/**
 * LanternRig Visual Node-Based Pedalboard Signal Chain Canvas (CHAIN View).
 *
 * - Top ~46%: Clean, spacious dark-emerald-slate (#0B1A18) visual pedalboard canvas
 *   with circular Input/Output Jacks, smooth cubicTo S-curve parallel cables,
 *   color-coded stylized miniature hardware pedals/amps/cabs with LIVE rotating knobs,
 *   glowing LEDs, clickable footswitches, hover (+) cable insertion, hover (⑂ / ×)
 *   parallel split & remove icons, full Drag-and-Drop (series & DROP FOR PARALLEL),
 *   and clickable Merge Junctions for per-split Parallel Mixer editing!
 * - Bottom ~54%: Large 1-meter readable Inspector Panel (Interactive Amp Faceplate
 *   for Amp 1 / Amp 2, Parallel Mixer for Merge Junctions, or large pedal controls
 *   for every block including Mod 2 / Phaser / Delay 2 / Reverb 2).
 */
class ChainEditorView final : public juce::Component
{
public:
    struct SceneDockItem
    {
        juce::String name;
        bool         active { false };
    };

    std::function<void()>               onRigEdited;
    std::function<bool(ChainNodeType)> isLocked;
    std::function<void(ChainNodeType)> onToggleLock;
    std::function<void(RigParamId)> onOpenAssign;
    std::function<void(bool,std::shared_ptr<RigState>)> onOpenCodex;
    std::function<void()>               onAssetChanged;
    std::function<void(const juce::String&, bool)> onAssetStatus;
    std::function<void(int)>            onSelectScene;
    std::function<void()>               onTapTempo;
    std::function<void()>               onToggleTuner;
    std::function<void(float)>          onSetBpm;
    std::function<std::vector<SceneDockItem>()> getSceneDockItems;

    ChainEditorView(const PixelArtAssets& artAssets, AudioEngine& engine, RigState& state)
        : assets(artAssets), audioEngine(engine), rigState(state)
    {
        addBlockBtn.setButtonText("+ Add Block");
        addBlockBtn.setWantsKeyboardFocus(false);
        addBlockBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF14532D));
        addBlockBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::ts8Glow);
        addBlockBtn.onClick = [this] { showInsertMenuForSeries(cachedTopology.stageCount); };
        addAndMakeVisible(addBlockBtn);

        // Bottom Center-Stage Sub-Header (Category + Model Name | Model selector | Right LIGADO Pill)
        inspCatLabel.setFont(assets.makeFont(12.5f, true));
        inspCatLabel.setColour(juce::Label::textColourId, juce::Colour(0xFF7D9A90));
        inspCatLabel.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(inspCatLabel);

        inspTitleLabel.setFont(assets.makeFont(16.5f, true));
        inspTitleLabel.setColour(juce::Label::textColourId, PixelPalette::textPrimary);
        inspTitleLabel.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(inspTitleLabel);

        // Item IDs are the stored amp mode plus one.
        ampModelCombo.addItem("AC30", 2);
        ampModelCombo.addItem("FENDER", 3);
        ampModelCombo.addItem("MARSHALL", 4);
        ampModelCombo.addItem("FUSION", 5);
        ampModelCombo.addItem("NAM", 1);
        ampModelCombo.setColour(juce::ComboBox::outlineColourId, PixelPalette::emeraldMint);
        ampModelCombo.onChange = [this]
        {
            if (selectionKind != SelectionKind::Node || !isAmpNode(selectedNode)) return;
            const int mode = ampModelCombo.getSelectedId() - 1;
            if (mode < 0) return;
            auto& target = selectedNode == ChainNodeType::AmpB ? rigState.ampBMode : rigState.ampMode;
            target.store(mode, std::memory_order_relaxed);
            syncInspectorHeader();
            if (realisticAmpView != nullptr) realisticAmpView->syncFromState();
            notifyEdited();
            repaint();
        };
        addChildComponent(ampModelCombo);

        inspBypassBtn.setWantsKeyboardFocus(false);
        inspBypassBtn.onClick = [this]
        {
            if (selectionKind == SelectionKind::Node)
            {
                toggleNodeBypass(selectedNode);
                syncInspectorHeader();
                notifyEdited();
                repaint();
            }
        };
        addAndMakeVisible(inspBypassBtn);

        inspSplitBtn.setButtonText("Split");
        inspSplitBtn.setWantsKeyboardFocus(false);
        inspSplitBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF132621));
        inspSplitBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::inputCyan);
        inspSplitBtn.onClick = [this]
        {
            if (selectionKind == SelectionKind::Node)
            {
                int s = -1, l = -1;
                bool isBot = false;
                if (cachedTopology.findNode(selectedNode, s, isBot, l))
                    showInsertMenuForParallel(s, true);
            }
        };
        addAndMakeVisible(inspSplitBtn);

        inspRemoveBtn.setButtonText("Remove");
        inspRemoveBtn.setWantsKeyboardFocus(false);
        inspRemoveBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF2D1419));
        inspRemoveBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFFCA5A5));
        inspRemoveBtn.onClick = [this]
        {
            if (selectionKind == SelectionKind::Node)
            {
                auto topo = cachedTopology;
                // Removing an amp must not silently remove a separately added cab.
                if (topo.removeNode(selectedNode))
                {
                    if (selectedNode == ChainNodeType::AmpB)
                        rigState.ampBEnabled.store(false, std::memory_order_relaxed);
                    publishAndRefresh(topo);
                }
            }
        };
        addAndMakeVisible(inspRemoveBtn);
        inspLockBtn.setWantsKeyboardFocus(false);
        inspLockBtn.setTooltip("Keep this block when switching patches and scenes");
        inspLockBtn.onClick = [this] { toggleLock(selectedNode); };
        addAndMakeVisible(inspLockBtn);

        // Cabinet IR Selector Bar (shown inside Cab Hero Enclosure when CabA / CabB is selected)
        auto setupCabBtn = [this](juce::TextButton& b, const juce::String& txt, juce::Colour bg, juce::Colour fg, std::function<void()> cb)
        {
            b.setButtonText(txt);
            b.setWantsKeyboardFocus(false);
            b.setColour(juce::TextButton::buttonColourId, bg);
            b.setColour(juce::TextButton::textColourOffId, fg);
            b.onClick = std::move(cb);
            addChildComponent(b);
        };

        cabIrCombo.setWantsKeyboardFocus(false);
        cabIrCombo.setTextWhenNoChoicesAvailable("No .wav IRs in IRs/ folder");
        cabIrCombo.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF14110E));
        cabIrCombo.setColour(juce::ComboBox::outlineColourId, PixelPalette::cabCopper.withAlpha(0.75f));
        cabIrCombo.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
        cabIrCombo.setColour(juce::ComboBox::arrowColourId, PixelPalette::emeraldMint);
        cabIrCombo.onChange = [this]
        {
            const int id = cabIrCombo.getSelectedId();
            if (id <= 0) return;
            if (id == 1)
            {
                if (cabEditingSlotB)
                {
                    rigState.cabUseCustomIrB.store(false, std::memory_order_relaxed);
                    audioEngine.getCabSection().clearIrB();
                }
                else
                {
                    rigState.cabUseCustomIr.store(false, std::memory_order_relaxed);
                    audioEngine.getCabSection().selectBuiltInCab();
                }
            }
            else
            {
                const int idx = id - 2;
                if (idx >= 0 && idx < static_cast<int>(scannedIrFiles.size()))
                {
                    const auto& f = scannedIrFiles[static_cast<size_t>(idx)];
                    if (cabEditingSlotB)
                    {
                        rigState.cabUseCustomIrB.store(true, std::memory_order_relaxed);
                        audioEngine.getCabSection().loadIrFileB(f);
                    }
                    else
                    {
                        rigState.cabUseCustomIr.store(true, std::memory_order_relaxed);
                        audioEngine.getCabSection().loadIrFile(f);
                    }
                }
            }
            syncInspectorHeader();
            notifyEdited();
            if (onAssetChanged) onAssetChanged();
            repaint();
        };
        addChildComponent(cabIrCombo);

        setupCabBtn(cabLoadBtn, "Load .wav", juce::Colour(0xFF9A4618), PixelPalette::textPrimary, [this]
        {
            cabFileChooser = std::make_unique<juce::FileChooser>(
                cabEditingSlotB ? "Select Cabinet IR B (.wav)" : "Select Cabinet IR A (.wav)",
                AudioEngine::getIrsDirectory(), "*.wav");
            cabFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this, targetB = cabEditingSlotB](const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (!f.existsAsFile()) return;
                    const auto imported = AssetLibrary::importAssetToLibrary(f, AssetType::IR);
                    if (!imported.success || !imported.managedFile.existsAsFile())
                    {
                        if (onAssetStatus) onAssetStatus(imported.statusMessage, true);
                        return;
                    }
                    if (targetB)
                    {
                        rigState.cabUseCustomIrB.store(true, std::memory_order_relaxed);
                        audioEngine.getCabSection().loadIrFileB(imported.managedFile);
                    }
                    else
                    {
                        rigState.cabUseCustomIr.store(true, std::memory_order_relaxed);
                        audioEngine.getCabSection().loadIrFile(imported.managedFile);
                    }
                    refreshCabIrList();
                    syncInspectorHeader();
                    notifyEdited();
                    if (onAssetChanged) onAssetChanged();
                    if (onAssetStatus)  onAssetStatus(imported.statusMessage, false);
                    repaint();
                });
        });

        setupCabBtn(cabRefreshBtn, "Ref", juce::Colour(0xFF1A2521), PixelPalette::emeraldMint, [this]
        {
            refreshCabIrList();
        });

        setupCabBtn(cabBuiltInBtn, "2x12", juce::Colour(0xFF1F2740), PixelPalette::textGold, [this]
        {
            if (cabEditingSlotB)
            {
                rigState.cabUseCustomIrB.store(false, std::memory_order_relaxed);
                audioEngine.getCabSection().clearIrB();
            }
            else
            {
                rigState.cabUseCustomIr.store(false, std::memory_order_relaxed);
                audioEngine.getCabSection().selectBuiltInCab();
            }
            refreshCabIrList();
            syncInspectorHeader();
            notifyEdited();
            if (onAssetChanged) onAssetChanged();
            repaint();
        });

        // Realistic Studio Hardware Amp Head Centerpiece (serves both Amp A & Amp B!)
        realisticAmpView = std::make_unique<RealisticAmpHeadView>(assets, audioEngine, rigState, AmpSlotId::AmpA);
        realisticAmpView->onOpenAssign = [this](RigParamId id) { if (onOpenAssign) onOpenAssign(id); };
        realisticAmpView->onStateEdited  = [this] { notifyEdited(); syncInspectorHeader(); repaint(canvasBounds); };
        realisticAmpView->onAssetChanged = [this] { if (onAssetChanged) onAssetChanged(); };
        realisticAmpView->onAssetStatus  = [this](const juce::String& msg, bool isWarn) { if (onAssetStatus) onAssetStatus(msg, isWarn); };
        addChildComponent(*realisticAmpView);
        eqView = std::make_unique<ChainEqView>(audioEngine.getChainEq(),rigState.chainEq,
            [this]{ notifyEdited(); syncInspectorHeader(); repaint(canvasBounds); });
        addChildComponent(*eqView);

        refreshFromGraph();
    }

    ~ChainEditorView() override { audioEngine.getCabSection().previewAlignment(0); }

    void showOd(int index)
    {
        selectedNode = index == 0 ? ChainNodeType::Bb : ChainNodeType::Ts8;
        selectionKind = SelectionKind::Node;
        refreshFromGraph();
    }

    void refreshFromGraph()
    {
        cachedTopology = audioEngine.getSignalChainGraph().getCurrentTopology();

        if (selectionKind == SelectionKind::Node && !cachedTopology.contains(selectedNode))
        {
            if (cachedTopology.contains(ChainNodeType::AmpA))
                selectedNode = ChainNodeType::AmpA;
            else if (cachedTopology.stageCount > 0 && cachedTopology.stages[0].topCount > 0)
                selectedNode = cachedTopology.stages[0].topNodes[0];
        }
        if (selectionKind == SelectionKind::Merge
            && (selectedMergeStage < 0 || selectedMergeStage >= cachedTopology.stageCount
                || !cachedTopology.stages[static_cast<size_t>(selectedMergeStage)].isParallel))
        {
            selectionKind = SelectionKind::Node;
        }

        layoutChainGeometry();
        rebuildInspectorControls();
        repaint();
    }

    void refreshAssetLists()
    {
        refreshCabIrList();
        if (realisticAmpView != nullptr)
            realisticAmpView->refreshAssetList();
    }

    void syncInspectorValues()
    {
        if (selectionKind == SelectionKind::Node &&
            (selectedNode == ChainNodeType::Reverb || selectedNode == ChainNodeType::Reverb2
             || selectedNode == ChainNodeType::Delay || selectedNode == ChainNodeType::Delay2
             || selectedNode == ChainNodeType::Mod || selectedNode == ChainNodeType::Mod2
             || selectedNode == ChainNodeType::Pog))
            rebuildInspectorControls();
        if (realisticAmpView != nullptr && realisticAmpView->isVisible())
            realisticAmpView->syncFromState();
        syncInspectorHeader();
        repaint();
    }

    bool copySelectedBlock()
    {
        if (selectionKind != SelectionKind::Node || !cachedTopology.contains(selectedNode))
            return false;
        const auto node = selectedNode;
        const auto type = cachedTopology.kind(node);
        const auto family = blockSettings::family(type);
        if (family.isEmpty())
            return false;

        auto current = isExtra(node)
            ? blockSettings::capture(*rigState.instances[extraIndex(node)], type)
            : blockSettings::capture(rigState, node, fxSelection());
        if (!captureAsset(node, current))
            return false;

        blockClipboard = current;
        if (onAssetStatus)
            onAssetStatus("Copied " + family + " settings (Ctrl+C)", false);
        return true;
    }

    bool pasteSelectedBlock()
    {
        if (selectionKind != SelectionKind::Node || !cachedTopology.contains(selectedNode))
            return false;
        const auto node = selectedNode;
        const auto type = cachedTopology.kind(node);
        const auto family = blockSettings::family(type);
        if (family.isEmpty())
            return false;

        if (!blockClipboard.isObject())
        {
            if (onAssetStatus)
                onAssetStatus("Block clipboard is empty", true);
            return false;
        }

        const auto srcFamily = blockClipboard.getProperty("family", "").toString();
        if (srcFamily != family)
        {
            if (onAssetStatus)
                onAssetStatus("Cannot paste " + srcFamily + " settings into " + family, true);
            return false;
        }

        if (!applyBlock(node, blockClipboard))
            return false;

        rebuildInspectorControls();
        notifyEdited();
        if (onAssetChanged) onAssetChanged();
        if (onAssetStatus)
            onAssetStatus("Pasted " + family + " settings (Ctrl+V)", false);
        repaint();
        return true;
    }

    void updateLiveTelemetry(uint32_t frameCounter)
    {
        if (!isVisible())
            return;
        if ((frameCounter % 5u) == 0u && selectionKind == SelectionKind::Node
            && (isCabNode(selectedNode) || selectedNode == ChainNodeType::Bb || selectedNode == ChainNodeType::Ts8))
            syncInspectorHeader();
        if (selectionKind == SelectionKind::Node && inspectorReference != rigState.namReferenceActive.load()
            && (isCabNode(selectedNode) || selectedNode == ChainNodeType::Gate))
            rebuildInspectorControls();
        // Live telemetry for realistic amp head & curved chain canvas (UnifiedFootswitchDock owns the bottom tuner!)
        if (realisticAmpView != nullptr && realisticAmpView->isVisible())
            realisticAmpView->updateLiveTelemetry(frameCounter);

        if (selectionKind == SelectionKind::Node && selectedNode == ChainNodeType::Comp && (frameCounter % 2u) == 0u)
        {
            const int t = std::clamp(rigState.compType.load(std::memory_order_relaxed), 0, 3);
            static const char* kCompNames[4] = { "DYNA / OTA", "OPTICAL", "1176 FET", "VCA STUDIO" };
            const float gr = rigState.compReductionDb.load(std::memory_order_relaxed);
            inspTitleLabel.setText(juce::String(kCompNames[t]) + "  |  COMP GR: " + juce::String(gr, 1) + " dB",
                                   juce::dontSendNotification);
        }

        if ((frameCounter % 4u) == 0u)
            repaint(canvasBounds);
    }

    void resized() override
    {
        auto b = getLocalBounds();

        // ZONE 1 (~37%): Top Free Curved Visual Signal Chain (spacious & breathable!)
        const int canvasH = std::clamp(static_cast<int>(b.getHeight() * 0.37f), 190, 268);
        canvasBounds = b.removeFromTop(canvasH);

        auto bar = canvasBounds.reduced(10, 5).removeFromTop(24);
        addBlockBtn.setBounds(bar.removeFromRight(94));

        // Bottom Footswitch Dock is now unified in MainComponent across BOTH CHAIN & BOARD views!
        dockBounds = {};

        // ZONE 2 (~63%): Center Spotlighted Hero Stage (Sub-Header + Realistic Amp / Pedal / Cab)
        b.removeFromTop(2);
        inspectorBounds = b;

        subHeaderBounds = inspectorBounds.removeFromTop(38);
        auto sh = subHeaderBounds.reduced(14, 5);
        inspCatLabel.setBounds(sh.removeFromLeft(116));

        inspBypassBtn.setBounds(sh.removeFromRight(108));
        sh.removeFromRight(6);
        inspRemoveBtn.setBounds(sh.removeFromRight(72));
        sh.removeFromRight(4);
        inspSplitBtn.setBounds(sh.removeFromRight(56));
        sh.removeFromRight(4);
        inspLockBtn.setBounds(sh.removeFromRight(74));
        sh.removeFromRight(10);

        inspectorHeaderContent = sh;
        layoutInspectorHeader();

        inspectorContentBounds = inspectorBounds;
        if (eqView) eqView->setBounds(inspectorContentBounds);
        if (extraEqView) extraEqView->setBounds(inspectorContentBounds);
        if (realisticAmpView != nullptr)
            realisticAmpView->setBounds(inspectorContentBounds);

        layoutChainGeometry();
        layoutBottomDockGeometry();
        layoutGenericInspectorControls();
    }

    // =========================================================================
    // Painting — Clean Reference-Image Pedalboard Canvas!
    // =========================================================================
    void paint(juce::Graphics& g) override
    {
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff112923),0,0,juce::Colour(0xff101a20),0,float(canvasBounds.getBottom()),false));
        g.fillRoundedRectangle(canvasBounds.toFloat(),12);
        g.setFont(assets.makeFont(14,true));
        g.setColour(LanternUI::mint);
        g.drawText("SIGNAL CHAIN",18,7,126,23,juce::Justification::centredLeft);
        g.setColour(LanternUI::muted);
        g.setFont(assets.makeFont(13,false));
        g.drawText("Select to edit     /     Drag to reorder     /     Right-click to bypass",145,7,470,23,juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xFF1A2D26));
        g.drawHorizontalLine(canvasBounds.getBottom() - 1, static_cast<float>(canvasBounds.getX()), static_cast<float>(canvasBounds.getRight()));

        {
            juce::Graphics::ScopedSaveState clipState(g);
            g.reduceClipRegion(canvasBounds.reduced(4));

            drawCablesAndJacks(g);
            drawAllPedalNodes(g);
            drawHoverAddButtons(g);
            drawDragOverlay(g);
        }

        // ZONE 2: Clean Sub-Header Strip + Dark Radial Spotlight Stage
        g.setColour(juce::Colour(0xFF101916));
        g.fillRect(subHeaderBounds);
        g.setColour(juce::Colour(0xFF1E332B));
        g.drawHorizontalLine(subHeaderBounds.getBottom() - 1, static_cast<float>(subHeaderBounds.getX()), static_cast<float>(subHeaderBounds.getRight()));

        if (realisticAmpView == nullptr || !realisticAmpView->isVisible())
        {
            auto st = inspectorContentBounds.toFloat();
            juce::ColourGradient spot(juce::Colour(0xFF15241F), st.getCentreX(), st.getCentreY(),
                                      juce::Colour(0xFF0A100E), st.getCentreX(), st.getY(), true);
            g.setGradientFill(spot);
            g.fillRect(st);
            drawHeroPedalOrCabEnclosure(g);
        }

        // ZONE 3: Bottom Footswitch Dock (CENAS A..H + TAP + Inline AFINADOR)
        drawBottomFootswitchDock(g);
    }

    // =========================================================================
    // Mouse Interaction: Click / Footswitch / Right-Click / Hover (+) / Drag-Drop
    // =========================================================================
    void mouseMove(const juce::MouseEvent& e) override
    {
        const auto pt = e.getPosition();
        ChainNodeType newHoverNode = ChainNodeType::None;
        int newHoverWire = -1;
        int newHoverMerge = -1;

        for (const auto& nb : nodeBoxes)
        {
            if (nb.hitBounds.contains(pt))
            {
                newHoverNode = nb.node;
                break;
            }
        }
        if (newHoverNode == ChainNodeType::None)
        {
            for (size_t i = 0; i < mergeDots.size(); ++i)
            {
                if (mergeDots[i].bounds.expanded(5).contains(pt))
                {
                    newHoverMerge = mergeDots[i].stageIdx;
                    break;
                }
            }
        }
        if (newHoverNode == ChainNodeType::None && newHoverMerge < 0)
        {
            for (size_t i = 0; i < wirePlusZones.size(); ++i)
            {
                if (wirePlusZones[i].hitZone.contains(pt))
                {
                    newHoverWire = static_cast<int>(i);
                    break;
                }
            }
        }

        if (newHoverNode != hoveredNode || newHoverWire != hoveredWireIdx || newHoverMerge != hoveredMergeStage)
        {
            hoveredNode       = newHoverNode;
            hoveredWireIdx    = newHoverWire;
            hoveredMergeStage = newHoverMerge;
            repaint(canvasBounds);
        }
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        hoveredNode       = ChainNodeType::None;
        hoveredWireIdx    = -1;
        hoveredMergeStage = -1;
        repaint(canvasBounds);
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (canvasBounds.contains(e.getPosition()) && maxScrollX > 0.0f)
        {
            const float delta = (std::abs(wheel.deltaX) > 0.001f ? wheel.deltaX : wheel.deltaY) * 180.0f;
            scrollOffsetX = std::clamp(scrollOffsetX - delta, 0.0f, maxScrollX);
            layoutChainGeometry();
            repaint(canvasBounds);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const auto pt = e.getPosition();

        // Check Zone 3 Bottom Footswitch Dock (Scenes A..H, TAP Tempo, Inline Tuner)
        if (dockBounds.contains(pt))
        {
            for (int i = 0; i < 8; ++i)
            {
                if (sceneTileBounds[static_cast<size_t>(i)].contains(pt))
                {
                    if (onSelectScene) onSelectScene(i);
                    repaint(dockBounds);
                    return;
                }
            }
            if (tapTileBounds.contains(pt))
            {
                if (e.mods.isPopupMenu())
                {
                    // Right-click on TAP tile: quick BPM preset menu
                    juce::PopupMenu m;
                    for (int bpmOpt : { 68, 72, 74, 80, 96, 104, 118, 124, 128, 140 })
                        m.addItem(bpmOpt, juce::String(bpmOpt) + " BPM");
                    m.showMenuAsync(juce::PopupMenu::Options(), [this](int res)
                    {
                        if (res >= 40 && onSetBpm) { onSetBpm(static_cast<float>(res)); repaint(dockBounds); }
                    });
                }
                else
                {
                    tapPressStartMs = juce::Time::getMillisecondCounter();
                    tapTilePressed  = true;
                    if (onTapTempo) onTapTempo();
                    repaint(dockBounds);
                }
                return;
            }
            if (tunerDockBounds.contains(pt))
            {
                if (onToggleTuner) onToggleTuner();
                repaint(dockBounds);
                return;
            }
            return;
        }

        if (!canvasBounds.contains(pt))
            return;

        // 0. Clickable 3PDT Chrome Footswitch on the Inspector Boutique Pedal enclosure!
        if (selectionKind == SelectionKind::Node && !heroFootswitchBounds.isEmpty()
            && heroFootswitchBounds.contains(pt) && inspBypassBtn.isVisible())
        {
            inspBypassBtn.triggerClick();
            repaint(heroEnclosureBounds);
            return;
        }

        // 1. Check Hover (+) button on any wire
        for (const auto& wz : wirePlusZones)
        {
            if (wz.btnBounds.expanded(3).contains(pt))
            {
                if (wz.isParallelLane)
                    showInsertMenuForParallelLane(wz.stageIdx, wz.bottomLane, wz.insertIdx);
                else
                    showInsertMenuForSeries(wz.stageIdx);
                return;
            }
        }

        // 2. Check Merge Junction dots
        for (const auto& md : mergeDots)
        {
            if (md.bounds.expanded(5).contains(pt))
            {
                selectionKind      = SelectionKind::Merge;
                selectedMergeStage = md.stageIdx;
                rebuildInspectorControls();
                repaint();
                return;
            }
        }

        // 3. Check Pedal / Amp / Cab nodes
        for (const auto& nb : nodeBoxes)
        {
            if (!nb.hitBounds.contains(pt))
                continue;

            if (e.mods.isPopupMenu())
            {
                showBlockMenu(nb.node, e.getScreenPosition());
                return;
            }

            // Floating top-right (×) remove icon
            if (nb.node == hoveredNode && nb.removeBtnBounds.expanded(2).contains(pt))
            {
                if (locked(nb.node)) { toggleLock(nb.node); return; }
                auto topo = cachedTopology;
                if (topo.removeNode(nb.node))
                    publishAndRefresh(topo);
                return;
            }

            // Floating top-left (⑂) split parallel icon
            if (nb.node == hoveredNode && nb.splitBtnBounds.expanded(2).contains(pt))
            {
                showInsertMenuForParallel(nb.stageIdx, true);
                return;
            }

            if (nb.hasFootswitch && nb.footswitchBounds.expanded(3).contains(pt))
            {
                toggleNodeBypass(nb.node);
                selectionKind = SelectionKind::Node;
                selectedNode  = nb.node;
                syncInspectorHeader();
                notifyEdited();
                repaint();
                return;
            }

            // Select node & arm Drag-and-Drop
            selectionKind = SelectionKind::Node;
            selectedNode  = nb.node;
            rebuildInspectorControls();
            dragCandidateNode = nb.node;
            dragStartPt       = pt;
            isDraggingNode    = false;
            repaint();
            return;
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (dragCandidateNode == ChainNodeType::None)
            return;

        const auto pt = e.getPosition();
        if (!isDraggingNode && pt.getDistanceFrom(dragStartPt) > 7)
            isDraggingNode = true;

        if (isDraggingNode)
        {
            dragCurrentPt = pt;
            computeDropTarget(pt);
            repaint(canvasBounds);
        }
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (tapTilePressed)
        {
            const auto heldMs = juce::Time::getMillisecondCounter() - tapPressStartMs;
            tapTilePressed = false;
            if (heldMs >= 480u && onToggleTuner)
                onToggleTuner();
            repaint(dockBounds);
            return;
        }

        if (isDraggingNode && dragCandidateNode != ChainNodeType::None)
        {
            auto topo = cachedTopology;
            bool changed = false;

            if (dropMode == DropMode::Parallel && dropTargetNode != ChainNodeType::None && dropTargetNode != dragCandidateNode)
                changed = topo.moveNodeToParallelWith(dragCandidateNode, dropTargetNode, dropParallelBottom);
            else if (dropMode == DropMode::Series && dropSeriesStageIdx >= 0)
                changed = topo.moveNodeToSeries(dragCandidateNode, dropSeriesStageIdx);

            if (changed)
            {
                syncDriveOrderFlagFromTopology(topo);
                publishAndRefresh(topo);
            }
        }

        dragCandidateNode = ChainNodeType::None;
        isDraggingNode    = false;
        dropMode          = DropMode::None;
        repaint(canvasBounds);
    }

private:
    enum class SelectionKind { Node, Merge };
    enum class DropMode      { None, Series, Parallel };

    struct NodeBox
    {
        ChainNodeType        node { ChainNodeType::None };
        int                  stageIdx { 0 };
        bool                 isBottom { false };
        int                  laneIdx  { 0 };
        juce::Rectangle<int> bodyBounds;
        juce::Rectangle<int> hitBounds;
        juce::Rectangle<int> footswitchBounds;
        juce::Rectangle<int> splitBtnBounds;
        juce::Rectangle<int> removeBtnBounds;
        bool                 hasFootswitch { true };
    };

    struct WirePlusZone
    {
        int                  stageIdx { 0 };
        bool                 isParallelLane { false };
        bool                 bottomLane { false };
        int                  insertIdx { 0 };
        juce::Rectangle<int> btnBounds;
        juce::Rectangle<int> hitZone;
    };

    struct MergeDot
    {
        int                  stageIdx { 0 };
        juce::Point<float>   pos;
        juce::Rectangle<int> bounds;
    };

    struct StageGeom
    {
        float xStart { 0.0f };
        float xEnd   { 0.0f };
        float splitX { 0.0f };
        float mergeX { 0.0f };
    };

    // =========================================================================
    // Helper Queries & Actions
    // =========================================================================
    void notifyEdited()
    {
        if (onRigEdited) onRigEdited();
    }

    std::unique_ptr<juce::ThreadPool> irWorker;
    bool analysingIr = false;

    static int irStage(const ChainTopology& graph)
    {
        for (int i = 0; i < graph.stageCount; ++i)
            if (graph.stages[size_t(i)].cabOrientation() != 0) return i;
        return -1;
    }

    bool irReady() const
    {
        return rigState.cabEnabled.load() && rigState.cabBEnabled.load()
            && rigState.cabUseCustomIr.load() && rigState.cabUseCustomIrB.load()
            && !rigState.cabAutoBypassed.load() && !rigState.cabBAutoBypassed.load();
    }

    static void irMessage(const juce::String& message)
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "IR Align", message);
    }

    void analyseIr()
    {
        if (analysingIr) return;
        auto& cab = audioEngine.getCabSection();
        const auto graph = audioEngine.getSignalChainGraph().getCurrentTopology();
        const int stage = irStage(graph);
        const int pair = cab.pairId();
        if (stage < 0 || !pair || !irReady())
        {
            irMessage("Enable Cab A and Cab B on opposite lanes of one split. Load a custom IR in each. Full Rig captures bypass their cab.");
            return;
        }
        const auto a = cab.getCurrentIrFile(), b = cab.getCurrentIrFileB();
        const auto rate = rigState.sampleRate.load();
        const bool full = cab.isFullIrLengthMode();
        const auto key = juce::JSON::toString(graph.toJsonVar(), true);
        auto safe = juce::Component::SafePointer<ChainEditorView>(this);
        const auto valid = [safe, key, pair, rate]
        {
            return safe && safe->irReady() && safe->rigState.sampleRate.load() == rate
                && safe->audioEngine.getCabSection().pairId() == pair
                && juce::JSON::toString(safe->audioEngine.getSignalChainGraph().getCurrentTopology().toJsonVar(), true) == key;
        };
        if (!irWorker) irWorker = std::make_unique<juce::ThreadPool>(1);
        analysingIr = true;
        irWorker->addJob([safe, a, b, rate, full, valid, pair, stage]
        {
            const auto result = CabSection::analysePair(a, b, rate, full);
            juce::MessageManager::callAsync([safe, valid, result, pair, stage]
            {
                if (!safe) return;
                safe->analysingIr = false;
                if (!valid()) { irMessage("The rig changed. Analyse again."); return; }
                const auto topology = safe->audioEngine.getSignalChainGraph().getCurrentTopology();
                const bool manual = topology.stages[size_t(stage)].merge.phaseInvertBottom;
                const bool flip = result.flipB(manual);
                juce::String info;
                info << "IR correlation  " << juce::String(manual ? -result.original : result.original, 2)
                     << "  ->  " << juce::String(std::abs(result.correlation), 2);
                if (!result.reliable)
                {
                    irMessage(info + "\nWeak or ambiguous match. No changes made.");
                    return;
                }
                if (!flip && result.delayMs == 0.f)
                {
                    irMessage(info + "\nThese IRs are already aligned. No correction needed."
                              + (topology.stages[size_t(stage)].merge.irPair != 0
                                 ? juce::String("\nUse RESET ALIGN to remove the saved correction.") : juce::String()));
                    return;
                }
                info << "\nDelay Cab " << (result.delayMs < 0 ? "A" : "B")
                     << " by " << juce::String(std::abs(result.delayMs), 3) << " ms"
                     << (flip ? "  |  Invert B" : "  |  Keep polarity")
                     << "\nIRs only. Compare in mono before saving the preset.";
                auto* dialog = new juce::AlertWindow("IR Align", info, juce::MessageBoxIconType::NoIcon, safe.getComponent());
                dialog->addButton("Preview", 2);
                dialog->addButton("Apply", 1);
                dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
                auto* preview = dialog->getButton(0);
                preview->setClickingTogglesState(true);
                preview->onClick = [safe, valid, pair, result, flip, preview]
                {
                    if (!safe) return;
                    const bool on = preview->getToggleState() && valid();
                    safe->audioEngine.getCabSection().previewAlignment(on ? pair : 0, result.delayMs, flip);
                    preview->setButtonText(on ? "Original" : "Preview");
                };
                dialog->enterModalState(true, juce::ModalCallbackFunction::create(
                    [safe, valid, stage, pair, result, flip](int choice)
                {
                    if (!safe) return;
                    safe->audioEngine.getCabSection().previewAlignment(0);
                    if (choice != 1) return;
                    if (!valid()) { irMessage("The rig changed. Analyse again."); return; }
                    auto updated = safe->audioEngine.getSignalChainGraph().getCurrentTopology();
                    auto& merge = updated.stages[size_t(stage)].merge;
                    merge.irDelayMs = result.delayMs;
                    merge.irFlipB = flip;
                    merge.irPair = pair;
                    safe->publishAndRefresh(updated);
                }), true);
            });
        });
    }

    void publishAndRefresh(const ChainTopology& newTopo)
    {
        audioEngine.getSignalChainGraph().publishTopology(newTopo);
        refreshFromGraph();
        notifyEdited();
    }

    void syncDriveOrderFlagFromTopology(const ChainTopology& topo) noexcept
    {
        int tsS = -1, tsL = -1, bbS = -1, bbL = -1;
        bool tsB = false, bbB = false;
        if (topo.findNode(ChainNodeType::Ts8, tsS, tsB, tsL) && topo.findNode(ChainNodeType::Bb, bbS, bbB, bbL))
        {
            const bool bbFirst = (bbS < tsS) || (bbS == tsS && bbL < tsL);
            rigState.driveOrderBbFirst.store(bbFirst, std::memory_order_relaxed);
        }
    }

    bool isFullRigCab(ChainNodeType type) const noexcept
    {
        return (type == ChainNodeType::CabA && rigState.cabAutoBypassed.load())
            || (type == ChainNodeType::CabB && rigState.cabBAutoBypassed.load());
    }

    int fxSelection() const noexcept
    {
        if (rigState.octaveEnabled.load()) return 2;
        if (rigState.pogEnabled.load()) return 0;
        if (rigState.whammyEnabled.load() && !cachedTopology.contains(ChainNodeType::Whammy)) return 1;
        return std::clamp(rigState.fxMode.load(), 0, 2);
    }

    void selectFx(int mode, bool enabled) noexcept
    {
        rigState.fxMode.store(mode);
        rigState.pogEnabled.store(enabled && mode == 0);
        if (!cachedTopology.contains(ChainNodeType::Whammy))
            rigState.whammyEnabled.store(enabled && mode == 1);
        rigState.octaveEnabled.store(enabled && mode == 2);
    }

    bool isNodeEngaged(ChainNodeType node) const noexcept
    {
        if (isExtra(node))
        {
            const auto& slot = rigState.instances[extraIndex(node)];
            return slot && slot->instanceOn;
        }
        switch (node)
        {
            case ChainNodeType::Gate:      return rigState.gateEnabled.load(std::memory_order_relaxed);
            case ChainNodeType::Comp:      return rigState.compEnabled.load(std::memory_order_relaxed);
            case ChainNodeType::Pog:       return rigState.pogEnabled.load() || rigState.octaveEnabled.load()
                                              || (rigState.whammyEnabled.load() && !cachedTopology.contains(ChainNodeType::Whammy));
            case ChainNodeType::Whammy:    return rigState.whammyEnabled.load(std::memory_order_relaxed);
            case ChainNodeType::Wah:       return rigState.wahEnabled.load(std::memory_order_relaxed);
            case ChainNodeType::Ts8:       return rigState.ts8Enabled.load(std::memory_order_relaxed);
            case ChainNodeType::Bb:        return rigState.bbEnabled.load(std::memory_order_relaxed);
            case ChainNodeType::AmpA:      return rigState.ampEnabled.load(std::memory_order_relaxed);
            case ChainNodeType::AmpB:      return rigState.ampBEnabled.load(std::memory_order_relaxed);
            case ChainNodeType::CabA: return rigState.cabEnabled.load() && !rigState.cabAutoBypassed.load();
            case ChainNodeType::CabB: return rigState.cabBEnabled.load() && !rigState.cabBAutoBypassed.load();
            case ChainNodeType::SoloBoost: return rigState.soloBoostDb.load(std::memory_order_relaxed) > 0.05f;
            case ChainNodeType::Mod:       return rigState.modEnabled.load(std::memory_order_relaxed);
            case ChainNodeType::Mod2:      return rigState.mod2Enabled.load(std::memory_order_relaxed);
            case ChainNodeType::Delay:     return rigState.delayEnabled.load(std::memory_order_relaxed);
            case ChainNodeType::Delay2:    return rigState.delay2Enabled.load(std::memory_order_relaxed);
            case ChainNodeType::Reverb:    return rigState.reverbEnabled.load(std::memory_order_relaxed);
            case ChainNodeType::Reverb2:   return rigState.reverb2Enabled.load(std::memory_order_relaxed);
            case ChainNodeType::Eq:        return rigState.chainEq.enabled.load();
            default:                       return false;
        }
    }

    void toggleNodeBypass(ChainNodeType node) noexcept
    {
        if (isFullRigCab(node)) return;
        const bool next = !isNodeEngaged(node);
        if (isExtra(node))
        {
            if (auto& slot = rigState.instances[extraIndex(node)]) slot->enableInstance(cachedTopology.kind(node),next);
            return;
        }
        switch (node)
        {
            case ChainNodeType::Gate:      rigState.gateEnabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::Comp:      rigState.compEnabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::Pog:       selectFx(fxSelection(), next); break;
            case ChainNodeType::Whammy:    rigState.whammyEnabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::Wah:       rigState.wahEnabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::Ts8:       rigState.ts8Enabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::Bb:        rigState.bbEnabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::AmpA:      rigState.ampEnabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::AmpB:      rigState.ampBEnabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::CabA:      rigState.cabEnabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::CabB:      rigState.cabBEnabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::SoloBoost: rigState.soloBoostDb.store(next ? 2.5f : 0.0f, std::memory_order_relaxed); break;
            case ChainNodeType::Mod:       rigState.modEnabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::Mod2:      rigState.mod2Enabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::Delay:     rigState.delayEnabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::Delay2:    rigState.delay2Enabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::Reverb:    rigState.reverbEnabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::Reverb2:   rigState.reverb2Enabled.store(next, std::memory_order_relaxed); break;
            case ChainNodeType::Eq:        rigState.chainEq.enabled.store(next); break;
            default: break;
        }
    }

    juce::String getDynamicLabelForNode(ChainNodeType node) const
    {
        if (isExtra(node))
        {
            auto label=cachedTopology.label(node);
            const auto& slot=rigState.instances[extraIndex(node)];
            if (cachedTopology.kind(node)==ChainNodeType::Bb && slot)
                label+=": "+odName(slot->od1Model.load()).toUpperCase();
            return label;
        }
        auto modLabel = [](int modeInt) -> juce::String
        {
            switch (static_cast<ModMode>(std::clamp(modeInt, 0, 4)))
            {
                case ModMode::StereoChorus: return "CHORUS";
                case ModMode::HarmonicTrem: return "H. TREM";
                case ModMode::OpticalTrem:  return "O. TREM";
                case ModMode::MicroPitch:   return "MICRO";
                case ModMode::Phaser:       return "PHASER";
            }
            return "MOD";
        };
        auto ampLabel = [](int modeInt, bool isB) -> juce::String
        {
            static const char* kAmp[5] = { "NAM", "AC30", "FENDER", "PLEXI", "FUSION" };
            const juce::String base = kAmp[std::clamp(modeInt, 0, 4)];
            return isB ? (base + " 2") : base;
        };

        auto odLabel = [](int modelInt) -> juce::String
        {
            return "OD: "+odName(modelInt).toUpperCase();
        };

        switch (node)
        {
            case ChainNodeType::Bb:   return odLabel(rigState.od1Model.load(std::memory_order_relaxed));
            case ChainNodeType::Ts8:  return odLabel(rigState.od2Model.load(std::memory_order_relaxed));
            case ChainNodeType::Mod:  return modLabel(rigState.modMode.load(std::memory_order_relaxed));
            case ChainNodeType::Mod2: return modLabel(rigState.mod2Mode.load(std::memory_order_relaxed));
            case ChainNodeType::AmpA: return ampLabel(rigState.ampMode.load(std::memory_order_relaxed), false);
            case ChainNodeType::AmpB: return ampLabel(rigState.ampBMode.load(std::memory_order_relaxed), true);
            default:                  return ChainTopology::getNodeShortLabel(node);
        }
    }

    juce::Colour getPedalBodyColour(ChainNodeType node) const noexcept
    {
        node = cachedTopology.kind(node);
        auto modCol = [](int modeInt) -> juce::Colour
        {
            switch (static_cast<ModMode>(std::clamp(modeInt, 0, 4)))
            {
                case ModMode::StereoChorus: return juce::Colour(0xFF38A3E8); // Reference Sky Blue
                case ModMode::Phaser:       return juce::Colour(0xFFEE8A2B); // Reference Vivid Orange
                case ModMode::HarmonicTrem: return juce::Colour(0xFF2DD4BF);
                case ModMode::OpticalTrem:  return juce::Colour(0xFFF59E0B);
                case ModMode::MicroPitch:   return juce::Colour(0xFF818CF8);
            }
            return juce::Colour(0xFF38A3E8);
        };

        switch (node)
        {
            case ChainNodeType::Gate:      return juce::Colour(0xFF52C99A); // Reference Mint Teal
            case ChainNodeType::Comp:      return juce::Colour(0xFF38BDF8);
            case ChainNodeType::Pog:       return juce::Colour(0xFF9333EA);
            case ChainNodeType::Whammy:    return juce::Colour(0xFFEF4444);
            case ChainNodeType::Wah:       return juce::Colour(0xFFEC4899);
            case ChainNodeType::Ts8:
                return (rigState.od2Model.load(std::memory_order_relaxed) == static_cast<int>(OdModel::Ts8))
                    ? juce::Colour(0xFF4CC854) : juce::Colour(0xFFEAB308);
            case ChainNodeType::Bb:
                return (rigState.od1Model.load(std::memory_order_relaxed) == static_cast<int>(OdModel::Ts8))
                    ? juce::Colour(0xFF4CC854) : juce::Colour(0xFFEAB308);
            case ChainNodeType::SoloBoost: return juce::Colour(0xFFF59E0B);
            case ChainNodeType::Mod:       return modCol(rigState.modMode.load(std::memory_order_relaxed));
            case ChainNodeType::Mod2:      return modCol(rigState.mod2Mode.load(std::memory_order_relaxed));
            case ChainNodeType::Delay:
            case ChainNodeType::Delay2:    return juce::Colour(0xFF30B8CC); // Reference Delay Cyan
            case ChainNodeType::Reverb:
            case ChainNodeType::Reverb2:   return juce::Colour(0xFFA56AF0); // Reference Reverb Violet
            default:                       return juce::Colour(0xFF334155);
        }
    }

    // Returns 2..5 normalized knob values (0..1) reflecting the block's real live parameters!
    int getLiveKnobValues(ChainNodeType node, float outVals[5]) const noexcept
    {
        auto norm = [](float v, float lo, float hi) noexcept { return std::clamp((v - lo) / std::max(1e-5f, hi - lo), 0.0f, 1.0f); };
        switch (node)
        {
            case ChainNodeType::Gate:
                outVals[0] = norm(rigState.gateThresholdDb.load(), -80.0f, -10.0f);
                outVals[1] = norm(rigState.gateHoldMs.load(), 0.0f, 500.0f);
                outVals[2] = norm(rigState.gateReleaseMs.load(), 10.0f, 1000.0f);
                return 3;
            case ChainNodeType::Comp:
                outVals[0] = rigState.compSustain.load();
                outVals[1] = norm(rigState.compAttackMs.load(), 0.1f, 80.0f);
                outVals[2] = rigState.compBlend.load();
                return 3;
            case ChainNodeType::Pog:
                outVals[0] = rigState.pogDry.load();
                outVals[1] = rigState.pogSubOct.load();
                outVals[2] = rigState.pogOctUp.load();
                outVals[3] = rigState.pogOct2Up.load();
                return 4;
            case ChainNodeType::Whammy:
                outVals[0] = rigState.whammyPosition.load();
                outVals[1] = rigState.whammyMix.load();
                return 2;
            case ChainNodeType::Wah:
                outVals[0] = rigState.wahPosition.load();
                outVals[1] = rigState.wahResonance.load();
                outVals[2] = rigState.wahMix.load();
                return 3;
            case ChainNodeType::Ts8:
                if (rigState.od2Model.load() == static_cast<int>(OdModel::Ts8))
                {
                    outVals[0] = rigState.ts8Drive.load();
                    outVals[1] = rigState.ts8Tone.load();
                    outVals[2] = rigState.ts8Level.load();
                    return 3;
                }
                outVals[0] = rigState.od2BbGain.load();
                outVals[1] = rigState.od2BbVolume.load();
                outVals[2] = norm(rigState.od2BbBassDb.load(), -15.0f, 15.0f);
                outVals[3] = norm(rigState.od2BbTrebleDb.load(), -15.0f, 15.0f);
                return 4;
            case ChainNodeType::Bb:
                if (usesDriveEq(rigState.od1Model.load()))
                {
                    outVals[0] = rigState.bbGain.load();
                    outVals[1] = rigState.bbVolume.load();
                    outVals[2] = norm(rigState.bbBassDb.load(), -15.0f, 15.0f);
                    outVals[3] = norm(rigState.bbTrebleDb.load(), -15.0f, 15.0f);
                    return 4;
                }
                outVals[0] = rigState.od1Ts8Drive.load();
                outVals[1] = rigState.od1Ts8Tone.load();
                outVals[2] = rigState.od1Ts8Level.load();
                return 3;
            case ChainNodeType::SoloBoost:
                outVals[0] = norm(rigState.soloBoostDb.load(), 0.0f, 6.0f);
                outVals[1] = 0.7f;
                return 2;
            case ChainNodeType::AmpA:
                outVals[0] = rigState.ampGain.load();
                outVals[1] = rigState.ampBass.load();
                outVals[2] = rigState.ampMid.load();
                outVals[3] = rigState.ampTreble.load();
                outVals[4] = rigState.ampMaster.load();
                return 5;
            case ChainNodeType::AmpB:
                outVals[0] = rigState.ampBGain.load();
                outVals[1] = rigState.ampBBass.load();
                outVals[2] = rigState.ampBMid.load();
                outVals[3] = rigState.ampBTreble.load();
                outVals[4] = rigState.ampBMaster.load();
                return 5;
            case ChainNodeType::Mod:
                outVals[0] = norm(rigState.modRateHz.load(), 0.15f, 8.0f);
                outVals[1] = rigState.modDepth.load();
                outVals[2] = rigState.modMix.load();
                return 3;
            case ChainNodeType::Mod2:
                outVals[0] = norm(rigState.mod2RateHz.load(), 0.15f, 8.0f);
                outVals[1] = rigState.mod2Depth.load();
                return 2;
            case ChainNodeType::Delay:
                outVals[0] = rigState.delayFeedback.load();
                outVals[1] = rigState.delayMix.load();
                outVals[2] = rigState.delaySpread.load();
                outVals[3] = norm(rigState.delayHighCutHz.load(), 1500.0f, 16000.0f);
                return 4;
            case ChainNodeType::Delay2:
                outVals[0] = rigState.delay2Feedback.load();
                outVals[1] = rigState.delay2Mix.load();
                outVals[2] = rigState.delay2Spread.load();
                outVals[3] = norm(rigState.delay2HighCutHz.load(), 1500.0f, 16000.0f);
                return 4;
            case ChainNodeType::Reverb:
                outVals[0] = rigState.reverbDecay.load();
                outVals[1] = rigState.reverbTone.load();
                outVals[2] = rigState.reverbMix.load();
                return 3;
            case ChainNodeType::Reverb2:
                outVals[0] = rigState.reverb2Decay.load();
                outVals[1] = rigState.reverb2Tone.load();
                outVals[2] = rigState.reverb2Mix.load();
                return 3;
            default:
                return 0;
        }
    }

    // =========================================================================
    // Categorized Add Block Picker (Shows Free Pool Slots!)
    // =========================================================================
    juce::PopupMenu buildAddBlockMenu() const
    {
        juce::PopupMenu m;
        using N = ChainNodeType;
        const auto used = cachedTopology.totalNodeCount();
        m.addSectionHeader(juce::String(used)+" / 16 blocks");
        if (used>=16) { m.addItem(900,"Chain full",false); return m; }
        for (auto n : {N::Gate,N::Comp,N::Pog,N::Wah,N::Bb,N::AmpA,N::CabA,N::SoloBoost,
                       N::Eq,N::Swell,N::Mod,N::Delay,N::Reverb})
        {
            juce::String name = ChainTopology::getNodeFullName(n);
            if (n==N::Bb) name="Overdrive";
            if (n==N::AmpA) name="Amp";
            if (n==N::CabA) name="Cab IR";
            if (n==N::Mod) name="Modulation";
            if (n==N::Delay) name="Stereo Delay";
            if (n==N::Reverb) name="Stereo Reverb";
            m.addItem(int(n),name);
        }
        return m;
    }

    juce::var blockClipboard;

    static juce::File blockFolder(ChainNodeType n)
    {
        return AssetLibrary::getRootDirectory().getChildFile("BlockFavorites").getChildFile(blockSettings::family(n));
    }

    static void blockError()
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
            "Block settings", "Cannot read or save these settings. Check the file and folder permissions.");
    }

    static void saveBlock(juce::File file, const juce::var& data)
    {
        if (file.getParentDirectory().createDirectory().failed()
            || !file.replaceWithText(juce::JSON::toString(data))) blockError();
    }

    void confirmRemoval(juce::File file, bool isDefault)
    {
        auto* dialog = new juce::AlertWindow(isDefault ? "Remove default?" : "Delete favorite?",
            isDefault ? juce::String("Remove the saved default? The current sound stays unchanged.")
                      : file.getFileNameWithoutExtension(),
            juce::MessageBoxIconType::WarningIcon, this);
        dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        dialog->addButton(isDefault ? "Remove" : "Delete", 1);
        dialog->enterModalState(true, juce::ModalCallbackFunction::create([file](int result)
        {
            if (result == 1 && (!file.existsAsFile() || !file.moveToTrash())) blockError();
        }), true);
    }

    static void assetError(const juce::String& path)
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Block settings",
            "NAM or IR missing, changed or unreadable. Load the original file and try again.\n" + path);
    }

    bool captureAsset(ChainNodeType node, juce::var& data)
    {
        using N = ChainNodeType;
        if (isExtra(node))
        {
            const auto kind = cachedTopology.kind(node);
            if (!blockSettings::needsAsset(kind,data)) return true;
            const auto& path = rigState.instances[extraIndex(node)]->instanceAsset;
            const auto resolved = AssetLibrary::resolveAssetPath(path,kind==N::CabA ? AssetType::IR : AssetType::Model,true);
            if (resolved.exists && blockSettings::attachAsset(kind,data,resolved.file)) return true;
            assetError(path);
            return false;
        }
        if (!blockSettings::needsAsset(node, data)) return true;
        juce::File file;
        if (node == N::Bb || node == N::Ts8)
            file = audioEngine.getOdNam(node == N::Bb ? 0 : 1).getCurrentNamFile();
        else if (node == N::AmpA || node == N::AmpB)
            file = (node == N::AmpA ? audioEngine.getAmpSection() : audioEngine.getAmpSectionB()).getCurrentNamFile();
        else
        {
            auto& cab = audioEngine.getCabSection();
            file = node == N::CabA ? cab.getCurrentIrFile() : cab.getCurrentIrFileB();
            if (file == juce::File())
            {
                data.getDynamicObject()->setProperty("Custom", false);
                return true;
            }
        }
        if (blockSettings::attachAsset(node, data, file)) return true;
        assetError(file.getFileName());
        return false;
    }

    bool applyBlock(ChainNodeType node, const juce::var& data)
    {
        using N = ChainNodeType;
        juce::File file;
        if (isExtra(node))
        {
            const auto type = cachedTopology.kind(node);
            auto processor = audioEngine.getExtraProcessor(extraIndex(node));
            if (!processor || !blockSettings::apply(*processor->params,type,data,false,&file))
            {
                blockError();
                return false;
            }
            auto& slot = *processor->params;
            slot.enableInstance(type,slot.instanceOn.load());
            if (file.existsAsFile())
            {
                slot.instanceAsset=AssetLibrary::toPortablePath(file);
                processor->load(file);
            }
            else if (processor->cab)
            {
                processor->cab->selectBuiltInCab();
                slot.instanceAsset.clear();
            }
            return true;
        }
        if (!blockSettings::apply(rigState, node, data, cachedTopology.contains(N::Whammy), &file))
        {
            if (blockSettings::needsAsset(node, data)) assetError(data.getProperty("Asset", "").toString());
            else blockError();
            return false;
        }
        if (node == N::CabA || node == N::CabB)
        {
            auto& cab = audioEngine.getCabSection();
            if (node == N::CabB)
            {
                if (file == juce::File()) cab.clearIrB();
                else cab.loadIrFileB(file);
            }
            else if (file == juce::File()) cab.selectBuiltInCab();
            else cab.loadIrFile(file);
        }
        else if (file != juce::File())
        {
            if (node == N::Bb || node == N::Ts8) selectOdFile(node == N::Bb ? 0 : 1, file);
            else (node == N::AmpA ? audioEngine.getAmpSection() : audioEngine.getAmpSectionB()).loadNamFileAsync(file);
        }
        return true;
    }

    static juce::File modelFileFor(ChainNodeType node, int model)
    {
        return blockFolder(node).getChildFile("model-" + juce::String(model) + ".settings");
    }

    static void chooseDrive(RigState& state, ChainNodeType node, int model)
    {
        juce::var personal;
        if (model!=int(OdModel::Nam))
        {
            const auto file=modelFileFor(node,model);
            if (file.existsAsFile()) personal=juce::JSON::parse(file);
        }
        blockSettings::selectDrive(state,node,model,personal);
    }

    static juce::File modelDefault(ChainNodeType node, const juce::var& data)
    {
        const char* key = node == ChainNodeType::Comp ? "Type"
                        : blockSettings::family(node) == "FX" ? "FxModel" : "Mode";
        if (!data.hasProperty(key)) return {};
        return modelFileFor(node,int(data.getProperty(key, -1)));
    }

    void manageFavorites(ChainNodeType node, juce::Array<juce::File> files)
    {
        auto* dialog = new juce::AlertWindow("Manage favorites", blockSettings::family(cachedTopology.kind(node)),
            juce::MessageBoxIconType::NoIcon, this);
        dialog->addTextEditor("filter", "", "Search");
        dialog->addComboBox("matches", {}, "Favorite");
        auto* search = dialog->getTextEditor("filter");
        auto* matches = dialog->getComboBoxComponent("matches");
        matches->setTextWhenNothingSelected("No matches");
        dialog->addButton("Load", 1, juce::KeyPress(juce::KeyPress::returnKey));
        dialog->addButton("Rename", 2);
        dialog->addButton("Delete", 3);
        dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        search->onTextChange = [dialog, search, matches, files]
        {
            const auto query = search->getText().trim();
            const int previous = matches->getSelectedId();
            matches->clear(juce::dontSendNotification);
            for (int i = 0; i < files.size(); ++i)
            {
                const auto name = files[i].getFileNameWithoutExtension();
                if (query.isEmpty() || name.containsIgnoreCase(query))
                    matches->addItem(name, i + 1);
            }
            const bool any = matches->getNumItems() > 0;
            if (any)
                matches->setSelectedId(matches->indexOfItemId(previous) >= 0 ? previous : matches->getItemId(0),
                                       juce::dontSendNotification);
            matches->setEnabled(any);
            for (int i = 0; i < 3; ++i) dialog->getButton(i)->setEnabled(any);
        };
        search->onTextChange();
        focusDialogInput(*dialog,"filter");
        dialog->enterModalState(true, juce::ModalCallbackFunction::create(
            [safe = juce::Component::SafePointer<ChainEditorView>(this), matches, files, node](int action)
        {
            if (!safe || !action || !safe->cachedTopology.contains(node)) return;
            const int index = matches->getSelectedId() - 1;
            if (!juce::isPositiveAndBelow(index, files.size())) return;
            const auto file = files[index];
            if (action == 3) { safe->confirmRemoval(file, false); return; }
            if (action == 2)
            {
                auto* rename = new juce::AlertWindow("Rename favorite", "New name",
                    juce::MessageBoxIconType::NoIcon, safe.getComponent());
                rename->addTextEditor("name", file.getFileNameWithoutExtension());
                rename->addButton("Rename", 1, juce::KeyPress(juce::KeyPress::returnKey));
                rename->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
                focusDialogInput(*rename,"name");
                rename->enterModalState(true, juce::ModalCallbackFunction::create([rename, file](int ok)
                {
                    if (!ok) return;
                    const auto name = rename->getTextEditorContents("name").trim();
                    if (name == file.getFileNameWithoutExtension()) return;
                    if (name.isEmpty() || name.length() > 64 || name != juce::File::createLegalFileName(name))
                    {
                        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                            "Invalid name", "Use a valid file name with 1 to 64 characters.");
                        return;
                    }
                    const auto target = file.getSiblingFile(name + ".json");
                    if (target.exists())
                        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                            "Name already in use", "Choose another favorite name.");
                    else if (!file.moveFileTo(target)) blockError();
                }), true);
                return;
            }
            if (!safe->applyBlock(node, juce::JSON::parse(file))) return;
            safe->selectionKind = SelectionKind::Node;
            safe->selectedNode = node;
            safe->rebuildInspectorControls();
            safe->notifyEdited();
            safe->repaint();
        }), true);
    }

    bool locked(ChainNodeType n) const { return isLocked && isLocked(n); }
    void toggleLock(ChainNodeType n)
    {
        if (onToggleLock) onToggleLock(n);
        syncInspectorHeader();
        repaint();
    }

    void showBlockMenu(ChainNodeType node, juce::Point<int> clickPosition)
    {
        const auto type = cachedTopology.kind(node);
        const auto family = blockSettings::family(type);
        juce::PopupMenu menu;
        menu.addSectionHeader(cachedTopology.label(node));
        menu.addItem(1, isNodeEngaged(node) ? "Bypass" : "Enable");
        menu.addItem(14, locked(node) ? "Unlock block" : "Lock across patches and scenes");
        juce::Array<juce::File> files;
        if (family.isNotEmpty())
        {
            menu.addSeparator();
            menu.addItem(2, "Copy settings");
            menu.addItem(3, "Paste settings", blockClipboard.getProperty("family", "").toString() == family);
            menu.addItem(4, "Save favorite...");
            const auto folder = blockFolder(type);
            files = folder.findChildFiles(juce::File::findFiles, false, "*.json");
            files.sort();
            juce::PopupMenu favorites;
            for (int i = 0; i < files.size(); ++i)
                favorites.addItem(100+i, files[i].getFileNameWithoutExtension());
            if (!files.isEmpty()) menu.addSubMenu("Favorites", favorites);
            menu.addItem(9, "Manage favorites...", !files.isEmpty());
            menu.addSeparator();
            menu.addItem(5, "Set default for new blocks");
            menu.addItem(6, "Load my default", folder.getChildFile("default.settings").existsAsFile());
            menu.addItem(10, "Remove my default...", folder.getChildFile("default.settings").existsAsFile());
            const auto modelFile = modelDefault(type, isExtra(node)
                ? blockSettings::capture(*rigState.instances[extraIndex(node)],type)
                : blockSettings::capture(rigState,node,fxSelection()));
            if (modelFile != juce::File())
            {
                juce::PopupMenu modelMenu;
                modelMenu.addItem(11, "Save current settings");
                modelMenu.addItem(12, "Load saved settings", modelFile.existsAsFile());
                modelMenu.addItem(13, "Remove saved settings...", modelFile.existsAsFile());
                menu.addSubMenu("Current model default", modelMenu);
            }
            menu.addItem(7, "Reset settings");
        }
        menu.addSeparator();
        menu.addItem(8, "Remove block", !locked(node));
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this)
                               .withTargetScreenArea(juce::Rectangle<int>().withPosition(clickPosition)),
            [safe = juce::Component::SafePointer<ChainEditorView>(this), files, node, type](int action)
        {
            if (!safe || !action || !safe->cachedTopology.contains(node) || safe->cachedTopology.kind(node)!=type) return;
            if (action == 9) { safe->manageFavorites(node, files); return; }
            if (action == 14) { safe->toggleLock(node); return; }
            if (action == 10) { safe->confirmRemoval(blockFolder(type).getChildFile("default.settings"), true); return; }
            if (action == 8)
            {
                auto topo = safe->cachedTopology;
                if (topo.removeNode(node)) safe->publishAndRefresh(topo);
                return;
            }
            if (action == 1) safe->toggleNodeBypass(node);
            else
            {
                auto current = isExtra(node) ? blockSettings::capture(*safe->rigState.instances[extraIndex(node)],type)
                                             : blockSettings::capture(safe->rigState,node,safe->fxSelection());
                if ((action == 2 || action == 4 || action == 5 || action == 11)
                    && !safe->captureAsset(node, current)) return;
                const auto modelFile = modelDefault(type, current);
                if (action == 11) { saveBlock(modelFile, current); return; }
                if (action == 13) { safe->confirmRemoval(modelFile, true); return; }
                const auto folder = blockFolder(type);
                const auto defaults = folder.getChildFile("default.settings");
                if (action == 2) { safe->blockClipboard = current; return; }
                if (action == 4)
                {
                    auto* dialog = new juce::AlertWindow("Save favorite", "Name", juce::MessageBoxIconType::NoIcon, safe.getComponent());
                    dialog->addTextEditor("name", "");
                    dialog->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
                    dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
                    focusDialogInput(*dialog,"name");
                    dialog->enterModalState(true, juce::ModalCallbackFunction::create([dialog, folder, current](int result)
                    {
                        if (!result) return;
                        const auto name = juce::File::createLegalFileName(dialog->getTextEditorContents("name").trim()).substring(0,64);
                        if (name.isEmpty()) { blockError(); return; }
                        saveBlock(folder.getNonexistentChildFile(name, ".json", true), current);
                    }), true);
                    return;
                }
                if (action == 5) { saveBlock(defaults, current); return; }
                juce::var data;
                if (action == 3) data = safe->blockClipboard;
                else if (action == 6) data = juce::JSON::parse(defaults);
                else if (action == 12) data = juce::JSON::parse(modelFile);
                else if (action == 7)
                {
                    RigState stock;
                    const int mode=int(current.getProperty("Mode",-1));
                    if ((type==ChainNodeType::Bb || type==ChainNodeType::Ts8) && mode!=int(OdModel::Nam))
                        blockSettings::selectDrive(stock,type,mode);
                    stock.cabUseCustomIr = false;
                    stock.cabUseCustomIrB = false;
                    data = blockSettings::capture(stock, type, safe->fxSelection());
                }
                else if (action >= 100 && action-100 < files.size()) data = juce::JSON::parse(files[action-100]);
                if (!safe->applyBlock(node, data)) return;
            }
            safe->selectionKind = SelectionKind::Node;
            safe->selectedNode = node;
            safe->rebuildInspectorControls();
            safe->notifyEdited();
            safe->repaint();
        });
    }

    void enableAddedNodeDefault(ChainNodeType n)
    {
        if (blockSettings::family(n).isNotEmpty())
        {
            const auto file = blockFolder(n).getChildFile("default.settings");
            const bool loaded=file.existsAsFile() && applyBlock(n, juce::JSON::parse(file));
            if (!loaded && (n==ChainNodeType::Bb || n==ChainNodeType::Ts8))
                chooseDrive(rigState,n,n==ChainNodeType::Bb ? int(OdModel::Bb) : int(OdModel::Ts8));
        }
        switch (n)
        {
            case ChainNodeType::Pog:    selectFx(fxSelection(), true); break;
            case ChainNodeType::Bb:     rigState.bbEnabled=true; break;
            case ChainNodeType::Ts8:    rigState.ts8Enabled=true; break;
            case ChainNodeType::Comp:   rigState.compEnabled.store(true, std::memory_order_relaxed); break;
            case ChainNodeType::AmpA:   rigState.ampEnabled.store(true, std::memory_order_relaxed); break;
            case ChainNodeType::CabA:   rigState.cabEnabled.store(true, std::memory_order_relaxed); break;
            case ChainNodeType::AmpB:   rigState.ampBEnabled.store(true, std::memory_order_relaxed); break;
            case ChainNodeType::CabB:   rigState.cabBEnabled.store(true, std::memory_order_relaxed); break;
            case ChainNodeType::Mod:    rigState.modEnabled.store(true, std::memory_order_relaxed); break;
            case ChainNodeType::Mod2:   rigState.mod2Enabled.store(true, std::memory_order_relaxed); break;
            case ChainNodeType::Delay:  rigState.delayEnabled.store(true, std::memory_order_relaxed); break;
            case ChainNodeType::Delay2: rigState.delay2Enabled.store(true, std::memory_order_relaxed); break;
            case ChainNodeType::Reverb: rigState.reverbEnabled.store(true, std::memory_order_relaxed); break;
            case ChainNodeType::Reverb2:rigState.reverb2Enabled.store(true, std::memory_order_relaxed); break;
            case ChainNodeType::Eq: rigState.chainEq.enabled.store(true); break;
            default: break;
        }
    }

        struct InsertEntry
        {
            ChainNodeType type;
            juce::String  name;
            juce::String  category;
            juce::String  models;
            bool          enabled { true };
            int           driveModel { -1 };
        };

        class SearchableBlockPicker final : public juce::Component,
                                            private juce::ListBoxModel,
                                            private juce::TextEditor::Listener
        {
        public:
            SearchableBlockPicker(const PixelArtAssets& artAssets,
                                  int usedBlocks,
                                  std::vector<InsertEntry> allEntries,
                                  std::function<void(ChainNodeType,int)> onSelectCb)
                : assets(artAssets), entries(std::move(allEntries)), onSelect(std::move(onSelectCb))
            {
                const bool full = (usedBlocks >= 16);
                headerLabel.setText(full ? "Chain full (16 / 16 blocks)"
                                         : (juce::String(usedBlocks) + juce::String::fromUTF8(" / 16 blocks  •  Type to filter")),
                                    juce::dontSendNotification);
                headerLabel.setFont(assets.makeFont(12.0f, true));
                headerLabel.setColour(juce::Label::textColourId,
                                      full ? juce::Colour(0xFFFCA5A5) : PixelPalette::textSecondary);
                addAndMakeVisible(headerLabel);

                searchBox.setTextToShowWhenEmpty("Search name, category, or model (e.g. ts8, codex, 1176)...",
                                                 PixelPalette::textMuted);
                searchBox.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xFF0A1411));
                searchBox.setColour(juce::TextEditor::textColourId, PixelPalette::textPrimary);
                searchBox.setColour(juce::TextEditor::outlineColourId, PixelPalette::emeraldWill.withAlpha(0.65f));
                searchBox.setColour(juce::TextEditor::focusedOutlineColourId, PixelPalette::emeraldMint);
                searchBox.setFont(assets.makeFont(13.0f, false));
                searchBox.addListener(this);
                addAndMakeVisible(searchBox);

                listBox.setModel(this);
                listBox.setWantsKeyboardFocus(false);
                listBox.setMouseClickGrabsKeyboardFocus(false);
                listBox.setRowHeight(36);
                listBox.setColour(juce::ListBox::backgroundColourId, juce::Colour(0xFF0B1512));
                listBox.setColour(juce::ListBox::outlineColourId, juce::Colour(0xFF1F3830));
                listBox.setOutlineThickness(1);
                addAndMakeVisible(listBox);

                rebuildFilter();
                setSize(310, 320);

                focusTextOnOpen(searchBox);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced(8);
                headerLabel.setBounds(r.removeFromTop(18));
                r.removeFromTop(4);
                searchBox.setBounds(r.removeFromTop(28));
                r.removeFromTop(6);
                listBox.setBounds(r);
            }

            void paint(juce::Graphics& g) override
            {
                g.fillAll(juce::Colour(0xFF0E1B17));
            }

            bool keyPressed(const juce::KeyPress& key) override
            {
                if (key == juce::KeyPress::escapeKey)
                {
                    closeParentCallOut();
                    return true;
                }
                if (key == juce::KeyPress::downKey && !filtered.empty())
                {
                    const int next = std::min(static_cast<int>(filtered.size()) - 1, listBox.getSelectedRow() + 1);
                    listBox.selectRow(next);
                    return true;
                }
                if (key == juce::KeyPress::upKey && !filtered.empty())
                {
                    const int prev = std::max(0, listBox.getSelectedRow() - 1);
                    listBox.selectRow(prev);
                    return true;
                }
                if (key == juce::KeyPress::returnKey)
                {
                    triggerRow(listBox.getSelectedRow());
                    return true;
                }
                return false;
            }

        private:
            void textEditorTextChanged(juce::TextEditor&) override { rebuildFilter(); }

            void rebuildFilter()
            {
                const auto q = searchBox.getText().trim().toLowerCase();
                filtered.clear();
                for (size_t i = 0; i < entries.size(); ++i)
                {
                    const auto& e = entries[i];
                    if (e.driveModel>=0 && q.isEmpty()) continue;
                    if (q.isEmpty()
                        || e.name.toLowerCase().contains(q)
                        || e.category.toLowerCase().contains(q)
                        || e.models.toLowerCase().contains(q))
                    {
                        filtered.push_back(i);
                    }
                }
                listBox.updateContent();
                if (!filtered.empty())
                    listBox.selectRow(0);
                else
                    listBox.deselectAllRows();
                listBox.repaint();
            }

            int getNumRows() override
            {
                return filtered.empty() ? 1 : static_cast<int>(filtered.size());
            }

            void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override
            {
                if (filtered.empty())
                {
                    g.setColour(PixelPalette::textMuted);
                    g.setFont(assets.makeFont(12.5f, false));
                    g.drawFittedText("No matching effects", juce::Rectangle<int>(8, 0, w - 16, h),
                                     juce::Justification::centred, 1);
                    return;
                }
                if (row < 0 || row >= static_cast<int>(filtered.size()))
                    return;

                const auto& e = entries[filtered[static_cast<size_t>(row)]];
                if (selected && e.enabled)
                {
                    g.setColour(PixelPalette::emeraldWill.withAlpha(0.24f));
                    g.fillRoundedRectangle(2.0f, 1.0f, static_cast<float>(w - 4), static_cast<float>(h - 2), 4.0f);
                }

                auto area = juce::Rectangle<int>(8, 2, w - 16, h - 4);
                auto top  = area.removeFromTop(17);
                g.setFont(assets.makeFont(13.0f, true));
                g.setColour(e.enabled ? PixelPalette::textPrimary : PixelPalette::textMuted.withAlpha(0.55f));
                g.drawFittedText(e.name, top.removeFromLeft(top.getWidth() - 88), juce::Justification::centredLeft, 1);

                g.setFont(assets.makeFont(10.5f, true));
                g.setColour(e.enabled ? PixelPalette::emeraldMint.withAlpha(0.85f) : PixelPalette::textMuted.withAlpha(0.45f));
                g.drawFittedText(e.category, top, juce::Justification::centredRight, 1);

                g.setFont(assets.makeFont(10.5f, false));
                g.setColour(e.enabled ? PixelPalette::textSecondary : PixelPalette::textMuted.withAlpha(0.45f));
                g.drawFittedText(e.models, area, juce::Justification::centredLeft, 1);
            }

            void listBoxItemClicked(int row, const juce::MouseEvent&) override { triggerRow(row); }
            void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override { triggerRow(row); }

            void triggerRow(int row)
            {
                if (filtered.empty() || row < 0 || row >= static_cast<int>(filtered.size()))
                    return;
                const auto& e = entries[filtered[static_cast<size_t>(row)]];
                if (!e.enabled)
                    return;
                auto cb = std::move(onSelect);
                const auto chosen = e.type;
                const int driveModel = e.driveModel;
                closeParentCallOut();
                if (cb) cb(chosen,driveModel);
            }

            void closeParentCallOut()
            {
                if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                    box->dismiss();
            }

            const PixelArtAssets& assets;
            std::vector<InsertEntry> entries;
            std::vector<size_t>      filtered;
            std::function<void(ChainNodeType,int)> onSelect;
            juce::Label      headerLabel;
            BlockSearchEditor searchBox;
            juce::ListBox    listBox;
        };

        std::vector<InsertEntry> buildInsertCatalog() const
        {
            using N = ChainNodeType;
            const bool chainFull = (cachedTopology.totalNodeCount() >= 16);
            auto canAdd = [&](N t) { return !chainFull && cachedTopology.available(t) != N::None; };
            std::vector<InsertEntry> result {
                { N::Gate,      "Noise Gate",    "Dynamics",   "Gate, Threshold, Hold, Release, 80 Hz HPF", canAdd(N::Gate) },
                { N::Comp,      "Compressor",    "Dynamics",   "Dyna OTA, Optical, 1176 FET, VCA Studio",   canAdd(N::Comp) },
                { N::Swell,     "Auto Swell",    "Dynamics",   "Volume, Attack, Release, Sensitivity, Curve", canAdd(N::Swell) },
                { N::Pog,       "FX (Pitch)",    "Pitch / FX", "POG, PolyOctave, Whammy, Octave",           canAdd(N::Pog) },
                { N::Wah,       "Wah",           "Filter",     "Auto-Wah, Manual Wah, Cry, Vox, Funk",      canAdd(N::Wah) },
                { N::Bb,        "Overdrive",     "Drive",      "BB Preamp, TS8, Tube Screamer, NAM + 8", canAdd(N::Bb) },
                { N::AmpA,      "Amp",           "Amp & Cab",  "NAM, AC30, Fender, Marshall, Fusion ODS",   canAdd(N::AmpA) },
                { N::CabA,      "Cab IR",        "Amp & Cab",  "Cabinet, IR WAV, 2x12 Alnico, IR Align",    canAdd(N::CabA) },
                { N::SoloBoost, "Solo Boost",    "Utility",    "Clean Boost, Level, Solo +dB",              canAdd(N::SoloBoost) },
                { N::Eq,        "Studio EQ",     "EQ",         "Graphic 10-Band, Parametric 6-Band, Cuts",  canAdd(N::Eq) },
                { N::Mod,       "Modulation",    "Modulation", "Chorus, Harmonic Trem, Optical Trem, MicroPitch, Phaser", canAdd(N::Mod) },
                { N::Delay,     "Stereo Delay",  "Ambience",   "Dual Stereo, Digital, Analog BBD, Tape Echo, Multi-Head, Ping-Pong, Ducking, Reverse", canAdd(N::Delay) },
                { N::Reverb,    "Stereo Reverb", "Ambience",   "Hall, Plate, Cloud, Shimmer, Room, Spring, Supernova, Codex, HEX", canAdd(N::Reverb) }
            };
            for(int i=int(OdModel::Klon);i<=lastOdModel;++i)
                result.push_back({N::Bb, odName(i), "Drive", "Overdrive / "+odName(i), canAdd(N::Bb), i});
            return result;
        }

        void showSearchableInsertPicker(juce::Rectangle<int> anchorInSelf, std::function<void(ChainNodeType,int)> onPick)
        {
            auto picker = std::make_unique<SearchableBlockPicker>(
                assets, cachedTopology.totalNodeCount(), buildInsertCatalog(), std::move(onPick));
            const int maxH = std::max(180, std::min(340, getHeight() - 28));
            const int maxW = std::max(240, std::min(320, getWidth() - 24));
            picker->setSize(maxW, maxH);
            if (anchorInSelf.isEmpty())
                anchorInSelf = addBlockBtn.getBounds();
            juce::CallOutBox::launchAsynchronously(std::move(picker), anchorInSelf, this);
        }

    void initInsertedNode(ChainNodeType node, ChainNodeType type, int driveModel)
    {
        if (isExtra(node))
        {
            auto& slot = rigState.instances[extraIndex(node)];
            slot = std::make_shared<RigState>();
            slot->soloBoostDb = 2.5f;
            slot->enableInstance(type,true);
            rigState.blockTrimDb[int(node)] = 0.f;
        }
        if (type==ChainNodeType::Bb && (driveModel>=0 || isExtra(node)))
        {
            auto& state=isExtra(node) ? *rigState.instances[extraIndex(node)] : rigState;
            const auto slot=isExtra(node) ? ChainNodeType::Bb : node;
            chooseDrive(state,slot,driveModel>=0 ? driveModel : int(OdModel::Bb));
            (slot==ChainNodeType::Ts8 ? state.ts8Enabled : state.bbEnabled)=true;
        }
        else if (!isExtra(node)) enableAddedNodeDefault(node);
    }

    void showInsertMenuForSeries(int stageIdx)
    {
        juce::Component::SafePointer<ChainEditorView> safe(this);
        showSearchableInsertPicker(addBlockBtn.getBounds(), [safe, stageIdx](ChainNodeType type, int driveModel)
        {
            if (safe == nullptr) return;
            auto topo = safe->cachedTopology;
            const auto node = topo.available(type);
            if (node == ChainNodeType::None) return;
            if (isExtra(node)) topo.kinds[extraIndex(node)] = type;
            if (topo.insertSeriesAt(node, stageIdx))
            {
                safe->initInsertedNode(node,type,driveModel);
                safe->selectedNode  = node;
                safe->selectionKind = SelectionKind::Node;
                safe->publishAndRefresh(topo);
            }
        });
    }

    void showInsertMenuForParallel(int stageIdx, bool onBottom)
    {
        juce::Component::SafePointer<ChainEditorView> safe(this);
        const auto anchor = inspSplitBtn.isVisible() ? inspSplitBtn.getBounds() : addBlockBtn.getBounds();
        showSearchableInsertPicker(anchor, [safe, stageIdx, onBottom](ChainNodeType type, int driveModel)
        {
            if (safe == nullptr) return;
            auto topo = safe->cachedTopology;
            const auto node = topo.available(type);
            if (node == ChainNodeType::None) return;
            if (isExtra(node)) topo.kinds[extraIndex(node)] = type;
            if (topo.splitStageWithParallel(stageIdx, node, onBottom))
            {
                safe->initInsertedNode(node,type,driveModel);
                safe->selectedNode  = node;
                safe->selectionKind = SelectionKind::Node;
                safe->publishAndRefresh(topo);
            }
        });
    }

    void showInsertMenuForParallelLane(int stageIdx, bool bottomLane, int laneIdx)
    {
        juce::Component::SafePointer<ChainEditorView> safe(this);
        showSearchableInsertPicker(addBlockBtn.getBounds(), [safe, stageIdx, bottomLane, laneIdx](ChainNodeType type, int driveModel)
        {
            if (safe == nullptr) return;
            auto topo = safe->cachedTopology;
            const auto node = topo.available(type);
            if (node == ChainNodeType::None) return;
            if (isExtra(node)) topo.kinds[extraIndex(node)] = type;
            if (topo.insertIntoParallelLane(node, stageIdx, bottomLane, laneIdx))
            {
                safe->initInsertedNode(node,type,driveModel);
                safe->selectedNode  = node;
                safe->selectionKind = SelectionKind::Node;
                safe->publishAndRefresh(topo);
            }
        });
    }

    // =========================================================================
    // Auto-Fit Geometry Engine (Centered, Balanced, Smooth Scroll for Huge Chains)
    // =========================================================================
    static bool isAmpNode(ChainNodeType n) noexcept { return n == ChainNodeType::AmpA || n == ChainNodeType::AmpB; }
    static bool isCabNode(ChainNodeType n) noexcept { return n == ChainNodeType::CabA || n == ChainNodeType::CabB; }

    float getBaseUnitWidth(ChainNodeType n) const noexcept
    {
        if (isAmpNode(n)) return 92.0f;
        if (isCabNode(n)) return 58.0f;
        return 62.0f;
    }

    float getBaseUnitHeight(ChainNodeType n) const noexcept
    {
        if (isAmpNode(n)) return 64.0f;
        if (isCabNode(n)) return 74.0f;
        return 82.0f;
    }

    void layoutChainGeometry()
    {
        nodeBoxes.clear();
        wirePlusZones.clear();
        mergeDots.clear();
        stageGeoms.clear();

        if (canvasBounds.isEmpty())
            return;

        auto area = canvasBounds.reduced(20, 14);
        area.removeFromTop(18); // breathing room below subtle toolbar

        const float cy = static_cast<float>(area.getCentreY()) - 4.0f;
        const bool anyPar = cachedTopology.hasAnyParallelSplit();

        // Compute natural total width in unscaled units
        constexpr float kJackW    = 30.0f;
        constexpr float kWireGap  = 30.0f;
        constexpr float kSplitPad = 36.0f;
        constexpr float kInLaneGap= 28.0f;

        auto computeStageNaturalW = [&](const ChainStage& st) -> float
        {
            if (!st.isParallel)
                return (st.topCount > 0) ? getBaseUnitWidth(st.topNodes[0]) : 62.0f;

            float topW = 0.0f;
            for (int i = 0; i < st.topCount; ++i)
                topW += getBaseUnitWidth(st.topNodes[static_cast<size_t>(i)]) + (i > 0 ? kInLaneGap : 0.0f);
            float botW = 0.0f;
            for (int i = 0; i < st.bottomCount; ++i)
                botW += getBaseUnitWidth(st.bottomNodes[static_cast<size_t>(i)]) + (i > 0 ? kInLaneGap : 0.0f);
            return std::max(topW, botW) + 2.0f * kSplitPad;
        };

        float naturalTotalW = kJackW * 2.0f + kWireGap * static_cast<float>(cachedTopology.stageCount + 1);
        for (int s = 0; s < cachedTopology.stageCount; ++s)
            naturalTotalW += computeStageNaturalW(cachedTopology.stages[static_cast<size_t>(s)]);

        // Auto-fit scale (keep between 0.78 and 1.12 so pedals look crisp and balanced like the reference!)
        const float availW = static_cast<float>(area.getWidth());
        const float availH = static_cast<float>(area.getHeight());
        const float fitScaleW = (naturalTotalW > 1.0f) ? (availW / naturalTotalW) : 1.0f;
        const float maxScaleH = anyPar ? (availH / 238.0f) : (availH / 128.0f);
        uiScale = std::clamp(std::min(fitScaleW, maxScaleH), 0.68f, 1.08f);

        const float scaledTotalW = naturalTotalW * uiScale;
        maxScrollX = std::max(0.0f, scaledTotalW - availW);
        scrollOffsetX = std::clamp(scrollOffsetX, 0.0f, maxScrollX);

        float x = static_cast<float>(area.getX()) + (maxScrollX <= 0.5f ? (availW - scaledTotalW) * 0.5f : -scrollOffsetX);

        const float jackR = 13.0f * uiScale;
        inJackPos  = { x + jackR, cy };
        x += kJackW * uiScale;

        const float wireGapS   = kWireGap * uiScale;
        const float splitPadS  = kSplitPad * uiScale;
        const float inLaneGapS = kInLaneGap * uiScale;
        const float laneDy     = std::min(availH * 0.28f, 62.0f * uiScale);

        auto addWireZone = [&](float x1, float x2, float y, int stIdx, bool isPar, bool bot, int insIdx)
        {
            const int cx = juce::roundToInt(0.5f * (x1 + x2));
            const int iy = juce::roundToInt(y);
            wirePlusZones.push_back({
                stIdx, isPar, bot, insIdx,
                juce::Rectangle<int>(cx - 10, iy - 10, 20, 20),
                juce::Rectangle<int>(juce::roundToInt(std::min(x1, x2)), iy - 22,
                                     std::max(24, juce::roundToInt(std::abs(x2 - x1))), 44)
            });
        };

        auto pushNodeBox = [&](ChainNodeType node, int stIdx, bool isBot, int lIdx, float cx, float cyNode)
        {
            const int w = juce::roundToInt(getBaseUnitWidth(node) * uiScale);
            const int h = juce::roundToInt(getBaseUnitHeight(node) * uiScale);
            juce::Rectangle<int> body(juce::roundToInt(cx) - w / 2, juce::roundToInt(cyNode) - h / 2, w, h);
            juce::Rectangle<int> hit = body.expanded(6, 4).withBottom(body.getBottom() + 22);

            const bool hasFs = !isAmpNode(node) && !isCabNode(node);
            const int fsR = std::max(7, juce::roundToInt(9.0f * uiScale));
            juce::Rectangle<int> fsRect(body.getCentreX() - fsR, body.getBottom() - fsR * 2 - 4, fsR * 2, fsR * 2);

            juce::Rectangle<int> spRect(body.getX() - 4, body.getY() - 6, 18, 18);
            juce::Rectangle<int> rmRect(body.getRight() - 14, body.getY() - 6, 18, 18);
            nodeBoxes.push_back({ node, stIdx, isBot, lIdx, body, hit, fsRect, spRect, rmRect, hasFs });
        };

        // Initial wire before Stage 0
        addWireZone(x, x + wireGapS, cy, 0, false, false, 0);
        x += wireGapS;

        for (int s = 0; s < cachedTopology.stageCount; ++s)
        {
            const auto& st = cachedTopology.stages[static_cast<size_t>(s)];
            const float stW = computeStageNaturalW(st) * uiScale;
            StageGeom sg;
            sg.xStart = x;
            sg.xEnd   = x + stW;
            sg.splitX = x;
            sg.mergeX = x + stW;
            stageGeoms.push_back(sg);

            if (!st.isParallel)
            {
                if (st.topCount > 0)
                    pushNodeBox(st.topNodes[0], s, false, 0, x + stW * 0.5f, cy);
            }
            else
            {
                const float laneInnerW = stW - 2.0f * splitPadS;
                const float laneStartX = x + splitPadS;

                auto placeLane = [&](const std::array<ChainNodeType, ChainStage::kMaxPerLane>& arr,
                                     int cnt, bool isBot, float laneY)
                {
                    float sumW = 0.0f;
                    for (int i = 0; i < cnt; ++i)
                        sumW += getBaseUnitWidth(arr[static_cast<size_t>(i)]) * uiScale + (i > 0 ? inLaneGapS : 0.0f);
                    float lx = laneStartX + (laneInnerW - sumW) * 0.5f;
                    for (int i = 0; i < cnt; ++i)
                    {
                        const float nw = getBaseUnitWidth(arr[static_cast<size_t>(i)]) * uiScale;
                        pushNodeBox(arr[static_cast<size_t>(i)], s, isBot, i, lx + nw * 0.5f, laneY);
                        if (i + 1 < cnt)
                            addWireZone(lx + nw, lx + nw + inLaneGapS, laneY, s, true, isBot, i + 1);
                        lx += nw + inLaneGapS;
                    }
                };

                placeLane(st.topNodes,    st.topCount,    false, cy - laneDy);
                placeLane(st.bottomNodes, st.bottomCount, true,  cy + laneDy);

                // Clickable Merge Junction dot at right end of split stage
                const juce::Point<float> mp(sg.mergeX, cy);
                mergeDots.push_back({ s, mp, juce::Rectangle<int>(juce::roundToInt(mp.x) - 8, juce::roundToInt(mp.y) - 8, 16, 16) });
            }

            x += stW;
            addWireZone(x, x + wireGapS, cy, s + 1, false, false, 0);
            x += wireGapS;
        }

        outJackPos = { x + jackR, cy };
    }

    // =========================================================================
    // Drawing: Curved Cables, Jacks, Stylized Hardware Units, Live Knobs
    // =========================================================================
    void drawJack(juce::Graphics& g, juce::Point<float> c, float signalPeak) const
    {
        const float rOuter = 13.0f * uiScale;
        const float rInner = 6.2f * uiScale;
        const float glow = std::clamp(signalPeak * 2.5f, 0.0f, 1.0f);

        if (glow > 0.03f)
        {
            g.setColour(PixelPalette::emeraldMint.withAlpha(0.28f * glow));
            g.fillEllipse(c.x - rOuter - 4.0f, c.y - rOuter - 4.0f, (rOuter + 4.0f) * 2.0f, (rOuter + 4.0f) * 2.0f);
        }

        g.setColour(juce::Colour(0xFF424E50));
        g.fillEllipse(c.x - rOuter, c.y - rOuter, rOuter * 2.0f, rOuter * 2.0f);
        g.setColour(glow > 0.05f ? PixelPalette::emeraldMint.withAlpha(0.75f) : juce::Colour(0xFF6B7B7E));
        g.drawEllipse(c.x - rOuter, c.y - rOuter, rOuter * 2.0f, rOuter * 2.0f, 1.8f);

        g.setColour(juce::Colour(0xFFB5C2C4));
        g.fillEllipse(c.x - rInner, c.y - rInner, rInner * 2.0f, rInner * 2.0f);
    }

    void drawCablesAndJacks(juce::Graphics& g) const
    {
        const float cy = inJackPos.y;
        const float strokeW = std::max(2.2f, 2.8f * uiScale);
        const juce::Colour wireCol = juce::Colour(0xFF28303B).interpolatedWith(LanternUI::mint, 0.48f);

        auto drawStraight = [&](float x1, float y1, float x2, float y2, juce::Colour col)
        {
            g.setColour(col);
            g.drawLine(x1, y1, x2, y2, strokeW);
        };

        auto drawSCurve = [&](float x1, float y1, float x2, float y2, juce::Colour col)
        {
            juce::Path p;
            p.startNewSubPath(x1, y1);
            const float dx = (x2 - x1) * 0.55f;
            p.cubicTo(x1 + dx, y1, x2 - dx, y2, x2, y2);
            g.setColour(col);
            g.strokePath(p, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };

        // Main trunk from Input Jack to first stage (or directly to Output Jack if empty)
        float prevX = inJackPos.x + 12.0f * uiScale;
        if (stageGeoms.empty())
        {
            drawStraight(prevX, cy, outJackPos.x - 12.0f * uiScale, cy, wireCol);
        }
        else
        {
            for (int s = 0; s < cachedTopology.stageCount; ++s)
            {
                const auto& st = cachedTopology.stages[static_cast<size_t>(s)];
                const auto& sg = stageGeoms[static_cast<size_t>(s)];

                drawStraight(prevX, cy, sg.xStart, cy, wireCol);

                if (st.isParallel)
                {
                    // Find leftmost & rightmost node box in Top and Bottom lanes for exact cable anchors!
                    auto drawParallelBranch = [&](bool isBot)
                    {
                        std::vector<const NodeBox*> laneBoxes;
                        for (const auto& nb : nodeBoxes)
                            if (nb.stageIdx == s && nb.isBottom == isBot)
                                laneBoxes.push_back(&nb);

                        if (laneBoxes.empty())
                            return;

                        const float laneY = static_cast<float>(laneBoxes.front()->bodyBounds.getCentreY());
                        const float firstL = static_cast<float>(laneBoxes.front()->bodyBounds.getX());
                        const float lastR  = static_cast<float>(laneBoxes.back()->bodyBounds.getRight());

                        bool anyOn = false;
                        for (auto* b : laneBoxes)
                            if (isNodeEngaged(b->node)) anyOn = true;
                        const auto c = anyOn ? wireCol.brighter(0.12f) : wireCol.withAlpha(0.55f);

                        // Graceful symmetric S-curves branching out and merging back!
                        drawSCurve(sg.splitX, cy, firstL, laneY, c);
                        for (size_t i = 0; i + 1 < laneBoxes.size(); ++i)
                        {
                            drawStraight(static_cast<float>(laneBoxes[i]->bodyBounds.getRight()), laneY,
                                         static_cast<float>(laneBoxes[i + 1]->bodyBounds.getX()), laneY, c);
                        }
                        drawSCurve(lastR, laneY, sg.mergeX, cy, c);
                    };

                    drawParallelBranch(false);
                    drawParallelBranch(true);
                }

                prevX = sg.xEnd;
            }
            drawStraight(prevX, cy, outJackPos.x - 12.0f * uiScale, cy, wireCol);
        }

        // Clickable Merge Junction Dots
        for (const auto& md : mergeDots)
        {
            const bool sel = (selectionKind == SelectionKind::Merge && selectedMergeStage == md.stageIdx);
            const bool hov = (hoveredMergeStage == md.stageIdx);
            const float r = (sel || hov) ? 6.5f : 4.5f;
            g.setColour(sel ? PixelPalette::emeraldMint : (hov ? PixelPalette::inputCyan : juce::Colour(0xFF6B948C)));
            g.fillEllipse(md.pos.x - r, md.pos.y - r, r * 2.0f, r * 2.0f);
            if (sel)
            {
                g.setColour(PixelPalette::emeraldMint.withAlpha(0.35f));
                g.drawEllipse(md.pos.x - r - 3.0f, md.pos.y - r - 3.0f, (r + 3.0f) * 2.0f, (r + 3.0f) * 2.0f, 2.0f);
            }
        }

        // Input & Output Jacks
        drawJack(g, inJackPos, rigState.inputPeakLinear.load(std::memory_order_relaxed));
        const float outPk = std::max(rigState.outputPeakL.load(std::memory_order_relaxed),
                                     rigState.outputPeakR.load(std::memory_order_relaxed));
        drawJack(g, outJackPos, outPk);
    }

    void drawMiniKnob(juce::Graphics& g, float cx, float cy, float radius, float normVal) const
    {
        g.setColour(juce::Colour(0xFF182022));
        g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
        g.setColour(juce::Colour(0xFF0A0E10));
        g.drawEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 1.0f);

        // White pointer tick rotating from -135° to +135° according to live parameter value!
        const float angle = juce::degreesToRadians(-135.0f + std::clamp(normVal, 0.0f, 1.0f) * 270.0f)
                          - juce::MathConstants<float>::halfPi;
        const float tx = cx + std::cos(angle) * (radius * 0.78f);
        const float ty = cy + std::sin(angle) * (radius * 0.78f);
        g.setColour(juce::Colour(0xFFEAF5EF));
        g.drawLine(cx, cy, tx, ty, std::max(1.2f, radius * 0.24f));
    }

    void drawSingleHardwareUnit(juce::Graphics& g, const NodeBox& nb, float alphaOverride = 1.0f) const
    {
        const bool engaged  = isNodeEngaged(nb.node);
        const bool selected = (selectionKind == SelectionKind::Node && selectedNode == nb.node);
        const bool hovered  = (hoveredNode == nb.node);
        const auto r = nb.bodyBounds.toFloat();
        const auto tone = selected ? LanternUI::hover : engaged ? LanternUI::mint : LanternUI::muted;
        if (selected)
        {
            g.setColour(LanternUI::mint.withAlpha(0.20f * alphaOverride));
            g.fillRoundedRectangle(r.expanded(3.0f), 11.0f);
        }
        g.setColour((selected ? LanternUI::deepTint.brighter(0.18f)
                              : engaged ? LanternUI::deepTint
                                        : juce::Colour(0xFF161B22)).withAlpha(alphaOverride));
        g.fillRoundedRectangle(r, 9);
        g.setColour(tone.withAlpha((selected || hovered ? 1.0f : engaged ? 0.62f : 0.24f) * alphaOverride));
        g.drawRoundedRectangle(r, 9, selected ? 2.2f : 1.0f);
        const float cx=r.getCentreX(), cy=r.getY()+r.getHeight()*(nb.hasFootswitch?0.33f:0.5f);
        g.setColour(tone.withAlpha(alphaOverride));
        if (isCabNode(nb.node))
        {
            for(float radius : {6.0f,12.0f}) g.drawEllipse(cx-radius,cy-radius,2*radius,2*radius,1.6f);
        }
        else if (isAmpNode(nb.node))
        {
            auto rect=r.reduced(r.getWidth()*0.18f,r.getHeight()*0.25f);
            g.drawRoundedRectangle(rect,4,1.6f);
            for(int j=-2;j<=2;j++) g.fillEllipse(cx+j*6-1.5f,cy-6,3,3);
            g.drawLine(rect.getX()+5,cy+4,rect.getRight()-5,cy+4,2);
        }
        else
        {
            juce::Path p;
            // Distinct silhouettes stay recognisable when the chain is zoomed out.
            const auto line = [&](float x,float y,float a,float b) { p.startNewSubPath(x,y); p.lineTo(a,b); };
            using Node = ChainNodeType;
            switch (cachedTopology.kind(nb.node))
            {
                case Node::Gate:
                    line(-13,0,-7,0); line(-6,-9,-6,9); line(6,-9,6,9); line(7,0,13,0);
                    break;
                case Node::Pog:
                    for (int i=-1;i<=1;++i) { line(-11,i*6+2,0,i*6-2); p.lineTo(11,i*6+2); }
                    break;
                case Node::Whammy:
                    line(-12,8,-5,8); p.lineTo(10,-8); line(1,-8,10,-8); p.lineTo(10,1);
                    break;
                case Node::Wah:
                    p.startNewSubPath(-14,8); p.cubicTo(-2,8,-7,-9,0,-9); p.cubicTo(7,-9,2,8,14,8);
                    break;
                case Node::Bb: case Node::Ts8:
                    line(-14,0,-10,-8); p.lineTo(-4,-8); p.lineTo(4,8); p.lineTo(10,8); p.lineTo(14,0);
                    break;
                case Node::SoloBoost:
                    for(int i : {-4,4}) { line(-9,i+3,0,i-4); p.lineTo(9,i+3); }
                    break;
                case Node::Eq:
                    for (int i=-2;i<=2;++i) { line(i*6,-10,i*6,10); line(i*6-2,i%2?4:-4,i*6+2,i%2?4:-4); }
                    break;
                case Node::Delay: case Node::Delay2:
                    for(int i=0;i<5;++i) line(i*6-12,2*i-10,i*6-12,10-2*i);
                    break;
                case Node::Reverb: case Node::Reverb2:
                    for(int i=0;i<3;++i) {
                        float x=i*8.0f-11;
                        p.startNewSubPath(x,-4-i*3); p.quadraticTo(x+5+i*2,0,x,4+i*3);
                    }
                    break;
                default:
                    for(int i : {-3,3}) { p.startNewSubPath(-13,i); p.cubicTo(-4,i-18,4,i+18,13,i); }
                    break;
            }
            const float scale=juce::jmin(1.2f,r.getWidth()/37.0f,r.getHeight()/52.0f);
            g.strokePath(p,juce::PathStrokeType(1.8f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded),
                         juce::AffineTransform::scale(scale).translated(cx,cy));
            const auto fs=nb.footswitchBounds.toFloat().reduced(1);
            g.drawEllipse(fs,1.3f);
            if (engaged) g.fillEllipse(fs.reduced(3));
        }
        auto lblRect = juce::Rectangle<int>(nb.bodyBounds.getCentreX()-40,nb.bodyBounds.getBottom()+2,80,19);
        g.setFont(assets.makeFont(std::clamp(14.5f * uiScale, 13.0f, 15.0f), true));
        g.setColour(selected ? PixelPalette::emeraldMint
                             : (engaged ? PixelPalette::textPrimary : PixelPalette::textMuted));
        g.drawFittedText(getDynamicLabelForNode(nb.node),lblRect.withSizeKeepingCentre(nb.bodyBounds.getWidth()+18,19),juce::Justification::centred,1,0.62f);

        if (locked(nb.node))
        {
            const auto badge = nb.removeBtnBounds.toFloat().withSizeKeepingCentre(18,18);
            g.setColour(juce::Colour(0xff182323));
            g.fillRoundedRectangle(badge,4);
            g.setColour(PixelPalette::textGold);
            g.drawRoundedRectangle(badge.translated(0,-2).withSizeKeepingCentre(7,9),3,1.6f);
            g.fillRoundedRectangle(badge.translated(0,3).withSizeKeepingCentre(11,8),2);
        }
        // Floating Hover Corner Controls: [⑂] (Parallel Split) & [×] (Remove -> 0% CPU)
        if (hovered && !isDraggingNode)
        {
            auto drawMiniPill = [&](juce::Rectangle<int> pr, const juce::String& sym, juce::Colour bg, juce::Colour fg)
            {
                g.setColour(bg);
                g.fillRoundedRectangle(pr.toFloat(), 4.0f);
                g.setColour(PixelPalette::outlineDark);
                g.drawRoundedRectangle(pr.toFloat(), 4.0f, 1.2f);
                g.setFont(assets.makeFont(12.5f, true));
                g.setColour(fg);
                g.drawText(sym, pr, juce::Justification::centred, false);
            };
            drawMiniPill(nb.splitBtnBounds,  "Y", juce::Colour(0xFF0E3A47), PixelPalette::inputCyan);
            if (!locked(nb.node)) drawMiniPill(nb.removeBtnBounds, "x", juce::Colour(0xFF581822), juce::Colour(0xFFFCA5A5));
        }
    }

    void drawAllPedalNodes(juce::Graphics& g) const
    {
        for (const auto& nb : nodeBoxes)
        {
            const float dragFade = (isDraggingNode && nb.node == dragCandidateNode) ? 0.30f : 1.0f;
            drawSingleHardwareUnit(g, nb, dragFade);
        }
    }

    void drawHoverAddButtons(juce::Graphics& g) const
    {
        const bool alwaysShow = (cachedTopology.totalNodeCount() <= 1);
        for (size_t i = 0; i < wirePlusZones.size(); ++i)
        {
            if (!alwaysShow && static_cast<int>(i) != hoveredWireIdx)
                continue;
            const auto r = wirePlusZones[i].btnBounds.toFloat();
            g.setColour(juce::Colour(0xFF14532D));
            g.fillEllipse(r);
            g.setColour(PixelPalette::emeraldMint);
            g.drawEllipse(r, 1.6f);
            g.setFont(assets.makeFont(15.0f, true));
            g.setColour(PixelPalette::textPrimary);
            g.drawText("+", wirePlusZones[i].btnBounds, juce::Justification::centred, false);
        }
    }

    void drawDragOverlay(juce::Graphics& g) const
    {
        if (!isDraggingNode || dragCandidateNode == ChainNodeType::None)
            return;

        if (dropMode == DropMode::Series && dropSeriesLineX > 0)
        {
            g.setColour(PixelPalette::emeraldMint);
            g.fillRect(dropSeriesLineX - 2, canvasBounds.getY() + 36, 4, canvasBounds.getHeight() - 52);
        }
        else if (dropMode == DropMode::Parallel && !dropParallelHighlight.isEmpty())
        {
            g.setColour(PixelPalette::inputCyan.withAlpha(0.22f));
            g.fillRoundedRectangle(dropParallelHighlight.toFloat(), 8.0f);
            g.setColour(PixelPalette::inputCyan);
            g.drawRoundedRectangle(dropParallelHighlight.toFloat(), 8.0f, 2.0f);
            g.setFont(assets.makeFont(12.5f, true));
            g.drawText("DROP FOR PARALLEL", dropParallelHighlight, juce::Justification::centred, false);
        }

        // Ghost dragged unit under cursor
        NodeBox ghost;
        ghost.node       = dragCandidateNode;
        ghost.bodyBounds = juce::Rectangle<int>(dragCurrentPt.x - 28, dragCurrentPt.y - 34, 56, 68);
        ghost.footswitchBounds = juce::Rectangle<int>(ghost.bodyBounds.getCentreX() - 7, ghost.bodyBounds.getBottom() - 18, 14, 14);
        drawSingleHardwareUnit(g, ghost, 0.85f);
    }

    void computeDropTarget(juce::Point<int> pt)
    {
        dropMode              = DropMode::None;
        dropTargetNode        = ChainNodeType::None;
        dropSeriesStageIdx    = -1;
        dropSeriesLineX       = -1;
        dropParallelHighlight = {};

        // 1. Check if hovering directly above or below an existing node -> DROP FOR PARALLEL!
        for (const auto& nb : nodeBoxes)
        {
            if (nb.node == dragCandidateNode)
                continue;
            const auto parZone = nb.bodyBounds.expanded(6, 42);
            if (parZone.contains(pt))
            {
                dropMode           = DropMode::Parallel;
                dropTargetNode     = nb.node;
                dropParallelBottom = (pt.y >= nb.bodyBounds.getCentreY());
                dropParallelHighlight = dropParallelBottom
                    ? juce::Rectangle<int>(nb.bodyBounds.getX() - 10, nb.bodyBounds.getBottom() + 4, nb.bodyBounds.getWidth() + 20, 26)
                    : juce::Rectangle<int>(nb.bodyBounds.getX() - 10, nb.bodyBounds.getY() - 30, nb.bodyBounds.getWidth() + 20, 26);
                return;
            }
        }

        // 2. Otherwise snap to nearest Series stage boundary
        dropMode = DropMode::Series;
        int bestStage = cachedTopology.stageCount;
        int bestDist  = 99999;
        int bestX     = juce::roundToInt(outJackPos.x - 24.0f);

        for (int s = 0; s < static_cast<int>(stageGeoms.size()); ++s)
        {
            const int xLeft = juce::roundToInt(stageGeoms[static_cast<size_t>(s)].xStart - 16.0f);
            const int d = std::abs(pt.x - xLeft);
            if (d < bestDist) { bestDist = d; bestStage = s; bestX = xLeft; }
        }
        if (!stageGeoms.empty())
        {
            const int xRight = juce::roundToInt(stageGeoms.back().xEnd + 16.0f);
            const int d = std::abs(pt.x - xRight);
            if (d < bestDist) { bestDist = d; bestStage = cachedTopology.stageCount; bestX = xRight; }
        }
        dropSeriesStageIdx = bestStage;
        dropSeriesLineX    = bestX;
    }

    // =========================================================================
    // Bottom Inspector Panel (Amp Faceplate / Parallel Mixer / Pedal Controls)
    // =========================================================================
    void syncAmpModelCombo()
    {
        const bool showAmp = (selectionKind == SelectionKind::Node && isAmpNode(selectedNode));
        const int curMode = showAmp
            ? ((selectedNode == ChainNodeType::AmpB) ? rigState.ampBMode.load(std::memory_order_relaxed)
                                                     : rigState.ampMode.load(std::memory_order_relaxed))
            : -1;
        ampModelCombo.setVisible(showAmp);
        ampModelCombo.setSelectedId(curMode + 1, juce::dontSendNotification);
        layoutInspectorHeader();
    }

    void layoutInspectorHeader()
    {
        auto area = inspectorHeaderContent;
        if (ampModelCombo.isVisible())
        {
            ampModelCombo.setBounds(area.removeFromRight(std::min(210, area.getWidth() / 2)).reduced(0, 1));
            area.removeFromRight(12);
        }
        inspTitleLabel.setBounds(area);
    }

    void syncInspectorHeader()
    {
        syncAmpModelCombo();

        if (selectionKind == SelectionKind::Merge)
        {
            inspCatLabel.setText("SPLIT PARALELO", juce::dontSendNotification);
            inspTitleLabel.setText("Mixer #" + juce::String(selectedMergeStage + 1), juce::dontSendNotification);
            inspTitleLabel.setColour(juce::Label::textColourId, PixelPalette::inputCyan);
            inspBypassBtn.setVisible(false);
            inspSplitBtn.setVisible(false);
            inspRemoveBtn.setVisible(false);
            inspLockBtn.setVisible(false);
            return;
        }

        if (isAmpNode(selectedNode))
        {
            const int m = (selectedNode == ChainNodeType::AmpB)
                ? rigState.ampBMode.load(std::memory_order_relaxed)
                : rigState.ampMode.load(std::memory_order_relaxed);
            static const char* kAmpTitle[5] = { "Lantern NAM Core", "Lantern AC30", "Lantern Blackface", "Lantern Plexi", "Lantern Fusion" };
            inspCatLabel.setText(selectedNode == ChainNodeType::AmpB ? "AMPLIFICADOR B" : "AMPLIFICADOR", juce::dontSendNotification);
            inspTitleLabel.setText(kAmpTitle[std::clamp(m, 0, 4)], juce::dontSendNotification);
            inspTitleLabel.setColour(juce::Label::textColourId, PixelPalette::textPrimary);
        }
        else if (isCabNode(selectedNode))
        {
            inspCatLabel.setText("GABINETE IR", juce::dontSendNotification);
            const bool b = selectedNode == ChainNodeType::CabB;
            inspTitleLabel.setText((b ? "B | " : "A | ") + (b ? audioEngine.getCabSection().getIrBStatusText()
                                                           : audioEngine.getCabSection().getIrAStatusText()), juce::dontSendNotification);
            inspTitleLabel.setColour(juce::Label::textColourId, PixelPalette::textPrimary);
        }
        else if (selectedNode == ChainNodeType::Comp)
        {
            const int t = std::clamp(rigState.compType.load(std::memory_order_relaxed), 0, 3);
            static const char* kCompNames[4] = { "DYNA / OTA", "OPTICAL", "1176 FET", "VCA STUDIO" };
            const float gr = rigState.compReductionDb.load(std::memory_order_relaxed);
            inspCatLabel.setText("COMPRESSOR", juce::dontSendNotification);
            inspTitleLabel.setText(juce::String(kCompNames[t]) + "  |  COMP GR: " + juce::String(gr, 1) + " dB",
                                   juce::dontSendNotification);
            inspTitleLabel.setColour(juce::Label::textColourId, PixelPalette::compSkyBlue);
        }
        else if (selectedNode == ChainNodeType::Bb || selectedNode == ChainNodeType::Ts8)
        {
            const bool isOd1 = (selectedNode == ChainNodeType::Bb);
            const int m = (isOd1 ? rigState.od1Model : rigState.od2Model).load(std::memory_order_relaxed);
            inspCatLabel.setText("OD (OVERDRIVE)", juce::dontSendNotification);
            inspTitleLabel.setText(juce::String(isOd1 ? "OD 1: " : "OD 2: ")
                                   + (m == int(OdModel::Nam) ? "NAM | " + audioEngine.getOdNam(isOd1 ? 0 : 1).getNamStatusText()
                                     : odName(m)),
                                   juce::dontSendNotification);
            inspTitleLabel.setColour(juce::Label::textColourId, getPedalBodyColour(selectedNode));
        }
        else
        {
            inspCatLabel.setText("PEDAL / EFEITO", juce::dontSendNotification);
            inspTitleLabel.setText(isExtra(selectedNode) ? cachedTopology.label(selectedNode) : juce::String(ChainTopology::getNodeFullName(selectedNode)), juce::dontSendNotification);
            inspTitleLabel.setColour(juce::Label::textColourId, PixelPalette::textPrimary);
        }

        inspBypassBtn.setVisible(true);
        inspSplitBtn.setVisible(true);
        inspRemoveBtn.setVisible(true);
        const bool held = locked(selectedNode);
        inspRemoveBtn.setEnabled(!held);
        inspLockBtn.setVisible(true);
        inspLockBtn.setButtonText(held ? "UNLOCK" : "LOCK");
        inspLockBtn.setColour(juce::TextButton::buttonColourId,held ? PixelPalette::textGold : juce::Colour(0xff193530));
        inspLockBtn.setColour(juce::TextButton::textColourOffId,held ? PixelPalette::textDarkInk : PixelPalette::ts8Glow);

        const bool on = isNodeEngaged(selectedNode);
        const bool autoBypass = isFullRigCab(selectedNode);
        inspBypassBtn.setEnabled(!autoBypass);
        inspBypassBtn.setButtonText(autoBypass ? "FULL RIG" : on ? juce::String::fromUTF8("\xE2\x97\x8F LIGADO") : "DESLIGADO");
        inspBypassBtn.setColour(juce::TextButton::buttonColourId, on ? juce::Colour(0xFF103B24) : juce::Colour(0xFF1A2220));
        inspBypassBtn.setColour(juce::TextButton::textColourOffId, on ? PixelPalette::emeraldMint : PixelPalette::textMuted);
    }


    void setCabIrBarVisible(bool vis)
    {
        cabIrCombo.setVisible(vis);
        cabLoadBtn.setVisible(vis);
        cabRefreshBtn.setVisible(vis);
        cabBuiltInBtn.setVisible(vis);
    }

    void refreshCabIrList()
    {
        scannedIrFiles.clear();
        const auto files = AssetLibrary::scanLibraryFolder(AssetType::IR);
        for (const auto& f : files)
            scannedIrFiles.push_back(f);

        const auto curFile = cabEditingSlotB
            ? audioEngine.getCabSection().getCurrentIrFileB()
            : audioEngine.getCabSection().getCurrentIrFile();
        const bool curLoaded = cabEditingSlotB
            ? audioEngine.getCabSection().hasCustomIrBLoaded()
            : audioEngine.getCabSection().hasCustomIrLoaded();

        // If user loaded an external IR outside IRs/, keep it selectable in the dropdown too
        if (curLoaded && curFile.existsAsFile())
        {
            const bool found = std::any_of(scannedIrFiles.begin(), scannedIrFiles.end(),
                                           [&curFile](const juce::File& f) { return AssetLibrary::isSameFile(f, curFile); });
            if (!found)
                scannedIrFiles.insert(scannedIrFiles.begin(), curFile);
        }

        cabIrCombo.clear(juce::dontSendNotification);
        cabIrCombo.addItem(cabEditingSlotB ? "Built-In 2x12 B" : "Built-In 2x12 Alnico", 1);

        int selId = 1;
        for (int i = 0; i < static_cast<int>(scannedIrFiles.size()); ++i)
        {
            const auto& f = scannedIrFiles[static_cast<size_t>(i)];
            cabIrCombo.addItem(AssetLibrary::getDisplayName(f, AssetType::IR), i + 2);
            if (curLoaded && AssetLibrary::isSameFile(f, curFile))
                selId = i + 2;
        }
        cabIrCombo.setSelectedId(selId, juce::dontSendNotification);
    }

    void clearGenericInspector()
    {
        extraEqView.reset();
        genericKnobs.clear();
        genericLabels.clear();
        genericButtons.clear();
        genericCombos.clear();
        genericComboLabels.clear();
        editingInstance.reset();
        setCabIrBarVisible(false);
    }

    void addKnob(const juce::String& name, double lo, double hi, double cur, double defVal,
                 const juce::String& suffix, int decimals, juce::Colour col, std::function<void(float)> onChange,
                 double step = 0.0)
    {
        auto lbl = std::make_unique<juce::Label>();
        lbl->setText(name, juce::dontSendNotification);
        lbl->setFont(assets.makeFont(13.5f, true));
        lbl->setColour(juce::Label::textColourId, PixelPalette::textPrimary);
        lbl->setJustificationType(juce::Justification::centred);
        addAndMakeVisible(*lbl);
        genericLabels.push_back(std::move(lbl));

        auto sl = std::make_unique<StudioHardwareKnob>(assets, StudioHardwareKnob::Style::SkirtedAmp);
        sl->onOpenAssign = [this](RigParamId id) { if (onOpenAssign) onOpenAssign(id); };
        sl->setRange(lo, hi, step > 0 ? step : (hi - lo) / 200.0);
        sl->setDoubleClickReturnValue(true, defVal);
        sl->setValueSuffix(suffix, decimals);
        sl->setRingColour(col);
        sl->setValue(cur, juce::dontSendNotification);
        sl->onValueChange = [this, s = sl.get(), cb = std::move(onChange)]
        {
            cb(static_cast<float>(s->getValue()));
            notifyEdited();
            repaint(canvasBounds);
        };
        addAndMakeVisible(*sl);
        genericKnobs.push_back(std::move(sl));
    }

    bool addGlobalBpmCheck(std::atomic<bool>& sync)
    {
        const bool checked = sync.load();
        auto box = std::make_unique<GlobalBpmCheckBox>();
        box->setToggleState(checked, juce::dontSendNotification);
        box->onClick = [this, b = box.get(), &sync]
        {
            sync.store(b->getToggleState());
            deferInspectorRefresh(*b);
            notifyEdited();
        };
        addAndMakeVisible(*box);
        genericButtons.push_back(std::move(box));
        return checked;
    }

    void addToggleBtn(const juce::String& txt, bool on, std::function<void(bool)> cb)
    {
        auto btn = std::make_unique<juce::TextButton>(txt);
        btn->setWantsKeyboardFocus(false);
        btn->setClickingTogglesState(true);
        btn->setToggleState(on, juce::dontSendNotification);
        btn->setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF172722));
        btn->setColour(juce::TextButton::buttonOnColourId, PixelPalette::emeraldWill);
        btn->setColour(juce::TextButton::textColourOffId, PixelPalette::textSecondary);
        btn->setColour(juce::TextButton::textColourOnId, PixelPalette::textDarkInk);
        btn->onClick = [this, b = btn.get(), f = std::move(cb)]
        {
            f(b->getToggleState());
            notifyEdited();
            repaint(canvasBounds);
        };
        addAndMakeVisible(*btn);
        genericButtons.push_back(std::move(btn));
    }

    // Rebuilding deletes the sender and its std::function. Let JUCE finish
    // dispatching first. Ignore stale events if the user switched panels.
    void deferInspectorRefresh(juce::Component& sender)
    {
        juce::MessageManager::callAsync(
            [view = juce::Component::SafePointer<ChainEditorView>(this),
             source = juce::Component::SafePointer<juce::Component>(&sender)]
            {
                if (view == nullptr || source == nullptr) return;
                view->rebuildInspectorControls();
                view->repaint(view->canvasBounds);
            });
    }

    void addComboBox(const juce::String& labelTxt, const juce::StringArray& items, int activeIdx, std::function<void(int)> cb)
    {
        auto lbl = std::make_unique<juce::Label>("", labelTxt);
        lbl->setFont(assets.makeFont(10.5f, true));
        lbl->setColour(juce::Label::textColourId, PixelPalette::textSecondary);
        lbl->setJustificationType(juce::Justification::centredRight);
        addAndMakeVisible(*lbl);
        genericComboLabels.push_back(std::move(lbl));

        auto box = std::make_unique<juce::ComboBox>();
        for (int i = 0; i < items.size(); ++i)
            box->addItem(items[i], i + 1);
        box->setSelectedId(std::clamp(activeIdx, -1, std::max(0, items.size() - 1)) + 1, juce::dontSendNotification);
        box->setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF0E1B17));
        box->setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
        box->setColour(juce::ComboBox::outlineColourId, PixelPalette::delayTeal.withAlpha(0.75f));
        box->onChange = [this, b = box.get(), f = std::move(cb)]
        {
            const int idx = std::max(0, b->getSelectedId() - 1);
            deferInspectorRefresh(*b);
            f(idx);
            notifyEdited();
        };
        addAndMakeVisible(*box);
        genericCombos.push_back(std::move(box));
    }



    // Local voicings only: preserve the pedal's bypass state and the rest of the rig.
    void selectOdFile(int index, const juce::File& file)
    {
        auto& pedal = audioEngine.getOdNam(index);
        auto& path = rigState.odNam[index].path;
        if (file.existsAsFile())
        {
            path = AssetLibrary::toPortablePath(file).toStdString();
            pedal.loadNamFileAsync(file);
        }
        else
        {
            path.clear();
            pedal.clearNamModel();
        }
    }

    void addOdNamControls(int index)
    {
        auto& od = rigState.odNam[index];
        const auto files = AssetLibrary::scanLibraryFolder(AssetType::Model);
        const auto current = audioEngine.getOdNam(index).getCurrentNamFile();
        juce::StringArray names { "No model - dry" };
        int selected = 0;
        for (int i = 0; i < files.size(); ++i)
        {
            names.add(AssetLibrary::getDisplayName(files[i], AssetType::Model));
            if (current.existsAsFile() && AssetLibrary::isSameFile(files[i], current)) selected = i+1;
        }
        addComboBox("MODEL", names, selected, [this, files, index](int i)
        {
            selectOdFile(index, i > 0 && i <= files.size() ? files[i-1] : juce::File());
            if (onAssetChanged) onAssetChanged();
        });
        auto load = std::make_unique<juce::TextButton>("LOAD .NAM");
        load->setWantsKeyboardFocus(false);
        load->onClick = [this, index]
        {
            odChooser = std::make_unique<juce::FileChooser>("Import OD pedal", AudioEngine::getModelsDirectory(), "*.nam");
            odChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this, index](const juce::FileChooser& chooser)
                {
                    const auto file = chooser.getResult();
                    if (!file.existsAsFile()) return;
                    const auto asset = AssetLibrary::importAssetToLibrary(file, AssetType::Model);
                    if (asset.success && asset.managedFile.existsAsFile())
                    {
                        selectOdFile(index, asset.managedFile);
                        notifyEdited();
                        rebuildInspectorControls();
                        if (onAssetChanged) onAssetChanged();
                    }
                    if (onAssetStatus) onAssetStatus(asset.statusMessage, !asset.success);
                });
        };
        addAndMakeVisible(*load);
        genericButtons.push_back(std::move(load));
        auto setup = std::make_unique<juce::TextButton>("NAM SETUP");
        setup->onClick = [this, index] { NamSetup::show(*this, audioEngine, rigState, index + 2, {}); };
        addAndMakeVisible(*setup);
        genericButtons.push_back(std::move(setup));
        addToggleBtn("POST EQ", od.eq.load(), [&od](bool on) { od.eq.store(on); });
        auto* eq = genericButtons.back().get();
        const auto band = [this, eq, &od](const char* name, std::atomic<float>& value)
        {
            addKnob(name, -12, 12, value.load()*24-12, 0, " dB", 1, PixelPalette::emeraldMint,
                    [&value, &od, eq](float v)
                    {
                        value.store((v+12)/24);
                        od.eq.store(true);
                        eq->setToggleState(true, juce::dontSendNotification);
                    }, 0.1);
        };
        addKnob("INPUT", -18, 18, od.inputDb.load(), 0, " dB", 1, PixelPalette::textGold,
                [&od](float v){ od.inputDb.store(v); }, 0.1);
        band("BASS", od.bass);
        band("MID", od.mid);
        band("TREBLE", od.treble);
        addKnob("OUTPUT", -24, 24, od.outputDb.load(), 0, " dB", 1, PixelPalette::textGold,
                [&od](float v){ od.outputDb.store(v); }, 0.1);
    }

    void addOctaveVoicings()
    {
        struct Voicing
        {
            const char* name;
            float dry, sub2, sub, up, up2, tone, cents, swell;
            bool all;
        };
        static constexpr Voicing voices[] {
            { "12 STRINGS", 1.00f, 0.00f, 0.00f, 0.43f, 0.00f, 6100,  3,   0, false },
            { "OCT BASS",   0.64f, 0.12f, 0.90f, 0.00f, 0.00f, 2800,  0,   0, false },
            { "ORGAN",      0.56f, 0.08f, 0.58f, 0.70f, 0.32f, 3800,  4,  44, false },
            { "CATHEDRAL",  0.22f, 0.10f, 0.53f, 0.82f, 0.40f, 3150,  6, 330, true }
        };
        juce::StringArray names;
        for (const auto& voice : voices) names.add(voice.name);
        addComboBox("VOICE", names, -1, [this](int index)
        {
            const auto& v = voices[index];
            constexpr auto order = std::memory_order_relaxed;
            rigState.pogDry.store(v.dry, order);
            rigState.pogSub2Oct.store(v.sub2, order);
            rigState.pogSubOct.store(v.sub, order);
            rigState.pogOctUp.store(v.up, order);
            rigState.pogOct2Up.store(v.up2, order);
            rigState.pogToneHz.store(v.tone, order);
            rigState.pogDetune.store(v.cents, order);
            rigState.pogAttackMs.store(v.swell, order);
            rigState.pogSwellAll.store(v.all, order);
        });
        genericCombos.back()->setTextWhenNothingSelected("Load voice...");
    }

    void addNativeDriveKnobs(RigState& slot, bool isOd1, int activeModel, juce::Colour acc)
    {
        const auto start=blockSettings::driveStart(OdModel(activeModel));
        if (activeModel == static_cast<int>(OdModel::Ts8))
        {
            auto& drv = isOd1 ? slot.od1Ts8Drive : slot.ts8Drive;
            auto& ton = isOd1 ? slot.od1Ts8Tone  : slot.ts8Tone;
            auto& lvl = isOd1 ? slot.od1Ts8Level : slot.ts8Level;
            addKnob("DRIVE", 0.0, 100.0, drv.load() * 100.0, start.gain, "%", 0, acc,
                    [&drv](float v) { drv.store(v * 0.01f, std::memory_order_relaxed); });
            if (&slot == &rigState) genericKnobs.back()->bindMidi(audioEngine, rigState, isOd1 ? MidiTarget::BbGain : MidiTarget::Ts8Drive, drv);
            addKnob("TONE", 0.0, 100.0, ton.load() * 100.0, start.tone, "%", 0, acc,
                    [&ton](float v) { ton.store(v * 0.01f, std::memory_order_relaxed); });
            addKnob("LEVEL", 0.0, 100.0, lvl.load() * 100.0, start.output, "%", 0, acc,
                    [&lvl](float v) { lvl.store(v * 0.01f, std::memory_order_relaxed); });
        }
        else
        {
            auto& gn  = isOd1 ? slot.bbGain     : slot.od2BbGain;
            auto& vol = isOd1 ? slot.bbVolume   : slot.od2BbVolume;
            auto& bas = isOd1 ? slot.bbBassDb   : slot.od2BbBassDb;
            auto& trb = isOd1 ? slot.bbTrebleDb : slot.od2BbTrebleDb;
            addKnob("GAIN", 0.0, 100.0, gn.load() * 100.0, start.gain, "%", 0, acc,
                    [&gn](float v) { gn.store(v * 0.01f, std::memory_order_relaxed); });
            if (&slot == &rigState) genericKnobs.back()->bindMidi(audioEngine, rigState, isOd1 ? MidiTarget::BbGain : MidiTarget::Ts8Drive, gn);
            addKnob("VOLUME", 0.0, 100.0, vol.load() * 100.0, start.output, "%", 0, acc,
                    [&vol](float v) { vol.store(v * 0.01f, std::memory_order_relaxed); });
            addKnob("BASS", -15.0, 15.0, bas.load(), start.bass, " dB", 1, acc,
                    [&bas](float v) { bas.store(v, std::memory_order_relaxed); });
            addKnob("TREBLE", -15.0, 15.0, trb.load(), start.treble, " dB", 1, acc,
                    [&trb](float v) { trb.store(v, std::memory_order_relaxed); });
        }
    }

    void editExtra(ChainNodeType type, RigState& slot, ExtraProcessor& processor)
    {
        using N = ChainNodeType;
        auto accent = getPedalBodyColour(type);
        if (type==N::Bb && slot.od1Model.load()!=int(OdModel::Nam))
        {
            const int active=slot.od1Model.load();
            addComboBox("MODE",odMenu(),active,[&slot](int m){ chooseDrive(slot,N::Bb,m); });
            addNativeDriveKnobs(slot,true,active,accent);
            return;
        }
        if (type == N::Swell)
        {
            addKnob("ATTACK",10,3000,slot.swellAttack.load(),350," ms",0,accent,
                    [&slot](float v){ slot.swellAttack = v; },1);
            addKnob("RELEASE",10,1500,slot.swellRelease.load(),120," ms",0,accent,
                    [&slot](float v){ slot.swellRelease = v; },1);
            addKnob("SENSITIVITY",0,100,slot.swellSensitivity.load(),60,"%",0,accent,
                    [&slot](float v){ slot.swellSensitivity = v; },1);
            addKnob("CURVE",0,100,slot.swellCurve.load(),50,"%",0,accent,
                    [&slot](float v){ slot.swellCurve = v; },1);
            return;
        }
        if (type == N::Pog)
            addComboBox("FX", {"POG","Whammy","Octave"}, slot.fxMode.load(),
                [&slot,type](int i){ slot.fxMode=i; slot.enableInstance(type,slot.instanceOn.load()); });
        const int model = type==N::Bb ? slot.od1Model.load() : type==N::AmpA ? slot.ampMode.load() : 0;
        if (type==N::CabA || (type==N::AmpA && model==0) || (type==N::Bb && model==2))
        {
            const bool ir = type==N::CabA;
            const auto assetType = ir ? AssetType::IR : AssetType::Model;
            auto files = AssetLibrary::scanLibraryFolder(assetType);
            juce::StringArray names {ir ? "Built-in 2x12" : "No model"};
            int selected = 0;
            for (const auto& file : files)
            {
                names.add(AssetLibrary::getDisplayName(file,assetType));
                if (slot.instanceAsset == AssetLibrary::toPortablePath(file)) selected=names.size()-1;
            }
            addComboBox(ir ? "IR" : "NAM",names,selected,[ir,files,&slot,&processor](int i)
            {
                if (i==0)
                {
                    slot.instanceAsset.clear();
                    if (ir) { processor.cab->selectBuiltInCab(); slot.cabUseCustomIr=false; }
                    else processor.amp->clearNamModel();
                    return;
                }
                const auto file=files[i-1];
                slot.instanceAsset=AssetLibrary::toPortablePath(file);
                processor.load(file);
                if (ir) slot.cabUseCustomIr=true;
            });
        }
        blockSettings::fields(slot,type,[&](const char* key,auto& value,double lo,double hi)
        {
            using V = decltype(value.load());
            const juce::String name(key);
            if (name=="Custom") return;
            juce::StringArray choices;
            if (name=="Mode")
            {
                if (type==N::AmpA) choices=juce::StringArray{"NAM","AC30","Fender","Marshall","Fusion"};
                if (type==N::Bb)
                {
                    addComboBox("MODE",odMenu(),model,[&slot](int m){ chooseDrive(slot,N::Bb,m); });
                    return;
                }
                if (type==N::Wah) choices=juce::StringArray{"Auto","Manual"};
            }
            if (name=="Type") choices=juce::StringArray{"Dyna OTA","Optical","1176 FET","VCA"};
            if (name=="Voice") choices=juce::StringArray{"Cry","Vox","Funk"};
            if (name=="Interval") choices=juce::StringArray{"+12","+24","-12","+7","Dive"};
            if (!choices.isEmpty())
                addComboBox(name.toUpperCase(),choices,int(value.load()),[&value](int i){value.store(V(i));});
            else if constexpr (std::is_same_v<V,bool>)
                addToggleBtn(name,value.load(),[&value](bool on){value.store(on);});
            else
                addKnob(name.toUpperCase(),lo,hi,value.load(),value.load(),"",hi<=2 ? 2 : 1,accent,
                        [&value](float v){value.store(V(v));},hi<=2 ? .01 : .1);
        },slot.fxMode.load(),model);
    }

    bool inspectorReference = false;
    void rebuildInspectorControls()
    {
        inspectorReference = rigState.namReferenceActive.load();
        clearGenericInspector();
        syncInspectorHeader();

        const bool showAmp = (selectionKind == SelectionKind::Node && isAmpNode(selectedNode));
        if (realisticAmpView != nullptr)
        {
            realisticAmpView->setVisible(showAmp);
            if (showAmp)
            {
                realisticAmpView->setSlot(selectedNode == ChainNodeType::AmpB ? AmpSlotId::AmpB : AmpSlotId::AmpA);
                realisticAmpView->syncFromState();
            }
        }
        const bool showEq = selectionKind == SelectionKind::Node && selectedNode == ChainNodeType::Eq;
        eqView->setVisible(showEq);
        if (showAmp || showEq)
        {
            repaint(inspectorContentBounds);
            return;
        }

        // Per-Split Parallel Merge Mixer Inspector
        if (selectionKind == SelectionKind::Merge && selectedMergeStage >= 0 && selectedMergeStage < cachedTopology.stageCount)
        {
            const auto& m = cachedTopology.stages[static_cast<size_t>(selectedMergeStage)].merge;
            auto editMerge = [this](std::function<void(ParallelMergeConfig&)> fn)
            {
                auto topo = audioEngine.getSignalChainGraph().getCurrentTopology();
                if (selectedMergeStage >= 0 && selectedMergeStage < topo.stageCount)
                {
                    fn(topo.stages[static_cast<size_t>(selectedMergeStage)].merge);
                    cachedTopology = topo;
                    audioEngine.getSignalChainGraph().publishTopology(topo);
                }
            };

            addKnob("A/B BLEND", 0.0, 100.0, m.balance * 100.0, 50.0, "%", 0, PixelPalette::inputCyan,
                    [editMerge](float v) { editMerge([v](auto& mc) { mc.balance = v * 0.01f; }); });
            addKnob("TOP PAN", -100.0, 100.0, m.panTop * 100.0, -60.0, "%", 0, PixelPalette::emeraldMint,
                    [editMerge](float v) { editMerge([v](auto& mc) { mc.panTop = v * 0.01f; }); });
            addKnob("BOT PAN", -100.0, 100.0, m.panBottom * 100.0, 60.0, "%", 0, PixelPalette::textGold,
                    [editMerge](float v) { editMerge([v](auto& mc) { mc.panBottom = v * 0.01f; }); });
            addKnob("TOP LVL", -24.0, 12.0, m.levelTopDb, 0.0, " dB", 1, PixelPalette::emeraldMint,
                    [editMerge](float v) { editMerge([v](auto& mc) { mc.levelTopDb = v; }); });
            addKnob("BOT LVL", -24.0, 12.0, m.levelBottomDb, 0.0, " dB", 1, PixelPalette::textGold,
                    [editMerge](float v) { editMerge([v](auto& mc) { mc.levelBottomDb = v; }); });
            addToggleBtn("Phase Invert Bottom (Ø)", m.phaseInvertBottom,
                         [editMerge](bool on) { editMerge([on](auto& mc) { mc.phaseInvertBottom = on; }); });
            layoutGenericInspectorControls();
            return;
        }

        const auto acc = getPedalBodyColour(selectedNode);
        auto editorNode = cachedTopology.kind(selectedNode);
        if (isExtra(selectedNode))
        {
            editingInstance = audioEngine.getExtraProcessor(extraIndex(selectedNode));
            if (!editingInstance) return;
            if (editorNode==ChainNodeType::Eq)
            {
                auto& slot = *editingInstance->params;
                extraEqView = std::make_unique<ChainEqView>(*editingInstance->eq,slot.chainEq,[this,&slot]
                {
                    slot.instanceOn=slot.chainEq.enabled.load();
                    notifyEdited();
                    repaint(canvasBounds);
                });
                extraEqView->setBounds(inspectorContentBounds);
                addAndMakeVisible(*extraEqView);
                return;
            }
            if (editorNode!=ChainNodeType::Mod && editorNode!=ChainNodeType::Reverb && editorNode!=ChainNodeType::Delay)
            {
                editExtra(editorNode,*editingInstance->params,*editingInstance);
                layoutGenericInspectorControls();
                return;
            }
        }
        auto& effect = editingInstance ? *editingInstance->params : rigState;
        if (selectedNode == ChainNodeType::Pog)
        {
            const int mode = fxSelection();
            if (cachedTopology.contains(ChainNodeType::Whammy))
                addComboBox("FX", { "POG", "OCTAVE" }, mode == 2 ? 1 : 0,
                            [this](int i) { selectFx(i * 2, isNodeEngaged(ChainNodeType::Pog)); });
            else
                addComboBox("FX", { "POG", "WHAMMY", "OCTAVE" }, mode,
                            [this](int i) { selectFx(i, isNodeEngaged(ChainNodeType::Pog)); });

            if (mode == 1) editorNode = ChainNodeType::Whammy;
            if (mode == 2)
            {
                addKnob("DRY", 0.0, 100.0, rigState.octaveDry.load() * 100.0, 85.0, "%", 0, acc,
                        [this](float v) { rigState.octaveDry.store(v * 0.01f, std::memory_order_relaxed); });
                addKnob("OCT -1", 0.0, 100.0, rigState.octaveSub.load() * 100.0, 70.0, "%", 0, acc,
                        [this](float v) { rigState.octaveSub.store(v * 0.01f, std::memory_order_relaxed); });
                addKnob("OCT -2", 0.0, 100.0, rigState.octaveSub2.load() * 100.0, 15.0, "%", 0, acc,
                        [this](float v) { rigState.octaveSub2.store(v * 0.01f, std::memory_order_relaxed); });
                addKnob("TONE", 0.0, 100.0, rigState.octaveTone.load() * 100.0, 45.0, "%", 0, acc,
                        [this](float v) { rigState.octaveTone.store(v * 0.01f, std::memory_order_relaxed); });
                layoutGenericInspectorControls();
                return;
            }
        }
        switch (editorNode)
        {
            case ChainNodeType::Gate:
                addKnob("THRESH", -80.0, -10.0, rigState.gateThresholdDb.load(), -54.0, " dB", 1, acc,
                        [this](float v) { rigState.gateThresholdDb.store(v, std::memory_order_relaxed); });
                addKnob("HOLD", 0.0, 500.0, rigState.gateHoldMs.load(), 60.0, " ms", 0, acc,
                        [this](float v) { rigState.gateHoldMs.store(v, std::memory_order_relaxed); });
                addKnob("RELEASE", 10.0, 1000.0, rigState.gateReleaseMs.load(), 160.0, " ms", 0, acc,
                        [this](float v) { rigState.gateReleaseMs.store(v, std::memory_order_relaxed); });
                addToggleBtn(inspectorReference ? "REF: HPF OFF" : "80 Hz HPF",
                             !inspectorReference && rigState.hpf80Enabled.load(),
                             [this](bool on) { rigState.hpf80Enabled.store(on, std::memory_order_relaxed); });
                genericButtons.back()->setEnabled(!inspectorReference);
                break;

            case ChainNodeType::Comp:
                addComboBox("MODE", { "DYNA / OTA", "OPTICAL", "1176 FET", "VCA STUDIO" },
                           std::clamp(rigState.compType.load(), 0, 3),
                           [this](int m) { rigState.compType.store(m, std::memory_order_relaxed); syncInspectorHeader(); });
                addKnob("SUST / COMP", 0.0, 100.0, rigState.compSustain.load() * 100.0, 45.0, "%", 0, acc,
                        [this](float v) { rigState.compSustain.store(v * 0.01f, std::memory_order_relaxed); });
                genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::CompSustain, rigState.compSustain);
                addKnob("ATTACK", 0.1, 80.0, rigState.compAttackMs.load(), 15.0, " ms", 1, acc,
                        [this](float v) { rigState.compAttackMs.store(v, std::memory_order_relaxed); });
                addKnob("RELEASE", 30.0, 800.0, rigState.compReleaseMs.load(), 140.0, " ms", 0, acc,
                        [this](float v) { rigState.compReleaseMs.store(v, std::memory_order_relaxed); });
                addKnob("TONE", -6.0, 6.0, rigState.compToneDb.load(), 0.0, " dB", 1, acc,
                        [this](float v) { rigState.compToneDb.store(v, std::memory_order_relaxed); });
                addKnob("BLEND", 0.0, 100.0, rigState.compBlend.load() * 100.0, 65.0, "%", 0, acc,
                        [this](float v) { rigState.compBlend.store(v * 0.01f, std::memory_order_relaxed); });
                addKnob("LEVEL", -12.0, 18.0, rigState.compLevelDb.load(), 0.0, " dB", 1, acc,
                        [this](float v) { rigState.compLevelDb.store(v, std::memory_order_relaxed); });
                addToggleBtn("AUTO REL", rigState.compAutoRelease.load(),
                             [this](bool on) { rigState.compAutoRelease.store(on, std::memory_order_relaxed); });
                break;

            case ChainNodeType::Pog:
                addKnob("DRY", 0.0, 100.0, rigState.pogDry.load() * 100.0, 100.0, "%", 0, acc,
                        [this](float v) { rigState.pogDry.store(v * 0.01f, std::memory_order_relaxed); });
                genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::PogDry, rigState.pogDry);
                addKnob("SUB -2", 0.0, 100.0, rigState.pogSub2Oct.load() * 100.0, 0.0, "%", 0, acc,
                        [this](float v) { rigState.pogSub2Oct.store(v * 0.01f, std::memory_order_relaxed); });
                genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::PogSub2, rigState.pogSub2Oct);
                addKnob("SUB -1", 0.0, 100.0, rigState.pogSubOct.load() * 100.0, 35.0, "%", 0, acc,
                        [this](float v) { rigState.pogSubOct.store(v * 0.01f, std::memory_order_relaxed); });
                genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::PogSub, rigState.pogSubOct);
                addKnob("OCT +1", 0.0, 100.0, rigState.pogOctUp.load() * 100.0, 55.0, "%", 0, acc,
                        [this](float v) { rigState.pogOctUp.store(v * 0.01f, std::memory_order_relaxed); });
                genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::PogUp1, rigState.pogOctUp);
                addKnob("+2 OCT", 0.0, 100.0, rigState.pogOct2Up.load() * 100.0, 25.0, "%", 0, acc,
                        [this](float v) { rigState.pogOct2Up.store(v * 0.01f, std::memory_order_relaxed); });
                genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::PogUp2, rigState.pogOct2Up);
                addKnob("TONE", 800.0, 14000.0, rigState.pogToneHz.load(), 4500.0, " Hz", 0, acc,
                        [this](float v) { rigState.pogToneHz.store(v, std::memory_order_relaxed); }, 1.0);
                addKnob("DETUNE", 0.0, 15.0, rigState.pogDetune.load(), 0.0, " ct", 1, acc,
                        [this](float v) { rigState.pogDetune.store(v, std::memory_order_relaxed); }, 0.1);
                genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::PogDetune, rigState.pogDetune, 1.0);
                addOctaveVoicings();
                addComboBox("MODE", { "SWELL WET", "SWELL ALL" }, rigState.pogSwellAll.load() ? 1 : 0,
                           [this](int i) { rigState.pogSwellAll.store(i != 0, std::memory_order_relaxed); });
                addKnob("SWELL", 0.0, 800.0, rigState.pogAttackMs.load(), 0.0, " ms", 0, acc,
                        [this](float v) { rigState.pogAttackMs.store(v, std::memory_order_relaxed); }, 1.0);
                genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::PogAttack, rigState.pogAttackMs, 1.0);
                break;

            case ChainNodeType::Whammy:
                addComboBox("MODE", { "+1 Oct", "+2 Oct", "-1 Oct", "+5th", "Dive" }, rigState.whammyMode.load(),
                           [this](int i) { rigState.whammyMode.store(i, std::memory_order_relaxed); });
                addKnob("TREADLE", 0.0, 100.0, rigState.whammyPosition.load() * 100.0, 0.0, "%", 0, acc,
                        [this](float v) { rigState.whammyPosition.store(v * 0.01f, std::memory_order_relaxed); });
                genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::WhammyTreadle, rigState.whammyPosition);
                addKnob("MIX", 0.0, 100.0, rigState.whammyMix.load() * 100.0, 100.0, "%", 0, acc,
                        [this](float v) { rigState.whammyMix.store(v * 0.01f, std::memory_order_relaxed); });
                genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::WhammyMix, rigState.whammyMix);
                break;

            case ChainNodeType::Wah:
                addComboBox("MODE", { "Auto-Wah", "Manual Wah" }, rigState.wahMode.load(),
                           [this](int i) { rigState.wahMode.store(i, std::memory_order_relaxed); });
                addKnob("POSITION", 0.0, 100.0, rigState.wahPosition.load() * 100.0, 50.0, "%", 0, acc,
                        [this](float v) { rigState.wahPosition.store(v * 0.01f, std::memory_order_relaxed); });
                genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::WahPosition, rigState.wahPosition);
                addKnob("SENS", 0.0, 100.0, rigState.wahSensitivity.load() * 100.0, 55.0, "%", 0, acc,
                        [this](float v) { rigState.wahSensitivity.store(v * 0.01f, std::memory_order_relaxed); });
                addKnob("RES / Q", 0.0, 100.0, rigState.wahResonance.load() * 100.0, 55.0, "%", 0, acc,
                        [this](float v) { rigState.wahResonance.store(v * 0.01f, std::memory_order_relaxed); });
                addKnob("MIX", 0.0, 100.0, rigState.wahMix.load() * 100.0, 85.0, "%", 0, acc,
                        [this](float v) { rigState.wahMix.store(v * 0.01f, std::memory_order_relaxed); });
                break;

            case ChainNodeType::Bb:
            case ChainNodeType::Ts8:
            {
                const bool isOd1 = (selectedNode == ChainNodeType::Bb);
                const int activeModel = std::clamp((isOd1 ? rigState.od1Model : rigState.od2Model).load(), 0, lastOdModel);

                addComboBox("MODE", odMenu(), activeModel, [this, isOd1](int m)
                {
                    chooseDrive(rigState,isOd1 ? ChainNodeType::Bb : ChainNodeType::Ts8,m);
                });
                if (activeModel == int(OdModel::Nam))
                    addOdNamControls(isOd1 ? 0 : 1);
                else addNativeDriveKnobs(rigState,isOd1,activeModel,acc);
                break;
            }

            case ChainNodeType::SoloBoost:
                addKnob("SOLO BOOST", 0.0, 6.0, rigState.soloBoostDb.load(), 0.0, " dB", 1, acc,
                        [this](float v) { rigState.soloBoostDb.store(v, std::memory_order_relaxed); });
                break;

            case ChainNodeType::CabA:
            case ChainNodeType::CabB:
                cabEditingSlotB = (selectedNode == ChainNodeType::CabB);
                setCabIrBarVisible(true);
                cabBuiltInBtn.setButtonText("2x12");
                refreshCabIrList();

                addKnob(inspectorReference ? "REF LOW" : "LO CUT", 20.0, 250.0,
                        inspectorReference ? 45.f : (cabEditingSlotB ? rigState.cabBLowCutHz : rigState.cabLowCutHz).load(), 80.0, " Hz", 0, PixelPalette::cabCopper,
                        [this](float v) { (cabEditingSlotB ? rigState.cabBLowCutHz : rigState.cabLowCutHz).store(v, std::memory_order_relaxed); }, 0.1);
                genericKnobs.back()->setEnabled(!inspectorReference);
                addKnob(inspectorReference ? "REF HIGH" : "HI CUT", 3000.0, 18000.0,
                        inspectorReference ? 12000.f : (cabEditingSlotB ? rigState.cabBHighCutHz : rigState.cabHighCutHz).load(), 8500.0, " Hz", 0, PixelPalette::cabCopper,
                        [this](float v) { (cabEditingSlotB ? rigState.cabBHighCutHz : rigState.cabHighCutHz).store(v, std::memory_order_relaxed); }, 1.0);
                genericKnobs.back()->setEnabled(!inspectorReference);
                addKnob("CAB LVL", -12.0, 12.0, (cabEditingSlotB ? rigState.cabBOutputDb : rigState.cabOutputDb).load(), 12.0, " dB", 1, PixelPalette::cabSilver,
                        [this](float v) { (cabEditingSlotB ? rigState.cabBOutputDb : rigState.cabOutputDb).store(v, std::memory_order_relaxed); });
                addToggleBtn("Full IR", audioEngine.getCabSection().isFullIrLengthMode(),
                             [this](bool on)
                             {
                                 rigState.cabFullIrLength.store(on, std::memory_order_relaxed);
                                 audioEngine.getCabSection().setFullIrLengthMode(on);
                             });
                {
                    auto align = std::make_unique<juce::TextButton>("IR ALIGN");
                    align->onClick = [this] { analyseIr(); };
                    addAndMakeVisible(*align);
                    genericButtons.push_back(std::move(align));
                    const int stage = irStage(cachedTopology);
                    if (stage >= 0 && cachedTopology.stages[size_t(stage)].merge.irPair != 0)
                    {
                        auto clear = std::make_unique<juce::TextButton>("RESET ALIGN");
                        clear->onClick = [safe = juce::Component::SafePointer<ChainEditorView>(this)]
                        {
                            juce::MessageManager::callAsync([safe]
                            {
                                if (!safe) return;
                                auto graph = safe->audioEngine.getSignalChainGraph().getCurrentTopology();
                                const int index = irStage(graph);
                                if (index < 0) return;
                                auto& m = graph.stages[size_t(index)].merge;
                                m.irDelayMs = 0; m.irFlipB = false; m.irPair = 0;
                                safe->publishAndRefresh(graph);
                            });
                        };
                        addAndMakeVisible(*clear);
                        genericButtons.push_back(std::move(clear));
                    }
                }
                break;

            case ChainNodeType::Mod:
            case ChainNodeType::Mod2:
            {
                const bool s2 = (selectedNode == ChainNodeType::Mod2);
                auto& modeA  = s2 ? effect.mod2Mode   : effect.modMode;
                auto& rateA  = s2 ? effect.mod2RateHz : effect.modRateHz;
                auto& depA   = s2 ? effect.mod2Depth  : effect.modDepth;
                auto& toneA  = s2 ? effect.mod2Tone   : effect.modTone;
                auto& mixA   = s2 ? effect.mod2Mix    : effect.modMix;
                addComboBox("MODE", { "Chorus", "Harm Trem", "Opt Trem", "MicroPitch", "Phaser" }, modeA.load(),
                           [&modeA](int i) { modeA.store(i, std::memory_order_relaxed); });
                auto& sub = s2 ? effect.mod2Subdiv : effect.modSubdiv;
                const bool micro = modeA.load() == static_cast<int>(ModMode::MicroPitch);
                if (addGlobalBpmCheck(s2 ? effect.mod2Sync : effect.modSync))
                    addComboBox("SUBDIV", { "1/2", "1/4", "1/8", ".1/8", "1/16" }, sub.load(),
                                [&sub](int i) { sub.store(i); });
                else if (micro)
                {
                    const double spreadMs = 4 + 21 * std::log(std::clamp(rateA.load(), 0.15f, 8.f) / 0.15) / std::log(8 / 0.15);
                    addKnob("SPREAD", 4, 25, spreadMs, s2 ? 9.8 : 11.7, " ms", 1, acc,
                            [&rateA](float v) { rateA.store(0.15f * std::pow(8.f / 0.15f, (v - 4) / 21.f)); }, 0.1);
                }
                else
                    addKnob("RATE", 0.15, 8.0, rateA.load(), s2 ? 0.45 : 0.65, " Hz", 2, acc,
                            [&rateA](float v) { rateA.store(v, std::memory_order_relaxed); });
                addKnob(micro ? "DETUNE" : "DEPTH", 0.0, 100.0, depA.load() * 100.0, 55.0, "%", 0, acc,
                        [&depA](float v) { depA.store(v * 0.01f, std::memory_order_relaxed); });
                if (&depA == &rigState.modDepth) genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::ModDepth, depA);
                addKnob("TONE / RES", 0.0, 100.0, toneA.load() * 100.0, 60.0, "%", 0, acc,
                        [&toneA](float v) { toneA.store(v * 0.01f, std::memory_order_relaxed); });
                addKnob("MIX", 0.0, 100.0, mixA.load() * 100.0, 50.0, "%", 0, acc,
                        [&mixA](float v) { mixA.store(v * 0.01f, std::memory_order_relaxed); });
                if (&mixA == &rigState.modMix) genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::ModMix, mixA);
                break;
            }

            case ChainNodeType::Delay:
            case ChainNodeType::Delay2:
            {
                const bool s2 = (selectedNode == ChainNodeType::Delay2);
                auto& modeA = s2 ? effect.delay2Mode     : effect.delayMode;
                auto& subA  = s2 ? effect.delay2Subdiv   : effect.delaySubdiv;
                auto& subB  = s2 ? effect.delay2SubdivB  : effect.delaySubdivB;
                auto& tmA   = s2 ? effect.delay2TimeAMs  : effect.delayTimeAMs;
                auto& tmB   = s2 ? effect.delay2TimeBMs  : effect.delayTimeBMs;
                auto& fbA   = s2 ? effect.delay2Feedback : effect.delayFeedback;
                auto& mixA  = s2 ? effect.delay2Mix      : effect.delayMix;
                auto& modA  = s2 ? effect.delay2Mod      : effect.delayMod;
                auto& spdA  = s2 ? effect.delay2Spread   : effect.delaySpread;
                auto& loA   = s2 ? effect.delay2LowCutHz : effect.delayLowCutHz;
                auto& hiA   = s2 ? effect.delay2HighCutHz: effect.delayHighCutHz;
                auto& dckA  = s2 ? effect.delay2Ducking  : effect.delayDucking;
                auto& trA   = s2 ? effect.delay2Trails   : effect.delayTrails;

                addComboBox("MODE", { "Dual Stereo", "Digital", "Analog BBD", "Tape Echo",
                             "Multi-Head", "Ping-Pong", "Ducking", "Reverse" },
                           std::clamp(modeA.load(), 0, 7),
                           [&modeA](int i) { modeA.store(i, std::memory_order_relaxed); });
                addToggleBtn("Trails", trA.load(), [&trA](bool on) { trA.store(on, std::memory_order_relaxed); });

                auto& sync = s2 ? effect.delay2Sync : effect.delaySync;
                const bool dual = modeA.load() == static_cast<int>(DelayMode::DualStereo);
                if (addGlobalBpmCheck(sync))
                {
                    juce::StringArray rhythm;
                    for (int i = 1; i < static_cast<int>(DelaySubdivision::Count); ++i)
                        rhythm.add(getDelaySubdivName(i));
                    addComboBox(dual ? "SUBDIV A" : "SUBDIV", rhythm,
                                (subA.load() > 0 ? subA.load() : static_cast<int>(DelaySubdivision::Eighth)) - 1,
                                [&subA](int i) { subA.store(i + 1); });
                    if (dual)
                        addComboBox("SUBDIV B", rhythm,
                                    (subB.load() > 0 ? subB.load() : static_cast<int>(DelaySubdivision::Quarter)) - 1,
                                    [&subB](int i) { subB.store(i + 1); });
                }
                else
                {
                    addKnob(dual ? "TIME A" : "TIME", 20, 2000, tmA.load(), s2 ? 500 : 375, " ms", 0, acc,
                            [&tmA](float v) { tmA.store(v); }, 1.0);
                    if (dual)
                        addKnob("TIME B", 20, 2000, tmB.load(), s2 ? 375 : 500, " ms", 0, acc,
                                [&tmB](float v) { tmB.store(v); }, 1.0);
                }

                addKnob("FEEDBACK", 0.0, 95.0, fbA.load() * 100.0, 42.0, "%", 0, acc,
                        [&fbA](float v) { fbA.store(v * 0.01f, std::memory_order_relaxed); });
                if (&fbA == &rigState.delayFeedback) genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::DelayFeedback, fbA);
                addKnob("MIX", 0.0, 100.0, mixA.load() * 100.0, 30.0, "%", 0, acc,
                        [&mixA](float v) { mixA.store(v * 0.01f, std::memory_order_relaxed); });
                if (&mixA == &rigState.delayMix) genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::DelayMix, mixA);
                addKnob("MOD", 0.0, 100.0, modA.load() * 100.0, 28.0, "%", 0, acc,
                        [&modA](float v) { modA.store(v * 0.01f, std::memory_order_relaxed); });
                addKnob("SPREAD", 0.0, 100.0, spdA.load() * 100.0, 85.0, "%", 0, acc,
                        [&spdA](float v) { spdA.store(v * 0.01f, std::memory_order_relaxed); });
                addKnob("DUCK", 0.0, 100.0, dckA.load() * 100.0, 0.0, "%", 0, acc,
                        [&dckA](float v) { dckA.store(v * 0.01f, std::memory_order_relaxed); });
                addKnob("LO CUT", 40.0, 600.0, loA.load(), 140.0, " Hz", 0, acc,
                        [&loA](float v) { loA.store(v, std::memory_order_relaxed); });
                addKnob("HI CUT", 1500.0, 16000.0, hiA.load(), 5500.0, " Hz", 0, acc,
                        [&hiA](float v) { hiA.store(v, std::memory_order_relaxed); });
                break;
            }

            case ChainNodeType::Reverb:
            case ChainNodeType::Reverb2:
            {
                const bool s2 = (selectedNode == ChainNodeType::Reverb2);
                auto& modeA = s2 ? effect.reverb2Mode       : effect.reverbMode;
                auto& preA  = s2 ? effect.reverb2PreDelayMs : effect.reverbPreDelayMs;
                auto& decA  = s2 ? effect.reverb2Decay      : effect.reverbDecay;
                auto& toneA = s2 ? effect.reverb2Tone       : effect.reverbTone;
                auto& modA  = s2 ? effect.reverb2Mod        : effect.reverbMod;
                auto& dripA = s2 ? effect.reverb2Drip       : effect.reverbDrip;
                auto& shimA = s2 ? effect.reverb2Shimmer    : effect.reverbShimmer;
                auto& dckA  = s2 ? effect.reverb2Ducking    : effect.reverbDucking;
                auto& mixA  = s2 ? effect.reverb2Mix        : effect.reverbMix;
                auto& trA   = s2 ? effect.reverb2Trails     : effect.reverbTrails;
                auto& frzA  = s2 ? effect.reverb2Freeze     : effect.reverbFreeze;

                static constexpr int kUiToEnum[] = {
                    static_cast<int>(ReverbMode::Hex),
                    static_cast<int>(ReverbMode::Codex),
                    static_cast<int>(ReverbMode::Supernova),
                    static_cast<int>(ReverbMode::Spring),
                    static_cast<int>(ReverbMode::Cloud),
                    static_cast<int>(ReverbMode::Shimmer),
                    static_cast<int>(ReverbMode::Plate),
                    static_cast<int>(ReverbMode::Hall),
                    static_cast<int>(ReverbMode::TightRoom)
                };
                const int curEnum = std::clamp(modeA.load(), 0, lastReverbMode);
                int curUiIdx = 6;
                for (int k = 0; k <= lastReverbMode; ++k)
                    if (kUiToEnum[k] == curEnum) { curUiIdx = k; break; }

                addComboBox("MODE", { "HEX", "Codex", "Supernova", "Spring", "Cloud", "Shimmer", "Plate", "Hall", "Room" }, curUiIdx,
                           [&modeA, &shimA](int uiIdx)
                           {
                               const int nextMode = kUiToEnum[std::clamp(uiIdx, 0, lastReverbMode)];
                               modeA.store(nextMode, std::memory_order_relaxed);
                               if (nextMode == static_cast<int>(ReverbMode::Supernova) && shimA.load(std::memory_order_relaxed) < 0.50f)
                                   shimA.store(0.60f, std::memory_order_relaxed);
                           });
                addToggleBtn("Trails", trA.load(), [&trA](bool on) { trA.store(on, std::memory_order_relaxed); });
                addToggleBtn("FREEZE", frzA.load(), [&frzA](bool on) { frzA.store(on, std::memory_order_relaxed); });
                auto& voices = s2 ? effect.shimmer2 : effect.shimmer;
                if (curEnum == static_cast<int>(ReverbMode::Shimmer))
                {
                    juce::StringArray intervals;
                    for (int semitones = -12; semitones <= 24; ++semitones)
                    {
                        auto name = juce::String(semitones > 0 ? "+" : "") + juce::String(semitones) + " st";
                        if (semitones == 0) name = "Unison";
                        if (semitones == 7) name = "+7 Fifth";
                        if (semitones == 12) name = "+12 Oct";
                        if (semitones == 19) name = "+19 Oct + 5th";
                        if (semitones == 24) name = "+24 Two Oct";
                        intervals.add(name);
                    }
                    addComboBox("PITCH A", intervals, voices.pitchA.load() + 12,
                                [&voices](int i) { voices.pitchA.store(i - 12); });
                    addComboBox("PITCH B", intervals, voices.pitchB.load() + 12,
                                [&voices](int i) { voices.pitchB.store(i - 12); });
                }
                const bool isHex=curEnum==int(ReverbMode::Hex);
                if (isHex || curEnum == static_cast<int>(ReverbMode::Codex))
                {
                    auto edit = std::make_unique<juce::TextButton>(isHex ? "HEX +" : "CODEX +");
                    edit->setColour(juce::TextButton::buttonColourId, juce::Colour(0xff203750));
                    edit->setColour(juce::TextButton::textColourOffId, juce::Colour(0xffffce89));
                    edit->onClick = [this, s2] { if (onOpenCodex) onOpenCodex(s2,editingInstance ? editingInstance->params : nullptr); };
                    addAndMakeVisible(*edit);
                    genericButtons.push_back(std::move(edit));
                }

                addKnob("PRE-DLY", 0.0, 250.0, preA.load(), 28.0, " ms", 0, acc,
                        [&preA](float v) { preA.store(v, std::memory_order_relaxed); });
                addKnob("DECAY", 0.0, 100.0, decA.load() * 100.0, 58.0, "%", 0, acc,
                        [&decA](float v) { decA.store(v * 0.01f, std::memory_order_relaxed); });
                if (&decA == &rigState.reverbDecay) genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::ReverbDecay, decA);
                addKnob("TONE", 0.0, 100.0, toneA.load() * 100.0, 55.0, "%", 0, acc,
                        [&toneA](float v) { toneA.store(v * 0.01f, std::memory_order_relaxed); });
                addKnob("MOD", 0.0, 100.0, modA.load() * 100.0, 35.0, "%", 0, acc,
                        [&modA](float v) { modA.store(v * 0.01f, std::memory_order_relaxed); });
                if (curEnum == static_cast<int>(ReverbMode::Spring))
                    addKnob("DRIP", 0.0, 100.0, dripA.load() * 100.0, 48.0, "%", 0, acc,
                            [&dripA](float v) { dripA.store(v * 0.01f, std::memory_order_relaxed); });
                if (curEnum == static_cast<int>(ReverbMode::Shimmer) || curEnum == static_cast<int>(ReverbMode::Supernova)
                    || curEnum == static_cast<int>(ReverbMode::Codex))
                {
                    addKnob("SHIM", 0.0, 100.0, shimA.load() * 100.0,
                            curEnum == static_cast<int>(ReverbMode::Supernova) ? 60.0 : 35.0, "%", 0, acc,
                            [&shimA](float v) { shimA.store(v * 0.01f, std::memory_order_relaxed); });
                    if (&shimA == &rigState.reverbShimmer) genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::ReverbShimmer, shimA);
                }
                if (curEnum == static_cast<int>(ReverbMode::Shimmer))
                {
                    addKnob("A/B BLEND", 0, 100, voices.balance.load() * 100, 24, "%", 0, acc,
                            [&voices](float v) { voices.balance.store(v * 0.01f); });
                    addKnob("REGEN", 0, 100, voices.regen.load() * 100, 55, "%", 0, acc,
                            [&voices](float v) { voices.regen.store(v * 0.01f); });
                    addKnob("BRIGHT", 0, 100, voices.colour.load() * 100, 52, "%", 0, acc,
                            [&voices](float v) { voices.colour.store(v * 0.01f); });
                }
                addKnob("DUCK", 0.0, 100.0, dckA.load() * 100.0, 0.0, "%", 0, acc,
                        [&dckA](float v) { dckA.store(v * 0.01f, std::memory_order_relaxed); });
                addKnob("MIX", 0.0, 100.0, mixA.load() * 100.0,
                        curEnum == static_cast<int>(ReverbMode::Supernova) ? 50.0 : 34.0, "%", 0, acc,
                        [&mixA](float v) { mixA.store(v * 0.01f, std::memory_order_relaxed); });
                if (&mixA == &rigState.reverbMix) genericKnobs.back()->bindMidi(audioEngine, rigState, MidiTarget::ReverbMix, mixA);
                if (curEnum == static_cast<int>(ReverbMode::Supernova) && !genericKnobs.empty())
                {
                    genericKnobs.back()->setCustomTextFormatter(
                        [](double knobPct) -> juce::String
                        {
                            const float eff = computeSupernovaEffectiveMix(static_cast<float>(knobPct * 0.01)) * 100.0f;
                            return juce::String(juce::roundToInt(eff)) + "%";
                        },
                        [](double displayPct) -> double
                        {
                            return static_cast<double>(invertSupernovaEffectiveMix(static_cast<float>(displayPct * 0.01)) * 100.0f);
                        });
                }
                break;
            }

            default:
                break;
        }

        layoutGenericInspectorControls();
    }

    void layoutGenericInspectorControls()
    {
        heroFootswitchBounds = {};
        heroCabArtBounds     = {};
        if (inspectorContentBounds.isEmpty()) return;

        const bool isCab = (selectionKind == SelectionKind::Node && isCabNode(selectedNode));
        const bool isPedal = (selectionKind == SelectionKind::Node && !isCab
                              && !isAmpNode(selectedNode)
                              && cachedTopology.kind(selectedNode) != ChainNodeType::Eq);
        const int numK = static_cast<int>(genericKnobs.size());
        const auto available = inspectorContentBounds.reduced(12, 4).withTrimmedTop(isPedal ? 10 : 2);
        const int selectorWidth = static_cast<int>(genericCombos.size()) * 204 + 68;
        const int buttonWidth = static_cast<int>(genericButtons.size()) * 131 + 76;
        const int pedalLeftCol = isPedal ? 78 : 0;
        const int cabArtCol = isCab ? 320 : 0;
        const int desiredWidth = std::max({ isCab ? (cabArtCol + 620) : 760,
                                            numK * 144 + 68 + pedalLeftCol + cabArtCol,
                                            selectorWidth + pedalLeftCol + cabArtCol,
                                            buttonWidth + pedalLeftCol + cabArtCol });
        const int boxW = std::min(available.getWidth(), std::min(desiredWidth, 1260));
        const int boxH = std::min(available.getHeight(), isCab ? 372 : 392);
        heroEnclosureBounds = available.withSizeKeepingCentre(boxW, boxH);
        repaint(inspectorContentBounds);

        // Apply authentic boutique hardware knob style & high-contrast silkscreen ink per pedal/cab finish
        const auto pStyle = getHeroPedalVisual();
        const auto inkCol = pStyle.inkColour;
        const auto knobSt = isCab
            ? StudioHardwareKnob::Style::BrassPlexi
            : (isPedal ? StudioHardwareKnob::Style::KnurledAluminum : StudioHardwareKnob::Style::SkirtedAmp);
        for (auto& k : genericKnobs)
        {
            k->setStyle(knobSt);
            k->setDialInkColour(inkCol);
            k->setShowScaleNumbers(true);
        }
        for (auto& l : genericLabels)
            l->setColour(juce::Label::textColourId, inkCol);
        for (auto& cl : genericComboLabels)
            cl->setColour(juce::Label::textColourId, inkCol.withAlpha(0.92f));

        auto area = heroEnclosureBounds.reduced(std::min(22, boxW / 12), std::min(14, boxH / 14));
        if (isPedal)
            area.removeFromBottom(24);
        else if (isCab)
            area.removeFromBottom(12);

        if (isCab && boxW >= 540)
        {
            const int cabSide = std::min({ area.getHeight() + 12, 344, boxW / 3 + 64 });
            heroCabArtBounds = juce::Rectangle<int>(heroEnclosureBounds.getX() + 12,
                                                    heroEnclosureBounds.getCentreY() - cabSide / 2,
                                                    cabSide, cabSide);
            area.setLeft(heroCabArtBounds.getRight() + 18);
        }
        else if (isPedal && boxW >= 360)
        {
            auto leftDeck = area.removeFromLeft(62);
            area.removeFromLeft(8);
            const int swSz = 44;
            heroFootswitchBounds = juce::Rectangle<int>(leftDeck.getCentreX() - swSz / 2,
                                                        leftDeck.getBottom() - swSz - 2,
                                                        swSz, swSz);
        }

        if (isCab && cabIrCombo.isVisible())
        {
            auto irRow = area.removeFromTop(30);
            cabBuiltInBtn.setBounds(irRow.removeFromRight(62));
            irRow.removeFromRight(4);
            cabRefreshBtn.setBounds(irRow.removeFromRight(44));
            irRow.removeFromRight(4);
            cabLoadBtn.setBounds(irRow.removeFromRight(84));
            irRow.removeFromRight(8);

            cabIrCombo.setBounds(irRow);
            area.removeFromTop(8);
        }

        if (!genericButtons.empty())
        {
            auto btnRow = area.removeFromTop(30);
            const int n = static_cast<int>(genericButtons.size());
            const int bw = std::min(126, (btnRow.getWidth() - (n - 1) * 5) / std::max(1, n));
            const int totW = n * bw + (n - 1) * 5;
            int bx = btnRow.getCentreX() - totW / 2;
            for (int i = 0; i < n; ++i)
            {
                genericButtons[static_cast<size_t>(i)]->setBounds(bx, btnRow.getY(), bw, btnRow.getHeight());
                bx += bw + 5;
            }
            area.removeFromTop(8);
        }

        if (!genericCombos.empty())
        {
            auto comboRow = area.removeFromTop(26);
            const int nc = static_cast<int>(genericCombos.size());
            const int itemW = std::min(nc == 1 ? 390 : 190, std::max(0, comboRow.getWidth() - (nc - 1) * 14) / nc);
            const int labelW = std::min(66, itemW / 3);
            const int labelGap = std::min(4, itemW - labelW);
            const int totW = nc * itemW + (nc - 1) * 14;
            int cx = comboRow.getCentreX() - totW / 2;
            for (int i = 0; i < nc; ++i)
            {
                genericComboLabels[static_cast<size_t>(i)]->setBounds(cx, comboRow.getY(), labelW, comboRow.getHeight());
                genericCombos[static_cast<size_t>(i)]->setBounds(cx + labelW + labelGap, comboRow.getY(),
                                                                  itemW - labelW - labelGap, comboRow.getHeight());
                cx += itemW + 14;
            }
            area.removeFromTop(8);
        }

        if (numK > 0)
        {
            constexpr int labelHeight = 18;
            const int columns = std::min(numK, std::max(1, area.getWidth() / 76));
            const int rows = (numK + columns - 1) / columns;
            const int cellW = std::min(148, area.getWidth() / columns);
            const int cellH = std::min(148, area.getHeight() / rows);
            auto grid = area.withSizeKeepingCentre(columns * cellW, rows * cellH);
            // When the enclosure is tall with a single row of knobs, lift knobs slightly toward the upper clean metal band so the lower-right artwork shines!
            if (isPedal && rows == 1 && area.getHeight() > cellH + 36)
                grid.setY(area.getY() + std::min(18, (area.getHeight() - cellH) / 4));
            for (int start = 0; start < numK; start += columns)
            {
                const int count = std::min(columns, numK - start);
                auto row = grid.removeFromTop(cellH).withSizeKeepingCentre(count * cellW, cellH);
                for (int i = start; i < start + count; ++i)
                {
                    auto cell = row.removeFromLeft(cellW);
                    genericLabels[static_cast<size_t>(i)]->setBounds(cell.removeFromTop(labelHeight));
                    const int side = std::max(0, std::min({ 120, cellW - 8, cell.getHeight() }));
                    genericKnobs[static_cast<size_t>(i)]->setBounds(cell.withSizeKeepingCentre(side, side));
                }
            }
        }
    }

    struct HeroPedalVisual
    {
        juce::String   pngFile;
        juce::String   brandTitle;
        juce::String   subTitle;
        juce::Colour   tintColour   { juce::Colours::transparentBlack };
        float          tintAlpha    { 0.0f };
        juce::Colour   inkColour    { 0xFFF2F6FA };
        juce::Colour   ledColour    { 0xFF22C55E };
        CorpsId        artCorps     { CorpsId::Green };
        CorpsIconShape artShape     { CorpsIconShape::Lantern };
        float          artOpacity   { 0.16f };
        bool           lightSurface { false };
        bool           isCab        { false };
        bool           isPedal      { false };
    };

    HeroPedalVisual getHeroPedalVisual() const
    {
        HeroPedalVisual v;
        if (selectionKind != SelectionKind::Node)
            return v;

        const auto kind = cachedTopology.kind(selectedNode);
        const auto& eff = editingInstance ? *editingInstance->params : rigState;
        if (isCabNode(selectedNode))
        {
            v.isCab      = true;
            v.pngFile    = "cab_4x12_marshall.png";
            v.brandTitle = "LANTERN 4x12";
            v.subTitle   = (kind == ChainNodeType::CabB) ? "CAB B  •  4x12 IMPULSE" : "CAB A  •  4x12 IMPULSE";
            v.inkColour  = juce::Colour(0xFFF3E8D0);
            v.ledColour  = juce::Colour(0xFFF59E0B);
            return v;
        }

        v.isPedal = true;
        switch (kind)
        {
            case ChainNodeType::Comp:
            {
                static constexpr const char* kCompNames[4] = { "DYNA / OTA", "OPTICAL", "1176 FET", "VCA STUDIO" };
                const int ct = std::clamp(rigState.compType.load(std::memory_order_relaxed), 0, 3);
                v.pngFile    = "pedal_art_comp.png";
                v.brandTitle = "COMPRESSOR";
                v.subTitle   = kCompNames[ct];
                v.inkColour  = juce::Colour(0xFFFBF0E4);
                v.ledColour  = juce::Colour(0xFFF59E0B);
                break;
            }

            case ChainNodeType::Pog:
            case ChainNodeType::Whammy:
            {
                const bool isWhammy = (kind == ChainNodeType::Whammy) || (selectedNode == ChainNodeType::Pog && fxSelection() == 1);
                const bool isSubOct = (selectedNode == ChainNodeType::Pog && fxSelection() == 2);
                v.pngFile    = "pedal_art_pog.png";
                if (isWhammy)
                {
                    static constexpr const char* kW[5] = { "+1 OCT", "+2 OCT", "-1 OCT", "+5TH", "DIVE BOMB" };
                    v.brandTitle = "WHAMMY PITCH";
                    v.subTitle   = kW[std::clamp(rigState.whammyMode.load(std::memory_order_relaxed), 0, 4)];
                }
                else if (isSubOct)
                {
                    v.brandTitle = "SUB OCTAVE";
                    v.subTitle   = "ANALOG OCTAVER";
                }
                else
                {
                    v.brandTitle = "POG OCTAVE";
                    v.subTitle   = "POLYPHONIC OCTAVE";
                }
                v.inkColour  = juce::Colour(0xFFFBF2FF);
                v.ledColour  = juce::Colour(0xFFE879F9);
                break;
            }

            case ChainNodeType::Ts8:
            case ChainNodeType::Bb:
            {
                const int m = (kind == ChainNodeType::Bb)
                    ? eff.od1Model.load(std::memory_order_relaxed)
                    : eff.od2Model.load(std::memory_order_relaxed);
                switch (static_cast<OdModel>(std::clamp(m, 0, lastOdModel)))
                {
                    case OdModel::Klon:
                        v.pngFile      = "pedal_art_klon.png";
                        v.brandTitle   = "KLON CENTAUR";
                        v.subTitle     = "GOLDEN OVERDRIVE";
                        v.inkColour    = juce::Colour(0xFF28120B);
                        v.ledColour    = juce::Colour(0xFFF59E0B);
                        v.lightSurface = true;
                        break;

                    case OdModel::Timmy:
                        v.pngFile      = "pedal_art_timmy.png";
                        v.brandTitle   = "TIMMY";
                        v.subTitle     = "TRANSPARENT DRIVE";
                        v.inkColour    = juce::Colour(0xFFEDF6FF);
                        v.ledColour    = juce::Colour(0xFF38BDF8);
                        v.lightSurface = false;
                        break;

                    case OdModel::MorningGlory:
                        v.pngFile      = "pedal_art_morning_glory.png";
                        v.brandTitle   = "MORNING GLORY";
                        v.subTitle     = "BLUESBREAKER DRIVE";
                        v.inkColour    = juce::Colour(0xFF2B1A0D);
                        v.ledColour    = juce::Colour(0xFFF59E0B);
                        v.lightSurface = true;
                        break;

                    case OdModel::Ocd:
                        v.pngFile      = "pedal_art_ocd.png";
                        v.brandTitle   = "OCD";
                        v.subTitle     = "MOSFET OVERDRIVE";
                        v.inkColour    = juce::Colour(0xFF14181F);
                        v.ledColour    = juce::Colour(0xFF3B82F6);
                        v.lightSurface = true;
                        break;

                    case OdModel::Rat:
                        v.pngFile      = "pedal_art_rat.png";
                        v.brandTitle   = "RAT";
                        v.subTitle     = "CLASSIC DISTORTION";
                        v.inkColour    = juce::Colour(0xFFF2F0EA);
                        v.ledColour    = juce::Colour(0xFFEF4444);
                        v.lightSurface = false;
                        break;

                    case OdModel::Muff:
                        v.pngFile      = "pedal_art_muff.png";
                        v.brandTitle   = "BIG MUFF";
                        v.subTitle     = "FUZZ SUSTAINER";
                        v.inkColour    = juce::Colour(0xFF16161A);
                        v.ledColour    = juce::Colour(0xFFDC2626);
                        v.lightSurface = true;
                        break;

                    case OdModel::FuzzFace:
                        v.pngFile      = "pedal_art_fuzzface.png";
                        v.brandTitle   = "FUZZ FACE";
                        v.subTitle     = "VINTAGE GERMANIUM";
                        v.inkColour    = juce::Colour(0xFF0E1D28);
                        v.ledColour    = juce::Colour(0xFFFB7185);
                        v.lightSurface = true;
                        break;

                    case OdModel::EpBoost:
                        v.pngFile      = "pedal_art_epboost.png";
                        v.brandTitle   = "EP BOOSTER";
                        v.subTitle     = "TAPE PREAMP BOOST";
                        v.inkColour    = juce::Colour(0xFFF8E8C8);
                        v.ledColour    = juce::Colour(0xFFF59E0B);
                        v.lightSurface = false;
                        break;

                    case OdModel::Bb:
                        v.pngFile      = "pedal_art_bb.png";
                        v.brandTitle   = "BB PREAMP";
                        v.subTitle     = "BOUTIQUE DRIVE";
                        v.inkColour    = juce::Colour(0xFF1E1308);
                        v.ledColour    = juce::Colour(0xFFF59E0B);
                        v.lightSurface = true;
                        break;

                    case OdModel::Nam:
                        v.pngFile      = "pedal_art_obsidian.png";
                        v.brandTitle   = "NAM DRIVE";
                        v.subTitle     = "NEURAL CAPTURE";
                        v.inkColour    = juce::Colour(0xFFF0F6FA);
                        v.ledColour    = juce::Colour(0xFF34D399);
                        v.lightSurface = false;
                        break;

                    case OdModel::Ts8:
                    default:
                        v.pngFile      = "pedal_art_ts8.png";
                        v.brandTitle   = "TS8 OVERDRIVE";
                        v.subTitle     = "TUBE SCREAMER";
                        v.inkColour    = juce::Colour(0xFFF7F0DA);
                        v.ledColour    = juce::Colour(0xFF22C55E);
                        v.lightSurface = false;
                        break;
                }
                break;
            }

            case ChainNodeType::SoloBoost:
                v.pngFile    = "pedal_art_solar.png";
                v.brandTitle = "SOLO BOOST";
                v.subTitle   = "CLEAN LEAD STAGE";
                v.inkColour  = juce::Colour(0xFFFFF4E6);
                v.ledColour  = juce::Colour(0xFFFB923C);
                break;

            case ChainNodeType::Mod:
            case ChainNodeType::Mod2:
            {
                static constexpr const char* kModNames[5] = {
                    "STEREO CHORUS", "HARMONIC TREM", "OPTICAL TREM", "MICROPITCH", "PHASER"
                };
                const int mm = std::clamp((selectedNode == ChainNodeType::Mod2 ? eff.mod2Mode : eff.modMode).load(std::memory_order_relaxed), 0, 4);
                v.pngFile      = "pedal_art_mod.png";
                v.brandTitle   = (selectedNode == ChainNodeType::Mod2) ? "STEREO MOD 2" : "STEREO MOD";
                v.subTitle     = kModNames[mm];
                v.inkColour    = juce::Colour(0xFF10374F);
                v.ledColour    = juce::Colour(0xFF0EA5E9);
                v.lightSurface = true;
                break;
            }

            case ChainNodeType::Delay:
            case ChainNodeType::Delay2:
            {
                const int dm = std::clamp((selectedNode == ChainNodeType::Delay2 ? eff.delay2Mode : eff.delayMode).load(std::memory_order_relaxed), 0, 7);
                v.brandTitle = (selectedNode == ChainNodeType::Delay2) ? "STEREO DELAY 2" : "STEREO DELAY";
                v.subTitle   = juce::String(getDelayModeName(dm)).toUpperCase();
                switch (static_cast<DelayMode>(dm))
                {
                    case DelayMode::TapeEcho:
                        v.pngFile      = "pedal_art_dly_tape.png";
                        v.inkColour    = juce::Colour(0xFFF6F2E4);
                        v.ledColour    = juce::Colour(0xFF34D399);
                        v.lightSurface = false;
                        break;

                    case DelayMode::AnalogBbd:
                        v.pngFile      = "pedal_art_dly_bbd.png";
                        v.inkColour    = juce::Colour(0xFFFFF4E6);
                        v.ledColour    = juce::Colour(0xFFF59E0B);
                        v.lightSurface = false;
                        break;

                    default:
                        v.pngFile      = "pedal_art_delay.png";
                        v.inkColour    = juce::Colour(0xFFEAF6FF);
                        v.ledColour    = juce::Colour(0xFF38BDF8);
                        v.lightSurface = false;
                        break;
                }
                break;
            }

            case ChainNodeType::Reverb:
            case ChainNodeType::Reverb2:
            {
                const int rm = std::clamp((selectedNode == ChainNodeType::Reverb2 ? eff.reverb2Mode : eff.reverbMode).load(std::memory_order_relaxed), 0, lastReverbMode);
                v.brandTitle = (selectedNode == ChainNodeType::Reverb2) ? "WORSHIP REVERB 2" : "WORSHIP REVERB";
                v.subTitle   = juce::String(getReverbModeName(rm)).toUpperCase();
                switch (static_cast<ReverbMode>(rm))
                {
                    case ReverbMode::Supernova:
                        v.pngFile      = "pedal_art_rev_supernova.png";
                        v.inkColour    = juce::Colour(0xFFF6EEFF);
                        v.ledColour    = juce::Colour(0xFFE879F9);
                        v.lightSurface = false;
                        break;

                    case ReverbMode::Cloud:
                        v.pngFile      = "pedal_art_rev_cloud.png";
                        v.inkColour    = juce::Colour(0xFFF4F9FF);
                        v.ledColour    = juce::Colour(0xFF7DD3FC);
                        v.lightSurface = false;
                        break;

                    case ReverbMode::Shimmer:
                        v.pngFile      = "pedal_art_rev_shimmer.png";
                        v.inkColour    = juce::Colour(0xFFFBF2FF);
                        v.ledColour    = juce::Colour(0xFFD8B4FE);
                        v.lightSurface = false;
                        break;

                    case ReverbMode::Spring:
                        v.pngFile      = "pedal_art_rev_spring.png";
                        v.inkColour    = juce::Colour(0xFFFFF6E8);
                        v.ledColour    = juce::Colour(0xFFFBBF24);
                        v.lightSurface = false;
                        break;

                    case ReverbMode::Plate:
                        v.pngFile      = "pedal_art_rev_plate.png";
                        v.inkColour    = juce::Colour(0xFF1A1E26);
                        v.ledColour    = juce::Colour(0xFFF59E0B);
                        v.lightSurface = true;
                        break;

                    case ReverbMode::Hall:
                        v.pngFile      = "pedal_art_rev_hall.png";
                        v.inkColour    = juce::Colour(0xFFF8F2E4);
                        v.ledColour    = juce::Colour(0xFF60A5FA);
                        v.lightSurface = false;
                        break;

                    case ReverbMode::TightRoom:
                        v.pngFile      = "pedal_art_rev_room.png";
                        v.inkColour    = juce::Colour(0xFFFFF3E0);
                        v.ledColour    = juce::Colour(0xFFF59E0B);
                        v.lightSurface = false;
                        break;

                    case ReverbMode::Codex:
                        v.pngFile      = "pedal_art_rev_codex.png";
                        v.inkColour    = juce::Colour(0xFFEDF6FF);
                        v.ledColour    = juce::Colour(0xFF80E4DC);
                        v.lightSurface = false;
                        break;

                    case ReverbMode::Hex:
                        v.pngFile      = "pedal_art_rev_hex.png";
                        v.inkColour    = juce::Colour(0xFFEDF6FF);
                        v.ledColour    = juce::Colour(0xFF34D399);
                        v.lightSurface = false;
                        break;

                    default:
                        v.pngFile      = "pedal_art_reverb.png";
                        v.inkColour    = juce::Colour(0xFFF5F0FF);
                        v.ledColour    = juce::Colour(0xFFC084FC);
                        v.lightSurface = false;
                        break;
                }
                break;
            }

            case ChainNodeType::Wah:
                v.pngFile    = "pedal_art_solar.png";
                v.brandTitle = "CRYO WAH";
                v.subTitle   = rigState.wahMode.load(std::memory_order_relaxed) == 1 ? "MANUAL WAH" : "AUTO WAH";
                v.inkColour  = juce::Colour(0xFFFFF4E6);
                v.ledColour  = juce::Colour(0xFFFB923C);
                break;

            case ChainNodeType::Swell:
                v.pngFile    = "pedal_art_swell.png";
                v.brandTitle = "AUTO SWELL";
                v.subTitle   = "AMBIENT VOLUME";
                v.inkColour  = juce::Colour(0xFFEAFDFB);
                v.ledColour  = juce::Colour(0xFF2DD4BF);
                break;

            case ChainNodeType::Gate:
            default:
                v.pngFile    = "pedal_art_obsidian.png";
                v.brandTitle = "NOISE GATE";
                v.subTitle   = "STUDIO THRESHOLD";
                v.inkColour  = juce::Colour(0xFFECF4F8);
                v.ledColour  = juce::Colour(0xFF34D399);
                break;
        }
        return v;
    }

    void drawHeroPedalOrCabEnclosure(juce::Graphics& g) const
    {
        if (heroEnclosureBounds.isEmpty()) return;
        const auto r = heroEnclosureBounds.toFloat();
        const auto v = getHeroPedalVisual();

        // Fallback for Merge Mixer card
        if (!v.isCab && !v.isPedal)
        {
            g.setGradientFill(juce::ColourGradient(PixelPalette::panelBody.interpolatedWith(LanternUI::deepTint, 0.45f),
                                                   r.getX(), r.getY(), PixelPalette::panelWell, r.getRight(), r.getBottom(), false));
            g.fillRoundedRectangle(r, 14.0f);
            g.setColour(LanternUI::line);
            g.drawRoundedRectangle(r, 14.0f, 1.0f);
            return;
        }

        // Studio cast shadow beneath physical enclosure
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillRoundedRectangle(r.translated(0.0f, 4.0f), 14.0f);

        if (v.isCab)
        {
            // Marshall-Style 4x12 Guitar Speaker Cabinet Rig (Black Levant Tolex + 4x12 Basketweave + Brass Plexi Control Deck!)
            {
                juce::Graphics::ScopedSaveState ss(g);
                juce::Path clip;
                clip.addRoundedRectangle(r, 12.0f);
                g.reduceClipRegion(clip);

                // Textured dark black tolex backing across full cabinet enclosure
                juce::ColourGradient tolexBg(juce::Colour(0xFF1C1E22), r.getX(), r.getY(),
                                             juce::Colour(0xFF0E1013), r.getX(), r.getBottom(), false);
                g.setGradientFill(tolexBg);
                g.fillRect(r);

                // Subtle fine black tolex micro-grain on the right control deck
                g.setColour(juce::Colours::white.withAlpha(0.025f));
                for (float py = r.getY() + 6.0f; py < r.getBottom() - 6.0f; py += 5.0f)
                    g.drawHorizontalLine(juce::roundToInt(py), r.getX() + 8.0f, r.getRight() - 8.0f);

                // Right-side Control Deck gold/cream Marshall piping frame
                if (!heroCabArtBounds.isEmpty())
                {
                    const auto deckR = juce::Rectangle<float>(static_cast<float>(heroCabArtBounds.getRight() + 8),
                                                              r.getY() + 10.0f,
                                                              r.getRight() - static_cast<float>(heroCabArtBounds.getRight() + 18),
                                                              r.getHeight() - 20.0f);
                    // Smoked dark basketweave recessed control bay
                    juce::ColourGradient bayBg(juce::Colour(0xFF15181C), deckR.getX(), deckR.getY(),
                                               juce::Colour(0xFF0D0F12), deckR.getX(), deckR.getBottom(), false);
                    g.setGradientFill(bayBg);
                    g.fillRoundedRectangle(deckR, 8.0f);

                    // Classic Marshall cream/gold piping around control bay
                    g.setColour(juce::Colour(0xFFE5CFA0).withAlpha(0.72f));
                    g.drawRoundedRectangle(deckR, 8.0f, 1.6f);
                    g.setColour(juce::Colour(0xFFD6B26B).withAlpha(0.22f));
                    g.drawRoundedRectangle(deckR.reduced(3.0f), 6.0f, 0.9f);

                    // Subtle brass footer plaque inside control bay
                    g.setFont(juce::Font(juce::FontOptions("Georgia", 11.0f, juce::Font::bold)));
                    g.setColour(juce::Colour(0xFFE5CFA0).withAlpha(0.55f));
                    g.drawText(v.subTitle,
                               juce::Rectangle<int>(juce::roundToInt(deckR.getX() + 10.0f),
                                                    juce::roundToInt(deckR.getBottom() - 18.0f),
                                                    juce::roundToInt(deckR.getWidth() - 20.0f), 14),
                               juce::Justification::centredRight, true);
                }

                // Left-side 1:1 Photorealistic Marshall 4x12 Speaker Cabinet!
                const auto& cabPhoto = HardwareAssets::getCachedImage(v.pngFile);
                if (!heroCabArtBounds.isEmpty())
                {
                    const auto cabR = heroCabArtBounds.toFloat();
                    g.setColour(juce::Colours::black.withAlpha(0.65f));
                    g.fillRoundedRectangle(cabR.translated(2.0f, 3.0f), 8.0f);
                    if (cabPhoto.isValid())
                    {
                        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
                        g.drawImage(cabPhoto, cabR, juce::RectanglePlacement::centred);
                    }
                    else
                    {
                        g.setColour(juce::Colour(0xFF1A1C20));
                        g.fillRoundedRectangle(cabR, 8.0f);
                    }

                    // Classic Marshall-style centered ivory/gold script emblem crest at upper-center of the 4x12 grille!
                    const auto crestR = juce::Rectangle<float>(cabR.getCentreX() - 62.0f, cabR.getY() + cabR.getHeight() * 0.435f, 124.0f, 24.0f);
                    g.setColour(juce::Colours::black.withAlpha(0.72f));
                    g.fillRoundedRectangle(crestR.translated(0.0f, 1.5f), 5.0f);
                    juce::ColourGradient crestBg(juce::Colour(0xFF1D1A15), crestR.getX(), crestR.getY(),
                                                 juce::Colour(0xFF0E0D0B), crestR.getX(), crestR.getBottom(), false);
                    g.setGradientFill(crestBg);
                    g.fillRoundedRectangle(crestR, 5.0f);
                    g.setColour(juce::Colour(0xFFE6D2A4).withAlpha(0.85f));
                    g.drawRoundedRectangle(crestR, 5.0f, 1.2f);

                    // Tiny gold Lantern Corps emblem inside crest left
                    const auto& cabCrestIcon = CorpsThemeManager::instance().getActiveIcon256();
                    if (cabCrestIcon.isValid())
                    {
                        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
                        g.drawImage(cabCrestIcon,
                                    juce::Rectangle<float>(crestR.getX() + 5.0f, crestR.getY() + 4.0f, 16.0f, 16.0f),
                                    juce::RectanglePlacement::centred);
                    }
                    g.setFont(juce::Font(juce::FontOptions("Georgia", 13.0f, juce::Font::bold | juce::Font::italic)));
                    g.setColour(juce::Colour(0xFFF6E9C8));
                    g.drawText("Lantern 4x12",
                               crestR.withTrimmedLeft(20.0f).withTrimmedRight(4.0f).toNearestInt(),
                               juce::Justification::centred, false);

                    // Active cab status jewel on top-right corner of 4x12 frame
                    const bool engaged = isNodeEngaged(selectedNode);
                    const float jx = cabR.getRight() - 18.0f, jy = cabR.getY() + 14.0f;
                    g.setColour(engaged ? juce::Colour(0xFFF59E0B).withAlpha(0.40f) : juce::Colours::transparentBlack);
                    g.fillEllipse(jx - 7.0f, jy - 7.0f, 14.0f, 14.0f);
                    g.setColour(engaged ? juce::Colour(0xFFFCD34D) : juce::Colour(0xFF3E3524));
                    g.fillEllipse(jx - 3.5f, jy - 3.5f, 7.0f, 7.0f);
                }
                else if (cabPhoto.isValid())
                {
                    // Narrow window fallback: show 4x12 grille behind smoked glass
                    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
                    g.drawImage(cabPhoto, r, juce::RectanglePlacement::fillDestination);
                    g.setColour(juce::Colour(0xB40E1216));
                    g.fillRoundedRectangle(r.reduced(8.0f), 8.0f);
                }

                // Outer Marshall cabinet border + cream piping accent
                g.setColour(juce::Colour(0xFFE5D4AE).withAlpha(0.45f));
                g.drawRoundedRectangle(r.reduced(2.5f), 10.5f, 1.2f);
                g.setColour(juce::Colours::black.withAlpha(0.85f));
                g.drawRoundedRectangle(r.reduced(0.5f), 12.0f, 1.6f);
            }
            return;
        }

        // 1. Two Photorealistic Chrome 1/4" Top-Mounted Input/Output Jacks protruding above the pedal box!
        auto drawTopJack = [&](float cx)
        {
            const float nutW = 30.0f, nutH = 7.0f;
            const float slvW = 20.0f, slvH = 9.0f;
            const float topY = r.getY();

            // Threaded sleeve
            juce::ColourGradient sg(juce::Colour(0xFFF0F4F8), cx - slvW * 0.5f, topY - nutH - slvH,
                                    juce::Colour(0xFF4E5660), cx + slvW * 0.5f, topY - nutH, false);
            g.setGradientFill(sg);
            g.fillRoundedRectangle(cx - slvW * 0.5f, topY - nutH - slvH + 1.0f, slvW, slvH, 2.0f);
            g.setColour(juce::Colours::black.withAlpha(0.45f));
            for (float ty = topY - nutH - slvH + 3.0f; ty < topY - nutH; ty += 2.4f)
                g.drawHorizontalLine(juce::roundToInt(ty), cx - slvW * 0.48f, cx + slvW * 0.48f);

            // Chrome hex nut flange
            juce::ColourGradient ng(juce::Colour(0xFFFFFFFF), cx - nutW * 0.5f, topY - nutH,
                                    juce::Colour(0xFF5A636E), cx + nutW * 0.5f, topY, false);
            g.setGradientFill(ng);
            g.fillRoundedRectangle(cx - nutW * 0.5f, topY - nutH + 1.0f, nutW, nutH, 2.0f);
            g.setColour(juce::Colours::black.withAlpha(0.60f));
            g.drawRoundedRectangle(cx - nutW * 0.5f, topY - nutH + 1.0f, nutW, nutH, 2.0f, 0.9f);
        };
        drawTopJack(r.getX() + r.getWidth() * 0.24f);
        drawTopJack(r.getX() + r.getWidth() * 0.76f);

        // 2. Bespoke Museum-Grade Silkscreen Pedal Faceplate (100% Unique Art Per Effect — ZERO flat tint wash!)
        {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path clip;
            clip.addRoundedRectangle(r, 13.0f);
            g.reduceClipRegion(clip);

            const auto& png = HardwareAssets::getCachedImage(v.pngFile);
            if (png.isValid())
            {
                g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
                // Anchor to bottom-right so every focal artwork (Anvil, Prism, Lantern, Compass, Waves, Astrolabe, Cathedral, Eclipse) shines cleanly!
                g.drawImage(png, r, juce::RectanglePlacement::fillDestination | juce::RectanglePlacement::xRight | juce::RectanglePlacement::yBottom);
            }
            else
            {
                g.setColour(PixelPalette::panelBody);
                g.fillRect(r);
            }

            // Keep 100% of artwork vibrancy intact (zero dark scrim wash!), only subtle physical die-cast bevel edges
            juce::ColourGradient topSheen(juce::Colours::white.withAlpha(0.18f), 0.0f, r.getY(),
                                          juce::Colours::transparentWhite, 0.0f, r.getY() + 12.0f, false);
            g.setGradientFill(topSheen);
            g.fillRect(r.withHeight(12.0f));
            juce::ColourGradient botShade(juce::Colours::transparentBlack, 0.0f, r.getBottom() - 14.0f,
                                          juce::Colours::black.withAlpha(0.20f), 0.0f, r.getBottom(), false);
            g.setGradientFill(botShade);
            g.fillRect(r.withTop(r.getBottom() - 14.0f));

            // 4 Brushed Metallic Enclosure Corner Screws (with angled slot)
            auto drawCornerScrew = [&](float sx, float sy)
            {
                const float sr = 4.0f;
                g.setColour(juce::Colours::black.withAlpha(0.45f));
                g.fillEllipse(sx - sr + 0.5f, sy - sr + 1.0f, sr * 2.0f, sr * 2.0f);
                juce::ColourGradient scg(juce::Colour(0xFFE6ECF2), sx - sr, sy - sr,
                                         juce::Colour(0xFF555E68), sx + sr, sy + sr, false);
                g.setGradientFill(scg);
                g.fillEllipse(sx - sr, sy - sr, sr * 2.0f, sr * 2.0f);
                g.setColour(juce::Colour(0xFF20252B).withAlpha(0.75f));
                g.drawLine(sx - 2.2f, sy - 1.4f, sx + 2.2f, sy + 1.4f, 1.0f);
            };
            const float scOff = 13.0f;
            drawCornerScrew(r.getX() + scOff, r.getY() + scOff);
            drawCornerScrew(r.getRight() - scOff, r.getY() + scOff);
            drawCornerScrew(r.getX() + scOff, r.getBottom() - scOff);
            drawCornerScrew(r.getRight() - scOff, r.getBottom() - scOff);

            g.setColour(juce::Colours::white.withAlpha(0.24f));
            g.drawRoundedRectangle(r.reduced(1.4f), 12.0f, 1.4f);
            g.setColour(juce::Colours::black.withAlpha(0.80f));
            g.drawRoundedRectangle(r.reduced(0.5f), 13.0f, 1.5f);
        }

        // 3. Left Hardware Deck: Glowing Bezel LED + Clickable 3D Chrome 3PDT Footswitch (clean — zero pasted clip-art!)
        if (!heroFootswitchBounds.isEmpty())
        {
            const bool engaged = isNodeEngaged(selectedNode);
            const float deckCx = static_cast<float>(heroFootswitchBounds.getCentreX());
            const float ledCy  = r.getY() + 30.0f;
            const juce::Rectangle<float> ledR(deckCx - 6.5f, ledCy - 6.5f, 13.0f, 13.0f);

            // Chrome LED bezel
            g.setColour(juce::Colours::black.withAlpha(0.50f));
            g.fillEllipse(ledR.expanded(2.2f).translated(1.0f, 1.5f));
            juce::ColourGradient lb(juce::Colour(0xFFE8EEF2), ledR.getX(), ledR.getY(),
                                    juce::Colour(0xFF454E58), ledR.getRight(), ledR.getBottom(), false);
            g.setGradientFill(lb);
            g.fillEllipse(ledR.expanded(2.0f));
            g.setColour(juce::Colour(0xFF15181C));
            g.fillEllipse(ledR.expanded(0.5f));
            if (engaged)
            {
                g.setColour(v.ledColour.withAlpha(0.40f));
                g.fillEllipse(ledR.expanded(8.0f));
                juce::ColourGradient lg(v.ledColour.brighter(0.70f), ledR.getX() + 2.0f, ledR.getY() + 2.0f,
                                        v.ledColour.darker(0.30f), ledR.getRight(), ledR.getBottom(), true);
                g.setGradientFill(lg);
                g.fillEllipse(ledR);
                g.setColour(juce::Colours::white.withAlpha(0.88f));
                g.fillEllipse(ledR.getX() + 2.8f, ledR.getY() + 2.2f, 3.2f, 2.4f);
            }
            else
            {
                g.setColour(v.ledColour.darker(0.82f));
                g.fillEllipse(ledR);
            }

            // 3D Chrome 3PDT Stompbox Footswitch
            const auto fr = heroFootswitchBounds.toFloat();
            const float fcx = fr.getCentreX(), fcy = fr.getCentreY();
            const float outerR = fr.getWidth() * 0.46f;
            g.setColour(juce::Colours::black.withAlpha(0.50f));
            g.fillEllipse(fcx - outerR + 1.5f, fcy - outerR + 3.0f, outerR * 2.0f, outerR * 2.0f);
            juce::ColourGradient wg(juce::Colour(0xFFF0F4F8), fcx - outerR * 0.6f, fcy - outerR * 0.6f,
                                    juce::Colour(0xFF565E68), fcx + outerR * 0.7f, fcy + outerR * 0.8f, false);
            g.setGradientFill(wg);
            g.fillEllipse(fcx - outerR, fcy - outerR, outerR * 2.0f, outerR * 2.0f);
            g.setColour(juce::Colours::black.withAlpha(0.55f));
            g.drawEllipse(fcx - outerR, fcy - outerR, outerR * 2.0f, outerR * 2.0f, 1.0f);

            const float hexR = outerR * 0.78f;
            juce::Path hex;
            for (int i = 0; i < 6; ++i)
            {
                const float ang = juce::MathConstants<float>::twoPi * (static_cast<float>(i) / 6.0f) + 0.523598f;
                const float hx = fcx + std::cos(ang) * hexR;
                const float hy = fcy + std::sin(ang) * hexR;
                if (i == 0) hex.startNewSubPath(hx, hy); else hex.lineTo(hx, hy);
            }
            hex.closeSubPath();
            juce::ColourGradient hg(juce::Colour(0xFFFFFFFF), fcx - hexR * 0.5f, fcy - hexR * 0.6f,
                                    juce::Colour(0xFF474F58), fcx + hexR * 0.6f, fcy + hexR * 0.7f, false);
            g.setGradientFill(hg);
            g.fillPath(hex);
            g.setColour(juce::Colours::black.withAlpha(0.60f));
            g.strokePath(hex, juce::PathStrokeType(1.0f));

            const float colR = outerR * 0.54f;
            g.setColour(juce::Colour(0xFF1F2328));
            g.fillEllipse(fcx - colR, fcy - colR, colR * 2.0f, colR * 2.0f);

            const float btnR = outerR * 0.45f;
            juce::ColourGradient bg(juce::Colour(0xFFF6F9FC), fcx - btnR * 0.5f, fcy - btnR * 0.6f,
                                    juce::Colour(0xFF6B747F), fcx + btnR * 0.6f, fcy + btnR * 0.7f, false);
            g.setGradientFill(bg);
            g.fillEllipse(fcx - btnR, fcy - btnR, btnR * 2.0f, btnR * 2.0f);
            g.setColour(juce::Colours::white.withAlpha(0.75f));
            g.drawEllipse(fcx - btnR * 0.7f, fcy - btnR * 0.7f, btnR * 1.4f, btnR * 1.4f, 1.0f);

            // Sleek Boutique Engraved Nameplate at bottom-left beside footswitch (never covers the right-side artwork!)
            const juce::String plaqueText = v.subTitle.isNotEmpty()
                ? (v.brandTitle + "  •  " + v.subTitle)
                : v.brandTitle;
            const auto plaqueR = juce::Rectangle<float>(fr.getRight() + 14.0f, r.getBottom() - 28.0f, 238.0f, 20.0f);
            g.setColour(v.lightSurface ? juce::Colour(0xCCF7F3EA) : juce::Colour(0xB4090C11));
            g.fillRoundedRectangle(plaqueR, 5.0f);
            g.setColour(v.inkColour.withAlpha(0.35f));
            g.drawRoundedRectangle(plaqueR, 5.0f, 0.9f);

            g.setFont(juce::Font(juce::FontOptions("Georgia", 11.0f, juce::Font::bold)));
            g.setColour(v.inkColour.withAlpha(0.96f));
            g.drawText(plaqueText, plaqueR.reduced(8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);
        }
    }

    // =========================================================================
    // ZONE 3: Bottom Footswitch Dock (CENAS A..H + TAP Tempo + Inline AFINADOR)
    // =========================================================================
    void layoutBottomDockGeometry()
    {
        if (dockBounds.isEmpty()) return;
        auto b = dockBounds.reduced(14, 8);
        dockLabelBounds = b.removeFromLeft(56);
        b.removeFromLeft(8);

        // Far right: Inline Chromatic Tuner Bar (~210 px)
        tunerDockBounds = b.removeFromRight(std::clamp(b.getWidth() / 5, 180, 230));
        b.removeFromRight(10);

        // 8 Scene Footswitch Tiles (A..H) + 1 TAP Tile = 9 square tiles!
        const int gap = 7;
        const int tileW = (b.getWidth() - gap * 8) / 9;
        for (int i = 0; i < 8; ++i)
        {
            sceneTileBounds[static_cast<size_t>(i)] = b.removeFromLeft(tileW);
            b.removeFromLeft(gap);
        }
        tapTileBounds = b;
    }

    void drawBottomFootswitchDock(juce::Graphics& g) const
    {
        if (dockBounds.isEmpty()) return;

        // Subtle dark dock bar with top divider
        g.setColour(juce::Colour(0xFF0E1614));
        g.fillRect(dockBounds);
        g.setColour(juce::Colour(0xFF1E332B));
        g.drawHorizontalLine(dockBounds.getY(), static_cast<float>(dockBounds.getX()), static_cast<float>(dockBounds.getRight()));

        // Left vertical label "CENAS"
        g.setFont(assets.makeFont(12.5f, true));
        g.setColour(juce::Colour(0xFF7D9A90));
        g.drawText("CENAS", dockLabelBounds, juce::Justification::centred, false);

        // Fetch live Scene names & active index from MainComponent
        std::vector<SceneDockItem> items;
        if (getSceneDockItems) items = getSceneDockItems();

        static const char* kLetters[8]  = { "A", "B", "C", "D", "E", "F", "G", "H" };
        static const char* kDefNames[8] = { "MAIN", "CLEAN", "DRIVE", "SOLO", "SWELL", "SHIMMER", "FUNK", "OUTRO" };

        for (int i = 0; i < 8; ++i)
        {
            const auto r = sceneTileBounds[static_cast<size_t>(i)].toFloat();
            const bool active = (i < static_cast<int>(items.size())) ? items[static_cast<size_t>(i)].active : (i == 0);
            const juce::String name = (i < static_cast<int>(items.size()) && items[static_cast<size_t>(i)].name.isNotEmpty())
                ? items[static_cast<size_t>(i)].name.toUpperCase()
                : juce::String(kDefNames[i]);

            // Tile background (warm gold/emerald illuminated glow on active tile!)
            if (active)
            {
                juce::ColourGradient ag(juce::Colour(0xFF282417), r.getX(), r.getY(),
                                        juce::Colour(0xFF141B18), r.getX(), r.getBottom(), false);
                g.setGradientFill(ag);
            }
            else
            {
                g.setColour(juce::Colour(0xFF131D1A));
            }
            g.fillRoundedRectangle(r, 7.0f);

            g.setColour(active ? juce::Colour(0xFFE5C17B) : juce::Colour(0xFF243831));
            g.drawRoundedRectangle(r.reduced(0.5f), 7.0f, active ? 1.8f : 1.0f);

            // Circular Letter Badge (A..H) at top
            const float cr = 13.0f;
            const float cx = r.getCentreX();
            const float cy = r.getY() + 24.0f;
            g.setColour(active ? juce::Colour(0xFFE5C17B).withAlpha(0.18f) : juce::Colour(0xFF192722));
            g.fillEllipse(cx - cr, cy - cr, cr * 2.0f, cr * 2.0f);
            g.setColour(active ? juce::Colour(0xFFE5C17B) : juce::Colour(0xFF476359));
            g.drawEllipse(cx - cr, cy - cr, cr * 2.0f, cr * 2.0f, 1.3f);

            g.setFont(assets.makeFont(13.5f, true));
            g.setColour(active ? juce::Colour(0xFFF6E7C6) : juce::Colour(0xFF9EB3AA));
            g.drawText(kLetters[i], juce::Rectangle<float>(cx - cr, cy - cr, cr * 2.0f, cr * 2.0f), juce::Justification::centred, false);

            // Bold Scene Name below
            g.setFont(assets.makeFont(13.5f, true));
            g.setColour(active ? PixelPalette::textPrimary : juce::Colour(0xFFB5C7BF));
            g.drawFittedText(name, juce::Rectangle<int>(juce::roundToInt(r.getX()) + 4, juce::roundToInt(r.getBottom()) - 32,
                                                        juce::roundToInt(r.getWidth()) - 8, 22),
                             juce::Justification::centred, 1, 0.85f);
        }

        // Dedicated TAP Footswitch Tile (XX BPM)
        {
            const auto r = tapTileBounds.toFloat();
            g.setColour(tapTilePressed ? juce::Colour(0xFF18362B) : juce::Colour(0xFF131D1A));
            g.fillRoundedRectangle(r, 7.0f);
            g.setColour(tapTilePressed ? PixelPalette::emeraldMint : juce::Colour(0xFF2B463C));
            g.drawRoundedRectangle(r.reduced(0.5f), 7.0f, 1.4f);

            const float cr = 13.0f, cx = r.getCentreX(), cy = r.getY() + 24.0f;
            g.setColour(juce::Colour(0xFF192B24));
            g.fillEllipse(cx - cr, cy - cr, cr * 2.0f, cr * 2.0f);
            g.setColour(PixelPalette::emeraldWill);
            g.drawEllipse(cx - cr, cy - cr, cr * 2.0f, cr * 2.0f, 1.3f);
            g.setFont(assets.makeFont(10.5f, true));
            g.setColour(PixelPalette::emeraldMint);
            g.drawText("TAP", juce::Rectangle<float>(cx - cr, cy - cr, cr * 2.0f, cr * 2.0f), juce::Justification::centred, false);

            const int bpmInt = juce::roundToInt(rigState.bpm.load(std::memory_order_relaxed));
            g.setFont(assets.makeMonoFont(14.5f, true));
            g.setColour(PixelPalette::textPrimary);
            g.drawText(juce::String(bpmInt) + " BPM",
                       juce::Rectangle<int>(tapTileBounds.getX() + 2, tapTileBounds.getBottom() - 34, tapTileBounds.getWidth() - 4, 20),
                       juce::Justification::centred, false);
        }

        // Far-Right Inline Chromatic Tuner Bar (AFINADOR)
        {
            const auto r = tunerDockBounds.toFloat();
            const bool tunerOn = rigState.tunerEnabled.load(std::memory_order_relaxed);
            const bool inTune  = tunerOn && lastTunerResult.hasPitch && std::abs(lastTunerResult.cents) <= 3.5f;

            g.setColour(tunerOn ? juce::Colour(0xFF11241E) : juce::Colour(0xFF121A18));
            g.fillRoundedRectangle(r, 7.0f);
            g.setColour(inTune ? PixelPalette::emeraldMint : (tunerOn ? PixelPalette::inputCyan : juce::Colour(0xFF243831)));
            g.drawRoundedRectangle(r.reduced(0.5f), 7.0f, tunerOn ? 1.6f : 1.0f);

            auto in = tunerDockBounds.reduced(10, 6);
            auto topRow = in.removeFromTop(18);
            g.setFont(assets.makeFont(12.0f, true));
            g.setColour(tunerOn ? PixelPalette::emeraldMint : juce::Colour(0xFF7D9A90));
            g.drawText(tunerOn ? "AFINADOR (ON)" : "AFINADOR (CLIQUE)", topRow, juce::Justification::centredLeft, false);

            auto midRow = in;
            auto noteBox = midRow.removeFromLeft(48);
            g.setFont(assets.makeMonoFont(22.0f, true));
            g.setColour(inTune ? PixelPalette::emeraldMint : (tunerOn && lastTunerResult.hasPitch ? PixelPalette::textPrimary : juce::Colour(0xFF566E66)));
            const juce::String noteTxt = (tunerOn && lastTunerResult.hasPitch) ? lastTunerResult.noteName : "--";
            g.drawText(noteTxt, noteBox, juce::Justification::centred, false);

            // Crisp 11-tick needle bar turning bright emerald when in tune!
            const int ticks = 11;
            const int tickSpacing = std::max(8, midRow.getWidth() / (ticks + 1));
            const int startX = midRow.getCentreX() - (ticks - 1) * tickSpacing / 2;
            const int cyT = midRow.getCentreY();
            const int activeTick = (tunerOn && lastTunerResult.hasPitch)
                ? std::clamp(5 + juce::roundToInt(lastTunerResult.cents / 10.0f), 0, 10)
                : -1;

            for (int t = 0; t < ticks; ++t)
            {
                const int tx = startX + t * tickSpacing;
                const bool center = (t == 5);
                const bool lit    = (t == activeTick);
                const int th      = center ? 18 : 11;
                juce::Colour col  = juce::Colour(0xFF2D423A);
                if (lit)
                    col = inTune ? PixelPalette::emeraldMint : (std::abs(t - 5) <= 1 ? PixelPalette::textGold : PixelPalette::whammyRed);
                else if (center)
                    col = juce::Colour(0xFF527267);
                g.setColour(col);
                g.fillRect(tx - (lit ? 2 : 1), cyT - th / 2, lit ? 4 : 2, th);
            }
        }
    }

    // =========================================================================
    // Members
    // =========================================================================
    const PixelArtAssets& assets;
    AudioEngine&          audioEngine;
    RigState&             rigState;

    ChainTopology         cachedTopology;
    SelectionKind         selectionKind      { SelectionKind::Node };
    ChainNodeType         selectedNode       { ChainNodeType::AmpA };
    int                   selectedMergeStage { -1 };

    juce::Rectangle<int>  canvasBounds;
    juce::Rectangle<int>  subHeaderBounds;
    juce::Rectangle<int>  inspectorBounds;
    juce::Rectangle<int>  inspectorContentBounds;
    juce::Rectangle<int>  heroEnclosureBounds;
    juce::Rectangle<int>  heroFootswitchBounds;
    juce::Rectangle<int>  heroCabArtBounds;
    juce::Rectangle<int>  inspectorHeaderContent;
    juce::Rectangle<int>  dockBounds;
    juce::Rectangle<int>  dockLabelBounds;
    std::array<juce::Rectangle<int>, 8> sceneTileBounds;
    juce::Rectangle<int>  tapTileBounds;
    juce::Rectangle<int>  tunerDockBounds;
    uint32_t              tapPressStartMs { 0u };
    bool                  tapTilePressed  { false };
    TunerResult           lastTunerResult;

    juce::TextButton      addBlockBtn;

    juce::Label           inspCatLabel;
    juce::Label           inspTitleLabel;
    juce::ComboBox ampModelCombo;
    juce::TextButton      inspBypassBtn;
    juce::TextButton      inspSplitBtn;
    juce::TextButton      inspRemoveBtn;
    juce::TextButton      inspLockBtn;

    std::unique_ptr<RealisticAmpHeadView> realisticAmpView;
    std::shared_ptr<ExtraProcessor> editingInstance;
    std::unique_ptr<ChainEqView> eqView, extraEqView;

    std::vector<std::unique_ptr<StudioHardwareKnob>> genericKnobs;
    std::vector<std::unique_ptr<juce::Label>>        genericLabels;
    std::vector<std::unique_ptr<juce::Button>>       genericButtons;
    std::vector<std::unique_ptr<juce::ComboBox>>     genericCombos;
    std::vector<std::unique_ptr<juce::Label>>        genericComboLabels;

    // Cab IR Selector Bar (active inside Cab Hero Enclosure)
    juce::ComboBox                       cabIrCombo;
    juce::TextButton                     cabLoadBtn;
    juce::TextButton                     cabRefreshBtn;
    juce::TextButton                     cabBuiltInBtn;
    std::vector<juce::File>              scannedIrFiles;
    std::unique_ptr<juce::FileChooser> odChooser;
    std::unique_ptr<juce::FileChooser>   cabFileChooser;
    bool                                 cabEditingSlotB { false };

    // Visual Canvas geometry & interactive state
    float                     uiScale       { 1.0f };
    float                     scrollOffsetX { 0.0f };
    float                     maxScrollX    { 0.0f };
    juce::Point<float>        inJackPos;
    juce::Point<float>        outJackPos;
    std::vector<StageGeom>    stageGeoms;
    std::vector<NodeBox>      nodeBoxes;
    std::vector<WirePlusZone> wirePlusZones;
    std::vector<MergeDot>     mergeDots;

    ChainNodeType             hoveredNode       { ChainNodeType::None };
    int                       hoveredWireIdx    { -1 };
    int                       hoveredMergeStage { -1 };

    ChainNodeType             dragCandidateNode     { ChainNodeType::None };
    juce::Point<int>          dragStartPt;
    juce::Point<int>          dragCurrentPt;
    bool                      isDraggingNode        { false };
    DropMode                  dropMode              { DropMode::None };
    ChainNodeType             dropTargetNode        { ChainNodeType::None };
    bool                      dropParallelBottom    { true };
    int                       dropSeriesStageIdx    { -1 };
    int                       dropSeriesLineX       { -1 };
    juce::Rectangle<int>      dropParallelHighlight;
};

} // namespace worship
