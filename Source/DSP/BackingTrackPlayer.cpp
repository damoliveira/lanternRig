#include "DSP/BackingTrackPlayer.h"
#include <algorithm>
#include <cmath>

namespace worship
{

// =============================================================================
// Background LoaderThread (Decodes MP3/WAV/FLAC/OGG & Resamples Off RT Thread!)
// =============================================================================
BackingTrackPlayer::LoaderThread::LoaderThread(BackingTrackPlayer& ownerRef)
    : juce::Thread("WorshipRigTrackLoader"), owner(ownerRef)
{
    formatManager.registerBasicFormats(); // Includes MP3 via JUCE_USE_MP3AUDIOFORMAT=1 + WAV/AIFF/FLAC/OGG
    startThread(juce::Thread::Priority::low);
}

void BackingTrackPlayer::LoaderThread::requestLoad(const juce::File& file, double targetSampleRate)
{
    {
        const juce::ScopedLock sl(reqLock);
        pendingFile = file;
        targetSr    = std::max(8000.0, targetSampleRate);
        hasRequest  = true;
    }
    owner.loadingFlag.store(true, std::memory_order_relaxed);
    notify();
}

void BackingTrackPlayer::LoaderThread::run()
{
    while (!threadShouldExit())
    {
        juce::File fileToLoad;
        double destSr = 48000.0;

        {
            const juce::ScopedLock sl(reqLock);
            if (hasRequest)
            {
                fileToLoad = pendingFile;
                destSr     = targetSr;
                hasRequest = false;
            }
        }

        if (!fileToLoad.existsAsFile())
        {
            wait(250);
            continue;
        }

        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(fileToLoad));
        if (reader == nullptr || reader->lengthInSamples <= 0)
        {
            owner.loadingFlag.store(false, std::memory_order_relaxed);
            owner.publishDecodedTrack(nullptr, "Unsupported or empty audio file");
            continue;
        }

        // Strict Phase 9 Memory Safety Cap: never exceed 250 MB decoded stereo float RAM OR 20 minutes!
        const double srcSr = std::max(8000.0, reader->sampleRate);
        const double ratio = srcSr / destSr;
        constexpr int64_t kMaxDecodedBytes     = 250LL * 1024LL * 1024LL;
        constexpr int64_t kBytesPerStereoFrame = 2LL * static_cast<int64_t>(sizeof(float));
        const int64_t maxDestByBytes = kMaxDecodedBytes / kBytesPerStereoFrame;
        const int64_t maxDestByTime  = static_cast<int64_t>(destSr * 1200.0); // 20 minutes ceiling
        const int64_t maxDestSamples = std::min(maxDestByBytes, maxDestByTime);
        const int64_t maxSrcSamples  = std::max<int64_t>(1, static_cast<int64_t>(std::floor(static_cast<double>(maxDestSamples) * ratio)));

        const bool wasCapped = (reader->lengthInSamples > maxSrcSamples);
        const int srcLen = static_cast<int>(std::min<int64_t>(reader->lengthInSamples, maxSrcSamples));
        const int numCh  = std::clamp(static_cast<int>(reader->numChannels), 1, 2);

        juce::AudioBuffer<float> rawBuf(numCh, srcLen);
        reader->read(&rawBuf, 0, srcLen, 0, true, numCh > 1);

        if (threadShouldExit())
            break;

        const int destLen = (std::abs(srcSr - destSr) < 1.0)
            ? srcLen
            : std::clamp(static_cast<int>(std::floor(static_cast<double>(srcLen) / ratio)),
                         1, static_cast<int>(maxDestSamples));

        auto* decoded = new DecodedTrack();
        decoded->sampleRate  = destSr;
        decoded->displayName = fileToLoad.getFileNameWithoutExtension();
        decoded->sourceFile  = fileToLoad;
        decoded->samplesL.resize(static_cast<size_t>(destLen), 0.0f);
        decoded->samplesR.resize(static_cast<size_t>(destLen), 0.0f);

        const float* srcL = rawBuf.getReadPointer(0);
        const float* srcR = rawBuf.getReadPointer(numCh > 1 ? 1 : 0);

        if (std::abs(srcSr - destSr) < 1.0)
        {
            std::copy(srcL, srcL + destLen, decoded->samplesL.begin());
            std::copy(srcR, srcR + destLen, decoded->samplesR.begin());
        }
        else
        {
            juce::LagrangeInterpolator interpL, interpR;
            interpL.reset();
            interpR.reset();
            interpL.process(ratio, srcL, decoded->samplesL.data(), destLen);
            interpR.process(ratio, srcR, decoded->samplesR.data(), destLen);
        }

        // Compute compact 240-bucket peak pixel-art waveform thumbnail off RT thread
        decoded->waveform.fill(0.0f);
        const double bucketSpan = static_cast<double>(destLen) / static_cast<double>(kWaveformBuckets);
        for (int b = 0; b < kWaveformBuckets; ++b)
        {
            const int s0 = std::clamp(static_cast<int>(b * bucketSpan), 0, destLen - 1);
            const int s1 = std::clamp(static_cast<int>((b + 1) * bucketSpan), s0 + 1, destLen);
            const int step = std::max(1, (s1 - s0) / 64);
            float pk = 0.0f;
            for (int s = s0; s < s1; s += step)
            {
                const float a = std::max(std::abs(decoded->samplesL[static_cast<size_t>(s)]),
                                         std::abs(decoded->samplesR[static_cast<size_t>(s)]));
                if (a > pk) pk = a;
            }
            decoded->waveform[static_cast<size_t>(b)] = std::clamp(pk, 0.0f, 1.0f);
        }

        const juce::String status = wasCapped
            ? ("WARN: Trimmed to 250 MB safe cap - " + decoded->displayName)
            : decoded->displayName;
        owner.loadingFlag.store(false, std::memory_order_relaxed);
        owner.publishDecodedTrack(decoded, status);
    }
}

// =============================================================================
// BackingTrackPlayer
// =============================================================================
BackingTrackPlayer::BackingTrackPlayer()
    : loaderThread(*this)
{
    uiWaveform.fill(0.0f);
}

BackingTrackPlayer::~BackingTrackPlayer()
{
    loaderThread.signalThreadShouldExit();
    loaderThread.notify();
    loaderThread.stopThread(2000);

    delete activeTrack;
    activeTrack = nullptr;
    delete pendingTrack.exchange(nullptr, std::memory_order_acq_rel);
    trackReaper.collectAll();
}

void BackingTrackPlayer::prepare(double sampleRate, int maxBlockSize)
{
    fs       = std::max(8000.0, sampleRate);
    maxBlock = std::max(64, maxBlockSize);

    // Pre-allocate stereo SignalsmithStretch for studio-quality music speed/pitch control
    stretch.presetDefault(2, static_cast<float>(fs));
    stretch.setTransposeSemitones(0.0f);
    stretch.reset();

    // Up to 1.5x maxBlock input samples for 125% playback speed with headroom
    const size_t inCap = static_cast<size_t>(maxBlock * 2 + 64);
    inScratchL.assign(inCap, 0.0f);
    inScratchR.assign(inCap, 0.0f);
    outScratchL.assign(static_cast<size_t>(maxBlock), 0.0f);
    outScratchR.assign(static_cast<size_t>(maxBlock), 0.0f);

    fadeStep = static_cast<float>(1.0 / std::max(1.0, fs * 0.006)); // 6 ms clickless fade
    volSmooth.reset(fs, 0.015);
    volSmooth.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(-6.0f));
    reset();
}

void BackingTrackPlayer::reset() noexcept
{
    stretch.reset();
    stretcherActive = false;
    playFade        = 0.0f;
    abXfadeGain     = 1.0f;
}

void BackingTrackPlayer::loadTrackFileAsync(const juce::File& file)
{
    if (!file.existsAsFile())
        return;
    {
        const juce::ScopedLock sl(uiMetaLock);
        uiStatusText = "Decoding " + file.getFileName() + "...";
    }
    loaderThread.requestLoad(file, fs);
}

void BackingTrackPlayer::unloadTrack()
{
    playingFlag.store(false, std::memory_order_relaxed);
    wantUnload.store(true, std::memory_order_release);
    const juce::ScopedLock sl(uiMetaLock);
    uiTrackName  = "No Track Loaded";
    uiStatusText = "Drop MP3 / WAV or pick from Tracks/";
    uiTrackFile  = juce::File();
    uiWaveform.fill(0.0f);
}

void BackingTrackPlayer::publishDecodedTrack(DecodedTrack* newTrack, const juce::String& statusMsg)
{
    {
        const juce::ScopedLock sl(uiMetaLock);
        uiStatusText = statusMsg;
        if (newTrack != nullptr)
        {
            uiTrackName = newTrack->displayName;
            uiTrackFile = newTrack->sourceFile;
            uiWaveform  = newTrack->waveform;
        }
    }

    if (newTrack != nullptr)
    {
        playingFlag.store(false, std::memory_order_relaxed);
        wantUnload.store(false, std::memory_order_relaxed);
        DecodedTrack* oldPending = pendingTrack.exchange(newTrack, std::memory_order_acq_rel);
        delete oldPending; // Safe: we are on LoaderThread, never RT thread!
    }
}

int BackingTrackPlayer::collectRetiredTracks()
{
    return trackReaper.collectAll();
}

void BackingTrackPlayer::setPlaying(bool shouldPlay) noexcept { playingFlag.store(shouldPlay, std::memory_order_relaxed); }

void BackingTrackPlayer::togglePlayPause() noexcept
{
    const bool cur = playingFlag.load(std::memory_order_relaxed);
    playingFlag.store(!cur, std::memory_order_relaxed);
}

void BackingTrackPlayer::stopAndRewind() noexcept
{
    playingFlag.store(false, std::memory_order_relaxed);
    pendingRewind.store(true, std::memory_order_release);
}

void BackingTrackPlayer::seekNormalized(float norm01) noexcept
{
    pendingSeek.store(std::clamp(norm01, 0.0f, 1.0f), std::memory_order_release);
}

void BackingTrackPlayer::setPointAToCurrent(RigState& state) noexcept
{
    const float dur = state.trackDurationSec.load(std::memory_order_relaxed);
    if (dur <= 0.1f) return;
    const float norm = std::clamp(state.trackPosSec.load(std::memory_order_relaxed) / dur, 0.0f, 0.99f);
    state.trackPointANorm.store(norm, std::memory_order_relaxed);
    if (state.trackPointBNorm.load(std::memory_order_relaxed) <= norm + 0.01f)
        state.trackPointBNorm.store(1.0f, std::memory_order_relaxed);
}

void BackingTrackPlayer::setPointBToCurrent(RigState& state) noexcept
{
    const float dur = state.trackDurationSec.load(std::memory_order_relaxed);
    if (dur <= 0.1f) return;
    const float norm = std::clamp(state.trackPosSec.load(std::memory_order_relaxed) / dur, 0.01f, 1.0f);
    const float ptA  = state.trackPointANorm.load(std::memory_order_relaxed);
    if (norm > ptA + 0.005f)
    {
        state.trackPointBNorm.store(norm, std::memory_order_relaxed);
        state.trackLoopAB.store(true, std::memory_order_relaxed);
    }
}

void BackingTrackPlayer::clearLoopAB(RigState& state) noexcept
{
    state.trackLoopAB.store(false, std::memory_order_relaxed);
    state.trackPointANorm.store(0.0f, std::memory_order_relaxed);
    state.trackPointBNorm.store(1.0f, std::memory_order_relaxed);
}

juce::String BackingTrackPlayer::getTrackName() const       { const juce::ScopedLock sl(uiMetaLock); return uiTrackName; }
juce::String BackingTrackPlayer::getStatusText() const      { const juce::ScopedLock sl(uiMetaLock); return uiStatusText; }
juce::File   BackingTrackPlayer::getCurrentTrackFile() const { const juce::ScopedLock sl(uiMetaLock); return uiTrackFile; }

std::array<float, BackingTrackPlayer::kWaveformBuckets> BackingTrackPlayer::getWaveformPeaks() const
{
    const juce::ScopedLock sl(uiMetaLock);
    return uiWaveform;
}

void BackingTrackPlayer::readLinearSpan(const DecodedTrack& trk, float* dstL, float* dstR, int count,
                                        int loopStart, int loopEnd, bool loopEnabled) noexcept
{
    const int total = trk.getNumSamples();
    if (total <= 0)
    {
        juce::FloatVectorOperations::clear(dstL, count);
        juce::FloatVectorOperations::clear(dstR, count);
        return;
    }

    const int effStart = loopEnabled ? std::clamp(loopStart, 0, total - 1) : 0;
    const int effEnd   = loopEnabled ? std::clamp(loopEnd, effStart + 1, total) : total;
    const int xfadeSmp = std::min(static_cast<int>(fs * 0.005), std::max(1, (effEnd - effStart) / 8));

    for (int i = 0; i < count; ++i)
    {
        int idx = static_cast<int>(readPos);
        if (idx >= effEnd)
        {
            if (loopEnabled)
            {
                readPos = static_cast<double>(effStart);
                idx     = effStart;
                abXfadeGain = 0.0f;
            }
            else
            {
                dstL[i] = 0.0f;
                dstR[i] = 0.0f;
                playingFlag.store(false, std::memory_order_relaxed);
                readPos = 0.0;
                continue;
            }
        }
        if (idx < 0)
            idx = 0;

        float g = 1.0f;
        if (loopEnabled && xfadeSmp > 2)
        {
            const int distToEnd = effEnd - 1 - idx;
            if (distToEnd < xfadeSmp)
                g = static_cast<float>(distToEnd) / static_cast<float>(xfadeSmp);
            else if (abXfadeGain < 1.0f)
            {
                abXfadeGain = std::min(1.0f, abXfadeGain + 1.0f / static_cast<float>(xfadeSmp));
                g = abXfadeGain;
            }
        }

        dstL[i] = trk.samplesL[static_cast<size_t>(idx)] * g;
        dstR[i] = trk.samplesR[static_cast<size_t>(idx)] * g;
        readPos += 1.0;
    }
}

void BackingTrackPlayer::processAndSumStereo(float* outL, float* outR, int numSamples, RigState& state) noexcept
{
    state.trackLoading.store(loadingFlag.load(std::memory_order_relaxed), std::memory_order_relaxed);

    // 1. Lock-free swap of any newly decoded track (ZERO allocations, ZERO locks!)
    if (DecodedTrack* incoming = pendingTrack.exchange(nullptr, std::memory_order_acq_rel))
    {
        if (activeTrack != nullptr)
        {
            // Hand old track to bounded 16-slot lock-free AudioObjectReaper for off-RT deletion
            if (!trackReaper.retireFromAudioThread(activeTrack))
            {
                // Reaper momentarily full: put incoming back and try next block
                pendingTrack.exchange(incoming, std::memory_order_acq_rel);
            }
            else
            {
                activeTrack = incoming;
                readPos     = 0.0;
                playFade    = 0.0f;
                stretch.reset();
                stretcherActive = false;
            }
        }
        else
        {
            activeTrack = incoming;
            readPos     = 0.0;
            playFade    = 0.0f;
            stretch.reset();
            stretcherActive = false;
        }
    }

    if (wantUnload.exchange(false, std::memory_order_acq_rel) && activeTrack != nullptr)
    {
        if (trackReaper.retireFromAudioThread(activeTrack))
        {
            activeTrack = nullptr;
            readPos     = 0.0;
            playFade    = 0.0f;
        }
    }

    if (activeTrack == nullptr || activeTrack->getNumSamples() <= 0)
    {
        currentlyActive = false;
        state.trackLoaded.store(false, std::memory_order_relaxed);
        state.trackPlaying.store(false, std::memory_order_relaxed);
        state.trackDurationSec.store(0.0f, std::memory_order_relaxed);
        state.trackPosSec.store(0.0f, std::memory_order_relaxed);
        volSmooth.skip(numSamples);
        return;
    }

    const int totalSamples = activeTrack->getNumSamples();
    const bool loopAB      = state.trackLoopAB.load(std::memory_order_relaxed);
    const float ptA        = std::clamp(state.trackPointANorm.load(std::memory_order_relaxed), 0.0f, 0.99f);
    const float ptB        = std::clamp(state.trackPointBNorm.load(std::memory_order_relaxed), ptA + 0.005f, 1.0f);
    const int loopStart    = static_cast<int>(ptA * static_cast<float>(totalSamples));
    const int loopEnd      = std::max(loopStart + 64, static_cast<int>(ptB * static_cast<float>(totalSamples)));

    if (pendingRewind.exchange(false, std::memory_order_acq_rel))
    {
        readPos = loopAB ? static_cast<double>(loopStart) : 0.0;
        stretch.reset();
        abXfadeGain = 1.0f;
    }

    const float seekTarget = pendingSeek.exchange(-1.0f, std::memory_order_acq_rel);
    if (seekTarget >= 0.0f)
    {
        readPos = static_cast<double>(seekTarget) * static_cast<double>(totalSamples - 1);
        stretch.reset();
        abXfadeGain = 1.0f;
    }

    const float volDb = std::clamp(state.trackVolumeDb.load(std::memory_order_relaxed), -36.0f, 0.0f);
    volSmooth.setTargetValue(volDb <= -35.9f ? 0.0f : juce::Decibels::decibelsToGain(volDb));

    const bool isPlaying = playingFlag.load(std::memory_order_relaxed);
    state.trackLoaded.store(true, std::memory_order_relaxed);
    state.trackPlaying.store(isPlaying, std::memory_order_relaxed);
    state.trackDurationSec.store(static_cast<float>(totalSamples) / static_cast<float>(fs), std::memory_order_relaxed);

    if (!isPlaying && playFade <= 1.0e-5f)
    {
        currentlyActive = false;
        volSmooth.skip(numSamples);
        state.trackPosSec.store(static_cast<float>(readPos) / static_cast<float>(fs), std::memory_order_relaxed);
        return;
    }
    currentlyActive = true;

    const float speed     = std::clamp(state.trackSpeed.load(std::memory_order_relaxed), 0.50f, 1.25f);
    const int   pitchSemi = std::clamp(state.trackPitchSemitones.load(std::memory_order_relaxed), -6, 6);
    const bool  needStretch = (std::abs(speed - 1.0f) > 0.001f) || (pitchSemi != 0);

    const int n = std::min(numSamples, maxBlock);

    if (!needStretch)
    {
        // Smart Zero-Overhead Bypass: bit-transparent direct buffer read (0% stretcher CPU!)
        if (stretcherActive)
        {
            stretch.reset();
            stretcherActive = false;
        }
        readLinearSpan(*activeTrack, outScratchL.data(), outScratchR.data(), n, loopStart, loopEnd, loopAB);
    }
    else
    {
        if (!stretcherActive)
        {
            stretch.reset();
            stretcherActive = true;
            lastPitchSemi   = -999;
        }
        if (pitchSemi != lastPitchSemi)
        {
            stretch.setTransposeSemitones(static_cast<float>(pitchSemi));
            lastPitchSemi = pitchSemi;
        }

        const int inCount = std::clamp(static_cast<int>(std::round(static_cast<double>(n) * static_cast<double>(speed))),
                                       1, static_cast<int>(inScratchL.size()));
        readLinearSpan(*activeTrack, inScratchL.data(), inScratchR.data(), inCount, loopStart, loopEnd, loopAB);

        float* inPtrs[2]  = { inScratchL.data(),  inScratchR.data() };
        float* outPtrs[2] = { outScratchL.data(), outScratchR.data() };
        stretch.process(inPtrs, inCount, outPtrs, n);
    }

    for (int i = 0; i < n; ++i)
    {
        playFade = isPlaying ? std::min(1.0f, playFade + fadeStep)
                             : std::max(0.0f, playFade - fadeStep);
        const float g = volSmooth.getNextValue() * playFade;
        outL[i] += outScratchL[static_cast<size_t>(i)] * g;
        outR[i] += outScratchR[static_cast<size_t>(i)] * g;
    }

    state.trackPosSec.store(static_cast<float>(readPos) / static_cast<float>(fs), std::memory_order_relaxed);
}

} // namespace worship
