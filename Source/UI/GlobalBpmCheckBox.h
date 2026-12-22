#pragma once

#include <JuceHeader.h>
#include "UI/PixelArtAssets.h"

namespace worship
{
// The normal pedal theme paints toggles as solid buttons. Keep tempo sync
// visually distinct and make the whole label clickable.
class GlobalBpmCheckBox final : public juce::ToggleButton
{
public:
    GlobalBpmCheckBox() : juce::ToggleButton("BPM GLOBAL")
    {
        setTooltip("Sync to global BPM (TAP or manual). Uncheck for free timing.");
    }

    void paintButton(juce::Graphics& g, bool hover, bool down) override
    {
        const bool checked = getToggleState();
        const auto colour = checked || hover || hasKeyboardFocus(true)
                          ? PixelPalette::emeraldMint : PixelPalette::textSecondary;
        const auto box = juce::Rectangle<float>(4.f, getHeight() * 0.5f - 7.f, 14.f, 14.f);
        g.setColour(colour);
        g.drawRoundedRectangle(box, 3.f, 1.5f);
        if (checked)
        {
            g.fillRoundedRectangle(box, 3.f);
            g.setColour(PixelPalette::textDarkInk);
            const float y = box.getCentreY();
            g.drawLine(7.f, y, 10.f, y + 3.f, 2.f);
            g.drawLine(10.f, y + 3.f, 15.f, y - 3.f, 2.f);
        }
        g.setColour(down ? colour.darker() : colour);
        g.setFont(juce::FontOptions(12.f, juce::Font::bold));
        g.drawFittedText(getButtonText(), getLocalBounds().withTrimmedLeft(24),
                         juce::Justification::centredLeft, 1);
    }
};
}
