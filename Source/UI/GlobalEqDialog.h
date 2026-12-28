#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include "Audio/RigState.h"
#include "DSP/GlobalOutputEq.h"
#include "UI/PixelArtAssets.h"

namespace worship
{

/**
 * High-Bit Pixel Art Global Output EQ Console (PHONES vs. PA / FOH).
 *
 * - Completely preset-independent: saved directly to global_settings.json!
 * - Renders a razor-sharp 2px macro-pixel frequency response curve (20 Hz .. 20 kHz)
 *   with ZERO anti-aliased blur, updating live as you move any band or toggle profile.
 */
class GlobalEqDialog final : public juce::Component, private juce::Timer
{
public:
    GlobalEqDialog(const PixelArtAssets& artAssets,
                   GlobalOutputEq& eq,
                   RigState& state,
                   std::function<void()> onEqChangedCb)
        : assets(artAssets), globalEq(eq), rigState(state), onChanged(std::move(onEqChangedCb))
    {
        titleLabel.setText("Global Output EQ (Preset-Independent)", juce::dontSendNotification);
        titleLabel.setFont(juce::FontOptions(18.0f, juce::Font::bold));
        titleLabel.setColour(juce::Label::textColourId, PixelPalette::inputCyan);
        addAndMakeVisible(titleLabel);

        subLabel.setText("Saved in global_settings.json  |  Instant Headphones / PA switch",
                         juce::dontSendNotification);
        subLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        subLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
        addAndMakeVisible(subLabel);

        phonesBtn.setTooltip("Select the Headphones global output EQ & stereo width profile.");
        paBtn.setTooltip("Select the PA / FOH global output EQ & stereo width profile.");
        phonesBtn.onClick = [this] { selectProfileAndSync(0); };
        paBtn.onClick     = [this] { selectProfileAndSync(1); };
        addAndMakeVisible(phonesBtn);
        addAndMakeVisible(paBtn);

        bypassBtn.setClickingTogglesState(true);
        bypassBtn.setTooltip("Bypass or engage the global output EQ bands (stereo width remains active).");
        bypassBtn.onClick = [this]
        {
            rigState.globalEqBypass.store(!bypassBtn.getToggleState(), std::memory_order_relaxed);
            globalEq.saveToDisk(rigState);
            syncControlsFromState();
            if (onChanged) onChanged();
        };
        addAndMakeVisible(bypassBtn);

        resetBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF3A2234));
        resetBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
        resetBtn.setTooltip("Reset all EQ bands in the active output profile back to flat defaults.");
        resetBtn.onClick = [this]
        {
            const int prof = rigState.globalEqProfile.load(std::memory_order_relaxed);
            globalEq.resetProfileToDefault(prof, rigState);
            syncControlsFromState();
            if (onChanged) onChanged();
        };
        addAndMakeVisible(resetBtn);

        auto setupBand = [this](BandUi& b, const juce::String& lbl, double minV, double maxV, double step, double defV)
        {
            b.name.setText(lbl, juce::dontSendNotification);
            b.name.setFont(juce::FontOptions(8.5f, juce::Font::bold));
            b.name.setColour(juce::Label::textColourId, PixelPalette::textPrimary);
            b.name.setJustificationType(juce::Justification::centred);
            addAndMakeVisible(b.name);

            b.slider.setSliderStyle(juce::Slider::LinearVertical);
            b.slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            b.slider.setRange(minV, maxV, step);
            b.slider.setDoubleClickReturnValue(true, defV);
            addAndMakeVisible(b.slider);

            b.val.setFont(juce::FontOptions(13.5f, juce::Font::bold));
            b.val.getProperties().set("mono", true);
            b.val.setColour(juce::Label::textColourId, PixelPalette::textGold);
            b.val.setJustificationType(juce::Justification::centred);
            addAndMakeVisible(b.val);
        };

        setupBand(bHpf, "HPF",     20.0,   150.0,  1.0,   40.0);
        setupBand(bLo,  "LOW 100", -12.0,   12.0,  0.5,    0.0);
        setupBand(bLm,  "LM 350",  -12.0,   12.0,  0.5,    0.0);
        setupBand(bHm,  "HM 2.8K", -12.0,   12.0,  0.5,    0.0);
        setupBand(bHi,  "HI 7.5K", -12.0,   12.0,  0.5,    0.0);
        setupBand(bLpf, "LPF",    5000.0, 20000.0, 100.0, 18000.0);

        auto onBandEdited = [this]
        {
            rigState.globalEqHpfHz.store(static_cast<float>(bHpf.slider.getValue()), std::memory_order_relaxed);
            rigState.globalEqLowShelfDb.store(static_cast<float>(bLo.slider.getValue()), std::memory_order_relaxed);
            rigState.globalEqLowMidDb.store(static_cast<float>(bLm.slider.getValue()), std::memory_order_relaxed);
            rigState.globalEqHighMidDb.store(static_cast<float>(bHm.slider.getValue()), std::memory_order_relaxed);
            rigState.globalEqHighShelfDb.store(static_cast<float>(bHi.slider.getValue()), std::memory_order_relaxed);
            rigState.globalEqLpfHz.store(static_cast<float>(bLpf.slider.getValue()), std::memory_order_relaxed);
            globalEq.syncActiveProfileFromState(rigState);
            updateBandLabels();
            repaint(graphBounds);
            if (onChanged) onChanged();
        };

        auto onDragEndSave = [this]
        {
            globalEq.syncActiveProfileFromState(rigState);
            globalEq.saveToDisk(rigState);
        };

        for (auto* band : { &bHpf, &bLo, &bLm, &bHm, &bHi, &bLpf })
        {
            band->slider.onValueChange = onBandEdited;
            band->slider.onDragEnd     = onDragEndSave;
        }

        widthSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        widthSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 64, 24);
        widthSlider.setRange(0, 200, 1);
        widthSlider.setTextValueSuffix(" %");
        widthSlider.setDoubleClickReturnValue(true, 100);
        widthSlider.setTooltip("0% mono, 100% original, 200% double side gain. Saved per output profile.");
        widthSlider.onValueChange = [this]
        {
            rigState.stereoWidth.store(float(widthSlider.getValue() * .01));
            globalEq.syncActiveProfileFromState(rigState);
        };
        widthSlider.onDragEnd = onDragEndSave;
        addAndMakeVisible(widthSlider);
        monoButton.setClickingTogglesState(true);
        monoButton.setColour(juce::TextButton::buttonOnColourId, PixelPalette::textGold);
        monoButton.setColour(juce::TextButton::textColourOnId, PixelPalette::outlineDark);
        monoButton.setTooltip("Listen to (L + R) / 2 on the main output. Closing this window restores stereo.");
        monoButton.onClick = [this] { rigState.monoCheck.store(monoButton.getToggleState()); };
        addAndMakeVisible(monoButton);
        syncControlsFromState();
        setSize(720, 592);
        startTimerHz(15);
    }

    ~GlobalEqDialog() override
    {
        stopTimer();
        rigState.monoCheck.store(false);
        globalEq.syncActiveProfileFromState(rigState);
        globalEq.saveToDisk(rigState);
    }

    static void show(const PixelArtAssets& artAssets,
                     GlobalOutputEq& eq,
                     RigState& state,
                     juce::Component* parent,
                     std::function<void()> onEqChangedCb)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.dialogTitle = "Rig Dos Lanterna - Global Output EQ (PHONES / PA)";
        opts.dialogBackgroundColour = PixelPalette::bgCanvas;
        opts.content.setOwned(new GlobalEqDialog(artAssets, eq, state, std::move(onEqChangedCb)));
        opts.componentToCentreAround = parent;
        opts.useNativeTitleBar = false;
        opts.resizable = false;
        opts.launchAsync();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(PixelPalette::bgCanvas);
        PixelArtAssets::drawPixelFrame(g, getLocalBounds().reduced(8),
                                       PixelPalette::panelBody, PixelPalette::outlineDark,
                                       PixelPalette::bevelLight, PixelPalette::bevelShadow, false);
        PixelArtAssets::drawPixelBlit(g, assets.getOutputCoreIcon(), 18, 15, 2);

        drawPixelResponseGraph(g);
        auto area = monitorBounds;
        auto controls = area.removeFromTop(34);
        g.setFont(juce::FontOptions(13.f, juce::Font::bold));
        g.setColour(PixelPalette::inputCyan);
        g.drawText(rigState.namReferenceActive.load() ? "NAM REF" : "WIDTH", controls.removeFromLeft(74),
                   juce::Justification::centredLeft);
        const float corr = rigState.stereoCorrelation.load();
        g.setColour(corr >= -1 && corr < 0 ? PixelPalette::textGold : PixelPalette::textPrimary);
        g.drawText(juce::String("CORR  ") + (corr < -1 ? juce::String("--") : juce::String(corr, 2)),
                   controls.removeFromRight(115), juce::Justification::centredRight);
        area.removeFromTop(6);
        const char* names[] = { "MONO SUM", "< 200 Hz", "200 Hz - 3 kHz", "> 3 kHz" };
        const int cellWidth = area.getWidth() / 4;
        for (int i = 0; i < 4; ++i)
        {
            auto cell = area.removeFromLeft(cellWidth).reduced(3, 0);
            const float db = rigState.monoLossDb[i].load();
            g.setColour(PixelPalette::panelWell);
            g.fillRoundedRectangle(cell.toFloat(), 5.f);
            g.setColour(PixelPalette::textMuted);
            g.drawFittedText(names[i], cell.removeFromTop(19).reduced(2, 0), juce::Justification::centred, 1, 0.72f);
            g.setColour(db <= -6 ? juce::Colour(0xffff937b) : db < -3.1f ? PixelPalette::textGold : PixelPalette::inputCyan);
            g.drawFittedText(db > 0 ? juce::String("--") : juce::String(db > -.05f ? 0.f : db, 1) + " dB",
                             cell.removeFromTop(19).reduced(2, 0), juce::Justification::centred, 1, 0.72f);
            if (db <= 0)
            {
                cell = cell.reduced(8, 2);
                g.fillRect(cell.removeFromLeft(juce::roundToInt(cell.getWidth() * std::max(0.f, 1.f + db / 18.f))));
            }
        }
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(18);
        monitorBounds = b.removeFromBottom(86);
        b.removeFromBottom(10);
        auto row = monitorBounds.withHeight(34);
        row.removeFromLeft(74);
        row.removeFromRight(115);
        monoButton.setBounds(row.removeFromRight(135).reduced(2));
        widthSlider.setBounds(row.reduced(4, 1));
        auto hdr = b.removeFromTop(36);
        hdr.removeFromLeft(40);
        titleLabel.setBounds(hdr.removeFromTop(20));
        subLabel.setBounds(hdr);

        b.removeFromTop(8);
        auto bar = b.removeFromTop(28);
        phonesBtn.setBounds(bar.removeFromLeft(130));
        bar.removeFromLeft(6);
        paBtn.setBounds(bar.removeFromLeft(130));
        bar.removeFromLeft(14);
        bypassBtn.setBounds(bar.removeFromLeft(110));
        resetBtn.setBounds(bar.removeFromRight(136));

        b.removeFromTop(10);
        graphBounds = b.removeFromTop(168);

        b.removeFromTop(12);
        const int colW = b.getWidth() / 6;
        BandUi* bands[6] = { &bHpf, &bLo, &bLm, &bHm, &bHi, &bLpf };
        for (int i = 0; i < 6; ++i)
        {
            auto col = (i < 5) ? b.removeFromLeft(colW) : b;
            bands[i]->name.setBounds(col.removeFromTop(18));
            bands[i]->val.setBounds(col.removeFromBottom(18));
            bands[i]->slider.setBounds(col.reduced(16, 4));
        }
    }

private:
    struct BandUi
    {
        juce::Label  name;
        juce::Slider slider;
        juce::Label  val;
    };

    void selectProfileAndSync(int profileIdx)
    {
        globalEq.syncActiveProfileFromState(rigState);
        globalEq.selectProfile(profileIdx, rigState);
        globalEq.saveToDisk(rigState);
        syncControlsFromState();
        if (onChanged) onChanged();
    }

    void syncControlsFromState()
    {
        widthSlider.setValue(rigState.stereoWidth.load() * 100., juce::dontSendNotification);
        const int  prof   = std::clamp(rigState.globalEqProfile.load(std::memory_order_relaxed), 0, 1);
        const bool reference = rigState.namReferenceActive.load();
        bypassBtn.setEnabled(!reference);
        const bool active = !reference && !rigState.globalEqBypass.load(std::memory_order_relaxed);

        const auto profAccent = (prof == 0) ? PixelPalette::inputCyan : PixelPalette::bbGold;
        phonesBtn.setColour(juce::TextButton::buttonColourId, prof == 0 ? PixelPalette::inputCyan : juce::Colour(0xFF1F2742));
        phonesBtn.setColour(juce::TextButton::textColourOffId, prof == 0 ? PixelPalette::outlineDark : PixelPalette::textMuted);
        paBtn.setColour(juce::TextButton::buttonColourId, prof == 1 ? PixelPalette::bbGold : juce::Colour(0xFF1F2742));
        paBtn.setColour(juce::TextButton::textColourOffId, prof == 1 ? PixelPalette::outlineDark : PixelPalette::textMuted);

        bypassBtn.setToggleState(active, juce::dontSendNotification);
        bypassBtn.setButtonText(reference ? "NAM REF" : active ? "EQ: ACTIVE" : "EQ: BYPASS");
        bypassBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF282238));
        bypassBtn.setColour(juce::TextButton::buttonOnColourId, PixelPalette::ts8Emerald);
        bypassBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textMuted);
        bypassBtn.setColour(juce::TextButton::textColourOnId, PixelPalette::outlineDark);

        const auto defP = (prof == 0) ? GlobalOutputEq::makeDefaultPhonesProfile() : GlobalOutputEq::makeDefaultPaProfile();
        bHpf.slider.setDoubleClickReturnValue(true, defP.hpfHz);
        bLpf.slider.setDoubleClickReturnValue(true, defP.lpfHz);

        bHpf.slider.setValue(rigState.globalEqHpfHz.load(std::memory_order_relaxed), juce::dontSendNotification);
        bLo.slider.setValue(rigState.globalEqLowShelfDb.load(std::memory_order_relaxed), juce::dontSendNotification);
        bLm.slider.setValue(rigState.globalEqLowMidDb.load(std::memory_order_relaxed), juce::dontSendNotification);
        bHm.slider.setValue(rigState.globalEqHighMidDb.load(std::memory_order_relaxed), juce::dontSendNotification);
        bHi.slider.setValue(rigState.globalEqHighShelfDb.load(std::memory_order_relaxed), juce::dontSendNotification);
        bLpf.slider.setValue(rigState.globalEqLpfHz.load(std::memory_order_relaxed), juce::dontSendNotification);

        for (auto* band : { &bHpf, &bLo, &bLm, &bHm, &bHi, &bLpf })
            band->slider.setColour(juce::Slider::trackColourId, profAccent);

        updateBandLabels();
        repaint();
    }

    void updateBandLabels()
    {
        auto fmtDb = [](double d) -> juce::String
        {
            return (d > 0.05 ? "+" : "") + juce::String(d, 1) + "dB";
        };
        bHpf.val.setText(juce::String(juce::roundToInt(bHpf.slider.getValue())) + "Hz", juce::dontSendNotification);
        bLo.val.setText(fmtDb(bLo.slider.getValue()), juce::dontSendNotification);
        bLm.val.setText(fmtDb(bLm.slider.getValue()), juce::dontSendNotification);
        bHm.val.setText(fmtDb(bHm.slider.getValue()), juce::dontSendNotification);
        bHi.val.setText(fmtDb(bHi.slider.getValue()), juce::dontSendNotification);
        bLpf.val.setText(juce::String(bLpf.slider.getValue() / 1000.0, 1) + "k", juce::dontSendNotification);
    }

    void drawPixelResponseGraph(juce::Graphics& g) const
    {
        if (graphBounds.isEmpty())
            return;

        PixelArtAssets::drawPixelFrame(g, graphBounds,
                                       PixelPalette::panelWell, PixelPalette::outlineDark,
                                       PixelPalette::bevelLight, PixelPalette::bevelShadow, false);

        const auto inner = graphBounds.reduced(8, 8);
        const int ix = inner.getX();
        const int iy = inner.getY();
        const int iw = inner.getWidth();
        const int ih = inner.getHeight();
        if (iw < 20 || ih < 20)
            return;

        constexpr double kMinHz = 20.0;
        constexpr double kMaxHz = 20000.0;
        const double logSpan = std::log10(kMaxHz / kMinHz);

        auto freqToX = [&](double hz) noexcept -> int
        {
            const double norm = std::log10(std::clamp(hz, kMinHz, kMaxHz) / kMinHz) / logSpan;
            return ix + ((static_cast<int>(std::round(norm * iw)) / 2) * 2);
        };
        auto dbToY = [&](float db) noexcept -> int
        {
            const float norm = (15.0f - std::clamp(db, -15.0f, 15.0f)) / 30.0f;
            return iy + ((static_cast<int>(std::round(norm * ih)) / 2) * 2);
        };

        // Crisp 2px pixel gridlines
        const int zeroY = dbToY(0.0f);
        for (float dbLine : { 12.0f, 6.0f, 0.0f, -6.0f, -12.0f })
        {
            const int gy = dbToY(dbLine);
            g.setColour(std::abs(dbLine) < 0.1f ? juce::Colour(0xFF364572) : juce::Colour(0xFF1B233D));
            g.fillRect(ix, gy, iw, (std::abs(dbLine) < 0.1f) ? 2 : 1);
        }

        const double sr = std::max(44100.0, rigState.sampleRate.load(std::memory_order_relaxed));
        static constexpr double kFreqMarks[5] = { 100.0, 350.0, 1000.0, 2800.0, 7500.0 };
        static const char*      kFreqLbls[5]  = { "100", "350", "1k",   "2.8k", "7.5k" };
        g.setFont(assets.makeMonoFont(12.5f, true));
        for (int i = 0; i < 5; ++i)
        {
            const int gx = freqToX(kFreqMarks[i]);
            g.setColour(juce::Colour(0xFF1E2744));
            g.fillRect(gx, iy, 1, ih);
            g.setColour(PixelPalette::textSecondary);
            g.drawText(kFreqLbls[i], gx + 3, iy + ih - 16, 44, 15, juce::Justification::centredLeft);
        }

        GlobalEqProfileData prof;
        prof.hpfHz       = rigState.globalEqHpfHz.load(std::memory_order_relaxed);
        prof.lowShelfDb  = rigState.globalEqLowShelfDb.load(std::memory_order_relaxed);
        prof.lowMidDb    = rigState.globalEqLowMidDb.load(std::memory_order_relaxed);
        prof.highMidDb   = rigState.globalEqHighMidDb.load(std::memory_order_relaxed);
        prof.highShelfDb = rigState.globalEqHighShelfDb.load(std::memory_order_relaxed);
        prof.lpfHz       = rigState.globalEqLpfHz.load(std::memory_order_relaxed);

        const bool bypassed = rigState.namReferenceActive.load() || rigState.globalEqBypass.load(std::memory_order_relaxed);
        const int  profIdx  = rigState.globalEqProfile.load(std::memory_order_relaxed);
        const auto lineCol  = bypassed
            ? PixelPalette::textMuted.withAlpha(0.55f)
            : (profIdx == 0 ? PixelPalette::inputCyan : PixelPalette::bbGold);
        const auto fillCol  = lineCol.withAlpha(bypassed ? 0.08f : 0.22f);

        // Plot 2px stepped macro-pixel curve (ZERO soft anti-aliasing!)
        int prevY = zeroY;
        for (int px = 0; px < iw; px += 2)
        {
            const double norm = static_cast<double>(px) / static_cast<double>(std::max(1, iw));
            const double hz   = kMinHz * std::pow(10.0, norm * logSpan);
            const float  db   = bypassed ? 0.0f : GlobalOutputEq::computeMagnitudeDb(prof, sr, hz);
            const int    cy   = dbToY(db);

            // Vertical fill towards 0 dB axis
            const int topY = std::min(cy, zeroY);
            const int botY = std::max(cy, zeroY);
            g.setColour(fillCol);
            g.fillRect(ix + px, topY, 2, std::max(2, botY - topY));

            // Connect vertical jumps cleanly on 2px pixel steps
            g.setColour(lineCol);
            if (px > 0 && std::abs(cy - prevY) > 2)
            {
                const int jTop = std::min(cy, prevY);
                const int jBot = std::max(cy, prevY);
                g.fillRect(ix + px, jTop, 2, jBot - jTop + 2);
            }
            g.fillRect(ix + px, cy, 2, 2);
            prevY = cy;
        }

        // Draw 4x4 pixel nodes on the 4 EQ band frequencies
        if (!bypassed)
        {
            const std::pair<double, float> nodes[4] = {
                { 100.0,  prof.lowShelfDb },
                { 350.0,  prof.lowMidDb },
                { 2800.0, prof.highMidDb },
                { 7500.0, prof.highShelfDb }
            };
            for (const auto& [fHz, bandDb] : nodes)
            {
                const int nx = freqToX(fHz);
                const int ny = dbToY(GlobalOutputEq::computeMagnitudeDb(prof, sr, fHz));
                (void) bandDb;
                g.setColour(PixelPalette::outlineDark);
                g.fillRect(nx - 3, ny - 3, 8, 8);
                g.setColour(PixelPalette::textPrimary);
                g.fillRect(nx - 1, ny - 1, 4, 4);
            }
        }

        // Badge in top-right of graph
        g.setFont(assets.makeFont(14.0f, true));
        g.setColour(lineCol);
        g.drawText(bypassed ? "Bypassed (Flat)" : (profIdx == 0 ? "Profile: Phones" : "Profile: PA / FOH"),
                   inner.getRight() - 180, iy + 2, 176, 18, juce::Justification::centredRight);
    }

    const PixelArtAssets& assets;
    GlobalOutputEq&       globalEq;
    RigState&             rigState;
    std::function<void()> onChanged;

    juce::Label titleLabel;
    juce::Label subLabel;
    void timerCallback() override
    {
        widthSlider.setEnabled(!rigState.namReferenceActive.load());
        if (!widthSlider.isMouseButtonDown() && !widthSlider.hasKeyboardFocus(true))
            widthSlider.setValue(rigState.stereoWidth.load() * 100., juce::dontSendNotification);
        monoButton.setToggleState(rigState.monoCheck.load(), juce::dontSendNotification);
        repaint(monitorBounds);
    }
    juce::Rectangle<int> monitorBounds;
    juce::Slider widthSlider;
    juce::TextButton monoButton { "MONO CHECK" };
    juce::TextButton phonesBtn { "PHONES" };
    juce::TextButton paBtn     { "PA / FOH" };
    juce::TextButton bypassBtn { "EQ: ACTIVE" };
    juce::TextButton resetBtn  { "RESET PROFILE" };
    juce::Rectangle<int> graphBounds;

    BandUi bHpf, bLo, bLm, bHm, bHi, bLpf;
};

} // namespace worship
