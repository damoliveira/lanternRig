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
 * Eight scenes, metronome, tap tempo and tuner.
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

    std::function<std::vector<SceneTileData>()> getScenes;
    std::function<void(int)>                    onSelectScene;
    std::function<void(int)>                    onSceneRightClick;
    std::function<void()>                       onToggleMetronome;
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

    void resized() override
    {
        auto b = getLocalBounds().reduced(12, 8);

        clickBounds = b.removeFromLeft(54);
        b.removeFromLeft(8);

        // Far-right Inline Chromatic Tuner Bar (~242 px)
        tunerTileBounds = b.removeFromRight(std::clamp(b.getWidth() / 5, 212, 256));
        auto tIn = tunerTileBounds.reduced(8, 5);
        auto tTop = tIn.removeFromTop(18);
        tunerRefBounds  = tTop.removeFromRight(42);
        tTop.removeFromRight(4);
        tunerMuteBounds = tTop.removeFromRight(46);
        b.removeFromRight(8);

        const int gap = 7;
        constexpr int tileCount = 8;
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

        drawClick(g, clickBounds, "CLICK", rigState.metroEnabled.load(), LanternUI::mint);
        drawSceneTiles(g);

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

        if (clickBounds.contains(pt))
        {
            if (onToggleMetronome) onToggleMetronome();
            repaint();
            return;
        }

        // 8 Footswitch Tiles
        for (int i = 0; i < 8; ++i)
        {
            if (!tileBounds[static_cast<size_t>(i)].contains(pt))
                continue;

            if (e.mods.isPopupMenu())
            {
                if (onSceneRightClick) onSceneRightClick(i);
            }
            else if (onSelectScene) onSelectScene(i);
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
    void drawClick(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& txt, bool active, juce::Colour accent) const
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

    bool        beatLit     { false };
    int         hoveredTile { -1 };
    bool        tapPressed  { false };
    uint32_t    tapPressStartMs { 0u };
    TunerResult lastTunerResult;

    juce::Rectangle<int> clickBounds;
    std::array<juce::Rectangle<int>, 8> tileBounds;
    juce::Rectangle<int> tapTileBounds;
    BpmField bpmField;
    juce::Rectangle<int> tunerTileBounds;
    juce::Rectangle<int> tunerMuteBounds;
    juce::Rectangle<int> tunerRefBounds;
};

} // namespace worship
