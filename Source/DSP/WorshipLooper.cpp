#include "DSP/WorshipLooper.h"
#include <algorithm>
#include <cmath>

namespace worship
{

void WorshipLooper::prepare(double sampleRate, int /*maxBlockSize*/)
{
    fs = std::max(8000.0, sampleRate);
    maxLoopSamples = std::max(static_cast<int>(std::ceil(fs * kMaxLoopSeconds)), 48000 * 60);

    for (size_t b = 0; b < 2; ++b)
    {
        bufL[b].assign(static_cast<size_t>(maxLoopSamples), 0.0f);
        bufR[b].assign(static_cast<size_t>(maxLoopSamples), 0.0f);
    }
    sampleGen.assign(static_cast<size_t>(maxLoopSamples), 0u);

    fadeStep = static_cast<float>(1.0 / std::max(1.0, fs * 0.008)); // 8 ms clickless ramp
    levelSmooth.reset(fs, 0.015);
    levelSmooth.setCurrentAndTargetValue(1.0f);

    clearInternal();
}

void WorshipLooper::reset() noexcept
{
    clearInternal();
}

void WorshipLooper::triggerRecPlayDub() noexcept { pendingCmdMask.fetch_or(kCmdRecPlayDub, std::memory_order_release); }
void WorshipLooper::triggerStop() noexcept       { pendingCmdMask.fetch_or(kCmdStop,       std::memory_order_release); }
void WorshipLooper::triggerUndoRedo() noexcept   { pendingCmdMask.fetch_or(kCmdUndoRedo,   std::memory_order_release); }
void WorshipLooper::triggerClear() noexcept      { pendingCmdMask.fetch_or(kCmdClear,      std::memory_order_release); }

void WorshipLooper::clearInternal() noexcept
{
    looperState          = LooperState::Empty;
    pendingRecEndAtBeat1 = false;
    loopLength           = 0;
    playPos              = 0;
    activeBuf            = 0;
    backupBuf            = 1;
    hasBackup            = false;
    isUndone             = false;
    playFade             = 0.0f;
    ++editGen;
    if (editGen == 0u)
    {
        std::fill(sampleGen.begin(), sampleGen.end(), 0u);
        editGen = 1u;
    }
}

void WorshipLooper::finalizeRecordingSeam() noexcept
{
    if (loopLength <= 8)
    {
        clearInternal();
        return;
    }

    // Apply clickless 7 ms cosine taper at loop start & end boundary so seam wrap never pops!
    const int xfade = std::min(static_cast<int>(fs * 0.007), loopLength / 8);
    if (xfade > 2)
    {
        auto& l = bufL[static_cast<size_t>(activeBuf)];
        auto& r = bufR[static_cast<size_t>(activeBuf)];
        for (int i = 0; i < xfade; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(xfade);
            const float w = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::pi * t);
            l[static_cast<size_t>(i)] *= w;
            r[static_cast<size_t>(i)] *= w;

            const int endIdx = loopLength - 1 - i;
            l[static_cast<size_t>(endIdx)] *= w;
            r[static_cast<size_t>(endIdx)] *= w;
        }
    }

    playPos              = 0;
    looperState          = LooperState::Playing;
    pendingRecEndAtBeat1 = false;
    hasBackup            = false;
    isUndone             = false;
}

void WorshipLooper::beginOverdubLayer() noexcept
{
    if (loopLength <= 0)
        return;

    if (isUndone)
    {
        // User undid previous overdub and is now recording a fresh overdub over backupBuf!
        // Keep backupBuf as the immutable undo layer, and write the new overdub into activeBuf!
        isUndone  = false;
        hasBackup = true;
    }
    else if (hasBackup)
    {
        // Finalize any samples in activeBuf not yet lazily copied from backupBuf before flipping
        auto& dstL = bufL[static_cast<size_t>(activeBuf)];
        auto& dstR = bufR[static_cast<size_t>(activeBuf)];
        const auto& srcL = bufL[static_cast<size_t>(backupBuf)];
        const auto& srcR = bufR[static_cast<size_t>(backupBuf)];
        for (int i = 0; i < loopLength; ++i)
        {
            const auto idx = static_cast<size_t>(i);
            if (sampleGen[idx] != editGen)
            {
                dstL[idx] = srcL[idx];
                dstR[idx] = srcR[idx];
            }
        }
        std::swap(activeBuf, backupBuf);
        hasBackup = true;
    }
    else
    {
        // First overdub on top of initial base layer (activeBuf holds complete base layer)
        std::swap(activeBuf, backupBuf);
        hasBackup = true;
    }

    ++editGen;
    if (editGen == 0u)
    {
        std::fill(sampleGen.begin(), sampleGen.end(), 0u);
        editGen = 1u;
    }

    looperState = LooperState::Overdub;
}

void WorshipLooper::handleModeAndCommands(RigState& state, bool isPostCall) noexcept
{
    const bool wantPost = state.looperPostMode.load(std::memory_order_relaxed);
    if (wantPost != lastPostMode)
    {
        // Safe automatic clear when switching PRE <-> POST to prevent feedback loops
        clearInternal();
        lastPostMode = wantPost;
        publishTelemetry(state);
    }

    if (wantPost != isPostCall)
        return;

    const uint32_t cmds = pendingCmdMask.exchange(0u, std::memory_order_acq_rel);
    if (cmds == 0u)
        return;

    const bool wantSync = state.looperSyncToClick.load(std::memory_order_relaxed)
                       && state.metroEnabled.load(std::memory_order_relaxed);

    if (cmds & kCmdClear)
    {
        clearInternal();
        publishTelemetry(state);
        return;
    }

    if (cmds & kCmdStop)
    {
        if (looperState == LooperState::Recording)
        {
            finalizeRecordingSeam();
            looperState = LooperState::Stopped;
            playPos = 0;
        }
        else if (looperState == LooperState::Waiting)
        {
            clearInternal();
        }
        else if (looperState != LooperState::Empty)
        {
            looperState = LooperState::Stopped;
            playPos = 0;
        }
        publishTelemetry(state);
        return;
    }

    if (cmds & kCmdUndoRedo)
    {
        if (hasBackup && (looperState == LooperState::Playing || looperState == LooperState::Stopped || looperState == LooperState::Overdub))
        {
            if (looperState == LooperState::Overdub)
                looperState = LooperState::Playing;
            isUndone = !isUndone;
            publishTelemetry(state);
        }
        return;
    }

    if (cmds & kCmdRecPlayDub)
    {
        switch (looperState)
        {
            case LooperState::Empty:
                loopLength = 0;
                playPos    = 0;
                activeBuf  = 0;
                backupBuf  = 1;
                hasBackup  = false;
                isUndone   = false;
                pendingRecEndAtBeat1 = false;
                looperState = wantSync ? LooperState::Waiting : LooperState::Recording;
                break;

            case LooperState::Waiting:
                clearInternal();
                break;

            case LooperState::Recording:
                if (wantSync && loopLength > static_cast<int>(fs * 0.25))
                    pendingRecEndAtBeat1 = true;
                else
                    finalizeRecordingSeam();
                break;

            case LooperState::Playing:
                beginOverdubLayer();
                break;

            case LooperState::Overdub:
                looperState = LooperState::Playing;
                break;

            case LooperState::Stopped:
                playPos     = 0;
                looperState = LooperState::Playing;
                break;
        }
        publishTelemetry(state);
    }
}

void WorshipLooper::publishTelemetry(RigState& state) noexcept
{
    state.looperState.store(static_cast<int>(looperState), std::memory_order_relaxed);
    state.looperLengthSec.store(static_cast<float>(loopLength) / static_cast<float>(fs), std::memory_order_relaxed);
    state.looperPosSec.store(static_cast<float>(playPos) / static_cast<float>(fs), std::memory_order_relaxed);
    state.looperCanUndo.store(hasBackup, std::memory_order_relaxed);
    state.looperIsUndone.store(isUndone, std::memory_order_relaxed);
}

void WorshipLooper::processPreMono(float* monoSamples, int numSamples, RigState& state, int beatOneOffset) noexcept
{
    handleModeAndCommands(state, false);
    if (lastPostMode)
        return; // Currently in POST Stereo Jam mode

    const float lvlDb = std::clamp(state.looperLevelDb.load(std::memory_order_relaxed), -36.0f, 6.0f);
    levelSmooth.setTargetValue(lvlDb <= -35.9f ? 0.0f : juce::Decibels::decibelsToGain(lvlDb));

    if (looperState == LooperState::Empty || (looperState == LooperState::Stopped && playFade <= 0.0f))
    {
        levelSmooth.skip(numSamples);
        playFade = 0.0f;
        return;
    }

    auto& actL = bufL[static_cast<size_t>(activeBuf)];
    auto& actR = bufR[static_cast<size_t>(activeBuf)];
    const auto& bakL = bufL[static_cast<size_t>(backupBuf)];

    for (int i = 0; i < numSamples; ++i)
    {
        const float inS = monoSamples[i];
        const float lvl = levelSmooth.getNextValue();

        if (looperState == LooperState::Waiting && beatOneOffset == i)
        {
            looperState = LooperState::Recording;
            loopLength  = 0;
            playPos     = 0;
        }
        else if (looperState == LooperState::Recording && pendingRecEndAtBeat1 && beatOneOffset == i)
        {
            finalizeRecordingSeam();
        }

        if (looperState == LooperState::Recording)
        {
            if (loopLength < maxLoopSamples)
            {
                const auto idx = static_cast<size_t>(loopLength);
                actL[idx] = inS;
                actR[idx] = inS;
                sampleGen[idx] = editGen;
                ++loopLength;
                playPos = loopLength;
            }
            else
            {
                finalizeRecordingSeam();
            }
            playFade = std::max(0.0f, playFade - fadeStep);
        }
        else if (looperState == LooperState::Playing || looperState == LooperState::Overdub)
        {
            playFade = std::min(1.0f, playFade + fadeStep);
            const auto idx = static_cast<size_t>(playPos);

            float loopSample = 0.0f;
            if (hasBackup && isUndone)
            {
                loopSample = bakL[idx];
            }
            else if (hasBackup)
            {
                if (sampleGen[idx] != editGen)
                {
                    // Lazy O(1) background sync from backup layer!
                    actL[idx] = bakL[idx];
                    actR[idx] = bakL[idx];
                    sampleGen[idx] = editGen;
                }
                loopSample = actL[idx];
            }
            else
            {
                loopSample = actL[idx];
            }

            if (looperState == LooperState::Overdub)
            {
                // Soft-clamp overdub accumulation to avoid runaway digital clipping
                const float sum = std::clamp(loopSample + inS, -1.8f, 1.8f);
                actL[idx] = sum;
                actR[idx] = sum;
                sampleGen[idx] = editGen;
            }

            // Sum recorded DI loop + live guitar into the rig!
            monoSamples[i] = inS + loopSample * lvl * playFade;

            if (++playPos >= loopLength)
                playPos = 0;
        }
        else // Stopped / Waiting
        {
            playFade = std::max(0.0f, playFade - fadeStep);
        }
    }

    publishTelemetry(state);
}

void WorshipLooper::processPostStereo(float* left, float* right, int numSamples, RigState& state, int beatOneOffset) noexcept
{
    handleModeAndCommands(state, true);
    if (!lastPostMode)
        return; // Currently in PRE Tone Lab mode

    const float lvlDb = std::clamp(state.looperLevelDb.load(std::memory_order_relaxed), -36.0f, 6.0f);
    levelSmooth.setTargetValue(lvlDb <= -35.9f ? 0.0f : juce::Decibels::decibelsToGain(lvlDb));

    if (looperState == LooperState::Empty || (looperState == LooperState::Stopped && playFade <= 0.0f))
    {
        levelSmooth.skip(numSamples);
        playFade = 0.0f;
        return;
    }

    auto& actL = bufL[static_cast<size_t>(activeBuf)];
    auto& actR = bufR[static_cast<size_t>(activeBuf)];
    const auto& bakL = bufL[static_cast<size_t>(backupBuf)];
    const auto& bakR = bufR[static_cast<size_t>(backupBuf)];

    for (int i = 0; i < numSamples; ++i)
    {
        const float inL = left[i];
        const float inR = right[i];
        const float lvl = levelSmooth.getNextValue();

        if (looperState == LooperState::Waiting && beatOneOffset == i)
        {
            looperState = LooperState::Recording;
            loopLength  = 0;
            playPos     = 0;
        }
        else if (looperState == LooperState::Recording && pendingRecEndAtBeat1 && beatOneOffset == i)
        {
            finalizeRecordingSeam();
        }

        if (looperState == LooperState::Recording)
        {
            if (loopLength < maxLoopSamples)
            {
                const auto idx = static_cast<size_t>(loopLength);
                actL[idx] = inL;
                actR[idx] = inR;
                sampleGen[idx] = editGen;
                ++loopLength;
                playPos = loopLength;
            }
            else
            {
                finalizeRecordingSeam();
            }
            playFade = std::max(0.0f, playFade - fadeStep);
        }
        else if (looperState == LooperState::Playing || looperState == LooperState::Overdub)
        {
            playFade = std::min(1.0f, playFade + fadeStep);
            const auto idx = static_cast<size_t>(playPos);

            float loopL = 0.0f;
            float loopR = 0.0f;
            if (hasBackup && isUndone)
            {
                loopL = bakL[idx];
                loopR = bakR[idx];
            }
            else if (hasBackup)
            {
                if (sampleGen[idx] != editGen)
                {
                    actL[idx] = bakL[idx];
                    actR[idx] = bakR[idx];
                    sampleGen[idx] = editGen;
                }
                loopL = actL[idx];
                loopR = actR[idx];
            }
            else
            {
                loopL = actL[idx];
                loopR = actR[idx];
            }

            if (looperState == LooperState::Overdub)
            {
                actL[idx] = std::clamp(loopL + inL, -1.8f, 1.8f);
                actR[idx] = std::clamp(loopR + inR, -1.8f, 1.8f);
                sampleGen[idx] = editGen;
            }

            left[i]  = inL + loopL * lvl * playFade;
            right[i] = inR + loopR * lvl * playFade;

            if (++playPos >= loopLength)
                playPos = 0;
        }
        else
        {
            playFade = std::max(0.0f, playFade - fadeStep);
        }
    }

    publishTelemetry(state);
}

} // namespace worship
