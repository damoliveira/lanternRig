#include "MainComponent.h"
#include "DSP/TransposeSection.h"
#include "DSP/WorshipPadSynth.h"
#include "UI/AssignMatrixDialog.h"
#include "UI/AudioSettingsDialog.h"
#include "UI/CallModeDialog.h"
#include "UI/GlobalEqDialog.h"
#include "UI/MidiMapDialog.h"
#include "UI/PhoneRemoteDialog.h"
#include "UI/StudioSuiteDialog.h"
#include "UI/SystemTelemetryDialog.h"
#include "UI/WorshipPadDialog.h"
#include <algorithm>
#include <cmath>

#if JUCE_WINDOWS
    #include <windows.h>
    #include <psapi.h>
#endif

namespace worship
{

namespace
{
inline int snap2(int v) noexcept { return (v / 2) * 2; }

// Phase 9 Dirty-Flag UI Helpers: prevent redundant JUCE widget repaints when idle!
inline void setLabelIfChanged(juce::Label& lbl, const juce::String& text)
{
    if (lbl.getText() != text)
        lbl.setText(text, juce::dontSendNotification);
}

inline void setLabelColourIfChanged(juce::Label& lbl, int colourId, juce::Colour col)
{
    if (lbl.findColour(colourId) != col)
        lbl.setColour(colourId, col);
}

inline void setButtonIfChanged(juce::TextButton& btn, const juce::String& text,
                               juce::Colour bg, juce::Colour fg)
{
    if (btn.getButtonText() != text)
        btn.setButtonText(text);
    if (btn.findColour(juce::TextButton::buttonColourId) != bg)
        btn.setColour(juce::TextButton::buttonColourId, bg);
    if (btn.findColour(juce::TextButton::textColourOffId) != fg)
        btn.setColour(juce::TextButton::textColourOffId, fg);
}
} // namespace

// =============================================================================
// MeterWidget — RPG HP-Style Segmented Pixel Energy Bar (Green -> Gold -> Red)
// =============================================================================
MeterWidget::MeterWidget(bool isStereoMeter) : stereo(isStereoMeter) {}

void MeterWidget::setLevels(float peakL, float rmsL, float peakR, float rmsR)
{
    if (std::abs(peakL - pL) > 0.002f || std::abs(rmsL - rL) > 0.002f
        || std::abs(peakR - pR) > 0.002f || std::abs(rmsR - rR) > 0.002f)
    {
        pL = peakL; rL = rmsL; pR = peakR; rR = rmsR;
        repaint();
    }
}

float MeterWidget::linearToNorm(float lin) noexcept
{
    if (lin <= 1.0e-5f) return 0.0f;
    const float db = juce::Decibels::gainToDecibels(lin, -60.0f);
    return std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
}

void MeterWidget::drawBar(juce::Graphics& g, juce::Rectangle<int> area, float peakLin, float rmsLin) const
{
    const int x = snap2(area.getX());
    const int y = snap2(area.getY());
    const int w = std::max(10, snap2(area.getWidth()) - 4);
    const int h = std::max(6, snap2(area.getHeight()));

    // Power Battery outer titanium casing + right terminal nub
    g.setColour(PixelPalette::outlineDark);
    g.fillRect(x, y, w, h);
    g.setColour(PixelPalette::bevelLight);
    g.fillRect(x + w, y + std::max(1, h / 4), 4, std::max(2, h / 2));
    g.setColour(PixelPalette::panelWell);
    g.fillRect(x + 2, y + 2, w - 4, h - 4);

    const int innerW = w - 6;
    const int innerH = std::max(2, h - 6);
    const int segStep = 6; // 4px glowing Power Battery cell + 2px pixel divider
    const int numSegs = std::max(1, innerW / segStep);

    const float rmsNorm  = linearToNorm(rmsLin);
    const float peakNorm = linearToNorm(peakLin);
    const int   litSegs  = static_cast<int>(std::round(rmsNorm * static_cast<float>(numSegs)));
    const int   peakIdx  = static_cast<int>(std::round(peakNorm * static_cast<float>(numSegs - 1)));

    for (int i = 0; i < numSegs; ++i)
    {
        const float frac = static_cast<float>(i) / static_cast<float>(std::max(1, numSegs - 1));
        const juce::Colour segCol = (frac < 0.65f)
            ? PixelPalette::emeraldWill // Willpower Emerald Power Cell
            : (frac < 0.86f ? PixelPalette::textGold     // Solar Gold Warning
                            : PixelPalette::whammyRed);  // Rage Crimson Clip

        const int sx = x + 3 + i * segStep;
        if (i < litSegs)
        {
            g.setColour(segCol);
            g.fillRect(sx, y + 3, 4, innerH);
            g.setColour(segCol.brighter(0.55f));
            g.fillRect(sx, y + 3, 4, std::min(2, innerH));
        }
        else if (peakNorm > 0.01f && i == peakIdx)
        {
            g.setColour(peakNorm > 0.92f ? juce::Colour(0xFFFF4D4F) : juce::Colour(0xFFD1FAE5));
            g.fillRect(sx, y + 3, 4, innerH);
        }
        else
        {
            g.setColour(juce::Colour(0xFF0E211A));
            g.fillRect(sx, y + 3, 4, innerH);
        }
    }
}

void MeterWidget::paint(juce::Graphics& g)
{
    auto b = getLocalBounds();
    if (!stereo)
    {
        drawBar(g, b, pL, rL);
    }
    else
    {
        const int h = (b.getHeight() - 2) / 2;
        drawBar(g, b.withHeight(h), pL, rL);
        drawBar(g, b.withY(b.getY() + h + 2).withHeight(h), pR, rR);
    }
}

// =============================================================================
// GateGrMeter — Pixel-Segmented Shield Bar
// =============================================================================
void GateGrMeter::setReductionDb(float grDb)
{
    const float clamped = std::clamp(grDb, -60.0f, 0.0f);
    if (std::abs(clamped - reductionDb) > 0.25f)
    {
        reductionDb = clamped;
        repaint();
    }
}

void GateGrMeter::paint(juce::Graphics& g)
{
    auto b = getLocalBounds();
    g.setColour(PixelPalette::outlineDark);
    g.fillRect(b);
    auto inner = b.reduced(2);
    g.setColour(PixelPalette::panelWell);
    g.fillRect(inner);

    const float norm = std::clamp(-reductionDb / 60.0f, 0.0f, 1.0f);
    const int segStep = 6;
    const int numSegs = std::max(1, inner.getWidth() / segStep);
    const int litSegs = static_cast<int>(std::round(norm * static_cast<float>(numSegs)));

    for (int i = 0; i < numSegs; ++i)
    {
        const int sx = inner.getRight() - 4 - i * segStep;
        if (sx < inner.getX()) break;
        g.setColour(i < litSegs ? PixelPalette::emeraldWill : juce::Colour(0xFF0E211A));
        g.fillRect(sx, inner.getY() + 1, 4, std::max(2, inner.getHeight() - 2));
    }
}

// =============================================================================
// PixelGrBar — Compact Pixel-Segmented GR / Ducking Activity Bar
// =============================================================================
PixelGrBar::PixelGrBar(float maxDbRange, juce::Colour accentColour)
    : maxDb(std::max(1.0f, maxDbRange)), accent(accentColour) {}

void PixelGrBar::setReductionDb(float grDb)
{
    const float clamped = std::clamp(grDb, -maxDb, 0.0f);
    if (std::abs(clamped - reductionDb) > 0.15f)
    {
        reductionDb = clamped;
        repaint();
    }
}

void PixelGrBar::paint(juce::Graphics& g)
{
    auto b = getLocalBounds();
    g.setColour(PixelPalette::outlineDark);
    g.fillRect(b);
    auto inner = b.reduced(2);
    g.setColour(PixelPalette::panelWell);
    g.fillRect(inner);

    const float norm = std::clamp(-reductionDb / maxDb, 0.0f, 1.0f);
    const int segStep = 5;
    const int numSegs = std::max(1, inner.getWidth() / segStep);
    const int litSegs = static_cast<int>(std::round(norm * static_cast<float>(numSegs)));

    for (int i = 0; i < numSegs; ++i)
    {
        const int sx = inner.getRight() - 3 - i * segStep;
        if (sx < inner.getX()) break;
        const bool isLit = (i < litSegs);
        g.setColour(isLit ? accent : juce::Colour(0xFF0E211A));
        g.fillRect(sx, inner.getY() + 1, 3, std::max(2, inner.getHeight() - 2));
    }
}

// =============================================================================
// WahSweepBar — Animated Pixel Filter Sweep Meter (Auto-Wah & Manual Wah)
// =============================================================================
void WahSweepBar::setSweep(float norm01, bool engaged)
{
    const float clamped = std::clamp(norm01, 0.0f, 1.0f);
    if (std::abs(clamped - sweep) > 0.008f || engaged != active)
    {
        sweep  = clamped;
        active = engaged;
        repaint();
    }
}

void WahSweepBar::paint(juce::Graphics& g)
{
    auto b = getLocalBounds();
    g.setColour(PixelPalette::outlineDark);
    g.fillRect(b);
    auto inner = b.reduced(2);
    g.setColour(PixelPalette::panelWell);
    g.fillRect(inner);

    const int segStep = 6;
    const int numSegs = std::max(1, inner.getWidth() / segStep);
    const int peakIdx = std::clamp(static_cast<int>(std::round(sweep * static_cast<float>(numSegs - 1))), 0, numSegs - 1);

    for (int i = 0; i < numSegs; ++i)
    {
        const int sx = inner.getX() + i * segStep + 1;
        if (sx + 4 > inner.getRight()) break;
        const int dist = std::abs(i - peakIdx);
        juce::Colour col(0xFF0E211A);
        if (active)
        {
            if (dist == 0)      col = PixelPalette::wahMagenta;
            else if (dist == 1) col = PixelPalette::wahLime;
            else if (i < peakIdx) col = PixelPalette::wahLime.withAlpha(0.35f);
        }
        else if (dist == 0)
        {
            col = PixelPalette::wahLime.withAlpha(0.45f);
        }
        g.setColour(col);
        g.fillRect(sx, inner.getY() + 1, 4, std::max(2, inner.getHeight() - 2));
    }
}

// =============================================================================
// TunerDisplayWidget — Battle-Gauge Chromatic Tuner with Pixel Sparkles
// =============================================================================
TunerDisplayWidget::TunerDisplayWidget(const PixelArtAssets& artAssets)
    : assets(artAssets) {}

void TunerDisplayWidget::setActive(bool isActive)
{
    if (active != isActive)
    {
        active = isActive;
        repaint();
    }
}

void TunerDisplayWidget::setResult(const TunerResult& res, int animTick)
{
    result = res;
    sparkleTick = animTick;
    repaint();
}

void TunerDisplayWidget::paint(juce::Graphics& g)
{
    auto b = getLocalBounds();
    const bool inTune = active && result.hasPitch && std::abs(result.cents) <= 3.0f;

    PixelArtAssets::drawPixelFrame(g, b,
                                   PixelPalette::panelWell,
                                   PixelPalette::outlineDark,
                                   inTune ? PixelPalette::ts8Glow : (active ? PixelPalette::inputCyan : PixelPalette::bevelLight),
                                   PixelPalette::bevelShadow,
                                   false);

    if (!active)
    {
        g.setColour(PixelPalette::textSecondary);
        g.setFont(assets.makeFont(14.5f, true));
        g.drawText("Tuner [T]", b, juce::Justification::centred, false);
        return;
    }

    auto inner = b.reduced(6, 2);
    auto noteBox = inner.removeFromLeft(66);

    // 38-44 pt Ultra-Clear Chromatic Tuner Note Readout (readable from 1+ meter!)
    const float notePt = std::min(44.0f, static_cast<float>(noteBox.getHeight()) * 0.92f);
    g.setFont(assets.makeFont(notePt / std::max(1.0f, assets.getTextScale()), true));
    g.setColour(PixelPalette::textShadow);
    g.drawFittedText(result.hasPitch ? result.noteName : "--", noteBox.translated(1, 1), juce::Justification::centred, 1, 0.72f);
    g.setColour(inTune ? PixelPalette::ts8Glow : (result.hasPitch ? PixelPalette::textGold : PixelPalette::textMuted));
    g.drawFittedText(result.hasPitch ? result.noteName : "--", noteBox, juce::Justification::centred, 1, 0.72f);

    // Emerald + White Light Power Ring pixel sparkles when locked within ±3 cents!
    if (inTune)
    {
        const int f1 = (sparkleTick / 3) % 3;
        const int f2 = (sparkleTick / 3 + 1) % 3;
        PixelArtAssets::drawPixelBlit(g, assets.getStarTwinkleFrame(f1), b.getX() + 3, b.getY() + 3, 1, PixelPalette::emeraldMint);
        PixelArtAssets::drawPixelBlit(g, assets.getStarTwinkleFrame(f2), b.getRight() - 11, b.getY() + 3, 1, juce::Colour(0xFFEAF5EF));
    }

    auto barArea = inner.reduced(2, 0);
    auto topText = barArea.removeFromTop(18);
    g.setFont(assets.makeMonoFont(13.5f, true));
    g.setColour(inTune ? PixelPalette::ts8Glow : (result.hasPitch ? PixelPalette::textPrimary : PixelPalette::textSecondary));

    if (result.hasPitch)
    {
        const juce::String dirTag = inTune ? "OK" : (result.cents < 0.0f ? "FLAT <" : "> SHARP");
        const juce::String centsStr = (result.cents >= 0.0f ? "+" : "") + juce::String(result.cents, 1) + "c";
        g.drawFittedText(centsStr + " " + dirTag, topText, juce::Justification::centred, 1, 0.72f);
    }
    else
    {
        g.drawFittedText("Play note...", topText, juce::Justification::centred, 1, 0.78f);
    }

    // Wide high-contrast Power Ring calibration rail
    auto rail = barArea.reduced(2, 4);
    g.setColour(PixelPalette::outlineDark);
    g.fillRect(rail);
    g.setColour(juce::Colour(0xFF0F221B));
    g.fillRect(rail.reduced(2, 2));

    // Wide glowing center lock zone marker
    const int cx = snap2(rail.getCentreX());
    g.setColour(inTune ? PixelPalette::ts8Glow : PixelPalette::textGold);
    g.fillRect(cx - 3, rail.getY(), 6, rail.getHeight());

    if (result.hasPitch)
    {
        const float norm = std::clamp(result.cents / 50.0f, -1.0f, 1.0f);
        const int nx = snap2(cx + static_cast<int>(std::round(norm * static_cast<float>(rail.getWidth()) * 0.44f)));
        const juce::Colour cursorCol = inTune
            ? PixelPalette::ts8Glow
            : (std::abs(result.cents) < 12.0f ? PixelPalette::textGold : PixelPalette::whammyRed);
        g.setColour(PixelPalette::outlineDark);
        g.fillRect(nx - 6, rail.getY() - 2, 12, rail.getHeight() + 4);
        g.setColour(cursorCol);
        g.fillRect(nx - 4, rail.getY(), 8, rail.getHeight());
        g.setColour(PixelPalette::textPrimary);
        g.fillRect(nx - 1, rail.getY(), 2, 2);
    }
}

// =============================================================================
// BeatLedWidget — Neon Pulsing Pixel Beat Crystal
// =============================================================================
void BeatLedWidget::setBrightness(float b)
{
    const float clamped = std::clamp(b, 0.0f, 1.0f);
    if (std::abs(clamped - brightness) > 0.04f)
    {
        brightness = clamped;
        repaint();
    }
}

void BeatLedWidget::paint(juce::Graphics& g)
{
    const int cx = snap2(getWidth() / 2);
    const int cy = snap2(getHeight() / 2);

    // Pixel diamond crystal
    g.setColour(PixelPalette::outlineDark);
    g.fillRect(cx - 4, cy - 6, 8, 12);
    g.fillRect(cx - 6, cy - 4, 12, 8);

    const auto col = juce::Colour(0xFF0F241C).interpolatedWith(PixelPalette::emeraldMint, brightness);
    g.setColour(col);
    g.fillRect(cx - 4, cy - 2, 8, 4);
    g.fillRect(cx - 2, cy - 4, 4, 8);

    if (brightness > 0.45f)
    {
        g.setColour(juce::Colours::white.withAlpha(brightness));
        g.fillRect(cx - 2, cy - 2, 2, 2);
    }
}

// =============================================================================
// FreezePadButton (Latch / Hold Momentary Reverb Pad Sustain)
// =============================================================================
FreezePadButton::FreezePadButton(const juce::String& text)
    : juce::TextButton(text)
{
    setClickingTogglesState(false);
    setFrozenVisual(false);
}

void FreezePadButton::setLatchMode(bool shouldLatch)
{
    latchMode = shouldLatch;
}

void FreezePadButton::setFrozenVisual(bool isFrozen)
{
    setToggleState(isFrozen, juce::dontSendNotification);
    setButtonText(isFrozen ? "* FROZEN *" : "FREEZE/PAD");
    setColour(juce::TextButton::buttonColourId,   juce::Colour(0xFF12261F));
    setColour(juce::TextButton::buttonOnColourId, PixelPalette::hopeBlue);
    setColour(juce::TextButton::textColourOffId,  juce::Colour(0xFFBAE6FD));
    setColour(juce::TextButton::textColourOnId,   PixelPalette::textDarkInk);
}

void FreezePadButton::mouseDown(const juce::MouseEvent& e)
{
    juce::TextButton::mouseDown(e);
    if (!e.mods.isLeftButtonDown())
        return;

    if (latchMode)
    {
        const bool next = !getToggleState();
        setFrozenVisual(next);
        if (onFreezeChanged)
            onFreezeChanged(next);
    }
    else
    {
        setFrozenVisual(true);
        if (onFreezeChanged)
            onFreezeChanged(true);
    }
}

void FreezePadButton::mouseUp(const juce::MouseEvent& e)
{
    juce::TextButton::mouseUp(e);
    if (!latchMode && getToggleState())
    {
        setFrozenVisual(false);
        if (onFreezeChanged)
            onFreezeChanged(false);
    }
}

// =============================================================================
// CtrlMacroButton — High-Bit Pixel Art Programmable CTRL Macro Button
// =============================================================================
CtrlMacroButton::CtrlMacroButton(const PixelArtAssets& artAssets, const juce::String& shortcutKey)
    : assets(artAssets), keyTag(shortcutKey)
{
    setWantsKeyboardFocus(false);
}

void CtrlMacroButton::configure(const CtrlMacroConfig& cfg, int assignCount, bool isActive)
{
    config     = cfg;
    numAssigns = assignCount;
    active     = isActive;
    repaint();
}

void CtrlMacroButton::setAnimTick(int tick)
{
    if (active && (tick / 4) != (animTick / 4))
    {
        animTick = tick;
        repaint();
    }
}

void CtrlMacroButton::paint(juce::Graphics& g)
{
    const auto accent = AssignManager::getCtrlColour(config.color);
    const auto bodyCol = active ? accent.darker(0.15f) : juce::Colour(0xFF11241D);
    PixelArtAssets::drawPixelButton(g, getLocalBounds().reduced(1), bodyCol, accent, hovered, pressed, active);

    auto r = getLocalBounds().reduced(6, 3);
    if (pressed) r.translate(0, 1);

    // Shortcut key badge [Q]..[R]
    auto keyBox = r.removeFromLeft(26).reduced(0, 2);
    g.setColour(PixelPalette::outlineDark);
    g.fillRect(keyBox);
    g.setColour(active ? PixelPalette::textGold : accent);
    g.setFont(assets.makeMonoFont(13.5f, true));
    g.drawFittedText(keyTag, keyBox, juce::Justification::centred, 1, 0.8f);

    // Assign count pill on right (e.g. "6x")
    auto cntBox = r.removeFromRight(34).reduced(0, 2);
    g.setColour(PixelPalette::outlineDark);
    g.fillRect(cntBox);
    g.setColour(numAssigns > 0 ? PixelPalette::textGold : PixelPalette::textMuted);
    g.setFont(assets.makeMonoFont(13.0f, true));
    g.drawFittedText(numAssigns > 0 ? (juce::String(numAssigns) + "x") : "--", cntBox, juce::Justification::centred, 1, 0.8f);

    // Custom macro label (18 pt Bold — readable from 1+ meter!)
    const bool brightFill = active && (bodyCol.getPerceivedBrightness() > 0.62f);
    g.setFont(assets.makeFont(18.0f, true));
    if (!brightFill)
    {
        g.setColour(PixelPalette::textShadow);
        g.drawFittedText(config.label, r.translated(1, 1), juce::Justification::centred, 1, 0.72f);
    }
    g.setColour(brightFill ? PixelPalette::textDarkInk : PixelPalette::textPrimary);
    g.drawFittedText(config.label, r, juce::Justification::centred, 1, 0.72f);

    // Pixel sparkle star when active!
    if (active)
    {
        const int f = (animTick / 4) % 3;
        PixelArtAssets::drawPixelBlit(g, assets.getStarTwinkleFrame(f), r.getX() + 2, r.getY() + 1, 1);
    }
}

void CtrlMacroButton::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown())
        return;
    pressed = true;
    repaint();
    if (config.momentary)
    {
        if (onMomentaryState)
            onMomentaryState(true);
    }
    else
    {
        if (onToggleTrigger)
            onToggleTrigger();
    }
}

void CtrlMacroButton::mouseUp(const juce::MouseEvent&)
{
    pressed = false;
    repaint();
    if (config.momentary && onMomentaryState)
        onMomentaryState(false);
}

// =============================================================================
// SceneSlotButton — 8 Gapless Scenes Bar (S1..S8, Shortcuts F1..F8)
// =============================================================================
SceneSlotButton::SceneSlotButton(const PixelArtAssets& artAssets, int sceneIdx)
    : assets(artAssets), index(sceneIdx)
{
    setRepaintsOnMouseActivity(false);
}

void SceneSlotButton::configure(const SceneSnapshot& snap, bool isActive)
{
    if (label == snap.name && color == snap.color && active == isActive)
        return;
    label  = snap.name;
    color  = snap.color;
    active = isActive;
    repaint();
}

void SceneSlotButton::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds();
    const auto accent = AssignManager::getCtrlColour(color);
    const juce::Colour fill = active ? accent
                            : hovered ? juce::Colour(0xFF17362A)
                                      : juce::Colour(0xFF10211B);
    const juce::Colour topHl = active ? PixelPalette::emeraldMint : accent;

    PixelArtAssets::drawPixelFrame(g, bounds, fill, PixelPalette::outlineDark, topHl, PixelPalette::bevelShadow, false);

    // Top 3px accent bar when inactive
    if (!active)
    {
        g.setColour(accent);
        g.fillRect(bounds.getX() + 4, bounds.getY() + 2, std::max(4, bounds.getWidth() - 8), 3);
    }

    auto r = bounds.reduced(5, 3);
    auto fnTag = r.removeFromLeft(28).reduced(0, 2);
    g.setColour(PixelPalette::outlineDark);
    g.fillRect(fnTag);
    g.setColour(active ? PixelPalette::textGold : accent);
    g.setFont(assets.makeMonoFont(12.0f, true));
    g.drawFittedText("F" + juce::String(index + 1), fnTag, juce::Justification::centred, 1, 0.8f);

    r.removeFromLeft(4);
    const bool brightFill = active && (fill.getPerceivedBrightness() > 0.50f);
    g.setFont(assets.makeFont(14.5f, true));
    if (!brightFill)
    {
        g.setColour(PixelPalette::textShadow);
        g.drawFittedText(label, r.translated(1, 1), juce::Justification::centredLeft, 1, 0.75f);
    }
    g.setColour(brightFill ? PixelPalette::textDarkInk : PixelPalette::textPrimary);
    g.drawFittedText(label, r, juce::Justification::centredLeft, 1, 0.75f);
}

void SceneSlotButton::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isRightButtonDown())
    {
        if (onRightClickMenu)
            onRightClickMenu();
        return;
    }
    if (e.mods.isLeftButtonDown() && onSelect)
        onSelect();
}

// =============================================================================
// MidiLearnOverlay — Pulsing Gold Pixel Target Selector for Global MIDI Learn
// =============================================================================
MidiLearnOverlay::MidiLearnOverlay(const PixelArtAssets& artAssets,
                                   MidiControllerManager& midiMgr,
                                   std::vector<MidiLearnRegion>& learnRegions,
                                   std::vector<juce::Component*> passThroughControls)
    : assets(artAssets),
      midiManager(midiMgr),
      regions(learnRegions),
      passThrough(std::move(passThroughControls))
{
    setInterceptsMouseClicks(true, true);
}

void MidiLearnOverlay::setPulsePhase(float phase)
{
    pulsePhase = phase;
    if (isVisible())
        repaint();
}

bool MidiLearnOverlay::hitTest(int x, int y)
{
    // Allow clicking MIDI LEARN / MIDI MAP / PHONE buttons directly while Learn is active
    for (auto* c : passThrough)
    {
        if (c != nullptr && c->isVisible() && c->getBounds().contains(x, y))
            return false;
    }
    return true;
}

void MidiLearnOverlay::paint(juce::Graphics& g)
{
    // Subtle translucent dim so pulsing gold pixel targets pop like an RPG command menu
    g.setColour(juce::Colour(0x55080B16));
    g.fillAll();

    const auto armed = midiManager.getArmedTarget();

    for (const auto& reg : regions)
    {
        if (reg.component == nullptr || !reg.component->isVisible())
            continue;

        const auto r = reg.component->getBounds().expanded(2);
        const bool isArmed = (armed == reg.target);
        PixelArtAssets::drawMidiLearnHighlight(g, r, isArmed, pulsePhase);

        const int cc = midiManager.getCcForTarget(reg.target);
        if (isArmed || cc >= 0)
        {
            const juce::String badge = isArmed ? "WAIT CC" : ("CC" + juce::String(cc));
            const int bw = isArmed ? 54 : 34;
            const auto tagRect = juce::Rectangle<int>(r.getX(), std::max(0, r.getY() - 2), bw, 13);
            g.setColour(isArmed ? PixelPalette::whammyRed : PixelPalette::outlineDark);
            g.fillRect(tagRect);
            g.setColour(isArmed ? PixelPalette::textGold : PixelPalette::learnGold);
            g.drawRect(tagRect, 1);
            g.setFont(assets.makeFont(8.0f, true));
            g.drawText(badge, tagRect, juce::Justification::centred, false);
        }
    }
}

void MidiLearnOverlay::mouseDown(const juce::MouseEvent& e)
{
    const auto pt = e.getPosition();
    for (const auto& reg : regions)
    {
        if (reg.component != nullptr && reg.component->isVisible() && reg.component->getBounds().expanded(3).contains(pt))
        {
            midiManager.armTargetForLearn(reg.target);
            repaint();
            return;
        }
    }
    midiManager.disarmLearn();
    repaint();
}

// =============================================================================
// MainComponent — High-Bit Pixel Art Command Deck
// =============================================================================
MainComponent::MainComponent()
    : audioEngine(rigState)
{
    setLookAndFeel(&pixelLnf);
    setWantsKeyboardFocus(true);

    AudioEngine::ensureWorkspaceFolders();
    lastNamDir = AudioEngine::getModelsDirectory();
    lastIrDir  = AudioEngine::getIrsDirectory();
    presetManager = std::make_unique<PresetManager>(AudioEngine::getPresetsDirectory(),
                                                    AudioEngine::getLibraryDirectory());

    // -------------------------------------------------------------------------
    // Top Command HUD Bar
    // -------------------------------------------------------------------------
    titleLabel.setText("LanternRig", juce::dontSendNotification);
    titleLabel.setFont(juce::FontOptions(19.5f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, PixelPalette::emeraldMint);
    addAndMakeVisible(titleLabel);

    // Phase 10 Dual View Switcher: BOARD (All-In-One) <-> CHAIN (Modular Chain + Amp Faceplate) [Key: V]
    auto setupViewBtn = [this](juce::TextButton& b, const juce::String& tip, bool isChain)
    {
        b.setWantsKeyboardFocus(false);
        b.setClickingTogglesState(false);
        b.setColour(juce::TextButton::buttonColourId,   juce::Colour(0xFF12261F));
        b.setColour(juce::TextButton::buttonOnColourId, isChain ? PixelPalette::bbGold : PixelPalette::emeraldWill);
        b.setColour(juce::TextButton::textColourOffId,  PixelPalette::textSecondary);
        b.setColour(juce::TextButton::textColourOnId,   PixelPalette::textDarkInk);
        b.setTooltip(tip);
        b.onClick = [this, isChain] { setViewMode(isChain); };
        addAndMakeVisible(b);
    };
    setupViewBtn(viewAllInOneButton, "All-In-One Pedalboard View [Shortcut: V]", false);
    setupViewBtn(viewChainButton,    "Modular Chain Editor & Amp Faceplate View [Shortcut: V]", true);
    viewAllInOneButton.setToggleState(true, juce::dontSendNotification);
    viewChainButton.setToggleState(false, juce::dontSendNotification);

    driverBadgeLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    driverBadgeLabel.getProperties().set("mono", true);
    driverBadgeLabel.setColour(juce::Label::textColourId, PixelPalette::inputCyan);
    driverBadgeLabel.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
    driverBadgeLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(driverBadgeLabel);

    tunerButton.setWantsKeyboardFocus(false);
    tunerButton.setClickingTogglesState(false);
    tunerButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF11231C));
    tunerButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xFF0284C7));
    tunerButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    tunerButton.setTooltip("Battle-Gauge Chromatic Tuner [Shortcut: T]");
    tunerButton.onClick = [this] { toggleTuner(); };
    addAndMakeVisible(tunerButton);

    tunerMuteButton.setWantsKeyboardFocus(false);
    tunerMuteButton.setToggleState(true, juce::dontSendNotification);
    tunerMuteButton.setColour(juce::ToggleButton::textColourId, PixelPalette::textMuted);
    tunerMuteButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::inputCyan);
    tunerMuteButton.onClick = [this] { rigState.tunerMute.store(tunerMuteButton.getToggleState(), std::memory_order_relaxed); };
    addAndMakeVisible(tunerMuteButton);

    for (int hz = 432; hz <= 445; ++hz)
        tunerRefA4Box.addItem("A" + juce::String(hz), hz);
    tunerRefA4Box.setSelectedId(440, juce::dontSendNotification);
    tunerRefA4Box.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    tunerRefA4Box.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
    tunerRefA4Box.setTooltip("Tuner Reference Pitch A4 (432-445 Hz)");
    tunerRefA4Box.onChange = [this]
    {
        const float refHz = static_cast<float>(std::clamp(tunerRefA4Box.getSelectedId(), 432, 445));
        rigState.tunerRefA4Hz.store(refHz, std::memory_order_relaxed);
    };
    addAndMakeVisible(tunerRefA4Box);
    addAndMakeVisible(tunerDisplay);

    tapTempoButton.setWantsKeyboardFocus(false);
    tapTempoButton.setColour(juce::TextButton::buttonColourId, PixelPalette::delayTeal.darker(0.35f));
    tapTempoButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    tapTempoButton.setTooltip("Tap Tempo [Shortcut: Spacebar]");
    tapTempoButton.onClick = [this] { registerTapTempo(); };
    addAndMakeVisible(tapTempoButton);

    beatAnchorMs = juce::Time::getMillisecondCounterHiRes();
    addAndMakeVisible(beatLed);

    bpmTopLabel.setText("74 BPM", juce::dontSendNotification);
    bpmTopLabel.setFont(juce::FontOptions(18.5f, juce::Font::bold));
    bpmTopLabel.getProperties().set("mono", true);
    bpmTopLabel.setColour(juce::Label::textColourId, PixelPalette::delayNeon);
    bpmTopLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(bpmTopLabel);

    addAndMakeVisible(inputMeter);
    addAndMakeVisible(outputMeter);

    clipLedButton.setWantsKeyboardFocus(false);
    clipLedButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF281B25));
    clipLedButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFF8A5A60));
    clipLedButton.setTooltip("Input Clip Alert — click to clear");
    clipLedButton.onClick = [this] { rigState.inputClipped.store(false, std::memory_order_relaxed); };
    addAndMakeVisible(clipLedButton);

    limiterLedLabel.setText("LIM", juce::dontSendNotification);
    limiterLedLabel.setFont(juce::FontOptions(9.0f, juce::Font::bold));
    limiterLedLabel.setJustificationType(juce::Justification::centred);
    limiterLedLabel.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
    limiterLedLabel.setColour(juce::Label::textColourId, PixelPalette::textMuted);
    addAndMakeVisible(limiterLedLabel);

    cpuTelemetryButton.setWantsKeyboardFocus(false);
    cpuTelemetryButton.setColour(juce::TextButton::buttonColourId, PixelPalette::panelWell);
    cpuTelemetryButton.setColour(juce::TextButton::textColourOffId, PixelPalette::ts8Glow);
    cpuTelemetryButton.setTooltip("System Telemetry & Performance HUD: Live DSP Avg/Peak, RAM, XRuns, ULTRA/BALANCED Quality & 16-Module Sleep Matrix");
    cpuTelemetryButton.onClick = [this] { openSystemTelemetryDialog(); };
    addAndMakeVisible(cpuTelemetryButton);

    latencyLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    latencyLabel.getProperties().set("mono", true);
    latencyLabel.setColour(juce::Label::textColourId, PixelPalette::ts8Glow);
    latencyLabel.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
    latencyLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(latencyLabel);

    textSizeButton.setWantsKeyboardFocus(false);
    textSizeButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF142A22));
    textSizeButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
    textSizeButton.setTooltip("Stage Text Size: A (100%) -> A+ (115%) -> A++ (130% Stage Mode) — saved in global_settings.json");
    textSizeButton.onClick = [this] { cycleTextSizeMode(); };
    addAndMakeVisible(textSizeButton);

    audioSettingsButton.setWantsKeyboardFocus(false);
    audioSettingsButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF152D24));
    audioSettingsButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    audioSettingsButton.setTooltip("ASIO / WASAPI Exclusive & USB-MIDI Settings (includes Open ASIO Control Panel)");
    audioSettingsButton.onClick = [this] { AudioSettingsDialog::show(pixelAssets, audioEngine, rigState, this); };
    addAndMakeVisible(audioSettingsButton);

    // -------------------------------------------------------------------------
    // Pokémon RPG Bank / Patch / Library & MIDI / Phone Remote Sub-Bar
    // -------------------------------------------------------------------------
    bankBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    bankBox.setColour(juce::ComboBox::textColourId, PixelPalette::inputCyan);
    bankBox.setTooltip("Select Active Library Bank (stored in Library/)");
    bankBox.onChange = [this]
    {
        const int idx = bankBox.getSelectedId() - 1;
        if (idx >= 0 && idx < presetManager->getNumBanks() && idx != currentBankIndex)
            selectBankByIndex(idx);
    };
    addAndMakeVisible(bankBox);

    presetPrevButton.setWantsKeyboardFocus(false);
    presetPrevButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF13261F));
    presetPrevButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
    presetPrevButton.setTooltip("Previous Patch");
    presetPrevButton.onClick = [this] { stepPreset(-1); };
    addAndMakeVisible(presetPrevButton);

    presetBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    presetBox.setColour(juce::ComboBox::textColourId, PixelPalette::textGold);
    presetBox.setTooltip("Patches in Active Bank [Keys 1-8 or MIDI Bank+PC]");
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedId() - 1;
        if (idx >= 0 && idx < presetManager->getNumPresets())
            loadPresetByIndex(idx);
    };
    addAndMakeVisible(presetBox);

    presetNextButton.setWantsKeyboardFocus(false);
    presetNextButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF13261F));
    presetNextButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
    presetNextButton.setTooltip("Next Patch");
    presetNextButton.onClick = [this] { stepPreset(+1); };
    addAndMakeVisible(presetNextButton);

    presetPcBadge.setText("PC 00", juce::dontSendNotification);
    presetPcBadge.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    presetPcBadge.getProperties().set("mono", true);
    presetPcBadge.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
    presetPcBadge.setColour(juce::Label::textColourId, PixelPalette::inputCyan);
    presetPcBadge.setJustificationType(juce::Justification::centred);
    presetPcBadge.setTooltip("MIDI Program Change Number for active patch");
    addAndMakeVisible(presetPcBadge);

    presetSaveButton.setWantsKeyboardFocus(false);
    presetSaveButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF14532D));
    presetSaveButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    presetSaveButton.setTooltip("Save current rig & all 8 Scenes over active Patch (* indicates unsaved changes)");
    presetSaveButton.onClick = [this] { saveCurrentPatchInPlace(); };
    addAndMakeVisible(presetSaveButton);

    presetSaveAsButton.setWantsKeyboardFocus(false);
    presetSaveAsButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF153629));
    presetSaveAsButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    presetSaveAsButton.setTooltip("Save As a new Patch in the active Bank");
    presetSaveAsButton.onClick = [this] { promptSavePreset(); };
    addAndMakeVisible(presetSaveAsButton);

    presetRevertButton.setWantsKeyboardFocus(false);
    presetRevertButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF282E45));
    presetRevertButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textMuted);
    presetRevertButton.setTooltip("Revert unsaved changes back to saved Patch");
    presetRevertButton.onClick = [this] { revertCurrentPatch(); };
    addAndMakeVisible(presetRevertButton);

    libraryManagerButton.setWantsKeyboardFocus(false);
    libraryManagerButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF422006));
    libraryManagerButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
    libraryManagerButton.setTooltip("Open Pro Library Manager (Banks, Patches, Copy/Paste, Export/Import JSON)");
    libraryManagerButton.onClick = [this] { openLibraryManagerDialog(); };
    addAndMakeVisible(libraryManagerButton);

    presetDelButton.setWantsKeyboardFocus(false);
    presetDelButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF471E29));
    presetDelButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFFCA5A5));
    presetDelButton.setTooltip("Delete selected patch JSON file");
    presetDelButton.onClick = [this] { deleteCurrentPreset(); };
    addChildComponent(presetDelButton); // Kept available via Library Manager; hidden from crowded top bar

    // -------------------------------------------------------------------------
    // Dedicated Horizontal 8-Scene Gapless Bar (S1..S8, Shortcuts F1..F8)
    // -------------------------------------------------------------------------
    sceneBarLabel.setText("Scenes [F1-F8]", juce::dontSendNotification);
    sceneBarLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    sceneBarLabel.setColour(juce::Label::textColourId, PixelPalette::inputCyan);
    sceneBarLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(sceneBarLabel);

    for (int i = 0; i < SceneSnapshot::kNumScenes; ++i)
    {
        auto sb = std::make_unique<SceneSlotButton>(pixelAssets, i);
        sb->setTooltip("Gapless Scene " + juce::String(i + 1)
                       + " [Key: F" + juce::String(i + 1) + "] — Left-click = 0 ms recall, Right-click = Save / Rename / Copy / Paste");
        sb->onSelect         = [this, i] { selectSceneByIndex(i); };
        sb->onRightClickMenu = [this, i] { showSceneContextMenu(i); };
        addAndMakeVisible(*sb);
        sceneButtons[static_cast<size_t>(i)] = std::move(sb);
    }

    // Virtual Capo / Transpose Stepper (-12 .. +12 st, 0 latency at 0 st)
    capoMinusButton.setWantsKeyboardFocus(false);
    capoMinusButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF12251E));
    capoMinusButton.setColour(juce::TextButton::textColourOffId, PixelPalette::inputCyan);
    capoMinusButton.setTooltip("Transpose Down 1 Semitone (Virtual Capo)");
    capoMinusButton.onClick = [this] { stepTranspose(-1); };
    addAndMakeVisible(capoMinusButton);

    capoBadgeButton.setWantsKeyboardFocus(false);
    capoBadgeButton.setColour(juce::TextButton::buttonColourId, PixelPalette::panelWell);
    capoBadgeButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    capoBadgeButton.setTooltip("Virtual Capo Transpose (0 st = ZERO latency / 0% CPU) — click to reset to 0");
    capoBadgeButton.onClick = [this] { resetTranspose(); };
    addAndMakeVisible(capoBadgeButton);

    capoPlusButton.setWantsKeyboardFocus(false);
    capoPlusButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF12251E));
    capoPlusButton.setColour(juce::TextButton::textColourOffId, PixelPalette::inputCyan);
    capoPlusButton.setTooltip("Transpose Up 1 Semitone (Virtual Capo)");
    capoPlusButton.onClick = [this] { stepTranspose(+1); };
    addAndMakeVisible(capoPlusButton);

    // Built-In 12-Key Worship Pad Synth Deck launcher
    padHudButton.setWantsKeyboardFocus(false);
    padHudButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF232544));
    padHudButton.setColour(juce::TextButton::textColourOffId, PixelPalette::padGold);
    padHudButton.setTooltip("Open 12-Key Worship Pad Drone Synth (2.5s crossfade, survives preset switches & Tuner Mute)");
    padHudButton.onClick = [this] { openWorshipPadDialog(); };
    addAndMakeVisible(padHudButton);

    // Phase 8B Studio / Loop Practice & Tone-Lab Deck Toggle
    studioDeckButton.setWantsKeyboardFocus(false);
    studioDeckButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF152C23));
    studioDeckButton.setColour(juce::TextButton::textColourOffId, PixelPalette::inputCyan);
    studioDeckButton.setTooltip("Open Studio / Practice Deck: Pre/Post 60s Looper [L/K], MP3/WAV Backing Track [P], & Metronome [M]");
    studioDeckButton.onClick = [this] { toggleStudioDeckWindow(); };
    addAndMakeVisible(studioDeckButton);

    // Preset-Independent Global Output EQ (PHONES vs PA / FOH)
    outProfileButton.setWantsKeyboardFocus(false);
    outProfileButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF0C4A6E));
    outProfileButton.setColour(juce::TextButton::textColourOffId, PixelPalette::inputCyan);
    outProfileButton.setTooltip("1-Click Global Output Profile: PHONES vs. PA / FOH (saved in global_settings.json)");
    outProfileButton.onClick = [this] { toggleGlobalEqProfile(); };
    addAndMakeVisible(outProfileButton);

    globalEqButton.setWantsKeyboardFocus(false);
    globalEqButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF142A22));
    globalEqButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
    globalEqButton.setTooltip("Open Global Output 5-Band Console EQ + Live Pixel Response Curve");
    globalEqButton.onClick = [this] { openGlobalEqDialog(); };
    addAndMakeVisible(globalEqButton);

    midiLearnButton.setWantsKeyboardFocus(false);
    midiLearnButton.setClickingTogglesState(false);
    midiLearnButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF152A21));
    midiLearnButton.setColour(juce::TextButton::buttonOnColourId, PixelPalette::bbGold);
    midiLearnButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
    midiLearnButton.setColour(juce::TextButton::textColourOnId, PixelPalette::outlineDark);
    midiLearnButton.setTooltip("Global MIDI Learn — click any highlighted knob or pedal, then move a MIDI CC!");
    midiLearnButton.onClick = [this] { toggleGlobalMidiLearn(); };
    addAndMakeVisible(midiLearnButton);

    midiMapButton.setWantsKeyboardFocus(false);
    midiMapButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF13261F));
    midiMapButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    midiMapButton.setTooltip("Open MIDI CC Map (Toggle/Switch modes, Channel Filter, Clear/Reset)");
    midiMapButton.onClick = [this]
    {
        MidiMapDialog::show(audioEngine.getMidiController(), this, [this]
        {
            rigState.whammyMidiCc.store(
                audioEngine.getMidiController().getCcForTarget(MidiTarget::WhammyTreadle),
                std::memory_order_relaxed);
            if (midiLearnOverlay != nullptr)
                midiLearnOverlay->repaint();
        });
    };
    addAndMakeVisible(midiMapButton);

    phoneRemoteButton.setWantsKeyboardFocus(false);
    phoneRemoteButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF14532D));
    phoneRemoteButton.setColour(juce::TextButton::textColourOffId, PixelPalette::ts8Glow);
    phoneRemoteButton.setTooltip("Open Phone Wi-Fi Remote (QR Code & PokéNav Touch Controller)");
    phoneRemoteButton.onClick = [this]
    {
        if (webRemote != nullptr)
            PhoneRemoteDialog::show(*webRemote, this);
    };
    addAndMakeVisible(phoneRemoteButton);

    callModeButton.setWantsKeyboardFocus(false);
    callModeButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF152D24));
    callModeButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    callModeButton.setTooltip("CALL MODE: Stream live guitar (+ optional Voice Mic IN 1) to VB-Cable for Discord / Google Meet & auto-switch Shared Audio");
    callModeButton.onClick = [this]
    {
        CallModeDialog::show(pixelAssets, audioEngine, rigState, this);
    };
    addAndMakeVisible(callModeButton);

    // Consolidated Stage Menu (MIDI Learn, MIDI Map, Phone Wi-Fi Remote, Save As, Revert) — eliminates top-bar clutter!
    stageMenuButton.setWantsKeyboardFocus(false);
    stageMenuButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF142A22));
    stageMenuButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
    stageMenuButton.setTooltip("MIDI Learn, MIDI CC Map, Phone Wi-Fi Remote (:8080), Save Patch As & Revert");
    stageMenuButton.onClick = [this]
    {
        const bool learnOn = audioEngine.getMidiController().isGlobalLearnMode();
        const int  port    = (webRemote != nullptr && webRemote->isRunning()) ? webRemote->getBoundPort() : 8080;

        juce::PopupMenu m;
        m.addSectionHeader("MIDI & Controle Remoto");
        m.addItem(1, learnOn ? "Desativar MIDI Learn" : "Ativar MIDI Learn (Clique em qualquer knob)", true, learnOn);
        m.addItem(2, "Editor de Mapa MIDI CC...");
        m.addItem(3, "Phone Wi-Fi Remote (:" + juce::String(port) + ")...");
        m.addSeparator();
        m.addSectionHeader("Patch / Biblioteca");
        m.addItem(4, "Salvar Patch Como...");
        m.addItem(5, "Reverter Alteracoes do Patch", patchDirty);
        m.addItem(6, "Gerenciador de Bancos & Patches (LIB)...");

        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&stageMenuButton),
            [this](int chosen)
            {
                if (chosen == 1) toggleGlobalMidiLearn();
                else if (chosen == 2)
                {
                    MidiMapDialog::show(audioEngine.getMidiController(), this, [this]
                    {
                        rigState.whammyMidiCc.store(
                            audioEngine.getMidiController().getCcForTarget(MidiTarget::WhammyTreadle),
                            std::memory_order_relaxed);
                        if (midiLearnOverlay != nullptr)
                            midiLearnOverlay->repaint();
                    });
                }
                else if (chosen == 3)
                {
                    if (webRemote != nullptr)
                        PhoneRemoteDialog::show(*webRemote, this);
                }
                else if (chosen == 4) promptSavePreset();
                else if (chosen == 5) revertCurrentPatch();
                else if (chosen == 6) openLibraryManagerDialog();
            });
    };
    addAndMakeVisible(stageMenuButton);

    hudStatusLabel.setText("[Space] Tap  [T] Tuner  [F] Freeze  [L/K] Loop  [P] Track  [M] Click  [Q-R] CTRL", juce::dontSendNotification);
    hudStatusLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    hudStatusLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
    hudStatusLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(hudStatusLabel);

    // -------------------------------------------------------------------------
    // Boss-Style COMBO / CTRL DECK Bar ([Q] [W] [E] [R] + Studio Pills + Assign Matrix + Solo Boost)
    // -------------------------------------------------------------------------
    ctrlDeckLabel.setText("CTRL Deck", juce::dontSendNotification);
    ctrlDeckLabel.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    ctrlDeckLabel.setColour(juce::Label::textColourId, PixelPalette::textGold);
    ctrlDeckLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(ctrlDeckLabel);

    static const char* kCtrlKeys[4] = { "Q", "W", "E", "R" };
    for (int i = 0; i < AssignManager::kNumCtrlMacros; ++i)
    {
        auto btn = std::make_unique<CtrlMacroButton>(pixelAssets, kCtrlKeys[i]);
        btn->setTooltip("Programmable Boss-Style Macro CTRL " + juce::String(i + 1)
                        + " [Key: " + kCtrlKeys[i] + "] — click ASSIGN MATRIX to customize!");
        btn->onToggleTrigger  = [this, i] { triggerCtrlMacro(i); };
        btn->onMomentaryState = [this, i](bool active) { setCtrlMacroState(i, active); };
        addAndMakeVisible(*btn);
        ctrlButtons[static_cast<size_t>(i)] = std::move(btn);
    }

    // Live Mini Studio Status Pills (always visible so you can monitor/trigger while tweaking in PRE Looper mode!)
    loopMiniPill.setWantsKeyboardFocus(false);
    loopMiniPill.setTooltip("Looper Rec/Play/Dub [Key: L] — Right-click or Studio button for full deck");
    loopMiniPill.onClick = [this] { audioEngine.getLooper().triggerRecPlayDub(); };
    addAndMakeVisible(loopMiniPill);

    trackMiniPill.setWantsKeyboardFocus(false);
    trackMiniPill.setTooltip("Backing Track Play/Pause [Key: P]");
    trackMiniPill.onClick = [this] { audioEngine.getTrackPlayer().togglePlayPause(); };
    addAndMakeVisible(trackMiniPill);

    metroMiniPill.setWantsKeyboardFocus(false);
    metroMiniPill.setTooltip("Metronome Click ON/OFF [Key: M]");
    metroMiniPill.onClick = [this]
    {
        const bool next = !rigState.metroEnabled.load(std::memory_order_relaxed);
        rigState.metroEnabled.store(next, std::memory_order_relaxed);
    };
    addAndMakeVisible(metroMiniPill);

    assignMatrixButton.setWantsKeyboardFocus(false);
    assignMatrixButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF152C23));
    assignMatrixButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
    assignMatrixButton.setTooltip("Open Boss-Style Tactical Assign Matrix (16 multi-parameter slots per preset)");
    assignMatrixButton.onClick = [this] { openAssignMatrixDialog(); };
    addAndMakeVisible(assignMatrixButton);

    soloBoostBadge.setWantsKeyboardFocus(false);
    soloBoostBadge.setColour(juce::TextButton::buttonColourId, PixelPalette::panelWell);
    soloBoostBadge.setColour(juce::TextButton::textColourOffId, PixelPalette::textMuted);
    soloBoostBadge.setTooltip("Clean Post-Cab Solo Boost (0.0 to +6.0 dB) — click to cycle quick test boost or control via Assigns");
    soloBoostBadge.onClick = [this]
    {
        const float cur = rigState.soloBoostDb.load(std::memory_order_relaxed);
        float next = 0.0f;
        if (cur < 0.5f)      next = 2.5f;
        else if (cur < 3.5f) next = 4.0f;
        else                 next = 0.0f;
        rigState.soloBoostDb.store(next, std::memory_order_relaxed);
    };
    addAndMakeVisible(soloBoostBadge);

    // -------------------------------------------------------------------------
    // Section 1: Input & Smart Noise Gate (Aegis Shield — Steel Cyan)
    // -------------------------------------------------------------------------
    auto updateChannelButtons = [this](int ch)
    {
        rigState.inputChannel.store(ch, std::memory_order_relaxed);
        ch1Button.setToggleState(ch == 0, juce::dontSendNotification);
        ch2Button.setToggleState(ch == 1, juce::dontSendNotification);
    };
    ch1Button.setWantsKeyboardFocus(false);
    ch2Button.setWantsKeyboardFocus(false);
    ch1Button.setColour(juce::TextButton::buttonOnColourId, PixelPalette::inputCyan);
    ch2Button.setColour(juce::TextButton::buttonOnColourId, PixelPalette::inputCyan);
    ch1Button.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF11231C));
    ch2Button.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF11231C));
    ch1Button.onClick = [updateChannelButtons] { updateChannelButtons(0); };
    ch2Button.onClick = [updateChannelButtons] { updateChannelButtons(1); };
    addAndMakeVisible(ch1Button);
    addAndMakeVisible(ch2Button);
    updateChannelButtons(0);

    hpf80Button.setWantsKeyboardFocus(false);
    hpf80Button.setToggleState(true, juce::dontSendNotification);
    hpf80Button.setColour(juce::ToggleButton::tickColourId, PixelPalette::inputCyan);
    hpf80Button.onClick = [this] { rigState.hpf80Enabled.store(hpf80Button.getToggleState(), std::memory_order_relaxed); };
    addAndMakeVisible(hpf80Button);

    gateEnableButton.setWantsKeyboardFocus(false);
    gateEnableButton.setToggleState(true, juce::dontSendNotification);
    gateEnableButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::inputCyan);
    gateEnableButton.onClick = [this]
    {
        rigState.gateEnabled.store(gateEnableButton.getToggleState(), std::memory_order_relaxed);
        repaint();
    };
    addAndMakeVisible(gateEnableButton);

    configureRotary(inputGainSlider, inputGainLabel, "TRIM", -12.0, 24.0, 0.0, " dB", 1, PixelPalette::inputCyan,
                    [this](float v) { rigState.inputGainDb.store(v, std::memory_order_relaxed); });
    configureRotary(gateThreshSlider, gateThreshLabel, "THRESH", -80.0, -10.0, -52.0, " dB", 1, PixelPalette::inputCyan,
                    [this](float v) { rigState.gateThresholdDb.store(v, std::memory_order_relaxed); });
    configureRotary(gateHoldSlider, gateHoldLabel, "HOLD", 0.0, 500.0, 60.0, " ms", 0, PixelPalette::inputCyan,
                    [this](float v) { rigState.gateHoldMs.store(v, std::memory_order_relaxed); });
    configureRotary(gateReleaseSlider, gateReleaseLabel, "REL", 10.0, 1000.0, 160.0, " ms", 0, PixelPalette::inputCyan,
                    [this](float v) { rigState.gateReleaseMs.store(v, std::memory_order_relaxed); });

    gateGrLabel.setText("Gate GR: 0.0 dB", juce::dontSendNotification);
    gateGrLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    gateGrLabel.getProperties().set("mono", true);
    gateGrLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
    addAndMakeVisible(gateGrLabel);
    addAndMakeVisible(gateGrMeter);

    // -------------------------------------------------------------------------
    // Section 1C: Parallel Worship Compressor (Golden Gauntlet — Sky Blue)
    // -------------------------------------------------------------------------
    compEnableButton.setWantsKeyboardFocus(false);
    compEnableButton.setToggleState(false, juce::dontSendNotification);
    compEnableButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::compSkyBlue);
    compEnableButton.onClick = [this]
    {
        const bool on = compEnableButton.getToggleState();
        if (on && !workingPatch.chainTopology.contains(ChainNodeType::Comp))
        {
            int st = 0, ln = 0;
            bool isBot = false;
            if (workingPatch.chainTopology.findNode(ChainNodeType::Transpose, st, isBot, ln))
                workingPatch.chainTopology.insertSeriesAt(ChainNodeType::Comp, st + 1);
            else if (workingPatch.chainTopology.findNode(ChainNodeType::Gate, st, isBot, ln))
                workingPatch.chainTopology.insertSeriesAt(ChainNodeType::Comp, st + 1);
            else
                workingPatch.chainTopology.insertSeriesAt(ChainNodeType::Comp, 0);

            audioEngine.getSignalChainGraph().publishTopology(workingPatch.chainTopology);
            if (chainEditorView != nullptr)
                chainEditorView->refreshFromGraph();
        }
        rigState.compEnabled.store(on, std::memory_order_relaxed);
        notifyInternalPedalChanged(AssignSourceType::InternalComp, on);
        repaint();
    };
    addAndMakeVisible(compEnableButton);

    compTypeBox.addItem("DYNA / OTA", 1);
    compTypeBox.addItem("OPTICAL",    2);
    compTypeBox.addItem("1176 FET",   3);
    compTypeBox.addItem("VCA STUDIO", 4);
    compTypeBox.setSelectedId(1, juce::dontSendNotification);
    compTypeBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    compTypeBox.setColour(juce::ComboBox::textColourId, PixelPalette::compSkyBlue);
    compTypeBox.setTooltip("Compressor Topology: DYNA/OTA (Ross/MXR), OPTICAL (LA-2A), 1176 FET (Cali76), VCA STUDIO (Keeley/DBX)");
    compTypeBox.onChange = [this]
    {
        rigState.compType.store(std::clamp(compTypeBox.getSelectedId() - 1, 0, 3), std::memory_order_relaxed);
        markPatchDirty();
        if (chainEditorView != nullptr && chainEditorView->isVisible())
            chainEditorView->syncInspectorValues();
    };
    addAndMakeVisible(compTypeBox);

    compAutoRelButton.setWantsKeyboardFocus(false);
    compAutoRelButton.setToggleState(true, juce::dontSendNotification);
    compAutoRelButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::compSkyBlue);
    compAutoRelButton.setTooltip("Program-Dependent Auto Release (LA-2A memory / OTA bloom / FET & VCA adaptive release)");
    compAutoRelButton.onClick = [this]
    {
        rigState.compAutoRelease.store(compAutoRelButton.getToggleState(), std::memory_order_relaxed);
        markPatchDirty();
    };
    addAndMakeVisible(compAutoRelButton);

    configureRotary(compSustainSlider, compSustainLabel, "SUST", 0.0, 100.0, 45.0, "%", 0, PixelPalette::compSkyBlue,
                    [this](float v) { rigState.compSustain.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(compAttackSlider, compAttackLabel, "ATK", 0.1, 80.0, 15.0, " ms", 1, PixelPalette::compSkyBlue,
                    [this](float v) { rigState.compAttackMs.store(v, std::memory_order_relaxed); });
    configureRotary(compReleaseSlider, compReleaseLabel, "REL", 30.0, 800.0, 140.0, " ms", 0, PixelPalette::compSkyBlue,
                    [this](float v) { rigState.compReleaseMs.store(v, std::memory_order_relaxed); });
    configureRotary(compToneSlider, compToneLabel, "TONE", -6.0, 6.0, 0.0, " dB", 1, PixelPalette::textGold,
                    [this](float v) { rigState.compToneDb.store(v, std::memory_order_relaxed); });
    configureRotary(compBlendSlider, compBlendLabel, "BLEND", 0.0, 100.0, 65.0, "%", 0, PixelPalette::inputCyan,
                    [this](float v) { rigState.compBlend.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(compLevelSlider, compLevelLabel, "LVL", -12.0, 18.0, 0.0, " dB", 1, PixelPalette::compSkyBlue,
                    [this](float v) { rigState.compLevelDb.store(v, std::memory_order_relaxed); });

    compGrLabel.setText("Comp GR: 0.0 dB", juce::dontSendNotification);
    compGrLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    compGrLabel.getProperties().set("mono", true);
    compGrLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
    addAndMakeVisible(compGrLabel);
    addAndMakeVisible(compGrBar);

    // -------------------------------------------------------------------------
    // Section 2A: POG (Psychic Crystal / Prism — Mystic Violet)
    // -------------------------------------------------------------------------
    pogEnableButton.setWantsKeyboardFocus(false);
    pogEnableButton.setToggleState(false, juce::dontSendNotification);
    pogEnableButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::pogViolet);
    pogEnableButton.onClick = [this]
    {
        const bool on = pogEnableButton.getToggleState();
        rigState.pogEnabled.store(on, std::memory_order_relaxed);
        notifyInternalPedalChanged(AssignSourceType::InternalPog, on);
        repaint();
    };
    addAndMakeVisible(pogEnableButton);

    pogSwellModeButton.setWantsKeyboardFocus(false);
    pogSwellModeButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF2B1D47));
    pogSwellModeButton.setColour(juce::TextButton::textColourOffId, PixelPalette::pogPink);
    pogSwellModeButton.setTooltip("Slow Attack Swell target: WET (crisp dry + blooming octaves) or ALL");
    pogSwellModeButton.onClick = [this]
    {
        const bool nextAll = !rigState.pogSwellAll.load(std::memory_order_relaxed);
        rigState.pogSwellAll.store(nextAll, std::memory_order_relaxed);
        pogSwellModeButton.setButtonText(nextAll ? "ALL" : "WET");
    };
    addAndMakeVisible(pogSwellModeButton);

    configureFader(pogDrySlider, pogDryLabel, "DRY", 100.0, PixelPalette::pogViolet,
                   [this](float v) { rigState.pogDry.store(v * 0.01f, std::memory_order_relaxed); });
    configureFader(pogSubSlider, pogSubLabel, "SUB", 35.0, PixelPalette::pogViolet,
                   [this](float v) { rigState.pogSubOct.store(v * 0.01f, std::memory_order_relaxed); });
    configureFader(pogUp1Slider, pogUp1Label, "+1", 55.0, PixelPalette::pogPink,
                   [this](float v) { rigState.pogOctUp.store(v * 0.01f, std::memory_order_relaxed); });
    configureFader(pogUp2Slider, pogUp2Label, "+2", 25.0, PixelPalette::pogPink,
                   [this](float v) { rigState.pogOct2Up.store(v * 0.01f, std::memory_order_relaxed); });

    configureRotary(pogToneSlider, pogToneLabel, "TONE", 800.0, 14000.0, 4500.0, " Hz", 0, PixelPalette::pogViolet,
                    [this](float v) { rigState.pogToneHz.store(v, std::memory_order_relaxed); });
    configureRotary(pogAttackSlider, pogAttackLabel, "SWELL", 0.0, 800.0, 0.0, " ms", 0, PixelPalette::pogPink,
                    [this](float v) { rigState.pogAttackMs.store(v, std::memory_order_relaxed); });

    // -------------------------------------------------------------------------
    // Section 2B: Whammy (Speedster Lightning Bolt — Crimson Red & Gold)
    // -------------------------------------------------------------------------
    whammyEnableButton.setWantsKeyboardFocus(false);
    whammyEnableButton.setToggleState(false, juce::dontSendNotification);
    whammyEnableButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::whammyRed);
    whammyEnableButton.onClick = [this]
    {
        const bool on = whammyEnableButton.getToggleState();
        rigState.whammyEnabled.store(on, std::memory_order_relaxed);
        notifyInternalPedalChanged(AssignSourceType::InternalWhammy, on);
        repaint();
    };
    addAndMakeVisible(whammyEnableButton);

    whammyModeBox.addItem("+1 OCT", 1);
    whammyModeBox.addItem("+2 OCT", 2);
    whammyModeBox.addItem("-1 OCT", 3);
    whammyModeBox.addItem("+5TH", 4);
    whammyModeBox.addItem("DIVE", 5);
    whammyModeBox.setSelectedId(1, juce::dontSendNotification);
    whammyModeBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    whammyModeBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
    whammyModeBox.onChange = [this]
    {
        rigState.whammyMode.store(std::clamp(whammyModeBox.getSelectedId() - 1, 0, 4), std::memory_order_relaxed);
    };
    addAndMakeVisible(whammyModeBox);

    whammyTreadleSlider.setSliderStyle(juce::Slider::LinearVertical);
    whammyTreadleSlider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 54, 15);
    whammyTreadleSlider.setRange(0.0, 100.0, 0.5);
    whammyTreadleSlider.setValue(0.0, juce::dontSendNotification);
    whammyTreadleSlider.setDoubleClickReturnValue(true, 0.0);
    whammyTreadleSlider.setTextValueSuffix("%");
    whammyTreadleSlider.setNumDecimalPlacesToDisplay(0);
    whammyTreadleSlider.setScrollWheelEnabled(true);
    whammyTreadleSlider.setPopupDisplayEnabled(true, false, this);
    whammyTreadleSlider.setColour(juce::Slider::trackColourId, PixelPalette::whammyRed);
    whammyTreadleSlider.setColour(juce::Slider::thumbColourId, PixelPalette::whammyGold);
    whammyTreadleSlider.setTooltip("Whammy Treadle — drag, scroll wheel, or MIDI Expression CC");
    whammyTreadleSlider.onValueChange = [this]
    {
        rigState.whammyPosition.store(static_cast<float>(whammyTreadleSlider.getValue() * 0.01), std::memory_order_relaxed);
    };
    addAndMakeVisible(whammyTreadleSlider);

    whammyTreadleLabel.setText("Treadle", juce::dontSendNotification);
    whammyTreadleLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    whammyTreadleLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
    whammyTreadleLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(whammyTreadleLabel);

    whammySemitoneLabel.setText("+0.0 st", juce::dontSendNotification);
    whammySemitoneLabel.setFont(juce::FontOptions(14.5f, juce::Font::bold));
    whammySemitoneLabel.getProperties().set("mono", true);
    whammySemitoneLabel.setColour(juce::Label::textColourId, PixelPalette::whammyGold);
    whammySemitoneLabel.setColour(juce::Label::backgroundColourId, juce::Colour(0xFF2B141C));
    whammySemitoneLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(whammySemitoneLabel);

    configureRotary(whammyMixSlider, whammyMixLabel, "MIX", 0.0, 100.0, 100.0, "%", 0, PixelPalette::whammyRed,
                    [this](float v) { rigState.whammyMix.store(v * 0.01f, std::memory_order_relaxed); });

    whammyMidiLearnButton.setWantsKeyboardFocus(false);
    whammyMidiLearnButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF381A24));
    whammyMidiLearnButton.setColour(juce::TextButton::textColourOffId, PixelPalette::whammyGold);
    whammyMidiLearnButton.setTooltip("Quick MIDI CC Learn for Whammy Treadle");
    whammyMidiLearnButton.onClick = [this]
    {
        auto& mgr = audioEngine.getMidiController();
        const bool next = (mgr.getArmedTarget() != MidiTarget::WhammyTreadle);
        if (next)
            mgr.armTargetForLearn(MidiTarget::WhammyTreadle);
        else
            mgr.disarmLearn();
        rigState.whammyMidiLearn.store(next, std::memory_order_relaxed);
    };
    addAndMakeVisible(whammyMidiLearnButton);

    whammyMidiCcBadge.setText("CC 11", juce::dontSendNotification);
    whammyMidiCcBadge.setFont(juce::FontOptions(9.0f, juce::Font::bold));
    whammyMidiCcBadge.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
    whammyMidiCcBadge.setColour(juce::Label::textColourId, PixelPalette::ts8Glow);
    whammyMidiCcBadge.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(whammyMidiCcBadge);

    whammyMidiClearButton.setWantsKeyboardFocus(false);
    whammyMidiClearButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF13261F));
    whammyMidiClearButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textMuted);
    whammyMidiClearButton.setTooltip("Clear Whammy Treadle MIDI CC binding");
    whammyMidiClearButton.onClick = [this]
    {
        auto& mgr = audioEngine.getMidiController();
        mgr.disarmLearn();
        mgr.clearTargetMapping(MidiTarget::WhammyTreadle);
        mgr.saveToDisk();
        rigState.whammyMidiLearn.store(false, std::memory_order_relaxed);
        rigState.whammyMidiCc.store(-1, std::memory_order_relaxed);
    };
    addAndMakeVisible(whammyMidiClearButton);

    // -------------------------------------------------------------------------
    // Section 2C: Wah / Auto-Wah Envelope Filter (Funk Sonic Wave — Lime & Magenta)
    // -------------------------------------------------------------------------
    wahEnableButton.setWantsKeyboardFocus(false);
    wahEnableButton.setToggleState(false, juce::dontSendNotification);
    wahEnableButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::wahLime);
    wahEnableButton.onClick = [this]
    {
        const bool on = wahEnableButton.getToggleState();
        rigState.wahEnabled.store(on, std::memory_order_relaxed);
        notifyInternalPedalChanged(AssignSourceType::InternalWah, on);
        repaint();
    };
    addAndMakeVisible(wahEnableButton);

    wahModeButton.setWantsKeyboardFocus(false);
    wahModeButton.setTooltip("Wah Mode: AUTO (Envelope Filter keyed from clean pre-Comp DI) or MAN (Manual Cry/Vox Wah)");
    wahModeButton.onClick = [this]
    {
        const int next = (rigState.wahMode.load(std::memory_order_relaxed) == 0) ? 1 : 0;
        rigState.wahMode.store(next, std::memory_order_relaxed);
        updateWahModeVisibility();
    };
    addAndMakeVisible(wahModeButton);

    wahVoiceBox.addItem("Cry Classic", 1);
    wahVoiceBox.addItem("Vox Vocal", 2);
    wahVoiceBox.addItem("Funk Env", 3);
    wahVoiceBox.setSelectedId(1, juce::dontSendNotification);
    wahVoiceBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    wahVoiceBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
    wahVoiceBox.onChange = [this]
    {
        rigState.wahVoice.store(std::clamp(wahVoiceBox.getSelectedId() - 1, 0, 2), std::memory_order_relaxed);
    };
    addAndMakeVisible(wahVoiceBox);

    wahAuxButton.setWantsKeyboardFocus(false);
    wahAuxButton.onClick = [this]
    {
        const bool isManual = (rigState.wahMode.load(std::memory_order_relaxed) == 1);
        if (isManual)
        {
            const bool next = !rigState.wahAutoEngage.load(std::memory_order_relaxed);
            rigState.wahAutoEngage.store(next, std::memory_order_relaxed);
        }
        else
        {
            const bool next = !rigState.wahDirectionDown.load(std::memory_order_relaxed);
            rigState.wahDirectionDown.store(next, std::memory_order_relaxed);
        }
        updateWahModeVisibility();
    };
    addAndMakeVisible(wahAuxButton);
    addAndMakeVisible(wahSweepBar);

    configureRotary(wahPosSlider, wahPosLabel, "POS", 0.0, 100.0, 50.0, "%", 0, PixelPalette::wahLime,
                    [this](float v) { rigState.wahPosition.store(v * 0.01f, std::memory_order_relaxed); });
    wahPosSlider.setScrollWheelEnabled(true);
    wahPosSlider.setTooltip("Manual Wah Treadle Position (0% Heel ~320Hz -> 100% Toe ~2.2kHz; mouse scroll or MIDI EXP)");

    configureRotary(wahSensSlider, wahSensLabel, "SENS", 0.0, 100.0, 55.0, "%", 0, PixelPalette::wahMagenta,
                    [this](float v) { rigState.wahSensitivity.store(v * 0.01f, std::memory_order_relaxed); });
    wahSensSlider.setTooltip("Auto-Wah Envelope Sensitivity (keyed from clean pre-Comp signal)");

    configureRotary(wahResSlider, wahResLabel, "Q", 0.0, 100.0, 55.0, "%", 0, PixelPalette::wahMagenta,
                    [this](float v) { rigState.wahResonance.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(wahRangeSlider, wahRangeLabel, "RNG", 0.0, 100.0, 65.0, "%", 0, PixelPalette::wahLime,
                    [this](float v) { rigState.wahRange.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(wahMixSlider, wahMixLabel, "MIX", 0.0, 100.0, 85.0, "%", 0, PixelPalette::wahLime,
                    [this](float v) { rigState.wahMix.store(v * 0.01f, std::memory_order_relaxed); });
    updateWahModeVisibility();

    // -------------------------------------------------------------------------
    // Section 3: Drives (TS8 Emerald Ring + BB Solar Crest + Order Swap)
    // -------------------------------------------------------------------------
    driveSwapButton.setWantsKeyboardFocus(false);
    driveSwapButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF13261F));
    driveSwapButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
    driveSwapButton.setTooltip("Swap Drive Stacking Order (TS8 > BB or BB > TS8)");
    driveSwapButton.onClick = [this]
    {
        const bool nextBbFirst = !rigState.driveOrderBbFirst.load(std::memory_order_relaxed);
        rigState.driveOrderBbFirst.store(nextBbFirst, std::memory_order_relaxed);
        auto topo = audioEngine.getSignalChainGraph().getCurrentTopology();
        topo.syncDriveOrder(nextBbFirst);
        audioEngine.getSignalChainGraph().publishTopology(topo);
        driveSwapButton.setButtonText(nextBbFirst ? "SWAP: BB > TS8" : "SWAP: TS8 > BB");
        markPatchDirty();
        resized();
        repaint();
    };
    addAndMakeVisible(driveSwapButton);

    ts8EnableButton.setWantsKeyboardFocus(false);
    ts8EnableButton.setToggleState(false, juce::dontSendNotification);
    ts8EnableButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::ts8Emerald);
    ts8EnableButton.onClick = [this]
    {
        const bool on = ts8EnableButton.getToggleState();
        rigState.ts8Enabled.store(on, std::memory_order_relaxed);
        notifyInternalPedalChanged(AssignSourceType::InternalTs8, on);
        repaint();
    };
    addAndMakeVisible(ts8EnableButton);

    configureRotary(ts8DriveSlider, ts8DriveLabel, "DRIVE", 0.0, 100.0, 0.0, "%", 0, PixelPalette::ts8Emerald,
                    [this](float v) { rigState.ts8Drive.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(ts8ToneSlider, ts8ToneLabel, "TONE", 0.0, 100.0, 50.0, "%", 0, PixelPalette::ts8Glow,
                    [this](float v) { rigState.ts8Tone.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(ts8LevelSlider, ts8LevelLabel, "LEVEL", 0.0, 100.0, 100.0, "%", 0, PixelPalette::ts8Emerald,
                    [this](float v) { rigState.ts8Level.store(v * 0.01f, std::memory_order_relaxed); });

    bbEnableButton.setWantsKeyboardFocus(false);
    bbEnableButton.setToggleState(true, juce::dontSendNotification);
    bbEnableButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::bbGold);
    bbEnableButton.onClick = [this]
    {
        const bool on = bbEnableButton.getToggleState();
        rigState.bbEnabled.store(on, std::memory_order_relaxed);
        notifyInternalPedalChanged(AssignSourceType::InternalBb, on);
        repaint();
    };
    addAndMakeVisible(bbEnableButton);

    configureRotary(bbGainSlider, bbGainLabel, "GAIN", 0.0, 100.0, 50.0, "%", 0, PixelPalette::bbGold,
                    [this](float v) { rigState.bbGain.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(bbVolSlider, bbVolLabel, "VOL", 0.0, 100.0, 55.0, "%", 0, PixelPalette::bbGold,
                    [this](float v) { rigState.bbVolume.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(bbBassSlider, bbBassLabel, "BASS", -15.0, 15.0, 0.5, " dB", 1, PixelPalette::bbRoyalBlue,
                    [this](float v) { rigState.bbBassDb.store(v, std::memory_order_relaxed); });
    configureRotary(bbTrebleSlider, bbTrebleLabel, "TREB", -15.0, 15.0, 1.5, " dB", 1, PixelPalette::bbRoyalBlue,
                    [this](float v) { rigState.bbTrebleDb.store(v, std::memory_order_relaxed); });

    // -------------------------------------------------------------------------
    // Section 4: Amp Command Deck (Animated Vacuum Tubes + NAM/AC30/Fender/Marshall)
    // -------------------------------------------------------------------------
    ampEnableButton.setWantsKeyboardFocus(false);
    ampEnableButton.setToggleState(true, juce::dontSendNotification);
    ampEnableButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::ampCrimson);
    ampEnableButton.onClick = [this]
    {
        rigState.ampEnabled.store(ampEnableButton.getToggleState(), std::memory_order_relaxed);
        markPatchDirty();
        repaint();
    };
    addAndMakeVisible(ampEnableButton);

    ampFaceplateBtn.setWantsKeyboardFocus(false);
    ampFaceplateBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF152C23));
    ampFaceplateBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
    ampFaceplateBtn.setTooltip("Open High-Bit Pixel Art Interactive Amp A Faceplate");
    ampFaceplateBtn.onClick = [this] { openAmpFaceplatePopup(AmpSlotId::AmpA); };
    addAndMakeVisible(ampFaceplateBtn);

    ampBQuickBtn.setWantsKeyboardFocus(false);
    ampBQuickBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF132920));
    ampBQuickBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::inputCyan);
    ampBQuickBtn.setTooltip("Dual Amp B: Left-click to enable/open Amp B Faceplate (Shift-click to remove Amp B -> SLEEP 0% CPU)");
    ampBQuickBtn.onClick = [this]
    {
        const bool shiftHeld = juce::ModifierKeys::getCurrentModifiers().isShiftDown();
        handleAmpBQuickButton(shiftHeld);
    };
    addAndMakeVisible(ampBQuickBtn);

    auto setupAmpTab = [this](juce::TextButton& btn, int modeIdx)
    {
        btn.setWantsKeyboardFocus(false);
        btn.setClickingTogglesState(false);
        btn.setColour(juce::TextButton::buttonColourId,   juce::Colour(0xFF11231C));
        btn.setColour(juce::TextButton::buttonOnColourId, PixelPalette::ampCrimson);
        btn.setColour(juce::TextButton::textColourOffId,  PixelPalette::textMuted);
        btn.setColour(juce::TextButton::textColourOnId,   juce::Colours::white);
        btn.onClick = [this, modeIdx] { selectAmpMode(modeIdx); };
        addAndMakeVisible(btn);
    };
    setupAmpTab(ampTabNam,      0);
    setupAmpTab(ampTabAc30,     1);
    setupAmpTab(ampTabFender,   2);
    setupAmpTab(ampTabMarshall, 3);
    setupAmpTab(ampTabFusion,   4);
    ampTabFusion.setColour(juce::TextButton::buttonOnColourId, PixelPalette::fusionRoyal);
    ampTabFusion.setTooltip("Fusion ODS / Ecstasy 4x-Oversampled Boutique Lead & Gospel Clean Amp");

    namFileBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    namFileBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
    namFileBox.onChange = [this]
    {
        const int id = namFileBox.getSelectedId();
        if (id == 1)
            audioEngine.getAmpSection().clearNamModel();
        else if (id >= 2 && (id - 2) < namFolderFiles.size())
            audioEngine.getAmpSection().loadNamFileAsync(namFolderFiles[id - 2]);
        if (chainEditorView != nullptr)
            chainEditorView->refreshAssetLists();
        saveLastSessionState();
    };
    addAndMakeVisible(namFileBox);

    namBrowseButton.setWantsKeyboardFocus(false);
    namBrowseButton.setColour(juce::TextButton::buttonColourId, PixelPalette::ampCrimson.darker(0.35f));
    namBrowseButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    namBrowseButton.setTooltip("Browse any .nam capture on disk");
    namBrowseButton.onClick = [this] { browseNamFile(); };
    addAndMakeVisible(namBrowseButton);

    namRefreshButton.setWantsKeyboardFocus(false);
    namRefreshButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF252E4D));
    namRefreshButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    namRefreshButton.setTooltip("Rescan Models/ folder for .nam captures");
    namRefreshButton.onClick = [this] { refreshNamFileList(); };
    addAndMakeVisible(namRefreshButton);

    namStatusLabel.setFont(juce::FontOptions(9.0f, juce::Font::plain));
    namStatusLabel.setColour(juce::Label::textColourId, PixelPalette::ampTubeAmber);
    addAndMakeVisible(namStatusLabel);

    namSrBadgeLabel.setText("NO NAM", juce::dontSendNotification);
    namSrBadgeLabel.setFont(juce::FontOptions(8.5f, juce::Font::bold));
    namSrBadgeLabel.setJustificationType(juce::Justification::centred);
    namSrBadgeLabel.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
    namSrBadgeLabel.setColour(juce::Label::textColourId, PixelPalette::textMuted);
    addAndMakeVisible(namSrBadgeLabel);

    namEqButton.setWantsKeyboardFocus(false);
    namEqButton.setToggleState(false, juce::dontSendNotification);
    namEqButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::ampCrimson);
    namEqButton.onClick = [this] { rigState.namEqEnabled.store(namEqButton.getToggleState(), std::memory_order_relaxed); };
    addAndMakeVisible(namEqButton);

    namNormButton.setWantsKeyboardFocus(false);
    namNormButton.setToggleState(true, juce::dontSendNotification);
    namNormButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::ampTubeAmber);
    namNormButton.setTooltip("Apply NAM loudness metadata normalization");
    namNormButton.onClick = [this] { rigState.namNormalize.store(namNormButton.getToggleState(), std::memory_order_relaxed); };
    addAndMakeVisible(namNormButton);

    configureRotary(namInSlider, namInLabel, "IN", -18.0, 18.0, 0.0, " dB", 1, PixelPalette::ampCrimson,
                    [this](float v) { rigState.namInputDb.store(v, std::memory_order_relaxed); });
    configureRotary(namOutSlider, namOutLabel, "OUT", -24.0, 24.0, 0.0, " dB", 1, PixelPalette::ampTubeAmber,
                    [this](float v) { rigState.namOutputDb.store(v, std::memory_order_relaxed); });
    configureRotary(namBassSlider, namBassLabel, "BASS", -12.0, 12.0, 0.0, " dB", 1, PixelPalette::ampCrimson,
                    [this](float v) { rigState.namBass.store((v + 12.0f) / 24.0f, std::memory_order_relaxed); });
    configureRotary(namMidSlider, namMidLabel, "MID", -12.0, 12.0, 0.0, " dB", 1, PixelPalette::ampCrimson,
                    [this](float v) { rigState.namMid.store((v + 12.0f) / 24.0f, std::memory_order_relaxed); });
    configureRotary(namTrebleSlider, namTrebleLabel, "TREB", -12.0, 12.0, 0.0, " dB", 1, PixelPalette::ampCrimson,
                    [this](float v) { rigState.namTreble.store((v + 12.0f) / 24.0f, std::memory_order_relaxed); });

    ampBrightButton.setWantsKeyboardFocus(false);
    ampBrightButton.setToggleState(true, juce::dontSendNotification);
    ampBrightButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::inputCyan);
    ampBrightButton.onClick = [this] { rigState.ampBright.store(ampBrightButton.getToggleState(), std::memory_order_relaxed); };
    addAndMakeVisible(ampBrightButton);

    ampFusionVoiceButton.setWantsKeyboardFocus(false);
    ampFusionVoiceButton.setTooltip("Fusion Amp Voicing: ROCK (forward vocal cut) or JAZZ (warmer, wider midrange)");
    ampFusionVoiceButton.onClick = [this]
    {
        const bool nextRock = !rigState.ampFusionRock.load(std::memory_order_relaxed);
        rigState.ampFusionRock.store(nextRock, std::memory_order_relaxed);
        updateAmpModeVisibility();
    };
    addAndMakeVisible(ampFusionVoiceButton);

    ampFusionPabButton.setWantsKeyboardFocus(false);
    ampFusionPabButton.setToggleState(true, juce::dontSendNotification);
    ampFusionPabButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::textGold);
    ampFusionPabButton.setTooltip("Dumble Preamp Boost (PAB): +4.5 dB vocal midrange lift & singing sustain");
    ampFusionPabButton.onClick = [this] { rigState.ampFusionMidBoost.store(ampFusionPabButton.getToggleState(), std::memory_order_relaxed); };
    addAndMakeVisible(ampFusionPabButton);

    configureRotary(ampGainSlider, ampGainLabel, "GAIN", 0.0, 10.0, 4.2, "", 1, PixelPalette::ampCrimson,
                    [this](float v) { rigState.ampGain.store(v * 0.1f, std::memory_order_relaxed); });
    configureRotary(ampBassSlider, ampBassLabel, "BASS", 0.0, 10.0, 5.2, "", 1, PixelPalette::ampTubeAmber,
                    [this](float v) { rigState.ampBass.store(v * 0.1f, std::memory_order_relaxed); });
    configureRotary(ampMidSlider, ampMidLabel, "MID", 0.0, 10.0, 5.5, "", 1, PixelPalette::ampTubeAmber,
                    [this](float v) { rigState.ampMid.store(v * 0.1f, std::memory_order_relaxed); });
    configureRotary(ampTrebleSlider, ampTrebleLabel, "TREB", 0.0, 10.0, 5.8, "", 1, PixelPalette::ampTubeAmber,
                    [this](float v) { rigState.ampTreble.store(v * 0.1f, std::memory_order_relaxed); });
    configureRotary(ampCutPresSlider, ampCutPresLabel, "CUT", 0.0, 10.0, 3.5, "", 1, PixelPalette::ampCrimson,
                    [this](float v) { rigState.ampCutOrPresence.store(v * 0.1f, std::memory_order_relaxed); });
    configureRotary(ampMasterSlider, ampMasterLabel, "MSTR", 0.0, 10.0, 6.5, "", 1, PixelPalette::ampCrimson,
                    [this](float v) { rigState.ampMaster.store(v * 0.1f, std::memory_order_relaxed); });

    // -------------------------------------------------------------------------
    // Section 5: Dual Cabinet IR Mixer (Sonic Speaker — Warm Copper / Silver)
    // -------------------------------------------------------------------------
    cabBypassButton.setWantsKeyboardFocus(false);
    cabBypassButton.setClickingTogglesState(false);
    cabBypassButton.setTooltip("Toggle Cab On/Bypass (bypass for Full Rig .nam captures)");
    cabBypassButton.onClick = [this]
    {
        const bool next = !rigState.cabEnabled.load(std::memory_order_relaxed);
        rigState.cabEnabled.store(next, std::memory_order_relaxed);
        updateCabBypassButtonVisual();
        repaint();
    };
    addAndMakeVisible(cabBypassButton);
    updateCabBypassButtonVisual();

    cabTabAButton.setWantsKeyboardFocus(false);
    cabTabAButton.onClick = [this] { cabViewingSlotB = false; updateCabTabVisibility(); };
    addAndMakeVisible(cabTabAButton);

    cabTabBButton.setWantsKeyboardFocus(false);
    cabTabBButton.onClick = [this] { cabViewingSlotB = true; updateCabTabVisibility(); };
    addAndMakeVisible(cabTabBButton);

    cabIrBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    cabIrBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
    cabIrBox.onChange = [this]
    {
        const int id = cabIrBox.getSelectedId();
        if (id == 1)
        {
            rigState.cabUseCustomIr.store(false, std::memory_order_relaxed);
            audioEngine.getCabSection().selectBuiltInCab();
        }
        else if (id >= 2 && (id - 2) < irFolderFiles.size())
        {
            audioEngine.getCabSection().loadIrFile(irFolderFiles[id - 2]);
            rigState.cabUseCustomIr.store(true, std::memory_order_relaxed);
        }
        if (chainEditorView != nullptr)
            chainEditorView->refreshAssetLists();
        saveLastSessionState();
    };
    addAndMakeVisible(cabIrBox);

    cabIrBBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    cabIrBBox.setColour(juce::ComboBox::textColourId, PixelPalette::textGold);
    cabIrBBox.onChange = [this]
    {
        const int id = cabIrBBox.getSelectedId();
        if (id == 1)
        {
            rigState.cabUseCustomIrB.store(false, std::memory_order_relaxed);
            audioEngine.getCabSection().clearIrB();
        }
        else if (id >= 2 && (id - 2) < irFolderFiles.size())
        {
            audioEngine.getCabSection().loadIrFileB(irFolderFiles[id - 2]);
            rigState.cabUseCustomIrB.store(true, std::memory_order_relaxed);
        }
        if (chainEditorView != nullptr)
            chainEditorView->refreshAssetLists();
        saveLastSessionState();
    };
    addAndMakeVisible(cabIrBBox);

    cabBrowseButton.setWantsKeyboardFocus(false);
    cabBrowseButton.setColour(juce::TextButton::buttonColourId, PixelPalette::cabCopper.darker(0.35f));
    cabBrowseButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    cabBrowseButton.onClick = [this] { browseIrFile(); };
    addAndMakeVisible(cabBrowseButton);

    cabBrowseBButton.setWantsKeyboardFocus(false);
    cabBrowseBButton.setColour(juce::TextButton::buttonColourId, PixelPalette::bbGold.darker(0.40f));
    cabBrowseBButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    cabBrowseBButton.onClick = [this] { browseIrFileB(); };
    addAndMakeVisible(cabBrowseBButton);

    cabRefreshButton.setWantsKeyboardFocus(false);
    cabRefreshButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF252E4D));
    cabRefreshButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    cabRefreshButton.onClick = [this] { refreshIrFileList(); };
    addAndMakeVisible(cabRefreshButton);

    cabBuiltInButton.setWantsKeyboardFocus(false);
    cabBuiltInButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF252E4D));
    cabBuiltInButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
    cabBuiltInButton.setTooltip("Clear Slot A (uses Built-In 2x12 Alnico Blue when both A & B are empty)");
    cabBuiltInButton.onClick = [this]
    {
        rigState.cabUseCustomIr.store(false, std::memory_order_relaxed);
        audioEngine.getCabSection().selectBuiltInCab();
        cabIrBox.setSelectedId(1, juce::dontSendNotification);
    };
    addAndMakeVisible(cabBuiltInButton);

    cabClearBButton.setWantsKeyboardFocus(false);
    cabClearBButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF3A1D26));
    cabClearBButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFFCA5A5));
    cabClearBButton.setTooltip("Clear IR Slot B (zero CPU on Slot B)");
    cabClearBButton.onClick = [this]
    {
        rigState.cabUseCustomIrB.store(false, std::memory_order_relaxed);
        audioEngine.getCabSection().clearIrB();
        cabIrBBox.setSelectedId(1, juce::dontSendNotification);
    };
    addAndMakeVisible(cabClearBButton);

    cabPhaseBButton.setWantsKeyboardFocus(false);
    cabPhaseBButton.setTooltip("Phase Invert (180 deg) on IR Slot B when blending mics");
    cabPhaseBButton.onClick = [this]
    {
        const bool next = !rigState.cabIrBPhaseInvert.load(std::memory_order_relaxed);
        rigState.cabIrBPhaseInvert.store(next, std::memory_order_relaxed);
        updateCabTabVisibility();
    };
    addAndMakeVisible(cabPhaseBButton);

    cabSpreadButton.setWantsKeyboardFocus(false);
    cabSpreadButton.setTooltip("Dual IR Routing: MONO (sum A+B) or STEREO (pan IR A Left & IR B Right!)");
    cabSpreadButton.onClick = [this]
    {
        const bool next = !rigState.cabStereoSpread.load(std::memory_order_relaxed);
        rigState.cabStereoSpread.store(next, std::memory_order_relaxed);
        updateCabTabVisibility();
    };
    addAndMakeVisible(cabSpreadButton);

    cabStatusLabel.setFont(juce::FontOptions(8.2f, juce::Font::plain));
    cabStatusLabel.setColour(juce::Label::textColourId, PixelPalette::cabSilver);
    addAndMakeVisible(cabStatusLabel);

    configureRotary(cabLowCutSlider, cabLowCutLabel, "LO CUT", 20.0, 250.0, 80.0, " Hz", 0, PixelPalette::cabCopper,
                    [this](float v) { rigState.cabLowCutHz.store(v, std::memory_order_relaxed); });
    configureRotary(cabHighCutSlider, cabHighCutLabel, "HI CUT", 3000.0, 18000.0, 8500.0, " Hz", 0, PixelPalette::cabCopper,
                    [this](float v) { rigState.cabHighCutHz.store(v, std::memory_order_relaxed); });
    configureRotary(cabLevelSlider, cabLevelLabel, "LVL", -12.0, 12.0, 12.0, " dB", 1, PixelPalette::cabSilver,
                    [this](float v) { rigState.cabOutputDb.store(v, std::memory_order_relaxed); });
    configureRotary(cabBlendSlider, cabBlendLabel, "A/B", 0.0, 100.0, 50.0, "%", 0, PixelPalette::bbGold,
                    [this](float v) { rigState.cabIrBlend.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(cabAlignSlider, cabAlignLabel, "ALIGN", 0.0, 5.0, 0.0, " ms", 1, PixelPalette::cabSilver,
                    [this](float v) { rigState.cabIrBAlignMs.store(v, std::memory_order_relaxed); });
    updateCabTabVisibility();

    // -------------------------------------------------------------------------
    // Section 6A-0: Stereo Modulation (Twin Vortex — Neon Magenta & Cyan)
    // -------------------------------------------------------------------------
    modEnableButton.setWantsKeyboardFocus(false);
    modEnableButton.setToggleState(false, juce::dontSendNotification);
    modEnableButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::modMagenta);
    modEnableButton.onClick = [this]
    {
        const bool on = modEnableButton.getToggleState();
        rigState.modEnabled.store(on, std::memory_order_relaxed);
        notifyInternalPedalChanged(AssignSourceType::InternalMod, on);
        repaint();
    };
    addAndMakeVisible(modEnableButton);

    modModeBox.addItem("CHORUS", 1);
    modModeBox.addItem("HARM TRM", 2);
    modModeBox.addItem("OPT TRM", 3);
    modModeBox.addItem("MICROPITCH", 4);
    modModeBox.addItem("PHASER", 5);
    modModeBox.setSelectedId(1, juce::dontSendNotification);
    modModeBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    modModeBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
    modModeBox.onChange = [this]
    {
        rigState.modMode.store(std::clamp(modModeBox.getSelectedId() - 1, 0, 4), std::memory_order_relaxed);
        updateModSyncVisibility();
    };
    addAndMakeVisible(modModeBox);

    modSyncButton.setWantsKeyboardFocus(false);
    modSyncButton.setTooltip("Modulation LFO Rate: FREE Hz or BPM SYNC locked to Tap Tempo");
    modSyncButton.onClick = [this]
    {
        const bool next = !rigState.modSync.load(std::memory_order_relaxed);
        rigState.modSync.store(next, std::memory_order_relaxed);
        updateModSyncVisibility();
    };
    addAndMakeVisible(modSyncButton);

    modSubdivBox.addItem("1/2", 1);
    modSubdivBox.addItem("1/4", 2);
    modSubdivBox.addItem("1/8", 3);
    modSubdivBox.addItem(".1/8", 4);
    modSubdivBox.addItem("1/16", 5);
    modSubdivBox.setSelectedId(2, juce::dontSendNotification);
    modSubdivBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    modSubdivBox.setColour(juce::ComboBox::textColourId, PixelPalette::modCyan);
    modSubdivBox.onChange = [this]
    {
        rigState.modSubdiv.store(std::clamp(modSubdivBox.getSelectedId() - 1, 0, 4), std::memory_order_relaxed);
    };
    addAndMakeVisible(modSubdivBox);

    configureRotary(modRateSlider, modRateLabel, "RATE", 0.15, 8.0, 0.65, " Hz", 1, PixelPalette::modCyan,
                    [this](float v) { rigState.modRateHz.store(v, std::memory_order_relaxed); });
    configureRotary(modDepthSlider, modDepthLabel, "DEPTH", 0.0, 100.0, 55.0, "%", 0, PixelPalette::modMagenta,
                    [this](float v) { rigState.modDepth.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(modToneSlider, modToneLabel, "TONE", 0.0, 100.0, 60.0, "%", 0, PixelPalette::modCyan,
                    [this](float v) { rigState.modTone.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(modMixSlider, modMixLabel, "MIX", 0.0, 100.0, 50.0, "%", 0, PixelPalette::modMagenta,
                    [this](float v) { rigState.modMix.store(v * 0.01f, std::memory_order_relaxed); });
    updateModSyncVisibility();

    // -------------------------------------------------------------------------
    // Section 6A: Worship Stereo Delay (Chrono Portal — Neon Teal)
    // -------------------------------------------------------------------------
    delayEnableButton.setWantsKeyboardFocus(false);
    delayEnableButton.setToggleState(true, juce::dontSendNotification);
    delayEnableButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::delayTeal);
    delayEnableButton.onClick = [this]
    {
        rigState.delayEnabled.store(delayEnableButton.getToggleState(), std::memory_order_relaxed);
        repaint();
    };
    addAndMakeVisible(delayEnableButton);

    delayTrailsButton.setWantsKeyboardFocus(false);
    delayTrailsButton.setToggleState(true, juce::dontSendNotification);
    delayTrailsButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::delayNeon);
    delayTrailsButton.onClick = [this] { rigState.delayTrails.store(delayTrailsButton.getToggleState(), std::memory_order_relaxed); };
    addAndMakeVisible(delayTrailsButton);

    for (int i = 0; i < static_cast<int>(DelayMode::Count); ++i)
        delayModeBox.addItem(juce::String(getDelayModeName(i)).toUpperCase(), i + 1);
    delayModeBox.setSelectedId(1, juce::dontSendNotification);
    delayModeBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    delayModeBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
    delayModeBox.onChange = [this]
    {
        const int modeIdx = std::clamp(delayModeBox.getSelectedId() - 1, 0, 7);
        rigState.delayMode.store(modeIdx, std::memory_order_relaxed);
        updateDelayModeVisuals();
    };
    addAndMakeVisible(delayModeBox);

    for (int i = 0; i < static_cast<int>(DelaySubdivision::Count); ++i)
        delaySubdivBox.addItem("A:" + juce::String(getDelaySubdivName(i)), i + 1);
    delaySubdivBox.setSelectedId(static_cast<int>(DelaySubdivision::Eighth) + 1, juce::dontSendNotification);
    delaySubdivBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    delaySubdivBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
    delaySubdivBox.onChange = [this]
    {
        const int selId = std::clamp(delaySubdivBox.getSelectedId(), 1, static_cast<int>(DelaySubdivision::Count));
        rigState.delaySubdiv.store(selId - 1, std::memory_order_relaxed);
        updateDelayModeVisuals();
    };
    addAndMakeVisible(delaySubdivBox);

    for (int i = 0; i < static_cast<int>(DelaySubdivision::Count); ++i)
        delaySubdivBBox.addItem("B:" + juce::String(getDelaySubdivName(i)), i + 1);
    delaySubdivBBox.setSelectedId(static_cast<int>(DelaySubdivision::TwoThirds) + 1, juce::dontSendNotification);
    delaySubdivBBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    delaySubdivBBox.setColour(juce::ComboBox::textColourId, PixelPalette::delayNeon);
    delaySubdivBBox.onChange = [this]
    {
        const int selId = std::clamp(delaySubdivBBox.getSelectedId(), 1, static_cast<int>(DelaySubdivision::Count));
        rigState.delaySubdivB.store(selId - 1, std::memory_order_relaxed);
        updateDelayModeVisuals();
    };
    addAndMakeVisible(delaySubdivBBox);

    configureRotary(delayBpmSlider, delayBpmLabel, "BPM", 40.0, 240.0, 74.0, "", 0, PixelPalette::delayTeal,
                    [this](float v)
                    {
                        rigState.bpm.store(v, std::memory_order_relaxed);
                        bpmTopLabel.setText(juce::String(juce::roundToInt(v)) + " BPM", juce::dontSendNotification);
                    });
    configureRotary(delayFdbkSlider, delayFdbkLabel, "FDBK", 0.0, 95.0, 42.0, "%", 0, PixelPalette::delayTeal,
                    [this](float v) { rigState.delayFeedback.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(delayMixSlider, delayMixLabel, "MIX", 0.0, 100.0, 30.0, "%", 0, PixelPalette::delayNeon,
                    [this](float v) { rigState.delayMix.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(delayModSlider, delayModLabel, "SPREAD", 0.0, 100.0, 85.0, "%", 0, PixelPalette::delayTeal,
                    [this](float v) { rigState.delaySpread.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(delayLoCutSlider, delayLoCutLabel, "LO CUT", 40.0, 600.0, 140.0, " Hz", 0, PixelPalette::delayTeal,
                    [this](float v) { rigState.delayLowCutHz.store(v, std::memory_order_relaxed); });
    configureRotary(delayHiCutSlider, delayHiCutLabel, "HI CUT", 1500.0, 16000.0, 5500.0, " Hz", 0, PixelPalette::delayTeal,
                    [this](float v) { rigState.delayHighCutHz.store(v, std::memory_order_relaxed); });

    delayDuckLabel.setText("DUCK", juce::dontSendNotification);
    delayDuckLabel.setFont(juce::FontOptions(8.2f, juce::Font::bold));
    delayDuckLabel.setColour(juce::Label::textColourId, PixelPalette::delayNeon);
    addAndMakeVisible(delayDuckLabel);

    delayDuckSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    delayDuckSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    delayDuckSlider.setRange(0.0, 100.0, 1.0);
    delayDuckSlider.setValue(0.0, juce::dontSendNotification);
    delayDuckSlider.setDoubleClickReturnValue(true, 0.0);
    delayDuckSlider.setTextValueSuffix("%");
    delayDuckSlider.setPopupDisplayEnabled(true, false, this);
    delayDuckSlider.setColour(juce::Slider::trackColourId, PixelPalette::delayNeon);
    delayDuckSlider.setTooltip("Clean-DI Dynamic Ducking on Delay Wet (0% = off, up to -18 dB while playing)");
    delayDuckSlider.onValueChange = [this] { rigState.delayDucking.store(static_cast<float>(delayDuckSlider.getValue() * 0.01), std::memory_order_relaxed); };
    addAndMakeVisible(delayDuckSlider);

    delayDuckRelLabel.setText("REL", juce::dontSendNotification);
    delayDuckRelLabel.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    delayDuckRelLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
    addAndMakeVisible(delayDuckRelLabel);

    delayDuckRelSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    delayDuckRelSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    delayDuckRelSlider.setRange(50.0, 400.0, 5.0);
    delayDuckRelSlider.setValue(180.0, juce::dontSendNotification);
    delayDuckRelSlider.setDoubleClickReturnValue(true, 180.0);
    delayDuckRelSlider.setTextValueSuffix(" ms");
    delayDuckRelSlider.setPopupDisplayEnabled(true, false, this);
    delayDuckRelSlider.setColour(juce::Slider::trackColourId, PixelPalette::delayTeal);
    delayDuckRelSlider.setTooltip("Delay Ducking Release Time (50 ms fast funk bounce -> 400 ms smooth ambient bloom)");
    delayDuckRelSlider.onValueChange = [this] { rigState.delayDuckReleaseMs.store(static_cast<float>(delayDuckRelSlider.getValue()), std::memory_order_relaxed); };
    addAndMakeVisible(delayDuckRelSlider);
    addAndMakeVisible(delayDuckBar);

    // -------------------------------------------------------------------------
    // Section 6B: Worship Stereo Reverb (Celestial Cloud — Cosmic Indigo & Gold)
    // -------------------------------------------------------------------------
    reverbEnableButton.setWantsKeyboardFocus(false);
    reverbEnableButton.setToggleState(true, juce::dontSendNotification);
    reverbEnableButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::reverbIndigo);
    reverbEnableButton.onClick = [this]
    {
        rigState.reverbEnabled.store(reverbEnableButton.getToggleState(), std::memory_order_relaxed);
        repaint();
    };
    addAndMakeVisible(reverbEnableButton);

    reverbTrailsButton.setWantsKeyboardFocus(false);
    reverbTrailsButton.setToggleState(true, juce::dontSendNotification);
    reverbTrailsButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::reverbStar);
    reverbTrailsButton.onClick = [this] { rigState.reverbTrails.store(reverbTrailsButton.getToggleState(), std::memory_order_relaxed); };
    addAndMakeVisible(reverbTrailsButton);

    reverbModeBox.addItem("HALL", 1);
    reverbModeBox.addItem("PLATE", 2);
    reverbModeBox.addItem("CLOUD", 3);
    reverbModeBox.addItem("SHIMMER", 4);
    reverbModeBox.addItem("ROOM", 5);
    reverbModeBox.addItem("SPRING", 6);
    reverbModeBox.setSelectedId(1, juce::dontSendNotification);
    reverbModeBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    reverbModeBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
    reverbModeBox.onChange = [this]
    {
        rigState.reverbMode.store(std::clamp(reverbModeBox.getSelectedId() - 1, 0, 5), std::memory_order_relaxed);
        updateReverbModeVisuals();
    };
    addAndMakeVisible(reverbModeBox);

    reverbFreezeButton.setWantsKeyboardFocus(false);
    reverbFreezeButton.setTooltip("Freeze / Pad Sustain [Shortcut: F] — endless pad beneath live playing");
    reverbFreezeButton.onFreezeChanged = [this](bool isFrozen)
    {
        rigState.reverbFreeze.store(isFrozen, std::memory_order_relaxed);
        notifyInternalPedalChanged(AssignSourceType::InternalFreeze, isFrozen);
        repaint(reverbCardBounds);
    };
    addAndMakeVisible(reverbFreezeButton);

    reverbFreezeModeButton.setWantsKeyboardFocus(false);
    reverbFreezeModeButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF11231C));
    reverbFreezeModeButton.setColour(juce::TextButton::textColourOffId, PixelPalette::reverbStar);
    reverbFreezeModeButton.setTooltip("Freeze behavior: LATCH (click on/off) or HOLD (momentary)");
    reverbFreezeModeButton.onClick = [this]
    {
        const bool nextLatch = !reverbFreezeButton.isLatchMode();
        reverbFreezeButton.setLatchMode(nextLatch);
        reverbFreezeModeButton.setButtonText(nextLatch ? "LATCH" : "HOLD");
        if (!nextLatch && rigState.reverbFreeze.load(std::memory_order_relaxed))
        {
            rigState.reverbFreeze.store(false, std::memory_order_relaxed);
            reverbFreezeButton.setFrozenVisual(false);
        }
    };
    addAndMakeVisible(reverbFreezeModeButton);

    configureRotary(reverbPreSlider, reverbPreLabel, "PRE", 0.0, 250.0, 28.0, " ms", 0, PixelPalette::reverbIndigo,
                    [this](float v) { rigState.reverbPreDelayMs.store(v, std::memory_order_relaxed); });
    configureRotary(reverbDecaySlider, reverbDecayLabel, "DECAY", 0.0, 100.0, 58.0, "%", 0, PixelPalette::reverbIndigo,
                    [this](float v) { rigState.reverbDecay.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(reverbToneSlider, reverbToneLabel, "TONE", 0.0, 100.0, 55.0, "%", 0, PixelPalette::reverbIndigo,
                    [this](float v) { rigState.reverbTone.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(reverbModSlider, reverbModLabel, "DRIP", 0.0, 100.0, 48.0, "%", 0, PixelPalette::reverbIndigo,
                    [this](float v) { rigState.reverbDrip.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(reverbShimSlider, reverbShimLabel, "SHIM", 0.0, 100.0, 35.0, "%", 0, PixelPalette::reverbStar,
                    [this](float v) { rigState.reverbShimmer.store(v * 0.01f, std::memory_order_relaxed); });
    configureRotary(reverbMixSlider, reverbMixLabel, "MIX", 0.0, 100.0, 34.0, "%", 0, PixelPalette::reverbIndigo,
                    [this](float v) { rigState.reverbMix.store(v * 0.01f, std::memory_order_relaxed); });

    reverbDuckLabel.setText("DUCK", juce::dontSendNotification);
    reverbDuckLabel.setFont(juce::FontOptions(8.2f, juce::Font::bold));
    reverbDuckLabel.setColour(juce::Label::textColourId, PixelPalette::reverbStar);
    addAndMakeVisible(reverbDuckLabel);

    reverbDuckSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    reverbDuckSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    reverbDuckSlider.setRange(0.0, 100.0, 1.0);
    reverbDuckSlider.setValue(0.0, juce::dontSendNotification);
    reverbDuckSlider.setDoubleClickReturnValue(true, 0.0);
    reverbDuckSlider.setTextValueSuffix("%");
    reverbDuckSlider.setPopupDisplayEnabled(true, false, this);
    reverbDuckSlider.setColour(juce::Slider::trackColourId, PixelPalette::reverbStar);
    reverbDuckSlider.setTooltip("Clean-DI Dynamic Ducking on Reverb Wet (subdued automatically when Freeze is active)");
    reverbDuckSlider.onValueChange = [this] { rigState.reverbDucking.store(static_cast<float>(reverbDuckSlider.getValue() * 0.01), std::memory_order_relaxed); };
    addAndMakeVisible(reverbDuckSlider);

    reverbDuckRelLabel.setText("REL", juce::dontSendNotification);
    reverbDuckRelLabel.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    reverbDuckRelLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
    addAndMakeVisible(reverbDuckRelLabel);

    reverbDuckRelSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    reverbDuckRelSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    reverbDuckRelSlider.setRange(50.0, 400.0, 5.0);
    reverbDuckRelSlider.setValue(180.0, juce::dontSendNotification);
    reverbDuckRelSlider.setDoubleClickReturnValue(true, 180.0);
    reverbDuckRelSlider.setTextValueSuffix(" ms");
    reverbDuckRelSlider.setPopupDisplayEnabled(true, false, this);
    reverbDuckRelSlider.setColour(juce::Slider::trackColourId, PixelPalette::reverbIndigo);
    reverbDuckRelSlider.setTooltip("Reverb Ducking Release Time (50 ms fast funk pocket -> 400 ms smooth ambient bloom)");
    reverbDuckRelSlider.onValueChange = [this] { rigState.reverbDuckReleaseMs.store(static_cast<float>(reverbDuckRelSlider.getValue()), std::memory_order_relaxed); };
    addAndMakeVisible(reverbDuckRelSlider);
    addAndMakeVisible(reverbDuckBar);

    // -------------------------------------------------------------------------
    // Section 7: Output & Safety Core
    // -------------------------------------------------------------------------
    configureRotary(masterVolSlider, masterVolLabel, "MASTER", -60.0, 12.0, -18.0, " dB", 1, PixelPalette::outputEmerald,
                    [this](float v) { rigState.masterVolumeDb.store(v, std::memory_order_relaxed); });

    limiterStatusLabel.setText("Lim -1.0 dB", juce::dontSendNotification);
    limiterStatusLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    limiterStatusLabel.getProperties().set("mono", true);
    limiterStatusLabel.setColour(juce::Label::textColourId, PixelPalette::ts8Glow);
    limiterStatusLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(limiterStatusLabel);

    sanitizerStatusLabel.setText("NaN: OK", juce::dontSendNotification);
    sanitizerStatusLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    sanitizerStatusLabel.getProperties().set("mono", true);
    sanitizerStatusLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
    sanitizerStatusLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(sanitizerStatusLabel);

    // Phase 10 Pro Modular Chain Editor View (toggled via BOARD / CHAIN or shortcut V)
    chainEditorView = std::make_unique<ChainEditorView>(pixelAssets, audioEngine, rigState);
    chainEditorView->onRigEdited = [this]
    {
        markPatchDirty();
        updateAmpBQuickButtonVisual();
        if (!chainEditorMode)
            syncUiFromRigState();
    };
    chainEditorView->onAssetChanged = [this]
    {
        refreshNamFileList();
        refreshIrFileList();
        saveLastSessionState();
    };
    chainEditorView->onAssetStatus = [this](const juce::String& msg, bool isWarning)
    {
        showAssetStatusToast(msg, isWarning);
    };
    chainEditorView->onSelectScene = [this](int idx) { selectSceneByIndex(idx); };
    chainEditorView->onTapTempo    = [this] { registerTapTempo(); };
    chainEditorView->onToggleTuner = [this]
    {
        const bool next = !rigState.tunerEnabled.load(std::memory_order_relaxed);
        rigState.tunerEnabled.store(next, std::memory_order_relaxed);
        tunerButton.setToggleState(next, juce::dontSendNotification);
        if (next) audioEngine.getTuner().reset();
        repaint();
    };
    chainEditorView->onSetBpm = [this](float bpmVal)
    {
        rigState.bpm.store(std::clamp(bpmVal, 40.0f, 240.0f), std::memory_order_relaxed);
        syncUiFromRigState();
    };
    chainEditorView->getSceneDockItems = [this]() -> std::vector<ChainEditorView::SceneDockItem>
    {
        std::vector<ChainEditorView::SceneDockItem> out;
        out.reserve(SceneSnapshot::kNumScenes);
        for (int i = 0; i < SceneSnapshot::kNumScenes; ++i)
            out.push_back({ workingPatch.scenes[static_cast<size_t>(i)].name, i == currentSceneIndex });
        return out;
    };
    addChildComponent(*chainEditorView);

    // Unified Pro-Studio + High-Bit Pixel Art Bottom Footswitch Dock (shared permanently by CHAIN & BOARD!)
    footswitchDock = std::make_unique<UnifiedFootswitchDock>(pixelAssets, audioEngine, rigState);
    footswitchDock->getScenes = [this]() -> std::vector<UnifiedFootswitchDock::SceneTileData>
    {
        workingPatch.ensureDefaultScenesPopulated();
        std::vector<UnifiedFootswitchDock::SceneTileData> out;
        out.reserve(SceneSnapshot::kNumScenes);
        for (int i = 0; i < SceneSnapshot::kNumScenes; ++i)
        {
            const auto& sc = workingPatch.scenes[static_cast<size_t>(i)];
            out.push_back({ sc.name, AssignManager::getCtrlColour(sc.color), i == currentSceneIndex });
        }
        return out;
    };
    footswitchDock->getCtrls = [this]() -> std::vector<UnifiedFootswitchDock::CtrlTileData>
    {
        auto& mgr = audioEngine.getAssignManager();
        std::vector<UnifiedFootswitchDock::CtrlTileData> out;
        out.reserve(AssignManager::kNumCtrlMacros);
        for (int i = 0; i < AssignManager::kNumCtrlMacros; ++i)
        {
            const auto& m = mgr.getCtrlMacro(i);
            out.push_back({ m.label,
                            AssignManager::getCtrlColour(m.color),
                            rigState.ctrlActive[static_cast<size_t>(i)].load(std::memory_order_relaxed),
                            mgr.countAssignsForCtrl(i) });
        }
        return out;
    };
    footswitchDock->onSelectScene      = [this](int idx) { selectSceneByIndex(idx); };
    footswitchDock->onSceneRightClick  = [this](int idx) { showSceneContextMenu(idx); };
    footswitchDock->onTriggerCtrl      = [this](int idx) { triggerCtrlMacro(idx); };
    footswitchDock->onLooperFootTap    = [this] { audioEngine.getLooper().triggerRecPlayDub(); };
    footswitchDock->onToggleTrack      = [this] { audioEngine.getTrackPlayer().togglePlayPause(); };
    footswitchDock->onToggleMetronome  = [this]
    {
        const bool next = !rigState.metroEnabled.load(std::memory_order_relaxed);
        rigState.metroEnabled.store(next, std::memory_order_relaxed);
    };
    footswitchDock->onOpenAssignMatrix = [this] { openAssignMatrixDialog(); };
    footswitchDock->onTapTempo         = [this] { registerTapTempo(); };
    footswitchDock->onToggleTuner      = [this] { toggleTuner(); };
    footswitchDock->onSetBpm           = [this](float bpmVal) { setBpmValue(bpmVal); };
    footswitchDock->onToggleTunerMute  = [this]
    {
        const bool next = !rigState.tunerMute.load(std::memory_order_relaxed);
        rigState.tunerMute.store(next, std::memory_order_relaxed);
        tunerMuteButton.setToggleState(next, juce::dontSendNotification);
    };
    footswitchDock->onSetTunerRefA4 = [this](float hz)
    {
        rigState.tunerRefA4Hz.store(hz, std::memory_order_relaxed);
        tunerRefA4Box.setSelectedId(juce::roundToInt(hz), juce::dontSendNotification);
    };
    addAndMakeVisible(*footswitchDock);

    // Hide legacy duplicated top clutter (now unified cleanly into Bottom Footswitch Dock & MIDI/+ Menu!)
    for (juce::Component* hiddenLegacy : std::initializer_list<juce::Component*> {
             &tunerButton, &tunerMuteButton, &tunerRefA4Box, &tunerDisplay,
             &tapTempoButton, &beatLed, &bpmTopLabel,
             &presetPcBadge, &presetSaveAsButton, &presetRevertButton,
             &midiLearnButton, &midiMapButton, &phoneRemoteButton, &hudStatusLabel,
             &sceneBarLabel, &ctrlDeckLabel,
             &loopMiniPill, &trackMiniPill, &metroMiniPill })
    {
        hiddenLegacy->setVisible(false);
    }
    for (auto& sb : sceneButtons) if (sb != nullptr) sb->setVisible(false);
    for (auto& cb : ctrlButtons)  if (cb != nullptr) cb->setVisible(false);
    assignMatrixButton.setButtonText("ASSIGN");

    // Register Global MIDI Learn overlay on top of everything (hidden until MIDI LEARN toggled)
    registerMidiLearnTargets();
    midiLearnOverlay = std::make_unique<MidiLearnOverlay>(
        pixelAssets,
        audioEngine.getMidiController(),
        midiLearnRegions,
        std::vector<juce::Component*> { &stageMenuButton, &midiLearnButton, &midiMapButton, &phoneRemoteButton, &callModeButton });
    addChildComponent(*midiLearnOverlay);

    // Prepare lightweight Wi-Fi Web Remote server (started right after audio & preset init)
    webRemote = std::make_unique<WebRemoteServer>(
        rigState,
        [this](const RemoteCommand& cmd) { handleRemoteCommand(cmd); });

    refreshNamFileList();
    refreshIrFileList();
    refreshBankList();
    refreshPresetList();

    // Restore previous session's preset & imported IRs/NAMs/Track (falls back to Preset #1 on first launch)
    restoreLastSessionOnStartup();

    audioEngine.initialiseAudio();
    pollProcessMemoryUsageMb();
    applyTextSizeMode(rigState.textSizeMode.load(std::memory_order_relaxed), false);
    updateCapoAndStageHudVisuals();
    updateStudioMiniPills();
    updateAmpBQuickButtonVisual();
    pushTrackMetaToRemote();
    setViewMode(true); // Launch directly into the upgraded Visual Pedalboard CHAIN view!
    webRemote->startServer(8080);

    setSize(1480, 916);
    // 50 Hz (20 ms) tick drives crisp MIDI Double-Tap/Long-Press gesture timers;
    // visual meters & animations remain strictly gated to 25 Hz inside timerCallback!
    startTimerHz(50);
}

MainComponent::~MainComponent()
{
    saveLastSessionState();
    stopTimer();
    studioDeckWindow.reset();
    if (webRemote != nullptr)
        webRemote->stopServer();
    activeFileChooser.reset();
    audioEngine.shutdownAudio();
    setLookAndFeel(nullptr);
}

bool MainComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        const juce::File file(f);
        if (AssetLibrary::isSupportedExtension(file, AssetType::Model)
            || AssetLibrary::isSupportedExtension(file, AssetType::Track))
            return true;
    }
    return false;
}

void MainComponent::filesDropped(const juce::StringArray& files, int, int)
{
    for (const auto& path : files)
    {
        juce::File f(path);
        if (!f.existsAsFile())
            continue;

        if (AssetLibrary::isSupportedExtension(f, AssetType::Model))
        {
            const auto imported = AssetLibrary::importAssetToLibrary(f, AssetType::Model);
            if (imported.success && imported.managedFile.existsAsFile())
            {
                audioEngine.getAmpSection().loadNamFileAsync(imported.managedFile);
                selectAmpMode(0);
                refreshNamFileList();
                selectNamInBox(imported.managedFile);
                if (chainEditorView != nullptr)
                    chainEditorView->refreshAssetLists();
                saveLastSessionState();
                showAssetStatusToast(imported.statusMessage, false);
            }
            else
            {
                showAssetStatusToast(imported.statusMessage, true);
            }
            break;
        }

        if (AssetLibrary::isSupportedExtension(f, AssetType::Track))
        {
            const auto imported = AssetLibrary::importAssetToLibrary(f, AssetType::Track);
            if (imported.success && imported.managedFile.existsAsFile())
            {
                audioEngine.getTrackPlayer().loadTrackFileAsync(imported.managedFile);
                pushTrackMetaToRemote();
                saveLastSessionState();
                showAssetStatusToast(imported.statusMessage, false);
            }
            else
            {
                showAssetStatusToast(imported.statusMessage, true);
            }
            break;
        }
    }
}

void MainComponent::registerMidiLearnTargets()
{
    midiLearnRegions = {
        { ctrlButtons[0].get(), MidiTarget::Ctrl1 },
        { ctrlButtons[1].get(), MidiTarget::Ctrl2 },
        { ctrlButtons[2].get(), MidiTarget::Ctrl3 },
        { ctrlButtons[3].get(), MidiTarget::Ctrl4 },

        { sceneButtons[0].get(), MidiTarget::Scene1 },
        { sceneButtons[1].get(), MidiTarget::Scene2 },
        { sceneButtons[2].get(), MidiTarget::Scene3 },
        { sceneButtons[3].get(), MidiTarget::Scene4 },
        { sceneButtons[4].get(), MidiTarget::Scene5 },
        { sceneButtons[5].get(), MidiTarget::Scene6 },
        { sceneButtons[6].get(), MidiTarget::Scene7 },
        { sceneButtons[7].get(), MidiTarget::Scene8 },

        { &compEnableButton,    MidiTarget::CompBypass },
        { &pogEnableButton,     MidiTarget::PogBypass },
        { &whammyEnableButton,  MidiTarget::WhammyBypass },
        { &wahEnableButton,     MidiTarget::WahBypass },
        { &ts8EnableButton,     MidiTarget::Ts8Bypass },
        { &bbEnableButton,      MidiTarget::BbBypass },
        { &driveSwapButton,     MidiTarget::DriveSwap },
        { &ampEnableButton,     MidiTarget::AmpBypass },
        { &cabBypassButton,     MidiTarget::CabBypass },
        { &modEnableButton,     MidiTarget::ModBypass },
        { &delayEnableButton,   MidiTarget::DelayBypass },
        { &reverbEnableButton,  MidiTarget::ReverbBypass },
        { &reverbFreezeButton,  MidiTarget::ReverbFreeze },
        { &padHudButton,        MidiTarget::PadToggle },
        { &outProfileButton,    MidiTarget::GlobalEqProfileToggle },
        { &loopMiniPill,        MidiTarget::LooperRecPlayDub },
        { &trackMiniPill,       MidiTarget::TrackPlayPause },
        { &metroMiniPill,       MidiTarget::MetronomeToggle },
        { &tunerButton,         MidiTarget::TunerToggle },
        { &tapTempoButton,      MidiTarget::TapTempo },
        { &presetPrevButton,    MidiTarget::PresetPrev },
        { &presetNextButton,    MidiTarget::PresetNext },

        { &compSustainSlider,   MidiTarget::CompSustain },
        { &whammyTreadleSlider, MidiTarget::WhammyTreadle },
        { &whammyMixSlider,     MidiTarget::WhammyMix },
        { &wahPosSlider,        MidiTarget::WahPosition },
        { &masterVolSlider,     MidiTarget::MasterVolume },
        { &inputGainSlider,     MidiTarget::InputTrim },
        { &pogDrySlider,        MidiTarget::PogDry },
        { &pogSubSlider,        MidiTarget::PogSub },
        { &pogUp1Slider,        MidiTarget::PogUp1 },
        { &pogUp2Slider,        MidiTarget::PogUp2 },
        { &pogAttackSlider,     MidiTarget::PogAttack },
        { &ts8DriveSlider,      MidiTarget::Ts8Drive },
        { &bbGainSlider,        MidiTarget::BbGain },
        { &ampGainSlider,       MidiTarget::AmpGain },
        { &modDepthSlider,      MidiTarget::ModDepth },
        { &modMixSlider,        MidiTarget::ModMix },
        { &delayFdbkSlider,     MidiTarget::DelayFeedback },
        { &delayMixSlider,      MidiTarget::DelayMix },
        { &reverbDecaySlider,   MidiTarget::ReverbDecay },
        { &reverbShimSlider,    MidiTarget::ReverbShimmer },
        { &reverbMixSlider,     MidiTarget::ReverbMix }
    };
}

void MainComponent::toggleGlobalMidiLearn()
{
    auto& mgr = audioEngine.getMidiController();
    const bool next = !mgr.isGlobalLearnMode();
    mgr.setGlobalLearnMode(next);
    midiLearnButton.setToggleState(next, juce::dontSendNotification);
    midiLearnButton.setButtonText(next ? "EXIT LEARN" : "MIDI LEARN");

    if (midiLearnOverlay != nullptr)
    {
        midiLearnOverlay->setVisible(next);
        if (next)
            midiLearnOverlay->toFront(false);
    }

    if (next)
    {
        hudStatusLabel.setText("MIDI LEARN: CLICK ANY GOLD CONTROL, THEN MOVE MIDI CC!", juce::dontSendNotification);
        hudStatusLabel.setColour(juce::Label::textColourId, PixelPalette::textGold);
    }
    else
    {
        hudStatusLabel.setText("[Space] Tap  [T] Tuner  [F] Freeze  [Q-R] CTRL  [1-7] Presets", juce::dontSendNotification);
        hudStatusLabel.setColour(juce::Label::textColourId, PixelPalette::textMuted);
    }
}

void MainComponent::refreshCtrlDeckVisuals()
{
    auto& mgr = audioEngine.getAssignManager();
    for (int i = 0; i < AssignManager::kNumCtrlMacros; ++i)
    {
        if (ctrlButtons[static_cast<size_t>(i)] != nullptr)
        {
            ctrlButtons[static_cast<size_t>(i)]->configure(
                mgr.getCtrlMacro(i),
                mgr.countAssignsForCtrl(i),
                rigState.ctrlActive[i].load(std::memory_order_relaxed));
        }
    }
    if (footswitchDock != nullptr)
        footswitchDock->repaint();
}

void MainComponent::pushCtrlMetaToRemote()
{
    if (webRemote == nullptr)
        return;

    auto& mgr = audioEngine.getAssignManager();
    std::array<CtrlMacroConfig, AssignManager::kNumCtrlMacros> macros;
    std::array<int, AssignManager::kNumCtrlMacros> counts;
    for (int i = 0; i < AssignManager::kNumCtrlMacros; ++i)
    {
        macros[static_cast<size_t>(i)] = mgr.getCtrlMacro(i);
        counts[static_cast<size_t>(i)] = mgr.countAssignsForCtrl(i);
    }
    webRemote->updateCtrlMetadata(macros, counts);
}

void MainComponent::triggerCtrlMacro(int ctrlIdx)
{
    auto& mgr = audioEngine.getAssignManager();
    mgr.toggleCtrl(ctrlIdx, rigState);
    refreshCtrlDeckVisuals();
    syncUiFromRigState();
}

void MainComponent::setCtrlMacroState(int ctrlIdx, bool active)
{
    auto& mgr = audioEngine.getAssignManager();
    mgr.setCtrlState(ctrlIdx, active, rigState);
    refreshCtrlDeckVisuals();
    syncUiFromRigState();
}

void MainComponent::notifyInternalPedalChanged(AssignSourceType src, bool isNowActive)
{
    if (audioEngine.getAssignManager().evaluateInternalTrigger(src, isNowActive, rigState))
        syncUiFromRigState();
}

void MainComponent::openAssignMatrixDialog()
{
    AssignMatrixDialog::show(
        pixelAssets,
        audioEngine.getAssignManager(),
        rigState,
        this,
        [this]
        {
            refreshCtrlDeckVisuals();
            pushCtrlMetaToRemote();
        },
        [this]
        {
            presetManager->restoreFactoryPresets();
            refreshPresetList();
            loadPresetByIndex(0);
        });
}

void MainComponent::pushPresetListToRemote()
{
    if (webRemote == nullptr || presetManager == nullptr)
        return;

    std::vector<juce::String> bankNames;
    bankNames.reserve(presetManager->getBanks().size());
    for (const auto& b : presetManager->getBanks())
        bankNames.push_back(b.name);

    std::vector<juce::String> patchNames;
    patchNames.reserve(presetManager->getPresets().size());
    for (const auto& p : presetManager->getPresets())
        patchNames.push_back(p.name);

    workingPatch.ensureDefaultScenesPopulated();
    std::array<SceneRemoteMeta, 8> sceneMetas {};
    for (int i = 0; i < SceneSnapshot::kNumScenes; ++i)
    {
        const auto& sc = workingPatch.scenes[static_cast<size_t>(i)];
        sceneMetas[static_cast<size_t>(i)].name     = sc.name;
        sceneMetas[static_cast<size_t>(i)].colorHex = "#" + AssignManager::getCtrlColour(sc.color).toDisplayString(false);
    }

    webRemote->updateLibraryMetadata(bankNames, currentBankIndex,
                                     patchNames, currentPresetIndex,
                                     sceneMetas, currentSceneIndex);
}

void MainComponent::handleRemoteCommand(const RemoteCommand& cmd)
{
    if (cmd.action == "trigger_ctrl")
    {
        triggerCtrlMacro(cmd.index);
        return;
    }
    if (cmd.action == "select_bank")
    {
        selectBankByIndex(cmd.index);
        return;
    }
    if (cmd.action == "preset" || cmd.action == "select_patch")
    {
        loadPresetByIndex(cmd.index);
        return;
    }
    if (cmd.action == "select_scene")
    {
        selectSceneByIndex(cmd.index);
        return;
    }
    if (cmd.action == "tap")
    {
        registerTapTempo();
        return;
    }
    if (cmd.action == "transpose")
    {
        if (cmd.index == 0)
            resetTranspose();
        else
            stepTranspose(cmd.index > 0 ? +1 : -1);
        return;
    }
    if (cmd.action == "padKey")
    {
        rigState.padKey.store(std::clamp(cmd.index, 0, 11), std::memory_order_relaxed);
        rigState.padEnabled.store(true, std::memory_order_relaxed);
        updateCapoAndStageHudVisuals();
        return;
    }
    if (cmd.action == "textSize")
    {
        applyTextSizeMode(std::clamp(cmd.index, 0, 2), true);
        return;
    }
    if (cmd.action == "quality")
    {
        const int mode = std::clamp(cmd.index, 0, 1);
        rigState.audioQualityMode.store(mode, std::memory_order_relaxed);
        audioEngine.getGlobalOutputEq().saveToDisk(rigState);
        return;
    }
    if (cmd.action == "looper")
    {
        if      (cmd.id == "rec")   audioEngine.getLooper().triggerRecPlayDub();
        else if (cmd.id == "stop")  audioEngine.getLooper().triggerStop();
        else if (cmd.id == "undo")  audioEngine.getLooper().triggerUndoRedo();
        else if (cmd.id == "clear") audioEngine.getLooper().triggerClear();
        else if (cmd.id == "mode")
        {
            const bool next = !rigState.looperPostMode.load(std::memory_order_relaxed);
            rigState.looperPostMode.store(next, std::memory_order_relaxed);
        }
        return;
    }
    if (cmd.action == "track")
    {
        if      (cmd.id == "play")    audioEngine.getTrackPlayer().togglePlayPause();
        else if (cmd.id == "rewind")  audioEngine.getTrackPlayer().stopAndRewind();
        else if (cmd.id == "setA")    audioEngine.getTrackPlayer().setPointAToCurrent(rigState);
        else if (cmd.id == "setB")    audioEngine.getTrackPlayer().setPointBToCurrent(rigState);
        else if (cmd.id == "clearAB") audioEngine.getTrackPlayer().clearLoopAB(rigState);
        else if (cmd.id == "loopAB")
        {
            const bool next = !rigState.trackLoopAB.load(std::memory_order_relaxed);
            rigState.trackLoopAB.store(next, std::memory_order_relaxed);
        }
        return;
    }
    if (cmd.action == "metroSig")
    {
        const int next = (rigState.metroTimeSig.load(std::memory_order_relaxed) + 1) % 4;
        rigState.metroTimeSig.store(next, std::memory_order_relaxed);
        return;
    }
    if (cmd.action == "toggle")
    {
        auto flip = [](std::atomic<bool>& flag) -> bool
        {
            const bool next = !flag.load(std::memory_order_relaxed);
            flag.store(next, std::memory_order_relaxed);
            return next;
        };

        if      (cmd.id == "comp")            notifyInternalPedalChanged(AssignSourceType::InternalComp, flip(rigState.compEnabled));
        else if (cmd.id == "mod")             notifyInternalPedalChanged(AssignSourceType::InternalMod,  flip(rigState.modEnabled));
        else if (cmd.id == "pog")             notifyInternalPedalChanged(AssignSourceType::InternalPog, flip(rigState.pogEnabled));
        else if (cmd.id == "whammy")          notifyInternalPedalChanged(AssignSourceType::InternalWhammy, flip(rigState.whammyEnabled));
        else if (cmd.id == "wah")             notifyInternalPedalChanged(AssignSourceType::InternalWah, flip(rigState.wahEnabled));
        else if (cmd.id == "ts8")             notifyInternalPedalChanged(AssignSourceType::InternalTs8, flip(rigState.ts8Enabled));
        else if (cmd.id == "bb")              notifyInternalPedalChanged(AssignSourceType::InternalBb, flip(rigState.bbEnabled));
        else if (cmd.id == "swap")            flip(rigState.driveOrderBbFirst);
        else if (cmd.id == "amp")             flip(rigState.ampEnabled);
        else if (cmd.id == "cab")             flip(rigState.cabEnabled);
        else if (cmd.id == "delay")           flip(rigState.delayEnabled);
        else if (cmd.id == "reverb")          flip(rigState.reverbEnabled);
        else if (cmd.id == "freeze")          toggleReverbFreeze();
        else if (cmd.id == "tuner")           toggleTuner();
        else if (cmd.id == "pad")             { flip(rigState.padEnabled); updateCapoAndStageHudVisuals(); }
        else if (cmd.id == "metro")           { flip(rigState.metroEnabled); updateStudioMiniPills(); }
        else if (cmd.id == "globalEqProfile") { toggleGlobalEqProfile(); return; }

        syncUiFromRigState();
        return;
    }
    if (cmd.action == "param")
    {
        if (cmd.id == "master")
            rigState.masterVolumeDb.store(std::clamp(cmd.value, -60.0f, 12.0f), std::memory_order_relaxed);
        else if (cmd.id == "delayMix")
            rigState.delayMix.store(std::clamp(cmd.value, 0.0f, 1.0f), std::memory_order_relaxed);
        else if (cmd.id == "reverbMix")
            rigState.reverbMix.store(std::clamp(cmd.value, 0.0f, 1.0f), std::memory_order_relaxed);
        else if (cmd.id == "shimmer")
            rigState.reverbShimmer.store(std::clamp(cmd.value, 0.0f, 1.0f), std::memory_order_relaxed);
        else if (cmd.id == "treadle")
            rigState.whammyPosition.store(std::clamp(cmd.value, 0.0f, 1.0f), std::memory_order_relaxed);
        else if (cmd.id == "wahPos")
            rigState.wahPosition.store(std::clamp(cmd.value, 0.0f, 1.0f), std::memory_order_relaxed);
        else if (cmd.id == "metroSwing")
            rigState.metroSwingPercent.store(std::clamp(cmd.value, 50.0f, 67.0f), std::memory_order_relaxed);
        else if (cmd.id == "padLevel")
            rigState.padLevelDb.store(std::clamp(cmd.value, -36.0f, 0.0f), std::memory_order_relaxed);
        else if (cmd.id == "padTone")
            rigState.padTone.store(std::clamp(cmd.value, 0.0f, 1.0f), std::memory_order_relaxed);
        else if (cmd.id == "padShimmer")
            rigState.padShimmer.store(std::clamp(cmd.value, 0.0f, 1.0f), std::memory_order_relaxed);
        else if (cmd.id == "trackSpeed")
            rigState.trackSpeed.store(std::clamp(cmd.value, 0.50f, 1.25f), std::memory_order_relaxed);
        else if (cmd.id == "trackVol")
            rigState.trackVolumeDb.store(std::clamp(cmd.value, -36.0f, 0.0f), std::memory_order_relaxed);
        else if (cmd.id == "metroVol")
            rigState.metroVolumeDb.store(std::clamp(cmd.value, -36.0f, 0.0f), std::memory_order_relaxed);
        else if (cmd.id == "looperLevel")
            rigState.looperLevelDb.store(std::clamp(cmd.value, -36.0f, 6.0f), std::memory_order_relaxed);

        syncUiFromRigState();
    }
}

void MainComponent::updatePresetPcBadge()
{
    const auto pcStr = juce::String::formatted("PC %02d", std::clamp(currentPresetIndex, 0, 127));
    presetPcBadge.setText(pcStr, juce::dontSendNotification);
}

void MainComponent::refreshBankList()
{
    if (presetManager == nullptr)
        return;

    bankBox.clear(juce::dontSendNotification);
    const auto& banks = presetManager->getBanks();
    for (size_t i = 0; i < banks.size(); ++i)
        bankBox.addItem(banks[i].name, static_cast<int>(i) + 1);

    currentBankIndex = std::clamp(presetManager->getActiveBankIndex(), 0, std::max(0, static_cast<int>(banks.size()) - 1));
    if (!banks.empty())
        bankBox.setSelectedId(currentBankIndex + 1, juce::dontSendNotification);
}

void MainComponent::refreshPresetList(const juce::String& selectName)
{
    presetBox.clear(juce::dontSendNotification);
    const auto& list = presetManager->getPresets();
    int selectId = 1;
    for (size_t i = 0; i < list.size(); ++i)
    {
        const int id = static_cast<int>(i) + 1;
        presetBox.addItem("> " + list[i].name, id);
        if (selectName.isNotEmpty() && list[i].name == selectName)
            selectId = id;
    }
    if (!list.empty())
    {
        currentPresetIndex = std::clamp(selectId - 1, 0, static_cast<int>(list.size()) - 1);
        presetBox.setSelectedId(currentPresetIndex + 1, juce::dontSendNotification);
    }
    updatePresetPcBadge();
    updateDirtyAndPatchButtons();
    pushPresetListToRemote();
}

void MainComponent::loadPresetByIndex(int index)
{
    const auto& list = presetManager->getPresets();
    if (index < 0 || index >= static_cast<int>(list.size()))
        return;

    currentBankIndex   = presetManager->getActiveBankIndex();
    currentPresetIndex = index;
    workingPatch       = list[static_cast<size_t>(index)];
    workingPatch.ensureDefaultScenesPopulated();
    currentSceneIndex  = std::clamp(workingPatch.activeSceneIndex, 0, SceneSnapshot::kNumScenes - 1);
    patchDirty         = false;

    const auto& preset = workingPatch;
    PresetManager::applyToState(preset, rigState, audioEngine.getAssignManager(), &audioEngine.getSignalChainGraph());

    bool patchPathsMigrated = false;
    juce::String missingMsg;

    if (preset.namFilePath.isNotEmpty())
    {
        const auto resolved = AssetLibrary::resolveAssetPath(preset.namFilePath, AssetType::Model, true);
        if (resolved.exists)
        {
            audioEngine.getAmpSection().loadNamFileAsync(resolved.file);
            if (resolved.migrated)
            {
                workingPatch.namFilePath = resolved.portablePath;
                patchPathsMigrated = true;
            }
            refreshNamFileList();
            selectNamInBox(resolved.file);
        }
        else
        {
            audioEngine.getAmpSection().clearNamModel();
            namFileBox.setText(resolved.missingLabel, juce::dontSendNotification);
            if (missingMsg.isEmpty()) missingMsg = resolved.missingLabel;
        }
    }
    else
    {
        audioEngine.getAmpSection().clearNamModel();
        namFileBox.setSelectedId(1, juce::dontSendNotification);
    }

    if (preset.namBFilePath.isNotEmpty())
    {
        const auto resolvedB = AssetLibrary::resolveAssetPath(preset.namBFilePath, AssetType::Model, true);
        if (resolvedB.exists)
        {
            audioEngine.getAmpSectionB().loadNamFileAsync(resolvedB.file);
            if (resolvedB.migrated)
            {
                workingPatch.namBFilePath = resolvedB.portablePath;
                patchPathsMigrated = true;
            }
        }
        else
        {
            audioEngine.getAmpSectionB().clearNamModel();
            if (missingMsg.isEmpty()) missingMsg = resolvedB.missingLabel;
        }
    }
    else
    {
        audioEngine.getAmpSectionB().clearNamModel();
    }

    if (preset.cabUseCustomIr && preset.cabIrPath.isNotEmpty())
    {
        const auto resolved = AssetLibrary::resolveAssetPath(preset.cabIrPath, AssetType::IR, true);
        if (resolved.exists)
        {
            audioEngine.getCabSection().loadIrFile(resolved.file);
            if (resolved.migrated)
            {
                workingPatch.cabIrPath = resolved.portablePath;
                patchPathsMigrated = true;
            }
            refreshIrFileList();
            selectIrInBox(cabIrBox, resolved.file);
        }
        else
        {
            rigState.cabUseCustomIr.store(false, std::memory_order_relaxed);
            audioEngine.getCabSection().selectBuiltInCab();
            cabIrBox.setText(resolved.missingLabel, juce::dontSendNotification);
            if (missingMsg.isEmpty()) missingMsg = resolved.missingLabel;
        }
    }
    else
    {
        cabIrBox.setSelectedId(1, juce::dontSendNotification);
        audioEngine.getCabSection().selectBuiltInCab();
    }

    if (preset.cabUseCustomIrB && preset.cabIrBPath.isNotEmpty())
    {
        const auto resolvedB = AssetLibrary::resolveAssetPath(preset.cabIrBPath, AssetType::IR, true);
        if (resolvedB.exists)
        {
            audioEngine.getCabSection().loadIrFileB(resolvedB.file);
            if (resolvedB.migrated)
            {
                workingPatch.cabIrBPath = resolvedB.portablePath;
                patchPathsMigrated = true;
            }
            refreshIrFileList();
            selectIrInBox(cabIrBBox, resolvedB.file);
        }
        else
        {
            rigState.cabUseCustomIrB.store(false, std::memory_order_relaxed);
            cabIrBBox.setText(resolvedB.missingLabel, juce::dontSendNotification);
            audioEngine.getCabSection().clearIrB();
            if (missingMsg.isEmpty()) missingMsg = resolvedB.missingLabel;
        }
    }
    else
    {
        cabIrBBox.setSelectedId(1, juce::dontSendNotification);
        audioEngine.getCabSection().clearIrB();
    }

    if (patchPathsMigrated && !workingPatch.isFactory && workingPatch.file.existsAsFile())
        presetManager->savePatchObject(currentBankIndex, workingPatch, workingPatch.file);

    if (missingMsg.isNotEmpty())
        showAssetStatusToast(missingMsg, true);

    presetBox.setSelectedId(index + 1, juce::dontSendNotification);
    updatePresetPcBadge();
    updateDirtyAndPatchButtons();
    refreshSceneBarVisuals();
    refreshCtrlDeckVisuals();
    updateAmpBQuickButtonVisual();
    pushPresetListToRemote();
    pushCtrlMetaToRemote();
    syncUiFromRigState();
    if (chainEditorView != nullptr)
    {
        chainEditorView->refreshFromGraph();
        chainEditorView->refreshAssetLists();
    }
    if (!restoringSession)
        saveLastSessionState();
}

void MainComponent::stepPreset(int delta)
{
    const int n = presetManager->getNumPresets();
    if (n <= 0) return;
    int next = (currentPresetIndex + delta) % n;
    if (next < 0) next += n;
    loadPresetByIndex(next);
}

void MainComponent::selectBankByIndex(int bankIdx)
{
    if (presetManager == nullptr || !presetManager->selectBank(bankIdx))
        return;
    currentBankIndex = presetManager->getActiveBankIndex();
    refreshBankList();
    refreshPresetList();
    if (presetManager->getNumPresets() > 0)
        loadPresetByIndex(0);
    else
        pushPresetListToRemote();
}

void MainComponent::stepBank(int delta)
{
    if (presetManager == nullptr) return;
    const int n = presetManager->getNumBanks();
    if (n <= 0) return;
    int next = (currentBankIndex + delta) % n;
    if (next < 0) next += n;
    selectBankByIndex(next);
}

void MainComponent::selectSceneByIndex(int sceneIdx)
{
    if (sceneIdx < 0 || sceneIdx >= SceneSnapshot::kNumScenes)
        return;
    workingPatch.ensureDefaultScenesPopulated();
    currentSceneIndex = sceneIdx;
    workingPatch.activeSceneIndex = sceneIdx;

    // 0 ms GAPLESS Scene Recall: NEVER reloads .nam/.wav, NEVER clears Delay/Reverb trails!
    SceneSnapshot::applyToStateGapless(workingPatch.scenes[static_cast<size_t>(sceneIdx)], rigState);
    refreshSceneBarVisuals();
    updateAmpBQuickButtonVisual();
    pushPresetListToRemote();
    syncUiFromRigState();
    if (chainEditorView != nullptr)
        chainEditorView->syncInspectorValues();
}

void MainComponent::stepScene(int delta)
{
    int next = (currentSceneIndex + delta) % SceneSnapshot::kNumScenes;
    if (next < 0) next += SceneSnapshot::kNumScenes;
    selectSceneByIndex(next);
}

void MainComponent::refreshSceneBarVisuals()
{
    workingPatch.ensureDefaultScenesPopulated();
    for (int i = 0; i < SceneSnapshot::kNumScenes; ++i)
    {
        if (sceneButtons[static_cast<size_t>(i)] != nullptr)
            sceneButtons[static_cast<size_t>(i)]->configure(workingPatch.scenes[static_cast<size_t>(i)], i == currentSceneIndex);
    }
    if (footswitchDock != nullptr)
        footswitchDock->repaint();
}

void MainComponent::showSceneContextMenu(int sceneIdx)
{
    if (sceneIdx < 0 || sceneIdx >= SceneSnapshot::kNumScenes)
        return;
    workingPatch.ensureDefaultScenesPopulated();

    juce::PopupMenu menu;
    menu.addItem(1, "Save Current Tone into Scene " + juce::String(sceneIdx + 1));
    menu.addItem(2, "Rename Scene & Pick Color...");
    menu.addSeparator();
    menu.addItem(3, "Copy Scene " + juce::String(sceneIdx + 1));
    menu.addItem(4, "Paste Copied Scene here", presetManager->hasClipboardScene());

    menu.showMenuAsync(juce::PopupMenu::Options(), [this, sceneIdx](int id)
    {
        if (id == 1)
        {
            const auto& oldSc = workingPatch.scenes[static_cast<size_t>(sceneIdx)];
            workingPatch.scenes[static_cast<size_t>(sceneIdx)] =
                SceneSnapshot::captureFromState(rigState, oldSc.name, oldSc.color);
            currentSceneIndex = sceneIdx;
            markPatchDirty();
            refreshSceneBarVisuals();
            pushPresetListToRemote();
        }
        else if (id == 2)
        {
            auto* aw = new juce::AlertWindow("EDIT SCENE " + juce::String(sceneIdx + 1),
                                             "Customize Scene name & RPG accent color:",
                                             juce::MessageBoxIconType::NoIcon, this);
            const auto& cur = workingPatch.scenes[static_cast<size_t>(sceneIdx)];
            aw->addTextEditor("scName", cur.name, "SCENE NAME:");
            aw->addComboBox("scColor", { "Gold", "Crimson", "Cyan", "Emerald", "Violet" }, "COLOR:");
            if (auto* cb = aw->getComboBoxComponent("scColor"))
                cb->setSelectedId(static_cast<int>(cur.color) + 1, juce::dontSendNotification);
            aw->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
            aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
            aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, sceneIdx](int res)
            {
                if (res == 1)
                {
                    auto& sc = workingPatch.scenes[static_cast<size_t>(sceneIdx)];
                    const auto nm = aw->getTextEditorContents("scName").trim();
                    if (nm.isNotEmpty()) sc.name = nm.substring(0, 14);
                    if (auto* cb = aw->getComboBoxComponent("scColor"))
                        sc.color = static_cast<CtrlColor>(std::clamp(cb->getSelectedId() - 1, 0, 4));
                    markPatchDirty();
                    refreshSceneBarVisuals();
                    pushPresetListToRemote();
                }
            }), true);
        }
        else if (id == 3)
        {
            presetManager->copySceneToClipboard(workingPatch.scenes[static_cast<size_t>(sceneIdx)]);
        }
        else if (id == 4 && presetManager->hasClipboardScene())
        {
            workingPatch.scenes[static_cast<size_t>(sceneIdx)] = presetManager->getClipboardScene();
            markPatchDirty();
            refreshSceneBarVisuals();
            if (sceneIdx == currentSceneIndex)
                selectSceneByIndex(sceneIdx);
            pushPresetListToRemote();
        }
    });
}

void MainComponent::markPatchDirty()
{
    if (!patchDirty)
    {
        patchDirty = true;
        updateDirtyAndPatchButtons();
    }
}

void MainComponent::updateDirtyAndPatchButtons()
{
    presetSaveButton.setButtonText(patchDirty ? "SAVE*" : "SAVE");
    presetSaveButton.setColour(juce::TextButton::buttonColourId,
                               patchDirty ? PixelPalette::bbGold : juce::Colour(0xFF14532D));
    presetSaveButton.setColour(juce::TextButton::textColourOffId,
                               patchDirty ? PixelPalette::textDarkInk : PixelPalette::textPrimary);

    presetRevertButton.setEnabled(patchDirty);
    presetRevertButton.setColour(juce::TextButton::buttonColourId,
                                 patchDirty ? juce::Colour(0xFF471E29) : juce::Colour(0xFF21273D));
    presetRevertButton.setColour(juce::TextButton::textColourOffId,
                                 patchDirty ? juce::Colour(0xFFFCA5A5) : PixelPalette::textMuted);
}

void MainComponent::saveCurrentPatchInPlace()
{
    const auto* existing = presetManager->getPatch(currentBankIndex, currentPresetIndex);
    if (existing == nullptr)
    {
        promptSavePreset();
        return;
    }

    const auto topo = audioEngine.getSignalChainGraph().getCurrentTopology();
    workingPatch.ensureDefaultScenesPopulated();
    const auto& curSc = workingPatch.scenes[static_cast<size_t>(currentSceneIndex)];
    workingPatch.scenes[static_cast<size_t>(currentSceneIndex)] =
        SceneSnapshot::captureFromState(rigState, curSc.name, curSc.color);

    const auto name = existing->name;
    presetManager->savePreset(name,
                              rigState,
                              audioEngine.getAssignManager(),
                              audioEngine.getAmpSection().getCurrentNamFile(),
                              audioEngine.getCabSection().getCurrentIrFile(),
                              audioEngine.getCabSection().getCurrentIrFileB(),
                              &topo,
                              audioEngine.getAmpSectionB().getCurrentNamFile(),
                              &workingPatch.scenes,
                              currentSceneIndex);
    patchDirty = false;
    refreshPresetList(name);
}

void MainComponent::revertCurrentPatch()
{
    if (currentPresetIndex >= 0 && currentPresetIndex < presetManager->getNumPresets())
        loadPresetByIndex(currentPresetIndex);
}

void MainComponent::openLibraryManagerDialog()
{
    LibraryManagerDialog::Callbacks cbs;
    cbs.onLoadPatch = [this](int bIdx, int pIdx)
    {
        presetManager->selectBank(bIdx);
        currentBankIndex = presetManager->getActiveBankIndex();
        refreshBankList();
        refreshPresetList();
        loadPresetByIndex(pIdx);
    };
    cbs.onSaveCurrentToBank = [this](int bIdx, const juce::String& name, const juce::File& overwriteFile)
    {
        const auto topo = audioEngine.getSignalChainGraph().getCurrentTopology();
        auto snap = PresetManager::captureFromState(name, rigState, audioEngine.getAssignManager(),
                                                    audioEngine.getAmpSection().getCurrentNamFile(),
                                                    audioEngine.getCabSection().getCurrentIrFile(),
                                                    audioEngine.getCabSection().getCurrentIrFileB(),
                                                    &topo,
                                                    audioEngine.getAmpSectionB().getCurrentNamFile());
        workingPatch.ensureDefaultScenesPopulated();
        snap.scenes = workingPatch.scenes;
        snap.activeSceneIndex = currentSceneIndex;
        const auto& curSc = snap.scenes[static_cast<size_t>(currentSceneIndex)];
        snap.scenes[static_cast<size_t>(currentSceneIndex)] =
            SceneSnapshot::captureFromState(rigState, curSc.name, curSc.color);

        presetManager->savePatchObject(bIdx, snap, overwriteFile);
        patchDirty = false;
        refreshBankList();
        refreshPresetList(name);
    };
    cbs.onLibraryChanged = [this]
    {
        refreshBankList();
        refreshPresetList();
    };
    LibraryManagerDialog::show(pixelAssets, *presetManager, currentBankIndex, currentPresetIndex, this, std::move(cbs));
}

void MainComponent::setAllInOneBoardVisible(bool show)
{
    juce::Component* boardControls[] = {
        &ch1Button, &ch2Button, &hpf80Button, &gateEnableButton,
        &inputGainSlider, &gateThreshSlider, &gateHoldSlider, &gateReleaseSlider,
        &inputGainLabel, &gateThreshLabel, &gateHoldLabel, &gateReleaseLabel,
        &gateGrMeter, &gateGrLabel,

        &compEnableButton, &compTypeBox, &compAutoRelButton,
        &compSustainSlider, &compAttackSlider, &compReleaseSlider, &compToneSlider, &compBlendSlider, &compLevelSlider,
        &compSustainLabel, &compAttackLabel, &compReleaseLabel, &compToneLabel, &compBlendLabel, &compLevelLabel, &compGrBar, &compGrLabel,

        &pogEnableButton, &pogSwellModeButton, &pogDrySlider, &pogSubSlider, &pogUp1Slider, &pogUp2Slider,
        &pogDryLabel, &pogSubLabel, &pogUp1Label, &pogUp2Label, &pogToneSlider, &pogAttackSlider, &pogToneLabel, &pogAttackLabel,

        &whammyEnableButton, &whammyModeBox, &whammyTreadleSlider, &whammyTreadleLabel, &whammySemitoneLabel,
        &whammyMixSlider, &whammyMixLabel, &whammyMidiLearnButton, &whammyMidiCcBadge, &whammyMidiClearButton,

        &wahEnableButton, &wahModeButton, &wahVoiceBox, &wahAuxButton, &wahSweepBar,
        &wahPosSlider, &wahSensSlider, &wahResSlider, &wahRangeSlider, &wahMixSlider,
        &wahPosLabel, &wahSensLabel, &wahResLabel, &wahRangeLabel, &wahMixLabel,

        &driveSwapButton, &ts8EnableButton, &ts8DriveSlider, &ts8ToneSlider, &ts8LevelSlider,
        &ts8DriveLabel, &ts8ToneLabel, &ts8LevelLabel,
        &bbEnableButton, &bbGainSlider, &bbVolSlider, &bbBassSlider, &bbTrebleSlider,
        &bbGainLabel, &bbVolLabel, &bbBassLabel, &bbTrebleLabel,

        &ampEnableButton, &ampFaceplateBtn, &ampBQuickBtn,
        &ampTabNam, &ampTabAc30, &ampTabFender, &ampTabMarshall, &ampTabFusion,
        &namFileBox, &namBrowseButton, &namRefreshButton, &namStatusLabel, &namSrBadgeLabel, &namEqButton, &namNormButton,
        &namInSlider, &namOutSlider, &namBassSlider, &namMidSlider, &namTrebleSlider,
        &namInLabel, &namOutLabel, &namBassLabel, &namMidLabel, &namTrebleLabel,
        &ampBrightButton, &ampFusionVoiceButton, &ampFusionPabButton,
        &ampGainSlider, &ampBassSlider, &ampMidSlider, &ampTrebleSlider, &ampCutPresSlider, &ampMasterSlider,
        &ampGainLabel, &ampBassLabel, &ampMidLabel, &ampTrebleLabel, &ampCutPresLabel, &ampMasterLabel,

        &cabBypassButton, &cabTabAButton, &cabTabBButton, &cabIrBox, &cabIrBBox,
        &cabBrowseButton, &cabBrowseBButton, &cabRefreshButton, &cabBuiltInButton, &cabClearBButton,
        &cabPhaseBButton, &cabSpreadButton, &cabStatusLabel,
        &cabLowCutSlider, &cabHighCutSlider, &cabLevelSlider, &cabBlendSlider, &cabAlignSlider,
        &cabLowCutLabel, &cabHighCutLabel, &cabLevelLabel, &cabBlendLabel, &cabAlignLabel,

        &modEnableButton, &modModeBox, &modSyncButton, &modSubdivBox,
        &modRateSlider, &modDepthSlider, &modToneSlider, &modMixSlider,
        &modRateLabel, &modDepthLabel, &modToneLabel, &modMixLabel,

        &delayEnableButton, &delayTrailsButton, &delayModeBox, &delaySubdivBox, &delaySubdivBBox,
        &delayDuckLabel, &delayDuckSlider, &delayDuckRelLabel, &delayDuckRelSlider, &delayDuckBar,
        &delayBpmSlider, &delayFdbkSlider, &delayMixSlider, &delayModSlider, &delayLoCutSlider, &delayHiCutSlider,
        &delayBpmLabel, &delayFdbkLabel, &delayMixLabel, &delayModLabel, &delayLoCutLabel, &delayHiCutLabel,

        &reverbEnableButton, &reverbTrailsButton, &reverbModeBox, &reverbFreezeButton, &reverbFreezeModeButton,
        &reverbDuckLabel, &reverbDuckSlider, &reverbDuckRelLabel, &reverbDuckRelSlider, &reverbDuckBar,
        &reverbPreSlider, &reverbDecaySlider, &reverbToneSlider, &reverbModSlider, &reverbShimSlider, &reverbMixSlider,
        &reverbPreLabel, &reverbDecayLabel, &reverbToneLabel, &reverbModLabel, &reverbShimLabel, &reverbMixLabel,

        &masterVolSlider, &masterVolLabel, &limiterStatusLabel, &sanitizerStatusLabel
    };

    for (auto* c : boardControls)
        if (c != nullptr)
            c->setVisible(show);

    if (show)
    {
        updateAmpModeVisibility();
        updateCabTabVisibility();
        updateWahModeVisibility();
        updateModSyncVisibility();
    }
}

void MainComponent::setViewMode(bool showChainEditor)
{
    if (chainEditorMode == showChainEditor)
        return;

    chainEditorMode = showChainEditor;
    viewAllInOneButton.setToggleState(!showChainEditor, juce::dontSendNotification);
    viewChainButton.setToggleState(showChainEditor, juce::dontSendNotification);

    setAllInOneBoardVisible(!showChainEditor);
    if (chainEditorView != nullptr)
    {
        chainEditorView->setVisible(showChainEditor);
        if (showChainEditor)
            chainEditorView->refreshFromGraph();
    }
    if (!showChainEditor)
        syncUiFromRigState();

    resized();
    repaint();
}

void MainComponent::openAmpFaceplatePopup(AmpSlotId slot)
{
    AmpFaceplateDialog::show(pixelAssets, audioEngine, rigState, slot, this, [this]
    {
        markPatchDirty();
        updateAmpBQuickButtonVisual();
        refreshNamFileList();
        syncUiFromRigState();
        if (chainEditorView != nullptr)
        {
            chainEditorView->refreshAssetLists();
            if (chainEditorView->isVisible())
                chainEditorView->syncInspectorValues();
        }
        saveLastSessionState();
    });
}

void MainComponent::handleAmpBQuickButton(bool removeIfActive)
{
    auto topo = audioEngine.getSignalChainGraph().getCurrentTopology();
    const bool hasAmpB = topo.contains(ChainNodeType::AmpB);

    if (hasAmpB && removeIfActive)
    {
        topo.removeNode(ChainNodeType::AmpB);
        topo.removeNode(ChainNodeType::CabB);
        rigState.ampBEnabled.store(false, std::memory_order_relaxed);
        audioEngine.getSignalChainGraph().publishTopology(topo);
        markPatchDirty();
        updateAmpBQuickButtonVisual();
        if (chainEditorView != nullptr)
            chainEditorView->refreshFromGraph();
        return;
    }

    if (!hasAmpB)
    {
        // Instantly activate true Dual Amp Stereo Parallel routing!
        const auto dual = ChainTopology::makeDualAmpStereo();
        rigState.ampBEnabled.store(true, std::memory_order_relaxed);
        rigState.cabBEnabled.store(true, std::memory_order_relaxed);
        audioEngine.getSignalChainGraph().publishTopology(dual);
        markPatchDirty();
        updateAmpBQuickButtonVisual();
        if (chainEditorView != nullptr)
            chainEditorView->refreshFromGraph();
    }

    openAmpFaceplatePopup(AmpSlotId::AmpB);
}

void MainComponent::updateAmpBQuickButtonVisual()
{
    const auto topo = audioEngine.getSignalChainGraph().getCurrentTopology();
    const bool hasB = topo.contains(ChainNodeType::AmpB);
    const bool onB  = hasB && rigState.ampBEnabled.load(std::memory_order_relaxed);

    static const char* kShort[5] = { "NAM", "AC30", "FEND", "MRSH", "FUSN" };
    const int modeB = std::clamp(rigState.ampBMode.load(std::memory_order_relaxed), 0, 4);

    if (onB)
    {
        ampBQuickBtn.setButtonText("B:" + juce::String(kShort[modeB]));
        ampBQuickBtn.setColour(juce::TextButton::buttonColourId, PixelPalette::bbGold);
        ampBQuickBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textDarkInk);
    }
    else if (hasB)
    {
        ampBQuickBtn.setButtonText("B:OFF");
        ampBQuickBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF3A2D1A));
        ampBQuickBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
    }
    else
    {
        ampBQuickBtn.setButtonText("+AMP B");
        ampBQuickBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF132920));
        ampBQuickBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::inputCyan);
    }
}

void MainComponent::syncUiFromRigState()
{
    // Input & Gate & Parallel Comp
    inputGainSlider.setValue(rigState.inputGainDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    hpf80Button.setToggleState(rigState.hpf80Enabled.load(std::memory_order_relaxed), juce::dontSendNotification);
    gateEnableButton.setToggleState(rigState.gateEnabled.load(std::memory_order_relaxed), juce::dontSendNotification);
    gateThreshSlider.setValue(rigState.gateThresholdDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    gateHoldSlider.setValue(rigState.gateHoldMs.load(std::memory_order_relaxed), juce::dontSendNotification);
    gateReleaseSlider.setValue(rigState.gateReleaseMs.load(std::memory_order_relaxed), juce::dontSendNotification);

    compEnableButton.setToggleState(rigState.compEnabled.load(std::memory_order_relaxed), juce::dontSendNotification);
    compTypeBox.setSelectedId(std::clamp(rigState.compType.load(std::memory_order_relaxed), 0, 3) + 1, juce::dontSendNotification);
    compAutoRelButton.setToggleState(rigState.compAutoRelease.load(std::memory_order_relaxed), juce::dontSendNotification);
    compSustainSlider.setValue(rigState.compSustain.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    compAttackSlider.setValue(rigState.compAttackMs.load(std::memory_order_relaxed), juce::dontSendNotification);
    compReleaseSlider.setValue(rigState.compReleaseMs.load(std::memory_order_relaxed), juce::dontSendNotification);
    compToneSlider.setValue(rigState.compToneDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    compBlendSlider.setValue(rigState.compBlend.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    compLevelSlider.setValue(rigState.compLevelDb.load(std::memory_order_relaxed), juce::dontSendNotification);

    // POG & Whammy
    pogEnableButton.setToggleState(rigState.pogEnabled.load(std::memory_order_relaxed), juce::dontSendNotification);
    pogSwellModeButton.setButtonText(rigState.pogSwellAll.load(std::memory_order_relaxed) ? "ALL" : "WET");
    pogDrySlider.setValue(rigState.pogDry.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    pogSubSlider.setValue(rigState.pogSubOct.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    pogUp1Slider.setValue(rigState.pogOctUp.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    pogUp2Slider.setValue(rigState.pogOct2Up.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    pogToneSlider.setValue(rigState.pogToneHz.load(std::memory_order_relaxed), juce::dontSendNotification);
    pogAttackSlider.setValue(rigState.pogAttackMs.load(std::memory_order_relaxed), juce::dontSendNotification);

    whammyEnableButton.setToggleState(rigState.whammyEnabled.load(std::memory_order_relaxed), juce::dontSendNotification);
    whammyModeBox.setSelectedId(rigState.whammyMode.load(std::memory_order_relaxed) + 1, juce::dontSendNotification);
    whammyTreadleSlider.setValue(rigState.whammyPosition.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    whammyMixSlider.setValue(rigState.whammyMix.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);

    // Wah / Auto-Wah
    wahEnableButton.setToggleState(rigState.wahEnabled.load(std::memory_order_relaxed), juce::dontSendNotification);
    wahVoiceBox.setSelectedId(rigState.wahVoice.load(std::memory_order_relaxed) + 1, juce::dontSendNotification);
    wahPosSlider.setValue(rigState.wahPosition.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    wahSensSlider.setValue(rigState.wahSensitivity.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    wahResSlider.setValue(rigState.wahResonance.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    wahRangeSlider.setValue(rigState.wahRange.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    wahMixSlider.setValue(rigState.wahMix.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    updateWahModeVisibility();

    // Drives
    const bool bbFirst = rigState.driveOrderBbFirst.load(std::memory_order_relaxed);
    driveSwapButton.setButtonText(bbFirst ? "SWAP: BB > TS8" : "SWAP: TS8 > BB");
    ts8EnableButton.setToggleState(rigState.ts8Enabled.load(std::memory_order_relaxed), juce::dontSendNotification);
    ts8DriveSlider.setValue(rigState.ts8Drive.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    ts8ToneSlider.setValue(rigState.ts8Tone.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    ts8LevelSlider.setValue(rigState.ts8Level.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);

    bbEnableButton.setToggleState(rigState.bbEnabled.load(std::memory_order_relaxed), juce::dontSendNotification);
    bbGainSlider.setValue(rigState.bbGain.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    bbVolSlider.setValue(rigState.bbVolume.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    bbBassSlider.setValue(rigState.bbBassDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    bbTrebleSlider.setValue(rigState.bbTrebleDb.load(std::memory_order_relaxed), juce::dontSendNotification);

    // Amp
    ampEnableButton.setToggleState(rigState.ampEnabled.load(std::memory_order_relaxed), juce::dontSendNotification);
    namInSlider.setValue(rigState.namInputDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    namOutSlider.setValue(rigState.namOutputDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    namEqButton.setToggleState(rigState.namEqEnabled.load(std::memory_order_relaxed), juce::dontSendNotification);
    namNormButton.setToggleState(rigState.namNormalize.load(std::memory_order_relaxed), juce::dontSendNotification);
    namBassSlider.setValue(rigState.namBass.load(std::memory_order_relaxed) * 24.0 - 12.0, juce::dontSendNotification);
    namMidSlider.setValue(rigState.namMid.load(std::memory_order_relaxed) * 24.0 - 12.0, juce::dontSendNotification);
    namTrebleSlider.setValue(rigState.namTreble.load(std::memory_order_relaxed) * 24.0 - 12.0, juce::dontSendNotification);

    ampGainSlider.setValue(rigState.ampGain.load(std::memory_order_relaxed) * 10.0, juce::dontSendNotification);
    ampBassSlider.setValue(rigState.ampBass.load(std::memory_order_relaxed) * 10.0, juce::dontSendNotification);
    ampMidSlider.setValue(rigState.ampMid.load(std::memory_order_relaxed) * 10.0, juce::dontSendNotification);
    ampTrebleSlider.setValue(rigState.ampTreble.load(std::memory_order_relaxed) * 10.0, juce::dontSendNotification);
    ampCutPresSlider.setValue(rigState.ampCutOrPresence.load(std::memory_order_relaxed) * 10.0, juce::dontSendNotification);
    ampBrightButton.setToggleState(rigState.ampBright.load(std::memory_order_relaxed), juce::dontSendNotification);
    ampFusionPabButton.setToggleState(rigState.ampFusionMidBoost.load(std::memory_order_relaxed), juce::dontSendNotification);
    ampMasterSlider.setValue(rigState.ampMaster.load(std::memory_order_relaxed) * 10.0, juce::dontSendNotification);
    updateAmpModeVisibility();

    // Dual Cab IR
    updateCabBypassButtonVisual();
    updateCabTabVisibility();
    cabLowCutSlider.setValue(rigState.cabLowCutHz.load(std::memory_order_relaxed), juce::dontSendNotification);
    cabHighCutSlider.setValue(rigState.cabHighCutHz.load(std::memory_order_relaxed), juce::dontSendNotification);
    cabLevelSlider.setValue(rigState.cabOutputDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    cabBlendSlider.setValue(rigState.cabIrBlend.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    cabAlignSlider.setValue(rigState.cabIrBAlignMs.load(std::memory_order_relaxed), juce::dontSendNotification);

    // Stereo Modulation
    modEnableButton.setToggleState(rigState.modEnabled.load(std::memory_order_relaxed), juce::dontSendNotification);
    modModeBox.setSelectedId(rigState.modMode.load(std::memory_order_relaxed) + 1, juce::dontSendNotification);
    modSubdivBox.setSelectedId(rigState.modSubdiv.load(std::memory_order_relaxed) + 1, juce::dontSendNotification);
    modRateSlider.setValue(rigState.modRateHz.load(std::memory_order_relaxed), juce::dontSendNotification);
    modDepthSlider.setValue(rigState.modDepth.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    modToneSlider.setValue(rigState.modTone.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    modMixSlider.setValue(rigState.modMix.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    updateModSyncVisibility();

    // Delay
    delayEnableButton.setToggleState(rigState.delayEnabled.load(std::memory_order_relaxed), juce::dontSendNotification);
    delayTrailsButton.setToggleState(rigState.delayTrails.load(std::memory_order_relaxed), juce::dontSendNotification);
    delayModeBox.setSelectedId(std::clamp(rigState.delayMode.load(std::memory_order_relaxed), 0, 7) + 1, juce::dontSendNotification);
    const int subdivId = std::clamp(rigState.delaySubdiv.load(std::memory_order_relaxed), 0, 16) + 1;
    delaySubdivBox.setSelectedId(subdivId, juce::dontSendNotification);
    const int subdivBId = std::clamp(rigState.delaySubdivB.load(std::memory_order_relaxed), 0, 16) + 1;
    delaySubdivBBox.setSelectedId(subdivBId, juce::dontSendNotification);
    updateDelayModeVisuals();
    setBpmValue(rigState.bpm.load(std::memory_order_relaxed));
    delayFdbkSlider.setValue(rigState.delayFeedback.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    delayMixSlider.setValue(rigState.delayMix.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    delayModSlider.setValue(rigState.delaySpread.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    delayLoCutSlider.setValue(rigState.delayLowCutHz.load(std::memory_order_relaxed), juce::dontSendNotification);
    delayHiCutSlider.setValue(rigState.delayHighCutHz.load(std::memory_order_relaxed), juce::dontSendNotification);
    delayDuckSlider.setValue(rigState.delayDucking.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    delayDuckRelSlider.setValue(rigState.delayDuckReleaseMs.load(std::memory_order_relaxed), juce::dontSendNotification);

    // Reverb
    reverbEnableButton.setToggleState(rigState.reverbEnabled.load(std::memory_order_relaxed), juce::dontSendNotification);
    reverbTrailsButton.setToggleState(rigState.reverbTrails.load(std::memory_order_relaxed), juce::dontSendNotification);
    reverbModeBox.setSelectedId(std::clamp(rigState.reverbMode.load(std::memory_order_relaxed), 0, 5) + 1, juce::dontSendNotification);
    reverbFreezeButton.setFrozenVisual(rigState.reverbFreeze.load(std::memory_order_relaxed));
    updateReverbModeVisuals();
    reverbPreSlider.setValue(rigState.reverbPreDelayMs.load(std::memory_order_relaxed), juce::dontSendNotification);
    reverbDecaySlider.setValue(rigState.reverbDecay.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    reverbToneSlider.setValue(rigState.reverbTone.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    reverbModSlider.setValue(rigState.reverbDrip.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    reverbShimSlider.setValue(rigState.reverbShimmer.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    reverbMixSlider.setValue(rigState.reverbMix.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    reverbDuckSlider.setValue(rigState.reverbDucking.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
    reverbDuckRelSlider.setValue(rigState.reverbDuckReleaseMs.load(std::memory_order_relaxed), juce::dontSendNotification);

    // Output & Stage HUD
    masterVolSlider.setValue(rigState.masterVolumeDb.load(std::memory_order_relaxed), juce::dontSendNotification);
    updateCapoAndStageHudVisuals();

    resized();
    repaint();
}

void MainComponent::promptSavePreset()
{
    auto* aw = new juce::AlertWindow("SAVE WORSHIP PRESET",
                                     "Enter a name for this preset (JSON in Presets/):",
                                     juce::MessageBoxIconType::NoIcon, this);
    const juce::String defaultName = (currentPresetIndex >= 0 && currentPresetIndex < presetManager->getNumPresets())
        ? presetManager->getPresets()[static_cast<size_t>(currentPresetIndex)].name
        : "06 - Custom Worship Tone";

    aw->addTextEditor("presetName", defaultName, "PRESET NAME:");
    aw->addButton("SAVE", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("CANCEL", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw](int result)
    {
        if (result == 1)
        {
            const auto name = aw->getTextEditorContents("presetName").trim();
            if (name.isNotEmpty())
            {
                const auto topo = audioEngine.getSignalChainGraph().getCurrentTopology();
                // Snapshot current rig into active scene before saving patch
                workingPatch.ensureDefaultScenesPopulated();
                const auto& curSc = workingPatch.scenes[static_cast<size_t>(currentSceneIndex)];
                workingPatch.scenes[static_cast<size_t>(currentSceneIndex)] =
                    SceneSnapshot::captureFromState(rigState, curSc.name, curSc.color);

                presetManager->savePreset(name,
                                          rigState,
                                          audioEngine.getAssignManager(),
                                          audioEngine.getAmpSection().getCurrentNamFile(),
                                          audioEngine.getCabSection().getCurrentIrFile(),
                                          audioEngine.getCabSection().getCurrentIrFileB(),
                                          &topo,
                                          audioEngine.getAmpSectionB().getCurrentNamFile(),
                                          &workingPatch.scenes,
                                          currentSceneIndex);
                patchDirty = false;
                refreshPresetList(name);
            }
        }
    }), true);
}

void MainComponent::deleteCurrentPreset()
{
    if (currentPresetIndex < 0 || currentPresetIndex >= presetManager->getNumPresets())
        return;

    presetManager->deletePreset(currentPresetIndex);
    refreshPresetList();
    if (presetManager->getNumPresets() > 0)
        loadPresetByIndex(std::clamp(currentPresetIndex, 0, presetManager->getNumPresets() - 1));
}

void MainComponent::toggleTuner()
{
    const bool next = !rigState.tunerEnabled.load(std::memory_order_relaxed);
    rigState.tunerEnabled.store(next, std::memory_order_relaxed);
    tunerButton.setToggleState(next, juce::dontSendNotification);
    tunerDisplay.setActive(next);
    if (!next)
        audioEngine.getTuner().reset();
    if (footswitchDock != nullptr)
        footswitchDock->repaint();
}

void MainComponent::toggleReverbFreeze()
{
    const bool next = !rigState.reverbFreeze.load(std::memory_order_relaxed);
    rigState.reverbFreeze.store(next, std::memory_order_relaxed);
    reverbFreezeButton.setFrozenVisual(next);
    notifyInternalPedalChanged(AssignSourceType::InternalFreeze, next);
    repaint(reverbCardBounds);
}

void MainComponent::setBpmValue(float newBpm)
{
    const float clamped = std::clamp(newBpm, 40.0f, 240.0f);
    rigState.bpm.store(clamped, std::memory_order_relaxed);
    delayBpmSlider.setValue(std::round(clamped), juce::dontSendNotification);
    bpmTopLabel.setText(juce::String(juce::roundToInt(clamped)) + " BPM", juce::dontSendNotification);
    if (footswitchDock != nullptr)
        footswitchDock->repaint();
}

void MainComponent::registerTapTempo()
{
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    beatAnchorMs = nowMs;

    if (tapCount > 0 && (nowMs - tapTimesMs[static_cast<size_t>(tapCount - 1)]) > 2500.0)
        tapCount = 0;

    if (tapCount < static_cast<int>(tapTimesMs.size()))
    {
        tapTimesMs[static_cast<size_t>(tapCount++)] = nowMs;
    }
    else
    {
        for (size_t i = 1; i < tapTimesMs.size(); ++i)
            tapTimesMs[i - 1] = tapTimesMs[i];
        tapTimesMs.back() = nowMs;
    }

    if (tapCount >= 2)
    {
        double sumIntervals = 0.0;
        for (int i = 1; i < tapCount; ++i)
            sumIntervals += (tapTimesMs[static_cast<size_t>(i)] - tapTimesMs[static_cast<size_t>(i - 1)]);

        const double avgMs = sumIntervals / static_cast<double>(tapCount - 1);
        if (avgMs >= 200.0 && avgMs <= 1650.0)
            setBpmValue(static_cast<float>(60000.0 / avgMs));
    }
}

bool MainComponent::keyPressed(const juce::KeyPress& key)
{
    if (dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()) != nullptr)
        return false;

    if (key == juce::KeyPress::escapeKey && audioEngine.getMidiController().isGlobalLearnMode())
    {
        toggleGlobalMidiLearn();
        return true;
    }

    if (key == juce::KeyPress::spaceKey)
    {
        registerTapTempo();
        return true;
    }

    const auto ch = juce::CharacterFunctions::toUpperCase(key.getTextCharacter());
    if (ch == 'V')
    {
        setViewMode(!chainEditorMode);
        return true;
    }
    if (ch == 'T')
    {
        toggleTuner();
        return true;
    }
    if (ch == 'F')
    {
        toggleReverbFreeze();
        return true;
    }
    if (ch == 'L') { audioEngine.getLooper().triggerRecPlayDub(); return true; }
    if (ch == 'K') { audioEngine.getLooper().triggerStop();       return true; }
    if (ch == 'P') { audioEngine.getTrackPlayer().togglePlayPause(); return true; }
    if (ch == 'M')
    {
        const bool next = !rigState.metroEnabled.load(std::memory_order_relaxed);
        rigState.metroEnabled.store(next, std::memory_order_relaxed);
        return true;
    }
    if (ch == 'Q') { triggerCtrlMacro(0); return true; }
    if (ch == 'W') { triggerCtrlMacro(1); return true; }
    if (ch == 'E') { triggerCtrlMacro(2); return true; }
    if (ch == 'R') { triggerCtrlMacro(3); return true; }
    // F1 - F8: 0 ms Gapless Scene Recall (Scenes 1..8)
    const int keyCode = key.getKeyCode();
    if (keyCode >= juce::KeyPress::F1Key && keyCode <= juce::KeyPress::F8Key)
    {
        selectSceneByIndex(keyCode - juce::KeyPress::F1Key);
        return true;
    }

    if (ch >= '1' && ch <= '8')
    {
        const int idx = static_cast<int>(ch - '1');
        if (idx < presetManager->getNumPresets())
            loadPresetByIndex(idx);
        return true;
    }
    return false;
}

void MainComponent::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    const auto posInSelf = event.getEventRelativeTo(this).getPosition();
    if (whammyCardBounds.contains(posInSelf))
    {
        const double nextVal = std::clamp(whammyTreadleSlider.getValue() + wheel.deltaY * 18.0, 0.0, 100.0);
        whammyTreadleSlider.setValue(nextVal, juce::sendNotificationSync);
        return;
    }
    if (wahCardBounds.contains(posInSelf) && rigState.wahMode.load(std::memory_order_relaxed) == static_cast<int>(WahMode::ManualWah))
    {
        const double nextVal = std::clamp(wahPosSlider.getValue() + wheel.deltaY * 18.0, 0.0, 100.0);
        wahPosSlider.setValue(nextVal, juce::sendNotificationSync);
        return;
    }
    Component::mouseWheelMove(event, wheel);
}

void MainComponent::configureRotary(juce::Slider& slider,
                                    juce::Label& label,
                                    const juce::String& name,
                                    double minVal,
                                    double maxVal,
                                    double defaultVal,
                                    const juce::String& suffix,
                                    int decimals,
                                    juce::Colour accentColour,
                                    std::function<void(float)> onChange)
{
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 18);
    slider.setRange(minVal, maxVal, decimals == 0 ? 1.0 : 0.1);
    slider.setValue(defaultVal, juce::dontSendNotification);
    slider.setDoubleClickReturnValue(true, defaultVal);
    slider.setTextValueSuffix(suffix);
    slider.setNumDecimalPlacesToDisplay(decimals);
    slider.setPopupDisplayEnabled(true, false, this);
    slider.setColour(juce::Slider::rotarySliderFillColourId, accentColour);
    slider.setColour(juce::Slider::thumbColourId, PixelPalette::textPrimary);
    slider.setColour(juce::Slider::textBoxTextColourId, PixelPalette::textPrimary);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.onValueChange = [this, &slider, onChange = std::move(onChange)]
    {
        onChange(static_cast<float>(slider.getValue()));
        markPatchDirty();
    };
    addAndMakeVisible(slider);

    label.setText(name, juce::dontSendNotification);
    label.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    label.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
    label.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(label);
}

void MainComponent::configureFader(juce::Slider& slider,
                                   juce::Label& label,
                                   const juce::String& name,
                                   double defaultVal,
                                   juce::Colour accentColour,
                                   std::function<void(float)> onChange)
{
    slider.setSliderStyle(juce::Slider::LinearVertical);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    slider.setRange(0.0, 100.0, 1.0);
    slider.setValue(defaultVal, juce::dontSendNotification);
    slider.setDoubleClickReturnValue(true, defaultVal);
    slider.setTextValueSuffix("%");
    slider.setPopupDisplayEnabled(true, false, this);
    slider.setColour(juce::Slider::trackColourId, accentColour);
    slider.setColour(juce::Slider::thumbColourId, PixelPalette::textPrimary);
    slider.onValueChange = [this, &slider, onChange = std::move(onChange)]
    {
        onChange(static_cast<float>(slider.getValue()));
        markPatchDirty();
    };
    addAndMakeVisible(slider);

    label.setText(name, juce::dontSendNotification);
    label.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    label.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
    label.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(label);
}

void MainComponent::selectNamInBox(const juce::File& file)
{
    for (int i = 0; i < namFolderFiles.size(); ++i)
    {
        if (AssetLibrary::isSameFile(namFolderFiles[i], file))
        {
            namFileBox.setSelectedId(i + 2, juce::dontSendNotification);
            return;
        }
    }
    if (file.existsAsFile())
        namFileBox.setText(AssetLibrary::getDisplayName(file, AssetType::Model), juce::dontSendNotification);
    else
        namFileBox.setSelectedId(1, juce::dontSendNotification);
}

void MainComponent::selectIrInBox(juce::ComboBox& box, const juce::File& file)
{
    for (int i = 0; i < irFolderFiles.size(); ++i)
    {
        if (AssetLibrary::isSameFile(irFolderFiles[i], file))
        {
            box.setSelectedId(i + 2, juce::dontSendNotification);
            return;
        }
    }
    if (file.existsAsFile())
        box.setText(AssetLibrary::getDisplayName(file, AssetType::IR), juce::dontSendNotification);
    else
        box.setSelectedId(1, juce::dontSendNotification);
}

void MainComponent::showAssetStatusToast(const juce::String& message, bool isWarning)
{
    if (message.isEmpty())
        return;
    hudStatusLabel.setText(message, juce::dontSendNotification);
    hudStatusLabel.setColour(juce::Label::textColourId,
                             isWarning ? PixelPalette::bbGold : PixelPalette::ts8Glow);
    midiStatusHoldTicks = 125; // hold banner for ~2.5 seconds at 50 Hz
}

void MainComponent::saveLastSessionState()
{
    if (restoringSession)
        return;

    LastSessionState s;
    s.valid           = true;
    s.bankIndex       = currentBankIndex;
    s.presetIndex     = currentPresetIndex;
    if (presetManager != nullptr)
    {
        const auto& banks = presetManager->getBanks();
        if (currentBankIndex >= 0 && currentBankIndex < static_cast<int>(banks.size()))
            s.bankName = banks[static_cast<size_t>(currentBankIndex)].name;
        if (const auto* patch = presetManager->getPatch(currentBankIndex, currentPresetIndex))
            s.presetName = patch->name;
    }

    s.ampMode         = rigState.ampMode.load(std::memory_order_relaxed);
    s.ampBMode        = rigState.ampBMode.load(std::memory_order_relaxed);

    const auto namA   = audioEngine.getAmpSection().getCurrentNamFile();
    const auto namB   = audioEngine.getAmpSectionB().getCurrentNamFile();
    if (namA.existsAsFile()) s.namAPath = AssetLibrary::toPortablePath(namA);
    if (namB.existsAsFile()) s.namBPath = AssetLibrary::toPortablePath(namB);

    s.cabUseCustomIr  = rigState.cabUseCustomIr.load(std::memory_order_relaxed);
    s.cabUseCustomIrB = rigState.cabUseCustomIrB.load(std::memory_order_relaxed);

    const auto irA    = audioEngine.getCabSection().getCurrentIrFile();
    const auto irB    = audioEngine.getCabSection().getCurrentIrFileB();
    if (s.cabUseCustomIr && irA.existsAsFile())  s.irAPath = AssetLibrary::toPortablePath(irA);
    if (s.cabUseCustomIrB && irB.existsAsFile()) s.irBPath = AssetLibrary::toPortablePath(irB);

    const auto trk    = audioEngine.getTrackPlayer().getCurrentTrackFile();
    if (trk.existsAsFile()) s.trackPath = AssetLibrary::toPortablePath(trk);

    AssetLibrary::saveLastSession(s);
}

void MainComponent::restoreLastSessionOnStartup()
{
    restoringSession = true;

    const auto session = AssetLibrary::loadLastSession();

    // 1. Restore last active bank & preset if available, else fall back to Bank 0 / Preset 0
    int targetBank   = 0;
    int targetPreset = 0;
    if (session.valid && presetManager != nullptr)
    {
        const auto& banks = presetManager->getBanks();
        if (session.bankName.isNotEmpty())
        {
            for (int i = 0; i < static_cast<int>(banks.size()); ++i)
            {
                if (banks[static_cast<size_t>(i)].name == session.bankName)
                {
                    targetBank = i;
                    break;
                }
            }
        }
        else if (session.bankIndex >= 0 && session.bankIndex < static_cast<int>(banks.size()))
        {
            targetBank = session.bankIndex;
        }

        presetManager->selectBank(targetBank);
        currentBankIndex = presetManager->getActiveBankIndex();
        refreshBankList();
        refreshPresetList();

        const auto& patches = presetManager->getPresets();
        if (session.presetName.isNotEmpty())
        {
            for (int i = 0; i < static_cast<int>(patches.size()); ++i)
            {
                if (patches[static_cast<size_t>(i)].name == session.presetName)
                {
                    targetPreset = i;
                    break;
                }
            }
        }
        else if (session.presetIndex >= 0 && session.presetIndex < static_cast<int>(patches.size()))
        {
            targetPreset = session.presetIndex;
        }
    }

    if (presetManager->getNumPresets() > 0)
        loadPresetByIndex(std::clamp(targetPreset, 0, presetManager->getNumPresets() - 1));
    else
    {
        updateAmpModeVisibility();
        updateDelayModeVisuals();
        updateReverbModeVisuals();
    }

    // 2. Overlay any unsaved session-imported NAM / IR / Track selections from last_session.json
    if (session.valid)
    {
        juce::String missingMsg;

        if (session.ampMode >= 0 && session.ampMode <= 4)
            rigState.ampMode.store(session.ampMode, std::memory_order_relaxed);
        if (session.ampBMode >= 0 && session.ampBMode <= 4)
            rigState.ampBMode.store(session.ampBMode, std::memory_order_relaxed);

        if (session.namAPath.isNotEmpty())
        {
            const auto res = AssetLibrary::resolveAssetPath(session.namAPath, AssetType::Model, true);
            if (res.exists)
            {
                audioEngine.getAmpSection().loadNamFileAsync(res.file);
                refreshNamFileList();
                selectNamInBox(res.file);
            }
            else
            {
                namFileBox.setText(res.missingLabel, juce::dontSendNotification);
                if (missingMsg.isEmpty()) missingMsg = res.missingLabel;
            }
        }

        if (session.namBPath.isNotEmpty())
        {
            const auto resB = AssetLibrary::resolveAssetPath(session.namBPath, AssetType::Model, true);
            if (resB.exists)
                audioEngine.getAmpSectionB().loadNamFileAsync(resB.file);
            else if (missingMsg.isEmpty())
                missingMsg = resB.missingLabel;
        }

        if (session.cabUseCustomIr && session.irAPath.isNotEmpty())
        {
            const auto res = AssetLibrary::resolveAssetPath(session.irAPath, AssetType::IR, true);
            if (res.exists)
            {
                rigState.cabUseCustomIr.store(true, std::memory_order_relaxed);
                audioEngine.getCabSection().loadIrFile(res.file);
                refreshIrFileList();
                selectIrInBox(cabIrBox, res.file);
            }
            else
            {
                rigState.cabUseCustomIr.store(false, std::memory_order_relaxed);
                audioEngine.getCabSection().selectBuiltInCab();
                cabIrBox.setText(res.missingLabel, juce::dontSendNotification);
                if (missingMsg.isEmpty()) missingMsg = res.missingLabel;
            }
        }
        else if (!session.cabUseCustomIr && session.irAPath.isEmpty())
        {
            rigState.cabUseCustomIr.store(false, std::memory_order_relaxed);
            audioEngine.getCabSection().selectBuiltInCab();
            cabIrBox.setSelectedId(1, juce::dontSendNotification);
        }

        if (session.cabUseCustomIrB && session.irBPath.isNotEmpty())
        {
            const auto resB = AssetLibrary::resolveAssetPath(session.irBPath, AssetType::IR, true);
            if (resB.exists)
            {
                rigState.cabUseCustomIrB.store(true, std::memory_order_relaxed);
                audioEngine.getCabSection().loadIrFileB(resB.file);
                refreshIrFileList();
                selectIrInBox(cabIrBBox, resB.file);
            }
            else
            {
                rigState.cabUseCustomIrB.store(false, std::memory_order_relaxed);
                audioEngine.getCabSection().clearIrB();
                cabIrBBox.setText(resB.missingLabel, juce::dontSendNotification);
                if (missingMsg.isEmpty()) missingMsg = resB.missingLabel;
            }
        }
        else if (!session.cabUseCustomIrB && session.irBPath.isEmpty())
        {
            rigState.cabUseCustomIrB.store(false, std::memory_order_relaxed);
            audioEngine.getCabSection().clearIrB();
            cabIrBBox.setSelectedId(1, juce::dontSendNotification);
        }

        if (session.trackPath.isNotEmpty())
        {
            const auto resT = AssetLibrary::resolveAssetPath(session.trackPath, AssetType::Track, true);
            if (resT.exists)
                audioEngine.getTrackPlayer().loadTrackFileAsync(resT.file);
            else if (missingMsg.isEmpty())
                missingMsg = resT.missingLabel;
        }

        syncUiFromRigState();
        if (chainEditorView != nullptr)
        {
            chainEditorView->refreshFromGraph();
            chainEditorView->refreshAssetLists();
        }
        if (missingMsg.isNotEmpty())
            showAssetStatusToast(missingMsg, true);
    }

    restoringSession = false;
    saveLastSessionState();
}

void MainComponent::refreshNamFileList()
{
    namFolderFiles = AssetLibrary::scanLibraryFolder(AssetType::Model);

    namFileBox.clear(juce::dontSendNotification);
    namFileBox.addItem("-- NONE (MODELS/) --", 1);
    const auto curFile = audioEngine.getAmpSection().getCurrentNamFile();
    int selId = 1;
    for (int i = 0; i < namFolderFiles.size(); ++i)
    {
        namFileBox.addItem(AssetLibrary::getDisplayName(namFolderFiles[i], AssetType::Model), i + 2);
        if (curFile.existsAsFile() && AssetLibrary::isSameFile(namFolderFiles[i], curFile))
            selId = i + 2;
    }
    namFileBox.setSelectedId(selId, juce::dontSendNotification);
}

void MainComponent::refreshIrFileList()
{
    irFolderFiles = AssetLibrary::scanLibraryFolder(AssetType::IR);

    cabIrBox.clear(juce::dontSendNotification);
    cabIrBox.addItem("2X12 ALNICO BLUE", 1);
    cabIrBBox.clear(juce::dontSendNotification);
    cabIrBBox.addItem("-- EMPTY (SLOT B) --", 1);

    const auto curIrA = audioEngine.getCabSection().getCurrentIrFile();
    const auto curIrB = audioEngine.getCabSection().getCurrentIrFileB();
    const bool hasA   = audioEngine.getCabSection().hasCustomIrLoaded();
    const bool hasB   = audioEngine.getCabSection().hasCustomIrBLoaded();
    int selA = 1;
    int selB = 1;

    for (int i = 0; i < irFolderFiles.size(); ++i)
    {
        const auto name = AssetLibrary::getDisplayName(irFolderFiles[i], AssetType::IR);
        cabIrBox.addItem(name, i + 2);
        cabIrBBox.addItem(name, i + 2);
        if (hasA && curIrA.existsAsFile() && AssetLibrary::isSameFile(irFolderFiles[i], curIrA))
            selA = i + 2;
        if (hasB && curIrB.existsAsFile() && AssetLibrary::isSameFile(irFolderFiles[i], curIrB))
            selB = i + 2;
    }
    cabIrBox.setSelectedId(selA, juce::dontSendNotification);
    cabIrBBox.setSelectedId(selB, juce::dontSendNotification);
}

void MainComponent::updateCabTabVisibility()
{
    if (chainEditorMode)
        return;

    cabTabAButton.setColour(juce::TextButton::buttonColourId,
                            !cabViewingSlotB ? PixelPalette::cabCopper.darker(0.15f) : juce::Colour(0xFF11231C));
    cabTabAButton.setColour(juce::TextButton::textColourOffId,
                            !cabViewingSlotB ? juce::Colours::white : PixelPalette::textMuted);

    cabTabBButton.setColour(juce::TextButton::buttonColourId,
                            cabViewingSlotB ? PixelPalette::bbGold.darker(0.15f) : juce::Colour(0xFF11231C));
    cabTabBButton.setColour(juce::TextButton::textColourOffId,
                            cabViewingSlotB ? PixelPalette::outlineDark : PixelPalette::textMuted);

    cabIrBox.setVisible(!cabViewingSlotB);
    cabBrowseButton.setVisible(!cabViewingSlotB);
    cabBuiltInButton.setVisible(!cabViewingSlotB);

    cabIrBBox.setVisible(cabViewingSlotB);
    cabBrowseBButton.setVisible(cabViewingSlotB);
    cabClearBButton.setVisible(cabViewingSlotB);

    const bool invB = rigState.cabIrBPhaseInvert.load(std::memory_order_relaxed);
    cabPhaseBButton.setButtonText(invB ? "INV ON" : "INV B");
    cabPhaseBButton.setColour(juce::TextButton::buttonColourId,
                              invB ? PixelPalette::whammyRed : juce::Colour(0xFF12261F));
    cabPhaseBButton.setColour(juce::TextButton::textColourOffId,
                              invB ? juce::Colours::white : PixelPalette::textMuted);

    const bool spread = rigState.cabStereoSpread.load(std::memory_order_relaxed);
    cabSpreadButton.setButtonText(spread ? "STEREO" : "MONO");
    cabSpreadButton.setColour(juce::TextButton::buttonColourId,
                              spread ? PixelPalette::delayTeal.darker(0.15f) : juce::Colour(0xFF12261F));
    cabSpreadButton.setColour(juce::TextButton::textColourOffId,
                              spread ? juce::Colours::white : PixelPalette::cabSilver);
}

void MainComponent::updateWahModeVisibility()
{
    if (chainEditorMode)
        return;

    const bool isManual = (rigState.wahMode.load(std::memory_order_relaxed) == static_cast<int>(WahMode::ManualWah));
    wahModeButton.setButtonText(isManual ? "MAN" : "AUTO");
    wahModeButton.setColour(juce::TextButton::buttonColourId,
                            isManual ? PixelPalette::wahLime.darker(0.25f) : PixelPalette::wahMagenta.darker(0.25f));
    wahModeButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);

    wahPosSlider.setVisible(isManual);
    wahPosLabel.setVisible(isManual);
    wahSensSlider.setVisible(!isManual);
    wahSensLabel.setVisible(!isManual);

    if (isManual)
    {
        const bool ae = rigState.wahAutoEngage.load(std::memory_order_relaxed);
        wahAuxButton.setButtonText(ae ? "A-ENG" : "STD");
        wahAuxButton.setColour(juce::TextButton::buttonColourId, ae ? PixelPalette::wahLime : juce::Colour(0xFF12261F));
        wahAuxButton.setColour(juce::TextButton::textColourOffId, ae ? PixelPalette::textDarkInk : PixelPalette::textSecondary);
        wahAuxButton.setTooltip("Auto-Engage (Fractal/Helix style): moving EXP >5% auto-engages Wah; heel <4% for 400ms auto-bypasses");
    }
    else
    {
        const bool down = rigState.wahDirectionDown.load(std::memory_order_relaxed);
        wahAuxButton.setButtonText(down ? "DOWN" : "UP");
        wahAuxButton.setColour(juce::TextButton::buttonColourId, down ? PixelPalette::pogViolet : juce::Colour(0xFF12261F));
        wahAuxButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
        wahAuxButton.setTooltip("Auto-Wah Sweep Direction: UP (classic funk quack) or DOWN (synth/vocal sweep)");
    }
}

void MainComponent::updateModSyncVisibility()
{
    if (chainEditorMode)
        return;

    const bool isMicroPitch = (rigState.modMode.load(std::memory_order_relaxed) == static_cast<int>(ModMode::MicroPitch));
    const bool synced = !isMicroPitch && rigState.modSync.load(std::memory_order_relaxed);

    if (isMicroPitch)
    {
        modSyncButton.setButtonText("H3000");
        modSyncButton.setEnabled(false);
        modSyncButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF1F2D4A));
        modSyncButton.setColour(juce::TextButton::textColourOffId, PixelPalette::modCyan);

        modRateSlider.setVisible(true);
        modSubdivBox.setVisible(false);
        modRateLabel.setText("SPREAD", juce::dontSendNotification);
        modDepthLabel.setText("DETUNE", juce::dontSendNotification);
        modRateSlider.setTooltip("MicroPitch Stereo Micro-Delay Spread (4 ms .. 25 ms asymmetric L/R offset)");
        modDepthSlider.setTooltip("MicroPitch Detune Amount (±2 cents .. ±25 cents; sweet spot ~30% = ±9 cents)");
    }
    else
    {
        modSyncButton.setEnabled(true);
        modSyncButton.setButtonText(synced ? "SYNC" : "FREE");
        modSyncButton.setColour(juce::TextButton::buttonColourId,
                                synced ? PixelPalette::modMagenta.darker(0.15f) : juce::Colour(0xFF12261F));
        modSyncButton.setColour(juce::TextButton::textColourOffId,
                                synced ? juce::Colours::white : PixelPalette::modCyan);

        modRateSlider.setVisible(!synced);
        modSubdivBox.setVisible(synced);
        modRateLabel.setText(synced ? "SUBDIV" : "RATE", juce::dontSendNotification);
        modDepthLabel.setText("DEPTH", juce::dontSendNotification);
        modRateSlider.setTooltip("Modulation LFO Rate (0.15 Hz .. 8.0 Hz)");
        modDepthSlider.setTooltip("Modulation Depth (0% .. 100%)");
    }
}

void MainComponent::updateCapoAndStageHudVisuals()
{
    const int semi = std::clamp(rigState.transposeSemitones.load(std::memory_order_relaxed), -12, 12);
    setButtonIfChanged(capoBadgeButton,
                       semi == 0 ? "CAPO 0" : ("CAPO " + juce::String(semi > 0 ? "+" : "") + juce::String(semi)),
                       semi == 0 ? PixelPalette::panelWell : juce::Colour(0xFF3F2E14),
                       semi == 0 ? PixelPalette::textMuted : PixelPalette::textGold);
    const auto capoTip = "Virtual Capo: " + TransposeSection::formatSemitoneBadge(semi)
                       + " — click to reset to 0 st (zero latency)";
    if (capoBadgeButton.getTooltip() != capoTip)
        capoBadgeButton.setTooltip(capoTip);

    const bool padOn = rigState.padEnabled.load(std::memory_order_relaxed);
    const int  pKey  = std::clamp(rigState.padKey.load(std::memory_order_relaxed), 0, 11);
    setButtonIfChanged(padHudButton,
                       padOn ? ("PAD: " + juce::String(WorshipPadSynth::getKeyName(pKey))) : "PAD: OFF",
                       padOn ? PixelPalette::padGold : juce::Colour(0xFF232544),
                       padOn ? PixelPalette::outlineDark : PixelPalette::padGold);

    const int  prof   = std::clamp(rigState.globalEqProfile.load(std::memory_order_relaxed), 0, 1);
    const bool eqByp  = rigState.globalEqBypass.load(std::memory_order_relaxed);
    setButtonIfChanged(outProfileButton,
                       prof == 0 ? "PHONES" : "PA/FOH",
                       prof == 0 ? juce::Colour(0xFF0C4A6E) : juce::Colour(0xFF78350F),
                       prof == 0 ? PixelPalette::inputCyan : PixelPalette::textGold);

    setButtonIfChanged(globalEqButton,
                       "EQ",
                       eqByp ? juce::Colour(0xFF25283B) : juce::Colour(0xFF142A22),
                       eqByp ? PixelPalette::textMuted : PixelPalette::textGold);
}

void MainComponent::stepTranspose(int delta)
{
    const int cur  = rigState.transposeSemitones.load(std::memory_order_relaxed);
    const int next = std::clamp(cur + delta, -12, 12);
    rigState.transposeSemitones.store(next, std::memory_order_relaxed);
    updateCapoAndStageHudVisuals();
}

void MainComponent::resetTranspose()
{
    rigState.transposeSemitones.store(0, std::memory_order_relaxed);
    updateCapoAndStageHudVisuals();
}

void MainComponent::toggleGlobalEqProfile()
{
    auto& eq = audioEngine.getGlobalOutputEq();
    eq.syncActiveProfileFromState(rigState);
    const int next = (rigState.globalEqProfile.load(std::memory_order_relaxed) == 0) ? 1 : 0;
    eq.selectProfile(next, rigState);
    eq.saveToDisk(rigState);
    updateCapoAndStageHudVisuals();
}

void MainComponent::cycleTextSizeMode()
{
    const int next = (pixelAssets.getTextSizeMode() + 1) % 3;
    applyTextSizeMode(next, true);
}

void MainComponent::applyTextSizeMode(int mode, bool saveToDisk)
{
    const int clamped = std::clamp(mode, 0, 2);
    rigState.textSizeMode.store(clamped, std::memory_order_relaxed);
    pixelAssets.setTextSizeMode(clamped);

    textSizeButton.setButtonText(PixelArtAssets::getTextSizeBadge(clamped));
    textSizeButton.setColour(juce::TextButton::buttonColourId,
                             clamped == 0 ? juce::Colour(0xFF142A22)
                                          : (clamped == 1 ? juce::Colour(0xFF14532D) : PixelPalette::bbGold));
    textSizeButton.setColour(juce::TextButton::textColourOffId,
                             clamped == 2 ? PixelPalette::textDarkInk : PixelPalette::textGold);

    if (saveToDisk)
        audioEngine.getGlobalOutputEq().saveToDisk(rigState);

    sendLookAndFeelChange();
    resized();
    repaint();
}

void MainComponent::openWorshipPadDialog()
{
    WorshipPadDialog::show(pixelAssets, rigState, this, [this] { updateCapoAndStageHudVisuals(); });
}

void MainComponent::openGlobalEqDialog()
{
    GlobalEqDialog::show(pixelAssets, audioEngine.getGlobalOutputEq(), rigState, this,
                         [this] { updateCapoAndStageHudVisuals(); });
}

void MainComponent::openSystemTelemetryDialog()
{
    pollProcessMemoryUsageMb();
    SystemTelemetryDialog::show(pixelAssets, audioEngine, rigState, this, [this]
    {
        animFrameCounter = 0; // force immediate HUD badge refresh on next tick
    });
}

void MainComponent::pollProcessMemoryUsageMb()
{
#if JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS pmc {};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
    {
        const float mb = static_cast<float>(static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0));
        rigState.processRamMb.store(mb, std::memory_order_relaxed);
    }
#endif
}

void MainComponent::toggleStudioDeckWindow()
{
    if (studioDeckWindow != nullptr && studioDeckWindow->isVisible())
    {
        studioDeckWindow->setVisible(false);
        return;
    }

    if (studioDeckWindow == nullptr)
    {
        class StudioFloatingWindow final : public juce::DocumentWindow
        {
        public:
            StudioFloatingWindow(const juce::String& title, std::function<void()> onClose)
                : DocumentWindow(title, PixelPalette::bgCanvas, DocumentWindow::closeButton | DocumentWindow::minimiseButton),
                  onCloseCb(std::move(onClose))
            {
                setUsingNativeTitleBar(true);
            }
            void closeButtonPressed() override
            {
                setVisible(false);
                if (onCloseCb) onCloseCb();
            }
        private:
            std::function<void()> onCloseCb;
        };

        studioDeckWindow = std::make_unique<StudioFloatingWindow>("LanternRig - Studio & Practice Suite (Looper / Track / Click)", nullptr);
        auto* content = new StudioSuiteDialog(pixelAssets, audioEngine, rigState, [this]
        {
            pushTrackMetaToRemote();
            saveLastSessionState();
        });
        content->setLookAndFeel(&pixelLnf);
        studioDeckWindow->setContentOwned(content, true);
        studioDeckWindow->setResizable(true, true);
        studioDeckWindow->centreAroundComponent(this, content->getWidth(), content->getHeight());
    }

    studioDeckWindow->setVisible(true);
    studioDeckWindow->toFront(true);
}

void MainComponent::pushTrackMetaToRemote()
{
    if (webRemote == nullptr)
        return;

    const auto files = AssetLibrary::scanLibraryFolder(AssetType::Track);
    std::vector<juce::String> names;
    names.reserve(static_cast<size_t>(files.size()));
    for (const auto& f : files)
        names.push_back(AssetLibrary::getDisplayName(f, AssetType::Track));

    webRemote->updateTrackMetadata(names, audioEngine.getTrackPlayer().getTrackName());
}

void MainComponent::updateStudioMiniPills()
{
    const auto ls = static_cast<LooperState>(rigState.looperState.load(std::memory_order_relaxed));
    const bool blink = ((animFrameCounter / 6) % 2 == 0);
    if (ls == LooperState::Recording)
        setButtonIfChanged(loopMiniPill, "REC", blink ? PixelPalette::whammyRed : juce::Colour(0xFF7F1D1D), PixelPalette::textPrimary);
    else if (ls == LooperState::Waiting)
        setButtonIfChanged(loopMiniPill, "WAIT", PixelPalette::bbGold, PixelPalette::textDarkInk);
    else if (ls == LooperState::Playing)
        setButtonIfChanged(loopMiniPill, "LOOP", PixelPalette::ts8Emerald, PixelPalette::textDarkInk);
    else if (ls == LooperState::Overdub)
        setButtonIfChanged(loopMiniPill, "DUB", PixelPalette::bbGold, PixelPalette::textDarkInk);
    else
        setButtonIfChanged(loopMiniPill, ls == LooperState::Stopped ? "STOP" : "LOOP", PixelPalette::panelWell, PixelPalette::textMuted);

    const bool trkPlay = rigState.trackPlaying.load(std::memory_order_relaxed);
    const bool trkLoad = rigState.trackLoaded.load(std::memory_order_relaxed);
    setButtonIfChanged(trackMiniPill,
                       trkPlay ? "TRK >" : "TRACK",
                       trkPlay ? PixelPalette::bbGold : PixelPalette::panelWell,
                       trkPlay ? PixelPalette::textDarkInk : (trkLoad ? PixelPalette::textSecondary : PixelPalette::textMuted));

    const bool mOn = rigState.metroEnabled.load(std::memory_order_relaxed);
    const float mPulse = rigState.metroBeatPulse.load(std::memory_order_relaxed);
    const int mBeat = rigState.metroCurrentBeat.load(std::memory_order_relaxed);
    setButtonIfChanged(metroMiniPill,
                       mOn ? ("CLK " + juce::String(mBeat + 1)) : "CLICK",
                       mOn ? (mPulse > 0.35f ? (mBeat == 0 ? PixelPalette::textGold : PixelPalette::inputCyan) : PixelPalette::delayTeal.darker(0.25f))
                           : PixelPalette::panelWell,
                       (mOn && mPulse > 0.35f) ? PixelPalette::textDarkInk : (mOn ? PixelPalette::textPrimary : PixelPalette::textMuted));
}

void MainComponent::browseIrFileB()
{
    activeFileChooser = std::make_unique<juce::FileChooser>(
        "Select Cabinet Impulse Response Slot B (.wav)", lastIrDir, "*.wav");
    const auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    activeFileChooser->launchAsync(chooserFlags, [this](const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (!file.existsAsFile())
            return;

        lastIrDir = file.getParentDirectory();
        const auto imported = AssetLibrary::importAssetToLibrary(file, AssetType::IR);
        if (!imported.success || !imported.managedFile.existsAsFile())
        {
            showAssetStatusToast(imported.statusMessage, true);
            return;
        }

        audioEngine.getCabSection().loadIrFileB(imported.managedFile);
        rigState.cabUseCustomIrB.store(true, std::memory_order_relaxed);
        refreshIrFileList();
        selectIrInBox(cabIrBBox, imported.managedFile);
        if (chainEditorView != nullptr)
            chainEditorView->refreshAssetLists();
        cabViewingSlotB = true;
        updateCabTabVisibility();
        saveLastSessionState();
        showAssetStatusToast(imported.statusMessage, false);
    });
}

void MainComponent::selectAmpMode(int modeIdx)
{
    rigState.ampMode.store(std::clamp(modeIdx, 0, 4), std::memory_order_relaxed);
    updateAmpModeVisibility();
}

void MainComponent::updateCabBypassButtonVisual()
{
    const bool on = rigState.cabEnabled.load(std::memory_order_relaxed);
    cabBypassButton.setToggleState(on, juce::dontSendNotification);
    cabBypassButton.setButtonText(on ? "CAB ON" : "BYPASS");
    cabBypassButton.setColour(juce::TextButton::buttonColourId,   juce::Colour(0xFF3A1D26));
    cabBypassButton.setColour(juce::TextButton::buttonOnColourId, PixelPalette::cabCopper.darker(0.20f));
    cabBypassButton.setColour(juce::TextButton::textColourOffId,  juce::Colour(0xFFFCA5A5));
    cabBypassButton.setColour(juce::TextButton::textColourOnId,   juce::Colours::white);
}

void MainComponent::browseNamFile()
{
    activeFileChooser = std::make_unique<juce::FileChooser>(
        "Select Neural Amp Modeler (.nam) Capture", lastNamDir, "*.nam");
    const auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    activeFileChooser->launchAsync(chooserFlags, [this](const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (!file.existsAsFile())
            return;

        lastNamDir = file.getParentDirectory();
        const auto imported = AssetLibrary::importAssetToLibrary(file, AssetType::Model);
        if (!imported.success || !imported.managedFile.existsAsFile())
        {
            showAssetStatusToast(imported.statusMessage, true);
            return;
        }

        audioEngine.getAmpSection().loadNamFileAsync(imported.managedFile);
        selectAmpMode(0);
        refreshNamFileList();
        selectNamInBox(imported.managedFile);
        if (chainEditorView != nullptr)
            chainEditorView->refreshAssetLists();
        saveLastSessionState();
        showAssetStatusToast(imported.statusMessage, false);
    });
}

void MainComponent::browseIrFile()
{
    activeFileChooser = std::make_unique<juce::FileChooser>(
        "Select Cabinet Impulse Response (.wav)", lastIrDir, "*.wav");
    const auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    activeFileChooser->launchAsync(chooserFlags, [this](const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (!file.existsAsFile())
            return;

        lastIrDir = file.getParentDirectory();
        const auto imported = AssetLibrary::importAssetToLibrary(file, AssetType::IR);
        if (!imported.success || !imported.managedFile.existsAsFile())
        {
            showAssetStatusToast(imported.statusMessage, true);
            return;
        }

        audioEngine.getCabSection().loadIrFile(imported.managedFile);
        rigState.cabUseCustomIr.store(true, std::memory_order_relaxed);
        refreshIrFileList();
        selectIrInBox(cabIrBox, imported.managedFile);
        if (chainEditorView != nullptr)
            chainEditorView->refreshAssetLists();
        saveLastSessionState();
        showAssetStatusToast(imported.statusMessage, false);
    });
}

void MainComponent::updateAmpModeVisibility()
{
    if (chainEditorMode)
        return;

    const int modeInt = std::clamp(rigState.ampMode.load(std::memory_order_relaxed), 0, 4);
    const auto mode   = static_cast<AmpMode>(modeInt);
    const bool isNam  = (mode == AmpMode::NAM);

    ampTabNam.setToggleState(modeInt == 0, juce::dontSendNotification);
    ampTabAc30.setToggleState(modeInt == 1, juce::dontSendNotification);
    ampTabFender.setToggleState(modeInt == 2, juce::dontSendNotification);
    ampTabMarshall.setToggleState(modeInt == 3, juce::dontSendNotification);
    ampTabFusion.setToggleState(modeInt == 4, juce::dontSendNotification);

    namFileBox.setVisible(isNam);
    namBrowseButton.setVisible(isNam);
    namRefreshButton.setVisible(isNam);
    namStatusLabel.setVisible(isNam);
    namSrBadgeLabel.setVisible(isNam);
    namEqButton.setVisible(isNam);
    namNormButton.setVisible(isNam);
    namInSlider.setVisible(isNam);
    namInLabel.setVisible(isNam);
    namOutSlider.setVisible(isNam);
    namOutLabel.setVisible(isNam);
    namBassSlider.setVisible(isNam);
    namBassLabel.setVisible(isNam);
    namMidSlider.setVisible(isNam);
    namMidLabel.setVisible(isNam);
    namTrebleSlider.setVisible(isNam);
    namTrebleLabel.setVisible(isNam);

    ampGainSlider.setVisible(!isNam);
    ampGainLabel.setVisible(!isNam);
    ampBassSlider.setVisible(!isNam);
    ampBassLabel.setVisible(!isNam);
    ampMidSlider.setVisible(!isNam);
    ampMidLabel.setVisible(!isNam);
    ampTrebleSlider.setVisible(!isNam);
    ampTrebleLabel.setVisible(!isNam);
    ampCutPresSlider.setVisible(!isNam);
    ampCutPresLabel.setVisible(!isNam);
    ampMasterSlider.setVisible(!isNam);
    ampMasterLabel.setVisible(!isNam);

    const bool isFusion = (mode == AmpMode::Fusion);
    ampBrightButton.setVisible(mode == AmpMode::Fender);
    ampFusionVoiceButton.setVisible(isFusion);
    ampFusionPabButton.setVisible(isFusion);
    if (isFusion)
    {
        const bool rock = rigState.ampFusionRock.load(std::memory_order_relaxed);
        ampFusionVoiceButton.setButtonText(rock ? "ROCK" : "JAZZ");
        ampFusionVoiceButton.setColour(juce::TextButton::buttonColourId,
                                       rock ? PixelPalette::fusionRoyal : juce::Colour(0xFF14532D));
        ampFusionVoiceButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
    }

    ampMidSlider.setEnabled(mode != AmpMode::AC30);
    ampMidSlider.setAlpha(mode == AmpMode::AC30 ? 0.35f : 1.0f);

    if (mode == AmpMode::AC30)
        ampCutPresLabel.setText("CUT", juce::dontSendNotification);
    else if (mode == AmpMode::Fender)
        ampCutPresLabel.setText("AIR", juce::dontSendNotification);
    else if (mode == AmpMode::Marshall || mode == AmpMode::Fusion)
        ampCutPresLabel.setText("PRES", juce::dontSendNotification);
}

void MainComponent::updateDelayModeVisuals()
{
    const auto mode = static_cast<DelayMode>(std::clamp(rigState.delayMode.load(std::memory_order_relaxed), 0, 7));
    const bool usesB = (mode == DelayMode::DualStereo || mode == DelayMode::PingPong || mode == DelayMode::MultiHead);
    delaySubdivBox.setEnabled(true);
    delaySubdivBox.setAlpha(1.0f);
    delaySubdivBox.setTooltip("Delay Line A Subdivision (Left / Primary — 17 rhythmic figures)");
    delaySubdivBBox.setEnabled(usesB);
    delaySubdivBBox.setAlpha(usesB ? 1.0f : 0.38f);
    delaySubdivBBox.setTooltip("Delay Line B Subdivision (Right / Secondary — active in Dual Stereo, Ping-Pong & Multi-Head)");
}

void MainComponent::updateReverbModeVisuals()
{
    const int mode       = rigState.reverbMode.load(std::memory_order_relaxed);
    const bool isShimmer = (mode == static_cast<int>(ReverbMode::Shimmer));
    const bool isSpring  = (mode == static_cast<int>(ReverbMode::Spring));
    reverbShimSlider.setAlpha(isShimmer ? 1.0f : 0.36f);
    reverbShimLabel.setColour(juce::Label::textColourId,
                              isShimmer ? PixelPalette::reverbStar : PixelPalette::textMuted.withAlpha(0.55f));
    reverbModSlider.setAlpha(isSpring ? 1.0f : 0.36f);
    reverbModLabel.setColour(juce::Label::textColourId,
                             isSpring ? PixelPalette::reverbStar : PixelPalette::textMuted.withAlpha(0.55f));
}

void MainComponent::timerCallback()
{
    ++animFrameCounter;

    // 1. Poll lock-free MIDI Controller Manager & Multi-Action Gesture Timers at 50 Hz (20 ms)
    auto& midiMgr = audioEngine.getMidiController();
    midiMgr.tickGestureTimers(rigState);

    int pendingBank = -1, pendingPatch = -1;
    if (midiMgr.consumePendingBankAndPatch(pendingBank, pendingPatch))
    {
        if (pendingBank >= 0 && pendingBank < presetManager->getNumBanks() && pendingBank != currentBankIndex)
        {
            presetManager->selectBank(pendingBank);
            currentBankIndex = presetManager->getActiveBankIndex();
            refreshPresetList();
        }
        if (pendingPatch >= 0 && pendingPatch < presetManager->getNumPresets())
            loadPresetByIndex(pendingPatch);
    }

    const int bankStep = midiMgr.consumePendingBankStep();
    if (bankStep != 0)
        stepBank(bankStep);

    const int presetStep = midiMgr.consumePendingPresetStep();
    if (presetStep != 0)
        stepPreset(presetStep);

    const int sceneRecall = midiMgr.consumePendingSceneRecall();
    if (sceneRecall >= 0)
        selectSceneByIndex(sceneRecall);

    const int sceneStep = midiMgr.consumePendingSceneStep();
    if (sceneStep != 0)
        stepScene(sceneStep);

    const int tapHits = midiMgr.consumePendingTapTempo();
    for (int t = 0; t < tapHits; ++t)
        registerTapTempo();

    if (midiMgr.consumePendingTunerToggle())
        toggleTuner();

    if (midiMgr.consumePendingGlobalEqProfileToggle())
        toggleGlobalEqProfile();

    const uint32_t studioMask = midiMgr.consumePendingStudioCmdMask();
    if (studioMask != 0u)
    {
        if (studioMask & (1u << 0)) audioEngine.getLooper().triggerRecPlayDub();
        if (studioMask & (1u << 1)) audioEngine.getLooper().triggerStop();
        if (studioMask & (1u << 2)) audioEngine.getLooper().triggerUndoRedo();
        if (studioMask & (1u << 3)) audioEngine.getLooper().triggerClear();
        if (studioMask & (1u << 4)) audioEngine.getTrackPlayer().togglePlayPause();
        if (studioMask & (1u << 5)) audioEngine.getTrackPlayer().stopAndRewind();
    }

    // Poll lock-free CTRL 1..4 MIDI Toggle & Switch triggers
    const uint32_t ctrlTogMask = midiMgr.consumePendingCtrlToggleMask();
    for (int i = 0; i < AssignManager::kNumCtrlMacros; ++i)
        if ((ctrlTogMask & (1u << i)) != 0u)
            triggerCtrlMacro(i);

    const uint32_t ctrlSwMask = midiMgr.consumePendingCtrlSwitchMask();
    for (int i = 0; i < AssignManager::kNumCtrlMacros; ++i)
        if ((ctrlSwMask & (1u << i)) != 0u)
            setCtrlMacroState(i, (ctrlSwMask & (1u << (i + 4))) != 0u);

    // Poll lock-free Internal Pedal Triggers fired via MIDI CC
    const uint32_t intMask = midiMgr.consumePendingInternalTrigMask();
    if (intMask != 0u)
    {
        if (intMask & (1u << 0)) notifyInternalPedalChanged(AssignSourceType::InternalTs8,    rigState.ts8Enabled.load(std::memory_order_relaxed));
        if (intMask & (1u << 1)) notifyInternalPedalChanged(AssignSourceType::InternalBb,     rigState.bbEnabled.load(std::memory_order_relaxed));
        if (intMask & (1u << 2)) notifyInternalPedalChanged(AssignSourceType::InternalPog,    rigState.pogEnabled.load(std::memory_order_relaxed));
        if (intMask & (1u << 3)) notifyInternalPedalChanged(AssignSourceType::InternalWhammy, rigState.whammyEnabled.load(std::memory_order_relaxed));
        if (intMask & (1u << 4)) notifyInternalPedalChanged(AssignSourceType::InternalFreeze, rigState.reverbFreeze.load(std::memory_order_relaxed));
        if (intMask & (1u << 5)) notifyInternalPedalChanged(AssignSourceType::InternalComp,   rigState.compEnabled.load(std::memory_order_relaxed));
        if (intMask & (1u << 6)) notifyInternalPedalChanged(AssignSourceType::InternalMod,    rigState.modEnabled.load(std::memory_order_relaxed));
        if (intMask & (1u << 7)) notifyInternalPedalChanged(AssignSourceType::InternalWah,    rigState.wahEnabled.load(std::memory_order_relaxed));
    }

    if (midiMgr.consumeMappingDirtyToSave())
    {
        midiMgr.saveToDisk();
        rigState.whammyMidiCc.store(midiMgr.getCcForTarget(MidiTarget::WhammyTreadle), std::memory_order_relaxed);
        const int cc = midiMgr.getLastLearnedCc();
        const auto tgt = midiMgr.getLastLearnedTarget();
        hudStatusLabel.setText("BOUND CC " + juce::String(cc) + " -> "
                               + MidiControllerManager::getTargetDisplayName(tgt).toUpperCase(),
                               juce::dontSendNotification);
        hudStatusLabel.setColour(juce::Label::textColourId, PixelPalette::ts8Glow);
        midiStatusHoldTicks = 75; // hold banner for ~3 seconds
    }

    if (midiMgr.consumeUiSyncDirty())
        syncUiFromRigState();

    if (midiStatusHoldTicks > 0)
    {
        if (--midiStatusHoldTicks == 0 && !midiMgr.isGlobalLearnMode())
        {
            setLabelIfChanged(hudStatusLabel, "[Space] Tap  [T] Tuner  [F] Freeze  [Q-R] CTRL  [1-7] Presets");
            setLabelColourIfChanged(hudStatusLabel, juce::Label::textColourId, PixelPalette::textMuted);
        }
    }

    // Keep all UI visuals, housekeeping, meters & animations strictly at 25 Hz (every 2nd tick)
    if ((animFrameCounter & 1) != 0)
        return;

    audioEngine.performPeriodicHousekeeping();

    // 1 Hz Windows Working Set RAM polling (strictly off RT thread, ~0.02 ms cost)
    if ((animFrameCounter % 50) == 2)
        pollProcessMemoryUsageMb();

    // Minimized Window Power Saver: keep audio, MIDI, housekeeping & Phone Remote 100% live,
    // but skip ALL meters, tuner analysis, label churn & pixel animations when minimized/hidden!
    if (!isShowing())
        return;

    const bool slowTick4Hz = ((animFrameCounter % 12) == 0);

    // Update Solo Boost HUD badge & CTRL sparkle animations (dirty-flag guarded!)
    {
        const float sbDb = rigState.soloBoostDb.load(std::memory_order_relaxed);
        const bool boosted = (sbDb > 0.1f);
        setButtonIfChanged(soloBoostBadge,
                           boosted ? ("SOLO +" + juce::String(sbDb, 1) + " DB") : "SOLO 0.0 DB",
                           boosted ? PixelPalette::bbGold : PixelPalette::panelWell,
                           boosted ? PixelPalette::outlineDark : PixelPalette::textMuted);

        for (auto& cb : ctrlButtons)
            if (cb != nullptr)
                cb->setAnimTick(animFrameCounter);
    }

    // Pulse MIDI Learn overlay cleanly when active
    if (midiLearnOverlay != nullptr && midiLearnOverlay->isVisible())
    {
        learnPulsePhase += 0.14f;
        midiLearnOverlay->setPulsePhase(learnPulsePhase);
    }

    // 2. BPM-synced Neon Beat Crystal (Unified Bottom Dock TAP pulse)
    {
        const double bpm = static_cast<double>(std::clamp(rigState.bpm.load(std::memory_order_relaxed), 40.0f, 240.0f));
        const double periodMs = 60000.0 / bpm;
        const double elapsed  = std::max(0.0, juce::Time::getMillisecondCounterHiRes() - beatAnchorMs);
        const double phase    = std::fmod(elapsed, periodMs) / periodMs;
        const bool pulseLit   = (phase < 0.22);
        if (footswitchDock != nullptr)
            footswitchDock->setBeatPulse(pulseLit);
    }

    // 3. Battle-Gauge Chromatic Tuner (Unified Bottom Dock inline tuner — off RT thread!)
    if (rigState.tunerEnabled.load(std::memory_order_relaxed))
    {
        const auto tRes = audioEngine.getTuner().analyseOnUiThread(rigState.tunerRefA4Hz.load(std::memory_order_relaxed));
        if (footswitchDock != nullptr)
            footswitchDock->setTunerResult(tRes);
    }

    // Highlight MIDI/+ button when Global MIDI Learn is armed
    if (slowTick4Hz)
    {
        const bool learnArmed = audioEngine.getMidiController().isGlobalLearnMode();
        setButtonIfChanged(stageMenuButton,
                           learnArmed ? "MIDI LEARN!" : "MIDI / +",
                           learnArmed ? PixelPalette::bbGold : juce::Colour(0xFF142A22),
                           learnArmed ? PixelPalette::outlineDark : PixelPalette::textGold);
        if (footswitchDock != nullptr && footswitchDock->isShowingCtrlDeck())
            footswitchDock->repaint();
    }

    // 4. Whammy & Wah live MIDI / sweep telemetry
    if (rigState.whammyUiDirty.exchange(false, std::memory_order_relaxed))
    {
        const double pct = static_cast<double>(rigState.whammyPosition.load(std::memory_order_relaxed)) * 100.0;
        whammyTreadleSlider.setValue(pct, juce::dontSendNotification);
    }
    if (rigState.wahUiDirty.exchange(false, std::memory_order_relaxed))
    {
        const double pct = static_cast<double>(rigState.wahPosition.load(std::memory_order_relaxed)) * 100.0;
        wahPosSlider.setValue(pct, juce::dontSendNotification);
    }
    const bool wahLiveActive = rigState.wahAutoEngagedLive.load(std::memory_order_relaxed);
    wahSweepBar.setSweep(rigState.wahSweepNorm.load(std::memory_order_relaxed), wahLiveActive);

    const bool learningWh = (midiMgr.getArmedTarget() == MidiTarget::WhammyTreadle);
    const int  ccNum      = midiMgr.getCcForTarget(MidiTarget::WhammyTreadle);
    setButtonIfChanged(whammyMidiLearnButton,
                       learningWh ? "WAIT" : "LEARN",
                       learningWh ? PixelPalette::whammyRed : juce::Colour(0xFF381A24),
                       PixelPalette::textPrimary);
    setLabelIfChanged(whammyMidiCcBadge, learningWh ? "MOVE CC" : (ccNum >= 0 ? ("CC " + juce::String(ccNum)) : "NONE"));
    setLabelColourIfChanged(whammyMidiCcBadge, juce::Label::textColourId,
                            learningWh ? PixelPalette::textGold : (ccNum >= 0 ? PixelPalette::ts8Glow : PixelPalette::textMuted));

    const float st = rigState.whammySemitones.load(std::memory_order_relaxed);
    setLabelIfChanged(whammySemitoneLabel, (st >= -0.05f ? "+" : "") + juce::String(st, 1) + " ST");

    // 5. Phone Remote, Driver, NAM & Cab status labels (throttled to ~4 Hz + dirty-flag guarded!)
    if (slowTick4Hz)
    {
        if (webRemote != nullptr)
        {
            const bool up = webRemote->isRunning();
            setButtonIfChanged(phoneRemoteButton,
                               up ? ("PHONE :" + juce::String(webRemote->getBoundPort())) : "PHONE OFF",
                               up ? juce::Colour(0xFF14532D) : juce::Colour(0xFF282E45),
                               up ? PixelPalette::ts8Glow : PixelPalette::textMuted);
        }

        // CALL MODE HUD pill (animated pixel broadcast dot when LIVE!)
        {
            const bool callOn   = rigState.callModeEnabled.load(std::memory_order_relaxed);
            const bool callLive = rigState.callStreamActive.load(std::memory_order_relaxed);
            const bool callMute = rigState.callSendMuted.load(std::memory_order_relaxed);
            const bool blinkOn  = ((juce::Time::getMillisecondCounter() / 500u) % 2u) == 0u;
            if (callLive)
            {
                const juce::String dot = blinkOn ? juce::String::fromUTF8("\xE2\x97\x8F ") : juce::String("  ");
                setButtonIfChanged(callModeButton,
                                   callMute ? "CALL MUTE" : (dot + "CALL LIVE"),
                                   callMute ? juce::Colour(0xFF7F1D1D)
                                            : (blinkOn ? juce::Colour(0xFF0E7490) : juce::Colour(0xFF0F766E)),
                                   callMute ? PixelPalette::textGold : PixelPalette::textPrimary);
            }
            else if (callOn)
            {
                setButtonIfChanged(callModeButton,
                                   "CALL NO VB",
                                   juce::Colour(0xFF78350F),
                                   PixelPalette::textGold);
            }
            else
            {
                setButtonIfChanged(callModeButton,
                                   "CALL",
                                   juce::Colour(0xFF152D24),
                                   PixelPalette::textPrimary);
            }
        }

        setLabelIfChanged(driverBadgeLabel, audioEngine.getActiveDriverSummary());
        setLabelIfChanged(namStatusLabel, audioEngine.getAmpSection().getNamStatusText());

        const bool   namLoaded   = rigState.namModelLoaded.load(std::memory_order_relaxed);
        const double namExpSr    = rigState.namExpectedRate.load(std::memory_order_relaxed);
        const bool   namMismatch = rigState.namRateMismatch.load(std::memory_order_relaxed);
        if (!namLoaded)
        {
            setLabelIfChanged(namSrBadgeLabel, "NO NAM");
            setLabelColourIfChanged(namSrBadgeLabel, juce::Label::backgroundColourId, PixelPalette::panelWell);
            setLabelColourIfChanged(namSrBadgeLabel, juce::Label::textColourId, PixelPalette::textMuted);
        }
        else if (namMismatch)
        {
            const double hostKhz = rigState.sampleRate.load(std::memory_order_relaxed) / 1000.0;
            setLabelIfChanged(namSrBadgeLabel, juce::String(namExpSr / 1000.0, 1) + "K>" + juce::String(hostKhz, 0) + "K");
            setLabelColourIfChanged(namSrBadgeLabel, juce::Label::backgroundColourId, juce::Colour(0xFF78350F));
            setLabelColourIfChanged(namSrBadgeLabel, juce::Label::textColourId, PixelPalette::textGold);
        }
        else
        {
            setLabelIfChanged(namSrBadgeLabel, juce::String(namExpSr / 1000.0, 1) + "K OK");
            setLabelColourIfChanged(namSrBadgeLabel, juce::Label::backgroundColourId, juce::Colour(0xFF064E3B));
            setLabelColourIfChanged(namSrBadgeLabel, juce::Label::textColourId, PixelPalette::ts8Glow);
        }

        setLabelIfChanged(cabStatusLabel, rigState.cabEnabled.load(std::memory_order_relaxed)
                                              ? audioEngine.getCabSection().getIrStatusText()
                                              : "BYPASSED (FULL RIG NAM)");
    }

    // 7. Meters & Safety Telemetry (dirty-flag guarded!)
    const float inPk = rigState.inputPeakLinear.load(std::memory_order_relaxed);
    const float inRm = rigState.inputRmsLinear.load(std::memory_order_relaxed);
    inputMeter.setLevels(inPk, inRm);

    const bool clipped = rigState.inputClipped.load(std::memory_order_relaxed);
    const bool flashOn = clipped && ((animFrameCounter / 4) % 2 == 0);
    setButtonIfChanged(clipLedButton, "CLIP!",
                       flashOn ? PixelPalette::whammyRed : (clipped ? juce::Colour(0xFF7F1D1D) : juce::Colour(0xFF231926)),
                       clipped ? PixelPalette::textGold : juce::Colour(0xFF7A5660));

    const float outPkL = rigState.outputPeakL.load(std::memory_order_relaxed);
    const float outPkR = rigState.outputPeakR.load(std::memory_order_relaxed);
    outputMeter.setLevels(outPkL, rigState.outputRmsL.load(std::memory_order_relaxed),
                          outPkR, rigState.outputRmsR.load(std::memory_order_relaxed));

    const bool limActive = rigState.limiterActive.load(std::memory_order_relaxed);
    const float limGrDb  = rigState.limiterGrDb.load(std::memory_order_relaxed);
    setLabelColourIfChanged(limiterLedLabel, juce::Label::backgroundColourId,
                            limActive ? PixelPalette::bbGold : PixelPalette::panelWell);
    setLabelColourIfChanged(limiterLedLabel, juce::Label::textColourId,
                            limActive ? PixelPalette::outlineDark : PixelPalette::textMuted);

    setLabelIfChanged(limiterStatusLabel, limActive ? ("LIM " + juce::String(limGrDb, 1) + "DB") : "LIM -1.0DB");
    setLabelColourIfChanged(limiterStatusLabel, juce::Label::textColourId,
                            limActive ? PixelPalette::textGold : PixelPalette::ts8Glow);

    const float gateGr = rigState.gateReductionDb.load(std::memory_order_relaxed);
    gateGrMeter.setReductionDb(gateGr);
    setLabelIfChanged(gateGrLabel, "GATE GR: " + juce::String(gateGr, 1) + " DB");

    const float compGr = rigState.compReductionDb.load(std::memory_order_relaxed);
    compGrBar.setReductionDb(compGr);
    setLabelIfChanged(compGrLabel, "COMP GR: " + juce::String(compGr, 1) + " DB");

    delayDuckBar.setReductionDb(rigState.delayDuckGrDb.load(std::memory_order_relaxed));
    reverbDuckBar.setReductionDb(rigState.reverbDuckGrDb.load(std::memory_order_relaxed));

    // Refresh Stage HUD badges (Capo, Worship Pad, PHONES/PA, Studio Mini Pills)
    updateStudioMiniPills();
    if (slowTick4Hz)
        updateCapoAndStageHudVisuals();
    if ((animFrameCounter % 50) == 0)
        pushTrackMetaToRemote();

    if (slowTick4Hz)
    {
        const auto faults = rigState.nanFaultCount.load(std::memory_order_relaxed);
        setLabelIfChanged(sanitizerStatusLabel, faults == 0 ? "NAN: OK" : ("NAN: " + juce::String(faults)));

        const float cpuPct  = rigState.cpuLoadPercent.load(std::memory_order_relaxed);
        const bool  isBal   = (rigState.audioQualityMode.load(std::memory_order_relaxed) == static_cast<int>(AudioQualityMode::Balanced));
        const bool  ovLoad  = rigState.dspOverloadActive.load(std::memory_order_relaxed)
                           || rigState.autoProtectTripped.load(std::memory_order_relaxed);
        if (ovLoad)
        {
            const bool blink = ((animFrameCounter / 6) % 2 == 0);
            setButtonIfChanged(cpuTelemetryButton, "OVERLOAD!",
                               blink ? PixelPalette::whammyRed : juce::Colour(0xFF7F1D1D),
                               PixelPalette::textGold);
        }
        else
        {
            const auto fg = (cpuPct < 40.0f) ? PixelPalette::ts8Glow
                          : (cpuPct < 70.0f ? PixelPalette::textGold : PixelPalette::whammyRed);
            const auto bg = (cpuPct >= 70.0f) ? juce::Colour(0xFF3E1822) : PixelPalette::panelWell;
            const auto tag = (isBal ? "2x " : "CPU ") + juce::String(cpuPct, 1) + "%";
            setButtonIfChanged(cpuTelemetryButton, tag, bg, fg);
        }

        const float drvLat = rigState.driverLatencyMs.load(std::memory_order_relaxed);
        const float dspLat = rigState.dspLatencyMs.load(std::memory_order_relaxed);
        const float totLat = rigState.latencyMs.load(std::memory_order_relaxed);
        setLabelIfChanged(latencyLabel, "LAT " + juce::String(totLat, 1) + "MS");
        const auto latCol = (totLat < 15.0f) ? PixelPalette::ts8Glow
                          : (totLat < 35.0f ? PixelPalette::textGold : PixelPalette::whammyRed);
        setLabelColourIfChanged(latencyLabel, juce::Label::textColourId, latCol);
        juce::String dspSources;
        if (audioEngine.getTransposeSection().isCurrentlyActive())
            dspSources += "Capo +" + juce::String(audioEngine.getTransposeSection().getLatencyMs(), 1) + " ms";
        if (audioEngine.getPitchSection().isWhammyShiftingNow())
        {
            if (dspSources.isNotEmpty()) dspSources += " | ";
            dspSources += "Whammy +" + juce::String(audioEngine.getPitchSection().getWhammyLatencyMs(), 1) + " ms";
        }
        if (dspSources.isEmpty())
            dspSources = "0.0 ms (Zero-Latency Path)";

        const auto latTip = "Total Rig Latency: " + juce::String(totLat, 1) + " ms\n"
                          + "Driver Round-Trip: " + juce::String(drvLat, 1) + " ms (" + audioEngine.getActiveDriverSummary() + ")\n"
                          + "DSP Added Latency: " + juce::String(dspLat, 1) + " ms — " + dspSources;
        if (latencyLabel.getTooltip() != latTip)
            latencyLabel.setTooltip(latTip);
    }

    // 8. Targeted Low-CPU Pixel Animations (ONLY repaint dirty card headers or active Faceplate!)
    if (chainEditorMode)
    {
        if (chainEditorView != nullptr)
            chainEditorView->updateLiveTelemetry(animFrameCounter);
        return;
    }

    const bool ampOn = rigState.ampEnabled.load(std::memory_order_relaxed);
    const float audioActivity = std::max(inPk, std::max(outPkL, outPkR));
    int nextTubeFrame = 0;
    if (ampOn)
    {
        if (audioActivity > 0.35f)      nextTubeFrame = 3;
        else if (audioActivity > 0.12f) nextTubeFrame = 2;
        else                            nextTubeFrame = ((animFrameCounter / 12) % 2 == 0) ? 1 : 2;
    }
    if (nextTubeFrame != lastTubeFrame)
    {
        lastTubeFrame = nextTubeFrame;
        repaint(ampCardBounds.withHeight(44));
    }

    const int nextCabFrame = (rigState.cabEnabled.load(std::memory_order_relaxed)
                              && audioActivity > 0.04f && ((animFrameCounter / 4) % 2 == 1)) ? 1 : 0;
    if (nextCabFrame != lastCabFrame)
    {
        lastCabFrame = nextCabFrame;
        repaint(cabCardBounds.withHeight(44));
    }

    // Animated twinkling stars in Reverb header ONLY when Freeze / Pad is active
    if (rigState.reverbFreeze.load(std::memory_order_relaxed) && (animFrameCounter % 4 == 0))
        repaint(reverbCardBounds.withHeight(44));
}

void MainComponent::drawCardFrame(juce::Graphics& g,
                                  juce::Rectangle<int> area,
                                  const juce::String& title,
                                  juce::Colour accent,
                                  bool engaged,
                                  const juce::Image* emblemSprite) const
{
    const auto fillCol = engaged ? PixelPalette::panelBody : PixelPalette::panelBodyOff;
    const auto topHi   = engaged ? accent.interpolatedWith(PixelPalette::bevelLight, 0.55f) : PixelPalette::bevelLight.darker(0.35f);

    // Crisp 2px chamfered pixel armor frame (ZERO rounded blur!)
    PixelArtAssets::drawPixelFrame(g, area, fillCol, PixelPalette::outlineDark, topHi, PixelPalette::bevelShadow, true);

    // 2x2 Bayer checkerboard dithered header accent bar
    auto headerBar = juce::Rectangle<int>(snap2(area.getX()) + 4, snap2(area.getY()) + 4,
                                          std::max(8, snap2(area.getWidth()) - 8), 34);
    const auto ditherLeft  = engaged ? accent.darker(0.45f) : accent.darker(0.78f);
    const auto ditherRight = engaged ? juce::Colour(0xFF0C1A15) : juce::Colour(0xFF08120E);
    PixelArtAssets::drawBayerDitherBar(g, headerBar, ditherLeft, ditherRight, 2);

    // Crisp pixel underline below header bar
    g.setColour(engaged ? accent : accent.withAlpha(0.28f));
    g.fillRect(headerBar.getX(), headerBar.getBottom(), headerBar.getWidth(), 2);

    int titleX = headerBar.getX() + 6;
    if (emblemSprite != nullptr && emblemSprite->isValid())
    {
        // Exact 2x integer nearest-neighbor blit (16x16 -> 32x32 razor-sharp pixel art!)
        PixelArtAssets::drawPixelBlit(g, *emblemSprite, headerBar.getX() + 2, headerBar.getY() + 1, 2);
        titleX += emblemSprite->getWidth() * 2 + 5;
    }

    // Crisp 1px drop-shadow HD-2D header title (16.5 pt Bold, Title Case, zero clipping!)
    g.setFont(pixelAssets.makeFont(16.5f, true));
    auto titleRect = juce::Rectangle<int>(titleX, headerBar.getY(),
                                          std::max(24, headerBar.getRight() - titleX - 4), headerBar.getHeight());
    g.setColour(PixelPalette::textShadow);
    g.drawFittedText(title, titleRect.translated(1, 1), juce::Justification::centredLeft, 1, 0.72f);
    g.setColour(engaged ? PixelPalette::textPrimary : PixelPalette::textSecondary);
    g.drawFittedText(title, titleRect, juce::Justification::centredLeft, 1, 0.72f);
}

void MainComponent::drawFlowArrow(juce::Graphics& g, int x1, int y, int x2) const
{
    const int sy = snap2(y);
    const int ax = snap2((x1 + x2) / 2);
    g.setColour(PixelPalette::emeraldMint.withAlpha(0.85f));
    g.fillRect(snap2(x1), sy - 1, std::max(2, snap2(x2 - x1) - 4), 2);
    g.fillRect(ax,     sy - 3, 2, 6);
    g.fillRect(ax + 2, sy - 1, 2, 2);
}

void MainComponent::paint(juce::Graphics& g)
{
    // 1. Tiled Midnight Watchtower Starfield + Circuit-Grid Canvas (cached offscreen Image, exact 2x blit!)
    const auto& tile = pixelAssets.getCanvasTile();
    const int tileW  = tile.getWidth() * 2;
    const int tileH  = tile.getHeight() * 2;
    for (int ty = 0; ty < getHeight(); ty += tileH)
        for (int tx = 0; tx < getWidth(); tx += tileW)
            PixelArtAssets::drawPixelBlit(g, tile, tx, ty, 2);

    // 2. Clean 2-Bar Oa Command Header + Slim Stage Utility Strip (ZERO visual clutter!)
    g.setColour(PixelPalette::bgHudBar);
    g.fillRect(topBarBounds);
    g.setColour(PixelPalette::bgSubBar);
    g.fillRect(subBarBounds);

    g.setColour(PixelPalette::outlineDark);
    g.fillRect(0, topBarBounds.getBottom() - 2, getWidth(), 2);
    g.fillRect(0, subBarBounds.getBottom() - 2, getWidth(), 2);
    g.setColour(PixelPalette::emeraldWill.withAlpha(0.35f));
    g.fillRect(0, topBarBounds.getBottom() - 1, getWidth(), 1);
    g.fillRect(0, subBarBounds.getBottom() - 1, getWidth(), 1);

    // Embedded High-Bit Emerald Lantern Guitar Shield Emblem (40x40 razor-sharp nearest-neighbor blit!)
    {
        const auto& emblem = pixelAssets.getWorshipEmblem();
        if (emblem.isValid())
        {
            g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
            g.drawImage(emblem, 8, 7, 40, 40, 0, 0, emblem.getWidth(), emblem.getHeight(), false);
        }
    }

    // Miniature 16x16 Assign Matrix pixel icon right beside the ASSIGN button
    PixelArtAssets::drawPixelBlit(g, pixelAssets.getAssignMatrixIcon(),
                                  assignMatrixButton.getX() - 20,
                                  subBarBounds.getCentreY() - 8, 1);

    // In CHAIN EDITOR mode, the child ChainEditorView owns the full board canvas!
    if (chainEditorMode)
        return;

    // 3. Pedalboard Heroic Pixel Art Cards (HD-2D Title Case Headers)
    drawCardFrame(g, inputCardBounds,  "Input / Gate",  PixelPalette::inputCyan,     true,                                                      &pixelAssets.getInputShieldIcon());
    drawCardFrame(g, compCardBounds,   "Parallel Comp", PixelPalette::compSkyBlue,   rigState.compEnabled.load(std::memory_order_relaxed),       &pixelAssets.getCompGauntletIcon());
    drawCardFrame(g, pogCardBounds,    "POG",           PixelPalette::pogViolet,     rigState.pogEnabled.load(std::memory_order_relaxed),        &pixelAssets.getPogPrismIcon());
    drawCardFrame(g, whammyCardBounds, "Whammy",        PixelPalette::whammyRed,     rigState.whammyEnabled.load(std::memory_order_relaxed),     &pixelAssets.getWhammyBoltIcon());
    drawCardFrame(g, wahCardBounds,    "Wah / Env",     PixelPalette::wahLime,       rigState.wahAutoEngagedLive.load(std::memory_order_relaxed),&pixelAssets.getWahPrismIcon());
    drawCardFrame(g, ts8CardBounds,    "TS8 Drive",     PixelPalette::ts8Emerald,    rigState.ts8Enabled.load(std::memory_order_relaxed),        &pixelAssets.getTs8RingIcon());
    drawCardFrame(g, bbCardBounds,     "BB Preamp",     PixelPalette::bbGold,        rigState.bbEnabled.load(std::memory_order_relaxed),         &pixelAssets.getBbCrestIcon());
    drawCardFrame(g, ampCardBounds,    "Amp Deck",      PixelPalette::ampCrimson,    rigState.ampEnabled.load(std::memory_order_relaxed),        nullptr);
    drawCardFrame(g, cabCardBounds,    "Dual Cab",      PixelPalette::cabCopper,     rigState.cabEnabled.load(std::memory_order_relaxed),        &pixelAssets.getCabSpeakerFrame(lastCabFrame));
    drawCardFrame(g, modCardBounds,    "Stereo Mod",    PixelPalette::modMagenta,    rigState.modEnabled.load(std::memory_order_relaxed),        &pixelAssets.getModVortexIcon());
    drawCardFrame(g, delayCardBounds,  "Stereo Delay",  PixelPalette::delayTeal,     rigState.delayEnabled.load(std::memory_order_relaxed),      &pixelAssets.getDelayPortalIcon());
    drawCardFrame(g, reverbCardBounds, "Reverb",        PixelPalette::reverbIndigo,  rigState.reverbEnabled.load(std::memory_order_relaxed),     &pixelAssets.getReverbCloudIcon());
    drawCardFrame(g, outputCardBounds, "Output",        PixelPalette::outputEmerald, true,                                                      &pixelAssets.getOutputCoreIcon());

    // 4. Amp Command Deck — 3 Animated Glowing Pixel Vacuum Tubes (Emerald for Oa NAM Core, Amber for Vintage Amps!)
    {
        const bool isNamMode = (rigState.ampMode.load(std::memory_order_relaxed) == 0);
        const int tubeY = snap2(ampCardBounds.getY() + 3);
        const int startX = snap2(ampCardBounds.getX() + 104);
        for (int t = 0; t < 3; ++t)
        {
            const int tx = startX + t * 24;
            if (tx + 24 >= ampFaceplateBtn.getX())
                break;
            const int frame = std::clamp(lastTubeFrame - (t == 1 ? 0 : (animFrameCounter / 16 + t) % 2), 0, 3);
            const int activeFrame = rigState.ampEnabled.load(std::memory_order_relaxed) ? frame : 0;
            const auto& tubeImg = isNamMode ? pixelAssets.getEmeraldTubeFrame(activeFrame)
                                            : pixelAssets.getVacuumTubeFrame(activeFrame);
            PixelArtAssets::drawPixelBlit(g, tubeImg, tx, tubeY, 2);
        }
    }

    // 5. Reverb Freeze / Pad — Animated Twinkling Pixel Stars in Reverb Header!
    if (rigState.reverbFreeze.load(std::memory_order_relaxed))
    {
        static constexpr int kStarOffsets[4][2] = { { 112, 6 }, { 142, 20 }, { 170, 8 }, { 196, 18 } };
        for (int s = 0; s < 4; ++s)
        {
            const int f = (animFrameCounter / 4 + s) % 3;
            const int sx = reverbCardBounds.getX() + kStarOffsets[s][0];
            const int sy = reverbCardBounds.getY() + kStarOffsets[s][1];
            if (sx + 14 < reverbTrailsButton.getX())
                PixelArtAssets::drawPixelBlit(g, pixelAssets.getStarTwinkleFrame(f), sx, sy, 2);
        }
    }

    // 6. Crisp Pixel Signal-Flow Arrows
    const int r1MidY = inputCardBounds.getCentreY();
    drawFlowArrow(g, inputCardBounds.getRight(),  r1MidY, compCardBounds.getX());
    drawFlowArrow(g, compCardBounds.getRight(),   r1MidY, pogCardBounds.getX());
    drawFlowArrow(g, pogCardBounds.getRight(),    r1MidY, whammyCardBounds.getX());
    drawFlowArrow(g, whammyCardBounds.getRight(), r1MidY, wahCardBounds.getX());

    const auto& leftDrive  = (ts8CardBounds.getX() < bbCardBounds.getX()) ? ts8CardBounds : bbCardBounds;
    const auto& rightDrive = (ts8CardBounds.getX() < bbCardBounds.getX()) ? bbCardBounds  : ts8CardBounds;
    drawFlowArrow(g, wahCardBounds.getRight(),    leftDrive.getCentreY(), leftDrive.getX());
    drawFlowArrow(g, leftDrive.getRight(),        leftDrive.getCentreY(), rightDrive.getX());

    const int r2MidY = ampCardBounds.getCentreY();
    drawFlowArrow(g, ampCardBounds.getRight(),    r2MidY, cabCardBounds.getX());
    drawFlowArrow(g, cabCardBounds.getRight(),    r2MidY, modCardBounds.getX());
    drawFlowArrow(g, modCardBounds.getRight(),    r2MidY, delayCardBounds.getX());
    drawFlowArrow(g, delayCardBounds.getRight(),  r2MidY, reverbCardBounds.getX());
    drawFlowArrow(g, reverbCardBounds.getRight(), r2MidY, outputCardBounds.getX());
}

void MainComponent::resized()
{
    auto area = getLocalBounds();

    auto placeKnob = [](juce::Rectangle<int> cell, juce::Label& lbl, juce::Slider& sld)
    {
        auto c = cell.reduced(1, 0);
        lbl.setBounds(c.removeFromTop(16));
        sld.setBounds(c);
    };

    // -------------------------------------------------------------------------
    // BAR 1 (54 px): Clean Oa Command Header (Brand | CHAIN/BOARD | Patch | Meters | CPU/LAT | Audio)
    // -------------------------------------------------------------------------
    topBarBounds = area.removeFromTop(54);
    auto bar = topBarBounds.reduced(10, 6);
    bar.removeFromLeft(44); // space for 40x40 pixel Lantern shield
    titleLabel.setBounds(bar.removeFromLeft(112));
    bar.removeFromLeft(6);
    viewChainButton.setBounds(bar.removeFromLeft(64).reduced(0, 3));
    bar.removeFromLeft(3);
    viewAllInOneButton.setBounds(bar.removeFromLeft(64).reduced(0, 3));
    bar.removeFromLeft(14);

    // Right System Cluster first so Center Patch Selector scales cleanly without clipping!
    audioSettingsButton.setBounds(bar.removeFromRight(66).reduced(0, 3));
    bar.removeFromRight(5);
    latencyLabel.setBounds(bar.removeFromRight(82).reduced(0, 5));
    bar.removeFromRight(4);
    cpuTelemetryButton.setBounds(bar.removeFromRight(88).reduced(0, 3));
    bar.removeFromRight(8);

    limiterLedLabel.setBounds(bar.removeFromRight(32).reduced(0, 8));
    bar.removeFromRight(4);
    const int meterW = std::clamp((bar.getWidth() - 560) / 2, 54, 118);
    outputMeter.setBounds(bar.removeFromRight(meterW).reduced(0, 7));
    bar.removeFromRight(4);
    clipLedButton.setBounds(bar.removeFromRight(42).reduced(0, 7));
    bar.removeFromRight(4);
    inputMeter.setBounds(bar.removeFromRight(meterW).reduced(0, 10));
    bar.removeFromRight(14);

    // Center Focused Bank & Patch Selector (generous width, ZERO truncation!)
    const int bankW = std::clamp(bar.getWidth() / 4, 118, 152);
    bankBox.setBounds(bar.removeFromLeft(bankW).reduced(0, 3));
    bar.removeFromLeft(5);
    presetPrevButton.setBounds(bar.removeFromLeft(26).reduced(0, 3));
    bar.removeFromLeft(3);
    const int patchW = std::clamp(bar.getWidth() - 146, 175, 290);
    presetBox.setBounds(bar.removeFromLeft(patchW).reduced(0, 3));
    bar.removeFromLeft(3);
    presetNextButton.setBounds(bar.removeFromLeft(26).reduced(0, 3));
    bar.removeFromLeft(6);
    presetSaveButton.setBounds(bar.removeFromLeft(58).reduced(0, 3));
    bar.removeFromLeft(4);
    libraryManagerButton.setBounds(bar.removeFromLeft(48).reduced(0, 3));

    // -------------------------------------------------------------------------
    // BAR 2 (34 px): Spacious Stage Utility Strip (Driver | Capo | Pad | Studio | EQ | Assign | MIDI/+ | CALL)
    // -------------------------------------------------------------------------
    subBarBounds = area.removeFromTop(34);
    auto pBar = subBarBounds.reduced(10, 4);

    driverBadgeLabel.setBounds(pBar.removeFromLeft(148));
    pBar.removeFromLeft(10);

    // Virtual Capo Stepper (- / CAPO 0 / +)
    capoMinusButton.setBounds(pBar.removeFromLeft(24));
    pBar.removeFromLeft(2);
    capoBadgeButton.setBounds(pBar.removeFromLeft(78));
    pBar.removeFromLeft(2);
    capoPlusButton.setBounds(pBar.removeFromLeft(24));
    pBar.removeFromLeft(10);

    padHudButton.setBounds(pBar.removeFromLeft(88));
    pBar.removeFromLeft(8);
    studioDeckButton.setBounds(pBar.removeFromLeft(112));
    pBar.removeFromLeft(8);
    outProfileButton.setBounds(pBar.removeFromLeft(74));
    pBar.removeFromLeft(3);
    globalEqButton.setBounds(pBar.removeFromLeft(38));
    pBar.removeFromLeft(28); // space for 16x16 pixel matrix icon
    assignMatrixButton.setBounds(pBar.removeFromLeft(78));
    pBar.removeFromLeft(8);
    stageMenuButton.setBounds(pBar.removeFromLeft(90));
    pBar.removeFromLeft(8);
    const int callBtnW = (rigState.textSizeMode.load(std::memory_order_relaxed) >= 2) ? 108 : 94;
    callModeButton.setBounds(pBar.removeFromLeft(callBtnW));

    // Right end of Stage Strip: Stage Zoom (A/A+/A++) + Solo Boost live badge
    textSizeButton.setBounds(pBar.removeFromRight(44));
    pBar.removeFromRight(6);
    soloBoostBadge.setBounds(pBar.removeFromRight(112));

    // Legacy Scene & CTRL bars removed — unified into Bottom Footswitch Dock!
    sceneBarBounds = {};
    ctrlBarBounds  = {};

    // -------------------------------------------------------------------------
    // UNIFIED BOTTOM FOOTSWITCH DOCK (96 px — Shared permanently across CHAIN & BOARD!)
    // -------------------------------------------------------------------------
    dockAreaBounds = area.removeFromBottom(96);
    if (footswitchDock != nullptr)
        footswitchDock->setBounds(dockAreaBounds);

    // -------------------------------------------------------------------------
    // Main Pedalboard Area (Shared between ALL-IN-ONE View & CHAIN EDITOR View)
    // -------------------------------------------------------------------------
    boardAreaBounds = area.reduced(8, 6);
    if (chainEditorView != nullptr)
        chainEditorView->setBounds(boardAreaBounds);

    auto board = boardAreaBounds;
    const int gap = 8;
    const int rowHeight = (board.getHeight() - gap) / 2;

    auto row1 = board.removeFromTop(rowHeight);
    board.removeFromTop(gap);
    auto row2 = board;

    const int r1UsableW = row1.getWidth() - gap * 5;
    const int inputW    = static_cast<int>(r1UsableW * 0.140f);
    const int compW     = static_cast<int>(r1UsableW * 0.145f);
    const int pogW      = static_cast<int>(r1UsableW * 0.145f);
    const int whammyW   = static_cast<int>(r1UsableW * 0.135f);
    const int wahW      = static_cast<int>(r1UsableW * 0.160f);

    inputCardBounds  = row1.removeFromLeft(inputW);
    row1.removeFromLeft(gap);
    compCardBounds   = row1.removeFromLeft(compW);
    row1.removeFromLeft(gap);
    pogCardBounds    = row1.removeFromLeft(pogW);
    row1.removeFromLeft(gap);
    whammyCardBounds = row1.removeFromLeft(whammyW);
    row1.removeFromLeft(gap);
    wahCardBounds    = row1.removeFromLeft(wahW);
    row1.removeFromLeft(gap);

    auto driveCluster = row1;
    auto swapRow = driveCluster.removeFromTop(24);
    driveSwapButton.setBounds(swapRow.withSizeKeepingCentre(150, 22));
    driveCluster.removeFromTop(4);

    const int driveW = (driveCluster.getWidth() - gap) / 2;
    auto driveLeftSlot  = driveCluster.removeFromLeft(driveW);
    driveCluster.removeFromLeft(gap);
    auto driveRightSlot = driveCluster;

    const bool bbFirst = rigState.driveOrderBbFirst.load(std::memory_order_relaxed);
    ts8CardBounds = bbFirst ? driveRightSlot : driveLeftSlot;
    bbCardBounds  = bbFirst ? driveLeftSlot  : driveRightSlot;

    const int r2UsableW = row2.getWidth() - gap * 5;
    const int ampW      = static_cast<int>(r2UsableW * 0.215f);
    const int cabW      = static_cast<int>(r2UsableW * 0.165f);
    const int modW      = static_cast<int>(r2UsableW * 0.145f);
    const int delayW    = static_cast<int>(r2UsableW * 0.195f);
    const int outputW   = static_cast<int>(r2UsableW * 0.075f);

    ampCardBounds    = row2.removeFromLeft(ampW);
    row2.removeFromLeft(gap);
    cabCardBounds    = row2.removeFromLeft(cabW);
    row2.removeFromLeft(gap);
    modCardBounds    = row2.removeFromLeft(modW);
    row2.removeFromLeft(gap);
    delayCardBounds  = row2.removeFromLeft(delayW);
    row2.removeFromLeft(gap);
    outputCardBounds = row2.removeFromRight(outputW);
    row2.removeFromRight(gap);
    reverbCardBounds = row2;

    // 1. Input & Gate Card Controls
    auto inArea = inputCardBounds.reduced(7, 8);
    inArea.removeFromTop(36);
    auto inTop = inArea.removeFromTop(21);
    ch1Button.setBounds(inTop.removeFromLeft(36));
    inTop.removeFromLeft(2);
    ch2Button.setBounds(inTop.removeFromLeft(36));
    inTop.removeFromLeft(3);
    hpf80Button.setBounds(inTop.removeFromLeft(58));
    gateEnableButton.setBounds(inTop);

    inArea.removeFromTop(3);
    auto grRow = inArea.removeFromBottom(24);
    gateGrLabel.setBounds(grRow.removeFromTop(11));
    gateGrMeter.setBounds(grRow.reduced(0, 1));
    inArea.removeFromBottom(2);

    const int inKnobRowH = inArea.getHeight() / 2;
    auto ik1 = inArea.removeFromTop(inKnobRowH);
    auto ik2 = inArea;
    placeKnob(ik1.removeFromLeft(ik1.getWidth() / 2), inputGainLabel, inputGainSlider);
    placeKnob(ik1, gateThreshLabel, gateThreshSlider);
    placeKnob(ik2.removeFromLeft(ik2.getWidth() / 2), gateHoldLabel, gateHoldSlider);
    placeKnob(ik2, gateReleaseLabel, gateReleaseSlider);

    // 1C. Parallel Compressor Card Controls (4-Topology TYPE + AUTO + 3x2 Knobs + GR Bar)
    auto cmpArea = compCardBounds.reduced(7, 8);
    auto cmpHeader = cmpArea.removeFromTop(34);
    compEnableButton.setBounds(cmpHeader.removeFromRight(42).reduced(0, 6));
    cmpArea.removeFromTop(2);

    auto cmpTypeRow = cmpArea.removeFromTop(22);
    compAutoRelButton.setBounds(cmpTypeRow.removeFromRight(54));
    cmpTypeRow.removeFromRight(4);
    compTypeBox.setBounds(cmpTypeRow);
    cmpArea.removeFromTop(4);

    auto cGrRow = cmpArea.removeFromBottom(24);
    compGrLabel.setBounds(cGrRow.removeFromTop(11));
    compGrBar.setBounds(cGrRow.reduced(0, 1));
    cmpArea.removeFromBottom(2);

    const int cmpRowH = cmpArea.getHeight() / 2;
    auto ckRow1 = cmpArea.removeFromTop(cmpRowH);
    auto ckRow2 = cmpArea;
    const int cColW = ckRow1.getWidth() / 3;
    placeKnob(ckRow1.removeFromLeft(cColW), compSustainLabel, compSustainSlider);
    placeKnob(ckRow1.removeFromLeft(cColW), compAttackLabel,  compAttackSlider);
    placeKnob(ckRow1,                       compReleaseLabel, compReleaseSlider);
    placeKnob(ckRow2.removeFromLeft(cColW), compToneLabel,    compToneSlider);
    placeKnob(ckRow2.removeFromLeft(cColW), compBlendLabel,   compBlendSlider);
    placeKnob(ckRow2,                       compLevelLabel,   compLevelSlider);

    // 2A. POG Card Controls
    auto pogArea = pogCardBounds.reduced(8, 8);
    auto pogHeader = pogArea.removeFromTop(34);
    pogEnableButton.setBounds(pogHeader.removeFromRight(42).reduced(0, 6));
    pogHeader.removeFromRight(3);
    pogSwellModeButton.setBounds(pogHeader.removeFromRight(44).reduced(0, 6));
    pogArea.removeFromTop(4);

    auto pogKnobRow = pogArea.removeFromBottom(88);
    pogArea.removeFromBottom(3);

    const int faderColW = pogArea.getWidth() / 4;
    auto placeFader = [](juce::Rectangle<int> col, juce::Label& lbl, juce::Slider& sld)
    {
        auto c = col.reduced(2, 0);
        lbl.setBounds(c.removeFromBottom(13));
        sld.setBounds(c);
    };
    placeFader(pogArea.removeFromLeft(faderColW), pogDryLabel, pogDrySlider);
    placeFader(pogArea.removeFromLeft(faderColW), pogSubLabel, pogSubSlider);
    placeFader(pogArea.removeFromLeft(faderColW), pogUp1Label, pogUp1Slider);
    placeFader(pogArea,                           pogUp2Label, pogUp2Slider);

    placeKnob(pogKnobRow.removeFromLeft(pogKnobRow.getWidth() / 2), pogToneLabel, pogToneSlider);
    placeKnob(pogKnobRow, pogAttackLabel, pogAttackSlider);

    // 2B. Whammy Card Controls
    auto whArea = whammyCardBounds.reduced(8, 8);
    auto whHeader = whArea.removeFromTop(34);
    whammyEnableButton.setBounds(whHeader.removeFromRight(44).reduced(0, 6));
    whArea.removeFromTop(4);

    whammyModeBox.setBounds(whArea.removeFromTop(22));
    whArea.removeFromTop(4);

    auto whLeft = whArea.removeFromLeft(static_cast<int>(whArea.getWidth() * 0.44f));
    whammyTreadleLabel.setBounds(whLeft.removeFromTop(12));
    whammyTreadleSlider.setBounds(whLeft);

    whArea.removeFromLeft(5);
    whammySemitoneLabel.setBounds(whArea.removeFromTop(19));
    whArea.removeFromTop(3);

    auto midiRow2 = whArea.removeFromBottom(21);
    whammyMidiClearButton.setBounds(midiRow2.removeFromRight(34));
    midiRow2.removeFromRight(3);
    whammyMidiLearnButton.setBounds(midiRow2);
    whArea.removeFromBottom(3);
    whammyMidiCcBadge.setBounds(whArea.removeFromBottom(16));
    whArea.removeFromBottom(3);

    placeKnob(whArea, whammyMixLabel, whammyMixSlider);

    // 2C. Wah / Auto-Wah Card Controls
    auto wahArea = wahCardBounds.reduced(7, 8);
    auto wahHeader = wahArea.removeFromTop(34);
    wahEnableButton.setBounds(wahHeader.removeFromRight(40).reduced(0, 6));
    wahHeader.removeFromRight(2);
    wahModeButton.setBounds(wahHeader.removeFromRight(46).reduced(0, 6));
    wahArea.removeFromTop(3);

    auto wahSelRow = wahArea.removeFromTop(21);
    wahAuxButton.setBounds(wahSelRow.removeFromRight(52));
    wahSelRow.removeFromRight(3);
    wahVoiceBox.setBounds(wahSelRow);
    wahArea.removeFromTop(3);

    wahSweepBar.setBounds(wahArea.removeFromTop(12));
    wahArea.removeFromTop(3);

    const int wahRowH = wahArea.getHeight() / 2;
    auto wk1 = wahArea.removeFromTop(wahRowH);
    auto wk2 = wahArea;
    auto wkTL = wk1.removeFromLeft(wk1.getWidth() / 2);
    placeKnob(wkTL, wahPosLabel, wahPosSlider);
    placeKnob(wkTL, wahSensLabel, wahSensSlider);
    placeKnob(wk1, wahResLabel, wahResSlider);
    placeKnob(wk2.removeFromLeft(wk2.getWidth() / 2), wahRangeLabel, wahRangeSlider);
    placeKnob(wk2, wahMixLabel, wahMixSlider);

    // 3A. TS8 Card Controls
    auto tsArea = ts8CardBounds.reduced(8, 8);
    auto tsHeader = tsArea.removeFromTop(34);
    ts8EnableButton.setBounds(tsHeader.removeFromRight(44).reduced(0, 6));
    tsArea.removeFromTop(4);
    const int tsRowH = tsArea.getHeight() / 2;
    auto tk1 = tsArea.removeFromTop(tsRowH);
    auto tk2 = tsArea;
    placeKnob(tk1.removeFromLeft(tk1.getWidth() / 2), ts8DriveLabel, ts8DriveSlider);
    placeKnob(tk1, ts8ToneLabel, ts8ToneSlider);
    placeKnob(tk2.reduced(tk2.getWidth() / 4, 0), ts8LevelLabel, ts8LevelSlider);

    // 3B. BB Preamp Card Controls
    auto bbArea = bbCardBounds.reduced(8, 8);
    auto bbHeader = bbArea.removeFromTop(34);
    bbEnableButton.setBounds(bbHeader.removeFromRight(44).reduced(0, 6));
    bbArea.removeFromTop(4);
    const int bbRowH = bbArea.getHeight() / 2;
    auto bk1 = bbArea.removeFromTop(bbRowH);
    auto bk2 = bbArea;
    placeKnob(bk1.removeFromLeft(bk1.getWidth() / 2), bbGainLabel, bbGainSlider);
    placeKnob(bk1, bbVolLabel, bbVolSlider);
    placeKnob(bk2.removeFromLeft(bk2.getWidth() / 2), bbBassLabel, bbBassSlider);
    placeKnob(bk2, bbTrebleLabel, bbTrebleSlider);

    // 4. Amp Command Deck Controls (with Faceplate & Compact Dual Amp B slot in header!)
    auto ampArea = ampCardBounds.reduced(8, 8);
    auto ampHeader = ampArea.removeFromTop(34);
    ampEnableButton.setBounds(ampHeader.removeFromRight(42).reduced(0, 6));
    ampHeader.removeFromRight(2);
    ampBQuickBtn.setBounds(ampHeader.removeFromRight(58).reduced(0, 5));
    ampHeader.removeFromRight(2);
    ampFaceplateBtn.setBounds(ampHeader.removeFromRight(44).reduced(0, 5));
    ampArea.removeFromTop(4);

    auto ampTabRow = ampArea.removeFromTop(22);
    const int tabGap = 2;
    const int tabW = (ampTabRow.getWidth() - 4 * tabGap) / 5;
    ampTabNam.setBounds(ampTabRow.removeFromLeft(tabW));
    ampTabRow.removeFromLeft(tabGap);
    ampTabAc30.setBounds(ampTabRow.removeFromLeft(tabW));
    ampTabRow.removeFromLeft(tabGap);
    ampTabFender.setBounds(ampTabRow.removeFromLeft(tabW));
    ampTabRow.removeFromLeft(tabGap);
    ampTabMarshall.setBounds(ampTabRow.removeFromLeft(tabW));
    ampTabRow.removeFromLeft(tabGap);
    ampTabFusion.setBounds(ampTabRow);
    ampArea.removeFromTop(4);

    auto namArea = ampArea;
    auto namFileRow = namArea.removeFromTop(22);
    namRefreshButton.setBounds(namFileRow.removeFromRight(34));
    namFileRow.removeFromRight(3);
    namBrowseButton.setBounds(namFileRow.removeFromRight(52));
    namFileRow.removeFromRight(3);
    namFileBox.setBounds(namFileRow);

    auto namMetaRow = namArea.removeFromTop(19);
    namNormButton.setBounds(namMetaRow.removeFromRight(56));
    namEqButton.setBounds(namMetaRow.removeFromRight(44));
    namMetaRow.removeFromRight(3);
    namSrBadgeLabel.setBounds(namMetaRow.removeFromRight(62).reduced(0, 1));
    namMetaRow.removeFromRight(3);
    namStatusLabel.setBounds(namMetaRow);

    namArea.removeFromTop(2);
    const int namRowH = namArea.getHeight() / 2;
    auto nk1 = namArea.removeFromTop(namRowH);
    auto nk2 = namArea;
    placeKnob(nk1.removeFromLeft(nk1.getWidth() / 2), namInLabel, namInSlider);
    placeKnob(nk1, namOutLabel, namOutSlider);
    const int namEqW = nk2.getWidth() / 3;
    placeKnob(nk2.removeFromLeft(namEqW), namBassLabel, namBassSlider);
    placeKnob(nk2.removeFromLeft(namEqW), namMidLabel, namMidSlider);
    placeKnob(nk2, namTrebleLabel, namTrebleSlider);

    auto dspArea = ampArea;
    auto dspTopRow = dspArea.removeFromTop(18);
    ampBrightButton.setBounds(dspTopRow.removeFromRight(74));
    auto fusionToggleRow = dspTopRow;
    ampFusionPabButton.setBounds(fusionToggleRow.removeFromRight(58));
    fusionToggleRow.removeFromRight(4);
    ampFusionVoiceButton.setBounds(fusionToggleRow.removeFromRight(54));
    dspArea.removeFromTop(2);

    const int dspRowH = dspArea.getHeight() / 2;
    auto dk1 = dspArea.removeFromTop(dspRowH);
    auto dk2 = dspArea;
    const int dColW = dk1.getWidth() / 3;

    placeKnob(dk1.removeFromLeft(dColW), ampGainLabel, ampGainSlider);
    placeKnob(dk1.removeFromLeft(dColW), ampBassLabel, ampBassSlider);
    placeKnob(dk1, ampMidLabel, ampMidSlider);
    placeKnob(dk2.removeFromLeft(dColW), ampTrebleLabel, ampTrebleSlider);
    placeKnob(dk2.removeFromLeft(dColW), ampCutPresLabel, ampCutPresSlider);
    placeKnob(dk2, ampMasterLabel, ampMasterSlider);

    // 5. Dual Cab IR Card Controls
    auto cabArea = cabCardBounds.reduced(7, 8);
    auto cabHeader = cabArea.removeFromTop(34);
    cabBypassButton.setBounds(cabHeader.removeFromRight(62).reduced(0, 5));
    cabArea.removeFromTop(3);

    auto cabTabRow = cabArea.removeFromTop(19);
    cabTabAButton.setBounds(cabTabRow.removeFromLeft(46));
    cabTabRow.removeFromLeft(2);
    cabTabBButton.setBounds(cabTabRow.removeFromLeft(46));
    cabTabRow.removeFromLeft(4);
    cabSpreadButton.setBounds(cabTabRow.removeFromRight(54));
    cabTabRow.removeFromRight(2);
    cabPhaseBButton.setBounds(cabTabRow);
    cabArea.removeFromTop(3);

    auto cabFileRow = cabArea.removeFromTop(21);
    cabRefreshButton.setBounds(cabFileRow.removeFromRight(32));
    cabFileRow.removeFromRight(2);
    cabIrBox.setBounds(cabFileRow);
    cabIrBBox.setBounds(cabFileRow);
    cabArea.removeFromTop(2);

    auto cabBtnRow = cabArea.removeFromTop(19);
    const int halfCabBtn = cabBtnRow.getWidth() / 2 - 2;
    auto cBtnL = cabBtnRow.removeFromLeft(halfCabBtn);
    cabBtnRow.removeFromLeft(4);
    auto cBtnR = cabBtnRow;
    cabBrowseButton.setBounds(cBtnL);
    cabBuiltInButton.setBounds(cBtnR);
    cabBrowseBButton.setBounds(cBtnL);
    cabClearBButton.setBounds(cBtnR);

    cabStatusLabel.setBounds(cabArea.removeFromTop(14));
    cabArea.removeFromTop(2);

    const int cabRowH = cabArea.getHeight() / 2;
    auto ck1 = cabArea.removeFromTop(cabRowH);
    auto ck2 = cabArea;
    const int cabColW = ck1.getWidth() / 3;
    placeKnob(ck1.removeFromLeft(cabColW), cabLowCutLabel, cabLowCutSlider);
    placeKnob(ck1.removeFromLeft(cabColW), cabHighCutLabel, cabHighCutSlider);
    placeKnob(ck1, cabLevelLabel, cabLevelSlider);
    placeKnob(ck2.removeFromLeft(ck2.getWidth() / 2), cabBlendLabel, cabBlendSlider);
    placeKnob(ck2, cabAlignLabel, cabAlignSlider);

    // 6A-0. Stereo Modulation Card Controls
    auto modArea = modCardBounds.reduced(7, 8);
    auto modHeader = modArea.removeFromTop(34);
    modEnableButton.setBounds(modHeader.removeFromRight(42).reduced(0, 6));
    modArea.removeFromTop(4);

    auto modSelRow = modArea.removeFromTop(22);
    modSyncButton.setBounds(modSelRow.removeFromRight(48));
    modSelRow.removeFromRight(3);
    modModeBox.setBounds(modSelRow);
    modArea.removeFromTop(4);

    const int modRowH = modArea.getHeight() / 2;
    auto mk1 = modArea.removeFromTop(modRowH);
    auto mk2 = modArea;
    auto rateCell = mk1.removeFromLeft(mk1.getWidth() / 2);
    placeKnob(rateCell, modRateLabel, modRateSlider);
    modSubdivBox.setBounds(rateCell.reduced(4, 24).withHeight(24));
    placeKnob(mk1, modDepthLabel, modDepthSlider);
    placeKnob(mk2.removeFromLeft(mk2.getWidth() / 2), modToneLabel, modToneSlider);
    placeKnob(mk2, modMixLabel, modMixSlider);

    // 6B. Stereo Delay Card Controls (with Clean-DI Dynamic Ducking bar)
    auto delArea = delayCardBounds.reduced(7, 8);
    auto delHeader = delArea.removeFromTop(34);
    delayEnableButton.setBounds(delHeader.removeFromRight(42).reduced(0, 6));
    delayTrailsButton.setBounds(delHeader.removeFromRight(62).reduced(0, 6));
    delArea.removeFromTop(3);

    auto delSelectors = delArea.removeFromTop(22);
    const int modeW = std::max(72, static_cast<int>(delSelectors.getWidth() * 0.40f));
    delayModeBox.setBounds(delSelectors.removeFromLeft(modeW));
    delSelectors.removeFromLeft(3);
    const int subAW = (delSelectors.getWidth() - 3) / 2;
    delaySubdivBox.setBounds(delSelectors.removeFromLeft(subAW));
    delSelectors.removeFromLeft(3);
    delaySubdivBBox.setBounds(delSelectors);
    delArea.removeFromTop(3);

    auto delDuckRow = delArea.removeFromTop(18);
    delayDuckLabel.setBounds(delDuckRow.removeFromLeft(34));
    delayDuckBar.setBounds(delDuckRow.removeFromRight(36).reduced(0, 2));
    delDuckRow.removeFromRight(3);
    delayDuckRelSlider.setBounds(delDuckRow.removeFromRight(44));
    delayDuckRelLabel.setBounds(delDuckRow.removeFromRight(30));
    delDuckRow.removeFromRight(2);
    delayDuckSlider.setBounds(delDuckRow);
    delArea.removeFromTop(3);

    const int delRowH = delArea.getHeight() / 2;
    auto dl1 = delArea.removeFromTop(delRowH);
    auto dl2 = delArea;
    const int delColW = dl1.getWidth() / 3;
    placeKnob(dl1.removeFromLeft(delColW), delayBpmLabel, delayBpmSlider);
    placeKnob(dl1.removeFromLeft(delColW), delayFdbkLabel, delayFdbkSlider);
    placeKnob(dl1, delayMixLabel, delayMixSlider);
    placeKnob(dl2.removeFromLeft(delColW), delayModLabel, delayModSlider);
    placeKnob(dl2.removeFromLeft(delColW), delayLoCutLabel, delayLoCutSlider);
    placeKnob(dl2, delayHiCutLabel, delayHiCutSlider);

    // 6C. Stereo Reverb Card Controls (with Clean-DI Dynamic Ducking bar)
    auto revArea = reverbCardBounds.reduced(7, 8);
    auto revHeader = revArea.removeFromTop(34);
    reverbEnableButton.setBounds(revHeader.removeFromRight(42).reduced(0, 6));
    reverbTrailsButton.setBounds(revHeader.removeFromRight(62).reduced(0, 6));
    revArea.removeFromTop(3);

    auto revSelectors = revArea.removeFromTop(22);
    reverbModeBox.setBounds(revSelectors.removeFromLeft(std::max(78, static_cast<int>(revSelectors.getWidth() * 0.34f))));
    revSelectors.removeFromLeft(4);
    reverbFreezeModeButton.setBounds(revSelectors.removeFromRight(48));
    revSelectors.removeFromRight(3);
    reverbFreezeButton.setBounds(revSelectors);
    revArea.removeFromTop(3);

    auto revDuckRow = revArea.removeFromTop(18);
    reverbDuckLabel.setBounds(revDuckRow.removeFromLeft(34));
    reverbDuckBar.setBounds(revDuckRow.removeFromRight(36).reduced(0, 2));
    revDuckRow.removeFromRight(3);
    reverbDuckRelSlider.setBounds(revDuckRow.removeFromRight(44));
    reverbDuckRelLabel.setBounds(revDuckRow.removeFromRight(30));
    revDuckRow.removeFromRight(2);
    reverbDuckSlider.setBounds(revDuckRow);
    revArea.removeFromTop(3);

    const int revRowH = revArea.getHeight() / 2;
    auto rv1 = revArea.removeFromTop(revRowH);
    auto rv2 = revArea;
    const int revColW = rv1.getWidth() / 3;
    placeKnob(rv1.removeFromLeft(revColW), reverbPreLabel, reverbPreSlider);
    placeKnob(rv1.removeFromLeft(revColW), reverbDecayLabel, reverbDecaySlider);
    placeKnob(rv1, reverbToneLabel, reverbToneSlider);
    placeKnob(rv2.removeFromLeft(revColW), reverbModLabel, reverbModSlider);
    placeKnob(rv2.removeFromLeft(revColW), reverbShimLabel, reverbShimSlider);
    placeKnob(rv2, reverbMixLabel, reverbMixSlider);

    // 7. Output Card Controls
    auto outArea = outputCardBounds.reduced(6, 8);
    outArea.removeFromTop(34);
    sanitizerStatusLabel.setBounds(outArea.removeFromBottom(15));
    limiterStatusLabel.setBounds(outArea.removeFromBottom(16));
    outArea.removeFromBottom(4);
    placeKnob(outArea.reduced(0, 12), masterVolLabel, masterVolSlider);

    // Global MIDI Learn Overlay covers full window
    if (midiLearnOverlay != nullptr)
        midiLearnOverlay->setBounds(getLocalBounds());
}

} // namespace worship
