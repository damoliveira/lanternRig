#include "UI/PixelHeroLookAndFeel.h"
#include "UI/CorpsThemeManager.h"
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
    refreshThemeColours();
}

void PixelHeroLookAndFeel::refreshThemeColours()
{
    setColour(juce::ListBox::backgroundColourId, PixelPalette::panelWell);
    setColour(juce::ListBox::outlineColourId, LanternUI::line);
    setColour(juce::ListBox::textColourId, PixelPalette::textPrimary);
    setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
    setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
    setColour(juce::Label::textColourId, PixelPalette::textSecondary);
    setColour(juce::ScrollBar::thumbColourId, PixelPalette::bevelLight.brighter(0.25f));
    setColour(juce::TextButton::buttonColourId, PixelPalette::panelBody);
    setColour(juce::TextButton::buttonOnColourId, LanternUI::mint);
    setColour(juce::TextEditor::highlightColourId, LanternUI::mint.withAlpha(0.35f));
    setColour(juce::ResizableWindow::backgroundColourId, PixelPalette::bgCanvas);
    setColour(juce::PopupMenu::backgroundColourId,       PixelPalette::panelBody);
    setColour(juce::PopupMenu::textColourId,             PixelPalette::textPrimary);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, LanternUI::deepTint);
    setColour(juce::PopupMenu::highlightedTextColourId,  LanternUI::hover);
    setColour(juce::TooltipWindow::backgroundColourId,   PixelPalette::panelBody);
    setColour(juce::TooltipWindow::textColourId,         PixelPalette::textPrimary);
    setColour(juce::TooltipWindow::outlineColourId,      LanternUI::mint);
    setColour(juce::Slider::textBoxTextColourId,         PixelPalette::textPrimary);
    setColour(juce::Slider::textBoxBackgroundColourId,   juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxOutlineColourId,      juce::Colours::transparentBlack);
    setColour(juce::AlertWindow::backgroundColourId,     PixelPalette::panelBody);
    setColour(juce::AlertWindow::textColourId,           PixelPalette::textPrimary);
    setColour(juce::AlertWindow::outlineColourId,        LanternUI::mint);
    setColour(juce::TextEditor::backgroundColourId,      PixelPalette::panelWell);
    setColour(juce::TextEditor::textColourId,            PixelPalette::textPrimary);
    setColour(juce::TextEditor::outlineColourId,         PixelPalette::bevelLight);
    setColour(juce::TextEditor::focusedOutlineColourId,  LanternUI::hover);
}

void PixelHeroLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                            int x, int y, int width, int height,
                                            float sliderPosProportional,
                                            float rotaryStartAngle,
                                            float rotaryEndAngle,
                                            juce::Slider& slider)
{
    juce::ignoreUnused(rotaryStartAngle, rotaryEndAngle);
    const bool active = slider.isMouseOverOrDragging();
    const auto tone   = active ? LanternUI::hover : LanternUI::mint;
    LanternUI::dial(g, juce::Rectangle<int>(x, y, width, height).toFloat(), sliderPosProportional,
                    tone.withMultipliedAlpha(slider.isEnabled() ? 1.0f : 0.36f), active);
}

void PixelHeroLookAndFeel::drawLinearSlider(juce::Graphics& g,
                                            int x, int y, int width, int height,
                                            float sliderPos,
                                            float /*minSliderPos*/,
                                            float /*maxSliderPos*/,
                                            juce::Slider::SliderStyle style,
                                            juce::Slider& slider)
{
    const bool vertical = style == juce::Slider::LinearVertical;
    const auto b = juce::Rectangle<int>(x,y,width,height).toFloat();
    const float cx = vertical ? b.getCentreX() : sliderPos;
    const float cy = vertical ? sliderPos : b.getCentreY();
    auto track = b.withSizeKeepingCentre(vertical ? 4.0f : b.getWidth(), vertical ? b.getHeight() : 4.0f);
    g.setColour(juce::Colour(0xFF28303C));
    g.fillRoundedRectangle(track, 2);
    g.setColour(LanternUI::mint.withAlpha(slider.isEnabled() ? 0.88f : 0.35f));
    g.fillRoundedRectangle(vertical ? track.withTop(cy) : track.withRight(cx), 2);
    g.setColour(PixelPalette::textPrimary);
    g.fillEllipse(cx-5,cy-5,10,10);
}

void PixelHeroLookAndFeel::drawToggleButton(juce::Graphics& g,
                                            juce::ToggleButton& button,
                                            bool shouldDrawButtonAsHighlighted,
                                            bool /*shouldDrawButtonAsDown*/)
{
    const bool on = button.getToggleState();
    if (button.getButtonText().isEmpty())
    {
        auto box = button.getLocalBounds().withSizeKeepingCentre(16,16).toFloat();
        g.setColour(on ? LanternUI::mint : PixelPalette::panelWell);
        g.fillRoundedRectangle(box, 4);
        g.setColour(shouldDrawButtonAsHighlighted || on ? LanternUI::hover : LanternUI::muted);
        g.drawRoundedRectangle(box, 4, 1);
        if (on)
        {
            g.setColour(CorpsThemeManager::contrastingInkFor(LanternUI::mint));
            const float x = box.getX(), y = box.getCentreY();
            g.drawLine(x+3,y,x+7,y+4,2);
            g.drawLine(x+7,y+4,x+13,y-4,2);
        }
        return;
    }
    auto r = button.getLocalBounds().reduced(1);
    g.setColour(on ? LanternUI::deepTint : juce::Colour(0xFF1E242D));
    g.fillRoundedRectangle(r.toFloat(), 5);
    g.setColour(shouldDrawButtonAsHighlighted ? LanternUI::hover : (on ? LanternUI::mint.withAlpha(0.75f) : LanternUI::line));
    g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 5, 1);
    g.setColour(on ? LanternUI::hover : LanternUI::muted);
    g.fillEllipse(float(r.getX()+5), float(r.getCentreY()-3), 6, 6);
    g.setColour(on ? PixelPalette::textPrimary : PixelPalette::textSecondary);
    g.setFont(assets.makeFont(12.3f, true));
    const auto caption = !on && button.getButtonText() == "ON" ? juce::String("OFF") : button.getButtonText();
    g.drawFittedText(caption, r.withTrimmedLeft(12).withTrimmedRight(2), juce::Justification::centred, 1, 0.55f);
}

void PixelHeroLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                                juce::Button& button,
                                                const juce::Colour& backgroundColour,
                                                bool shouldDrawButtonAsHighlighted,
                                                bool shouldDrawButtonAsDown)
{
    const auto r = button.getLocalBounds().toFloat().reduced(0.65f);
    const bool isDanger = (backgroundColour.getRed() > backgroundColour.getGreen() + 45)
                       && (backgroundColour.getPerceivedBrightness() < 0.35f);
    const bool on = button.getToggleState() || backgroundColour.getPerceivedBrightness() > 0.48f;
    juce::Colour base = on ? LanternUI::mint
                           : (isDanger ? juce::Colour(0xFF3D1818)
                                       : juce::Colour(0xFF1E242D).interpolatedWith(LanternUI::deepTint, 0.22f));
    g.setColour(shouldDrawButtonAsDown ? base.darker(0.15f)
                                       : (shouldDrawButtonAsHighlighted ? (on ? LanternUI::hover : base.brighter(0.14f)) : base));
    g.fillRoundedRectangle(r, 6);
    g.setColour(shouldDrawButtonAsHighlighted || button.hasKeyboardFocus(true)
                    ? LanternUI::hover
                    : (on ? LanternUI::mint : LanternUI::line));
    g.drawRoundedRectangle(r, 6, 1);
}

void PixelHeroLookAndFeel::drawButtonText(juce::Graphics& g,
                                          juce::TextButton& button,
                                          bool shouldDrawButtonAsHighlighted,
                                          bool shouldDrawButtonAsDown)
{
    const auto bg = button.findColour(button.getToggleState() ? juce::TextButton::buttonOnColourId
                                                              : juce::TextButton::buttonColourId);
    const bool active = button.getToggleState() || bg.getPerceivedBrightness() > 0.48f;
    juce::Colour colour;
    if (active)
    {
        const auto fillCol = shouldDrawButtonAsHighlighted ? LanternUI::hover : LanternUI::mint;
        colour = CorpsThemeManager::contrastingInkFor(fillCol);
    }
    else
    {
        const auto fg = button.findColour(juce::TextButton::textColourOffId);
        const bool isDanger = (bg.getRed() > bg.getGreen() + 45) && (bg.getPerceivedBrightness() < 0.35f);
        colour = isDanger ? juce::Colour(0xFFFCA5A5)
                          : (fg == PixelPalette::textSecondary || fg == PixelPalette::textMuted
                                 ? PixelPalette::textSecondary
                                 : PixelPalette::textPrimary);
    }
    g.setColour(colour.withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.4f));
    g.setFont(getTextButtonFont(button, button.getHeight()));
    g.drawFittedText(button.getButtonText(),
                     button.getLocalBounds().reduced(4, 0).translated(0, shouldDrawButtonAsDown ? 1 : 0),
                     juce::Justification::centred, 1, 0.64f);
}

void PixelHeroLookAndFeel::drawComboBox(juce::Graphics& g,
                                        int width, int height,
                                        bool isButtonDown,
                                        int buttonX, int buttonY, int buttonW, int buttonH,
                                        juce::ComboBox& box)
{
    juce::ignoreUnused(buttonX,buttonY,buttonW,buttonH);
    auto r = juce::Rectangle<float>(0,0,float(width),float(height)).reduced(0.6f);
    g.setColour(PixelPalette::panelWell); g.fillRoundedRectangle(r,6);
    g.setColour(box.isMouseOver() || isButtonDown ? LanternUI::mint : LanternUI::line);
    g.drawRoundedRectangle(r,6,1);
    const float x=float(width)-(width < 90 ? 8 : 13), y=float(height)*0.5f;
    g.setColour(LanternUI::mint);
    g.drawLine(x-4,y-2,x,y+2,1.5f); g.drawLine(x,y+2,x+4,y-2,1.5f);
}

void PixelHeroLookAndFeel::drawDocumentWindowTitleBar(juce::DocumentWindow& window, juce::Graphics& g,
    int w, int h, int x, int available, const juce::Image*, bool)
{
    g.fillAll(PixelPalette::bgHudBar);
    g.setColour(LanternUI::line);
    g.fillRect(0, h - 1, w, 1);
    auto r = juce::Rectangle<int>(x, 0, available, h).reduced(7, 0);
    auto iconBox = r.removeFromLeft(24).withSizeKeepingCentre(20, 20);
    const auto& corpsIcon = CorpsThemeManager::instance().getActiveHeaderIcon36();
    if (corpsIcon.isValid())
    {
        juce::Graphics::ScopedSaveState ss(g);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImageWithin(corpsIcon, iconBox.getX(), iconBox.getY(), iconBox.getWidth(), iconBox.getHeight(),
                          juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize, false);
    }
    else
    {
        LanternUI::mark(g, iconBox.toFloat());
    }
    g.setColour(PixelPalette::textPrimary);
    g.setFont(assets.makeFont(14.f, true));
    g.drawText(window.getName(), r.withTrimmedLeft(6), juce::Justification::centredLeft, true);
}

void PixelHeroLookAndFeel::getIdealPopupMenuItemSize(const juce::String& text, bool separator,
                                                      int height, int& width, int& row)
{
    juce::LookAndFeel_V4::getIdealPopupMenuItemSize(text, separator, height, width, row);
    width += 18;
    row = separator ? 9 : std::max(28, row);
}

void PixelHeroLookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int width, int height)
{
    g.fillAll(PixelPalette::panelBodyOff);
    g.setColour(LanternUI::line);
    g.drawRect(0, 0, width, height);
}

void PixelHeroLookAndFeel::drawPopupMenuItem(juce::Graphics& g,
                                             const juce::Rectangle<int>& area,
                                             bool isSeparator, bool isActive, bool isHighlighted,
                                             bool isTicked, bool hasSubMenu,
                                             const juce::String& text,
                                             const juce::String& shortcut,
                                             const juce::Drawable* /*icon*/,
                                             const juce::Colour* textColourToUse)
{
    auto r = area.reduced(4, 1);
    if (isSeparator)
    {
        g.setColour(LanternUI::line);
        g.drawHorizontalLine(area.getCentreY(), float(r.getX()+6), float(r.getRight()-6));
        return;
    }
    const bool hover = isHighlighted && isActive;
    if (hover || isTicked)
    {
        g.setColour(LanternUI::mint.withAlpha(hover ? 0.18f : 0.08f));
        g.fillRoundedRectangle(r.toFloat(), 5.f);
    }
    const auto colour = hover || isTicked ? LanternUI::mint
                       : textColourToUse ? *textColourToUse : PixelPalette::textPrimary;
    g.setColour(colour.withMultipliedAlpha(isActive ? 1.f : 0.45f));
    const float y = float(r.getCentreY());
    const float x = float(r.removeFromLeft(23).getX()) + 6;
    if (isTicked)
    {
        g.drawLine(x,y,x+4,y+4,1.8f);
        g.drawLine(x+4,y+4,x+11,y-4,1.8f);
    }
    if (hasSubMenu)
    {
        const float a = float(r.removeFromRight(18).getCentreX());
        g.drawLine(a-2,y-4,a+2,y,1.5f);
        g.drawLine(a+2,y,a-2,y+4,1.5f);
    }
    if (shortcut.isNotEmpty())
    {
        g.setFont(assets.makeFont(12.f, false));
        g.drawText(shortcut, r.removeFromRight(std::min(110, r.getWidth()/3)).reduced(5,0),
                   juce::Justification::centredRight);
    }
    g.setFont(getPopupMenuFont());
    g.drawText(text, r.withTrimmedRight(6), juce::Justification::centredLeft, true);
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

        if (auto* combo = dynamic_cast<juce::ComboBox*>(label.getParentComponent()))
        {
            const int width = combo->getWidth();
            auto area = label.getLocalBounds();
            g.setFont(assets.makeFont(width < 95 ? 11.8f : 13.0f,true));
            g.setColour(txtCol.withMultipliedAlpha(alpha));
            g.drawFittedText(label.getText(),area,juce::Justification::centredLeft,1,0.63f);
            return;
        }
        const auto textArea = getLabelBorderSize(label).subtractedFrom(b);
        const int maxLines = std::max(1, static_cast<int>(static_cast<float>(textArea.getHeight()) / std::max(12.0f, font.getHeight())));
        const float minScale = std::min(label.getMinimumHorizontalScale(), 0.72f);


        g.setColour(txtCol.withMultipliedAlpha(alpha));
        g.drawFittedText(label.getText(), textArea, label.getJustificationType(), maxLines, minScale);
    }
}

juce::Font PixelHeroLookAndFeel::getComboBoxFont(juce::ComboBox& box)
{
    const float base = (box.getHeight() >= 28) ? 14.5f : 13.0f;
    return assets.makeFont(base, true);
}

juce::Font PixelHeroLookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight)
{
    const float target = std::clamp(static_cast<float>(buttonHeight) * 0.51f, 12.5f, 14.5f);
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
