#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <vector>

#include "Audio/RigState.h"
#include "DSP/DspUtils.h"
#include "DSP/IrAlignment.h"

namespace worship
{

// Each graph node owns its own IR, built-in alternative, filters and bypass.
class CabSection
{
public:
    CabSection();

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void beginBlock() noexcept { currentlyActive = false; }
    void skipSlot(bool b) noexcept;
    void processSlot(bool b, float* samples, int numSamples, RigState& state) noexcept;

    /** Non-blocking background IR loads via juce::dsp::Convolution. */
    void loadIrFile(const juce::File& wavFile);   // Slot A
    void loadIrFileB(const juce::File& wavFile);  // Slot B

    void selectBuiltInCab(); // Clears Slot A (reverts to Built-In A)
    void clearIrB();         // Clears Slot B
    static IrAlignment analysePair(const juce::File&, const juce::File&, double rate, bool full);
    void previewAlignment(int pair, float ms = 0, bool flip = false) noexcept
    {
        const auto us = std::clamp(juce::roundToInt(ms * 1000.f), -5000, 5000);
        preview.store((uint64_t(pair) << 32) | (uint64_t(us+5000) << 1) | uint64_t(flip));
    }
    void readPreview(int& pair, float& ms, bool& flip) const noexcept
    {
        const auto value = preview.load();
        if ((value >> 32) == 0) return;
        pair = int(value >> 32);
        ms = float(int(uint32_t(value) >> 1)-5000) * .001f;
        flip = (value & 1u) != 0;
    }
    int pairId() const noexcept
    {
        const auto a = irIdA.load(), b = irIdB.load();
        if (!a || !b) return 0;
        return int((a*16777619u ^ b ^ (isFullIrLengthMode() ? 0x13579bu : 0u)) & 0x7fffffffu) | 1;
    }
    void setFullIrLengthMode(bool fullLength);
    bool isFullIrLengthMode() const noexcept { return fullIrLengthFlag.load(std::memory_order_relaxed); }

    juce::String getIrAStatusText() const;
    juce::String getIrBStatusText() const;
    juce::File   getCurrentIrFile() const;
    juce::File   getCurrentIrFileB() const;
    bool         hasCustomIrLoaded() const noexcept  { return irALoadedFlag.load(std::memory_order_relaxed); }
    bool         hasCustomIrBLoaded() const noexcept { return irBLoadedFlag.load(std::memory_order_relaxed); }
    bool         isCurrentlyActive() const noexcept  { return currentlyActive; }

private:
    void configureBuiltInAlnicoCab() noexcept;
    void loadTrimmedIrIntoConvolver(juce::dsp::Convolution& conv, const juce::File& wavFile);
    void processBuiltInCab(float* samples, int numSamples) noexcept;
    void processBuiltInCabB(float* samples, int numSamples) noexcept;

    double fs { 48000.0 };
    int    maxBlock { 4096 };

    // Dual zero-latency partitioned convolution engines (async background IR swap)
    juce::dsp::Convolution convolutionA;
    juce::dsp::Convolution convolutionB;
    std::atomic<bool>      irALoadedFlag    { false };
    std::atomic<bool>      irBLoadedFlag    { false };
    std::atomic<bool>      fullIrLengthFlag { false };
    std::atomic<uint32_t> irIdA { 0 }, irIdB { 0 };
    std::atomic<uint64_t> preview { 0 };


    mutable juce::CriticalSection uiMetaLock;
    juce::File                    currentIrFileA;
    juce::File                    currentIrFileB;
    juce::String                  irAStatusText { "Built-In 2x12" };
    juce::String                  irBStatusText { "Built-In 2x12 B" };

    // Pre-allocated scratch buffers (ZERO allocation in processSlot)
    std::vector<float> irBuf;
    std::vector<float> builtInBuf;

    // Built-in 2x12 Alnico Blue speaker EQ curve (Path A) + warm 2x12 Greenback/Alnico curve (independent Path B)
    BiquadFilter referenceHp[2], referenceLp[2];
    BypassCrossfade referenceMix[2];
    BiquadFilter alnicoHpf;
    BiquadFilter alnicoThumpPeak;
    BiquadFilter alnicoBoxDip;
    BiquadFilter alnicoChimePeak;
    BiquadFilter alnicoFizzNotch;
    BiquadFilter alnicoLpf1;
    BiquadFilter alnicoLpf2;

    BiquadFilter cabBHpf;
    BiquadFilter cabBThumpPeak;
    BiquadFilter cabBBoxDip;
    BiquadFilter cabBChimePeak;
    BiquadFilter cabBFizzNotch;
    BiquadFilter cabBLpf1;
    BiquadFilter cabBLpf2;

    // Stereo Post-cab mix-ready Low-Cut (20-250 Hz) & High-Cut (3-18 kHz)
    BiquadFilter postLowCutL, postLowCutR;
    BiquadFilter postHighCutL, postHighCutR;
    std::array<float, 2> cachedLowCutHz { -1, -1 };
    std::array<float, 2> cachedHighCutHz { -1, -1 };

    // Smoothers & clickless crossfaders
    BypassCrossfade cabBypass;
    BypassCrossfade cabBBypass;
    BypassCrossfade customIrAMix;
    BypassCrossfade customIrBMix;   // 0 = Built-In 2x12 B, 1 = Custom IR B (for independent Cab B node)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cabOutGain    { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> cabBOutGain   { 1.0f };
    bool currentlyActive { false };
};

} // namespace worship
