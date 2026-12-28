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
          meter(engine.getLevelMatch()), graph(engine.getSignalChainGraph()), rig(state), patchName(std::move(name)), changed(std::move(edited))
    {
        setUsingNativeTitleBar(false);
        setResizable(false, false);
        panel.setSize(530, 336);
        selector.setBounds(20, 288, 490, 34);
        selector.setTooltip("Choose Whole Preset (Smart Level Match) or a single block (Auto Gain Match).");
        panel.addAndMakeVisible(selector);
        selector.onChange = [this]
        {
            block = std::max(0, selector.getSelectedId()-1);
            hasRef = false;
            invalidateTake();
        };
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
        auto button = [this](juce::TextButton& b, int x, int y, int w)
        {
            b.setBounds(x, y, w, 34);
            b.setColour(juce::TextButton::buttonColourId, LanternUI::deepTint);
            b.setColour(juce::TextButton::textColourOffId, PixelPalette::ts8Glow);
            panel.addAndMakeVisible(b);
        };
        button(reference, 20, 106, 240);
        button(target, 270, 106, 240);
        button(preview, 20, 205, 120);
        button(apply, 146, 205, 110);
        button(cancel, 262, 205, 110);
        button(reset, 378, 205, 132);
        reference.setTooltip("Measure the reference preset (or bypassed block) loudness while playing your riff.");
        target.setTooltip("Measure the target preset (or engaged block) loudness and compute the suggested trim.");
        preview.setTooltip("Audition the suggested trim live before applying.");
        apply.setTooltip("Apply the suggested trim to the current preset/block (click SAVE to keep permanently).");
        cancel.setTooltip("Discard the current measurement and stop previewing.");
        reset.setTooltip("Reset the selected preset or block trim back to 0.0 dB.");
        reference.onClick = [this] { begin(true); };
        target.onClick = [this] { begin(false); };
        preview.onClick = [this]
        {
            if (!ready) return;
            audition = !audition;
            rig.previewBlock.store(block);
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
    void open(bool byBlock)
    {
        populate(byBlock);
        invalidateTake();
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
    void invalidateTake(bool patchChanged = false)
    {
        if (patchChanged) populate(block != 0);
        meter.cancel();
        rig.previewTrimDb.store(-100.f);
        audition = ready = false;
        id = 0;
        status.setText(block ? (hasRef ? "Enable the selected block and press 2." : "Bypass the selected block in the chain and press 1.")
                       : hasRef ? "Reference kept. Play the same riff on the target patch."
                              : "Choose a reference patch and press 1.", juce::dontSendNotification);
        refresh();
    }
private:
    void populate(bool byBlock)
    {
        selector.clear(juce::dontSendNotification);
        selector.addItem("Smart Level Match   /   Whole preset", 1);
        const auto topology = graph.getCurrentTopology();
        int first = 0;
        for (int i = 1; i < RigState::trimCount; ++i)
            if (topology.contains(ChainNodeType(i)))
            {
                if (!first) first = i;
                selector.addItem(juce::String("Auto Gain Match   /   ") + topology.label(ChainNodeType(i)), i+1);
            }
        if (block || byBlock) hasRef = false;
        block = byBlock ? (block && topology.contains(ChainNodeType(block)) ? block : first) : 0;
        selector.setSelectedId(block+1, juce::dontSendNotification);
    }
    std::atomic<float>& trimValue() { return block ? rig.blockTrimDb[block] : rig.presetTrimDb; }
    static juce::String db(float value)
    {
        return juce::String(value > 0 ? "+" : "") + juce::String(value, 1) + " dB";
    }
    void refresh()
    {
        setName(block ? "Auto Gain Match by Block" : "Smart Level Match");
        reference.setButtonText(block ? "1   Measure OFF" : "1   Measure reference");
        target.setButtonText(block ? "2   Measure ON" : "2   Measure target");
        hint.setText(block ? "Play the same riff twice. Output trim follows this block across the entire mix. Use SAVE to keep it."
                           : "Play the same riff twice. Apply changes this patch only. Use SAVE to keep it.", juce::dontSendNotification);
        current.setText("Current   " + patchName() + "    |    Trim " + db(trimValue().load()), juce::dontSendNotification);
        refLabel.setText(hasRef ? "Reference   " + refName + "    " + db(ref.level) : "Reference   --", juce::dontSendNotification);
        targetLabel.setText(ready ? "Target   " + db(take.level) + "    |    Proposed trim " + db(proposed)
                                  : "Target   --", juce::dontSendNotification);
        reference.setEnabled(!id);
        target.setEnabled(hasRef && !id);
        preview.setEnabled(ready);
        preview.setButtonText(audition ? "Original" : "Preview");
        apply.setEnabled(ready);
        cancel.setEnabled(id || ready);
        reset.setEnabled(!id && trimValue().load() != 0.f);
    }
    void begin(bool first)
    {
        invalidateTake();
        takeMask = rig.matchActiveMask.load();
        if (block)
        {
            const auto bit = 1ull << block;
            if (!graph.getCurrentTopology().contains(ChainNodeType(block)) || bool(takeMask & bit) == first)
            {
                status.setText(first ? "Bypass the selected block first." : "Enable the selected block first.", juce::dontSendNotification);
                return;
            }
            if (!first && (takeMask & ~bit) != referenceMask)
            {
                status.setText("Other blocks changed. Restore them or measure OFF again.", juce::dontSendNotification);
                return;
            }
        }
        measuringRef = first;
        id = meter.start();
        ticks = 0;
        status.setText("Play now. Collecting 3 seconds of guitar...", juce::dontSendNotification);
        refresh();
    }
    void commit(float trim)
    {
        trimValue().store(trim);
        invalidateTake();
        changed();
        status.setText("Trim applied. Use SAVE to keep it in this patch.", juce::dontSendNotification);
    }
    void timerCallback() override
    {
        if ((ready || id) && rig.matchActiveMask.load() != takeMask)
        {
            invalidateTake();
            status.setText("Block state changed. Repeat measurement.", juce::dontSendNotification);
            return;
        }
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
            referenceMask = takeMask;
            refName = patchName();
            hasRef = true;
            status.setText(block ? "Enable the selected block, then press 2." : "Switch patches in the main window, then press 2.", juce::dontSendNotification);
        }
        else if (std::abs(result.input - ref.input) > 6.f)
            status.setText("Picking levels differ by over 6 dB. Repeat the target riff.", juce::dontSendNotification);
        else
        {
            take = result;
            masterAtTake = rig.masterVolumeDb.load();
            const float trim = rig.outputTrim(takeMask);
            const float desired = LevelMatch::suggest(ref.level, take, trim, std::max(-18.f, masterAtTake));
            proposed = std::clamp(desired - rig.sumTrim(takeMask, block), -12.f, 6.f);
            const float delta = rig.outputTrim(takeMask, block, proposed) - trim;
            ready = true;
            const bool limited = std::abs(delta - (ref.level - take.level)) > .01f;
            status.setText("Adjustment  " + db(delta) + (limited ? "   |   Limited for headroom" : "   |   Compare with Preview"),
                           juce::dontSendNotification);
        }
        refresh();
    }
    LevelMatch& meter;
    SignalChainGraph& graph;
    int block = 0;
    uint64_t takeMask = 0, referenceMask = 0;
    RigState& rig;
    std::function<juce::String()> patchName;
    std::function<void()> changed;
    juce::Component panel;
    juce::ComboBox selector;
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
