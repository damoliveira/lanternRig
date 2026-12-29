#pragma once

#include <JuceHeader.h>
#include "UI/TextInputFocus.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include "Audio/AudioEngine.h"
#include "Audio/AssetLibraryManager.h"
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"
#include "UI/NamSetup.h"

namespace worship
{

/**
 * Shared Hardware Asset Locator (Assets/Hardware/) — strictly Message-Thread UI only.
 */
namespace HardwareAssets
{
inline juce::File locateHardwareDir()
{
    auto dir = AssetLibrary::getRootDirectory().getChildFile("Assets").getChildFile("Hardware");
    if (dir.isDirectory())
        return dir;

    auto probe = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    for (int depth = 0; depth < 4; ++depth)
    {
        auto candidate = probe.getChildFile("Assets").getChildFile("Hardware");
        if (candidate.isDirectory())
            return candidate;
        probe = probe.getParentDirectory();
    }
    return dir;
}

inline const juce::Image& getCachedImage(const juce::String& fileName)
{
    static std::map<juce::String, juce::Image> cache;
    auto it = cache.find(fileName);
    if (it != cache.end())
        return it->second;

    juce::Image loaded;
    const auto f = locateHardwareDir().getChildFile(fileName);
    if (f.existsAsFile())
        loaded = juce::ImageFileFormat::loadFrom(f);
    auto [ins, _] = cache.emplace(fileName, std::move(loaded));
    return ins->second;
}
} // namespace HardwareAssets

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
class StudioHardwareKnob final : public juce::Slider, private juce::Timer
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
    std::function<void(RigParamId)> onOpenAssign;

    static RigParamId assignFor(RigState& s, std::atomic<float>& value)
    {
        if (&value == &s.compSustain) return RigParamId::CompSustain;
        if (&value == &s.pogDry) return RigParamId::PogDry;
        if (&value == &s.pogSub2Oct) return RigParamId::PogSub2Oct;
        if (&value == &s.pogSubOct) return RigParamId::PogSubOct;
        if (&value == &s.pogOctUp) return RigParamId::PogOctUp;
        if (&value == &s.pogOct2Up) return RigParamId::PogOct2Up;
        if (&value == &s.pogDetune) return RigParamId::PogDetune;
        if (&value == &s.pogAttackMs) return RigParamId::PogAttackMs;
        if (&value == &s.whammyPosition) return RigParamId::WhammyPosition;
        if (&value == &s.whammyMix) return RigParamId::WhammyMix;
        if (&value == &s.wahPosition) return RigParamId::WahPosition;
        if (&value == &s.bbGain) return RigParamId::BbGain;
        if (&value == &s.ts8Drive) return RigParamId::Ts8Drive;
        if (&value == &s.od1Ts8Drive) return RigParamId::Od1Ts8Drive;
        if (&value == &s.od2BbGain) return RigParamId::Od2Gain;
        if (&value == &s.ampGain) return RigParamId::AmpGain;
        if (&value == &s.ampBGain) return RigParamId::AmpBGain;
        if (&value == &s.modDepth) return RigParamId::ModDepth;
        if (&value == &s.modMix) return RigParamId::ModMix;
        if (&value == &s.delayFeedback) return RigParamId::DelayFeedback;
        if (&value == &s.delayMix) return RigParamId::DelayMix;
        if (&value == &s.reverbDecay) return RigParamId::ReverbDecay;
        if (&value == &s.reverbShimmer) return RigParamId::ReverbShimmer;
        if (&value == &s.reverbMix) return RigParamId::ReverbMix;
        return RigParamId::Count;
    }

    ~StudioHardwareKnob() override { stopLearn(); }

    void bindMidi(AudioEngine& engine, RigState& state, MidiTarget target,
                  std::atomic<float>& parameter, double scale = 100.0)
    {
        if (target != midiTarget) stopLearn();
        midi = &engine.getMidiController();
        midiState = &state;
        assigns = &engine.getAssignManager();
        assignParam = target == MidiTarget::None ? RigParamId::Count : assignFor(state, parameter);
        midiTarget = target;
        midiParameter = &parameter;
        midiScale = scale;
        if (target == MidiTarget::None) stopTimer();
        else startTimerHz(15);
        repaint();
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && midiTarget != MidiTarget::None)
        {
            const auto cc = midi->getCcForTarget(midiTarget);
            juce::PopupMenu menu;
            menu.addSectionHeader(MidiControllerManager::getTargetDisplayName(midiTarget));
            menu.addItem(1, "Editar valor", !customTextFormatter || bool(customDisplayToRaw));
            menu.addItem(2, learning ? "Cancelar MIDI Learn" : "MIDI Learn (global)",
                         learning || (midi->previewKnobCc() == -2 && !midi->isRawCcCaptureArmed()
                         && !midi->isGlobalLearnMode() && midi->getArmedTarget() == MidiTarget::None));
            if (assignParam != RigParamId::Count && onOpenAssign)
                menu.addItem(5, "ASSIGN (preset)", midi->previewKnobCc() == -2);
            if (cc >= 0) menu.addItem(3, "Desvincular CC " + juce::String(cc));
            if (isDoubleClickReturnEnabled()) menu.addItem(4, "Restaurar valor inicial");
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                [safe = juce::Component::SafePointer<StudioHardwareKnob>(this), target = midiTarget, cc](int choice)
                {
                    if (!safe || safe->midiTarget != target) return;
                    if (choice == 5 && safe->onOpenAssign) safe->onOpenAssign(safe->assignParam);
                    if (choice == 1) safe->editValue();
                    if (choice == 2)
                    {
                        if (safe->learning) safe->stopLearn();
                        else if (safe->midi->startKnobCapture())
                        {
                            safe->learning = true;
                            safe->deadline = juce::Time::getMillisecondCounterHiRes() + 15000;
                            safe->repaint();
                        }
                    }
                    if (choice == 3 && safe->midi->getCcForTarget(target) == cc)
                    {
                        safe->midi->clearTargetMapping(target);
                        safe->saveMidi();
                    }
                    if (choice == 4) safe->setValue(safe->getDoubleClickReturnValue(), juce::sendNotificationSync);
                });
            return;
        }
        if (!e.mods.isPopupMenu() || (customTextFormatter && !customDisplayToRaw))
        {
            dragging = true;
            repaint();
            juce::Slider::mouseDown(e);
            return;
        }
        editValue();
    }

    void editValue()
    {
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

    void paintOverChildren(juce::Graphics& g) override
    {
        if (midiTarget == MidiTarget::None || (!learning && linkedCc < 0 && !assigned)) return;
        auto area = getLocalBounds().removeFromTop(15);
        if (!learning) area = area.removeFromRight(assigned && linkedCc >= 0 ? 65 : 45);
        g.setColour(juce::Colour(0xff10191d));
        g.fillRoundedRectangle(area.toFloat(), 4.0f);
        g.setColour(learning ? juce::Colour(0xffffcb63) : juce::Colour(0xff70ebbe));
        g.setFont(11.0f);
        juce::String badge = assigned ? "ASG" : "";
        if (linkedCc >= 0) badge += (assigned ? " + CC " : "CC ") + juce::String(linkedCc);
        g.drawFittedText(learning ? juce::String("Mova o pedal") : badge,
                         area, juce::Justification::centred, 1);
    }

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
    MidiControllerManager* midi = nullptr;
    RigState* midiState = nullptr;
    MidiTarget midiTarget = MidiTarget::None;
    std::atomic<float>* midiParameter = nullptr;
    AssignManager* assigns = nullptr;
    RigParamId assignParam = RigParamId::Count;
    bool assigned = false;
    int linkedCc = -1;
    double midiScale = 1.0, deadline = 0;
    bool learning = false, confirming = false;

    void stopLearn()
    {
        if (learning) midi->cancelKnobCapture();
        learning = confirming = false;
        repaint();
    }

    void saveMidi()
    {
        midiState->whammyMidiCc.store(midi->getCcForTarget(MidiTarget::WhammyTreadle));
        midi->saveToDisk();
    }

    void timerCallback() override
    {
        if (!isShowing())
        {
            if (learning) stopLearn();
            return;
        }
        const int current = midi->getCcForTarget(midiTarget);
        if (current != linkedCc) { linkedCc = current; repaint(); }
        const auto& rules = assigns->getSlots();
        const bool active = std::any_of(rules.begin(), rules.end(), [this](const auto& r)
        {
            return r.enabled && r.target == assignParam;
        });
        if (active != assigned) { assigned = active; repaint(); }
        if ((current >= 0 || assigned) && !dragging && !isMouseButtonDown())
            setValue(midiParameter->load() * midiScale, juce::dontSendNotification);
        if (!learning || confirming) return;
        if (juce::Time::getMillisecondCounterHiRes() >= deadline) { stopLearn(); return; }
        const int cc = midi->previewKnobCc();
        if (cc == -2) { learning = false; repaint(); return; }
        if (cc < 0) return;
        confirming = true;
        const auto old = midi->getMappingForCc(cc);
        auto msg = "CC " + juce::String(cc) + " -> " + MidiControllerManager::getTargetDisplayName(midiTarget);
        if (current >= 0 && current != cc) msg += "\nDesvincular CC " + juce::String(current);
        for (auto t : {old.target, old.doubleTapTarget, old.longPressTarget})
            if (t != MidiTarget::None) msg += "\nSubstituir " + MidiControllerManager::getTargetDisplayName(t);
        juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::QuestionIcon, "MIDI Learn global",
            msg, "Vincular", "Cancelar", this, juce::ModalCallbackFunction::create(
                [safe = juce::Component::SafePointer<StudioHardwareKnob>(this), cc, target = midiTarget](int result)
                {
                    if (!safe || !safe->learning || safe->midiTarget != target) return;
                    if (result && safe->midi->previewKnobCc() == cc)
                    {
                        safe->midi->setMapping(cc, target);
                        safe->saveMidi();
                    }
                    safe->stopLearn();
                }));
    }
    bool         hovering         { false };
    bool         dragging         { false };
};

/**
 * Photorealistic Boutique Tube Amp Head Centerpiece (Munizz / Neural DSP Studio Style).
 *
 * - Composites the photorealistic tolex cabinet, leather carrying handle, woven basketweave
 *   grille cloth, cream piping, and brushed champagne-gold aluminum faceplate from
 *   Assets/Hardware/amp_head_boutique.png (with model-specific finishes for NAM, AC30,
 *   Fender, Marshall, and Fusion) into an offscreen cached juce::Image -> ZERO paint() allocs!
 * - Renders real rotating 3D Chicken-Head / Skirted / Brass Plexi knobs with 0..10 dials,
 *   real 3D Chrome Mini-Toggle switches + Jewel LEDs, and live pulsing Jewel pilot lamp.
 */
class RealisticAmpHeadView final : public juce::Component
{
public:
    std::function<void()> onStateEdited;
    std::function<void(const juce::String&, bool)> onAssetStatus;
    std::function<void()> onAssetChanged;

    std::function<void(RigParamId)> onOpenAssign;
    RealisticAmpHeadView(const PixelArtAssets& artAssets,
                         AudioEngine& engine,
                         RigState& state,
                         AmpSlotId initialSlot = AmpSlotId::AmpA)
        : assets(artAssets),
          audioEngine(engine),
          rigState(state),
          slotId(initialSlot),
          sw1Toggle(artAssets),
          sw2Toggle(artAssets)
    {
        for (int i = 0; i < 6; ++i)
        {
            knobLabels[static_cast<size_t>(i)] = std::make_unique<juce::Label>();
            auto& lbl = *knobLabels[static_cast<size_t>(i)];
            lbl.setFont(assets.makeFont(12.8f, true));
            lbl.setColour(juce::Label::textColourId, juce::Colour(0xFF1B150D));
            lbl.setJustificationType(juce::Justification::centred);
            addAndMakeVisible(lbl);

            knobs[static_cast<size_t>(i)] = std::make_unique<StudioHardwareKnob>(assets, StudioHardwareKnob::Style::ChickenHead);
            auto& k = *knobs[static_cast<size_t>(i)];
            k.onValueChange = [this, i] { handleKnobChanged(i); };
            addAndMakeVisible(k);
        }

        sw1Toggle.setButtonText("BRIGHT");
        sw1Toggle.onClick = [this] { handleSwitch1(); };
        addChildComponent(sw1Toggle);

        sw2Toggle.setButtonText("MID BOOST");
        sw2Toggle.onClick = [this] { handleSwitch2(); };
        addChildComponent(sw2Toggle);

        // NAM Model Picker Plaque controls (shown centered inside the upper woven grille in NAM mode)
        namPrevBtn.setButtonText("<");
        namPrevBtn.setWantsKeyboardFocus(false);
        namPrevBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF14181E));
        namPrevBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
        namPrevBtn.onClick = [this] { stepNamModel(-1); };
        addChildComponent(namPrevBtn);

        namNextBtn.setButtonText(">");
        namNextBtn.setWantsKeyboardFocus(false);
        namNextBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF14181E));
        namNextBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
        namNextBtn.onClick = [this] { stepNamModel(+1); };
        addChildComponent(namNextBtn);

        namBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF101317));
        namBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
        namBox.onChange = [this]
        {
            if (isSyncing) return;
            const int id = namBox.getSelectedId();
            if (id >= 1 && (id - 1) < namFiles.size())
            {
                getAmpSection().loadNamFileAsync(namFiles[id - 1]);
                notifyEdited();
                if (onAssetChanged) onAssetChanged();
            }
        };
        addChildComponent(namBox);

        namLoadBtn.setButtonText("LOAD .NAM");
        namLoadBtn.setWantsKeyboardFocus(false);
        namLoadBtn.setColour(juce::TextButton::buttonColourId, LanternUI::mint);
        namLoadBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textDarkInk);
        namLoadBtn.onClick = [this] { browseNamFile(); };
        addChildComponent(namLoadBtn);

        namSetup.setWantsKeyboardFocus(false);
        namSetup.setTooltip("Open NAM Setup (Reference mode, Raw/Normalized/Calibrated & interface dBu).");
        namSetup.onClick = [this]
        {
            NamSetup::show(*this, audioEngine, rigState, slotId == AmpSlotId::AmpB ? 1 : 0,
                           [this] { syncFromState(); notifyEdited(); });
        };
        addChildComponent(namSetup);

        refreshNamList();
        syncFromState();
    }

    void refreshAssetList() { refreshNamList(); }

    void setSlot(AmpSlotId newSlot)
    {
        if (slotId != newSlot)
        {
            slotId = newSlot;
            cachedModelForChassis = -1;
            syncFromState();
            resized();
            repaint();
        }
    }

    AmpSlotId getSlot() const noexcept { return slotId; }

    void syncFromState()
    {
        const juce::ScopedValueSetter<bool> syncGuard(isSyncing, true);
        const int modeInt = std::clamp(getModeAtomic().load(std::memory_order_relaxed), 0, 4);
        const auto mode   = static_cast<AmpMode>(modeInt);

        if (modeInt != lastSyncedMode)
        {
            lastSyncedMode = modeInt;
            cachedModelForChassis = -1;
        }

        // Authentic per-amp faceplate ink & 3D knob style
        const bool lightGoldFace = (mode == AmpMode::NAM || mode == AmpMode::Marshall || mode == AmpMode::Fusion);
        const auto knobStyle = (mode == AmpMode::AC30)     ? StudioHardwareKnob::Style::ChickenHeadIvory
                             : (mode == AmpMode::Fender)   ? StudioHardwareKnob::Style::SkirtedAmp
                             : (mode == AmpMode::Marshall) ? StudioHardwareKnob::Style::ChickenHead
                             : (mode == AmpMode::Fusion)   ? StudioHardwareKnob::Style::ChickenHead
                                                           : StudioHardwareKnob::Style::ChickenHead;
        const auto lblCol  = lightGoldFace ? juce::Colour(0xFF1A140B) : juce::Colour(0xFFECEFF3);
        const auto dialCol = lightGoldFace ? juce::Colour(0xFF21190E) : juce::Colour(0xFFD5DCE3);

        sw1Toggle.setDarkFaceplateText(lightGoldFace);
        sw2Toggle.setDarkFaceplateText(lightGoldFace);
        sw1Toggle.setLedColour(mode == AmpMode::NAM ? LanternUI::mint : juce::Colour(0xFFDC2626));
        sw2Toggle.setLedColour(mode == AmpMode::Fusion ? juce::Colour(0xFFF59E0B) : juce::Colour(0xFFDC2626));

        auto cfg = [&](int idx, const juce::String& name, double lo, double hi, double val, double def, const juce::String& suf, int dec)
        {
            knobLabels[static_cast<size_t>(idx)]->setVisible(true);
            knobLabels[static_cast<size_t>(idx)]->setText(name, juce::dontSendNotification);
            knobLabels[static_cast<size_t>(idx)]->setColour(juce::Label::textColourId, lblCol);
            auto& k = *knobs[static_cast<size_t>(idx)];
            k.setVisible(true);
            k.setStyle(knobStyle);
            k.setDialInkColour(dialCol);
            k.setShowScaleNumbers(true);
            k.setRange(lo, hi, (hi - lo) / 200.0);
            k.setDoubleClickReturnValue(true, def);
            k.setValueSuffix(suf, dec);
            k.setValue(val, juce::dontSendNotification);
        };

        auto hideKnob = [&](int idx)
        {
            knobLabels[static_cast<size_t>(idx)]->setVisible(false);
            knobs[static_cast<size_t>(idx)]->setVisible(false);
        };

        const bool isB = (slotId == AmpSlotId::AmpB);
        knobs[0]->onOpenAssign = [this](RigParamId id) { if (onOpenAssign) onOpenAssign(id); };
        knobs[0]->bindMidi(audioEngine, rigState, mode == AmpMode::NAM ? MidiTarget::None
            : (isB ? MidiTarget::AmpBGain : MidiTarget::AmpGain), isB ? rigState.ampBGain : rigState.ampGain, 10.0);
        if (mode == AmpMode::NAM)
        {
            cfg(0, "INPUT",  -18.0, 18.0, (isB ? rigState.namBInputDb  : rigState.namInputDb).load(),  0.0, " dB", 1);
            cfg(1, "BASS",   -12.0, 12.0, ((isB ? rigState.namBBass    : rigState.namBass).load() * 24.0 - 12.0), 0.0, " dB", 1);
            cfg(2, "MID",    -12.0, 12.0, ((isB ? rigState.namBMid     : rigState.namMid).load() * 24.0 - 12.0),  0.0, " dB", 1);
            cfg(3, "TREBLE", -12.0, 12.0, ((isB ? rigState.namBTreble  : rigState.namTreble).load() * 24.0 - 12.0), 0.0, " dB", 1);
            cfg(4, "OUTPUT", -24.0, 24.0, (isB ? rigState.namBOutputDb : rigState.namOutputDb).load(), 0.0, " dB", 1);
            hideKnob(5);
            activeKnobCount = 5;

            sw1Toggle.setVisible(true);
            sw1Toggle.setButtonText("REF");
            sw1Toggle.setToggleState(rigState.namReference.load(), juce::dontSendNotification);
            sw2Toggle.setVisible(true);
            sw2Toggle.setButtonText("POST EQ");
            sw2Toggle.setToggleState((isB ? rigState.namBEqEnabled : rigState.namEqEnabled).load(), juce::dontSendNotification);
        }
        else if (mode == AmpMode::AC30)
        {
            cfg(0, "GAIN",   0.0, 10.0, (isB ? rigState.ampBGain : rigState.ampGain).load() * 10.0, 4.2, "", 1);
            cfg(1, "BASS",   0.0, 10.0, (isB ? rigState.ampBBass : rigState.ampBass).load() * 10.0, 5.2, "", 1);
            cfg(2, "TREBLE", 0.0, 10.0, (isB ? rigState.ampBTreble : rigState.ampTreble).load() * 10.0, 6.0, "", 1);
            cfg(3, "HI CUT", 0.0, 10.0, (isB ? rigState.ampBCutOrPresence : rigState.ampCutOrPresence).load() * 10.0, 3.5, "", 1);
            cfg(4, "MASTER", 0.0, 10.0, (isB ? rigState.ampBMaster : rigState.ampMaster).load() * 10.0, 6.8, "", 1);
            hideKnob(5);
            activeKnobCount = 5;
            sw1Toggle.setVisible(false);
            sw2Toggle.setVisible(false);
        }
        else if (mode == AmpMode::Fender)
        {
            cfg(0, "GAIN",   0.0, 10.0, (isB ? rigState.ampBGain : rigState.ampGain).load() * 10.0, 3.2, "", 1);
            cfg(1, "BASS",   0.0, 10.0, (isB ? rigState.ampBBass : rigState.ampBass).load() * 10.0, 5.4, "", 1);
            cfg(2, "MID",    0.0, 10.0, (isB ? rigState.ampBMid  : rigState.ampMid).load() * 10.0,  5.0, "", 1);
            cfg(3, "TREBLE", 0.0, 10.0, (isB ? rigState.ampBTreble : rigState.ampTreble).load() * 10.0, 6.2, "", 1);
            cfg(4, "MASTER", 0.0, 10.0, (isB ? rigState.ampBMaster : rigState.ampMaster).load() * 10.0, 7.0, "", 1);
            hideKnob(5);
            activeKnobCount = 5;
            sw1Toggle.setVisible(true);
            sw1Toggle.setButtonText("BRIGHT");
            sw1Toggle.setToggleState((isB ? rigState.ampBBright : rigState.ampBright).load(), juce::dontSendNotification);
            sw2Toggle.setVisible(false);
        }
        else // Marshall or Fusion (6 knobs!)
        {
            cfg(0, "GAIN",     0.0, 10.0, (isB ? rigState.ampBGain : rigState.ampGain).load() * 10.0, 6.0, "", 1);
            cfg(1, "BASS",     0.0, 10.0, (isB ? rigState.ampBBass : rigState.ampBass).load() * 10.0, 5.2, "", 1);
            cfg(2, "MID",      0.0, 10.0, (isB ? rigState.ampBMid  : rigState.ampMid).load() * 10.0,  6.2, "", 1);
            cfg(3, "TREBLE",   0.0, 10.0, (isB ? rigState.ampBTreble : rigState.ampTreble).load() * 10.0, 5.8, "", 1);
            cfg(4, "PRESENCE", 0.0, 10.0, (isB ? rigState.ampBCutOrPresence : rigState.ampCutOrPresence).load() * 10.0, 5.4, "", 1);
            cfg(5, "MASTER",   0.0, 10.0, (isB ? rigState.ampBMaster : rigState.ampMaster).load() * 10.0, 7.0, "", 1);
            activeKnobCount = 6;
            const bool isFusion = (mode == AmpMode::Fusion);
            sw1Toggle.setVisible(isFusion);
            sw2Toggle.setVisible(isFusion);
            if (isFusion)
            {
                const bool rock = (isB ? rigState.ampBFusionRock : rigState.ampFusionRock).load();
                sw1Toggle.setButtonText(rock ? "ROCK" : "JAZZ");
                sw1Toggle.setToggleState(rock, juce::dontSendNotification);
                sw2Toggle.setButtonText("MID BOOST");
                sw2Toggle.setToggleState((isB ? rigState.ampBFusionMidBoost : rigState.ampFusionMidBoost).load(), juce::dontSendNotification);
            }
        }

        const bool showNamBar = (mode == AmpMode::NAM);
        namPrevBtn.setVisible(showNamBar);
        namNextBtn.setVisible(showNamBar);
        namBox.setVisible(showNamBar);
        namLoadBtn.setVisible(showNamBar);
        namSetup.setVisible(showNamBar);
        const bool ref = showNamBar && rigState.namReference.load();
        sw1Toggle.setTooltip(showNamBar ? "Reference mode: raw capture without post EQ, HPF/Cab cuts or Global EQ." : "Toggle amp voicing switch.");
        sw2Toggle.setTooltip(showNamBar ? "Engage post-NAM 3-band Bass/Mid/Treble tone stack." : "Engage vocal midrange Preamp Boost (PAB).");
        sw2Toggle.setEnabled(!ref);
        if (ref) sw2Toggle.setToggleState(false, juce::dontSendNotification);
        for (int i = 1; i <= 3; ++i) knobs[static_cast<size_t>(i)]->setEnabled(!ref);
        if (showNamBar)
            refreshNamList();

        layoutInsideHead();
        repaint();
    }

    void updateLiveTelemetry(uint32_t frameCounter)
    {
        if (!isVisible())
            return;
        const float pk = rigState.inputPeakLinear.load(std::memory_order_relaxed);
        jewelPulse = 0.80f * jewelPulse + 0.20f * std::clamp(pk * 2.2f, 0.0f, 1.0f);
        if ((frameCounter % 3u) == 0u)
            repaint(jewelBounds.expanded(10));
    }

    void resized() override
    {
        const int maxHeadW = std::min(getWidth() - 20, 1080);
        const int headH    = std::max(180, getHeight() - kHandlePadTop - 6);
        headBounds = juce::Rectangle<int>(
            (getWidth() - maxHeadW) / 2,
            kHandlePadTop,
            maxHeadW,
            headH);
        cachedModelForChassis = -1;
        layoutInsideHead();
    }

    void paint(juce::Graphics& g) override
    {
        if (headBounds.isEmpty())
            return;

        const int model = std::clamp(getModeAtomic().load(std::memory_order_relaxed), 0, 4);
        ensureChassisCache(model);

        if (chassisCache.isValid())
        {
            g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
            g.drawImageAt(chassisCache, headBounds.getX(), headBounds.getY() - kHandlePadTop);
        }

        // Live pulsing Jewel Pilot Lamp on the control faceplate
        const bool on = (slotId == AmpSlotId::AmpB ? rigState.ampBEnabled : rigState.ampEnabled).load(std::memory_order_relaxed);
        drawJewelLamp(g, jewelBounds.toFloat(), on, static_cast<AmpMode>(model));
    }

private:
    static constexpr int kHandlePadTop = 20;

    std::atomic<int>& getModeAtomic() noexcept { return (slotId == AmpSlotId::AmpB) ? rigState.ampBMode : rigState.ampMode; }
    AmpSection&       getAmpSection() noexcept { return (slotId == AmpSlotId::AmpB) ? audioEngine.getAmpSectionB() : audioEngine.getAmpSection(); }
    void              notifyEdited()           { if (onStateEdited) onStateEdited(); }

    void layoutInsideHead()
    {
        if (headBounds.isEmpty())
            return;

        // Proportions matching our photorealistic amp head layout:
        // Upper 38% = woven grille cloth (brand badge + NAM bar)
        // Lower 56% = spacious brushed-gold / black / bronze control faceplate (switches + Chicken-Head knobs!)
        auto inner = headBounds.reduced(18, 12);
        const int grilleH = std::clamp(static_cast<int>(inner.getHeight() * 0.36f), 58, 108);
        grilleBounds = inner.removeFromTop(grilleH);
        inner.removeFromTop(10);
        controlPanelBounds = inner.reduced(10, 4);

        // Jewel pilot lamp on far left of faceplate
        jewelBounds = juce::Rectangle<int>(controlPanelBounds.getX() + 14,
                                           controlPanelBounds.getCentreY() - 7,
                                           14, 14);

        auto panelWork = controlPanelBounds.withTrimmedLeft(38).withTrimmedRight(10);

        // Top mini-toggle switch strip inside faceplate (just like Munizz BOG RED!)
        const bool hasSwitches = sw1Toggle.isVisible() || sw2Toggle.isVisible();
        if (hasSwitches)
        {
            auto swRow = panelWork.removeFromTop(24);
            const int swW = 108;
            if (sw1Toggle.isVisible() && sw2Toggle.isVisible())
            {
                const int totalW = swW * 2 + 24;
                auto centered = swRow.withSizeKeepingCentre(totalW, 24);
                sw1Toggle.setBounds(centered.removeFromLeft(swW));
                centered.removeFromLeft(24);
                sw2Toggle.setBounds(centered);
            }
            else if (sw1Toggle.isVisible())
            {
                sw1Toggle.setBounds(swRow.withSizeKeepingCentre(swW, 24));
            }
            else if (sw2Toggle.isVisible())
            {
                sw2Toggle.setBounds(swRow.withSizeKeepingCentre(swW, 24));
            }
            panelWork.removeFromTop(2);
        }

        // Knobs row across the faceplate
        const int cnt = std::max(1, activeKnobCount);
        const int slotW = std::min(panelWork.getWidth() / cnt, 134);
        const int knobSide = std::clamp(std::min(slotW - 4, panelWork.getHeight() - 18), 54, 102);
        const int rowY = panelWork.getCentreY() - (knobSide + 18) / 2;
        const int startX = panelWork.getCentreX() - (cnt * slotW) / 2;

        for (int i = 0; i < cnt; ++i)
        {
            const int x = startX + i * slotW;
            knobLabels[static_cast<size_t>(i)]->setBounds(x, rowY, slotW, 17);
            knobs[static_cast<size_t>(i)]->setBounds(x + (slotW - knobSide) / 2, rowY + 17, knobSide, knobSide);
        }

        // NAM capture selector centered cleanly inside the woven grille when NAM mode is active
        auto namBar = grilleBounds.withSizeKeepingCentre(std::min(grilleBounds.getWidth() - 28, 660), 30);
        namPrevBtn.setBounds(namBar.removeFromLeft(28));
        namBar.removeFromLeft(4);
        namSetup.setBounds(namBar.removeFromRight(96));
        namBar.removeFromRight(4);
        namLoadBtn.setBounds(namBar.removeFromRight(90));
        namBar.removeFromRight(4);
        namNextBtn.setBounds(namBar.removeFromRight(28));
        namBar.removeFromRight(4);
        namBox.setBounds(namBar);
    }

    void handleKnobChanged(int idx)
    {
        if (isSyncing) return;
        const bool isB = (slotId == AmpSlotId::AmpB);
        const auto mode = static_cast<AmpMode>(std::clamp(getModeAtomic().load(std::memory_order_relaxed), 0, 4));
        const float v = static_cast<float>(knobs[static_cast<size_t>(idx)]->getValue());

        if (mode == AmpMode::NAM)
        {
            if (idx == 0) (isB ? rigState.namBInputDb  : rigState.namInputDb).store(v, std::memory_order_relaxed);
            if (idx >= 1 && idx <= 3)
            {
                (isB ? rigState.namBEqEnabled : rigState.namEqEnabled).store(true);
                sw2Toggle.setToggleState(true, juce::dontSendNotification);
            }
            if (idx == 1) (isB ? rigState.namBBass     : rigState.namBass).store((v + 12.0f) / 24.0f, std::memory_order_relaxed);
            if (idx == 2) (isB ? rigState.namBMid      : rigState.namMid).store((v + 12.0f) / 24.0f, std::memory_order_relaxed);
            if (idx == 3) (isB ? rigState.namBTreble   : rigState.namTreble).store((v + 12.0f) / 24.0f, std::memory_order_relaxed);
            if (idx == 4) (isB ? rigState.namBOutputDb : rigState.namOutputDb).store(v, std::memory_order_relaxed);
        }
        else if (mode == AmpMode::AC30)
        {
            if (idx == 0) (isB ? rigState.ampBGain          : rigState.ampGain).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 1) (isB ? rigState.ampBBass          : rigState.ampBass).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 2) (isB ? rigState.ampBTreble        : rigState.ampTreble).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 3) (isB ? rigState.ampBCutOrPresence : rigState.ampCutOrPresence).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 4) (isB ? rigState.ampBMaster        : rigState.ampMaster).store(v * 0.1f, std::memory_order_relaxed);
        }
        else if (mode == AmpMode::Fender)
        {
            if (idx == 0) (isB ? rigState.ampBGain   : rigState.ampGain).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 1) (isB ? rigState.ampBBass   : rigState.ampBass).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 2) (isB ? rigState.ampBMid    : rigState.ampMid).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 3) (isB ? rigState.ampBTreble : rigState.ampTreble).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 4) (isB ? rigState.ampBMaster : rigState.ampMaster).store(v * 0.1f, std::memory_order_relaxed);
        }
        else
        {
            if (idx == 0) (isB ? rigState.ampBGain          : rigState.ampGain).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 1) (isB ? rigState.ampBBass          : rigState.ampBass).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 2) (isB ? rigState.ampBMid           : rigState.ampMid).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 3) (isB ? rigState.ampBTreble        : rigState.ampTreble).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 4) (isB ? rigState.ampBCutOrPresence : rigState.ampCutOrPresence).store(v * 0.1f, std::memory_order_relaxed);
            if (idx == 5) (isB ? rigState.ampBMaster        : rigState.ampMaster).store(v * 0.1f, std::memory_order_relaxed);
        }
        notifyEdited();
    }

    void handleSwitch1()
    {
        if (isSyncing) return;
        const bool isB = (slotId == AmpSlotId::AmpB);
        const auto mode = static_cast<AmpMode>(std::clamp(getModeAtomic().load(std::memory_order_relaxed), 0, 4));
        const bool on = sw1Toggle.getToggleState();
        if (mode == AmpMode::NAM)
        {
            rigState.namReference.store(on);
            syncFromState();
        }
        else if (mode == AmpMode::Fender) (isB ? rigState.ampBBright    : rigState.ampBright).store(on, std::memory_order_relaxed);
        else if (mode == AmpMode::Fusion)
        {
            (isB ? rigState.ampBFusionRock : rigState.ampFusionRock).store(on, std::memory_order_relaxed);
            sw1Toggle.setButtonText(on ? "ROCK" : "JAZZ");
        }
        notifyEdited();
    }

    void handleSwitch2()
    {
        if (isSyncing) return;
        const bool isB = (slotId == AmpSlotId::AmpB);
        const auto mode = static_cast<AmpMode>(std::clamp(getModeAtomic().load(std::memory_order_relaxed), 0, 4));
        const bool on = sw2Toggle.getToggleState();
        if (mode == AmpMode::NAM)         (isB ? rigState.namBEqEnabled      : rigState.namEqEnabled).store(on, std::memory_order_relaxed);
        else if (mode == AmpMode::Fusion) (isB ? rigState.ampBFusionMidBoost : rigState.ampFusionMidBoost).store(on, std::memory_order_relaxed);
        notifyEdited();
    }

    void refreshNamList()
    {
        namFiles = AssetLibrary::scanLibraryFolder(AssetType::Model);
        namBox.clear(juce::dontSendNotification);
        const auto curFile = getAmpSection().getCurrentNamFile();
        int selId = 0;
        for (int i = 0; i < namFiles.size(); ++i)
        {
            namBox.addItem(AssetLibrary::getDisplayName(namFiles[i], AssetType::Model), i + 1);
            if (curFile.existsAsFile() && AssetLibrary::isSameFile(namFiles[i], curFile))
                selId = i + 1;
        }
        if (selId > 0)
            namBox.setSelectedId(selId, juce::dontSendNotification);
        else if (namFiles.isEmpty())
            namBox.setText("Drop .nam files in Models/", juce::dontSendNotification);
        else
        {
            namBox.setSelectedId(0, juce::dontSendNotification);
            namBox.setText("-- NONE (Models/) --", juce::dontSendNotification);
        }
    }

    void stepNamModel(int delta)
    {
        if (namFiles.isEmpty()) return;
        int idx = std::max(0, namBox.getSelectedId() - 1);
        idx = (idx + delta + namFiles.size()) % namFiles.size();
        namBox.setSelectedId(idx + 1, juce::sendNotificationSync);
    }

    void browseNamFile()
    {
        fileChooser = std::make_unique<juce::FileChooser>("Select Neural Amp Modeler (.nam)",
                                                          AudioEngine::getModelsDirectory(), "*.nam");
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (!f.existsAsFile())
                    return;

                const auto imported = AssetLibrary::importAssetToLibrary(f, AssetType::Model);
                if (!imported.success || !imported.managedFile.existsAsFile())
                {
                    if (onAssetStatus) onAssetStatus(imported.statusMessage, true);
                    return;
                }

                getAmpSection().loadNamFileAsync(imported.managedFile);
                (slotId == AmpSlotId::AmpB ? rigState.ampBMode : rigState.ampMode).store(0, std::memory_order_relaxed);
                refreshNamList();
                for (int i = 0; i < namFiles.size(); ++i)
                {
                    if (AssetLibrary::isSameFile(namFiles[i], imported.managedFile))
                    {
                        namBox.setSelectedId(i + 1, juce::dontSendNotification);
                        break;
                    }
                }
                notifyEdited();
                if (onAssetChanged) onAssetChanged();
                if (onAssetStatus)  onAssetStatus(imported.statusMessage, false);
            });
    }

    void drawJewelLamp(juce::Graphics& g, juce::Rectangle<float> r, bool on, AmpMode mode) const
    {
        const juce::Colour litCol = (mode == AmpMode::NAM)      ? LanternUI::mint
                                  : (mode == AmpMode::AC30)     ? juce::Colour(0xFFFFA526)
                                  : (mode == AmpMode::Fender)   ? juce::Colour(0xFFEF4444)
                                  : (mode == AmpMode::Marshall) ? juce::Colour(0xFFEF4444)
                                                                : juce::Colour(0xFF38BDF8);
        // Faceted chrome bezel
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillEllipse(r.expanded(2.5f).translated(1.0f, 1.5f));
        juce::ColourGradient bz(juce::Colour(0xFFE5EAEE), r.getX(), r.getY(),
                                juce::Colour(0xFF4C555E), r.getRight(), r.getBottom(), false);
        g.setGradientFill(bz);
        g.fillEllipse(r.expanded(2.4f));
        g.setColour(juce::Colour(0xFF1A1E22));
        g.fillEllipse(r.expanded(0.6f));

        if (on)
        {
            const float gAlpha = 0.25f + 0.30f * jewelPulse;
            g.setColour(litCol.withAlpha(gAlpha));
            g.fillEllipse(r.expanded(7.0f));
            juce::ColourGradient jg(litCol.brighter(0.65f), r.getCentreX() - 2.0f, r.getCentreY() - 2.0f,
                                    litCol.darker(0.35f), r.getRight(), r.getBottom(), true);
            g.setGradientFill(jg);
            g.fillEllipse(r);
            g.setColour(juce::Colours::white.withAlpha(0.85f));
            g.fillEllipse(r.getX() + r.getWidth() * 0.24f, r.getY() + r.getHeight() * 0.20f, 4.0f, 3.0f);
        }
        else
        {
            g.setColour(litCol.darker(0.78f));
            g.fillEllipse(r);
        }
    }

    // =========================================================================
    // Offscreen Photorealistic Amp Head Baker (uses real Assets/Hardware PNG!)
    // =========================================================================
    void ensureChassisCache(int modeInt)
    {
        const int cacheW = headBounds.getWidth();
        const int cacheH = headBounds.getHeight() + kHandlePadTop;
        if (cachedModelForChassis == modeInt && chassisCache.isValid()
            && chassisCache.getWidth() == cacheW && chassisCache.getHeight() == cacheH)
            return;

        cachedModelForChassis = modeInt;
        chassisCache = juce::Image(juce::Image::ARGB, std::max(1, cacheW), std::max(1, cacheH), true);
        juce::Graphics g(chassisCache);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);

        const auto mode = static_cast<AmpMode>(modeInt);
        const auto& photo = HardwareAssets::getCachedImage("amp_head_boutique.png");

        const juce::Rectangle<float> body(0.0f, static_cast<float>(kHandlePadTop),
                                          static_cast<float>(cacheW), static_cast<float>(headBounds.getHeight()));

        // Local coordinates matching layoutInsideHead() relative to (headBounds.x, headBounds.y - kHandlePadTop)
        const auto toLocal = [&](juce::Rectangle<int> r) -> juce::Rectangle<float>
        {
            return r.translated(-headBounds.getX(), -(headBounds.getY() - kHandlePadTop)).toFloat();
        };
        const auto grlR  = toLocal(grilleBounds);
        const auto ctrlR = toLocal(controlPanelBounds);

        // Per-amp finish palette
        juce::Colour tolexTint, grilleTint, faceTint, pipingCol, badgeBg, badgeBorder;
        juce::String brandMain, brandSub;
        float faceTintAlpha = 0.0f;

        switch (mode)
        {
            case AmpMode::AC30:
                tolexTint     = juce::Colour(0xFF7B3314);
                grilleTint    = juce::Colour(0xFF4A160B);
                faceTint      = juce::Colour(0xFF1D1715);
                faceTintAlpha = 0.86f;
                pipingCol     = juce::Colour(0xFFEBD9B7);
                badgeBg       = juce::Colour(0xFF5A1612);
                badgeBorder   = juce::Colour(0xFFD9B97A);
                brandMain     = "Lantern";
                brandSub      = "AC30  TOP BOOST";
                break;

            case AmpMode::Fender:
                tolexTint     = juce::Colour(0xFF1A1E24);
                grilleTint    = juce::Colour(0xFF3E4752);
                faceTint      = juce::Colour(0xFF15191F);
                faceTintAlpha = 0.88f;
                pipingCol     = juce::Colour(0xFFD8E0E8);
                badgeBg       = juce::Colour(0xFF1C222A);
                badgeBorder   = juce::Colour(0xFFC5CFD8);
                brandMain     = "Lantern";
                brandSub      = "BLACKFACE  REVERB";
                break;

            case AmpMode::Marshall:
                tolexTint     = juce::Colour(0xFF18191B);
                grilleTint    = juce::Colour(0xFF2A241E);
                faceTint      = juce::Colour(0xFFD6A84A);
                faceTintAlpha = 0.24f;
                pipingCol     = juce::Colour(0xFFE4C98A);
                badgeBg       = juce::Colour(0xFF6B1A16);
                badgeBorder   = juce::Colour(0xFFE8D39E);
                brandMain     = "Lantern";
                brandSub      = "PLEXI  LEAD";
                break;

            case AmpMode::Fusion:
                tolexTint     = juce::Colour(0xFF1A2535);
                grilleTint    = juce::Colour(0xFF283040);
                faceTint      = juce::Colour(0xFFC9A66B);
                faceTintAlpha = 0.16f;
                pipingCol     = juce::Colour(0xFFE2CDA3);
                badgeBg       = juce::Colour(0xFF241B3E);
                badgeBorder   = juce::Colour(0xFFD8BC88);
                brandMain     = "Lantern";
                brandSub      = "FUSION  ODS";
                break;

            case AmpMode::NAM:
            default:
                tolexTint     = juce::Colour(0xFF12161A);
                grilleTint    = juce::Colour(0xFF1E2428);
                faceTint      = juce::Colour(0xFFD2B275);
                faceTintAlpha = 0.10f;
                pipingCol     = juce::Colour(0xFFE5D4AE);
                badgeBg       = juce::Colour(0xFF5A1612);
                badgeBorder   = juce::Colour(0xFFE5D4AE);
                brandMain     = "Lantern";
                brandSub      = (slotId == AmpSlotId::AmpB) ? "NAM  AMP B" : "NAM  NEURAL";
                break;
        }

        // 1. Leather Carrying Handle (sourced directly from photorealistic amp_head_boutique.png top strip!)
        if (photo.isValid())
        {
            const int pw = photo.getWidth();
            const int ph = photo.getHeight();
            const int handleSrcH = juce::roundToInt(ph * 0.135f);
            const int handleDrawW = std::min(cacheW, juce::roundToInt(static_cast<float>(cacheW) * 0.72f));
            g.drawImage(photo,
                        (cacheW - handleDrawW) / 2, 0, handleDrawW, kHandlePadTop + 5,
                        pw / 8, 0, pw * 3 / 4, handleSrcH);
        }
        else
        {
            const float hw = std::min(body.getWidth() * 0.28f, 180.0f);
            const float hx = body.getCentreX() - hw * 0.5f;
            juce::Path strap;
            strap.startNewSubPath(hx, body.getY() - 2.0f);
            strap.quadraticTo(body.getCentreX(), body.getY() - 20.0f, hx + hw, body.getY() - 2.0f);
            g.setColour(juce::Colour(0xFF1E1A18));
            g.strokePath(strap, juce::PathStrokeType(7.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 2. Outer Pebble-Grain Tolex Cabinet Body (composited from photorealistic tolex photo!)
        {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path bodyClip;
            bodyClip.addRoundedRectangle(body, 11.0f);
            g.reduceClipRegion(bodyClip);

            if (photo.isValid())
            {
                const int pw = photo.getWidth();
                const int ph = photo.getHeight();
                // Draw cabinet outer frame texture
                g.drawImage(photo,
                            juce::roundToInt(body.getX()), juce::roundToInt(body.getY()),
                            juce::roundToInt(body.getWidth()), juce::roundToInt(body.getHeight()),
                            0, juce::roundToInt(ph * 0.115f), pw, juce::roundToInt(ph * 0.885f));
                if (mode == AmpMode::AC30 || mode == AmpMode::Fusion)
                {
                    g.setColour(tolexTint.withAlpha(mode == AmpMode::AC30 ? 0.55f : 0.35f));
                    g.fillRect(body);
                }
            }
            else
            {
                juce::ColourGradient sg(tolexTint.brighter(0.15f), 0.0f, body.getY(),
                                        tolexTint.darker(0.45f), 0.0f, body.getBottom(), false);
                g.setGradientFill(sg);
                g.fillRect(body);
            }

            // Crisp studio rim highlight & dark outer bevel
            g.setColour(juce::Colours::white.withAlpha(0.16f));
            g.drawRoundedRectangle(body.reduced(1.2f), 10.0f, 1.5f);
            g.setColour(juce::Colours::black.withAlpha(0.75f));
            g.drawRoundedRectangle(body.reduced(0.5f), 11.0f, 1.5f);
        }

        // 3. Upper Woven Basketweave Grille Cloth Window + Cream Piping
        {
            g.setColour(juce::Colours::black.withAlpha(0.70f));
            g.fillRoundedRectangle(grlR.expanded(3.5f), 5.0f);
            g.setColour(pipingCol.withAlpha(0.92f));
            g.drawRoundedRectangle(grlR.expanded(2.0f), 4.5f, 2.2f);

            juce::Graphics::ScopedSaveState ss(g);
            juce::Path grlClip;
            grlClip.addRoundedRectangle(grlR, 3.0f);
            g.reduceClipRegion(grlClip);

            if (photo.isValid())
            {
                const int pw = photo.getWidth();
                const int ph = photo.getHeight();
                // Exact clean woven basketweave grille cloth patch from amp_head_boutique.png!
                g.drawImage(photo,
                            juce::roundToInt(grlR.getX()), juce::roundToInt(grlR.getY()),
                            juce::roundToInt(grlR.getWidth()), juce::roundToInt(grlR.getHeight()),
                            juce::roundToInt(pw * 0.055f), juce::roundToInt(ph * 0.175f),
                            juce::roundToInt(pw * 0.89f), juce::roundToInt(ph * 0.385f));
                if (mode == AmpMode::AC30 || mode == AmpMode::Fender)
                {
                    g.setColour(grilleTint.withAlpha(mode == AmpMode::AC30 ? 0.52f : 0.45f));
                    g.fillRect(grlR);
                }
            }
            else
            {
                g.setColour(grilleTint);
                g.fillRect(grlR);
            }

            // Recessed inner shadow around grille cloth
            juce::ColourGradient topSh(juce::Colours::black.withAlpha(0.58f), 0.0f, grlR.getY(),
                                       juce::Colours::transparentBlack, 0.0f, grlR.getY() + 14.0f, false);
            g.setGradientFill(topSh);
            g.fillRect(grlR.withHeight(14.0f));
            g.setColour(juce::Colours::black.withAlpha(0.65f));
            g.drawRoundedRectangle(grlR, 3.0f, 2.0f);
        }

        // 4. Classic Boutique Script Nameplate + Sub-Plaque centered on Grille (non-NAM models)
        if (mode != AmpMode::NAM)
        {
            const float cx = grlR.getCentreX();
            const float cy = grlR.getCentreY();
            // Script title with drop shadow (like Munizz BOG RED!)
            auto scriptFont = juce::Font(juce::FontOptions("Georgia", std::clamp(grlR.getHeight() * 0.48f, 22.0f, 36.0f),
                                                           juce::Font::bold | juce::Font::italic));
            g.setFont(scriptFont);
            g.setColour(juce::Colours::black.withAlpha(0.78f));
            g.drawText(brandMain, juce::Rectangle<float>(cx - 120.0f, cy - grlR.getHeight() * 0.44f + 2.0f, 240.0f, grlR.getHeight() * 0.55f).toNearestInt(),
                       juce::Justification::centred, false);
            g.setColour(juce::Colour(0xFFF5ECD8));
            g.drawText(brandMain, juce::Rectangle<float>(cx - 120.0f, cy - grlR.getHeight() * 0.44f, 240.0f, grlR.getHeight() * 0.55f).toNearestInt(),
                       juce::Justification::centred, false);

            // Riveted oval sub-plaque underneath
            const float pw = 164.0f, ph = 20.0f;
            auto plaque = juce::Rectangle<float>(cx - pw * 0.5f, cy + grlR.getHeight() * 0.14f, pw, ph);
            g.setColour(juce::Colours::black.withAlpha(0.65f));
            g.fillRoundedRectangle(plaque.translated(0.0f, 1.5f), 9.0f);
            g.setColour(badgeBg);
            g.fillRoundedRectangle(plaque, 9.0f);
            g.setColour(badgeBorder);
            g.drawRoundedRectangle(plaque, 9.0f, 1.4f);
            g.fillEllipse(plaque.getX() + 6.0f, plaque.getCentreY() - 2.0f, 4.0f, 4.0f);
            g.fillEllipse(plaque.getRight() - 10.0f, plaque.getCentreY() - 2.0f, 4.0f, 4.0f);
            g.setFont(assets.makeMonoFont(10.8f, true));
            g.setColour(juce::Colour(0xFFF6EFE0));
            g.drawText(brandSub, plaque.reduced(12.0f, 0.0f).toNearestInt(), juce::Justification::centred, false);
        }

        // 5. Recessed Lower Brushed-Gold / Black / Bronze Aluminum Control Faceplate
        {
            g.setColour(juce::Colours::black.withAlpha(0.80f));
            g.fillRoundedRectangle(ctrlR.expanded(3.0f), 5.0f);

            juce::Graphics::ScopedSaveState ss(g);
            juce::Path ctrlClip;
            ctrlClip.addRoundedRectangle(ctrlR, 3.5f);
            g.reduceClipRegion(ctrlClip);

            if (photo.isValid())
            {
                const int pw = photo.getWidth();
                const int ph = photo.getHeight();
                // Exact clean horizontal brushed champagne-gold aluminum texture from amp_head_boutique.png!
                g.drawImage(photo,
                            juce::roundToInt(ctrlR.getX()), juce::roundToInt(ctrlR.getY()),
                            juce::roundToInt(ctrlR.getWidth()), juce::roundToInt(ctrlR.getHeight()),
                            juce::roundToInt(pw * 0.11f), juce::roundToInt(ph * 0.73f),
                            juce::roundToInt(pw * 0.78f), juce::roundToInt(ph * 0.18f));
                if (faceTintAlpha > 0.01f)
                {
                    g.setColour(faceTint.withAlpha(faceTintAlpha));
                    g.fillRect(ctrlR);
                }
            }
            else
            {
                juce::ColourGradient fg(juce::Colour(0xFFDAB870), 0.0f, ctrlR.getY(),
                                        juce::Colour(0xFFAC8842), 0.0f, ctrlR.getBottom(), false);
                g.setGradientFill(fg);
                g.fillRect(ctrlR);
            }

            // Realistic overhead recessed shadow along top of control faceplate
            juce::ColourGradient faceSh(juce::Colours::black.withAlpha(0.45f), 0.0f, ctrlR.getY(),
                                        juce::Colours::transparentBlack, 0.0f, ctrlR.getY() + 12.0f, false);
            g.setGradientFill(faceSh);
            g.fillRect(ctrlR.withHeight(12.0f));
            g.setColour(juce::Colours::black.withAlpha(0.70f));
            g.drawRoundedRectangle(ctrlR, 3.5f, 1.6f);

            // Subtle engraved slot tag ("AMP A" / "AMP B") at bottom-left of faceplate
            const bool lightGold = (mode == AmpMode::NAM || mode == AmpMode::Marshall || mode == AmpMode::Fusion);
            g.setFont(assets.makeMonoFont(9.5f, true));
            g.setColour((lightGold ? juce::Colour(0xFF281F12) : juce::Colour(0xFFAAB4BF)).withAlpha(0.75f));
            g.drawText(slotId == AmpSlotId::AmpB ? "AMP B" : "AMP A",
                       juce::Rectangle<float>(ctrlR.getX() + 6.0f, ctrlR.getBottom() - 16.0f, 44.0f, 13.0f).toNearestInt(),
                       juce::Justification::centredLeft, false);
        }
    }

    const PixelArtAssets& assets;
    AudioEngine&          audioEngine;
    RigState&             rigState;
    AmpSlotId             slotId { AmpSlotId::AmpA };

    int                   lastSyncedMode        { -1 };
    int                   cachedModelForChassis { -1 };
    int                   activeKnobCount       { 5 };
    float                 jewelPulse            { 0.0f };
    bool                  isSyncing             { false };

    juce::Rectangle<int>  headBounds;
    juce::Rectangle<int>  controlPanelBounds;
    juce::Rectangle<int>  grilleBounds;
    juce::Rectangle<int>  jewelBounds;
    juce::Image           chassisCache;

    std::array<std::unique_ptr<juce::Label>, 6>        knobLabels;
    std::array<std::unique_ptr<StudioHardwareKnob>, 6> knobs;
    ChromeMiniToggle      sw1Toggle;
    ChromeMiniToggle      sw2Toggle;

    juce::TextButton      namPrevBtn;
    juce::TextButton      namNextBtn;
    juce::ComboBox        namBox;
    juce::TextButton      namLoadBtn;
    juce::TextButton      namSetup { "NAM SETUP" };
    juce::Array<juce::File> namFiles;
    std::unique_ptr<juce::FileChooser> fileChooser;
};

} // namespace worship
