#include "DSP/PitchSection.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
// Transparent soft-knee safety limiter: strictly linear (unity) below +/-0.85,
// smoothly approaching +/-0.98 ceiling so stacked polyphonic chords never digitally clip.
inline float softSafetyLimit(float x) noexcept
{
    constexpr float kKnee = 0.85f;
    constexpr float kHead = 0.13f;
    const float a = std::abs(x);
    if (a <= kKnee)
        return x;
    const float limited = kKnee + kHead * std::tanh((a - kKnee) / kHead);
    return (x >= 0.0f) ? limited : -limited;
}

}

void PitchSection::prepare(double sampleRate, int maxBlockSize)
{
    fs       = std::max(8000.0, sampleRate);
    maxBlock = std::max(64, maxBlockSize);

    dryScratch.assign(static_cast<size_t>(maxBlock), 0.0f);
    voiceScratch.assign(static_cast<size_t>(maxBlock), 0.0f);
    octaveBuffer.resize(static_cast<size_t>(maxBlock));
    octaves.prepare(fs);

    const double srScale = fs / 48000.0;
    const int whammyBlock       = std::max(384,  static_cast<int>(std::round(640.0  * srScale)));
    const int whammyBlockBal    = std::max(384,  static_cast<int>(std::round(512.0  * srScale)));
    const int whammyInterval    = std::max(96,   static_cast<int>(std::round(160.0  * srScale)));
    const int whammyIntervalBal = std::max(96,   static_cast<int>(std::round(160.0  * srScale)));

    whammyStretch.configure(1, whammyBlock, whammyInterval, false);
    whammyStretch.setTransposeSemitones(0.0f, 0.25f);
    whammyStretchBal.configure(1, whammyBlockBal, whammyIntervalBal, false);
    whammyStretchBal.setTransposeSemitones(0.0f, 0.25f);

    // Clickless 12 ms bypass crossfades + 10 ms zero-shift heel bypass crossfade
    octaveBypass.prepare(fs, 0.012);
    for (auto* control : { &directLevel, &subLevel, &deepLevel, &toneCoeff })
        control->reset(fs, 0.012);
    pogBypass.prepare(fs, 0.012);
    whammyBypass.prepare(fs, 0.012);
    whammyShiftFade.prepare(fs, 0.010);
    whammyShiftFade.reset(false);

    pogDrySmooth.reset(fs, 0.015);
    for (auto& level : pogLevel) level.reset(fs, 0.015);
    pogAllSmooth.reset(fs, 0.012);
    pogToneSmooth.reset(fs, 0.018);
    pogToneSmooth.setCurrentAndTargetValue(4500.0f);
    pogAttackSmooth.reset(fs, 0.020);
    pogAttackSmooth.setCurrentAndTargetValue(0.0f);
    pogTrimSmooth.reset(fs, 0.015);
    pogTrimSmooth.setCurrentAndTargetValue(1.0f);

    whammyPosSmooth.reset(fs, 0.018);
    whammyMixSmooth.reset(fs, 0.015);

    pogHp[0].setHighPass(fs, 19.0);
    pogHp[1].setHighPass(fs, 28.0);
    pogHp[2].setHighPass(fs, 80.0);
    pogHp[3].setHighPass(fs, 150.0);

    swellFastAtkC  = static_cast<float>(std::exp(-1.0 / (0.003 * fs)));
    swellFastRelC  = static_cast<float>(std::exp(-1.0 / (0.045 * fs)));
    swellSlowRelC  = static_cast<float>(std::exp(-1.0 / (0.280 * fs)));
    swellDownSlewC = static_cast<float>(std::exp(-1.0 / (0.004 * fs)));

    reset();
}

void PitchSection::reset() noexcept
{
    whammyStretch.reset();
    whammyStretchBal.reset();
    resetOctave();
    pogBypass.reset(true);
    pogWasBypassed = true;
    bankRunning = false;
    whammyWasBypassed     = true;
    whammyHeelBypassed    = true;
    whammyUsingBalanced   = false;
    pogCurrentlyActive    = false;
    whammyCurrentlyActive = false;
    whammyShiftingNow     = false;
    whammyShiftFade.reset(false);

    swellFastEnv    = 0.0f;
    swellPeak       = 0.0f;
    swellGain       = 1.0f;
    swellOutSmooth  = 1.0f;
    swellNoteActive = false;
}

float PitchSection::getPogVoiceLatencyMs() const noexcept
{
    return octaves.latencyMs();
}

float PitchSection::getWhammyLatencyMs() const noexcept
{
    if (!whammyShiftingNow)
        return 0.0f;
    const auto& st = whammyUsingBalanced ? whammyStretchBal : whammyStretch;
    const int samples = st.inputLatency() + st.outputLatency();
    return static_cast<float>((static_cast<double>(samples) / std::max(8000.0, fs)) * 1000.0);
}

float PitchSection::getWhammyMaxSemitones(WhammyMode mode) noexcept
{
    switch (mode)
    {
        case WhammyMode::Up1Oct:   return +12.0f;
        case WhammyMode::Up2Oct:   return +24.0f;
        case WhammyMode::Down1Oct: return -12.0f;
        case WhammyMode::Up5th:    return +7.0f;
        case WhammyMode::DiveBomb: return -24.0f;
        default:                   return +12.0f;
    }
}

float PitchSection::nextSwell(float dry, float attackMs) noexcept
{
    const float rect = std::abs(dry);
    const float coeff = rect > swellFastEnv ? swellFastAtkC : swellFastRelC;
    swellFastEnv = rect + coeff * (swellFastEnv - rect);
    // A peak hold with decay, not a slow average. A sustained note cannot
    // retrigger just because its swell has reached the top of its ramp.
    swellPeak = std::max(swellFastEnv, swellPeak * swellSlowRelC);
    if (swellCooldown > 0) --swellCooldown;
    if (swellFastEnv < 0.0006f)
        swellNoteActive = false;
    if (!swellNoteActive || swellFastEnv < swellPeak * 0.42f)
        swellArmed = true;

    if (attackMs <= 1.0f)
    {
        swellGain = 1.0f;
        swellArmed = false;
        swellNoteActive = swellFastEnv > 0.0006f;
    }
    else
    {
        const bool rise = swellFastEnv > 0.0015f && swellFastEnv > swellPeak * 0.75f;
        if (swellArmed && ((!swellNoteActive && swellFastEnv > 0.0015f)
                           || (swellCooldown == 0 && rise)))
        {
            swellGain = 0.0f;
            swellNoteActive = true;
            swellArmed = false;
            swellCooldown = int(0.105 * fs);
        }
        if (swellNoteActive)
            swellGain = std::min(1.0f, swellGain + 1000.0f / (float(fs) * attackMs));
        else
            swellGain *= swellFastRelC;
    }
    const float target = swellGain * swellGain * (3.0f - 2.0f * swellGain);
    swellOutSmooth = target + (target < swellOutSmooth ? swellDownSlewC : swellFastAtkC)
                            * (swellOutSmooth - target);
    return swellOutSmooth;
}

// Monophonic analogue-style divider. Count one positive crossing per cycle
// after suppressing upper harmonics, then shape both subvoices with the input envelope.
void PitchSection::processOctave(float* samples, int count, RigState& state) noexcept
{
    constexpr auto order = std::memory_order_relaxed;
    octaveBypass.setEngaged(state.octaveEnabled.load(order) && !state.autoProtectTripped.load(order));
    if (octaveBypass.isFullyBypassed())
    {
        divider = {};
        return;
    }

    const auto coefficient = [this](float hz)
    {
        return float(1.0 - std::exp(-juce::MathConstants<double>::twoPi * hz / fs));
    };
    const float track = coefficient(340), attack = coefficient(120);
    const float release = coefficient(5), highPass = coefficient(12);
    const float tone = std::clamp(state.octaveTone.load(order), 0.f, 1.f);
    toneCoeff.setTargetValue(coefficient(105 + 2000 * tone * tone));
    directLevel.setTargetValue(std::clamp(state.octaveDry.load(order), 0.f, 1.f));
    subLevel.setTargetValue(std::clamp(state.octaveSub.load(order), 0.f, 1.f));
    deepLevel.setTargetValue(std::clamp(state.octaveSub2.load(order), 0.f, 1.f));

    auto& d = divider;
    for (int i = 0; i < count; ++i)
    {
        const float input = samples[i];
        d.low += track * (input - d.low);
        d.fundamental += track * (d.low - d.fundamental);
        const float delta = std::abs(d.fundamental) - d.envelope;
        d.envelope += (delta > 0 ? attack : release) * delta;
        const float threshold = std::max(0.00015f, 0.32f * d.envelope);
        if (d.fundamental < -threshold) d.armed = true;
        if (d.armed && d.fundamental > threshold)
        {
            ++d.phase;
            d.armed = false;
        }
        const float voices = ((d.phase & 1u) ? 1.f : -1.f) * subLevel.getNextValue()
                           + ((d.phase & 2u) ? 1.f : -1.f) * deepLevel.getNextValue();
        d.wet += toneCoeff.getNextValue() * (voices * d.envelope - d.wet);
        d.dc += highPass * (d.wet - d.dc);
        const float mix = input * directLevel.getNextValue() + d.wet - d.dc;
        samples[i] = input + octaveBypass.getNextWetGain() * (softSafetyLimit(mix) - input);
    }
}

void PitchSection::processPog(float* monoSamples, int numSamples, RigState& state) noexcept
{
    if (!monoSamples || numSamples <= 0) return;
    constexpr auto relaxed = std::memory_order_relaxed;
    const bool enabled = state.pogEnabled.load(relaxed) && !state.autoProtectTripped.load(relaxed);
    if (pogWasBypassed && !enabled) pogBypass.reset(false);
    pogBypass.setEngaged(enabled);
    if (pogBypass.isFullyBypassed())
    {
        markPogSleeping();
        return;
    }

    const float dry = std::clamp(state.pogDry.load(relaxed), 0.0f, 1.0f);
    const float tone = std::clamp(state.pogToneHz.load(relaxed), 800.0f, 14000.0f);
    const float attack = std::clamp(state.pogAttackMs.load(relaxed), 0.0f, 800.0f);
    const float all = state.pogSwellAll.load(relaxed) ? 1.0f : 0.0f;
    const float cents = std::clamp(state.pogDetune.load(relaxed), 0.0f, 15.0f);
    const bool balanced = state.audioQualityMode.load(relaxed) == int(AudioQualityMode::Balanced);
    const PolyOctave::Frame levels { state.pogSub2Oct.load(relaxed), state.pogSubOct.load(relaxed),
                                    state.pogOctUp.load(relaxed), state.pogOct2Up.load(relaxed) };
    constexpr PolyOctave::Frame weight { 0.58f, 0.81f, 0.74f, 0.49f };
    std::array<bool, 4> active {};
    bool any = false;
    float energy = dry * dry;
    const auto set = [this](auto& smoother, float target)
    {
        if (pogWasBypassed) smoother.setCurrentAndTargetValue(target);
        else smoother.setTargetValue(target);
    };
    for (size_t v = 0; v < 4; ++v)
    {
        const float level = std::clamp(levels[v], 0.0f, 1.0f) * weight[v];
        energy += level * level;
        set(pogLevel[v], level);
        active[v] = level > 0 || pogLevel[v].isSmoothing();
        any |= active[v];
    }
    set(pogTrimSmooth, 1.0f / std::sqrt(std::max(1.0f, energy)));
    set(pogDrySmooth, dry);
    set(pogToneSmooth, tone);
    set(pogAttackSmooth, attack);
    set(pogAllSmooth, all);
    if (pogWasBypassed)
    {
        pogWasBypassed = false;
        swellFastEnv = swellPeak = 0;
        swellGain = swellOutSmooth = attack > 1.0f ? 0.0f : 1.0f;
        swellNoteActive = false;
        swellArmed = true;
        swellCooldown = 0;
        bankRunning = false;
    }
    if (any && !bankRunning)
    {
        octaves.reset();
        for (auto& filter : pogHp) filter.reset();
        for (auto& filter : pogLp) filter.reset();
        lastAppliedToneHz = -1;
    }
    bankRunning = any;
    pogCurrentlyActive = any || dry != 1 || pogDrySmooth.isSmoothing() || pogTrimSmooth.isSmoothing()
                         || ((all > 0 || pogAllSmooth.isSmoothing()) && (attack > 1 || swellOutSmooth < 0.9999f));
    if (!pogCurrentlyActive)
    {
        pogBypass.skip(numSamples);
        pogToneSmooth.skip(numSamples);
        pogAttackSmooth.skip(numSamples);
        pogAllSmooth.skip(numSamples);
        return;
    }

    while (numSamples > 0)
    {
        const int n = std::min(numSamples, maxBlock);
        if (any) octaves.process(monoSamples, octaveBuffer.data(), n, balanced, cents, active);
        for (int i = 0; i < n; ++i)
        {
            const float input = monoSamples[i];
            const float currentTone = pogToneSmooth.getNextValue();
            const float env = nextSwell(input, pogAttackSmooth.getNextValue());
            const float dryGain = pogDrySmooth.getNextValue() * (1 + pogAllSmooth.getNextValue() * (env - 1));
            float wet = 0;
            if (any)
            {
                if (std::abs(currentTone - lastAppliedToneHz) > currentTone * 0.015f
                    || (!pogToneSmooth.isSmoothing() && currentTone != lastAppliedToneHz))
                {
                    pogLp[0].setLowPass(fs, 280 + currentTone * 0.07, 0.68);
                    pogLp[1].setLowPass(fs, 700 + currentTone * 0.17, 0.71);
                    pogLp[2].setLowPass(fs, currentTone, 0.72);
                    pogLp[3].setLowPass(fs, currentTone * 0.70, 0.66);
                    lastAppliedToneHz = currentTone;
                }
                for (size_t v = 0; v < 4; ++v)
                {
                    const float voice = pogLp[v].processSample(pogHp[v].processSample(octaveBuffer[i][v]));
                    wet += voice * pogLevel[v].getNextValue();
                }
            }
            const float mixed = (input * dryGain + wet * env) * pogTrimSmooth.getNextValue();
            const float result = any ? softSafetyLimit(mixed) : mixed;
            monoSamples[i] = input + pogBypass.getNextWetGain() * (result - input);
        }
        monoSamples += n;
        numSamples -= n;
    }
}

void PitchSection::processWhammy(float* monoSamples, int numSamples, RigState& state) noexcept
{
    const auto  mode    = static_cast<WhammyMode>(std::clamp(state.whammyMode.load(std::memory_order_relaxed), 0, 4));
    const float maxSemi = getWhammyMaxSemitones(mode);
    const float pos     = std::clamp(state.whammyPosition.load(std::memory_order_relaxed), 0.0f, 1.0f);

    const bool autoProtect = state.autoProtectTripped.load(std::memory_order_relaxed);
    const bool enabled = state.whammyEnabled.load(std::memory_order_relaxed) && !autoProtect;
    whammyBypass.setEngaged(enabled);

    // CRITICAL ZERO-LATENCY BYPASS: 0 samples latency, 0% pitch-shifter CPU
    if (whammyBypass.isFullyBypassed())
    {
        whammyWasBypassed     = true;
        whammyHeelBypassed    = true;
        whammyCurrentlyActive = false;
        whammyShiftingNow     = false;
        whammyShiftFade.reset(false);
        whammyPosSmooth.setCurrentAndTargetValue(pos);
        state.whammySemitones.store(pos * maxSemi, std::memory_order_relaxed);
        return;
    }

    const int n = std::min(numSamples, maxBlock);
    const float mix = std::clamp(state.whammyMix.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float targetSemi = pos * maxSemi;
    const float curSmoothSemi = whammyPosSmooth.getCurrentValue() * maxSemi;

    // SMART ZERO-SHIFT HEEL BYPASS:
    // When Whammy is ON but Treadle is parked at 0% (+0.0 st) or Mix == 0%,
    // smoothly crossfade to 0-latency dry passthrough (0.0 ms added latency, 0% FFT CPU)!
    const bool wantShift = whammyHeelBypassed
        ? (std::abs(targetSemi) >= 0.05f && mix >= 0.005f)
        : (std::abs(targetSemi) >= 0.02f || std::abs(curSmoothSemi) >= 0.03f) && (mix >= 0.005f);
    whammyShiftFade.setEngaged(wantShift);

    if (whammyShiftFade.isFullyBypassed())
    {
        whammyHeelBypassed    = true;
        whammyCurrentlyActive = false;
        whammyShiftingNow     = false;
        whammyBypass.skip(n);
        whammyPosSmooth.setCurrentAndTargetValue(pos);
        whammyMixSmooth.setCurrentAndTargetValue(mix);
        state.whammySemitones.store(targetSemi, std::memory_order_relaxed);
        return;
    }

    whammyCurrentlyActive = true;
    whammyShiftingNow     = true;
    const bool wantBalanced = (state.audioQualityMode.load(std::memory_order_relaxed) == static_cast<int>(AudioQualityMode::Balanced));
    auto& activeWhammy = wantBalanced ? whammyStretchBal : whammyStretch;

    if (whammyWasBypassed || whammyHeelBypassed || wantBalanced != whammyUsingBalanced)
    {
        whammyWasBypassed   = false;
        whammyHeelBypassed  = false;
        whammyUsingBalanced = wantBalanced;
        activeWhammy.reset();
    }

    juce::FloatVectorOperations::copy(dryScratch.data(), monoSamples, n);

    whammyPosSmooth.setTargetValue(pos);
    whammyMixSmooth.setTargetValue(mix);

    // Sub-block updates (64 samples = 1.33 ms @ 48 kHz) make expression/wheel sweeps liquid smooth
    constexpr int kSubBlock = 64;
    int offset = 0;
    float lastSemitones = targetSemi;
    while (offset < n)
    {
        const int sub = std::min(n - offset, kSubBlock);
        const float smoothPos = whammyPosSmooth.skip(sub);
        lastSemitones = smoothPos * maxSemi;

        activeWhammy.setTransposeSemitones(lastSemitones, 0.25f);

        float* inArr[1]  = { dryScratch.data() + offset };
        float* outArr[1] = { voiceScratch.data() + offset };
        activeWhammy.process(inArr, sub, outArr, sub);

        offset += sub;
    }

    state.whammySemitones.store(lastSemitones, std::memory_order_relaxed);

    for (int i = 0; i < n; ++i)
    {
        const float dry       = dryScratch[static_cast<size_t>(i)];
        const float wetSig    = voiceScratch[static_cast<size_t>(i)];
        const float m         = whammyMixSmooth.getNextValue();
        const float shiftWet  = whammyShiftFade.getNextWetGain();
        const float bypassWet = whammyBypass.getNextWetGain();
        const float effWet    = m * shiftWet * bypassWet;
        monoSamples[i] = dry + effWet * (wetSig - dry);
    }
}

void PitchSection::process(float* monoSamples, int numSamples, RigState& state) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    processPog(monoSamples, numSamples, state);
    processOctave(monoSamples, numSamples, state);
    processWhammy(monoSamples, numSamples, state);
}

} // namespace worship
