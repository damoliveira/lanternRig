#pragma once

#include <JuceHeader.h>
#include "UI/StudioHardwareControls.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include "Audio/AudioEngine.h"
#include "Audio/AssetLibraryManager.h"
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"
#include "UI/NamSetup.h"
#include "UI/HardwareAssets.h"

namespace worship
{



/**
 * Photorealistic Boutique Tube Amp Head Centerpiece (Munizz / Neural DSP Studio Style).
 *
 * - Composites the photorealistic tolex cabinet, leather carrying handle, woven basketweave
 *   grille cloth, cream piping, and brushed champagne-gold aluminum faceplate from
 *   Assets/Hardware/amp_head_boutique.png (with model-specific finishes for NAM, AC30,
 *   Fender, Marshall, and Fusion) into an offscreen cached juce::Image -> ZERO paint() allocs!
 * - Renders real rotating 3D Chicken-Head / Skirted / Brass Plexi knobs with 0..10 dials,
 *   real 3D Chrome Mini-Toggle switches + Jewel LEDs, and live pulsing Jewel pilot lamp.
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
        : assets(artAssets),
          audioEngine(engine),
          rigState(state),
          slotId(initialSlot),
          sw1Toggle(artAssets),
          sw2Toggle(artAssets)
    {
        for (int i = 0; i < 6; ++i)
        {
            knobLabels[static_cast<size_t>(i)] = std::make_unique<juce::Label>();
            auto& lbl = *knobLabels[static_cast<size_t>(i)];
            lbl.setFont(assets.makeFont(12.8f, true));
            lbl.setColour(juce::Label::textColourId, juce::Colour(0xFF1B150D));
            lbl.setJustificationType(juce::Justification::centred);
            addAndMakeVisible(lbl);

            knobs[static_cast<size_t>(i)] = std::make_unique<StudioHardwareKnob>(assets, StudioHardwareKnob::Style::ChickenHead);
            auto& k = *knobs[static_cast<size_t>(i)];
            k.onValueChange = [this, i] { handleKnobChanged(i); };
            addAndMakeVisible(k);
        }

        sw1Toggle.setButtonText("BRIGHT");
        sw1Toggle.onClick = [this] { handleSwitch1(); };
        addChildComponent(sw1Toggle);

        sw2Toggle.setButtonText("MID BOOST");
        sw2Toggle.onClick = [this] { handleSwitch2(); };
        addChildComponent(sw2Toggle);

        // NAM Model Picker Plaque controls (shown centered inside the upper woven grille in NAM mode)
        namPrevBtn.setButtonText("<");
        namPrevBtn.setWantsKeyboardFocus(false);
        namPrevBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF14181E));
        namPrevBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
        namPrevBtn.onClick = [this] { stepNamModel(-1); };
        addChildComponent(namPrevBtn);

        namNextBtn.setButtonText(">");
        namNextBtn.setWantsKeyboardFocus(false);
        namNextBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF14181E));
        namNextBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
        namNextBtn.onClick = [this] { stepNamModel(+1); };
        addChildComponent(namNextBtn);

        namBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF101317));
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
        namLoadBtn.setColour(juce::TextButton::buttonColourId, LanternUI::mint);
        namLoadBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textDarkInk);
        namLoadBtn.onClick = [this] { browseNamFile(); };
        addChildComponent(namLoadBtn);

        namSetup.setWantsKeyboardFocus(false);
        namSetup.setTooltip("Open NAM Setup (Reference mode, Raw/Normalized/Calibrated & interface dBu).");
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

        // Authentic per-amp faceplate ink & 3D knob style
        const bool lightGoldFace = (mode == AmpMode::NAM || mode == AmpMode::Marshall || mode == AmpMode::Fusion);
        const auto knobStyle = (mode == AmpMode::AC30)     ? StudioHardwareKnob::Style::ChickenHeadIvory
                             : (mode == AmpMode::Fender)   ? StudioHardwareKnob::Style::SkirtedAmp
                             : (mode == AmpMode::Marshall) ? StudioHardwareKnob::Style::ChickenHead
                             : (mode == AmpMode::Fusion)   ? StudioHardwareKnob::Style::ChickenHead
                                                           : StudioHardwareKnob::Style::ChickenHead;
        const auto lblCol  = lightGoldFace ? juce::Colour(0xFF1A140B) : juce::Colour(0xFFECEFF3);
        const auto dialCol = lightGoldFace ? juce::Colour(0xFF21190E) : juce::Colour(0xFFD5DCE3);

        sw1Toggle.setDarkFaceplateText(lightGoldFace);
        sw2Toggle.setDarkFaceplateText(lightGoldFace);
        sw1Toggle.setLedColour(mode == AmpMode::NAM ? LanternUI::mint : juce::Colour(0xFFDC2626));
        sw2Toggle.setLedColour(mode == AmpMode::Fusion ? juce::Colour(0xFFF59E0B) : juce::Colour(0xFFDC2626));

        auto cfg = [&](int idx, const juce::String& name, double lo, double hi, double val, double def, const juce::String& suf, int dec)
        {
            knobLabels[static_cast<size_t>(idx)]->setVisible(true);
            knobLabels[static_cast<size_t>(idx)]->setText(name, juce::dontSendNotification);
            knobLabels[static_cast<size_t>(idx)]->setColour(juce::Label::textColourId, lblCol);
            auto& k = *knobs[static_cast<size_t>(idx)];
            k.setVisible(true);
            k.setStyle(knobStyle);
            k.setDialInkColour(dialCol);
            k.setShowScaleNumbers(true);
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

            sw1Toggle.setVisible(true);
            sw1Toggle.setButtonText("REF");
            sw1Toggle.setToggleState(rigState.namReference.load(), juce::dontSendNotification);
            sw2Toggle.setVisible(true);
            sw2Toggle.setButtonText("POST EQ");
            sw2Toggle.setToggleState((isB ? rigState.namBEqEnabled : rigState.namEqEnabled).load(), juce::dontSendNotification);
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
            sw1Toggle.setVisible(false);
            sw2Toggle.setVisible(false);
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
            sw1Toggle.setVisible(true);
            sw1Toggle.setButtonText("BRIGHT");
            sw1Toggle.setToggleState((isB ? rigState.ampBBright : rigState.ampBright).load(), juce::dontSendNotification);
            sw2Toggle.setVisible(false);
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
            sw1Toggle.setVisible(isFusion);
            sw2Toggle.setVisible(isFusion);
            if (isFusion)
            {
                const bool rock = (isB ? rigState.ampBFusionRock : rigState.ampFusionRock).load();
                sw1Toggle.setButtonText(rock ? "ROCK" : "JAZZ");
                sw1Toggle.setToggleState(rock, juce::dontSendNotification);
                sw2Toggle.setButtonText("MID BOOST");
                sw2Toggle.setToggleState((isB ? rigState.ampBFusionMidBoost : rigState.ampFusionMidBoost).load(), juce::dontSendNotification);
            }
        }

        const bool showNamBar = (mode == AmpMode::NAM);
        namPrevBtn.setVisible(showNamBar);
        namNextBtn.setVisible(showNamBar);
        namBox.setVisible(showNamBar);
        namLoadBtn.setVisible(showNamBar);
        namSetup.setVisible(showNamBar);
        const bool ref = showNamBar && rigState.namReference.load();
        sw1Toggle.setTooltip(showNamBar ? "Reference mode: raw capture without post EQ, HPF/Cab cuts or Global EQ." : "Toggle amp voicing switch.");
        sw2Toggle.setTooltip(showNamBar ? "Engage post-NAM 3-band Bass/Mid/Treble tone stack." : "Engage vocal midrange Preamp Boost (PAB).");
        sw2Toggle.setEnabled(!ref);
        if (ref) sw2Toggle.setToggleState(false, juce::dontSendNotification);
        for (int i = 1; i <= 3; ++i) knobs[static_cast<size_t>(i)]->setEnabled(!ref);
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
        const int maxHeadW = std::min(getWidth() - 20, 1080);
        const int headH    = std::max(180, getHeight() - kHandlePadTop - 6);
        headBounds = juce::Rectangle<int>(
            (getWidth() - maxHeadW) / 2,
            kHandlePadTop,
            maxHeadW,
            headH);
        cachedModelForChassis = -1;
        layoutInsideHead();
    }

    void paint(juce::Graphics& g) override
    {
        if (headBounds.isEmpty())
            return;

        const int model = std::clamp(getModeAtomic().load(std::memory_order_relaxed), 0, 4);
        ensureChassisCache(model);

        if (chassisCache.isValid())
        {
            g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
            g.drawImageAt(chassisCache, headBounds.getX(), headBounds.getY() - kHandlePadTop);
        }

        // Live pulsing Jewel Pilot Lamp on the control faceplate
        const bool on = (slotId == AmpSlotId::AmpB ? rigState.ampBEnabled : rigState.ampEnabled).load(std::memory_order_relaxed);
        drawJewelLamp(g, jewelBounds.toFloat(), on, static_cast<AmpMode>(model));
    }

private:
    static constexpr int kHandlePadTop = 20;

    std::atomic<int>& getModeAtomic() noexcept { return (slotId == AmpSlotId::AmpB) ? rigState.ampBMode : rigState.ampMode; }
    AmpSection&       getAmpSection() noexcept { return (slotId == AmpSlotId::AmpB) ? audioEngine.getAmpSectionB() : audioEngine.getAmpSection(); }
    void              notifyEdited()           { if (onStateEdited) onStateEdited(); }

    void layoutInsideHead()
    {
        if (headBounds.isEmpty())
            return;

        // Proportions matching our photorealistic amp head layout:
        // Upper 38% = woven grille cloth (brand badge + NAM bar)
        // Lower 56% = spacious brushed-gold / black / bronze control faceplate (switches + Chicken-Head knobs!)
        auto inner = headBounds.reduced(18, 12);
        const int grilleH = std::clamp(static_cast<int>(inner.getHeight() * 0.36f), 58, 108);
        grilleBounds = inner.removeFromTop(grilleH);
        inner.removeFromTop(10);
        controlPanelBounds = inner.reduced(10, 4);

        // Jewel pilot lamp on far left of faceplate
        jewelBounds = juce::Rectangle<int>(controlPanelBounds.getX() + 14,
                                           controlPanelBounds.getCentreY() - 7,
                                           14, 14);

        auto panelWork = controlPanelBounds.withTrimmedLeft(38).withTrimmedRight(10);

        // Top mini-toggle switch strip inside faceplate (just like Munizz BOG RED!)
        const bool hasSwitches = sw1Toggle.isVisible() || sw2Toggle.isVisible();
        if (hasSwitches)
        {
            auto swRow = panelWork.removeFromTop(24);
            const int swW = 108;
            if (sw1Toggle.isVisible() && sw2Toggle.isVisible())
            {
                const int totalW = swW * 2 + 24;
                auto centered = swRow.withSizeKeepingCentre(totalW, 24);
                sw1Toggle.setBounds(centered.removeFromLeft(swW));
                centered.removeFromLeft(24);
                sw2Toggle.setBounds(centered);
            }
            else if (sw1Toggle.isVisible())
            {
                sw1Toggle.setBounds(swRow.withSizeKeepingCentre(swW, 24));
            }
            else if (sw2Toggle.isVisible())
            {
                sw2Toggle.setBounds(swRow.withSizeKeepingCentre(swW, 24));
            }
            panelWork.removeFromTop(2);
        }

        // Knobs row across the faceplate
        const int cnt = std::max(1, activeKnobCount);
        const int slotW = std::min(panelWork.getWidth() / cnt, 134);
        const int knobSide = std::clamp(std::min(slotW - 4, panelWork.getHeight() - 18), 54, 102);
        const int rowY = panelWork.getCentreY() - (knobSide + 18) / 2;
        const int startX = panelWork.getCentreX() - (cnt * slotW) / 2;

        for (int i = 0; i < cnt; ++i)
        {
            const int x = startX + i * slotW;
            knobLabels[static_cast<size_t>(i)]->setBounds(x, rowY, slotW, 17);
            knobs[static_cast<size_t>(i)]->setBounds(x + (slotW - knobSide) / 2, rowY + 17, knobSide, knobSide);
        }

        // NAM capture selector centered cleanly inside the woven grille when NAM mode is active
        auto namBar = grilleBounds.withSizeKeepingCentre(std::min(grilleBounds.getWidth() - 28, 660), 30);
        namPrevBtn.setBounds(namBar.removeFromLeft(28));
        namBar.removeFromLeft(4);
        namSetup.setBounds(namBar.removeFromRight(96));
        namBar.removeFromRight(4);
        namLoadBtn.setBounds(namBar.removeFromRight(90));
        namBar.removeFromRight(4);
        namNextBtn.setBounds(namBar.removeFromRight(28));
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
                sw2Toggle.setToggleState(true, juce::dontSendNotification);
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
        const bool on = sw1Toggle.getToggleState();
        if (mode == AmpMode::NAM)
        {
            rigState.namReference.store(on);
            syncFromState();
        }
        else if (mode == AmpMode::Fender) (isB ? rigState.ampBBright    : rigState.ampBright).store(on, std::memory_order_relaxed);
        else if (mode == AmpMode::Fusion)
        {
            (isB ? rigState.ampBFusionRock : rigState.ampFusionRock).store(on, std::memory_order_relaxed);
            sw1Toggle.setButtonText(on ? "ROCK" : "JAZZ");
        }
        notifyEdited();
    }

    void handleSwitch2()
    {
        if (isSyncing) return;
        const bool isB = (slotId == AmpSlotId::AmpB);
        const auto mode = static_cast<AmpMode>(std::clamp(getModeAtomic().load(std::memory_order_relaxed), 0, 4));
        const bool on = sw2Toggle.getToggleState();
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
        const juce::Colour litCol = (mode == AmpMode::NAM)      ? LanternUI::mint
                                  : (mode == AmpMode::AC30)     ? juce::Colour(0xFFFFA526)
                                  : (mode == AmpMode::Fender)   ? juce::Colour(0xFFEF4444)
                                  : (mode == AmpMode::Marshall) ? juce::Colour(0xFFEF4444)
                                                                : juce::Colour(0xFF38BDF8);
        // Faceted chrome bezel
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillEllipse(r.expanded(2.5f).translated(1.0f, 1.5f));
        juce::ColourGradient bz(juce::Colour(0xFFE5EAEE), r.getX(), r.getY(),
                                juce::Colour(0xFF4C555E), r.getRight(), r.getBottom(), false);
        g.setGradientFill(bz);
        g.fillEllipse(r.expanded(2.4f));
        g.setColour(juce::Colour(0xFF1A1E22));
        g.fillEllipse(r.expanded(0.6f));

        if (on)
        {
            const float gAlpha = 0.25f + 0.30f * jewelPulse;
            g.setColour(litCol.withAlpha(gAlpha));
            g.fillEllipse(r.expanded(7.0f));
            juce::ColourGradient jg(litCol.brighter(0.65f), r.getCentreX() - 2.0f, r.getCentreY() - 2.0f,
                                    litCol.darker(0.35f), r.getRight(), r.getBottom(), true);
            g.setGradientFill(jg);
            g.fillEllipse(r);
            g.setColour(juce::Colours::white.withAlpha(0.85f));
            g.fillEllipse(r.getX() + r.getWidth() * 0.24f, r.getY() + r.getHeight() * 0.20f, 4.0f, 3.0f);
        }
        else
        {
            g.setColour(litCol.darker(0.78f));
            g.fillEllipse(r);
        }
    }

    // =========================================================================
    // Offscreen Photorealistic Amp Head Baker (uses real Assets/Hardware PNG!)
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
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);

        const auto mode = static_cast<AmpMode>(modeInt);
        const auto& photo = HardwareAssets::getCachedImage("amp_head_boutique.png");

        const juce::Rectangle<float> body(0.0f, static_cast<float>(kHandlePadTop),
                                          static_cast<float>(cacheW), static_cast<float>(headBounds.getHeight()));

        // Local coordinates matching layoutInsideHead() relative to (headBounds.x, headBounds.y - kHandlePadTop)
        const auto toLocal = [&](juce::Rectangle<int> r) -> juce::Rectangle<float>
        {
            return r.translated(-headBounds.getX(), -(headBounds.getY() - kHandlePadTop)).toFloat();
        };
        const auto grlR  = toLocal(grilleBounds);
        const auto ctrlR = toLocal(controlPanelBounds);

        // Per-amp finish palette
        juce::Colour tolexTint, grilleTint, faceTint, pipingCol, badgeBg, badgeBorder;
        juce::String brandMain, brandSub;
        float faceTintAlpha = 0.0f;

        switch (mode)
        {
            case AmpMode::AC30:
                tolexTint     = juce::Colour(0xFF7B3314);
                grilleTint    = juce::Colour(0xFF4A160B);
                faceTint      = juce::Colour(0xFF1D1715);
                faceTintAlpha = 0.86f;
                pipingCol     = juce::Colour(0xFFEBD9B7);
                badgeBg       = juce::Colour(0xFF5A1612);
                badgeBorder   = juce::Colour(0xFFD9B97A);
                brandMain     = "Lantern";
                brandSub      = "AC30  TOP BOOST";
                break;

            case AmpMode::Fender:
                tolexTint     = juce::Colour(0xFF1A1E24);
                grilleTint    = juce::Colour(0xFF3E4752);
                faceTint      = juce::Colour(0xFF15191F);
                faceTintAlpha = 0.88f;
                pipingCol     = juce::Colour(0xFFD8E0E8);
                badgeBg       = juce::Colour(0xFF1C222A);
                badgeBorder   = juce::Colour(0xFFC5CFD8);
                brandMain     = "Lantern";
                brandSub      = "BLACKFACE  REVERB";
                break;

            case AmpMode::Marshall:
                tolexTint     = juce::Colour(0xFF18191B);
                grilleTint    = juce::Colour(0xFF2A241E);
                faceTint      = juce::Colour(0xFFD6A84A);
                faceTintAlpha = 0.24f;
                pipingCol     = juce::Colour(0xFFE4C98A);
                badgeBg       = juce::Colour(0xFF6B1A16);
                badgeBorder   = juce::Colour(0xFFE8D39E);
                brandMain     = "Lantern";
                brandSub      = "PLEXI  LEAD";
                break;

            case AmpMode::Fusion:
                tolexTint     = juce::Colour(0xFF1A2535);
                grilleTint    = juce::Colour(0xFF283040);
                faceTint      = juce::Colour(0xFFC9A66B);
                faceTintAlpha = 0.16f;
                pipingCol     = juce::Colour(0xFFE2CDA3);
                badgeBg       = juce::Colour(0xFF241B3E);
                badgeBorder   = juce::Colour(0xFFD8BC88);
                brandMain     = "Lantern";
                brandSub      = "FUSION  ODS";
                break;

            case AmpMode::NAM:
            default:
                tolexTint     = juce::Colour(0xFF12161A);
                grilleTint    = juce::Colour(0xFF1E2428);
                faceTint      = juce::Colour(0xFFD2B275);
                faceTintAlpha = 0.10f;
                pipingCol     = juce::Colour(0xFFE5D4AE);
                badgeBg       = juce::Colour(0xFF5A1612);
                badgeBorder   = juce::Colour(0xFFE5D4AE);
                brandMain     = "Lantern";
                brandSub      = (slotId == AmpSlotId::AmpB) ? "NAM  AMP B" : "NAM  NEURAL";
                break;
        }

        // 1. Leather Carrying Handle (sourced directly from photorealistic amp_head_boutique.png top strip!)
        if (photo.isValid())
        {
            const int pw = photo.getWidth();
            const int ph = photo.getHeight();
            const int handleSrcH = juce::roundToInt(ph * 0.135f);
            const int handleDrawW = std::min(cacheW, juce::roundToInt(static_cast<float>(cacheW) * 0.72f));
            g.drawImage(photo,
                        (cacheW - handleDrawW) / 2, 0, handleDrawW, kHandlePadTop + 5,
                        pw / 8, 0, pw * 3 / 4, handleSrcH);
        }
        else
        {
            const float hw = std::min(body.getWidth() * 0.28f, 180.0f);
            const float hx = body.getCentreX() - hw * 0.5f;
            juce::Path strap;
            strap.startNewSubPath(hx, body.getY() - 2.0f);
            strap.quadraticTo(body.getCentreX(), body.getY() - 20.0f, hx + hw, body.getY() - 2.0f);
            g.setColour(juce::Colour(0xFF1E1A18));
            g.strokePath(strap, juce::PathStrokeType(7.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 2. Outer Pebble-Grain Tolex Cabinet Body (composited from photorealistic tolex photo!)
        {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path bodyClip;
            bodyClip.addRoundedRectangle(body, 11.0f);
            g.reduceClipRegion(bodyClip);

            if (photo.isValid())
            {
                const int pw = photo.getWidth();
                const int ph = photo.getHeight();
                // Draw cabinet outer frame texture
                g.drawImage(photo,
                            juce::roundToInt(body.getX()), juce::roundToInt(body.getY()),
                            juce::roundToInt(body.getWidth()), juce::roundToInt(body.getHeight()),
                            0, juce::roundToInt(ph * 0.115f), pw, juce::roundToInt(ph * 0.885f));
                if (mode == AmpMode::AC30 || mode == AmpMode::Fusion)
                {
                    g.setColour(tolexTint.withAlpha(mode == AmpMode::AC30 ? 0.55f : 0.35f));
                    g.fillRect(body);
                }
            }
            else
            {
                juce::ColourGradient sg(tolexTint.brighter(0.15f), 0.0f, body.getY(),
                                        tolexTint.darker(0.45f), 0.0f, body.getBottom(), false);
                g.setGradientFill(sg);
                g.fillRect(body);
            }

            // Crisp studio rim highlight & dark outer bevel
            g.setColour(juce::Colours::white.withAlpha(0.16f));
            g.drawRoundedRectangle(body.reduced(1.2f), 10.0f, 1.5f);
            g.setColour(juce::Colours::black.withAlpha(0.75f));
            g.drawRoundedRectangle(body.reduced(0.5f), 11.0f, 1.5f);
        }

        // 3. Upper Woven Basketweave Grille Cloth Window + Cream Piping
        {
            g.setColour(juce::Colours::black.withAlpha(0.70f));
            g.fillRoundedRectangle(grlR.expanded(3.5f), 5.0f);
            g.setColour(pipingCol.withAlpha(0.92f));
            g.drawRoundedRectangle(grlR.expanded(2.0f), 4.5f, 2.2f);

            juce::Graphics::ScopedSaveState ss(g);
            juce::Path grlClip;
            grlClip.addRoundedRectangle(grlR, 3.0f);
            g.reduceClipRegion(grlClip);

            if (photo.isValid())
            {
                const int pw = photo.getWidth();
                const int ph = photo.getHeight();
                // Exact clean woven basketweave grille cloth patch from amp_head_boutique.png!
                g.drawImage(photo,
                            juce::roundToInt(grlR.getX()), juce::roundToInt(grlR.getY()),
                            juce::roundToInt(grlR.getWidth()), juce::roundToInt(grlR.getHeight()),
                            juce::roundToInt(pw * 0.055f), juce::roundToInt(ph * 0.175f),
                            juce::roundToInt(pw * 0.89f), juce::roundToInt(ph * 0.385f));
                if (mode == AmpMode::AC30 || mode == AmpMode::Fender)
                {
                    g.setColour(grilleTint.withAlpha(mode == AmpMode::AC30 ? 0.52f : 0.45f));
                    g.fillRect(grlR);
                }
            }
            else
            {
                g.setColour(grilleTint);
                g.fillRect(grlR);
            }

            // Recessed inner shadow around grille cloth
            juce::ColourGradient topSh(juce::Colours::black.withAlpha(0.58f), 0.0f, grlR.getY(),
                                       juce::Colours::transparentBlack, 0.0f, grlR.getY() + 14.0f, false);
            g.setGradientFill(topSh);
            g.fillRect(grlR.withHeight(14.0f));
            g.setColour(juce::Colours::black.withAlpha(0.65f));
            g.drawRoundedRectangle(grlR, 3.0f, 2.0f);
        }

        // 4. Classic Boutique Script Nameplate + Sub-Plaque centered on Grille (non-NAM models)
        if (mode != AmpMode::NAM)
        {
            const float cx = grlR.getCentreX();
            const float cy = grlR.getCentreY();
            // Script title with drop shadow (like Munizz BOG RED!)
            auto scriptFont = juce::Font(juce::FontOptions("Georgia", std::clamp(grlR.getHeight() * 0.48f, 22.0f, 36.0f),
                                                           juce::Font::bold | juce::Font::italic));
            g.setFont(scriptFont);
            g.setColour(juce::Colours::black.withAlpha(0.78f));
            g.drawText(brandMain, juce::Rectangle<float>(cx - 120.0f, cy - grlR.getHeight() * 0.44f + 2.0f, 240.0f, grlR.getHeight() * 0.55f).toNearestInt(),
                       juce::Justification::centred, false);
            g.setColour(juce::Colour(0xFFF5ECD8));
            g.drawText(brandMain, juce::Rectangle<float>(cx - 120.0f, cy - grlR.getHeight() * 0.44f, 240.0f, grlR.getHeight() * 0.55f).toNearestInt(),
                       juce::Justification::centred, false);

            // Riveted oval sub-plaque underneath
            const float pw = 164.0f, ph = 20.0f;
            auto plaque = juce::Rectangle<float>(cx - pw * 0.5f, cy + grlR.getHeight() * 0.14f, pw, ph);
            g.setColour(juce::Colours::black.withAlpha(0.65f));
            g.fillRoundedRectangle(plaque.translated(0.0f, 1.5f), 9.0f);
            g.setColour(badgeBg);
            g.fillRoundedRectangle(plaque, 9.0f);
            g.setColour(badgeBorder);
            g.drawRoundedRectangle(plaque, 9.0f, 1.4f);
            g.fillEllipse(plaque.getX() + 6.0f, plaque.getCentreY() - 2.0f, 4.0f, 4.0f);
            g.fillEllipse(plaque.getRight() - 10.0f, plaque.getCentreY() - 2.0f, 4.0f, 4.0f);
            g.setFont(assets.makeMonoFont(10.8f, true));
            g.setColour(juce::Colour(0xFFF6EFE0));
            g.drawText(brandSub, plaque.reduced(12.0f, 0.0f).toNearestInt(), juce::Justification::centred, false);
        }

        // 5. Recessed Lower Brushed-Gold / Black / Bronze Aluminum Control Faceplate
        {
            g.setColour(juce::Colours::black.withAlpha(0.80f));
            g.fillRoundedRectangle(ctrlR.expanded(3.0f), 5.0f);

            juce::Graphics::ScopedSaveState ss(g);
            juce::Path ctrlClip;
            ctrlClip.addRoundedRectangle(ctrlR, 3.5f);
            g.reduceClipRegion(ctrlClip);

            if (photo.isValid())
            {
                const int pw = photo.getWidth();
                const int ph = photo.getHeight();
                // Exact clean horizontal brushed champagne-gold aluminum texture from amp_head_boutique.png!
                g.drawImage(photo,
                            juce::roundToInt(ctrlR.getX()), juce::roundToInt(ctrlR.getY()),
                            juce::roundToInt(ctrlR.getWidth()), juce::roundToInt(ctrlR.getHeight()),
                            juce::roundToInt(pw * 0.11f), juce::roundToInt(ph * 0.73f),
                            juce::roundToInt(pw * 0.78f), juce::roundToInt(ph * 0.18f));
                if (faceTintAlpha > 0.01f)
                {
                    g.setColour(faceTint.withAlpha(faceTintAlpha));
                    g.fillRect(ctrlR);
                }
            }
            else
            {
                juce::ColourGradient fg(juce::Colour(0xFFDAB870), 0.0f, ctrlR.getY(),
                                        juce::Colour(0xFFAC8842), 0.0f, ctrlR.getBottom(), false);
                g.setGradientFill(fg);
                g.fillRect(ctrlR);
            }

            // Realistic overhead recessed shadow along top of control faceplate
            juce::ColourGradient faceSh(juce::Colours::black.withAlpha(0.45f), 0.0f, ctrlR.getY(),
                                        juce::Colours::transparentBlack, 0.0f, ctrlR.getY() + 12.0f, false);
            g.setGradientFill(faceSh);
            g.fillRect(ctrlR.withHeight(12.0f));
            g.setColour(juce::Colours::black.withAlpha(0.70f));
            g.drawRoundedRectangle(ctrlR, 3.5f, 1.6f);

            // Subtle engraved slot tag ("AMP A" / "AMP B") at bottom-left of faceplate
            const bool lightGold = (mode == AmpMode::NAM || mode == AmpMode::Marshall || mode == AmpMode::Fusion);
            g.setFont(assets.makeMonoFont(9.5f, true));
            g.setColour((lightGold ? juce::Colour(0xFF281F12) : juce::Colour(0xFFAAB4BF)).withAlpha(0.75f));
            g.drawText(slotId == AmpSlotId::AmpB ? "AMP B" : "AMP A",
                       juce::Rectangle<float>(ctrlR.getX() + 6.0f, ctrlR.getBottom() - 16.0f, 44.0f, 13.0f).toNearestInt(),
                       juce::Justification::centredLeft, false);
        }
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
    ChromeMiniToggle      sw1Toggle;
    ChromeMiniToggle      sw2Toggle;

    juce::TextButton      namPrevBtn;
    juce::TextButton      namNextBtn;
    juce::ComboBox        namBox;
    juce::TextButton      namLoadBtn;
    juce::TextButton      namSetup { "NAM SETUP" };
    juce::Array<juce::File> namFiles;
    std::unique_ptr<juce::FileChooser> fileChooser;
};

} // namespace worship
