#pragma once

#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include "Audio/AudioEngine.h"
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"

namespace worship
{

/**
 * Interactive 2px-grid Pixel-Art Stereo Waveform with Click-to-Seek & A-B Loop Overlay.
 */
class PixelWaveformWidget final : public juce::Component
{
public:
    PixelWaveformWidget(const PixelArtAssets& artAssets,
                        BackingTrackPlayer& player,
                        RigState& state)
        : assets(artAssets), trackPlayer(player), rigState(state) {}

    void refreshPeaks()
    {
        peaks = trackPlayer.getWaveformPeaks();
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds();
        PixelArtAssets::drawPixelFrame(g, b,
                                       PixelPalette::panelWell, PixelPalette::outlineDark,
                                       PixelPalette::bevelLight, PixelPalette::bevelShadow, false);

        auto inner = b.reduced(6, 6);
        const int ix = inner.getX();
        const int iy = inner.getY();
        const int iw = inner.getWidth();
        const int ih = inner.getHeight();
        if (iw < 16 || ih < 12)
            return;

        const bool loaded = rigState.trackLoaded.load(std::memory_order_relaxed);
        const bool loading = rigState.trackLoading.load(std::memory_order_relaxed);
        if (!loaded)
        {
            g.setColour(loading ? PixelPalette::textGold : PixelPalette::textSecondary);
            g.setFont(assets.makeFont(14.5f, true));
            g.drawFittedText(loading ? "Decoding audio track..." : "Drop MP3 / WAV / FLAC / OGG here or click Load",
                             inner, juce::Justification::centred, 2, 0.8f);
            return;
        }

        // Translucent glowing gold A-B Loop Region overlay
        const bool loopAB = rigState.trackLoopAB.load(std::memory_order_relaxed);
        const float ptA   = std::clamp(rigState.trackPointANorm.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const float ptB   = std::clamp(rigState.trackPointBNorm.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const int xA = ix + static_cast<int>(std::round(ptA * static_cast<float>(iw)));
        const int xB = ix + static_cast<int>(std::round(ptB * static_cast<float>(iw)));

        if (loopAB || ptA > 0.001f || ptB < 0.999f)
        {
            const int rx = std::min(xA, xB);
            const int rw = std::max(2, std::abs(xB - xA));
            g.setColour(PixelPalette::bbGold.withAlpha(loopAB ? 0.22f : 0.10f));
            g.fillRect(rx, iy, rw, ih);
        }

        // 2px stepped pixel waveform bars
        const int midY = iy + ih / 2;
        const int halfH = std::max(4, ih / 2 - 2);
        const float dur = std::max(0.001f, rigState.trackDurationSec.load(std::memory_order_relaxed));
        const float posNorm = std::clamp(rigState.trackPosSec.load(std::memory_order_relaxed) / dur, 0.0f, 1.0f);
        const int playX = ix + static_cast<int>(std::round(posNorm * static_cast<float>(iw)));

        for (int px = 0; px < iw; px += 4)
        {
            const int bucket = std::clamp((px * BackingTrackPlayer::kWaveformBuckets) / std::max(1, iw),
                                          0, BackingTrackPlayer::kWaveformBuckets - 1);
            const float amp = peaks[static_cast<size_t>(bucket)];
            const int barH = std::max(2, (static_cast<int>(std::round(amp * static_cast<float>(halfH))) / 2) * 2);
            const bool played = (ix + px) <= playX;
            g.setColour(played ? PixelPalette::emeraldWill : juce::Colour(0xFF1D4536));
            g.fillRect(ix + px, midY - barH, 2, barH * 2);
        }

        // A / B marker flags
        if (loopAB || ptA > 0.001f || ptB < 0.999f)
        {
            g.setFont(assets.makeMonoFont(12.0f, true));
            g.setColour(PixelPalette::textGold);
            g.fillRect(xA, iy, 2, ih);
            g.drawText("A", xA + 3, iy + 1, 14, 14, juce::Justification::centredLeft);

            g.setColour(PixelPalette::bbGold);
            g.fillRect(std::min(ix + iw - 2, xB), iy, 2, ih);
            g.drawText("B", std::max(ix, xB - 15), iy + 1, 14, 14, juce::Justification::centredRight);
        }

        // Crisp neon playhead
        g.setColour(PixelPalette::outlineDark);
        g.fillRect(playX - 2, iy, 6, ih);
        g.setColour(PixelPalette::ts8Glow);
        g.fillRect(playX - 1, iy, 2, ih);
    }

    void mouseDown(const juce::MouseEvent& e) override { seekAtX(e.x); }
    void mouseDrag(const juce::MouseEvent& e) override { seekAtX(e.x); }

private:
    void seekAtX(int x)
    {
        if (!rigState.trackLoaded.load(std::memory_order_relaxed))
            return;
        auto inner = getLocalBounds().reduced(6, 6);
        const float norm = std::clamp(static_cast<float>(x - inner.getX()) / static_cast<float>(std::max(1, inner.getWidth())), 0.0f, 1.0f);
        trackPlayer.seekNormalized(norm);
        repaint();
    }

    const PixelArtAssets& assets;
    BackingTrackPlayer&   trackPlayer;
    RigState&             rigState;
    std::array<float, BackingTrackPlayer::kWaveformBuckets> peaks {};
};

/**
 * Unified High-Bit Pixel Art Studio & Practice Suite Deck:
 *   [1. Pre/Post 60s Looper] | [2. MP3/WAV Backing Track Player] | [3. BPM-Synced Metronome]
 *
 * Non-modal floating window toggled from the Top Command HUD ("Studio / Loop").
 * Supports Drag-and-Drop of MP3 / WAV / FLAC / OGG files onto the window!
 */
class StudioSuiteDialog final : public juce::Component,
                                public juce::FileDragAndDropTarget,
                                private juce::Timer
{
public:
    StudioSuiteDialog(const PixelArtAssets& artAssets,
                      AudioEngine& engine,
                      RigState& state,
                      std::function<void()> onTracksChangedCb)
        : assets(artAssets),
          audioEngine(engine),
          rigState(state),
          onTracksChanged(std::move(onTracksChangedCb)),
          waveformWidget(artAssets, engine.getTrackPlayer(), state)
    {
        lastTracksDir = AudioEngine::getTracksDirectory();

        // ---------------------------------------------------------------------
        // Panel 1: Pre / Post Looper (60s Stereo + Undo/Redo)
        // ---------------------------------------------------------------------
        loopPreBtn.setWantsKeyboardFocus(false);
        loopPreBtn.setTooltip("PRE (Tone Lab): records clean DI after Gate and feeds the entire rig hands-free!");
        loopPreBtn.onClick = [this] { rigState.looperPostMode.store(false, std::memory_order_relaxed); syncAll(); };
        addAndMakeVisible(loopPreBtn);

        loopPostBtn.setWantsKeyboardFocus(false);
        loopPostBtn.setTooltip("POST (Stereo Jam): records full stereo wet rig so you can switch presets & solo over top!");
        loopPostBtn.onClick = [this] { rigState.looperPostMode.store(true, std::memory_order_relaxed); syncAll(); };
        addAndMakeVisible(loopPostBtn);

        loopModeBadge.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        loopModeBadge.setJustificationType(juce::Justification::centred);
        loopModeBadge.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
        addAndMakeVisible(loopModeBadge);

        loopRecPlayBtn.setWantsKeyboardFocus(false);
        loopRecPlayBtn.setTooltip("1-Button Looper [Key: L] — Tap: Rec/Play/Dub | Double-Tap (<350ms): Stop | Hold 1s when stopped: Clear");
        loopRecPlayBtn.onClick = [this] { handleOneButtonTap(); };
        addAndMakeVisible(loopRecPlayBtn);

        loopStopBtn.setWantsKeyboardFocus(false);
        loopStopBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF28314E));
        loopStopBtn.setTooltip("Stop Looper Playback [Key: K]");
        loopStopBtn.onClick = [this] { audioEngine.getLooper().triggerStop(); };
        addAndMakeVisible(loopStopBtn);

        loopUndoBtn.setWantsKeyboardFocus(false);
        loopUndoBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF28314E));
        loopUndoBtn.setTooltip("Instant Glitch-Free Undo / Redo of last overdub layer");
        loopUndoBtn.onClick = [this] { audioEngine.getLooper().triggerUndoRedo(); };
        addAndMakeVisible(loopUndoBtn);

        loopClearBtn.setWantsKeyboardFocus(false);
        loopClearBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF471E29));
        loopClearBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFFCA5A5));
        loopClearBtn.setTooltip("Clear Loop Buffer");
        loopClearBtn.onClick = [this] { audioEngine.getLooper().triggerClear(); };
        addAndMakeVisible(loopClearBtn);

        loopSyncBtn.setWantsKeyboardFocus(false);
        loopSyncBtn.setColour(juce::ToggleButton::tickColourId, PixelPalette::textGold);
        loopSyncBtn.setTooltip("Quantize Recording Start/End cleanly to Metronome Beat 1");
        loopSyncBtn.onClick = [this] { rigState.looperSyncToClick.store(loopSyncBtn.getToggleState(), std::memory_order_relaxed); };
        addAndMakeVisible(loopSyncBtn);

        loopTimeLabel.setFont(juce::FontOptions(14.5f, juce::Font::bold));
        loopTimeLabel.getProperties().set("mono", true);
        loopTimeLabel.setColour(juce::Label::textColourId, PixelPalette::textPrimary);
        loopTimeLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(loopTimeLabel);

        setupHorizSlider(loopLevelSlider, loopLevelName, loopLevelVal, "Loop Level", -36.0, 6.0, 0.5, 0.0, PixelPalette::ts8Emerald,
                         [this](float v)
                         {
                             rigState.looperLevelDb.store(v, std::memory_order_relaxed);
                             loopLevelVal.setText((v > 0.05f ? "+" : "") + juce::String(v, 1) + " dB", juce::dontSendNotification);
                         });

        // ---------------------------------------------------------------------
        // Panel 2: MP3 / WAV Backing Track Player (Speed + Pitch + A-B Loop)
        // ---------------------------------------------------------------------
        trackBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
        trackBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
        trackBox.onChange = [this]
        {
            const int id = trackBox.getSelectedId();
            if (id == 1)
                audioEngine.getTrackPlayer().unloadTrack();
            else if (id >= 2 && (id - 2) < trackFiles.size())
                audioEngine.getTrackPlayer().loadTrackFileAsync(trackFiles[id - 2]);
            if (onTracksChanged)
                onTracksChanged();
        };
        addAndMakeVisible(trackBox);

        trackLoadBtn.setWantsKeyboardFocus(false);
        trackLoadBtn.setColour(juce::TextButton::buttonColourId, PixelPalette::bbGold.darker(0.30f));
        trackLoadBtn.onClick = [this] { browseTrackFile(); };
        addAndMakeVisible(trackLoadBtn);

        trackRefBtn.setWantsKeyboardFocus(false);
        trackRefBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF252E4D));
        trackRefBtn.onClick = [this] { refreshTrackList(); };
        addAndMakeVisible(trackRefBtn);

        addAndMakeVisible(waveformWidget);

        trackTimeLabel.setText("00:00 / 00:00", juce::dontSendNotification);
        trackTimeLabel.setFont(juce::FontOptions(14.5f, juce::Font::bold));
        trackTimeLabel.getProperties().set("mono", true);
        trackTimeLabel.setColour(juce::Label::textColourId, PixelPalette::inputCyan);
        trackTimeLabel.setJustificationType(juce::Justification::centredRight);
        addAndMakeVisible(trackTimeLabel);

        trackStatusLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        trackStatusLabel.setColour(juce::Label::textColourId, PixelPalette::textSecondary);
        addAndMakeVisible(trackStatusLabel);

        trackPlayBtn.setWantsKeyboardFocus(false);
        trackPlayBtn.setTooltip("Play / Pause Backing Track [Key: P]");
        trackPlayBtn.onClick = [this] { audioEngine.getTrackPlayer().togglePlayPause(); };
        addAndMakeVisible(trackPlayBtn);

        trackStopBtn.setWantsKeyboardFocus(false);
        trackStopBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF28314E));
        trackStopBtn.onClick = [this] { audioEngine.getTrackPlayer().stopAndRewind(); };
        addAndMakeVisible(trackStopBtn);

        trackSetABtn.setWantsKeyboardFocus(false);
        trackSetABtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF28314E));
        trackSetABtn.onClick = [this] { audioEngine.getTrackPlayer().setPointAToCurrent(rigState); waveformWidget.repaint(); };
        addAndMakeVisible(trackSetABtn);

        trackSetBBtn.setWantsKeyboardFocus(false);
        trackSetBBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF28314E));
        trackSetBBtn.onClick = [this] { audioEngine.getTrackPlayer().setPointBToCurrent(rigState); waveformWidget.repaint(); };
        addAndMakeVisible(trackSetBBtn);

        trackLoopAbBtn.setWantsKeyboardFocus(false);
        trackLoopAbBtn.onClick = [this]
        {
            const bool next = !rigState.trackLoopAB.load(std::memory_order_relaxed);
            rigState.trackLoopAB.store(next, std::memory_order_relaxed);
            waveformWidget.repaint();
        };
        addAndMakeVisible(trackLoopAbBtn);

        trackClearAbBtn.setWantsKeyboardFocus(false);
        trackClearAbBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF3A1D26));
        trackClearAbBtn.onClick = [this] { audioEngine.getTrackPlayer().clearLoopAB(rigState); waveformWidget.repaint(); };
        addAndMakeVisible(trackClearAbBtn);

        speedMinusBtn.setWantsKeyboardFocus(false);
        speedMinusBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF232C4A));
        speedMinusBtn.onClick = [this] { stepTrackSpeed(-0.05f); };
        addAndMakeVisible(speedMinusBtn);

        speedResetBtn.setWantsKeyboardFocus(false);
        speedResetBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF232C4A));
        speedResetBtn.onClick = [this] { rigState.trackSpeed.store(1.0f, std::memory_order_relaxed); syncAll(); };
        addAndMakeVisible(speedResetBtn);

        speedPlusBtn.setWantsKeyboardFocus(false);
        speedPlusBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF232C4A));
        speedPlusBtn.onClick = [this] { stepTrackSpeed(+0.05f); };
        addAndMakeVisible(speedPlusBtn);

        setupHorizSlider(trackSpeedSlider, trackSpeedName, trackSpeedVal, "Speed", 50.0, 125.0, 1.0, 100.0, PixelPalette::inputCyan,
                         [this](float v)
                         {
                             rigState.trackSpeed.store(v * 0.01f, std::memory_order_relaxed);
                             trackSpeedVal.setText(juce::String(juce::roundToInt(v)) + "%", juce::dontSendNotification);
                         });

        pitchMinusBtn.setWantsKeyboardFocus(false);
        pitchMinusBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF232C4A));
        pitchMinusBtn.onClick = [this] { stepTrackPitch(-1); };
        addAndMakeVisible(pitchMinusBtn);

        pitchResetBtn.setWantsKeyboardFocus(false);
        pitchResetBtn.setColour(juce::TextButton::buttonColourId, PixelPalette::panelWell);
        pitchResetBtn.onClick = [this] { rigState.trackPitchSemitones.store(0, std::memory_order_relaxed); syncAll(); };
        addAndMakeVisible(pitchResetBtn);

        pitchPlusBtn.setWantsKeyboardFocus(false);
        pitchPlusBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF232C4A));
        pitchPlusBtn.onClick = [this] { stepTrackPitch(+1); };
        addAndMakeVisible(pitchPlusBtn);

        setupHorizSlider(trackVolSlider, trackVolName, trackVolVal, "Track Vol", -36.0, 0.0, 0.5, -6.0, PixelPalette::bbGold,
                         [this](float v)
                         {
                             rigState.trackVolumeDb.store(v, std::memory_order_relaxed);
                             trackVolVal.setText(juce::String(v, 1) + " dB", juce::dontSendNotification);
                         });

        // ---------------------------------------------------------------------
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
        metroTimeSigBox.onChange = [this] { rigState.metroTimeSig.store(std::clamp(metroTimeSigBox.getSelectedId() - 1, 0, 3), std::memory_order_relaxed); };
        addAndMakeVisible(metroTimeSigBox);

        metroSubdivBox.addItem("1/4", 1);
        metroSubdivBox.addItem("1/8", 2);
        metroSubdivBox.addItem("Dot 1/8", 3);
        metroSubdivBox.addItem("Triplets", 4);
        metroSubdivBox.addItem("1/16", 5);
        metroSubdivBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
        metroSubdivBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
        metroSubdivBox.onChange = [this] { rigState.metroSubdiv.store(std::clamp(metroSubdivBox.getSelectedId() - 1, 0, 4), std::memory_order_relaxed); };
        addAndMakeVisible(metroSubdivBox);

        metroSoundBox.addItem("Woodblock", 1);
        metroSoundBox.addItem("Digital", 2);
        metroSoundBox.addItem("Shaker / Hat", 3);
        metroSoundBox.setColour(juce::ComboBox::backgroundColourId, PixelPalette::panelWell);
        metroSoundBox.setColour(juce::ComboBox::textColourId, PixelPalette::textPrimary);
        metroSoundBox.onChange = [this] { rigState.metroSound.store(std::clamp(metroSoundBox.getSelectedId() - 1, 0, 2), std::memory_order_relaxed); };
        addAndMakeVisible(metroSoundBox);

        metroAccentBtn.setWantsKeyboardFocus(false);
        metroAccentBtn.setColour(juce::ToggleButton::tickColourId, PixelPalette::textGold);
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

        refreshTrackList();
        syncAll();
        startTimerHz(20);
        setSize(1200, 500);
    }

    ~StudioSuiteDialog() override
    {
        stopTimer();
        activeChooser.reset();
    }

    // FileDragAndDropTarget (Drop MP3 / WAV / FLAC / OGG straight onto Studio Deck!)
    bool isInterestedInFileDrag(const juce::StringArray& files) override
    {
        for (const auto& f : files)
        {
            const auto ext = juce::File(f).getFileExtension().toLowerCase();
            if (ext == ".mp3" || ext == ".wav" || ext == ".flac" || ext == ".ogg" || ext == ".aiff" || ext == ".aif")
                return true;
        }
        return false;
    }

    void filesDropped(const juce::StringArray& files, int, int) override
    {
        for (const auto& path : files)
        {
            juce::File f(path);
            if (f.existsAsFile() && AssetLibrary::isSupportedExtension(f, AssetType::Track))
            {
                const auto imported = AssetLibrary::importAssetToLibrary(f, AssetType::Track);
                if (imported.success && imported.managedFile.existsAsFile())
                {
                    audioEngine.getTrackPlayer().loadTrackFileAsync(imported.managedFile);
                    refreshTrackList();
                    selectTrackInBox(imported.managedFile);
                    trackStatusLabel.setText(imported.statusMessage, juce::dontSendNotification);
                }
                else
                {
                    trackStatusLabel.setText(imported.statusMessage, juce::dontSendNotification);
                }
                break;
            }
        }
    }

    void selectTrackInBox(const juce::File& file)
    {
        for (int i = 0; i < trackFiles.size(); ++i)
        {
            if (AssetLibrary::isSameFile(trackFiles[i], file))
            {
                trackBox.setSelectedId(i + 2, juce::dontSendNotification);
                return;
            }
        }
        if (file.existsAsFile())
            trackBox.setText(AssetLibrary::getDisplayName(file, AssetType::Track), juce::dontSendNotification);
    }

    void refreshTrackList()
    {
        trackFiles = AssetLibrary::scanLibraryFolder(AssetType::Track);

        trackBox.clear(juce::dontSendNotification);
        trackBox.addItem("-- Pick from Tracks/ --", 1);
        const auto cur = audioEngine.getTrackPlayer().getCurrentTrackFile();
        int selId = 1;
        for (int i = 0; i < trackFiles.size(); ++i)
        {
            trackBox.addItem(AssetLibrary::getDisplayName(trackFiles[i], AssetType::Track), i + 2);
            if (cur.existsAsFile() && AssetLibrary::isSameFile(trackFiles[i], cur))
                selId = i + 2;
        }

        if (selId > 1)
            trackBox.setSelectedId(selId, juce::dontSendNotification);
        else if (cur.existsAsFile())
            trackBox.setText(AssetLibrary::getDisplayName(cur, AssetType::Track), juce::dontSendNotification);
        else
            trackBox.setSelectedId(1, juce::dontSendNotification);

        if (onTracksChanged)
            onTracksChanged();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(PixelPalette::bgCanvas);

        const auto lState = static_cast<LooperState>(rigState.looperState.load(std::memory_order_relaxed));
        const juce::Colour loopAccent = (lState == LooperState::Recording) ? PixelPalette::whammyRed
                                      : (lState == LooperState::Playing)   ? PixelPalette::ts8Emerald
                                      : (lState == LooperState::Overdub)   ? PixelPalette::bbGold
                                      : (lState == LooperState::Waiting)   ? PixelPalette::textGold
                                                                           : PixelPalette::inputCyan;

        drawPanel(g, looperBounds, "Pre / Post Looper", loopAccent, &assets.getLoopRingIcon(), loopAccent);
        const int cassFrame = rigState.trackPlaying.load(std::memory_order_relaxed) ? ((animTick / 4) & 1) : 0;
        drawPanel(g, trackBounds,  "Backing Track Player", PixelPalette::bbGold, &assets.getCassetteFrame(cassFrame), juce::Colours::white);
        drawPanel(g, metroBounds,  "Synced Metronome", PixelPalette::delayTeal, &assets.getMetronomeGemIcon(), juce::Colours::white);

        // Draw Looper 2px pixel progress bar
        if (!loopProgBounds.isEmpty())
        {
            PixelArtAssets::drawPixelFrame(g, loopProgBounds,
                                           PixelPalette::panelWell, PixelPalette::outlineDark,
                                           PixelPalette::bevelLight, PixelPalette::bevelShadow, false);
            auto inner = loopProgBounds.reduced(4, 4);
            const float len = rigState.looperLengthSec.load(std::memory_order_relaxed);
            const float pos = rigState.looperPosSec.load(std::memory_order_relaxed);
            float frac = 0.0f;
            if (lState == LooperState::Recording)
                frac = std::clamp(len / 60.0f, 0.0f, 1.0f);
            else if (len > 0.01f)
                frac = std::clamp(pos / len, 0.0f, 1.0f);

            const int fillW = (static_cast<int>(std::round(frac * static_cast<float>(inner.getWidth()))) / 2) * 2;
            if (fillW > 0)
            {
                g.setColour(loopAccent);
                g.fillRect(inner.getX(), inner.getY(), fillW, inner.getHeight());
            }
        }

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
                const auto fill = lit ? juce::Colour(0xFF10241C).interpolatedWith(litCol, pulse) : PixelPalette::panelWell;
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
        auto b = getLocalBounds().reduced(10);
        const int gap = 10;
        const int usable = b.getWidth() - gap * 2;
        looperBounds = b.removeFromLeft(static_cast<int>(usable * 0.30f));
        b.removeFromLeft(gap);
        trackBounds  = b.removeFromLeft(static_cast<int>(usable * 0.44f));
        b.removeFromLeft(gap);
        metroBounds  = b;

        // 1. Looper layout
        auto la = looperBounds.reduced(10, 10);
        la.removeFromTop(38);
        auto lModeRow = la.removeFromTop(30);
        loopPreBtn.setBounds(lModeRow.removeFromLeft(lModeRow.getWidth() / 2 - 3));
        lModeRow.removeFromLeft(6);
        loopPostBtn.setBounds(lModeRow);
        la.removeFromTop(6);
        loopModeBadge.setBounds(la.removeFromTop(24));
        la.removeFromTop(8);
        loopRecPlayBtn.setBounds(la.removeFromTop(52));
        la.removeFromTop(8);
        auto lBtnRow = la.removeFromTop(32);
        const int lw3 = (lBtnRow.getWidth() - 12) / 3;
        loopStopBtn.setBounds(lBtnRow.removeFromLeft(lw3));
        lBtnRow.removeFromLeft(6);
        loopUndoBtn.setBounds(lBtnRow.removeFromLeft(lw3));
        lBtnRow.removeFromLeft(6);
        loopClearBtn.setBounds(lBtnRow);
        la.removeFromTop(8);
        loopSyncBtn.setBounds(la.removeFromTop(26));
        la.removeFromTop(8);
        loopProgBounds = la.removeFromTop(24);
        la.removeFromTop(4);
        loopTimeLabel.setBounds(la.removeFromTop(24));
        la.removeFromTop(10);
        layoutSliderRow(la.removeFromTop(28), loopLevelName, loopLevelSlider, loopLevelVal);

        // 2. Backing Track Player layout
        auto ta = trackBounds.reduced(10, 10);
        ta.removeFromTop(38);
        auto tFileRow = ta.removeFromTop(28);
        trackRefBtn.setBounds(tFileRow.removeFromRight(46));
        tFileRow.removeFromRight(4);
        trackLoadBtn.setBounds(tFileRow.removeFromRight(76));
        tFileRow.removeFromRight(4);
        trackBox.setBounds(tFileRow);
        ta.removeFromTop(8);
        waveformWidget.setBounds(ta.removeFromTop(104));
        ta.removeFromTop(6);
        auto tInfoRow = ta.removeFromTop(22);
        trackTimeLabel.setBounds(tInfoRow.removeFromRight(130));
        trackStatusLabel.setBounds(tInfoRow);
        ta.removeFromTop(8);
        auto tTransRow = ta.removeFromTop(34);
        trackPlayBtn.setBounds(tTransRow.removeFromLeft(108));
        tTransRow.removeFromLeft(5);
        trackStopBtn.setBounds(tTransRow.removeFromLeft(74));
        tTransRow.removeFromLeft(8);
        const int abW = (tTransRow.getWidth() - 12) / 4;
        trackSetABtn.setBounds(tTransRow.removeFromLeft(abW));
        tTransRow.removeFromLeft(4);
        trackSetBBtn.setBounds(tTransRow.removeFromLeft(abW));
        tTransRow.removeFromLeft(4);
        trackLoopAbBtn.setBounds(tTransRow.removeFromLeft(abW));
        tTransRow.removeFromLeft(4);
        trackClearAbBtn.setBounds(tTransRow);
        ta.removeFromTop(10);

        auto tSpdRow = ta.removeFromTop(28);
        speedMinusBtn.setBounds(tSpdRow.removeFromLeft(48));
        tSpdRow.removeFromLeft(3);
        speedResetBtn.setBounds(tSpdRow.removeFromLeft(58));
        tSpdRow.removeFromLeft(3);
        speedPlusBtn.setBounds(tSpdRow.removeFromLeft(48));
        tSpdRow.removeFromLeft(8);
        layoutSliderRow(tSpdRow, trackSpeedName, trackSpeedSlider, trackSpeedVal, 56, 52);
        ta.removeFromTop(8);

        auto tPitchRow = ta.removeFromTop(28);
        pitchMinusBtn.setBounds(tPitchRow.removeFromLeft(44));
        tPitchRow.removeFromLeft(3);
        pitchResetBtn.setBounds(tPitchRow.removeFromLeft(74));
        tPitchRow.removeFromLeft(3);
        pitchPlusBtn.setBounds(tPitchRow.removeFromLeft(44));
        tPitchRow.removeFromLeft(8);
        layoutSliderRow(tPitchRow, trackVolName, trackVolSlider, trackVolVal, 74, 62);

        // 3. Synced Metronome layout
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

    void handleOneButtonTap()
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const auto curState = static_cast<LooperState>(rigState.looperState.load(std::memory_order_relaxed));
        if ((now - lastRecTapMs) < 350.0 && (curState == LooperState::Playing || curState == LooperState::Overdub))
        {
            audioEngine.getLooper().triggerStop();
            lastRecTapMs = 0.0;
            return;
        }
        lastRecTapMs = now;
        audioEngine.getLooper().triggerRecPlayDub();
    }

    void stepTrackSpeed(float delta)
    {
        const float next = std::clamp(rigState.trackSpeed.load(std::memory_order_relaxed) + delta, 0.50f, 1.25f);
        rigState.trackSpeed.store(next, std::memory_order_relaxed);
        syncAll();
    }

    void stepTrackPitch(int delta)
    {
        const int next = std::clamp(rigState.trackPitchSemitones.load(std::memory_order_relaxed) + delta, -6, 6);
        rigState.trackPitchSemitones.store(next, std::memory_order_relaxed);
        syncAll();
    }

    void browseTrackFile()
    {
        activeChooser = std::make_unique<juce::FileChooser>(
            "Select Backing Track (MP3 / WAV / FLAC / OGG)", lastTracksDir, "*.mp3;*.wav;*.flac;*.ogg;*.aiff;*.aif");
        activeChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& ch)
            {
                const auto f = ch.getResult();
                if (!f.existsAsFile())
                    return;

                lastTracksDir = f.getParentDirectory();
                const auto imported = AssetLibrary::importAssetToLibrary(f, AssetType::Track);
                if (imported.success && imported.managedFile.existsAsFile())
                {
                    audioEngine.getTrackPlayer().loadTrackFileAsync(imported.managedFile);
                    refreshTrackList();
                    selectTrackInBox(imported.managedFile);
                    trackStatusLabel.setText(imported.statusMessage, juce::dontSendNotification);
                }
                else
                {
                    trackStatusLabel.setText(imported.statusMessage, juce::dontSendNotification);
                }
            });
    }

    static juce::String formatMinSec(float sec)
    {
        const int total = std::max(0, static_cast<int>(std::floor(sec)));
        return juce::String::formatted("%02d:%02d", total / 60, total % 60);
    }

    void syncAll()
    {
        // Looper
        const bool isPost = rigState.looperPostMode.load(std::memory_order_relaxed);
        loopPreBtn.setColour(juce::TextButton::buttonColourId, !isPost ? PixelPalette::emeraldWill : juce::Colour(0xFF13261F));
        loopPostBtn.setColour(juce::TextButton::buttonColourId, isPost ? PixelPalette::pogViolet : juce::Colour(0xFF13261F));
        loopModeBadge.setText(isPost ? "POST: Stereo Jam (Preset Safe)" : "PRE: DI Tone Lab (Hands-Free)", juce::dontSendNotification);
        loopModeBadge.setColour(juce::Label::textColourId, isPost ? PixelPalette::pogPink : PixelPalette::inputCyan);

        const auto ls = static_cast<LooperState>(rigState.looperState.load(std::memory_order_relaxed));
        if (ls == LooperState::Empty)          { loopRecPlayBtn.setButtonText("REC [L]");         loopRecPlayBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF5A1D28)); }
        else if (ls == LooperState::Waiting)   { loopRecPlayBtn.setButtonText("WAIT BEAT 1..."); loopRecPlayBtn.setColour(juce::TextButton::buttonColourId, PixelPalette::bbGold); }
        else if (ls == LooperState::Recording) { loopRecPlayBtn.setButtonText("RECORDING -> PLAY"); loopRecPlayBtn.setColour(juce::TextButton::buttonColourId, PixelPalette::whammyRed); }
        else if (ls == LooperState::Playing)   { loopRecPlayBtn.setButtonText("PLAYING -> OVERDUB"); loopRecPlayBtn.setColour(juce::TextButton::buttonColourId, PixelPalette::ts8Emerald); }
        else if (ls == LooperState::Overdub)   { loopRecPlayBtn.setButtonText("OVERDUB -> PLAY"); loopRecPlayBtn.setColour(juce::TextButton::buttonColourId, PixelPalette::bbGold); }
        else                                   { loopRecPlayBtn.setButtonText("STOPPED -> PLAY"); loopRecPlayBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF163329)); }

        const bool canUndo = rigState.looperCanUndo.load(std::memory_order_relaxed);
        const bool undone  = rigState.looperIsUndone.load(std::memory_order_relaxed);
        loopUndoBtn.setEnabled(canUndo);
        loopUndoBtn.setButtonText(undone ? "Redo" : "Undo");
        loopSyncBtn.setToggleState(rigState.looperSyncToClick.load(std::memory_order_relaxed), juce::dontSendNotification);

        const float lPos = rigState.looperPosSec.load(std::memory_order_relaxed);
        const float lLen = rigState.looperLengthSec.load(std::memory_order_relaxed);
        loopTimeLabel.setText(juce::String(lPos, 1) + "s / " + juce::String(lLen, 1) + "s (max 60s)", juce::dontSendNotification);
        if (!loopLevelSlider.isMouseButtonDown())
        {
            const float db = rigState.looperLevelDb.load(std::memory_order_relaxed);
            loopLevelSlider.setValue(db, juce::dontSendNotification);
            loopLevelVal.setText((db > 0.05f ? "+" : "") + juce::String(db, 1) + " dB", juce::dontSendNotification);
        }

        // Backing Track
        const bool tPlaying = rigState.trackPlaying.load(std::memory_order_relaxed);
        trackPlayBtn.setButtonText(tPlaying ? "Pause [P]" : "Play [P]");
        trackPlayBtn.setColour(juce::TextButton::buttonColourId, tPlaying ? PixelPalette::ts8Emerald : juce::Colour(0xFF14532D));

        const bool abOn = rigState.trackLoopAB.load(std::memory_order_relaxed);
        trackLoopAbBtn.setButtonText(abOn ? "A-B ON" : "Loop A-B");
        trackLoopAbBtn.setColour(juce::TextButton::buttonColourId, abOn ? PixelPalette::bbGold : juce::Colour(0xFF142921));

        const auto stText = audioEngine.getTrackPlayer().getStatusText();
        if (stText != lastTrackStatus)
        {
            lastTrackStatus = stText;
            trackStatusLabel.setText(stText, juce::dontSendNotification);
            waveformWidget.refreshPeaks();
        }
        trackTimeLabel.setText(formatMinSec(rigState.trackPosSec.load(std::memory_order_relaxed)) + " / "
                               + formatMinSec(rigState.trackDurationSec.load(std::memory_order_relaxed)),
                               juce::dontSendNotification);

        if (!trackSpeedSlider.isMouseButtonDown())
        {
            const int pct = juce::roundToInt(rigState.trackSpeed.load(std::memory_order_relaxed) * 100.0f);
            trackSpeedSlider.setValue(pct, juce::dontSendNotification);
            trackSpeedVal.setText(juce::String(pct) + "%", juce::dontSendNotification);
        }
        const int pSemi = rigState.trackPitchSemitones.load(std::memory_order_relaxed);
        pitchResetBtn.setButtonText(pSemi == 0 ? "Key 0 st" : ("Key " + juce::String(pSemi > 0 ? "+" : "") + juce::String(pSemi) + " st"));
        pitchResetBtn.setColour(juce::TextButton::textColourOffId, pSemi == 0 ? PixelPalette::textSecondary : PixelPalette::textGold);

        if (!trackVolSlider.isMouseButtonDown())
        {
            const float db = rigState.trackVolumeDb.load(std::memory_order_relaxed);
            trackVolSlider.setValue(db, juce::dontSendNotification);
            trackVolVal.setText(juce::String(db, 1) + " dB", juce::dontSendNotification);
        }

        // Metronome
        const bool mOn = rigState.metroEnabled.load(std::memory_order_relaxed);
        metroToggleBtn.setButtonText(mOn ? "Click: ON [M]" : "Click: OFF [M]");
        metroToggleBtn.setColour(juce::TextButton::buttonColourId, mOn ? PixelPalette::delayTeal : juce::Colour(0xFF132720));
        metroBpmBadge.setText(juce::String(juce::roundToInt(rigState.bpm.load(std::memory_order_relaxed))) + " BPM", juce::dontSendNotification);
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

        ++animTick;
        syncAll();
        const bool trkPlaying = rigState.trackPlaying.load(std::memory_order_relaxed);
        const auto lState = static_cast<LooperState>(rigState.looperState.load(std::memory_order_relaxed));
        const bool metroOn = rigState.metroEnabled.load(std::memory_order_relaxed);

        if (trkPlaying || (animTick % 5 == 0))
            waveformWidget.repaint();
        if (lState != LooperState::Empty && lState != LooperState::Stopped)
            repaint(loopProgBounds);
        if (metroOn)
            repaint(metroLedsBounds);
        if (trkPlaying && (animTick % 4 == 0))
            repaint(trackBounds.withHeight(44));
        if (lState != LooperState::Empty && (animTick % 4 == 0))
            repaint(looperBounds.withHeight(44));
    }

    const PixelArtAssets& assets;
    AudioEngine&          audioEngine;
    RigState&             rigState;
    std::function<void()> onTracksChanged;

    juce::Array<juce::File>            trackFiles;
    juce::File                         lastTracksDir;
    std::unique_ptr<juce::FileChooser> activeChooser;
    juce::String                       lastTrackStatus;
    double                             lastRecTapMs { 0.0 };
    int                                animTick     { 0 };

    // Layout rects
    juce::Rectangle<int> looperBounds, trackBounds, metroBounds;
    juce::Rectangle<int> loopProgBounds, metroLedsBounds;

    // Looper controls
    juce::TextButton   loopPreBtn     { "PRE (Tone Lab)" };
    juce::TextButton   loopPostBtn    { "POST (Stereo Jam)" };
    juce::Label        loopModeBadge;
    juce::TextButton   loopRecPlayBtn { "REC [L]" };
    juce::TextButton   loopStopBtn    { "Stop [K]" };
    juce::TextButton   loopUndoBtn    { "Undo" };
    juce::TextButton   loopClearBtn   { "Clear" };
    juce::ToggleButton loopSyncBtn    { "Sync to Click (Beat 1)" };
    juce::Label        loopTimeLabel;
    juce::Label        loopLevelName, loopLevelVal;
    juce::Slider       loopLevelSlider;

    // Backing Track controls
    juce::ComboBox      trackBox;
    juce::TextButton    trackLoadBtn    { "Load..." };
    juce::TextButton    trackRefBtn     { "Ref" };
    PixelWaveformWidget waveformWidget;
    juce::Label         trackStatusLabel, trackTimeLabel;
    juce::TextButton    trackPlayBtn    { "Play [P]" };
    juce::TextButton    trackStopBtn    { "Rewind" };
    juce::TextButton    trackSetABtn    { "Set A" };
    juce::TextButton    trackSetBBtn    { "Set B" };
    juce::TextButton    trackLoopAbBtn  { "Loop A-B" };
    juce::TextButton    trackClearAbBtn { "Clr A-B" };
    juce::TextButton    speedMinusBtn   { "-5%" };
    juce::TextButton    speedResetBtn   { "100%" };
    juce::TextButton    speedPlusBtn    { "+5%" };
    juce::Label         trackSpeedName, trackSpeedVal;
    juce::Slider        trackSpeedSlider;
    juce::TextButton    pitchMinusBtn   { "-" };
    juce::TextButton    pitchResetBtn   { "Key 0 st" };
    juce::TextButton    pitchPlusBtn    { "+" };
    juce::Label         trackVolName, trackVolVal;
    juce::Slider        trackVolSlider;

    // Metronome controls
    juce::TextButton   metroToggleBtn { "Click: OFF [M]" };
    juce::Label        metroBpmBadge;
    juce::ComboBox     metroTimeSigBox, metroSubdivBox, metroSoundBox;
    juce::ToggleButton metroAccentBtn { "Accent Beat 1" };
    juce::Label        metroSwingName, metroSwingVal;
    juce::Slider       metroSwingSlider;
    juce::Label        metroVolName, metroVolVal;
    juce::Slider       metroVolSlider;
};

} // namespace worship
