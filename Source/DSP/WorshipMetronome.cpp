#include "DSP/WorshipMetronome.h"
#include <algorithm>
#include <cmath>

namespace worship
{

int WorshipMetronome::getBeatsPerBar(MetroTimeSig sig) noexcept
{
    switch (sig)
    {
        case MetroTimeSig::ThreeFour: return 3;
        case MetroTimeSig::SixEight:  return 6;
        case MetroTimeSig::TwoFour:   return 2;
        default:                      return 4;
    }
}

void WorshipMetronome::prepare(double sampleRate, int /*maxBlockSize*/) noexcept
{
    fs = std::max(8000.0, sampleRate);
    volSmooth.reset(fs, 0.015);
    volSmooth.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(-8.0f));
    reset();
}

void WorshipMetronome::reset() noexcept
{
    beatPhase     = 0.0;
    subPhase      = 0.0;
    beatSubStep   = 0;
    beatIndex     = 0;
    wasEnabled    = false;
    voiceActive   = false;
    voiceEnv      = 0.0f;
    pulseEnvelope = 0.0f;
    clickFilter.reset();
}

float WorshipMetronome::nextWhiteNoise() noexcept
{
    // Fast allocation-free xorshift32 PRNG
    uint32_t x = rngState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rngState = x;
    return static_cast<float>(static_cast<int32_t>(x)) * 4.656612875e-10f;
}

void WorshipMetronome::triggerVoice(ClickKind kind, MetroSound sound) noexcept
{
    voiceActive = true;
    activeSound = sound;
    voiceEnv    = 1.0f;
    oscPhase    = 0.0;
    oscPhase2   = 0.0;
    clickFilter.reset();

    const float baseGain = (kind == ClickKind::Beat1Accent) ? 0.92f
                         : (kind == ClickKind::MainBeat)    ? 0.68f
                                                            : 0.36f;
    voiceAmp = baseGain;

    if (sound == MetroSound::Woodblock)
    {
        // Warm hollow wooden percussion: resonant fundamental + woody 2.42x overtone + bandpass body
        const double f1 = (kind == ClickKind::Beat1Accent) ? 1420.0
                        : (kind == ClickKind::MainBeat)    ? 980.0
                                                           : 760.0;
        const double f2 = f1 * 2.38;
        oscInc  = juce::MathConstants<double>::twoPi * f1 / fs;
        oscInc2 = juce::MathConstants<double>::twoPi * f2 / fs;
        const double tauSec = (kind == ClickKind::Subdivision) ? 0.0085 : 0.013;
        voiceDecay = static_cast<float>(std::exp(-1.0 / (tauSec * fs)));
        clickFilter.setPeak(fs, f1 * 1.15, 2.2, 4.5);
    }
    else if (sound == MetroSound::Digital)
    {
        // Crisp studio pitched sine blip
        const double f1 = (kind == ClickKind::Beat1Accent) ? 1760.0
                        : (kind == ClickKind::MainBeat)    ? 1174.66
                                                           : 880.0;
        oscInc  = juce::MathConstants<double>::twoPi * f1 / fs;
        oscInc2 = 0.0;
        const double tauSec = (kind == ClickKind::Subdivision) ? 0.010 : 0.018;
        voiceDecay = static_cast<float>(std::exp(-1.0 / (tauSec * fs)));
    }
    else // Shaker / Hat
    {
        const double hpHz = (kind == ClickKind::Beat1Accent) ? 5200.0
                          : (kind == ClickKind::MainBeat)    ? 6800.0
                                                             : 8400.0;
        clickFilter.setHighPass(fs, hpHz, 0.9);
        const double tauSec = (kind == ClickKind::Beat1Accent) ? 0.022 : 0.012;
        voiceDecay = static_cast<float>(std::exp(-1.0 / (tauSec * fs)));
    }
}

float WorshipMetronome::renderVoiceSample() noexcept
{
    if (!voiceActive)
        return 0.0f;

    float y = 0.0f;
    if (activeSound == MetroSound::Woodblock)
    {
        const float s1 = static_cast<float>(std::sin(oscPhase));
        const float s2 = static_cast<float>(std::sin(oscPhase2)) * 0.42f;
        // Brief wood stick transient burst during first few ms
        const float knock = (voiceEnv > 0.72f) ? (nextWhiteNoise() * 0.35f * (voiceEnv - 0.72f) * 3.5f) : 0.0f;
        y = clickFilter.processSample((s1 + s2 + knock) * voiceEnv * voiceAmp);
        oscPhase  += oscInc;
        oscPhase2 += oscInc2;
    }
    else if (activeSound == MetroSound::Digital)
    {
        y = static_cast<float>(std::sin(oscPhase)) * voiceEnv * voiceAmp * 0.72f;
        oscPhase += oscInc;
    }
    else // Shaker / Hat
    {
        y = clickFilter.processSample(nextWhiteNoise()) * voiceEnv * voiceAmp * 0.85f;
    }

    voiceEnv *= voiceDecay;
    if (voiceEnv < 1.0e-4f)
    {
        voiceEnv    = 0.0f;
        voiceActive = false;
    }
    return y;
}

int WorshipMetronome::renderBlock(float* outL, float* outR, int numSamples, RigState& state) noexcept
{
    const bool enabled   = state.metroEnabled.load(std::memory_order_relaxed);
    const auto timeSig   = static_cast<MetroTimeSig>(std::clamp(state.metroTimeSig.load(std::memory_order_relaxed), 0, 3));
    const auto subdiv    = static_cast<MetroSubdiv>(std::clamp(state.metroSubdiv.load(std::memory_order_relaxed), 0, 4));
    const auto sound     = static_cast<MetroSound>(std::clamp(state.metroSound.load(std::memory_order_relaxed), 0, 2));
    const bool accent1   = state.metroAccentBeat1.load(std::memory_order_relaxed);
    const double swingFr = static_cast<double>(std::clamp(state.metroSwingPercent.load(std::memory_order_relaxed), 50.0f, 67.0f)) * 0.01;

    const float volDb  = std::clamp(state.metroVolumeDb.load(std::memory_order_relaxed), -36.0f, 0.0f);
    const float volLin = (volDb <= -35.9f) ? 0.0f : juce::Decibels::decibelsToGain(volDb);
    volSmooth.setTargetValue(volLin);

    if (!enabled)
    {
        wasEnabled = false;
        pulseEnvelope = 0.0f;
        state.metroBeatPulse.store(0.0f, std::memory_order_relaxed);
        // Let any active click decay cleanly (no abrupt chop!)
        if (!voiceActive)
        {
            juce::FloatVectorOperations::clear(outL, numSamples);
            juce::FloatVectorOperations::clear(outR, numSamples);
            volSmooth.skip(numSamples);
            return -1;
        }
        for (int i = 0; i < numSamples; ++i)
        {
            const float s = renderVoiceSample() * volSmooth.getNextValue();
            outL[i] = s;
            outR[i] = s;
        }
        return -1;
    }

    const int beatsPerBar = getBeatsPerBar(timeSig);
    const double bpm = static_cast<double>(std::clamp(state.bpm.load(std::memory_order_relaxed), 40.0f, 240.0f));

    // In 6/8, feel each eighth pulse at 2x quarter BPM (classic 6/8 worship click)
    const double beatsPerSec = (timeSig == MetroTimeSig::SixEight) ? (bpm / 30.0) : (bpm / 60.0);
    const double beatInc     = beatsPerSec / fs;

    // Subdivision spacing in beats:
    // Quarter = 1.0, Eighth = 0.5, Dotted 1/8 = 0.75 (worship groove!), Triplets = 1/3
    const double subPeriodBeats = (subdiv == MetroSubdiv::Quarter)   ? 1.0
                                : (subdiv == MetroSubdiv::Eighth)    ? 0.5
                                : (subdiv == MetroSubdiv::Dotted8th) ? 0.75
                                                                     : (1.0 / 3.0);

    int beatOneSampleOffset = -1;

    // Fresh start -> fire Beat 1 immediately at sample 0!
    if (!wasEnabled)
    {
        wasEnabled  = true;
        beatPhase   = 0.0;
        subPhase    = 0.0;
        beatSubStep = 0;
        beatIndex   = 0;
        beatOneSampleOffset = 0;
        triggerVoice(accent1 ? ClickKind::Beat1Accent : ClickKind::MainBeat, sound);
        pulseEnvelope = 1.0f;
        state.metroCurrentBeat.store(0, std::memory_order_relaxed);
    }

    const float pulseDecay = static_cast<float>(std::exp(-1.0 / (0.11 * fs)));

    for (int i = 0; i < numSamples; ++i)
    {
        beatPhase += beatInc;
        subPhase  += beatInc;

        if (beatPhase >= 1.0)
        {
            beatPhase  -= 1.0;
            beatSubStep = 0;
            beatIndex   = (beatIndex + 1) % beatsPerBar;
            if (beatIndex == 0)
            {
                subPhase = beatPhase; // Keep dotted-8th groove re-anchored cleanly on every bar!
                if (beatOneSampleOffset < 0)
                    beatOneSampleOffset = i;
                triggerVoice(accent1 ? ClickKind::Beat1Accent : ClickKind::MainBeat, sound);
            }
            else
            {
                if (subdiv != MetroSubdiv::Dotted8th)
                    subPhase = beatPhase;
                triggerVoice(ClickKind::MainBeat, sound);
            }
            pulseEnvelope = 1.0f;
            state.metroCurrentBeat.store(beatIndex, std::memory_order_relaxed);
        }
        else if (subdiv == MetroSubdiv::Eighth)
        {
            // Sample-accurate swung 1/8th off-beat: fires at swingFr (0.50 straight .. 0.67 triplet shuffle)
            if (beatSubStep == 0 && beatPhase >= swingFr)
            {
                beatSubStep = 1;
                if (1.0 - beatPhase > 0.03)
                    triggerVoice(ClickKind::Subdivision, sound);
            }
        }
        else if (subdiv == MetroSubdiv::Sixteenth)
        {
            // Classic 16th-note MPC / gospel-funk swing: "e" at 0.5*swing, "&" locked at 0.5, "a" at 0.5 + 0.5*swing
            const double t1 = 0.5 * swingFr;
            const double t2 = 0.5;
            const double t3 = 0.5 + 0.5 * swingFr;

            if (beatSubStep == 0 && beatPhase >= t1)
            {
                beatSubStep = 1;
                triggerVoice(ClickKind::Subdivision, sound);
            }
            else if (beatSubStep == 1 && beatPhase >= t2)
            {
                beatSubStep = 2;
                triggerVoice(ClickKind::Subdivision, sound);
            }
            else if (beatSubStep == 2 && beatPhase >= t3)
            {
                beatSubStep = 3;
                if (1.0 - beatPhase > 0.03)
                    triggerVoice(ClickKind::Subdivision, sound);
            }
        }
        else if (subdiv != MetroSubdiv::Quarter && subPhase >= subPeriodBeats)
        {
            subPhase -= subPeriodBeats;
            // Avoid double-triggering right next to the next main beat
            if (1.0 - beatPhase > 0.04)
                triggerVoice(ClickKind::Subdivision, sound);
        }

        const float g = volSmooth.getNextValue();
        const float s = renderVoiceSample() * g;
        outL[i] = s;
        outR[i] = s;
        pulseEnvelope *= pulseDecay;
    }

    state.metroBeatPulse.store(pulseEnvelope, std::memory_order_relaxed);
    return beatOneSampleOffset;
}

} // namespace worship
