#include "Audio/AssignManager.h"
#include "UI/PixelArtAssets.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace worship
{

namespace
{
struct ParamMeta
{
    RigParamId     id;
    const char*    key;
    const char*    group;
    const char*    display;
    ParamValueKind kind;
    float          physMin;
    float          physMax;
    const char*    unit;
    int            decimals;
};

static constexpr ParamMeta kParamTable[] = {
    { RigParamId::SoloBoostDb,    "SoloBoostDb",    "Output", "Solo Boost",       ParamValueKind::Continuous,  0.0f,    6.0f,  " dB", 1 },
    { RigParamId::MasterVolumeDb, "MasterVolumeDb", "Output", "Master Volume",    ParamValueKind::Continuous, -60.0f,  12.0f,  " dB", 1 },

    { RigParamId::InputGainDb,       "InputGainDb",       "Input",  "Input Trim",       ParamValueKind::Continuous, -12.0f,  24.0f,  " dB", 1 },
    { RigParamId::GateEnabled,       "GateEnabled",       "Input",  "Noise Gate",       ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },

    { RigParamId::CompEnabled,       "CompEnabled",       "Comp",   "Comp Bypass",      ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::CompSustain,       "CompSustain",       "Comp",   "Comp Sustain",     ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::CompBlend,         "CompBlend",         "Comp",   "Comp Blend",       ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::CompLevelDb,       "CompLevelDb",       "Comp",   "Comp Level",       ParamValueKind::Continuous, -12.0f,  18.0f,  " dB", 1 },

    { RigParamId::PogEnabled,     "PogEnabled",     "POG",    "POG Bypass",       ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::PogDry,         "PogDry",         "POG",    "POG Dry",          ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::PogSubOct,      "PogSubOct",      "POG",    "POG Sub (-1)",     ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::PogOctUp,       "PogOctUp",       "POG",    "POG +1 Oct",       ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::PogOct2Up,      "PogOct2Up",      "POG",    "POG +2 Oct",       ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::PogToneHz,      "PogToneHz",      "POG",    "POG Tone LPF",     ParamValueKind::Continuous, 800.0f,14000.0f, " Hz", 0 },
    { RigParamId::PogAttackMs,    "PogAttackMs",    "POG",    "POG Attack Swell", ParamValueKind::Continuous,   0.0f, 800.0f,  " ms", 0 },
    { RigParamId::PogSwellAll,    "PogSwellAll",    "POG",    "POG Swell Mode",   ParamValueKind::Discrete,     0.0f,   1.0f,  "",    0 },

    { RigParamId::WhammyEnabled,  "WhammyEnabled",  "Whammy", "Whammy Bypass",    ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::WhammyMode,     "WhammyMode",     "Whammy", "Whammy Mode",      ParamValueKind::Discrete,     0.0f,   4.0f,  "",    0 },
    { RigParamId::WhammyPosition, "WhammyPosition", "Whammy", "Whammy Treadle",   ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::WhammyMix,      "WhammyMix",      "Whammy", "Whammy Mix",       ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },

    { RigParamId::WahEnabled,     "WahEnabled",     "Wah",    "Wah Bypass",       ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::WahMode,        "WahMode",        "Wah",    "Wah Mode",         ParamValueKind::Discrete,     0.0f,   1.0f,  "",    0 },
    { RigParamId::WahVoice,       "WahVoice",       "Wah",    "Wah Voice",        ParamValueKind::Discrete,     0.0f,   2.0f,  "",    0 },
    { RigParamId::WahPosition,    "WahPosition",    "Wah",    "Wah Position",     ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::WahSensitivity, "WahSensitivity", "Wah",    "Auto-Wah Sens",    ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::WahMix,         "WahMix",         "Wah",    "Wah Mix",          ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },

    { RigParamId::DriveOrderSwap, "DriveOrderSwap", "Drives", "Drive Order Swap", ParamValueKind::Discrete,     0.0f,   1.0f,  "",    0 },
    { RigParamId::Ts8Enabled,     "Ts8Enabled",     "Drives", "OD 2 Bypass",      ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::Ts8Drive,       "Ts8Drive",       "Drives", "TS8 Drive",        ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::Ts8Tone,        "Ts8Tone",        "Drives", "TS8 Tone",         ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::Ts8Level,       "Ts8Level",       "Drives", "TS8 Level",        ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::BbEnabled,      "BbEnabled",      "Drives", "OD 1 Bypass",      ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::BbGain,         "BbGain",         "Drives", "OD 1 Gain",          ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::BbVolume,       "BbVolume",       "Drives", "OD 1 Volume",        ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::BbBassDb,       "BbBassDb",       "Drives", "OD 1 Bass",          ParamValueKind::Continuous, -15.0f,  15.0f,  " dB", 1 },
    { RigParamId::BbTrebleDb,     "BbTrebleDb",     "Drives", "OD 1 Treble",        ParamValueKind::Continuous, -15.0f,  15.0f,  " dB", 1 },

    { RigParamId::AmpEnabled,       "AmpEnabled",       "Amp",    "Amp Bypass",       ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::AmpMode,          "AmpMode",          "Amp",    "Amp Mode",         ParamValueKind::Discrete,     0.0f,   4.0f,  "",    0 },
    { RigParamId::AmpGain,          "AmpGain",          "Amp",    "Amp Gain",         ParamValueKind::Continuous,   0.0f,  10.0f,  "",    1 },
    { RigParamId::AmpMaster,        "AmpMaster",        "Amp",    "Amp Master",       ParamValueKind::Continuous,   0.0f,  10.0f,  "",    1 },
    { RigParamId::AmpFusionRock,    "AmpFusionRock",    "Amp",    "Fusion Voicing",   ParamValueKind::Discrete,     0.0f,   1.0f,  "",    0 },
    { RigParamId::AmpFusionMidBoost,"AmpFusionMidBoost","Amp",    "Fusion PAB Mid",   ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::NamInputDb,       "NamInputDb",       "Amp",    "NAM Input",        ParamValueKind::Continuous, -18.0f,  18.0f,  " dB", 1 },
    { RigParamId::NamOutputDb,      "NamOutputDb",      "Amp",    "NAM Output",       ParamValueKind::Continuous, -24.0f,  24.0f,  " dB", 1 },

    { RigParamId::CabEnabled,     "CabEnabled",     "Cab",    "Cab Bypass",       ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::CabIrBlend,     "CabIrBlend",     "Cab",    "Dual IR Blend",    ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::CabStereoSpread,"CabStereoSpread","Cab",    "Cab IR Routing",   ParamValueKind::Discrete,     0.0f,   1.0f,  "",    0 },
    { RigParamId::CabLowCutHz,    "CabLowCutHz",    "Cab",    "Cab Low-Cut",      ParamValueKind::Continuous,  20.0f, 250.0f,  " Hz", 0 },
    { RigParamId::CabHighCutHz,   "CabHighCutHz",   "Cab",    "Cab High-Cut",     ParamValueKind::Continuous,3000.0f,18000.0f, " Hz", 0 },

    { RigParamId::ModEnabled,     "ModEnabled",     "Mod",    "Mod Bypass",       ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::ModMode,        "ModMode",        "Mod",    "Mod Mode",         ParamValueKind::Discrete,     0.0f,   4.0f,  "",    0 },
    { RigParamId::ModSync,        "ModSync",        "Mod",    "Mod Rate Mode",    ParamValueKind::Discrete,     0.0f,   1.0f,  "",    0 },
    { RigParamId::ModDepth,       "ModDepth",       "Mod",    "Mod Depth",        ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::ModMix,         "ModMix",         "Mod",    "Mod Mix",          ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },

    { RigParamId::DelayEnabled,   "DelayEnabled",   "Delay",  "Delay Bypass",     ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::DelayMode,      "DelayMode",      "Delay",  "Delay Type",       ParamValueKind::Discrete,     0.0f,   7.0f,  "",    0 },
    { RigParamId::DelaySubdiv,    "DelaySubdiv",    "Delay",  "Delay Subdiv A",   ParamValueKind::Discrete,     0.0f,  16.0f,  "",    0 },
    { RigParamId::DelayFeedback,  "DelayFeedback",  "Delay",  "Delay Feedback",   ParamValueKind::Continuous,   0.0f,  95.0f,  "%",   0 },
    { RigParamId::DelayMix,       "DelayMix",       "Delay",  "Delay Mix",        ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::DelayMod,       "DelaySpread",    "Delay",  "Delay Spread",     ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::DelayHighCutHz,     "DelayHighCutHz",     "Delay",  "Delay High-Cut",   ParamValueKind::Continuous,1200.0f,16000.0f, " Hz", 0 },
    { RigParamId::DelayDucking,       "DelayDucking",       "Delay",  "Delay Ducking",    ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::DelayDuckReleaseMs, "DelayDuckReleaseMs", "Delay",  "Delay Duck Rel",   ParamValueKind::Continuous,  50.0f, 400.0f,  " ms", 0 },
    { RigParamId::DelayTrails,        "DelayTrails",        "Delay",  "Delay Trails",     ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },

    { RigParamId::ReverbEnabled,      "ReverbEnabled",      "Reverb", "Reverb Bypass",    ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::ReverbMode,         "ReverbMode",         "Reverb", "Reverb Type",      ParamValueKind::Discrete,     0.0f,   float(lastReverbMode),  "",    0 },
    { RigParamId::ReverbDecay,        "ReverbDecay",        "Reverb", "Reverb Decay",     ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::ReverbTone,         "ReverbTone",         "Reverb", "Reverb Tone",      ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::ReverbMod,          "ReverbDrip",         "Reverb", "Spring Drip",      ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::ReverbShimmer,      "ReverbShimmer",      "Reverb", "Reverb Shimmer",   ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::ReverbMix,          "ReverbMix",          "Reverb", "Reverb Mix",       ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::ReverbDucking,      "ReverbDucking",      "Reverb", "Reverb Ducking",   ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },
    { RigParamId::ReverbDuckReleaseMs,"ReverbDuckReleaseMs","Reverb", "Reverb Duck Rel",  ParamValueKind::Continuous,  50.0f, 400.0f,  " ms", 0 },
    { RigParamId::ReverbFreeze,       "ReverbFreeze",       "Reverb", "Reverb Freeze",    ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::ReverbTrails,       "ReverbTrails",       "Reverb", "Reverb Trails",    ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },

    { RigParamId::PadEnabled,     "PadEnabled",     "Pad",    "Worship Pad ON",   ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::PadLevelDb,     "PadLevelDb",     "Pad",    "Pad Level",        ParamValueKind::Continuous, -36.0f,   0.0f,  " dB", 1 },
    { RigParamId::PadTone,        "PadTone",        "Pad",    "Pad Brightness",   ParamValueKind::Continuous,   0.0f, 100.0f,  "%",   0 },

    { RigParamId::MetroEnabled,      "MetroEnabled",      "Studio", "Metronome ON",     ParamValueKind::Bool,         0.0f,   1.0f,  "",    0 },
    { RigParamId::MetroVolumeDb,     "MetroVolumeDb",     "Studio", "Metronome Vol",    ParamValueKind::Continuous, -36.0f,   0.0f,  " dB", 1 },
    { RigParamId::MetroSwingPercent, "MetroSwingPercent", "Studio", "Metronome Swing",  ParamValueKind::Continuous,  50.0f,  67.0f,  "%",   0 },
    { RigParamId::PogSub2Oct, "PogSub2Oct", "POG", "POG Sub (-2)", ParamValueKind::Continuous, 0.0f, 100.0f, "%", 0 },
    { RigParamId::PogDetune, "PogDetune", "POG", "POG Detune", ParamValueKind::Continuous, 0.0f, 15.0f, " ct", 1 }
};

static_assert(std::size(kParamTable) == static_cast<size_t>(RigParamId::Hex1),
              "kParamTable must match RigParamId enum 1-to-1");

static constexpr ParamMeta extendedParams[] = {
    {RigParamId::Od2Gain, "Od2Gain", "OD 2", "Gain", ParamValueKind::Continuous,0,100,"%",0},
    {RigParamId::Od2Volume, "Od2Volume", "OD 2", "Volume", ParamValueKind::Continuous,0,100,"%",0},
    {RigParamId::Od2BassDb, "Od2BassDb", "OD 2", "Bass", ParamValueKind::Continuous,-15,15," dB",1},
    {RigParamId::Od2TrebleDb, "Od2TrebleDb", "OD 2", "Treble", ParamValueKind::Continuous,-15,15," dB",1},
    {RigParamId::AmpBGain, "AmpBGain", "Amp B", "Amp B Gain", ParamValueKind::Continuous,0,10,"",1},
    {RigParamId::Od1Ts8Drive, "Od1Ts8Drive", "OD 1", "TS8 Drive", ParamValueKind::Continuous,0,100,"%",0}
};
static_assert(std::size(extendedParams)==int(RigParamId::Count)-int(RigParamId::Od2Gain));

inline const ParamMeta& getMeta(RigParamId id) noexcept
{
    static constexpr ParamMeta hex[] = {
        {RigParamId::Hex1, "", "HEX 1", "", ParamValueKind::Continuous,0,100,"%",1},
        {RigParamId::Hex2, "", "HEX 2", "", ParamValueKind::Continuous,0,100,"%",1}
    };
    const int idx = std::clamp(static_cast<int>(id), 0, static_cast<int>(RigParamId::Count) - 1);
    if (idx >= int(RigParamId::Od2Gain)) return extendedParams[idx-int(RigParamId::Od2Gain)];
    if (idx >= int(RigParamId::Hex1)) return hex[idx >= int(RigParamId::Hex2)];
    return kParamTable[idx];
}
int hexIndex(RigParamId id) noexcept
{
    if (id < RigParamId::Hex1 || id >= RigParamId::Od2Gain) return -1;
    return int(id) - int(id >= RigParamId::Hex2 ? RigParamId::Hex2 : RigParamId::Hex1);
}
} // namespace

AssignManager::AssignManager()
{
    ctrlMacros = makeDefaultCtrlMacros();
    rtPrevCcVal.fill(0);
    rtToggleState.fill(false);
    syncToRtTable();
}

std::array<CtrlMacroConfig, AssignManager::kNumCtrlMacros> AssignManager::makeDefaultCtrlMacros()
{
    std::array<CtrlMacroConfig, kNumCtrlMacros> arr;
    arr[0] = { "SOLO",    CtrlColor::Gold,    false };
    arr[1] = { "AMBIENT", CtrlColor::Cyan,    false };
    arr[2] = { "CTRL 3",  CtrlColor::Emerald, false };
    arr[3] = { "CTRL 4",  CtrlColor::Violet,  false };
    return arr;
}

void AssignManager::loadPresetConfig(const std::array<CtrlMacroConfig, kNumCtrlMacros>& macros,
                                     const std::vector<AssignSlot>& slots,
                                     RigState& state)
{
    ctrlMacros = macros;
    cancelLearn();
    assignSlots.clear();
    const size_t limit = std::min<size_t>(slots.size(), kMaxAssignSlots);
    for (size_t i = 0; i < limit; ++i)
        assignSlots.push_back(slots[i]);

    for (int i = 0; i < kNumCtrlMacros; ++i)
        state.ctrlActive[i].store(false, std::memory_order_relaxed);
    state.soloBoostDb.store(0.0f, std::memory_order_relaxed);

    rtToggleState.fill(false);
    syncToRtTable();
}

void AssignManager::exportPresetConfig(std::array<CtrlMacroConfig, kNumCtrlMacros>& macrosOut,
                                       std::vector<AssignSlot>& slotsOut) const
{
    macrosOut = ctrlMacros;
    slotsOut  = assignSlots;
}

int AssignManager::countAssignsForCtrl(int ctrlIdx) const noexcept
{
    if (ctrlIdx < 0 || ctrlIdx >= kNumCtrlMacros)
        return 0;
    const auto want = static_cast<AssignSourceType>(ctrlIdx);
    int count = 0;
    for (const auto& s : assignSlots)
        if (s.enabled && s.source == want)
            ++count;
    return count;
}

bool AssignManager::addSlot(const AssignSlot& slot)
{
    if (static_cast<int>(assignSlots.size()) >= kMaxAssignSlots)
        return false;
    assignSlots.push_back(slot);
    syncToRtTable();
    return true;
}

void AssignManager::removeSlot(int index)
{
    if (index < 0 || index >= static_cast<int>(assignSlots.size()))
        return;
    assignSlots.erase(assignSlots.begin() + index);
    syncToRtTable();
}

void AssignManager::addQuickSoloCombo(int ctrlIdx)
{
    const auto src = static_cast<AssignSourceType>(std::clamp(ctrlIdx, 0, kNumCtrlMacros - 1));
    ctrlMacros[static_cast<size_t>(src)].label = "SOLO";
    ctrlMacros[static_cast<size_t>(src)].color = CtrlColor::Gold;

    const std::array<AssignSlot, 5> combo = {{
        { true, src, 20, 0, RigParamId::Ts8Enabled,  0.0f, 1.0f,              AssignTriggerMode::Toggle },
        { true, src, 20, 0, RigParamId::SoloBoostDb, 0.0f, 2.5f / 6.0f,       AssignTriggerMode::Toggle },
        { true, src, 20, 0, RigParamId::DelayMode,   3.0f, 1.0f,              AssignTriggerMode::Toggle }, // Dual -> Tape
        { true, src, 20, 0, RigParamId::DelayMix,    0.30f, 0.22f,            AssignTriggerMode::Toggle },
        { true, src, 20, 0, RigParamId::ReverbMix,   0.34f, 0.24f,            AssignTriggerMode::Toggle }
    }};

    for (const auto& s : combo)
        if (static_cast<int>(assignSlots.size()) < kMaxAssignSlots)
            assignSlots.push_back(s);

    syncToRtTable();
}

void AssignManager::syncToRtTable() noexcept
{
    for (int i = 0; i < kMaxAssignSlots; ++i)
    {
        auto& dst = rtSlots[static_cast<size_t>(i)];
        if (i < static_cast<int>(assignSlots.size()))
        {
            const auto& s = assignSlots[static_cast<size_t>(i)];
            dst.source.store(static_cast<int>(s.source), std::memory_order_relaxed);
            dst.midiCc.store(std::clamp(s.midiCc, 0, 127), std::memory_order_relaxed);
            dst.midiChannel.store(std::clamp(s.midiChannel, 0, 16), std::memory_order_relaxed);
            dst.target.store(static_cast<int>(s.target), std::memory_order_relaxed);
            dst.minValue.store(s.minValue, std::memory_order_relaxed);
            dst.maxValue.store(s.maxValue, std::memory_order_relaxed);
            dst.triggerMode.store(static_cast<int>(s.triggerMode), std::memory_order_relaxed);
            dst.curve.store(int(s.curve), std::memory_order_relaxed);
            dst.enabled.store(s.enabled, std::memory_order_release);
        }
        else
        {
            dst.enabled.store(false, std::memory_order_release);
        }
    }
}

void AssignManager::applyInterpolatedSlot(RigParamId target, float minV, float maxV, float t01, RigState& state) noexcept
{
    const float t = std::clamp(t01, 0.0f, 1.0f);
    const auto kind = getParamValueKind(target);
    if (kind == ParamValueKind::Bool)
    {
        const float raw = minV + t * (maxV - minV);
        writeParamToState(target, raw >= 0.5f ? 1.0f : 0.0f, state);
    }
    else if (kind == ParamValueKind::Discrete)
    {
        const float raw = minV + t * (maxV - minV);
        writeParamToState(target, std::round(raw), state);
    }
    else
    {
        writeParamToState(target, std::clamp(minV + t * (maxV - minV), 0.0f, 1.0f), state);
    }
}

bool AssignManager::toggleCtrl(int ctrlIdx, RigState& state)
{
    if (ctrlIdx < 0 || ctrlIdx >= kNumCtrlMacros)
        return false;
    const bool next = !state.ctrlActive[ctrlIdx].load(std::memory_order_relaxed);
    return setCtrlState(ctrlIdx, next, state);
}

bool AssignManager::setCtrlState(int ctrlIdx, bool active, RigState& state)
{
    if (ctrlIdx < 0 || ctrlIdx >= kNumCtrlMacros)
        return false;

    state.ctrlActive[ctrlIdx].store(active, std::memory_order_relaxed);
    const auto wantSrc = static_cast<AssignSourceType>(ctrlIdx);
    const float t = active ? 1.0f : 0.0f;

    bool anyApplied = false;
    if (inEvaluateGuard)
        return false;
    inEvaluateGuard = true;

    // Evaluate ALL enabled AssignSlots for this CTRL together in one atomic lockstep pass!
    for (const auto& slot : assignSlots)
    {
        if (slot.enabled && slot.source == wantSrc)
        {
            applyInterpolatedSlot(slot.target, slot.minValue, slot.maxValue, t, state);
            anyApplied = true;
        }
    }

    inEvaluateGuard = false;
    return anyApplied;
}

bool AssignManager::evaluateInternalTrigger(AssignSourceType internalSource, bool isActive, RigState& state)
{
    if (inEvaluateGuard)
        return false;

    inEvaluateGuard = true;
    const float t = isActive ? 1.0f : 0.0f;
    bool anyApplied = false;

    for (const auto& slot : assignSlots)
    {
        if (slot.enabled && slot.source == internalSource)
        {
            applyInterpolatedSlot(slot.target, slot.minValue, slot.maxValue, t, state);
            anyApplied = true;
        }
    }

    inEvaluateGuard = false;
    return anyApplied;
}

float AssignManager::shape(float position, AssignCurve curve) noexcept
{
    const float t = std::clamp(position,0.f,1.f);
    if (t==0 || t==1) return t;
    if (curve==AssignCurve::Exponential) return std::expm1(t * 2.f) / 6.3890561f;
    if (curve==AssignCurve::Logarithmic) return std::log1p(t * 6.3890561f) * .5f;
    return t;
}

bool AssignManager::evaluateExpPedalUi(float norm01, RigState& state)
{
    const float t = std::clamp(norm01, 0.0f, 1.0f);
    state.expPedalValue.store(t, std::memory_order_relaxed);
    bool anyApplied = false;
    for (const auto& slot : assignSlots)
    {
        if (slot.enabled && slot.source == AssignSourceType::ExpPedal)
        {
            applyInterpolatedSlot(slot.target, slot.minValue, slot.maxValue, shape(t,slot.curve), state);
            anyApplied = true;
        }
    }
    return anyApplied;
}

// =============================================================================
// REAL-TIME LOCK-FREE MIDI EVALUATION (ZERO ALLOCATIONS, ZERO LOCKS!)
// =============================================================================
bool AssignManager::processMidiCcLockFree(int ccNum, int ccVal, int midiCh, bool isExpPedalSource, RigState& state) noexcept
{
    const float norm01 = std::clamp(static_cast<float>(ccVal) / 127.0f, 0.0f, 1.0f);
    if (isExpPedalSource)
        state.expPedalValue.store(norm01, std::memory_order_relaxed);

    bool anyApplied = false;

    for (int i = 0; i < kMaxAssignSlots; ++i)
    {
        const auto& s = rtSlots[static_cast<size_t>(i)];
        if (!s.enabled.load(std::memory_order_acquire))
            continue;

        const auto src = static_cast<AssignSourceType>(s.source.load(std::memory_order_relaxed));
        bool matches = false;

        if (src == AssignSourceType::ExpPedal && isExpPedalSource)
        {
            matches = true;
        }
        else if (src == AssignSourceType::MidiCc)
        {
            const int wantCc = s.midiCc.load(std::memory_order_relaxed);
            const int wantCh = s.midiChannel.load(std::memory_order_relaxed);
            if (wantCc == ccNum && (wantCh == 0 || wantCh == midiCh))
                matches = true;
        }

        if (!matches)
            continue;

        const auto target = static_cast<RigParamId>(std::clamp(s.target.load(std::memory_order_relaxed),
                                                               0, static_cast<int>(RigParamId::Count) - 1));
        const float minV  = s.minValue.load(std::memory_order_relaxed);
        const float maxV  = s.maxValue.load(std::memory_order_relaxed);
        const auto  mode  = static_cast<AssignTriggerMode>(s.triggerMode.load(std::memory_order_relaxed));

        const uint8_t prev = rtPrevCcVal[static_cast<size_t>(i)];
        rtPrevCcVal[static_cast<size_t>(i)] = static_cast<uint8_t>(ccVal);

        if (src == AssignSourceType::ExpPedal || mode == AssignTriggerMode::Continuous)
        {
            applyInterpolatedSlot(target, minV, maxV, shape(norm01,AssignCurve(s.curve.load(std::memory_order_relaxed))), state);
            anyApplied = true;
        }
        else if (mode == AssignTriggerMode::Momentary)
        {
            applyInterpolatedSlot(target, minV, maxV, (ccVal >= 64) ? 1.0f : 0.0f, state);
            anyApplied = true;
        }
        else // Toggle
        {
            if (ccVal >= 64 && prev < 64)
            {
                const bool next = !rtToggleState[static_cast<size_t>(i)];
                rtToggleState[static_cast<size_t>(i)] = next;
                applyInterpolatedSlot(target, minV, maxV, next ? 1.0f : 0.0f, state);
                anyApplied = true;
            }
        }
    }

    return anyApplied;
}

// =============================================================================
// Parameter Registry & Human-Readable Formatting
// =============================================================================
ParamValueKind AssignManager::getParamValueKind(RigParamId id) noexcept { return getMeta(id).kind; }
juce::String   AssignManager::getParamDisplayName(RigParamId id)
{
    if (const int i=hexIndex(id); i>=0) return juce::String(HexSettings::keys[i]).substring(3);
    return getMeta(id).display;
}
juce::String   AssignManager::getParamGroupName(RigParamId id)         { return getMeta(id).group; }
juce::String   AssignManager::getParamKey(RigParamId id)
{
    if (const int i=hexIndex(id); i>=0)
        return juce::String(id>=RigParamId::Hex2 ? "R2_" : "R1_")+HexSettings::keys[i];
    return getMeta(id).key;
}

RigParamId AssignManager::paramFromKey(const juce::String& key)
{
    if (key.startsWith("R1_") || key.startsWith("R2_"))
    {
        const auto name=key.substring(3);
        for (int i=0;i<int(HexSettings::Count);++i)
            if (name==HexSettings::keys[i])
                return RigParamId(int(key.startsWith("R2_") ? RigParamId::Hex2 : RigParamId::Hex1)+i);
    }
    for (const auto& m : kParamTable)
        if (key == m.key)
            return m.id;
    for (const auto& m : extendedParams)
        if (key == m.key) return m.id;
    return RigParamId::SoloBoostDb;
}

juce::StringArray AssignManager::getDiscreteOptions(RigParamId id)
{
    switch (id)
    {
        case RigParamId::PogSwellAll:    return { "Wet Only", "All (Dry+Wet)" };
        case RigParamId::WhammyMode:     return { "+1 Oct", "+2 Oct", "-1 Oct", "+5th", "Dive Bomb" };
        case RigParamId::WahMode:        return { "Auto-Wah", "Manual Wah" };
        case RigParamId::WahVoice:       return { "Cry Classic", "Vox Vocal", "Funk Envelope" };
        case RigParamId::DriveOrderSwap: return { "TS8 -> BB", "BB -> TS8" };
        case RigParamId::AmpMode:        return { "NAM", "AC30", "Fender", "Marshall", "Fusion" };
        case RigParamId::AmpFusionRock:  return { "Jazz", "Rock" };
        case RigParamId::CabStereoSpread:return { "Mono Blend", "Stereo Spread" };
        case RigParamId::ModMode:        return { "Stereo Chorus", "Harmonic Trem", "Optical Trem", "MicroPitch", "Phaser" };
        case RigParamId::ModSync:        return { "Free Hz", "BPM Sync" };
        case RigParamId::DelayMode:      return { "Dual Stereo", "Digital", "Analog BBD", "Tape Echo", "Multi-Head", "Ping-Pong", "Ducking", "Reverse" };
        case RigParamId::DelaySubdiv:    return { "FREE (ms)", "1/1", "1/2.", "1/2", "1/2T", "1/4.", "1/4", "1/4T", "1/8.", "1/8", "1/8T", "2/3", "1/16.", "1/16", "1/16T", "3/4", "GOLDEN" };
        case RigParamId::ReverbMode:     return { "Hall", "Plate", "Cloud", "Shimmer", "Room", "Spring", "Supernova", "Codex", "HEX" };
        default:                         return { "OFF", "ON" };
    }
}

int AssignManager::getDiscreteCount(RigParamId id) noexcept
{
    const auto& m = getMeta(id);
    if (m.kind == ParamValueKind::Bool)
        return 2;
    if (m.kind == ParamValueKind::Discrete)
        return static_cast<int>(m.physMax) + 1;
    return 0;
}

juce::String AssignManager::formatParamValue(RigParamId id, float storedValue)
{
    const auto& m = getMeta(id);
    if (m.kind == ParamValueKind::Bool)
        return storedValue >= 0.5f ? "ON" : "OFF";

    if (m.kind == ParamValueKind::Discrete)
    {
        const auto opts = getDiscreteOptions(id);
        const int idx = std::clamp(juce::roundToInt(storedValue), 0, std::max(0, opts.size() - 1));
        return opts[idx];
    }

    const float t = std::clamp(storedValue, 0.0f, 1.0f);
    const float phys = m.physMin + t * (m.physMax - m.physMin);
    const juce::String prefix = ((id == RigParamId::SoloBoostDb || id == RigParamId::CompLevelDb) && phys > 0.05f) ? "+" : "";
    return prefix + juce::String(phys, m.decimals) + m.unit;
}

float AssignManager::readParamFromState(RigParamId id, const RigState& s) noexcept
{
    if (const int i=hexIndex(id); i>=0)
        return (id>=RigParamId::Hex2 ? s.hex2 : s.hex).values[i].load(std::memory_order_relaxed);
    const auto& m = getMeta(id);
    auto toNorm = [&](float phys) noexcept -> float
    {
        return std::clamp((phys - m.physMin) / std::max(1.0e-5f, m.physMax - m.physMin), 0.0f, 1.0f);
    };

    switch (id)
    {
        case RigParamId::SoloBoostDb:    return toNorm(s.soloBoostDb.load(std::memory_order_relaxed));
        case RigParamId::MasterVolumeDb: return toNorm(s.masterVolumeDb.load(std::memory_order_relaxed));
        case RigParamId::InputGainDb:        return toNorm(s.inputGainDb.load(std::memory_order_relaxed));
        case RigParamId::GateEnabled:        return s.gateEnabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;

        case RigParamId::CompEnabled:        return s.compEnabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::CompSustain:        return s.compSustain.load(std::memory_order_relaxed);
        case RigParamId::CompBlend:          return s.compBlend.load(std::memory_order_relaxed);
        case RigParamId::CompLevelDb:        return toNorm(s.compLevelDb.load(std::memory_order_relaxed));

        case RigParamId::PogEnabled:     return s.pogEnabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::PogDry:         return s.pogDry.load(std::memory_order_relaxed);
        case RigParamId::PogSub2Oct:      return s.pogSub2Oct.load(std::memory_order_relaxed);
        case RigParamId::PogSubOct:      return s.pogSubOct.load(std::memory_order_relaxed);
        case RigParamId::PogOctUp:       return s.pogOctUp.load(std::memory_order_relaxed);
        case RigParamId::PogOct2Up:      return s.pogOct2Up.load(std::memory_order_relaxed);
        case RigParamId::PogDetune:      return toNorm(s.pogDetune.load(std::memory_order_relaxed));
        case RigParamId::PogToneHz:      return toNorm(s.pogToneHz.load(std::memory_order_relaxed));
        case RigParamId::PogAttackMs:    return toNorm(s.pogAttackMs.load(std::memory_order_relaxed));
        case RigParamId::PogSwellAll:    return s.pogSwellAll.load(std::memory_order_relaxed) ? 1.0f : 0.0f;

        case RigParamId::WhammyEnabled:  return s.whammyEnabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::WhammyMode:     return static_cast<float>(s.whammyMode.load(std::memory_order_relaxed));
        case RigParamId::WhammyPosition: return s.whammyPosition.load(std::memory_order_relaxed);
        case RigParamId::WhammyMix:      return s.whammyMix.load(std::memory_order_relaxed);

        case RigParamId::WahEnabled:     return s.wahEnabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::WahMode:        return static_cast<float>(s.wahMode.load(std::memory_order_relaxed));
        case RigParamId::WahVoice:       return static_cast<float>(s.wahVoice.load(std::memory_order_relaxed));
        case RigParamId::WahPosition:    return s.wahPosition.load(std::memory_order_relaxed);
        case RigParamId::WahSensitivity: return s.wahSensitivity.load(std::memory_order_relaxed);
        case RigParamId::WahMix:         return s.wahMix.load(std::memory_order_relaxed);

        case RigParamId::DriveOrderSwap: return s.driveOrderBbFirst.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::Ts8Enabled:     return s.ts8Enabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::Ts8Drive:       return s.ts8Drive.load(std::memory_order_relaxed);
        case RigParamId::Ts8Tone:        return s.ts8Tone.load(std::memory_order_relaxed);
        case RigParamId::Ts8Level:       return s.ts8Level.load(std::memory_order_relaxed);
        case RigParamId::BbEnabled:      return s.bbEnabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::BbGain:         return s.bbGain.load(std::memory_order_relaxed);
        case RigParamId::AmpBGain:       return s.ampBGain.load(std::memory_order_relaxed);
        case RigParamId::Od1Ts8Drive:    return s.od1Ts8Drive.load(std::memory_order_relaxed);
        case RigParamId::Od2Gain:        return s.od2BbGain.load(std::memory_order_relaxed);
        case RigParamId::Od2Volume:      return s.od2BbVolume.load(std::memory_order_relaxed);
        case RigParamId::Od2BassDb:      return toNorm(s.od2BbBassDb.load(std::memory_order_relaxed));
        case RigParamId::Od2TrebleDb:    return toNorm(s.od2BbTrebleDb.load(std::memory_order_relaxed));
        case RigParamId::BbVolume:       return s.bbVolume.load(std::memory_order_relaxed);
        case RigParamId::BbBassDb:       return toNorm(s.bbBassDb.load(std::memory_order_relaxed));
        case RigParamId::BbTrebleDb:     return toNorm(s.bbTrebleDb.load(std::memory_order_relaxed));

        case RigParamId::AmpEnabled:     return s.ampEnabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::AmpMode:        return static_cast<float>(s.ampMode.load(std::memory_order_relaxed));
        case RigParamId::AmpGain:           return s.ampGain.load(std::memory_order_relaxed);
        case RigParamId::AmpMaster:         return s.ampMaster.load(std::memory_order_relaxed);
        case RigParamId::AmpFusionRock:     return s.ampFusionRock.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::AmpFusionMidBoost: return s.ampFusionMidBoost.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::NamInputDb:        return toNorm(s.namInputDb.load(std::memory_order_relaxed));
        case RigParamId::NamOutputDb:    return toNorm(s.namOutputDb.load(std::memory_order_relaxed));

        case RigParamId::CabEnabled:      return s.cabEnabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::CabIrBlend:      return s.cabIrBlend.load(std::memory_order_relaxed);
        case RigParamId::CabStereoSpread: return s.cabStereoSpread.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::CabLowCutHz:     return toNorm(s.cabLowCutHz.load(std::memory_order_relaxed));
        case RigParamId::CabHighCutHz:    return toNorm(s.cabHighCutHz.load(std::memory_order_relaxed));

        case RigParamId::ModEnabled:      return s.modEnabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::ModMode:         return static_cast<float>(s.modMode.load(std::memory_order_relaxed));
        case RigParamId::ModSync:         return s.modSync.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::ModDepth:        return s.modDepth.load(std::memory_order_relaxed);
        case RigParamId::ModMix:          return s.modMix.load(std::memory_order_relaxed);

        case RigParamId::DelayEnabled:   return s.delayEnabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::DelayMode:      return static_cast<float>(s.delayMode.load(std::memory_order_relaxed));
        case RigParamId::DelaySubdiv:    return s.delaySync.load() ? static_cast<float>(s.delaySubdiv.load()) : 0.0f;
        case RigParamId::DelayFeedback:  return std::clamp(s.delayFeedback.load(std::memory_order_relaxed) / 0.95f, 0.0f, 1.0f);
        case RigParamId::DelayMix:       return s.delayMix.load(std::memory_order_relaxed);
        case RigParamId::DelayMod:       return s.delaySpread.load(std::memory_order_relaxed);
        case RigParamId::DelayHighCutHz: return toNorm(s.delayHighCutHz.load(std::memory_order_relaxed));
        case RigParamId::DelayDucking:        return s.delayDucking.load(std::memory_order_relaxed);
        case RigParamId::DelayDuckReleaseMs:  return toNorm(s.delayDuckReleaseMs.load(std::memory_order_relaxed));
        case RigParamId::DelayTrails:         return s.delayTrails.load(std::memory_order_relaxed) ? 1.0f : 0.0f;

        case RigParamId::ReverbEnabled:       return s.reverbEnabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::ReverbMode:          return static_cast<float>(s.reverbMode.load(std::memory_order_relaxed));
        case RigParamId::ReverbDecay:         return s.reverbDecay.load(std::memory_order_relaxed);
        case RigParamId::ReverbTone:          return s.reverbTone.load(std::memory_order_relaxed);
        case RigParamId::ReverbMod:           return s.reverbDrip.load(std::memory_order_relaxed);
        case RigParamId::ReverbShimmer:       return s.reverbShimmer.load(std::memory_order_relaxed);
        case RigParamId::ReverbMix:           return s.reverbMix.load(std::memory_order_relaxed);
        case RigParamId::ReverbDucking:       return s.reverbDucking.load(std::memory_order_relaxed);
        case RigParamId::ReverbDuckReleaseMs: return toNorm(s.reverbDuckReleaseMs.load(std::memory_order_relaxed));
        case RigParamId::ReverbFreeze:        return s.reverbFreeze.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::ReverbTrails:   return s.reverbTrails.load(std::memory_order_relaxed) ? 1.0f : 0.0f;

        case RigParamId::PadEnabled:     return s.padEnabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::PadLevelDb:     return toNorm(s.padLevelDb.load(std::memory_order_relaxed));
        case RigParamId::PadTone:        return s.padTone.load(std::memory_order_relaxed);

        case RigParamId::MetroEnabled:      return s.metroEnabled.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        case RigParamId::MetroVolumeDb:     return toNorm(s.metroVolumeDb.load(std::memory_order_relaxed));
        case RigParamId::MetroSwingPercent: return toNorm(s.metroSwingPercent.load(std::memory_order_relaxed));
        default:                            return 0.0f;
    }
}

void AssignManager::writeParamToState(RigParamId id, float v, RigState& s) noexcept
{
    if (const int i=hexIndex(id); i>=0)
    {
        (id>=RigParamId::Hex2 ? s.hex2 : s.hex).values[i].store(std::clamp(v,0.f,1.f),std::memory_order_relaxed);
        return;
    }
    const auto& m = getMeta(id);
    auto fromNorm = [&](float n) noexcept -> float
    {
        return m.physMin + std::clamp(n, 0.0f, 1.0f) * (m.physMax - m.physMin);
    };

    switch (id)
    {
        case RigParamId::SoloBoostDb:    s.soloBoostDb.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::MasterVolumeDb: s.masterVolumeDb.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::InputGainDb:        s.inputGainDb.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::GateEnabled:        s.gateEnabled.store(v >= 0.5f, std::memory_order_relaxed); break;

        case RigParamId::CompEnabled:        s.compEnabled.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::CompSustain:        s.compSustain.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::CompBlend:          s.compBlend.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::CompLevelDb:        s.compLevelDb.store(fromNorm(v), std::memory_order_relaxed); break;

        case RigParamId::PogEnabled:     s.pogEnabled.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::PogDry:         s.pogDry.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::PogSub2Oct:      s.pogSub2Oct.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::PogSubOct:      s.pogSubOct.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::PogOctUp:       s.pogOctUp.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::PogOct2Up:      s.pogOct2Up.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::PogDetune:      s.pogDetune.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::PogToneHz:      s.pogToneHz.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::PogAttackMs:    s.pogAttackMs.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::PogSwellAll:    s.pogSwellAll.store(v >= 0.5f, std::memory_order_relaxed); break;

        case RigParamId::WhammyEnabled:  s.whammyEnabled.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::WhammyMode:     s.whammyMode.store(std::clamp(static_cast<int>(std::round(v)), 0, 4), std::memory_order_relaxed); break;
        case RigParamId::WhammyPosition: s.whammyPosition.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); s.whammyUiDirty.store(true, std::memory_order_relaxed); break;
        case RigParamId::WhammyMix:      s.whammyMix.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;

        case RigParamId::WahEnabled:     s.wahEnabled.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::WahMode:        s.wahMode.store(std::clamp(static_cast<int>(std::round(v)), 0, 1), std::memory_order_relaxed); break;
        case RigParamId::WahVoice:       s.wahVoice.store(std::clamp(static_cast<int>(std::round(v)), 0, 2), std::memory_order_relaxed); break;
        case RigParamId::WahPosition:    s.wahPosition.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); s.wahUiDirty.store(true, std::memory_order_relaxed); break;
        case RigParamId::WahSensitivity: s.wahSensitivity.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::WahMix:         s.wahMix.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;

        case RigParamId::DriveOrderSwap: s.driveOrderBbFirst.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::Ts8Enabled:     s.ts8Enabled.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::Ts8Drive:       s.ts8Drive.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::Ts8Tone:        s.ts8Tone.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::Ts8Level:       s.ts8Level.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::BbEnabled:      s.bbEnabled.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::BbGain:         s.bbGain.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::AmpBGain:       s.ampBGain.store(std::clamp(v,0.f,1.f),std::memory_order_relaxed); break;
        case RigParamId::Od1Ts8Drive:    s.od1Ts8Drive.store(std::clamp(v,0.f,1.f),std::memory_order_relaxed); break;
        case RigParamId::Od2Gain:        s.od2BbGain.store(std::clamp(v,0.f,1.f),std::memory_order_relaxed); break;
        case RigParamId::Od2Volume:      s.od2BbVolume.store(std::clamp(v,0.f,1.f),std::memory_order_relaxed); break;
        case RigParamId::Od2BassDb:      s.od2BbBassDb.store(fromNorm(v),std::memory_order_relaxed); break;
        case RigParamId::Od2TrebleDb:    s.od2BbTrebleDb.store(fromNorm(v),std::memory_order_relaxed); break;
        case RigParamId::BbVolume:       s.bbVolume.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::BbBassDb:       s.bbBassDb.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::BbTrebleDb:     s.bbTrebleDb.store(fromNorm(v), std::memory_order_relaxed); break;

        case RigParamId::AmpEnabled:        s.ampEnabled.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::AmpMode:           s.ampMode.store(std::clamp(static_cast<int>(std::round(v)), 0, 4), std::memory_order_relaxed); break;
        case RigParamId::AmpGain:           s.ampGain.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::AmpMaster:         s.ampMaster.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::AmpFusionRock:     s.ampFusionRock.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::AmpFusionMidBoost: s.ampFusionMidBoost.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::NamInputDb:        s.namInputDb.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::NamOutputDb:    s.namOutputDb.store(fromNorm(v), std::memory_order_relaxed); break;

        case RigParamId::CabEnabled:      s.cabEnabled.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::CabIrBlend:      s.cabIrBlend.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::CabStereoSpread: s.cabStereoSpread.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::CabLowCutHz:     s.cabLowCutHz.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::CabHighCutHz:    s.cabHighCutHz.store(fromNorm(v), std::memory_order_relaxed); break;

        case RigParamId::ModEnabled:      s.modEnabled.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::ModMode:         s.modMode.store(std::clamp(static_cast<int>(std::round(v)), 0, 4), std::memory_order_relaxed); break;
        case RigParamId::ModSync:         s.modSync.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::ModDepth:        s.modDepth.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::ModMix:          s.modMix.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;

        case RigParamId::DelayEnabled:   s.delayEnabled.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::DelayMode:
            s.delayMode.store(std::clamp(static_cast<int>(std::round(v)), 0, 7), std::memory_order_relaxed);
            break;
        case RigParamId::DelaySubdiv:
        {
            const int subdivision = std::clamp(juce::roundToInt(v), 0, 16);
            if (subdivision > 0) s.delaySubdiv.store(subdivision);
            s.delaySync.store(subdivision > 0);
            break;
        }
        case RigParamId::DelayFeedback:  s.delayFeedback.store(std::clamp(v, 0.0f, 1.0f) * 0.95f, std::memory_order_relaxed); break;
        case RigParamId::DelayMix:       s.delayMix.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::DelayMod:       s.delaySpread.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::DelayHighCutHz: s.delayHighCutHz.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::DelayDucking:        s.delayDucking.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::DelayDuckReleaseMs:  s.delayDuckReleaseMs.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::DelayTrails:         s.delayTrails.store(v >= 0.5f, std::memory_order_relaxed); break;

        case RigParamId::ReverbEnabled:       s.reverbEnabled.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::ReverbMode:          s.reverbMode.store(std::clamp(static_cast<int>(std::round(v)), 0, lastReverbMode), std::memory_order_relaxed); break;
        case RigParamId::ReverbDecay:         s.reverbDecay.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::ReverbTone:          s.reverbTone.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::ReverbMod:           s.reverbDrip.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::ReverbShimmer:       s.reverbShimmer.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::ReverbMix:           s.reverbMix.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::ReverbDucking:       s.reverbDucking.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;
        case RigParamId::ReverbDuckReleaseMs: s.reverbDuckReleaseMs.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::ReverbFreeze:        s.reverbFreeze.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::ReverbTrails:   s.reverbTrails.store(v >= 0.5f, std::memory_order_relaxed); break;

        case RigParamId::PadEnabled:     s.padEnabled.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::PadLevelDb:     s.padLevelDb.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::PadTone:        s.padTone.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed); break;

        case RigParamId::MetroEnabled:      s.metroEnabled.store(v >= 0.5f, std::memory_order_relaxed); break;
        case RigParamId::MetroVolumeDb:     s.metroVolumeDb.store(fromNorm(v), std::memory_order_relaxed); break;
        case RigParamId::MetroSwingPercent: s.metroSwingPercent.store(fromNorm(v), std::memory_order_relaxed); break;
        default: break;
    }
}

juce::String AssignManager::getSourceDisplayName(AssignSourceType src)
{
    switch (src)
    {
        case AssignSourceType::Ctrl1:          return "CTRL 1 [Q]";
        case AssignSourceType::Ctrl2:          return "CTRL 2 [W]";
        case AssignSourceType::Ctrl3:          return "CTRL 3 [E]";
        case AssignSourceType::Ctrl4:          return "CTRL 4 [R]";
        case AssignSourceType::MidiCc:         return "MIDI CC";
        case AssignSourceType::ExpPedal:       return "EXP PEDAL";
        case AssignSourceType::InternalTs8:    return "INT: TS8 ON";
        case AssignSourceType::InternalBb:     return "INT: BB ON";
        case AssignSourceType::InternalPog:    return "INT: POG ON";
        case AssignSourceType::InternalWhammy: return "INT: WHAMMY ON";
        case AssignSourceType::InternalFreeze: return "INT: FREEZE ON";
        case AssignSourceType::InternalComp:   return "INT: COMP ON";
        case AssignSourceType::InternalMod:    return "INT: MOD ON";
        case AssignSourceType::InternalWah:    return "INT: WAH ON";
        default:                               return "CTRL 1";
    }
}

juce::String AssignManager::getSourceKey(AssignSourceType src)
{
    switch (src)
    {
        case AssignSourceType::Ctrl1:          return "CTRL_1";
        case AssignSourceType::Ctrl2:          return "CTRL_2";
        case AssignSourceType::Ctrl3:          return "CTRL_3";
        case AssignSourceType::Ctrl4:          return "CTRL_4";
        case AssignSourceType::MidiCc:         return "MIDI_CC";
        case AssignSourceType::ExpPedal:       return "EXP_PEDAL";
        case AssignSourceType::InternalTs8:    return "TS8_ACTIVE";
        case AssignSourceType::InternalBb:     return "BB_ACTIVE";
        case AssignSourceType::InternalPog:    return "POG_ACTIVE";
        case AssignSourceType::InternalWhammy: return "WHAMMY_ACTIVE";
        case AssignSourceType::InternalFreeze: return "FREEZE_ACTIVE";
        case AssignSourceType::InternalComp:   return "COMP_ACTIVE";
        case AssignSourceType::InternalMod:    return "MOD_ACTIVE";
        case AssignSourceType::InternalWah:    return "WAH_ACTIVE";
        default:                               return "CTRL_1";
    }
}

AssignSourceType AssignManager::sourceFromKey(const juce::String& key)
{
    for (int i = 0; i < static_cast<int>(AssignSourceType::Count); ++i)
    {
        const auto s = static_cast<AssignSourceType>(i);
        if (getSourceKey(s) == key)
            return s;
    }
    return AssignSourceType::Ctrl1;
}

juce::Colour AssignManager::getCtrlColour(CtrlColor col) noexcept
{
    switch (col)
    {
        case CtrlColor::Gold:    return PixelPalette::bbGold;
        case CtrlColor::Crimson: return PixelPalette::whammyRed;
        case CtrlColor::Cyan:    return PixelPalette::inputCyan;
        case CtrlColor::Emerald: return PixelPalette::ts8Emerald;
        case CtrlColor::Violet:  return PixelPalette::pogViolet;
        default:                 return PixelPalette::bbGold;
    }
}

juce::String AssignManager::getCtrlColourName(CtrlColor col)
{
    switch (col)
    {
        case CtrlColor::Gold:    return "Gold";
        case CtrlColor::Crimson: return "Crimson";
        case CtrlColor::Cyan:    return "Cyan";
        case CtrlColor::Emerald: return "Emerald";
        case CtrlColor::Violet:  return "Violet";
        default:                 return "Gold";
    }
}

juce::String AssignManager::getCtrlColourKey(CtrlColor col) { return getCtrlColourName(col); }

CtrlColor AssignManager::ctrlColourFromKey(const juce::String& key)
{
    if (key.equalsIgnoreCase("Crimson")) return CtrlColor::Crimson;
    if (key.equalsIgnoreCase("Cyan"))    return CtrlColor::Cyan;
    if (key.equalsIgnoreCase("Emerald")) return CtrlColor::Emerald;
    if (key.equalsIgnoreCase("Violet"))  return CtrlColor::Violet;
    return CtrlColor::Gold;
}

juce::String AssignManager::getTriggerModeKey(AssignTriggerMode m)
{
    switch (m)
    {
        case AssignTriggerMode::Momentary:  return "Momentary";
        case AssignTriggerMode::Continuous: return "Continuous";
        default:                            return "Toggle";
    }
}

AssignTriggerMode AssignManager::triggerModeFromKey(const juce::String& key)
{
    if (key.equalsIgnoreCase("Momentary"))  return AssignTriggerMode::Momentary;
    if (key.equalsIgnoreCase("Continuous")) return AssignTriggerMode::Continuous;
    return AssignTriggerMode::Toggle;
}

// =============================================================================
// JSON Serialization for PresetManager
// =============================================================================
juce::var AssignManager::ctrlMacrosToJson(const std::array<CtrlMacroConfig, kNumCtrlMacros>& macros)
{
    juce::Array<juce::var> arr;
    for (const auto& m : macros)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty("label",     m.label.substring(0, 10));
        o->setProperty("color",     getCtrlColourKey(m.color));
        o->setProperty("momentary", m.momentary);
        arr.add(juce::var(o));
    }
    return arr;
}

void AssignManager::ctrlMacrosFromJson(const juce::var& v, std::array<CtrlMacroConfig, kNumCtrlMacros>& out)
{
    out = makeDefaultCtrlMacros();
    if (auto* arr = v.getArray())
    {
        const int n = std::min(kNumCtrlMacros, arr->size());
        for (int i = 0; i < n; ++i)
        {
            if (auto* o = (*arr)[i].getDynamicObject())
            {
                auto& dst = out[static_cast<size_t>(i)];
                if (o->hasProperty("label"))     dst.label = o->getProperty("label").toString().trim().substring(0, 10);
                if (o->hasProperty("color"))     dst.color = ctrlColourFromKey(o->getProperty("color").toString());
                if (o->hasProperty("momentary")) dst.momentary = static_cast<bool>(o->getProperty("momentary"));
                if (dst.label.isEmpty())         dst.label = "CTRL " + juce::String(i + 1);
            }
        }
    }
}

juce::var AssignManager::assignSlotsToJson(const std::vector<AssignSlot>& slots)
{
    juce::Array<juce::var> arr;
    const size_t limit = std::min<size_t>(slots.size(), kMaxAssignSlots);
    for (size_t i = 0; i < limit; ++i)
    {
        const auto& s = slots[i];
        auto* o = new juce::DynamicObject();
        o->setProperty("enabled",     s.enabled);
        o->setProperty("source",      getSourceKey(s.source));
        o->setProperty("midiCc",      s.midiCc);
        o->setProperty("midiChannel", s.midiChannel);
        o->setProperty("target",      getParamKey(s.target));
        o->setProperty("minValue",    s.minValue);
        o->setProperty("maxValue",    s.maxValue);
        o->setProperty("triggerMode", getTriggerModeKey(s.triggerMode));
        if (s.curve!=AssignCurve::Linear)
            o->setProperty("curve",s.curve==AssignCurve::Exponential ? "exp" : "log");
        arr.add(juce::var(o));
    }
    return arr;
}

void AssignManager::assignSlotsFromJson(const juce::var& v, std::vector<AssignSlot>& out)
{
    out.clear();
    if (auto* arr = v.getArray())
    {
        const int n = std::min(kMaxAssignSlots, arr->size());
        for (int i = 0; i < n; ++i)
        {
            if (auto* o = (*arr)[i].getDynamicObject())
            {
                AssignSlot s;
                s.enabled     = o->hasProperty("enabled")     ? static_cast<bool>(o->getProperty("enabled")) : true;
                const auto targetKey = o->getProperty("target").toString();
                if (targetKey.equalsIgnoreCase("TransposeSemitones") || targetKey.equalsIgnoreCase("LooperPostMode")
                    || targetKey.equalsIgnoreCase("LooperLevelDb") || targetKey.equalsIgnoreCase("TrackSpeed")
                    || targetKey.equalsIgnoreCase("TrackVolumeDb") || targetKey.equalsIgnoreCase("TrackLoopAB"))
                    continue;
                s.source      = o->hasProperty("source")      ? sourceFromKey(o->getProperty("source").toString()) : AssignSourceType::Ctrl1;
                s.midiCc      = o->hasProperty("midiCc")      ? std::clamp(static_cast<int>(o->getProperty("midiCc")), 0, 127) : 20;
                s.midiChannel = o->hasProperty("midiChannel") ? std::clamp(static_cast<int>(o->getProperty("midiChannel")), 0, 16) : 0;
                s.target      = o->hasProperty("target")      ? paramFromKey(o->getProperty("target").toString()) : RigParamId::SoloBoostDb;
                s.minValue    = o->hasProperty("minValue")    ? static_cast<float>(o->getProperty("minValue")) : 0.0f;
                s.maxValue    = o->hasProperty("maxValue")    ? static_cast<float>(o->getProperty("maxValue")) : 1.0f;
                s.triggerMode = o->hasProperty("triggerMode") ? triggerModeFromKey(o->getProperty("triggerMode").toString()) : AssignTriggerMode::Toggle;
                const auto curve=o->getProperty("curve").toString();
                if (curve=="exp") s.curve=AssignCurve::Exponential;
                if (curve=="log") s.curve=AssignCurve::Logarithmic;
                out.push_back(s);
            }
        }
    }
}

} // namespace worship
