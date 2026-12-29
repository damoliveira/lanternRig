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
        resetAudioBtn.setColour(juce::TextButton::buttonColourId, LanternUI::deepTint);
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
        asioTipLabel.setColour(juce::Label::backgroundColourId, PixelPalette::panelBodyOff);
        asioTipLabel.setColour(juce::Label::textColourId, PixelPalette::textGold);
        asioTipLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(asioTipLabel);
        gtAudio.setTooltip("Conecta automaticamente o driver ASIO da BOSS GT-100 (entrada/saida estereo).");
        gtMidi.setTooltip("Habilita automaticamente a entrada MIDI USB da BOSS GT-100.");
        gtAudio.onClick=[this] { connectAudio(); updateLiveStatus(); };
        gtMidi.onClick=[this]
        {
            auto& manager=engine.getDeviceManager();
            notice="GT-100 MIDI ausente. Confira USB e driver BOSS.";
            for (auto input:juce::MidiInput::getAvailableDevices())
            {
                if (!MidiControllerManager::isGt100(input.name)) continue;
                manager.setMidiInputDeviceEnabled(input.identifier,true);
                if (manager.isMidiInputDeviceEnabled(input.identifier))
                {
                    notice="MIDI ativo: "+input.name;
                    break;
                }
                notice="Falha ao abrir MIDI. Feche outros editores da GT-100.";
            }
            updateLiveStatus();
        };
        auto& midi=engine.getMidiController();
        scenes.setToggleState(midi.pcScenes(),juce::dontSendNotification);
        scenes.setTooltip("PC 0-7 = cenas A-H. Repete a cada 8. Ignora banco e troca de preset para todas as entradas.");
        scenes.onClick=[this]
        {
            auto& m=engine.getMidiController();
            m.setPcScenes(scenes.getToggleState());
            m.saveToDisk();
        };
        addAndMakeVisible(gtAudio);
        addAndMakeVisible(gtMidi);
        addAndMakeVisible(scenes);
        for (auto* label:{&monitor,&driver})
        {
            label->setColour(juce::Label::textColourId,PixelPalette::emeraldMint);
            label->setJustificationType(juce::Justification::centred);
            addAndMakeVisible(label);
        }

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
        auto row=b.removeFromBottom(32);
        gtAudio.setBounds(row.removeFromLeft(140).reduced(2,0));
        gtMidi.setBounds(row.removeFromLeft(140).reduced(2,0));
        scenes.setBounds(row);
        monitor.setBounds(b.removeFromBottom(26));
        driver.setBounds(b.removeFromBottom(26));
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
    void connectAudio()
    {
        if (rigState.callModeEnabled.load()) { notice="Desative CALL antes de trocar o driver."; return; }
        auto& manager=engine.getDeviceManager();
        notice="ASIO da GT-100 ausente. Confira USB e driver BOSS.";
        for (auto* type:manager.getAvailableDeviceTypes())
        {
            if (!type->getTypeName().equalsIgnoreCase("ASIO")) continue;
            type->scanForDevices();
            for (auto name:type->getDeviceNames(false))
            {
                if (!MidiControllerManager::isGt100(name)) continue;
                const auto previous=manager.getAudioDeviceSetup();
                const auto previousType=manager.getCurrentAudioDeviceType();
                manager.setCurrentAudioDeviceType(type->getTypeName(),true);
                juce::AudioDeviceManager::AudioDeviceSetup setup;
                setup.inputDeviceName=setup.outputDeviceName=name;
                setup.useDefaultInputChannels=setup.useDefaultOutputChannels=false;
                setup.inputChannels.setRange(0,2,true);
                setup.outputChannels.setRange(0,2,true);
                auto error=manager.setAudioDeviceSetup(setup,true);
                auto* dev=manager.getCurrentAudioDevice();
                if (error.isEmpty() && dev && engine.isCurrentDeviceAsio() && dev->getName()==name
                    && !dev->getActiveInputChannels().isZero() && !dev->getActiveOutputChannels().isZero())
                {
                    notice="ASIO ativo: "+name+"  |  Confira os canais de entrada e saída.";
                    engine.saveAudioSettings();
                    return;
                }
                manager.setCurrentAudioDeviceType(previousType,true);
                auto restored=manager.setAudioDeviceSetup(previous,true);
                notice=restored.isEmpty() ? "GT-100 indisponível. "+error : "Revise o dispositivo de áudio. "+restored;
                return;
            }
        }
    }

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
        driver.setText(dev ? dev->getTypeName()+"  /  "+dev->getName() : juce::String("Sem áudio"),juce::dontSendNotification);
        auto& m=engine.getMidiController();
        const int cc=m.monitorCc.load(), pc=m.monitorPc.load(), channel=m.getChannelFilter();
        auto ch=[](int event){return " Ch "+juce::String(event>>16);};
        juce::String line="MIDI IN   |   ";
        line+=cc<0 ? juce::String("CC --") : "CC "+juce::String((cc>>8)&127)+" = "+juce::String(cc&127)+ch(cc);
        line+=pc<0 ? juce::String("   |   PC --") : "   |   PC "+juce::String(pc&127)+ch(pc);
        line+="   |   Filtro: "+(channel ? juce::String(channel) : juce::String("Omni"));
        monitor.setText(line,juce::dontSendNotification);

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
        if (notice.isNotEmpty()) tipTxt=notice;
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
    juce::TextButton gtAudio{"GT-100 ASIO"},gtMidi{"GT-100 MIDI"};
    juce::ToggleButton scenes{"PC para cenas A-H (global)"};
    juce::Label monitor,driver;
    juce::String notice;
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
        options.dialogTitle = juce::String::fromUTF8("Rig Dos Lanterna — Audio & MIDI Settings (ASIO / WASAPI)");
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
