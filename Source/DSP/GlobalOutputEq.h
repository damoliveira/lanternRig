#pragma once

#include <JuceHeader.h>
#include <array>
#include <map>
#include "Audio/RigState.h"
#include "DSP/DspUtils.h"

namespace worship
{

/**
 * Stage 6D: Preset-Independent Global Output EQ (PHONES vs. PA / FOH).
 *
 * - Persisted in global_settings.json (NEVER overwritten when switching guitar presets!).
 * - 2 independent profiles: Profile 0 = PHONES, Profile 1 = PA / FOH + global EQ Bypass.
 * - 5-Band Stereo Console EQ + HPF & LPF:
 *     1. HPF (20..150 Hz, 12 dB/oct — default 40 Hz Phones / 80 Hz PA)
 *     2. Low Shelf (100 Hz, -12..+12 dB)
 *     3. Low-Mid Bell (350 Hz, Q=1.0, -12..+12 dB — mud control)
 *     4. High-Mid Bell (2.8 kHz, Q=1.2, -12..+12 dB — presence/harshness)
 *     5. High Shelf (7.5 kHz, -12..+12 dB)
 *     6. LPF (5..20 kHz, 12 dB/oct — default 18 kHz Phones / 11 kHz PA)
 *
 * Strictly zero-allocation and lock-free inside processStereo().
 */
class GlobalOutputEq
{
public:
    GlobalOutputEq();

    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    void processStereo(float* left, float* right, int numSamples, const RigState& state) noexcept;

    // Profile management & persistence (UI / message thread ONLY)
    void setSettingsFile(const juce::File& file) { settingsFile = file; }
    juce::File getSettingsFile() const { return settingsFile; }

    void selectNamDevice(const juce::String& device, RigState& state);
    void selectInputDevice(const juce::String& device, RigState& state);
    juce::String currentInputDevice() const;
    bool setInputTrim(const juce::String& device, float db, RigState& state);
    void setNamCalibration(int channel, float dbu, RigState& state);
    void loadFromDisk(RigState& state);
    void saveToDisk(const RigState& state) const;

    void         setCallTargetDeviceName(const juce::String& name) { callTargetDeviceName = name; }
    juce::String getCallTargetDeviceName() const { return callTargetDeviceName; }

    void selectProfile(int profileIdx, RigState& state);
    void resetProfileToDefault(int profileIdx, RigState& state);
    void syncActiveProfileFromState(const RigState& state);
    GlobalEqProfileData getProfileCopy(int profileIdx) const;

    static GlobalEqProfileData makeDefaultPhonesProfile() noexcept;
    static GlobalEqProfileData makeDefaultPaProfile() noexcept;

    /** Exact analytical frequency response (dB) at freqHz for pixel-art curve visualizer. */
    static float computeMagnitudeDb(const GlobalEqProfileData& prof, double sampleRate, double freqHz) noexcept;

private:
    void updateFiltersIfNeeded(float hpfHz, float loDb, float lmDb, float hmDb, float hiDb, float lpfHz) noexcept;

    // Access only during device setup and on the message thread.
    mutable juce::CriticalSection calibrationLock;
    juce::String namDevice;
    juce::String inputDevice;
    std::map<juce::String, float> inputTrims;
    std::map<juce::String, float> calibration;
    double fs { 48000.0 };

    // Stereo 6-stage console filter cascades
    BiquadFilter hpfL, hpfR;
    BiquadFilter lowShelfL, lowShelfR;
    BiquadFilter lowMidL, lowMidR;
    BiquadFilter highMidL, highMidR;
    BiquadFilter highShelfL, highShelfR;
    BiquadFilter lpfL, lpfR;

    BypassCrossfade eqBypass;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> hpfSmooth { 40.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         loSmooth  { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         lmSmooth  { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         hmSmooth  { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         hiSmooth  { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> lpfSmooth { 18000.0f };

    float cachedHpf { -1.0f }, cachedLo { -999.0f }, cachedLm { -999.0f };
    float cachedHm  { -999.0f }, cachedHi { -999.0f }, cachedLpf { -1.0f };

    // Saved profiles & Call Mode persistent target (UI thread only)
    juce::File                         settingsFile;
    std::array<GlobalEqProfileData, 2> profiles;
    juce::String                       callTargetDeviceName;
};

} // namespace worship
