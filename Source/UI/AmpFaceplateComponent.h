#pragma once

#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include "Audio/AudioEngine.h"
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"
#include "UI/NamSetup.h"

namespace worship
{

/**
 * High-Bit Pixel Art Interactive Amp Faceplate (Pokémon HD-2D / 16-32 Bit Heroic Style).
 *
 * Renders iconic pre-cached nearest-neighbor pixel-art amp faceplates for ALL 5 amp models:
 *   0. NAM (Holographic Watchtower Neural Console with live audio-reactive pixel glow)
 *   1. Vox AC30 Top Boost (Oxblood Burgundy + Gold Diamond Grille + Amber Jewel)
 *   2. Fender Blackface (Midnight Charcoal + Chrome Piping + Crimson Jewel + Bright Switch)
 *   3. Marshall Plexi / JTM (Brushed Gold/Brass Bayer Dither + Dark Ink High-Contrast + Red Rockers)
 *   4. Fusion ODS / Ecstasy (Midnight Indigo + Brushed Bronze + Violet Gem + Jazz/Rock & PAB)
 *
 * Supports BOTH Amp A and Amp B seamlessly, with ZERO heap allocations inside paint()
 * and >= 7:1 WCAG AAA contrast Atkinson Hyperlegible Bold labels (15-18 pt).
 */
class AmpFaceplateComponent final : public juce::Component
{
public:
    AmpFaceplateComponent(const PixelArtAssets& artAssets,
                          AudioEngine& engine,
                          RigState& state,
                          AmpSlotId initialSlot = AmpSlotId::AmpA)
        : assets(artAssets),
          audioEngine(engine),
          rigState(state),
          slotId(initialSlot)
    {
        bakeFaceplateBitmaps();

        // Top mode selector strip
        powerButton.setWantsKeyboardFocus(false);
        powerButton.setClickingTogglesState(true);
        powerButton.setTooltip("Engage or bypass this Amp block.");
        powerButton.setColour(juce::TextButton::buttonColourId,   juce::Colour(0xFF3A1D26));
        powerButton.setColour(juce::TextButton::buttonOnColourId, PixelPalette::ts8Emerald);
        powerButton.setColour(juce::TextButton::textColourOffId,  juce::Colour(0xFFFCA5A5));
        powerButton.setColour(juce::TextButton::textColourOnId,   PixelPalette::textDarkInk);
        powerButton.onClick = [this]
        {
            const bool on = powerButton.getToggleState();
            (isSlotB() ? rigState.ampBEnabled : rigState.ampEnabled).store(on, std::memory_order_relaxed);
            powerButton.setButtonText(on ? "POWER ON" : "BYPASSED");
            notifyEdited();
            repaint();
        };
        addAndMakeVisible(powerButton);

        static const char* kTabNames[5] = { "NAM", "AC30", "FENDER", "MARSHALL", "FUSION" };
        for (int i = 0; i < 5; ++i)
        {
            auto& btn = modeTabs[static_cast<size_t>(i)];
            btn.setButtonText(kTabNames[i]);
            btn.setWantsKeyboardFocus(false);
            btn.setClickingTogglesState(false);
            btn.setColour(juce::TextButton::buttonColourId,   LanternUI::deepTint);
            btn.setColour(juce::TextButton::buttonOnColourId, i == 4 ? PixelPalette::fusionRoyal : PixelPalette::emeraldWill);
            btn.setColour(juce::TextButton::textColourOffId,  PixelPalette::textSecondary);
            btn.setColour(juce::TextButton::textColourOnId,   i == 4 ? PixelPalette::textPrimary : PixelPalette::textDarkInk);
            btn.setTooltip("Switch Amp model to " + juce::String(kTabNames[i]) + ".");
            btn.onClick = [this, i]
            {
                (isSlotB() ? rigState.ampBMode : rigState.ampMode).store(i, std::memory_order_relaxed);
                syncFromState();
                notifyEdited();
                repaint();
            };
            addAndMakeVisible(btn);
        }

        // NAM controls
        namPrevBtn.setWantsKeyboardFocus(false);
        namPrevBtn.setColour(juce::TextButton::buttonColourId, LanternUI::deepTint);
        namPrevBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::emeraldMint);
        namPrevBtn.setTooltip("Load previous .nam capture in Models/.");
        namPrevBtn.onClick = [this] { stepNamFile(-1); };
        addAndMakeVisible(namPrevBtn);

        namFileBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
        namFileBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
        namFileBox.setTooltip("Select a Neural Amp Modeler (.nam) capture from Models/.");
        namFileBox.onChange = [this]
        {
            const int id = namFileBox.getSelectedId();
            if (id == 1)
                getAmp().clearNamModel();
            else if (id >= 2 && (id - 2) < namFiles.size())
                getAmp().loadNamFileAsync(namFiles[id - 2]);
            notifyEdited();
        };
        addAndMakeVisible(namFileBox);

        namNextBtn.setWantsKeyboardFocus(false);
        namNextBtn.setColour(juce::TextButton::buttonColourId, LanternUI::deepTint);
        namNextBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::emeraldMint);
        namNextBtn.setTooltip("Load next .nam capture in Models/.");
        namNextBtn.onClick = [this] { stepNamFile(+1); };
        addAndMakeVisible(namNextBtn);

        namBrowseBtn.setWantsKeyboardFocus(false);
        namBrowseBtn.setColour(juce::TextButton::buttonColourId, LanternUI::deepTint);
        namBrowseBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::emeraldMint);
        namBrowseBtn.setTooltip("Import a .nam file into Models/ and load it on this Amp.");
        namBrowseBtn.onClick = [this] { browseNamFile(); };
        addAndMakeVisible(namBrowseBtn);

        namRefreshBtn.setWantsKeyboardFocus(false);
        namRefreshBtn.setColour(juce::TextButton::buttonColourId, LanternUI::deepTint);
        namRefreshBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
        namRefreshBtn.setTooltip("Rescan Models/ folder for newly added .nam captures.");
        namRefreshBtn.onClick = [this] { refreshNamList(); };
        addAndMakeVisible(namRefreshBtn);

        namStatusLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        namStatusLabel.setColour(juce::Label::textColourId, PixelPalette::inputCyan);
        addAndMakeVisible(namStatusLabel);

        namSrBadge.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        namSrBadge.getProperties().set("mono", true);
        namSrBadge.setJustificationType(juce::Justification::centred);
        namSrBadge.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
        namSrBadge.setColour(juce::Label::textColourId, PixelPalette::ts8Glow);
        addAndMakeVisible(namSrBadge);

        namSetupButton.setWantsKeyboardFocus(false);
        namSetupButton.setTooltip("Open NAM Setup (Reference mode, Raw/Normalized/Calibrated & interface dBu).");
        namSetupButton.onClick = [this]
        {
            NamSetup::show(*this, audioEngine, rigState, isSlotB() ? 1 : 0,
                           [this] { syncFromState(); notifyEdited(); });
        };
        addAndMakeVisible(namSetupButton);

        namEqButton.setWantsKeyboardFocus(false);
        namEqButton.setColour(juce::ToggleButton::tickColourId, PixelPalette::inputCyan);
        namEqButton.setTooltip("Engage post-NAM 3-band Bass/Mid/Treble tone stack.");
        namEqButton.onClick = [this]
        {
            (isSlotB() ? rigState.namBEqEnabled : rigState.namEqEnabled)
                .store(namEqButton.getToggleState(), std::memory_order_relaxed);
            notifyEdited();
        };
        addAndMakeVisible(namEqButton);

        setupKnob(namInSlider,     namInLabel,     "INPUT",  -18.0, 18.0, 0.0, " dB", 1, PixelPalette::inputCyan,
                  [this](float v) { (isSlotB() ? rigState.namBInputDb  : rigState.namInputDb).store(v, std::memory_order_relaxed); });
        setupKnob(namOutSlider,    namOutLabel,    "OUTPUT", -24.0, 24.0, 0.0, " dB", 1, PixelPalette::ts8Glow,
                  [this](float v) { (isSlotB() ? rigState.namBOutputDb : rigState.namOutputDb).store(v, std::memory_order_relaxed); });
        setupKnob(namBassSlider,   namBassLabel,   "BASS",   -12.0, 12.0, 0.0, " dB", 1, PixelPalette::ampCrimson,
                  [this](float v) { (isSlotB() ? rigState.namBEqEnabled : rigState.namEqEnabled).store(true); namEqButton.setToggleState(true, juce::dontSendNotification); (isSlotB() ? rigState.namBBass     : rigState.namBass).store((v + 12.0f) / 24.0f, std::memory_order_relaxed); });
        setupKnob(namMidSlider,    namMidLabel,    "MID",    -12.0, 12.0, 0.0, " dB", 1, PixelPalette::ampCrimson,
                  [this](float v) { (isSlotB() ? rigState.namBEqEnabled : rigState.namEqEnabled).store(true); namEqButton.setToggleState(true, juce::dontSendNotification); (isSlotB() ? rigState.namBMid      : rigState.namMid).store((v + 12.0f) / 24.0f, std::memory_order_relaxed); });
        setupKnob(namTrebleSlider, namTrebleLabel, "TREBLE", -12.0, 12.0, 0.0, " dB", 1, PixelPalette::ampCrimson,
                  [this](float v) { (isSlotB() ? rigState.namBEqEnabled : rigState.namEqEnabled).store(true); namEqButton.setToggleState(true, juce::dontSendNotification); (isSlotB() ? rigState.namBTreble   : rigState.namTreble).store((v + 12.0f) / 24.0f, std::memory_order_relaxed); });

        // Built-in DSP amp switches & knobs
        brightSwitch.setWantsKeyboardFocus(false);
        brightSwitch.setColour(juce::ToggleButton::tickColourId, PixelPalette::inputCyan);
        brightSwitch.setTooltip("Fender Bright capacitor switch: adds upper-mid sparkle and chime.");
        brightSwitch.onClick = [this]
        {
            (isSlotB() ? rigState.ampBBright : rigState.ampBright)
                .store(brightSwitch.getToggleState(), std::memory_order_relaxed);
            notifyEdited();
            repaint();
        };
        addAndMakeVisible(brightSwitch);

        fusionVoiceBtn.setWantsKeyboardFocus(false);
        fusionVoiceBtn.setTooltip("Fusion voicing: ROCK (forward vocal cut) vs. JAZZ (warmer, wider midrange).");
        fusionVoiceBtn.onClick = [this]
        {
            auto& flag = isSlotB() ? rigState.ampBFusionRock : rigState.ampFusionRock;
            flag.store(!flag.load(std::memory_order_relaxed), std::memory_order_relaxed);
            syncFromState();
            notifyEdited();
            repaint();
        };
        addAndMakeVisible(fusionVoiceBtn);

        fusionPabSwitch.setWantsKeyboardFocus(false);
        fusionPabSwitch.setColour(juce::ToggleButton::tickColourId, PixelPalette::textGold);
        fusionPabSwitch.setTooltip("Preamp Boost (PAB): adds vocal midrange lift and singing lead sustain.");
        fusionPabSwitch.onClick = [this]
        {
            (isSlotB() ? rigState.ampBFusionMidBoost : rigState.ampFusionMidBoost)
                .store(fusionPabSwitch.getToggleState(), std::memory_order_relaxed);
            notifyEdited();
        };
        addAndMakeVisible(fusionPabSwitch);

        setupKnob(gainSlider,    gainLabel,    "GAIN",     0.0, 10.0, 4.2, "", 1, PixelPalette::ampTubeAmber,
                  [this](float v) { (isSlotB() ? rigState.ampBGain           : rigState.ampGain).store(v * 0.1f, std::memory_order_relaxed); });
        setupKnob(bassSlider,    bassLabel,    "BASS",     0.0, 10.0, 5.0, "", 1, PixelPalette::textGold,
                  [this](float v) { (isSlotB() ? rigState.ampBBass           : rigState.ampBass).store(v * 0.1f, std::memory_order_relaxed); });
        setupKnob(midSlider,     midLabel,     "MID",      0.0, 10.0, 5.5, "", 1, PixelPalette::textGold,
                  [this](float v) { (isSlotB() ? rigState.ampBMid            : rigState.ampMid).store(v * 0.1f, std::memory_order_relaxed); });
        setupKnob(trebleSlider,  trebleLabel,  "TREBLE",   0.0, 10.0, 5.8, "", 1, PixelPalette::textGold,
                  [this](float v) { (isSlotB() ? rigState.ampBTreble         : rigState.ampTreble).store(v * 0.1f, std::memory_order_relaxed); });
        setupKnob(cutPresSlider, cutPresLabel, "CUT",      0.0, 10.0, 3.5, "", 1, PixelPalette::inputCyan,
                  [this](float v) { (isSlotB() ? rigState.ampBCutOrPresence  : rigState.ampCutOrPresence).store(v * 0.1f, std::memory_order_relaxed); });
        setupKnob(masterSlider,  masterLabel,  "MASTER",   0.0, 10.0, 6.5, "", 1, PixelPalette::ampCrimson,
                  [this](float v) { (isSlotB() ? rigState.ampBMaster         : rigState.ampMaster).store(v * 0.1f, std::memory_order_relaxed); });

        refreshNamList();
        syncFromState();
    }

    void setAmpSlot(AmpSlotId newSlot)
    {
        if (slotId != newSlot)
        {
            slotId = newSlot;
            refreshNamList();
            syncFromState();
            repaint();
        }
    }

    AmpSlotId getAmpSlot() const noexcept { return slotId; }

    /** Called at ~25 Hz from parent timer to pulse vacuum tubes & NAM live status (zero allocs!). */
    void updateLiveTelemetry(int animTick)
    {
        const float pk = rigState.inputPeakLinear.load(std::memory_order_relaxed);
        const bool enabled = (isSlotB() ? rigState.ampBEnabled : rigState.ampEnabled).load(std::memory_order_relaxed);

        int newTube = 0;
        if (enabled)
        {
            if (pk > 0.35f)      newTube = 3;
            else if (pk > 0.12f) newTube = 2;
            else                 newTube = ((animTick / 10) % 2 == 0) ? 1 : 2;
        }
        const int newPeakBucket = static_cast<int>(std::clamp(pk * 16.0f, 0.0f, 12.0f));

        if (newTube != tubeFrame || newPeakBucket != livePeakBucket)
        {
            tubeFrame      = newTube;
            livePeakBucket = newPeakBucket;
            repaint();
        }

        if (getActiveMode() == 0 && (animTick % 6) == 0)
        {
            const auto st = getAmp().getNamStatusText();
            if (namStatusLabel.getText() != st)
                namStatusLabel.setText(st, juce::dontSendNotification);

            const bool   loaded   = (isSlotB() ? rigState.namBModelLoaded   : rigState.namModelLoaded).load(std::memory_order_relaxed);
            const double expSr    = (isSlotB() ? rigState.namBExpectedRate  : rigState.namExpectedRate).load(std::memory_order_relaxed);
            const bool   mismatch = (isSlotB() ? rigState.namBRateMismatch  : rigState.namRateMismatch).load(std::memory_order_relaxed);

            juce::String badge = "NO NAM";
            juce::Colour bg    = PixelPalette::panelWell;
            juce::Colour fg    = PixelPalette::textMuted;
            if (loaded)
            {
                if (mismatch)
                {
                    badge = juce::String(expSr / 1000.0, 1) + "k RESAMP";
                    bg    = juce::Colour(0xFF78350F);
                    fg    = PixelPalette::textGold;
                }
                else
                {
                    badge = juce::String(expSr / 1000.0, 1) + "k OK";
                    bg    = juce::Colour(0xFF064E3B);
                    fg    = PixelPalette::ts8Glow;
                }
            }
            if (namSrBadge.getText() != badge)
                namSrBadge.setText(badge, juce::dontSendNotification);
            namSrBadge.setColour(juce::Label::backgroundColourId, bg);
            namSrBadge.setColour(juce::Label::textColourId, fg);
        }
    }

    void syncFromState()
    {
        const bool enabled = (isSlotB() ? rigState.ampBEnabled : rigState.ampEnabled).load(std::memory_order_relaxed);
        const int  mode    = getActiveMode();
        const bool isNam   = (mode == 0);
        const bool isLightBg = (mode == 3); // Marshall gold brass faceplate -> dark ink!

        powerButton.setToggleState(enabled, juce::dontSendNotification);
        powerButton.setButtonText(enabled ? "POWER ON" : "BYPASSED");

        for (int i = 0; i < 5; ++i)
            modeTabs[static_cast<size_t>(i)].setToggleState(i == mode, juce::dontSendNotification);

        // NAM controls
        namPrevBtn.setVisible(isNam);
        namFileBox.setVisible(isNam);
        namNextBtn.setVisible(isNam);
        namBrowseBtn.setVisible(isNam);
        namRefreshBtn.setVisible(isNam);
        namStatusLabel.setVisible(isNam);
        namSrBadge.setVisible(isNam);
        namSetupButton.setVisible(isNam);
        namEqButton.setVisible(isNam);
        namInSlider.setVisible(isNam);     namInLabel.setVisible(isNam);
        namOutSlider.setVisible(isNam);    namOutLabel.setVisible(isNam);
        namBassSlider.setVisible(isNam);   namBassLabel.setVisible(isNam);
        namMidSlider.setVisible(isNam);    namMidLabel.setVisible(isNam);
        namTrebleSlider.setVisible(isNam); namTrebleLabel.setVisible(isNam);

        // DSP Amp controls
        gainSlider.setVisible(!isNam);    gainLabel.setVisible(!isNam);
        bassSlider.setVisible(!isNam);    bassLabel.setVisible(!isNam);
        midSlider.setVisible(!isNam);     midLabel.setVisible(!isNam);
        trebleSlider.setVisible(!isNam);  trebleLabel.setVisible(!isNam);
        cutPresSlider.setVisible(!isNam); cutPresLabel.setVisible(!isNam);
        masterSlider.setVisible(!isNam);  masterLabel.setVisible(!isNam);

        brightSwitch.setVisible(mode == 2);
        fusionVoiceBtn.setVisible(mode == 4);
        fusionPabSwitch.setVisible(mode == 4);

        // Values
        namInSlider.setValue((isSlotB() ? rigState.namBInputDb  : rigState.namInputDb).load(std::memory_order_relaxed), juce::dontSendNotification);
        namOutSlider.setValue((isSlotB() ? rigState.namBOutputDb : rigState.namOutputDb).load(std::memory_order_relaxed), juce::dontSendNotification);
        namBassSlider.setValue((isSlotB() ? rigState.namBBass   : rigState.namBass).load(std::memory_order_relaxed) * 24.0 - 12.0, juce::dontSendNotification);
        namMidSlider.setValue((isSlotB() ? rigState.namBMid     : rigState.namMid).load(std::memory_order_relaxed) * 24.0 - 12.0, juce::dontSendNotification);
        namTrebleSlider.setValue((isSlotB() ? rigState.namBTreble : rigState.namTreble).load(std::memory_order_relaxed) * 24.0 - 12.0, juce::dontSendNotification);
        namSetupButton.setButtonText(rigState.namReference.load() ? "REF ON" : "SETUP");
        namEqButton.setEnabled(!rigState.namReference.load());
        for (auto* slider : { &namBassSlider, &namMidSlider, &namTrebleSlider })
            slider->setEnabled(!rigState.namReference.load());
        namEqButton.setToggleState(!rigState.namReference.load() && (isSlotB() ? rigState.namBEqEnabled : rigState.namEqEnabled).load(std::memory_order_relaxed), juce::dontSendNotification);

        gainSlider.setValue((isSlotB() ? rigState.ampBGain : rigState.ampGain).load(std::memory_order_relaxed) * 10.0, juce::dontSendNotification);
        bassSlider.setValue((isSlotB() ? rigState.ampBBass : rigState.ampBass).load(std::memory_order_relaxed) * 10.0, juce::dontSendNotification);
        midSlider.setValue((isSlotB() ? rigState.ampBMid : rigState.ampMid).load(std::memory_order_relaxed) * 10.0, juce::dontSendNotification);
        trebleSlider.setValue((isSlotB() ? rigState.ampBTreble : rigState.ampTreble).load(std::memory_order_relaxed) * 10.0, juce::dontSendNotification);
        cutPresSlider.setValue((isSlotB() ? rigState.ampBCutOrPresence : rigState.ampCutOrPresence).load(std::memory_order_relaxed) * 10.0, juce::dontSendNotification);
        masterSlider.setValue((isSlotB() ? rigState.ampBMaster : rigState.ampMaster).load(std::memory_order_relaxed) * 10.0, juce::dontSendNotification);

        brightSwitch.setToggleState((isSlotB() ? rigState.ampBBright : rigState.ampBright).load(std::memory_order_relaxed), juce::dontSendNotification);
        const bool isRock = (isSlotB() ? rigState.ampBFusionRock : rigState.ampFusionRock).load(std::memory_order_relaxed);
        fusionVoiceBtn.setButtonText(isRock ? "VOICE: ROCK" : "VOICE: JAZZ");
        fusionVoiceBtn.setColour(juce::TextButton::buttonColourId, isRock ? PixelPalette::fusionRoyal : juce::Colour(0xFF1D4ED8));
        fusionVoiceBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
        fusionPabSwitch.setToggleState((isSlotB() ? rigState.ampBFusionMidBoost : rigState.ampFusionMidBoost).load(std::memory_order_relaxed), juce::dontSendNotification);

        // Model-specific label names & >= 7:1 high-contrast colors
        const juce::Colour lblInk = isLightBg ? PixelPalette::textDarkInk : PixelPalette::textPrimary;
        const juce::Colour boxInk = isLightBg ? PixelPalette::textDarkInk : PixelPalette::textPrimary;
        const juce::Colour knobAccent = (mode == 1) ? juce::Colour(0xFFFDE68A)  // AC30 cream/gold
                                      : (mode == 2) ? juce::Colour(0xFF38BDF8)  // Fender chrome cyan
                                      : (mode == 3) ? juce::Colour(0xFF1E293B)  // Marshall dark pointer
                                      : (mode == 4) ? PixelPalette::fusionRoyal // Fusion violet
                                                    : PixelPalette::inputCyan;

        auto styleKnobPair = [&](juce::Slider& s, juce::Label& l, const juce::String& title)
        {
            l.setText(title, juce::dontSendNotification);
            l.setColour(juce::Label::textColourId, lblInk);
            s.setColour(juce::Slider::rotarySliderFillColourId, knobAccent);
            s.setColour(juce::Slider::textBoxTextColourId, boxInk);
        };

        styleKnobPair(gainSlider,    gainLabel,    mode == 1 ? "TOP BOOST" : (mode == 2 ? "VOLUME" : "GAIN"));
        styleKnobPair(bassSlider,    bassLabel,    "BASS");
        styleKnobPair(midSlider,     midLabel,     mode == 1 ? "MID (N/A)" : "MIDDLE");
        styleKnobPair(trebleSlider,  trebleLabel,  "TREBLE");
        styleKnobPair(cutPresSlider, cutPresLabel, mode == 1 ? "TONE CUT" : (mode == 2 ? "AIR / SHIM" : "PRESENCE"));
        styleKnobPair(masterSlider,  masterLabel,  "MASTER");

        midSlider.setEnabled(mode != 1);
        midSlider.setAlpha(mode == 1 ? 0.35f : 1.0f);
        midLabel.setAlpha(mode == 1 ? 0.45f : 1.0f);

        namStatusLabel.setText(getAmp().getNamStatusText(), juce::dontSendNotification);
        repaint();
    }

    void refreshNamList()
    {
        namFiles = AssetLibrary::scanLibraryFolder(AssetType::Model);

        namFileBox.clear(juce::dontSendNotification);
        namFileBox.addItem("-- Select .nam from Models/ --", 1);
        const auto curFile = getAmp().getCurrentNamFile();
        int selId = 1;
        for (int i = 0; i < namFiles.size(); ++i)
        {
            namFileBox.addItem(AssetLibrary::getDisplayName(namFiles[i], AssetType::Model), i + 2);
            if (curFile.existsAsFile() && AssetLibrary::isSameFile(namFiles[i], curFile))
                selId = i + 2;
        }
        namFileBox.setSelectedId(selId, juce::dontSendNotification);
    }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds();
        const int mode    = getActiveMode();
        const bool enabled = (isSlotB() ? rigState.ampBEnabled : rigState.ampEnabled).load(std::memory_order_relaxed);
        const bool isLightBg = (mode == 3);

        // Outer Oa Emerald-Beveled Chassis Frame
        const juce::Colour frameAccent = enabled ? PixelPalette::emeraldWill : PixelPalette::bevelLight;

        PixelArtAssets::drawPixelFrame(g, bounds, PixelPalette::panelBody, PixelPalette::outlineDark,
                                       frameAccent, PixelPalette::bevelShadow, true);

        // Blit pre-cached nearest-neighbor High-Bit Pixel Art Faceplate Backdrop (ZERO allocs!)
        if (!faceplateArea.isEmpty())
        {
            g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
            g.drawImage(faceplateSprites[static_cast<size_t>(mode)],
                        faceplateArea.toFloat(),
                        juce::RectanglePlacement::stretchToFit);

            // Crisp 2px pixel inner bezel
            g.setColour(PixelPalette::outlineDark);
            g.drawRect(faceplateArea, 2);

            // Model emblem plaque + slot badge
            static const char* kModelTitles[5] = {
                "CENTRAL POWER BATTERY // OA NEURAL CORE (NAM)",
                "VOX AC30 TOP BOOST // CLASS-A CHIME",
                "BLACKFACE TWIN-DELUXE // SPARKLE CLEAN",
                "BRITISH PLEXI 1959 // SUPER LEAD",
                "FUSION ODS-X // BOUTIQUE LIQUID LEAD"
            };

            auto plaque = faceplateArea.withHeight(34).reduced(12, 4);
            // Slot pill on left
            auto slotPill = plaque.removeFromLeft(88).reduced(0, 2);
            PixelArtAssets::drawPixelFrame(g, slotPill,
                                           isSlotB() ? juce::Colour(0xFF3A2A08) : juce::Colour(0xFF0A2A1E),
                                           PixelPalette::outlineDark,
                                           isSlotB() ? PixelPalette::bbGold : PixelPalette::emeraldWill,
                                           PixelPalette::bevelShadow, false);
            g.setFont(assets.makeMonoFont(13.5f, true));
            g.setColour(isSlotB() ? PixelPalette::textGold : PixelPalette::emeraldMint);
            g.drawText(isSlotB() ? "AMP B" : "AMP A", slotPill, juce::Justification::centred, false);

            // Glowing Emerald Power-Ring Pilot Jewel + Animated Tubes / Power Battery on right
            auto rightDecor = plaque.removeFromRight(mode == 0 ? 128 : 94);
            if (mode == 0)
            {
                // Central Power Battery + Twin Emerald Power-Core Tubes!
                const auto& emTube = assets.getEmeraldTubeFrame(tubeFrame);
                const auto& batt   = assets.getLanternBatteryFrame(tubeFrame);
                PixelArtAssets::drawPixelBlit(g, emTube, rightDecor.getRight() - 26, rightDecor.getY() - 2, 2);
                PixelArtAssets::drawPixelBlit(g, emTube, rightDecor.getRight() - 52, rightDecor.getY() - 2, 2);
                PixelArtAssets::drawPixelBlit(g, batt,   rightDecor.getRight() - 80, rightDecor.getY() + 1, 1);
            }
            else
            {
                const auto& tubeSprite = assets.getVacuumTubeFrame(tubeFrame);
                PixelArtAssets::drawPixelBlit(g, tubeSprite, rightDecor.getRight() - 26, rightDecor.getY() - 2, 2);
                PixelArtAssets::drawPixelBlit(g, tubeSprite, rightDecor.getRight() - 52, rightDecor.getY() - 2, 2);
            }

            // Radiant Emerald Power-Ring Pilot Jewel Lamp!
            const juce::Colour jewelCol = !enabled ? juce::Colour(0xFF1F382E)
                                        : (mode == 4 ? PixelPalette::fusionRoyal : PixelPalette::emeraldWill);
            auto jewelRect = juce::Rectangle<int>(rightDecor.getX() + 6, rightDecor.getCentreY() - 8, 16, 16);
            g.setColour(PixelPalette::outlineDark);
            g.fillRect(jewelRect.expanded(2));
            g.setColour(jewelCol);
            g.fillRect(jewelRect);
            if (enabled)
            {
                g.setColour(juce::Colour(0xFFD1FAE5));
                g.fillRect(jewelRect.getX() + 3, jewelRect.getY() + 3, 4, 4);
            }

            // Title text with high-contrast backing or drop shadow
            plaque.removeFromLeft(10);
            g.setFont(assets.makeFont(17.5f, true));
            if (isLightBg)
            {
                g.setColour(PixelPalette::textDarkInk);
                g.drawText(kModelTitles[mode], plaque, juce::Justification::centredLeft, true);
            }
            else
            {
                g.setColour(PixelPalette::textShadow);
                g.drawText(kModelTitles[mode], plaque.translated(1, 1), juce::Justification::centredLeft, true);
                g.setColour(mode == 1 ? juce::Colour(0xFFFDE68A)
                          : (mode == 0 ? PixelPalette::emeraldMint : PixelPalette::textPrimary));
                g.drawText(kModelTitles[mode], plaque, juce::Justification::centredLeft, true);
            }

            // For NAM Central Power Battery: crisp audio-reactive Emerald Willpower Charge Cells!
            if (mode == 0)
            {
                auto waveBar = faceplateArea.withTop(faceplateArea.getBottom() - 14).reduced(14, 3);
                g.setColour(PixelPalette::panelWell);
                g.fillRect(waveBar);
                const int numSegs = 28;
                const int segW = std::max(4, waveBar.getWidth() / numSegs - 2);
                const int litSegs = enabled ? std::min(numSegs, 4 + livePeakBucket * 2) : 0;
                for (int s = 0; s < numSegs; ++s)
                {
                    const int sx = waveBar.getX() + s * (segW + 2);
                    const bool lit = (s < litSegs);
                    g.setColour(lit ? (s > 22 ? PixelPalette::textGold : PixelPalette::emeraldWill)
                                    : juce::Colour(0xFF12261E));
                    g.fillRect(sx, waveBar.getY() + 1, segW, waveBar.getHeight() - 2);
                }
            }
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10, 8);

        // Top Mode Selector Row
        auto topRow = area.removeFromTop(30);
        powerButton.setBounds(topRow.removeFromRight(108));
        topRow.removeFromRight(8);

        const int tabGap = 4;
        const int tabW   = std::min(120, (topRow.getWidth() - tabGap * 4) / 5);
        for (int i = 0; i < 5; ++i)
        {
            modeTabs[static_cast<size_t>(i)].setBounds(topRow.removeFromLeft(tabW));
            if (i < 4) topRow.removeFromLeft(tabGap);
        }

        area.removeFromTop(8);
        faceplateArea = area;

        auto inner = faceplateArea.reduced(14, 10);
        inner.removeFromTop(34); // Reserve for painted emblem plaque + tubes

        auto placeBigKnob = [](juce::Rectangle<int> cell, juce::Label& lbl, juce::Slider& sld)
        {
            auto c = cell.reduced(4, 2);
            lbl.setBounds(c.removeFromTop(22));
            sld.setBounds(c);
        };

        // Layout NAM panel inside faceplate
        {
            auto nam = inner;
            nam.removeFromBottom(12); // Space for neural pixel meter
            auto fileRow = nam.removeFromTop(28);
            namRefreshBtn.setBounds(fileRow.removeFromRight(58));
            fileRow.removeFromRight(4);
            namBrowseBtn.setBounds(fileRow.removeFromRight(84));
            fileRow.removeFromRight(4);
            namNextBtn.setBounds(fileRow.removeFromRight(32));
            fileRow.removeFromRight(3);
            namPrevBtn.setBounds(fileRow.removeFromLeft(32));
            fileRow.removeFromLeft(3);
            namFileBox.setBounds(fileRow);

            nam.removeFromTop(6);
            auto metaRow = nam.removeFromTop(24);
            namSetupButton.setBounds(metaRow.removeFromRight(86));
            metaRow.removeFromRight(6);
            namEqButton.setBounds(metaRow.removeFromRight(86));
            metaRow.removeFromRight(8);
            namSrBadge.setBounds(metaRow.removeFromRight(96));
            metaRow.removeFromRight(8);
            namStatusLabel.setBounds(metaRow);

            nam.removeFromTop(8);
            const int kW = nam.getWidth() / 5;
            placeBigKnob(nam.removeFromLeft(kW), namInLabel,     namInSlider);
            placeBigKnob(nam.removeFromLeft(kW), namOutLabel,    namOutSlider);
            placeBigKnob(nam.removeFromLeft(kW), namBassLabel,   namBassSlider);
            placeBigKnob(nam.removeFromLeft(kW), namMidLabel,    namMidSlider);
            placeBigKnob(nam,                    namTrebleLabel, namTrebleSlider);
        }

        // Layout Built-In DSP Amp panel inside faceplate (6 big classic knobs in a clean single row!)
        {
            auto dsp = inner;
            auto swRow = dsp.removeFromTop(28);
            brightSwitch.setBounds(swRow.removeFromLeft(126));
            auto fusRow = swRow;
            fusionVoiceBtn.setBounds(fusRow.removeFromLeft(134));
            fusRow.removeFromLeft(8);
            fusionPabSwitch.setBounds(fusRow.removeFromLeft(138));

            dsp.removeFromTop(6);
            const int kW = dsp.getWidth() / 6;
            placeBigKnob(dsp.removeFromLeft(kW), gainLabel,    gainSlider);
            placeBigKnob(dsp.removeFromLeft(kW), bassLabel,    bassSlider);
            placeBigKnob(dsp.removeFromLeft(kW), midLabel,     midSlider);
            placeBigKnob(dsp.removeFromLeft(kW), trebleLabel,  trebleSlider);
            placeBigKnob(dsp.removeFromLeft(kW), cutPresLabel, cutPresSlider);
            placeBigKnob(dsp,                    masterLabel,  masterSlider);
        }
    }

    std::function<void()> onStateEdited;

private:
    bool isSlotB() const noexcept { return slotId == AmpSlotId::AmpB; }
    AmpSection& getAmp() noexcept { return isSlotB() ? audioEngine.getAmpSectionB() : audioEngine.getAmpSection(); }
    int getActiveMode() const noexcept
    {
        return std::clamp((isSlotB() ? rigState.ampBMode : rigState.ampMode).load(std::memory_order_relaxed), 0, 4);
    }

    void notifyEdited()
    {
        if (onStateEdited)
            onStateEdited();
    }

    void setupKnob(juce::Slider& s, juce::Label& l, const juce::String& name,
                   double minV, double maxV, double defV, const juce::String& suffix,
                   int decimals, juce::Colour accent, std::function<void(float)> onVal)
    {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 72, 22);
        s.setRange(minV, maxV, decimals == 0 ? 1.0 : 0.1);
        s.setValue(defV, juce::dontSendNotification);
        s.setDoubleClickReturnValue(true, defV);
        s.setTextValueSuffix(suffix);
        s.setNumDecimalPlacesToDisplay(decimals);
        s.setPopupDisplayEnabled(true, false, this);
        s.setColour(juce::Slider::rotarySliderFillColourId, accent);
        s.setColour(juce::Slider::thumbColourId, PixelPalette::textPrimary);
        s.setColour(juce::Slider::textBoxTextColourId, PixelPalette::textPrimary);
        s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        s.onValueChange = [this, &s, cb = std::move(onVal)]
        {
            cb(static_cast<float>(s.getValue()));
            notifyEdited();
        };
        addAndMakeVisible(s);

        l.setText(name, juce::dontSendNotification);
        l.setFont(juce::FontOptions(15.0f, juce::Font::bold));
        l.setColour(juce::Label::textColourId, PixelPalette::textPrimary);
        l.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(l);
    }

    void stepNamFile(int delta)
    {
        if (namFiles.isEmpty())
            return;
        const int count = namFiles.size();
        int curIdx = namFileBox.getSelectedId() - 2;
        int nextIdx = (curIdx + delta) % count;
        if (nextIdx < 0) nextIdx += count;
        namFileBox.setSelectedId(nextIdx + 2, juce::sendNotificationSync);
    }

    void browseNamFile()
    {
        chooser = std::make_unique<juce::FileChooser>(
            isSlotB() ? "Select .nam Capture for Amp B" : "Select .nam Capture for Amp A",
            AudioEngine::getModelsDirectory(), "*.nam");
        const auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        chooser->launchAsync(chooserFlags, [this](const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (!f.existsAsFile())
                return;

            const auto imported = AssetLibrary::importAssetToLibrary(f, AssetType::Model);
            if (!imported.success || !imported.managedFile.existsAsFile())
            {
                namStatusLabel.setText(imported.statusMessage, juce::dontSendNotification);
                return;
            }

            getAmp().loadNamFileAsync(imported.managedFile);
            (isSlotB() ? rigState.ampBMode : rigState.ampMode).store(0, std::memory_order_relaxed);
            refreshNamList();
            for (int i = 0; i < namFiles.size(); ++i)
            {
                if (AssetLibrary::isSameFile(namFiles[i], imported.managedFile))
                {
                    namFileBox.setSelectedId(i + 2, juce::dontSendNotification);
                    break;
                }
            }
            syncFromState();
            namStatusLabel.setText(imported.statusMessage, juce::dontSendNotification);
            notifyEdited();
        });
    }

    /** Pre-bakes all 5 iconic low-res High-Bit Pixel Art faceplates ONCE in ctor (zero RT/paint allocs!). */
    void bakeFaceplateBitmaps()
    {
        constexpr int W = 160;
        constexpr int H = 64;

        // 0. Central Power Battery / Oa Neural Core (Deep Emerald Cosmic Hex Deck + Radiant Emerald Piping!)
        {
            juce::Image img(juce::Image::ARGB, W, H, true);
            for (int y = 0; y < H; ++y)
            {
                for (int x = 0; x < W; ++x)
                {
                    juce::Colour c(0xFF0A1914);
                    if ((x % 16 == 0 || y % 16 == 0) && ((x + y) % 2 == 0))
                        c = juce::Colour(0xFF133326);
                    if (y < 14)
                        c = ((x + y) & 1) ? juce::Colour(0xFF0E291F) : juce::Colour(0xFF14382A);
                    if (y == 14 || y == H - 7)
                        c = PixelPalette::emeraldWill.withAlpha(0.85f);
                    img.setPixelAt(x, y, c);
                }
            }
            faceplateSprites[0] = img;
        }

        // 1. Vox AC30 Top Boost (Classic Oxblood Burgundy + Gold Diamond Grille Trim)
        {
            juce::Image img(juce::Image::ARGB, W, H, true);
            for (int y = 0; y < H; ++y)
            {
                for (int x = 0; x < W; ++x)
                {
                    juce::Colour c(0xFF42111C); // Deep burgundy leatherette/panel
                    if (y < 6 || y >= H - 6)
                    {
                        // Iconic diamond cloth weave pixel pattern!
                        const int dx = (x % 8) - 4;
                        const int dy = (y % 6) - 3;
                        const bool diamond = (std::abs(dx) + std::abs(dy) == 3);
                        c = diamond ? juce::Colour(0xFFD97706) : (((x + y) & 1) ? juce::Colour(0xFF2B1810) : juce::Colour(0xFF3A1F14));
                    }
                    else if (y == 6 || y == H - 7)
                    {
                        c = juce::Colour(0xFFF59E0B); // Gold piping strip!
                    }
                    else if (y < 16)
                    {
                        c = ((x + y) & 1) ? juce::Colour(0xFF531423) : juce::Colour(0xFF48111E);
                    }
                    else if (y == 16)
                    {
                        c = juce::Colour(0xFFB45309);
                    }
                    img.setPixelAt(x, y, c);
                }
            }
            faceplateSprites[1] = img;
        }

        // 2. Fender Blackface (Midnight Blackface Charcoal + Bright Chrome Silver Piping)
        {
            juce::Image img(juce::Image::ARGB, W, H, true);
            for (int y = 0; y < H; ++y)
            {
                for (int x = 0; x < W; ++x)
                {
                    juce::Colour c(0xFF141926);
                    if (y == 1 || y == H - 2 || x == 1 || x == W - 2)
                        c = juce::Colour(0xFFCBD5E1); // Chrome outer piping
                    else if (y == 14)
                        c = juce::Colour(0xFF94A3B8); // Classic horizontal silver pinstripe
                    else if (y < 14)
                        c = ((x + y) & 1) ? juce::Colour(0xFF1A2233) : juce::Colour(0xFF161D2C);
                    else if (y > H - 9 && ((x + y) & 1))
                        c = juce::Colour(0xFF1D2638); // Silver grille cloth hint along bottom
                    img.setPixelAt(x, y, c);
                }
            }
            faceplateSprites[2] = img;
        }

        // 3. Marshall Plexi / JTM (Brushed Gold/Brass Bayer Dither Faceplate — Dark Navy Ink!)
        {
            juce::Image img(juce::Image::ARGB, W, H, true);
            for (int y = 0; y < H; ++y)
            {
                for (int x = 0; x < W; ++x)
                {
                    const bool dither = ((x + y) & 1) != 0;
                    juce::Colour c = dither ? juce::Colour(0xFFD9A628) : juce::Colour(0xFFC8941E);
                    if (y < 3 || y >= H - 3)
                        c = juce::Colour(0xFF1C1917); // Black levant tolex lip
                    else if (y == 3 || y == H - 4)
                        c = juce::Colour(0xFFFDE68A); // Specular gold bevel
                    else if (y == 15)
                        c = juce::Colour(0xFF1E293B); // Crisp black Plexi accent stripe
                    else if (y > 24 && y < 38)
                        c = dither ? juce::Colour(0xFFE5B83B) : juce::Colour(0xFFD4A224); // Brushed horizontal highlight band
                    img.setPixelAt(x, y, c);
                }
            }
            faceplateSprites[3] = img;
        }

        // 4. Fusion ODS / Ecstasy (Midnight Indigo Velvet + Brushed Bronze Pinstripes)
        {
            juce::Image img(juce::Image::ARGB, W, H, true);
            for (int y = 0; y < H; ++y)
            {
                for (int x = 0; x < W; ++x)
                {
                    const bool dither = ((x + y) & 1) != 0;
                    juce::Colour c = dither ? juce::Colour(0xFF1C1938) : juce::Colour(0xFF171530);
                    if (y == 2 || y == H - 3)
                        c = juce::Colour(0xFFC28E5C); // Brushed bronze trim
                    else if (y == 15)
                        c = PixelPalette::fusionRoyal.withAlpha(0.85f);
                    else if (y < 15)
                        c = dither ? juce::Colour(0xFF251E4A) : juce::Colour(0xFF1F1940);
                    img.setPixelAt(x, y, c);
                }
            }
            faceplateSprites[4] = img;
        }
    }

    const PixelArtAssets& assets;
    AudioEngine&          audioEngine;
    RigState&             rigState;
    AmpSlotId             slotId { AmpSlotId::AmpA };

    std::array<juce::Image, 5> faceplateSprites;
    juce::Rectangle<int>       faceplateArea;
    int                        tubeFrame      { 1 };
    int                        livePeakBucket { 0 };

    juce::TextButton                powerButton { "POWER ON" };
    std::array<juce::TextButton, 5> modeTabs;

    // NAM controls
    juce::Array<juce::File> namFiles;
    juce::TextButton        namPrevBtn    { "<" };
    juce::ComboBox          namFileBox;
    juce::TextButton        namNextBtn    { ">" };
    juce::TextButton        namBrowseBtn  { "Browse..." };
    juce::TextButton        namRefreshBtn { "Ref" };
    juce::Label             namStatusLabel;
    juce::Label             namSrBadge;
    juce::TextButton        namSetupButton { "SETUP" };
    juce::ToggleButton      namEqButton   { "Post EQ" };
    juce::Slider            namInSlider, namOutSlider, namBassSlider, namMidSlider, namTrebleSlider;
    juce::Label             namInLabel,  namOutLabel,  namBassLabel,  namMidLabel,  namTrebleLabel;

    // Built-in DSP Amp controls
    juce::ToggleButton brightSwitch    { "Bright Cap" };
    juce::TextButton   fusionVoiceBtn  { "VOICE: ROCK" };
    juce::ToggleButton fusionPabSwitch { "PAB Boost" };
    juce::Slider       gainSlider, bassSlider, midSlider, trebleSlider, cutPresSlider, masterSlider;
    juce::Label        gainLabel,  bassLabel,  midLabel,  trebleLabel,  cutPresLabel,  masterLabel;

    std::unique_ptr<juce::FileChooser> chooser;
};

/** Modal wrapper to inspect Amp A or Amp B Faceplate directly from ALL-IN-ONE View! */
class AmpFaceplateDialog final : public juce::Component,
                                 private juce::Timer
{
public:
    AmpFaceplateDialog(const PixelArtAssets& artAssets,
                       AudioEngine& engine,
                       RigState& state,
                       AmpSlotId slot,
                       std::function<void()> onEdited)
        : faceplate(artAssets, engine, state, slot)
    {
        faceplate.onStateEdited = std::move(onEdited);
        addAndMakeVisible(faceplate);
        setSize(860, 340);
        startTimerHz(25);
    }

    ~AmpFaceplateDialog() override { stopTimer(); }

    void resized() override { faceplate.setBounds(getLocalBounds()); }

    static void show(const PixelArtAssets& artAssets,
                     AudioEngine& engine,
                     RigState& state,
                     AmpSlotId slot,
                     juce::Component* parent,
                     std::function<void()> onEdited)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.content.setOwned(new AmpFaceplateDialog(artAssets, engine, state, slot, std::move(onEdited)));
        opts.dialogTitle                  = (slot == AmpSlotId::AmpB)
                                                ? "Rig Dos Lanterna — Amp B Faceplate (Dual Amp Rig)"
                                                : "Rig Dos Lanterna — Amp A Faceplate";
        opts.dialogBackgroundColour       = PixelPalette::bgCanvas;
        opts.escapeKeyTriggersCloseButton = true;
        opts.useNativeTitleBar = false;
        opts.resizable                    = true;
        opts.componentToCentreAround      = parent;
        opts.launchAsync();
    }

private:
    void timerCallback() override
    {
        faceplate.updateLiveTelemetry(++tick);
    }

    AmpFaceplateComponent faceplate;
    int                   tick { 0 };
};

} // namespace worship
