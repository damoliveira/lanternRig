#include "DSP/TransposeSection.h"
#include <algorithm>
#include <cmath>

namespace worship
{

void TransposeSection::prepare(double sampleRate, int maxBlockSize)
{
    fs       = std::max(8000.0, sampleRate);
    maxBlock = std::max(64, maxBlockSize);

    // Ultra-low-latency live guitar polyphony tuning at 48 kHz (native fast radix-2/3/5 FFT sizes):
    // ULTRA: 768 block / 192 interval (16.0 ms, 4x overlap) | BALANCED: 640 block / 192 interval (13.3 ms)
    const int blockSmp       = std::max(512, static_cast<int>(std::round(fs * (768.0 / 48000.0))));
    const int blockBalSmp    = std::max(384, static_cast<int>(std::round(fs * (640.0 / 48000.0))));
    const int intervalSmp    = std::max(128, static_cast<int>(std::round(fs * (192.0 / 48000.0))));
    const int intervalBalSmp = std::max(128, static_cast<int>(std::round(fs * (192.0 / 48000.0))));
    stretch.configure(1, blockSmp, intervalSmp, false);
    stretch.setTransposeSemitones(0.0f, 0.25f);
    stretchBal.configure(1, blockBalSmp, intervalBalSmp, false);
    stretchBal.setTransposeSemitones(0.0f, 0.25f);

    dryScratch.assign(static_cast<size_t>(maxBlock), 0.0f);
    wetScratch.assign(static_cast<size_t>(maxBlock), 0.0f);

    activeCrossfade.prepare(fs, 0.015);
    activeCrossfade.reset(false);
    semiSmooth.reset(fs, 0.012);
    semiSmooth.setCurrentAndTargetValue(0.0f);

    wasActive = false;
    reset();
}

void TransposeSection::reset() noexcept
{
    stretch.reset();
    stretchBal.reset();
    std::fill(dryScratch.begin(), dryScratch.end(), 0.0f);
    std::fill(wetScratch.begin(), wetScratch.end(), 0.0f);
    wasActive       = false;
    usingBalanced   = false;
    currentlyActive = false;
}

float TransposeSection::getLatencyMs() const noexcept
{
    if (!currentlyActive || fs <= 0.0)
        return 0.0f;
    const auto& activeSt = usingBalanced ? stretchBal : stretch;
    const int samples = activeSt.inputLatency() + activeSt.outputLatency();
    return static_cast<float>((static_cast<double>(samples) / fs) * 1000.0);
}

void TransposeSection::process(float* monoSamples, int numSamples, RigState& state) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const int semi = std::clamp(state.transposeSemitones.load(std::memory_order_relaxed), -12, 12);
    const bool active = (semi != 0);
    activeCrossfade.setEngaged(active);

    // Strict Zero-Latency & Zero-CPU Bypass when Transpose == 0 semitones
    if (activeCrossfade.isFullyBypassed())
    {
        wasActive       = false;
        currentlyActive = false;
        semiSmooth.setCurrentAndTargetValue(0.0f);
        return;
    }

    currentlyActive = true;
    const bool wantBalanced = (state.audioQualityMode.load(std::memory_order_relaxed) == static_cast<int>(AudioQualityMode::Balanced))
                           || state.autoProtectTripped.load(std::memory_order_relaxed);
    auto& activeStretch = wantBalanced ? stretchBal : stretch;

    if (!wasActive || wantBalanced != usingBalanced)
    {
        // Allocation-free reset on wake prevents stale buffer artifacts
        activeStretch.reset();
        semiSmooth.setCurrentAndTargetValue(static_cast<float>(semi));
        wasActive     = true;
        usingBalanced = wantBalanced;
    }
    else
    {
        semiSmooth.setTargetValue(static_cast<float>(semi));
    }

    const int n = std::min(numSamples, maxBlock);
    const bool needBlend = !activeCrossfade.isFullyEngaged();
    if (needBlend)
        juce::FloatVectorOperations::copy(dryScratch.data(), monoSamples, n);

    const float curSemi = semiSmooth.skip(n);
    activeStretch.setTransposeSemitones(curSemi, 0.25f);

    float* inArr[1]  = { monoSamples };
    float* outArr[1] = { wetScratch.data() };
    activeStretch.process(inArr, n, outArr, n);

    if (needBlend)
    {
        for (int i = 0; i < n; ++i)
        {
            const float w = activeCrossfade.getNextWetGain();
            monoSamples[i] = dryScratch[static_cast<size_t>(i)]
                           + w * (wetScratch[static_cast<size_t>(i)] - dryScratch[static_cast<size_t>(i)]);
        }
    }
    else
    {
        activeCrossfade.skip(n);
        juce::FloatVectorOperations::copy(monoSamples, wetScratch.data(), n);
    }
}

juce::String TransposeSection::formatSemitoneBadge(int semitones)
{
    const int s = std::clamp(semitones, -12, 12);
    if (s == 0)
        return "0 ST (STD)";
    if (s == -1) return "-1 (Eb)";
    if (s == -2) return "-2 (D)";
    if (s == -3) return "-3 (C#)";
    if (s == -4) return "-4 (C)";
    if (s == -5) return "-5 (B)";
    if (s == -12) return "-12 (BASS)";
    if (s > 0 && s <= 7)
        return "+" + juce::String(s) + " (CAPO " + juce::String(s) + ")";
    return (s > 0 ? "+" : "") + juce::String(s) + " ST";
}

} // namespace worship
