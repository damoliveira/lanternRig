#pragma once
#include "Audio/AudioEngine.h"
#include "UI/TextInputFocus.h"
#include "UI/PixelArtAssets.h"

namespace worship
{
class NamSetup final : public juce::Component, private juce::Timer
{
public:
    // Index 0/1 selects amp A/B and 2/3 selects OD 1/2.
    static void show(juce::Component& owner, AudioEngine& engine, RigState& state,
                     int index, std::function<void()> edited)
    {
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned(new NamSetup(engine, state, index,
            [safe = juce::Component::SafePointer<juce::Component>(&owner), edited]
            { if (safe && edited) edited(); }));
        options.componentToCentreAround = &owner;
        options.useNativeTitleBar = false;
        options.dialogTitle = "Rig Dos Lanterna  /  NAM";
        options.dialogBackgroundColour = PixelPalette::bgCanvas;
        options.launchAsync();
    }

private:
    NamSetup(AudioEngine& e, RigState& s, int i, std::function<void()> onEdit)
        : engine(e), state(s), index(i), edited(std::move(onEdit)),
          amp(i >= 2 ? e.getOdNam(i - 2) : i == 1 ? e.getAmpSectionB() : e.getAmpSection()),
          norm(i == 1 ? s.namBNormalize : s.namNormalize),
          calibrated(i == 1 ? s.namBCalibrated : s.namCalibrated)
    {
        channel = std::clamp(state.inputChannel.load(), 0, 1);
        device = e.getDeviceManager().getCurrentAudioDevice();
        if (device) deviceName = device->getName();
        reference.setButtonText("REFERENCE   /   BOTH AMPS");
        reference.setToggleState(s.namReference.load(), juce::dontSendNotification);
        reference.setTooltip("Pure NAM capture reference: disables NAM EQ, normalization, HPF/Cab cuts & Global EQ for exact capture audition.");
        reference.onClick = [this]
        {
            state.namReference.store(reference.getToggleState());
            updateMode();
            edited();
        };
        output.addItemList({ "Raw", "Normalized", "Calibrated" }, 1);
        output.setTooltip("NAM output level mode: Raw (original capture gain), Normalized (loudness-matched), or Calibrated (matched to interface dBu).");
        output.onChange = [this]
        {
            norm.store(output.getSelectedId() == 2);
            calibrated.store(output.getSelectedId() == 3);
            edited();
            repaint();
        };
        if (index < 2)
        {
            addAndMakeVisible(reference);
            addAndMakeVisible(output);
            updateMode();
        }
        level.setInputRestrictions(6, "-+0123456789.,");
        focusTextOnOpen(level);
        level.setTextToShowWhenEmpty("dBu", LanternUI::muted);
        level.setTooltip("Enter your audio interface maximum instrument input level in dBu (e.g., 12.0) for Calibrated NAM gain.");
        if (s.namInputReference() != RigState::noCalibration)
            level.setText(juce::String(s.namInputReference(), 1), false);
        apply.setTooltip("Save this input dBu calibration for the active interface and input channel.");
        apply.onClick = [this]
        {
            const auto str = level.getText().replaceCharacter(',', '.');
            const auto digits = str.substring(str.startsWithChar('-') || str.startsWithChar('+') ? 1 : 0);
            const float db = str.getFloatValue();
            if (!digits.containsAnyOf("0123456789") || digits.containsAnyOf("+-")
                || digits.indexOfChar('.') != digits.lastIndexOfChar('.') || db < -30 || db > 36)
            {
                invalid = true;
                repaint();
                return;
            }
            saveCalibration(db);
        };
        level.onReturnKey = [this] { apply.triggerClick(); };
        off.setTooltip("Clear saved input dBu calibration for this interface channel.");
        off.onClick = [this] { saveCalibration(RigState::noCalibration); };
        addAndMakeVisible(level);
        addAndMakeVisible(apply);
        addAndMakeVisible(off);
        setSize(524, 420);
        reference.setBounds(26, 174, 246, 32);
        output.setBounds(300, 174, 196, 32);
        level.setBounds(235, 315, 88, 30);
        apply.setBounds(332, 315, 90, 30);
        off.setBounds(430, 315, 66, 30);
        amp.readPeak(false);
        amp.readPeak(true);
        timerCallback();
        startTimerHz(15);
    }

    void updateMode()
    {
        const bool ref = reference.getToggleState();
        output.setEnabled(!ref);
        output.setSelectedId(ref ? 1 : norm.load() ? 2 : calibrated.load() ? 3 : 1, juce::dontSendNotification);
        repaint();
    }

    bool sameInput() const
    {
        return device && device == engine.getDeviceManager().getCurrentAudioDevice()
            && channel == state.inputChannel.load() && deviceName == device->getName();
    }

    void saveCalibration(float db)
    {
        if (!sameInput()) return;
        invalid = false;
        auto& settings = engine.getGlobalOutputEq();
        settings.setNamCalibration(channel, db, state);
        settings.saveToDisk(state);
        level.setText(db == RigState::noCalibration ? "" : juce::String(db, 1), false);
        repaint();
    }

    void timerCallback() override
    {
        apply.setEnabled(sameInput());
        off.setEnabled(sameInput());
        for (int i = 0; i < 2; ++i)
            peaks[i] = std::max(peaks[i] * 0.84f, amp.readPeak(i != 0));
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(PixelPalette::bgCanvas);
        g.setColour(PixelPalette::panelBody);
        for (auto r : { juce::Rectangle<int>(12, 12, 500, 138), {12,160,500,98}, {12,268,500,140} })
            g.fillRoundedRectangle(r.toFloat(), 10.f);
        auto text = [&](int y, const juce::String& str, juce::Colour colour, float size = 14.f)
        {
            g.setColour(colour);
            g.setFont(juce::FontOptions(size, juce::Font::bold));
            g.drawText(str, 28, y, 468, 21, juce::Justification::centredLeft, true);
        };
        const auto meta = amp.captureInfo();
        const auto white = PixelPalette::textPrimary;
        const auto muted = PixelPalette::textSecondary;
        const auto mint = LanternUI::mint;
        const juce::String slot[] { "AMP A", "AMP B", "OD 1", "OD 2" };
        text(21, slot[index] + "   /   " + amp.getNamStatusText(), white, 16.f);
        if (meta.rate > 0)
            text(46, meta.type + "    /    " + juce::String(meta.rate / 1000, 1) + " kHz    /    "
                     + (meta.resampled ? "RESAMPLED" : "NATIVE") + "    /    FULL", mint);
        for (int i = 0; i < 2; ++i)
        {
            const int y = 77 + 27 * i;
            const float db = juce::Decibels::gainToDecibels(peaks[i], -90.f);
            text(y, i ? "OUT" : "IN", muted);
            g.setColour(PixelPalette::panelWell);
            g.fillRoundedRectangle(76.f, float(y+7), 318.f, 7.f, 3.f);
            g.setColour(db >= -1.f ? LanternUI::gold : mint);
            g.fillRoundedRectangle(76.f, float(y+7), 318.f * std::clamp((db+60)/60,0.f,1.f), 7.f, 3.f);
            g.drawText(juce::String(db, 1) + " dBFS", 394, y, 102, 21, juce::Justification::centredRight);
        }
        const bool ref = index < 2 && reference.getToggleState();
        const float dbu = state.namInputReference();
        const bool active = dbu != RigState::noCalibration;
        if (index >= 2)
            text(178, "PEDAL   /   Automatic level matching", mint, 16.f);
        if (ref)
        {
            text(210, "Raw AMPs   /   Post EQ off   /   Cab cuts 45 Hz to 12 kHz", white);
            text(231, state.namReferenceActive.load() ? "Input 80 Hz filter and global EQ bypassed for this preset."
                                                      : "Enable a loaded NAM amp to hear this profile.", muted);
        }
        else
        {
            const bool useReturn = index >= 2 || calibrated.load();
            if (useReturn && (!active || meta.output == RigState::noCalibration))
                text(210, "Raw output fallback. Device or return level unavailable.", LanternUI::gold);
            else if (index < 2 && norm.load() && !meta.normalized)
                text(210, "Raw output fallback. Capture has no loudness data.", LanternUI::gold);
            else text(210, useReturn ? "Return level matched to the input interface." :
                norm.load() ? "Loudness target  -18 dB" : "Raw output preserves the capture level.", white);
            text(231, "Start with low monitor volume when comparing outputs.", muted);
        }
        text(280, sameInput() ? deviceName + "   /   IN " + juce::String(channel+1)
               + (active ? "    /    " + juce::String(dbu,1) + " dBu" : "    /    CAL OFF")
               : "Input unavailable or changed. Reopen NAM settings.", mint);
        text(319, "Input at 0 dBFS (dBu)", white);
        text(353, invalid ? "Enter a value from -30 to +36 dBu." :
            "Use the specified maximum input level at your current gain.", invalid ? LanternUI::gold : muted);
        auto value = [](float db) -> juce::String
        { return db == RigState::noCalibration ? "N/A" : juce::String(db,1) + " dBu"; };
        text(376, "Capture send  " + value(meta.input) + "     /     Return  " + value(meta.output), muted);
    }

    AudioEngine& engine;
    RigState& state;
    int index, channel = 0;
    std::function<void()> edited;
    AmpSection& amp;
    std::atomic<bool>& norm;
    std::atomic<bool>& calibrated;
    juce::AudioIODevice* device = nullptr;
    juce::String deviceName;
    float peaks[2] {};
    bool invalid = false;
    juce::ToggleButton reference;
    juce::ComboBox output;
    juce::TextEditor level;
    juce::TextButton apply { "APPLY" }, off { "OFF" };
};
}
