#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include "Audio/AudioEngine.h"
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"

namespace worship
{

/**
 * Realistic 3D-Shaded Studio Hardware Rotary Knob (Fluted / Skirted Amp & Boutique Pedal Knob).
 *
 * - Soft cast drop shadow, fluted dark barrel with metallic bevel, glossy top cap,
 *   crisp white indicator pointer, circular 0..10 tick marks around the dial,
 *   and a floating high-contrast live numeric readout pill on hover/drag.
 * - ZERO heap allocations in paint()!
 */
class StudioHardwareKnob final : public juce::Slider
{
public:
    enum class Style { SkirtedAmp, BrassPlexi, IvoryBoutique, StompDark };

    StudioHardwareKnob(const PixelArtAssets& artAssets, Style s = Style::SkirtedAmp)
        : assets(artAssets), style(s)
    {
        setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        setRotaryParameters(juce::degreesToRadians(225.0f), juce::degreesToRadians(495.0f), true);
        setWantsKeyboardFocus(false);
    }

    void setStyle(Style s) noexcept { if (style != s) { style = s; repaint(); } }
    void setValueSuffix(const juce::String& suf, int dec) { suffix = suf; decimals = dec; }
    void setRingColour(juce::Colour c) noexcept { ringColour = c; repaint(); }

    void mouseEnter(const juce::MouseEvent& e) override { hovering = true;  repaint(); juce::Slider::mouseEnter(e); }
    void mouseExit(const juce::MouseEvent& e)  override { hovering = false; repaint(); juce::Slider::mouseExit(e); }
    void mouseDown(const juce::MouseEvent& e)  override { dragging = true;  repaint(); juce::Slider::mouseDown(e); }
    void mouseUp(const juce::MouseEvent& e)    override { dragging = false; repaint(); juce::Slider::mouseUp(e); }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        const float side = std::min(b.getWidth(), b.getHeight());
        const float cx   = b.getCentreX();
        const float cy   = b.getCentreY() + 2.0f;
        const float outerR = side * 0.44f;
        const float knobR  = side * 0.31f;

        const double norm = (getMaximum() > getMinimum())
            ? std::clamp((getValue() - getMinimum()) / (getMaximum() - getMinimum()), 0.0, 1.0)
            : 0.0;

        constexpr float kStartDeg = 135.0f;
        constexpr float kSweepDeg = 270.0f;

        // 1. Circular 0..10 studio dial ticks around knob
        for (int t = 0; t <= 10; ++t)
        {
            const float ang = juce::degreesToRadians(kStartDeg + (static_cast<float>(t) / 10.0f) * kSweepDeg);
            const bool major = (t == 0 || t == 5 || t == 10);
            const float r1 = knobR + 3.0f;
            const float r2 = knobR + (major ? 7.5f : 5.0f);
            g.setColour(major ? juce::Colour(0xFFD8E4DE) : juce::Colour(0xFF7B8E87));
            g.drawLine(cx + std::cos(ang) * r1, cy + std::sin(ang) * r1,
                       cx + std::cos(ang) * r2, cy + std::sin(ang) * r2,
                       major ? 1.5f : 1.0f);
        }

        // Tiny 0 and 10 numerals at bottom-left / bottom-right
        if (side >= 58.0f)
        {
            g.setFont(assets.makeMonoFont(9.5f, true));
            g.setColour(juce::Colour(0xFF9EB3AA));
            g.drawText("0",  juce::Rectangle<float>(cx - outerR - 2.0f, cy + knobR * 0.55f, 16.0f, 12.0f), juce::Justification::centred, false);
            g.drawText("10", juce::Rectangle<float>(cx + outerR - 14.0f, cy + knobR * 0.55f, 18.0f, 12.0f), juce::Justification::centred, false);
        }

        // 2. Soft cast drop shadow below knob
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillEllipse(cx - knobR + 1.5f, cy - knobR + 3.5f, knobR * 2.0f, knobR * 2.0f);

        // 3. Outer skirted / fluted barrel
        juce::Colour barrelDark(0xFF141719), barrelLit(0xFF33393D), capTop(0xFF282D30), capBot(0xFF121517), ptrCol(0xFFF3F7F5);
        if (style == Style::BrassPlexi)
        {
            barrelDark = juce::Colour(0xFF181512); barrelLit = juce::Colour(0xFF38322C);
            capTop = juce::Colour(0xFFE5C16C);     capBot = juce::Colour(0xFF9A7730);
            ptrCol = juce::Colour(0xFF121212);
        }
        else if (style == Style::IvoryBoutique)
        {
            barrelDark = juce::Colour(0xFFB5AA94); barrelLit = juce::Colour(0xFFF3ECE0);
            capTop = juce::Colour(0xFFF9F4EA);     capBot = juce::Colour(0xFFD1C6B0);
            ptrCol = juce::Colour(0xFF18181B);
        }

        juce::ColourGradient barrelGrad(barrelLit, cx - knobR * 0.5f, cy - knobR * 0.7f,
                                        barrelDark, cx + knobR * 0.6f, cy + knobR * 0.8f, true);
        g.setGradientFill(barrelGrad);
        g.fillEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

        // Subtle fluted grip notches on skirt
        g.setColour(juce::Colours::black.withAlpha(0.28f));
        for (int n = 0; n < 12; ++n)
        {
            const float a = static_cast<float>(n) * (juce::MathConstants<float>::twoPi / 12.0f);
            g.drawLine(cx + std::cos(a) * (knobR * 0.78f), cy + std::sin(a) * (knobR * 0.78f),
                       cx + std::cos(a) * knobR, cy + std::sin(a) * knobR, 1.1f);
        }

        // Rim highlight / hover accent ring
        g.setColour((hovering || dragging) ? ringColour.withAlpha(0.85f) : juce::Colours::white.withAlpha(0.14f));
        g.drawEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f, (hovering || dragging) ? 1.6f : 1.0f);

        // 4. Glossy inner top cap
        const float capR = knobR * 0.72f;
        juce::ColourGradient capGrad(capTop, cx - capR * 0.4f, cy - capR * 0.6f,
                                     capBot, cx + capR * 0.5f, cy + capR * 0.7f, true);
        g.setGradientFill(capGrad);
        g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.12f));
        g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 0.9f);

        // 5. Crisp pointer line
        const float pAng = juce::degreesToRadians(kStartDeg + static_cast<float>(norm) * kSweepDeg);
        const float px1  = cx + std::cos(pAng) * (capR * 0.18f);
        const float py1  = cy + std::sin(pAng) * (capR * 0.18f);
        const float px2  = cx + std::cos(pAng) * (knobR * 0.88f);
        const float py2  = cy + std::sin(pAng) * (knobR * 0.88f);
        g.setColour(ptrCol);
        g.drawLine(px1, py1, px2, py2, 2.2f);

        // 6. Live numeric value pill on hover / drag
        if (hovering || dragging)
        {
            const juce::String txt = juce::String(getValue(), decimals) + suffix;
            auto pill = juce::Rectangle<float>(cx - 32.0f, b.getBottom() - 17.0f, 64.0f, 16.0f);
            g.setColour(juce::Colour(0xEE08110E));
            g.fillRoundedRectangle(pill, 4.0f);
            g.setColour(ringColour);
            g.drawRoundedRectangle(pill, 4.0f, 1.1f);
            g.setFont(assets.makeMonoFont(11.5f, true));
            g.setColour(PixelPalette::textPrimary);
            g.drawText(txt, pill, juce::Justification::centred, false);
        }
    }

private:
    const PixelArtAssets& assets;
    Style        style      { Style::SkirtedAmp };
    juce::Colour ringColour { PixelPalette::emeraldMint };
    juce::String suffix;
    int          decimals   { 1 };
    bool         hovering   { false };
    bool         dragging   { false };
};

/**
 * Realistic Studio Hardware Amp Head Centerpiece (Munizz Bundle / Neural DSP Pro Style).
 *
 * - Pre-renders and caches the full physical amp head chassis (leather carrying handle,
 *   textured mahogany/tolex shell, 4 riveted brass/chrome corner protectors, cream/silver
 *   piping, brushed recessed control panel, woven diamond/basketweave grille cloth, and
 *   riveted metallic brand nameplate) to an offscreen juce::Image ONLY when size or amp model
 *   changes -> ZERO allocations in paint() and 0% audio thread impact!
 * - Optional custom PNG override: drop ac30_head.png / fender_head.png / marshall_head.png /
 *   fusion_head.png / nam_head.png into assets/amps/ next to the executable.
 */
class RealisticAmpHeadView final : public juce::Component
{
public:
    std::function<void()> onStateEdited;
    std::function<void(const juce::String&, bool)> onAssetStatus;
    std::function<void()> onAssetChanged;

    RealisticAmpHeadView(const PixelArtAssets& artAssets,
                         AudioEngine& engine,
                         RigState& state,
                         AmpSlotId initialSlot = AmpSlotId::AmpA)
        : assets(artAssets), audioEngine(engine), rigState(state), slotId(initialSlot)
    {
        for (int i = 0; i < 6; ++i)
        {
            knobLabels[static_cast<size_t>(i)] = std::make_unique<juce::Label>();
            auto& lbl = *knobLabels[static_cast<size_t>(i)];
            lbl.setFont(assets.makeFont(13.5f, true));
            lbl.setColour(juce::Label::textColourId, juce::Colour(0xFFEAF5EF));
            lbl.setJustificationType(juce::Justification::centred);
            addAndMakeVisible(lbl);

            knobs[static_cast<size_t>(i)] = std::make_unique<StudioHardwareKnob>(assets);
            auto& k = *knobs[static_cast<size_t>(i)];
            k.onValueChange = [this, i] { handleKnobChanged(i); };
            addAndMakeVisible(k);
        }

        auto styleMiniSwitch = [this](juce::TextButton& b, const juce::String& txt)
        {
            b.setButtonText(txt);
            b.setWantsKeyboardFocus(false);
            b.setClickingTogglesState(true);
            b.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF1A2220));
            b.setColour(juce::TextButton::buttonOnColourId, PixelPalette::emeraldWill);
            b.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFB8C9C2));
            b.setColour(juce::TextButton::textColourOnId, PixelPalette::textDarkInk);
            addChildComponent(b);
        };

        styleMiniSwitch(sw1Button, "BRIGHT");
        sw1Button.onClick = [this] { handleSwitch1(); };

        styleMiniSwitch(sw2Button, "MID BOOST");
        sw2Button.onClick = [this] { handleSwitch2(); };

        // NAM Model Picker Plaque controls (shown centered on lower grille ONLY in NAM mode!)
        namPrevBtn.setButtonText("<");
        namPrevBtn.setWantsKeyboardFocus(false);
        namPrevBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF142721));
        namPrevBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::emeraldMint);
        namPrevBtn.onClick = [this] { stepNamModel(-1); };
        addChildComponent(namPrevBtn);

        namNextBtn.setButtonText(">");
        namNextBtn.setWantsKeyboardFocus(false);
        namNextBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF142721));
        namNextBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::emeraldMint);
        namNextBtn.onClick = [this] { stepNamModel(+1); };
        addChildComponent(namNextBtn);

        namBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF0A1411));
        namBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
        namBox.onChange = [this]
        {
            if (isSyncing) return;
            const int id = namBox.getSelectedId();
            if (id >= 1 && (id - 1) < namFiles.size())
            {
                getAmpSection().loadNamFileAsync(namFiles[id - 1]);
                notifyEdited();
                if (onAssetChanged) onAssetChanged();
            }
        };
        addChildComponent(namBox);

        namLoadBtn.setButtonText("LOAD .NAM");
        namLoadBtn.setWantsKeyboardFocus(false);
        namLoadBtn.setColour(juce::TextButton::buttonColourId, PixelPalette::emeraldWill);
        namLoadBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textDarkInk);
        namLoadBtn.onClick = [this] { browseNamFile(); };
        addChildComponent(namLoadBtn);

        refreshNamList();
        syncFromState();
    }

    void refreshAssetList() { refreshNamList(); }

    void setSlot(AmpSlotId newSlot)
    {
        if (slotId != newSlot)
        {
            slotId = newSlot;
            cachedModelForChassis = -1;
            syncFromState();
            resized();
            repaint();
        }
    }

    AmpSlotId getSlot() const noexcept { return slotId; }

    void syncFromState()
    {
        const juce::ScopedValueSetter<bool> syncGuard(isSyncing, true);
        const int modeInt = std::clamp(getModeAtomic().load(std::memory_order_relaxed), 0, 4);
        const auto mode   = static_cast<AmpMode>(modeInt);

        if (modeInt != lastSyncedMode)
        {
            lastSyncedMode = modeInt;
            cachedModelForChassis = -1;
        }

        const auto knobStyle = (mode == AmpMode::Marshall) ? StudioHardwareKnob::Style::BrassPlexi
                             : (mode == AmpMode::Fusion)   ? StudioHardwareKnob::Style::IvoryBoutique
                                                           : StudioHardwareKnob::Style::SkirtedAmp;
        const auto lblCol = (mode == AmpMode::Marshall) ? juce::Colour(0xFF1A140C) : juce::Colour(0xFFEAF5EF);

        auto cfg = [&](int idx, const juce::String& name, double lo, double hi, double val, double def, const juce::String& suf, int dec)
        {
            knobLabels[static_cast<size_t>(idx)]->setVisible(true);
            knobLabels[static_cast<size_t>(idx)]->setText(name, juce::dontSendNotification);
            knobLabels[static_cast<size_t>(idx)]->setColour(juce::Label::textColourId, lblCol);
            auto& k = *knobs[static_cast<size_t>(idx)];
            k.setVisible(true);
            k.setStyle(knobStyle);
            k.setRange(lo, hi, (hi - lo) / 200.0);
            k.setDoubleClickReturnValue(true, def);
            k.setValueSuffix(suf, dec);
            k.setValue(val, juce::dontSendNotification);
        };

        auto hideKnob = [&](int idx)
        {
            knobLabels[static_cast<size_t>(idx)]->setVisible(false);
            knobs[static_cast<size_t>(idx)]->setVisible(false);
        };

        const bool isB = (slotId == AmpSlotId::AmpB);
        if (mode == AmpMode::NAM)
        {
            cfg(0, "INPUT",  -18.0, 18.0, (isB ? rigState.namBInputDb  : rigState.namInputDb).load(),  0.0, " dB", 1);
            cfg(1, "BASS",   -12.0, 12.0, ((isB ? rigState.namBBass    : rigState.namBass).load() * 24.0 - 12.0), 0.0, " dB", 1);
            cfg(2, "MID",    -12.0, 12.0, ((isB ? rigState.namBMid     : rigState.namMid).load() * 24.0 - 12.0),  0.0, " dB", 1);
            cfg(3, "TREBLE", -12.0, 12.0, ((isB ? rigState.namBTreble  : rigState.namTreble).load() * 24.0 - 12.0), 0.0, " dB", 1);
            cfg(4, "OUTPUT", -24.0, 24.0, (isB ? rigState.namBOutputDb : rigState.namOutputDb).load(), 0.0, " dB", 1);
            hideKnob(5);
            activeKnobCount = 5;

            sw1Button.setVisible(true);
            sw1Button.setButtonText("NORM");
            sw1Button.setToggleState((isB ? rigState.namBNormalize : rigState.namNormalize).load(), juce::dontSendNotification);
            sw2Button.setVisible(true);
            sw2Button.setButtonText("POST EQ");
            sw2Button.setToggleState((isB ? rigState.namBEqEnabled : rigState.namEqEnabled).load(), juce::dontSendNotification);
        }
        else if (mode == AmpMode::AC30)
        {
            cfg(0, "GAIN",   0.0, 10.0, (isB ? rigState.ampBGain : rigState.ampGain).load() * 10.0, 4.2, "", 1);
            cfg(1, "BASS",   0.0, 10.0, (isB ? rigState.ampBBass : rigState.ampBass).load() * 10.0, 5.2, "", 1);
            cfg(2, "TREBLE", 0.0, 10.0, (isB ? rigState.ampBTreble : rigState.ampTreble).load() * 10.0, 6.0, "", 1);
            cfg(3, "HI CUT", 0.0, 10.0, (isB ? rigState.ampBCutOrPresence : rigState.ampCutOrPresence).load() * 10.0, 3.5, "", 1);
            cfg(4, "MASTER", 0.0, 10.0, (isB ? rigState.ampBMaster : rigState.ampMaster).load() * 10.0, 6.8, "", 1);
            hideKnob(5);
            activeKnobCount = 5;
            sw1Button.setVisible(false);
            sw2Button.setVisible(false);
        }
        else if (mode == AmpMode::Fender)
        {
            cfg(0, "GAIN",   0.0, 10.0, (isB ? rigState.ampBGain : rigState.ampGain).load() * 10.0, 3.2, "", 1);
            cfg(1, "BASS",   0.0, 10.0, (isB ? rigState.ampBBass : rigState.ampBass).load() * 10.0, 5.4, "", 1);
            cfg(2, "MID",    0.0, 10.0, (isB ? rigState.ampBMid  : rigState.ampMid).load() * 10.0,  5.0, "", 1);
            cfg(3, "TREBLE", 0.0, 10.0, (isB ? rigState.ampBTreble : rigState.ampTreble).load() * 10.0, 6.2, "", 1);
            cfg(4, "MASTER", 0.0, 10.0, (isB ? rigState.ampBMaster : rigState.ampMaster).load() * 10.0, 7.0, "", 1);
            hideKnob(5);
            activeKnobCount = 5;
            sw1Button.setVisible(true);
            sw1Button.setButtonText("BRIGHT");
            sw1Button.setToggleState((isB ? rigState.ampBBright : rigState.ampBright).load(), juce::dontSendNotification);
            sw2Button.setVisible(false);
        }
        else // Marshall or Fusion (6 knobs!)
        {
            cfg(0, "GAIN",     0.0, 10.0, (isB ? rigState.ampBGain : rigState.ampGain).load() * 10.0, 6.0, "", 1);
            cfg(1, "BASS",     0.0, 10.0, (isB ? rigState.ampBBass : rigState.ampBass).load() * 10.0, 5.2, "", 1);
            cfg(2, "MID",      0.0, 10.0, (isB ? rigState.ampBMid  : rigState.ampMid).load() * 10.0,  6.2, "", 1);
            cfg(3, "TREBLE",   0.0, 10.0, (isB ? rigState.ampBTreble : rigState.ampTreble).load() * 10.0, 5.8, "", 1);
            cfg(4, "PRESENCE", 0.0, 10.0, (isB ? rigState.ampBCutOrPresence : rigState.ampCutOrPresence).load() * 10.0, 5.4, "", 1);
            cfg(5, "MASTER",   0.0, 10.0, (isB ? rigState.ampBMaster : rigState.ampMaster).load() * 10.0, 7.0, "", 1);
            activeKnobCount = 6;
            const bool isFusion = (mode == AmpMode::Fusion);
            sw1Button.setVisible(isFusion);
            sw2Button.setVisible(isFusion);
            if (isFusion)
            {
                const bool rock = (isB ? rigState.ampBFusionRock : rigState.ampFusionRock).load();
                sw1Button.setButtonText(rock ? "ROCK" : "JAZZ");
                sw1Button.setToggleState(rock, juce::dontSendNotification);
                sw2Button.setButtonText("MID BOOST");
                sw2Button.setToggleState((isB ? rigState.ampBFusionMidBoost : rigState.ampFusionMidBoost).load(), juce::dontSendNotification);
            }
        }

        const bool showNamBar = (mode == AmpMode::NAM);
        namPrevBtn.setVisible(showNamBar);
        namNextBtn.setVisible(showNamBar);
        namBox.setVisible(showNamBar);
        namLoadBtn.setVisible(showNamBar);
        if (showNamBar)
            refreshNamList();

        layoutInsideHead();
        repaint();
    }

    void updateLiveTelemetry(uint32_t frameCounter)
    {
        if (!isVisible())
            return;
        const float pk = rigState.inputPeakLinear.load(std::memory_order_relaxed);
        jewelPulse = 0.80f * jewelPulse + 0.20f * std::clamp(pk * 2.2f, 0.0f, 1.0f);
        if ((frameCounter % 3u) == 0u)
            repaint(jewelBounds.expanded(10));
    }

    void resized() override
    {
        // Authentic physical Amp Head proportions (~2.15 : 1), NEVER stretched 100% width!
        auto area = getLocalBounds().reduced(16, 6);
        const int maxHeadW = std::min(area.getWidth() - 40, 790);
        const int maxHeadH = std::min(area.getHeight() - 26, 355);
        int headW = maxHeadW;
        int headH = static_cast<int>(std::round(static_cast<float>(headW) / 2.15f));
        if (headH > maxHeadH)
        {
            headH = maxHeadH;
            headW = static_cast<int>(std::round(static_cast<float>(headH) * 2.15f));
        }
        headW = std::max(440, headW);
        headH = std::max(210, headH);

        // Leave 18 px on top for the stitched leather carrying handle
        headBounds = juce::Rectangle<int>(area.getCentreX() - headW / 2,
                                          area.getCentreY() - headH / 2 + 8,
                                          headW, headH);
        cachedModelForChassis = -1;
        layoutInsideHead();
    }

    void paint(juce::Graphics& g) override
    {
        // 1. Subtle radial studio spotlight behind the amp head (deep obsidian-emerald)
        auto b = getLocalBounds().toFloat();
        juce::ColourGradient spot(juce::Colour(0xFF15241F), b.getCentreX(), b.getCentreY(),
                                  juce::Colour(0xFF0A100E), b.getCentreX(), b.getY(), true);
        g.setGradientFill(spot);
        g.fillRect(b);

        if (headBounds.isEmpty())
            return;

        // 2. Soft grounded studio shadow under the amp head
        auto sh = headBounds.toFloat().translated(0.0f, 12.0f).expanded(10.0f, 4.0f);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillRoundedRectangle(sh, 14.0f);
        g.setColour(juce::Colours::black.withAlpha(0.32f));
        g.fillRoundedRectangle(sh.expanded(8.0f, 4.0f), 18.0f);

        // 3. Draw pre-cached offscreen Amp Head Chassis (ZERO allocations during steady paint!)
        const int modeInt = std::clamp(getModeAtomic().load(std::memory_order_relaxed), 0, 4);
        ensureChassisCache(modeInt);
        if (chassisCache.isValid())
            g.drawImageAt(chassisCache, headBounds.getX(), headBounds.getY() - kHandlePadTop);

        // 4. Live Glowing Faceted Jewel Pilot Lamp (warm ruby/amber or Lantern Emerald!)
        const bool ampOn = (slotId == AmpSlotId::AmpB ? rigState.ampBEnabled : rigState.ampEnabled).load(std::memory_order_relaxed);
        drawJewelLamp(g, jewelBounds.toFloat(), ampOn, static_cast<AmpMode>(modeInt));
    }

private:
    static constexpr int kHandlePadTop = 22;

    std::atomic<int>& getModeAtomic() noexcept { return (slotId == AmpSlotId::AmpB) ? rigState.ampBMode : rigState.ampMode; }
    AmpSection&       getAmpSection() noexcept { return (slotId == AmpSlotId::AmpB) ? audioEngine.getAmpSectionB() : audioEngine.getAmpSection(); }
    void              notifyEdited()           { if (onStateEdited) onStateEdited(); }

    void layoutInsideHead()
    {
        if (headBounds.isEmpty()) return;

        // Upper recessed control panel (~40% height of head, inset by 14 px shell wall)
        auto inner = headBounds.reduced(14, 14);
        controlPanelBounds = inner.removeFromTop(static_cast<int>(inner.getHeight() * 0.43f));
        inner.removeFromTop(8);
        grilleBounds = inner;

        auto ctrlRow = controlPanelBounds.reduced(16, 6);

        // Reserve right side of control panel for jewel lamp + optional switches
        auto rightStrip = ctrlRow.removeFromRight(92);
        jewelBounds = juce::Rectangle<int>(rightStrip.getRight() - 28, rightStrip.getCentreY() - 10, 20, 20);
        auto swCol = rightStrip.withRight(jewelBounds.getX() - 8);
        if (sw1Button.isVisible() && sw2Button.isVisible())
        {
            sw1Button.setBounds(swCol.removeFromTop(swCol.getHeight() / 2 - 2).reduced(0, 2));
            swCol.removeFromTop(4);
            sw2Button.setBounds(swCol.reduced(0, 2));
        }
        else if (sw1Button.isVisible())
        {
            sw1Button.setBounds(swCol.withSizeKeepingCentre(swCol.getWidth(), 26));
        }

        const int cnt = std::max(1, activeKnobCount);
        const int colW = ctrlRow.getWidth() / cnt;
        const int knobSide = std::clamp(std::min(colW - 6, ctrlRow.getHeight() - 18), 54, 86);
        for (int i = 0; i < cnt; ++i)
        {
            const int x = ctrlRow.getX() + i * colW;
            knobLabels[static_cast<size_t>(i)]->setBounds(x, ctrlRow.getY(), colW, 18);
            knobs[static_cast<size_t>(i)]->setBounds(x + (colW - knobSide) / 2,
                                                     ctrlRow.getY() + 18,
                                                     knobSide, knobSide);
        }

        // NAM Model Selector Plaque centered on lower grille
        auto namBar = grilleBounds.withSizeKeepingCentre(std::min(grilleBounds.getWidth() - 40, 460), 32);
        namPrevBtn.setBounds(namBar.removeFromLeft(30));
        namBar.removeFromLeft(4);
        namLoadBtn.setBounds(namBar.removeFromRight(92));
        namBar.removeFromRight(4);
        namNextBtn.setBounds(namBar.removeFromRight(30));
        namBar.removeFromRight(4);
        namBox.setBounds(namBar);
    }

    void handleKnobChanged(int idx)
    {
        if (isSyncing) return;
        const bool isB = (slotId == AmpSlotId::AmpB);
        const auto mode = static_cast<AmpMode>(std::clamp(getModeAtomic().load(std::memory_order_relaxed), 0, 4));
        const float v = static_cast<float>(knobs[static_cast<size_t>(idx)]->getValue());

        if (mode == AmpMode::NAM)
        {
            if (idx == 0) (isB ? rigState.namBInputDb  : rigState.namInputDb).store(v, std::memory_order_relaxed);
            if (idx == 1) (isB ? rigState.namBBass     : rigState.namBass).store((v + 12.0f) / 24.0f, std::memory_order_relaxed);
            if (idx == 2) (isB ? rigState.namBMid      : rigState.namMid).store((v + 12.0f) / 24.0f, std::memory_order_relaxed);
            if (idx == 3) (isB ? rigState.namBTreble   : rigState.namTreble).store((v + 12.0f) / 24.0f, std::memory_order_relaxed);
            if (idx == 4) (isB ? rigState.namBOutputDb : rigState.namOutputDb).store(v, std::memory_order_relaxed);
        }
        else if (mode == AmpMode::AC30)
        {
            if (idx == 0) (isB ? rigState.ampBGain          : rigState.ampGain).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 1) (isB ? rigState.ampBBass          : rigState.ampBass).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 2) (isB ? rigState.ampBTreble        : rigState.ampTreble).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 3) (isB ? rigState.ampBCutOrPresence : rigState.ampCutOrPresence).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 4) (isB ? rigState.ampBMaster        : rigState.ampMaster).store(v * 0.1f, std::memory_order_relaxed);
        }
        else if (mode == AmpMode::Fender)
        {
            if (idx == 0) (isB ? rigState.ampBGain   : rigState.ampGain).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 1) (isB ? rigState.ampBBass   : rigState.ampBass).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 2) (isB ? rigState.ampBMid    : rigState.ampMid).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 3) (isB ? rigState.ampBTreble : rigState.ampTreble).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 4) (isB ? rigState.ampBMaster : rigState.ampMaster).store(v * 0.1f, std::memory_order_relaxed);
        }
        else
        {
            if (idx == 0) (isB ? rigState.ampBGain          : rigState.ampGain).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 1) (isB ? rigState.ampBBass          : rigState.ampBass).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 2) (isB ? rigState.ampBMid           : rigState.ampMid).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 3) (isB ? rigState.ampBTreble        : rigState.ampTreble).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 4) (isB ? rigState.ampBCutOrPresence : rigState.ampCutOrPresence).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 5) (isB ? rigState.ampBMaster        : rigState.ampMaster).store(v * 0.1f, std::memory_order_relaxed);
        }
        notifyEdited();
    }

    void handleSwitch1()
    {
        if (isSyncing) return;
        const bool isB = (slotId == AmpSlotId::AmpB);
        const auto mode = static_cast<AmpMode>(std::clamp(getModeAtomic().load(std::memory_order_relaxed), 0, 4));
        const bool on = sw1Button.getToggleState();
        if (mode == AmpMode::NAM)         (isB ? rigState.namBNormalize : rigState.namNormalize).store(on, std::memory_order_relaxed);
        else if (mode == AmpMode::Fender) (isB ? rigState.ampBBright    : rigState.ampBright).store(on, std::memory_order_relaxed);
        else if (mode == AmpMode::Fusion)
        {
            (isB ? rigState.ampBFusionRock : rigState.ampFusionRock).store(on, std::memory_order_relaxed);
            sw1Button.setButtonText(on ? "ROCK" : "JAZZ");
        }
        notifyEdited();
    }

    void handleSwitch2()
    {
        if (isSyncing) return;
        const bool isB = (slotId == AmpSlotId::AmpB);
        const auto mode = static_cast<AmpMode>(std::clamp(getModeAtomic().load(std::memory_order_relaxed), 0, 4));
        const bool on = sw2Button.getToggleState();
        if (mode == AmpMode::NAM)         (isB ? rigState.namBEqEnabled      : rigState.namEqEnabled).store(on, std::memory_order_relaxed);
        else if (mode == AmpMode::Fusion) (isB ? rigState.ampBFusionMidBoost : rigState.ampFusionMidBoost).store(on, std::memory_order_relaxed);
        notifyEdited();
    }

    void refreshNamList()
    {
        namFiles = AssetLibrary::scanLibraryFolder(AssetType::Model);
        namBox.clear(juce::dontSendNotification);
        const auto curFile = getAmpSection().getCurrentNamFile();
        int selId = 0;
        for (int i = 0; i < namFiles.size(); ++i)
        {
            namBox.addItem(AssetLibrary::getDisplayName(namFiles[i], AssetType::Model), i + 1);
            if (curFile.existsAsFile() && AssetLibrary::isSameFile(namFiles[i], curFile))
                selId = i + 1;
        }
        if (selId > 0)
            namBox.setSelectedId(selId, juce::dontSendNotification);
        else if (namFiles.isEmpty())
            namBox.setText("Drop .nam files in Models/", juce::dontSendNotification);
        else
        {
            namBox.setSelectedId(0, juce::dontSendNotification);
            namBox.setText("-- NONE (Models/) --", juce::dontSendNotification);
        }
    }

    void stepNamModel(int delta)
    {
        if (namFiles.isEmpty()) return;
        int idx = std::max(0, namBox.getSelectedId() - 1);
        idx = (idx + delta + namFiles.size()) % namFiles.size();
        namBox.setSelectedId(idx + 1, juce::sendNotificationSync);
    }

    void browseNamFile()
    {
        fileChooser = std::make_unique<juce::FileChooser>("Select Neural Amp Modeler (.nam)",
                                                          AudioEngine::getModelsDirectory(), "*.nam");
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (!f.existsAsFile())
                    return;

                const auto imported = AssetLibrary::importAssetToLibrary(f, AssetType::Model);
                if (!imported.success || !imported.managedFile.existsAsFile())
                {
                    if (onAssetStatus) onAssetStatus(imported.statusMessage, true);
                    return;
                }

                getAmpSection().loadNamFileAsync(imported.managedFile);
                (slotId == AmpSlotId::AmpB ? rigState.ampBMode : rigState.ampMode).store(0, std::memory_order_relaxed);
                refreshNamList();
                for (int i = 0; i < namFiles.size(); ++i)
                {
                    if (AssetLibrary::isSameFile(namFiles[i], imported.managedFile))
                    {
                        namBox.setSelectedId(i + 1, juce::dontSendNotification);
                        break;
                    }
                }
                notifyEdited();
                if (onAssetChanged) onAssetChanged();
                if (onAssetStatus)  onAssetStatus(imported.statusMessage, false);
            });
    }

    void drawJewelLamp(juce::Graphics& g, juce::Rectangle<float> r, bool on, AmpMode mode) const
    {
        const juce::Colour litCol = (mode == AmpMode::NAM)      ? PixelPalette::emeraldMint
                                  : (mode == AmpMode::AC30)     ? juce::Colour(0xFFFFA526)
                                  : (mode == AmpMode::Fender)   ? juce::Colour(0xFFEF4444)
                                  : (mode == AmpMode::Marshall) ? juce::Colour(0xFFEF4444)
                                                                : PixelPalette::inputCyan;
        // Chrome bezel
        g.setColour(juce::Colour(0xFF8C9799));
        g.fillEllipse(r.expanded(2.0f));
        g.setColour(juce::Colour(0xFF1F2626));
        g.fillEllipse(r.expanded(0.5f));

        if (on)
        {
            const float gAlpha = 0.25f + 0.30f * jewelPulse;
            g.setColour(litCol.withAlpha(gAlpha));
            g.fillEllipse(r.expanded(7.0f));
            juce::ColourGradient jg(litCol.brighter(0.6f), r.getCentreX() - 2.0f, r.getCentreY() - 2.0f,
                                    litCol.darker(0.35f), r.getRight(), r.getBottom(), true);
            g.setGradientFill(jg);
            g.fillEllipse(r);
            g.setColour(juce::Colours::white.withAlpha(0.75f));
            g.fillEllipse(r.getX() + r.getWidth() * 0.25f, r.getY() + r.getHeight() * 0.22f, 4.0f, 3.0f);
        }
        else
        {
            g.setColour(litCol.darker(0.75f));
            g.fillEllipse(r);
        }
    }

    // =========================================================================
    // Offscreen Procedural Studio Amp Head Chassis Baker (ZERO paint() allocs!)
    // =========================================================================
    void ensureChassisCache(int modeInt)
    {
        const int cacheW = headBounds.getWidth();
        const int cacheH = headBounds.getHeight() + kHandlePadTop;
        if (cachedModelForChassis == modeInt && chassisCache.isValid()
            && chassisCache.getWidth() == cacheW && chassisCache.getHeight() == cacheH)
            return;

        cachedModelForChassis = modeInt;
        chassisCache = juce::Image(juce::Image::ARGB, std::max(1, cacheW), std::max(1, cacheH), true);
        juce::Graphics g(chassisCache);

        const auto mode = static_cast<AmpMode>(modeInt);
        const juce::Rectangle<float> body(0.0f, static_cast<float>(kHandlePadTop),
                                          static_cast<float>(cacheW), static_cast<float>(headBounds.getHeight()));

        // Optional Custom PNG Chassis Override from assets/amps/<model>_head.png
        static const char* kPngNames[5] = { "nam_head.png", "ac30_head.png", "fender_head.png", "marshall_head.png", "fusion_head.png" };
        const auto pngFile = AudioEngine::getAppDataDirectory().getChildFile("assets").getChildFile("amps").getChildFile(kPngNames[modeInt]);
        if (pngFile.existsAsFile())
        {
            const auto img = juce::ImageFileFormat::loadFrom(pngFile);
            if (img.isValid())
            {
                g.drawImageWithin(img, 0, 0, cacheW, cacheH, juce::RectanglePlacement::stretchToFit);
                return;
            }
        }

        // Theme palette per Amp Model (AC30 matches the warm mahogany/gold-diamond Munizz reference!)
        juce::Colour shellTop, shellBot, cornerCol, pipingCol, faceTop, faceBot, grilleBg, grilleThread;
        juce::String plaqueText;

        switch (mode)
        {
            case AmpMode::AC30:
                shellTop     = juce::Colour(0xFF7D3B16); // Warm Chestnut/Mahogany Leatherette
                shellBot     = juce::Colour(0xFF421C09);
                cornerCol    = juce::Colour(0xFFC8B48A); // Aged Brass corners
                pipingCol    = juce::Colour(0xFFEBD9B7); // Cream piping
                faceTop      = juce::Colour(0xFF1A1716);
                faceBot      = juce::Colour(0xFF0E0C0B);
                grilleBg     = juce::Colour(0xFF2B100A); // Classic AC30 Burgundy/Brown diamond cloth
                grilleThread = juce::Colour(0xFFB88850);
                plaqueText   = "LANTERN AC30";
                break;

            case AmpMode::Fender:
                shellTop     = juce::Colour(0xFF24282C); // Blackface Levant Tolex
                shellBot     = juce::Colour(0xFF111316);
                cornerCol    = juce::Colour(0xFFC4CCD2); // Brushed Chrome
                pipingCol    = juce::Colour(0xFFD8E0E6); // Silver piping
                faceTop      = juce::Colour(0xFF161A1E);
                faceBot      = juce::Colour(0xFF0C0E11);
                grilleBg     = juce::Colour(0xFF1C2024); // Silver-sparkle cloth
                grilleThread = juce::Colour(0xFF788591);
                plaqueText   = "LANTERN BLACKFACE";
                break;

            case AmpMode::Marshall:
                shellTop     = juce::Colour(0xFF1F2022); // Classic Black Levant
                shellBot     = juce::Colour(0xFF0E0F10);
                cornerCol    = juce::Colour(0xFFCFA752); // Gold corners
                pipingCol    = juce::Colour(0xFFE0BA63); // Gold piping
                faceTop      = juce::Colour(0xFFD8AD4E); // Iconic Brushed Brass Plexi Faceplate!
                faceBot      = juce::Colour(0xFF9F7828);
                grilleBg     = juce::Colour(0xFF181614); // Dark Basketweave
                grilleThread = juce::Colour(0xFF564B3D);
                plaqueText   = "LANTERN PLEXI";
                break;

            case AmpMode::Fusion:
                shellTop     = juce::Colour(0xFF1F2A38); // Boutique Midnight Slate Suede
                shellBot     = juce::Colour(0xFF10161F);
                cornerCol    = juce::Colour(0xFFB88D5A); // Brushed Bronze
                pipingCol    = juce::Colour(0xFFDCC39E);
                faceTop      = juce::Colour(0xFF1D222B);
                faceBot      = juce::Colour(0xFF11151B);
                grilleBg     = juce::Colour(0xFF151921);
                grilleThread = juce::Colour(0xFF9A7B4F);
                plaqueText   = "LANTERN FUSION";
                break;

            case AmpMode::NAM:
            default:
                shellTop     = juce::Colour(0xFF122620); // Signature LanternRig Obsidian-Emerald Tolex
                shellBot     = juce::Colour(0xFF08120F);
                cornerCol    = juce::Colour(0xFF8FA8A0); // Brushed Titanium
                pipingCol    = juce::Colour(0xFF22C55E); // Subtle Willpower Emerald piping
                faceTop      = juce::Colour(0xFF111B18);
                faceBot      = juce::Colour(0xFF0A100E);
                grilleBg     = juce::Colour(0xFF0B1412);
                grilleThread = juce::Colour(0xFF1E4438);
                plaqueText   = "LANTERN NAM CORE";
                break;
        }

        // 1. Stitched Leather Carrying Handle centered on top
        {
            const float hw = std::min(body.getWidth() * 0.28f, 180.0f);
            const float hx = body.getCentreX() - hw * 0.5f;
            const float hy = body.getY();

            // End brackets (brass/chrome)
            g.setColour(cornerCol.darker(0.15f));
            g.fillRoundedRectangle(hx - 14.0f, hy - 7.0f, 20.0f, 11.0f, 3.0f);
            g.fillRoundedRectangle(hx + hw - 6.0f, hy - 7.0f, 20.0f, 11.0f, 3.0f);

            // Arched leather strap
            juce::Path strap;
            strap.startNewSubPath(hx, hy - 3.0f);
            strap.quadraticTo(body.getCentreX(), hy - 23.0f, hx + hw, hy - 3.0f);
            g.setColour(juce::Colour(0xFF1B1410));
            g.strokePath(strap, juce::PathStrokeType(9.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(juce::Colour(0xFF3E2D22));
            g.strokePath(strap, juce::PathStrokeType(5.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            // Subtle top stitch highlight
            g.setColour(juce::Colour(0xFF6B5342));
            g.strokePath(strap, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 2. Outer Textured Tolex / Mahogany Cabinet Shell
        juce::ColourGradient shellGrad(shellTop, 0.0f, body.getY(), shellBot, 0.0f, body.getBottom(), false);
        g.setGradientFill(shellGrad);
        g.fillRoundedRectangle(body, 10.0f);

        // Procedural fine wood/tolex horizontal grain lines (baked once!)
        g.setColour(juce::Colours::black.withAlpha(0.10f));
        for (float y = body.getY() + 3.0f; y < body.getBottom() - 2.0f; y += 3.0f)
            g.drawHorizontalLine(juce::roundToInt(y), body.getX() + 4.0f, body.getRight() - 4.0f);

        // Top-down 3D studio rim highlight & bottom shadow bevel
        g.setColour(juce::Colours::white.withAlpha(0.18f));
        g.drawRoundedRectangle(body.reduced(1.0f), 9.0f, 1.4f);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.drawRoundedRectangle(body.reduced(0.5f), 10.0f, 1.5f);

        // 3. Recessed Control Panel + Lower Woven Grille Cloth
        auto inner = body.reduced(14.0f, 14.0f);
        auto ctrlR = inner.removeFromTop(inner.getHeight() * 0.43f);
        inner.removeFromTop(8.0f);
        auto grlR = inner;

        // Crisp Piping Trim around Control Panel
        g.setColour(pipingCol.withAlpha(0.85f));
        g.drawRoundedRectangle(ctrlR.expanded(2.0f), 4.0f, 2.0f);
        juce::ColourGradient faceGrad(faceTop, 0.0f, ctrlR.getY(), faceBot, 0.0f, ctrlR.getBottom(), false);
        g.setGradientFill(faceGrad);
        g.fillRoundedRectangle(ctrlR, 3.0f);
        g.setColour(juce::Colours::black.withAlpha(0.65f));
        g.drawRoundedRectangle(ctrlR, 3.0f, 1.5f);

        // Lower Grille Cloth with Authentic Diagonal Diamond Fret Pattern
        g.setColour(pipingCol.withAlpha(0.85f));
        g.drawRoundedRectangle(grlR.expanded(2.0f), 4.0f, 2.0f);
        g.setColour(grilleBg);
        g.fillRoundedRectangle(grlR, 3.0f);

        {
            juce::Graphics::ScopedSaveState clipG(g);
            g.reduceClipRegion(grlR.toNearestInt());

            // Subtle woven horizontal threads
            g.setColour(juce::Colours::black.withAlpha(0.22f));
            for (float y = grlR.getY(); y < grlR.getBottom(); y += 4.0f)
                g.drawHorizontalLine(juce::roundToInt(y), grlR.getX(), grlR.getRight());

            // Diagonal diamond fret cross-threads (signature AC30 / Boutique studio cloth!)
            const float step = (mode == AmpMode::Marshall) ? 14.0f : 26.0f;
            const float h    = grlR.getHeight();
            g.setColour(grilleThread.withAlpha(mode == AmpMode::Marshall ? 0.35f : 0.62f));
            for (float dx = -h; dx < grlR.getWidth() + h; dx += step)
            {
                g.drawLine(grlR.getX() + dx, grlR.getY(), grlR.getX() + dx + h, grlR.getBottom(), 1.3f);
                g.drawLine(grlR.getX() + dx + h, grlR.getY(), grlR.getX() + dx, grlR.getBottom(), 1.3f);
            }

            // Inner shadow around grille recess
            g.setColour(juce::Colours::black.withAlpha(0.55f));
            g.drawRect(grlR, 4.0f);

            // Signature Lantern Core Ring on NAM Head grille!
            if (mode == AmpMode::NAM)
            {
                const float r = std::min(grlR.getHeight() * 0.38f, 44.0f);
                g.setColour(PixelPalette::emeraldWill.withAlpha(0.16f));
                g.drawEllipse(grlR.getCentreX() - r, grlR.getCentreY() - r, r * 2.0f, r * 2.0f, 3.5f);
            }
        }

        // 4. Centered Riveted Metallic Brand Nameplate Plaque (hidden in NAM mode where the live .nam bar sits)
        if (mode != AmpMode::NAM)
        {
            const float pw = 176.0f, ph = 28.0f;
            auto plaque = juce::Rectangle<float>(grlR.getCentreX() - pw * 0.5f, grlR.getCentreY() - ph * 0.5f, pw, ph);
            g.setColour(juce::Colours::black.withAlpha(0.55f));
            g.fillRoundedRectangle(plaque.translated(0.0f, 2.0f), 12.0f);
            juce::ColourGradient pg(juce::Colour(0xFF282624), plaque.getX(), plaque.getY(),
                                    juce::Colour(0xFF121110), plaque.getX(), plaque.getBottom(), false);
            g.setGradientFill(pg);
            g.fillRoundedRectangle(plaque, 12.0f);
            g.setColour(cornerCol.withAlpha(0.90f));
            g.drawRoundedRectangle(plaque, 12.0f, 1.5f);

            // Tiny corner rivets
            g.fillEllipse(plaque.getX() + 8.0f, plaque.getCentreY() - 2.5f, 5.0f, 5.0f);
            g.fillEllipse(plaque.getRight() - 13.0f, plaque.getCentreY() - 2.5f, 5.0f, 5.0f);

            g.setFont(assets.makeFont(13.5f, true));
            g.setColour(juce::Colour(0xFFF3ECE0));
            g.drawText(plaqueText, plaque.reduced(16.0f, 0.0f), juce::Justification::centred, false);
        }

        // 5. Four Riveted Metallic Corner Protectors with Specular Sheen
        auto drawCorner = [&](float cx, float cy, bool rightSide, bool bottomSide)
        {
            const float cw = 26.0f;
            juce::Path p;
            const float sx = rightSide ? -1.0f : 1.0f;
            const float sy = bottomSide ? -1.0f : 1.0f;
            p.startNewSubPath(cx, cy);
            p.lineTo(cx + sx * cw, cy);
            p.lineTo(cx + sx * cw, cy + sy * 10.0f);
            p.quadraticTo(cx + sx * 10.0f, cy + sy * 10.0f, cx + sx * 10.0f, cy + sy * cw);
            p.lineTo(cx, cy + sy * cw);
            p.closeSubPath();

            juce::ColourGradient cg(cornerCol.brighter(0.25f), cx, cy, cornerCol.darker(0.35f), cx + sx * cw, cy + sy * cw, false);
            g.setGradientFill(cg);
            g.fillPath(p);
            g.setColour(juce::Colours::black.withAlpha(0.55f));
            g.strokePath(p, juce::PathStrokeType(1.1f));

            // Tiny metallic screw heads
            g.setColour(juce::Colour(0xFF3A352C));
            g.fillEllipse(cx + sx * 18.0f - 2.0f, cy + sy * 5.0f - 2.0f, 4.0f, 4.0f);
            g.fillEllipse(cx + sx * 5.0f - 2.0f, cy + sy * 18.0f - 2.0f, 4.0f, 4.0f);
        };

        drawCorner(body.getX() + 1.0f,      body.getY() + 1.0f,      false, false);
        drawCorner(body.getRight() - 1.0f,  body.getY() + 1.0f,      true,  false);
        drawCorner(body.getX() + 1.0f,      body.getBottom() - 1.0f, false, true);
        drawCorner(body.getRight() - 1.0f,  body.getBottom() - 1.0f, true,  true);
    }

    const PixelArtAssets& assets;
    AudioEngine&          audioEngine;
    RigState&             rigState;
    AmpSlotId             slotId { AmpSlotId::AmpA };

    int                   lastSyncedMode        { -1 };
    int                   cachedModelForChassis { -1 };
    int                   activeKnobCount       { 5 };
    float                 jewelPulse            { 0.0f };
    bool                  isSyncing             { false };

    juce::Rectangle<int>  headBounds;
    juce::Rectangle<int>  controlPanelBounds;
    juce::Rectangle<int>  grilleBounds;
    juce::Rectangle<int>  jewelBounds;
    juce::Image           chassisCache;

    std::array<std::unique_ptr<juce::Label>, 6>        knobLabels;
    std::array<std::unique_ptr<StudioHardwareKnob>, 6> knobs;
    juce::TextButton      sw1Button;
    juce::TextButton      sw2Button;

    juce::TextButton      namPrevBtn;
    juce::TextButton      namNextBtn;
    juce::ComboBox        namBox;
    juce::TextButton      namLoadBtn;
    juce::Array<juce::File> namFiles;
    std::unique_ptr<juce::FileChooser> fileChooser;
};

} // namespace worship
