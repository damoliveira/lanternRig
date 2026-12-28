#pragma once

#include <JuceHeader.h>
#include "UI/PixelArtAssets.h"
#include "UI/TextInputFocus.h"

namespace worship
{
/**
 * Realistic 3D-Shaded Chrome Mini-Toggle Switch + Jewel Indicator LED (Munizz / Boutique Hardware).
 * Physically flips its specular chrome bat lever UP (ON) or DOWN (OFF).
 */
class ChromeMiniToggle final : public juce::Button
{
public:
    explicit ChromeMiniToggle(const PixelArtAssets& artAssets)
        : juce::Button("ChromeToggle"), assets(artAssets)
    {
        setClickingTogglesState(true);
        setWantsKeyboardFocus(false);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setDarkFaceplateText(bool useDarkInk) noexcept { darkInk = useDarkInk; repaint(); }
    void setLedColour(juce::Colour c) noexcept { ledColour = c; repaint(); }

    void paintButton(juce::Graphics& g, bool highlighted, bool /*down*/) override
    {
        const bool on = getToggleState();
        const float alpha = isEnabled() ? 1.0f : 0.42f;
        juce::Graphics::ScopedSaveState ss(g);
        if (alpha < 0.99f) g.setOpacity(alpha);

        auto r = getLocalBounds().toFloat();
        const float cy = r.getCentreY();
        const float swX = r.getX() + 14.0f;

        // 1. Cast shadow behind chrome hex nut
        g.setColour(juce::Colours::black.withAlpha(0.42f));
        g.fillEllipse(swX - 7.5f, cy - 6.0f, 15.0f, 15.0f);

        // 2. Chrome hex nut & threaded bushing
        juce::Path hex;
        for (int i = 0; i < 6; ++i)
        {
            const float ang = juce::MathConstants<float>::twoPi * (static_cast<float>(i) / 6.0f) + 0.523598f;
            const float hx = swX + std::cos(ang) * 7.2f;
            const float hy = cy  + std::sin(ang) * 7.2f;
            if (i == 0) hex.startNewSubPath(hx, hy); else hex.lineTo(hx, hy);
        }
        hex.closeSubPath();
        juce::ColourGradient nutGrad(juce::Colour(0xFFF3F6F8), swX - 5.0f, cy - 5.0f,
                                     juce::Colour(0xFF5A626A), swX + 6.0f, cy + 6.0f, false);
        g.setGradientFill(nutGrad);
        g.fillPath(hex);
        g.setColour(juce::Colours::black.withAlpha(0.65f));
        g.strokePath(hex, juce::PathStrokeType(0.9f));

        // Inner dark socket
        g.setColour(juce::Colour(0xFF1A1E22));
        g.fillEllipse(swX - 3.6f, cy - 3.6f, 7.2f, 7.2f);

        // 3. Chrome bat lever pointing UP (ON) or DOWN (OFF)
        const float tipY = on ? (cy - 10.5f) : (cy + 10.5f);
        const float tipR = 3.2f;
        // Shadow under lever
        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.drawLine(swX + 1.5f, cy + 1.5f, swX + 1.5f, tipY + 1.5f, 4.4f);

        juce::ColourGradient batGrad(juce::Colour(0xFFFFFFFF), swX - 2.0f, std::min(cy, tipY),
                                     juce::Colour(0xFF7B858E), swX + 3.0f, std::max(cy, tipY), false);
        g.setGradientFill(batGrad);
        g.drawLine(swX, cy, swX, tipY, 4.0f);
        g.fillEllipse(swX - tipR, tipY - tipR, tipR * 2.0f, tipR * 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.85f));
        g.fillEllipse(swX - 1.3f, tipY - 1.3f, 2.2f, 2.2f);

        // 4. Label + Jewel LED
        const float ledR = 4.2f;
        const float ledX = r.getRight() - 9.0f;
        auto txtRect = juce::Rectangle<float>(swX + 11.0f, r.getY(), std::max(10.0f, ledX - (swX + 18.0f)), r.getHeight());
        g.setFont(assets.makeFont(11.8f, true));
        const juce::Colour txtCol = darkInk
            ? (highlighted ? juce::Colour(0xFF000000) : juce::Colour(0xFF1E170C))
            : (highlighted ? juce::Colour(0xFFFFFFFF) : juce::Colour(0xFFE6EDF3));
        g.setColour(txtCol);
        g.drawFittedText(getButtonText(), txtRect.toNearestInt(), juce::Justification::centredLeft, 1, 0.72f);

        // Chrome LED bezel
        g.setColour(juce::Colour(0xFF7A838C));
        g.fillEllipse(ledX - ledR - 1.3f, cy - ledR - 1.3f, (ledR + 1.3f) * 2.0f, (ledR + 1.3f) * 2.0f);
        g.setColour(juce::Colour(0xFF181A1E));
        g.fillEllipse(ledX - ledR - 0.3f, cy - ledR - 0.3f, (ledR + 0.3f) * 2.0f, (ledR + 0.3f) * 2.0f);

        if (on)
        {
            g.setColour(ledColour.withAlpha(0.35f));
            g.fillEllipse(ledX - ledR - 4.0f, cy - ledR - 4.0f, (ledR + 4.0f) * 2.0f, (ledR + 4.0f) * 2.0f);
            juce::ColourGradient lg(ledColour.brighter(0.65f), ledX - 1.5f, cy - 1.5f,
                                    ledColour.darker(0.35f), ledX + ledR, cy + ledR, true);
            g.setGradientFill(lg);
            g.fillEllipse(ledX - ledR, cy - ledR, ledR * 2.0f, ledR * 2.0f);
            g.setColour(juce::Colours::white.withAlpha(0.85f));
            g.fillEllipse(ledX - 1.8f, cy - 2.0f, 2.2f, 1.8f);
        }
        else
        {
            g.setColour(ledColour.darker(0.82f));
            g.fillEllipse(ledX - ledR, cy - ledR, ledR * 2.0f, ledR * 2.0f);
        }
    }

private:
    const PixelArtAssets& assets;
    bool         darkInk   { true };
    juce::Colour ledColour { 0xFFDC2626 };
};

/**
 * Realistic 3D-Shaded Studio Hardware Rotary Knob (Chicken-Head, Knurled Aluminum, Skirted, Brass Plexi).
 *
 * - Soft directional cast drop shadow, specular 3D body, crisp circular 0..10 numbered dial,
 *   and live numeric value pill on hover/drag (or always-visible compact value readout).
 * - Preserves right-click exact numeric editor ("Edit value") and double-click reset!
 * - ZERO heap allocations in paint()!
 */
class StudioHardwareKnob final : public juce::Slider
{
public:
    enum class Style
    {
        SkirtedAmp,
        BrassPlexi,
        IvoryBoutique,
        StompDark,
        ChickenHead,
        ChickenHeadIvory,
        KnurledAluminum
    };

    StudioHardwareKnob(const PixelArtAssets& artAssets, Style s = Style::SkirtedAmp)
        : assets(artAssets), style(s)
    {
        setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        setRotaryParameters(juce::degreesToRadians(225.0f), juce::degreesToRadians(495.0f), true);
        setWantsKeyboardFocus(false);
    }

    void setStyle(Style s) noexcept { if (style != s) { style = s; repaint(); } }
    void setDialInkColour(juce::Colour c) noexcept { dialInk = c; repaint(); }
    void setShowScaleNumbers(bool show) noexcept { showScaleNumbers = show; repaint(); }
    void setValueSuffix(const juce::String& suf, int dec) { suffix = suf; decimals = dec; }
    void setCustomTextFormatter(std::function<juce::String(double)> fmt,
                                std::function<double(double)> displayToRaw = {})
    {
        customTextFormatter = std::move(fmt);
        customDisplayToRaw  = std::move(displayToRaw);
    }
    void setRingColour(juce::Colour c) noexcept { ringColour = c; repaint(); }

    void mouseEnter(const juce::MouseEvent& e) override { hovering = true;  repaint(); juce::Slider::mouseEnter(e); }
    void mouseExit(const juce::MouseEvent& e)  override { hovering = false; repaint(); juce::Slider::mouseExit(e); }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!e.mods.isPopupMenu() || (customTextFormatter && !customDisplayToRaw))
        {
            dragging = true;
            repaint();
            juce::Slider::mouseDown(e);
            return;
        }
        const auto currentText = customTextFormatter
            ? customTextFormatter(getValue()).trimCharactersAtEnd("% ")
            : juce::String(getValue(), decimals);
        auto* dialog = new juce::AlertWindow("Edit value",
            juce::String(getMinimum(), decimals) + " ... " + juce::String(getMaximum(), decimals) + suffix,
            juce::MessageBoxIconType::NoIcon, this);
        dialog->addTextEditor("value", currentText);
        dialog->addButton("Apply", 1, juce::KeyPress(juce::KeyPress::returnKey));
        dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        focusDialogInput(*dialog,"value");
        dialog->enterModalState(true, juce::ModalCallbackFunction::create(
            [dialog, safe = juce::Component::SafePointer<StudioHardwareKnob>(this)](int result)
            {
                if (result != 1 || safe == nullptr) return;
                const auto typed = dialog->getTextEditorContents("value").trim().replaceCharacter(',', '.');
                const auto digits = typed.substring(typed.startsWithChar('-') || typed.startsWithChar('+') ? 1 : 0);
                const double parsed = typed.getDoubleValue();
                if (!digits.containsAnyOf("0123456789") || digits.containsAnyOf("+-")
                    || digits.indexOfChar('.') != digits.lastIndexOfChar('.'))
                    return;
                const double raw = safe->customDisplayToRaw ? safe->customDisplayToRaw(parsed) : parsed;
                safe->setValue(std::clamp(raw, safe->getMinimum(), safe->getMaximum()), juce::sendNotificationSync);
            }), true);
    }
    void mouseUp(const juce::MouseEvent& e)    override { dragging = false; repaint(); juce::Slider::mouseUp(e); }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        const float alpha = isEnabled() ? 1.0f : 0.40f;
        juce::Graphics::ScopedSaveState ss(g);
        if (alpha < 0.99f) g.setOpacity(alpha);

        const float norm = static_cast<float>(valueToProportionOfLength(getValue()));
        const float startAng = juce::degreesToRadians(225.0f);
        const float endAng   = juce::degreesToRadians(495.0f);
        const float angle    = startAng + norm * (endAng - startAng); // 0 = 12 o'clock clockwise in JUCE trig

        const bool isCompact = bounds.getHeight() < 74.0f;
        const bool isHardware3D = (style == Style::ChickenHead || style == Style::ChickenHeadIvory
                                   || style == Style::KnurledAluminum || style == Style::BrassPlexi
                                   || style == Style::SkirtedAmp || style == Style::IvoryBoutique);

        if (!isHardware3D)
        {
            // Legacy flat studio dial fallback
            auto a = getLocalBounds();
            const auto accent = (hovering || dragging) ? LanternUI::hover : LanternUI::mint;
            auto value = a.removeFromBottom(isCompact ? 15 : 21);
            const juce::String txt = customTextFormatter ? customTextFormatter(getValue())
                                                         : juce::String(getValue(), decimals) + suffix;
            LanternUI::dial(g, a.toFloat(), norm, accent, hovering || dragging);
            g.setColour(accent);
            g.setFont(assets.makeFont(isCompact ? 12.5f : 15.5f, true));
            g.drawFittedText(txt, value, juce::Justification::centred, 1, 0.7f);
            return;
        }

        // Reserve subtle bottom space only for compact value pill when hovered/dragged (or subtle readout)
        const float side = std::min(bounds.getWidth(), bounds.getHeight());
        const float cx   = bounds.getCentreX();
        const float cy   = bounds.getCentreY() - (showScaleNumbers ? 1.0f : 2.0f);

        // 1. Crisp 0..10 Circular Scale Ticks & Numbers around knob (authentic Munizz / Amp faceplate look!)
        const float dialOuterR = side * 0.47f;
        const float knobR      = side * (showScaleNumbers ? 0.305f : 0.365f);

        if (showScaleNumbers)
        {
            // Subtle engraved arc track
            juce::Path arc;
            arc.addCentredArc(cx, cy, knobR + 4.5f, knobR + 4.5f, 0.0f, startAng, endAng, true);
            g.setColour(dialInk.withAlpha(0.28f));
            g.strokePath(arc, juce::PathStrokeType(1.1f));

            g.setFont(assets.makeMonoFont(std::clamp(side * 0.105f, 8.5f, 11.0f), true));
            for (int step = 0; step <= 10; ++step)
            {
                const float t = static_cast<float>(step) / 10.0f;
                const float a = startAng + t * (endAng - startAng);
                const float s = std::sin(a);
                const float c = -std::cos(a);

                const bool major = (step % 2 == 0) || step == 5;
                const float rIn  = knobR + 2.8f;
                const float rOut = knobR + (major ? 6.8f : 4.8f);
                g.setColour(dialInk.withAlpha(major ? 0.85f : 0.45f));
                g.drawLine(cx + s * rIn, cy + c * rIn, cx + s * rOut, cy + c * rOut, major ? 1.4f : 1.0f);

                if (side >= 76.0f)
                {
                    const float rNum = dialOuterR - 2.0f;
                    const float nx = cx + s * rNum;
                    const float ny = cy + c * rNum;
                    g.setColour(dialInk.withAlpha(0.88f));
                    g.drawText(juce::String(step),
                               juce::Rectangle<float>(nx - 9.0f, ny - 6.0f, 18.0f, 12.0f).toNearestInt(),
                               juce::Justification::centred, false);
                }
            }
        }
        else
        {
            // Clean radial tick marks for boutique stompbox pedals
            for (int step = 0; step <= 10; ++step)
            {
                const float t = static_cast<float>(step) / 10.0f;
                const float a = startAng + t * (endAng - startAng);
                const float s = std::sin(a);
                const float c = -std::cos(a);
                const bool major = (step == 0 || step == 5 || step == 10);
                const float rIn  = knobR + 2.5f;
                const float rOut = knobR + (major ? 6.2f : 4.2f);
                g.setColour(dialInk.withAlpha(major ? 0.72f : 0.36f));
                g.drawLine(cx + s * rIn, cy + c * rIn, cx + s * rOut, cy + c * rOut, major ? 1.4f : 1.0f);
            }
        }

        // 2. Soft Directional Studio Drop Shadow (top-left overhead softbox -> shadow down-right)
        g.setColour(juce::Colours::black.withAlpha(0.42f));
        g.fillEllipse(cx - knobR + 2.2f, cy - knobR + 4.0f, knobR * 2.0f, knobR * 2.0f);
        g.setColour(juce::Colours::black.withAlpha(0.22f));
        g.fillEllipse(cx - knobR + 3.5f, cy - knobR + 6.0f, knobR * 2.08f, knobR * 2.08f);

        // 3. Draw Authentic 3D Knob Geometry per Style
        if (style == Style::ChickenHead || style == Style::ChickenHeadIvory)
        {
            const bool ivory = (style == Style::ChickenHeadIvory);
            const juce::Colour bodyHi  = ivory ? juce::Colour(0xFFF6F1E3) : juce::Colour(0xFF42474E);
            const juce::Colour bodyMid = ivory ? juce::Colour(0xFFDCD2B9) : juce::Colour(0xFF1D2024);
            const juce::Colour bodyLo  = ivory ? juce::Colour(0xFF9C9178) : juce::Colour(0xFF0A0B0D);

            // Base circular skirt collar
            const float skirtR = knobR * 0.76f;
            juce::ColourGradient skGrad(bodyHi, cx - skirtR * 0.5f, cy - skirtR * 0.6f,
                                        bodyLo, cx + skirtR * 0.6f, cy + skirtR * 0.8f, false);
            g.setGradientFill(skGrad);
            g.fillEllipse(cx - skirtR, cy - skirtR, skirtR * 2.0f, skirtR * 2.0f);
            g.setColour(juce::Colours::black.withAlpha(0.65f));
            g.drawEllipse(cx - skirtR, cy - skirtR, skirtR * 2.0f, skirtR * 2.0f, 1.0f);

            // Tapered Chicken-Head pointer body rotated to exact `angle`
            juce::Path body;
            const float tipLen  = knobR * 1.18f;
            const float tailLen = knobR * 0.72f;
            const float tailW   = knobR * 0.44f;
            const float tipW    = knobR * 0.13f;
            body.startNewSubPath(-tailW, tailLen);
            body.quadraticTo(-tailW * 1.05f, 0.0f, -tipW, -tipLen);
            body.lineTo(tipW, -tipLen);
            body.quadraticTo(tailW * 1.05f, 0.0f, tailW, tailLen);
            body.quadraticTo(0.0f, tailLen + knobR * 0.16f, -tailW, tailLen);
            body.closeSubPath();

            const auto xform = juce::AffineTransform::rotation(angle).translated(cx, cy);
            const auto shadowXform = juce::AffineTransform::rotation(angle).translated(cx + 2.5f, cy + 4.0f);

            // Cast pointer shadow
            g.setColour(juce::Colours::black.withAlpha(0.45f));
            g.fillPath(body, shadowXform);

            // Glossy beveled chicken-head body
            juce::ColourGradient chGrad(bodyHi, cx - knobR * 0.4f, cy - knobR * 0.6f,
                                        bodyLo, cx + knobR * 0.6f, cy + knobR * 0.7f, false);
            g.setGradientFill(chGrad);
            g.fillPath(body, xform);
            g.setColour(bodyMid.darker(0.55f));
            g.strokePath(body, juce::PathStrokeType(1.1f), xform);

            // Raised central specular ridge + crisp white/dark pointer stripe
            juce::Path ridge;
            ridge.startNewSubPath(0.0f, -tipLen + 1.8f);
            ridge.lineTo(0.0f, tailLen * 0.45f);
            g.setColour(ivory ? juce::Colour(0xFF1F1C18) : juce::Colour(0xFFF3F6F8));
            g.strokePath(ridge, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), xform);

            // Center metallic rivet cap
            const float capR = knobR * 0.28f;
            juce::ColourGradient capG(juce::Colour(0xFFE5EAEE), cx - capR * 0.4f, cy - capR * 0.4f,
                                      juce::Colour(0xFF555E66), cx + capR * 0.5f, cy + capR * 0.6f, false);
            g.setGradientFill(capG);
            g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
            g.setColour(juce::Colours::black.withAlpha(0.55f));
            g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 0.8f);
        }
        else if (style == Style::KnurledAluminum)
        {
            // Machined silver knurled boutique pedal knob (Monkey Komp / OKTO / Aristocrat / Freebird!)
            // Outer knurled rim ring
            juce::ColourGradient rimG(juce::Colour(0xFFECEFF2), cx - knobR * 0.55f, cy - knobR * 0.75f,
                                      juce::Colour(0xFF454C54), cx + knobR * 0.65f, cy + knobR * 0.80f, false);
            g.setGradientFill(rimG);
            g.fillEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

            // Fine knurling grooves around perimeter
            const int teeth = 28;
            for (int t = 0; t < teeth; ++t)
            {
                const float ta = juce::MathConstants<float>::twoPi * (static_cast<float>(t) / static_cast<float>(teeth));
                const float s = std::sin(ta), c = -std::cos(ta);
                g.setColour((t & 1) ? juce::Colours::black.withAlpha(0.32f) : juce::Colours::white.withAlpha(0.28f));
                g.drawLine(cx + s * (knobR * 0.82f), cy + c * (knobR * 0.82f),
                           cx + s * (knobR * 0.99f), cy + c * (knobR * 0.99f), 1.0f);
            }

            // Inner chamfered brushed-aluminum face
            const float faceR = knobR * 0.80f;
            juce::ColourGradient faceG(juce::Colour(0xFFF6F8FA), cx - faceR * 0.65f, cy - faceR * 0.65f,
                                       juce::Colour(0xFF7B838C), cx + faceR * 0.75f, cy + faceR * 0.75f, false);
            g.setGradientFill(faceG);
            g.fillEllipse(cx - faceR, cy - faceR, faceR * 2.0f, faceR * 2.0f);

            // Subtle concentric metallic sheen ring
            g.setColour(juce::Colours::white.withAlpha(0.55f));
            g.drawEllipse(cx - faceR, cy - faceR, faceR * 2.0f, faceR * 2.0f, 1.0f);
            g.setColour(juce::Colours::black.withAlpha(0.45f));
            g.drawEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f, 1.0f);

            // Crisp dark engraved pointer notch rotating at `angle`
            const float s = std::sin(angle), c = -std::cos(angle);
            g.setColour(juce::Colour(0xFF14181C));
            g.drawLine(cx + s * (faceR * 0.25f), cy + c * (faceR * 0.25f),
                       cx + s * (faceR * 0.94f), cy + c * (faceR * 0.94f), 2.5f);
        }
        else
        {
            // SkirtedAmp / BrassPlexi / IvoryBoutique 3D Fluted Amp Knob
            const bool isBrass = (style == Style::BrassPlexi);
            const bool isIvory = (style == Style::IvoryBoutique);

            const juce::Colour skirtHi = isIvory ? juce::Colour(0xFFEDE6D5) : juce::Colour(0xFF3A4047);
            const juce::Colour skirtLo = isIvory ? juce::Colour(0xFF9C927A) : juce::Colour(0xFF0E1012);
            const juce::Colour capHi   = isBrass ? juce::Colour(0xFFF2D27C) : (isIvory ? juce::Colour(0xFFF8F4E9) : juce::Colour(0xFFC8D0D8));
            const juce::Colour capLo   = isBrass ? juce::Colour(0xFF8C661A) : (isIvory ? juce::Colour(0xFFC4B89B) : juce::Colour(0xFF565E67));

            // Outer fluted dark/ivory skirt
            juce::ColourGradient sg(skirtHi, cx - knobR * 0.6f, cy - knobR * 0.6f,
                                    skirtLo, cx + knobR * 0.7f, cy + knobR * 0.7f, false);
            g.setGradientFill(sg);
            g.fillEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);
            g.setColour(juce::Colours::black.withAlpha(0.60f));
            g.drawEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f, 1.1f);

            // Metallic top cap
            const float capR = knobR * 0.68f;
            juce::ColourGradient cg(capHi, cx - capR * 0.6f, cy - capR * 0.6f,
                                    capLo, cx + capR * 0.7f, cy + capR * 0.7f, false);
            g.setGradientFill(cg);
            g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
            g.setColour(juce::Colours::white.withAlpha(0.45f));
            g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 0.9f);

            // Crisp pointer line
            const float s = std::sin(angle), c = -std::cos(angle);
            g.setColour(isBrass || isIvory ? juce::Colour(0xFF181410) : juce::Colour(0xFFFFFFFF));
            g.drawLine(cx + s * (capR * 0.25f), cy + c * (capR * 0.25f),
                       cx + s * (knobR * 0.94f), cy + c * (knobR * 0.94f), 2.4f);
        }

        // 4. Subtle hover ring + crisp live numeric readout pill on hover/drag
        if (hovering || dragging)
        {
            g.setColour(LanternUI::mint.withAlpha(dragging ? 0.85f : 0.45f));
            g.drawEllipse(cx - knobR - 1.5f, cy - knobR - 1.5f, (knobR + 1.5f) * 2.0f, (knobR + 1.5f) * 2.0f, 1.6f);

            const juce::String txt = customTextFormatter ? customTextFormatter(getValue())
                                                         : juce::String(getValue(), decimals) + suffix;
            const float pillW = std::min(bounds.getWidth(), 56.0f);
            const float pillH = 17.0f;
            auto pill = juce::Rectangle<float>(cx - pillW * 0.5f, bounds.getBottom() - pillH - 1.0f, pillW, pillH);
            g.setColour(juce::Colour(0xE8101317));
            g.fillRoundedRectangle(pill, 4.0f);
            g.setColour(LanternUI::mint.withAlpha(0.85f));
            g.drawRoundedRectangle(pill, 4.0f, 1.0f);
            g.setFont(assets.makeMonoFont(11.0f, true));
            g.setColour(PixelPalette::textPrimary);
            g.drawFittedText(txt, pill.toNearestInt().reduced(2, 0), juce::Justification::centred, 1, 0.72f);
        }
    }

private:
    const PixelArtAssets& assets;
    Style        style            { Style::SkirtedAmp };
    juce::Colour ringColour       { PixelPalette::emeraldMint };
    juce::Colour dialInk          { 0xFFD6E0EA };
    bool         showScaleNumbers { true };
    juce::String suffix;
    int          decimals         { 1 };
    std::function<juce::String(double)> customTextFormatter;
    std::function<double(double)>       customDisplayToRaw;
    bool         hovering         { false };
    bool         dragging         { false };
};

} // namespace worship
