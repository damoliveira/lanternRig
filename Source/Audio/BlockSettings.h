#pragma once
#include "Audio/RigState.h"
#include "Audio/SignalChainGraph.h"
#include "Audio/AssetLibraryManager.h"

namespace worship::blockSettings
{
using Node = ChainNodeType;

inline juce::String family(Node n)
{
    switch (n)
    {
        case Node::Bb: case Node::Ts8: return "OD";
        case Node::AmpA: case Node::AmpB: return "Amp";
        case Node::CabA: case Node::CabB: return "Cab";
        case Node::Pog: case Node::Whammy: return "FX";
        case Node::Mod: case Node::Mod2: return "Mod";
        case Node::Delay: case Node::Delay2: return "Delay";
        case Node::Reverb: case Node::Reverb2: return "Reverb";
        case Node::Eq: return "Studio EQ";
        case Node::Swell: return "Auto Swell";
        case Node::Gate: case Node::Comp: case Node::Wah: case Node::SoloBoost:
            return ChainTopology::getNodeKey(n);
        default: return {};
    }
}

// Bypass, Freeze, global tempo, routing and controller assignments stay local.
template<class Visitor>
void fields(RigState& s, Node node, Visitor visit, int fx = 0, int model = 0)
{
    switch (node)
    {
        case Node::Bb: case Node::Ts8:
        {
            const bool b = node == Node::Ts8;
            visit("Mode", b ? s.od2Model : s.od1Model, 0, lastOdModel);
            if (model == int(OdModel::Nam))
            {
                auto& od = s.odNam[b ? 1 : 0];
                visit("Input", od.inputDb, -18, 18);
                visit("Output", od.outputDb, -24, 24);
                visit("Eq", od.eq, 0, 1);
                visit("Bass", od.bass, 0, 1);
                visit("Mid", od.mid, 0, 1);
                visit("Treble", od.treble, 0, 1);
            }
            else if (usesDriveEq(model))
            {
                visit("Gain", b ? s.od2BbGain : s.bbGain, 0, 1);
                visit("Volume", b ? s.od2BbVolume : s.bbVolume, 0, 1);
                visit("BassDb", b ? s.od2BbBassDb : s.bbBassDb, -15, 15);
                visit("TrebleDb", b ? s.od2BbTrebleDb : s.bbTrebleDb, -15, 15);
            }
            else
            {
                visit("Drive", b ? s.ts8Drive : s.od1Ts8Drive, 0, 1);
                visit("Tone", b ? s.ts8Tone : s.od1Ts8Tone, 0, 1);
                visit("Level", b ? s.ts8Level : s.od1Ts8Level, 0, 1);
            }
            break;
        }
        case Node::AmpA: case Node::AmpB:
        {
            const bool b = node == Node::AmpB;
            visit("Mode", b ? s.ampBMode : s.ampMode, 0, 4);
            if (model == int(AmpMode::NAM))
            {
                visit("Input", b ? s.namBInputDb : s.namInputDb, -18, 18);
                visit("Output", b ? s.namBOutputDb : s.namOutputDb, -24, 24);
                visit("Eq", b ? s.namBEqEnabled : s.namEqEnabled, 0, 1);
                visit("Normalize", b ? s.namBNormalize : s.namNormalize, 0, 1);
                visit("Calibrated", b ? s.namBCalibrated : s.namCalibrated, 0, 1);
                visit("Bass", b ? s.namBBass : s.namBass, 0, 1);
                visit("Mid", b ? s.namBMid : s.namMid, 0, 1);
                visit("Treble", b ? s.namBTreble : s.namTreble, 0, 1);
            }
            else
            {
                visit("Gain", b ? s.ampBGain : s.ampGain, 0, 1);
                visit("Master", b ? s.ampBMaster : s.ampMaster, 0, 1);
                visit("Bass", b ? s.ampBBass : s.ampBass, 0, 1);
                visit("Mid", b ? s.ampBMid : s.ampMid, 0, 1);
                visit("Treble", b ? s.ampBTreble : s.ampTreble, 0, 1);
                visit("Presence", b ? s.ampBCutOrPresence : s.ampCutOrPresence, 0, 1);
                visit("Bright", b ? s.ampBBright : s.ampBright, 0, 1);
                visit("Rock", b ? s.ampBFusionRock : s.ampFusionRock, 0, 1);
                visit("MidBoost", b ? s.ampBFusionMidBoost : s.ampFusionMidBoost, 0, 1);
            }
            break;
        }
        case Node::CabA: case Node::CabB:
        {
            const bool b = node == Node::CabB;
            visit("Custom", b ? s.cabUseCustomIrB : s.cabUseCustomIr, 0, 1);
            visit("LowCut", b ? s.cabBLowCutHz : s.cabLowCutHz, 20, 250);
            visit("HighCut", b ? s.cabBHighCutHz : s.cabHighCutHz, 3000, 18000);
            visit("Output", b ? s.cabBOutputDb : s.cabOutputDb, -12, 12);
            break;
        }
        case Node::Pog:
        case Node::Whammy:
            if (fx == 1)
            {
                visit("Interval", s.whammyMode, 0, 4);
                visit("Position", s.whammyPosition, 0, 1);
                visit("Mix", s.whammyMix, 0, 1);
            }
            else if (fx == 2)
            {
                visit("Dry", s.octaveDry, 0, 1);
                visit("Sub", s.octaveSub, 0, 1);
                visit("Sub2", s.octaveSub2, 0, 1);
                visit("Tone", s.octaveTone, 0, 1);
            }
            else
            {
                visit("Dry", s.pogDry, 0, 1);
                visit("Sub", s.pogSubOct, 0, 1);
                visit("Sub2", s.pogSub2Oct, 0, 1);
                visit("Up", s.pogOctUp, 0, 1);
                visit("Up2", s.pogOct2Up, 0, 1);
                visit("ToneHz", s.pogToneHz, 800, 14000);
                visit("Detune", s.pogDetune, 0, 15);
                visit("AttackMs", s.pogAttackMs, 0, 800);
                visit("SwellAll", s.pogSwellAll, 0, 1);
            }
            break;
        case Node::Mod:
        case Node::Mod2:
        {
            const bool b = node == Node::Mod2;
            visit("Mode", b ? s.mod2Mode : s.modMode, 0, 4);
            visit("Sync", b ? s.mod2Sync : s.modSync, 0, 1);
            visit("RateHz", b ? s.mod2RateHz : s.modRateHz, .15, 8);
            visit("Subdiv", b ? s.mod2Subdiv : s.modSubdiv, 0, 4);
            visit("Depth", b ? s.mod2Depth : s.modDepth, 0, 1);
            visit("Tone", b ? s.mod2Tone : s.modTone, 0, 1);
            visit("Mix", b ? s.mod2Mix : s.modMix, 0, 1);
            break;
        }
        case Node::Delay:
        case Node::Delay2:
        {
            const bool b = node == Node::Delay2;
            visit("Mode", b ? s.delay2Mode : s.delayMode, 0, 7);
            visit("Sync", b ? s.delay2Sync : s.delaySync, 0, 1);
            visit("Subdiv", b ? s.delay2Subdiv : s.delaySubdiv, 0, 16);
            visit("SubdivB", b ? s.delay2SubdivB : s.delaySubdivB, 0, 16);
            visit("TimeAMs", b ? s.delay2TimeAMs : s.delayTimeAMs, 20, 2000);
            visit("TimeBMs", b ? s.delay2TimeBMs : s.delayTimeBMs, 20, 2000);
            visit("Feedback", b ? s.delay2Feedback : s.delayFeedback, 0, .95);
            visit("Mix", b ? s.delay2Mix : s.delayMix, 0, 1);
            visit("Mod", b ? s.delay2Mod : s.delayMod, 0, 1);
            visit("Spread", b ? s.delay2Spread : s.delaySpread, 0, 1);
            visit("LowCutHz", b ? s.delay2LowCutHz : s.delayLowCutHz, 40, 600);
            visit("HighCutHz", b ? s.delay2HighCutHz : s.delayHighCutHz, 1500, 16000);
            visit("Ducking", b ? s.delay2Ducking : s.delayDucking, 0, 1);
            visit("DuckReleaseMs", b ? s.delay2DuckReleaseMs : s.delayDuckReleaseMs, 50, 400);
            visit("Trails", b ? s.delay2Trails : s.delayTrails, 0, 1);
            break;
        }
        case Node::Reverb:
        case Node::Reverb2:
        {
            const bool b = node == Node::Reverb2;
            visit("Mode", b ? s.reverb2Mode : s.reverbMode, 0, lastReverbMode);
            if (model==int(ReverbMode::Hex))
                for (size_t i=0;i<HexSettings::Count;++i)
                    visit(HexSettings::keys[i],(b ? s.hex2 : s.hex).values[i],0,1);
            visit("PreDelayMs", b ? s.reverb2PreDelayMs : s.reverbPreDelayMs, 0, 250);
            visit("Decay", b ? s.reverb2Decay : s.reverbDecay, 0, 1);
            visit("Tone", b ? s.reverb2Tone : s.reverbTone, 0, 1);
            visit("Mod", b ? s.reverb2Mod : s.reverbMod, 0, 1);
            visit("Drip", b ? s.reverb2Drip : s.reverbDrip, 0, 1);
            visit("Shimmer", b ? s.reverb2Shimmer : s.reverbShimmer, 0, 1);
            visit("Mix", b ? s.reverb2Mix : s.reverbMix, 0, 1);
            visit("Ducking", b ? s.reverb2Ducking : s.reverbDucking, 0, 1);
            visit("DuckReleaseMs", b ? s.reverb2DuckReleaseMs : s.reverbDuckReleaseMs, 50, 400);
            visit("Trails", b ? s.reverb2Trails : s.reverbTrails, 0, 1);
            auto& sh = b ? s.shimmer2 : s.shimmer;
            visit("pitchA", sh.pitchA, -24, 24);
            visit("pitchB", sh.pitchB, -24, 24);
            visit("balance", sh.balance, 0, 1);
            visit("regen", sh.regen, 0, 1);
            visit("colour", sh.colour, 0, 1);
            auto& c = b ? s.codex2 : s.codex;
            visit("bloom", c.bloom, 0, 1);
            visit("width", c.width, 0, 2);
            visit("codexLowCut", c.lowCutHz, 20, 1000);
            visit("fifth", c.fifth, 0, 1);
            visit("sub", c.sub, 0, 1);
            visit("drift", c.drift, 0, 1);
            break;
        }
        case Node::Gate:
            visit("ThresholdDb", s.gateThresholdDb, -80, -10);
            visit("HoldMs", s.gateHoldMs, 0, 500);
            visit("ReleaseMs", s.gateReleaseMs, 10, 1000);
            break;
        case Node::Comp:
            visit("Type", s.compType, 0, 3);
            visit("Sustain", s.compSustain, 0, 1);
            visit("AttackMs", s.compAttackMs, .1, 80);
            visit("ReleaseMs", s.compReleaseMs, 30, 800);
            visit("AutoRelease", s.compAutoRelease, 0, 1);
            visit("ToneDb", s.compToneDb, -6, 6);
            visit("Blend", s.compBlend, 0, 1);
            visit("LevelDb", s.compLevelDb, -12, 18);
            break;
        case Node::Wah:
            visit("Mode", s.wahMode, 0, 1);
            visit("Voice", s.wahVoice, 0, 5);
            visit("DirectionDown", s.wahDirectionDown, 0, 1);
            visit("Position", s.wahPosition, 0, 1);
            visit("Sensitivity", s.wahSensitivity, 0, 1);
            visit("Resonance", s.wahResonance, 0, 1);
            visit("Range", s.wahRange, 0, 1);
            visit("Mix", s.wahMix, 0, 1);
            visit("AutoEngage", s.wahAutoEngage, 0, 1);
            break;
        case Node::Swell:
            visit("Attack", s.swellAttack, 10, 3000);
            visit("Release", s.swellRelease, 10, 1500);
            visit("Sensitivity", s.swellSensitivity, 0, 100);
            visit("Curve", s.swellCurve, 0, 100);
            break;
        case Node::SoloBoost:
            visit("Db", s.soloBoostDb, 0, 6);
            break;
        default: break;
    }
}

inline juce::var capture(RigState& s, Node node, int fx = -1)
{
    auto* data = new juce::DynamicObject();
    data->setProperty("family", family(node));
    data->setProperty("version", 1);
    if (node == Node::Eq) data->setProperty("eq", s.chainEq.load().encode());
    const int model = node == Node::Bb ? s.od1Model.load() : node == Node::Ts8 ? s.od2Model.load()
                    : node == Node::Reverb ? s.reverbMode.load() : node == Node::Reverb2 ? s.reverb2Mode.load()
                    : node == Node::AmpA ? s.ampMode.load() : node == Node::AmpB ? s.ampBMode.load() : 0;
    if (node == Node::Whammy) fx = 1;
    if (node == Node::Pog && fx < 0) fx = s.fxMode.load();
    if (node == Node::Pog || node == Node::Whammy) data->setProperty("FxModel", fx);
    fields(s, node, [data](const char* key, auto& value, double, double)
    { data->setProperty(key, value.load()); }, fx, model);
    return juce::var(data);
}

inline bool needsAsset(Node node, const juce::var& data)
{
    const int mode = int(data.getProperty("Mode", -1));
    if (node == Node::Bb || node == Node::Ts8) return mode == int(OdModel::Nam);
    if (node == Node::AmpA || node == Node::AmpB) return mode == int(AmpMode::NAM);
    return (node == Node::CabA || node == Node::CabB) && bool(data.getProperty("Custom", false));
}

// Compare file contents, not just names, when the library resolves a moved asset.
inline juce::String fileFingerprint(const juce::File& file)
{
    juce::FileInputStream stream(file);
    if (!stream.openedOk() || stream.getTotalLength() <= 0) return {};
    uint64_t hash = 14695981039346656037ULL;
    unsigned char bytes[16384];
    for (;;)
    {
        const int count = stream.read(bytes, sizeof(bytes));
        if (count <= 0) break;
        for (int i = 0; i < count; ++i) hash = (hash ^ bytes[i]) * 1099511628211ULL;
    }
    if (stream.getStatus().failed() || stream.getPosition() != stream.getTotalLength()) return {};
    return juce::String::toHexString(static_cast<juce::int64>(hash));
}

inline AssetType assetType(Node node)
{
    return node == Node::CabA || node == Node::CabB ? AssetType::IR : AssetType::Model;
}

inline bool attachAsset(Node node, juce::var& data, const juce::File& file)
{
    if (!file.existsAsFile() || !AssetLibrary::isSupportedExtension(file, assetType(node))) return false;
    const auto fingerprint = fileFingerprint(file);
    if (fingerprint.isEmpty()) return false;
    data.getDynamicObject()->setProperty("Asset", AssetLibrary::toPortablePath(file));
    data.getDynamicObject()->setProperty("Fingerprint", fingerprint);
    return true;
}

inline juce::File resolveAsset(Node node, const juce::var& data)
{
    const auto path = data.getProperty("Asset", "").toString();
    const auto fingerprint = data.getProperty("Fingerprint", "").toString();
    if (path.isEmpty() || fingerprint.isEmpty()) return {};
    const auto type = assetType(node);
    const auto found = AssetLibrary::resolveAssetPath(path, type, false);
    if (!found.exists || !AssetLibrary::isSupportedExtension(found.file, type)) return {};
    if (fileFingerprint(found.file) == fingerprint) return found.file;
    for (const auto& f : AssetLibrary::scanLibraryFolder(type))
        if (f != found.file && f.getFileName().equalsIgnoreCase(found.file.getFileName())
            && fileFingerprint(f) == fingerprint) return f;
    return {};
}

inline bool apply(RigState& s, Node node, const juce::var& data, bool separateWhammy = false,
                  juce::File* asset = nullptr)
{
    if (family(node).isEmpty() || data.getProperty("family", "").toString() != family(node)
        || int(data.getProperty("version", 0)) != 1) return false;
    if (node == Node::Eq)
    {
        const auto eq = data.getProperty("eq", juce::var());
        if (!eq.getDynamicObject()) return false;
        s.chainEq.store(ChainEqSettings::decode(eq));
        return true;
    }
    int fx = 0;
    if (node == Node::Pog || node == Node::Whammy)
    {
        const auto model = data.getProperty("FxModel", -1);
        if (!model.isInt() || int(model) < 0 || int(model) > 2) return false;
        fx = int(model);
        if (node == Node::Whammy ? fx != 1 : separateWhammy && fx == 1) return false;
    }
    const auto mode = data.getProperty("Mode", 0);
    if (mode.isDouble() && !(double(mode) >= 0 && double(mode) <= 255)) return false;
    const int model = int(mode);
    if ((node==Node::Reverb || node==Node::Reverb2) && model==int(ReverbMode::Hex)
        && (!data.hasProperty("hexPitchA") || !data.hasProperty("hexDrift")
            || !data.hasProperty("hexDrive") || !data.hasProperty("hexDuck")))
    {
        auto upgraded=data.clone();
        const HexSettings defaults;
        const auto first=!data.hasProperty("hexPitchA") ? HexSettings::PitchA
                       : !data.hasProperty("hexDrift") ? HexSettings::Drift
                       : !data.hasProperty("hexDrive") ? HexSettings::Drive : HexSettings::Duck;
        for(size_t i=first;i<HexSettings::Count;++i)
        {
            if(data.hasProperty(HexSettings::keys[i])) return false;
            upgraded.getDynamicObject()->setProperty(HexSettings::keys[i],defaults.values[i]);
        }
        return apply(s,node,upgraded,separateWhammy,asset);
    }
    const bool legacyHex=(node==Node::Reverb || node==Node::Reverb2) && model==int(ReverbMode::Hex)
        && !data.hasProperty("hexLowCut") && !data.hasProperty("hexHighCut");
    bool valid = true;
    fields(s, node, [&](const char* key, auto& value, double lo, double hi)
    {
        const auto v = data.getProperty(key, legacyHex && (juce::String(key)=="hexLowCut" || juce::String(key)=="hexHighCut")
                                              ? juce::var(0) : juce::var());
        const double number = double(v);
        if (!(v.isBool() || v.isInt() || v.isDouble() || v.isInt64())
            || !(number >= lo - 0.00001 && number <= hi + 0.00001)
            || (std::is_integral_v<decltype(value.load())> && number != std::floor(number)))
            valid = false;
    }, fx, model);
    if (!valid) return false;
    if (needsAsset(node, data))
    {
        if (asset == nullptr) return false;
        *asset = resolveAsset(node, data);
        if (*asset == juce::File()) return false;
    }
    fields(s, node, [&](const char* key, auto& value, double, double)
    { value.store(static_cast<decltype(value.load())>(data.getProperty(key, 0))); }, fx, model);
    if (node == Node::Pog)
    {
        const bool enabled = s.pogEnabled.load() || s.octaveEnabled.load()
                             || (!separateWhammy && s.whammyEnabled.load());
        s.fxMode.store(fx);
        s.pogEnabled.store(enabled && fx == 0);
        if (!separateWhammy) s.whammyEnabled.store(enabled && fx == 1);
        s.octaveEnabled.store(enabled && fx == 2);
    }
    return true;
}

// Starting points for an explicit model choice, never part of preset or scene recall.
// Gain, output and tone are percentages. The two active shelves are in dB.
struct DriveStart
{
    float gain, output, bass, treble, tone;
};
inline constexpr DriveStart driveStart(OdModel model) noexcept
{
    switch (model)
    {
        case OdModel::Ts8:          return {  8, 74,  0,    0,   52 };
        case OdModel::Bb:           return { 40, 35,  0.5f, 1,    0 };
        case OdModel::Klon:         return { 20, 61, -0.5f, 1,    0 };
        case OdModel::Timmy:        return { 38, 51, -1,   -0.5f, 0 };
        case OdModel::MorningGlory: return { 32, 54,  0,    0.5f, 0 };
        case OdModel::Ocd:          return { 45, 50,  0.5f,-0.5f, 0 };
        case OdModel::Rat:          return { 52, 50,  0,   -2,    0 };
        case OdModel::Muff:         return { 68, 52,  1,   -1,    0 };
        case OdModel::FuzzFace:     return { 87, 51, -1,    0,    0 };
        case OdModel::EpBoost:      return { 14, 61,  0,    0.5f, 0 };
        case OdModel::Nam:          return {};
    }
    return {};
}

inline void selectDrive(RigState& state, Node node, int model, const juce::var& personal = {})
{
    if ((node!=Node::Bb && node!=Node::Ts8) || model<0 || model>lastOdModel) return;
    const bool second=node==Node::Ts8;
    if (model!=int(OdModel::Nam))
    {
        if (personal.isObject() && int(personal.getProperty("Mode",-1))==model
            && apply(state,node,personal)) return;
        const auto start=driveStart(OdModel(model));
        if (model==int(OdModel::Ts8))
        {
            (second ? state.ts8Drive : state.od1Ts8Drive)=start.gain/100.f;
            (second ? state.ts8Tone : state.od1Ts8Tone)=start.tone/100.f;
            (second ? state.ts8Level : state.od1Ts8Level)=start.output/100.f;
        }
        else
        {
            (second ? state.od2BbGain : state.bbGain)=start.gain/100.f;
            (second ? state.od2BbVolume : state.bbVolume)=start.output/100.f;
            (second ? state.od2BbBassDb : state.bbBassDb)=start.bass;
            (second ? state.od2BbTrebleDb : state.bbTrebleDb)=start.treble;
        }
    }
    (second ? state.od2Model : state.od1Model)=model;
}
}
