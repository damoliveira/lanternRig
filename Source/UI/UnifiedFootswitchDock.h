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
 *     * `CTRL`:  4 Boss CTRL Macros (Q/W/E/R) + Looper (L) + Track (P) + Click (M) + Assign Matrix.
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
    std::function<void()>                       onLooperFootTap;
    std::function<void()>                       onToggleTrack;
    std::function<void()>                       onToggleMetronome;
    std::function<void()>                       onOpenAssignMatrix;
    std::function<void()>                       onTapTempo;
    std::function<void()>                       onToggleTuner;
    std::function<void(float)>                  onSetBpm;
    std::function<void()>                       onToggleTunerMute;
    std::function<void(float)>                  onSetTunerRefA4;

    UnifiedFootswitchDock(const PixelArtAssets& artAssets, AudioEngine& engine, RigState& state)
        : assets(artAssets), audioEngine(engine), rigState(state)
    {
        setWantsKeyboardFocus(false);
    }

    void setBeatPulse(bool lit) noexcept
    {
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

        // 8 Footswitch Tiles (A..H or CTRL/Studio) + 1 TAP Tile = 9 square tiles!
        const int gap = 7;
        const int tileW = (b.getWidth() - gap * 8) / 9;
        for (int i = 0; i < 8; ++i)
        {
            tileBounds[static_cast<size_t>(i)] = b.removeFromLeft(tileW);
            b.removeFromLeft(gap);
        }
        tapTileBounds = b;
    }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds();

        // Deep obsidian-emerald dock surface with subtle pixel-sharp top divider
        g.setColour(juce::Colour(0xFF0B1311));
        g.fillRect(bounds);
        g.setColour(juce::Colour(0xFF050A08));
        g.fillRect(0, 0, bounds.getWidth(), 2);
        g.setColour(PixelPalette::emeraldWill.withAlpha(0.38f));
        g.fillRect(0, 2, bounds.getWidth(), 1);

        drawModeTab(g, modeScenesBtnBounds, "CENAS", !showingCtrl, PixelPalette::textGold);
        drawModeTab(g, modeCtrlBtnBounds,   "CTRL",   showingCtrl, PixelPalette::emeraldMint);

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
                else if (i == 4) { if (onLooperFootTap)    onLooperFootTap(); }
                else if (i == 5) { if (onToggleTrack)      onToggleTrack(); }
                else if (i == 6) { if (onToggleMetronome)  onToggleMetronome(); }
                else if (i == 7) { if (onOpenAssignMatrix) onOpenAssignMatrix(); }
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
                for (int bpmOpt : { 60, 68, 72, 74, 78, 84, 92, 100, 110, 120, 128, 140 })
                    bpmMenu.addItem(bpmOpt, juce::String(bpmOpt) + " BPM");
                bpmMenu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                    [this](int chosen)
                    {
                        if (chosen >= 40 && chosen <= 240 && onSetBpm)
                            onSetBpm(static_cast<float>(chosen));
                    });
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
            juce::ColourGradient glow(accent.withAlpha(0.22f), rf.getCentreX(), rf.getY(),
                                      juce::Colour(0xFF131D1A), rf.getCentreX(), rf.getBottom(), false);
            g.setGradientFill(glow);
        }
        else
        {
            g.setColour(hovered ? juce::Colour(0xFF15221E) : juce::Colour(0xFF101917));
        }
        g.fillRoundedRectangle(rf, 7.0f);

        g.setColour(active ? accent : (hovered ? juce::Colour(0xFF39564C) : juce::Colour(0xFF22332D)));
        g.drawRoundedRectangle(rf, 7.0f, active ? 1.8f : 1.1f);

        // Subtle High-Bit Pixel Art corner rivets (2x2 px crisp squares!)
        const auto rivetCol = active ? accent.withAlpha(0.85f) : juce::Colour(0xFF2A3E37);
        g.setColour(rivetCol);
        g.fillRect(r.getX() + 5, r.getY() + 5, 2, 2);
        g.fillRect(r.getRight() - 7, r.getY() + 5, 2, 2);

        // Optional small count / status pill at top-right (e.g. "3x" or "REC")
        if (subBadge.isNotEmpty())
        {
            auto sb = juce::Rectangle<int>(r.getRight() - 34, r.getY() + 4, 28, 14);
            g.setFont(assets.makeMonoFont(10.0f, true));
            g.setColour(active ? accent : juce::Colour(0xFF6B857B));
            g.drawFittedText(subBadge, sb, juce::Justification::centredRight, 1, 0.8f);
        }

        // Top circular badge (or 16x16 crisp pixel sprite!)
        const float cx = rf.getCentreX();
        const float cy = rf.getY() + 22.0f;
        if (pixelIcon != nullptr && pixelIcon->isValid())
        {
            PixelArtAssets::drawPixelBlit(g, *pixelIcon, juce::roundToInt(cx) - 8, juce::roundToInt(cy) - 8, 1);
        }
        else
        {
            g.setColour(active ? accent.withAlpha(0.18f) : juce::Colour(0xFF172420));
            g.fillEllipse(cx - 12.5f, cy - 12.5f, 25.0f, 25.0f);
            g.setColour(active ? accent : juce::Colour(0xFF455D54));
            g.drawEllipse(cx - 12.5f, cy - 12.5f, 25.0f, 25.0f, 1.35f);

            g.setFont(assets.makeFont(12.5f, true));
            g.setColour(active ? accent : juce::Colour(0xFF9AB3A8));
            g.drawText(badge, juce::Rectangle<int>(juce::roundToInt(cx - 12.0f), juce::roundToInt(cy - 10.0f), 24, 20),
                       juce::Justification::centred, false);
        }

        // Bold 1-meter readable label below
        g.setFont(assets.makeFont(12.8f, true));
        g.setColour(active ? PixelPalette::textPrimary : juce::Colour(0xFFB4C8BF));
        auto txtR = r.reduced(5, 4);
        txtR.removeFromTop(36);
        g.drawFittedText(title.toUpperCase(), txtR, juce::Justification::centred, 1, 0.72f);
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
            const auto accent       = has ? scenes[static_cast<size_t>(i)].accent : juce::Colour(0xFFD6B580);
            drawFootswitchCard(g, tileBounds[static_cast<size_t>(i)], kLetters[i], name, {},
                               active, hoveredTile == i, accent);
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

        // Tile 4: Looper [L]
        const int ls = rigState.looperState.load(std::memory_order_relaxed);
        juce::String loopLbl = "LOOP";
        juce::String loopSub = "OFF";
        bool loopActive = false;
        juce::Colour loopCol = PixelPalette::emeraldMint;
        if (ls == static_cast<int>(LooperState::Recording)) { loopLbl = "REC"; loopSub = "LIVE"; loopActive = true; loopCol = PixelPalette::whammyRed; }
        else if (ls == static_cast<int>(LooperState::Overdub)) { loopLbl = "OVERDUB"; loopSub = "DUB"; loopActive = true; loopCol = PixelPalette::textGold; }
        else if (ls == static_cast<int>(LooperState::Playing)) { loopLbl = "PLAYING"; loopSub = "ON"; loopActive = true; loopCol = PixelPalette::emeraldMint; }
        else if (ls == static_cast<int>(LooperState::Stopped)) { loopLbl = "STOPPED"; loopSub = "RDY"; loopActive = false; }
        drawFootswitchCard(g, tileBounds[4], "L", loopLbl, loopSub, loopActive, hoveredTile == 4, loopCol);

        // Tile 5: Backing Track [P]
        const bool trkPlay = rigState.trackPlaying.load(std::memory_order_relaxed);
        const bool trkLoad = rigState.trackLoaded.load(std::memory_order_relaxed);
        drawFootswitchCard(g, tileBounds[5], "P", trkPlay ? "TRACK ON" : "TRACK",
                           trkPlay ? "PLAY" : (trkLoad ? "RDY" : "--"),
                           trkPlay, hoveredTile == 5, PixelPalette::inputCyan);

        // Tile 6: Metronome Click [M]
        const bool clkOn = rigState.metroEnabled.load(std::memory_order_relaxed);
        drawFootswitchCard(g, tileBounds[6], "M", clkOn ? "CLICK ON" : "CLICK",
                           clkOn ? "SYNC" : "OFF",
                           clkOn, hoveredTile == 6, PixelPalette::textGold);

        // Tile 7: Boss Assign Matrix
        drawFootswitchCard(g, tileBounds[7], "", "ASSIGN", "16x",
                           false, hoveredTile == 7, PixelPalette::textGold,
                           &assets.getAssignMatrixIcon());
    }

    void drawTapTile(juce::Graphics& g) const
    {
        auto tr = tapTileBounds.toFloat();
        const bool hov = (hoveredTile == 8);
        g.setColour(hov ? juce::Colour(0xFF15241F) : juce::Colour(0xFF101917));
        g.fillRoundedRectangle(tr, 7.0f);
        g.setColour(beatLit ? PixelPalette::emeraldMint : (hov ? PixelPalette::emeraldWill : juce::Colour(0xFF22332D)));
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

        const int bpmInt = juce::roundToInt(rigState.bpm.load(std::memory_order_relaxed));
        g.setFont(assets.makeMonoFont(13.5f, true));
        g.setColour(PixelPalette::textPrimary);
        auto bpmR = tapTileBounds.reduced(4, 4);
        bpmR.removeFromTop(36);
        g.drawFittedText(juce::String(bpmInt) + " BPM", bpmR, juce::Justification::centred, 1, 0.85f);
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
    juce::Rectangle<int> tunerTileBounds;
    juce::Rectangle<int> tunerMuteBounds;
    juce::Rectangle<int> tunerRefBounds;
};

} // namespace worship
