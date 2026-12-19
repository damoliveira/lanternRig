#include "DSP/WorshipPadSynth.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
constexpr float kTwoPi  = juce::MathConstants<float>::twoPi;
constexpr float kHalfPi = juce::MathConstants<float>::halfPi;

// Smooth warm cello/pad waveform (Chebyshev fastSin01 harmonics -> 5x faster, ZERO libm std::sin!)
inline float warmPadWave(double phase01) noexcept
{
    const float p  = static_cast<float>(phase01);
    const float s1 = fastSin01(p);
    const float c1 = fastSin01(p + 0.25f);
    const float s2 = 2.0f * s1 * c1;
    const float s3 = s1 * (3.0f - 4.0f * s1 * s1);
    return 0.68f * s1 + 0.22f * s2 + 0.10f * s3;
}

inline float pureSine(double phase01) noexcept
{
    return fastSin01(static_cast<float>(phase01));
}
} // namespace

const char* WorshipPadSynth::getKeyName(int keyIdx) noexcept
{
    static constexpr const char* kNames[12] = {
        "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"
    };
    return kNames[std::clamp(keyIdx, 0, 11)];
}

void WorshipPadSynth::DroneVoice::setKey(int key, double sampleRate) noexcept
{
    keyIndex = std::clamp(key, 0, 11);

    // Musical Worship Pad range: wrap root pitch into [F2 (87.31 Hz) .. E3 (164.81 Hz)]
    // so EVERY key (from C to B) sits in the exact lush, warm cello/organ sweet spot!
    // MIDI note: C=48(C3), C#=49, D=50, Eb=51, E=52, F=41(F2), F#=42, G=43, Ab=44, A=45, Bb=46, B=47
    const int midiNote = (keyIndex <= 4) ? (48 + keyIndex) : (36 + keyIndex);
    const double rootHz = 440.0 * std::pow(2.0, (static_cast<double>(midiNote) - 69.0) / 12.0);
    const double invFs  = 1.0 / std::max(8000.0, sampleRate);

    // Subtle analog detune ratios (±4 cents on unison, ±5.5 cents on octave) for wide stereo bloom
    constexpr double detMinus4 = 0.997692;
    constexpr double detPlus4  = 1.002313;
    constexpr double detMinus5 = 0.996828;
    constexpr double detPlus5  = 1.003182;

    inc[0] = (rootHz * 0.5)               * invFs; // Sub-octave warm root
    inc[1] = (rootHz * detMinus4)         * invFs; // Root Left
    inc[2] = (rootHz * detPlus4)          * invFs; // Root Right
    inc[3] = (rootHz * 1.498307)          * invFs; // Perfect Fifth (warm open drone)
    inc[4] = (rootHz * 2.0 * detMinus5)   * invFs; // Octave Up Left
    inc[5] = (rootHz * 2.0 * detPlus5)    * invFs; // Octave Up Right
    inc[6] = (rootHz * 4.0 * detPlus4)    * invFs; // Shimmer +2 Octave
    inc[7] = (rootHz * 3.0 * detMinus4)   * invFs; // Shimmer +1 Oct + Fifth (angelic air)
}

void WorshipPadSynth::DroneVoice::renderSample(float shimmerAmt, float& outL, float& outR) noexcept
{
    for (size_t k = 0; k < 8; ++k)
    {
        phase[k] += inc[k];
        if (phase[k] >= 1.0)
            phase[k] -= 1.0;
    }

    const float sub    = pureSine(phase[0])     * 0.30f;
    const float rootL  = warmPadWave(phase[1])  * 0.28f;
    const float rootR  = warmPadWave(phase[2])  * 0.28f;
    const float fifth  = warmPadWave(phase[3])  * 0.16f;
    const float octL   = warmPadWave(phase[4])  * 0.16f;
    const float octR   = warmPadWave(phase[5])  * 0.16f;

    const float airOct = pureSine(phase[6])     * (0.11f * shimmerAmt);
    const float air5th = pureSine(phase[7])     * (0.09f * shimmerAmt);

    // Equal-power fade curve: sin(pi/2 * fadeEnv) keeps seamless constant volume during key crossfades!
    const float envGain = std::sin(std::clamp(fadeEnv, 0.0f, 1.0f) * kHalfPi);

    outL = (sub + rootL + fifth * 0.90f + octL + airOct + air5th * 0.75f) * envGain;
    outR = (sub + rootR + fifth * 1.05f + octR + air5th + airOct * 0.75f) * envGain;
}

void WorshipPadSynth::prepare(double sampleRate, int maxBlockSize)
{
    fs = std::max(8000.0, sampleRate);
    // Seamless 2.5-second equal-power crossfade step per sample
    fadeStepPerSample = 1.0f / std::max(1.0f, static_cast<float>(fs * 2.5));

    juce::dsp::ProcessSpec spec;
    spec.sampleRate       = fs;
    spec.maximumBlockSize = static_cast<juce::uint32>(std::max(64, maxBlockSize));
    spec.numChannels      = 1;

    lpfL.prepare(spec);
    lpfR.prepare(spec);
    lpfL.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
    lpfR.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
    lpfL.setResonance(0.75f);
    lpfR.setResonance(0.75f);

    subRumbleHpfL.setHighPass(fs, 55.0, 0.7071);
    subRumbleHpfR.setHighPass(fs, 55.0, 0.7071);

    // Two slow unsynced organic breathing LFOs (~0.071 Hz & ~0.113 Hz)
    lfoIncL   = 0.071f / static_cast<float>(fs);
    lfoIncR   = 0.113f / static_cast<float>(fs);
    chorusInc = 0.23f  / static_cast<float>(fs);

    levelSmooth.reset(fs, 0.040);
    toneSmooth.reset(fs, 0.040);
    shimmerSmooth.reset(fs, 0.040);
    levelSmooth.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(-14.0f));
    toneSmooth.setCurrentAndTargetValue(0.40f);
    shimmerSmooth.setCurrentAndTargetValue(0.35f);

    voiceA.setKey(7, fs);
    voiceB.setKey(7, fs);
    reset();
}

void WorshipPadSynth::reset() noexcept
{
    voiceA.fadeEnv = 0.0f; voiceA.targetFade = 0.0f; voiceA.resetPhases();
    voiceB.fadeEnv = 0.0f; voiceB.targetFade = 0.0f; voiceB.resetPhases();
    activeVoiceIdx = 0;
    lastKey        = -1;
    lastEnabled    = false;
    lpfL.reset();
    lpfR.reset();
    subRumbleHpfL.reset();
    subRumbleHpfR.reset();
    lfoPhaseL = 0.0f;
    lfoPhaseR = 0.37f;
}

void WorshipPadSynth::processAndSumStereo(float* outL, float* outR, int numSamples, const RigState& state) noexcept
{
    if (outL == nullptr || outR == nullptr || numSamples <= 0)
        return;

    const bool  enabled = state.padEnabled.load(std::memory_order_relaxed);
    const int   key     = std::clamp(state.padKey.load(std::memory_order_relaxed), 0, 11);
    const float lvlDb   = std::clamp(state.padLevelDb.load(std::memory_order_relaxed), -36.0f, 0.0f);
    const float toneN   = std::clamp(state.padTone.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float shimN   = std::clamp(state.padShimmer.load(std::memory_order_relaxed), 0.0f, 1.0f);

    // Handle ON/OFF and Key Change state transitions via 2-voice 2.5s crossfade
    if (enabled && (!lastEnabled || key != lastKey))
    {
        // Fade out the previously active voice, bring in the alternate voice on the new key!
        DroneVoice& oldVoice = (activeVoiceIdx == 0) ? voiceA : voiceB;
        DroneVoice& newVoice = (activeVoiceIdx == 0) ? voiceB : voiceA;

        oldVoice.targetFade = 0.0f;
        newVoice.setKey(key, fs);
        newVoice.fadeEnv    = 0.0f;
        newVoice.targetFade = 1.0f;

        activeVoiceIdx = 1 - activeVoiceIdx;
        lastKey        = key;
    }
    else if (!enabled && lastEnabled)
    {
        voiceA.targetFade = 0.0f;
        voiceB.targetFade = 0.0f;
    }
    lastEnabled = enabled;

    // Zero CPU when completely faded out and disabled!
    if (!enabled && voiceA.fadeEnv <= 1.0e-5f && voiceB.fadeEnv <= 1.0e-5f)
    {
        currentlyActive = false;
        return;
    }
    currentlyActive = true;

    levelSmooth.setTargetValue(juce::Decibels::decibelsToGain(lvlDb));
    toneSmooth.setTargetValue(toneN);
    shimmerSmooth.setTargetValue(shimN);

    for (int i = 0; i < numSamples; ++i)
    {
        // Advance 2.5 s equal-power voice crossfade envelopes
        auto stepEnv = [this](DroneVoice& v) noexcept
        {
            if (v.fadeEnv < v.targetFade)
                v.fadeEnv = std::min(v.targetFade, v.fadeEnv + fadeStepPerSample);
            else if (v.fadeEnv > v.targetFade)
                v.fadeEnv = std::max(v.targetFade, v.fadeEnv - fadeStepPerSample);
        };
        stepEnv(voiceA);
        stepEnv(voiceB);

        const float lvl  = levelSmooth.getNextValue();
        const float tone = toneSmooth.getNextValue();
        const float shim = shimmerSmooth.getNextValue();

        float sumL = 0.0f;
        float sumR = 0.0f;

        if (voiceA.fadeEnv > 1.0e-5f)
        {
            float aL = 0.0f, aR = 0.0f;
            voiceA.renderSample(shim, aL, aR);
            sumL += aL;
            sumR += aR;
        }
        if (voiceB.fadeEnv > 1.0e-5f)
        {
            float bL = 0.0f, bR = 0.0f;
            voiceB.renderSample(shim, bL, bR);
            sumL += bL;
            sumR += bR;
        }

        // Slow unsynced organic filter movement (breathes gently ±22% around Tone cutoff)
        lfoPhaseL += lfoIncL; if (lfoPhaseL >= 1.0f) lfoPhaseL -= 1.0f;
        lfoPhaseR += lfoIncR; if (lfoPhaseR >= 1.0f) lfoPhaseR -= 1.0f;
        chorusPhase += chorusInc; if (chorusPhase >= 1.0f) chorusPhase -= 1.0f;

        // Update SVF cutoff cleanly every 16 samples to keep CPU ultra-low
        if ((i & 15) == 0)
        {
            const float baseHz = 250.0f * std::pow(2800.0f / 250.0f, tone);
            const float cutL = std::clamp(baseHz * (1.0f + 0.22f * std::sin(kTwoPi * lfoPhaseL)), 180.0f, 3600.0f);
            const float cutR = std::clamp(baseHz * (1.0f + 0.22f * std::sin(kTwoPi * lfoPhaseR)), 180.0f, 3600.0f);
            lpfL.setCutoffFrequency(cutL);
            lpfR.setCutoffFrequency(cutR);
        }

        // Subtle stereo shimmer cross-pan motion
        const float panDrift = 0.08f * std::sin(kTwoPi * chorusPhase);
        float padL = lpfL.processSample(0, sumL * (1.0f + panDrift));
        float padR = lpfR.processSample(0, sumR * (1.0f - panDrift));

        padL = subRumbleHpfL.processSample(padL) * lvl;
        padR = subRumbleHpfR.processSample(padR) * lvl;

        outL[i] += padL;
        outR[i] += padR;
    }
}

} // namespace worship
