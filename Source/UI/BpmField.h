#pragma once

#include <JuceHeader.h>
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"

namespace worship
{
class BpmField final : public juce::Label
{
public:
    explicit BpmField(RigState& state) : rigState(state)
    {
        setEditable(true, true, false);
        setJustificationType(juce::Justification::centred);
        setBorderSize(juce::BorderSize<int>(0));
        setColour(backgroundColourId, PixelPalette::panelWell);
        setColour(textColourId, PixelPalette::emeraldMint);
        setColour(outlineColourId, juce::Colour(0xff38665b));
        setMouseCursor(juce::MouseCursor::IBeamCursor);
        setTooltip("Click to enter 40-240 BPM. Enter to apply, Esc to cancel.");
        onEditorShow = [this]
        {
            if (auto* editor = getCurrentTextEditor())
            {
                editor->setJustification(juce::Justification::centred);
                editor->setInputRestrictions(3, "0123456789");
                editor->setText(juce::String(currentBpm()), false);
                editor->selectAll();
            }
        };
        onTextChange = [this]
        {
            const int value = getText().getIntValue();
            if (value >= 40 && value <= 240 && onApply)
                onApply(static_cast<float>(value));
            refresh();
        };
        refresh();
    }

    void refresh()
    {
        if (!isBeingEdited())
            setText(juce::String(currentBpm()) + " BPM", juce::dontSendNotification);
    }

    std::function<void(float)> onApply;

private:
    int currentBpm() const { return juce::roundToInt(rigState.bpm.load(std::memory_order_relaxed)); }
    RigState& rigState;
};
}
