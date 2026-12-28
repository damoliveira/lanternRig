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
        ? (-24.0f + (n * 2.0f) * 24.0f)
        : ((n - 0.5f) * 2.0f * maxBoostDb);
    return juce::Decibels::decibelsToGain(db);
}

inline bool isSlotEnabled(int slotIdx, const RigState& state) noexcept
{
    return (slotIdx == DriveSection::kOdSlot1)
        ? state.bbEnabled.load(std::memory_order_relaxed)
        : state.ts8Enabled.load(std::memory_order_relaxed);
}

inline int getSlotModel(int slotIdx, const RigState& state) noexcept
{
    const int raw = (slotIdx == DriveSection::kOdSlot1)
        ? state.od1Model.load(std::memory_order_relaxed)
        : state.od2Model.load(std::memory_order_relaxed);
    return std::clamp(raw, 0, lastOdModel);
}
} // namespace

// =============================================================================
// OdSlotDsp Helpers
// =============================================================================
void DriveSection::OdSlotDsp::init(double baseFs, int maxBlk)
{
    os4x.initProcessing(static_cast<size_t>(maxBlk));
    os4x.reset();
    os2x.initProcessing(static_cast<size_t>(maxBlk));
    os2x.reset();

    ts8DriveSmooth.reset(baseFs, 0.015);
    ts8ToneSmooth.reset(baseFs, 0.015);
    ts8LevelSmooth.reset(baseFs, 0.015);

    bbGainSmooth.reset(baseFs, 0.015);
    bbVolSmooth.reset(baseFs, 0.015);
    bbBassSmooth.reset(baseFs, 0.015);
    bbTrebleSmooth.reset(baseFs, 0.015);
}

void DriveSection::OdSlotDsp::reconfigureOs(double newOsFs) noexcept
{
    if (lastModel >= int(OdModel::Klon)) configureVoice(OdModel(lastModel), newOsFs);
    bypass.prepare(newOsFs, 0.008);

    ts8LowTight.setHighPass(newOsFs, 110.0, 0.7071);
    ts8PreHpf.setHighPass(newOsFs, 720.0, 0.7071);
    ts8PreLpf.setCutoff(newOsFs, 4500.0);
    ts8MidBody.setPeak(newOsFs, 720.0, 0.72, 2.0);
    ts8PostDc.setHighPass(newOsFs, 28.0, 0.7071);

    bbInputHpf.setHighPass(newOsFs, 65.0, 0.7071);
    bbPostDc.setHighPass(newOsFs, 22.0, 0.7071);
    bbSmoothAir.setCutoff(newOsFs, 10000.0);

    cachedTs8Tone  = -1.0f;
    cachedBbBass   = -99.0f;
    cachedBbTreble = -99.0f;
}

void DriveSection::OdSlotDsp::resetFilters() noexcept
{
    os4x.reset();
    os2x.reset();
    runningNow = false;
    lastModel  = -1;
    lastWet = switchFrom = switchMix = 0;

    ts8LowTight.reset();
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

void DriveSection::OdSlotDsp::configureVoice(OdModel model, double rate) noexcept
{
    struct Colour { float splitHz, stageHz, contourHz, airHz, midHz, q, db; };
    static constexpr Colour profiles[] {
        {360, 6000, 1800, 8600, 950, .76f,  2.7f}, // Klon
        {210, 7500, 3200, 9800, 580, .65f,  -.6f}, // Timmy
        {180, 4600, 2500, 7200, 1450,.78f,  1.6f}, // Morning Glory
        {260, 5800, 1800, 6500, 520, .79f,  1.4f}, // OCD
        {640, 4400, 2700, 5200, 1250,.88f,  3.0f}, // RAT
        {125, 3100, 1300, 5100, 860, .70f, -6.5f}, // Big Muff
        {100, 4100, 1900, 6000, 460, .80f,  2.2f}, // Fuzz Face
        {175, 8800, 3400,12000, 290, .67f,  1.6f}  // EP Booster
    };
    static_assert(std::size(profiles)==lastOdModel-int(OdModel::Klon)+1);
    const auto& c=profiles[int(model)-int(OdModel::Klon)];
    split.setCutoff(rate,c.splitHz);
    interstage.setCutoff(rate,c.stageHz);
    contour.setCutoff(rate,c.contourHz);
    air.setCutoff(rate,c.airHz);
    body.setPeak(rate,c.midHz,c.q,c.db);
    split.reset();
    interstage.reset();
    contour.reset();
    air.reset();
    body.reset();
    firstClip={};
    secondClip={};
}

float DriveSection::OdSlotDsp::voice(OdModel model, float x, float gain, float attack, float release) noexcept
{
    const float low=split.processSample(x);
    const float high=x-low;
    const float d=gain*gain;
    switch (model)
    {
        case OdModel::Klon:
        {
            // Parallel full-range path and a gain-dependent mid-forward branch.
            const float band=interstage.processSample(high+.21f*low);
            const float wet=.16f*fastTanh(band*(5.f+28.f*gain));
            return (x*(.97f-.73f*gain) + wet*(.19f+.82f*gain))/(1.f+.94f*gain);
        }
        case OdModel::Timmy:
        {
            const float tight=x-.56f*gain*low;
            const float pre=1.f+11.f*d;
            const float clipped=bbDynamicClip(pre*tight,.015f);
            return interstage.processSample(clipped)*((1.f+.72f*d)/pre);
        }
        case OdModel::MorningGlory:
        {
            const float pre=1.2f+9.f*gain;
            const float first=bbDynamicClip((x-.28f*low)*pre,.095f);
            const float second=fastTanh(1.55f*interstage.processSample(first));
            return .20f*x+second*((.39f+.60f*gain)/pre);
        }
        case OdModel::Ocd:
        {
            const float stage=interstage.processSample((x-.32f*low)*(1.6f+23.f*d));
            const float knee=stage>0 ? .84f : 1.12f;
            const float u=stage/knee;
            const float u2=u*u;
            return knee*u/std::sqrt(std::sqrt(1.f+u2*u2)) * (.118f+.48f/(1.f+28.f*gain));
        }
        case OdModel::Rat:
        {
            const float stage=interstage.processSample((high+.22f*low)*(3.5f+105.f*d));
            const float clipped=firstClip.process(1.9f*stage);
            return contour.processSample(clipped)*(.0924f+.07f/(1.f+16.f*gain));
        }
        case OdModel::Muff:
        {
            const float first=firstClip.process((x-.15f*low)*(2.f+35.f*d));
            const float second=secondClip.process(interstage.processSample(first)*(1.8f+4.f*gain));
            const float bass=contour.processSample(second);
            return .1335f*(bass+.71f*(second-bass));
        }
        case OdModel::FuzzFace:
        {
            // Envelope-dependent bias and gain allow softer picking to clean up.
            const float a=std::abs(x);
            bbDynEnv=a+(a>bbDynEnv ? attack : release)*(bbDynEnv-a);
            const float sag=std::min(1.f,bbDynEnv*5.f);
            const float front=bbDynamicClip((x-.2f*low)*(1.5f+23.f*d),-.13f*sag);
            const float v=interstage.processSample(front)*(1.f+gain*(1.f+4.f*sag));
            return (.083f+.25f/(1.f+80.f*gain))*fastTanh(v*(v>0 ? 1.3f : .82f));
        }
        case OdModel::EpBoost:
        {
            const float thick=x+.2f*low;
            const float pre=1.f+2.5f*gain;
            return bbDynamicClip(thick*pre,.11f)*(.83f/pre);
        }
        default: return x;
    }
}

void DriveSection::OdSlotDsp::updateTs8FiltersIfNeeded(double activeOsFs, float smoothTone) noexcept
{
    const float tone = std::clamp(smoothTone, 0.0f, 1.0f);
    if (std::abs(tone - cachedTs8Tone) > 1.0e-4f)
    {
        // Authentic TS808/TS9 Tone sweep: 900 Hz (0%) -> ~2225 Hz (50% neutral) -> 5500 Hz (100%)
        const double cutoffHz = 900.0 * std::pow(5500.0 / 900.0, static_cast<double>(tone));
        ts8ToneLpf.setCutoff(activeOsFs, cutoffHz);
        const double tiltDb = (static_cast<double>(tone) - 0.5) * 3.0;
        ts8ToneTilt.setHighShelf(activeOsFs, 2200.0, tiltDb, 0.7071);
        cachedTs8Tone = tone;
    }
}

void DriveSection::OdSlotDsp::updateBbFiltersIfNeeded(double activeOsFs, float smoothBassDb, float smoothTrebleDb) noexcept
{
    const float bassDb   = std::clamp(smoothBassDb, -15.0f, 15.0f);
    const float trebleDb = std::clamp(smoothTrebleDb, -15.0f, 15.0f);

    if (std::abs(bassDb - cachedBbBass) > 1.0e-3f)
    {
        if (std::abs(bassDb) < 0.02f)
            bbActiveBass.setBypass();
        else
            bbActiveBass.setLowShelf(activeOsFs, 110.0, static_cast<double>(bassDb), 0.7071);
        cachedBbBass = bassDb;
    }
    if (std::abs(trebleDb - cachedBbTreble) > 1.0e-3f)
    {
        if (std::abs(trebleDb) < 0.02f)
            bbActiveTreble.setBypass();
        else
            bbActiveTreble.setHighShelf(activeOsFs, 2800.0, static_cast<double>(trebleDb), 0.7071);
        cachedBbTreble = trebleDb;
    }
}

// =============================================================================
// DriveSection
// =============================================================================
void DriveSection::prepare(double sampleRate, int maxBlockSize)
{
    fs       = std::max(8000.0, sampleRate);
    maxBlock = std::max(64, maxBlockSize);

    for (auto& slot : odSlots)
        slot.init(fs, maxBlock);

    baseDryScratch.assign(static_cast<size_t>(maxBlock), 0.0f);
    pedalDryScratch.assign(static_cast<size_t>(maxBlock * 4 + 32), 0.0f);

    sectionBypass.prepare(fs, 0.008);

    orderSwapFade.reset(fs, 0.015);
    orderSwapFade.setCurrentAndTargetValue(1.0f);
    switchTailDecayCoeff = static_cast<float>(std::exp(-1.0 / (0.005 * fs)));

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

    for (auto& slot : odSlots)
        slot.reconfigureOs(osFs);

    bbEnvAtkCoeff = static_cast<float>(std::exp(-1.0 / (0.004 * osFs)));
    bbEnvRelCoeff = static_cast<float>(std::exp(-1.0 / (0.060 * osFs)));
}

void DriveSection::reset() noexcept
{
    for (auto& slot : odSlots)
        slot.resetFilters();
    currentlyActive = false;
}

void DriveSection::processSlotOversampled(OdSlotDsp& slot, int slotIdx, float* os, int osSamples,
                                          int baseSamples, const RigState& state) noexcept
{
    if (slot.bypass.isFullyBypassed())
        return;

    const int model = getSlotModel(slotIdx, state);
    if (model != slot.lastModel)
    {
        if (slot.lastModel>=0 && (model>=int(OdModel::Klon) || slot.lastModel>=int(OdModel::Klon)))
        {
            slot.switchFrom=slot.lastWet;
            slot.switchMix=1.f;
        }
        if (model>=int(OdModel::Klon)) slot.configureVoice(OdModel(model),osFs);
        slot.lastModel = model;
        slot.ts8LowTight.reset();
        slot.ts8PreHpf.reset();
        slot.ts8PreLpf.reset();
        slot.ts8MidBody.reset();
        slot.ts8PostDc.reset();
        slot.ts8ToneLpf.reset();
        slot.ts8ToneTilt.reset();
        slot.bbInputHpf.reset();
        slot.bbPostDc.reset();
        slot.bbActiveBass.reset();
        slot.bbActiveTreble.reset();
        slot.bbSmoothAir.reset();
        slot.bbDynEnv = 0.0f;
    }

    const bool needMix = !slot.bypass.isFullyEngaged();
    if (needMix)
    {
        const int copyN = std::min(osSamples, static_cast<int>(pedalDryScratch.size()));
        juce::FloatVectorOperations::copy(pedalDryScratch.data(), os, copyN);
    }

    const float invN = 1.0f / static_cast<float>(std::max(1, osSamples));

    if (model == static_cast<int>(OdModel::Ts8))
    {
        const float driveT = (slotIdx == kOdSlot2)
            ? state.ts8Drive.load(std::memory_order_relaxed)
            : state.od1Ts8Drive.load(std::memory_order_relaxed);
        const float toneT = (slotIdx == kOdSlot2)
            ? state.ts8Tone.load(std::memory_order_relaxed)
            : state.od1Ts8Tone.load(std::memory_order_relaxed);
        const float levelT = (slotIdx == kOdSlot2)
            ? state.ts8Level.load(std::memory_order_relaxed)
            : state.od1Ts8Level.load(std::memory_order_relaxed);

        slot.ts8DriveSmooth.setTargetValue(std::clamp(driveT, 0.0f, 1.0f));
        slot.ts8ToneSmooth.setTargetValue(std::clamp(toneT, 0.0f, 1.0f));
        slot.ts8LevelSmooth.setTargetValue(std::clamp(levelT, 0.0f, 1.0f));

        const float driveStart = slot.ts8DriveSmooth.getCurrentValue();
        const float driveEnd   = slot.ts8DriveSmooth.skip(baseSamples);
        const float levelStart = slot.ts8LevelSmooth.getCurrentValue();
        const float levelEnd   = slot.ts8LevelSmooth.skip(baseSamples);
        const float toneVal    = slot.ts8ToneSmooth.skip(baseSamples);

        slot.updateTs8FiltersIfNeeded(osFs, toneVal);

        // Authentic TS808/TS9 gain staging:
        // - DRIVE = 0%: zero artificial clipping grit, pure tight mid-focused clean boost!
        // - LEVEL = 50%: true unity (0 dB); LEVEL = 100%: musical +8.5 dB amp-pushing boost (never +24 dB!).
        const float clipStart    = 1.0f + std::pow(driveStart, 1.75f) * 17.0f;
        const float clipEnd      = 1.0f + std::pow(driveEnd,   1.75f) * 17.0f;
        const float wetMixStart  = 0.18f + 0.64f * driveStart;
        const float wetMixEnd    = 0.18f + 0.64f * driveEnd;
        const float normStart    = 1.0f / (1.0f + 0.52f * driveStart + 0.18f);
        const float normEnd      = 1.0f / (1.0f + 0.52f * driveEnd   + 0.18f);
        const float outStart     = mapPedalLevelToLinear(levelStart, 8.5f);
        const float outEnd       = mapPedalLevelToLinear(levelEnd,   8.5f);

        for (int i = 0; i < osSamples; ++i)
        {
            const float t        = static_cast<float>(i) * invN;
            const float clipGain = clipStart   + t * (clipEnd   - clipStart);
            const float wetMix   = wetMixStart + t * (wetMixEnd - wetMixStart);
            const float normG    = normStart   + t * (normEnd   - normStart);
            const float outGain  = outStart    + t * (outEnd    - outStart);

            const float xClean = slot.ts8LowTight.processSample(os[i]);
            const float xBand  = slot.ts8PreLpf.processSample(slot.ts8PreHpf.processSample(xClean));
            // At Drive = 0%, xBand * 1.0 stays strictly in the linear region -> clean mid-boost!
            float y = (xClean + ts8SiliconClip(xBand * clipGain) * wetMix) * normG;

            y = slot.ts8MidBody.processSample(y);
            y = slot.ts8PostDc.processSample(y);
            y = slot.ts8ToneLpf.processSample(y);
            y = slot.ts8ToneTilt.processSample(y);

            os[i] = y * outGain;
        }
    }
    else
    {
        const float gainT = (slotIdx == kOdSlot1)
            ? state.bbGain.load(std::memory_order_relaxed)
            : state.od2BbGain.load(std::memory_order_relaxed);
        const float volT = (slotIdx == kOdSlot1)
            ? state.bbVolume.load(std::memory_order_relaxed)
            : state.od2BbVolume.load(std::memory_order_relaxed);
        const float bassT = (slotIdx == kOdSlot1)
            ? state.bbBassDb.load(std::memory_order_relaxed)
            : state.od2BbBassDb.load(std::memory_order_relaxed);
        const float trebT = (slotIdx == kOdSlot1)
            ? state.bbTrebleDb.load(std::memory_order_relaxed)
            : state.od2BbTrebleDb.load(std::memory_order_relaxed);

        slot.bbGainSmooth.setTargetValue(std::clamp(gainT, 0.0f, 1.0f));
        slot.bbVolSmooth.setTargetValue(std::clamp(volT, 0.0f, 1.0f));
        slot.bbBassSmooth.setTargetValue(std::clamp(bassT, -15.0f, 15.0f));
        slot.bbTrebleSmooth.setTargetValue(std::clamp(trebT, -15.0f, 15.0f));

        const float gainStart = slot.bbGainSmooth.getCurrentValue();
        const float gainEnd   = slot.bbGainSmooth.skip(baseSamples);
        const float volStart  = slot.bbVolSmooth.getCurrentValue();
        const float volEnd    = slot.bbVolSmooth.skip(baseSamples);
        const float bassVal   = slot.bbBassSmooth.skip(baseSamples);
        const float trebVal   = slot.bbTrebleSmooth.skip(baseSamples);

        slot.updateBbFiltersIfNeeded(osFs, bassVal, trebVal);

        if (model>=int(OdModel::Klon))
        {
            const float start=mapPedalLevelToLinear(volStart,12.f);
            const float end=mapPedalLevelToLinear(volEnd,12.f);
            for (int i=0;i<osSamples;++i)
            {
                const float t=float(i)*invN;
                const float x=slot.bbInputHpf.processSample(os[i]);
                float y=slot.voice(OdModel(model),x,gainStart+t*(gainEnd-gainStart),bbEnvAtkCoeff,bbEnvRelCoeff);
                y=slot.body.processSample(slot.bbPostDc.processSample(y));
                y=slot.bbActiveTreble.processSample(slot.bbActiveBass.processSample(y));
                os[i]=slot.air.processSample(y)*(start+t*(end-start));
            }
            slot.bbDynEnv=flushDenormal(slot.bbDynEnv);
        }
        else
        {
            // Authentic Xotic BB Preamp gain staging:
            // - GAIN = 0%: transparent clean boost; GAIN = 50%: warm stage 1-2 breakup (cleans up on guitar vol);
            // - Gain-compensated clipper trim so VOL = 50% stays true unity (0 dB) across the entire Gain sweep,
            //   and VOL = 100% provides a clean, musical +12 dB boost without overloading the next stage.
            const float preStart  = 1.0f + std::pow(gainStart, 1.85f) * 16.0f;
            const float preEnd    = 1.0f + std::pow(gainEnd,   1.85f) * 16.0f;
            const float trimStart = 1.0f / (1.0f + 1.35f * std::pow(gainStart, 1.15f));
            const float trimEnd   = 1.0f / (1.0f + 1.35f * std::pow(gainEnd,   1.15f));
            const float outStart  = mapPedalLevelToLinear(volStart, 12.0f);
            const float outEnd    = mapPedalLevelToLinear(volEnd,   12.0f);

            for (int i = 0; i < osSamples; ++i)
            {
                const float t       = static_cast<float>(i) * invN;
                const float gain    = gainStart + t * (gainEnd - gainStart);
                const float preGain = preStart  + t * (preEnd  - preStart);
                const float trimG   = trimStart + t * (trimEnd - trimStart);
                const float outGain = outStart  + t * (outEnd  - outStart);

                float x = slot.bbInputHpf.processSample(os[i]);

                const float absX = std::abs(x);
                const float ec   = (absX > slot.bbDynEnv) ? bbEnvAtkCoeff : bbEnvRelCoeff;
                slot.bbDynEnv = absX + ec * (slot.bbDynEnv - absX);
                const float dynComp = 1.0f / (1.0f + 0.18f * gain * slot.bbDynEnv);
                const float dynBias = 0.020f + std::min(slot.bbDynEnv * 0.06f, 0.05f);

                x = bbDynamicClip(x * preGain * dynComp, dynBias) * trimG;
                x = slot.bbPostDc.processSample(x);
                x = slot.bbActiveBass.processSample(x);
                x = slot.bbActiveTreble.processSample(x);
                x = slot.bbSmoothAir.processSample(x);

                os[i] = x * outGain;
            }
            slot.bbDynEnv = flushDenormal(slot.bbDynEnv);
        }
    }

    if (slot.switchMix>0.f)
    {
        const float step=float(1./(.004*osFs));
        for (int i=0;i<osSamples && slot.switchMix>0.f;++i)
        {
            os[i]+=slot.switchMix*(slot.switchFrom-os[i]);
            slot.switchMix=std::max(0.f,slot.switchMix-step);
        }
    }
    if (osSamples>0) slot.lastWet=os[osSamples-1];

    if (needMix)
    {
        for (int i = 0; i < osSamples; ++i)
        {
            const float wet = slot.bypass.getNextWetGain();
            os[i] = pedalDryScratch[static_cast<size_t>(i)] + wet * (os[i] - pedalDryScratch[static_cast<size_t>(i)]);
        }
    }
    else
    {
        slot.bypass.skip(osSamples);
    }
}

void DriveSection::process(float* monoSamples, int numSamples, RigState& state) noexcept
{
    processStackedPair(monoSamples, numSamples, state, state.driveOrderBbFirst.load(std::memory_order_relaxed));
}

void DriveSection::processStackedOdPair(float* monoSamples, int numSamples, RigState& state,
                                        int firstSlotIdx, int secondSlotIdx) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const int s1 = std::clamp(firstSlotIdx, 0, 1);
    const int s2 = std::clamp(secondSlotIdx, 0, 1);

    const bool on1 = isSlotEnabled(s1, state);
    const bool on2 = isSlotEnabled(s2, state);

    auto& slot1 = odSlots[static_cast<size_t>(s1)];
    auto& slot2 = odSlots[static_cast<size_t>(s2)];

    sectionBypass.setEngaged(on1 || on2);
    slot1.bypass.setEngaged(on1);
    slot2.bypass.setEngaged(on2);

    // 0% CPU sleep & 0 latency when BOTH OD slots are bypassed
    if (sectionBypass.isFullyBypassed())
    {
        currentlyActive  = false;
        slot1.runningNow = false;
        slot2.runningNow = false;
        lastOutSample = monoSamples[numSamples - 1];
        return;
    }

    currentlyActive  = true;
    slot1.runningNow = !slot1.bypass.isFullyBypassed();
    slot2.runningNow = !slot2.bypass.isFullyBypassed();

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

    const bool firstIs0 = (s1 == kOdSlot1);
    if (firstIs0 != lastFirstWasSlot0)
    {
        lastFirstWasSlot0 = firstIs0;
        switchTailSample = lastOutSample;
        orderSwapFade.setCurrentAndTargetValue(0.0f);
        orderSwapFade.setTargetValue(1.0f);
    }

    // Single shared oversampling pass for zero inter-pedal aliasing!
    float* chPtrs[1] = { monoSamples };
    juce::dsp::AudioBlock<float> baseBlock(chPtrs, 1, static_cast<size_t>(n));
    auto& activeOs = (activeOsFactor == 2) ? odSlots[0].os2x : odSlots[0].os4x;
    auto osBlock   = activeOs.processSamplesUp(baseBlock);

    float* osPtr    = osBlock.getChannelPointer(0);
    const int osLen = static_cast<int>(osBlock.getNumSamples());

    processSlotOversampled(slot1, s1, osPtr, osLen, n, state);
    processSlotOversampled(slot2, s2, osPtr, osLen, n, state);

    activeOs.processSamplesDown(baseBlock);

    if (orderSwapFade.isSmoothing())
    {
        for (int i = 0; i < n; ++i)
        {
            const float f = orderSwapFade.getNextValue();
            switchTailSample *= switchTailDecayCoeff;
            monoSamples[i] = switchTailSample * (1.0f - f) + monoSamples[i] * f;
        }
    }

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

    lastOutSample    = monoSamples[n - 1];
    switchTailSample = flushDenormal(switchTailSample);
}

void DriveSection::processOdSlot(int slotIdx, float* monoSamples, int numSamples, RigState& state) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const int sIdx = std::clamp(slotIdx, 0, 1);
    auto& slot = odSlots[static_cast<size_t>(sIdx)];
    const bool on = isSlotEnabled(sIdx, state);
    slot.bypass.setEngaged(on);

    // 0% CPU sleep when bypassed
    if (slot.bypass.isFullyBypassed())
    {
        slot.runningNow = false;
        currentlyActive = odSlots[0].runningNow || odSlots[1].runningNow;
        return;
    }

    slot.runningNow = true;
    currentlyActive = true;

    const bool useBalanced = (state.audioQualityMode.load(std::memory_order_relaxed) == static_cast<int>(AudioQualityMode::Balanced))
                          || state.autoProtectTripped.load(std::memory_order_relaxed);
    const int targetFactor = useBalanced ? 2 : 4;
    if (targetFactor != activeOsFactor)
        reconfigureOversampledRates(targetFactor);

    const int n = std::min(numSamples, maxBlock);
    float* chPtrs[1] = { monoSamples };
    juce::dsp::AudioBlock<float> baseBlock(chPtrs, 1, static_cast<size_t>(n));
    auto& activeOs = (activeOsFactor == 2) ? slot.os2x : slot.os4x;
    auto osBlock   = activeOs.processSamplesUp(baseBlock);

    processSlotOversampled(slot, sIdx, osBlock.getChannelPointer(0), static_cast<int>(osBlock.getNumSamples()), n, state);

    activeOs.processSamplesDown(baseBlock);
}

} // namespace worship
