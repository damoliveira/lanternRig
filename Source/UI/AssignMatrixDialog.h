#pragma once

#include <JuceHeader.h>
#include "UI/TextInputFocus.h"
#include <array>
#include <functional>
#include <memory>
#include <vector>
#include "Audio/AssignManager.h"
#include "UI/PixelArtAssets.h"

namespace worship
{

/**
 * High-Bit Pixel Art RPG Tactical Assign Matrix Editor Dialog.
 *
 * - Top Strip: Rename, color, and Toggle/Momentary config for CTRL 1..4
 * - Center Table: Up to 16 Boss-style Assign Slots with:
 *     [ON] | [Source (+CC#)] | [Grouped Target Param] | [Min (OFF)] | [Max (ON)] | [Mode] | [X]
 *   rendering real human-readable values (OFF/ON, Dual Worship/Warm Tape, +2.5 dB, 30%, 420 ms)
 * - Bottom Bar: + Add Assign, + Quick Solo Combo template, Restore Factory Defaults
 */
class AssignMatrixDialog final : public juce::Component, private juce::Timer
{
public:
    AssignMatrixDialog(const PixelArtAssets& artAssets,
                       AssignManager& mgr,
                       RigState& state,
                       std::function<void()> onMatrixChangedCb,
                       std::function<void()> onRestoreFactoryCb, RigParamId targetFilter = RigParamId::Count)
        : assets(artAssets),
          assignMgr(mgr),
          rigState(state),
          onChanged(std::move(onMatrixChangedCb)),
          onRestoreFactory(std::move(onRestoreFactoryCb)), filter(targetFilter)
    {
        titleLabel.setText("Assign Matrix", juce::dontSendNotification);
        titleLabel.setFont(juce::FontOptions(17.5f, juce::Font::bold));
        titleLabel.setColour(juce::Label::textColourId, PixelPalette::textPrimary);
        addAndMakeVisible(titleLabel);

        subLabel.setText("Use + MIDI CC para ligar o pedal direto a um parâmetro. CTRL é opcional.",
                         juce::dontSendNotification);
        subLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        subLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
        addAndMakeVisible(subLabel);
        macros.setClickingTogglesState(true);
        macros.onClick=[this]
        {
            subLabel.setText(macros.getToggleState()
                ? "Cor do botão • Alternar muda a cada toque • Segurar atua enquanto pressionado."
                : "Use + MIDI CC para ligar o pedal direto a um parâmetro. CTRL é opcional.",juce::dontSendNotification);
            resized();
            repaint();
        };
        addAndMakeVisible(macros);

        // Top Strip: CTRL 1..4 Editors
        static const char* kKeys[4] = { "[Q] CTRL 1", "[W] CTRL 2", "[E] CTRL 3", "[R] CTRL 4" };
        for (int i = 0; i < AssignManager::kNumCtrlMacros; ++i)
        {
            auto& ce = ctrlEditors[static_cast<size_t>(i)];
            const auto& cfg = assignMgr.getCtrlMacro(i);

            ce.header.setText(kKeys[i], juce::dontSendNotification);
            ce.header.setFont(juce::FontOptions(9.0f, juce::Font::bold));
            ce.header.setColour(juce::Label::textColourId, AssignManager::getCtrlColour(cfg.color));
            addAndMakeVisible(ce.header);

            ce.nameEdit.setText(cfg.label, juce::dontSendNotification);
            ce.nameEdit.setInputRestrictions(10);
            ce.nameEdit.setFont(assets.makeFont(13.5f, true));
            ce.nameEdit.onTextChange = [this, i]
            {
                auto txt = ctrlEditors[static_cast<size_t>(i)].nameEdit.getText().trim().toUpperCase().substring(0, 10);
                assignMgr.getCtrlMacro(i).label = txt.isEmpty() ? ("CTRL " + juce::String(i + 1)) : txt;
                notifyChanged();
            };
            addAndMakeVisible(ce.nameEdit);
            if(i==0) focusTextOnOpen(ce.nameEdit);

            ce.colorBox.addItem("Ouro", 1);
            ce.colorBox.addItem("Carmim", 2);
            ce.colorBox.addItem("Ciano", 3);
            ce.colorBox.addItem("Esmeralda", 4);
            ce.colorBox.addItem("Violeta", 5);
            ce.colorBox.setSelectedId(static_cast<int>(cfg.color) + 1, juce::dontSendNotification);
            ce.colorBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
            ce.colorBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
            ce.colorBox.onChange = [this, i]
            {
                const auto col = static_cast<CtrlColor>(std::clamp(ctrlEditors[static_cast<size_t>(i)].colorBox.getSelectedId() - 1, 0, 4));
                assignMgr.getCtrlMacro(i).color = col;
                ctrlEditors[static_cast<size_t>(i)].header.setColour(juce::Label::textColourId, AssignManager::getCtrlColour(col));
                notifyChanged();
            };
            addAndMakeVisible(ce.colorBox);

            ce.modeBtn.setButtonText(cfg.momentary ? "Segurar" : "Alternar");
            ce.modeBtn.setColour(juce::TextButton::buttonColourId,
                                 cfg.momentary ? juce::Colour(0xFF68E6B1) : juce::Colour(0xFF0F766E));
            ce.modeBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
            ce.modeBtn.onClick = [this, i]
            {
                auto& m = assignMgr.getCtrlMacro(i);
                m.momentary = !m.momentary;
                auto& btn = ctrlEditors[static_cast<size_t>(i)].modeBtn;
                btn.setButtonText(m.momentary ? "Segurar" : "Alternar");
                btn.setColour(juce::TextButton::buttonColourId,
                              m.momentary ? juce::Colour(0xFF68E6B1) : juce::Colour(0xFF0F766E));
                notifyChanged();
            };
            addAndMakeVisible(ce.modeBtn);
        }

        // Column header strip
        static constexpr const char* titles[] = { "ON", "SOURCE", "TARGET", "MIN", "MAX", "MODE" };
        for (size_t i = 0; i < headings.size(); ++i)
        {
            auto& label = headings[i];
            label.setText(titles[i], juce::dontSendNotification);
            label.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
            addAndMakeVisible(label);
        }

        viewport.setViewedComponent(&listContainer, false);
        viewport.setScrollBarsShown(true, false);
        addAndMakeVisible(viewport);

        addButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF68E6B1));
        addButton.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        auto addRule = [this](AssignSourceType source)
        {
            AssignSlot s;
            s.enabled     = true;
            s.source      = source;
            s.target      = RigParamId::SoloBoostDb;
            s.minValue    = 0.0f;
            s.maxValue    = 2.5f / 6.0f;
            s.triggerMode = AssignTriggerMode::Toggle;
            if (filtered())
            {
                s.target = filter;
                s.maxValue = 1.0f;
                if (source == AssignSourceType::MidiCc || source == AssignSourceType::ExpPedal)
                    s.triggerMode = AssignTriggerMode::Continuous;
            }
            if (assignMgr.addSlot(s))
            {
                rebuildRows();
                viewport.setViewPosition(0, listContainer.getHeight());
                notifyChanged();
            }
        };
        addButton.onClick=[addRule]{ addRule(AssignSourceType::Ctrl1); };
        midiButton.onClick=[addRule]{ addRule(AssignSourceType::MidiCc); };
        addAndMakeVisible(midiButton);
        addAndMakeVisible(addButton);

        quickSoloButton.setColour(juce::TextButton::buttonColourId, PixelPalette::bbGold.darker(0.25f));
        quickSoloButton.setColour(juce::TextButton::textColourOffId, PixelPalette::outlineDark);
        quickSoloButton.setTooltip("Adds TS8 ON + Solo Boost +2.5dB + Delay Mode->Warm Tape + Delay/Reverb Mix reduction on CTRL 1");
        quickSoloButton.onClick = [this]
        {
            assignMgr.addQuickSoloCombo(0);
            syncCtrlEditorsFromManager();
            rebuildRows();
            notifyChanged();
        };
        addAndMakeVisible(quickSoloButton);

        restoreFactoryButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF1A292E));
        restoreFactoryButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
        restoreFactoryButton.setTooltip("Restore missing factory presets in 01 - Worship & 02 - Gospel Groove without overwriting edited files.");
        restoreFactoryButton.onClick = [this]
        {
            if (onRestoreFactory)
                onRestoreFactory();
            syncCtrlEditorsFromManager();
            rebuildRows();
        };
        addAndMakeVisible(restoreFactoryButton);

        footerHintLabel.setText("SET MIN / MAX captura o valor atual. Salve o preset.",
                                juce::dontSendNotification);
        footerHintLabel.setFont(juce::FontOptions(8.5f, juce::Font::plain));
        footerHintLabel.setColour(juce::Label::textColourId, PixelPalette::textMuted);
        footerHintLabel.setJustificationType(juce::Justification::centredRight);
        addAndMakeVisible(footerHintLabel);

        if (filtered())
        {
            titleLabel.setText("ASSIGN  /  " + AssignManager::getParamDisplayName(filter), juce::dontSendNotification);
            subLabel.setText("Regras deste preset. Escolha uma fonte e salve o preset.", juce::dontSendNotification);
            quickSoloButton.setButtonText("+ EXP PEDAL");
            quickSoloButton.setTooltip("Adicionar pedal de expressao com curva continua");
            quickSoloButton.onClick = [addRule] { addRule(AssignSourceType::ExpPedal); };
            restoreFactoryButton.setVisible(false);
        }
        rebuildRows();
        setSize(1020, filtered() ? 440 : 620);
    }

    ~AssignMatrixDialog() override { stopLearning(); }

    static void show(const PixelArtAssets& artAssets,
                     AssignManager& mgr,
                     RigState& state,
                     juce::Component* parent,
                     std::function<void()> onMatrixChangedCb,
                     std::function<void()> onRestoreFactoryCb, RigParamId targetFilter = RigParamId::Count)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.dialogTitle = "Rig Dos Lanterna - Assign Matrix";
        opts.dialogBackgroundColour = PixelPalette::bgCanvas;
        opts.content.setOwned(new AssignMatrixDialog(artAssets, mgr, state,
                                                     std::move(onMatrixChangedCb),
                                                     std::move(onRestoreFactoryCb), targetFilter));
        opts.componentToCentreAround = parent;
        opts.useNativeTitleBar = false;
        opts.resizable = true;
        if (auto* window = opts.launchAsync())
            window->setResizeLimits(820, 420, 2400, 1600);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(PixelPalette::bgCanvas);
        PixelArtAssets::drawPixelFrame(g, getLocalBounds().reduced(8),
                                       PixelPalette::panelBody, PixelPalette::outlineDark,
                                       PixelPalette::bevelLight, PixelPalette::bevelShadow, false);
        LanternUI::mark(g, { 17.f, 20.f, 32.f, 32.f });

        // Frame around CTRL 1..4 strip
        if (macros.getToggleState()) PixelArtAssets::drawPixelFrame(g, ctrlStripBounds,
                                       PixelPalette::panelWell, PixelPalette::outlineDark,
                                       PixelPalette::bevelLight, PixelPalette::bevelShadow, false);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(16);

        auto hdr = b.removeFromTop(36);
        macros.setBounds(hdr.removeFromRight(126));
        midiButton.setBounds(hdr.removeFromRight(115).reduced(3,1));
        hdr.removeFromLeft(40);
        titleLabel.setBounds(hdr.removeFromTop(20));
        subLabel.setBounds(hdr);
        b.removeFromTop(6);

        const bool visible=macros.getToggleState();
        ctrlStripBounds = b.removeFromTop(visible ? 78 : 0);
        auto cs = ctrlStripBounds.reduced(8, 6);
        const int colW = (cs.getWidth() - 18) / 4;
        for (int i = 0; i < AssignManager::kNumCtrlMacros; ++i)
        {
            auto col = (i < 3) ? cs.removeFromLeft(colW) : cs;
            if (i < 3) cs.removeFromLeft(6);

            auto& ce = ctrlEditors[static_cast<size_t>(i)];
            ce.header.setVisible(visible);
            ce.nameEdit.setVisible(visible);
            ce.colorBox.setVisible(visible);
            ce.modeBtn.setVisible(visible);
            if (!visible) continue;
            auto topRow = col.removeFromTop(30);
            ce.header.setBounds(topRow.removeFromLeft(76));
            ce.nameEdit.setBounds(topRow);
            col.removeFromTop(4);
            ce.colorBox.setBounds(col.removeFromLeft(col.getWidth() / 2 - 2));
            col.removeFromLeft(4);
            ce.modeBtn.setBounds(col);
        }

        b.removeFromTop(8);
        auto header = b.removeFromTop(26).withWidth(b.getWidth() - 16).reduced(4, 0);
        headings[0].setBounds(header.removeFromLeft(32));
        headings[1].setBounds(header.removeFromLeft(156));
        headings[2].setBounds(header.removeFromLeft(196));
        header.removeFromRight(33);
        headings[5].setBounds(header.removeFromRight(78));
        header.removeFromRight(6);
        headings[3].setBounds(header.removeFromLeft((header.getWidth() - 6) / 2));
        headings[4].setBounds(header.withTrimmedLeft(6));
        b.removeFromTop(2);

        auto bottomBar = b.removeFromBottom(30);
        b.removeFromBottom(6);
        addButton.setBounds(bottomBar.removeFromLeft(118));
        bottomBar.removeFromLeft(6);
        quickSoloButton.setBounds(bottomBar.removeFromLeft(154));
        bottomBar.removeFromLeft(6);
        restoreFactoryButton.setBounds(bottomBar.removeFromLeft(138));
        bottomBar.removeFromLeft(8);
        footerHintLabel.setBounds(bottomBar);

        viewport.setBounds(b);
        layoutRows();
    }

private:
    struct CtrlEditorGroup
    {
        juce::Label      header;
        juce::TextEditor nameEdit;
        juce::ComboBox   colorBox;
        juce::TextButton modeBtn { "Alternar" };
    };

    class AssignRowWidget final : public juce::Component
    {
    public:
        AssignRowWidget(int rowIdx,
                        AssignManager& mgr,
                        RigState& state,
                        std::function<void()> onSlotEdited,
                        std::function<void(int)> onDelete)
            : index(rowIdx), assignMgr(mgr), rigState(state),
              onEdited(std::move(onSlotEdited)), onDel(std::move(onDelete))
        {
            const auto& slot = assignMgr.getSlots()[static_cast<size_t>(index)];

            enableToggle.setToggleState(slot.enabled, juce::dontSendNotification);
            enableToggle.setColour(juce::ToggleButton::tickColourId, PixelPalette::ts8Glow);
            enableToggle.onClick = [this]
            {
                auto& s = getSlot();
                s.enabled = enableToggle.getToggleState();
                repaint();
                assignMgr.syncToRtTable();
                onEdited();
            };
            addAndMakeVisible(enableToggle);

            for (int i = 0; i < static_cast<int>(AssignSourceType::Count); ++i)
                sourceBox.addItem(AssignManager::getSourceDisplayName(static_cast<AssignSourceType>(i)), i + 1);
            sourceBox.setSelectedId(static_cast<int>(slot.source) + 1, juce::dontSendNotification);
            sourceBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
            sourceBox.setColour(juce::ComboBox::textColourId, PixelPalette::textGold);
            sourceBox.onChange = [this]
            {
                auto& s = getSlot();
                s.source = static_cast<AssignSourceType>(std::clamp(sourceBox.getSelectedId() - 1, 0, static_cast<int>(AssignSourceType::Count) - 1));
                if (s.source == AssignSourceType::ExpPedal) s.triggerMode = AssignTriggerMode::Continuous;
                updateCcVisibility();
                assignMgr.syncToRtTable();
                onEdited();
            };
            addAndMakeVisible(sourceBox);

            for (int cc = 0; cc < 128; ++cc)
                ccBox.addItem("CC " + juce::String(cc), cc + 1);
            ccBox.setSelectedId(std::clamp(slot.midiCc, 0, 127) + 1, juce::dontSendNotification);
            ccBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
            ccBox.setColour(juce::ComboBox::textColourId, PixelPalette::inputCyan);
            ccBox.onChange = [this]
            {
                getSlot().midiCc = std::clamp(ccBox.getSelectedId() - 1, 0, 127);
                assignMgr.syncToRtTable();
                onEdited();
            };
            addAndMakeVisible(ccBox);

            // Grouped Target Parameter Dropdown
            juce::String lastGroup;
            for (int i = 0; i < static_cast<int>(RigParamId::Count); ++i)
            {
                // Retain legacy parameter IDs for old patches without offering the removed mixer.
                if (i == int(RigParamId::CabIrBlend) || i == int(RigParamId::CabStereoSpread)) continue;
                const auto pid = static_cast<RigParamId>(i);
                const auto grp = AssignManager::getParamGroupName(pid);
                if (grp != lastGroup)
                {
                    if (lastGroup.isNotEmpty())
                        targetBox.addSeparator();
                    targetBox.addSectionHeading(grp.toUpperCase());
                    lastGroup = grp;
                }
                targetBox.addItem("[" + grp + "] " + AssignManager::getParamDisplayName(pid), i + 1);
            }
            targetBox.setSelectedId(static_cast<int>(slot.target) + 1, juce::dontSendNotification);
            targetBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
            targetBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
            targetBox.onChange = [this]
            {
                auto& s = getSlot();
                s.target = static_cast<RigParamId>(std::clamp(targetBox.getSelectedId() - 1, 0, static_cast<int>(RigParamId::Count) - 1));
                // Smart default Min = current value in RigState, Max = musical opposite
                const float cur = AssignManager::readParamFromState(s.target, rigState);
                const auto kind = AssignManager::getParamValueKind(s.target);
                s.minValue = cur;
                if (kind == ParamValueKind::Bool)
                    s.maxValue = (cur >= 0.5f) ? 0.0f : 1.0f;
                else if (kind == ParamValueKind::Discrete)
                    s.maxValue = static_cast<float>((juce::roundToInt(cur) + 1) % std::max(2, AssignManager::getDiscreteCount(s.target)));
                else
                    s.maxValue = (cur > 0.6f) ? std::max(0.0f, cur - 0.25f) : std::min(1.0f, cur + 0.30f);

                refreshValueControls();
                assignMgr.syncToRtTable();
                onEdited();
            };
            addAndMakeVisible(targetBox);

            // Min / Max discrete combos
            minCombo.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
            minCombo.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
            minCombo.onChange = [this]
            {
                getSlot().minValue = static_cast<float>(std::max(0, minCombo.getSelectedId() - 1));
                assignMgr.syncToRtTable();
                onEdited();
            };
            addChildComponent(minCombo);

            maxCombo.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
            maxCombo.setColour(juce::ComboBox::textColourId, PixelPalette::textGold);
            maxCombo.onChange = [this]
            {
                getSlot().maxValue = static_cast<float>(std::max(0, maxCombo.getSelectedId() - 1));
                assignMgr.syncToRtTable();
                onEdited();
            };
            addChildComponent(maxCombo);

            // Min / Max continuous sliders + human-readable labels
            auto setupValSlider = [this](juce::Slider& sld, juce::Label& lbl, bool isMax)
            {
                sld.setSliderStyle(juce::Slider::LinearHorizontal);
                sld.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
                sld.setRange(0.0, 1.0, 0.005);
                sld.setColour(juce::Slider::trackColourId, isMax ? PixelPalette::textGold : PixelPalette::inputCyan);
                sld.onValueChange = [this, &sld, &lbl, isMax]
                {
                    auto& s = getSlot();
                    const float v = static_cast<float>(sld.getValue());
                    if (isMax) s.maxValue = v;
                    else       s.minValue = v;
                    lbl.setText(AssignManager::formatParamValue(s.target, v), juce::dontSendNotification);
                    assignMgr.syncToRtTable();
                    onEdited();
                };
                addChildComponent(sld);

                lbl.setFont(juce::FontOptions(13.5f, juce::Font::bold));
                lbl.getProperties().set("mono", true);
                lbl.setColour(juce::Label::textColourId, isMax ? PixelPalette::textGold : PixelPalette::textPrimary);
                lbl.setJustificationType(juce::Justification::centredRight);
                addChildComponent(lbl);
            };
            setupValSlider(minSlider, minValLabel, false);
            setupValSlider(maxSlider, maxValLabel, true);

            modeBox.addItem("TOG", 1);
            modeBox.addItem("MOM", 2);
            modeBox.addItem("CONT", 3);
            modeBox.setSelectedId(static_cast<int>(slot.triggerMode) + 1, juce::dontSendNotification);
            modeBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
            modeBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
            modeBox.onChange = [this]
            {
                getSlot().triggerMode = static_cast<AssignTriggerMode>(std::clamp(modeBox.getSelectedId() - 1, 0, 2));
                updateCcVisibility();
                assignMgr.syncToRtTable();
                onEdited();
            };
            addAndMakeVisible(modeBox);

            curveBox.addItemList({"Linear","Exponencial","Logarítmica"},1);
            curveBox.setSelectedId(int(slot.curve)+1,juce::dontSendNotification);
            curveBox.onChange=[this]
            {
                getSlot().curve=AssignCurve(curveBox.getSelectedId()-1);
                assignMgr.syncToRtTable();
                onEdited();
            };
            addAndMakeVisible(curveBox);
            learn.setTooltip("Captura CC em Omni. Use CONT para pedal ou knob. CC 0 e 32 exigem escolha manual.");
            addAndMakeVisible(learn);
            for(auto* button : {&setMin,&setMax})
            {
                button->setTooltip("Capturar o valor atual do parametro");
                button->onClick=[this,button]
                {
                    auto& rule=getSlot();
                    (button==&setMin ? rule.minValue : rule.maxValue)=AssignManager::readParamFromState(rule.target,rigState);
                    refreshValueControls();
                    assignMgr.syncToRtTable();
                    onEdited();
                };
                addAndMakeVisible(*button);
            }

            invert.onClick = [this]
            {
                auto& rule = getSlot();
                std::swap(rule.minValue, rule.maxValue);
                refreshValueControls();
                assignMgr.syncToRtTable();
                onEdited();
            };
            addAndMakeVisible(invert);

            delButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF4A1A26));
            delButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFFCA5A5));
            delButton.onClick = [this] { onDel(index); };
            addAndMakeVisible(delButton);

            updateCcVisibility();
            refreshValueControls();
        }

        juce::TextButton learn {"LEARN CC"};
        juce::TextButton invert { "INVERTER" };
        void lockTarget() { targetBox.setEnabled(false); }
        void acceptCc(int cc)
        {
            auto& rule=getSlot();
            if (rule.source==AssignSourceType::ExpPedal) rule.triggerMode=AssignTriggerMode::Continuous;
            rule.source=AssignSourceType::MidiCc;
            rule.midiCc=cc;
            rule.midiChannel=0;
            sourceBox.setSelectedId(int(rule.source)+1,juce::dontSendNotification);
            ccBox.setSelectedId(cc+1,juce::dontSendNotification);
            updateCcVisibility();
            assignMgr.syncToRtTable();
            onEdited();
        }

        void paint(juce::Graphics& g) override
        {
            auto card = getLocalBounds().toFloat().reduced(0.5f, 2.5f);
            g.setColour(enableToggle.getToggleState() ? PixelPalette::bgHudBar : PixelPalette::panelWell);
            g.fillRoundedRectangle(card, 7.f);
            g.setColour(isMouseOver(true) ? PixelPalette::bevelLight : LanternUI::line);
            g.drawRoundedRectangle(card, 7.f, 1.f);
        }

        void resized() override
        {
            auto card = getLocalBounds().reduced(4, 7);
            auto r = card.removeFromTop(30);
            card.removeFromTop(4);
            enableToggle.setBounds(r.removeFromLeft(28));
            r.removeFromLeft(4);

            const bool showCc = (getSlot().source == AssignSourceType::MidiCc);
            auto srcArea = r.removeFromLeft(150);
            if (showCc)
            {
                sourceBox.setBounds(srcArea.removeFromLeft(88));
                srcArea.removeFromLeft(2);
                ccBox.setBounds(srcArea);
            }
            else
            {
                sourceBox.setBounds(srcArea);
            }

            r.removeFromLeft(6);
            targetBox.setBounds(r.removeFromLeft(190));
            r.removeFromLeft(6);

            delButton.setBounds(r.removeFromRight(28));
            r.removeFromRight(5);
            modeBox.setBounds(r.removeFromRight(78));
            r.removeFromRight(6);

            const int halfW = (r.getWidth() - 6) / 2;
            auto minArea = r.removeFromLeft(halfW);
            r.removeFromLeft(6);
            auto maxArea = r;
            learn.setBounds(sourceBox.getX(),card.getY(),150,card.getHeight());
            curveBox.setBounds(targetBox.getX(),card.getY(),190,card.getHeight());
            setMin.setBounds(minArea.withY(card.getY()).withHeight(card.getHeight()));
            setMax.setBounds(maxArea.withY(card.getY()).withHeight(card.getHeight()));
            invert.setBounds(modeBox.getX(), card.getY(), delButton.getRight()-modeBox.getX(), card.getHeight());

            minCombo.setBounds(minArea);
            maxCombo.setBounds(maxArea);

            auto minLblArea = minArea.removeFromRight(58);
            minValLabel.setBounds(minLblArea);
            minSlider.setBounds(minArea);

            auto maxLblArea = maxArea.removeFromRight(58);
            maxValLabel.setBounds(maxLblArea);
            maxSlider.setBounds(maxArea);
        }

    private:
        AssignSlot& getSlot() { return assignMgr.getSlots()[static_cast<size_t>(index)]; }

        void updateCcVisibility()
        {
            const auto& rule=getSlot();
            const bool exp=rule.source==AssignSourceType::ExpPedal;
            const bool cc=rule.source==AssignSourceType::MidiCc;
            ccBox.setVisible(cc);
            modeBox.setSelectedId(exp ? 3 : int(rule.triggerMode)+1,juce::dontSendNotification);
            modeBox.setEnabled(!exp);
            curveBox.setVisible(exp || (cc && rule.triggerMode==AssignTriggerMode::Continuous));
            resized();
        }

        void refreshValueControls()
        {
            const auto& s = getSlot();
            const auto kind = AssignManager::getParamValueKind(s.target);
            const bool isCont = (kind == ParamValueKind::Continuous);

            minCombo.setVisible(!isCont);
            maxCombo.setVisible(!isCont);
            minSlider.setVisible(isCont);
            minValLabel.setVisible(isCont);
            maxSlider.setVisible(isCont);
            maxValLabel.setVisible(isCont);

            if (!isCont)
            {
                const auto opts = (kind == ParamValueKind::Bool)
                    ? juce::StringArray { "OFF", "ON" }
                    : AssignManager::getDiscreteOptions(s.target);

                minCombo.clear(juce::dontSendNotification);
                maxCombo.clear(juce::dontSendNotification);
                for (int i = 0; i < opts.size(); ++i)
                {
                    minCombo.addItem(opts[i], i + 1);
                    maxCombo.addItem(opts[i], i + 1);
                }
                minCombo.setSelectedId(std::clamp(juce::roundToInt(s.minValue), 0, opts.size() - 1) + 1, juce::dontSendNotification);
                maxCombo.setSelectedId(std::clamp(juce::roundToInt(s.maxValue), 0, opts.size() - 1) + 1, juce::dontSendNotification);
            }
            else
            {
                minSlider.setValue(std::clamp(s.minValue, 0.0f, 1.0f), juce::dontSendNotification);
                maxSlider.setValue(std::clamp(s.maxValue, 0.0f, 1.0f), juce::dontSendNotification);
                minValLabel.setText(AssignManager::formatParamValue(s.target, s.minValue), juce::dontSendNotification);
                maxValLabel.setText(AssignManager::formatParamValue(s.target, s.maxValue), juce::dontSendNotification);
            }
        }

        int                      index;
        AssignManager&           assignMgr;
        RigState&                rigState;
        std::function<void()>    onEdited;
        std::function<void(int)> onDel;

        juce::ToggleButton enableToggle;
        juce::ComboBox     sourceBox;
        juce::ComboBox     ccBox;
        juce::ComboBox     targetBox;
        juce::ComboBox     minCombo, maxCombo;
        juce::Slider       minSlider, maxSlider;
        juce::Label        minValLabel, maxValLabel;
        juce::ComboBox     modeBox;
        juce::ComboBox     curveBox;
        juce::TextButton   setMin {"SET MIN"}, setMax {"SET MAX"};
        juce::TextButton   delButton { "X" };
    };

    void syncCtrlEditorsFromManager()
    {
        for (int i = 0; i < AssignManager::kNumCtrlMacros; ++i)
        {
            const auto& cfg = assignMgr.getCtrlMacro(i);
            auto& ce = ctrlEditors[static_cast<size_t>(i)];
            ce.nameEdit.setText(cfg.label, juce::dontSendNotification);
            ce.colorBox.setSelectedId(static_cast<int>(cfg.color) + 1, juce::dontSendNotification);
            ce.header.setColour(juce::Label::textColourId, AssignManager::getCtrlColour(cfg.color));
            ce.modeBtn.setButtonText(cfg.momentary ? "Segurar" : "Alternar");
            ce.modeBtn.setColour(juce::TextButton::buttonColourId,
                                 cfg.momentary ? juce::Colour(0xFF68E6B1) : juce::Colour(0xFF0F766E));
        }
    }

    void notifyChanged()
    {
        if (onChanged)
            onChanged();
    }

    int learning=-1;
    void stopLearning()
    {
        stopTimer();
        if (learning>=0)
        {
            assignMgr.cancelLearn();
            rows[size_t(learning)]->learn.setButtonText("LEARN CC");
            footerHintLabel.setText("SET MIN / MAX captura o valor atual. Salve o preset.",juce::dontSendNotification);
            learning=-1;
        }
    }
    void timerCallback() override
    {
        const int cc=assignMgr.learnedCc();
        if (cc==-2 || learning<0) return;
        const int i=learning;
        stopLearning();
        if (cc>=0 && i<int(rows.size())) rows[size_t(i)]->acceptCc(cc);
    }
    void rebuildRows()
    {
        stopLearning();
        rows.clear();
        emptyLabel.setVisible(false);

        const int count = static_cast<int>(assignMgr.getSlots().size());
        addButton.setEnabled(count < AssignManager::kMaxAssignSlots);
        midiButton.setEnabled(addButton.isEnabled());
        quickSoloButton.setEnabled(filtered() ? addButton.isEnabled() : count + 4 <= AssignManager::kMaxAssignSlots);
        addButton.setButtonText(juce::String(filtered() ? "+ CTRL (" : "+ ADD (") + juce::String(count) + "/16)");

        const auto& rules = assignMgr.getSlots();
        if (count == 0 || (filtered() && std::none_of(rules.begin(), rules.end(),
                [this](const AssignSlot& rule) { return rule.target == filter; })))
        {
            emptyLabel.setText(!addButton.isEnabled() ? "16/16 - Libere uma regra na matriz ASSIGN."
                               : filtered() ? "Escolha + EXP PEDAL, + MIDI CC ou + CTRL."
                                            : "Choose + ADD to create your first assignment.",
                               juce::dontSendNotification);
            emptyLabel.setFont(juce::FontOptions(10.0f, juce::Font::plain));
            emptyLabel.setColour(juce::Label::textColourId, PixelPalette::textMuted);
            emptyLabel.setJustificationType(juce::Justification::centred);
            listContainer.addAndMakeVisible(emptyLabel);
            emptyLabel.setVisible(true);
        }
        else
        {
            for (int i = 0; i < count; ++i)
            {
                if (filtered() && rules[size_t(i)].target != filter) continue;
                auto row = std::make_unique<AssignRowWidget>(
                    i, assignMgr, rigState,
                    [this] { notifyChanged(); },
                    [this](int delIdx)
                    {
                        assignMgr.removeSlot(delIdx);
                        rebuildRows();
                        notifyChanged();
                    });
                if (filtered()) row->lockTarget();
                row->learn.onClick=[this,i = int(rows.size())]
                {
                    const bool cancel=learning==i;
                    stopLearning();
                    if(cancel) return;
                    learning=i;
                    rows[size_t(i)]->learn.setButtonText("CANCELAR");
                    footerHintLabel.setText("Mova o pedal ou pressione um botão MIDI CC.",juce::dontSendNotification);
                    assignMgr.beginLearn();
                    startTimerHz(30);
                };
                listContainer.addAndMakeVisible(*row);
                rows.push_back(std::move(row));
            }
        }
        layoutRows();
    }

    void layoutRows()
    {
        const int w = std::max(720, viewport.getWidth() - 16);
        constexpr int rowH = 74;
        if (rows.empty())
        {
            listContainer.setSize(w, 80);
            emptyLabel.setBounds(0, 20, w, 40);
            return;
        }
        listContainer.setSize(w, std::max(viewport.getHeight(), static_cast<int>(rows.size()) * rowH + 6));
        int y = 2;
        for (auto& r : rows)
        {
            r->setBounds(0, y, w, rowH);
            y += rowH;
        }
    }

    const PixelArtAssets& assets;
    AssignManager&        assignMgr;
    RigState&             rigState;
    std::function<void()> onChanged;
    std::function<void()> onRestoreFactory;
    const RigParamId filter;
    bool filtered() const noexcept { return filter != RigParamId::Count; }

    juce::Label titleLabel;
    juce::Label subLabel;
    std::array<juce::Label, 6> headings;
    juce::Label footerHintLabel;
    juce::TextButton macros{"CTRL 1-4"},midiButton{"+ MIDI CC"};
    juce::Rectangle<int> ctrlStripBounds;

    std::array<CtrlEditorGroup, AssignManager::kNumCtrlMacros> ctrlEditors;

    juce::Viewport   viewport;
    juce::Component  listContainer;
    juce::Label      emptyLabel;
    std::vector<std::unique_ptr<AssignRowWidget>> rows;

    juce::TextButton addButton            { "+ ADD (0/16)" };
    juce::TextButton quickSoloButton      { "+ QUICK SOLO COMBO" };
    juce::TextButton restoreFactoryButton { "RESTORE MISSING" };
};

} // namespace worship
