#pragma once

#include <JuceHeader.h>

namespace worship
{

/**
 * Custom dark boutique pedalboard LookAndFeel (pure vector graphics, HiDPI crisp).
 * Renders machined anodized knobs with accent glow arcs, sleek beveled faders,
 * stompbox LED toggle switches, and refined dark glass controls.
 */
class BoutiqueLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    BoutiqueLookAndFeel();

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

    void drawComboBox(juce::Graphics& g,
                      int width, int height,
                      bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override;

    void drawBubble(juce::Graphics& g,
                    juce::BubbleComponent& comp,
                    const juce::Point<float>& tip,
                    const juce::Rectangle<float>& body) override;

    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
};

} // namespace worship
