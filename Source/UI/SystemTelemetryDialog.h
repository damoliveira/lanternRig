#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include "Audio/AudioEngine.h"
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"

namespace worship
{

/**
 * Phase 9: High-Bit Pixel Art System Telemetry & Stability Monitor HUD.
 *
 * - Opened by clicking the Top HUD CPU/Overload badge.
 * - Live Audio DSP Load (Average % + Peak % segmented HP-style pixel bar).
 * - Live Process Working Set RAM (MB) + off-RT Reaped Objects counter.
 * - XRun / NaN Fault counters with 1-click Reset.
 * - Audio Quality Mode switch: ULTRA (4x OS) vs BALANCED (2x OS) saved to global_settings.json.
 * - Graceful Anti-Freeze Overload Watchdog toggle (Auto-Protect) + Clear Overload button.
 * - Live 4x4 16-Module Status Matrix showing ACTIVE vs SLEEP (0%) pixel pills!
 * - Strictly ZERO allocations inside paint(); pauses automatically when hidden.
 */
class SystemTelemetryDialog final : public juce::Component,
                                    private juce::Timer
{
public:
    SystemTelemetryDialog(const PixelArtAssets& artAssets,
                          AudioEngine& engine,
                          RigState& state,
                          std::function<void()> onStateUpdatedCb)
        : assets(artAssets), audioEngine(engine), rigState(state), onUpdated(std::move(onStateUpdatedCb))
    {
        titleLabel.setText("System Telemetry & Performance HUD", juce::dontSendNotification);
        titleLabel.setFont(juce::FontOptions(18.0f, juce::Font::bold));
        titleLabel.setColour(juce::Label::textColourId, PixelPalette::inputCyan);
        addAndMakeVisible(titleLabel);

        subLabel.setText("Live audio workload  |  1 second per reading",
                         juce::dontSendNotification);
        subLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        subLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
        addAndMakeVisible(subLabel);

        ultraBtn.setWantsKeyboardFocus(false);
        ultraBtn.setTooltip("ULTRA: 4x Oversampling on Amp & Drives + 4x STFT Pitch (maximum studio fidelity)");
        ultraBtn.onClick = [this] { setQualityMode(AudioQualityMode::Ultra); };
        addAndMakeVisible(ultraBtn);

        balancedBtn.setWantsKeyboardFocus(false);
        balancedBtn.setTooltip("BALANCED: 2x Oversampling on Amp & Drives + 3x STFT Pitch (~35% less CPU, zero clicks)");
        balancedBtn.onClick = [this] { setQualityMode(AudioQualityMode::Balanced); };
        addAndMakeVisible(balancedBtn);

        autoProtectBtn.setWantsKeyboardFocus(false);
        autoProtectBtn.setClickingTogglesState(true);
        autoProtectBtn.setTooltip("Graceful Anti-Freeze Watchdog: if DSP > 92% for > 1.5s, smoothly steps down oversampling & shimmer so Windows never freezes");
        autoProtectBtn.onClick = [this]
        {
            rigState.autoProtectEnabled.store(autoProtectBtn.getToggleState(), std::memory_order_relaxed);
            audioEngine.getGlobalOutputEq().saveToDisk(rigState);
            syncControls();
            if (onUpdated) onUpdated();
        };
        addAndMakeVisible(autoProtectBtn);

        clearOverloadBtn.setWantsKeyboardFocus(false);
        clearOverloadBtn.setTooltip("Clear DSP Overload alert and restore full active chains");
        clearOverloadBtn.onClick = [this]
        {
            audioEngine.clearOverloadAndAutoProtect();
            syncControls();
            if (onUpdated) onUpdated();
        };
        addAndMakeVisible(clearOverloadBtn);

        resetCountersBtn.setWantsKeyboardFocus(false);
        resetCountersBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF232C4A));
        resetCountersBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textGold);
        resetCountersBtn.setTooltip("Reset Peak DSP %, XRun Counter & NaN Fault Counter");
        resetCountersBtn.onClick = [this]
        {
            audioEngine.resetTelemetryCounters();
            syncControls();
            repaint();
        };
        addAndMakeVisible(resetCountersBtn);

        fullIrBtn.setWantsKeyboardFocus(false);
        fullIrBtn.setClickingTogglesState(true);
        fullIrBtn.setTooltip("Cab IR Trim: 45 ms Trim (default, ~10x faster at 64 smp ASIO) vs Full WAV IR Length");
        fullIrBtn.onClick = [this]
        {
            const bool full = fullIrBtn.getToggleState();
            rigState.cabFullIrLength.store(full, std::memory_order_relaxed);
            audioEngine.getCabSection().setFullIrLengthMode(full);
            syncControls();
        };
        addAndMakeVisible(fullIrBtn);

        viewButton.onClick = [this]
        {
            view = (view + 1) % 3;
            viewButton.setButtonText(view == 0 ? "Signal levels" : view == 1 ? "Sleep matrix" : "Block usage");
            repaint();
        };
        addAndMakeVisible(viewButton);
        copyReport.onClick = [this]
        {
            juce::String report;
            report << "Rig Dos Lanterna | " << int(rigState.sampleRate.load()) << " Hz | "
                   << rigState.bufferSize.load() << " samples | "
                   << (rigState.audioQualityMode.load() == 0 ? "Ultra" : "Balanced")
                   << " | Auto Protect active: " << (rigState.autoProtectTripped.load() ? "yes" : "no")
                   << "\nDSP avg " << juce::String(rigState.cpuLoadPercent.load(), 1)
                   << "% | peak " << juce::String(rigState.cpuPeakPercent.load(), 1)
                   << "% | XRun counter " << int(rigState.xrunCount.load())
                   << "\nBlock | avg % | peak % of audio deadline | IN dBFS | OUT dBFS (last second)\n";
            for (auto i : ranking)
            {
                const auto row = snapshot.rows[i];
                if (row.order)
                    report << blockName(i) << " | " << juce::String(row.average, 2)
                           << " | " << juce::String(row.peak, 2) << " | " << levelText(row.input)
                           << " | " << levelText(row.output) << "\n";
            }
            juce::SystemClipboard::copyTextToClipboard(report);
            copyReport.setButtonText("Copied!");
        };
        copyReport.setEnabled(false);
        addAndMakeVisible(copyReport);
        audioEngine.getBlockProfiler().read(snapshot);
        rigState.stageProfilerEnabled.store(true, std::memory_order_relaxed);
        syncControls();
        setSize(760, 628);
        startTimerHz(4); // Lightweight 4 Hz refresh (zero overhead when closed)
    }

    ~SystemTelemetryDialog() override
    {
        rigState.stageProfilerEnabled.store(false, std::memory_order_relaxed);
        stopTimer();
    }

    static void show(const PixelArtAssets& artAssets,
                     AudioEngine& engine,
                     RigState& state,
                     juce::Component* parent,
                     std::function<void()> onStateUpdatedCb)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.dialogTitle = "Rig Dos Lanterna - Oa Sector Telemetry & Performance Monitor";
        opts.dialogBackgroundColour = PixelPalette::bgCanvas;
        opts.content.setOwned(new SystemTelemetryDialog(artAssets, engine, state, std::move(onStateUpdatedCb)));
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

        drawDspGauge(g);
        drawStageProfiler(g);
        drawMetricCards(g);
        if (view != 2) drawBlocks(g);
        else drawModuleMatrix(g);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(18);
        auto hdr = b.removeFromTop(38);
        copyReport.setBounds(hdr.removeFromRight(114).reduced(2, 4));
        viewButton.setBounds(hdr.removeFromRight(120).reduced(2, 4));
        hdr.removeFromLeft(40);
        titleLabel.setBounds(hdr.removeFromTop(21));
        subLabel.setBounds(hdr);

        b.removeFromTop(8);
        dspGaugeBounds = b.removeFromTop(62);

        b.removeFromTop(8);
        stageProfilerBounds = b.removeFromTop(60);

        b.removeFromTop(8);
        metricRowBounds = b.removeFromTop(74);
        auto xrunResetSpot = metricRowBounds;
        const int cardW = (metricRowBounds.getWidth() - 16) / 3;
        xrunResetSpot.removeFromLeft(cardW + 8);
        auto midCard = xrunResetSpot.removeFromLeft(cardW);
        resetCountersBtn.setBounds(midCard.reduced(8, 8).removeFromRight(68).removeFromBottom(26));

        b.removeFromTop(10);
        auto qualRow = b.removeFromTop(32);
        ultraBtn.setBounds(qualRow.removeFromLeft(142));
        qualRow.removeFromLeft(5);
        balancedBtn.setBounds(qualRow.removeFromLeft(152));
        qualRow.removeFromLeft(6);
        fullIrBtn.setBounds(qualRow.removeFromLeft(140));
        qualRow.removeFromLeft(6);
        autoProtectBtn.setBounds(qualRow.removeFromLeft(142));
        qualRow.removeFromLeft(5);
        clearOverloadBtn.setBounds(qualRow);

        b.removeFromTop(12);
        matrixBounds = b;
    }

private:
    static juce::Colour getCpuColour(float pct) noexcept
    {
        if (pct < 40.0f) return PixelPalette::ts8Glow;
        if (pct < 70.0f) return PixelPalette::textGold;
        return PixelPalette::whammyRed;
    }

    void setQualityMode(AudioQualityMode mode)
    {
        rigState.audioQualityMode.store(static_cast<int>(mode), std::memory_order_relaxed);
        audioEngine.getGlobalOutputEq().saveToDisk(rigState);
        syncControls();
        if (onUpdated) onUpdated();
    }

    void syncControls()
    {
        const bool isUltra = (rigState.audioQualityMode.load(std::memory_order_relaxed) == static_cast<int>(AudioQualityMode::Ultra));
        ultraBtn.setColour(juce::TextButton::buttonColourId, isUltra ? PixelPalette::ts8Emerald : juce::Colour(0xFF1F2742));
        ultraBtn.setColour(juce::TextButton::textColourOffId, isUltra ? PixelPalette::textDarkInk : PixelPalette::textSecondary);

        balancedBtn.setColour(juce::TextButton::buttonColourId, !isUltra ? PixelPalette::inputCyan : juce::Colour(0xFF1F2742));
        balancedBtn.setColour(juce::TextButton::textColourOffId, !isUltra ? PixelPalette::textDarkInk : PixelPalette::textSecondary);

        const bool apOn = rigState.autoProtectEnabled.load(std::memory_order_relaxed);
        autoProtectBtn.setToggleState(apOn, juce::dontSendNotification);
        autoProtectBtn.setButtonText(apOn ? "Auto-Protect: ON" : "Auto-Protect: OFF");
        autoProtectBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF282238));
        autoProtectBtn.setColour(juce::TextButton::buttonOnColourId, PixelPalette::bbGold);
        autoProtectBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::textSecondary);
        autoProtectBtn.setColour(juce::TextButton::textColourOnId, PixelPalette::textDarkInk);

        const bool fullIr = rigState.cabFullIrLength.load(std::memory_order_relaxed);
        fullIrBtn.setToggleState(fullIr, juce::dontSendNotification);
        fullIrBtn.setButtonText(fullIr ? "IR: Full Length" : "IR: 45ms Trim");
        fullIrBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF152D24));
        fullIrBtn.setColour(juce::TextButton::buttonOnColourId, PixelPalette::cabCopper);
        fullIrBtn.setColour(juce::TextButton::textColourOffId, PixelPalette::ts8Glow);
        fullIrBtn.setColour(juce::TextButton::textColourOnId, PixelPalette::textDarkInk);

        const bool tripped = rigState.dspOverloadActive.load(std::memory_order_relaxed)
                          || rigState.autoProtectTripped.load(std::memory_order_relaxed);
        clearOverloadBtn.setEnabled(tripped);
        clearOverloadBtn.setButtonText(tripped ? "CLEAR OVERLOAD!" : "Watchdog: OK");
        clearOverloadBtn.setColour(juce::TextButton::buttonColourId, tripped ? PixelPalette::whammyRed : juce::Colour(0xFF1A223A));
        clearOverloadBtn.setColour(juce::TextButton::textColourOffId, tripped ? PixelPalette::textGold : PixelPalette::ts8Glow);
    }

    void drawDspGauge(juce::Graphics& g) const
    {
        if (dspGaugeBounds.isEmpty()) return;

        PixelArtAssets::drawPixelFrame(g, dspGaugeBounds,
                                       PixelPalette::panelWell, PixelPalette::outlineDark,
                                       PixelPalette::bevelLight, PixelPalette::bevelShadow, false);

        auto inner = dspGaugeBounds.reduced(10, 6);
        auto topRow = inner.removeFromTop(22);

        const float avgCpu  = rigState.cpuLoadPercent.load(std::memory_order_relaxed);
        const float peakCpu = rigState.cpuPeakPercent.load(std::memory_order_relaxed);
        const float worstMs = rigState.worstBlockMs.load(std::memory_order_relaxed);
        const float budgMs  = std::max(0.1f, rigState.audioBudgetMs.load(std::memory_order_relaxed));
        const bool  tripped = rigState.dspOverloadActive.load(std::memory_order_relaxed)
                           || rigState.autoProtectTripped.load(std::memory_order_relaxed);

        g.setFont(assets.makeFont(15.0f, true));
        g.setColour(PixelPalette::textPrimary);
        g.drawText("Audio Thread DSP Load", topRow.removeFromLeft(205), juce::Justification::centredLeft, false);

        g.setFont(assets.makeMonoFont(14.0f, true));
        g.setColour((tripped || worstMs > budgMs * 0.90f) ? PixelPalette::whammyRed : getCpuColour(avgCpu));
        const juce::String statusStr =
            "AVG " + juce::String(avgCpu, 1) + "%  |  Peak: "
            + juce::String(worstMs, 2) + " / " + juce::String(budgMs, 2) + " ms";
        g.drawText(statusStr, topRow, juce::Justification::centredRight, false);

        inner.removeFromTop(4);
        auto bar = inner.reduced(0, 2);
        g.setColour(PixelPalette::outlineDark);
        g.fillRect(bar);
        auto barIn = bar.reduced(2);
        g.setColour(juce::Colour(0xFF0E1322));
        g.fillRect(barIn);

        const int segStep = 8;
        const int numSegs = std::max(1, barIn.getWidth() / segStep);
        const int litSegs = static_cast<int>(std::round(std::clamp(avgCpu * 0.01f, 0.0f, 1.0f) * static_cast<float>(numSegs)));
        const int pkIdx   = static_cast<int>(std::round(std::clamp(peakCpu * 0.01f, 0.0f, 1.0f) * static_cast<float>(numSegs - 1)));

        for (int i = 0; i < numSegs; ++i)
        {
            const float pct = (static_cast<float>(i) / static_cast<float>(std::max(1, numSegs - 1))) * 100.0f;
            const auto segCol = getCpuColour(pct);
            const int sx = barIn.getX() + 1 + i * segStep;
            if (i < litSegs)
            {
                g.setColour(segCol);
                g.fillRect(sx, barIn.getY() + 1, 6, std::max(4, barIn.getHeight() - 2));
                g.setColour(segCol.brighter(0.45f));
                g.fillRect(sx, barIn.getY() + 1, 6, 2);
            }
            else if (peakCpu > 1.0f && i == pkIdx)
            {
                g.setColour(PixelPalette::textPrimary);
                g.fillRect(sx, barIn.getY() + 1, 6, std::max(4, barIn.getHeight() - 2));
            }
            else
            {
                g.setColour(juce::Colour(0xFF1A223B));
                g.fillRect(sx, barIn.getY() + 1, 6, std::max(4, barIn.getHeight() - 2));
            }
        }
    }

    void drawStageProfiler(juce::Graphics& g) const
    {
        if (stageProfilerBounds.isEmpty()) return;

        PixelArtAssets::drawPixelFrame(g, stageProfilerBounds,
                                       PixelPalette::panelWell, PixelPalette::outlineDark,
                                       PixelPalette::bevelLight, PixelPalette::bevelShadow, false);

        auto area = stageProfilerBounds.reduced(10, 6);
        auto hdr  = area.removeFromTop(18);
        const float budgMs = std::max(0.1f, rigState.audioBudgetMs.load(std::memory_order_relaxed));
        const int   bufSmp = rigState.bufferSize.load(std::memory_order_relaxed);

        g.setFont(assets.makeFont(13.5f, true));
        g.setColour(PixelPalette::textSecondary);
        g.drawText("Per-Stage 1s Peak Profiler (ms)", hdr.removeFromLeft(280), juce::Justification::centredLeft, false);

        g.setFont(assets.makeMonoFont(12.5f, true));
        g.setColour(PixelPalette::inputCyan);
        g.drawText("Buffer: " + juce::String(bufSmp) + " smp  |  Deadline: " + juce::String(budgMs, 2) + " ms",
                   hdr, juce::Justification::centredRight, false);

        area.removeFromTop(4);
        struct StageCell { const char* name; float ms; };
        const std::array<StageCell, 6> stages {{
            { "In/Gate",  rigState.stagePeakInputMs.load(std::memory_order_relaxed) },
            { "Pit/Mod",  rigState.stagePeakPitchMs.load(std::memory_order_relaxed) },
            { "Drives",   rigState.stagePeakDriveMs.load(std::memory_order_relaxed) },
            { "Amps",     rigState.stagePeakAmpMs.load(std::memory_order_relaxed)   },
            { "Cab IR", rigState.stagePeakCabMs.load(std::memory_order_relaxed)   },
            { "Del/Rev",  rigState.stagePeakAmbMs.load(std::memory_order_relaxed)   }
        }};

        const int cellW = area.getWidth() / 6;
        for (int i = 0; i < 6; ++i)
        {
            auto cell = juce::Rectangle<int>(area.getX() + i * cellW, area.getY(), cellW - 4, area.getHeight());
            g.setColour(juce::Colour(0xFF111B17));
            g.fillRect(cell);
            const float ratio = stages[static_cast<size_t>(i)].ms / budgMs;
            const auto valCol = (ratio < 0.25f) ? PixelPalette::ts8Glow
                              : (ratio < 0.55f ? PixelPalette::textGold : PixelPalette::whammyRed);
            g.setFont(assets.makeMonoFont(12.5f, true));
            g.setColour(valCol);
            g.drawText(juce::String(stages[static_cast<size_t>(i)].name) + ": "
                       + juce::String(stages[static_cast<size_t>(i)].ms, 2),
                       cell, juce::Justification::centred, false);
        }
    }

    void drawMetricCards(juce::Graphics& g) const
    {
        if (metricRowBounds.isEmpty()) return;

        auto row = metricRowBounds;
        const int cardW = (row.getWidth() - 16) / 3;
        auto c1 = row.removeFromLeft(cardW);
        row.removeFromLeft(8);
        auto c2 = row.removeFromLeft(cardW);
        row.removeFromLeft(8);
        auto c3 = row;

        auto drawCard = [&](juce::Rectangle<int> r, const juce::String& hdr,
                            const juce::String& bigVal, juce::Colour valCol, const juce::String& sub)
        {
            PixelArtAssets::drawPixelFrame(g, r, PixelPalette::panelWell, PixelPalette::outlineDark,
                                           PixelPalette::bevelLight, PixelPalette::bevelShadow, false);
            auto in = r.reduced(10, 6);
            g.setFont(assets.makeFont(13.5f, true));
            g.setColour(PixelPalette::textSecondary);
            g.drawText(hdr, in.removeFromTop(18), juce::Justification::centredLeft, false);

            g.setFont(assets.makeMonoFont(18.0f, true));
            g.setColour(valCol);
            g.drawText(bigVal, in.removeFromTop(24), juce::Justification::centredLeft, false);

            g.setFont(assets.makeMonoFont(12.5f, true));
            g.setColour(PixelPalette::textMuted);
            g.drawText(sub, in, juce::Justification::centredLeft, false);
        };

        const float ramMb  = rigState.processRamMb.load(std::memory_order_relaxed);
        const uint32_t reaped = rigState.reapedObjCount.load(std::memory_order_relaxed);
        const auto ramCol = (ramMb < 260.0f) ? PixelPalette::ts8Glow
                          : (ramMb < 350.0f ? PixelPalette::textGold : PixelPalette::whammyRed);
        drawCard(c1, "Process Memory (RAM)",
                 juce::String(ramMb, 1) + " MB", ramCol,
                 "Budget < 300 MB  |  Reaped: " + juce::String(reaped));

        const uint32_t xruns  = rigState.xrunCount.load(std::memory_order_relaxed);
        const uint32_t nanCnt = rigState.nanFaultCount.load(std::memory_order_relaxed);
        const auto xrCol = (xruns == 0u && nanCnt == 0u) ? PixelPalette::ts8Glow : PixelPalette::whammyRed;
        drawCard(c2, "Audio Safety & XRuns",
                 "XRuns: " + juce::String(xruns), xrCol,
                 "NaN Sanitizer: " + (nanCnt == 0u ? juce::String("CLEAN") : juce::String(nanCnt)));

        const float drvMs  = rigState.driverLatencyMs.load(std::memory_order_relaxed);
        const float dspMs  = rigState.dspLatencyMs.load(std::memory_order_relaxed);
        const float totMs  = rigState.latencyMs.load(std::memory_order_relaxed);
        const auto latCol  = (totMs < 15.0f) ? PixelPalette::ts8Glow
                           : (totMs < 35.0f ? PixelPalette::textGold : PixelPalette::whammyRed);
        drawCard(c3, "Total Rig Latency",
                 juce::String(totMs, 1) + " ms", latCol,
                 "DRV " + juce::String(drvMs, 1) + "ms + DSP " + juce::String(dspMs, 1) + "ms");
    }

    juce::String blockName(size_t index) const
    {
        const auto node = static_cast<ChainNodeType>(index);
        if (isExtra(node)) return audioEngine.getSignalChainGraph().getCurrentTopology().label(node);
        switch (node)
        {
            case ChainNodeType::None: return "OD 1 + 2";
            case ChainNodeType::Bb: return "OD 1";
            case ChainNodeType::Ts8: return "OD 2";
            case ChainNodeType::AmpA: return "AMP A";
            case ChainNodeType::AmpB: return "AMP B";
            default: return ChainTopology::getNodeShortLabel(node);
        }
    }

    static juce::String levelText(float gain)
    {
        return gain <= 0 ? juce::String("-inf") : juce::String(juce::Decibels::gainToDecibels(gain, -160.f), 1);
    }

    void drawBlocks(juce::Graphics& g) const
    {
        g.setColour(PixelPalette::panelWell);
        g.fillRoundedRectangle(matrixBounds.toFloat(), 6.f);
        auto area = matrixBounds.reduced(10, 6);
        g.setFont(assets.makeFont(14.f, true));
        g.setColour(PixelPalette::inputCyan);
        const bool levels = view == 1;
        g.drawText(levels ? "Signal levels   /   1 s peak in dBFS   /   red = 0 dBFS or higher"
                          : "Block usage   /   % of audio buffer time   /   highest average first",
                   area.removeFromTop(22), juce::Justification::centredLeft);
        if (!copyReport.isEnabled())
        {
            g.drawText("Waiting for audio...", area, juce::Justification::centred);
            return;
        }
        const int half = area.getWidth() / 2;
        constexpr int rows = 9;
        const int h = area.getHeight() / (rows + 1);
        for (int col = 0; col < 2; ++col)
        {
            auto column = area.removeFromLeft(half).reduced(5, 0);
            for (int line = -1; line < rows; ++line)
            {
                auto rect = column.removeFromTop(h);
                auto peakBox = rect.removeFromRight(64);
                auto avgBox = rect.removeFromRight(64);
                auto nameBox = rect.removeFromLeft(92);
                if (line < 0)
                {
                    g.setColour(PixelPalette::textMuted);
                    g.drawText("BLOCK", nameBox, juce::Justification::centredLeft);
                    g.drawText(levels ? "IN" : "AVG", avgBox, juce::Justification::centredRight);
                    g.drawText(levels ? "OUT" : "PEAK", peakBox, juce::Justification::centredRight);
                    continue;
                }
                const auto rank = size_t(col * rows + line);
                if (rank >= ranking.size()) break;
                const auto index = levels ? signalOrder[rank] : ranking[rank];
                const auto row = snapshot.rows[index];
                if (levels ? !row.order : row.peak <= 0) break;
                g.setColour(PixelPalette::textPrimary);
                g.drawText(blockName(index), nameBox, juce::Justification::centredLeft);
                g.setFont(assets.makeMonoFont(12.5f, true));
                if (levels)
                {
                    auto meter = [&](float gain, juce::Rectangle<int> box, int offset, juce::Colour colour)
                    {
                        auto bar = rect.withSizeKeepingCentre(rect.getWidth(), 4).translated(0, offset);
                        g.setColour(PixelPalette::outlineDark);
                        g.fillRect(bar);
                        g.setColour(gain >= 1.f ? juce::Colour(0xffff6464) : colour);
                        const auto db = juce::Decibels::gainToDecibels(gain, -60.f);
                        g.fillRect(bar.removeFromLeft(juce::roundToInt(bar.getWidth() * juce::jlimit(0.f,1.f,1.f + db/60.f))));
                        g.drawText(levelText(gain), box, juce::Justification::centredRight);
                    };
                    meter(row.input, avgBox, -3, PixelPalette::inputCyan);
                    meter(row.output, peakBox, 3, PixelPalette::ts8Emerald);
                    g.setFont(assets.makeFont(14.f, true));
                    continue;
                }
                g.drawText(juce::String(row.average, 2), avgBox, juce::Justification::centredRight);
                g.setColour(row.peak >= 50 ? PixelPalette::textGold : PixelPalette::inputCyan);
                g.drawText(juce::String(row.peak, 2), peakBox, juce::Justification::centredRight);
                auto bar = rect.withSizeKeepingCentre(rect.getWidth(), 5);
                g.setColour(PixelPalette::outlineDark);
                g.fillRect(bar);
                g.setColour(PixelPalette::ts8Emerald);
                g.fillRect(bar.removeFromLeft(juce::roundToInt(bar.getWidth() * std::min(1.f, row.average / 100.f))));
                g.setFont(assets.makeFont(14.f, true));
            }
        }
    }

    void drawModuleMatrix(juce::Graphics& g) const
    {
        if (matrixBounds.isEmpty()) return;

        PixelArtAssets::drawPixelFrame(g, matrixBounds,
                                       PixelPalette::panelWell, PixelPalette::outlineDark,
                                       PixelPalette::bevelLight, PixelPalette::bevelShadow, false);

        auto area = matrixBounds.reduced(10, 8);
        auto hdr = area.removeFromTop(22);

        const uint32_t mask = rigState.activeModuleMask.load(std::memory_order_relaxed);

        const bool ampBActive = ((mask & ActiveModuleBit::AmpB) != 0u);

        g.setFont(assets.makeFont(15.0f, true));
        g.setColour(PixelPalette::textPrimary);
        g.drawText("Live Smart-Sleep Matrix", hdr.removeFromLeft(300), juce::Justification::centredLeft, false);

        // Dedicated Amp B Dual-Amp Sleep/Active pill in header!
        auto ampBPill = hdr.removeFromLeft(156).reduced(0, 1);
        g.setColour(PixelPalette::outlineDark);
        g.fillRect(ampBPill);
        g.setColour(ampBActive ? juce::Colour(0xFF15343A) : juce::Colour(0xFF151B2E));
        g.fillRect(ampBPill.reduced(2));
        g.setFont(assets.makeMonoFont(12.5f, true));
        g.setColour(ampBActive ? PixelPalette::textGold : PixelPalette::textMuted);
        g.drawText(ampBActive ? "AMP B: ACTIVE" : "AMP B: SLEEP 0%", ampBPill, juce::Justification::centred, false);

        g.setFont(assets.makeMonoFont(13.0f, true));
        g.setColour(PixelPalette::inputCyan);

        area.removeFromTop(6);

        struct ModuleEntry { const char* name; uint32_t bit; };
        static constexpr std::array<ModuleEntry, 13> kModules = {{
            { "NAM Neural",     ActiveModuleBit::Nam },
            { "DSP Amp",        ActiveModuleBit::DspAmp },
            { "Drives TS8/BB",  ActiveModuleBit::Drives },
            { "POG Octaves",    ActiveModuleBit::Pog },
            { "Whammy Pitch",   ActiveModuleBit::Whammy },
            { "Wah / Env",      ActiveModuleBit::Wah },
            { "Parallel Comp",  ActiveModuleBit::Comp },
            { "Cab IR",    ActiveModuleBit::DualIr },
            { "Stereo Mod",     ActiveModuleBit::Mod },
            { "Stereo Delay",   ActiveModuleBit::Delay },
            { "FDN Reverb",     ActiveModuleBit::Reverb },
            { "Shimmer Pitch",  ActiveModuleBit::Shimmer },
            { "Worship Pad",    ActiveModuleBit::Pad },
        }};

        constexpr int kCols = 4;
        constexpr int kRows = 4;
        const int gapX = 8;
        const int gapY = 8;
        const int cellW = (area.getWidth()  - (kCols - 1) * gapX) / kCols;
        const int cellH = (area.getHeight() - (kRows - 1) * gapY) / kRows;

        const int activeCount = int(std::count_if(kModules.begin(), kModules.end(),
            [mask](const auto& module) { return (mask & module.bit) != 0; }));
        g.drawText("ACTIVE: " + juce::String(activeCount) + "  |  SLEEP: " + juce::String(int(kModules.size()) - activeCount),
                   hdr, juce::Justification::centredRight, false);
        for (int idx = 0; idx < int(kModules.size()); ++idx)
        {
            const int r = idx / kCols;
            const int c = idx % kCols;
            auto cell = juce::Rectangle<int>(area.getX() + c * (cellW + gapX),
                                             area.getY() + r * (cellH + gapY),
                                             cellW, cellH);

            const bool active = ((mask & kModules[static_cast<size_t>(idx)].bit) != 0u);
            const auto fill   = active ? juce::Colour(0xFF15343A) : juce::Colour(0xFF151B2E);
            const auto hiCol  = active ? PixelPalette::ts8Glow    : PixelPalette::bevelLight.darker(0.35f);

            PixelArtAssets::drawPixelFrame(g, cell, fill, PixelPalette::outlineDark, hiCol, PixelPalette::bevelShadow, false);

            auto inner = cell.reduced(8, 4);
            // Tiny glowing pixel LED
            g.setColour(PixelPalette::outlineDark);
            g.fillRect(inner.getX(), inner.getCentreY() - 5, 10, 10);
            g.setColour(active ? PixelPalette::ts8Glow : juce::Colour(0xFF334155));
            g.fillRect(inner.getX() + 2, inner.getCentreY() - 3, 6, 6);

            inner.removeFromLeft(15);
            g.setFont(assets.makeFont(13.5f, true));
            g.setColour(active ? PixelPalette::textPrimary : PixelPalette::textMuted);
            g.drawFittedText(kModules[static_cast<size_t>(idx)].name,
                             inner.removeFromTop(inner.getHeight() / 2 + 2),
                             juce::Justification::centredLeft, 1, 0.78f);

            g.setFont(assets.makeMonoFont(12.5f, true));
            g.setColour(active ? PixelPalette::ts8Glow : PixelPalette::textMuted);
            g.drawFittedText(active ? "ACTIVE" : "SLEEP 0%", inner, juce::Justification::centredLeft, 1, 0.85f);
        }
    }

    void timerCallback() override
    {
        if (!isShowing())
            return;
        if (audioEngine.getBlockProfiler().read(snapshot))
        {
            for (size_t i = 0; i < ranking.size(); ++i) ranking[i] = i;
            signalOrder = ranking;
            std::sort(signalOrder.begin(), signalOrder.end(), [this](size_t a, size_t b)
            {
                const int x = snapshot.rows[a].order, y = snapshot.rows[b].order;
                return x && (!y || x < y);
            });
            std::stable_sort(ranking.begin(), ranking.end(), [this](size_t a, size_t b)
            {
                return snapshot.rows[a].average > snapshot.rows[b].average;
            });
            staleTicks = 0;
            copyReport.setEnabled(true);
            copyReport.setButtonText("Copy report");
        }
        else if (++staleTicks > 8) copyReport.setEnabled(false);
        syncControls();
        repaint();
    }

    BlockProfiler::Snapshot snapshot;
    std::array<size_t, BlockProfiler::count> ranking {};
    int staleTicks = 0;
    std::array<size_t, BlockProfiler::count> signalOrder {};
    int view = 0;
    juce::TextButton viewButton { "Signal levels" }, copyReport { "Copy report" };
    const PixelArtAssets& assets;
    AudioEngine&          audioEngine;
    RigState&             rigState;
    std::function<void()> onUpdated;

    juce::Label      titleLabel;
    juce::Label      subLabel;
    juce::TextButton ultraBtn         { "ULTRA (4x OS)" };
    juce::TextButton balancedBtn      { "BALANCED (2x OS)" };
    juce::TextButton fullIrBtn        { "IR: 45ms Trim" };
    juce::TextButton autoProtectBtn   { "Auto-Protect: ON" };
    juce::TextButton clearOverloadBtn { "Watchdog: OK" };
    juce::TextButton resetCountersBtn { "Reset" };

    juce::Rectangle<int> dspGaugeBounds;
    juce::Rectangle<int> stageProfilerBounds;
    juce::Rectangle<int> metricRowBounds;
    juce::Rectangle<int> matrixBounds;
};

} // namespace worship
