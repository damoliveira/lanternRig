#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include "Audio/AudioEngine.h"
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"

namespace worship
{

/**
 * Compact, 1-Meter Readable LanternRig "CALL MODE" Control & Virtual Mic Stream Popup.
 *
 * Lets the user stream live guitar (+ optional clean Voice Mic IN 1) to VB-Cable
 * for Discord / Google Meet / Zoom while automatically switching ASIO/Exclusive <-> Shared Audio
 * so PC / friend audio plays cleanly in Teyun Q12 headphones.
 */
class CallModePanel final : public juce::Component,
                            private juce::Timer
{
public:
    CallModePanel(const PixelArtAssets& artAssets, AudioEngine& eng, RigState& st)
        : assets(artAssets), engine(eng), rigState(st)
    {
        headerLabel.setText("CALL MODE // DISCORD & MEET STREAM", juce::dontSendNotification);
        headerLabel.setFont(juce::FontOptions(16.5f, juce::Font::bold));
        headerLabel.setColour(juce::Label::textColourId, PixelPalette::emeraldMint);
        headerLabel.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(headerLabel);

        statusPillLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        statusPillLabel.getProperties().set("mono", true);
        statusPillLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(statusPillLabel);

        enableCallBtn.setWantsKeyboardFocus(false);
        enableCallBtn.setTooltip("Start or stop streaming live guitar to the selected virtual cable (Discord / Meet / Zoom).");
        enableCallBtn.onClick = [this]
        {
            const bool nextOn = !rigState.callModeEnabled.load(std::memory_order_relaxed);
            if (nextOn)
            {
                const auto selectedTarget = getSelectedDropdownDevice();
                if (selectedTarget.isNotEmpty())
                    engine.getGlobalOutputEq().setCallTargetDeviceName(selectedTarget);
            }
            engine.setCallModeEnabled(nextOn);
            refreshUiState();
        };
        addAndMakeVisible(enableCallBtn);

        vbNoticeLabel.setText(
            "VB-Cable nao encontrado! Instale gratis em vb-audio.com/Cable e reinicie o Windows "
            "(ou selecione manualmente outro dispositivo de saida abaixo).",
            juce::dontSendNotification);
        vbNoticeLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        vbNoticeLabel.setColour(juce::Label::backgroundColourId, juce::Colour(0xFF2B200B));
        vbNoticeLabel.setColour(juce::Label::textColourId, PixelPalette::textGold);
        vbNoticeLabel.setJustificationType(juce::Justification::centred);
        addChildComponent(vbNoticeLabel);

        targetLabel.setText("Virtual Mic Target (WASAPI Shared)", juce::dontSendNotification);
        targetLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        targetLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
        addAndMakeVisible(targetLabel);

        targetBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
        targetBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
        targetBox.setTooltip("Select the WASAPI Shared output device (e.g., CABLE Input) used as Virtual Mic target.");
        targetBox.onChange = [this]
        {
            const auto dev = getSelectedDropdownDevice();
            if (dev.isNotEmpty())
            {
                engine.setCallTargetDeviceName(dev);
                refreshUiState();
            }
        };
        addAndMakeVisible(targetBox);

        refreshDevBtn.setButtonText("Refresh");
        refreshDevBtn.setWantsKeyboardFocus(false);
        refreshDevBtn.setColour(juce::TextButton::buttonColourId, LanternUI::deepTint);
        refreshDevBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
        refreshDevBtn.setTooltip("Rescan Windows audio outputs to detect newly connected or installed virtual cables.");
        refreshDevBtn.onClick = [this]
        {
            populateOutputDevices();
            refreshUiState();
        };
        addAndMakeVisible(refreshDevBtn);

        autoSwitchToggle.setButtonText("Auto-Switch to Shared Audio (restores ASIO when OFF)");
        autoSwitchToggle.setWantsKeyboardFocus(false);
        autoSwitchToggle.setTooltip("Switch main audio to Shared Mode during calls and restore ASIO automatically when OFF.");
        autoSwitchToggle.setColour(juce::ToggleButton::textColourId, PixelPalette::textPrimary);
        autoSwitchToggle.setColour(juce::ToggleButton::tickColourId, PixelPalette::emeraldMint);
        autoSwitchToggle.setToggleState(rigState.callAutoSwitchShared.load(std::memory_order_relaxed), juce::dontSendNotification);
        autoSwitchToggle.onClick = [this]
        {
            rigState.callAutoSwitchShared.store(autoSwitchToggle.getToggleState(), std::memory_order_relaxed);
            engine.getGlobalOutputEq().saveToDisk(rigState);
        };
        addAndMakeVisible(autoSwitchToggle);

        // Guitar Send Level + Mute Send
        sendLvlLabel.setText("Guitar Send Level", juce::dontSendNotification);
        sendLvlLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        sendLvlLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
        addAndMakeVisible(sendLvlLabel);

        sendLvlSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        sendLvlSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 76, 26);
        sendLvlSlider.setRange(-24.0, 6.0, 0.5);
        sendLvlSlider.setDoubleClickReturnValue(true, -3.0);
        sendLvlSlider.setTextValueSuffix(" dB");
        sendLvlSlider.setColour(juce::Slider::trackColourId, PixelPalette::inputCyan);
        sendLvlSlider.setColour(juce::Slider::thumbColourId, PixelPalette::emeraldMint);
        sendLvlSlider.setValue(rigState.callSendLevelDb.load(std::memory_order_relaxed), juce::dontSendNotification);
        sendLvlSlider.setTooltip("Guitar send level to the call stream (-24 dB to +6 dB). Double-click to reset (-3 dB).");
        sendLvlSlider.onValueChange = [this]
        {
            rigState.callSendLevelDb.store(static_cast<float>(sendLvlSlider.getValue()), std::memory_order_relaxed);
        };
        sendLvlSlider.onDragEnd = [this] { engine.getGlobalOutputEq().saveToDisk(rigState); };
        addAndMakeVisible(sendLvlSlider);

        muteSendBtn.setWantsKeyboardFocus(false);
        muteSendBtn.setTooltip("Mute or unmute the outgoing call stream without disabling Call Mode.");
        muteSendBtn.onClick = [this]
        {
            const bool nextMute = !rigState.callSendMuted.load(std::memory_order_relaxed);
            rigState.callSendMuted.store(nextMute, std::memory_order_relaxed);
            refreshUiState();
        };
        addAndMakeVisible(muteSendBtn);

        // Optional Voice Mic IN 1 Talkback (ONLY into Call Stream!)
        micIn1Toggle.setButtonText("+ Voice Mic (IN 1 -> Call Stream Only)");
        micIn1Toggle.setWantsKeyboardFocus(false);
        micIn1Toggle.setTooltip("Mix a clean voice mic from Input 1 into the Call Stream only (never routed into guitar FX).");
        micIn1Toggle.setColour(juce::ToggleButton::textColourId, PixelPalette::textGold);
        micIn1Toggle.setColour(juce::ToggleButton::tickColourId, PixelPalette::textGold);
        micIn1Toggle.setToggleState(rigState.callMicIn1Enabled.load(std::memory_order_relaxed), juce::dontSendNotification);
        micIn1Toggle.onClick = [this]
        {
            rigState.callMicIn1Enabled.store(micIn1Toggle.getToggleState(), std::memory_order_relaxed);
            engine.getGlobalOutputEq().saveToDisk(rigState);
            refreshUiState();
        };
        addAndMakeVisible(micIn1Toggle);

        micLvlLabel.setText("Mic IN 1 Level", juce::dontSendNotification);
        micLvlLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        micLvlLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
        addAndMakeVisible(micLvlLabel);

        micLvlSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        micLvlSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 76, 26);
        micLvlSlider.setRange(-24.0, 12.0, 0.5);
        micLvlSlider.setDoubleClickReturnValue(true, 0.0);
        micLvlSlider.setTextValueSuffix(" dB");
        micLvlSlider.setColour(juce::Slider::trackColourId, PixelPalette::textGold);
        micLvlSlider.setColour(juce::Slider::thumbColourId, PixelPalette::textGold);
        micLvlSlider.setValue(rigState.callMicLevelDb.load(std::memory_order_relaxed), juce::dontSendNotification);
        micLvlSlider.setTooltip("Voice Mic IN 1 level sent to the call stream (-24 dB to +12 dB). Double-click to reset.");
        micLvlSlider.onValueChange = [this]
        {
            rigState.callMicLevelDb.store(static_cast<float>(micLvlSlider.getValue()), std::memory_order_relaxed);
        };
        micLvlSlider.onDragEnd = [this] { engine.getGlobalOutputEq().saveToDisk(rigState); };
        addAndMakeVisible(micLvlSlider);

        reminderLabel.setText(
            "No Discord/Meet: selecione CABLE Output como Microfone\n"
            "e desative Supressao de Ruido (Krisp).",
            juce::dontSendNotification);
        reminderLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        reminderLabel.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
        reminderLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
        reminderLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(reminderLabel);

        populateOutputDevices();
        refreshUiState();
        setSize(540, 505);
        startTimerHz(20);
    }

    ~CallModePanel() override { stopTimer(); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(PixelPalette::bgCanvas);
        const bool live = rigState.callStreamActive.load(std::memory_order_relaxed);
        const auto borderAcc = live ? PixelPalette::inputCyan : PixelPalette::emeraldWill;
        PixelArtAssets::drawPixelFrame(g, getLocalBounds().reduced(6),
                                       PixelPalette::panelBody, PixelPalette::outlineDark,
                                       borderAcc, PixelPalette::bevelShadow, false);

        // Live Stereo Send Meter (Segmented Power Battery Bar)
        PixelArtAssets::drawPixelFrame(g, meterAreaBounds,
                                       PixelPalette::panelWell, PixelPalette::outlineDark,
                                       PixelPalette::bevelLight, PixelPalette::bevelShadow, false);

        auto inner = meterAreaBounds.reduced(6, 5);
        const int rowH = (inner.getHeight() - 4) / 2;
        auto drawBar = [&](juce::Rectangle<int> row, const char* chLbl, float peakLin)
        {
            g.setFont(juce::FontOptions(12.5f, juce::Font::bold));
            g.setColour(PixelPalette::textSecondary);
            g.drawText(chLbl, row.removeFromLeft(18), juce::Justification::centredLeft, false);

            const float db = (peakLin > 1.0e-5f) ? (20.0f * std::log10(peakLin)) : -60.0f;
            const float norm = std::clamp((db + 54.0f) / 54.0f, 0.0f, 1.0f);

            constexpr int kSegs = 24;
            const int litSegs = static_cast<int>(std::round(norm * static_cast<float>(kSegs)));
            const float segW = static_cast<float>(row.getWidth()) / static_cast<float>(kSegs);

            for (int i = 0; i < kSegs; ++i)
            {
                const int x = row.getX() + static_cast<int>(std::floor(i * segW));
                const int w = std::max(2, static_cast<int>(std::floor(segW)) - 2);
                const bool lit = (i < litSegs);
                juce::Colour col = PixelPalette::panelBodyOff;
                if (lit)
                {
                    if (i >= 21)      col = PixelPalette::whammyRed;
                    else if (i >= 17) col = PixelPalette::textGold;
                    else              col = live ? PixelPalette::inputCyan : PixelPalette::emeraldWill;
                }
                g.setColour(col);
                g.fillRect(x, row.getY() + 1, w, row.getHeight() - 2);
            }
        };

        drawBar(inner.removeFromTop(rowH), "L", smoothedPeakL);
        inner.removeFromTop(4);
        drawBar(inner, "R", smoothedPeakR);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(16);

        auto hdr = b.removeFromTop(30);
        headerLabel.setBounds(hdr);
        b.removeFromTop(6);

        auto topCtrl = b.removeFromTop(42);
        enableCallBtn.setBounds(topCtrl.removeFromLeft(228));
        topCtrl.removeFromLeft(10);
        statusPillLabel.setBounds(topCtrl);
        b.removeFromTop(8);

        if (vbNoticeLabel.isVisible())
        {
            vbNoticeLabel.setBounds(b.removeFromTop(46));
            b.removeFromTop(8);
        }

        targetLabel.setBounds(b.removeFromTop(22));
        b.removeFromTop(4);
        auto devRow = b.removeFromTop(32);
        refreshDevBtn.setBounds(devRow.removeFromRight(84));
        devRow.removeFromRight(6);
        targetBox.setBounds(devRow);
        b.removeFromTop(10);

        autoSwitchToggle.setBounds(b.removeFromTop(28));
        b.removeFromTop(10);

        sendLvlLabel.setBounds(b.removeFromTop(22));
        b.removeFromTop(4);
        auto sendRow = b.removeFromTop(32);
        muteSendBtn.setBounds(sendRow.removeFromRight(112));
        sendRow.removeFromRight(8);
        sendLvlSlider.setBounds(sendRow);
        b.removeFromTop(8);

        meterAreaBounds = b.removeFromTop(44);
        b.removeFromTop(12);

        micIn1Toggle.setBounds(b.removeFromTop(28));
        b.removeFromTop(4);
        micLvlLabel.setBounds(b.removeFromTop(22));
        b.removeFromTop(2);
        micLvlSlider.setBounds(b.removeFromTop(30));
        b.removeFromTop(12);

        reminderLabel.setBounds(b.removeFromBottom(48));
    }

private:
    void timerCallback() override
    {
        const float pL = rigState.callSendPeakL.load(std::memory_order_relaxed);
        const float pR = rigState.callSendPeakR.load(std::memory_order_relaxed);
        smoothedPeakL = (pL > smoothedPeakL) ? pL : (smoothedPeakL * 0.85f);
        smoothedPeakR = (pR > smoothedPeakR) ? pR : (smoothedPeakR * 0.85f);

        if (isShowing())
            repaint(meterAreaBounds);
    }

    juce::String getSelectedDropdownDevice() const
    {
        const int id = targetBox.getSelectedId();
        if (id >= 1 && (id - 1) < outputDevices.size())
            return outputDevices[id - 1];
        return {};
    }

    void populateOutputDevices()
    {
        outputDevices = engine.getCallBroadcaster().getAvailableSharedOutputDevices();
        targetBox.clear(juce::dontSendNotification);

        const juce::String savedPref = engine.getCallTargetDeviceName();
        const juce::String autoFound = engine.getCallBroadcaster().findPreferredVirtualCableDevice(savedPref);
        vbCableDetected = engine.getCallBroadcaster().isVirtualCableInstalled();

        int selectId = 0;
        for (int i = 0; i < outputDevices.size(); ++i)
        {
            targetBox.addItem(outputDevices[i], i + 1);
            if (autoFound.isNotEmpty() && outputDevices[i].equalsIgnoreCase(autoFound))
                selectId = i + 1;
        }

        if (selectId > 0)
            targetBox.setSelectedId(selectId, juce::dontSendNotification);
        else if (outputDevices.size() > 0)
            targetBox.setSelectedId(1, juce::dontSendNotification);
        else
            targetBox.setText("No Shared Output Devices", juce::dontSendNotification);
    }

    void refreshUiState()
    {
        const bool callOn   = rigState.callModeEnabled.load(std::memory_order_relaxed);
        const bool live     = rigState.callStreamActive.load(std::memory_order_relaxed);
        const bool muted    = rigState.callSendMuted.load(std::memory_order_relaxed);
        const bool micOn    = rigState.callMicIn1Enabled.load(std::memory_order_relaxed);

        enableCallBtn.setButtonText(callOn ? "DISABLE CALL MODE" : "ENABLE CALL MODE");
        enableCallBtn.setColour(juce::TextButton::buttonColourId,
                                callOn ? PixelPalette::whammyRed : PixelPalette::emeraldWill);
        enableCallBtn.setColour(juce::TextButton::textColourOffId,
                                callOn ? PixelPalette::textPrimary : PixelPalette::textDarkInk);

        if (live)
        {
            const auto dev = engine.getCallBroadcaster().getActiveTargetDeviceName();
            const auto shortDev = dev.length() > 22 ? (dev.substring(0, 22) + "..") : dev;
            statusPillLabel.setText(muted ? "MUTED -> " + shortDev : "LIVE -> " + shortDev, juce::dontSendNotification);
            statusPillLabel.setColour(juce::Label::backgroundColourId, muted ? juce::Colour(0xFF3A1D26) : LanternUI::deepTint);
            statusPillLabel.setColour(juce::Label::textColourId, muted ? PixelPalette::textGold : LanternUI::hover);
        }
        else if (!vbCableDetected || engine.getCallBroadcaster().wasVirtualCableNotFound())
        {
            statusPillLabel.setText("VB-Cable Not Found", juce::dontSendNotification);
            statusPillLabel.setColour(juce::Label::backgroundColourId, juce::Colour(0xFF2B200B));
            statusPillLabel.setColour(juce::Label::textColourId, PixelPalette::textGold);
        }
        else if (callOn)
        {
            statusPillLabel.setText(engine.getCallBroadcaster().getLastStatusMessage(), juce::dontSendNotification);
            statusPillLabel.setColour(juce::Label::backgroundColourId, juce::Colour(0xFF3A1D26));
            statusPillLabel.setColour(juce::Label::textColourId, PixelPalette::textGold);
        }
        else
        {
            statusPillLabel.setText("STANDBY (OFF)", juce::dontSendNotification);
            statusPillLabel.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
            statusPillLabel.setColour(juce::Label::textColourId, PixelPalette::textMuted);
        }

        const bool showVbWarn = (!vbCableDetected && !live);
        if (vbNoticeLabel.isVisible() != showVbWarn)
        {
            vbNoticeLabel.setVisible(showVbWarn);
            resized();
        }

        muteSendBtn.setButtonText(muted ? "UNMUTE" : "MUTE SEND");
        muteSendBtn.setColour(juce::TextButton::buttonColourId,
                              muted ? PixelPalette::whammyRed : LanternUI::deepTint);
        muteSendBtn.setColour(juce::TextButton::textColourOffId,
                              muted ? PixelPalette::textPrimary : PixelPalette::textPrimary);

        micLvlSlider.setEnabled(micOn);
        micLvlLabel.setColour(juce::Label::textColourId,
                              micOn ? PixelPalette::textGold : PixelPalette::textMuted);

        repaint();
    }

    const PixelArtAssets& assets;
    AudioEngine&          engine;
    RigState&             rigState;

    juce::StringArray     outputDevices;
    bool                  vbCableDetected { false };

    juce::Label           headerLabel;
    juce::Label           statusPillLabel;
    juce::TextButton      enableCallBtn;
    juce::Label           vbNoticeLabel;

    juce::Label           targetLabel;
    juce::ComboBox        targetBox;
    juce::TextButton      refreshDevBtn;
    juce::ToggleButton    autoSwitchToggle;

    juce::Label           sendLvlLabel;
    juce::Slider          sendLvlSlider;
    juce::TextButton      muteSendBtn;
    juce::Rectangle<int>  meterAreaBounds;

    juce::ToggleButton    micIn1Toggle;
    juce::Label           micLvlLabel;
    juce::Slider          micLvlSlider;
    juce::Label           reminderLabel;

    float                 smoothedPeakL { 0.0f };
    float                 smoothedPeakR { 0.0f };
};

class CallModeDialog final
{
public:
    static void show(const PixelArtAssets& assets, AudioEngine& engine, RigState& state, juce::Component* parent)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.dialogTitle             = "Rig Dos Lanterna - CALL MODE (Discord / Meet Stream)";
        opts.dialogBackgroundColour  = PixelPalette::bgCanvas;
        opts.content.setOwned(new CallModePanel(assets, engine, state));
        opts.componentToCentreAround = parent;
        opts.useNativeTitleBar = false;
        opts.resizable               = false;
        opts.launchAsync();
    }
};

} // namespace worship
