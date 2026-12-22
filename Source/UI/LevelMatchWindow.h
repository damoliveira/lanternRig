#pragma once
#include "Audio/AudioEngine.h"
#include "UI/PixelArtAssets.h"

namespace worship
{
class LevelMatchWindow final : public juce::DocumentWindow, private juce::Timer
{
public:
    LevelMatchWindow(AudioEngine& engine, RigState& state, std::function<juce::String()> name,
                     std::function<void()> edited)
        : DocumentWindow("Smart Level Match", PixelPalette::bgCanvas, DocumentWindow::closeButton),
          meter(engine.getLevelMatch()), rig(state), patchName(std::move(name)), changed(std::move(edited))
    {
        setUsingNativeTitleBar(false);
        setResizable(false, false);
        panel.setSize(530, 290);
        setContentNonOwned(&panel, true);
        auto label = [this](juce::Label& item, int y, int h, juce::Colour colour)
        {
            item.setColour(juce::Label::textColourId, colour);
            item.setFont(juce::FontOptions(15.f, juce::Font::bold));
            item.setBounds(16, y, 498, h);
            panel.addAndMakeVisible(item);
        };
        label(current, 10, 26, PixelPalette::inputCyan);
        label(refLabel, 40, 26, PixelPalette::textPrimary);
        label(targetLabel, 70, 26, PixelPalette::textPrimary);
        label(status, 150, 50, PixelPalette::textGold);
        label(hint, 246, 36, PixelPalette::textSecondary);
        hint.setText("Play the same riff twice. Apply changes this patch only. Use SAVE to keep it.", juce::dontSendNotification);
        auto button = [this](juce::TextButton& b, int x, int y, int w)
        {
            b.setBounds(x, y, w, 34);
            b.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff19372f));
            b.setColour(juce::TextButton::textColourOffId, PixelPalette::ts8Glow);
            panel.addAndMakeVisible(b);
        };
        button(reference, 20, 106, 240);
        button(target, 270, 106, 240);
        button(preview, 20, 205, 120);
        button(apply, 146, 205, 110);
        button(cancel, 262, 205, 110);
        button(reset, 378, 205, 132);
        reference.onClick = [this] { begin(true); };
        target.onClick = [this] { begin(false); };
        preview.onClick = [this]
        {
            if (!ready) return;
            audition = !audition;
            rig.previewTrimDb.store(audition ? proposed : -100.f);
            refresh();
        };
        apply.onClick = [this] { if (ready) commit(proposed); };
        reset.onClick = [this] { commit(0); };
        cancel.onClick = [this] { invalidateTake(); };
        status.setText("Choose a reference patch and press 1.", juce::dontSendNotification);
        refresh();
    }
    ~LevelMatchWindow() override
    {
        stopTimer();
        meter.cancel();
        rig.previewTrimDb.store(-100.f);
        clearContentComponent();
    }
    void open()
    {
        refresh();
        setVisible(true);
        toFront(true);
        startTimerHz(10);
    }
    void closeButtonPressed() override
    {
        stopTimer();
        invalidateTake();
        setVisible(false);
    }
    void invalidateTake()
    {
        meter.cancel();
        rig.previewTrimDb.store(-100.f);
        audition = ready = false;
        id = 0;
        status.setText(hasRef ? "Reference kept. Play the same riff on the target patch."
                              : "Choose a reference patch and press 1.", juce::dontSendNotification);
        refresh();
    }
private:
    static juce::String db(float value)
    {
        return juce::String(value > 0 ? "+" : "") + juce::String(value, 1) + " dB";
    }
    void refresh()
    {
        current.setText("Current   " + patchName() + "    |    Trim " + db(rig.presetTrimDb.load()), juce::dontSendNotification);
        refLabel.setText(hasRef ? "Reference   " + refName + "    " + db(ref.level) : "Reference   --", juce::dontSendNotification);
        targetLabel.setText(ready ? "Target   " + db(take.level) + "    |    Proposed trim " + db(proposed)
                                  : "Target   --", juce::dontSendNotification);
        reference.setEnabled(!id);
        target.setEnabled(hasRef && !id);
        preview.setEnabled(ready);
        preview.setButtonText(audition ? "Original" : "Preview");
        apply.setEnabled(ready);
        cancel.setEnabled(id || ready);
        reset.setEnabled(!id && rig.presetTrimDb.load() != 0.f);
    }
    void begin(bool first)
    {
        invalidateTake();
        measuringRef = first;
        id = meter.start();
        ticks = 0;
        status.setText("Play now. Collecting 3 seconds of guitar...", juce::dontSendNotification);
        refresh();
    }
    void commit(float trim)
    {
        rig.presetTrimDb.store(trim);
        invalidateTake();
        changed();
        status.setText("Trim applied. Use SAVE to keep it in this patch.", juce::dontSendNotification);
    }
    void timerCallback() override
    {
        if (ready && std::abs(masterAtTake - rig.masterVolumeDb.load()) > .01f)
        {
            invalidateTake();
            return;
        }
        if (!id) return;
        LevelMatch::Reading result;
        if (!meter.read(id, result))
        {
            if (++ticks >= 200)
            {
                invalidateTake();
                status.setText("Not enough guitar signal. Check input, mute and tuner.", juce::dontSendNotification);
            }
            else status.setText("Play now    " + juce::String(meter.progress(id) * .1, 1) + " / 3.0 s of active guitar",
                                juce::dontSendNotification);
            return;
        }
        meter.cancel();
        id = 0;
        if (measuringRef)
        {
            ref = result;
            refName = patchName();
            hasRef = true;
            status.setText("Switch patches in the main window, then press 2.", juce::dontSendNotification);
        }
        else if (std::abs(result.input - ref.input) > 6.f)
            status.setText("Picking levels differ by over 6 dB. Repeat the target riff.", juce::dontSendNotification);
        else
        {
            take = result;
            masterAtTake = rig.masterVolumeDb.load();
            const float trim = rig.presetTrimDb.load();
            proposed = LevelMatch::suggest(ref.level, take, trim, std::max(-18.f, masterAtTake));
            ready = true;
            const bool limited = std::abs(proposed - trim - (ref.level - take.level)) > .01f;
            status.setText("Adjustment  " + db(proposed-trim) + (limited ? "   |   Limited for headroom" : "   |   Compare with Preview"),
                           juce::dontSendNotification);
        }
        refresh();
    }
    LevelMatch& meter;
    RigState& rig;
    std::function<juce::String()> patchName;
    std::function<void()> changed;
    juce::Component panel;
    juce::Label current, refLabel, targetLabel, status, hint;
    juce::TextButton reference { "1   Measure reference" }, target { "2   Measure target" };
    juce::TextButton preview { "Preview" }, apply { "Apply" }, cancel { "Cancel" }, reset { "Reset trim" };
    LevelMatch::Reading ref, take;
    juce::String refName;
    unsigned id = 0;
    int ticks = 0;
    float proposed = 0, masterAtTake = 0;
    bool hasRef = false, measuringRef = false, ready = false, audition = false;
};
}
