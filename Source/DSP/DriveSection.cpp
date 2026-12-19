#include "DSP/DriveSection.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
// Smooth 1N914 silicon diode clipper with subtle asymmetry for warm harmonic richness
inline float ts8SiliconClip(float x) noexcept
{
    constexpr float bias = 0.055f;
    const float s = x + bias;
    const float y = (s >= 0.0f)
        ? fastTanh(s * 1.12f) * (1.0f / 1.12f)
        : fastTanh(s * 0.94f) * (1.0f / 0.94f);
    return y - (fastTanh(bias * 1.12f) * (1.0f / 1.12f));
}

// Touch-sensitive asymmetric soft clipping for Xotic BB Preamp (cleans up smoothly with guitar volume)
inline float bbDynamicClip(float x, float dynBias) noexcept
{
    const float b = std::clamp(dynBias, -0.15f, 0.15f);
    const float s = x + b;
    // Soft algebraic/tanh hybrid preserves pick articulation and singing sustain
    const float y = (s >= 0.0f)
        ? (s / std::sqrt(1.0f + 0.72f * s * s))
        : (s / std::sqrt(1.0f + 0.58f * s * s));
    const float dc = (b >= 0.0f)
        ? (b / std::sqrt(1.0f + 0.72f * b * b))
        : (b / std::sqrt(1.0f + 0.58f * b * b));
    return y - dc;
}

// Musical output boost taper: 0.0 -> -24 dB, 0.5 -> unity (0 dB), 1.0 -> maxBoostDb
inline float mapPedalLevelToLinear(float norm, float maxBoostDb) noexcept
{
    const float n = std::clamp(norm, 0.0f, 1.0f);
    if (n <= 0.001f)
        return 0.0f;
    const float db = (n < 0.5f)
        ? (-24.0f + (n * 2.0f) * 24.0f)         // -24 dB .. 0 dB
        : ((n - 0.5f) * 2.0f * maxBoostDb);     // 0 dB .. +maxBoostDb
    return juce::Decibels::decibelsToGain(db);
}
} // namespace

void DriveSection::prepare(double sampleRate, int maxBlockSize)
{
    fs       = std::max(8000.0, sampleRate);
    maxBlock = std::max(64, maxBlockSize);

    oversampler4x.initProcessing(static_cast<size_t>(maxBlock));
    oversampler4x.reset();
    oversampler2x.initProcessing(static_cast<size_t>(maxBlock));
    oversampler2x.reset();
    bbOversampler4x.initProcessing(static_cast<size_t>(maxBlock));
    bbOversampler4x.reset();
    bbOversampler2x.initProcessing(static_cast<size_t>(maxBlock));
    bbOversampler2x.reset();

    baseDryScratch.assign(static_cast<size_t>(maxBlock), 0.0f);
    pedalDryScratch.assign(static_cast<size_t>(maxBlock * 4 + 32), 0.0f);

    sectionBypass.prepare(fs, 0.008);

    // 15 ms smooth order-swap crossfade
    orderSwapFade.reset(fs, 0.015);
    orderSwapFade.setCurrentAndTargetValue(1.0f);
    switchTailDecayCoeff = static_cast<float>(std::exp(-1.0 / (0.005 * fs)));

    ts8DriveSmooth.reset(fs, 0.015);
    ts8ToneSmooth.reset(fs, 0.015);
    ts8LevelSmooth.reset(fs, 0.015);

    bbGainSmooth.reset(fs, 0.015);
    bbVolSmooth.reset(fs, 0.015);
    bbBassSmooth.reset(fs, 0.015);
    bbTrebleSmooth.reset(fs, 0.015);

    activeOsFactor = -1;
    reconfigureOversampledRates(4);
    reset();
}

void DriveSection::reconfigureOversampledRates(int factor) noexcept
{
    const int clamped = (factor == 2) ? 2 : 4;
    if (clamped == activeOsFactor)
        return;

    activeOsFactor = clamped;
    osFs = fs * static_cast<double>(activeOsFactor);

    ts8Bypass.prepare(osFs, 0.008);
    bbBypass.prepare(osFs, 0.008);

    // Authentic TS808 pre-emphasis (720 Hz HPF + 4.5 kHz anti-fizz LPF) at active OS rate
    ts8PreHpf.setHighPass(osFs, 720.0, 0.7071);
    ts8PreLpf.setCutoff(osFs, 4500.0);
    ts8MidBody.setPeak(osFs, 720.0, 0.75, 2.2);
    ts8PostDc.setHighPass(osFs, 28.0, 0.7071);

    // BB Preamp full-range conditioning (gentle 65 Hz sub-bass HPF, no forced mid-hump)
    bbInputHpf.setHighPass(osFs, 65.0, 0.7071);
    bbPostDc.setHighPass(osFs, 22.0, 0.7071);
    bbSmoothAir.setCutoff(osFs, 10000.0);

    bbEnvAtkCoeff = static_cast<float>(std::exp(-1.0 / (0.004 * osFs)));
    bbEnvRelCoeff = static_cast<float>(std::exp(-1.0 / (0.060 * osFs)));

    cachedTs8Tone  = -1.0f;
    cachedBbBass   = -99.0f;
    cachedBbTreble = -99.0f;
}

void DriveSection::reset() noexcept
{
    oversampler4x.reset();
    oversampler2x.reset();
    bbOversampler4x.reset();
    bbOversampler2x.reset();
    ts8RunningNow = false;
    bbRunningNow  = false;
    ts8PreHpf.reset();
    ts8PreLpf.reset();
    ts8MidBody.reset();
    ts8PostDc.reset();
    ts8ToneLpf.reset();
    ts8ToneTilt.reset();
    bbInputHpf.reset();
    bbPostDc.reset();
    bbActiveBass.reset();
    bbActiveTreble.reset();
    bbSmoothAir.reset();
    bbDynEnv = 0.0f;
}

void DriveSection::updateTs8FiltersIfNeeded(float smoothTone) noexcept
{
    const float tone = std::clamp(smoothTone, 0.0f, 1.0f);
    if (std::abs(tone - cachedTs8Tone) > 1.0e-4f)
    {
        // Classic TS808 passive Tone voicing: 700 Hz warm up to 3.5 kHz chimey + subtle upper tilt
        const double cutoffHz = 700.0 * std::pow(3500.0 / 700.0, static_cast<double>(tone));
        ts8ToneLpf.setCutoff(osFs, cutoffHz);
        const double tiltDb = (static_cast<double>(tone) - 0.5) * 4.0;
        ts8ToneTilt.setHighShelf(osFs, 2200.0, tiltDb, 0.7071);
        cachedTs8Tone = tone;
    }
}

void DriveSection::updateBbFiltersIfNeeded(float smoothBassDb, float smoothTrebleDb) noexcept
{
    const float bassDb   = std::clamp(smoothBassDb, -15.0f, 15.0f);
    const float trebleDb = std::clamp(smoothTrebleDb, -15.0f, 15.0f);

    if (std::abs(bassDb - cachedBbBass) > 1.0e-3f)
    {
        if (std::abs(bassDb) < 0.02f)
            bbActiveBass.setBypass(); // Strictly flat (0.0 dB) at 12 o'clock
        else
            bbActiveBass.setLowShelf(osFs, 110.0, static_cast<double>(bassDb), 0.7071);
        cachedBbBass = bassDb;
    }
    if (std::abs(trebleDb - cachedBbTreble) > 1.0e-3f)
    {
        if (std::abs(trebleDb) < 0.02f)
            bbActiveTreble.setBypass(); // Strictly flat (0.0 dB) at 12 o'clock
        else
            bbActiveTreble.setHighShelf(osFs, 2800.0, static_cast<double>(trebleDb), 0.7071);
        cachedBbTreble = trebleDb;
    }
}

void DriveSection::processTs8Oversampled(float* os, int osSamples,
                                         float driveStart, float driveEnd,
                                         float levelStart, float levelEnd) noexcept
{
    if (ts8Bypass.isFullyBypassed())
        return;

    const bool needMix = !ts8Bypass.isFullyEngaged();
    if (needMix)
    {
        const int copyN = std::min(osSamples, static_cast<int>(pedalDryScratch.size()));
        juce::FloatVectorOperations::copy(pedalDryScratch.data(), os, copyN);
    }

    const float invN = 1.0f / static_cast<float>(std::max(1, osSamples));
    const float clipStart = 1.2f + std::pow(driveStart, 1.85f) * 32.0f;
    const float clipEnd   = 1.2f + std::pow(driveEnd,   1.85f) * 32.0f;
    const float outStart  = mapPedalLevelToLinear(levelStart, 18.0f) * 0.75f;
    const float outEnd    = mapPedalLevelToLinear(levelEnd,   18.0f) * 0.75f;

    for (int i = 0; i < osSamples; ++i)
    {
        const float t        = static_cast<float>(i) * invN;
        const float clipGain = clipStart + t * (clipEnd - clipStart);
        const float outGain  = outStart  + t * (outEnd  - outStart);

        const float xClean = os[i];
        // Band-limited >720 Hz / <4.5 kHz clipping path summed with unity clean signal (real TS808 op-amp topology)
        const float xBand  = ts8PreLpf.processSample(ts8PreHpf.processSample(xClean));
        float y = xClean + ts8SiliconClip(xBand * clipGain) * 0.85f;

        y = ts8MidBody.processSample(y);
        y = ts8PostDc.processSample(y);
        y = ts8ToneLpf.processSample(y);
        y = ts8ToneTilt.processSample(y);

        os[i] = y * outGain;
    }

    if (needMix)
    {
        for (int i = 0; i < osSamples; ++i)
        {
            const float wet = ts8Bypass.getNextWetGain();
            os[i] = pedalDryScratch[static_cast<size_t>(i)] + wet * (os[i] - pedalDryScratch[static_cast<size_t>(i)]);
        }
    }
    else
    {
        ts8Bypass.skip(osSamples);
    }
}

void DriveSection::processBbOversampled(float* os, int osSamples,
                                        float gainStart, float gainEnd,
                                        float volStart, float volEnd) noexcept
{
    if (bbBypass.isFullyBypassed())
        return;

    const bool needMix = !bbBypass.isFullyEngaged();
    if (needMix)
    {
        const int copyN = std::min(osSamples, static_cast<int>(pedalDryScratch.size()));
        juce::FloatVectorOperations::copy(pedalDryScratch.data(), os, copyN);
    }

    const float invN = 1.0f / static_cast<float>(std::max(1, osSamples));
    const float preStart = 1.0f + std::pow(gainStart, 1.9f) * 28.0f;
    const float preEnd   = 1.0f + std::pow(gainEnd,   1.9f) * 28.0f;
    const float outStart = mapPedalLevelToLinear(volStart, 22.0f) * 0.88f;
    const float outEnd   = mapPedalLevelToLinear(volEnd,   22.0f) * 0.88f;

    for (int i = 0; i < osSamples; ++i)
    {
        const float t       = static_cast<float>(i) * invN;
        const float gain    = gainStart + t * (gainEnd - gainStart);
        const float preGain = preStart  + t * (preEnd  - preStart);
        const float outGain = outStart  + t * (outEnd  - outStart);

        float x = bbInputHpf.processSample(os[i]);

        // Subtle dynamic envelope warmth & touch-sensitive bias shift
        const float absX = std::abs(x);
        const float ec   = (absX > bbDynEnv) ? bbEnvAtkCoeff : bbEnvRelCoeff;
        bbDynEnv = absX + ec * (bbDynEnv - absX);
        const float dynComp = 1.0f / (1.0f + 0.18f * gain * bbDynEnv);
        const float dynBias = 0.025f + std::min(bbDynEnv * 0.08f, 0.06f);

        x = bbDynamicClip(x * preGain * dynComp, dynBias);
        x = bbPostDc.processSample(x);

        // Post-clipping Active Baxandall 2-Band EQ (+/- 15 dB Bass @ 110 Hz, Treble @ 2.8 kHz)
        x = bbActiveBass.processSample(x);
        x = bbActiveTreble.processSample(x);
        x = bbSmoothAir.processSample(x);

        os[i] = x * outGain;
    }

    if (needMix)
    {
        for (int i = 0; i < osSamples; ++i)
        {
            const float wet = bbBypass.getNextWetGain();
            os[i] = pedalDryScratch[static_cast<size_t>(i)] + wet * (os[i] - pedalDryScratch[static_cast<size_t>(i)]);
        }
    }
    else
    {
        bbBypass.skip(osSamples);
    }
}

void DriveSection::process(float* monoSamples, int numSamples, RigState& state) noexcept
{
    processStackedPair(monoSamples, numSamples, state, state.driveOrderBbFirst.load(std::memory_order_relaxed));
}

void DriveSection::processStackedPair(float* monoSamples, int numSamples, RigState& state, bool bbFirstOrder) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const bool ts8On = state.ts8Enabled.load(std::memory_order_relaxed);
    const bool bbOn  = state.bbEnabled.load(std::memory_order_relaxed);

    sectionBypass.setEngaged(ts8On || bbOn);
    ts8Bypass.setEngaged(ts8On);
    bbBypass.setEngaged(bbOn);

    // When BOTH drives are fully bypassed, skip oversampling completely (0 extra latency, 0 CPU!)
    if (sectionBypass.isFullyBypassed())
    {
        currentlyActive = false;
        ts8RunningNow   = false;
        bbRunningNow    = false;
        lastOutSample = monoSamples[numSamples - 1];
        return;
    }
    currentlyActive = true;
    ts8RunningNow   = !ts8Bypass.isFullyBypassed();
    bbRunningNow    = !bbBypass.isFullyBypassed();

    const bool useBalanced = (state.audioQualityMode.load(std::memory_order_relaxed) == static_cast<int>(AudioQualityMode::Balanced))
                          || state.autoProtectTripped.load(std::memory_order_relaxed);
    const int targetFactor = useBalanced ? 2 : 4;
    if (targetFactor != activeOsFactor)
    {
        reconfigureOversampledRates(targetFactor);
        switchTailSample = lastOutSample;
        orderSwapFade.setCurrentAndTargetValue(0.0f);
        orderSwapFade.setTargetValue(1.0f);
    }

    const int n = std::min(numSamples, maxBlock);
    const bool needSectionDryMix = !sectionBypass.isFullyEngaged();
    if (needSectionDryMix)
        juce::FloatVectorOperations::copy(baseDryScratch.data(), monoSamples, n);

    const bool bbFirst = bbFirstOrder;
    if (bbFirst != lastOrderBbFirst)
    {
        lastOrderBbFirst = bbFirst;
        // 15 ms clickless crossfade from previous routing tail into swapped routing
        switchTailSample = lastOutSample;
        orderSwapFade.setCurrentAndTargetValue(0.0f);
        orderSwapFade.setTargetValue(1.0f);
    }

    ts8DriveSmooth.setTargetValue(std::clamp(state.ts8Drive.load(std::memory_order_relaxed), 0.0f, 1.0f));
    ts8ToneSmooth.setTargetValue(std::clamp(state.ts8Tone.load(std::memory_order_relaxed), 0.0f, 1.0f));
    ts8LevelSmooth.setTargetValue(std::clamp(state.ts8Level.load(std::memory_order_relaxed), 0.0f, 1.0f));

    bbGainSmooth.setTargetValue(std::clamp(state.bbGain.load(std::memory_order_relaxed), 0.0f, 1.0f));
    bbVolSmooth.setTargetValue(std::clamp(state.bbVolume.load(std::memory_order_relaxed), 0.0f, 1.0f));
    bbBassSmooth.setTargetValue(std::clamp(state.bbBassDb.load(std::memory_order_relaxed), -15.0f, 15.0f));
    bbTrebleSmooth.setTargetValue(std::clamp(state.bbTrebleDb.load(std::memory_order_relaxed), -15.0f, 15.0f));

    const float ts8D0 = ts8DriveSmooth.getCurrentValue();
    const float ts8D1 = ts8DriveSmooth.skip(n);
    const float ts8T1 = ts8ToneSmooth.skip(n);
    const float ts8L0 = ts8LevelSmooth.getCurrentValue();
    const float ts8L1 = ts8LevelSmooth.skip(n);

    const float bbG0  = bbGainSmooth.getCurrentValue();
    const float bbG1  = bbGainSmooth.skip(n);
    const float bbV0  = bbVolSmooth.getCurrentValue();
    const float bbV1  = bbVolSmooth.skip(n);
    const float bbB1  = bbBassSmooth.skip(n);
    const float bbTr1 = bbTrebleSmooth.skip(n);

    updateTs8FiltersIfNeeded(ts8T1);
    updateBbFiltersIfNeeded(bbB1, bbTr1);

    float* chPtrs[1] = { monoSamples };
    juce::dsp::AudioBlock<float> baseBlock(chPtrs, 1, static_cast<size_t>(n));
    auto& activeOs = (activeOsFactor == 2) ? oversampler2x : oversampler4x;
    auto osBlock   = activeOs.processSamplesUp(baseBlock);

    float* osPtr = osBlock.getChannelPointer(0);
    const int osNum = static_cast<int>(osBlock.getNumSamples());

    if (!bbFirst)
    {
        processTs8Oversampled(osPtr, osNum, ts8D0, ts8D1, ts8L0, ts8L1);
        processBbOversampled(osPtr, osNum, bbG0, bbG1, bbV0, bbV1);
    }
    else
    {
        processBbOversampled(osPtr, osNum, bbG0, bbG1, bbV0, bbV1);
        processTs8Oversampled(osPtr, osNum, ts8D0, ts8D1, ts8L0, ts8L1);
    }

    activeOs.processSamplesDown(baseBlock);

    // Clickless 15 ms order-swap transition
    if (orderSwapFade.isSmoothing() || std::abs(switchTailSample) > 1.0e-5f)
    {
        for (int i = 0; i < n; ++i)
        {
            const float fadeIn = orderSwapFade.getNextValue();
            monoSamples[i] = monoSamples[i] * fadeIn + switchTailSample * (1.0f - fadeIn);
            switchTailSample *= switchTailDecayCoeff;
        }
        if (std::abs(switchTailSample) < 1.0e-6f)
            switchTailSample = 0.0f;
    }

    // Clickless base-rate crossfade when engaging/disengaging the entire 4x oversampled drive section
    if (needSectionDryMix)
    {
        for (int i = 0; i < n; ++i)
        {
            const float wet = sectionBypass.getNextWetGain();
            monoSamples[i] = baseDryScratch[static_cast<size_t>(i)] + wet * (monoSamples[i] - baseDryScratch[static_cast<size_t>(i)]);
        }
    }
    else
    {
        sectionBypass.skip(n);
    }

    lastOutSample = monoSamples[n - 1];
}

void DriveSection::processSingleTs8(float* monoSamples, int numSamples, RigState& state) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const bool ts8On = state.ts8Enabled.load(std::memory_order_relaxed);
    ts8Bypass.setEngaged(ts8On);
    if (ts8Bypass.isFullyBypassed())
    {
        ts8RunningNow   = false;
        currentlyActive = bbRunningNow;
        return;
    }
    ts8RunningNow   = true;
    currentlyActive = true;

    const bool useBalanced = (state.audioQualityMode.load(std::memory_order_relaxed) == static_cast<int>(AudioQualityMode::Balanced))
                          || state.autoProtectTripped.load(std::memory_order_relaxed);
    reconfigureOversampledRates(useBalanced ? 2 : 4);

    const int n = std::min(numSamples, maxBlock);
    ts8DriveSmooth.setTargetValue(std::clamp(state.ts8Drive.load(std::memory_order_relaxed), 0.0f, 1.0f));
    ts8ToneSmooth.setTargetValue(std::clamp(state.ts8Tone.load(std::memory_order_relaxed), 0.0f, 1.0f));
    ts8LevelSmooth.setTargetValue(std::clamp(state.ts8Level.load(std::memory_order_relaxed), 0.0f, 1.0f));

    const float ts8D0 = ts8DriveSmooth.getCurrentValue();
    const float ts8D1 = ts8DriveSmooth.skip(n);
    const float ts8T1 = ts8ToneSmooth.skip(n);
    const float ts8L0 = ts8LevelSmooth.getCurrentValue();
    const float ts8L1 = ts8LevelSmooth.skip(n);
    updateTs8FiltersIfNeeded(ts8T1);

    float* chPtrs[1] = { monoSamples };
    juce::dsp::AudioBlock<float> baseBlock(chPtrs, 1, static_cast<size_t>(n));
    auto& activeOs = (activeOsFactor == 2) ? oversampler2x : oversampler4x;
    auto osBlock   = activeOs.processSamplesUp(baseBlock);
    processTs8Oversampled(osBlock.getChannelPointer(0), static_cast<int>(osBlock.getNumSamples()),
                          ts8D0, ts8D1, ts8L0, ts8L1);
    activeOs.processSamplesDown(baseBlock);
}

void DriveSection::processSingleBb(float* monoSamples, int numSamples, RigState& state) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const bool bbOn = state.bbEnabled.load(std::memory_order_relaxed);
    bbBypass.setEngaged(bbOn);
    if (bbBypass.isFullyBypassed())
    {
        bbRunningNow    = false;
        currentlyActive = ts8RunningNow;
        return;
    }
    bbRunningNow    = true;
    currentlyActive = true;

    const bool useBalanced = (state.audioQualityMode.load(std::memory_order_relaxed) == static_cast<int>(AudioQualityMode::Balanced))
                          || state.autoProtectTripped.load(std::memory_order_relaxed);
    reconfigureOversampledRates(useBalanced ? 2 : 4);

    const int n = std::min(numSamples, maxBlock);
    bbGainSmooth.setTargetValue(std::clamp(state.bbGain.load(std::memory_order_relaxed), 0.0f, 1.0f));
    bbVolSmooth.setTargetValue(std::clamp(state.bbVolume.load(std::memory_order_relaxed), 0.0f, 1.0f));
    bbBassSmooth.setTargetValue(std::clamp(state.bbBassDb.load(std::memory_order_relaxed), -15.0f, 15.0f));
    bbTrebleSmooth.setTargetValue(std::clamp(state.bbTrebleDb.load(std::memory_order_relaxed), -15.0f, 15.0f));

    const float bbG0  = bbGainSmooth.getCurrentValue();
    const float bbG1  = bbGainSmooth.skip(n);
    const float bbV0  = bbVolSmooth.getCurrentValue();
    const float bbV1  = bbVolSmooth.skip(n);
    const float bbB1  = bbBassSmooth.skip(n);
    const float bbTr1 = bbTrebleSmooth.skip(n);
    updateBbFiltersIfNeeded(bbB1, bbTr1);

    float* chPtrs[1] = { monoSamples };
    juce::dsp::AudioBlock<float> baseBlock(chPtrs, 1, static_cast<size_t>(n));
    auto& activeOs = (activeOsFactor == 2) ? bbOversampler2x : bbOversampler4x;
    auto osBlock   = activeOs.processSamplesUp(baseBlock);
    processBbOversampled(osBlock.getChannelPointer(0), static_cast<int>(osBlock.getNumSamples()),
                         bbG0, bbG1, bbV0, bbV1);
    activeOs.processSamplesDown(baseBlock);
}

} // namespace worship
