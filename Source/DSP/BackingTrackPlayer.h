#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

#if defined(_MSC_VER)
    #pragma warning(push)
    #pragma warning(disable: 4244 4267 4305)
#endif
#include <signalsmith-stretch/signalsmith-stretch.h>
#if defined(_MSC_VER)
    #pragma warning(pop)
#endif

namespace worship
{

/**
 * Phase 8B-2: Zero-Allocation MP3/WAV/FLAC/OGG Backing Track Player
 * with Pitch-Preserving Speed (50%-125%), Track Key Shift (-6..+6 st), and Clickless A-B Loop.
 *
 * - Decodes & resamples audio files completely off the RT thread (dedicated background juce::Thread).
 * - Swaps decoded stereo buffer lock-free via atomic pointer handoff; retires old tracks on UI timer.
 * - Uses stereo SignalsmithStretch<float> ONLY when Speed != 100% or Pitch != 0 st (bit-transparent
 *   direct read with 0% stretcher CPU at 100% / 0 st!).
 * - Strictly ZERO heap allocations, ZERO locks, ZERO disk I/O inside processAndSumStereo().
 */
class BackingTrackPlayer
{
public:
    static constexpr int kWaveformBuckets = 240;

    BackingTrackPlayer();
    ~BackingTrackPlayer();

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    /** Asynchronous decode & resample on background worker thread (UI thread safe). */
    void loadTrackFileAsync(const juce::File& file);
    void unloadTrack();

    /** Called periodically from UI timer to safely delete retired track buffers off RT thread. */
    int collectRetiredTracks();

    bool isCurrentlyActive() const noexcept { return currentlyActive; }

    // Lock-free transport controls
    void setPlaying(bool shouldPlay) noexcept;
    void togglePlayPause() noexcept;
    void stopAndRewind() noexcept;
    void seekNormalized(float norm01) noexcept;
    void setPointAToCurrent(RigState& state) noexcept;
    void setPointBToCurrent(RigState& state) noexcept;
    void clearLoopAB(RigState& state) noexcept;

    /** Real-time audio thread: sums playback cleanly into stereo output (post-Global-EQ). */
    void processAndSumStereo(float* outL, float* outR, int numSamples, RigState& state) noexcept;

    // UI metadata queries (UI thread ONLY)
    juce::String getTrackName() const;
    juce::String getStatusText() const;
    juce::File   getCurrentTrackFile() const;
    std::array<float, kWaveformBuckets> getWaveformPeaks() const;

private:
    struct DecodedTrack
    {
        std::vector<float>                  samplesL;
        std::vector<float>                  samplesR;
        double                              sampleRate { 48000.0 };
        juce::String                        displayName;
        juce::File                          sourceFile;
        std::array<float, kWaveformBuckets> waveform {};

        int getNumSamples() const noexcept { return static_cast<int>(samplesL.size()); }
    };

    class LoaderThread final : public juce::Thread
    {
    public:
        explicit LoaderThread(BackingTrackPlayer& ownerRef);
        void requestLoad(const juce::File& file, double targetSampleRate);
        void run() override;

    private:
        BackingTrackPlayer& owner;
        juce::AudioFormatManager formatManager;
        juce::CriticalSection reqLock;
        juce::File pendingFile;
        double     targetSr { 48000.0 };
        bool       hasRequest { false };
    };

    void publishDecodedTrack(DecodedTrack* newTrack, const juce::String& statusMsg);
    void readLinearSpan(const DecodedTrack& trk, float* dstL, float* dstR, int count,
                        int loopStart, int loopEnd, bool loopEnabled) noexcept;

    double fs { 48000.0 };
    int    maxBlock { 4096 };

    // Lock-free atomic track handoff between LoaderThread -> AudioThread -> UI Housekeeping
    std::atomic<DecodedTrack*>       pendingTrack { nullptr };
    AudioObjectReaper<DecodedTrack, 16> trackReaper;
    std::atomic<bool>                wantUnload   { false };
    DecodedTrack*                    activeTrack  { nullptr }; // Owned exclusively by RT thread while active!
    bool                             currentlyActive { false };

    // Lock-free transport flags
    std::atomic<bool>  playingFlag    { false };
    std::atomic<float> pendingSeek    { -1.0f }; // >= 0.0 -> seek normalized
    std::atomic<bool>  pendingRewind  { false };

    double readPos         { 0.0 };
    float  playFade        { 0.0f };
    float  fadeStep        { 0.0025f };
    bool   stretcherActive { false };
    int    lastPitchSemi   { 0 };
    float  abXfadeGain     { 1.0f };

    // Pre-allocated stereo SignalsmithStretch & scratch buffers (ZERO RT allocations!)
    signalsmith::stretch::SignalsmithStretch<float> stretch;
    std::vector<float> inScratchL;
    std::vector<float> inScratchR;
    std::vector<float> outScratchL;
    std::vector<float> outScratchR;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> volSmooth { 0.5f };

    // UI-only metadata & waveform mirror (NEVER touched on RT thread!)
    mutable juce::CriticalSection       uiMetaLock;
    juce::String                        uiTrackName { "No Track Loaded" };
    juce::String                        uiStatusText { "Drop MP3 / WAV or pick from Tracks/" };
    juce::File                          uiTrackFile;
    std::array<float, kWaveformBuckets> uiWaveform {};
    std::atomic<bool>                   loadingFlag { false };

    LoaderThread loaderThread;
};

} // namespace worship
