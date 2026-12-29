#pragma once

#include <JuceHeader.h>
#include "UI/TextInputFocus.h"
#include <functional>
#include <memory>
#include "Audio/AudioEngine.h"
#include "Audio/PresetManager.h"
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"

namespace worship
{

/**
 * High-Bit Pixel Art Pro Editor Library Manager Modal (Banks -> Patches -> 8 Scenes).
 *
 * Left Column : Banks (Create, Rename, Duplicate, Delete, Export .json, Import .json)
 * Right Column: Patches inside selected Bank (Load, New Blank, Save Over, Save As,
 *               Copy, Paste, Rename, Delete, Export .json, Import .json)
 */
class LibraryManagerDialog final : public juce::Component
{
public:
    struct Callbacks
    {
        std::function<void(int bankIdx, int patchIdx)> onLoadPatch;
        std::function<bool(int bankIdx, const juce::String& name, const juce::File& overwriteFile)> onSaveCurrentToBank;
        std::function<void()> onLibraryChanged;
    };

    LibraryManagerDialog(const PixelArtAssets& artAssets,
                         PresetManager& pm,
                         int initialBankIdx,
                         int initialPatchIdx,
                         Callbacks cbs)
        : assets(artAssets),
          presetManager(pm),
          selectedBankIdx(std::clamp(initialBankIdx, 0, std::max(0, pm.getNumBanks() - 1))),
          selectedPatchIdx(std::max(0, initialPatchIdx)),
          callbacks(std::move(cbs))
    {
        bankListModel  = std::make_unique<BankListModel>(*this);
        patchListModel = std::make_unique<PatchListModel>(*this);

        bankListBox.setModel(bankListModel.get());
        bankListBox.setRowHeight(32);
        bankListBox.setColour(juce::ListBox::backgroundColourId, PixelPalette::panelWell);
        bankListBox.setColour(juce::ListBox::outlineColourId, PixelPalette::outlineDark);
        addAndMakeVisible(bankListBox);

        patchListBox.setModel(patchListModel.get());
        patchListBox.setRowHeight(32);
        patchListBox.setColour(juce::ListBox::backgroundColourId, PixelPalette::panelWell);
        patchListBox.setColour(juce::ListBox::outlineColourId, PixelPalette::outlineDark);
        addAndMakeVisible(patchListBox);

        auto setupBtn = [this](juce::TextButton& b, const juce::String& text, juce::Colour bg, juce::Colour fg, std::function<void()> fn)
        {
            b.setButtonText(text);
            b.setWantsKeyboardFocus(false);
            b.setColour(juce::TextButton::buttonColourId, bg);
            b.setColour(juce::TextButton::textColourOffId, fg);
            b.onClick = std::move(fn);
            addAndMakeVisible(b);
        };

        // Bank actions
        setupBtn(restoreBankBtn, "Restore missing presets...", juce::Colour(0xFF1E2B48), PixelPalette::textGold, [this] { restoreMissing(); });
        restoreBankBtn.setTooltip("Choose a factory bank. Existing files and custom presets are preserved.");
        setupBtn(newBankBtn,    "+ Bank",      LanternUI::deepTint,    PixelPalette::ts8Glow,       [this] { promptNewBank(); });
        setupBtn(renameBankBtn, "Rename",      juce::Colour(0xFF212B4A), PixelPalette::textPrimary,   [this] { promptRenameBank(); });
        setupBtn(dupBankBtn,    "Duplicate",   juce::Colour(0xFF212B4A), PixelPalette::inputCyan,     [this] { promptDuplicateBank(); });
        setupBtn(delBankBtn,    "Delete",      juce::Colour(0xFF471E29), juce::Colour(0xFFFCA5A5),    [this] { deleteSelectedBank(); });
        setupBtn(expBankBtn,    "Export Bank", juce::Colour(0xFF1E2B48), PixelPalette::textGold,      [this] { exportSelectedBank(); });
        expBankBtn.setTooltip("Export the entire selected Bank (all its Patches) to a .worshipbank.json file.");
        setupBtn(impBankBtn,    "Import Bank", juce::Colour(0xFF1E2B48), PixelPalette::textGold,      [this] { importBankFile(); });
        impBankBtn.setTooltip("Import a Bank file (.worshipbank.json) as a new Bank in Library/.");

        // Patch actions
        setupBtn(loadPatchBtn,  "LOAD PATCH",  PixelPalette::ts8Emerald, PixelPalette::textDarkInk,   [this] { triggerLoadSelectedPatch(); });
        setupBtn(newBlankBtn,   "+ Blank",     juce::Colour(0xFF1E3A5F), PixelPalette::inputCyan,     [this] { promptNewBlankPatch(); });
        setupBtn(saveOverBtn,   "Save Over",   juce::Colour(0xFF1D4ED8), PixelPalette::textPrimary,   [this] { saveOverSelectedPatch(); });
        saveOverBtn.setTooltip("Overwrite the selected Patch with the current rig and its 8 Scenes.");
        setupBtn(saveAsBtn,     "Save As...",  juce::Colour(0xFF1D4ED8), PixelPalette::textPrimary,   [this] { promptSaveAsPatch(); });
        saveAsBtn.setTooltip("Save the current rig as a new Patch copy in the selected Bank.");
        setupBtn(copyPatchBtn,  "Copy",        juce::Colour(0xFF212B4A), PixelPalette::textPrimary,   [this] { copySelectedPatch(); });
        setupBtn(pastePatchBtn, "Paste",       juce::Colour(0xFF212B4A), PixelPalette::textGold,      [this] { pastePatchIntoBank(); });
        setupBtn(renPatchBtn,   "Rename",      juce::Colour(0xFF212B4A), PixelPalette::textPrimary,   [this] { promptRenamePatch(); });
        setupBtn(delPatchBtn,   "Delete",      juce::Colour(0xFF471E29), juce::Colour(0xFFFCA5A5),    [this] { deleteSelectedPatch(); });
        setupBtn(expPatchBtn,   "Export",      juce::Colour(0xFF1E2B48), PixelPalette::textGold,      [this] { exportSelectedPatch(); });
        expPatchBtn.setTooltip("Export only the selected Patch (with its 8 Scenes) to a single .json file.");
        setupBtn(impPatchBtn,   "Import",      juce::Colour(0xFF1E2B48), PixelPalette::textGold,      [this] { importPatchFile(); });
        impPatchBtn.setTooltip("Import a single Patch .json file into the currently selected Bank.");

        statusLabel.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        statusLabel.setColour(juce::Label::textColourId, PixelPalette::inputCyan);
        statusLabel.setText("Double-click a Patch to load. Banks live in Library/.", juce::dontSendNotification);
        addAndMakeVisible(statusLabel);

        refreshLists();
        setSize(940, 580);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(PixelPalette::bgCanvas);

        auto header = getLocalBounds().removeFromTop(42);
        PixelArtAssets::drawBayerDitherBar(g, header, LanternUI::deepTint, PixelPalette::bgCanvas, 2);
        g.setColour(PixelPalette::outlineDark);
        g.fillRect(header.getX(), header.getBottom() - 2, header.getWidth(), 2);

        g.setFont(assets.makeFont(18.0f, true));
        g.setColour(LanternUI::mint);
        g.drawText("RIG DOS LANTERNA // LIBRARY MANAGER",
                   header.reduced(14, 4), juce::Justification::centredLeft, true);

        // Column frames & titles
        PixelArtAssets::drawPixelFrame(g, leftColBounds, PixelPalette::panelBody, PixelPalette::outlineDark,
                                       PixelPalette::inputCyan, PixelPalette::bevelShadow, true);
        PixelArtAssets::drawPixelFrame(g, rightColBounds, PixelPalette::panelBody, PixelPalette::outlineDark,
                                       PixelPalette::textGold, PixelPalette::bevelShadow, true);

        g.setFont(assets.makeFont(16.0f, true));
        g.setColour(PixelPalette::inputCyan);
        g.drawText("BANKS (" + juce::String(presetManager.getNumBanks()) + ")",
                   leftColBounds.withHeight(30).reduced(10, 4), juce::Justification::centredLeft, false);

        const int numPatches = getSelectedBankPatchCount();
        g.setColour(PixelPalette::textGold);
        g.drawText("PATCHES IN BANK (" + juce::String(numPatches) + ")",
                   rightColBounds.withHeight(30).reduced(10, 4), juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        area.removeFromTop(46);
        auto statusBar = area.removeFromBottom(28).reduced(12, 2);
        statusLabel.setBounds(statusBar);

        auto body = area.reduced(12, 6);
        leftColBounds = body.removeFromLeft(static_cast<int>(body.getWidth() * 0.38f));
        body.removeFromLeft(10);
        rightColBounds = body;

        // Left Bank Column
        {
            auto c = leftColBounds.reduced(10, 8);
            c.removeFromTop(26);
            restoreBankBtn.setBounds(c.removeFromBottom(30));
            c.removeFromBottom(5);
            auto bRow2 = c.removeFromBottom(30);
            c.removeFromBottom(5);
            auto bRow1 = c.removeFromBottom(30);
            c.removeFromBottom(8);
            bankListBox.setBounds(c);

            const int w1 = (bRow1.getWidth() - 8) / 3;
            newBankBtn.setBounds(bRow1.removeFromLeft(w1));
            bRow1.removeFromLeft(4);
            renameBankBtn.setBounds(bRow1.removeFromLeft(w1));
            bRow1.removeFromLeft(4);
            dupBankBtn.setBounds(bRow1);

            const int w2 = (bRow2.getWidth() - 8) / 3;
            delBankBtn.setBounds(bRow2.removeFromLeft(w2));
            bRow2.removeFromLeft(4);
            expBankBtn.setBounds(bRow2.removeFromLeft(w2));
            bRow2.removeFromLeft(4);
            impBankBtn.setBounds(bRow2);
        }

        // Right Patch Column
        {
            auto c = rightColBounds.reduced(10, 8);
            c.removeFromTop(26);
            auto pRow2 = c.removeFromBottom(30);
            c.removeFromBottom(5);
            auto pRow1 = c.removeFromBottom(30);
            c.removeFromBottom(8);
            patchListBox.setBounds(c);

            const int w1 = (pRow1.getWidth() - 16) / 5;
            loadPatchBtn.setBounds(pRow1.removeFromLeft(w1 + 14));
            pRow1.removeFromLeft(4);
            newBlankBtn.setBounds(pRow1.removeFromLeft(w1 - 4));
            pRow1.removeFromLeft(4);
            saveOverBtn.setBounds(pRow1.removeFromLeft(w1 - 2));
            pRow1.removeFromLeft(4);
            saveAsBtn.setBounds(pRow1.removeFromLeft(w1 - 4));
            pRow1.removeFromLeft(4);
            copyPatchBtn.setBounds(pRow1);

            const int w2 = (pRow2.getWidth() - 16) / 5;
            pastePatchBtn.setBounds(pRow2.removeFromLeft(w2));
            pRow2.removeFromLeft(4);
            renPatchBtn.setBounds(pRow2.removeFromLeft(w2));
            pRow2.removeFromLeft(4);
            delPatchBtn.setBounds(pRow2.removeFromLeft(w2));
            pRow2.removeFromLeft(4);
            expPatchBtn.setBounds(pRow2.removeFromLeft(w2));
            pRow2.removeFromLeft(4);
            impPatchBtn.setBounds(pRow2);
        }
    }

    static void show(const PixelArtAssets& artAssets,
                     PresetManager& pm,
                     int currentBankIdx,
                     int currentPatchIdx,
                     juce::Component* parent,
                     Callbacks cbs)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.content.setOwned(new LibraryManagerDialog(artAssets, pm, currentBankIdx, currentPatchIdx, std::move(cbs)));
        opts.dialogTitle                  = juce::String::fromUTF8("Rig Dos Lanterna — Library Manager (Banks & Patches)");
        opts.dialogBackgroundColour       = PixelPalette::bgCanvas;
        opts.escapeKeyTriggersCloseButton = true;
        opts.useNativeTitleBar = false;
        opts.resizable                    = true;
        opts.componentToCentreAround      = parent;
        opts.launchAsync();
    }

private:
    struct BankListModel final : public juce::ListBoxModel
    {
        explicit BankListModel(LibraryManagerDialog& o) : owner(o) {}
        int getNumRows() override { return owner.presetManager.getNumBanks(); }
        void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            const auto& banks = owner.presetManager.getBanks();
            if (row < 0 || row >= static_cast<int>(banks.size())) return;

            const auto& b = banks[static_cast<size_t>(row)];
            g.setColour(selected ? LanternUI::deepTint : ((row & 1) ? PixelPalette::panelBodyOff : PixelPalette::panelWell));
            g.fillRect(0, 0, w, h);
            if (selected)
            {
                g.setColour(LanternUI::mint);
                g.fillRect(0, 0, 4, h);
            }

            g.setFont(owner.assets.makeFont(14.5f, true));
            g.setColour(selected ? PixelPalette::textPrimary : PixelPalette::textSecondary);
            g.drawText(b.name, 10, 0, w - 68, h, juce::Justification::centredLeft, true);

            g.setFont(owner.assets.makeMonoFont(12.5f, true));
            g.setColour(selected ? PixelPalette::textGold : PixelPalette::textMuted);
            g.drawText(juce::String(static_cast<int>(b.patches.size())) + "p", w - 58, 0, 50, h, juce::Justification::centredRight, false);
        }
        void selectedRowsChanged(int lastRow) override
        {
            if (lastRow >= 0 && lastRow < owner.presetManager.getNumBanks())
            {
                owner.selectedBankIdx  = lastRow;
                owner.updateBankActions();
                owner.selectedPatchIdx = 0;
                owner.patchListBox.updateContent();
                owner.patchListBox.selectRow(0);
                owner.repaint();
            }
        }
        LibraryManagerDialog& owner;
    };

    struct PatchListModel final : public juce::ListBoxModel
    {
        explicit PatchListModel(LibraryManagerDialog& o) : owner(o) {}
        int getNumRows() override { return owner.getSelectedBankPatchCount(); }
        void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            const auto* patch = owner.presetManager.getPatch(owner.selectedBankIdx, row);
            if (patch == nullptr) return;

            g.setColour(selected ? LanternUI::deepTint : ((row & 1) ? PixelPalette::panelBodyOff : PixelPalette::panelWell));
            g.fillRect(0, 0, w, h);
            if (selected)
            {
                g.setColour(LanternUI::mint);
                g.fillRect(0, 0, 4, h);
            }

            g.setFont(owner.assets.makeMonoFont(13.0f, true));
            g.setColour(PixelPalette::inputCyan);
            g.drawText(juce::String::formatted("PC %02d", row), 10, 0, 56, h, juce::Justification::centredLeft, false);

            const bool isDual = patch->chainTopology.contains(ChainNodeType::AmpB);
            g.setFont(owner.assets.makeFont(14.5f, true));
            g.setColour(selected ? PixelPalette::textGold : PixelPalette::textPrimary);
            g.drawText(patch->name, 70, 0, w - (isDual ? 156 : 80), h, juce::Justification::centredLeft, true);

            if (isDual)
            {
                auto badge = juce::Rectangle<int>(w - 86, 5, 78, h - 10);
                g.setColour(juce::Colour(0xFF422006));
                g.fillRect(badge);
                g.setColour(PixelPalette::bbGold);
                g.drawRect(badge, 1);
                g.setFont(owner.assets.makeMonoFont(11.5f, true));
                g.drawFittedText("DUAL AMP", badge.reduced(2, 0), juce::Justification::centred, 1, 0.72f);
            }
        }
        void selectedRowsChanged(int lastRow) override
        {
            owner.selectedPatchIdx = std::max(0, lastRow);
        }
        void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override
        {
            owner.selectedPatchIdx = row;
            owner.triggerLoadSelectedPatch();
        }
        LibraryManagerDialog& owner;
    };

    int getSelectedBankPatchCount() const noexcept
    {
        const auto& banks = presetManager.getBanks();
        if (selectedBankIdx < 0 || selectedBankIdx >= static_cast<int>(banks.size()))
            return 0;
        return static_cast<int>(banks[static_cast<size_t>(selectedBankIdx)].patches.size());
    }

    void refreshLists()
    {
        selectedBankIdx = std::clamp(selectedBankIdx, 0, std::max(0, presetManager.getNumBanks() - 1));
        bankListBox.updateContent();
        bankListBox.selectRow(selectedBankIdx, true);
        updateBankActions();

        const int pCount = getSelectedBankPatchCount();
        selectedPatchIdx = (pCount > 0) ? std::clamp(selectedPatchIdx, 0, pCount - 1) : 0;
        patchListBox.updateContent();
        if (pCount > 0)
            patchListBox.selectRow(selectedPatchIdx, true);

        pastePatchBtn.setEnabled(presetManager.hasClipboardPatch());
        pastePatchBtn.setAlpha(presetManager.hasClipboardPatch() ? 1.0f : 0.45f);
        repaint();
    }

    void notifyChanged(const juce::String& statusMsg)
    {
        statusLabel.setText(statusMsg, juce::dontSendNotification);
        refreshLists();
        if (callbacks.onLibraryChanged)
            callbacks.onLibraryChanged();
    }

    void triggerLoadSelectedPatch()
    {
        if (selectedPatchIdx < 0 || selectedPatchIdx >= getSelectedBankPatchCount())
            return;
        if (callbacks.onLoadPatch)
            callbacks.onLoadPatch(selectedBankIdx, selectedPatchIdx);
        statusLabel.setText("Loaded Patch PC " + juce::String::formatted("%02d", selectedPatchIdx) + "!", juce::dontSendNotification);
    }

    void promptText(const juce::String& title, const juce::String& prompt, const juce::String& defVal, std::function<void(const juce::String&)> onOk)
    {
        auto* aw = new juce::AlertWindow(title, prompt, juce::MessageBoxIconType::NoIcon, this);
        aw->addTextEditor("val", defVal, "Name:");
        aw->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
        aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        focusDialogInput(*aw,"val");
        aw->enterModalState(true, juce::ModalCallbackFunction::create(
            [aw, safe = juce::Component::SafePointer<LibraryManagerDialog>(this), fn = std::move(onOk)](int res)
        {
            if (safe && res == 1)
            {
                const auto txt = aw->getTextEditorContents("val").trim();
                if (txt.isNotEmpty() && fn)
                    fn(txt);
            }
        }), true);
    }

    void promptNewBank()
    {
        const auto def = juce::String::formatted("%02d - New Bank", presetManager.getNumBanks() + 1);
        promptText("NEW BANK", "Create a new Bank folder inside Library/:", def, [this](const juce::String& name)
        {
            const int idx = presetManager.createBank(name);
            if (idx >= 0)
            {
                selectedBankIdx  = idx;
                selectedPatchIdx = 0;
                notifyChanged("Created Bank: " + name);
            }
            else statusLabel.setText("Could not create bank. Check the name and folder permissions.", juce::dontSendNotification);
        });
    }

    void promptRenameBank()
    {
        const auto& banks = presetManager.getBanks();
        if (selectedBankIdx < 0 || selectedBankIdx >= static_cast<int>(banks.size())) return;
        if (presetManager.isFactoryBank(selectedBankIdx))
        {
            statusLabel.setText("Factory banks are protected. Use Duplicate instead.", juce::dontSendNotification);
            return;
        }
        juce::Component::SafePointer<LibraryManagerDialog> safe(this);
        promptText("RENAME BANK", "Enter new Bank name:", banks[static_cast<size_t>(selectedBankIdx)].name, [safe](const juce::String& name)
        {
            if (safe != nullptr && safe->presetManager.renameBank(safe->selectedBankIdx, name))
                safe->notifyChanged("Renamed Bank to: " + name);
            else if (safe)
                safe->statusLabel.setText("Could not rename bank. Choose an unused name.", juce::dontSendNotification);
        });
    }

    void promptDuplicateBank()
    {
        const auto& banks = presetManager.getBanks();
        if (selectedBankIdx < 0 || selectedBankIdx >= static_cast<int>(banks.size())) return;
        const auto def = banks[static_cast<size_t>(selectedBankIdx)].name + " Copy";
        promptText("DUPLICATE BANK", "Enter name for duplicated Bank:", def, [this](const juce::String& name)
        {
            const int idx = presetManager.duplicateBank(selectedBankIdx, name);
            if (idx >= 0)
            {
                selectedBankIdx = idx;
                notifyChanged("Duplicated Bank -> " + name);
            }
            else statusLabel.setText("Could not duplicate bank. Check the files and choose an unused name.", juce::dontSendNotification);
        });
    }

    void updateBankActions()
    {
        const bool locked = presetManager.isFactoryBank(selectedBankIdx);
        renameBankBtn.setEnabled(!locked);
        renameBankBtn.setTooltip(locked ? "Factory banks are protected. Use Duplicate to create an editable copy."
                                        : "Rename the selected Bank folder");
        delBankBtn.setEnabled(!locked && presetManager.getNumBanks() > 1);
        delBankBtn.setButtonText(locked ? "Protected" : "Delete");
        delBankBtn.setTooltip(locked ? "Factory banks (01 - Worship, 02 - Gospel Groove) cannot be deleted."
                                     : "Move the selected Bank and its presets to the Recycle Bin");
    }

    void restoreMissing()
    {
        juce::PopupMenu menu;
        menu.addSectionHeader("Add missing presets only");
        menu.addItem(1, "01 - Worship");
        menu.addItem(2, "02 - Gospel Groove");
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&restoreBankBtn),
            [safe = juce::Component::SafePointer<LibraryManagerDialog>(this)](int choice)
        {
            if (!safe || !choice) return;
            auto& manager = safe->presetManager;
            const int count = manager.restoreMissingPresets(choice == 1 ? PresetManager::FactoryBank::Worship
                                                                      : PresetManager::FactoryBank::Gospel);
            const juce::String name = choice == 1 ? "01 - Worship" : "02 - Gospel Groove";
            for (int i = 0; i < manager.getNumBanks(); ++i)
                if (manager.getBanks()[static_cast<size_t>(i)].name.equalsIgnoreCase(name))
                    safe->selectedBankIdx = i;
            safe->notifyChanged(count < 0 ? juce::String("Restore incomplete. Check folder permissions.")
                                          : name + "  |  Presets restored: " + juce::String(count));
        });
    }

    void deleteSelectedBank()
    {
        if (presetManager.getNumBanks() <= 1)
        {
            statusLabel.setText("Cannot delete the last remaining Bank.", juce::dontSendNotification);
            return;
        }
        const int idx = selectedBankIdx;
        if (idx < 0 || idx >= presetManager.getNumBanks() || presetManager.isFactoryBank(idx)) return;
        const auto folder = presetManager.getBanks()[static_cast<size_t>(idx)].folder;
        auto* dialog = new juce::AlertWindow("Delete bank?",
            "Move " + folder.getFileName() + " and all its presets to the Recycle Bin?",
            juce::MessageBoxIconType::WarningIcon, this);
        dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        dialog->addButton("Delete", 1);
        dialog->enterModalState(true, juce::ModalCallbackFunction::create(
            [safe = juce::Component::SafePointer<LibraryManagerDialog>(this), idx, folder](int result)
        {
            if (!safe || result != 1) return;
            auto& manager = safe->presetManager;
            if (idx >= manager.getNumBanks() || manager.getBanks()[static_cast<size_t>(idx)].folder != folder) return;
            if (!manager.deleteBank(idx)) { safe->notifyChanged("Could not move bank to Recycle Bin."); return; }
            safe->selectedBankIdx = std::max(0, idx - 1);
            safe->notifyChanged("Bank moved to Recycle Bin.");
        }), true);
    }

    void exportSelectedBank()
    {
        const auto& banks = presetManager.getBanks();
        if (selectedBankIdx < 0 || selectedBankIdx >= static_cast<int>(banks.size())) return;
        const auto defFile = AudioEngine::getLibraryDirectory().getChildFile(banks[static_cast<size_t>(selectedBankIdx)].name + ".worshipbank.json");
        chooser = std::make_unique<juce::FileChooser>("Export Bank JSON", defFile, "*.json");
        chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                             [this](const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f != juce::File() && presetManager.exportBankToFile(selectedBankIdx, f))
                statusLabel.setText("Exported Bank to " + f.getFileName(), juce::dontSendNotification);
        });
    }

    void importBankFile()
    {
        chooser = std::make_unique<juce::FileChooser>("Import Bank JSON", AudioEngine::getLibraryDirectory(), "*.json");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                             [this](const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.existsAsFile())
            {
                const int idx = presetManager.importBankFromFile(f);
                if (idx >= 0)
                {
                    selectedBankIdx = idx;
                    notifyChanged("Imported Bank: " + presetManager.getBanks()[size_t(idx)].name);
                }
                else
                {
                    statusLabel.setText("Import failed. Check the JSON, patch names and folder permissions.", juce::dontSendNotification);
                }
            }
        });
    }

    void showPatchWriteError()
    {
        statusLabel.setText("Patch write failed. Check name or permissions.", juce::dontSendNotification);
    }

    void promptNewBlankPatch()
    {
        const auto def = juce::String::formatted("%02d - Blank Patch", getSelectedBankPatchCount() + 1);
        promptText("NEW BLANK PATCH", "Create a clean starting Patch in this Bank:", def, [this](const juce::String& name)
        {
            if (presetManager.createBlankPatch(selectedBankIdx, name))
                notifyChanged("Created Blank Patch: " + name);
            else
                showPatchWriteError();
        });
    }

    void saveOverSelectedPatch()
    {
        const auto* patch = presetManager.getPatch(selectedBankIdx, selectedPatchIdx);
        if (patch == nullptr)
        {
            promptSaveAsPatch();
            return;
        }
        // Saving rescans the library and invalidates the selected patch pointer.
        const auto name = patch->name;
        const auto file = patch->file;
        if (callbacks.onSaveCurrentToBank && callbacks.onSaveCurrentToBank(selectedBankIdx, name, file))
            notifyChanged("Saved active rig over: " + name);
        else
            showPatchWriteError();
    }

    void promptSaveAsPatch()
    {
        const auto def = juce::String::formatted("%02d - Custom Worship", getSelectedBankPatchCount() + 1);
        promptText("SAVE PATCH AS", "Save current rig state into selected Bank:", def, [this](const juce::String& name)
        {
            if (callbacks.onSaveCurrentToBank && callbacks.onSaveCurrentToBank(selectedBankIdx, name, juce::File()))
                notifyChanged("Saved Patch: " + name);
            else
                showPatchWriteError();
        });
    }

    void copySelectedPatch()
    {
        presetManager.copyPatchToClipboard(selectedBankIdx, selectedPatchIdx);
        refreshLists();
        statusLabel.setText("Patch copied. Select a Bank and click Paste.", juce::dontSendNotification);
    }

    void pastePatchIntoBank()
    {
        if (presetManager.pasteClipboardPatch(selectedBankIdx))
            notifyChanged("Pasted Patch into selected Bank!");
        else
            showPatchWriteError();
    }

    void promptRenamePatch()
    {
        const auto* patch = presetManager.getPatch(selectedBankIdx, selectedPatchIdx);
        if (patch == nullptr) return;
        promptText("RENAME PATCH", "Enter new Patch name:", patch->name, [this](const juce::String& name)
        {
            if (presetManager.renamePatch(selectedBankIdx, selectedPatchIdx, name))
                notifyChanged("Renamed Patch to: " + name);
            else
                showPatchWriteError();
        });
    }

    void deleteSelectedPatch()
    {
        if (presetManager.deletePatch(selectedBankIdx, selectedPatchIdx))
        {
            selectedPatchIdx = std::max(0, selectedPatchIdx - 1);
            notifyChanged("Deleted Patch.");
        }
        else
            statusLabel.setText("Could not delete patch. Check permissions.", juce::dontSendNotification);
    }

    void exportSelectedPatch()
    {
        const auto* patch = presetManager.getPatch(selectedBankIdx, selectedPatchIdx);
        if (patch == nullptr) return;
        const auto defFile = AudioEngine::getLibraryDirectory().getChildFile(patch->name + ".json");
        chooser = std::make_unique<juce::FileChooser>("Export Patch JSON", defFile, "*.json");
        chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                             [this](const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f != juce::File() && presetManager.exportPatchToFile(selectedBankIdx, selectedPatchIdx, f))
                statusLabel.setText("Exported Patch to " + f.getFileName(), juce::dontSendNotification);
        });
    }

    void importPatchFile()
    {
        chooser = std::make_unique<juce::FileChooser>("Import Patch JSON", AudioEngine::getLibraryDirectory(), "*.json");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                             [this](const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (!f.existsAsFile()) return;
            if (presetManager.importPatchFromFile(selectedBankIdx, f))
                notifyChanged("Imported Patch from " + f.getFileName());
            else
                showPatchWriteError();
        });
    }

    const PixelArtAssets& assets;
    PresetManager&        presetManager;
    int                   selectedBankIdx  { 0 };
    int                   selectedPatchIdx { 0 };
    Callbacks             callbacks;

    std::unique_ptr<BankListModel>  bankListModel;
    std::unique_ptr<PatchListModel> patchListModel;
    juce::ListBox                   bankListBox;
    juce::ListBox                   patchListBox;

    juce::Rectangle<int> leftColBounds;
    juce::Rectangle<int> rightColBounds;

    juce::TextButton newBankBtn, renameBankBtn, dupBankBtn, delBankBtn, expBankBtn, impBankBtn, restoreBankBtn;
    juce::TextButton loadPatchBtn, newBlankBtn, saveOverBtn, saveAsBtn, copyPatchBtn, pastePatchBtn, renPatchBtn, delPatchBtn, expPatchBtn, impPatchBtn;
    juce::Label      statusLabel;
    std::unique_ptr<juce::FileChooser> chooser;
};

} // namespace worship
