#include "UI/PixelHeroLookAndFeel.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
inline int snap2(int v) noexcept { return (v / 2) * 2; }

void drawFacetedGemLed(juce::Graphics& g,
                       int x, int y,
                       juce::Colour accent,
                       bool lit) noexcept
{
    // 14x14 crisp 2px-grid faceted pixel crystal LED
    const int sx = snap2(x);
    const int sy = snap2(y);

    if (lit)
    {
        // Outer pixel glow corners
        g.setColour(accent.withAlpha(0.35f));
        g.fillRect(sx - 2, sy + 2, 18, 10);
        g.fillRect(sx + 2, sy - 2, 10, 18);
    }

    // Crisp dark chamfered pixel outline
    g.setColour(PixelPalette::outlineDark);
    g.fillRect(sx + 2, sy, 10, 14);
    g.fillRect(sx, sy + 2, 14, 10);

    // Core jewel body
    const auto coreCol = lit ? accent : juce::Colour(0xFF12261E);
    const auto hiCol   = lit ? accent.brighter(0.55f) : juce::Colour(0xFF1F4738);
    const auto loCol   = lit ? accent.darker(0.45f) : juce::Colour(0xFF081410);

    g.setColour(coreCol);
    g.fillRect(sx + 2, sy + 2, 10, 10);

    // Top-left facet highlight
    g.setColour(hiCol);
    g.fillRect(sx + 2, sy + 2, 8, 2);
    g.fillRect(sx + 2, sy + 4, 2, 4);

    // Bottom-right facet shadow
    g.setColour(loCol);
    g.fillRect(sx + 4, sy + 10, 8, 2);
    g.fillRect(sx + 10, sy + 4, 2, 6);

    // Pure white pixel specular glint when lit
    if (lit)
    {
        g.setColour(juce::Colours::white);
        g.fillRect(sx + 4, sy + 4, 2, 2);
    }
}
} // namespace

PixelHeroLookAndFeel::PixelHeroLookAndFeel(const PixelArtAssets& artAssets)
    : assets(artAssets)
{
    setColour(juce::ResizableWindow::backgroundColourId, PixelPalette::bgCanvas);
    setColour(juce::PopupMenu::backgroundColourId,       PixelPalette::panelBody);
    setColour(juce::PopupMenu::textColourId,             PixelPalette::textPrimary);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xFF163D2E));
    setColour(juce::PopupMenu::highlightedTextColourId,  PixelPalette::emeraldMint);
    setColour(juce::TooltipWindow::backgroundColourId,   PixelPalette::panelBody);
    setColour(juce::TooltipWindow::textColourId,         PixelPalette::textPrimary);
    setColour(juce::TooltipWindow::outlineColourId,      PixelPalette::emeraldWill);
    setColour(juce::Slider::textBoxTextColourId,         PixelPalette::textPrimary);
    setColour(juce::Slider::textBoxBackgroundColourId,   juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxOutlineColourId,      juce::Colours::transparentBlack);
    setColour(juce::AlertWindow::backgroundColourId,     PixelPalette::panelBody);
    setColour(juce::AlertWindow::textColourId,           PixelPalette::textPrimary);
    setColour(juce::AlertWindow::outlineColourId,        PixelPalette::emeraldWill);
    setColour(juce::TextEditor::backgroundColourId,      PixelPalette::panelWell);
    setColour(juce::TextEditor::textColourId,            PixelPalette::textPrimary);
    setColour(juce::TextEditor::outlineColourId,         PixelPalette::bevelLight);
    setColour(juce::TextEditor::focusedOutlineColourId,  PixelPalette::emeraldMint);
}

void PixelHeroLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                            int x, int y, int width, int height,
                                            float sliderPosProportional,
                                            float rotaryStartAngle,
                                            float rotaryEndAngle,
                                            juce::Slider& slider)
{
    const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
    const int cx = snap2(x + width / 2);
    const int cy = snap2(y + height / 2);

    const auto& sprite = assets.getKnobSprite(); // 18x18
    const int minDim   = std::min(width, height);
    const int scale    = (minDim >= 44) ? 2 : 1; // Exact integer scaling — ZERO blur!
    const int dialW    = sprite.getWidth() * scale;
    const int dialH    = sprite.getHeight() * scale;
    const int dialX    = snap2(cx - dialW / 2);
    const int dialY    = snap2(cy - dialH / 2);

    // 1. Segmented Pixel-LED Arc around the knob (13 crisp square pixel LEDs)
    constexpr int kNumLeds = 13;
    const float ledRadius  = static_cast<float>(dialW) * 0.5f + 5.0f;
    const int   litCount   = static_cast<int>(std::round(sliderPosProportional * static_cast<float>(kNumLeds)));

    for (int i = 0; i < kNumLeds; ++i)
    {
        const float frac  = static_cast<float>(i) / static_cast<float>(kNumLeds - 1);
        const float angle = rotaryStartAngle + frac * (rotaryEndAngle - rotaryStartAngle);
        const int lx = snap2(cx + static_cast<int>(std::round(std::sin(angle) * ledRadius)) - 2);
        const int ly = snap2(cy - static_cast<int>(std::round(std::cos(angle) * ledRadius)) - 2);

        const bool isLit = (i < litCount) || (sliderPosProportional > 0.005f && i == 0);
        // Dark 1-pixel frame behind each LED
        g.setColour(PixelPalette::outlineDark);
        g.fillRect(lx - 1, ly - 1, 6, 6);

        if (isLit)
        {
            g.setColour(accent);
            g.fillRect(lx, ly, 4, 4);
            g.setColour(accent.brighter(0.65f));
            g.fillRect(lx, ly, 2, 2);
        }
        else
        {
            g.setColour(juce::Colour(0xFF13261F));
            g.fillRect(lx, ly, 4, 4);
        }
    }

    // 2. Hard 2px pixel shadow beneath knob body
    g.setColour(juce::Colour(0xFF040907));
    g.fillRect(dialX + 4, dialY + dialH - 2, dialW - 6, 4);

    // 3. Nearest-neighbor blit of pre-rendered 16-bit metallic knob sprite
    PixelArtAssets::drawPixelBlit(g, sprite, dialX, dialY, scale);

    // 4. Crisp snapped pixel pointer along current angle
    const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    const float sinA  = std::sin(angle);
    const float cosA  = std::cos(angle);
    const float maxR  = static_cast<float>(dialW) * 0.34f;

    const int steps = std::max(3, static_cast<int>(maxR / 2.0f));
    for (int s = 1; s <= steps; ++s)
    {
        const float r = (static_cast<float>(s) / static_cast<float>(steps)) * maxR;
        const int px  = snap2(cx + static_cast<int>(std::round(sinA * r)) - 1);
        const int py  = snap2(cy - static_cast<int>(std::round(cosA * r)) - 1);

        // Tip lights up in white/gold, stem lights up in module accent
        g.setColour((s == steps) ? juce::Colours::white : accent.brighter(0.25f));
        g.fillRect(px, py, 2, 2);
    }

    // Center axle rivet pixel
    g.setColour(PixelPalette::outlineDark);
    g.fillRect(cx - 2, cy - 2, 4, 4);
    g.setColour(accent.brighter(0.3f));
    g.fillRect(cx - 1, cy - 1, 2, 2);
}

void PixelHeroLookAndFeel::drawLinearSlider(juce::Graphics& g,
                                            int x, int y, int width, int height,
                                            float sliderPos,
                                            float /*minSliderPos*/,
                                            float /*maxSliderPos*/,
                                            juce::Slider::SliderStyle style,
                                            juce::Slider& slider)
{
    const auto accent = slider.findColour(juce::Slider::trackColourId);
    const auto& cap   = assets.getFaderCapSprite(); // 16x10

    if (style == juce::Slider::LinearVertical)
    {
        const int cx     = snap2(x + width / 2);
        const int trackW = 10;
        const int trackX = snap2(cx - trackW / 2);
        const int trackY = snap2(y + 4);
        const int trackH = std::max(16, snap2(height - 8));

        // Recessed pixel track slot
        g.setColour(PixelPalette::outlineDark);
        g.fillRect(trackX - 2, trackY - 2, trackW + 4, trackH + 4);
        g.setColour(PixelPalette::panelWell);
        g.fillRect(trackX, trackY, trackW, trackH);

        // Segmented pixel energy bars from bottom up to sliderPos
        const int posY = std::clamp(snap2(static_cast<int>(std::round(sliderPos))), trackY, trackY + trackH);
        for (int segY = trackY + trackH - 4; segY >= posY; segY -= 4)
        {
            g.setColour(accent);
            g.fillRect(trackX + 2, segY, trackW - 4, 2);
            g.setColour(accent.brighter(0.55f));
            g.fillRect(trackX + 2, segY, 2, 2);
        }

        // Chunky arcade/RPG fader cap blitted at exact integer scale
        const int scale = (width >= 34) ? 2 : 1;
        const int capW  = cap.getWidth() * scale;
        const int capH  = cap.getHeight() * scale;
        const int capX  = snap2(cx - capW / 2);
        const int capY  = std::clamp(snap2(static_cast<int>(std::round(sliderPos)) - capH / 2),
                                     y, y + height - capH);

        // Hard drop shadow under cap
        g.setColour(juce::Colour(0xFF040806));
        g.fillRect(capX + 2, capY + capH, capW - 2, 2);

        PixelArtAssets::drawPixelBlit(g, cap, capX, capY, scale);

        // Glowing center line accent on cap
        g.setColour(accent);
        g.fillRect(capX + 2 * scale, capY + (capH / 2) - 1, capW - 4 * scale, 2);
    }
    else
    {
        const int cy     = snap2(y + height / 2);
        const int trackH = 10;
        const int trackY = snap2(cy - trackH / 2);
        const int trackX = snap2(x + 4);
        const int trackW = std::max(16, snap2(width - 8));

        g.setColour(PixelPalette::outlineDark);
        g.fillRect(trackX - 2, trackY - 2, trackW + 4, trackH + 4);
        g.setColour(PixelPalette::panelWell);
        g.fillRect(trackX, trackY, trackW, trackH);

        const int posX = std::clamp(snap2(static_cast<int>(std::round(sliderPos))), trackX, trackX + trackW);
        for (int segX = trackX + 2; segX < posX; segX += 4)
        {
            g.setColour(accent);
            g.fillRect(segX, trackY + 2, 2, trackH - 4);
        }

        const int thumbW = 12;
        const int thumbH = 18;
        const int tx = std::clamp(snap2(posX - thumbW / 2), x, x + width - thumbW);
        const int ty = snap2(cy - thumbH / 2);
        PixelArtAssets::drawPixelFrame(g, { tx, ty, thumbW, thumbH },
                                       juce::Colour(0xFF1F4738), PixelPalette::outlineDark,
                                       juce::Colour(0xFF86EFAC), juce::Colour(0xFF0A1712), true);
    }
}

void PixelHeroLookAndFeel::drawToggleButton(juce::Graphics& g,
                                            juce::ToggleButton& button,
                                            bool shouldDrawButtonAsHighlighted,
                                            bool /*shouldDrawButtonAsDown*/)
{
    const bool on = button.getToggleState();
    const auto accent = button.findColour(juce::ToggleButton::tickColourId);
    auto b = button.getLocalBounds();

    const int ledY = snap2(b.getCentreY() - 7);
    drawFacetedGemLed(g, b.getX() + 2, ledY, accent, on);

    const auto textCol = on
        ? PixelPalette::textPrimary
        : (shouldDrawButtonAsHighlighted ? PixelPalette::textPrimary : PixelPalette::textSecondary);

    auto textArea = b.withTrimmedLeft(18);
    g.setFont(assets.makeFont(13.5f, true));
    g.setColour(PixelPalette::textShadow);
    g.drawFittedText(button.getButtonText(), textArea.translated(1, 1), juce::Justification::centredLeft, 1, 0.78f);
    g.setColour(textCol);
    g.drawFittedText(button.getButtonText(), textArea, juce::Justification::centredLeft, 1, 0.78f);
}

void PixelHeroLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                                juce::Button& button,
                                                const juce::Colour& backgroundColour,
                                                bool shouldDrawButtonAsHighlighted,
                                                bool shouldDrawButtonAsDown)
{
    const bool isOn = button.getToggleState();
    const auto accentBorder = isOn ? backgroundColour.brighter(0.45f) : PixelPalette::bevelLight;
    PixelArtAssets::drawPixelButton(g,
                                    button.getLocalBounds().reduced(1),
                                    backgroundColour,
                                    accentBorder,
                                    shouldDrawButtonAsHighlighted,
                                    shouldDrawButtonAsDown,
                                    isOn);
}

void PixelHeroLookAndFeel::drawButtonText(juce::Graphics& g,
                                          juce::TextButton& button,
                                          bool /*shouldDrawButtonAsHighlighted*/,
                                          bool shouldDrawButtonAsDown)
{
    const bool isOn = button.getToggleState();
    const auto bgCol = button.findColour(isOn ? juce::TextButton::buttonOnColourId
                                              : juce::TextButton::buttonColourId);
    auto textCol = button.findColour(isOn ? juce::TextButton::textColourOnId
                                          : juce::TextButton::textColourOffId);

    // Guarantee WCAG AAA contrast (>= 7:1) without harsh pure-white halation
    const bool brightBg = (bgCol.getPerceivedBrightness() > 0.62f);
    if (brightBg)
        textCol = PixelPalette::textDarkInk;
    else if (textCol == juce::Colours::white)
        textCol = PixelPalette::textPrimary;

    auto font = getTextButtonFont(button, button.getHeight());
    g.setFont(font);

    auto textArea = button.getLocalBounds().reduced(4, 1);
    if (shouldDrawButtonAsDown)
        textArea.translate(0, 1);

    const float alpha = button.isEnabled() ? 1.0f : 0.45f;
    if (!brightBg)
    {
        g.setColour(PixelPalette::textShadow.withMultipliedAlpha(alpha));
        g.drawFittedText(button.getButtonText(), textArea.translated(1, 1), juce::Justification::centred, 1, 0.75f);
    }
    g.setColour(textCol.withMultipliedAlpha(alpha));
    g.drawFittedText(button.getButtonText(), textArea, juce::Justification::centred, 1, 0.75f);
}

void PixelHeroLookAndFeel::drawComboBox(juce::Graphics& g,
                                        int width, int height,
                                        bool isButtonDown,
                                        int buttonX, int buttonY, int buttonW, int buttonH,
                                        juce::ComboBox& box)
{
    const auto bgCol = box.findColour(juce::ComboBox::backgroundColourId);
    PixelArtAssets::drawPixelFrame(g, { 0, 0, width, height },
                                   bgCol,
                                   PixelPalette::outlineDark,
                                   isButtonDown ? PixelPalette::bevelShadow : PixelPalette::bevelLight,
                                   PixelPalette::bevelShadow,
                                   false);

    // Crisp pixel dropdown arrow (▼) snapped to 2px grid
    const int cx = snap2(buttonX + buttonW / 2);
    const int cy = snap2(buttonY + buttonH / 2);
    g.setColour(PixelPalette::emeraldMint);
    g.fillRect(cx - 4, cy - 2, 10, 2);
    g.fillRect(cx - 2, cy,      6, 2);
    g.fillRect(cx,     cy + 2,  2, 2);
}

void PixelHeroLookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int width, int height)
{
    // Oa Command Deck RPG Menu Frame
    PixelArtAssets::drawPixelFrame(g, { 0, 0, width, height },
                                   PixelPalette::panelBody,
                                   PixelPalette::outlineDark,
                                   PixelPalette::emeraldWill,
                                   PixelPalette::bevelShadow,
                                   false);
}

void PixelHeroLookAndFeel::drawPopupMenuItem(juce::Graphics& g,
                                             const juce::Rectangle<int>& area,
                                             bool isSeparator, bool isActive, bool isHighlighted,
                                             bool isTicked, bool /*hasSubMenu*/,
                                             const juce::String& text,
                                             const juce::String& /*shortcutKeyText*/,
                                             const juce::Drawable* /*icon*/,
                                             const juce::Colour* textColourToUse)
{
    if (isSeparator)
    {
        g.setColour(PixelPalette::bevelLight);
        g.fillRect(area.getX() + 6, area.getCentreY(), area.getWidth() - 12, 2);
        return;
    }

    auto r = area.reduced(4, 1);
    if (isHighlighted && isActive)
    {
        g.setColour(juce::Colour(0xFF163D2E));
        g.fillRect(r);
        // Classic RPG pixel selection arrow ▶ in Radiant Emerald
        const int ax = snap2(r.getX() + 4);
        const int ay = snap2(r.getCentreY());
        g.setColour(PixelPalette::emeraldMint);
        g.fillRect(ax,     ay - 4, 2, 8);
        g.fillRect(ax + 2, ay - 2, 2, 4);
        g.fillRect(ax + 4, ay,     2, 2);
    }
    else if (isTicked)
    {
        g.setColour(PixelPalette::emeraldMint);
        g.fillRect(snap2(r.getX() + 5), snap2(r.getCentreY() - 2), 4, 4);
    }

    const auto col = (isHighlighted && isActive)
        ? PixelPalette::emeraldMint
        : (textColourToUse != nullptr ? *textColourToUse : PixelPalette::textPrimary);

    g.setColour(isActive ? col : col.withAlpha(0.50f));
    g.setFont(assets.makeFont(14.5f, true));
    g.drawText(text, r.withTrimmedLeft(16), juce::Justification::centredLeft, true);
}

void PixelHeroLookAndFeel::drawBubble(juce::Graphics& g,
                                      juce::BubbleComponent& /*comp*/,
                                      const juce::Point<float>& /*tip*/,
                                      const juce::Rectangle<float>& body)
{
    // Crisp high-contrast RPG dialogue-style live knob value tooltip pill
    auto r = body.toNearestInt();
    PixelArtAssets::drawPixelFrame(g, r,
                                   PixelPalette::bgHudBar,
                                   PixelPalette::outlineDark,
                                   PixelPalette::emeraldMint,
                                   PixelPalette::bevelLight,
                                   true);
}

void PixelHeroLookAndFeel::drawTooltip(juce::Graphics& g,
                                       const juce::String& text,
                                       int width, int height)
{
    PixelArtAssets::drawPixelFrame(g, { 0, 0, width, height },
                                   PixelPalette::bgHudBar,
                                   PixelPalette::outlineDark,
                                   PixelPalette::emeraldMint,
                                   PixelPalette::bevelLight,
                                   false);
    g.setColour(PixelPalette::textPrimary);
    g.setFont(assets.makeFont(14.0f, true));
    g.drawFittedText(text, juce::Rectangle<int>(8, 5, width - 16, height - 10),
                     juce::Justification::centred, 3, 0.85f);
}

void PixelHeroLookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label)
{
    auto b = label.getLocalBounds();
    const auto bg = label.findColour(juce::Label::backgroundColourId);
    const bool hasBg = !bg.isTransparent();
    if (hasBg)
    {
        g.setColour(bg);
        g.fillRect(b);
        g.setColour(PixelPalette::outlineDark);
        g.drawRect(b, 1);
    }

    if (!label.isBeingEdited())
    {
        const float alpha = label.isEnabled() ? 1.0f : 0.55f;
        auto txtCol = label.findColour(juce::Label::textColourId);
        if (txtCol == juce::Colours::white)
            txtCol = PixelPalette::textPrimary;

        const bool brightBg = hasBg && (bg.getPerceivedBrightness() > 0.62f);
        if (brightBg)
            txtCol = PixelPalette::textDarkInk;

        const auto font = getLabelFont(label);
        g.setFont(font);

        const auto textArea = getLabelBorderSize(label).subtractedFrom(b);
        const int maxLines = std::max(1, static_cast<int>(static_cast<float>(textArea.getHeight()) / std::max(12.0f, font.getHeight())));
        const float minScale = std::min(label.getMinimumHorizontalScale(), 0.72f);

        if (!brightBg)
        {
            g.setColour(PixelPalette::textShadow.withMultipliedAlpha(alpha * 0.85f));
            g.drawFittedText(label.getText(), textArea.translated(1, 1), label.getJustificationType(), maxLines, minScale);
        }
        g.setColour(txtCol.withMultipliedAlpha(alpha));
        g.drawFittedText(label.getText(), textArea, label.getJustificationType(), maxLines, minScale);
    }
}

juce::Font PixelHeroLookAndFeel::getComboBoxFont(juce::ComboBox& box)
{
    const float base = (box.getHeight() >= 28) ? 15.5f : 14.0f;
    return assets.makeFont(base, true);
}

juce::Font PixelHeroLookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight)
{
    const float target = std::clamp(static_cast<float>(buttonHeight) * 0.58f, 13.5f, 16.5f);
    return assets.makeFont(target, true);
}

juce::Font PixelHeroLookAndFeel::getPopupMenuFont()
{
    return assets.makeFont(14.5f, true);
}

juce::Font PixelHeroLookAndFeel::getLabelFont(juce::Label& label)
{
    const bool isSliderBox = (dynamic_cast<juce::Slider*>(label.getParentComponent()) != nullptr);
    const bool isMonoProp  = static_cast<bool>(label.getProperties().getWithDefault("mono", false));
    if (isSliderBox || isMonoProp)
    {
        const float h = isSliderBox ? 13.5f : std::max(13.5f, label.getFont().getHeight());
        return assets.makeMonoFont(h, true);
    }

    const float requested = label.getFont().getHeight();
    // Enforce 1-meter minimum legibility (13.5 pt+) while honoring larger explicit headers
    const float h = std::max(13.5f, requested);
    return assets.makeFont(h, true);
}

juce::Font PixelHeroLookAndFeel::getSliderPopupFont(juce::Slider&)
{
    return assets.makeMonoFont(16.0f, true);
}

} // namespace worship
