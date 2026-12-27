#pragma once

#include <JuceHeader.h>
#include <memory>
#include "Audio/AudioEngine.h"
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"

namespace worship
{

/**
 * High-Bit Pixel Art Audio & MIDI Settings Window (ASIO + WASAPI Exclusive + Shared).
 *
 * - Exposes all Windows backends (ASIO, Windows Audio Exclusive Mode, Windows Audio).
 * - Prominent "Open ASIO Control Panel" button (calls currentDevice->showControlPanel())
 *   to adjust ASIO4ALL v2 / FlexASIO / native ASIO buffer sizes (64-128 smp) & WDM-KS routing.
 * - "Reset / Reinitialize Audio" button for instant recovery after Windows sleep or USB replug.
 * - Live transparent readout splitting Driver Round-Trip (ms) + DSP Added (ms) = Total Rig (ms).
 */
class AudioSettingsPanel final : public juce::Component,
                                 private juce::Timer
{
public:
    AudioSettingsPanel(const PixelArtAssets& artAssets, AudioEngine& eng, RigState& st)
        : assets(artAssets), engine(eng), rigState(st)
    {
        selector = std::make_unique<juce::AudioDeviceSelectorComponent>(
            engine.getDeviceManager(),
            0, 2,       // Mono Ch 1 or Ch 2 (up to 2 inputs)
            2, 2,       // True Stereo outputs
            true,       // Show MIDI inputs
            false,      // Hide MIDI outputs
            false,      // Individual input channels selectable
            false);     // Show sample rate & buffer size selectors
        selector->setItemHeight(28);
        devices.setScrollBarsShown(true, false);
        devices.setViewedComponent(selector.get(), false);
        addAndMakeVisible(devices);

        asioPanelBtn.setButtonText("Open ASIO Control Panel");
        asioPanelBtn.setWantsKeyboardFocus(false);
        asioPanelBtn.setTooltip("Open native ASIO driver settings (e.g. ASIO4ALL v2 / FlexASIO buffer size 64-128 smp)");
        asioPanelBtn.onClick = [this]
        {
            engine.openAsioControlPanel();
            updateLiveStatus();
        };
        addAndMakeVisible(asioPanelBtn);

        resetAudioBtn.setButtonText("Reset / Reinitialize Audio");
        resetAudioBtn.setWantsKeyboardFocus(false);
        resetAudioBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF142D23));
        resetAudioBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
        resetAudioBtn.setTooltip("Reinitialize the active audio device (use after Windows sleep or USB interface replug)");
        resetAudioBtn.onClick = [this]
        {
            engine.reinitialiseAudio();
            updateLiveStatus();
        };
        addAndMakeVisible(resetAudioBtn);

        latencySummaryLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        latencySummaryLabel.getProperties().set("mono", true);
        latencySummaryLabel.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
        latencySummaryLabel.setColour(juce::Label::textColourId, PixelPalette::emeraldMint);
        latencySummaryLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(latencySummaryLabel);

        asioTipLabel.setFont(juce::FontOptions(12.5f, juce::Font::bold));
        asioTipLabel.setColour(juce::Label::backgroundColourId, juce::Colour(0xFF162427));
        asioTipLabel.setColour(juce::Label::textColourId, PixelPalette::textGold);
        asioTipLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(asioTipLabel);

        updateLiveStatus();
        setSize(720, 648);
        startTimerHz(4);
    }

    ~AudioSettingsPanel() override { stopTimer(); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(PixelPalette::bgCanvas);
        PixelArtAssets::drawPixelFrame(g, getLocalBounds().reduced(6),
                                       PixelPalette::panelBody, PixelPalette::outlineDark,
                                       PixelPalette::emeraldWill, PixelPalette::bevelShadow, false);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(22, 16);

        auto bottomBtns = b.removeFromBottom(36);
        b.removeFromBottom(6);
        asioTipLabel.setBounds(b.removeFromBottom(36));
        b.removeFromBottom(6);
        latencySummaryLabel.setBounds(b.removeFromBottom(30));
        b.removeFromBottom(8);

        devices.setBounds(b.reduced(6, 4));
        // JUCE adjusts the selector height as devices and channels change.
        selector->setSize(devices.getWidth() - devices.getScrollBarThickness(), devices.getHeight());

        const int halfW = (bottomBtns.getWidth() - 10) / 2;
        asioPanelBtn.setBounds(bottomBtns.removeFromLeft(halfW));
        bottomBtns.removeFromLeft(10);
        resetAudioBtn.setBounds(bottomBtns);
    }

private:
    void timerCallback() override
    {
        if (isShowing())
            updateLiveStatus();
    }

    void updateLiveStatus()
    {
        auto* dev = engine.getDeviceManager().getCurrentAudioDevice();
        const bool hasPanel = (dev != nullptr && dev->hasControlPanel());
        const bool isAsio   = engine.isCurrentDeviceAsio();

        asioPanelBtn.setEnabled(hasPanel);
        asioPanelBtn.setButtonText(isAsio ? "Open ASIO Control Panel" : "ASIO Control Panel (Select ASIO)");
        asioPanelBtn.setColour(juce::TextButton::buttonColourId,
                               hasPanel ? PixelPalette::emeraldWill : juce::Colour(0xFF13241D));
        asioPanelBtn.setColour(juce::TextButton::textColourOffId,
                               hasPanel ? PixelPalette::textDarkInk : PixelPalette::textMuted);

        const float drvMs = rigState.driverLatencyMs.load(std::memory_order_relaxed);
        const float dspMs = rigState.dspLatencyMs.load(std::memory_order_relaxed);
        const float totMs = rigState.latencyMs.load(std::memory_order_relaxed);
        const int inSmp   = (dev != nullptr) ? dev->getInputLatencyInSamples() : 0;
        const int outSmp  = (dev != nullptr) ? dev->getOutputLatencyInSamples() : 0;
        const auto txt = engine.getActiveDriverSummary()
                       + "  |  DRV: " + juce::String(drvMs, 1) + "ms (" + juce::String(inSmp) + "+" + juce::String(outSmp) + " smp)"
                       + "  +  DSP: " + juce::String(dspMs, 1) + "ms"
                       + "  =  " + juce::String(totMs, 1) + "ms";
        if (latencySummaryLabel.getText() != txt)
            latencySummaryLabel.setText(txt, juce::dontSendNotification);

        juce::String tipTxt;
        if (isAsio && dev != nullptr && dev->getName().containsIgnoreCase("ASIO4ALL") && drvMs > 9.0f)
        {
            tipTxt = "Dica ASIO4ALL: abra 'Open ASIO Control Panel' -> Chave Inglesa (Advanced) -> reduza 'Buffer Offset' (10ms -> 2-4ms) e 'Kernel Buffers' (2) para cair para ~6-8ms!";
        }
        else if (dspMs > 0.1f)
        {
            tipTxt = "DSP ativo de Pitch (" + juce::String(dspMs, 1) + " ms): Whammy zera automaticamente no 0% (+0.0 ST). Use Balanced no CPU HUD para 10.7 ms!";
        }
        else
        {
            tipTxt = "Caminho DSP em 0.0 ms (Zero-Latency)! Toda latencia atual vem apenas do driver (" + juce::String(drvMs, 1) + " ms).";
        }
        if (asioTipLabel.getText() != tipTxt)
            asioTipLabel.setText(tipTxt, juce::dontSendNotification);
    }

    const PixelArtAssets& assets;
    AudioEngine&          engine;
    RigState&             rigState;

    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;
    juce::Viewport devices;
    juce::TextButton asioPanelBtn;
    juce::TextButton resetAudioBtn;
    juce::Label      latencySummaryLabel;
    juce::Label      asioTipLabel;
};

class AudioSettingsDialog
{
public:
    static void show(const PixelArtAssets& assets,
                     AudioEngine& engine,
                     RigState& state,
                     juce::Component* parentToCentreAround)
    {
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned(new AudioSettingsPanel(assets, engine, state));
        options.dialogTitle = "Rig Dos Lanterna — Audio & MIDI Settings (ASIO / WASAPI)";
        options.dialogBackgroundColour = PixelPalette::bgCanvas;
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = false;
        options.resizable = true;
        options.componentToCentreAround = parentToCentreAround;

        auto* window = options.launchAsync();
        if (window != nullptr)
        {
            window->setResizeLimits(580, 520, 1800, 1400);
            window->enterModalState(true, juce::ModalCallbackFunction::create([&engine](int)
            {
                engine.saveAudioSettings();
            }), true);
        }
    }
};

} // namespace worship
