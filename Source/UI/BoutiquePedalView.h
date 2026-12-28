#pragma once

#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include "Audio/RigState.h"
#include "Audio/BlockSettings.h"
#include "UI/CorpsThemeManager.h"
#include "UI/PixelArtAssets.h"
#include "UI/RealisticAmpHeadView.h"

namespace worship
{

/**
 * Realistic 3D-Shaded Chrome 3PDT Stompbox Footswitch (Washer + Hex Nut + Concave Plunger).
 * Click to toggle effect bypass ON/OFF with physical 2px press travel!
 */
class ChromeStompFootswitch final : public juce::Button
{
public:
    ChromeStompFootswitch() : juce::Button("3PDTFootswitch")
    {
        setClickingTogglesState(true);
        setWantsKeyboardFocus(false);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        auto r = getLocalBounds().toFloat();
        const float cx = r.getCentreX();
        const float cy = r.getCentreY();
        const float outerR = std::min(r.getWidth(), r.getHeight()) * 0.45f;

        // 1. Cast drop shadow on pedal face
        g.setColour(juce::Colours::black.withAlpha(0.48f));
        g.fillEllipse(cx - outerR + 1.5f, cy - outerR + 3.0f, outerR * 2.0f, outerR * 2.0f);

        // 2. Chrome outer flat washer ring
        juce::ColourGradient washG(juce::Colour(0xFFEFF3F7), cx - outerR * 0.6f, cy - outerR * 0.6f,
                                   juce::Colour(0xFF565E68), cx + outerR * 0.7f, cy + outerR * 0.8f, false);
        g.setGradientFill(washG);
        g.fillEllipse(cx - outerR, cy - outerR, outerR * 2.0f, outerR * 2.0f);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.drawEllipse(cx - outerR, cy - outerR, outerR * 2.0f, outerR * 2.0f, 1.0f);

        // 3. Chrome hex nut
        const float hexR = outerR * 0.78f;
        juce::Path hex;
        for (int i = 0; i < 6; ++i)
        {
            const float ang = juce::MathConstants<float>::twoPi * (static_cast<float>(i) / 6.0f) + 0.523598f;
            const float hx = cx + std::cos(ang) * hexR;
            const float hy = cy + std::sin(ang) * hexR;
            if (i == 0) hex.startNewSubPath(hx, hy); else hex.lineTo(hx, hy);
        }
        hex.closeSubPath();
        juce::ColourGradient hexG(juce::Colour(0xFFFFFFFF), cx - hexR * 0.5f, cy - hexR * 0.6f,
                                  juce::Colour(0xFF474F58), cx + hexR * 0.6f, cy + hexR * 0.7f, false);
        g.setGradientFill(hexG);
        g.fillPath(hex);
        g.setColour(juce::Colours::black.withAlpha(0.60f));
        g.strokePath(hex, juce::PathStrokeType(1.0f));

        // 4. Threaded recessed collar
        const float colR = outerR * 0.54f;
        g.setColour(juce::Colour(0xFF1F2328));
        g.fillEllipse(cx - colR, cy - colR, colR * 2.0f, colR * 2.0f);

        // 5. Concave brushed chrome plunger button (depresses 1.5px when clicked!)
        const float dy = down ? 1.5f : 0.0f;
        const float btnR = outerR * (down ? 0.43f : 0.46f);
        juce::ColourGradient btnG(highlighted ? juce::Colour(0xFFFFFFFF) : juce::Colour(0xFFF0F4F8),
                                  cx - btnR * 0.5f, cy - btnR * 0.6f + dy,
                                  juce::Colour(0xFF6B747F), cx + btnR * 0.6f, cy + btnR * 0.7f + dy, false);
        g.setGradientFill(btnG);
        g.fillEllipse(cx - btnR, cy - btnR + dy, btnR * 2.0f, btnR * 2.0f);

        // Specular concave ring highlight
        g.setColour(juce::Colours::white.withAlpha(0.70f));
        g.drawEllipse(cx - btnR * 0.72f, cy - btnR * 0.72f + dy, btnR * 1.44f, btnR * 1.44f, 1.0f);
        g.setColour(juce::Colours::black.withAlpha(0.50f));
        g.drawEllipse(cx - btnR, cy - btnR + dy, btnR * 2.0f, btnR * 2.0f, 0.9f);
    }
};

/**
 * Single Photorealistic Boutique Stompbox Component (Phase 1 Pilot).
 *
 * Renders a real transparent PNG enclosure (Assets/Hardware/pedal_*.png) with top 1/4" chrome
 * jacks, silkscreen title/subtitle, 3-4 Knurled Aluminum 3D knobs, optional Chrome Mini-Toggle,
 * live bezel LED, and clickable 3PDT Chrome Footswitch wired directly to RigState!
 */
class BoutiqueStompboxPedal final : public juce::Component
{
public:
    struct KnobSpec
    {
        juce::String label;
        double       minVal  { 0.0 };
        double       maxVal  { 100.0 };
        double       defVal  { 50.0 };
        juce::String suffix;
        int          decimals { 0 };
        std::function<float()>      read;
        std::function<void(float)>  write;
    };

    struct Spec
    {
        juce::String pngFileName;
        juce::String brandTitle;
        juce::String subTitle;
        CorpsId        artCorps       { CorpsId::Green };
        CorpsIconShape artShape       { CorpsIconShape::Lantern };
        float          artOpacity     { 0.34f };
        bool         lightChassis { false }; // true on pearl-white chassis -> dark ink text
        juce::Colour inkColour    { 0xFFF5EFE6 };
        juce::Colour accentColour { 0xFFF59E0B };
        juce::Colour ledColour    { 0xFFEF4444 };
        std::vector<KnobSpec> knobs;
        bool         hasToggle { false };
        juce::String toggleLabel;
        std::function<bool()>     readToggle;
        std::function<void(bool)> writeToggle;
        std::function<bool()>     readEnabled;
        std::function<void(bool)> writeEnabled;
        std::function<juce::String()> readDynamicSub;
    };

    BoutiqueStompboxPedal(const PixelArtAssets& artAssets, Spec pedalSpec, std::function<void()> onEditedCb)
        : assets(artAssets), spec(std::move(pedalSpec)), onEdited(std::move(onEditedCb)), miniToggle(artAssets)
    {
        const int count = static_cast<int>(spec.knobs.size());
        knobs.reserve(static_cast<size_t>(count));
        knobLabels.reserve(static_cast<size_t>(count));

        for (int i = 0; i < count; ++i)
        {
            auto lbl = std::make_unique<juce::Label>();
            lbl->setText(spec.knobs[static_cast<size_t>(i)].label, juce::dontSendNotification);
            lbl->setFont(assets.makeFont(11.8f, true));
            lbl->setColour(juce::Label::textColourId, spec.inkColour);
            lbl->setJustificationType(juce::Justification::centred);
            addAndMakeVisible(*lbl);
            knobLabels.push_back(std::move(lbl));

            auto k = std::make_unique<StudioHardwareKnob>(assets, StudioHardwareKnob::Style::KnurledAluminum);
            const auto& ks = spec.knobs[static_cast<size_t>(i)];
            k->setRange(ks.minVal, ks.maxVal, (ks.maxVal - ks.minVal) / 200.0);
            k->setDoubleClickReturnValue(true, ks.defVal);
            k->setValueSuffix(ks.suffix, ks.decimals);
            k->setShowScaleNumbers(false);
            k->setDialInkColour(spec.inkColour);
            k->onValueChange = [this, i]
            {
                if (syncing) return;
                if (spec.knobs[static_cast<size_t>(i)].write)
                    spec.knobs[static_cast<size_t>(i)].write(static_cast<float>(knobs[static_cast<size_t>(i)]->getValue()));
                if (onEdited) onEdited();
            };
            addAndMakeVisible(*k);
            knobs.push_back(std::move(k));
        }

        if (spec.hasToggle)
        {
            miniToggle.setButtonText(spec.toggleLabel);
            miniToggle.setDarkFaceplateText(spec.lightChassis);
            miniToggle.setLedColour(spec.ledColour);
            miniToggle.onClick = [this]
            {
                if (syncing) return;
                if (spec.writeToggle) spec.writeToggle(miniToggle.getToggleState());
                if (onEdited) onEdited();
                repaint();
            };
            addAndMakeVisible(miniToggle);
        }

        footswitch.setTooltip("Click to toggle " + spec.brandTitle + " ON / BYPASS");
        footswitch.onClick = [this]
        {
            if (syncing) return;
            if (spec.writeEnabled) spec.writeEnabled(footswitch.getToggleState());
            if (onEdited) onEdited();
            repaint();
        };
        addAndMakeVisible(footswitch);

        syncFromRig();
    }

    void syncFromRig()
    {
        const juce::ScopedValueSetter<bool> guard(syncing, true);
        for (size_t i = 0; i < knobs.size(); ++i)
        {
            if (spec.knobs[i].read && !knobs[i]->isMouseButtonDown())
                knobs[i]->setValue(static_cast<double>(spec.knobs[i].read()), juce::dontSendNotification);
        }
        if (spec.hasToggle && spec.readToggle)
            miniToggle.setToggleState(spec.readToggle(), juce::dontSendNotification);
        if (spec.readEnabled)
            footswitch.setToggleState(spec.readEnabled(), juce::dontSendNotification);
        repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        // Top ~9% of the PNG is the chrome 1/4" input/output jacks protruding above the enclosure
        const int jackTop = juce::roundToInt(static_cast<float>(r.getHeight()) * 0.088f);
        bodyBounds = r.withTrimmedTop(jackTop).reduced(8, 4);

        // Glowing status LED centered neatly near the top bezel (frees lower face for zero-overlap branding!)
        ledBounds = juce::Rectangle<float>(static_cast<float>(bodyBounds.getCentreX() - 6),
                                           static_cast<float>(bodyBounds.getY() + 10),
                                           12.0f, 12.0f);

        const int count = static_cast<int>(knobs.size());
        const int knobAreaTop = bodyBounds.getY() + 22;
        const int knobSide = std::clamp(bodyBounds.getWidth() / 3 - 2, 46, 58);
        const int labelH   = 15;
        const int rowGap   = 20;

        int controlsBottomY = knobAreaTop + knobSide + labelH;
        if (count == 4)
        {
            const int leftX  = bodyBounds.getX() + bodyBounds.getWidth() / 4 - knobSide / 2;
            const int rightX = bodyBounds.getX() + (bodyBounds.getWidth() * 3) / 4 - knobSide / 2;
            const int row1Y  = knobAreaTop;
            const int row2Y  = row1Y + knobSide + rowGap;

            auto placeKnob = [&](int idx, int x, int y)
            {
                knobs[static_cast<size_t>(idx)]->setBounds(x, y, knobSide, knobSide);
                knobLabels[static_cast<size_t>(idx)]->setBounds(x - 10, y + knobSide, knobSide + 20, labelH);
            };
            placeKnob(0, leftX,  row1Y);
            placeKnob(1, rightX, row1Y);
            placeKnob(2, leftX,  row2Y);
            placeKnob(3, rightX, row2Y);
            controlsBottomY = row2Y + knobSide + labelH;
        }
        else if (count == 3)
        {
            const int midX   = bodyBounds.getCentreX() - knobSide / 2;
            const int leftX  = bodyBounds.getX() + bodyBounds.getWidth() / 4 - knobSide / 2;
            const int rightX = bodyBounds.getX() + (bodyBounds.getWidth() * 3) / 4 - knobSide / 2;
            const int row1Y  = knobAreaTop + 4;
            const int row2Y  = row1Y + knobSide + rowGap;

            auto placeKnob = [&](int idx, int x, int y)
            {
                knobs[static_cast<size_t>(idx)]->setBounds(x, y, knobSide, knobSide);
                knobLabels[static_cast<size_t>(idx)]->setBounds(x - 10, y + knobSide, knobSide + 20, labelH);
            };
            placeKnob(1, midX,   row1Y);
            placeKnob(0, leftX,  row2Y);
            placeKnob(2, rightX, row2Y);
            controlsBottomY = row2Y + knobSide + labelH;
        }

        if (spec.hasToggle)
        {
            miniToggle.setBounds(bodyBounds.getCentreX() - 48, controlsBottomY + 6, 96, 22);
            controlsBottomY = miniToggle.getBottom();
        }

        // Bottom 3PDT chrome footswitch cleanly anchored near the base
        const int swSize = 44;
        footswitch.setBounds(bodyBounds.getCentreX() - swSize / 2,
                             bodyBounds.getBottom() - swSize - 10,
                             swSize, swSize);

        // Guaranteed zero-overlap branding slot strictly between lower controls and 3PDT footswitch!
        const int bTop = controlsBottomY + 6;
        const int bBot = footswitch.getY() - 6;
        brandSlotBounds = juce::Rectangle<int>(bodyBounds.getX() + 12, bTop,
                                               bodyBounds.getWidth() - 24, std::max(0, bBot - bTop));
    }

    void paint(juce::Graphics& g) override
    {
        const auto r = bodyBounds.toFloat();

        // 0. Studio cast shadow behind physical die-cast pedal
        g.setColour(juce::Colours::black.withAlpha(0.58f));
        g.fillRoundedRectangle(r.translated(0.0f, 5.0f), 12.0f);

        // 1. Two Photorealistic Chrome 1/4" Top-Mounted Input/Output Jacks protruding above the enclosure
        auto drawTopJack = [&](float cx)
        {
            const float nutW = 26.0f, nutH = 7.0f;
            const float slvW = 18.0f, slvH = 9.0f;
            const float topY = r.getY();

            juce::ColourGradient sg(juce::Colour(0xFFF2F6FA), cx - slvW * 0.5f, topY - nutH - slvH,
                                    juce::Colour(0xFF4C5560), cx + slvW * 0.5f, topY - nutH, false);
            g.setGradientFill(sg);
            g.fillRoundedRectangle(cx - slvW * 0.5f, topY - nutH - slvH + 1.0f, slvW, slvH, 2.0f);
            g.setColour(juce::Colours::black.withAlpha(0.45f));
            for (float ty = topY - nutH - slvH + 3.0f; ty < topY - nutH; ty += 2.4f)
                g.drawHorizontalLine(juce::roundToInt(ty), cx - slvW * 0.48f, cx + slvW * 0.48f);

            juce::ColourGradient ng(juce::Colour(0xFFFFFFFF), cx - nutW * 0.5f, topY - nutH,
                                    juce::Colour(0xFF5A636E), cx + nutW * 0.5f, topY, false);
            g.setGradientFill(ng);
            g.fillRoundedRectangle(cx - nutW * 0.5f, topY - nutH + 1.0f, nutW, nutH, 2.0f);
            g.setColour(juce::Colours::black.withAlpha(0.62f));
            g.drawRoundedRectangle(cx - nutW * 0.5f, topY - nutH + 1.0f, nutW, nutH, 2.0f, 0.9f);
        };
        drawTopJack(r.getX() + r.getWidth() * 0.25f);
        drawTopJack(r.getX() + r.getWidth() * 0.75f);

        // 2. Bespoke Museum-Grade Silkscreen Pedal Faceplate Artwork (edge-to-edge inside beveled chassis)
        {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path clip;
            clip.addRoundedRectangle(r, 12.0f);
            g.reduceClipRegion(clip);

            const auto& artwork = HardwareAssets::getCachedImage(spec.pngFileName);
            if (artwork.isValid())
            {
                g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
                // Frame bottom-right focal illustration inside vertical stompbox cleanly with zero distortion
                g.drawImage(artwork, r, juce::RectanglePlacement::fillDestination | juce::RectanglePlacement::xRight | juce::RectanglePlacement::yBottom);
            }
            else
            {
                g.setColour(spec.lightChassis ? juce::Colour(0xFFECEAE4) : juce::Colour(0xFF282D34));
                g.fillRect(r);
            }

            // Subtle upper legibility scrim behind knob rows (preserves 100% of lower-half artwork vibrancy!)
            juce::ColourGradient topLeg(spec.lightChassis ? juce::Colour(0x30FAF7F0) : juce::Colour(0x4005070A),
                                        0.0f, r.getY(),
                                        juce::Colours::transparentBlack,
                                        0.0f, r.getY() + r.getHeight() * 0.52f, false);
            g.setGradientFill(topLeg);
            g.fillRect(r);

            // Physical die-cast top specular bevel + lower chamfer edge shadow
            juce::ColourGradient topBevel(juce::Colours::white.withAlpha(0.26f), 0.0f, r.getY(),
                                          juce::Colours::transparentWhite, 0.0f, r.getY() + 14.0f, false);
            g.setGradientFill(topBevel);
            g.fillRect(r.withHeight(14.0f));
            juce::ColourGradient botShade(juce::Colours::transparentBlack, 0.0f, r.getBottom() - 22.0f,
                                          juce::Colours::black.withAlpha(0.38f), 0.0f, r.getBottom(), false);
            g.setGradientFill(botShade);
            g.fillRect(r.withTop(r.getBottom() - 22.0f));

            // 4 tiny machined corner enclosure screws
            auto drawScrew = [&](float sx, float sy)
            {
                const float sr = 3.2f;
                juce::ColourGradient sg(juce::Colour(0xFFE5EAEE), sx - sr, sy - sr,
                                        juce::Colour(0xFF474E56), sx + sr, sy + sr, false);
                g.setGradientFill(sg);
                g.fillEllipse(sx - sr, sy - sr, sr * 2.0f, sr * 2.0f);
                g.setColour(juce::Colours::black.withAlpha(0.55f));
                g.drawEllipse(sx - sr, sy - sr, sr * 2.0f, sr * 2.0f, 0.7f);
                g.drawLine(sx - sr * 0.55f, sy - sr * 0.35f, sx + sr * 0.55f, sy + sr * 0.35f, 0.8f);
            };
            drawScrew(r.getX() + 11.0f,     r.getY() + 11.0f);
            drawScrew(r.getRight() - 11.0f, r.getY() + 11.0f);
            drawScrew(r.getX() + 11.0f,     r.getBottom() - 11.0f);
            drawScrew(r.getRight() - 11.0f, r.getBottom() - 11.0f);

            g.setColour(juce::Colours::white.withAlpha(0.24f));
            g.drawRoundedRectangle(r.reduced(1.2f), 11.0f, 1.2f);
            g.setColour(juce::Colours::black.withAlpha(0.80f));
            g.drawRoundedRectangle(r.reduced(0.5f), 12.0f, 1.5f);
        }

        // 3. Sleek Boutique Nameplate Ribbon (crisp typography cleanly framed above the 3PDT footswitch)
        if (brandSlotBounds.getHeight() >= 22)
        {
            auto bArea = brandSlotBounds;
            const bool showSub = bArea.getHeight() >= 36;
            const int ribbonH = showSub ? 38 : 22;
            auto ribbon = bArea.withSizeKeepingCentre(bArea.getWidth() - 10, ribbonH).toFloat();

            g.setColour(spec.lightChassis ? juce::Colour(0xD6F7F4EC) : juce::Colour(0xBA090C11));
            g.fillRoundedRectangle(ribbon, 6.0f);
            g.setColour(spec.inkColour.withAlpha(0.45f));
            g.drawRoundedRectangle(ribbon, 6.0f, 1.0f);

            auto inner = ribbon.toNearestInt().reduced(6, 2);
            auto titleRect = inner.removeFromTop(20);
            g.setFont(juce::Font(juce::FontOptions("Georgia", 15.5f, juce::Font::bold)));
            g.setColour(spec.inkColour.withAlpha(0.98f));
            g.drawFittedText(spec.brandTitle, titleRect, juce::Justification::centred, 1, 0.72f);

            if (showSub)
            {
                const juce::String sub = spec.readDynamicSub ? spec.readDynamicSub() : spec.subTitle;
                g.setFont(assets.makeMonoFont(9.2f, true));
                g.setColour(spec.inkColour.withAlpha(0.82f));
                g.drawFittedText(sub, inner, juce::Justification::centred, 1, 0.72f);
            }
        }

        // Glowing Bezel Status LED
        const bool on = spec.readEnabled ? spec.readEnabled() : true;
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillEllipse(ledBounds.expanded(2.0f).translated(0.8f, 1.2f));
        juce::ColourGradient bz(juce::Colour(0xFFE5EAEE), ledBounds.getX(), ledBounds.getY(),
                                juce::Colour(0xFF454E58), ledBounds.getRight(), ledBounds.getBottom(), false);
        g.setGradientFill(bz);
        g.fillEllipse(ledBounds.expanded(2.0f));
        g.setColour(juce::Colour(0xFF15181C));
        g.fillEllipse(ledBounds.expanded(0.5f));

        if (on)
        {
            g.setColour(spec.ledColour.withAlpha(0.35f));
            g.fillEllipse(ledBounds.expanded(6.5f));
            juce::ColourGradient lg(spec.ledColour.brighter(0.70f), ledBounds.getX() + 2.0f, ledBounds.getY() + 2.0f,
                                    spec.ledColour.darker(0.30f), ledBounds.getRight(), ledBounds.getBottom(), true);
            g.setGradientFill(lg);
            g.fillEllipse(ledBounds);
            g.setColour(juce::Colours::white.withAlpha(0.88f));
            g.fillEllipse(ledBounds.getX() + 2.5f, ledBounds.getY() + 2.0f, 3.2f, 2.5f);
        }
        else
        {
            g.setColour(spec.ledColour.darker(0.82f));
            g.fillEllipse(ledBounds);
        }
    }

private:
    const PixelArtAssets& assets;
    Spec                  spec;
    std::function<void()> onEdited;
    bool                  syncing { false };

    juce::Rectangle<int>   bodyBounds;
    juce::Rectangle<int>   brandSlotBounds;
    juce::Rectangle<float> ledBounds;
    std::vector<std::unique_ptr<StudioHardwareKnob>> knobs;
    std::vector<std::unique_ptr<juce::Label>>        knobLabels;
    ChromeMiniToggle       miniToggle;
    ChromeStompFootswitch  footswitch;
};

/**
 * Phase 1 Visual Pilot: Live Interactive 4-Pedal Boutique Pedalboard Showcase!
 * Displays COMP (Crimson), POG (Vermilion), TS8 DRIVE (Emerald), and MOD (Pearl White)
 * wired 100% live to RigState — zero DSP changes, pure UI showcase!
 */
class BoutiquePedalboardDialog final : public juce::Component, private juce::Timer
{
public:
    BoutiquePedalboardDialog(const PixelArtAssets& artAssets,
                             RigState& state,
                             std::function<void()> onRigEditedCb)
        : assets(artAssets), rigState(state), onRigEdited(std::move(onRigEditedCb))
    {
        // Pedal 1: COMPRESSOR (Bespoke Crimson Rage Forge Anvil Artwork)
        {
            BoutiqueStompboxPedal::Spec s;
            s.pngFileName  = "pedal_art_comp.png";
            s.brandTitle   = "COMPRESSOR";
            s.subTitle     = "DYNA / OTA";
            s.lightChassis = false;
            s.inkColour    = juce::Colour(0xFFFBF0E4);
            s.ledColour    = juce::Colour(0xFFF59E0B);
            s.readDynamicSub = [this]() -> juce::String
            {
                static const char* kComp[4] = { "DYNA / OTA", "OPTICAL", "1176 FET", "VCA STUDIO" };
                return kComp[std::clamp(rigState.compType.load(std::memory_order_relaxed), 0, 3)];
            };
            s.knobs = {
                { "SUST",   0.0, 100.0, 42.0, "%", 0,
                  [this] { return rigState.compSustain.load(std::memory_order_relaxed) * 100.0f; },
                  [this](float v) { rigState.compSustain.store(v * 0.01f, std::memory_order_relaxed); } },
                { "ATTACK", 0.1,  80.0, 18.0, " ms", 1,
                  [this] { return rigState.compAttackMs.load(std::memory_order_relaxed); },
                  [this](float v) { rigState.compAttackMs.store(v, std::memory_order_relaxed); } },
                { "BLEND",  0.0, 100.0, 60.0, "%", 0,
                  [this] { return rigState.compBlend.load(std::memory_order_relaxed) * 100.0f; },
                  [this](float v) { rigState.compBlend.store(v * 0.01f, std::memory_order_relaxed); } },
                { "LEVEL", -12.0, 18.0, 0.0, " dB", 1,
                  [this] { return rigState.compLevelDb.load(std::memory_order_relaxed); },
                  [this](float v) { rigState.compLevelDb.store(v, std::memory_order_relaxed); } }
            };
            s.hasToggle   = true;
            s.toggleLabel = "AUTO REL";
            s.readToggle  = [this] { return rigState.compAutoRelease.load(std::memory_order_relaxed); };
            s.writeToggle = [this](bool v) { rigState.compAutoRelease.store(v, std::memory_order_relaxed); };
            s.readEnabled  = [this] { return rigState.compEnabled.load(std::memory_order_relaxed); };
            s.writeEnabled = [this](bool v) { rigState.compEnabled.store(v, std::memory_order_relaxed); };
            pedals[0] = std::make_unique<BoutiqueStompboxPedal>(assets, std::move(s), onRigEdited);
            addAndMakeVisible(*pedals[0]);
        }

        // Pedal 2: POG OCTAVE (Bespoke Violet Star Prism Artwork)
        {
            BoutiqueStompboxPedal::Spec s;
            s.pngFileName  = "pedal_art_pog.png";
            s.brandTitle   = "POG OCTAVE";
            s.subTitle     = "POLYPHONIC OCTAVE";
            s.lightChassis = false;
            s.inkColour    = juce::Colour(0xFFFBF2FF);
            s.ledColour    = juce::Colour(0xFFE879F9);
            s.knobs = {
                { "SUB",    0.0, 100.0, 35.0, "%", 0,
                  [this] { return rigState.pogSubOct.load(std::memory_order_relaxed) * 100.0f; },
                  [this](float v) { rigState.pogSubOct.store(v * 0.01f, std::memory_order_relaxed); } },
                { "OCT UP", 0.0, 100.0, 45.0, "%", 0,
                  [this] { return rigState.pogOctUp.load(std::memory_order_relaxed) * 100.0f; },
                  [this](float v) { rigState.pogOctUp.store(v * 0.01f, std::memory_order_relaxed); } },
                { "DRY",    0.0, 100.0, 100.0, "%", 0,
                  [this] { return rigState.pogDry.load(std::memory_order_relaxed) * 100.0f; },
                  [this](float v) { rigState.pogDry.store(v * 0.01f, std::memory_order_relaxed); } },
                { "TONE", 1200.0, 12000.0, 5200.0, " Hz", 0,
                  [this] { return rigState.pogToneHz.load(std::memory_order_relaxed); },
                  [this](float v) { rigState.pogToneHz.store(v, std::memory_order_relaxed); } }
            };
            s.hasToggle    = false;
            s.readEnabled  = [this] { return rigState.pogEnabled.load(std::memory_order_relaxed); };
            s.writeEnabled = [this](bool v) { rigState.pogEnabled.store(v, std::memory_order_relaxed); };
            pedals[1] = std::make_unique<BoutiqueStompboxPedal>(assets, std::move(s), onRigEdited);
            addAndMakeVisible(*pedals[1]);
        }

        rebuildDrive();

        // Pedal 4: STEREO MOD (Bespoke Pearl-Ivory Celestial Waves & Swallows Artwork)
        {
            BoutiqueStompboxPedal::Spec s;
            s.pngFileName  = "pedal_art_mod.png";
            s.brandTitle   = "STEREO MOD";
            s.subTitle     = "STEREO CHORUS";
            s.lightChassis = true;
            s.inkColour    = juce::Colour(0xFF10374F);
            s.ledColour    = juce::Colour(0xFF0EA5E9);
            s.readDynamicSub = [this]() -> juce::String
            {
                static const char* kMod[5] = { "STEREO CHORUS", "HARMONIC TREM", "OPTICAL TREM", "MICROPITCH", "PHASER" };
                return kMod[std::clamp(rigState.modMode.load(std::memory_order_relaxed), 0, 4)];
            };
            s.knobs = {
                { "RATE",  0.1, 10.0, 1.4, " Hz", 1,
                  [this] { return rigState.modRateHz.load(std::memory_order_relaxed); },
                  [this](float v) { rigState.modRateHz.store(v, std::memory_order_relaxed); } },
                { "DEPTH", 0.0, 100.0, 55.0, "%", 0,
                  [this] { return rigState.modDepth.load(std::memory_order_relaxed) * 100.0f; },
                  [this](float v) { rigState.modDepth.store(v * 0.01f, std::memory_order_relaxed); } },
                { "TONE",  0.0, 100.0, 62.0, "%", 0,
                  [this] { return rigState.modTone.load(std::memory_order_relaxed) * 100.0f; },
                  [this](float v) { rigState.modTone.store(v * 0.01f, std::memory_order_relaxed); } },
                { "MIX",   0.0, 100.0, 48.0, "%", 0,
                  [this] { return rigState.modMix.load(std::memory_order_relaxed) * 100.0f; },
                  [this](float v) { rigState.modMix.store(v * 0.01f, std::memory_order_relaxed); } }
            };
            s.hasToggle    = true;
            s.toggleLabel  = "BPM SYNC";
            s.readToggle   = [this] { return rigState.modSync.load(std::memory_order_relaxed); };
            s.writeToggle  = [this](bool v) { rigState.modSync.store(v, std::memory_order_relaxed); };
            s.readEnabled  = [this] { return rigState.modEnabled.load(std::memory_order_relaxed); };
            s.writeEnabled = [this](bool v) { rigState.modEnabled.store(v, std::memory_order_relaxed); };
            pedals[3] = std::make_unique<BoutiqueStompboxPedal>(assets, std::move(s), onRigEdited);
            addAndMakeVisible(*pedals[3]);
        }

        setSize(980, 470);
        startTimerHz(15);
    }

    ~BoutiquePedalboardDialog() override { stopTimer(); }

    static void show(const PixelArtAssets& artAssets,
                     RigState& state,
                     juce::Component* parent,
                     std::function<void()> onEdited)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.content.setOwned(new BoutiquePedalboardDialog(artAssets, state, std::move(onEdited)));
        opts.dialogTitle                  = "Rig Dos Lanterna \xE2\x80\x94 Pedais Boutique (Piloto)";
        opts.dialogBackgroundColour       = PixelPalette::bgCanvas;
        opts.escapeKeyTriggersCloseButton = true;
        opts.useNativeTitleBar            = false;
        opts.resizable                    = true;
        opts.componentToCentreAround      = parent;
        if (auto* w = opts.launchAsync())
            w->setResizeLimits(820, 420, 1400, 720);
    }

    void paint(juce::Graphics& g) override
    {
        // Matte black studio pedalboard rail backdrop
        g.fillAll(juce::Colour(0xFF0E1115));

        // Subtle horizontal aluminum pedalboard rail slats behind the stompboxes
        const int railH = 38;
        for (int ry : { 104, 240, 372 })
        {
            if (ry + railH < getHeight())
            {
                juce::ColourGradient rg(juce::Colour(0xFF191E24), 0.0f, static_cast<float>(ry),
                                        juce::Colour(0xFF11151A), 0.0f, static_cast<float>(ry + railH), false);
                g.setGradientFill(rg);
                g.fillRect(16, ry, getWidth() - 32, railH);
                g.setColour(juce::Colours::white.withAlpha(0.05f));
                g.drawHorizontalLine(ry, 16.0f, static_cast<float>(getWidth() - 16));
                g.setColour(juce::Colours::black.withAlpha(0.55f));
                g.drawHorizontalLine(ry + railH - 1, 16.0f, static_cast<float>(getWidth() - 16));
            }
        }

        // Clean top header strip
        auto hdr = getLocalBounds().removeFromTop(38).reduced(18, 6);
        g.setFont(assets.makeFont(16.0f, true));
        g.setColour(LanternUI::mint);
        g.drawText("PEDALBOARD BOUTIQUE  //  PILOTO INTERATIVO (AO VIVO)",
                   hdr.removeFromLeft(hdr.getWidth() * 2 / 3), juce::Justification::centredLeft, true);
        g.setFont(assets.makeFont(12.5f, false));
        g.setColour(PixelPalette::textMuted);
        g.drawText("Clique no footswitch 3PDT ou gire os knobs", hdr, juce::Justification::centredRight, true);
    }

    void resized() override
    {
        auto area = getLocalBounds().withTrimmedTop(40).reduced(18, 12);
        constexpr int kCount = 4;
        const int gap = 14;
        const int cellW = (area.getWidth() - gap * (kCount - 1)) / kCount;
        const int idealH = std::min(area.getHeight(), juce::roundToInt(static_cast<float>(cellW) * 1.50f));
        const int idealW = std::min(cellW, juce::roundToInt(static_cast<float>(idealH) / 1.48f));
        const int totalW = idealW * kCount + gap * (kCount - 1);
        const int startX = area.getCentreX() - totalW / 2;
        const int startY = area.getCentreY() - idealH / 2;

        for (int i = 0; i < kCount; ++i)
            pedals[static_cast<size_t>(i)]->setBounds(startX + i * (idealW + gap), startY, idealW, idealH);
    }

private:
    int displayedDrive = -1;

    void rebuildDrive()
    {
        displayedDrive = rigState.od2Model.load();
        const auto model = OdModel(displayedDrive);
        const auto start = blockSettings::driveStart(model);
        using Knob = BoutiqueStompboxPedal::KnobSpec;
        auto percent = [](const char* name, std::atomic<float>& value, float initial) -> Knob
        {
            return { name, 0, 100, initial, "%", 0, [&value] { return value.load() * 100.f; },
                     [&value](float v) { value.store(v * 0.01f); } };
        };
        auto db = [](const char* name, std::atomic<float>& value, float initial) -> Knob
        {
            return { name, -15, 15, initial, " dB", 1, [&value] { return value.load(); },
                     [&value](float v) { value.store(v); } };
        };

        BoutiqueStompboxPedal::Spec s;
        s.pngFileName = "pedal_art_obsidian.png";
        s.brandTitle = odName(displayedDrive).toUpperCase();
        s.subTitle = "OD 2";
        s.lightChassis = false;
        s.inkColour = juce::Colour(0xFFF0F6FA);
        s.ledColour = PixelPalette::emeraldMint;
        s.hasToggle = true;
        s.toggleLabel = "OD 1 > 2";
        s.readToggle = [this] { return rigState.driveOrderBbFirst.load(); };
        s.writeToggle = [this](bool v) { rigState.driveOrderBbFirst.store(v); };
        if (model == OdModel::Ts8)
        {
            s.pngFileName = "pedal_art_ts8.png";
            s.brandTitle = "TS8 OVERDRIVE";
            s.subTitle = "TUBE SCREAMER";
            s.knobs = { percent("DRIVE", rigState.ts8Drive, start.gain),
                        percent("TONE", rigState.ts8Tone, start.tone),
                        percent("LEVEL", rigState.ts8Level, start.output) };
        }
        else if (model == OdModel::Nam)
        {
            auto& od = rigState.odNam[1];
            s.subTitle = "POST EQ";
            s.knobs = { percent("BASS", od.bass, 50), percent("MID", od.mid, 50),
                        percent("TREBLE", od.treble, 50) };
            s.toggleLabel = "POST EQ";
            s.readToggle = [&od] { return od.eq.load(); };
            s.writeToggle = [&od](bool v) { od.eq.store(v); };
        }
        else
        {
            if (model == OdModel::Bb)
            {
                s.pngFileName = "pedal_art_bb.png";
                s.brandTitle = "BB PREAMP";
                s.lightChassis = true;
                s.inkColour = juce::Colour(0xFF1E1308);
                s.ledColour = juce::Colour(0xFFF59E0B);
            }
            s.knobs = { percent("GAIN", rigState.od2BbGain, start.gain),
                        percent("VOLUME", rigState.od2BbVolume, start.output),
                        db("BASS", rigState.od2BbBassDb, start.bass),
                        db("TREBLE", rigState.od2BbTrebleDb, start.treble) };
        }
        s.readEnabled = [this] { return rigState.ts8Enabled.load(); };
        s.writeEnabled = [this](bool v) { rigState.ts8Enabled.store(v); };
        pedals[2] = std::make_unique<BoutiqueStompboxPedal>(assets, std::move(s), onRigEdited);
        addAndMakeVisible(*pedals[2]);
    }

    void timerCallback() override
    {
        if (displayedDrive != rigState.od2Model.load())
        {
            rebuildDrive();
            resized();
        }
        for (auto& p : pedals)
            if (p != nullptr)
                p->syncFromRig();
    }

    const PixelArtAssets& assets;
    RigState&             rigState;
    std::function<void()> onRigEdited;
    std::array<std::unique_ptr<BoutiqueStompboxPedal>, 4> pedals;
};

} // namespace worship
