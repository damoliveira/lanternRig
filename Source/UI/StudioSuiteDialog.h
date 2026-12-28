#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <functional>
#include "DSP/WorshipMetronome.h"
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"
#include "UI/BpmField.h"

namespace worship
{

class StudioSuiteDialog final : public juce::Component,
                                private juce::Timer
{
public:
    StudioSuiteDialog(const PixelArtAssets& artAssets, RigState& state, std::function<void(float)> setBpm)
        : assets(artAssets), rigState(state), metroBpmBadge(state)
    {
        metroBpmBadge.onApply = std::move(setBpm);
        // Panel 3: BPM-Synced Practice Metronome
        // ---------------------------------------------------------------------
        metroToggleBtn.setWantsKeyboardFocus(false);
        metroToggleBtn.setTooltip("Toggle BPM-Synced Metronome [Key: M]");
        metroToggleBtn.onClick = [this]
        {
            const bool next = !rigState.metroEnabled.load(std::memory_order_relaxed);
            rigState.metroEnabled.store(next, std::memory_order_relaxed);
            syncAll();
        };
        addAndMakeVisible(metroToggleBtn);

        metroBpmBadge.setFont(juce::FontOptions(17.5f, juce::Font::bold));
        metroBpmBadge.getProperties().set("mono", true);
        metroBpmBadge.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
        metroBpmBadge.setColour(juce::Label::textColourId, PixelPalette::delayNeon);
        metroBpmBadge.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(metroBpmBadge);

        metroTimeSigBox.addItem("4/4", 1);
        metroTimeSigBox.addItem("3/4", 2);
        metroTimeSigBox.addItem("6/8", 3);
        metroTimeSigBox.addItem("2/4", 4);
        metroTimeSigBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
        metroTimeSigBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
        metroTimeSigBox.setTooltip("Metronome time signature (beats per bar).");
        metroTimeSigBox.onChange = [this] { rigState.metroTimeSig.store(std::clamp(metroTimeSigBox.getSelectedId() - 1, 0, 3), std::memory_order_relaxed); };
        addAndMakeVisible(metroTimeSigBox);

        metroSubdivBox.addItem("1/4", 1);
        metroSubdivBox.addItem("1/8", 2);
        metroSubdivBox.addItem("Dot 1/8", 3);
        metroSubdivBox.addItem("Triplets", 4);
        metroSubdivBox.addItem("1/16", 5);
        metroSubdivBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
        metroSubdivBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
        metroSubdivBox.setTooltip("Click rhythmic subdivision synced to Master BPM.");
        metroSubdivBox.onChange = [this] { rigState.metroSubdiv.store(std::clamp(metroSubdivBox.getSelectedId() - 1, 0, 4), std::memory_order_relaxed); };
        addAndMakeVisible(metroSubdivBox);

        metroSoundBox.addItem("Woodblock", 1);
        metroSoundBox.addItem("Digital", 2);
        metroSoundBox.addItem("Shaker / Hat", 3);
        metroSoundBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
        metroSoundBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
        metroSoundBox.setTooltip("Select metronome click timbre.");
        metroSoundBox.onChange = [this] { rigState.metroSound.store(std::clamp(metroSoundBox.getSelectedId() - 1, 0, 2), std::memory_order_relaxed); };
        addAndMakeVisible(metroSoundBox);

        metroAccentBtn.setWantsKeyboardFocus(false);
        metroAccentBtn.setColour(juce::ToggleButton::tickColourId, PixelPalette::textGold);
        metroAccentBtn.setTooltip("Emphasize beat 1 of each bar with a higher accent click.");
        metroAccentBtn.onClick = [this] { rigState.metroAccentBeat1.store(metroAccentBtn.getToggleState(), std::memory_order_relaxed); };
        addAndMakeVisible(metroAccentBtn);

        setupHorizSlider(metroSwingSlider, metroSwingName, metroSwingVal, "Swing", 50.0, 67.0, 1.0, 50.0, PixelPalette::wahLime,
                         [this](float v)
                         {
                             rigState.metroSwingPercent.store(v, std::memory_order_relaxed);
                             const int iv = juce::roundToInt(v);
                             const char* tag = (iv <= 51) ? " STR" : (iv >= 64 ? " SHF" : " GRV");
                             metroSwingVal.setText(juce::String(iv) + "%" + tag, juce::dontSendNotification);
                         });
        metroSwingSlider.setTooltip("Gospel-Funk Groove Swing (50% Straight -> 58% Funk Pocket -> 67% Triplet Shuffle, applies to 1/8 & 1/16)");

        setupHorizSlider(metroVolSlider, metroVolName, metroVolVal, "Click Vol", -36.0, 0.0, 0.5, -8.0, PixelPalette::delayNeon,
                         [this](float v)
                         {
                             rigState.metroVolumeDb.store(v, std::memory_order_relaxed);
                             metroVolVal.setText(juce::String(v, 1) + " dB", juce::dontSendNotification);
                         });
        metroVolSlider.setTooltip("Metronome click output volume (-36 dB to 0 dB). Double-click to reset.");

        syncAll();
        startTimerHz(20);
        setSize(370, 338);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(PixelPalette::bgCanvas);

        drawPanel(g, metroBounds,  "Synced Metronome", PixelPalette::delayTeal, &assets.getMetronomeGemIcon(), juce::Colours::white);

        // Draw Metronome Pixel Beat LEDs (1..beatsPerBar)
        if (!metroLedsBounds.isEmpty())
        {
            const auto sig = static_cast<MetroTimeSig>(std::clamp(rigState.metroTimeSig.load(std::memory_order_relaxed), 0, 3));
            const int beats = WorshipMetronome::getBeatsPerBar(sig);
            const bool on = rigState.metroEnabled.load(std::memory_order_relaxed);
            const int curBeat = rigState.metroCurrentBeat.load(std::memory_order_relaxed);
            const float pulse = rigState.metroBeatPulse.load(std::memory_order_relaxed);

            const int gap = 6;
            const int ledW = (metroLedsBounds.getWidth() - (beats - 1) * gap) / beats;
            for (int b = 0; b < beats; ++b)
            {
                auto r = juce::Rectangle<int>(metroLedsBounds.getX() + b * (ledW + gap),
                                              metroLedsBounds.getY(), ledW, metroLedsBounds.getHeight());
                const bool lit = on && (curBeat == b) && (pulse > 0.12f);
                const auto litCol = (b == 0) ? PixelPalette::textGold : PixelPalette::emeraldWill;
                const auto fill = lit ? LanternUI::deepTint.interpolatedWith(litCol, pulse) : PixelPalette::panelWell;
                PixelArtAssets::drawPixelFrame(g, r, fill, PixelPalette::outlineDark,
                                               lit ? litCol : PixelPalette::bevelLight, PixelPalette::bevelShadow, false);
                g.setFont(assets.makeMonoFont(15.0f, true));
                g.setColour(lit ? PixelPalette::textDarkInk : PixelPalette::textSecondary);
                g.drawText(juce::String(b + 1), r, juce::Justification::centred, false);
            }
        }
    }

    void resized() override
    {
        metroBounds = getLocalBounds().reduced(8);
        auto ma = metroBounds.reduced(10, 10);
        ma.removeFromTop(38);
        auto mTop = ma.removeFromTop(42);
        metroToggleBtn.setBounds(mTop.removeFromLeft(static_cast<int>(mTop.getWidth() * 0.56f)));
        mTop.removeFromLeft(6);
        metroBpmBadge.setBounds(mTop);
        ma.removeFromTop(10);
        metroLedsBounds = ma.removeFromTop(40);
        ma.removeFromTop(12);
        auto mSigRow = ma.removeFromTop(30);
        metroTimeSigBox.setBounds(mSigRow.removeFromLeft(mSigRow.getWidth() / 2 - 3));
        mSigRow.removeFromLeft(6);
        metroSubdivBox.setBounds(mSigRow);
        ma.removeFromTop(8);
        metroSoundBox.setBounds(ma.removeFromTop(30));
        ma.removeFromTop(8);
        metroAccentBtn.setBounds(ma.removeFromTop(26));
        ma.removeFromTop(8);
        layoutSliderRow(ma.removeFromTop(28), metroSwingName, metroSwingSlider, metroSwingVal, 62, 74);
        ma.removeFromTop(8);
        layoutSliderRow(ma.removeFromTop(28), metroVolName, metroVolSlider, metroVolVal, 78, 62);
    }

private:
    void drawPanel(juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& title,
                   juce::Colour accent, const juce::Image* icon, juce::Colour iconTint) const
    {
        PixelArtAssets::drawPixelFrame(g, bounds, PixelPalette::panelBody, PixelPalette::outlineDark,
                                       accent.interpolatedWith(PixelPalette::bevelLight, 0.5f), PixelPalette::bevelShadow, true);
        auto hdr = juce::Rectangle<int>(bounds.getX() + 4, bounds.getY() + 4, bounds.getWidth() - 8, 34);
        PixelArtAssets::drawBayerDitherBar(g, hdr, accent.darker(0.45f), PixelPalette::bgHudBar, 2);
        g.setColour(accent);
        g.fillRect(hdr.getX(), hdr.getBottom(), hdr.getWidth(), 2);

        int tx = hdr.getX() + 8;
        if (icon != nullptr && icon->isValid())
        {
            PixelArtAssets::drawPixelBlit(g, *icon, hdr.getX() + 4, hdr.getY() + 1, 2, iconTint);
            tx += 38;
        }
        g.setFont(assets.makeFont(16.5f, true));
        auto tr = juce::Rectangle<int>(tx, hdr.getY(), hdr.getRight() - tx - 6, hdr.getHeight());
        g.setColour(PixelPalette::textShadow);
        g.drawFittedText(title, tr.translated(1, 1), juce::Justification::centredLeft, 1, 0.75f);
        g.setColour(PixelPalette::textPrimary);
        g.drawFittedText(title, tr, juce::Justification::centredLeft, 1, 0.75f);
    }

    void setupHorizSlider(juce::Slider& s, juce::Label& n, juce::Label& v, const juce::String& name,
                          double minV, double maxV, double step, double defV, juce::Colour col,
                          std::function<void(float)> onCh)
    {
        n.setText(name, juce::dontSendNotification);
        n.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        n.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
        addAndMakeVisible(n);

        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setRange(minV, maxV, step);
        s.setValue(defV, juce::dontSendNotification);
        s.setDoubleClickReturnValue(true, defV);
        s.setColour(juce::Slider::trackColourId, col);
        s.onValueChange = [&s, cb = std::move(onCh)] { cb(static_cast<float>(s.getValue())); };
        addAndMakeVisible(s);

        v.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        v.getProperties().set("mono", true);
        v.setColour(juce::Label::textColourId, col);
        v.setJustificationType(juce::Justification::centredRight);
        addAndMakeVisible(v);
    }

    static void layoutSliderRow(juce::Rectangle<int> row, juce::Label& n, juce::Slider& s, juce::Label& v,
                                int nameW = 84, int valW = 64)
    {
        n.setBounds(row.removeFromLeft(nameW));
        v.setBounds(row.removeFromRight(valW));
        s.setBounds(row);
    }

    void syncAll()
    {
        const bool mOn = rigState.metroEnabled.load(std::memory_order_relaxed);
        metroToggleBtn.setButtonText(mOn ? "Click: ON [M]" : "Click: OFF [M]");
        metroToggleBtn.setColour(juce::TextButton::buttonColourId, mOn ? PixelPalette::delayTeal : juce::Colour(0xFF132720));
        metroBpmBadge.refresh();
        metroTimeSigBox.setSelectedId(rigState.metroTimeSig.load(std::memory_order_relaxed) + 1, juce::dontSendNotification);
        metroSubdivBox.setSelectedId(rigState.metroSubdiv.load(std::memory_order_relaxed) + 1, juce::dontSendNotification);
        metroSoundBox.setSelectedId(rigState.metroSound.load(std::memory_order_relaxed) + 1, juce::dontSendNotification);
        metroAccentBtn.setToggleState(rigState.metroAccentBeat1.load(std::memory_order_relaxed), juce::dontSendNotification);
        if (!metroSwingSlider.isMouseButtonDown())
        {
            const int sw = juce::roundToInt(rigState.metroSwingPercent.load(std::memory_order_relaxed));
            metroSwingSlider.setValue(sw, juce::dontSendNotification);
            const char* tag = (sw <= 51) ? " STR" : (sw >= 64 ? " SHF" : " GRV");
            metroSwingVal.setText(juce::String(sw) + "%" + tag, juce::dontSendNotification);
        }
        if (!metroVolSlider.isMouseButtonDown())
        {
            const float db = rigState.metroVolumeDb.load(std::memory_order_relaxed);
            metroVolSlider.setValue(db, juce::dontSendNotification);
            metroVolVal.setText(juce::String(db, 1) + " dB", juce::dontSendNotification);
        }
    }

    void timerCallback() override
    {
        // Minimized / Hidden Power Saver: zero repaints while Studio Deck window is closed
        if (!isShowing())
            return;

        syncAll();
        repaint(metroLedsBounds);
    }
    const PixelArtAssets& assets;
    RigState& rigState;

    // Layout rects
    juce::Rectangle<int> metroBounds, metroLedsBounds;


    juce::TextButton   metroToggleBtn { "Click: OFF [M]" };
    BpmField           metroBpmBadge;
    juce::ComboBox     metroTimeSigBox, metroSubdivBox, metroSoundBox;
    juce::ToggleButton metroAccentBtn { "Accent Beat 1" };
    juce::Label        metroSwingName, metroSwingVal;
    juce::Slider       metroSwingSlider;
    juce::Label        metroVolName, metroVolVal;
    juce::Slider       metroVolSlider;
};

} // namespace worship
