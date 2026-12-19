#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Lock-Free Secondary Audio Output Streamer for CALL MODE (Discord / Google Meet / Zoom).
 *
 * - Runs a dedicated lightweight juce::AudioDeviceManager in Windows Audio (Shared Mode)
 *   targeting a virtual audio cable (auto-detecting "CABLE Input" / "VB-Audio" by default).
 * - Bridges the primary RT audio thread to the secondary output thread via a pre-allocated
 *   4096-sample stereo juce::AbstractFifo (ZERO heap allocations, ZERO locks in processBlock).
 * - Built-in clock-drift protection (>75% fill drops oldest excess samples cleanly) and
 *   clickless underrun fade-to-silence.
 * - Independent Call Send Level (-24..+6 dB), Mute Send, optional clean Voice Mic (IN 1)
 *   talkback mix (sent ONLY to Call Stream, never local headphones), and -1.0 dBFS safety limiter.
 * - When OFF, closes the secondary device completely (0% CPU, 0 background streams).
 */
class CallAudioBroadcaster final : private juce::AudioIODeviceCallback
{
public:
    static constexpr int kFifoCapacity = 4096;

    CallAudioBroadcaster();
    ~CallAudioBroadcaster() override;

    CallAudioBroadcaster(const CallAudioBroadcaster&) = delete;
    CallAudioBroadcaster& operator=(const CallAudioBroadcaster&) = delete;

    /** Prepare smoothers for primary audio thread sample rate (called in audioDeviceAboutToStart). */
    void preparePrimary(double primarySampleRate) noexcept;

    /**
     * Real-time primary audio thread tap (STRICTLY zero allocations, zero locks).
     * Mixes post-master stereo guitar + optional raw Voice Mic (IN 1) into the lock-free FIFO.
     */
    void pushFromAudioThread(const float* guitarL,
                             const float* guitarR,
                             const float* rawMicIn1,
                             int numSamples,
                             RigState& state) noexcept;

    // -------------------------------------------------------------------------
    // UI / Message Thread Control & Device Discovery
    // -------------------------------------------------------------------------
    juce::StringArray getAvailableSharedOutputDevices();
    juce::String      findPreferredVirtualCableDevice(const juce::String& preferredName = {});
    bool              isVirtualCableInstalled();

    /** Opens secondary Windows Audio (Shared) output device and begins streaming. */
    bool startBroadcast(const juce::String& requestedDeviceName, double preferredSampleRate = 48000.0);

    /** Stops and closes the secondary output device completely (0% CPU). */
    void stopBroadcast();

    bool         isBroadcastActive() const noexcept { return broadcastActive.load(std::memory_order_acquire); }
    juce::String getActiveTargetDeviceName() const;
    juce::String getLastStatusMessage() const;
    bool         wasVirtualCableNotFound() const noexcept { return vbCableNotFound.load(std::memory_order_relaxed); }

private:
    // Secondary output device callback (runs on secondary WASAPI Shared thread)
    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    juce::AudioDeviceManager secondaryDeviceManager;

    // Pre-allocated lock-free stereo ring buffer (primary RT -> secondary Shared output)
    juce::AbstractFifo                 fifo { kFifoCapacity };
    std::array<float, kFifoCapacity>   ringL {};
    std::array<float, kFifoCapacity>   ringR {};

    // Primary-thread smoothers & metering (pre-allocated)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> sendGainSmooth { 0.7079f }; // -3 dB
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         muteFadeSmooth { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> micGainSmooth  { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         micEnableSmooth{ 0.0f };
    MeterBallistics sendMeterL;
    MeterBallistics sendMeterR;
    double          primaryFs { 48000.0 };

    // Secondary-thread safety limiter & underrun fade state
    BrickwallSafetyLimiter secondaryLimiter;
    float                  lastOutL { 0.0f };
    float                  lastOutR { 0.0f };

    std::atomic<bool> broadcastActive { false };
    std::atomic<bool> vbCableNotFound { false };

    mutable juce::CriticalSection infoLock; // ONLY used on UI thread for status/device name strings
    juce::String activeTargetName;
    juce::String lastStatusMessage { "Standby (OFF)" };
};

} // namespace worship
