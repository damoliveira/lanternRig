#include "DSP/AmpSection.h"
#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include "Audio/CabRouting.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

namespace worship
{

namespace
{
// Polyphase Blackman-windowed sinc. Coefficients are built by the loader.
// A bank for each direction limits bandwidth to the lower Nyquist frequency.
struct NamRateFilter
{
    static constexpr int radius = 32, phases = 512;
    using Kernel = std::array<double, 2 * radius>;
    std::vector<Kernel> bank;

    void prepare(double ratio)
    {
        const double cutoff = 0.94 * std::min(1.0, ratio);
        constexpr double pi = juce::MathConstants<double>::pi;
        bank.resize(phases + 1);
        for (int p = 0; p <= phases; ++p)
        {
            auto& row = bank[p];
            double sum = 0;
            for (int i = 0; i < 2 * radius; ++i)
            {
                const double x = i - (radius - 1) - double(p) / phases;
                const double w = pi * x / radius;
                const double sinc = x == 0 ? cutoff : std::sin(pi * cutoff * x) / (pi * x);
                row[i] = sinc * (0.42 + 0.5 * std::cos(w) + 0.08 * std::cos(2 * w));
                sum += row[i];
            }
            for (double& tap : row) tap /= sum;
        }
    }

    double read(const double* samples, double pos) const noexcept
    {
        const int idx = int(pos);
        const auto& kernel = bank[size_t((pos - idx) * phases + 0.5)];
        const auto* start = samples + idx - (radius - 1);
        double sum = 0;
        for (int i = 0; i < 2 * radius; ++i) sum += start[i] * kernel[i];
        return sum;
    }
};

float validLevel(double dbu) noexcept
{
    return dbu >= -60 && dbu <= 60 ? float(dbu) : RigState::noCalibration;
}
}

struct AmpSection::NamSlot
{
    CaptureInfo capture;
    NamRateFilter toModel, toHost;
    bool includesCab = false;
    uint64_t generation = 0;
    std::unique_ptr<nam::DSP> dsp;
    double modelSampleRate   { 48000.0 };
    double hostSampleRate    { 48000.0 };
    float  normalizeGain     { 1.0f };
    bool   needsResampling   { false };

    // Pre-allocated double-precision scratch buffers for canonical nam::DSP::process(double**, double**, int)
    std::vector<double> inFifo;
    std::vector<double> modelInBuf;
    std::vector<double> modelOutBuf;
    std::vector<double> outFifo;
    int    inFifoCount  { 0 };
    double inReadPos    { 1.0 };
    int    outFifoCount { 0 };
    double outReadPos   { 1.0 };

    void processMono(float* samples, int numSamples) noexcept;
};

namespace
{
// Asymmetric 12AX7 / EL84 triode saturation with DC-cancelled dynamic cathode bias shift
inline float dynamicTriodeStage(float x, float drive, float dynamicBias) noexcept
{
    const float d = std::max(0.25f, drive);
    const float b = std::clamp(dynamicBias, -0.35f, 0.35f);
    const float shifted = d * (x + b);
    // Soft grid-current compression on positive half-cycle, warmer rounding on negative half-cycle
    const float shaped = (shifted >= 0.0f)
        ? fastTanh(shifted * 1.08f) * (1.0f / 1.08f)
        : fastTanh(shifted * 0.90f) * (1.0f / 0.90f);
    const float dcOffset = (b >= 0.0f)
        ? fastTanh(d * b * 1.08f) * (1.0f / 1.08f)
        : fastTanh(d * b * 0.90f) * (1.0f / 0.90f);
    return shaped - dcOffset;
}

// Asymmetric cold-clipper stage (signature Marshall Plexi / JCM800 V2 harmonic crunch)
inline float coldClipperStage(float x, float drive, float dynamicBias) noexcept
{
    const float d = std::max(0.25f, drive);
    const float b = std::clamp(dynamicBias, -0.35f, 0.35f);
    const float s = d * (x + b);
    const float y = (s >= 0.0f)
        ? fastTanh(s * 1.25f) * 0.92f
        : (s / std::sqrt(1.0f + 0.55f * s * s));
    const float dc = (b >= 0.0f)
        ? fastTanh(d * b * 1.25f) * 0.92f
        : ((d * b) / std::sqrt(1.0f + 0.55f * d * b * d * b));
    return y - dc;
}
} // namespace

// =============================================================================
// AmpSection::NamSlot (Canonical double-precision NAM execution, ZERO allocs)
// =============================================================================
void AmpSection::NamSlot::processMono(float* samples, int numSamples) noexcept
{
    if (dsp == nullptr || numSamples <= 0)
        return;

    if (!needsResampling)
    {
        double* inPtr  = modelInBuf.data();
        double* outPtr = modelOutBuf.data();
        const int cap  = static_cast<int>(modelInBuf.size());

        int offset = 0;
        while (offset < numSamples)
        {
            const int n = std::min(numSamples - offset, cap);
            for (int i = 0; i < n; ++i)
                inPtr[i] = static_cast<double>(samples[offset + i]);

            double* inArr[1]  = { inPtr };
            double* outArr[1] = { outPtr };
            dsp->process(inArr, outArr, n);

            for (int i = 0; i < n; ++i)
                samples[offset + i] = static_cast<float>(outPtr[i]);

            offset += n;
        }
        return;
    }

    // Resampled path in double precision (hostSampleRate -> modelSampleRate -> NAM -> hostSampleRate)
    const int inCap  = static_cast<int>(inFifo.size());
    const int modCap = static_cast<int>(modelInBuf.size());
    const int outCap = static_cast<int>(outFifo.size());

    const double stepIn  = hostSampleRate / modelSampleRate;
    const double stepOut = modelSampleRate / hostSampleRate;

    const int toAppend = std::min(numSamples, inCap - inFifoCount);
    for (int i = 0; i < toAppend; ++i)
        inFifo[static_cast<size_t>(inFifoCount + i)] = static_cast<double>(samples[i]);
    inFifoCount += toAppend;

    int modelFrames = 0;
    while (modelFrames < modCap && int(inReadPos) + NamRateFilter::radius < inFifoCount)
    {
        modelInBuf[size_t(modelFrames++)] = toModel.read(inFifo.data(), inReadPos);
        inReadPos += stepIn;
    }

    const int inConsume = std::max(0, int(inReadPos) - (NamRateFilter::radius - 1));
    if (inConsume > 0 && inConsume < inFifoCount)
    {
        const int remaining = inFifoCount - inConsume;
        std::memmove(inFifo.data(), inFifo.data() + inConsume, static_cast<size_t>(remaining) * sizeof(double));
        inFifoCount = remaining;
        inReadPos -= static_cast<double>(inConsume);
    }

    if (modelFrames > 0)
    {
        double* inArr[1]  = { modelInBuf.data() };
        double* outArr[1] = { modelOutBuf.data() };
        dsp->process(inArr, outArr, modelFrames);

        const int canWrite = std::min(modelFrames, outCap - outFifoCount);
        if (canWrite > 0)
        {
            std::memcpy(outFifo.data() + outFifoCount, modelOutBuf.data(), static_cast<size_t>(canWrite) * sizeof(double));
            outFifoCount += canWrite;
        }
    }

    int produced = 0;
    while (produced < numSamples && int(outReadPos) + NamRateFilter::radius < outFifoCount)
    {
        samples[produced++] = float(toHost.read(outFifo.data(), outReadPos));
        outReadPos += stepOut;
    }

    const float padSample = (produced > 0) ? samples[produced - 1] : 0.0f;
    while (produced < numSamples)
        samples[produced++] = padSample;

    const int outConsume = std::max(0, int(outReadPos) - (NamRateFilter::radius - 1));
    if (outConsume > 0 && outConsume < outFifoCount)
    {
        const int remaining = outFifoCount - outConsume;
        std::memmove(outFifo.data(), outFifo.data() + outConsume, static_cast<size_t>(remaining) * sizeof(double));
        outFifoCount = remaining;
        outReadPos -= static_cast<double>(outConsume);
    }
}

// =============================================================================
// AmpSection
// =============================================================================
AmpSection::AmpSection(AmpSlotId slot)
    : slotId(slot)
{
    lastAmpMode = (slotId == AmpSlotId::AmpB)
        ? static_cast<int>(AmpMode::Fender)
        : static_cast<int>(AmpMode::AC30);
}

AmpSection::~AmpSection()
{
    loadGeneration.fetch_add(1, std::memory_order_acq_rel);
    loaderPool.removeAllJobs(true, 4000);

    delete activeNamSlot;
    activeNamSlot = nullptr;

    delete pendingNamSlot.exchange(nullptr, std::memory_order_acq_rel);
    collectRetiredModels();
}

void AmpSection::prepare(double sampleRate, int maxBlockSize)
{
    const bool sampleRateChanged = std::abs(sampleRate - fs) > 1.0;
    fs       = std::max(8000.0, sampleRate);
    maxBlock = std::max(64, maxBlockSize);

    dryScratch.assign(static_cast<size_t>(maxBlock), 0.0f);

    oversampler4x.initProcessing(static_cast<size_t>(maxBlock));
    oversampler4x.reset();
    oversampler2x.initProcessing(static_cast<size_t>(maxBlock));
    oversampler2x.reset();

    ampBypass.prepare(fs, 0.008);
    namEqBypass.prepare(fs, 0.008);
    modeSwitchFade.reset(fs, 0.010);
    modeSwitchFade.setCurrentAndTargetValue(1.0f);
    switchTailDecayCoeff = static_cast<float>(std::exp(-1.0 / (0.004 * fs)));

    namInGain.reset(fs, 0.015);
    namOutGain.reset(fs, 0.015);
    namInGain.setCurrentAndTargetValue(1.0f);
    namOutGain.setCurrentAndTargetValue(1.0f);

    ampGainSmooth.reset(fs, 0.015);
    ampMasterSmooth.reset(fs, 0.015);

    postDcBlocker.setHighPass(fs, 18.0, 0.7071);

    activeOsFactor = -1;
    reconfigureOversampledRates(4);
    lastNamBass = lastNamMid = lastNamTreble = -1.0f;

    reset();

    // If hardware sample rate changed while a .nam file was loaded, reload cleanly for the new SR
    if (sampleRateChanged)
    {
        juce::File fileToReload;
        {
            const juce::ScopedLock sl(uiMetaLock);
            fileToReload = currentNamFile;
        }
        if (fileToReload.existsAsFile())
            loadNamFileAsync(fileToReload);
    }
}

void AmpSection::reconfigureOversampledRates(int factor) noexcept
{
    const int clamped = (factor == 2) ? 2 : 4;
    if (clamped == activeOsFactor)
        return;

    activeOsFactor = clamped;
    osFs = fs * static_cast<double>(activeOsFactor);

    // Dynamic cathode bias envelope (3.5 ms attack, 55 ms release) & power sag (5 ms / 90 ms) at active OS rate
    cathodeAttackCoeff = static_cast<float>(std::exp(-1.0 / (0.0035 * osFs)));
    cathodeRelCoeff    = static_cast<float>(std::exp(-1.0 / (0.055  * osFs)));
    sagAttackCoeff     = static_cast<float>(std::exp(-1.0 / (0.005  * osFs)));
    sagReleaseCoeff    = static_cast<float>(std::exp(-1.0 / (0.090  * osFs)));

    cachedFilterMode = -1;
}

void AmpSection::reset() noexcept
{
    oversampler4x.reset();
    oversampler2x.reset();
    preInputHpf.reset();
    preInputShaperEq.reset();
    interstageHpf1.reset();
    interstageHpf2.reset();
    toneBass.reset();
    toneMid.reset();
    toneTreble.reset();
    powerPresence.reset();
    voxCutFilter.reset();
    postDcBlocker.reset();
    namLowShelf.reset();
    namMidPeak.reset();
    namHighShelf.reset();
    cathodeEnv = 0.0f;
    sagEnv     = 0.0f;
}

void AmpSection::loadNamFileAsync(const juce::File& file)
{
    if (!file.existsAsFile())
        return;

    const uint64_t gen = loadGeneration.fetch_add(1, std::memory_order_acq_rel) + 1;
    const double targetHostSr = fs;
    const int targetMaxBlock  = maxBlock;

    {
        const juce::ScopedLock sl(uiMetaLock);
        info = {};
        currentNamFile = file;
        namStatusText = "Loading: " + file.getFileName() + "...";
    }

    loaderPool.addJob([this, file, gen, targetHostSr, targetMaxBlock]
    {
        try
        {
            const std::filesystem::path fsPath(file.getFullPathName().toWideCharPointer());
            nam::dspData config;
            auto dsp = nam::get_dsp(fsPath, config);
            if (dsp == nullptr)
                throw std::runtime_error("NAM returned null DSP object");

            if (loadGeneration.load(std::memory_order_acquire) != gen)
                return;

            double expectedSr = dsp->GetExpectedSampleRate();
            if (expectedSr <= 1000.0)
                expectedSr = 48000.0;

            if (dsp->NumInputChannels() != 1 || dsp->NumOutputChannels() != 1)
                throw std::runtime_error("Expected a mono capture");
            if (!std::isfinite(expectedSr) || expectedSr < 8000 || expectedSr > 384000)
                throw std::runtime_error("Unsupported capture sample rate");
            const bool arbitrarySr = dsp->SupportsArbitrarySampleRate();
            const bool needResamp  = !arbitrarySr && (std::abs(expectedSr - targetHostSr) > 1.0);
            const double runSr     = needResamp ? expectedSr : targetHostSr;

            const int maxModelFrames = needResamp
                ? static_cast<int>(std::ceil(static_cast<double>(targetMaxBlock) * (expectedSr / targetHostSr))) + 128
                : targetMaxBlock;

            // Pre-warm neural network completely off the real-time audio thread!
            dsp->SetPrewarmOnReset(true);
            dsp->Reset(runSr, maxModelFrames);

            auto slot = std::make_unique<NamSlot>();
            const auto gear = config.metadata.find("gear_type");
            const auto gearType = gear != config.metadata.end() && gear->is_string()
                ? juce::String(gear->get<std::string>()) : juce::String();
            slot->includesCab = captureIncludesCab(gearType, file.getFileNameWithoutExtension());
            auto& metadata = slot->capture;
            metadata.type = slot->includesCab ? "FULL RIG" : gearType == "pedal" ? "PEDAL"
                          : gearType == "amp" ? "AMP ONLY" : "OTHER";
            metadata.rate = expectedSr;
            metadata.resampled = needResamp;
            if (dsp->HasInputLevel()) metadata.input = validLevel(dsp->GetInputLevel());
            if (dsp->HasOutputLevel()) metadata.output = validLevel(dsp->GetOutputLevel());
            metadata.normalized = dsp->HasLoudness() && std::isfinite(dsp->GetLoudness());
            slot->generation = gen;
            const bool fullRig = slot->includesCab;
            slot->modelSampleRate = expectedSr;
            slot->hostSampleRate  = targetHostSr;
            slot->needsResampling = needResamp;

            // Respect NAM loudness metadata targeting balanced -18 dB reference
            if (metadata.normalized)
            {
                const double normDb = std::clamp(-18.0 - dsp->GetLoudness(), -18.0, 18.0);
                slot->normalizeGain = static_cast<float>(juce::Decibels::decibelsToGain(normDb));
            }
            else
            {
                slot->normalizeGain = 1.0f;
            }

            slot->modelInBuf.assign(static_cast<size_t>(std::max(maxModelFrames, targetMaxBlock) + 64), 0.0);
            slot->modelOutBuf.assign(static_cast<size_t>(std::max(maxModelFrames, targetMaxBlock) + 64), 0.0);

            if (needResamp)
            {
                slot->toModel.prepare(expectedSr / targetHostSr);
                slot->toHost.prepare(targetHostSr / expectedSr);
                constexpr int pad = 2 * NamRateFilter::radius;
                slot->inFifo.assign(size_t(targetMaxBlock + pad + 8), 0.0);
                slot->outFifo.assign(size_t(maxModelFrames + pad + 128), 0.0);
                slot->inFifoCount = pad;
                slot->outFifoCount = pad;
                slot->inReadPos = slot->outReadPos = NamRateFilter::radius - 1;
            }

            slot->dsp = std::move(dsp);

            if (loadGeneration.load(std::memory_order_acquire) != gen)
                return;

            clearNamFlag.store(false, std::memory_order_release);
            const auto loadedInfo = slot->capture;
            NamSlot* oldPending = pendingNamSlot.exchange(slot.release(), std::memory_order_acq_rel);
            delete oldPending; // Safe: background loader thread

            const juce::String status = (fullRig ? juce::String("FULL RIG | ") : juce::String()) + file.getFileNameWithoutExtension();
            {
                const juce::ScopedLock sl(uiMetaLock);
                if (loadGeneration.load() != gen) return;
                info = loadedInfo;
                namStatusText = status;
            }
        }
        catch (const std::exception& e)
        {
            if (loadGeneration.load(std::memory_order_acquire) == gen)
            {
                const juce::ScopedLock sl(uiMetaLock);
                if (loadGeneration.load() != gen) return;
                namStatusText = "NAM Error: " + juce::String(e.what());
            }
        }
    });
}

void AmpSection::clearNamModel()
{
    loadGeneration.fetch_add(1, std::memory_order_acq_rel);
    clearNamFlag.store(true, std::memory_order_release);
    {
        const juce::ScopedLock sl(uiMetaLock);
        info = {};
        currentNamFile = juce::File();
        namStatusText  = "No .nam loaded (Models/)";
    }
}

void AmpSection::retireSlotFromAudioThread(NamSlot* slot) noexcept
{
    (void) namReaper.retireFromAudioThread(slot);
}

int AmpSection::collectRetiredModels()
{
    return namReaper.collectAll();
}

juce::String AmpSection::getNamStatusText() const
{
    const juce::ScopedLock sl(uiMetaLock);
    return namStatusText;
}

AmpSection::CaptureInfo AmpSection::captureInfo() const
{
    const juce::ScopedLock sl(uiMetaLock);
    return info;
}

juce::File AmpSection::getCurrentNamFile() const
{
    const juce::ScopedLock sl(uiMetaLock);
    return currentNamFile;
}

bool AmpSection::consumePendingModel() noexcept
{
    bool swapped = false;
    if (clearNamFlag.exchange(false, std::memory_order_acq_rel))
    {
        retireSlotFromAudioThread(activeNamSlot);
        activeNamSlot = nullptr;
        swapped = true;
    }
    if (auto* incoming = pendingNamSlot.exchange(nullptr, std::memory_order_acq_rel))
    {
        if (incoming->generation != loadGeneration.load(std::memory_order_acquire))
            retireSlotFromAudioThread(incoming);
        else
        {
            retireSlotFromAudioThread(activeNamSlot);
            activeNamSlot = incoming;
            swapped = true;
        }
    }
    if (swapped)
    {
        namLowShelf.reset();
        namMidPeak.reset();
        namHighShelf.reset();
    }
    return swapped;
}

void AmpSection::processOd(float* samples, int count, RigState& state, int index, bool on) noexcept
{
    const bool swapped = consumePendingModel();
    // A missing or failed import passes dry, never the previous pedal or an amp fallback.
    const bool ready = activeNamSlot && activeNamSlot->generation == loadGeneration.load(std::memory_order_acquire);
    if (swapped || !ready) ampBypass.reset(false);
    ampBypass.setEngaged(on && ready);
    namRunningNow = !ampBypass.isFullyBypassed();
    if (!namRunningNow) return;
    const bool fade = !ampBypass.isFullyEngaged();
    if (fade) juce::FloatVectorOperations::copy(dryScratch.data(), samples, count);
    processNamPath(samples, count, state, &state.odNam[index]);
    if (fade)
        for (int i = 0; i < count; ++i)
            samples[i] = dryScratch[i] + ampBypass.getNextWetGain() * (samples[i] - dryScratch[i]);
}

void AmpSection::markSleeping(RigState& state) noexcept
{
    namRunningNow    = false;
    dspAmpRunningNow = false;
    consumePendingModel();
    const bool hasModel = (activeNamSlot != nullptr && activeNamSlot->dsp != nullptr);
    if (slotId == AmpSlotId::AmpA)
    {
        state.namModelLoaded.store(hasModel, std::memory_order_relaxed);
        state.namExpectedRate.store(hasModel ? activeNamSlot->modelSampleRate : 0.0, std::memory_order_relaxed);
        state.namRateMismatch.store(hasModel && activeNamSlot->needsResampling, std::memory_order_relaxed);
    }
    else
    {
        state.namBModelLoaded.store(hasModel, std::memory_order_relaxed);
        state.namBExpectedRate.store(hasModel ? activeNamSlot->modelSampleRate : 0.0, std::memory_order_relaxed);
        state.namBRateMismatch.store(hasModel && activeNamSlot->needsResampling, std::memory_order_relaxed);
    }
}

void AmpSection::updateNamEqIfNeeded(const RigState& state, const OdNamControls* od) noexcept
{
    const bool isB = (slotId == AmpSlotId::AmpB);
    const float b = std::clamp((od ? od->bass : (isB ? state.namBBass : state.namBass)).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float m = std::clamp((od ? od->mid : (isB ? state.namBMid : state.namMid)).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float t = std::clamp((od ? od->treble : (isB ? state.namBTreble : state.namTreble)).load(std::memory_order_relaxed), 0.0f, 1.0f);

    if (std::abs(b - lastNamBass) > 1.0e-4f)
    {
        namLowShelf.setLowShelf(fs, 120.0, static_cast<double>((b - 0.5f) * 24.0f), 0.7071);
        lastNamBass = b;
    }
    if (std::abs(m - lastNamMid) > 1.0e-4f)
    {
        namMidPeak.setPeak(fs, 750.0, 0.85, static_cast<double>((m - 0.5f) * 24.0f));
        lastNamMid = m;
    }
    if (std::abs(t - lastNamTreble) > 1.0e-4f)
    {
        namHighShelf.setHighShelf(fs, 3200.0, static_cast<double>((t - 0.5f) * 24.0f), 0.7071);
        lastNamTreble = t;
    }
}

void AmpSection::updateAmpFiltersIfNeeded(AmpMode mode, const RigState& state) noexcept
{
    const bool isB      = (slotId == AmpSlotId::AmpB);
    const int modeInt   = static_cast<int>(mode);
    const float gain    = std::clamp((isB ? state.ampBGain          : state.ampGain).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float bass    = std::clamp((isB ? state.ampBBass          : state.ampBass).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float mid     = std::clamp((isB ? state.ampBMid           : state.ampMid).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float treble  = std::clamp((isB ? state.ampBTreble        : state.ampTreble).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float cutPres = std::clamp((isB ? state.ampBCutOrPresence : state.ampCutOrPresence).load(std::memory_order_relaxed), 0.0f, 1.0f);
    const bool  bright  = (isB ? state.ampBBright         : state.ampBright).load(std::memory_order_relaxed);
    const bool  fRock   = (isB ? state.ampBFusionRock     : state.ampFusionRock).load(std::memory_order_relaxed);
    const bool  fPab    = (isB ? state.ampBFusionMidBoost : state.ampFusionMidBoost).load(std::memory_order_relaxed);

    const bool changed = (modeInt != cachedFilterMode)
        || std::abs(gain - cachedGain) > 1.0e-4f
        || std::abs(bass - cachedBass) > 1.0e-4f
        || std::abs(mid - cachedMid) > 1.0e-4f
        || std::abs(treble - cachedTreble) > 1.0e-4f
        || std::abs(cutPres - cachedCutPres) > 1.0e-4f
        || (bright != cachedBright)
        || (fRock != cachedFusionRock)
        || (fPab != cachedFusionMidBoost);

    if (!changed)
        return;

    cachedFilterMode     = modeInt;
    cachedGain           = gain;
    cachedBass           = bass;
    cachedMid            = mid;
    cachedTreble         = treble;
    cachedCutPres        = cutPres;
    cachedBright         = bright;
    cachedFusionRock     = fRock;
    cachedFusionMidBoost = fPab;

    if (mode == AmpMode::AC30)
    {
        // Vox AC30 Top Boost: airy chime, tight inter-stage coupling caps, interactive Bass/Treble + Cut
        preInputHpf.setHighPass(osFs, 75.0, 0.7071);
        preInputShaperEq.setHighShelf(osFs, 2900.0, 2.8, 0.7071);
        interstageHpf1.setHighPass(osFs, 95.0, 0.7071);
        interstageHpf2.setHighPass(osFs, 48.0, 0.7071);

        const double bassDb   = (static_cast<double>(bass) - 0.5) * 16.0;
        const double trebleDb = (static_cast<double>(treble) - 0.5) * 18.0 + 1.5;
        // Authentic Top Boost interaction: pushing Bass & Treble subtly scoops ~680 Hz midrange chime
        const double interactiveMidDb = std::clamp(-2.4 - 2.6 * ((static_cast<double>(bass) + static_cast<double>(treble)) - 1.0), -6.5, 0.5);

        toneBass.setLowShelf(osFs, 125.0, bassDb, 0.7071);
        toneMid.setPeak(osFs, 680.0, 0.85, interactiveMidDb);
        toneTreble.setHighShelf(osFs, 2500.0, trebleDb, 0.7071);
        powerPresence.setBypass();

        // Passive post-PI Vox Cut: 0.0 = wide open (14 kHz), 1.0 = warm dark chime (1.5 kHz)
        const double cutHz = 14000.0 * std::pow(1500.0 / 14000.0, static_cast<double>(cutPres));
        voxCutFilter.setCutoff(osFs, cutHz);
    }
    else if (mode == AmpMode::Fender)
    {
        // Fender Blackface Deluxe/Twin: crystal headroom, authentic Bright cap, pre-clip 460 Hz scoop
        preInputHpf.setHighPass(osFs, 45.0, 0.7071);
        // Classic 120 pF Bright cap across volume pot: maximum sparkle at clean/low gain, blends out at high gain
        const double brightBoostDb = bright ? (6.5 * std::pow(1.0 - static_cast<double>(gain), 1.15)) : 0.0;
        preInputShaperEq.setHighShelf(osFs, 3100.0, brightBoostDb, 0.7071);
        interstageHpf1.setHighPass(osFs, 55.0, 0.7071);
        interstageHpf2.setHighPass(osFs, 35.0, 0.7071);

        const double bassDb   = (static_cast<double>(bass) - 0.5) * 16.0 + 1.2;
        const double midDb    = (static_cast<double>(mid) - 0.5) * 16.0 - 4.5; // Signature Blackface scoop
        const double trebleDb = (static_cast<double>(treble) - 0.5) * 18.0 + 1.2;

        toneBass.setLowShelf(osFs, 105.0, bassDb, 0.7071);
        toneMid.setPeak(osFs, 460.0, 0.90, midDb);
        toneTreble.setHighShelf(osFs, 3100.0, trebleDb, 0.7071);
        powerPresence.setHighShelf(osFs, 4200.0, (static_cast<double>(cutPres) - 0.35) * 6.0, 0.7071);
        voxCutFilter.setCutoff(osFs, 16000.0);
    }
    else if (mode == AmpMode::Marshall)
    {
        // Marshall Plexi / JTM: tight low-end coupling, bright-channel 1.45 kHz bark, FMV stack + Presence
        preInputHpf.setHighPass(osFs, 135.0, 0.7071);
        preInputShaperEq.setPeak(osFs, 1450.0, 0.92, 4.2);
        interstageHpf1.setHighPass(osFs, 115.0, 0.7071);
        interstageHpf2.setHighPass(osFs, 50.0, 0.7071);

        const double bassDb   = (static_cast<double>(bass) - 0.5) * 16.0;
        const double midDb    = (static_cast<double>(mid) - 0.5) * 16.0 + 2.2;
        const double trebleDb = (static_cast<double>(treble) - 0.5) * 16.0;
        const double presDb   = static_cast<double>(cutPres) * 9.5;

        toneBass.setLowShelf(osFs, 115.0, bassDb, 0.7071);
        toneMid.setPeak(osFs, 680.0, 0.80, midDb);
        toneTreble.setHighShelf(osFs, 2500.0, trebleDb, 0.7071);
        powerPresence.setHighShelf(osFs, 3500.0, presDb, 0.7071);
        voxCutFilter.setCutoff(osFs, 15000.0);
    }
    else // AmpMode::Fusion (Dumble ODS / Bogner Ecstasy voiced)
    {
        // Tight 140 Hz pre-cut prevents flub on fast fusion runs; vocal midrange focus + Dumble PAB lift
        preInputHpf.setHighPass(osFs, fRock ? 145.0 : 115.0, 0.7071);
        const double vocalFreqHz = fRock ? 920.0 : 720.0;
        const double vocalGainDb = (fRock ? 3.2 : 1.5) + (fPab ? 4.5 : 0.0);
        preInputShaperEq.setPeak(osFs, vocalFreqHz, fRock ? 0.90 : 0.75, vocalGainDb);
        interstageHpf1.setHighPass(osFs, 125.0, 0.7071);
        interstageHpf2.setHighPass(osFs, 55.0, 0.7071);

        // Jazz voicing: rounder, warmer, wider midrange; Rock voicing: forward singing lead cut
        const double bassDb   = (static_cast<double>(bass) - 0.5) * 15.0 + (fRock ? 0.0 : 1.4);
        const double midDb    = (static_cast<double>(mid) - 0.5) * 16.0 + (fRock ? 2.4 : 0.4) + (fPab ? 1.8 : 0.0);
        const double trebleDb = (static_cast<double>(treble) - 0.5) * 16.0 + (fRock ? 0.8 : -1.5);
        const double presDb   = (static_cast<double>(cutPres) - 0.35) * 9.0;

        toneBass.setLowShelf(osFs, 125.0, bassDb, 0.7071);
        toneMid.setPeak(osFs, fRock ? 840.0 : 620.0, 0.85, midDb);
        toneTreble.setHighShelf(osFs, fRock ? 2800.0 : 2500.0, trebleDb, 0.7071);
        powerPresence.setHighShelf(osFs, 3800.0, presDb, 0.7071);
        // Silky anti-fizz polish LPF (zero harsh high-gain grit on legato leads)
        voxCutFilter.setCutoff(osFs, fRock ? 8800.0 : 6800.0);
    }
}

void AmpSection::processNamPath(float* samples, int numSamples, RigState& state, const OdNamControls* od) noexcept
{
    const bool isB      = (slotId == AmpSlotId::AmpB);
    const bool hasModel = (activeNamSlot != nullptr && activeNamSlot->dsp != nullptr);

    const float inDb   = std::clamp((od ? od->inputDb : (isB ? state.namBInputDb  : state.namInputDb)).load(std::memory_order_relaxed), -18.0f, 18.0f);
    const float outDb  = std::clamp((od ? od->outputDb : (isB ? state.namBOutputDb : state.namOutputDb)).load(std::memory_order_relaxed), -24.0f, 24.0f);
    constexpr auto relaxed = std::memory_order_relaxed;
    const bool reference = !od && state.namReferenceActive.load();
    const bool normOn = !od && !reference && (isB ? state.namBNormalize : state.namNormalize).load(relaxed);
    const bool calibratedOut = od || (!reference && !normOn &&
                                (isB ? state.namBCalibrated : state.namCalibrated).load(relaxed));
    const float interfaceDb = state.namInputReference();
    float inputCorrection = 0, outputCorrection = 0;
    if (hasModel && interfaceDb != RigState::noCalibration)
    {
        // Convert the device reference to the capture's send level. Return
        // pedals to the same reference so the next block sees the right drive.
        const auto& meta = activeNamSlot->capture;
        if (meta.input != RigState::noCalibration)
            inputCorrection = std::clamp(interfaceDb - meta.input, -36.f, 36.f);
        if (calibratedOut && meta.output != RigState::noCalibration)
            outputCorrection = std::clamp(meta.output - interfaceDb, -36.f, 36.f);
    }
    const float normG = hasModel && normOn ? activeNamSlot->normalizeGain : 1.f;
    namInGain.setTargetValue(juce::Decibels::decibelsToGain(inDb + inputCorrection));
    namOutGain.setTargetValue(juce::Decibels::decibelsToGain(outDb + outputCorrection) * normG);

    const auto meter = [samples, numSamples](std::atomic<float>& peak)
    {
        const auto block = juce::FloatVectorOperations::findMinAndMax(samples, numSamples);
        const float value = std::max(std::abs(block.getStart()), std::abs(block.getEnd()));
        if (value > peak.load(std::memory_order_relaxed)) peak.store(value, std::memory_order_relaxed);
    };
    for (int i = 0; i < numSamples; ++i)
        samples[i] *= namInGain.getNextValue();

    meter(inputPeak);
    if (hasModel)
        activeNamSlot->processMono(samples, numSamples);

    for (int i = 0; i < numSamples; ++i)
        samples[i] *= namOutGain.getNextValue();

    // Toggleable Post-NAM 3-band EQ (+/- 12 dB) with clickless crossfade
    namEqBypass.setEngaged(!reference && (od ? od->eq : (isB ? state.namBEqEnabled : state.namEqEnabled)).load(std::memory_order_relaxed));
    updateNamEqIfNeeded(state, od);

    for (int i = 0; i < numSamples; ++i)
    {
        const float dry = samples[i];
        float eq = namLowShelf.processSample(dry);
        eq = namMidPeak.processSample(eq);
        eq = namHighShelf.processSample(eq);
        const float wet = namEqBypass.getNextWetGain();
        samples[i] = dry + wet * (eq - dry);
    }
    meter(outputPeak);
}

void AmpSection::processAc30Oversampled(float* os, int osNumSamples,
                                        float gainStart, float gainEnd,
                                        float masterStart, float masterEnd) noexcept
{
    const float invN = 1.0f / static_cast<float>(std::max(1, osNumSamples));

    const float s1Start = 1.15f + std::pow(gainStart, 1.65f) * 14.5f;
    const float s1End   = 1.15f + std::pow(gainEnd,   1.65f) * 14.5f;

    for (int i = 0; i < osNumSamples; ++i)
    {
        const float t      = static_cast<float>(i) * invN;
        const float gain   = gainStart   + t * (gainEnd   - gainStart);
        const float master = masterStart + t * (masterEnd - masterStart);

        const float stage1Drive = s1Start + t * (s1End - s1Start);
        const float stage2Drive = 1.10f + gain * 2.4f;
        const float powerDrive  = 1.05f + master * 3.6f;
        // Level-matched output compensation across gain & master sweep
        const float levelComp   = (0.64f / (1.0f + 0.35f * gain)) * (0.28f + 0.92f * master);

        float x = preInputHpf.processSample(os[i]);
        x = preInputShaperEq.processSample(x);

        // Dynamic cathode bias envelope tracks guitar pick dynamics
        const float absIn = std::abs(x);
        const float cc = (absIn > cathodeEnv) ? cathodeAttackCoeff : cathodeRelCoeff;
        cathodeEnv = absIn + cc * (cathodeEnv - absIn);
        const float dynBias = 0.06f + std::min(cathodeEnv * 0.22f, 0.16f);

        // Stage 1 (V1 Top Boost triode) -> Coupling HPF -> Stage 2 (V2 cathode follower)
        x = dynamicTriodeStage(x, stage1Drive, dynBias);
        x = interstageHpf1.processSample(x);
        x = dynamicTriodeStage(x, stage2Drive, -0.045f);
        x = interstageHpf2.processSample(x);

        // Interactive Top Boost Tone Stack
        x = toneBass.processSample(x);
        x = toneMid.processSample(x);
        x = toneTreble.processSample(x);

        // EL84 Class-A supply sag & warm touch-sensitive power compression
        const float absPwr = std::abs(x);
        const float sc = (absPwr > sagEnv) ? sagAttackCoeff : sagReleaseCoeff;
        sagEnv = absPwr + sc * (sagEnv - absPwr);
        const float sagComp = 1.0f / (1.0f + 0.38f * sagEnv);

        x = dynamicTriodeStage(x * sagComp, powerDrive, 0.04f);

        // Authentic post-PI passive Vox Cut control
        x = voxCutFilter.processSample(x);

        os[i] = x * levelComp;
    }
}

void AmpSection::processFenderOversampled(float* os, int osNumSamples,
                                          float gainStart, float gainEnd,
                                          float masterStart, float masterEnd) noexcept
{
    const float invN = 1.0f / static_cast<float>(std::max(1, osNumSamples));

    const float v1bStart = 0.90f + std::pow(gainStart, 1.85f) * 11.5f;
    const float v1bEnd   = 0.90f + std::pow(gainEnd,   1.85f) * 11.5f;

    for (int i = 0; i < osNumSamples; ++i)
    {
        const float t      = static_cast<float>(i) * invN;
        const float gain   = gainStart   + t * (gainEnd   - gainStart);
        const float master = masterStart + t * (masterEnd - masterStart);

        // Sparkling high-headroom clean through ~45%, warm bluesy edge-of-breakup above
        const float v1bDrive   = v1bStart + t * (v1bEnd - v1bStart);
        const float powerDrive = 0.88f + master * 2.3f;
        const float levelComp  = (0.72f / (1.0f + 0.25f * gain)) * (0.28f + 0.92f * master);

        float x = preInputHpf.processSample(os[i]);
        // V1A high-headroom clean buffer + Bright cap
        x = fastTanh(x * 1.15f) * (1.0f / 1.15f);
        x = preInputShaperEq.processSample(x);

        // Authentic Blackface pre-distortion passive mid-scooped tone stack (between V1A & V1B)
        x = toneBass.processSample(x);
        x = toneMid.processSample(x);
        x = toneTreble.processSample(x);

        // Dynamic cathode bias on V1B
        const float absIn = std::abs(x);
        const float cc = (absIn > cathodeEnv) ? cathodeAttackCoeff : cathodeRelCoeff;
        cathodeEnv = absIn + cc * (cathodeEnv - absIn);
        const float dynBias = 0.025f + std::min(cathodeEnv * 0.14f, 0.10f);

        // Stage 2 (V1B warm Fender breakup) -> Coupling HPF
        x = dynamicTriodeStage(x, v1bDrive, dynBias);
        x = interstageHpf1.processSample(x);

        // 6L6 Push-Pull Power Stage with subtle supply sag
        const float absPwr = std::abs(x);
        const float sc = (absPwr > sagEnv) ? sagAttackCoeff : sagReleaseCoeff;
        sagEnv = absPwr + sc * (sagEnv - absPwr);
        const float sagComp = 1.0f / (1.0f + 0.22f * sagEnv);

        x = fastTanh(x * sagComp * powerDrive);
        x = powerPresence.processSample(x);

        os[i] = x * levelComp;
    }
}

void AmpSection::processMarshallOversampled(float* os, int osNumSamples,
                                            float gainStart, float gainEnd,
                                            float masterStart, float masterEnd) noexcept
{
    const float invN = 1.0f / static_cast<float>(std::max(1, osNumSamples));
    const float s1Start = 1.45f + std::pow(gainStart, 1.50f) * 20.0f;
    const float s1End   = 1.45f + std::pow(gainEnd,   1.50f) * 20.0f;

    for (int i = 0; i < osNumSamples; ++i)
    {
        const float t      = static_cast<float>(i) * invN;
        const float gain   = gainStart   + t * (gainEnd   - gainStart);
        const float master = masterStart + t * (masterEnd - masterStart);

        const float stage1Drive = s1Start + t * (s1End - s1Start);
        const float stage2Drive = 1.25f + gain * 3.6f;
        const float powerDrive  = 1.10f + master * 4.2f;
        const float levelComp   = (0.62f / (1.0f + 0.35f * gain)) * (0.28f + 0.92f * master);

        // Tight British bass coupling + bright-channel upper-mid bark
        float x = preInputHpf.processSample(os[i]);
        x = preInputShaperEq.processSample(x);

        // Dynamic cathode bias for responsive pick grind
        const float absIn = std::abs(x);
        const float cc = (absIn > cathodeEnv) ? cathodeAttackCoeff : cathodeRelCoeff;
        cathodeEnv = absIn + cc * (cathodeEnv - absIn);
        const float dynBias = 0.05f + std::min(cathodeEnv * 0.20f, 0.14f);

        // Stage 1 (V1 12AX7) -> Tight Coupling HPF -> Stage 2 (V2 Cold-Clipper) -> Coupling HPF
        x = dynamicTriodeStage(x, stage1Drive, dynBias);
        x = interstageHpf1.processSample(x);
        x = coldClipperStage(x, stage2Drive, -0.08f - dynBias * 0.4f);
        x = interstageHpf2.processSample(x);

        // Post-clip British FMV Tone Stack
        x = toneBass.processSample(x);
        x = toneMid.processSample(x);
        x = toneTreble.processSample(x);

        // EL34 Push-Pull Power Stage + Negative-Feedback Presence
        const float absPwr = std::abs(x);
        const float sc = (absPwr > sagEnv) ? sagAttackCoeff : sagReleaseCoeff;
        sagEnv = absPwr + sc * (sagEnv - absPwr);
        const float sagComp = 1.0f / (1.0f + 0.30f * sagEnv);

        x = fastTanh(x * sagComp * powerDrive);
        x = powerPresence.processSample(x);

        os[i] = x * levelComp;
    }
}

void AmpSection::processFusionOversampled(float* os, int osNumSamples,
                                          float gainStart, float gainEnd,
                                          float masterStart, float masterEnd,
                                          bool midBoostOn) noexcept
{
    const float invN     = 1.0f / static_cast<float>(std::max(1, osNumSamples));
    const float pabDrive = midBoostOn ? 1.32f : 1.0f;
    const float v1Start  = (1.15f + std::pow(gainStart, 1.55f) * 12.5f) * pabDrive;
    const float v1End    = (1.15f + std::pow(gainEnd,   1.55f) * 12.5f) * pabDrive;
    const float od1Start = 1.12f + std::pow(gainStart, 1.35f) * 4.4f;
    const float od1End   = 1.12f + std::pow(gainEnd,   1.35f) * 4.4f;

    for (int i = 0; i < osNumSamples; ++i)
    {
        const float t      = static_cast<float>(i) * invN;
        const float gain   = gainStart   + t * (gainEnd   - gainStart);
        const float master = masterStart + t * (masterEnd - masterStart);

        // Smooth cascaded Dumble ODS / Ecstasy gain staging: clean gospel warm at low gain, liquid sustain at high gain
        const float v1Drive    = v1Start  + t * (v1End  - v1Start);
        const float od1Drive   = od1Start + t * (od1End - od1Start);
        const float od2Drive   = 1.05f + gain * 2.2f;
        const float powerDrive = 0.96f + master * 2.8f;
        const float levelComp  = (0.64f / (1.0f + 0.34f * gain)) * (0.30f + 0.90f * master);

        float x = preInputHpf.processSample(os[i]);
        x = preInputShaperEq.processSample(x);

        // Soft dynamic cathode compression makes legato fusion lines sing effortlessly
        const float absIn = std::abs(x);
        const float cc = (absIn > cathodeEnv) ? cathodeAttackCoeff : cathodeRelCoeff;
        cathodeEnv = absIn + cc * (cathodeEnv - absIn);
        const float dynBias = 0.045f + std::min(cathodeEnv * 0.18f, 0.14f);

        // Stage 1 (V1 clean vocal preamp) -> Coupling HPF -> Stage 2 (OD1 creamy compression)
        x = dynamicTriodeStage(x, v1Drive, dynBias);
        x = interstageHpf1.processSample(x);
        x = dynamicTriodeStage(x, od1Drive, -0.055f);
        x = interstageHpf2.processSample(x);

        // Stage 3 (OD2 smooth liquid harmonic bloom)
        x = dynamicTriodeStage(x, od2Drive, 0.035f);

        // Post-OD boutique tone stack (Jazz / Rock voiced)
        x = toneBass.processSample(x);
        x = toneMid.processSample(x);
        x = toneTreble.processSample(x);

        // 6L6/EL34 hybrid power stage with musical supply bloom + presence + anti-fizz polish
        const float absPwr = std::abs(x);
        const float sc = (absPwr > sagEnv) ? sagAttackCoeff : sagReleaseCoeff;
        sagEnv = absPwr + sc * (sagEnv - absPwr);
        const float sagComp = 1.0f / (1.0f + 0.28f * sagEnv);

        x = fastTanh(x * sagComp * powerDrive);
        x = powerPresence.processSample(x);
        x = voxCutFilter.processSample(x);

        os[i] = x * levelComp;
    }
}

void AmpSection::processDspAmpPath(float* samples, int numSamples, AmpMode mode, RigState& state) noexcept
{
    const bool useBalanced = (state.audioQualityMode.load(std::memory_order_relaxed) == static_cast<int>(AudioQualityMode::Balanced))
                          || state.autoProtectTripped.load(std::memory_order_relaxed);
    const int targetFactor = useBalanced ? 2 : 4;
    if (targetFactor != activeOsFactor)
    {
        reconfigureOversampledRates(targetFactor);
        switchTailSample = lastOutSample;
        modeSwitchFade.setCurrentAndTargetValue(0.0f);
        modeSwitchFade.setTargetValue(1.0f);
    }

    const bool isB = (slotId == AmpSlotId::AmpB);
    updateAmpFiltersIfNeeded(mode, state);

    ampGainSmooth.setTargetValue(std::clamp((isB ? state.ampBGain   : state.ampGain).load(std::memory_order_relaxed), 0.0f, 1.0f));
    ampMasterSmooth.setTargetValue(std::clamp((isB ? state.ampBMaster : state.ampMaster).load(std::memory_order_relaxed), 0.0f, 1.0f));

    const float gainStart   = ampGainSmooth.getCurrentValue();
    const float gainEnd     = ampGainSmooth.skip(numSamples);
    const float masterStart = ampMasterSmooth.getCurrentValue();
    const float masterEnd   = ampMasterSmooth.skip(numSamples);

    float* chPtrs[1] = { samples };
    juce::dsp::AudioBlock<float> baseBlock(chPtrs, 1, static_cast<size_t>(numSamples));
    auto& activeOs = (activeOsFactor == 2) ? oversampler2x : oversampler4x;
    auto osBlock   = activeOs.processSamplesUp(baseBlock);

    float* osPtr = osBlock.getChannelPointer(0);
    const int osNum = static_cast<int>(osBlock.getNumSamples());

    if (mode == AmpMode::AC30)
        processAc30Oversampled(osPtr, osNum, gainStart, gainEnd, masterStart, masterEnd);
    else if (mode == AmpMode::Fender)
        processFenderOversampled(osPtr, osNum, gainStart, gainEnd, masterStart, masterEnd);
    else if (mode == AmpMode::Marshall)
        processMarshallOversampled(osPtr, osNum, gainStart, gainEnd, masterStart, masterEnd);
    else
        processFusionOversampled(osPtr, osNum, gainStart, gainEnd, masterStart, masterEnd,
                                 (isB ? state.ampBFusionMidBoost : state.ampFusionMidBoost).load(std::memory_order_relaxed));

    activeOs.processSamplesDown(baseBlock);
    postDcBlocker.processBlock(samples, numSamples);
}

float AmpSection::resamplingLatencyMs() const noexcept
{
    if (!namRunningNow || !activeNamSlot || !activeNamSlot->needsResampling) return 0;
    // Each FIFO starts with 2 * radius zeros and reads from radius - 1.
    return float(1000.0 * (NamRateFilter::radius + 1)
                 * (1.0 / activeNamSlot->hostSampleRate + 1.0 / activeNamSlot->modelSampleRate));
}

bool AmpSection::isFullRigActive() const noexcept
{
    return namRunningNow && activeNamSlot && activeNamSlot->includesCab;
}

void AmpSection::process(float* monoSamples, int numSamples, RigState& state) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const bool namSwapped = consumePendingModel();

    const bool isB      = (slotId == AmpSlotId::AmpB);
    const bool hasModel = (activeNamSlot != nullptr && activeNamSlot->dsp != nullptr);
    if (!isB)
    {
        state.namModelLoaded.store(hasModel, std::memory_order_relaxed);
        state.namExpectedRate.store(hasModel ? activeNamSlot->modelSampleRate : 0.0, std::memory_order_relaxed);
        state.namRateMismatch.store(hasModel && activeNamSlot->needsResampling, std::memory_order_relaxed);
    }
    else
    {
        state.namBModelLoaded.store(hasModel, std::memory_order_relaxed);
        state.namBExpectedRate.store(hasModel ? activeNamSlot->modelSampleRate : 0.0, std::memory_order_relaxed);
        state.namBRateMismatch.store(hasModel && activeNamSlot->needsResampling, std::memory_order_relaxed);
    }

    const bool enabled = (isB ? state.ampBEnabled : state.ampEnabled).load(std::memory_order_relaxed);
    ampBypass.setEngaged(enabled);
    if (ampBypass.isFullyBypassed())
    {
        namRunningNow    = false;
        dspAmpRunningNow = false;
        lastOutSample = monoSamples[numSamples - 1];
        return;
    }

    const int modeInt = std::clamp((isB ? state.ampBMode : state.ampMode).load(std::memory_order_relaxed), 0, 4);
    namRunningNow    = (modeInt == static_cast<int>(AmpMode::NAM)) && hasModel;
    dspAmpRunningNow = (modeInt != static_cast<int>(AmpMode::NAM));
    const bool modeChanged = (modeInt != lastAmpMode);
    if (modeChanged || (namSwapped && modeInt == static_cast<int>(AmpMode::NAM)))
    {
        lastAmpMode = modeInt;
        if (modeChanged)
            reset();
        // Smoothly crossfade out the outgoing amp's tail while ramping the incoming amp up (zero click!)
        switchTailSample = lastOutSample;
        modeSwitchFade.setCurrentAndTargetValue(0.0f);
        modeSwitchFade.setTargetValue(1.0f);
    }

    const bool needDryMix = !ampBypass.isFullyEngaged();
    if (needDryMix)
    {
        const int copyN = std::min(numSamples, static_cast<int>(dryScratch.size()));
        juce::FloatVectorOperations::copy(dryScratch.data(), monoSamples, copyN);
    }

    const auto mode = static_cast<AmpMode>(modeInt);
    if (mode == AmpMode::NAM)
        processNamPath(monoSamples, numSamples, state);
    else
        processDspAmpPath(monoSamples, numSamples, mode, state);

    // Clickless 4-slot crossfade blend (outgoing tail decay + incoming fade-in)
    if (modeSwitchFade.isSmoothing() || std::abs(switchTailSample) > 1.0e-5f)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float fadeIn = modeSwitchFade.getNextValue();
            monoSamples[i] = monoSamples[i] * fadeIn + switchTailSample * (1.0f - fadeIn);
            switchTailSample *= switchTailDecayCoeff;
        }
        if (std::abs(switchTailSample) < 1.0e-6f)
            switchTailSample = 0.0f;
    }

    if (needDryMix)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float wet = ampBypass.getNextWetGain();
            monoSamples[i] = dryScratch[static_cast<size_t>(i)] + wet * (monoSamples[i] - dryScratch[static_cast<size_t>(i)]);
        }
    }
    else
    {
        ampBypass.skip(numSamples);
    }

    lastOutSample = monoSamples[numSamples - 1];
}

} // namespace worship
