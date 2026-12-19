#include "UI/BoutiqueLookAndFeel.h"
#include <algorithm>
#include <cmath>

namespace worship
{

BoutiqueLookAndFeel::BoutiqueLookAndFeel()
{
    setColour(juce::ResizableWindow::backgroundColourId, juce::Colour(0xFF0C0F16));
    setColour(juce::PopupMenu::backgroundColourId,       juce::Colour(0xFF151A25));
    setColour(juce::PopupMenu::textColourId,             juce::Colour(0xFFEBF0F7));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xFF283349));
    setColour(juce::PopupMenu::highlightedTextColourId,  juce::Colours::white);
    setColour(juce::TextEditor::backgroundColourId,      juce::Colour(0xFF10141D));
    setColour(juce::TextEditor::textColourId,            juce::Colour(0xFFF1F5F9));
    setColour(juce::TextEditor::outlineColourId,         juce::Colour(0xFF2B3548));
    setColour(juce::TextEditor::focusedOutlineColourId,  juce::Colour(0xFF38BDF8));
    setColour(juce::TooltipWindow::backgroundColourId,   juce::Colour(0xFF141923));
    setColour(juce::TooltipWindow::textColourId,         juce::Colour(0xFFE2E8F0));
    setColour(juce::TooltipWindow::outlineColourId,      juce::Colour(0xFF334155));
}

void BoutiqueLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                           int x, int y, int width, int height,
                                           float sliderPos,
                                           float rotaryStartAngle,
                                           float rotaryEndAngle,
                                           juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(3.0f);
    const float diameter = std::min(bounds.getWidth(), bounds.getHeight());
    if (diameter < 10.0f)
        return;

    const float radius  = diameter * 0.5f;
    const float cx      = bounds.getCentreX();
    const float cy      = bounds.getCentreY();
    const float arcR    = radius - 2.5f;
    const float knobR   = radius * 0.72f;
    const float angle   = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    const auto accent   = slider.findColour(juce::Slider::rotarySliderFillColourId);
    const bool enabled  = slider.isEnabled();
    const bool hovering = slider.isMouseOverOrDragging();
    const float alpha   = enabled ? 1.0f : 0.35f;

    // 1. Background value track arc
    juce::Path bgArc;
    bgArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(juce::Colour(0xFF0A0D13).withAlpha(alpha));
    g.strokePath(bgArc, juce::PathStrokeType(3.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 2. Active luminous value arc + subtle glow
    if (sliderPos > 0.002f)
    {
        juce::Path valArc;
        valArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, angle, true);

        g.setColour(accent.withAlpha((hovering ? 0.32f : 0.20f) * alpha));
        g.strokePath(valArc, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour(accent.brighter(hovering ? 0.18f : 0.0f).withAlpha(alpha));
        g.strokePath(valArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 3. Soft drop shadow behind knob cap
    g.setColour(juce::Colours::black.withAlpha(0.45f * alpha));
    g.fillEllipse(cx - knobR, cy - knobR + 2.0f, knobR * 2.0f, knobR * 2.0f);

    // 4. Machined dark anodized metallic knob cap
    juce::ColourGradient capGrad(juce::Colour(hovering ? 0xFF343E52 : 0xFF2A3242).withAlpha(alpha),
                                 cx - knobR * 0.4f, cy - knobR * 0.6f,
                                 juce::Colour(0xFF141821).withAlpha(alpha),
                                 cx + knobR * 0.6f, cy + knobR * 0.8f, true);
    g.setGradientFill(capGrad);
    g.fillEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

    // Subtle specular rim highlight
    g.setColour(juce::Colour(0xFF475569).withAlpha((hovering ? 0.85f : 0.45f) * alpha));
    g.drawEllipse(cx - knobR + 0.5f, cy - knobR + 0.5f, (knobR - 0.5f) * 2.0f, (knobR - 0.5f) * 2.0f, 1.0f);

    // 5. Crisp pointer line
    juce::Path pointer;
    const float ptrLen = knobR * 0.58f;
    const float ptrW   = std::clamp(knobR * 0.14f, 1.8f, 2.8f);
    pointer.addRoundedRectangle(-ptrW * 0.5f, -knobR + 2.2f, ptrW, ptrLen, 1.2f);
    pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
    g.setColour((hovering ? juce::Colours::white : juce::Colour(0xFFE2E8F0)).withAlpha(alpha));
    g.fillPath(pointer);
}

void BoutiqueLookAndFeel::drawLinearSlider(juce::Graphics& g,
                                           int x, int y, int width, int height,
                                           float sliderPos,
                                           float /*minSliderPos*/,
                                           float /*maxSliderPos*/,
                                           juce::Slider::SliderStyle style,
                                           juce::Slider& slider)
{
    if (style != juce::Slider::LinearVertical)
    {
        LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos, 0.0f, 0.0f, style, slider);
        return;
    }

    const auto accent   = slider.findColour(juce::Slider::trackColourId);
    const bool hovering = slider.isMouseOverOrDragging();
    const float cx      = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
    const float trackW  = 6.0f;
    const float topY    = static_cast<float>(y) + 6.0f;
    const float botY    = static_cast<float>(y + height) - 6.0f;
    const float clampedPos = std::clamp(sliderPos, topY, botY);

    // Recessed matte track
    const juce::Rectangle<float> track(cx - trackW * 0.5f, topY, trackW, std::max(2.0f, botY - topY));
    g.setColour(juce::Colour(0xFF0A0D13));
    g.fillRoundedRectangle(track, 3.0f);
    g.setColour(juce::Colour(0xFF232C3D));
    g.drawRoundedRectangle(track, 3.0f, 0.8f);

    // Glowing active fill from bottom up to thumb
    const float fillH = botY - clampedPos;
    if (fillH > 1.0f)
    {
        const juce::Rectangle<float> fill(cx - trackW * 0.5f, clampedPos, trackW, fillH);
        g.setColour(accent.withAlpha(0.28f));
        g.fillRoundedRectangle(fill.expanded(2.0f, 0.0f), 4.0f);
        g.setColour(accent.brighter(hovering ? 0.15f : 0.0f));
        g.fillRoundedRectangle(fill, 3.0f);
    }

    // Beveled brushed-metal fader cap
    const float capW = std::min(static_cast<float>(width) - 4.0f, 22.0f);
    const float capH = 11.0f;
    const juce::Rectangle<float> cap(cx - capW * 0.5f, clampedPos - capH * 0.5f, capW, capH);

    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRoundedRectangle(cap.translated(0.0f, 1.5f), 2.5f);

    juce::ColourGradient capGrad(juce::Colour(hovering ? 0xFF475569 : 0xFF334155), cap.getX(), cap.getY(),
                                 juce::Colour(0xFF1A202C), cap.getX(), cap.getBottom(), false);
    g.setGradientFill(capGrad);
    g.fillRoundedRectangle(cap, 2.5f);

    g.setColour(juce::Colour(0xFF64748B).withAlpha(0.75f));
    g.drawRoundedRectangle(cap, 2.5f, 0.9f);

    // Center white grip notch
    g.setColour(juce::Colours::white.withAlpha(0.9f));
    g.fillRect(cap.getX() + 3.0f, cap.getCentreY() - 0.75f, cap.getWidth() - 6.0f, 1.5f);
}

void BoutiqueLookAndFeel::drawToggleButton(juce::Graphics& g,
                                           juce::ToggleButton& button,
                                           bool shouldDrawButtonAsHighlighted,
                                           bool /*shouldDrawButtonAsDown*/)
{
    const auto bounds = button.getLocalBounds().toFloat();
    const bool isOn   = button.getToggleState();
    const auto ledCol = button.findColour(juce::ToggleButton::tickColourId);
    const auto txtCol = button.findColour(juce::ToggleButton::textColourId);

    const float ledD = 9.0f;
    const float ledX = bounds.getX() + 3.0f;
    const float ledY = bounds.getCentreY() - ledD * 0.5f;

    // Stompbox LED glow halo when engaged
    if (isOn)
    {
        g.setColour(ledCol.withAlpha(0.32f));
        g.fillEllipse(ledX - 3.0f, ledY - 3.0f, ledD + 6.0f, ledD + 6.0f);
        g.setColour(ledCol.brighter(0.25f));
        g.fillEllipse(ledX, ledY, ledD, ledD);
        g.setColour(juce::Colours::white.withAlpha(0.65f));
        g.fillEllipse(ledX + 2.0f, ledY + 1.5f, 3.0f, 3.0f);
    }
    else
    {
        g.setColour(juce::Colour(0xFF1F2633));
        g.fillEllipse(ledX, ledY, ledD, ledD);
        g.setColour(juce::Colour(0xFF3E4A61));
        g.drawEllipse(ledX, ledY, ledD, ledD, 1.0f);
    }

    auto textArea = bounds.withTrimmedLeft(ledD + 7.0f);
    g.setColour(isOn ? txtCol : txtCol.withAlpha(shouldDrawButtonAsHighlighted ? 0.85f : 0.6f));
    g.setFont(juce::FontOptions(11.0f, isOn ? juce::Font::bold : juce::Font::plain));
    g.drawFittedText(button.getButtonText(), textArea.toNearestInt(), juce::Justification::centredLeft, 1);
}

void BoutiqueLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                               juce::Button& button,
                                               const juce::Colour& backgroundColour,
                                               bool shouldDrawButtonAsHighlighted,
                                               bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    auto baseCol = backgroundColour;

    if (shouldDrawButtonAsDown)
        baseCol = baseCol.darker(0.18f);
    else if (shouldDrawButtonAsHighlighted)
        baseCol = baseCol.brighter(0.14f);

    juce::ColourGradient grad(baseCol.brighter(0.08f), bounds.getX(), bounds.getY(),
                              baseCol.darker(0.12f), bounds.getX(), bounds.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(bounds, 5.0f);

    const bool toggled = button.getToggleState();
    g.setColour(toggled ? baseCol.brighter(0.45f) : juce::Colour(0xFF334057));
    g.drawRoundedRectangle(bounds, 5.0f, toggled ? 1.2f : 0.9f);
}

void BoutiqueLookAndFeel::drawComboBox(juce::Graphics& g,
                                       int width, int height,
                                       bool /*isButtonDown*/,
                                       int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                                       juce::ComboBox& box)
{
    const auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle(bounds, 5.0f);

    g.setColour(box.isMouseOver() ? juce::Colour(0xFF475569) : box.findColour(juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle(bounds, 5.0f, 1.0f);

    // Crisp vector chevron
    const float ax = static_cast<float>(width) - 13.0f;
    const float ay = static_cast<float>(height) * 0.5f - 2.0f;
    juce::Path arrow;
    arrow.startNewSubPath(ax - 3.5f, ay);
    arrow.lineTo(ax, ay + 4.0f);
    arrow.lineTo(ax + 3.5f, ay);
    g.setColour(juce::Colour(0xFF94A3B8));
    g.strokePath(arrow, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void BoutiqueLookAndFeel::drawBubble(juce::Graphics& g,
                                     juce::BubbleComponent&,
                                     const juce::Point<float>& /*tip*/,
                                     const juce::Rectangle<float>& body)
{
    g.setColour(juce::Colour(0xF0121722));
    g.fillRoundedRectangle(body, 5.0f);
    g.setColour(juce::Colour(0xFF38BDF8).withAlpha(0.75f));
    g.drawRoundedRectangle(body, 5.0f, 1.0f);
}

juce::Font BoutiqueLookAndFeel::getComboBoxFont(juce::ComboBox&)
{
    return juce::Font(juce::FontOptions(11.5f, juce::Font::plain));
}

juce::Font BoutiqueLookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight)
{
    return juce::Font(juce::FontOptions(std::min(11.5f, static_cast<float>(buttonHeight) * 0.58f), juce::Font::bold));
}

} // namespace worship
