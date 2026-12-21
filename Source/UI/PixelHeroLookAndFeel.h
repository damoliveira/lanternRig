#pragma once

#include <JuceHeader.h>
#include "UI/PixelArtAssets.h"

namespace worship
{

/**
 * High-Bit Pixel Art LookAndFeel (Pokémon GBA/DS/HD-2D + Justice League 16/32-Bit Arcade HUD).
 *
 * Rendering Guarantees:
 * - ZERO blurred rounded rectangles or anti-aliased shadows.
 * - Strict nearest-neighbor sprite blitting (lowResamplingQuality) at integer scales.
 * - 2px macro-pixel snapped chamfered borders, bevels, segmented pixel-LED knob arcs,
 *   arcade faders, glowing crystal gem switches, and RPG dialogue tooltips.
 */
class PixelHeroLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    explicit PixelHeroLookAndFeel(const PixelArtAssets& artAssets);

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override;

    void drawLinearSlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPos,
                          float minSliderPos,
                          float maxSliderPos,
                          juce::Slider::SliderStyle style,
                          juce::Slider& slider) override;

    void drawToggleButton(juce::Graphics& g,
                          juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted,
                          bool shouldDrawButtonAsDown) override;

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawButtonText(juce::Graphics& g,
                        juce::TextButton& button,
                        bool shouldDrawButtonAsHighlighted,
                        bool shouldDrawButtonAsDown) override;

    void drawComboBox(juce::Graphics& g,
                      int width, int height,
                      bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override;

    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override;

    void drawPopupMenuItem(juce::Graphics& g,
                           const juce::Rectangle<int>& area,
                           bool isSeparator, bool isActive, bool isHighlighted,
                           bool isTicked, bool hasSubMenu,
                           const juce::String& text,
                           const juce::String& shortcutKeyText,
                           const juce::Drawable* icon,
                           const juce::Colour* textColourToUse) override;

    void drawBubble(juce::Graphics& g,
                    juce::BubbleComponent& comp,
                    const juce::Point<float>& tip,
                    const juce::Rectangle<float>& body) override;

    void drawTooltip(juce::Graphics& g,
                     const juce::String& text,
                     int width, int height) override;

    void drawLabel(juce::Graphics& g, juce::Label& label) override;

    juce::Font getComboBoxFont(juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox& combo, juce::Label& label) override
    {
        const int arrow = combo.getWidth() < 90 ? 14 : 21;
        label.setBounds(combo.getLocalBounds().withTrimmedLeft(5).withTrimmedRight(arrow));
        label.setFont(getComboBoxFont(combo));
    }
    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getLabelFont(juce::Label& label) override;
    juce::Font getSliderPopupFont(juce::Slider&) override;

private:
    const PixelArtAssets& assets;
};

} // namespace worship
