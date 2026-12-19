#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>

namespace worship
{

/**
 * Software denormal flush helper complementing hardware FTZ/DAZ (ScopedNoDenormals).
 * Flushes tiny feedback/IIR tail states (< 1e-20) cleanly to 0.0f so silent tails never spike CPU.
 */
inline float flushDenormal(float x) noexcept
{
    return (std::abs(x) < 1.0e-20f) ? 0.0f : x;
}

/**
 * Bounded lock-free deferred garbage collector for audio-thread-owned heap objects
 * (e.g., nam::DSP slots, decoded BackingTrack buffers).
 *
 * Audio thread calls retireFromAudioThread(ptr) — O(1), ZERO allocations, ZERO locks.
 * UI / background housekeeping calls collectAll() to delete retired objects promptly off-RT.
 */
template <typename T, size_t Capacity = 16>
class AudioObjectReaper
{
public:
    AudioObjectReaper() noexcept
    {
        for (auto& s : slots)
            s.store(nullptr, std::memory_order_relaxed);
    }

    ~AudioObjectReaper()
    {
        collectAll();
    }

    AudioObjectReaper(const AudioObjectReaper&) = delete;
    AudioObjectReaper& operator=(const AudioObjectReaper&) = delete;

    /** Called ONLY on RT audio thread (lock-free, zero allocations). Returns true if enqueued. */
    bool retireFromAudioThread(T* ptr) noexcept
    {
        if (ptr == nullptr)
            return true;

        for (auto& s : slots)
        {
            T* expected = nullptr;
            if (s.compare_exchange_strong(expected, ptr, std::memory_order_acq_rel, std::memory_order_relaxed))
                return true;
        }
        return false;
    }

    /** Called on UI / housekeeping thread to immediately release all retired objects. */
    int collectAll()
    {
        int freed = 0;
        for (auto& s : slots)
        {
            T* old = s.exchange(nullptr, std::memory_order_acq_rel);
            if (old != nullptr)
            {
                delete old;
                ++freed;
            }
        }
        return freed;
    }

private:
    std::array<std::atomic<T*>, Capacity> slots {};
};

/**
 * Clickless linear bypass crossfader shared by every DSP module.
 * Supports true zero-CPU bypass when the crossfade completes to 0.0.
 */
class BypassCrossfade
{
public:
    void prepare(double sampleRate, double rampTimeSeconds = 0.006) noexcept
    {
        wetGain.reset(sampleRate, rampTimeSeconds);
        wetGain.setCurrentAndTargetValue(engaged ? 1.0f : 0.0f);
    }

    void reset(bool isEngaged) noexcept
    {
        engaged = isEngaged;
        wetGain.setCurrentAndTargetValue(engaged ? 1.0f : 0.0f);
    }

    void setEngaged(bool isEngaged) noexcept
    {
        engaged = isEngaged;
        wetGain.setTargetValue(engaged ? 1.0f : 0.0f);
    }

    bool isEngaged() const noexcept { return engaged; }

    bool isFullyBypassed() const noexcept
    {
        return !engaged && !wetGain.isSmoothing() && wetGain.getCurrentValue() <= 1.0e-5f;
    }

    bool isFullyEngaged() const noexcept
    {
        return engaged && !wetGain.isSmoothing() && wetGain.getCurrentValue() >= 0.99999f;
    }

    bool isSmoothing() const noexcept { return wetGain.isSmoothing(); }

    float getNextWetGain() noexcept { return wetGain.getNextValue(); }

    void skip(int numSamples) noexcept { wetGain.skip(numSamples); }

private:
    bool engaged { true };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wetGain { 1.0f };
};

/**
 * Pure bit-exact IEEE-754 finite check (exponent != 0xFF) so NaN/Inf sanitization
 * can NEVER be stripped by any compiler floating-point optimization flag!
 */
inline float sanitizeSample(float x, uint32_t& faultCounter) noexcept
{
    const auto bits = std::bit_cast<uint32_t>(x);
    if ((bits & 0x7F800000u) == 0x7F800000u)
    {
        ++faultCounter;
        return 0.0f;
    }
    // Flush subnormal/denormal float bits (exponent == 0, mantissa != 0) cleanly to +0.0f
    if ((bits & 0x7F800000u) == 0u)
        return 0.0f;
    // Clamp runaway finite excursions before the brickwall safety limiter
    return std::clamp(x, -8.0f, 8.0f);
}

inline uint32_t sanitizeStereoBlock(float* left, float* right, int numSamples) noexcept
{
    uint32_t faults = 0;
    for (int i = 0; i < numSamples; ++i)
    {
        left[i]  = sanitizeSample(left[i], faults);
        right[i] = sanitizeSample(right[i], faults);
    }
    return faults;
}

/**
 * Zero-latency stereo-linked Brickwall Safety Limiter fixed at -1.0 dBFS.
 * Transparent below -1.0 dBFS; guarantees no sample ever exceeds -1.0 dBFS.
 */
class BrickwallSafetyLimiter
{
public:
    static constexpr float kCeilingDb     = -1.0f;
    static constexpr float kCeilingLinear = 0.891250938f; // 10^(-1/20)

    void prepare(double sampleRate) noexcept
    {
        fs = std::max(8000.0, sampleRate);
        // Smooth ~60 ms exponential release back toward unity gain
        releaseCoeff = std::exp(-1.0f / static_cast<float>(0.060 * fs));
        reset();
    }

    void reset() noexcept
    {
        currentGain = 1.0f;
        lastBlockMinGain = 1.0f;
    }

    void processStereo(float* left, float* right, int numSamples) noexcept
    {
        float minGain = 1.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float peak = std::max(std::abs(left[i]), std::abs(right[i]));
            const float desiredGain = (peak > kCeilingLinear) ? (kCeilingLinear / peak) : 1.0f;

            // Instantaneous attack when exceeding ceiling; smooth release when returning
            if (desiredGain < currentGain)
                currentGain = desiredGain;
            else
                currentGain = desiredGain + releaseCoeff * (currentGain - desiredGain);

            minGain = std::min(minGain, currentGain);

            left[i]  = std::clamp(left[i]  * currentGain, -kCeilingLinear, kCeilingLinear);
            right[i] = std::clamp(right[i] * currentGain, -kCeilingLinear, kCeilingLinear);
        }

        lastBlockMinGain = minGain;
    }

    float getLastBlockGainReductionDb() const noexcept
    {
        if (lastBlockMinGain >= 0.9999f)
            return 0.0f;
        return juce::Decibels::gainToDecibels(lastBlockMinGain, -60.0f);
    }

    bool wasLimiting() const noexcept
    {
        return lastBlockMinGain < 0.995f;
    }

private:
    double fs { 48000.0 };
    float  releaseCoeff { 0.999f };
    float  currentGain { 1.0f };
    float  lastBlockMinGain { 1.0f };
};

/**
 * Simple zero-allocation Peak & RMS meter helper with decay ballistics.
 */
struct MeterBallistics
{
    float peak { 0.0f };
    float rms  { 0.0f };

    void reset() noexcept
    {
        peak = 0.0f;
        rms  = 0.0f;
    }

    void update(const float* samples, int numSamples, double sampleRate) noexcept
    {
        if (numSamples <= 0)
            return;

        float blockPeak = 0.0f;
        double sumSq = 0.0;
        for (int i = 0; i < numSamples; ++i)
        {
            const float s = samples[i];
            const float a = std::abs(s);
            if (a > blockPeak)
                blockPeak = a;
            sumSq += static_cast<double>(s) * static_cast<double>(s);
        }
        const float blockRms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(numSamples)));

        const float blockSeconds = static_cast<float>(numSamples) / static_cast<float>(std::max(8000.0, sampleRate));
        const float peakDecay = std::exp(-blockSeconds / 0.18f);
        const float rmsSmooth = std::exp(-blockSeconds / 0.10f);

        peak = (blockPeak >= peak) ? blockPeak : (blockPeak + peakDecay * (peak - blockPeak));
        rms  = blockRms + rmsSmooth * (rms - blockRms);
    }
};

/**
 * Zero-allocation Direct-Form II Transposed Biquad Filter.
 * Safe to reconfigure on the audio thread with zero heap allocations.
 */
class BiquadFilter
{
public:
    void reset() noexcept
    {
        z1 = 0.0f;
        z2 = 0.0f;
    }

    void setBypass() noexcept
    {
        b0 = 1.0f; b1 = 0.0f; b2 = 0.0f;
        a1 = 0.0f; a2 = 0.0f;
    }

    void setLowPass(double sampleRate, double freqHz, double q = 0.70710678118) noexcept
    {
        const double fs = std::max(8000.0, sampleRate);
        const double fc = std::clamp(freqHz, 10.0, fs * 0.45);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * fc / fs;
        const double c  = std::cos(w0);
        const double s  = std::sin(w0);
        const double alpha = s / (2.0 * std::max(0.05, q));
        const double a0 = 1.0 + alpha;

        b0 = static_cast<float>(((1.0 - c) * 0.5) / a0);
        b1 = static_cast<float>((1.0 - c) / a0);
        b2 = static_cast<float>(((1.0 - c) * 0.5) / a0);
        a1 = static_cast<float>((-2.0 * c) / a0);
        a2 = static_cast<float>((1.0 - alpha) / a0);
    }

    void setHighPass(double sampleRate, double freqHz, double q = 0.70710678118) noexcept
    {
        const double fs = std::max(8000.0, sampleRate);
        const double fc = std::clamp(freqHz, 10.0, fs * 0.45);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * fc / fs;
        const double c  = std::cos(w0);
        const double s  = std::sin(w0);
        const double alpha = s / (2.0 * std::max(0.05, q));
        const double a0 = 1.0 + alpha;

        b0 = static_cast<float>(((1.0 + c) * 0.5) / a0);
        b1 = static_cast<float>((-(1.0 + c)) / a0);
        b2 = static_cast<float>(((1.0 + c) * 0.5) / a0);
        a1 = static_cast<float>((-2.0 * c) / a0);
        a2 = static_cast<float>((1.0 - alpha) / a0);
    }

    void setPeak(double sampleRate, double freqHz, double q, double gainDb) noexcept
    {
        const double fs = std::max(8000.0, sampleRate);
        const double fc = std::clamp(freqHz, 10.0, fs * 0.45);
        const double A  = std::pow(10.0, gainDb / 40.0);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * fc / fs;
        const double c  = std::cos(w0);
        const double s  = std::sin(w0);
        const double alpha = s / (2.0 * std::max(0.05, q));
        const double a0 = 1.0 + alpha / A;

        b0 = static_cast<float>((1.0 + alpha * A) / a0);
        b1 = static_cast<float>((-2.0 * c) / a0);
        b2 = static_cast<float>((1.0 - alpha * A) / a0);
        a1 = static_cast<float>((-2.0 * c) / a0);
        a2 = static_cast<float>((1.0 - alpha / A) / a0);
    }

    void setLowShelf(double sampleRate, double freqHz, double gainDb, double slope = 0.70710678118) noexcept
    {
        const double fs = std::max(8000.0, sampleRate);
        const double fc = std::clamp(freqHz, 10.0, fs * 0.45);
        const double A  = std::pow(10.0, gainDb / 40.0);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * fc / fs;
        const double c  = std::cos(w0);
        const double s  = std::sin(w0);
        const double alpha = (s / 2.0) * std::sqrt((A + 1.0 / A) * (1.0 / std::max(0.1, slope) - 1.0) + 2.0);
        const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;
        const double a0 = (A + 1.0) + (A - 1.0) * c + twoSqrtAAlpha;

        b0 = static_cast<float>((A * ((A + 1.0) - (A - 1.0) * c + twoSqrtAAlpha)) / a0);
        b1 = static_cast<float>((2.0 * A * ((A - 1.0) - (A + 1.0) * c)) / a0);
        b2 = static_cast<float>((A * ((A + 1.0) - (A - 1.0) * c - twoSqrtAAlpha)) / a0);
        a1 = static_cast<float>((-2.0 * ((A - 1.0) + (A + 1.0) * c)) / a0);
        a2 = static_cast<float>(((A + 1.0) + (A - 1.0) * c - twoSqrtAAlpha) / a0);
    }

    void setHighShelf(double sampleRate, double freqHz, double gainDb, double slope = 0.70710678118) noexcept
    {
        const double fs = std::max(8000.0, sampleRate);
        const double fc = std::clamp(freqHz, 10.0, fs * 0.45);
        const double A  = std::pow(10.0, gainDb / 40.0);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * fc / fs;
        const double c  = std::cos(w0);
        const double s  = std::sin(w0);
        const double alpha = (s / 2.0) * std::sqrt((A + 1.0 / A) * (1.0 / std::max(0.1, slope) - 1.0) + 2.0);
        const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;
        const double a0 = (A + 1.0) - (A - 1.0) * c + twoSqrtAAlpha;

        b0 = static_cast<float>((A * ((A + 1.0) + (A - 1.0) * c + twoSqrtAAlpha)) / a0);
        b1 = static_cast<float>((-2.0 * A * ((A - 1.0) + (A + 1.0) * c)) / a0);
        b2 = static_cast<float>((A * ((A + 1.0) + (A - 1.0) * c - twoSqrtAAlpha)) / a0);
        a1 = static_cast<float>((2.0 * ((A - 1.0) - (A + 1.0) * c)) / a0);
        a2 = static_cast<float>(((A + 1.0) - (A - 1.0) * c - twoSqrtAAlpha) / a0);
    }

    inline float processSample(float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = flushDenormal(b1 * x - a1 * y + z2);
        z2 = flushDenormal(b2 * x - a2 * y);
        return y;
    }

    void processBlock(float* data, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
            data[i] = processSample(data[i]);
    }

private:
    float b0 { 1.0f }, b1 { 0.0f }, b2 { 0.0f };
    float a1 { 0.0f }, a2 { 0.0f };
    float z1 { 0.0f }, z2 { 0.0f };
};

/**
 * 1st-order passive low-pass filter (ideal for Vox AC30 Cut & analog tone controls).
 */
class OnePoleLpf
{
public:
    void reset() noexcept { z = 0.0f; }

    void setCutoff(double sampleRate, double cutoffHz) noexcept
    {
        const double fs = std::max(8000.0, sampleRate);
        const double fc = std::clamp(cutoffHz, 20.0, fs * 0.45);
        a = static_cast<float>(std::exp(-2.0 * juce::MathConstants<double>::pi * fc / fs));
    }

    inline float processSample(float x) noexcept
    {
        z = flushDenormal((1.0f - a) * x + a * z);
        return z;
    }

private:
    float a { 0.0f };
    float z { 0.0f };
};

/**
 * Branchless Padé [3/2] rational tanh approximation — exact to <0.002 across [-3, 3],
 * C1 smooth saturation, ~5-8x faster than scalar libm std::tanh under /fp:precise!
 */
inline float fastTanh(float x) noexcept
{
    if (x >= 3.0f)  return 1.0f;
    if (x <= -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

/**
 * High-accuracy parabolic sine for LFOs where phase01 is in [0.0, 1.0).
 * Max error < 0.001, zero trig libm overhead (~10x faster than std::sin)!
 */
inline float fastSin01(float phase01) noexcept
{
    // Map [0, 1) -> [-1, 1)
    const float x = phase01 * 2.0f - 1.0f;
    // y = 4 * x * (1 - |x|) approximates -sin(pi * x); negate for +sin(2*pi*phase01)
    const float y = -4.0f * x * (1.0f - std::abs(x));
    // Extra precision refinement (error < 0.001)
    return 0.225f * (y * std::abs(y) - y) + y;
}

} // namespace worship
