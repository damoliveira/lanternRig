#pragma once

#include <JuceHeader.h>
#include <array>
#include <functional>
#include "Audio/RigState.h"
#include "DSP/WorshipPadSynth.h"
#include "UI/PixelArtAssets.h"

namespace worship
{

/**
 * High-Bit Pixel Art 12-Key Worship Pad / Ambient Drone Deck Dialog.
 *
 * - Preset-independent & routed POST-Tuner-Mute so pads hold the room seamlessly
 *   while switching guitar presets or silently tuning between songs!
 * - Smooth 2.5-second equal-power crossfade between all 12 keys (C..B) and ON/OFF.
 */
class WorshipPadDialog final : public juce::Component,
                               private juce::Timer
{
public:
    WorshipPadDialog(const PixelArtAssets& artAssets,
                     RigState& state,
                     std::function<void()> onStateChangedCb)
        : assets(artAssets), rigState(state), onChanged(std::move(onStateChangedCb))
    {
        titleLabel.setText("Worship Pad Drone Deck (12-Key)", juce::dontSendNotification);
        titleLabel.setFont(juce::FontOptions(18.0f, juce::Font::bold));
        titleLabel.setColour(juce::Label::textColourId, PixelPalette::padGold);
        addAndMakeVisible(titleLabel);

        subLabel.setText("2.5s crossfade  |  Survives preset & Tuner Mute",
                         juce::dontSendNotification);
        subLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        subLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
        addAndMakeVisible(subLabel);

        powerButton.setButtonText("PAD: OFF");
        powerButton.setClickingTogglesState(true);
        powerButton.setTooltip("Turn the 12-Key Worship Pad ON or OFF with a smooth 2.5s fade (survives preset switches & Tuner Mute).");
        powerButton.onClick = [this]
        {
            const bool on = powerButton.getToggleState();
            rigState.padEnabled.store(on, std::memory_order_relaxed);
            syncVisuals();
            if (onChanged) onChanged();
        };
        addAndMakeVisible(powerButton);

        activeKeyBadge.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        activeKeyBadge.setJustificationType(juce::Justification::centred);
        activeKeyBadge.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
        activeKeyBadge.setColour(juce::Label::textColourId, PixelPalette::padGold);
        addAndMakeVisible(activeKeyBadge);

        for (int k = 0; k < 12; ++k)
        {
            auto& btn = keyButtons[static_cast<size_t>(k)];
            btn.setButtonText(WorshipPadSynth::getKeyName(k));
            btn.setTooltip("Switch pad drone to key " + juce::String(WorshipPadSynth::getKeyName(k)) + " (2.5s crossfade).");
            btn.onClick = [this, k]
            {
                rigState.padKey.store(k, std::memory_order_relaxed);
                rigState.padEnabled.store(true, std::memory_order_relaxed);
                syncVisuals();
                if (onChanged) onChanged();
            };
            addAndMakeVisible(btn);
        }

        auto setupSlider = [this](juce::Slider& s, juce::Label& nameLbl, juce::Label& valLbl,
                                  const juce::String& name, double minV, double maxV, double step, double defV,
                                  juce::Colour trackCol)
        {
            nameLbl.setText(name, juce::dontSendNotification);
            nameLbl.setFont(juce::FontOptions(9.5f, juce::Font::bold));
            nameLbl.setColour(juce::Label::textColourId, PixelPalette::textPrimary);
            addAndMakeVisible(nameLbl);

            s.setSliderStyle(juce::Slider::LinearHorizontal);
            s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            s.setRange(minV, maxV, step);
            s.setDoubleClickReturnValue(true, defV);
            s.setColour(juce::Slider::trackColourId, trackCol);
            addAndMakeVisible(s);

            valLbl.setFont(juce::FontOptions(14.0f, juce::Font::bold));
            valLbl.getProperties().set("mono", true);
            valLbl.setColour(juce::Label::textColourId, trackCol);
            valLbl.setJustificationType(juce::Justification::centredRight);
            addAndMakeVisible(valLbl);
        };

        setupSlider(levelSlider, levelNameLbl, levelValLbl, "PAD LEVEL", -36.0, 0.0, 0.5, -14.0, PixelPalette::padGold);
        levelSlider.setTooltip("Worship Pad output level (-36 dB to 0 dB). Double-click to reset.");
        levelSlider.onValueChange = [this]
        {
            const float db = static_cast<float>(levelSlider.getValue());
            rigState.padLevelDb.store(db, std::memory_order_relaxed);
            levelValLbl.setText(juce::String(db, 1) + " dB", juce::dontSendNotification);
            if (onChanged) onChanged();
        };

        setupSlider(toneSlider, toneNameLbl, toneValLbl, "TONE / WARM", 0.0, 100.0, 1.0, 40.0, PixelPalette::inputCyan);
        toneSlider.setTooltip("Low-pass filter warmth for the pad drone (0% dark cushion -> 100% open).");
        toneSlider.onValueChange = [this]
        {
            const float pct = static_cast<float>(toneSlider.getValue());
            rigState.padTone.store(pct * 0.01f, std::memory_order_relaxed);
            toneValLbl.setText(juce::String(juce::roundToInt(pct)) + "%", juce::dontSendNotification);
            if (onChanged) onChanged();
        };

        setupSlider(shimmerSlider, shimmerNameLbl, shimmerValLbl, "SHIMMER AIR", 0.0, 100.0, 1.0, 35.0, PixelPalette::reverbIndigo.brighter(0.25f));
        shimmerSlider.setTooltip("Upper octave air/shimmer blend inside the pad synth.");
        shimmerSlider.onValueChange = [this]
        {
            const float pct = static_cast<float>(shimmerSlider.getValue());
            rigState.padShimmer.store(pct * 0.01f, std::memory_order_relaxed);
            shimmerValLbl.setText(juce::String(juce::roundToInt(pct)) + "%", juce::dontSendNotification);
            if (onChanged) onChanged();
        };

        syncVisuals();
        startTimerHz(10);
        setSize(580, 384);
    }

    ~WorshipPadDialog() override { stopTimer(); }

    static void show(const PixelArtAssets& artAssets,
                     RigState& state,
                     juce::Component* parent,
                     std::function<void()> onStateChangedCb)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.dialogTitle = "Rig Dos Lanterna - 12-Key Worship Pad Synth";
        opts.dialogBackgroundColour = PixelPalette::bgCanvas;
        opts.content.setOwned(new WorshipPadDialog(artAssets, state, std::move(onStateChangedCb)));
        opts.componentToCentreAround = parent;
        opts.useNativeTitleBar = false;
        opts.resizable = false;
        opts.launchAsync();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(PixelPalette::bgCanvas);
        PixelArtAssets::drawPixelFrame(g, getLocalBounds().reduced(8),
                                       PixelPalette::panelBody, PixelPalette::outlineDark,
                                       PixelPalette::bevelLight, PixelPalette::bevelShadow, false);
        PixelArtAssets::drawPixelBlit(g, assets.getPadHarpIcon(), 18, 16, 2);

        if (rigState.padEnabled.load(std::memory_order_relaxed))
        {
            const int sf = (starTick / 3) % 3;
            PixelArtAssets::drawPixelBlit(g, assets.getStarTwinkleFrame(sf), getWidth() - 40, 16, 2);
            PixelArtAssets::drawPixelBlit(g, assets.getStarTwinkleFrame((sf + 1) % 3), getWidth() - 62, 24, 2);
        }

        PixelArtAssets::drawPixelFrame(g, keysBoxBounds,
                                       PixelPalette::panelWell, PixelPalette::outlineDark,
                                       PixelPalette::bevelLight, PixelPalette::bevelShadow, false);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(18);
        auto hdr = b.removeFromTop(36);
        hdr.removeFromLeft(40);
        titleLabel.setBounds(hdr.removeFromTop(20));
        subLabel.setBounds(hdr);

        b.removeFromTop(8);
        auto topBar = b.removeFromTop(32);
        powerButton.setBounds(topBar.removeFromLeft(160));
        topBar.removeFromLeft(10);
        activeKeyBadge.setBounds(topBar);

        b.removeFromTop(10);
        keysBoxBounds = b.removeFromTop(112);
        auto kb = keysBoxBounds.reduced(8);
        const int rowH = (kb.getHeight() - 6) / 2;
        const int colW = (kb.getWidth() - 5 * 6) / 6;
        for (int row = 0; row < 2; ++row)
        {
            auto rArea = (row == 0) ? kb.removeFromTop(rowH) : kb;
            if (row == 0) kb.removeFromTop(6);
            for (int col = 0; col < 6; ++col)
            {
                const int k = row * 6 + col;
                auto cell = (col < 5) ? rArea.removeFromLeft(colW) : rArea;
                if (col < 5) rArea.removeFromLeft(6);
                keyButtons[static_cast<size_t>(k)].setBounds(cell);
            }
        }

        b.removeFromTop(14);
        auto placeRow = [&](juce::Label& nl, juce::Slider& s, juce::Label& vl)
        {
            auto r = b.removeFromTop(28);
            nl.setBounds(r.removeFromLeft(116));
            vl.setBounds(r.removeFromRight(76));
            s.setBounds(r);
            b.removeFromTop(6);
        };
        placeRow(levelNameLbl, levelSlider, levelValLbl);
        placeRow(toneNameLbl, toneSlider, toneValLbl);
        placeRow(shimmerNameLbl, shimmerSlider, shimmerValLbl);
    }

private:
    void timerCallback() override
    {
        ++starTick;
        syncVisuals();
        if (rigState.padEnabled.load(std::memory_order_relaxed))
            repaint(getWidth() - 72, 10, 64, 34);
    }

    void syncVisuals()
    {
        const bool on  = rigState.padEnabled.load(std::memory_order_relaxed);
        const int  key = std::clamp(rigState.padKey.load(std::memory_order_relaxed), 0, 11);

        powerButton.setToggleState(on, juce::dontSendNotification);
        powerButton.setButtonText(on ? "PAD: ON (FADE OUT)" : "PAD: OFF (START)");
        powerButton.setColour(juce::TextButton::buttonColourId,
                              on ? PixelPalette::padGold.darker(0.15f) : juce::Colour(0xFF242D4B));
        powerButton.setColour(juce::TextButton::buttonOnColourId, PixelPalette::padGold);
        powerButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
        powerButton.setColour(juce::TextButton::textColourOnId, PixelPalette::outlineDark);

        activeKeyBadge.setText(on ? ("DRONING IN KEY OF " + juce::String(WorshipPadSynth::getKeyName(key)))
                                  : ("STANDBY  |  READY: " + juce::String(WorshipPadSynth::getKeyName(key))),
                               juce::dontSendNotification);
        activeKeyBadge.setColour(juce::Label::textColourId, on ? PixelPalette::padGold : PixelPalette::textMuted);

        for (int k = 0; k < 12; ++k)
        {
            auto& btn = keyButtons[static_cast<size_t>(k)];
            const bool isSel = (k == key);
            if (on && isSel)
            {
                btn.setColour(juce::TextButton::buttonColourId, PixelPalette::padGold);
                btn.setColour(juce::TextButton::textColourOffId, PixelPalette::outlineDark);
            }
            else if (isSel)
            {
                btn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF3A3554));
                btn.setColour(juce::TextButton::textColourOffId, PixelPalette::padGold);
            }
            else
            {
                btn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF1F2742));
                btn.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
            }
        }

        const float lvl = rigState.padLevelDb.load(std::memory_order_relaxed);
        const float tn  = rigState.padTone.load(std::memory_order_relaxed) * 100.0f;
        const float shm = rigState.padShimmer.load(std::memory_order_relaxed) * 100.0f;
        if (!levelSlider.isMouseButtonDown())
        {
            levelSlider.setValue(lvl, juce::dontSendNotification);
            levelValLbl.setText(juce::String(lvl, 1) + " dB", juce::dontSendNotification);
        }
        if (!toneSlider.isMouseButtonDown())
        {
            toneSlider.setValue(tn, juce::dontSendNotification);
            toneValLbl.setText(juce::String(juce::roundToInt(tn)) + "%", juce::dontSendNotification);
        }
        if (!shimmerSlider.isMouseButtonDown())
        {
            shimmerSlider.setValue(shm, juce::dontSendNotification);
            shimmerValLbl.setText(juce::String(juce::roundToInt(shm)) + "%", juce::dontSendNotification);
        }
    }

    const PixelArtAssets& assets;
    RigState&             rigState;
    std::function<void()> onChanged;
    int                   starTick { 0 };

    juce::Label titleLabel;
    juce::Label subLabel;
    juce::TextButton powerButton;
    juce::Label activeKeyBadge;
    juce::Rectangle<int> keysBoxBounds;
    std::array<juce::TextButton, 12> keyButtons;

    juce::Label  levelNameLbl, toneNameLbl, shimmerNameLbl;
    juce::Slider levelSlider,  toneSlider,  shimmerSlider;
    juce::Label  levelValLbl,  toneValLbl,  shimmerValLbl;
};

} // namespace worship
