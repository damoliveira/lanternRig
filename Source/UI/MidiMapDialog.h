#pragma once

#include <JuceHeader.h>
#include <functional>
#include <memory>
#include "Audio/MidiControllerManager.h"
#include "UI/PixelArtAssets.h"

namespace worship
{

/**
 * Phase 10 High-Bit Pixel Art MIDI Multi-Action Editor Dialog.
 *
 * - Bank Select (CC 0 / CC 32) + Program Change (PC 0..127) status & Channel Filter (Omni / Ch 1..16)
 * - Configurable Double-Tap Window (200-450 ms) & Long-Press Threshold (400-1200 ms)
 * - Per-Footswitch CC Multi-Action Table:
 *     [CC#] | [Single Tap Action] | [Double-Tap Action] | [Long-Press Action] | [Instant Tap] | [Learn] | [CLR]
 * - Zero-latency rule: Tap-only CCs fire immediately on press (0 ms)!
 */
class MidiMapDialog final : public juce::Component,
                            private juce::Timer
{
public:
    MidiMapDialog(MidiControllerManager& mgr,
                  std::function<void()> onMappingsChangedCb)
        : manager(mgr), onChanged(std::move(onMappingsChangedCb))
    {
        headerLabel.setText("MIDI Multi-Action & Footswitch Gestures", juce::dontSendNotification);
        headerLabel.setFont(juce::FontOptions(18.0f, juce::Font::bold));
        headerLabel.setColour(juce::Label::textColourId, PixelPalette::textGold);
        addAndMakeVisible(headerLabel);

        infoLabel.setText("Bank Select (CC 0/32) + PC = Instant Bank/Patch  |  1 Footswitch = Tap + Double-Tap + Long-Press!",
                          juce::dontSendNotification);
        infoLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        infoLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
        addAndMakeVisible(infoLabel);

        chLabel.setText("CH:", juce::dontSendNotification);
        chLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        chLabel.setColour(juce::Label::textColourId, PixelPalette::textPrimary);
        addAndMakeVisible(chLabel);

        chBox.addItem("Omni", 1);
        for (int ch = 1; ch <= 16; ++ch)
            chBox.addItem("Ch " + juce::String(ch), ch + 1);
        chBox.setSelectedId(manager.getChannelFilter() + 1, juce::dontSendNotification);
        chBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
        chBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
        chBox.setTooltip("Filter incoming MIDI messages to a specific channel (or Omni for all channels).");
        chBox.onChange = [this]
        {
            manager.setChannelFilter(std::max(0, chBox.getSelectedId() - 1));
            manager.saveToDisk();
        };
        addAndMakeVisible(chBox);

        dblLabel.setText("Dbl-Tap:", juce::dontSendNotification);
        dblLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        dblLabel.setColour(juce::Label::textColourId, PixelPalette::inputCyan);
        addAndMakeVisible(dblLabel);

        for (int ms : { 200, 250, 300, 350, 400, 450 })
            dblBox.addItem(juce::String(ms) + " ms", ms);
        dblBox.setSelectedId(manager.getDoubleTapWindowMs(), juce::dontSendNotification);
        if (dblBox.getSelectedId() == 0) dblBox.setSelectedId(300, juce::dontSendNotification);
        dblBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
        dblBox.setColour(juce::ComboBox::textColourId, PixelPalette::inputCyan);
        dblBox.setTooltip("Maximum time between two presses to trigger a Double-Tap action.");
        dblBox.onChange = [this]
        {
            manager.setDoubleTapWindowMs(dblBox.getSelectedId());
            manager.saveToDisk();
        };
        addAndMakeVisible(dblBox);

        longLabel.setText("Hold:", juce::dontSendNotification);
        longLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        longLabel.setColour(juce::Label::textColourId, PixelPalette::bbGold);
        addAndMakeVisible(longLabel);

        for (int ms : { 400, 500, 600, 750, 900, 1200 })
            longBox.addItem(juce::String(ms) + " ms", ms);
        longBox.setSelectedId(manager.getLongPressThresholdMs(), juce::dontSendNotification);
        if (longBox.getSelectedId() == 0) longBox.setSelectedId(600, juce::dontSendNotification);
        longBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
        longBox.setColour(juce::ComboBox::textColourId, PixelPalette::bbGold);
        longBox.setTooltip("Hold duration required to trigger a Long-Press action.");
        longBox.onChange = [this]
        {
            manager.setLongPressThresholdMs(longBox.getSelectedId());
            manager.saveToDisk();
        };
        addAndMakeVisible(longBox);

        addRowButton.setColour(juce::TextButton::buttonColourId, PixelPalette::ts8Emerald.darker(0.20f));
        addRowButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
        addRowButton.setTooltip("Add a new MIDI CC footswitch mapping row.");
        addRowButton.onClick = [this] { addNewFootswitchRow(); };
        addAndMakeVisible(addRowButton);

        resetButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF1F3354));
        resetButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
        resetButton.setTooltip("Restore default MIDI CC mappings.");
        resetButton.onClick = [this]
        {
            manager.resetDefaults();
            rebuildRows();
            if (onChanged) onChanged();
        };
        addAndMakeVisible(resetButton);

        clearAllButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF471E29));
        clearAllButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFFCA5A5));
        clearAllButton.setTooltip("Remove all MIDI CC mappings.");
        clearAllButton.onClick = [this]
        {
            manager.clearAllMappings();
            rebuildRows();
            if (onChanged) onChanged();
        };
        addAndMakeVisible(clearAllButton);

        auto setupColHdr = [this](juce::Label& l, const juce::String& t, juce::Colour c)
        {
            l.setText(t, juce::dontSendNotification);
            l.setFont(juce::FontOptions(13.5f, juce::Font::bold));
            l.setColour(juce::Label::textColourId, c);
            addAndMakeVisible(l);
        };
        setupColHdr(colCcHdr,   "CC#",         PixelPalette::textGold);
        setupColHdr(colTapHdr,  "Single Tap",  PixelPalette::ts8Glow);
        setupColHdr(colDblHdr,  "Double-Tap",  PixelPalette::inputCyan);
        setupColHdr(colLongHdr, "Long-Press",  PixelPalette::bbGold);
        setupColHdr(colOptHdr,  "Options",     PixelPalette::textSecondary);

        viewport.setViewedComponent(&listContainer, false);
        viewport.setScrollBarsShown(true, false);
        addAndMakeVisible(viewport);

        rebuildRows();
        setSize(980, 540);
        startTimerHz(15);
    }

    ~MidiMapDialog() override
    {
        stopTimer();
        manager.disarmLearn();
    }

    static void show(MidiControllerManager& mgr,
                     juce::Component* parent,
                     std::function<void()> onChangedCb)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.dialogTitle = "Rig Dos Lanterna - MIDI Multi-Action & Gesture Editor";
        opts.dialogBackgroundColour = PixelPalette::bgCanvas;
        opts.content.setOwned(new MidiMapDialog(mgr, std::move(onChangedCb)));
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
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(16);
        headerLabel.setBounds(b.removeFromTop(24));
        infoLabel.setBounds(b.removeFromTop(20));
        b.removeFromTop(8);

        auto topCtrl = b.removeFromTop(28);
        chLabel.setBounds(topCtrl.removeFromLeft(34));
        chBox.setBounds(topCtrl.removeFromLeft(88));
        topCtrl.removeFromLeft(10);
        dblLabel.setBounds(topCtrl.removeFromLeft(68));
        dblBox.setBounds(topCtrl.removeFromLeft(88));
        topCtrl.removeFromLeft(10);
        longLabel.setBounds(topCtrl.removeFromLeft(46));
        longBox.setBounds(topCtrl.removeFromLeft(90));
        topCtrl.removeFromLeft(12);
        addRowButton.setBounds(topCtrl.removeFromLeft(130));

        clearAllButton.setBounds(topCtrl.removeFromRight(92));
        topCtrl.removeFromRight(6);
        resetButton.setBounds(topCtrl.removeFromRight(120));

        b.removeFromTop(8);
        auto hdrRow = b.removeFromTop(20);
        hdrRow.removeFromLeft(4);
        colCcHdr.setBounds(hdrRow.removeFromLeft(78));
        hdrRow.removeFromLeft(6);
        colTapHdr.setBounds(hdrRow.removeFromLeft(205));
        hdrRow.removeFromLeft(6);
        colDblHdr.setBounds(hdrRow.removeFromLeft(195));
        hdrRow.removeFromLeft(6);
        colLongHdr.setBounds(hdrRow.removeFromLeft(195));
        hdrRow.removeFromLeft(6);
        colOptHdr.setBounds(hdrRow);

        b.removeFromTop(4);
        viewport.setBounds(b);
        layoutRows();
    }

private:
    static void populateTargetBox(juce::ComboBox& box, bool buttonsOnly, MidiTarget selected)
    {
        box.clear(juce::dontSendNotification);
        box.addItem("-- None --", 1);
        for (int i = 1; i < static_cast<int>(MidiTarget::Count); ++i)
        {
            const auto t = static_cast<MidiTarget>(i);
            if (buttonsOnly && !MidiControllerManager::isButtonTarget(t))
                continue;
            box.addItem(MidiControllerManager::getTargetDisplayName(t), i + 1);
        }
        box.setSelectedId(static_cast<int>(selected) + 1, juce::dontSendNotification);
    }

    struct RowWidget final : public juce::Component
    {
        juce::ComboBox     ccBox;
        juce::ComboBox     tapBox;
        juce::ComboBox     dblBox;
        juce::ComboBox     longBox;
        juce::ToggleButton instantBtn { "Inst" };
        juce::TextButton   learnBtn   { "Learn" };
        juce::TextButton   clearBtn   { "X" };

        MidiMappingEntry   entry;
        std::function<void(int oldCc, const MidiMappingEntry& updated)> onUpdated;
        std::function<void(int cc)> onStartLearn;
        std::function<void(int cc)> onDelete;

        RowWidget(const MidiMappingEntry& initial,
                  std::function<void(int, const MidiMappingEntry&)> updCb,
                  std::function<void(int)> learnCb,
                  std::function<void(int)> delCb)
            : entry(initial), onUpdated(std::move(updCb)), onStartLearn(std::move(learnCb)), onDelete(std::move(delCb))
        {
            for (int c = 0; c < MidiControllerManager::kNumCc; ++c)
                ccBox.addItem("CC " + juce::String(c), c + 1);
            ccBox.setSelectedId(entry.ccNumber + 1, juce::dontSendNotification);
            ccBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
            ccBox.setColour(juce::ComboBox::textColourId, PixelPalette::textGold);
            ccBox.onChange = [this]
            {
                const int oldCc = entry.ccNumber;
                entry.ccNumber = std::clamp(ccBox.getSelectedId() - 1, 0, 127);
                if (onUpdated) onUpdated(oldCc, entry);
            };
            addAndMakeVisible(ccBox);

            populateTargetBox(tapBox, false, entry.target);
            tapBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
            tapBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
            tapBox.onChange = [this]
            {
                entry.target = static_cast<MidiTarget>(std::max(0, tapBox.getSelectedId() - 1));
                refreshGestureEnablement();
                if (onUpdated) onUpdated(entry.ccNumber, entry);
            };
            addAndMakeVisible(tapBox);

            populateTargetBox(dblBox, true, entry.doubleTapTarget);
            dblBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
            dblBox.setColour(juce::ComboBox::textColourId, PixelPalette::inputCyan);
            dblBox.onChange = [this]
            {
                entry.doubleTapTarget = static_cast<MidiTarget>(std::max(0, dblBox.getSelectedId() - 1));
                refreshGestureEnablement();
                if (onUpdated) onUpdated(entry.ccNumber, entry);
            };
            addAndMakeVisible(dblBox);

            populateTargetBox(longBox, true, entry.longPressTarget);
            longBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
            longBox.setColour(juce::ComboBox::textColourId, PixelPalette::bbGold);
            longBox.onChange = [this]
            {
                entry.longPressTarget = static_cast<MidiTarget>(std::max(0, longBox.getSelectedId() - 1));
                if (onUpdated) onUpdated(entry.ccNumber, entry);
            };
            addAndMakeVisible(longBox);

            instantBtn.setToggleState(entry.instantTap, juce::dontSendNotification);
            instantBtn.setColour(juce::ToggleButton::tickColourId, PixelPalette::ts8Glow);
            instantBtn.setTooltip("Instant Tap: fire Single Tap immediately on 1st press even when Double-Tap is bound");
            instantBtn.onClick = [this]
            {
                entry.instantTap = instantBtn.getToggleState();
                if (onUpdated) onUpdated(entry.ccNumber, entry);
            };
            addAndMakeVisible(instantBtn);

            learnBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF283254));
            learnBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
            learnBtn.setTooltip("Step on your MIDI footswitch to auto-detect its CC# for this row");
            learnBtn.onClick = [this]
            {
                if (onStartLearn) onStartLearn(entry.ccNumber);
            };
            addAndMakeVisible(learnBtn);

            clearBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF471E29));
            clearBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFFCA5A5));
            clearBtn.onClick = [this] { if (onDelete) onDelete(entry.ccNumber); };
            addAndMakeVisible(clearBtn);

            refreshGestureEnablement();
        }

        void setLearningVisual(bool armed)
        {
            learnBtn.setButtonText(armed ? "WAIT" : "Learn");
            learnBtn.setColour(juce::TextButton::buttonColourId, armed ? PixelPalette::whammyRed : juce::Colour(0xFF283254));
        }

        void refreshGestureEnablement()
        {
            const bool isCont = (entry.target != MidiTarget::None && !MidiControllerManager::isButtonTarget(entry.target));
            dblBox.setEnabled(!isCont);
            longBox.setEnabled(!isCont);
            instantBtn.setEnabled(!isCont && entry.doubleTapTarget != MidiTarget::None);
        }

        void paint(juce::Graphics& g) override
        {
            g.setColour(PixelPalette::panelWell);
            g.fillRect(getLocalBounds().reduced(0, 1));
            g.setColour(PixelPalette::outlineDark);
            g.drawRect(getLocalBounds().reduced(0, 1), 1);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced(4, 3);
            ccBox.setBounds(r.removeFromLeft(78));
            r.removeFromLeft(6);
            tapBox.setBounds(r.removeFromLeft(205));
            r.removeFromLeft(6);
            dblBox.setBounds(r.removeFromLeft(195));
            r.removeFromLeft(6);
            longBox.setBounds(r.removeFromLeft(195));
            r.removeFromLeft(6);
            clearBtn.setBounds(r.removeFromRight(32));
            r.removeFromRight(4);
            learnBtn.setBounds(r.removeFromRight(62));
            r.removeFromRight(4);
            instantBtn.setBounds(r);
        }
    };

    void addNewFootswitchRow()
    {
        // Pick first unused CC starting at CC 20 (standard MIDI footswitch range)
        int freeCc = 20;
        for (int tries = 0; tries < 128; ++tries)
        {
            const int candidate = (20 + tries) % 128;
            if (candidate == 0 || candidate == 32) continue; // Keep CC 0/32 free for Bank Select
            const auto existing = manager.getMappingForCc(candidate);
            if (existing.target == MidiTarget::None && existing.doubleTapTarget == MidiTarget::None && existing.longPressTarget == MidiTarget::None)
            {
                freeCc = candidate;
                break;
            }
        }
        MidiMappingEntry e;
        e.ccNumber        = freeCc;
        e.target          = MidiTarget::Scene1;
        e.doubleTapTarget = MidiTarget::None;
        e.longPressTarget = MidiTarget::TunerToggle;
        e.triggerMode     = MidiTriggerMode::Toggle;
        manager.setMultiMapping(e);
        manager.saveToDisk();
        rebuildRows();
        if (onChanged) onChanged();
    }

    void timerCallback() override
    {
        if (learningRowOldCc >= 0)
        {
            const int cc = manager.consumeCapturedRawCc();
            if (cc >= 0)
            {
                auto existing = manager.getMappingForCc(learningRowOldCc);
                manager.clearCcMapping(learningRowOldCc);
                existing.ccNumber = cc;
                manager.setMultiMapping(existing);
                manager.saveToDisk();
                learningRowOldCc = -1;
                rebuildRows();
                if (onChanged) onChanged();
            }
        }
    }

    void rebuildRows()
    {
        rows.clear();
        emptyLabel.setVisible(false);

        const auto mappings = manager.getAllMappings();
        if (mappings.empty())
        {
            emptyLabel.setText("No CC mappings bound yet. Click '+ Add Switch' or use MIDI LEARN on the main deck!",
                               juce::dontSendNotification);
            emptyLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
            emptyLabel.setColour(juce::Label::textColourId, PixelPalette::textMuted);
            emptyLabel.setJustificationType(juce::Justification::centred);
            listContainer.addAndMakeVisible(emptyLabel);
            emptyLabel.setVisible(true);
        }
        else
        {
            for (const auto& entry : mappings)
            {
                auto row = std::make_unique<RowWidget>(
                    entry,
                    [this](int oldCc, const MidiMappingEntry& updated)
                    {
                        if (oldCc != updated.ccNumber)
                            manager.clearCcMapping(oldCc);
                        manager.setMultiMapping(updated);
                        manager.saveToDisk();
                        if (onChanged) onChanged();
                    },
                    [this](int cc)
                    {
                        learningRowOldCc = cc;
                        manager.armRawCcCapture();
                        for (auto& r : rows)
                            r->setLearningVisual(r->entry.ccNumber == cc);
                    },
                    [this](int cc)
                    {
                        if (learningRowOldCc == cc) { learningRowOldCc = -1; manager.disarmLearn(); }
                        manager.clearCcMapping(cc);
                        manager.saveToDisk();
                        rebuildRows();
                        if (onChanged) onChanged();
                    });
                row->setLearningVisual(learningRowOldCc == entry.ccNumber);
                listContainer.addAndMakeVisible(*row);
                rows.push_back(std::move(row));
            }
        }
        layoutRows();
    }

    void layoutRows()
    {
        const int w = std::max(100, viewport.getWidth() - 16);
        constexpr int rowH = 38;
        if (rows.empty())
        {
            listContainer.setSize(w, 80);
            emptyLabel.setBounds(0, 20, w, 40);
            return;
        }
        listContainer.setSize(w, std::max(viewport.getHeight(), static_cast<int>(rows.size()) * rowH + 6));
        int y = 2;
        for (auto& row : rows)
        {
            row->setBounds(0, y, w, rowH);
            y += rowH;
        }
    }

    MidiControllerManager& manager;
    std::function<void()>  onChanged;
    int                    learningRowOldCc { -1 };

    juce::Label      headerLabel;
    juce::Label      infoLabel;
    juce::Label      chLabel;
    juce::ComboBox   chBox;
    juce::Label      dblLabel;
    juce::ComboBox   dblBox;
    juce::Label      longLabel;
    juce::ComboBox   longBox;
    juce::TextButton addRowButton   { "+ Add Switch" };
    juce::TextButton resetButton    { "Reset Defaults" };
    juce::TextButton clearAllButton { "Clear All" };

    juce::Label colCcHdr, colTapHdr, colDblHdr, colLongHdr, colOptHdr;

    juce::Viewport   viewport;
    juce::Component  listContainer;
    juce::Label      emptyLabel;
    std::vector<std::unique_ptr<RowWidget>> rows;
};

} // namespace worship
