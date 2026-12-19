#include "DSP/ParallelCompressor.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
// Transparent -1.0 dBFS (0.89125 linear) output safety soft-clipper:
// strictly linear below 0.78 (~ -2.15 dBFS), smooth tanh knee approaching -1.0 dBFS.
inline float softClipMinus1dBfs(float x) noexcept
{
    constexpr float kKnee    = 0.78f;
    constexpr float kCeiling = 0.891250938f; // -1.0 dBFS
    constexpr float kHead    = kCeiling - kKnee;
    const float a = std::abs(x);
    if (a <= kKnee)
        return x;
    const float limited = kKnee + kHead * std::tanh((a - kKnee) / kHead);
    return (x >= 0.0f) ? limited : -limited;
}

inline float msToOnePoleCoeff(float ms, double sampleRate) noexcept
{
    const double sec = std::max(0.00004, static_cast<double>(ms) * 0.001);
    return static_cast<float>(std::exp(-1.0 / (sec * sampleRate)));
}
} // namespace

void ParallelCompressor::prepare(double sampleRate, int /*maxBlockSize*/) noexcept
{
    fs = std::max(8000.0, sampleRate);

    bypass.prepare(fs, 0.010);
    bypass.reset(false);

    sustainSmooth.reset(fs, 0.015);
    blendSmooth.reset(fs, 0.015);
    levelSmooth.reset(fs, 0.015);
    toneSmooth.reset(fs, 0.020);
    autoMkSmooth.reset(fs, 0.018);
    autoMkSmooth.setCurrentAndTargetValue(1.0f);

    // 90 Hz internal sidechain HPF (prevents low-E chugs from choking/pumping the compressor)
    sidechainHpf.setHighPass(fs, 90.0, 0.7071);

    // Post-saturation DC blocker & subtle analog circuit voicings
    dcBlockHpf.setHighPass(fs, 12.0, 0.7071);
    optoSilkShelf.setHighShelf(fs, 8200.0, -1.25, 0.7071);
    fetMidPresence.setPeak(fs, 1600.0, 0.90, 1.35);

    // Pre-computed detector time constants (zero per-sample exp() for fixed windows)
    fastPeakRelC   = msToOnePoleCoeff(12.0f, fs);
    rmsFastC       = msToOnePoleCoeff(5.0f,  fs);
    rmsOptoC       = msToOnePoleCoeff(12.0f, fs);
    optoMemAtkC    = msToOnePoleCoeff(90.0f, fs);
    optoMemRelC    = msToOnePoleCoeff(620.0f, fs);
    autoChargeAtkC = msToOnePoleCoeff(45.0f, fs);
    autoChargeRelC = msToOnePoleCoeff(420.0f, fs);

    cachedToneDb = -999.0f;
    updateTiltFilterIfNeeded(0.0f);
    reset();
}

void ParallelCompressor::reset() noexcept
{
    fastPeakEnv   = 0.0f;
    rmsFastSq     = 0.0f;
    rmsOptoSq     = 0.0f;
    grEnvDb       = 0.0f;
    optoMemoryDb  = 0.0f;
    autoRelCharge = 0.0f;
    meterGrDb     = 0.0f;
    lastType      = -1;

    sidechainHpf.reset();
    dcBlockHpf.reset();
    optoSilkShelf.reset();
    fetMidPresence.reset();
    tiltLowShelf.reset();
    tiltHighShelf.reset();
}

void ParallelCompressor::updateTiltFilterIfNeeded(float toneDb) noexcept
{
    const float clamped = std::clamp(toneDb, -6.0f, 6.0f);
    if (std::abs(clamped - cachedToneDb) > 0.08f)
    {
        // Classic studio tilt EQ: +tone adds Strat/Tele sparkle & trims mud; -tone warms/darkens squish
        tiltLowShelf.setLowShelf(fs, 420.0, static_cast<double>(-clamped * 0.65f), 0.7071);
        tiltHighShelf.setHighShelf(fs, 1800.0, static_cast<double>(clamped), 0.7071);
        cachedToneDb = clamped;
    }
}

void ParallelCompressor::process(float* monoSamples, int numSamples, RigState& state) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const bool enabled = state.compEnabled.load(std::memory_order_relaxed);
    bypass.setEngaged(enabled);

    // 0% CPU sleep when bypassed
    if (bypass.isFullyBypassed())
    {
        currentlyActive = false;
        meterGrDb       = 0.0f;
        state.compReductionDb.store(0.0f, std::memory_order_relaxed);
        return;
    }

    if (!currentlyActive)
    {
        reset();
        currentlyActive = true;
    }

    const int   typeIdx = std::clamp(state.compType.load(std::memory_order_relaxed), 0, 3);
    const auto  type    = static_cast<CompType>(typeIdx);
    const float sustain = std::clamp(state.compSustain.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float attMs   = std::clamp(state.compAttackMs.load(std::memory_order_relaxed), 0.1f, 80.0f);
    const float relMs   = std::clamp(state.compReleaseMs.load(std::memory_order_relaxed), 30.0f, 800.0f);
    const bool  autoRel = state.compAutoRelease.load(std::memory_order_relaxed);
    const float toneDb  = std::clamp(state.compToneDb.load(std::memory_order_relaxed), -6.0f, 6.0f);
    const float blend   = std::clamp(state.compBlend.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float levelDb = std::clamp(state.compLevelDb.load(std::memory_order_relaxed), -12.0f, 18.0f);

    if (typeIdx != lastType)
    {
        lastType = typeIdx;
        optoMemoryDb  = 0.0f;
        autoRelCharge = 0.0f;
        dcBlockHpf.reset();
        optoSilkShelf.reset();
        fetMidPresence.reset();
    }

    sustainSmooth.setTargetValue(sustain);
    blendSmooth.setTargetValue(blend);
    levelSmooth.setTargetValue(juce::Decibels::decibelsToGain(levelDb));
    toneSmooth.setTargetValue(toneDb);
    updateTiltFilterIfNeeded(toneSmooth.skip(numSamples));

    // Topology-calibrated attack, base release, knee, threshold & ratio parameters
    float effAttMs = attMs;
    float effRelMs = relMs;
    float kneeDb   = 4.0f;
    float threshBaseDb = -12.0f;
    float threshSpanDb = 32.0f; // -12 dB down to -44 dB for real guitar DI levels!
    float ratioVal     = 4.0f;
    float autoMkScale  = 12.5f;

    switch (type)
    {
        case CompType::DynaOta:
            // Ross / MXR Dyna Comp: snappy OTA transient pop, deep squish, rich sustain bloom
            effAttMs     = std::clamp(attMs * 0.35f, 0.2f, 28.0f);
            effRelMs     = relMs * 0.85f;
            kneeDb       = 4.0f;
            threshBaseDb = -12.0f;
            threshSpanDb = 32.0f; // -12 -> -44 dB
            ratioVal     = 3.0f + sustain * 9.0f; // 3:1 -> 12:1
            autoMkScale  = 13.5f;
            break;

        case CompType::Optical:
            // Diamond / LA-2A: gentle opto attack, wide 10 dB soft knee, two-stage memory release
            effAttMs     = std::clamp(2.0f + attMs * 0.65f, 2.0f, 54.0f);
            effRelMs     = std::clamp(relMs * 0.45f, 40.0f, 220.0f); // fast stage (memory tail handles sustain)
            kneeDb       = 10.0f;
            threshBaseDb = -12.0f;
            threshSpanDb = 30.0f; // -12 -> -42 dB
            ratioVal     = 2.5f + sustain * 5.5f; // 2.5:1 -> 8:1
            autoMkScale  = 11.5f;
            break;

        case CompType::Fet1176:
            // Origin Cali76 / Urei 1176: ultra-fast FET attack (0.05..12 ms), 4:1 -> 8:1 -> 12:1 -> 20:1 All-Button!
            effAttMs     = std::clamp(attMs * 0.15f, 0.05f, 12.0f);
            effRelMs     = std::clamp(relMs * 0.55f, 25.0f, 440.0f);
            kneeDb       = 2.5f;
            threshBaseDb = -11.0f;
            threshSpanDb = 33.0f; // -11 -> -44 dB
            if (sustain < 0.35f)
                ratioVal = 4.0f + (sustain / 0.35f) * 4.0f;           // 4:1 -> 8:1
            else if (sustain < 0.72f)
                ratioVal = 8.0f + ((sustain - 0.35f) / 0.37f) * 4.0f; // 8:1 -> 12:1
            else
                ratioVal = 12.0f + ((sustain - 0.72f) / 0.28f) * 8.0f;// 12:1 -> 20:1 (All-Button!)
            autoMkScale  = 14.5f;
            break;

        case CompType::VcaStudio:
        default:
            // Keeley Plus / DBX 160: exact precision VCA RMS+Peak hybrid, tight & transparent
            effAttMs     = std::clamp(attMs, 0.1f, 80.0f);
            effRelMs     = relMs;
            kneeDb       = 3.5f;
            threshBaseDb = -12.0f;
            threshSpanDb = 32.0f; // -12 -> -44 dB
            ratioVal     = 2.5f + sustain * 9.5f; // 2.5:1 -> 12:1
            autoMkScale  = 12.5f;
            break;
    }

    const float attCoeff      = msToOnePoleCoeff(effAttMs, fs);
    const float baseRelCoeff  = msToOnePoleCoeff(effRelMs, fs);
    const float slowRelCoeff  = msToOnePoleCoeff(std::min(1200.0f, effRelMs * 2.4f), fs);
    const float halfKnee      = kneeDb * 0.5f;
    const float invRatioMinus = (1.0f / ratioVal) - 1.0f;

    // Smart auto-makeup compensation tracks sustain + compression slope seamlessly
    const float autoMkDb = sustain * (autoMkScale * (0.65f + 0.35f * (-invRatioMinus)));
    autoMkSmooth.setTargetValue(juce::Decibels::decibelsToGain(std::clamp(autoMkDb, 0.0f, 15.5f)));

    float blockWorstGrDb = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float dry     = monoSamples[i];
        const float sus     = sustainSmooth.getNextValue();
        const float bld     = blendSmooth.getNextValue();
        const float lvl     = levelSmooth.getNextValue();
        const float autoMkG = autoMkSmooth.getNextValue();
        const float wetGate = bypass.getNextWetGain();

        // 1. Internal 90 Hz Sidechain HPF (low-E chugs never choke the detector!)
        const float scSig = sidechainHpf.processSample(dry);
        const float absSc = std::abs(scSig);

        // Instantaneous peak-capture + fast/opto RMS trackers (NO sluggish double-attack lag!)
        fastPeakEnv = (absSc > fastPeakEnv) ? absSc : (absSc + fastPeakRelC * (fastPeakEnv - absSc));
        rmsFastSq   = (scSig * scSig) + rmsFastC * (rmsFastSq - (scSig * scSig));
        rmsOptoSq   = (scSig * scSig) + rmsOptoC * (rmsOptoSq - (scSig * scSig));

        float detLin = 1.0e-5f;
        switch (type)
        {
            case CompType::DynaOta:
                detLin = 0.85f * absSc + 0.15f * std::sqrt(std::max(0.0f, rmsFastSq));
                break;
            case CompType::Optical:
                detLin = 0.25f * fastPeakEnv + 0.75f * std::sqrt(std::max(0.0f, rmsOptoSq));
                break;
            case CompType::Fet1176:
                detLin = 0.95f * absSc + 0.05f * std::sqrt(std::max(0.0f, rmsFastSq));
                break;
            case CompType::VcaStudio:
            default:
                detLin = 0.50f * fastPeakEnv + 0.50f * std::sqrt(std::max(0.0f, rmsFastSq));
                break;
        }

        const float detDb    = 20.0f * std::log10(std::max(1.0e-5f, detLin));
        const float threshDb = threshBaseDb - sus * threshSpanDb;

        // 2. Soft-knee gain computer
        float targetGrDb = 0.0f;
        const float overDb = detDb - threshDb;
        if (overDb > halfKnee)
        {
            targetGrDb = overDb * invRatioMinus;
        }
        else if (overDb > -halfKnee)
        {
            const float x = overDb + halfKnee;
            targetGrDb = invRatioMinus * (x * x) / (2.0f * kneeDb);
        }
        targetGrDb = std::clamp(targetGrDb, -24.0f, 0.0f);

        // 3. Topology-specific ballistics & program-dependent release
        float activeGrDb = 0.0f;

        if (type == CompType::Optical)
        {
            // LA-2A two-stage opto-cell: fast initial recovery + slow memory tail on sustained chords
            const float fastCoeff = (targetGrDb < grEnvDb) ? attCoeff : baseRelCoeff;
            grEnvDb = targetGrDb + fastCoeff * (grEnvDb - targetGrDb);

            const float memCoeff = (targetGrDb < optoMemoryDb) ? optoMemAtkC : optoMemRelC;
            optoMemoryDb = targetGrDb + memCoeff * (optoMemoryDb - targetGrDb);

            // Blend fast cell + slow opto memory tail (autoRel boosts program-dependent tail)
            const float memMix = autoRel ? 0.48f : 0.22f;
            activeGrDb = (1.0f - memMix) * grEnvDb + memMix * std::min(grEnvDb, optoMemoryDb);
        }
        else
        {
            // Track sustained compression depth for non-linear / auto release
            const float grNorm = std::clamp(-grEnvDb / 14.0f, 0.0f, 1.0f);
            const float chgC   = (grNorm > autoRelCharge) ? autoChargeAtkC : autoChargeRelC;
            autoRelCharge      = grNorm + chgC * (autoRelCharge - grNorm);

            float relC = baseRelCoeff;
            if (type == CompType::DynaOta)
            {
                // Classic Ross/Dyna non-linear release: quick on short peaks, blooms slowly when squished!
                const float nlMix = autoRel ? std::clamp(0.35f + 0.65f * autoRelCharge, 0.0f, 1.0f)
                                            : std::clamp(0.45f * grNorm, 0.0f, 0.65f);
                relC = baseRelCoeff + nlMix * (slowRelCoeff - baseRelCoeff);
            }
            else if (autoRel)
            {
                // Program-dependent auto release for 1176 FET & VCA Studio
                relC = baseRelCoeff + autoRelCharge * (slowRelCoeff - baseRelCoeff);
            }

            const float envCoeff = (targetGrDb < grEnvDb) ? attCoeff : relC;
            grEnvDb    = targetGrDb + envCoeff * (grEnvDb - targetGrDb);
            activeGrDb = grEnvDb;
        }

        blockWorstGrDb = std::min(blockWorstGrDb, activeGrDb);

        // 4. Apply gain reduction + smart auto-makeup
        const float compGain = juce::Decibels::decibelsToGain(activeGrDb) * autoMkG;
        float wet = dry * compGain;

        // 5. Authentic per-topology analog circuit character (subtle, musical, zero harshness)
        const float grIntensity = std::clamp(-activeGrDb / 16.0f, 0.0f, 1.0f);
        switch (type)
        {
            case CompType::DynaOta:
            {
                // Warm OTA even-harmonic asymmetry + gentle soft squish
                const float drive = 0.08f + 0.14f * grIntensity;
                wet = std::tanh(wet * (1.0f + drive * 0.6f) + drive * 0.22f * wet * wet);
                wet = dcBlockHpf.processSample(wet);
                break;
            }
            case CompType::Optical:
            {
                // Silky opto high-end roundness + subtle tube warmth
                const float silk = optoSilkShelf.processSample(wet);
                wet = wet + grIntensity * (silk - wet);
                wet = std::tanh(wet * 1.05f) * 0.96f;
                break;
            }
            case CompType::Fet1176:
            {
                // Class-A FET transformer saturation + energetic 1.6 kHz midrange punch
                const float pres = fetMidPresence.processSample(wet);
                wet = wet + (0.35f + 0.65f * grIntensity) * (pres - wet);
                const float fetDrive = 0.12f + 0.22f * grIntensity;
                wet = std::tanh(wet * (1.0f + fetDrive) + fetDrive * 0.16f * wet * wet);
                wet = dcBlockHpf.processSample(wet);
                break;
            }
            case CompType::VcaStudio:
            default:
                // Transparent high-precision studio VCA linearity
                break;
        }

        // 6. Post-compression Studio Tilt EQ (-6..+6 dB)
        wet = tiltHighShelf.processSample(tiltLowShelf.processSample(wet));

        // 7. Phase-coherent Parallel New York Blend + Level + -1.0 dBFS safety soft-clipper
        const float blended = softClipMinus1dBfs((dry * (1.0f - bld) + wet * bld) * lvl);
        monoSamples[i] = dry + wetGate * (blended - dry);
    }

    // Flush denormals
    fastPeakEnv   = flushDenormal(fastPeakEnv);
    rmsFastSq     = flushDenormal(rmsFastSq);
    rmsOptoSq     = flushDenormal(rmsOptoSq);
    grEnvDb       = flushDenormal(grEnvDb);
    optoMemoryDb  = flushDenormal(optoMemoryDb);
    autoRelCharge = flushDenormal(autoRelCharge);

    // Smooth real-time GR meter readout (0 to -20 dB) — instant attack, readable ballistics
    const float clampedGr = std::clamp(blockWorstGrDb, -20.0f, 0.0f);
    if (clampedGr < meterGrDb)
        meterGrDb = clampedGr;
    else
        meterGrDb = clampedGr + 0.78f * (meterGrDb - clampedGr);
    meterGrDb = flushDenormal(meterGrDb);

    state.compReductionDb.store(meterGrDb, std::memory_order_relaxed);
}

} // namespace worship
