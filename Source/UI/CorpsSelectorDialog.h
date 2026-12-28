#pragma once

#include <JuceHeader.h>
#include <array>
#include <functional>

#include "UI/CorpsThemeManager.h"
#include "UI/PixelArtAssets.h"

namespace worship
{

/**
 * Spacious, 1-Meter Readable "Tropa & Visual — Rig Dos Lanterna" Selector Panel.
 *
 * - Section 1: 3x3 Lantern Corps Theme Grid (live plugin restyling across all 9 Corps).
 * - Section 2: App & Header Icon Selector (LANTERNA vs ANEL, "Seguir Estilo do Plugin"
 *              or independent Corps icon, live 64x64 + 24x24 preview, and multi-size
 *              .ICO shortcut generator).
 *
 * Strictly Message-Thread UI only — zero audio-thread interaction.
 */
class CorpsSelectorDialog final : public juce::Component
{
public:
    using ConfigChangedCallback = std::function<void(const CorpsVisualConfig&)>;

    CorpsSelectorDialog(const PixelArtAssets& artAssets, ConfigChangedCallback onChanged)
        : assets(artAssets), onConfigChanged(std::move(onChanged))
    {
        CorpsThemeManager::instance().ensureAllIconsLoaded();

        shapeLanternBtn.setButtonText("LANTERNA");
        shapeLanternBtn.setWantsKeyboardFocus(false);
        shapeLanternBtn.onClick = [this] { applyShape(CorpsIconShape::Lantern); };
        addAndMakeVisible(shapeLanternBtn);

        shapeRingBtn.setButtonText("ANEL");
        shapeRingBtn.setWantsKeyboardFocus(false);
        shapeRingBtn.onClick = [this] { applyShape(CorpsIconShape::Ring); };
        addAndMakeVisible(shapeRingBtn);

        syncToggleBtn.setButtonText("Seguir Estilo do Plugin");
        syncToggleBtn.setWantsKeyboardFocus(false);
        syncToggleBtn.onClick = [this]
        {
            auto cfg = CorpsThemeManager::instance().getVisualConfig();
            cfg.syncIconWithTheme = syncToggleBtn.getToggleState();
            if (!cfg.syncIconWithTheme)
                cfg.customIconCorps = cfg.themeCorps;
            commitConfig(cfg);
        };
        addAndMakeVisible(syncToggleBtn);

        exportIcoBtn.setButtonText("Atualizar Atalhos & .ICO");
        exportIcoBtn.setWantsKeyboardFocus(false);
        exportIcoBtn.setTooltip(juce::String::fromUTF8(
            "Cria ou atualiza os atalhos Rig Dos Lanterna.lnk (Desktop + pasta do app) com o .ICO da Tropa selecionada"));
        exportIcoBtn.onClick = [this]
        {
            juce::String summary;
            if (CorpsThemeManager::instance().updateShortcutLinks(true, &summary))
            {
                statusText = summary;
                statusIsError = false;
            }
            else
            {
                statusText = juce::String::fromUTF8("Falha ao atualizar atalhos/.ICO. Verifique permiss\xC3\xB5" "es da pasta.");
                statusIsError = true;
            }
            repaint();
        };
        addAndMakeVisible(exportIcoBtn);

        closeBtn.setButtonText("Fechar");
        closeBtn.setWantsKeyboardFocus(false);
        closeBtn.onClick = [this]
        {
            if (auto* callout = findParentComponentOfClass<juce::CallOutBox>())
                callout->dismiss();
            else if (auto* dlg = findParentComponentOfClass<juce::DialogWindow>())
                dlg->exitModalState(0);
        };
        addAndMakeVisible(closeBtn);

        syncControlsFromManager();
        setSize(680, 560);
    }

    static void showModalOrCallout(const PixelArtAssets& artAssets,
                                   juce::Component* parent,
                                   juce::Rectangle<int> anchorBounds,
                                   ConfigChangedCallback onChanged)
    {
        auto panel = std::make_unique<CorpsSelectorDialog>(artAssets, std::move(onChanged));
        if (parent != nullptr)
        {
            const int maxW = std::clamp(parent->getWidth() - 40, 540, 700);
            const int maxH = std::clamp(parent->getHeight() - 48, 470, 575);
            panel->setSize(maxW, maxH);
            if (!anchorBounds.isEmpty())
            {
                juce::CallOutBox::launchAsynchronously(std::move(panel), anchorBounds, parent);
                return;
            }
        }

        juce::DialogWindow::LaunchOptions opts;
        opts.content.setOwned(panel.release());
        opts.dialogTitle                  = "Rig Dos Lanterna \xE2\x80\x94 Tropa & Visual";
        opts.dialogBackgroundColour       = juce::Colour(0xFF101317);
        opts.escapeKeyTriggersCloseButton = true;
        opts.useNativeTitleBar            = false;
        opts.resizable                    = false;
        opts.componentToCentreAround      = parent;
        opts.launchAsync();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced(16, 12);

        headerArea = r.removeFromTop(30);
        r.removeFromTop(8);

        // Section 1: 3x3 Lantern Corps Theme Grid (~54% height)
        sec1HeaderArea = r.removeFromTop(22);
        r.removeFromTop(6);
        const int gridH = std::clamp(static_cast<int>(r.getHeight() * 0.56f), 210, 276);
        auto gridArea = r.removeFromTop(gridH);

        const int cols = 3, rows = 3, gapX = 10, gapY = 8;
        const int cellW = (gridArea.getWidth() - gapX * (cols - 1)) / cols;
        const int cellH = (gridArea.getHeight() - gapY * (rows - 1)) / rows;
        for (int i = 0; i < CorpsThemeManager::kNumCorps; ++i)
        {
            const int col = i % cols;
            const int row = i / cols;
            corpsTileBounds[static_cast<size_t>(i)] = juce::Rectangle<int>(
                gridArea.getX() + col * (cellW + gapX),
                gridArea.getY() + row * (cellH + gapY),
                cellW, cellH);
        }

        r.removeFromTop(12);

        // Section 2: App & Header Icon Panel
        sec2BoxBounds = r.removeFromTop(std::max(142, r.getHeight() - 36));
        auto s2 = sec2BoxBounds.reduced(12, 10);
        s2.removeFromTop(22); // Section 2 title

        // Right Live Preview Box (64x64 + 24x24)
        previewBoxBounds = s2.removeFromRight(176);
        s2.removeFromRight(14);

        // Left rows inside Section 2
        auto shapeRow = s2.removeFromTop(30);
        shapeRow.removeFromLeft(118); // "Forma do Ícone:"
        const int shapeBtnW = std::min(126, (shapeRow.getWidth() - 8) / 2);
        shapeLanternBtn.setBounds(shapeRow.removeFromLeft(shapeBtnW));
        shapeRow.removeFromLeft(8);
        shapeRingBtn.setBounds(shapeRow.removeFromLeft(shapeBtnW));

        s2.removeFromTop(8);
        auto syncRow = s2.removeFromTop(26);
        syncToggleBtn.setBounds(syncRow.removeFromLeft(std::min(240, syncRow.getWidth())));

        s2.removeFromTop(8);
        auto customRow = s2.removeFromTop(34);
        const int pillGap = 5;
        const int pillW   = (customRow.getWidth() - pillGap * (CorpsThemeManager::kNumCorps - 1)) / CorpsThemeManager::kNumCorps;
        for (int i = 0; i < CorpsThemeManager::kNumCorps; ++i)
        {
            customIconPillBounds[static_cast<size_t>(i)] = juce::Rectangle<int>(
                customRow.getX() + i * (pillW + pillGap), customRow.getY(), pillW, customRow.getHeight());
        }

        // Footer Bar: Export .ICO + Status + Close
        r.removeFromTop(6);
        footerBounds = r;
        exportIcoBtn.setBounds(footerBounds.removeFromLeft(184));
        closeBtn.setBounds(footerBounds.removeFromRight(92));
    }

    void paint(juce::Graphics& g) override
    {
        auto& mgr = CorpsThemeManager::instance();
        const auto& cfg = mgr.getVisualConfig();

        g.fillAll(juce::Colour(0xFF101317));

        // Top Title Header
        g.setFont(assets.makeFont(18.0f, true));
        g.setColour(LanternUI::hover);
        g.drawText(juce::String::fromUTF8("TROPA & VISUAL  \xE2\x80\x94  RIG DOS LANTERNA"),
                   headerArea, juce::Justification::centredLeft, true);

        g.setColour(LanternUI::line);
        g.fillRect(headerArea.getX(), headerArea.getBottom() + 2, headerArea.getWidth(), 1);

        // Section 1 Header
        g.setFont(assets.makeFont(13.5f, true));
        g.setColour(juce::Colour(0xFFE8EDF2));
        g.drawText(juce::String::fromUTF8("1. ESTILO DO PLUGIN (TROPA)"),
                   sec1HeaderArea, juce::Justification::centredLeft, false);

        // 3x3 Corps Grid Tiles
        const auto& specs = CorpsThemeManager::allSpecs();
        for (int i = 0; i < CorpsThemeManager::kNumCorps; ++i)
        {
            const auto& sp   = specs[static_cast<size_t>(i)];
            const auto  rect = corpsTileBounds[static_cast<size_t>(i)].toFloat();
            const bool  sel  = (cfg.themeCorps == sp.id);
            const bool  hov  = (hoveredThemeTile == i);

            const juce::Colour prim(sp.primaryHex);
            const juce::Colour sec(sp.secondaryHex);
            const juce::Colour deep(sp.deepTintHex);

            g.setColour(sel ? deep.brighter(0.10f) : (hov ? juce::Colour(0xFF1E242D) : juce::Colour(0xFF161B22)));
            g.fillRoundedRectangle(rect, 8.0f);

            // Color swatch accent bar along top edge of tile
            auto swatch = juce::Rectangle<float>(rect.getX() + 10.0f, rect.getY() + 6.0f, rect.getWidth() - 20.0f, 4.0f);
            g.setGradientFill(juce::ColourGradient(prim, swatch.getX(), swatch.getY(), sec, swatch.getRight(), swatch.getY(), false));
            g.fillRoundedRectangle(swatch, 2.0f);

            g.setColour(sel ? sec : (hov ? prim.withAlpha(0.75f) : juce::Colour(0xFF262E38)));
            g.drawRoundedRectangle(rect, 8.0f, sel ? 2.2f : 1.1f);

            // Crisp 44x44 Corps Icon on left
            auto inner = corpsTileBounds[static_cast<size_t>(i)].reduced(10, 12);
            inner.removeFromTop(3);
            auto iconBox = inner.removeFromLeft(44).withSizeKeepingCentre(42, 42);
            const auto& thumb = mgr.getIcon64(sp.id, cfg.iconShape);
            if (thumb.isValid())
            {
                g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
                g.drawImageWithin(thumb, iconBox.getX(), iconBox.getY(), iconBox.getWidth(), iconBox.getHeight(),
                                  juce::RectanglePlacement::centred, false);
            }

            inner.removeFromLeft(8);
            g.setFont(assets.makeFont(13.5f, true));
            g.setColour(juce::Colour(0xFFE8EDF2));
            g.drawFittedText(juce::String::fromUTF8(sp.displayNamePtBr),
                             inner.removeFromTop(20), juce::Justification::centredLeft, 1, 0.80f);

            g.setFont(assets.makeFont(11.5f, false));
            g.setColour(sel ? sec : juce::Colour(0xFFB8C4D0));
            g.drawText(sel ? juce::String::fromUTF8("\xE2\x97\x8F Ativo") : juce::String::fromUTF8(sp.emotionPtBr),
                       inner, juce::Justification::centredLeft, false);
        }

        // Section 2 Frame
        g.setColour(juce::Colour(0xFF161B22));
        g.fillRoundedRectangle(sec2BoxBounds.toFloat(), 8.0f);
        g.setColour(LanternUI::line);
        g.drawRoundedRectangle(sec2BoxBounds.toFloat(), 8.0f, 1.1f);

        auto s2Title = sec2BoxBounds.reduced(12, 8).removeFromTop(20);
        g.setFont(assets.makeFont(13.5f, true));
        g.setColour(juce::Colour(0xFFE8EDF2));
        g.drawText(juce::String::fromUTF8("2. \xC3\x8D" "CONE DO APP & CABE\xC3\x87" "ALHO"),
                   s2Title, juce::Justification::centredLeft, false);

        // Label next to shape buttons
        g.setFont(assets.makeFont(12.5f, true));
        g.setColour(juce::Colour(0xFFB8C4D0));
        g.drawText(juce::String::fromUTF8("Forma do \xC3\x8D" "cone:"),
                   juce::Rectangle<int>(sec2BoxBounds.getX() + 12, shapeLanternBtn.getY(), 114, shapeLanternBtn.getHeight()),
                   juce::Justification::centredLeft, false);

        // 9 Custom Icon Corps Mini-Pills
        const CorpsId activeIconCorps = cfg.effectiveIconCorps();
        for (int i = 0; i < CorpsThemeManager::kNumCorps; ++i)
        {
            const auto& sp = specs[static_cast<size_t>(i)];
            const auto  pr = customIconPillBounds[static_cast<size_t>(i)].toFloat();
            const bool  isChosen = (activeIconCorps == sp.id);
            const bool  hov      = (hoveredIconPill == i);
            const float alpha    = cfg.syncIconWithTheme ? 0.62f : 1.0f;

            const juce::Colour prim(sp.primaryHex);
            const juce::Colour deep(sp.deepTintHex);

            g.setColour((isChosen ? deep.brighter(0.15f) : juce::Colour(0xFF101317)).withMultipliedAlpha(alpha));
            g.fillRoundedRectangle(pr, 6.0f);
            g.setColour((isChosen ? prim : (hov ? prim.withAlpha(0.75f) : juce::Colour(0xFF28303C))).withMultipliedAlpha(alpha));
            g.drawRoundedRectangle(pr, 6.0f, isChosen ? 2.0f : 1.0f);

            const auto& mini = mgr.getIcon36(sp.id, cfg.iconShape);
            if (mini.isValid())
            {
                auto ib = customIconPillBounds[static_cast<size_t>(i)].reduced(4);
                g.setOpacity(alpha);
                g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
                g.drawImageWithin(mini, ib.getX(), ib.getY(), ib.getWidth(), ib.getHeight(),
                                  juce::RectanglePlacement::centred, false);
                g.setOpacity(1.0f);
            }
        }

        // Right Live Preview Box (64x64 & 24x24)
        g.setColour(juce::Colour(0xFF101317));
        g.fillRoundedRectangle(previewBoxBounds.toFloat(), 7.0f);
        g.setColour(LanternUI::mint.withAlpha(0.55f));
        g.drawRoundedRectangle(previewBoxBounds.toFloat(), 7.0f, 1.2f);

        auto pv = previewBoxBounds.reduced(8, 6);
        g.setFont(assets.makeFont(11.5f, true));
        g.setColour(juce::Colour(0xFFB8C4D0));
        g.drawText(juce::String::fromUTF8("PR\xC3\x89VIA AO VIVO"), pv.removeFromTop(16), juce::Justification::centred, false);

        const auto& img64 = mgr.getActiveIcon64();
        const auto& img36 = mgr.getActiveHeaderIcon36();
        auto pvBody = pv.reduced(4, 2);
        auto left64 = pvBody.removeFromLeft(pvBody.getWidth() * 3 / 5);
        auto right24 = pvBody;

        if (img64.isValid())
        {
            auto b64 = left64.removeFromTop(left64.getHeight() - 14).withSizeKeepingCentre(64, 64);
            g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
            g.drawImageWithin(img64, b64.getX(), b64.getY(), 64, 64, juce::RectanglePlacement::centred, false);
        }
        g.setFont(assets.makeMonoFont(10.5f, true));
        g.setColour(juce::Colour(0xFF8A97A6));
        g.drawText("64x64", left64, juce::Justification::centred, false);

        if (img36.isValid())
        {
            auto b24 = right24.removeFromTop(right24.getHeight() - 14).withSizeKeepingCentre(24, 24);
            g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
            g.drawImageWithin(img36, b24.getX(), b24.getY(), 24, 24, juce::RectanglePlacement::centred, false);
        }
        g.drawText("24x24", right24, juce::Justification::centred, false);

        // Status Feedback Label in Footer
        if (statusText.isNotEmpty())
        {
            auto stRect = footerBounds.withLeft(exportIcoBtn.getRight() + 10).withRight(closeBtn.getX() - 10);
            g.setFont(assets.makeFont(12.0f, true));
            g.setColour(statusIsError ? juce::Colour(0xFFFCA5A5) : LanternUI::hover);
            g.drawFittedText(statusText, stRect, juce::Justification::centredLeft, 1);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        int nextThemeHov = -1;
        for (int i = 0; i < CorpsThemeManager::kNumCorps; ++i)
            if (corpsTileBounds[static_cast<size_t>(i)].contains(e.getPosition()))
                nextThemeHov = i;

        int nextIconHov = -1;
        for (int i = 0; i < CorpsThemeManager::kNumCorps; ++i)
            if (customIconPillBounds[static_cast<size_t>(i)].contains(e.getPosition()))
                nextIconHov = i;

        if (nextThemeHov != hoveredThemeTile || nextIconHov != hoveredIconPill)
        {
            hoveredThemeTile = nextThemeHov;
            hoveredIconPill  = nextIconHov;
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (hoveredThemeTile != -1 || hoveredIconPill != -1)
        {
            hoveredThemeTile = -1;
            hoveredIconPill  = -1;
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!e.mods.isLeftButtonDown())
            return;

        for (int i = 0; i < CorpsThemeManager::kNumCorps; ++i)
        {
            if (corpsTileBounds[static_cast<size_t>(i)].contains(e.getPosition()))
            {
                auto cfg = CorpsThemeManager::instance().getVisualConfig();
                cfg.themeCorps = static_cast<CorpsId>(i);
                commitConfig(cfg);
                return;
            }
        }

        for (int i = 0; i < CorpsThemeManager::kNumCorps; ++i)
        {
            if (customIconPillBounds[static_cast<size_t>(i)].contains(e.getPosition()))
            {
                auto cfg = CorpsThemeManager::instance().getVisualConfig();
                cfg.syncIconWithTheme = false;
                cfg.customIconCorps   = static_cast<CorpsId>(i);
                commitConfig(cfg);
                return;
            }
        }
    }

private:
    void applyShape(CorpsIconShape nextShape)
    {
        auto cfg = CorpsThemeManager::instance().getVisualConfig();
        cfg.iconShape = nextShape;
        commitConfig(cfg);
    }

    void commitConfig(const CorpsVisualConfig& cfg)
    {
        if (onConfigChanged)
            onConfigChanged(cfg);
        statusText = juce::String::fromUTF8("\xE2\x9C\x93 Tema, janela e atalhos (.LNK) atualizados!");
        statusIsError = false;
        syncControlsFromManager();
        repaint();
    }

    void syncControlsFromManager()
    {
        const auto& cfg = CorpsThemeManager::instance().getVisualConfig();
        const bool isRing = (cfg.iconShape == CorpsIconShape::Ring);
        shapeLanternBtn.setToggleState(!isRing, juce::dontSendNotification);
        shapeRingBtn.setToggleState(isRing, juce::dontSendNotification);
        syncToggleBtn.setToggleState(cfg.syncIconWithTheme, juce::dontSendNotification);
    }

    const PixelArtAssets& assets;
    ConfigChangedCallback onConfigChanged;

    juce::Rectangle<int> headerArea;
    juce::Rectangle<int> sec1HeaderArea;
    juce::Rectangle<int> sec2BoxBounds;
    juce::Rectangle<int> previewBoxBounds;
    juce::Rectangle<int> footerBounds;

    std::array<juce::Rectangle<int>, CorpsThemeManager::kNumCorps> corpsTileBounds {};
    std::array<juce::Rectangle<int>, CorpsThemeManager::kNumCorps> customIconPillBounds {};

    juce::TextButton   shapeLanternBtn;
    juce::TextButton   shapeRingBtn;
    juce::ToggleButton syncToggleBtn;
    juce::TextButton   exportIcoBtn;
    juce::TextButton   closeBtn;

    int          hoveredThemeTile { -1 };
    int          hoveredIconPill  { -1 };
    juce::String statusText;
    bool         statusIsError    { false };
};

} // namespace worship
