#include "DSP/CabSection.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
constexpr float kHalfPi = juce::MathConstants<float>::halfPi;
}

CabSection::CabSection()
    : convolutionA(juce::dsp::Convolution::NonUniform { 256 }),
      convolutionB(juce::dsp::Convolution::NonUniform { 256 })
{
}

void CabSection::prepare(double sampleRate, int maxBlockSize)
{
    fs       = std::max(8000.0, sampleRate);
    // Keep pre-allocated scratch buffers generous (4096) so switching 64 <-> 480 smp NEVER under-allocates,
    // while sizing Convolution's head FFT to the ACTUAL host blockSize (64..1024) for spike-free 64-smp ASIO!
    maxBlock = std::max(4096, maxBlockSize);

    bufA.assign(static_cast<size_t>(maxBlock), 0.0f);
    bufB.assign(static_cast<size_t>(maxBlock), 0.0f);
    builtInBuf.assign(static_cast<size_t>(maxBlock), 0.0f);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate       = fs;
    spec.maximumBlockSize = static_cast<juce::uint32>(std::clamp(maxBlockSize, 64, 1024));
    spec.numChannels      = 1;
    convolutionA.prepare(spec);
    convolutionB.prepare(spec);

    // Pre-allocate 6 ms fractional alignment line for IR B (0..5 ms + margin)
    irBAlignDelay.setMaximumDelayInSamples(static_cast<int>(std::ceil(fs * 0.008)) + 8);
    irBAlignDelay.prepare(spec);

    configureBuiltInAlnicoCab();

    cabBypass.prepare(fs, 0.008);
    cabBBypass.prepare(fs, 0.008);
    anyCustomIrMix.prepare(fs, 0.012);
    anyCustomIrMix.reset(irALoadedFlag.load(std::memory_order_relaxed) || irBLoadedFlag.load(std::memory_order_relaxed));
    customIrBMix.prepare(fs, 0.012);
    customIrBMix.reset(irBLoadedFlag.load(std::memory_order_relaxed));

    blendSmooth.reset(fs, 0.015);
    alignSmooth.reset(fs, 0.020);
    phaseBSmooth.reset(fs, 0.010);
    spreadSmooth.reset(fs, 0.018);
    cabOutGain.reset(fs, 0.015);
    cabBOutGain.reset(fs, 0.015);

    blendSmooth.setCurrentAndTargetValue(0.50f);
    alignSmooth.setCurrentAndTargetValue(0.0f);
    phaseBSmooth.setCurrentAndTargetValue(1.0f);
    spreadSmooth.setCurrentAndTargetValue(0.0f);
    cabOutGain.setCurrentAndTargetValue(1.0f);
    cabBOutGain.setCurrentAndTargetValue(1.0f);

    cachedLowCutHz  = -1.0f;
    cachedHighCutHz = -1.0f;

    reset();
}

void CabSection::reset() noexcept
{
    convolutionA.reset();
    convolutionB.reset();
    irBAlignDelay.reset();

    alnicoHpf.reset();
    alnicoThumpPeak.reset();
    alnicoBoxDip.reset();
    alnicoChimePeak.reset();
    alnicoFizzNotch.reset();
    alnicoLpf1.reset();
    alnicoLpf2.reset();

    cabBHpf.reset();
    cabBThumpPeak.reset();
    cabBBoxDip.reset();
    cabBChimePeak.reset();
    cabBFizzNotch.reset();
    cabBLpf1.reset();
    cabBLpf2.reset();

    postLowCutL.reset();  postLowCutR.reset();
    postHighCutL.reset(); postHighCutR.reset();
}

void CabSection::configureBuiltInAlnicoCab() noexcept
{
    // Musically voiced open-back 2x12 Celestion Alnico Blue curve (minimum-phase IIR cascade)
    alnicoHpf.setHighPass(fs, 80.0, 0.82);
    alnicoThumpPeak.setPeak(fs, 115.0, 1.55, 3.2);
    alnicoBoxDip.setPeak(fs, 390.0, 1.15, -2.4);
    alnicoChimePeak.setPeak(fs, 2500.0, 1.35, 3.4);
    alnicoFizzNotch.setPeak(fs, 4400.0, 2.20, -3.2);
    alnicoLpf1.setLowPass(fs, 5500.0, 0.7071);
    alnicoLpf2.setLowPass(fs, 6000.0, 0.7071);

    // Complementary 2x12 Jensen/Greenback-inspired warm voicing for Dual-Amp stereo Cab B fallback
    // (slightly different resonance & presence peak gives natural stereo L/R spread out of the box!)
    cabBHpf.setHighPass(fs, 74.0, 0.80);
    cabBThumpPeak.setPeak(fs, 108.0, 1.45, 2.9);
    cabBBoxDip.setPeak(fs, 430.0, 1.10, -2.6);
    cabBChimePeak.setPeak(fs, 2150.0, 1.25, 3.1);
    cabBFizzNotch.setPeak(fs, 4700.0, 2.10, -3.0);
    cabBLpf1.setLowPass(fs, 5200.0, 0.7071);
    cabBLpf2.setLowPass(fs, 5800.0, 0.7071);
}

void CabSection::loadTrimmedIrIntoConvolver(juce::dsp::Convolution& conv, const juce::File& wavFile)
{
    const bool fullLength = fullIrLengthFlag.load(std::memory_order_relaxed);
    if (!fullLength)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        if (std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(wavFile)); reader != nullptr)
        {
            const double irSr = std::max(8000.0, reader->sampleRate);
            const int totalSamples = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, 48000 * 2));
            if (totalSamples > 0)
            {
                // Guitar cab IRs hold 99.9% of their tone in the first 45 ms (~2160 smp @ 48 kHz).
                // Trimming long 200-500 ms room tails with a 5 ms cosine fade-out cuts 64-smp FFT load by ~10x!
                const int maxTrimSamples = static_cast<int>(std::round(irSr * 0.045));
                const int keepSamples    = std::min(totalSamples, std::max(512, maxTrimSamples));
                const int numCh          = std::clamp(static_cast<int>(reader->numChannels), 1, 2);

                juce::AudioBuffer<float> rawBuf(numCh, keepSamples);
                reader->read(&rawBuf, 0, keepSamples, 0, true, numCh > 1);

                juce::AudioBuffer<float> monoIr(1, keepSamples);
                if (numCh == 1)
                {
                    monoIr.copyFrom(0, 0, rawBuf, 0, 0, keepSamples);
                }
                else
                {
                    auto* dst = monoIr.getWritePointer(0);
                    const auto* c0 = rawBuf.getReadPointer(0);
                    const auto* c1 = rawBuf.getReadPointer(1);
                    for (int i = 0; i < keepSamples; ++i)
                        dst[i] = 0.5f * (c0[i] + c1[i]);
                }

                // Apply smooth 5 ms cosine fade-out at the trimmed tail end
                if (keepSamples < totalSamples)
                {
                    const int fadeSamples = std::min(keepSamples / 4, static_cast<int>(std::round(irSr * 0.005)));
                    auto* dst = monoIr.getWritePointer(0);
                    for (int i = 0; i < fadeSamples; ++i)
                    {
                        const float t = static_cast<float>(i) / static_cast<float>(std::max(1, fadeSamples));
                        const float w = 0.5f * (1.0f + std::cos(juce::MathConstants<float>::pi * t));
                        dst[keepSamples - fadeSamples + i] *= w;
                    }
                }

                conv.loadImpulseResponse(std::move(monoIr),
                                         irSr,
                                         juce::dsp::Convolution::Stereo::no,
                                         juce::dsp::Convolution::Trim::yes,
                                         juce::dsp::Convolution::Normalise::yes);
                return;
            }
        }
    }

    conv.loadImpulseResponse(wavFile,
                             juce::dsp::Convolution::Stereo::no,
                             juce::dsp::Convolution::Trim::yes,
                             0,
                             juce::dsp::Convolution::Normalise::yes);
}

void CabSection::updateSameIrFlag() noexcept
{
    const bool same = currentIrFileA.existsAsFile()
                   && currentIrFileB.existsAsFile()
                   && (currentIrFileA == currentIrFileB);
    sameIrLoadedFlag.store(same, std::memory_order_release);
}

void CabSection::setFullIrLengthMode(bool fullLength)
{
    if (fullIrLengthFlag.exchange(fullLength, std::memory_order_relaxed) == fullLength)
        return;

    juce::File fA, fB;
    {
        const juce::ScopedLock sl(uiMetaLock);
        fA = currentIrFileA;
        fB = currentIrFileB;
    }
    if (fA.existsAsFile())
        loadTrimmedIrIntoConvolver(convolutionA, fA);
    if (fB.existsAsFile())
        loadTrimmedIrIntoConvolver(convolutionB, fB);
}

void CabSection::loadIrFile(const juce::File& wavFile)
{
    if (!wavFile.existsAsFile())
        return;

    loadTrimmedIrIntoConvolver(convolutionA, wavFile);
    irALoadedFlag.store(true, std::memory_order_release);

    {
        const juce::ScopedLock sl(uiMetaLock);
        currentIrFileA = wavFile;
        irAStatusText  = wavFile.getFileNameWithoutExtension();
        updateSameIrFlag();
    }
}

void CabSection::loadIrFileB(const juce::File& wavFile)
{
    if (!wavFile.existsAsFile())
        return;

    loadTrimmedIrIntoConvolver(convolutionB, wavFile);
    irBLoadedFlag.store(true, std::memory_order_release);

    {
        const juce::ScopedLock sl(uiMetaLock);
        currentIrFileB = wavFile;
        irBStatusText  = wavFile.getFileNameWithoutExtension();
        updateSameIrFlag();
    }
}

void CabSection::selectBuiltInCab()
{
    irALoadedFlag.store(false, std::memory_order_release);
    {
        const juce::ScopedLock sl(uiMetaLock);
        currentIrFileA = juce::File();
        irAStatusText  = "Built-In 2x12";
        updateSameIrFlag();
    }
}

void CabSection::clearIrB()
{
    irBLoadedFlag.store(false, std::memory_order_release);
    {
        const juce::ScopedLock sl(uiMetaLock);
        currentIrFileB = juce::File();
        irBStatusText  = "Empty";
        updateSameIrFlag();
    }
}

juce::String CabSection::getIrStatusText() const
{
    const juce::ScopedLock sl(uiMetaLock);
    const bool hasA = currentIrFileA.existsAsFile();
    const bool hasB = currentIrFileB.existsAsFile();
    if (!hasA && !hasB)
        return "2x12 Alnico Blue";
    if (hasA && hasB)
        return "A:" + irAStatusText.substring(0, 10) + " + B:" + irBStatusText.substring(0, 10);
    if (hasA)
        return "A: " + irAStatusText;
    return "B: " + irBStatusText;
}

juce::String CabSection::getIrAStatusText() const { const juce::ScopedLock sl(uiMetaLock); return irAStatusText; }
juce::String CabSection::getIrBStatusText() const { const juce::ScopedLock sl(uiMetaLock); return irBStatusText; }
juce::File   CabSection::getCurrentIrFile() const { const juce::ScopedLock sl(uiMetaLock); return currentIrFileA; }
juce::File   CabSection::getCurrentIrFileB() const { const juce::ScopedLock sl(uiMetaLock); return currentIrFileB; }

void CabSection::updatePostFiltersIfNeeded(const RigState& state) noexcept
{
    const float loHz = std::clamp(state.cabLowCutHz.load(std::memory_order_relaxed), 20.0f, 250.0f);
    const float hiHz = std::clamp(state.cabHighCutHz.load(std::memory_order_relaxed), 3000.0f, 18000.0f);

    if (std::abs(loHz - cachedLowCutHz) > 0.25f)
    {
        postLowCutL.setHighPass(fs, static_cast<double>(loHz), 0.7071);
        postLowCutR.setHighPass(fs, static_cast<double>(loHz), 0.7071);
        cachedLowCutHz = loHz;
    }
    if (std::abs(hiHz - cachedHighCutHz) > 5.0f)
    {
        postHighCutL.setLowPass(fs, static_cast<double>(hiHz), 0.7071);
        postHighCutR.setLowPass(fs, static_cast<double>(hiHz), 0.7071);
        cachedHighCutHz = hiHz;
    }
}

void CabSection::processBuiltInCab(float* samples, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
    {
        float x = alnicoHpf.processSample(samples[i]);
        x = alnicoThumpPeak.processSample(x);
        x = alnicoBoxDip.processSample(x);
        x = alnicoChimePeak.processSample(x);
        x = alnicoFizzNotch.processSample(x);
        x = alnicoLpf1.processSample(x);
        x = alnicoLpf2.processSample(x);
        samples[i] = x * 0.92f;
    }
}

void CabSection::processBuiltInCabB(float* samples, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
    {
        float x = cabBHpf.processSample(samples[i]);
        x = cabBThumpPeak.processSample(x);
        x = cabBBoxDip.processSample(x);
        x = cabBChimePeak.processSample(x);
        x = cabBFizzNotch.processSample(x);
        x = cabBLpf1.processSample(x);
        x = cabBLpf2.processSample(x);
        samples[i] = x * 0.92f;
    }
}

void CabSection::processMonoSlotA(float* monoSamples, int numSamples, RigState& state) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const int n = std::min(numSamples, maxBlock);
    const bool readyA = irALoadedFlag.load(std::memory_order_acquire) && (convolutionA.getCurrentIRSize() > 0);
    state.cabIrLoaded.store(readyA, std::memory_order_relaxed);

    const bool enabled = state.cabEnabled.load(std::memory_order_relaxed);
    cabBypass.setEngaged(enabled);
    if (cabBypass.isFullyBypassed())
    {
        cabARunningNow  = false;
        currentlyActive = cabBRunningNow;
        return;
    }
    cabARunningNow  = true;
    currentlyActive = true;

    const bool useA = state.cabUseCustomIr.load(std::memory_order_relaxed) && readyA;
    anyCustomIrMix.setEngaged(useA);

    if (!anyCustomIrMix.isFullyEngaged())
    {
        juce::FloatVectorOperations::copy(builtInBuf.data(), monoSamples, n);
        processBuiltInCab(builtInBuf.data(), n);
    }
    if (!anyCustomIrMix.isFullyBypassed() && useA)
    {
        juce::FloatVectorOperations::copy(bufA.data(), monoSamples, n);
        float* ptrA[1] = { bufA.data() };
        juce::dsp::AudioBlock<float> blkA(ptrA, 1, static_cast<size_t>(n));
        juce::dsp::ProcessContextReplacing<float> ctxA(blkA);
        convolutionA.process(ctxA);
    }

    updatePostFiltersIfNeeded(state);
    const float outDb = std::clamp(state.cabOutputDb.load(std::memory_order_relaxed), -12.0f, 12.0f);
    cabOutGain.setTargetValue(juce::Decibels::decibelsToGain(outDb));

    for (int i = 0; i < n; ++i)
    {
        const float customW = anyCustomIrMix.getNextWetGain();
        float cab = builtInBuf[static_cast<size_t>(i)];
        if (customW > 0.0001f && useA)
            cab = cab + customW * (bufA[static_cast<size_t>(i)] - cab);

        cab = postHighCutL.processSample(postLowCutL.processSample(cab)) * cabOutGain.getNextValue();
        const float bypW = cabBypass.getNextWetGain();
        const float dry  = monoSamples[i];
        monoSamples[i] = dry + bypW * (cab - dry);
    }
}

void CabSection::processMonoSlotB(float* monoSamples, int numSamples, RigState& state) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const int n = std::min(numSamples, maxBlock);
    const bool readyB = irBLoadedFlag.load(std::memory_order_acquire) && (convolutionB.getCurrentIRSize() > 0);
    state.cabIrBLoaded.store(readyB, std::memory_order_relaxed);

    const bool enabled = state.cabEnabled.load(std::memory_order_relaxed)
                      && state.cabBEnabled.load(std::memory_order_relaxed);
    cabBBypass.setEngaged(enabled);
    if (cabBBypass.isFullyBypassed())
    {
        cabBRunningNow  = false;
        currentlyActive = cabARunningNow;
        return;
    }
    cabBRunningNow  = true;
    currentlyActive = true;

    const bool useB = state.cabUseCustomIrB.load(std::memory_order_relaxed) && readyB;
    customIrBMix.setEngaged(useB);

    const float alignMs = std::clamp(state.cabIrBAlignMs.load(std::memory_order_relaxed), 0.0f, 5.0f);
    const bool  invertB = state.cabIrBPhaseInvert.load(std::memory_order_relaxed);
    alignSmooth.setTargetValue(alignMs * 0.001f * static_cast<float>(fs));
    phaseBSmooth.setTargetValue(invertB ? -1.0f : 1.0f);

    if (!customIrBMix.isFullyEngaged())
    {
        juce::FloatVectorOperations::copy(builtInBuf.data(), monoSamples, n);
        processBuiltInCabB(builtInBuf.data(), n);
    }
    if (!customIrBMix.isFullyBypassed() && useB)
    {
        juce::FloatVectorOperations::copy(bufB.data(), monoSamples, n);
        float* ptrB[1] = { bufB.data() };
        juce::dsp::AudioBlock<float> blkB(ptrB, 1, static_cast<size_t>(n));
        juce::dsp::ProcessContextReplacing<float> ctxB(blkB);
        convolutionB.process(ctxB);
    }

    updatePostFiltersIfNeeded(state);
    const float outDb = std::clamp(state.cabOutputDb.load(std::memory_order_relaxed), -12.0f, 12.0f);
    cabBOutGain.setTargetValue(juce::Decibels::decibelsToGain(outDb));
    const float maxAlignSmp = static_cast<float>(fs) * 0.0055f;

    for (int i = 0; i < n; ++i)
    {
        const float customW = customIrBMix.getNextWetGain();
        float cab = builtInBuf[static_cast<size_t>(i)];
        if (customW > 0.0001f && useB)
            cab = cab + customW * (bufB[static_cast<size_t>(i)] - cab);

        // Micro-align & Phase invert on Cab B
        irBAlignDelay.pushSample(0, cab);
        const float dSmp = std::clamp(alignSmooth.getNextValue(), 0.0f, maxAlignSmp);
        cab = ((dSmp <= 0.001f)
            ? irBAlignDelay.popSample(0, 0.0f, true)
            : irBAlignDelay.popSample(0, dSmp, true)) * phaseBSmooth.getNextValue();

        cab = postHighCutR.processSample(postLowCutR.processSample(cab)) * cabBOutGain.getNextValue();
        const float bypW = cabBBypass.getNextWetGain();
        const float dry  = monoSamples[i];
        monoSamples[i] = dry + bypW * (cab - dry);
    }
}

void CabSection::processStereo(const float* monoIn, float* outL, float* outR, int numSamples, RigState& state) noexcept
{
    if (monoIn == nullptr || outL == nullptr || outR == nullptr || numSamples <= 0)
        return;

    const int n = std::min(numSamples, maxBlock);

    const bool readyA = irALoadedFlag.load(std::memory_order_acquire) && (convolutionA.getCurrentIRSize() > 0);
    const bool readyB = irBLoadedFlag.load(std::memory_order_acquire) && (convolutionB.getCurrentIRSize() > 0);
    state.cabIrLoaded.store(readyA, std::memory_order_relaxed);
    state.cabIrBLoaded.store(readyB, std::memory_order_relaxed);

    const bool enabled = state.cabEnabled.load(std::memory_order_relaxed);
    cabBypass.setEngaged(enabled);
    if (cabBypass.isFullyBypassed())
    {
        currentlyActive = false;
        juce::FloatVectorOperations::copy(outL, monoIn, n);
        juce::FloatVectorOperations::copy(outR, monoIn, n);
        return;
    }
    currentlyActive = true;

    const bool useA = state.cabUseCustomIr.load(std::memory_order_relaxed) && readyA;
    const bool useB = state.cabUseCustomIrB.load(std::memory_order_relaxed) && readyB;
    const bool useAnyCustom = (useA || useB);
    anyCustomIrMix.setEngaged(useAnyCustom);

    const float blendTarget = std::clamp(state.cabIrBlend.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float alignMs     = std::clamp(state.cabIrBAlignMs.load(std::memory_order_relaxed), 0.0f, 5.0f);
    const bool  invertB     = state.cabIrBPhaseInvert.load(std::memory_order_relaxed);
    const bool  stereoSpr   = state.cabStereoSpread.load(std::memory_order_relaxed);

    blendSmooth.setTargetValue(blendTarget);
    alignSmooth.setTargetValue(alignMs * 0.001f * static_cast<float>(fs));
    phaseBSmooth.setTargetValue(invertB ? -1.0f : 1.0f);
    spreadSmooth.setTargetValue(stereoSpr ? 1.0f : 0.0f);

    // 1. Run Built-In 2x12 Alnico Blue ONLY when needed (both IRs empty or crossfading)
    if (!anyCustomIrMix.isFullyEngaged())
    {
        juce::FloatVectorOperations::copy(builtInBuf.data(), monoIn, n);
        processBuiltInCab(builtInBuf.data(), n);
    }

    // 2. Run Custom Convolution Slots (zero wasted CPU on empty, duplicate, or 0%/100% blended slots!)
    const bool sameIr = sameIrLoadedFlag.load(std::memory_order_acquire);
    const bool skipB_BecauseSame = useA && useB && sameIr
                                && (alignMs < 0.005f) && !alignSmooth.isSmoothing()
                                && !invertB && !phaseBSmooth.isSmoothing()
                                && !stereoSpr && !spreadSmooth.isSmoothing();
    const bool skipB_BecauseBlend = useA && useB && (blendTarget <= 0.0005f) && !blendSmooth.isSmoothing();
    const bool skipA_BecauseBlend = useA && useB && (blendTarget >= 0.9995f) && !blendSmooth.isSmoothing();

    const bool runConvA = useA && !skipA_BecauseBlend;
    const bool runConvB = useB && !skipB_BecauseSame && !skipB_BecauseBlend;

    if (!anyCustomIrMix.isFullyBypassed())
    {
        if (runConvA)
        {
            juce::FloatVectorOperations::copy(bufA.data(), monoIn, n);
            float* ptrA[1] = { bufA.data() };
            juce::dsp::AudioBlock<float> blkA(ptrA, 1, static_cast<size_t>(n));
            juce::dsp::ProcessContextReplacing<float> ctxA(blkA);
            convolutionA.process(ctxA);
        }

        if (runConvB)
        {
            juce::FloatVectorOperations::copy(bufB.data(), monoIn, n);
            float* ptrB[1] = { bufB.data() };
            juce::dsp::AudioBlock<float> blkB(ptrB, 1, static_cast<size_t>(n));
            juce::dsp::ProcessContextReplacing<float> ctxB(blkB);
            convolutionB.process(ctxB);

            // Micro-Align (0..5 ms Lagrange3rd) + Phase Invert (Ø) on IR B (skip delay math when align == 0!)
            const bool needAlign = (alignMs >= 0.005f) || alignSmooth.isSmoothing();
            if (needAlign)
            {
                const float maxAlignSmp = static_cast<float>(fs) * 0.0055f;
                for (int i = 0; i < n; ++i)
                {
                    irBAlignDelay.pushSample(0, bufB[static_cast<size_t>(i)]);
                    const float dSmp = std::clamp(alignSmooth.getNextValue(), 0.0f, maxAlignSmp);
                    const float aligned = (dSmp <= 0.001f)
                        ? irBAlignDelay.popSample(0, 0.0f, true)
                        : irBAlignDelay.popSample(0, dSmp, true);
                    bufB[static_cast<size_t>(i)] = aligned * phaseBSmooth.getNextValue();
                }
            }
            else
            {
                alignSmooth.skip(n);
                if (invertB || phaseBSmooth.isSmoothing())
                {
                    for (int i = 0; i < n; ++i)
                        bufB[static_cast<size_t>(i)] *= phaseBSmooth.getNextValue();
                }
                else
                {
                    phaseBSmooth.skip(n);
                }
            }
        }
        else
        {
            alignSmooth.skip(n);
            phaseBSmooth.skip(n);
        }
    }
    else
    {
        alignSmooth.skip(n);
        phaseBSmooth.skip(n);
    }

    // 3. Combine Built-In / Slot A / Slot B (Equal-Power Blend + Mono vs Stereo Spread)
    //    followed by Post-Cab Low-Cut / High-Cut + Output Trim + Clickless Bypass!
    updatePostFiltersIfNeeded(state);
    const float outDb = std::clamp(state.cabOutputDb.load(std::memory_order_relaxed), -12.0f, 12.0f);
    cabOutGain.setTargetValue(juce::Decibels::decibelsToGain(outDb));

    // Hoist cos/sin outside the per-sample loop when Blend is static!
    const bool blendMoving = blendSmooth.isSmoothing();
    const float staticBld  = blendSmooth.getCurrentValue();
    const float staticGA   = std::cos(staticBld * kHalfPi);
    const float staticGB   = std::sin(staticBld * kHalfPi);

    for (int i = 0; i < n; ++i)
    {
        const float customW = anyCustomIrMix.getNextWetGain();
        const float bld     = blendSmooth.getNextValue();
        const float spr     = spreadSmooth.getNextValue();

        float cabL = builtInBuf[static_cast<size_t>(i)];
        float cabR = cabL;

        if (customW > 0.0001f)
        {
            float custL = 0.0f;
            float custR = 0.0f;

            if (runConvA && runConvB)
            {
                const float a = bufA[static_cast<size_t>(i)];
                const float b = bufB[static_cast<size_t>(i)];

                const float gA = blendMoving ? std::cos(bld * kHalfPi) : staticGA;
                const float gB = blendMoving ? std::sin(bld * kHalfPi) : staticGB;
                const float monoMix = a * gA + b * gB;

                if (spr > 0.0001f)
                {
                    const float stA = a * (gA * 1.4142f);
                    const float stB = b * (gB * 1.4142f);
                    const float spreadL = stA * 0.88f + stB * 0.12f;
                    const float spreadR = stB * 0.88f + stA * 0.12f;
                    custL = monoMix + spr * (spreadL - monoMix);
                    custR = monoMix + spr * (spreadR - monoMix);
                }
                else
                {
                    custL = custR = monoMix;
                }
            }
            else if (runConvA)
            {
                custL = custR = bufA[static_cast<size_t>(i)];
            }
            else if (runConvB)
            {
                custL = custR = bufB[static_cast<size_t>(i)];
            }

            cabL = cabL + customW * (custL - cabL);
            cabR = cabR + customW * (custR - cabR);
        }

        const float gOut = cabOutGain.getNextValue();
        cabL = postHighCutL.processSample(postLowCutL.processSample(cabL)) * gOut;
        cabR = postHighCutR.processSample(postLowCutR.processSample(cabR)) * gOut;

        const float bypW = cabBypass.getNextWetGain();
        const float dry  = monoIn[i];
        outL[i] = dry + bypW * (cabL - dry);
        outR[i] = dry + bypW * (cabR - dry);
    }
}

} // namespace worship
