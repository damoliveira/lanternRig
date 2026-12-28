#pragma once

#include <algorithm>
#include "Audio/SignalChainGraph.h"
#include "Audio/ChainEqSettings.h"
#include <atomic>
#include "Audio/HexSettings.h"
#include <cstdint>
#include <string>

namespace worship
{

enum class OdModel : int
{
    Ts8 = 0, // Ibanez TS808 / TS9 Tube Screamer
    Bb  = 1, // Xotic BB Preamp
    Nam = 2,
    Klon, Timmy, MorningGlory, Ocd, Rat, Muff, FuzzFace, EpBoost
};

inline constexpr int lastOdModel = int(OdModel::EpBoost);
inline constexpr const char* odNames[] = {
    "TS8", "BB", "NAM", "Klon", "Timmy", "Morning Glory", "OCD", "RAT", "Big Muff", "Fuzz Face", "EP Booster"
};
static_assert(std::size(odNames)==lastOdModel+1);
inline juce::StringArray odMenu() { return juce::StringArray(odNames,lastOdModel+1); }
inline juce::String odName(int id) { return odNames[std::clamp(id,0,lastOdModel)]; }
inline bool usesDriveEq(int model) { return model==int(OdModel::Bb) || model>=int(OdModel::Klon); }

struct OdNamControls
{
    std::atomic<float> inputDb {0}, outputDb {0}, bass {0.5f}, mid {0.5f}, treble {0.5f};
    std::atomic<bool> eq {true};
    std::string path; // portable UTF-8, message thread only
};

enum class CompType : int
{
    DynaOta   = 0, // Ross / MXR Dyna Comp OTA stompbox
    Optical   = 1, // Diamond / LA-2A program-dependent opto-cell
    Fet1176   = 2, // Origin Cali76 / Urei 1176 ultra-fast FET
    VcaStudio = 3  // Keeley Plus / DBX 160 clean studio VCA
};

enum class AmpMode : int
{
    NAM      = 0,
    AC30     = 1,
    Fender   = 2,
    Marshall = 3,
    Fusion   = 4
};

enum class WahMode : int
{
    AutoWah   = 0,
    ManualWah = 1
};

enum class WahVoice : int
{
    CryClassic   = 0,
    VoxVocal     = 1,
    FunkEnvelope = 2
};

enum class WhammyMode : int
{
    Up1Oct   = 0, // +12 st
    Up2Oct   = 1, // +24 st
    Down1Oct = 2, // -12 st
    Up5th    = 3, // +7 st
    DiveBomb = 4  // -24 st
};

enum class DelayMode : int
{
    DualStereo  = 0, // DEFAULT: Dual Stereo (1/8 + 2/3 signature)
    Digital     = 1, // Pristine Studio 2290
    AnalogBbd   = 2, // BOSS DM-2 / BBD (zero LFO)
    TapeEcho    = 3, // Echoplex EP-3 / RE-201 (pitch-locked, zero wow/flutter)
    MultiHead   = 4, // Binson Echorec 4-Head Drum Echo
    PingPong    = 5, // Wide Stereo Cross-Bounce
    Ducking     = 6, // Dynamic Studio Ducking Delay
    Reverse     = 7, // Pitch-Locked Crossfaded Reverse Echo
    Count       = 8,

    // Backward-compatible aliases
    WarmTape    = TapeEcho,
    DualWorship = DualStereo
};

enum class DelaySubdivision : int
{
    FreeMs        = 0,  // FREE (ms) 20..2000 ms
    Whole         = 1,  // 1/1
    HalfDot       = 2,  // 1/2.
    Half          = 3,  // 1/2
    HalfTriplet   = 4,  // 1/2T
    QuarterDot    = 5,  // 1/4.
    Quarter       = 6,  // 1/4
    QuarterTrip   = 7,  // 1/4T
    EighthDot     = 8,  // 1/8.
    Eighth        = 9,  // 1/8   (DEFAULT SUBDIV A)
    EighthTrip    = 10, // 1/8T
    TwoThirds     = 11, // 2/3   (DEFAULT SUBDIV B)
    SixteenthDot  = 12, // 1/16.
    Sixteenth     = 13, // 1/16
    SixteenthTrip = 14, // 1/16T
    ThreeQuarters = 15, // 3/4
    Golden        = 16, // GOLDEN (0.618 of Time A)
    Count         = 17,

    // Backward-compatible aliases
    Dotted8th       = EighthDot,
    DualQuarterDot8 = TwoThirds
};

inline const char* getDelayModeName(int modeIdx) noexcept
{
    static constexpr const char* kNames[8] = {
        "Dual Stereo", "Digital", "Analog BBD", "Tape Echo",
        "Multi-Head", "Ping-Pong", "Ducking", "Reverse"
    };
    return kNames[std::clamp(modeIdx, 0, 7)];
}

inline const char* getDelaySubdivName(int subdivIdx) noexcept
{
    static constexpr const char* kNames[17] = {
        "FREE (ms)", "1/1", "1/2.", "1/2", "1/2T",
        "1/4.", "1/4", "1/4T", "1/8.", "1/8", "1/8T", "2/3",
        "1/16.", "1/16", "1/16T", "3/4", "GOLDEN"
    };
    return kNames[std::clamp(subdivIdx, 0, 16)];
}

enum class ReverbMode : int
{
    Hall      = 0,
    Plate     = 1,
    Cloud     = 2,
    Shimmer   = 3,
    TightRoom = 4,
    Spring    = 5,
    Supernova = 6,
    Codex     = 7,
    Hex       = 8,
    Count     = 9
};

inline constexpr int lastReverbMode = static_cast<int>(ReverbMode::Count) - 1;

struct ShimmerSettings
{
    int pitchA = 12, pitchB = 19;
    float balance = 0.24f, regen = 0.55f, colour = 0.52f;
};

struct ShimmerControls
{
    std::atomic<int> pitchA { 12 }, pitchB { 19 };
    std::atomic<float> balance { 0.24f }, regen { 0.55f }, colour { 0.52f };

    ShimmerSettings read() const noexcept
    {
        return { pitchA.load(), pitchB.load(), balance.load(), regen.load(), colour.load() };
    }

    void set(ShimmerSettings v) noexcept
    {
        pitchA = v.pitchA;
        pitchB = v.pitchB;
        balance = v.balance;
        regen = v.regen;
        colour = v.colour;
    }
};

struct CodexSettings
{
    float bloom = 0.68f, width = 1.09f, lowCutHz = 155.0f;
    float fifth = 0.13f, sub = 0.08f, drift = 0.36f;
};

struct CodexControls
{
    std::atomic<float> bloom { CodexSettings{}.bloom }, width { CodexSettings{}.width },
                       lowCutHz { CodexSettings{}.lowCutHz }, fifth { CodexSettings{}.fifth },
                       sub { CodexSettings{}.sub }, drift { CodexSettings{}.drift };

    CodexSettings read() const noexcept
    {
        return { bloom.load(std::memory_order_relaxed), width.load(std::memory_order_relaxed),
                 lowCutHz.load(std::memory_order_relaxed), fifth.load(std::memory_order_relaxed),
                 sub.load(std::memory_order_relaxed), drift.load(std::memory_order_relaxed) };
    }

    void set(CodexSettings v) noexcept
    {
        bloom.store(v.bloom, std::memory_order_relaxed);
        width.store(v.width, std::memory_order_relaxed);
        lowCutHz.store(v.lowCutHz, std::memory_order_relaxed);
        fifth.store(v.fifth, std::memory_order_relaxed);
        sub.store(v.sub, std::memory_order_relaxed);
        drift.store(v.drift, std::memory_order_relaxed);
    }
};

inline const char* getReverbModeName(int modeIdx) noexcept
{
    static constexpr const char* kNames[lastReverbMode + 1] = {
        "Hall", "Plate", "Cloud", "Shimmer", "Room", "Spring", "Supernova", "Codex", "HEX"
    };
    return kNames[std::clamp(modeIdx, 0, lastReverbMode)];
}

/**
 * Exclusive piecewise-linear MIX curve for SUPERNOVA Reverb mode:
 * - Lower half of knob  (0.0 .. 0.5) -> linear 0% .. 80% effective mix
 * - Upper half of knob  (0.5 .. 1.0) -> linear 80% .. 100% effective mix
 */
inline float computeSupernovaEffectiveMix(float knobNorm) noexcept
{
    const float k = std::clamp(knobNorm, 0.0f, 1.0f);
    if (k <= 0.5f)
        return (k / 0.5f) * 0.80f;
    return 0.80f + ((k - 0.5f) / 0.5f) * 0.20f;
}

inline float invertSupernovaEffectiveMix(float effMixNorm) noexcept
{
    const float e = std::clamp(effMixNorm, 0.0f, 1.0f);
    if (e <= 0.80f)
        return (e / 0.80f) * 0.5f;
    return 0.5f + ((e - 0.80f) / 0.20f) * 0.5f;
}

enum class ModMode : int
{
    StereoChorus = 0,
    HarmonicTrem = 1,
    OpticalTrem  = 2,
    MicroPitch   = 3,
    Phaser       = 4
};

enum class ModSubdivision : int
{
    Half      = 0, // 1/2
    Quarter   = 1, // 1/4
    Eighth    = 2, // 1/8
    Dotted8th = 3, // .1/8
    Sixteenth = 4  // 1/16
};

enum class MetroTimeSig : int
{
    FourFour  = 0, // 4/4
    ThreeFour = 1, // 3/4
    SixEight  = 2, // 6/8
    TwoFour   = 3  // 2/4
};

enum class MetroSubdiv : int
{
    Quarter   = 0, // 1/4
    Eighth    = 1, // 1/8
    Dotted8th = 2, // .1/8
    Triplets  = 3, // 1/8T
    Sixteenth = 4  // 1/16 (supports funk Swing %)
};

enum class MetroSound : int
{
    Woodblock = 0,
    Digital   = 1,
    ShakerHat = 2
};

enum class AudioQualityMode : int
{
    Ultra    = 0, // Full 4x oversampling on Drives & Amps + studio-grade stretchers
    Balanced = 1  // Cool & Quiet / Battery Mode: 2x oversampling + low-CPU stretchers
};

namespace ActiveModuleBit
{
    constexpr uint32_t Nam       = 1u << 0;
    constexpr uint32_t DspAmp    = 1u << 1;
    constexpr uint32_t Drives    = 1u << 2;
    constexpr uint32_t Pog       = 1u << 3;
    constexpr uint32_t Whammy    = 1u << 4;
    constexpr uint32_t Wah       = 1u << 6;
    constexpr uint32_t Comp      = 1u << 7;
    constexpr uint32_t DualIr    = 1u << 8;
    constexpr uint32_t Mod       = 1u << 9;
    constexpr uint32_t Delay     = 1u << 10;
    constexpr uint32_t Reverb    = 1u << 11;
    constexpr uint32_t Shimmer   = 1u << 12;
    constexpr uint32_t Pad       = 1u << 13;
    constexpr uint32_t AmpB      = 1u << 16;
}

struct GlobalEqProfileData
{
    float stereoWidth { 1.0f };
    float hpfHz       { 40.0f };    // 20 .. 150 Hz
    float lowShelfDb  { 0.0f };     // -12 .. +12 dB @ 100 Hz
    float lowMidDb    { 0.0f };     // -12 .. +12 dB @ 350 Hz (Q=1.0)
    float highMidDb   { 0.0f };     // -12 .. +12 dB @ 2.8 kHz (Q=1.2)
    float highShelfDb { 0.0f };     // -12 .. +12 dB @ 7.5 kHz
    float lpfHz       { 18000.0f }; // 5000 .. 20000 Hz
};

/**
 * Lock-free atomic state bridge between the UI message thread and the
 * real-time audio callback thread.
 *
 * Audio thread reads parameters with std::memory_order_relaxed once per block
 * and feeds pre-allocated juce::SmoothedValue instances.
 */
struct SceneMorphSettings
{
    int forwardMs=0, returnMs=0;
    bool pedal=false;
};

struct RigState
{
    // -------------------------------------------------------------------------
    // Section 1: Input Conditioning (Teyun Q12 optimized)
    // -------------------------------------------------------------------------
    std::atomic<int>   inputChannel    { 0 };      // 0 = Ch 1, 1 = Ch 2
    // Device settings and telemetry, never stored in a patch or scene.
    std::atomic<float> globalInputDb{0}, rawInputPeak{0}, trimmedInputPeak{0};
    std::atomic<float> inputGainDb     { 0.0f };   // -12.0 .. +24.0 dB
    std::atomic<bool>  hpf80Enabled    { true };   // 80 Hz 2nd-order Butterworth HPF
    std::atomic<bool>  gateEnabled     { true };   // Clean-DI-keyed Smart Noise Gate
    std::atomic<float> gateThresholdDb { -52.0f }; // -80.0 .. -10.0 dB
    std::atomic<float> gateHoldMs      { 60.0f };  // 0.0 .. 500.0 ms
    std::atomic<float> gateReleaseMs   { 160.0f }; // 10.0 .. 1000.0 ms

    // Chromatic Tuner (top bar)
    std::atomic<bool>  tunerEnabled    { false };
    std::atomic<bool>  tunerMute       { true };   // Mute-on-Tune when tuner is active
    std::atomic<float> tunerRefA4Hz    { 440.0f }; // 432.0 .. 445.0 Hz reference pitch

    // -------------------------------------------------------------------------
    // Section 1C: 4-Topology Studio & Stompbox Parallel Compressor
    // -------------------------------------------------------------------------
    std::atomic<bool>  compEnabled     { false };
    std::atomic<int>   compType        { static_cast<int>(CompType::DynaOta) }; // 0=DYNA/OTA, 1=OPTICAL, 2=1176 FET, 3=VCA STUDIO
    std::atomic<float> compSustain     { 0.45f };  // 0.0 .. 1.0 (-12..-44 dB thresh + topology ratio)
    std::atomic<float> compAttackMs    { 15.0f };  // 0.1 .. 80.0 ms (topology-scaled)
    std::atomic<float> compReleaseMs   { 140.0f }; // 30.0 .. 800.0 ms
    std::atomic<bool>  compAutoRelease { true };   // Program-dependent auto-release
    std::atomic<float> compToneDb      { 0.0f };   // -6.0 .. +6.0 dB studio tilt EQ
    std::atomic<float> compBlend       { 0.65f };  // 0.0 .. 1.0 parallel wet/dry
    std::atomic<float> compLevelDb     { 0.0f };   // -12.0 .. +18.0 dB makeup/level

    // -------------------------------------------------------------------------
    // Section 2: Polyphonic Pitch & Octave (Zero-Latency When Bypassed)
    // -------------------------------------------------------------------------
    // POG (Polyphonic Octave Generator)
    std::atomic<int> fxMode { 0 };
    std::atomic<bool> octaveEnabled { false };
    std::atomic<float> octaveDry { 0.85f };
    std::atomic<float> octaveSub { 0.70f };
    std::atomic<float> octaveSub2 { 0.15f };
    std::atomic<float> octaveTone { 0.45f };
    std::atomic<bool>  pogEnabled      { false };
    std::atomic<float> pogDry          { 1.0f };   // 0.0 .. 1.0 (parallel zero-latency dry)
    std::atomic<float> pogSub2Oct     { 0.0f };   // -24 st
    std::atomic<float> pogDetune      { 0.0f };   // opposite drift on upper voices, in cents
    std::atomic<float> pogSubOct       { 0.35f };  // -12 st level (0.0 .. 1.0)
    std::atomic<float> pogOctUp        { 0.55f };  // +12 st level (0.0 .. 1.0)
    std::atomic<float> pogOct2Up       { 0.25f };  // +24 st level (0.0 .. 1.0)
    std::atomic<float> pogToneHz       { 4500.0f };// 800 .. 14000 Hz 2-pole LPF on wet octaves
    std::atomic<float> pogAttackMs     { 0.0f };   // 0 .. 800 ms Slow Attack Swell
    std::atomic<bool>  pogSwellAll     { false };  // false = Wet Only (default), true = All (Dry+Wet)

    // Whammy (Continuous Pitch Bend + MIDI CC Expression Learn)
    std::atomic<bool>  whammyEnabled   { false };
    std::atomic<int>   whammyMode      { static_cast<int>(WhammyMode::Up1Oct) };
    std::atomic<float> whammyPosition  { 0.0f };   // 0.0 .. 1.0 treadle
    std::atomic<float> whammyMix       { 1.0f };   // 0.0 .. 1.0 wet/dry
    std::atomic<int>   whammyMidiCc    { 11 };     // Default CC 11 (Expression), -1 = None
    std::atomic<bool>  whammyMidiLearn { false };
    std::atomic<bool>  whammyUiDirty   { false };  // Set by MIDI thread to sync UI slider
    std::atomic<float> whammySemitones { 0.0f };   // Live current pitch shift in semitones (telemetry)

    // -------------------------------------------------------------------------
    // Section 2B: Wah-Wah & Auto-Wah Envelope Filter (Phase 8C — Pre-Drive)
    // -------------------------------------------------------------------------
    std::atomic<bool>  wahEnabled         { false };
    std::atomic<int>   wahMode            { static_cast<int>(WahMode::AutoWah) };
    std::atomic<int>   wahVoice           { static_cast<int>(WahVoice::CryClassic) };
    std::atomic<bool>  wahDirectionDown   { false }; // false = Up (funk quack), true = Down
    std::atomic<float> wahPosition        { 0.50f }; // 0.0 (heel ~320 Hz) .. 1.0 (toe ~2.2 kHz)
    std::atomic<float> wahSensitivity     { 0.55f }; // 0.0 .. 1.0 Auto-Wah trigger sensitivity
    std::atomic<float> wahResonance       { 0.55f }; // 0.0 .. 1.0 Q / vocal resonance
    std::atomic<float> wahRange           { 0.65f }; // 0.0 .. 1.0 sweep ceiling
    std::atomic<float> wahMix             { 0.85f }; // 0.0 .. 1.0 parallel blend
    std::atomic<bool>  wahAutoEngage      { false }; // Manual Wah EXP auto-engage (>5% on, <4% 400ms off)
    std::atomic<bool>  wahUiDirty         { false }; // Set by MIDI thread to sync UI slider
    std::atomic<float> wahSweepNorm       { 0.0f };  // Live 0..1 sweep telemetry for animated UI meter
    std::atomic<bool>  wahAutoEngagedLive { false }; // Live telemetry whether Auto-Engage has Wah active

    // -------------------------------------------------------------------------
    // Section 3: Unified OD (Overdrive) Pool — 2 Independent Slots (OD 1 -> OD 2)
    // Default chain: OD 1 (BB: 50%/55%/+0.5/+1.5 dB) -> OD 2 (TS8: 0%/50%/100%) -> AMP
    // -------------------------------------------------------------------------
    std::atomic<bool>  driveOrderBbFirst { true }; // true = OD 1 (BB) -> OD 2 (TS8)

    // Independent OD slot circuit models (0 = TS8, 1 = BB)
    OdNamControls odNam[2];
    std::atomic<int>   od1Model        { static_cast<int>(OdModel::Bb) };
    std::atomic<int>   od2Model        { static_cast<int>(OdModel::Ts8) };

    // OD 2 primary / TS8 parameters (classic clean amp pusher: 0% Drive, 50% Tone, 100% Level)
    std::atomic<bool>  ts8Enabled      { false };
    std::atomic<float> ts8Drive        { 0.00f };  // 0.0 .. 1.0 (default 0%)
    std::atomic<float> ts8Tone         { 0.50f };  // 0.0 .. 1.0 (default 50%)
    std::atomic<float> ts8Level        { 1.00f };  // 0.0 .. 1.0 (default 100%)

    // OD 1 primary / BB Preamp parameters (warm stage 1-2 drive pushing into TS8)
    std::atomic<bool>  bbEnabled       { true };
    std::atomic<float> bbGain          { 0.50f };  // 0.0 .. 1.0 (default 50%)
    std::atomic<float> bbVolume        { 0.55f };  // 0.0 .. 1.0 (default 55%)
    std::atomic<float> bbBassDb        { 0.5f };   // -15.0 .. +15.0 dB (default +0.5 dB)
    std::atomic<float> bbTrebleDb      { 1.5f };   // -15.0 .. +15.0 dB (default +1.5 dB)

    // Alternate-model parameters so OD 1 can independently run TS8 and OD 2 can run BB
    std::atomic<float> od1Ts8Drive     { 0.00f };
    std::atomic<float> od1Ts8Tone      { 0.50f };
    std::atomic<float> od1Ts8Level     { 1.00f };
    std::atomic<float> od2BbGain       { 0.50f };
    std::atomic<float> od2BbVolume     { 0.55f };
    std::atomic<float> od2BbBassDb     { 0.5f };
    std::atomic<float> od2BbTrebleDb   { 1.5f };

    // -------------------------------------------------------------------------
    // Section 4: Amp Section (NAM Loader OR 4x-Oversampled Built-In DSP Amps)
    // -------------------------------------------------------------------------
    std::atomic<bool>  ampEnabled       { true };
    std::atomic<int>   ampMode          { static_cast<int>(AmpMode::AC30) };

    // Reference is a reversible preset overlay. Calibration belongs to the device.
    std::atomic<bool> namReference { false }, namReferenceActive { false };
    std::atomic<bool> namCalibrated { false }, namBCalibrated { false };
    static constexpr float noCalibration = -1000.f;
    std::atomic<float> namInterfaceDbu[2] { noCalibration, noCalibration };
    float namInputReference() const noexcept
    {
        return namInterfaceDbu[std::clamp(inputChannel.load(), 0, 1)].load();
    }

    // NAM Mode controls
    std::atomic<float> namInputDb       { 0.0f };  // -18.0 .. +18.0 dB
    std::atomic<float> namOutputDb      { 0.0f };  // -24.0 .. +24.0 dB
    std::atomic<bool>  namEqEnabled     { true };
    std::atomic<bool>  namNormalize     { true };
    std::atomic<float> namBass          { 0.5f };  // 0.0 .. 1.0 (-12..+12 dB)
    std::atomic<float> namMid           { 0.5f };  // 0.0 .. 1.0 (-12..+12 dB)
    std::atomic<float> namTreble        { 0.5f };  // 0.0 .. 1.0 (-12..+12 dB)

    // Built-In DSP Amp controls (AC30 / Fender / Marshall / Fusion)
    std::atomic<float> ampGain          { 0.42f }; // 0.0 .. 1.0
    std::atomic<float> ampBass          { 0.52f }; // 0.0 .. 1.0
    std::atomic<float> ampMid           { 0.55f }; // 0.0 .. 1.0 (Fender / Marshall / Fusion)
    std::atomic<float> ampTreble        { 0.58f }; // 0.0 .. 1.0
    std::atomic<float> ampCutOrPresence { 0.35f }; // 0.0 .. 1.0 (AC30 Cut / Marshall & Fusion Presence)
    std::atomic<bool>  ampBright        { true };  // Fender Bright Switch
    std::atomic<bool>  ampFusionRock    { true };  // Fusion Voicing: false = Jazz, true = Rock
    std::atomic<bool>  ampFusionMidBoost{ true };  // Fusion Dumble PAB (+4.5 dB vocal lift)
    std::atomic<float> ampMaster        { 0.65f }; // 0.0 .. 1.0

    // -------------------------------------------------------------------------
    // Section 4B: Independent Dual Amp B (NAM OR 4x-Oversampled AC30/Fender/Marshall/Fusion)
    // Sleeps at 0% CPU whenever removed from SignalChainGraph or bypassed!
    // -------------------------------------------------------------------------
    std::atomic<bool>  ampBEnabled        { false };
    std::atomic<int>   ampBMode           { static_cast<int>(AmpMode::Fender) };

    std::atomic<float> namBInputDb        { 0.0f };  // -18.0 .. +18.0 dB
    std::atomic<float> namBOutputDb       { 0.0f };  // -24.0 .. +24.0 dB
    std::atomic<bool>  namBEqEnabled      { true };
    std::atomic<bool>  namBNormalize      { true };
    std::atomic<float> namBBass           { 0.5f };  // 0.0 .. 1.0 (-12..+12 dB)
    std::atomic<float> namBMid            { 0.5f };  // 0.0 .. 1.0 (-12..+12 dB)
    std::atomic<float> namBTreble         { 0.5f };  // 0.0 .. 1.0 (-12..+12 dB)

    std::atomic<float> ampBGain           { 0.36f }; // 0.0 .. 1.0
    std::atomic<float> ampBBass           { 0.52f }; // 0.0 .. 1.0
    std::atomic<float> ampBMid            { 0.50f }; // 0.0 .. 1.0
    std::atomic<float> ampBTreble         { 0.60f }; // 0.0 .. 1.0
    std::atomic<float> ampBCutOrPresence  { 0.40f }; // 0.0 .. 1.0
    std::atomic<bool>  ampBBright         { true };  // Fender Bright Switch
    std::atomic<bool>  ampBFusionRock     { true };  // Fusion Voicing: false=Jazz, true=Rock
    std::atomic<bool>  ampBFusionMidBoost { true };  // Fusion Dumble PAB
    std::atomic<float> ampBMaster         { 0.65f }; // 0.0 .. 1.0

    // -------------------------------------------------------------------------
    // Section 4C: Modular Parallel Split / Merge Controls (Path A <-> Path B)
    // -------------------------------------------------------------------------
    std::atomic<float> mergeBalance       { 0.50f }; // 0.0 (100% Path A) .. 0.5 (50/50) .. 1.0 (100% Path B)
    std::atomic<float> mergePanA          { -0.75f };// -1.0 (L) .. 0.0 (C) .. +1.0 (R)
    std::atomic<float> mergePanB          { +0.75f };// -1.0 (L) .. 0.0 (C) .. +1.0 (R)
    std::atomic<float> mergeLevelADb      { 0.0f };  // -24.0 .. +12.0 dB
    std::atomic<float> mergeLevelBDb      { 0.0f };  // -24.0 .. +12.0 dB
    std::atomic<bool>  mergePhaseInvertB  { false }; // 180 deg phase invert on Path B

    // Independent Cab B enable (when Cab B is mounted as a separate modular node on Path B)
    std::atomic<bool>  cabBEnabled        { true };

    // -------------------------------------------------------------------------
    // Section 5: Independent cab nodes with one IR each
    // -------------------------------------------------------------------------
    std::atomic<bool>  cabAutoBypassed   { false };  // effective Full Rig route, never a saved setting
    std::atomic<bool>  cabBAutoBypassed  { false };
    std::atomic<float> cabBLowCutHz      { 80.0f };
    std::atomic<float> cabBHighCutHz     { 8500.0f };
    std::atomic<float> cabBOutputDb      { 12.0f };
    std::atomic<bool>  cabEnabled        { true };
    std::atomic<bool>  cabUseCustomIr    { true };    // Slot A active (.wav IR)
    std::atomic<bool>  cabUseCustomIrB   { true };    // Slot B active (.wav IR)
    // Legacy patch/assignment values only. No longer read by the audio path.
    std::atomic<float> cabIrBlend        { 0.50f };   // 0.0 (100% A) .. 1.0 (100% B)
    std::atomic<bool>  cabIrBPhaseInvert { false };   // Phase Invert (Ø) on IR B
    std::atomic<float> cabIrBAlignMs     { 0.0f };    // 0.0 .. 5.0 ms micro-align on IR B
    std::atomic<bool>  cabStereoSpread   { false };   // false = Mono Blend, true = Stereo Spread (A=L, B=R)
    // Cab A
    std::atomic<float> cabLowCutHz       { 80.0f };   // 20 .. 250 Hz
    std::atomic<float> cabHighCutHz      { 8500.0f }; // 3000 .. 18000 Hz
    std::atomic<float> cabOutputDb       { 12.0f };   // -12 .. +12 dB (default max)
    std::atomic<bool>  cabFullIrLength   { false };   // false = 45 ms trim (optimal 64-smp ASIO), true = full WAV length

    // Clean Solo Boost (Post-Cab / Pre-Ambience, 0.0 .. +6.0 dB, 15 ms smoothed)
    std::atomic<float> soloBoostDb       { 0.0f };    // 0.0 .. +6.0 dB

    // -------------------------------------------------------------------------
    // Section 6A-0: Stereo Modulation (Chorus / Harmonic Trem / Optical Trem)
    // -------------------------------------------------------------------------
    std::atomic<bool>  modEnabled        { false };
    std::atomic<int>   modMode           { static_cast<int>(ModMode::StereoChorus) };
    std::atomic<bool>  modSync           { false };   // false = Free Hz, true = BPM Sync
    std::atomic<float> modRateHz         { 0.65f };   // 0.15 .. 8.0 Hz
    std::atomic<int>   modSubdiv         { static_cast<int>(ModSubdivision::Quarter) };
    std::atomic<float> modDepth          { 0.55f };   // 0.0 .. 1.0
    std::atomic<float> modTone           { 0.60f };   // 0.0 .. 1.0
    std::atomic<float> modMix            { 0.50f };   // 0.0 .. 1.0

    // Secondary Modulation Pool Slot (Mod 2 — e.g. Phaser in parallel with Chorus! Sleeps 0% CPU when unused)
    std::atomic<bool>  mod2Enabled       { false };
    std::atomic<int>   mod2Mode          { static_cast<int>(ModMode::Phaser) };
    std::atomic<bool>  mod2Sync          { false };
    std::atomic<float> mod2RateHz        { 0.45f };
    std::atomic<int>   mod2Subdiv        { static_cast<int>(ModSubdivision::Quarter) };
    std::atomic<float> mod2Depth         { 0.68f };
    std::atomic<float> mod2Tone          { 0.55f };
    std::atomic<float> mod2Mix           { 0.55f };

    // -------------------------------------------------------------------------
    // Section 6: Stereo Worship Ambience (True Stereo, Post-Mod, Trails & Ducking)
    // -------------------------------------------------------------------------
    // Pure Pitch-Locked Stereo Delay (ZERO Modulation, 8 Models, 17 Subdivisions)
    // Default: DUAL STEREO with SUBDIV A = 1/8 and SUBDIV B = 2/3
    std::atomic<bool>  delayEnabled       { true };
    std::atomic<int>   delayMode          { static_cast<int>(DelayMode::DualStereo) };
    std::atomic<bool> delaySync { false };
    std::atomic<int>   delaySubdiv        { static_cast<int>(DelaySubdivision::Eighth) };    // SUBDIV A (default 1/8)
    std::atomic<int>   delaySubdivB       { static_cast<int>(DelaySubdivision::TwoThirds) }; // SUBDIV B (default 2/3)
    std::atomic<float> delayTimeAMs       { 375.0f };  // 20 .. 2000 ms (when SUBDIV A == FREE)
    std::atomic<float> delayTimeBMs       { 500.0f };  // 20 .. 2000 ms (when SUBDIV B == FREE)
    std::atomic<float> bpm                { 74.0f };   // 40 .. 240 BPM (shared with Tap Tempo)
    std::atomic<float> delayFeedback      { 0.42f };   // 0.0 .. 0.95
    std::atomic<float> ambientLevel { 1.f };
    std::atomic<float> delayMix           { 0.30f };   // 0.0 .. 1.0
    std::atomic<float> delayMod           { 0.28f };   // 0.0 .. 1.0 stereo chorus / tape modulation (0% = pitch-locked)
    std::atomic<float> delaySpread        { 0.85f };   // 0.0 .. 1.0 stereo width (default 85%)
    std::atomic<float> delayLowCutHz      { 140.0f };  // 40 .. 600 Hz
    std::atomic<float> delayHighCutHz     { 5500.0f }; // 1500 .. 16000 Hz
    std::atomic<float> delayDucking       { 0.0f };    // 0.0 .. 1.0 Clean-DI wet ducking
    std::atomic<float> delayDuckReleaseMs { 180.0f };  // 50 .. 400 ms ducking release
    std::atomic<bool>  delayTrails        { true };

    // Secondary Stereo Delay Pool Slot (Delay 2 — sleeps 0% CPU when not on chain!)
    std::atomic<bool>  delay2Enabled        { false };
    std::atomic<int>   delay2Mode           { static_cast<int>(DelayMode::Digital) };
    std::atomic<bool> delay2Sync { false };
    std::atomic<int>   delay2Subdiv         { static_cast<int>(DelaySubdivision::Quarter) };
    std::atomic<int>   delay2SubdivB        { static_cast<int>(DelaySubdivision::EighthDot) };
    std::atomic<float> delay2TimeAMs        { 500.0f };
    std::atomic<float> delay2TimeBMs        { 375.0f };
    std::atomic<float> delay2Feedback       { 0.36f };
    std::atomic<float> delay2Mix            { 0.26f };
    std::atomic<float> delay2Mod            { 0.25f };
    std::atomic<float> delay2Spread         { 0.85f };
    std::atomic<float> delay2LowCutHz       { 140.0f };
    std::atomic<float> delay2HighCutHz      { 5500.0f };
    std::atomic<float> delay2Ducking        { 0.0f };
    std::atomic<float> delay2DuckReleaseMs  { 180.0f };
    std::atomic<bool>  delay2Trails         { true };

    // Independent controls for the two reverb slots.
    CodexControls codex, codex2;
    HexControls hex, hex2;
    ShimmerControls shimmer, shimmer2;
    std::atomic<bool>  reverbEnabled       { true };
    std::atomic<int>   reverbMode          { static_cast<int>(ReverbMode::Hall) };
    std::atomic<float> reverbPreDelayMs    { 28.0f };   // 0 .. 250 ms
    std::atomic<float> reverbDecay         { 0.58f };   // 0.0 .. 1.0 (maps 0.25s .. 20s)
    std::atomic<float> reverbTone          { 0.55f };   // 0.0 .. 1.0 (dark .. airy)
    std::atomic<float> reverbMod           { 0.35f };   // 0.0 .. 1.0 lush FDN tank modulation (0% = static tank)
    std::atomic<float> reverbDrip          { 0.48f };   // 0.0 .. 1.0 (Spring Tank Drip / Splash)
    std::atomic<float> reverbShimmer       { 0.35f };   // 0.0 .. 1.0
    std::atomic<float> reverbMix           { 0.34f };   // 0.0 .. 1.0
    std::atomic<float> reverbDucking       { 0.0f };    // 0.0 .. 1.0 Clean-DI wet ducking
    std::atomic<float> reverbDuckReleaseMs { 180.0f };  // 50 .. 400 ms ducking release
    std::atomic<bool>  reverbTrails        { true };
    std::atomic<bool>  reverbFreeze        { false };   // Latching / Momentary infinite pad sustain

    // Secondary Stereo Reverb Pool Slot (Reverb 2 — sleeps 0% CPU when not on chain!)
    std::atomic<bool>  reverb2Enabled       { false };
    std::atomic<int>   reverb2Mode          { static_cast<int>(ReverbMode::Cloud) };
    std::atomic<float> reverb2PreDelayMs    { 35.0f };
    std::atomic<float> reverb2Decay         { 0.75f };
    std::atomic<float> reverb2Tone          { 0.58f };
    std::atomic<float> reverb2Mod           { 0.40f };
    std::atomic<float> reverb2Drip          { 0.48f };
    std::atomic<float> reverb2Shimmer       { 0.30f };
    std::atomic<float> reverb2Mix           { 0.38f };
    std::atomic<float> reverb2Ducking       { 0.0f };
    std::atomic<float> reverb2DuckReleaseMs { 180.0f };
    std::atomic<bool>  reverb2Trails        { true };
    std::atomic<bool>  reverb2Freeze        { false };

    // -------------------------------------------------------------------------
    // Section 6C: Built-In 12-Key Worship Pad Synth (Preset-Independent, Post-Tuner-Mute!)
    // -------------------------------------------------------------------------
    std::atomic<bool>  padEnabled       { false };
    std::atomic<int>   padKey           { 7 };       // 0=C .. 7=G .. 11=B
    std::atomic<float> padLevelDb       { -14.0f };  // -36.0 .. 0.0 dB
    std::atomic<float> padTone          { 0.40f };   // 0.0 .. 1.0 (250 Hz .. 2800 Hz)
    std::atomic<float> padShimmer       { 0.35f };   // 0.0 .. 1.0 (+2 oct / fifth airy overtone)

    // -------------------------------------------------------------------------
    // Section 6D: Global Output EQ (PHONES vs PA/FOH — Preset-Independent!)
    // -------------------------------------------------------------------------
    std::atomic<bool>  globalEqBypass      { false };
    std::atomic<float> stereoWidth { 1.0f };
    std::atomic<bool> monoCheck { false }; // local audition only, never saved
    std::atomic<float> stereoCorrelation { -2.0f }; // -2 = insufficient signal
    std::atomic<float> monoLossDb[4] { 1.f, 1.f, 1.f, 1.f }; // full, low, mid, high. +1 = silence
    std::atomic<int>   globalEqProfile     { 0 };       // 0 = PHONES, 1 = PA / FOH
    std::atomic<float> globalEqHpfHz       { 40.0f };   // 20 .. 150 Hz
    std::atomic<float> globalEqLowShelfDb  { 0.0f };    // -12 .. +12 dB
    std::atomic<float> globalEqLowMidDb    { 0.0f };    // -12 .. +12 dB
    std::atomic<float> globalEqHighMidDb   { 0.0f };    // -12 .. +12 dB
    std::atomic<float> globalEqHighShelfDb { 0.0f };    // -12 .. +12 dB
    std::atomic<float> globalEqLpfHz       { 18000.0f };// 5000 .. 20000 Hz

    // Global UI Accessibility: Text Size / Stage Zoom (0 = A 100%, 1 = A+ 115%, 2 = A++ 130%)
    std::atomic<int>   textSizeMode        { 0 };

    // CALL MODE (Secondary Virtual Mic Stream to VB-Cable + Auto-Switch Shared Audio)
    // Always boots OFF so normal practice starts in low-latency ASIO / Exclusive mode!
    std::atomic<bool>  callModeEnabled      { false };
    std::atomic<bool>  callAutoSwitchShared { true };
    std::atomic<float> callSendLevelDb      { -3.0f };  // -24.0 .. +6.0 dB
    std::atomic<bool>  callSendMuted        { false };
    std::atomic<bool>  callMicIn1Enabled    { false };  // Optional clean Voice Mic IN 1 -> Call Stream ONLY
    std::atomic<float> callMicLevelDb       { 0.0f };   // -24.0 .. +12.0 dB
    std::atomic<float> callSendPeakL        { 0.0f };   // Live Call Send L meter telemetry
    std::atomic<float> callSendPeakR        { 0.0f };   // Live Call Send R meter telemetry
    std::atomic<bool>  callStreamActive     { false };  // True when secondary virtual cable stream is live

    // Phase 9: Performance Quality Mode & Anti-Freeze Overload Watchdog (saved in global_settings.json)
    std::atomic<int>   audioQualityMode    { static_cast<int>(AudioQualityMode::Ultra) }; // 0 = ULTRA (4x), 1 = BALANCED (2x)
    std::atomic<bool>  autoProtectEnabled  { true };  // Gracefully protects OS/ears on sustained >92% overload (>1.5s)
    std::atomic<bool>  autoProtectTripped  { false }; // Set by Watchdog until user clears
    std::atomic<bool>  dspOverloadActive   { false }; // Flashing HUD warning state

    // -------------------------------------------------------------------------
    // BPM-synced practice metronome
    std::atomic<bool>  metroEnabled        { false };
    std::atomic<int>   metroTimeSig        { static_cast<int>(MetroTimeSig::FourFour) };
    std::atomic<int>   metroSubdiv         { static_cast<int>(MetroSubdiv::Quarter) };
    std::atomic<int>   metroSound          { static_cast<int>(MetroSound::Woodblock) };
    std::atomic<bool>  metroAccentBeat1    { true };
    std::atomic<float> metroSwingPercent   { 50.0f };  // 50.0 (Straight) .. 67.0% (Triplet Shuffle)
    std::atomic<float> metroVolumeDb       { -8.0f };  // -36.0 .. 0.0 dB
    std::atomic<int>   metroCurrentBeat    { 0 };      // 0 .. beatsPerBar-1 (telemetry)
    std::atomic<float> metroBeatPulse      { 0.0f };   // 0.0 .. 1.0 flashing LED telemetry

    // -------------------------------------------------------------------------
    // Section 7: Output Stage & Programmable CTRL Macros / Expression
    // -------------------------------------------------------------------------
    std::atomic<float> presetTrimDb { 0.f };
    ChainEqControl chainEq;
    SceneMorphSettings sceneMorph; // message thread only
    std::atomic<float> morphPedal {-1.f};
    static constexpr int trimCount = static_cast<int>(ChainNodeType::Count);
    std::array<std::atomic<float>, trimCount> blockTrimDb {};
    std::atomic<int> previewBlock { 0 };
    // Only the message thread owns these handles. DSP retains each instance across routing fades.
    std::array<std::shared_ptr<RigState>,16> instances {};
    juce::String instanceAsset;
    std::atomic<bool> instanceOn {true};
    std::atomic<float> swellAttack {350}, swellRelease {120}, swellSensitivity {60}, swellCurve {50};

    void enableInstance(ChainNodeType n, bool on)
    {
        using N = ChainNodeType;
        instanceOn = on;
        switch (n)
        {
            case N::Gate: gateEnabled = on; break;
            case N::Comp: compEnabled = on; break;
            case N::Pog:
                pogEnabled = on && fxMode==0;
                whammyEnabled = on && fxMode==1;
                octaveEnabled = on && fxMode==2;
                break;
            case N::Wah: wahEnabled = on; break;
            case N::Bb: bbEnabled = on; break;
            case N::AmpA: ampEnabled = on; break;
            case N::CabA: cabEnabled = on; break;
            case N::Mod: modEnabled = on; break;
            case N::Delay: delayEnabled = on; break;
            case N::Reverb: reverbEnabled = on; break;
            case N::Eq: chainEq.enabled = on; break;
            default: break;
        }
    }
    std::atomic<uint64_t> matchActiveMask { 0 };

    uint64_t activeMatchBlocks(uint64_t placed) const noexcept
    {
        using N = ChainNodeType;
        uint64_t mask = 0;
        auto add = [&](N n, bool on) { if (on) mask |= 1u << unsigned(n); };
        add(N::Gate, gateEnabled);
        add(N::Comp, compEnabled);
        add(N::Eq, chainEq.enabled);
        add(N::Pog, pogEnabled || octaveEnabled);
        add(N::Whammy, whammyEnabled);
        add(N::Wah, wahEnabled);
        add(N::Ts8, ts8Enabled);
        add(N::Bb, bbEnabled);
        add(N::AmpA, ampEnabled);
        add(N::AmpB, ampBEnabled);
        add(N::CabA, cabEnabled && !cabAutoBypassed);
        add(N::CabB, cabBEnabled && !cabBAutoBypassed);
        add(N::SoloBoost, soloBoostDb.load() > 0.f);
        add(N::Mod, modEnabled);
        add(N::Mod2, mod2Enabled);
        add(N::Delay, delayEnabled);
        add(N::Delay2, delay2Enabled);
        add(N::Reverb, reverbEnabled);
        add(N::Reverb2, reverb2Enabled);
        return mask & placed;
    }

    float sumTrim(uint64_t active, int replace = -1, float proposed = 0.f) const noexcept
    {
        float total = replace == 0 ? proposed : presetTrimDb.load();
        for (int i = 1; i < trimCount; ++i)
            if (active & (1ull << i))
                total += replace == i ? proposed : blockTrimDb[i].load(std::memory_order_relaxed);
        return total;
    }
    float outputTrim(uint64_t active, int replace = -1, float proposed = 0.f) const noexcept
    {
        return std::clamp(sumTrim(active, replace, proposed), -12.f, 6.f);
    }
    std::atomic<float> previewTrimDb { -100.f }; // sentinel, never saved
    std::atomic<float> masterVolumeDb   { -18.0f };  // -60.0 .. +12.0 dB (locked to -18 dB on all patches)
    std::atomic<bool>  ctrlActive[4]    { false, false, false, false }; // CTRL 1..4 live states
    std::atomic<float> expPedalValue    { 0.0f };    // 0.0 .. 1.0 global Expression Pedal source

    // -------------------------------------------------------------------------
    // Live Real-Time Telemetry (Written by Audio Thread, Read by UI)
    // -------------------------------------------------------------------------
    std::atomic<float>    inputPeakLinear  { 0.0f };
    std::atomic<float>    inputRmsLinear   { 0.0f };
    std::atomic<bool>     inputClipped     { false };

    std::atomic<float>    gateReductionDb  { 0.0f };
    std::atomic<float>    compReductionDb  { 0.0f };    // 0 .. -20 dB live compressor GR
    std::atomic<float>    delayDuckGrDb    { 0.0f };    // 0 .. -18 dB live delay ducking GR
    std::atomic<float>    reverbDuckGrDb   { 0.0f };    // 0 .. -18 dB live reverb ducking GR

    std::atomic<bool>     namModelLoaded     { false };
    std::atomic<double>   namExpectedRate    { 0.0 };   // 0 = no model, else Hz (e.g. 48000)
    std::atomic<bool>     namRateMismatch    { false }; // true when model SR != host SR (resampled)
    std::atomic<bool>     namBModelLoaded    { false };
    std::atomic<double>   namBExpectedRate   { 0.0 };
    std::atomic<bool>     namBRateMismatch   { false };
    std::atomic<bool>     cabIrLoaded        { false };
    std::atomic<bool>     cabIrBLoaded       { false };

    std::atomic<float>    outputPeakL      { 0.0f };
    std::atomic<float>    outputPeakR      { 0.0f };
    std::atomic<float>    outputRmsL       { 0.0f };
    std::atomic<float>    outputRmsR       { 0.0f };

    std::atomic<float>    limiterGrDb      { 0.0f };
    std::atomic<bool>     limiterActive    { false };
    std::atomic<uint32_t> nanFaultCount    { 0 };

    std::atomic<float>    cpuLoadPercent   { 0.0f };
    std::atomic<float>    cpuPeakPercent   { 0.0f };
    std::atomic<float>    worstBlockMs     { 0.0f };  // Rolling 1-second worst-case audio callback time (ms)
    std::atomic<float>    audioBudgetMs    { 2.67f }; // blockSize / sampleRate * 1000.0 (e.g. 1.33 ms @ 64 smp)
    std::atomic<bool>     stageProfilerEnabled { false }; // True only while Telemetry dialog is open
    std::atomic<float>    stagePeakInputMs { 0.0f };  // Rolling 1s peak: Input / Gate
    std::atomic<float>    stagePeakPitchMs { 0.0f };  // Rolling 1s peak: Pitch / Mod / Comp / Wah
    std::atomic<float>    stagePeakDriveMs { 0.0f };  // Rolling 1s peak: 4x Drives
    std::atomic<float>    stagePeakAmpMs   { 0.0f };  // Rolling 1s peak: Amps (NAM / 4x DSP)
    std::atomic<float>    stagePeakCabMs   { 0.0f };  // Rolling 1s peak: Dual Cab IR
    std::atomic<float>    stagePeakAmbMs   { 0.0f };  // Rolling 1s peak: Delay / Reverb
    std::atomic<uint32_t> xrunCount        { 0 };
    std::atomic<uint32_t> activeModuleMask { 0 };     // Bitmask of ActiveModuleBit (ACTIVE vs SLEEP 0%)
    std::atomic<float>    processRamMb     { 0.0f };  // Polled at 1 Hz on UI thread via GetProcessMemoryInfo
    std::atomic<uint32_t> reapedObjCount   { 0 };     // Lifetime count of safely freed off-RT NAM/Track objects
    std::atomic<float>    driverLatencyMs  { 0.0f };  // (inputLatency + outputLatency) / sr * 1000
    std::atomic<float>    dspLatencyMs     { 0.0f };  // Live added DSP latency (0.0 ms when pitch off!)
    std::atomic<float>    latencyMs        { 0.0f };  // Total Rig Latency = driverLatencyMs + dspLatencyMs
    std::atomic<double>   sampleRate       { 48000.0 };
    std::atomic<int>      bufferSize       { 128 };
};

// The editor and the offline reference render share the same starting sound.
inline void loadCodexGlory(RigState& s, bool second) noexcept
{
    (second ? s.codex2 : s.codex).set({ 0.74f, 1.16f, 168.0f, 0.18f, 0.11f, 0.42f });
    (second ? s.reverb2PreDelayMs : s.reverbPreDelayMs).store(54.0f);
    (second ? s.reverb2Decay : s.reverbDecay).store(0.75f);
    (second ? s.reverb2Tone : s.reverbTone).store(0.68f);
    (second ? s.reverb2Mod : s.reverbMod).store(0.42f);
    (second ? s.reverb2Shimmer : s.reverbShimmer).store(0.46f);
    (second ? s.reverb2Mix : s.reverbMix).store(0.44f);
    (second ? s.reverb2Ducking : s.reverbDucking).store(0.22f);
    (second ? s.reverb2DuckReleaseMs : s.reverbDuckReleaseMs).store(380.0f);
    (second ? s.reverb2Mode : s.reverbMode).store(static_cast<int>(ReverbMode::Codex));
}

} // namespace worship
