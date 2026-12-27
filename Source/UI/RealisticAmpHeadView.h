#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include "Audio/AudioEngine.h"
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"
#include "UI/NamSetup.h"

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
    void setCustomTextFormatter(std::function<juce::String(double)> fmt,
                                std::function<double(double)> displayToRaw = {})
    {
        customTextFormatter = std::move(fmt);
        customDisplayToRaw  = std::move(displayToRaw);
    }
    void setRingColour(juce::Colour c) noexcept { ringColour = c; repaint(); }

    void mouseEnter(const juce::MouseEvent& e) override { hovering = true;  repaint(); juce::Slider::mouseEnter(e); }
    void mouseExit(const juce::MouseEvent& e)  override { hovering = false; repaint(); juce::Slider::mouseExit(e); }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!e.mods.isPopupMenu() || (customTextFormatter && !customDisplayToRaw))
        {
            dragging = true;
            repaint();
            juce::Slider::mouseDown(e);
            return;
        }
        const auto currentText = customTextFormatter
            ? customTextFormatter(getValue()).trimCharactersAtEnd("% ")
            : juce::String(getValue(), decimals);
        auto* dialog = new juce::AlertWindow("Edit value",
            juce::String(getMinimum(), decimals) + " ... " + juce::String(getMaximum(), decimals) + suffix,
            juce::MessageBoxIconType::NoIcon, this);
        dialog->addTextEditor("value", currentText);
        dialog->getTextEditor("value")->selectAll();
        dialog->addButton("Apply", 1, juce::KeyPress(juce::KeyPress::returnKey));
        dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        dialog->enterModalState(true, juce::ModalCallbackFunction::create(
            [dialog, safe = juce::Component::SafePointer<StudioHardwareKnob>(this)](int result)
            {
                if (!safe || result != 1) return;
                auto input = dialog->getTextEditorContents("value").trim().replaceCharacter(',', '.');
                auto digits = input.substring(input.startsWithChar('-') || input.startsWithChar('+') ? 1 : 0);
                const auto typed = input.getDoubleValue();
                if (digits.containsOnly("0123456789.") && digits.containsAnyOf("0123456789")
                    && digits.indexOfChar('.') == digits.lastIndexOfChar('.')
                    && typed >= safe->getMinimum() && typed <= safe->getMaximum())
                {
                    const double raw = safe->customDisplayToRaw ? safe->customDisplayToRaw(typed) : typed;
                    safe->setValue(std::clamp(raw, safe->getMinimum(), safe->getMaximum()), juce::sendNotificationSync);
                }
                else
                    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                        "Invalid value", "Enter a number within the displayed range.");
            }), true);
    }
    void mouseUp(const juce::MouseEvent& e)    override { dragging = false; repaint(); juce::Slider::mouseUp(e); }

    void paint(juce::Graphics& g) override
    {
        auto a = getLocalBounds();
        const auto accent = ringColour.getRed() > ringColour.getGreen()+30 ? LanternUI::gold : LanternUI::mint;
        auto value = a.removeFromBottom(getHeight() < 76 ? 15 : 21);
        const juce::String txt = customTextFormatter ? customTextFormatter(getValue())
                                                     : juce::String(getValue(),decimals) + suffix;
        LanternUI::dial(g,a.toFloat(),float(valueToProportionOfLength(getValue())),accent,hovering || dragging);
        g.setColour(accent);
        g.setFont(assets.makeFont(getHeight() < 76 ? 12.5f : 16.0f,true));
        g.drawFittedText(txt,value,juce::Justification::centred,1,0.7f);
    }

private:
    const PixelArtAssets& assets;
    Style        style      { Style::SkirtedAmp };
    juce::Colour ringColour { PixelPalette::emeraldMint };
    juce::String suffix;
    int          decimals   { 1 };
    std::function<juce::String(double)> customTextFormatter;
    std::function<double(double)>       customDisplayToRaw;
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
        namSetup.onClick = [this]
        {
            NamSetup::show(*this, audioEngine, rigState, slotId == AmpSlotId::AmpB ? 1 : 0,
                           [this] { syncFromState(); notifyEdited(); });
        };
        addChildComponent(namSetup);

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
        const auto lblCol = PixelPalette::textPrimary;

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
            sw1Button.setButtonText("REFERENCE");
            sw1Button.setToggleState(rigState.namReference.load(), juce::dontSendNotification);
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
        namSetup.setVisible(showNamBar);
        const bool ref = showNamBar && rigState.namReference.load();
        sw1Button.setTooltip(showNamBar ? "Both amps: raw, no post EQ, 45 Hz to 12 kHz cabs, input HPF and global EQ off" : "");
        sw2Button.setEnabled(!ref);
        if (ref) sw2Button.setToggleState(false, juce::dontSendNotification);
        for (int i = 1; i <= 3; ++i) knobs[i]->setEnabled(!ref);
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
        headBounds = getLocalBounds().reduced(16,10);
        layoutInsideHead();
    }

    void paint(juce::Graphics& g) override
    {
        if (headBounds.isEmpty()) return;
        const auto r = headBounds.toFloat();
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff133b32),r.getX(),r.getY(),
                                               juce::Colour(0xff111d22),controlPanelBounds.getX()+40.0f,r.getBottom(),false));
        g.fillRoundedRectangle(r,16);
        g.setColour(LanternUI::line);
        g.drawRoundedRectangle(r.reduced(0.6f),16,1);
        const int model = std::clamp(getModeAtomic().load(),0,4);
        static constexpr const char* names[] = { "Neural", "AC30", "Fender", "Marshall", "Fusion" };
        static constexpr const char* desc[] = { "NAM  /  Model capture", "Chime  /  Class A", "Clean  /  American", "Drive  /  British", "Lead  /  Boutique" };
        const bool on = (slotId == AmpSlotId::AmpB ? rigState.ampBEnabled : rigState.ampEnabled).load();
        auto art = headBounds.withRight(controlPanelBounds.getX()-12);
        auto left = art.reduced(24,16);
        const int y = left.getY() + std::max(0,(left.getHeight()-205)/3);
        g.setColour(on ? LanternUI::mint : LanternUI::muted);
        g.fillEllipse(jewelBounds.toFloat());
        if (on) { g.setColour(LanternUI::mint.withAlpha(0.12f+jewelPulse*0.25f)); g.fillEllipse(jewelBounds.expanded(4).toFloat()); }
        g.setColour(LanternUI::mint);
        g.setFont(assets.makeFont(14,true));
        g.drawText(slotId == AmpSlotId::AmpB ? "AMP   /   B" : "AMP   /   A", left.getX()+21,y,140,20,juce::Justification::centredLeft);
        g.setFont(assets.makeFont(37,true));
        g.setColour(PixelPalette::textPrimary);
        g.drawText(names[model],left.getX(),y+23,left.getWidth(),42,juce::Justification::centredLeft);
        g.setFont(assets.makeFont(15,false));
        g.setColour(juce::Colour(0xffb3d8ca));
        g.drawText(desc[model],left.getX(),y+67,left.getWidth(),20,juce::Justification::centredLeft);
        for (int i=0;i<18;++i)
        {
            juce::Path wave;
            const float t=i/17.0f;
            for (int j=0;j<=90;++j)
            {
                const float u=j/90.0f;
                const float x=art.getX()+10+u*(art.getWidth()-20);
                const float v=art.getBottom()-28.0f-std::min(64.0f,art.getHeight()*0.22f)
                            * std::sin(u*3.141593f)*(0.65f+0.36f*std::sin(9*u-4*t+model*0.55f))+14*t;
                if (!j) wave.startNewSubPath(x,v); else wave.lineTo(x,v);
            }
            g.setColour(LanternUI::mint.interpolatedWith(LanternUI::gold,t).withAlpha(0.46f-t*0.25f));
            g.strokePath(wave,juce::PathStrokeType(1));
        }
        g.setColour(LanternUI::line);
        g.fillRect(art.getRight(),art.getY()+18,1,art.getHeight()-36);
    }

private:
    static constexpr int kHandlePadTop = 22;

    std::atomic<int>& getModeAtomic() noexcept { return (slotId == AmpSlotId::AmpB) ? rigState.ampBMode : rigState.ampMode; }
    AmpSection&       getAmpSection() noexcept { return (slotId == AmpSlotId::AmpB) ? audioEngine.getAmpSectionB() : audioEngine.getAmpSection(); }
    void              notifyEdited()           { if (onStateEdited) onStateEdited(); }

    void layoutInsideHead()
    {
        if (headBounds.isEmpty()) return;

        const int side = std::clamp(headBounds.getWidth()/4,225,340);
        controlPanelBounds = headBounds.withTrimmedLeft(side).reduced(12,8);
        jewelBounds = {headBounds.getX()+25,headBounds.getY()+22+std::max(0,(headBounds.getHeight()-237)/3),8,8};
        auto row = controlPanelBounds;
        grilleBounds = row.removeFromBottom(namBox.isVisible() ? 42 : 0);
        if (sw1Button.isVisible() || sw2Button.isVisible())
        {
            auto col = row.removeFromRight(98).withSizeKeepingCentre(96,sw2Button.isVisible()?76:34);
            sw1Button.setBounds(col.removeFromTop(34));
            sw2Button.setBounds(col.removeFromBottom(34));
        }
        const int cnt = std::max(1,activeKnobCount);
        const int w = std::min(row.getWidth()/cnt,168);
        const int h = std::min({w-6,row.getHeight()-24,144});
        const int y = row.getCentreY()-(h+24)/2;
        for (int i=0;i<cnt;++i)
        {
            const int x=row.getCentreX()-cnt*w/2+i*w;
            knobLabels[static_cast<size_t>(i)]->setBounds(x,y,w,20);
            knobs[static_cast<size_t>(i)]->setBounds(x+(w-h)/2,y+23,h,h);
        }
        auto namBar=grilleBounds.withSizeKeepingCentre(std::min(grilleBounds.getWidth()-12,708),32);
        namPrevBtn.setBounds(namBar.removeFromLeft(30));
        namBar.removeFromLeft(4);
        namSetup.setBounds(namBar.removeFromRight(102));
        namBar.removeFromRight(4);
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
            if (idx >= 1 && idx <= 3)
            {
                (isB ? rigState.namBEqEnabled : rigState.namEqEnabled).store(true);
                sw2Button.setToggleState(true, juce::dontSendNotification);
            }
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
        if (mode == AmpMode::NAM)
        {
            rigState.namReference.store(on);
            syncFromState();
        }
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
    juce::TextButton      namSetup { "NAM SETUP" };
    juce::Array<juce::File> namFiles;
    std::unique_ptr<juce::FileChooser> fileChooser;
};

} // namespace worship
