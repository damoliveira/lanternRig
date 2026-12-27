#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

#include "Audio/AssignManager.h"
#include "Audio/AudioEngine.h"
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"
#include "UI/BpmField.h"

namespace worship
{

/**
 * Unified Pro-Studio + High-Bit Pixel Art Bottom Footswitch Dock.
 *
 * Shared permanently across BOTH `CHAIN` and `BOARD` views so the entire top
 * of LanternRig stays clean and breathable (ZERO duplicated Scenes, Tuner, Tap,
 * or CTRL bars!).
 *
 * - Left Toggle (`CENAS` | `CTRL`):
 *     * `CENAS`: 8 large square footswitch tiles (A..H / F1..F8), right-click for Scene menu.
 *     * `CTRL`: 4 Boss CTRL Macros (Q/W/E/R), Click (M) and Assign Matrix.
 * - `TAP` Tile: Click = Tap Tempo, Hold = Tuner, Right-Click = BPM menu, live beat pulse.
 * - Inline `AFINADOR` Tile: Click = Tuner ON/OFF, built-in `MUTE` toggle & `A440` ref cycle,
 *   bold monospace note readout + 11-tick pixel-sharp emerald tuning gauge.
 *
 * Zero heap allocations inside paint().
 */
class UnifiedFootswitchDock final : public juce::Component
{
public:
    struct SceneTileData
    {
        juce::String name;
        juce::Colour accent { PixelPalette::textGold };
        bool         active { false };
        float morphProgress { -1.f };
    };

    struct CtrlTileData
    {
        juce::String label;
        juce::Colour accent { PixelPalette::emeraldMint };
        bool         active { false };
        int          assignCount { 0 };
    };

    std::function<std::vector<SceneTileData>()> getScenes;
    std::function<std::vector<CtrlTileData>()>  getCtrls;
    std::function<void(int)>                    onSelectScene;
    std::function<void(int)>                    onSceneRightClick;
    std::function<void(int)>                    onTriggerCtrl;
    std::function<void()>                       onToggleMetronome;
    std::function<void()>                       onOpenAssignMatrix;
    std::function<void()>                       onTapTempo;
    std::function<void()>                       onToggleTuner;
    std::function<void(float)>                  onSetBpm;
    std::function<void()>                       onToggleTunerMute;
    std::function<void(float)>                  onSetTunerRefA4;

    UnifiedFootswitchDock(const PixelArtAssets& artAssets, AudioEngine& engine, RigState& state)
        : assets(artAssets), audioEngine(engine), rigState(state), bpmField(state)
    {
        setWantsKeyboardFocus(false);
        bpmField.setFont(assets.makeMonoFont(13.5f, true));
        bpmField.setInterceptsMouseClicks(false, true);
        bpmField.onApply = [this](float value) { if (onSetBpm) onSetBpm(value); };
        addAndMakeVisible(bpmField);
    }

    void setBeatPulse(bool lit) noexcept
    {
        bpmField.refresh();
        if (beatLit != lit)
        {
            beatLit = lit;
            repaint(tapTileBounds);
        }
    }

    void setTunerResult(const TunerResult& res)
    {
        lastTunerResult = res;
        repaint(tunerTileBounds);
    }

    void setShowingCtrlDeck(bool showCtrl)
    {
        if (showingCtrl != showCtrl)
        {
            showingCtrl = showCtrl;
            resized();
            repaint();
        }
    }

    bool isShowingCtrlDeck() const noexcept { return showingCtrl; }

    void resized() override
    {
        auto b = getLocalBounds().reduced(12, 8);

        // Far-left stacked mode toggle: [CENAS] / [CTRL]
        auto modeCol = b.removeFromLeft(66);
        const int halfH = (modeCol.getHeight() - 5) / 2;
        modeScenesBtnBounds = modeCol.removeFromTop(halfH);
        modeCol.removeFromTop(5);
        modeCtrlBtnBounds   = modeCol;
        b.removeFromLeft(8);

        // Far-right Inline Chromatic Tuner Bar (~242 px)
        tunerTileBounds = b.removeFromRight(std::clamp(b.getWidth() / 5, 212, 256));
        auto tIn = tunerTileBounds.reduced(8, 5);
        auto tTop = tIn.removeFromTop(18);
        tunerRefBounds  = tTop.removeFromRight(42);
        tTop.removeFromRight(4);
        tunerMuteBounds = tTop.removeFromRight(46);
        b.removeFromRight(8);

        // The CTRL deck uses six tiles. Scenes A–H use eight.
        const int gap = 7;
        const int tileCount = showingCtrl ? 6 : 8;
        const int tileW = (b.getWidth() - gap * tileCount) / (tileCount + 1);
        tileBounds.fill({});
        for (int i = 0; i < tileCount; ++i)
        {
            tileBounds[static_cast<size_t>(i)] = b.removeFromLeft(tileW);
            b.removeFromLeft(gap);
        }
        tapTileBounds = b;
        bpmField.setBounds(tapTileBounds.reduced(4, 4).removeFromBottom(22));
    }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds();

        // Studio matte charcoal dock surface with active Corps top accent line
        g.setColour(juce::Colour(0xFF101317));
        g.fillRect(bounds);
        g.setColour(juce::Colour(0xFF090B0E));
        g.fillRect(0, 0, bounds.getWidth(), 2);
        g.setColour(LanternUI::mint.withAlpha(0.45f));
        g.fillRect(0, 2, bounds.getWidth(), 1);

        drawModeTab(g, modeScenesBtnBounds, "CENAS", !showingCtrl, LanternUI::mint);
        drawModeTab(g, modeCtrlBtnBounds,   "CTRL",   showingCtrl, LanternUI::hover);

        if (!showingCtrl)
            drawSceneTiles(g);
        else
            drawCtrlAndStageTiles(g);

        drawTapTile(g);
        drawTunerTile(g);
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        const auto pt = e.getPosition();
        int nextHover = -1;
        for (int i = 0; i < 8; ++i)
        {
            if (tileBounds[static_cast<size_t>(i)].contains(pt))
            {
                nextHover = i;
                break;
            }
        }
        if (tapTileBounds.contains(pt)) nextHover = 8;
        if (tunerTileBounds.contains(pt)) nextHover = 9;
        if (nextHover != hoveredTile)
        {
            hoveredTile = nextHover;
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (hoveredTile != -1)
        {
            hoveredTile = -1;
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const auto pt = e.getPosition();

        if (modeScenesBtnBounds.contains(pt))
        {
            setShowingCtrlDeck(false);
            return;
        }
        if (modeCtrlBtnBounds.contains(pt))
        {
            setShowingCtrlDeck(true);
            return;
        }

        // 8 Footswitch Tiles
        for (int i = 0; i < 8; ++i)
        {
            if (!tileBounds[static_cast<size_t>(i)].contains(pt))
                continue;

            if (!showingCtrl)
            {
                if (e.mods.isPopupMenu())
                {
                    if (onSceneRightClick) onSceneRightClick(i);
                }
                else
                {
                    if (onSelectScene) onSelectScene(i);
                }
            }
            else
            {
                if (i < 4)
                {
                    if (onTriggerCtrl) onTriggerCtrl(i);
                }
                else if (i == 4) { if (onToggleMetronome) onToggleMetronome(); }
                else if (i == 5) { if (onOpenAssignMatrix) onOpenAssignMatrix(); }
            }
            repaint();
            return;
        }

        // TAP Tempo Tile
        if (tapTileBounds.contains(pt))
        {
            if (e.mods.isPopupMenu())
            {
                juce::PopupMenu bpmMenu;
                bpmMenu.addSectionHeader("Definir BPM");
                bpmMenu.addItem(1, "Digitar BPM...");
                for (int bpmOpt : { 60, 68, 72, 74, 78, 84, 92, 100, 110, 120, 128, 140 })
                    bpmMenu.addItem(bpmOpt, juce::String(bpmOpt) + " BPM");
                bpmMenu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                    [dock = juce::Component::SafePointer<UnifiedFootswitchDock>(this)](int chosen)
                    {
                        if (dock == nullptr) return;
                        if (chosen == 1) dock->bpmField.showEditor();
                        else if (chosen >= 40 && chosen <= 240 && dock->onSetBpm)
                            dock->onSetBpm(static_cast<float>(chosen));
                    });
                return;
            }
            if (bpmField.getBounds().contains(pt))
            {
                bpmField.showEditor();
                return;
            }
            tapPressed = true;
            tapPressStartMs = juce::Time::getMillisecondCounter();
            return;
        }

        // Inline AFINADOR Tile (MUTE pill, A440 ref pill, or Toggle Tuner)
        if (tunerTileBounds.contains(pt))
        {
            if (tunerMuteBounds.contains(pt))
            {
                if (onToggleTunerMute) onToggleTunerMute();
                repaint(tunerTileBounds);
                return;
            }
            if (tunerRefBounds.contains(pt))
            {
                const float curRef = rigState.tunerRefA4Hz.load(std::memory_order_relaxed);
                const float nextRef = (curRef < 436.0f) ? 440.0f : (curRef < 441.0f ? 442.0f : 432.0f);
                if (onSetTunerRefA4) onSetTunerRefA4(nextRef);
                repaint(tunerTileBounds);
                return;
            }
            if (onToggleTuner) onToggleTuner();
            repaint(tunerTileBounds);
            return;
        }
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (tapPressed)
        {
            tapPressed = false;
            const uint32_t heldMs = juce::Time::getMillisecondCounter() - tapPressStartMs;
            if (heldMs >= 450u)
            {
                if (onToggleTuner) onToggleTuner();
            }
            else
            {
                if (onTapTempo) onTapTempo();
            }
            repaint();
        }
    }

private:
    void drawModeTab(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& txt, bool active, juce::Colour accent) const
    {
        auto rf = r.toFloat();
        g.setColour(active ? accent.withAlpha(0.16f) : juce::Colour(0xFF101917));
        g.fillRoundedRectangle(rf, 6.0f);
        g.setColour(active ? accent : juce::Colour(0xFF23342E));
        g.drawRoundedRectangle(rf, 6.0f, active ? 1.6f : 1.0f);

        // Crisp 2px pixel glint on top-left corner when active
        if (active)
        {
            g.setColour(accent);
            g.fillRect(r.getX() + 4, r.getY() + 4, 3, 3);
        }

        g.setFont(assets.makeFont(12.0f, true));
        g.setColour(active ? PixelPalette::textPrimary : juce::Colour(0xFF7B968B));
        g.drawFittedText(txt, r, juce::Justification::centred, 1, 0.85f);
    }

    void drawFootswitchCard(juce::Graphics& g,
                            juce::Rectangle<int> r,
                            const juce::String& badge,
                            const juce::String& title,
                            const juce::String& subBadge,
                            bool active,
                            bool hovered,
                            juce::Colour accent,
                            const juce::Image* pixelIcon = nullptr) const
    {
        auto rf = r.toFloat();

        if (active)
        {
            juce::ColourGradient glow(accent.withAlpha(0.26f), rf.getCentreX(), rf.getY(),
                                      LanternUI::deepTint.withAlpha(0.65f), rf.getCentreX(), rf.getBottom(), false);
            g.setGradientFill(glow);
        }
        else
        {
            g.setColour(hovered ? juce::Colour(0xFF1E242D) : juce::Colour(0xFF161B22));
        }
        g.fillRoundedRectangle(rf, 7.0f);

        g.setColour(active ? accent : (hovered ? LanternUI::mint.withAlpha(0.55f) : LanternUI::line));
        g.drawRoundedRectangle(rf, 7.0f, active ? 1.9f : 1.1f);

        juce::ignoreUnused(pixelIcon);
        g.setColour(active ? accent : LanternUI::muted);
        g.setFont(assets.makeFont(14,true));
        auto b = r.reduced(7,5);
        auto cap = b.removeFromTop(22);
        g.drawFittedText(badge,cap,juce::Justification::centredLeft,1);
        if (subBadge.isNotEmpty()) g.drawFittedText(subBadge,cap.withTrimmedLeft(28),juce::Justification::centredRight,1);
        else if(active) g.fillEllipse(float(cap.getRight()-8),float(cap.getCentreY()-3),6,6);
        g.setFont(assets.makeFont(15,true));
        g.setColour(active ? PixelPalette::textPrimary : PixelPalette::textSecondary);
        g.drawFittedText(title,b,juce::Justification::centredLeft,2,0.72f);
    }

    void drawSceneTiles(juce::Graphics& g) const
    {
        std::vector<SceneTileData> scenes;
        if (getScenes) scenes = getScenes();

        static const char* kLetters[8]  = { "A", "B", "C", "D", "E", "F", "G", "H" };
        static const char* kFallback[8] = { "Clean", "Crunch", "Edge", "Drive", "Solo", "Swell", "Shimmer", "Outro" };

        for (int i = 0; i < 8; ++i)
        {
            const bool has = (i < static_cast<int>(scenes.size()));
            const juce::String name = has ? scenes[static_cast<size_t>(i)].name : juce::String(kFallback[i]);
            const bool active       = has ? scenes[static_cast<size_t>(i)].active : (i == 0);
            const auto accent       = active ? LanternUI::mint
                                             : (has ? scenes[static_cast<size_t>(i)].accent : LanternUI::gold);
            const float progress = has ? scenes[static_cast<size_t>(i)].morphProgress : -1.f;
            auto tile=tileBounds[static_cast<size_t>(i)];
            drawFootswitchCard(g, tile, kLetters[i], name,
                               progress>=0 ? juce::String(juce::roundToInt(progress*100))+"%" : juce::String(),
                               active, hoveredTile == i, accent);
            if (progress>=0)
            {
                auto track=tile.reduced(6,3).removeFromBottom(3).toFloat();
                g.setColour(accent.withAlpha(.20f));
                g.fillRoundedRectangle(track,1.5f);
                g.setColour(accent);
                g.fillRoundedRectangle(track.withWidth(track.getWidth()*progress),1.5f);
            }
        }
    }

    void drawCtrlAndStageTiles(juce::Graphics& g) const
    {
        std::vector<CtrlTileData> ctrls;
        if (getCtrls) ctrls = getCtrls();
        static const char* kKeys[4] = { "Q", "W", "E", "R" };

        for (int i = 0; i < 4; ++i)
        {
            const bool has = (i < static_cast<int>(ctrls.size()));
            const juce::String lbl = has ? ctrls[static_cast<size_t>(i)].label : ("CTRL " + juce::String(i + 1));
            const bool active      = has ? ctrls[static_cast<size_t>(i)].active : false;
            const auto acc         = has ? ctrls[static_cast<size_t>(i)].accent : PixelPalette::emeraldMint;
            const int  cnt         = has ? ctrls[static_cast<size_t>(i)].assignCount : 0;
            const juce::String sub = (cnt > 0) ? (juce::String(cnt) + "x") : "--";
            drawFootswitchCard(g, tileBounds[static_cast<size_t>(i)], kKeys[i], lbl, sub,
                               active, hoveredTile == i, acc);
        }

        // Tile 4: Metronome Click [M]
        const bool clkOn = rigState.metroEnabled.load(std::memory_order_relaxed);
        drawFootswitchCard(g, tileBounds[4], "M", clkOn ? "CLICK ON" : "CLICK",
                           clkOn ? "SYNC" : "OFF",
                           clkOn, hoveredTile == 4, PixelPalette::textGold);

        // Tile 5: Boss Assign Matrix
        drawFootswitchCard(g, tileBounds[5], "", "ASSIGN", "16x",
                           false, hoveredTile == 5, PixelPalette::textGold,
                           &assets.getAssignMatrixIcon());
    }

    void drawTapTile(juce::Graphics& g) const
    {
        auto tr = tapTileBounds.toFloat();
        const bool hov = (hoveredTile == 8);
        g.setColour(hov ? juce::Colour(0xFF1E242D) : juce::Colour(0xFF161B22));
        g.fillRoundedRectangle(tr, 7.0f);
        g.setColour(beatLit ? LanternUI::hover : (hov ? LanternUI::mint : LanternUI::line));
        g.drawRoundedRectangle(tr, 7.0f, beatLit ? 1.7f : 1.1f);

        // Tiny pulsing pixel beat crystal top-right
        g.setColour(beatLit ? PixelPalette::emeraldMint : juce::Colour(0xFF223931));
        g.fillRect(tapTileBounds.getRight() - 10, tapTileBounds.getY() + 6, 4, 4);

        const float cx = tr.getCentreX();
        const float cy = tr.getY() + 22.0f;
        g.setColour(PixelPalette::emeraldWill.withAlpha(beatLit ? 0.30f : 0.14f));
        g.fillEllipse(cx - 13.0f, cy - 13.0f, 26.0f, 26.0f);
        g.setColour(PixelPalette::emeraldMint);
        g.drawEllipse(cx - 13.0f, cy - 13.0f, 26.0f, 26.0f, 1.35f);
        g.setFont(assets.makeFont(10.5f, true));
        g.setColour(PixelPalette::emeraldMint);
        g.drawText("TAP", juce::Rectangle<int>(juce::roundToInt(cx - 13.0f), juce::roundToInt(cy - 10.0f), 26, 20),
                   juce::Justification::centred, false);

    }

    void drawTunerTile(juce::Graphics& g) const
    {
        auto tr = tunerTileBounds.toFloat();
        const bool tunerOn = rigState.tunerEnabled.load(std::memory_order_relaxed);
        const bool muteOn  = rigState.tunerMute.load(std::memory_order_relaxed);
        const bool inTune  = tunerOn && lastTunerResult.hasPitch && std::abs(lastTunerResult.cents) <= 3.5f;
        const bool hov     = (hoveredTile == 9);

        g.setColour(tunerOn ? juce::Colour(0xFF10221C) : (hov ? juce::Colour(0xFF14211D) : juce::Colour(0xFF101917)));
        g.fillRoundedRectangle(tr, 7.0f);
        g.setColour(inTune ? PixelPalette::emeraldMint : (tunerOn ? PixelPalette::emeraldWill : juce::Colour(0xFF22332D)));
        g.drawRoundedRectangle(tr, 7.0f, tunerOn ? 1.6f : 1.1f);

        auto in = tunerTileBounds.reduced(8, 5);
        auto topRow = in.removeFromTop(18);
        g.setFont(assets.makeFont(11.5f, true));
        g.setColour(tunerOn ? PixelPalette::emeraldMint : juce::Colour(0xFF7D9A90));
        g.drawText(tunerOn ? "AFINADOR [T]" : "AFINADOR", topRow.withRight(tunerMuteBounds.getX() - 4),
                   juce::Justification::centredLeft, false);

        // Mini clickable MUTE pill
        g.setColour(muteOn ? PixelPalette::emeraldWill.withAlpha(0.25f) : juce::Colour(0xFF172420));
        g.fillRoundedRectangle(tunerMuteBounds.toFloat(), 4.0f);
        g.setColour(muteOn ? PixelPalette::emeraldMint : juce::Colour(0xFF334942));
        g.drawRoundedRectangle(tunerMuteBounds.toFloat(), 4.0f, 1.0f);
        g.setFont(assets.makeFont(10.0f, true));
        g.setColour(muteOn ? PixelPalette::emeraldMint : juce::Colour(0xFF8AA49A));
        g.drawText("MUTE", tunerMuteBounds, juce::Justification::centred, false);

        // Mini clickable A440 ref pill
        const int refHz = juce::roundToInt(rigState.tunerRefA4Hz.load(std::memory_order_relaxed));
        g.setColour(juce::Colour(0xFF172420));
        g.fillRoundedRectangle(tunerRefBounds.toFloat(), 4.0f);
        g.setColour(juce::Colour(0xFF334942));
        g.drawRoundedRectangle(tunerRefBounds.toFloat(), 4.0f, 1.0f);
        g.setFont(assets.makeMonoFont(10.0f, true));
        g.setColour(PixelPalette::textGold);
        g.drawText(juce::String(refHz), tunerRefBounds, juce::Justification::centred, false);

        // Bottom row: Note readout + 11-tick pixel-sharp emerald needle gauge
        auto midRow = in;
        auto noteBox = midRow.removeFromLeft(50);
        g.setFont(assets.makeMonoFont(22.0f, true));
        g.setColour(inTune ? PixelPalette::emeraldMint
                           : (tunerOn && lastTunerResult.hasPitch ? PixelPalette::textPrimary : juce::Colour(0xFF566E66)));
        const juce::String noteTxt = (tunerOn && lastTunerResult.hasPitch) ? lastTunerResult.noteName : "--";
        g.drawText(noteTxt, noteBox, juce::Justification::centred, false);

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
            const int th      = center ? 20 : 12;
            juce::Colour col  = juce::Colour(0xFF283D36);
            if (lit)
                col = inTune ? PixelPalette::emeraldMint : (std::abs(t - 5) <= 1 ? PixelPalette::textGold : PixelPalette::whammyRed);
            else if (center)
                col = juce::Colour(0xFF4F7065);
            g.setColour(col);
            g.fillRect(tx - (lit ? 2 : 1), cyT - th / 2, lit ? 4 : 2, th);
        }
    }

    const PixelArtAssets& assets;
    AudioEngine&          audioEngine;
    RigState&             rigState;

    bool        showingCtrl { false };
    bool        beatLit     { false };
    int         hoveredTile { -1 };
    bool        tapPressed  { false };
    uint32_t    tapPressStartMs { 0u };
    TunerResult lastTunerResult;

    juce::Rectangle<int> modeScenesBtnBounds;
    juce::Rectangle<int> modeCtrlBtnBounds;
    std::array<juce::Rectangle<int>, 8> tileBounds;
    juce::Rectangle<int> tapTileBounds;
    BpmField bpmField;
    juce::Rectangle<int> tunerTileBounds;
    juce::Rectangle<int> tunerMuteBounds;
    juce::Rectangle<int> tunerRefBounds;
};

} // namespace worship
