#include "DSP/CabSection.h"
#include <algorithm>
#include <cmath>

namespace worship
{


CabSection::CabSection()
    : convolutionA(juce::dsp::Convolution::NonUniform { 256 }),
      convolutionB(juce::dsp::Convolution::NonUniform { 256 })
{
}

void CabSection::prepare(double sampleRate, int maxBlockSize)
{
    fs       = std::max(8000.0, sampleRate);
    maxBlock = std::clamp(maxBlockSize, 64, 1024);
    irBuf.assign(static_cast<size_t>(maxBlock), 0.0f);
    builtInBuf.assign(static_cast<size_t>(maxBlock), 0.0f);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate       = fs;
    spec.maximumBlockSize = static_cast<juce::uint32>(std::clamp(maxBlockSize, 64, 1024));
    spec.numChannels      = 1;
    convolutionA.prepare(spec);
    convolutionB.prepare(spec);

    configureBuiltInAlnicoCab();

    cabBypass.prepare(fs, 0.008);
    cabBBypass.prepare(fs, 0.008);
    customIrAMix.prepare(fs, 0.012);
    customIrAMix.reset(irALoadedFlag.load() && convolutionA.getCurrentIRSize() > 1);
    customIrBMix.prepare(fs, 0.012);
    customIrBMix.reset(irBLoadedFlag.load() && convolutionB.getCurrentIRSize() > 1);
    cabOutGain.reset(fs, 0.015);
    cabBOutGain.reset(fs, 0.015);

    cabOutGain.setCurrentAndTargetValue(1.0f);
    cabBOutGain.setCurrentAndTargetValue(1.0f);

    for (int i = 0; i < 2; ++i)
    {
        referenceHp[i].setHighPass(fs, 45);
        referenceLp[i].setLowPass(fs, 12000);
        referenceMix[i].prepare(fs, 0.02);
        referenceMix[i].reset(false);
    }
    cachedLowCutHz.fill(-1);
    cachedHighCutHz.fill(-1);

    reset();
}

void CabSection::reset() noexcept
{
    convolutionA.reset();
    convolutionB.reset();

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

    for (auto& filter : referenceHp) filter.reset();
    for (auto& filter : referenceLp) filter.reset();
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

static uint32_t irIdentity(const juce::File& file)
{
    return uint32_t((file.getFileName() + "|" + juce::String(file.getSize()) + "|"
                   + juce::String(file.getLastModificationTime().toMilliseconds())).hashCode()) | 1u;
}

IrAlignment CabSection::analysePair(const juce::File& a, const juce::File& b, double rate, bool full)
{
    if (!a.existsAsFile() || !b.existsAsFile() || !(rate >= 8000 && rate <= 384000)) return {};
    // Use a private convolution engine so trim, downmix and resampling match playback.
    CabSection offline;
    offline.fullIrLengthFlag.store(full);
    const auto render = [&](const juce::File& file, juce::dsp::Convolution& conv)
    {
        offline.loadTrimmedIrIntoConvolver(conv, file);
        conv.prepare({rate, 256, 1});
        if (conv.getCurrentIRSize() <= 1) return std::vector<float>{};
        std::vector<float> output(size_t(std::ceil(rate * .045)), 0.f);
        output[0] = 1.f;
        for (size_t i = 0; i < output.size(); i += 256)
        {
            float* channels[] = {output.data()+i};
            juce::dsp::AudioBlock<float> block(channels, 1, std::min<size_t>(256, output.size()-i));
            juce::dsp::ProcessContextReplacing<float> ctx(block);
            conv.process(ctx);
        }
        return output;
    };
    const auto left = render(a, offline.convolutionA);
    const auto right = render(b, offline.convolutionB);
    return IrAlignment::estimate(left, right, rate);
}

void CabSection::loadIrFile(const juce::File& wavFile)
{
    if (!wavFile.existsAsFile())
        return;

    loadTrimmedIrIntoConvolver(convolutionA, wavFile);
    irIdA.store(irIdentity(wavFile));
    irALoadedFlag.store(true, std::memory_order_release);

    {
        const juce::ScopedLock sl(uiMetaLock);
        currentIrFileA = wavFile;
        irAStatusText  = wavFile.getFileNameWithoutExtension();
    }
}

void CabSection::loadIrFileB(const juce::File& wavFile)
{
    if (!wavFile.existsAsFile())
        return;

    loadTrimmedIrIntoConvolver(convolutionB, wavFile);
    irIdB.store(irIdentity(wavFile));
    irBLoadedFlag.store(true, std::memory_order_release);

    {
        const juce::ScopedLock sl(uiMetaLock);
        currentIrFileB = wavFile;
        irBStatusText  = wavFile.getFileNameWithoutExtension();
    }
}

void CabSection::selectBuiltInCab()
{
    irIdA.store(0);
    irALoadedFlag.store(false, std::memory_order_release);
    {
        const juce::ScopedLock sl(uiMetaLock);
        currentIrFileA = juce::File();
        irAStatusText  = "Built-In 2x12";
    }
}

void CabSection::clearIrB()
{
    irIdB.store(0);
    irBLoadedFlag.store(false, std::memory_order_release);
    {
        const juce::ScopedLock sl(uiMetaLock);
        currentIrFileB = juce::File();
        irBStatusText  = "Built-In 2x12 B";
    }
}

juce::String CabSection::getIrAStatusText() const { const juce::ScopedLock sl(uiMetaLock); return irAStatusText; }
juce::String CabSection::getIrBStatusText() const { const juce::ScopedLock sl(uiMetaLock); return irBStatusText; }
juce::File   CabSection::getCurrentIrFile() const { const juce::ScopedLock sl(uiMetaLock); return currentIrFileA; }
juce::File   CabSection::getCurrentIrFileB() const { const juce::ScopedLock sl(uiMetaLock); return currentIrFileB; }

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

void CabSection::skipSlot(bool b) noexcept
{
    // Do not replay old convolution tails on return from a full-rig capture.
    auto& bypass = b ? cabBBypass : cabBypass;
    if (bypass.isFullyBypassed()) return;
    bypass.reset(false);
    (b ? convolutionB : convolutionA).reset();
    referenceHp[b].reset();
    referenceLp[b].reset();
    (b ? postLowCutR : postLowCutL).reset();
    (b ? postHighCutR : postHighCutL).reset();
    if (b)
    {
        cabBHpf.reset(); cabBThumpPeak.reset(); cabBBoxDip.reset();
        cabBChimePeak.reset(); cabBFizzNotch.reset(); cabBLpf1.reset(); cabBLpf2.reset();
    }
    else
    {
        alnicoHpf.reset(); alnicoThumpPeak.reset(); alnicoBoxDip.reset();
        alnicoChimePeak.reset(); alnicoFizzNotch.reset(); alnicoLpf1.reset(); alnicoLpf2.reset();
    }
}

void CabSection::processSlot(bool b, float* samples, int numSamples, RigState& state) noexcept
{
    if (!samples || numSamples <= 0) return;
    constexpr auto relaxed = std::memory_order_relaxed;
    auto& bypass = b ? cabBBypass : cabBypass;
    bypass.setEngaged((b ? state.cabBEnabled : state.cabEnabled).load(relaxed));
    if (bypass.isFullyBypassed()) return;
    currentlyActive = true;

    auto& conv = b ? convolutionB : convolutionA;
    auto& custom = b ? customIrBMix : customIrAMix;
    auto& gain = b ? cabBOutGain : cabOutGain;
    referenceMix[b].setEngaged(state.namReferenceActive.load());
    auto& hp = b ? postLowCutR : postLowCutL;
    auto& lp = b ? postHighCutR : postHighCutL;
    const float lo = std::clamp((b ? state.cabBLowCutHz : state.cabLowCutHz).load(relaxed), 20.0f, 250.0f);
    const float hi = std::clamp((b ? state.cabBHighCutHz : state.cabHighCutHz).load(relaxed), 3000.0f, 18000.0f);
    if (lo != cachedLowCutHz[b]) { hp.setHighPass(fs, lo); cachedLowCutHz[b] = lo; }
    if (hi != cachedHighCutHz[b]) { lp.setLowPass(fs, hi); cachedHighCutHz[b] = hi; }
    const float db = (b ? state.cabBOutputDb : state.cabOutputDb).load(relaxed);
    gain.setTargetValue(juce::Decibels::decibelsToGain(std::clamp(db, -12.0f, 12.0f)));

    const bool requested = (b ? state.cabUseCustomIrB : state.cabUseCustomIr).load(relaxed)
                        && (b ? irBLoadedFlag : irALoadedFlag).load(std::memory_order_acquire);
    while (numSamples > 0)
    {
        const int n = std::min(numSamples, maxBlock);
        // JUCE swaps pending IRs on process(). A newly prepared unit impulse
        // must not be amplified by the cab makeup gain while the IR loads.
        const bool ready = conv.getCurrentIRSize() > 1;
        custom.setEngaged(requested && ready);
        (b ? state.cabIrBLoaded : state.cabIrLoaded).store(requested && ready, relaxed);
        const bool renderIr = requested || !custom.isFullyBypassed();
        if (renderIr)
        {
            juce::FloatVectorOperations::copy(irBuf.data(), samples, n);
            float* channels[] = { irBuf.data() };
            juce::dsp::AudioBlock<float> block(channels, 1, size_t(n));
            juce::dsp::ProcessContextReplacing<float> ctx(block);
            conv.process(ctx);
        }
        const bool renderBuiltIn = !custom.isFullyEngaged();
        if (renderBuiltIn)
        {
            juce::FloatVectorOperations::copy(builtInBuf.data(), samples, n);
            if (b) processBuiltInCabB(builtInBuf.data(), n);
            else   processBuiltInCab(builtInBuf.data(), n);
        }
        for (int i = 0; i < n; ++i)
        {
            const float w = custom.getNextWetGain();
            const float wet = (renderBuiltIn ? builtInBuf[i] * (1-w) : 0.0f)
                            + (renderIr ? irBuf[i] * w : 0.0f);
            const float normal = lp.processSample(hp.processSample(wet));
            const float ref = referenceLp[b].processSample(referenceHp[b].processSample(wet));
            const float result = (normal + referenceMix[b].getNextWetGain() * (ref - normal)) * gain.getNextValue();
            samples[i] += bypass.getNextWetGain() * (result - samples[i]);
        }
        samples += n;
        numSamples -= n;
    }
}

} // namespace worship
