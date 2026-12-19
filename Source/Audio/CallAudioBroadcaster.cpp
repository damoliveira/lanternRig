#include "Audio/CallAudioBroadcaster.h"

#include <algorithm>
#include <cmath>

namespace worship
{

CallAudioBroadcaster::CallAudioBroadcaster()
{
    ringL.fill(0.0f);
    ringR.fill(0.0f);
    preparePrimary(48000.0);
}

CallAudioBroadcaster::~CallAudioBroadcaster()
{
    stopBroadcast();
}

void CallAudioBroadcaster::preparePrimary(double primarySampleRate) noexcept
{
    primaryFs = std::max(8000.0, primarySampleRate);
    sendGainSmooth.reset(primaryFs, 0.015);
    muteFadeSmooth.reset(primaryFs, 0.012);
    micGainSmooth.reset(primaryFs, 0.015);
    micEnableSmooth.reset(primaryFs, 0.012);
    sendMeterL.reset();
    sendMeterR.reset();
}

void CallAudioBroadcaster::pushFromAudioThread(const float* guitarL,
                                               const float* guitarR,
                                               const float* rawMicIn1,
                                               int numSamples,
                                               RigState& state) noexcept
{
    if (!broadcastActive.load(std::memory_order_acquire) || numSamples <= 0 || guitarL == nullptr || guitarR == nullptr)
        return;

    const float sendDb = std::clamp(state.callSendLevelDb.load(std::memory_order_relaxed), -24.0f, 6.0f);
    const bool  muted  = state.callSendMuted.load(std::memory_order_relaxed);
    const bool  micOn  = state.callMicIn1Enabled.load(std::memory_order_relaxed) && (rawMicIn1 != nullptr);
    const float micDb  = std::clamp(state.callMicLevelDb.load(std::memory_order_relaxed), -24.0f, 12.0f);

    sendGainSmooth.setTargetValue(juce::Decibels::decibelsToGain(sendDb));
    muteFadeSmooth.setTargetValue(muted ? 0.0f : 1.0f);
    micGainSmooth.setTargetValue(juce::Decibels::decibelsToGain(micDb));
    micEnableSmooth.setTargetValue(micOn ? 1.0f : 0.0f);

    const int freeSpace = fifo.getFreeSpace();
    const int toWrite   = std::min(numSamples, freeSpace);

    float peakL = 0.0f;
    float peakR = 0.0f;

    if (toWrite > 0)
    {
        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        fifo.prepareToWrite(toWrite, start1, size1, start2, size2);

        int srcIdx = 0;
        uint32_t faults = 0u;
        auto writeSeg = [&](int dstStart, int segLen) noexcept
        {
            for (int i = 0; i < segLen; ++i, ++srcIdx)
            {
                const float sg = sendGainSmooth.getNextValue();
                const float mf = muteFadeSmooth.getNextValue();
                const float mg = micGainSmooth.getNextValue() * micEnableSmooth.getNextValue();

                const float micSample = (rawMicIn1 != nullptr) ? (rawMicIn1[srcIdx] * mg) : 0.0f;

                float l = (guitarL[srcIdx] * sg + micSample) * mf;
                float r = (guitarR[srcIdx] * sg + micSample) * mf;

                // Soft safety clamp before FIFO so secondary feed stays clean
                l = sanitizeSample(l, faults);
                r = sanitizeSample(r, faults);

                ringL[static_cast<size_t>(dstStart + i)] = l;
                ringR[static_cast<size_t>(dstStart + i)] = r;

                peakL = std::max(peakL, std::abs(l));
                peakR = std::max(peakR, std::abs(r));
            }
        };

        if (size1 > 0) writeSeg(start1, size1);
        if (size2 > 0) writeSeg(start2, size2);
        fifo.finishedWrite(size1 + size2);
    }

    // Advance smoothers if any trailing samples couldn't fit
    if (toWrite < numSamples)
    {
        const int rem = numSamples - toWrite;
        sendGainSmooth.skip(rem);
        muteFadeSmooth.skip(rem);
        micGainSmooth.skip(rem);
        micEnableSmooth.skip(rem);
    }

    // Simple smooth peak telemetry for Call Mode Send Meter
    const float prevL = state.callSendPeakL.load(std::memory_order_relaxed);
    const float prevR = state.callSendPeakR.load(std::memory_order_relaxed);
    state.callSendPeakL.store(std::max(peakL, prevL * 0.82f), std::memory_order_relaxed);
    state.callSendPeakR.store(std::max(peakR, prevR * 0.82f), std::memory_order_relaxed);
}

juce::StringArray CallAudioBroadcaster::getAvailableSharedOutputDevices()
{
    juce::StringArray outputs;
    const auto& types = secondaryDeviceManager.getAvailableDeviceTypes();
    for (auto* t : types)
    {
        if (t == nullptr)
            continue;
        // Strictly use Windows Audio (Shared Mode) — NEVER Exclusive or ASIO!
        if (t->getTypeName() == "Windows Audio")
        {
            t->scanForDevices();
            outputs = t->getDeviceNames(false); // false = output devices
            break;
        }
    }
    return outputs;
}

juce::String CallAudioBroadcaster::findPreferredVirtualCableDevice(const juce::String& preferredName)
{
    const auto outputs = getAvailableSharedOutputDevices();

    if (preferredName.isNotEmpty())
    {
        for (const auto& name : outputs)
            if (name.equalsIgnoreCase(preferredName))
                return name;
    }

    for (const auto& name : outputs)
    {
        if (name.containsIgnoreCase("CABLE Input") || name.containsIgnoreCase("VB-Audio"))
            return name;
    }

    return {};
}

bool CallAudioBroadcaster::isVirtualCableInstalled()
{
    return findPreferredVirtualCableDevice().isNotEmpty();
}

bool CallAudioBroadcaster::startBroadcast(const juce::String& requestedDeviceName, double preferredSampleRate)
{
    stopBroadcast();

    const auto outputs = getAvailableSharedOutputDevices();
    juce::String chosen = findPreferredVirtualCableDevice(requestedDeviceName);

    if (chosen.isEmpty())
    {
        vbCableNotFound.store(true, std::memory_order_relaxed);
        const juce::ScopedLock sl(infoLock);
        activeTargetName  = {};
        lastStatusMessage = "VB-Cable Not Found";
        return false;
    }

    vbCableNotFound.store(false, std::memory_order_relaxed);

    // Ensure secondary device manager is strictly in Windows Audio (Shared)
    secondaryDeviceManager.setCurrentAudioDeviceType("Windows Audio", true);

    juce::AudioDeviceManager::AudioDeviceSetup setup;
    setup.outputDeviceName         = chosen;
    setup.inputDeviceName          = {};
    setup.sampleRate               = std::max(44100.0, preferredSampleRate);
    setup.bufferSize               = 256;
    setup.useDefaultInputChannels  = false;
    setup.useDefaultOutputChannels = true;
    setup.inputChannels.clear();
    setup.outputChannels.clear();
    setup.outputChannels.setRange(0, 2, true);

    juce::String err = secondaryDeviceManager.setAudioDeviceSetup(setup, true);
    if (err.isNotEmpty() || secondaryDeviceManager.getCurrentAudioDevice() == nullptr)
    {
        // Retry letting WASAPI Shared pick its native sample rate / buffer size
        setup.sampleRate = 0.0;
        setup.bufferSize = 0;
        err = secondaryDeviceManager.setAudioDeviceSetup(setup, true);
    }

    if (err.isNotEmpty() || secondaryDeviceManager.getCurrentAudioDevice() == nullptr)
    {
        const juce::ScopedLock sl(infoLock);
        activeTargetName  = {};
        lastStatusMessage = "Error: " + (err.isNotEmpty() ? err : juce::String("Cannot open output device"));
        return false;
    }

    fifo.reset();
    ringL.fill(0.0f);
    ringR.fill(0.0f);
    lastOutL = 0.0f;
    lastOutR = 0.0f;

    secondaryDeviceManager.addAudioCallback(this);
    broadcastActive.store(true, std::memory_order_release);

    {
        const juce::ScopedLock sl(infoLock);
        activeTargetName  = chosen;
        lastStatusMessage = "LIVE -> " + chosen;
    }
    return true;
}

void CallAudioBroadcaster::stopBroadcast()
{
    broadcastActive.store(false, std::memory_order_release);
    secondaryDeviceManager.removeAudioCallback(this);
    secondaryDeviceManager.closeAudioDevice();
    fifo.reset();

    const juce::ScopedLock sl(infoLock);
    activeTargetName  = {};
    lastStatusMessage = "Standby (OFF)";
}

juce::String CallAudioBroadcaster::getActiveTargetDeviceName() const
{
    const juce::ScopedLock sl(infoLock);
    return activeTargetName;
}

juce::String CallAudioBroadcaster::getLastStatusMessage() const
{
    const juce::ScopedLock sl(infoLock);
    return lastStatusMessage;
}

void CallAudioBroadcaster::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    const double sr = (device != nullptr && device->getCurrentSampleRate() > 8000.0)
        ? device->getCurrentSampleRate()
        : 48000.0;
    secondaryLimiter.prepare(sr);
    lastOutL = 0.0f;
    lastOutR = 0.0f;
}

void CallAudioBroadcaster::audioDeviceStopped()
{
    lastOutL = 0.0f;
    lastOutR = 0.0f;
}

void CallAudioBroadcaster::audioDeviceIOCallbackWithContext(const float* const* /*inputChannelData*/,
                                                            int /*numInputChannels*/,
                                                            float* const* outputChannelData,
                                                            int numOutputChannels,
                                                            int numSamples,
                                                            const juce::AudioIODeviceCallbackContext& /*context*/)
{
    juce::ScopedNoDenormals noDenormals;

    if (numSamples <= 0 || numOutputChannels <= 0)
        return;

    // Clear extra channels beyond stereo
    for (int ch = 2; ch < numOutputChannels; ++ch)
    {
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear(outputChannelData[ch], numSamples);
    }

    float* outL = (numOutputChannels >= 1) ? outputChannelData[0] : nullptr;
    float* outR = (numOutputChannels >= 2) ? outputChannelData[1] : nullptr;
    if (outL == nullptr)
        return;

    if (!broadcastActive.load(std::memory_order_acquire))
    {
        juce::FloatVectorOperations::clear(outL, numSamples);
        if (outR != nullptr) juce::FloatVectorOperations::clear(outR, numSamples);
        return;
    }

    // Clock-drift protection: if FIFO fills > 75%, drop oldest excess samples down to ~25%
    constexpr int kHighWater = (kFifoCapacity * 3) / 4;
    constexpr int kTargetFill = kFifoCapacity / 4;
    int ready = fifo.getNumReady();
    if (ready > kHighWater)
    {
        const int excess = ready - std::max(numSamples, kTargetFill);
        if (excess > 0)
        {
            int s1 = 0, n1 = 0, s2 = 0, n2 = 0;
            fifo.prepareToRead(excess, s1, n1, s2, n2);
            fifo.finishedRead(n1 + n2);
            ready = fifo.getNumReady();
        }
    }

    const int toRead = std::min(numSamples, ready);
    int dstIdx = 0;

    if (toRead > 0)
    {
        int s1 = 0, n1 = 0, s2 = 0, n2 = 0;
        fifo.prepareToRead(toRead, s1, n1, s2, n2);

        auto copySeg = [&](int srcStart, int segLen) noexcept
        {
            for (int i = 0; i < segLen; ++i, ++dstIdx)
            {
                const float l = ringL[static_cast<size_t>(srcStart + i)];
                const float r = ringR[static_cast<size_t>(srcStart + i)];
                outL[dstIdx] = l;
                if (outR != nullptr) outR[dstIdx] = r;
                lastOutL = l;
                lastOutR = r;
            }
        };

        if (n1 > 0) copySeg(s1, n1);
        if (n2 > 0) copySeg(s2, n2);
        fifo.finishedRead(n1 + n2);
    }

    // Underrun protection: smoothly fade remaining samples to silence (zero clicks!)
    if (dstIdx < numSamples)
    {
        constexpr float kDecay = 0.96f;
        for (; dstIdx < numSamples; ++dstIdx)
        {
            lastOutL = flushDenormal(lastOutL * kDecay);
            lastOutR = flushDenormal(lastOutR * kDecay);
            outL[dstIdx] = lastOutL;
            if (outR != nullptr) outR[dstIdx] = lastOutR;
        }
    }

    // Gentle -1.0 dBFS safety limiter so Discord / Google Meet never clips
    if (outR != nullptr)
    {
        sanitizeStereoBlock(outL, outR, numSamples);
        secondaryLimiter.processStereo(outL, outR, numSamples);
    }
    else
    {
        uint32_t faults = 0u;
        for (int i = 0; i < numSamples; ++i)
            outL[i] = std::clamp(sanitizeSample(outL[i], faults), -0.89125f, 0.89125f);
    }
}

} // namespace worship
