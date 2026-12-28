#pragma once
#include "Audio/PresetManager.h"

namespace worship
{
// Session-only recall policy. Manual edits, MIDI, Assign and explicit history
// navigation remain live. Never modify the library entry or a stored scene.
class BlockLocks
{
    using N = ChainNodeType;
    struct Lock { N type = N::None; int position = 0; };
    std::array<Lock,RigState::trimCount> locks {};
    PresetData held;
    bool combinedFx = false;

    template<class T>
    static void copyControls(N n, T& dst, const T& src)
    {
        switch (n)
        {
            case N::Gate:
                dst.gateEnabled = src.gateEnabled;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.gateThresholdDb = src.gateThresholdDb;
                    dst.gateHoldMs = src.gateHoldMs;
                    dst.gateReleaseMs = src.gateReleaseMs;
                }
                break;
            case N::Comp:
                dst.compEnabled = src.compEnabled;
                dst.compSustain = src.compSustain;
                dst.compBlend = src.compBlend;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.compType = src.compType;
                    dst.compAttackMs = src.compAttackMs;
                    dst.compReleaseMs = src.compReleaseMs;
                    dst.compAutoRelease = src.compAutoRelease;
                    dst.compToneDb = src.compToneDb;
                    dst.compLevelDb = src.compLevelDb;
                }
                break;
            case N::Pog:
                dst.fxMode = src.fxMode;
                dst.octaveEnabled = src.octaveEnabled;
                dst.octaveDry = src.octaveDry;
                dst.octaveSub = src.octaveSub;
                dst.octaveSub2 = src.octaveSub2;
                dst.octaveTone = src.octaveTone;
                dst.pogEnabled = src.pogEnabled;
                dst.pogDry = src.pogDry;
                dst.pogSub2Oct = src.pogSub2Oct;
                dst.pogDetune = src.pogDetune;
                dst.pogSubOct = src.pogSubOct;
                dst.pogOctUp = src.pogOctUp;
                dst.pogOct2Up = src.pogOct2Up;
                dst.pogToneHz = src.pogToneHz;
                dst.pogAttackMs = src.pogAttackMs;
                dst.pogSwellAll = src.pogSwellAll;
                break;
            case N::Whammy:
                dst.whammyEnabled = src.whammyEnabled;
                dst.whammyMode = src.whammyMode;
                dst.whammyPosition = src.whammyPosition;
                dst.whammyMix = src.whammyMix;
                break;
            case N::Wah:
                dst.wahEnabled = src.wahEnabled;
                dst.wahMode = src.wahMode;
                dst.wahPosition = src.wahPosition;
                dst.wahMix = src.wahMix;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.wahVoice = src.wahVoice;
                    dst.wahDirectionDown = src.wahDirectionDown;
                    dst.wahSensitivity = src.wahSensitivity;
                    dst.wahResonance = src.wahResonance;
                    dst.wahRange = src.wahRange;
                    dst.wahAutoEngage = src.wahAutoEngage;
                }
                break;
            case N::Bb:
                dst.bbEnabled = src.bbEnabled;
                dst.bbGain = src.bbGain;
                dst.bbVolume = src.bbVolume;
                dst.bbBassDb = src.bbBassDb;
                dst.bbTrebleDb = src.bbTrebleDb;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.od1Model = src.od1Model;
                    dst.od1Ts8Drive = src.od1Ts8Drive;
                    dst.od1Ts8Tone = src.od1Ts8Tone;
                    dst.od1Ts8Level = src.od1Ts8Level;
                    dst.odNam[0] = src.odNam[0];
                }
                break;
            case N::Ts8:
                dst.ts8Enabled = src.ts8Enabled;
                dst.ts8Drive = src.ts8Drive;
                dst.ts8Tone = src.ts8Tone;
                dst.ts8Level = src.ts8Level;
                dst.od2BbGain = src.od2BbGain;
                dst.od2BbVolume = src.od2BbVolume;
                dst.od2BbBassDb = src.od2BbBassDb;
                dst.od2BbTrebleDb = src.od2BbTrebleDb;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.od2Model = src.od2Model;
                    dst.odNam[1] = src.odNam[1];
                }
                else dst.hasOd2Eq = src.hasOd2Eq;
                break;
            case N::AmpA:
                dst.ampEnabled = src.ampEnabled;
                dst.ampMode = src.ampMode;
                dst.ampGain = src.ampGain;
                dst.ampBass = src.ampBass;
                dst.ampMid = src.ampMid;
                dst.ampTreble = src.ampTreble;
                dst.ampCutOrPresence = src.ampCutOrPresence;
                dst.ampBright = src.ampBright;
                dst.ampFusionRock = src.ampFusionRock;
                dst.ampFusionMidBoost = src.ampFusionMidBoost;
                dst.ampMaster = src.ampMaster;
                dst.namInputDb = src.namInputDb;
                dst.namOutputDb = src.namOutputDb;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.namEqEnabled = src.namEqEnabled;
                    dst.namReference = src.namReference;
                    dst.namCalibrated = src.namCalibrated;
                    dst.namNormalize = src.namNormalize;
                    dst.namBass = src.namBass;
                    dst.namMid = src.namMid;
                    dst.namTreble = src.namTreble;
                    dst.namFilePath = src.namFilePath;
                }
                break;
            case N::AmpB:
                dst.ampBEnabled = src.ampBEnabled;
                dst.ampBMode = src.ampBMode;
                dst.ampBGain = src.ampBGain;
                dst.ampBBass = src.ampBBass;
                dst.ampBMid = src.ampBMid;
                dst.ampBTreble = src.ampBTreble;
                dst.ampBCutOrPresence = src.ampBCutOrPresence;
                dst.ampBBright = src.ampBBright;
                dst.ampBFusionRock = src.ampBFusionRock;
                dst.ampBFusionMidBoost = src.ampBFusionMidBoost;
                dst.ampBMaster = src.ampBMaster;
                dst.namBInputDb = src.namBInputDb;
                dst.namBOutputDb = src.namBOutputDb;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.namBEqEnabled = src.namBEqEnabled;
                    dst.namBCalibrated = src.namBCalibrated;
                    dst.namBNormalize = src.namBNormalize;
                    dst.namBBass = src.namBBass;
                    dst.namBMid = src.namBMid;
                    dst.namBTreble = src.namBTreble;
                    dst.namBFilePath = src.namBFilePath;
                }
                break;
            case N::CabA:
                dst.cabEnabled = src.cabEnabled;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.cabUseCustomIr = src.cabUseCustomIr;
                    dst.cabLowCutHz = src.cabLowCutHz;
                    dst.cabHighCutHz = src.cabHighCutHz;
                    dst.cabOutputDb = src.cabOutputDb;
                    dst.cabIrPath = src.cabIrPath;
                }
                break;
            case N::CabB:
                dst.cabBEnabled = src.cabBEnabled;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.cabUseCustomIrB = src.cabUseCustomIrB;
                    dst.cabBLowCutHz = src.cabBLowCutHz;
                    dst.cabBHighCutHz = src.cabBHighCutHz;
                    dst.cabBOutputDb = src.cabBOutputDb;
                    dst.cabIrBPath = src.cabIrBPath;
                    dst.cabIrBPhaseInvert = src.cabIrBPhaseInvert;
                    dst.cabIrBAlignMs = src.cabIrBAlignMs;
                }
                break;
            case N::SoloBoost:
                dst.soloBoostDb = src.soloBoostDb;
                break;
            case N::Eq:
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.chainEq = src.chainEq;
                }
                break;
            case N::Mod:
                dst.modEnabled = src.modEnabled;
                dst.modMode = src.modMode;
                dst.modSync = src.modSync;
                dst.modRateHz = src.modRateHz;
                dst.modSubdiv = src.modSubdiv;
                dst.modDepth = src.modDepth;
                dst.modMix = src.modMix;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.modTone = src.modTone;
                }
                break;
            case N::Delay:
                dst.delayEnabled = src.delayEnabled;
                dst.delayMode = src.delayMode;
                dst.delaySubdiv = src.delaySubdiv;
                dst.delaySubdivB = src.delaySubdivB;
                dst.delaySync = src.delaySync;
                dst.delayTimeAMs = src.delayTimeAMs;
                dst.delayTimeBMs = src.delayTimeBMs;
                dst.delayFeedback = src.delayFeedback;
                dst.delayMix = src.delayMix;
                dst.delayDucking = src.delayDucking;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.delayMod = src.delayMod;
                    dst.delaySpread = src.delaySpread;
                    dst.delayLowCutHz = src.delayLowCutHz;
                    dst.delayHighCutHz = src.delayHighCutHz;
                    dst.delayDuckReleaseMs = src.delayDuckReleaseMs;
                    dst.delayTrails = src.delayTrails;
                }
                break;
            case N::Reverb:
                dst.reverbEnabled = src.reverbEnabled;
                dst.reverbMode = src.reverbMode;
                dst.reverbPreDelayMs = src.reverbPreDelayMs;
                dst.reverbDecay = src.reverbDecay;
                dst.reverbTone = src.reverbTone;
                dst.reverbMod = src.reverbMod;
                dst.reverbShimmer = src.reverbShimmer;
                dst.reverbMix = src.reverbMix;
                dst.reverbDucking = src.reverbDucking;
                dst.reverbDuckReleaseMs = src.reverbDuckReleaseMs;
                dst.reverbTrails = src.reverbTrails;
                dst.codex = src.codex;
                dst.hex = src.hex;
                dst.shimmer = src.shimmer;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.reverbDrip = src.reverbDrip;
                }
                else dst.reverbFreeze = src.reverbFreeze;
                break;
            case N::Mod2:
                dst.mod2Enabled = src.mod2Enabled;
                dst.mod2Mode = src.mod2Mode;
                dst.mod2Sync = src.mod2Sync;
                dst.mod2RateHz = src.mod2RateHz;
                dst.mod2Subdiv = src.mod2Subdiv;
                dst.mod2Depth = src.mod2Depth;
                dst.mod2Mix = src.mod2Mix;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.mod2Tone = src.mod2Tone;
                }
                break;
            case N::Delay2:
                dst.delay2Enabled = src.delay2Enabled;
                dst.delay2Mode = src.delay2Mode;
                dst.delay2Subdiv = src.delay2Subdiv;
                dst.delay2SubdivB = src.delay2SubdivB;
                dst.delay2Sync = src.delay2Sync;
                dst.delay2TimeAMs = src.delay2TimeAMs;
                dst.delay2TimeBMs = src.delay2TimeBMs;
                dst.delay2Feedback = src.delay2Feedback;
                dst.delay2Mix = src.delay2Mix;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.delay2Mod = src.delay2Mod;
                    dst.delay2Spread = src.delay2Spread;
                    dst.delay2LowCutHz = src.delay2LowCutHz;
                    dst.delay2HighCutHz = src.delay2HighCutHz;
                    dst.delay2DuckReleaseMs = src.delay2DuckReleaseMs;
                    dst.delay2Trails = src.delay2Trails;
                    dst.delay2Ducking = src.delay2Ducking;
                }
                break;
            case N::Reverb2:
                dst.reverb2Enabled = src.reverb2Enabled;
                dst.reverb2Mode = src.reverb2Mode;
                dst.reverb2PreDelayMs = src.reverb2PreDelayMs;
                dst.reverb2Decay = src.reverb2Decay;
                dst.reverb2Tone = src.reverb2Tone;
                dst.reverb2Mod = src.reverb2Mod;
                dst.reverb2Shimmer = src.reverb2Shimmer;
                dst.reverb2Mix = src.reverb2Mix;
                dst.reverb2Ducking = src.reverb2Ducking;
                dst.reverb2DuckReleaseMs = src.reverb2DuckReleaseMs;
                dst.reverb2Trails = src.reverb2Trails;
                dst.codex2 = src.codex2;
                dst.hex2 = src.hex2;
                dst.shimmer2 = src.shimmer2;
                if constexpr (std::is_same_v<T, PresetData>)
                {
                    dst.reverb2Drip = src.reverb2Drip;
                }
                else dst.reverb2Freeze = src.reverb2Freeze;
                break;
            default: break;
        }
    }
    void copyBlock(N n, PresetData& dst, const PresetData& src) const
    {
        if (isExtra(n)) dst.instances[extraIndex(n)] = src.instances[extraIndex(n)];
        else
        {
            copyControls(n,dst,src);
            if (n==N::Pog && combinedFx) copyControls(N::Whammy,dst,src);
        }
        dst.blockTrimDb[int(n)] = src.blockTrimDb[int(n)];
    }
public:
    bool any() const noexcept
    {
        return std::any_of(locks.begin(),locks.end(),[](Lock l){return l.type!=N::None;});
    }
    void clear() { locks.fill({}); held=PresetData{}; }
    bool matches(N node,const ChainTopology& graph) const noexcept
    {
        return node>N::None && node<N::Count && locks[int(node)].type!=N::None
               && locks[int(node)].type==graph.kind(node) && graph.contains(node);
    }
    void toggle(N n,const PresetData& current)
    {
        const auto& graph = current.chainTopology;
        if (!graph.contains(n)) return;
        auto& item = locks[int(n)];
        if (matches(n,graph)) { item={}; return; }
        item.type = graph.kind(n);
        remember(current);
    }
    void remember(const PresetData& current)
    {
        const auto& graph = current.chainTopology;
        for (int i=1;i<int(N::Count);++i)
        {
            auto n=N(i);
            if (!matches(n,graph)) continue;
            int lane=0;
            bool bottom=false;
            graph.findNode(n,locks[i].position,bottom,lane);
            if (n==N::Pog) combinedFx=!graph.contains(N::Whammy);
            copyBlock(n,held,current);
        }
    }
    // Keep destination routing when present. Restore missing nodes in original order.
    // A full chain or an occupied slot of another kind suspends, never evicts.
    int overlay(PresetData& target) const
    {
        auto& graph = target.chainTopology;
        int skipped=0;
        for (int pos=0;pos<ChainTopology::kMaxStages;++pos)
            for (int i=1;i<int(N::Count);++i)
            {
                auto n=N(i);
                const auto& item=locks[i];
                if (item.type==N::None || item.position!=pos) continue;
                if (!graph.contains(n))
                {
                    if (!graph.insertSeriesAt(n,pos)) { ++skipped; continue; }
                    if (isExtra(n)) graph.kinds[extraIndex(n)]=item.type;
                }
                if (graph.kind(n)!=item.type) { ++skipped; continue; }
                copyBlock(n,target,held);
            }
        return skipped;
    }
    SceneSnapshot resolveScene(const SceneSnapshot& scene,const RigState& state,const ChainTopology& graph) const
    {
        if (!any()) return scene;
        auto next=scene;
        const auto live=SceneSnapshot::captureFromState(state,scene.name,scene.color);
        for (int i=1;i<int(N::Extra);++i)
            if (matches(N(i),graph))
            {
                copyControls(N(i),next,live);
                if (N(i)==N::Pog && !graph.contains(N::Whammy)) copyControls(N::Whammy,next,live);
            }
        return next;
    }
    void applyScene(const SceneSnapshot& scene,RigState& state,const ChainTopology& graph) const
    {
        SceneSnapshot::applyToStateGapless(resolveScene(scene,state,graph),state);
    }
};
}
