#pragma once
#include "Audio/PresetManager.h"
#include <bitset>

namespace worship
{
// Message-thread control ramps. The existing processors smooth their audio-rate
// parameters. Each control yields to a concurrent manual, Assign or MIDI edit.
class SceneMorph
{
public:
    bool active() const { return running; }
    bool expression() const { return pedal; }
    float progress() const { return position; }
    void stop() { running=false; }
    void start(RigState& s, SceneSnapshot target, double now, int milliseconds, bool expressionMode)
    {
        a=SceneSnapshot::captureFromState(s,"Live",SceneColor::Gold);
        b=std::move(target);
        if (b.pogToneHz<=0) { b.pogToneHz=a.pogToneHz; b.pogSwellAll=a.pogSwellAll; }
        last=a;
        since=now;
        duration=std::clamp(milliseconds,0,15000);
        position=0;
        pedal=expressionMode;
        switched=false;
        released.reset();
        running=pedal || duration>0;
        if (!running) { SceneSnapshot::applyToStateGapless(b,s); position=1; }
    }

    bool tick(RigState& s,double now,float cc=-1.f)
    {
        if (!running || (pedal && cc<0)) return false;
        const float next=std::clamp(pedal ? cc : float((now-since)/duration),0.f,1.f);
        if (position==next) return false;
        position=next;
        if (next>=.52f) switched=true;
        if (next<=.48f) switched=false;
        const float t=pedal ? next : next*next*(3-2*next);
        size_t index=0;
        auto move=[&]<typename T>(std::atomic<T>& field,T x,T y,T& previous,Curve curve=Curve::normal)
        {
            const auto id=index++;
            jassert(id<released.size());
            if (released[id]) return;
            T value=switched ? y : x;
            if constexpr (std::is_same_v<T,float>)
            {
                if (t<=0) value=x;
                else if (t>=1) value=y;
                else if (curve==Curve::frequency && x>0 && y>0 && x!=y)
                    value=x*std::pow(y/x,t);
                else value=x+(y-x)*t;
                if (t>0 && t<1)
                {
                    if (curve==Curve::enter) value=y*t;
                    if (curve==Curve::exit) value=x*(1-t);
                    if (curve==Curve::change) value*=std::clamp((std::abs(t-.5f)-.03f)*6,0.f,1.f);
                }
            }
            else if constexpr (std::is_same_v<T,bool>)
            {
                if (curve==Curve::enter) value=t>0;
                if (curve==Curve::exit) value=t<1;
                if (curve==Curve::trail) value=t<=0;
            }
            if (value==previous) return;
            if (field.compare_exchange_strong(previous,value,std::memory_order_relaxed)) previous=value;
            else released.set(id);
        };
        auto ambience=[&](std::atomic<bool>& on,std::atomic<float>& mix,bool was,bool will,float dry,float wet,
                          bool& prevOn,float& prevMix,bool change,bool trails)
        {
            const auto curve=was==will ? (was && change ? Curve::change : Curve::normal)
                                      : will ? Curve::enter : trails ? Curve::trail : Curve::exit;
            move(mix,dry,wet,prevMix,curve);
            move(on,was,will,prevOn,curve);
        };
        move(s.ambientLevel,a.ambientLevel,b.ambientLevel,last.ambientLevel);
        ambience(s.modEnabled, s.modMix, a.modEnabled, b.modEnabled, a.modMix, b.modMix,
                 last.modEnabled, last.modMix, a.modMode != b.modMode, false);
        ambience(s.mod2Enabled, s.mod2Mix, a.mod2Enabled, b.mod2Enabled, a.mod2Mix, b.mod2Mix,
                 last.mod2Enabled, last.mod2Mix, a.mod2Mode != b.mod2Mode, false);
        ambience(s.delayEnabled, s.delayMix, a.delayEnabled, b.delayEnabled, a.delayMix, b.delayMix,
                 last.delayEnabled, last.delayMix, a.delayMode != b.delayMode, s.delayTrails.load());
        ambience(s.delay2Enabled, s.delay2Mix, a.delay2Enabled, b.delay2Enabled, a.delay2Mix, b.delay2Mix,
                 last.delay2Enabled, last.delay2Mix, a.delay2Mode != b.delay2Mode, s.delay2Trails.load());
        ambience(s.reverbEnabled, s.reverbMix, a.reverbEnabled, b.reverbEnabled, a.reverbMix, b.reverbMix,
                 last.reverbEnabled, last.reverbMix, a.reverbMode != b.reverbMode, b.reverbTrails);
        ambience(s.reverb2Enabled, s.reverb2Mix, a.reverb2Enabled, b.reverb2Enabled, a.reverb2Mix, b.reverb2Mix,
                 last.reverb2Enabled, last.reverb2Mix, a.reverb2Mode != b.reverb2Mode, b.reverb2Trails);
        move(s.gateEnabled, a.gateEnabled, b.gateEnabled, last.gateEnabled);
        move(s.compEnabled, a.compEnabled, b.compEnabled, last.compEnabled);
        move(s.fxMode, a.fxMode, b.fxMode, last.fxMode);
        move(s.octaveEnabled, a.octaveEnabled, b.octaveEnabled, last.octaveEnabled);
        move(s.octaveDry, a.octaveDry, b.octaveDry, last.octaveDry);
        move(s.octaveSub, a.octaveSub, b.octaveSub, last.octaveSub);
        move(s.octaveSub2, a.octaveSub2, b.octaveSub2, last.octaveSub2);
        move(s.octaveTone, a.octaveTone, b.octaveTone, last.octaveTone);
        move(s.pogEnabled, a.pogEnabled, b.pogEnabled, last.pogEnabled);
        move(s.whammyEnabled, a.whammyEnabled, b.whammyEnabled, last.whammyEnabled);
        move(s.wahEnabled, a.wahEnabled, b.wahEnabled, last.wahEnabled);
        move(s.ts8Enabled, a.ts8Enabled, b.ts8Enabled, last.ts8Enabled);
        move(s.bbEnabled, a.bbEnabled, b.bbEnabled, last.bbEnabled);
        move(s.ampEnabled, a.ampEnabled, b.ampEnabled, last.ampEnabled);
        move(s.ampBEnabled, a.ampBEnabled, b.ampBEnabled, last.ampBEnabled);
        move(s.cabEnabled, a.cabEnabled, b.cabEnabled, last.cabEnabled);
        move(s.cabBEnabled, a.cabBEnabled, b.cabBEnabled, last.cabBEnabled);
        move(s.reverbFreeze, a.reverbFreeze, b.reverbFreeze, last.reverbFreeze);
        move(s.reverb2Freeze, a.reverb2Freeze, b.reverb2Freeze, last.reverb2Freeze);
        move(s.compSustain, a.compSustain, b.compSustain, last.compSustain);
        move(s.compBlend, a.compBlend, b.compBlend, last.compBlend);
        move(s.pogDry, a.pogDry, b.pogDry, last.pogDry);
        move(s.pogSub2Oct, a.pogSub2Oct, b.pogSub2Oct, last.pogSub2Oct);
        move(s.pogDetune, a.pogDetune, b.pogDetune, last.pogDetune);
        move(s.pogSubOct, a.pogSubOct, b.pogSubOct, last.pogSubOct);
        move(s.pogOctUp, a.pogOctUp, b.pogOctUp, last.pogOctUp);
        move(s.pogOct2Up, a.pogOct2Up, b.pogOct2Up, last.pogOct2Up);
        move(s.pogAttackMs, a.pogAttackMs, b.pogAttackMs, last.pogAttackMs);
        move(s.pogToneHz, a.pogToneHz, b.pogToneHz, last.pogToneHz, Curve::frequency);
        move(s.pogSwellAll, a.pogSwellAll, b.pogSwellAll, last.pogSwellAll);
        move(s.whammyMode, a.whammyMode, b.whammyMode, last.whammyMode);
        move(s.whammyPosition, a.whammyPosition, b.whammyPosition, last.whammyPosition);
        move(s.whammyMix, a.whammyMix, b.whammyMix, last.whammyMix);
        move(s.wahMode, a.wahMode, b.wahMode, last.wahMode);
        move(s.wahPosition, a.wahPosition, b.wahPosition, last.wahPosition);
        move(s.wahMix, a.wahMix, b.wahMix, last.wahMix);
        move(s.ts8Drive, a.ts8Drive, b.ts8Drive, last.ts8Drive);
        move(s.ts8Tone, a.ts8Tone, b.ts8Tone, last.ts8Tone);
        move(s.ts8Level, a.ts8Level, b.ts8Level, last.ts8Level);
        move(s.bbGain, a.bbGain, b.bbGain, last.bbGain);
        move(s.bbVolume, a.bbVolume, b.bbVolume, last.bbVolume);
        move(s.bbBassDb, a.bbBassDb, b.bbBassDb, last.bbBassDb);
        move(s.bbTrebleDb, a.bbTrebleDb, b.bbTrebleDb, last.bbTrebleDb);
        if (a.hasOd2Eq && b.hasOd2Eq)
        {
            move(s.od2BbGain,a.od2BbGain,b.od2BbGain,last.od2BbGain);
            move(s.od2BbVolume,a.od2BbVolume,b.od2BbVolume,last.od2BbVolume);
            move(s.od2BbBassDb,a.od2BbBassDb,b.od2BbBassDb,last.od2BbBassDb);
            move(s.od2BbTrebleDb,a.od2BbTrebleDb,b.od2BbTrebleDb,last.od2BbTrebleDb);
        }
        move(s.soloBoostDb, a.soloBoostDb, b.soloBoostDb, last.soloBoostDb);
        move(s.ampMode, a.ampMode, b.ampMode, last.ampMode);
        move(s.namInputDb, a.namInputDb, b.namInputDb, last.namInputDb);
        move(s.namOutputDb, a.namOutputDb, b.namOutputDb, last.namOutputDb);
        move(s.ampGain, a.ampGain, b.ampGain, last.ampGain);
        move(s.ampBass, a.ampBass, b.ampBass, last.ampBass);
        move(s.ampMid, a.ampMid, b.ampMid, last.ampMid);
        move(s.ampTreble, a.ampTreble, b.ampTreble, last.ampTreble);
        move(s.ampCutOrPresence, a.ampCutOrPresence, b.ampCutOrPresence, last.ampCutOrPresence);
        move(s.ampBright, a.ampBright, b.ampBright, last.ampBright);
        move(s.ampFusionRock, a.ampFusionRock, b.ampFusionRock, last.ampFusionRock);
        move(s.ampFusionMidBoost, a.ampFusionMidBoost, b.ampFusionMidBoost, last.ampFusionMidBoost);
        move(s.ampMaster, a.ampMaster, b.ampMaster, last.ampMaster);
        move(s.ampBMode, a.ampBMode, b.ampBMode, last.ampBMode);
        move(s.namBInputDb, a.namBInputDb, b.namBInputDb, last.namBInputDb);
        move(s.namBOutputDb, a.namBOutputDb, b.namBOutputDb, last.namBOutputDb);
        move(s.ampBGain, a.ampBGain, b.ampBGain, last.ampBGain);
        move(s.ampBBass, a.ampBBass, b.ampBBass, last.ampBBass);
        move(s.ampBMid, a.ampBMid, b.ampBMid, last.ampBMid);
        move(s.ampBTreble, a.ampBTreble, b.ampBTreble, last.ampBTreble);
        move(s.ampBCutOrPresence, a.ampBCutOrPresence, b.ampBCutOrPresence, last.ampBCutOrPresence);
        move(s.ampBBright, a.ampBBright, b.ampBBright, last.ampBBright);
        move(s.ampBFusionRock, a.ampBFusionRock, b.ampBFusionRock, last.ampBFusionRock);
        move(s.ampBFusionMidBoost, a.ampBFusionMidBoost, b.ampBFusionMidBoost, last.ampBFusionMidBoost);
        move(s.ampBMaster, a.ampBMaster, b.ampBMaster, last.ampBMaster);
        move(s.mergeBalance, a.mergeBalance, b.mergeBalance, last.mergeBalance);
        move(s.mergePanA, a.mergePanA, b.mergePanA, last.mergePanA);
        move(s.mergePanB, a.mergePanB, b.mergePanB, last.mergePanB);
        move(s.mergeLevelADb, a.mergeLevelADb, b.mergeLevelADb, last.mergeLevelADb);
        move(s.mergeLevelBDb, a.mergeLevelBDb, b.mergeLevelBDb, last.mergeLevelBDb);
        move(s.mergePhaseInvertB, a.mergePhaseInvertB, b.mergePhaseInvertB, last.mergePhaseInvertB);
        move(s.modSync, a.modSync, b.modSync, last.modSync);
        move(s.modRateHz, a.modRateHz, b.modRateHz, last.modRateHz, Curve::frequency);
        move(s.modSubdiv, a.modSubdiv, b.modSubdiv, last.modSubdiv);
        move(s.mod2Sync, a.mod2Sync, b.mod2Sync, last.mod2Sync);
        move(s.mod2RateHz, a.mod2RateHz, b.mod2RateHz, last.mod2RateHz, Curve::frequency);
        move(s.mod2Subdiv, a.mod2Subdiv, b.mod2Subdiv, last.mod2Subdiv);
        move(s.modMode, a.modMode, b.modMode, last.modMode);
        move(s.modDepth, a.modDepth, b.modDepth, last.modDepth);
        move(s.mod2Mode, a.mod2Mode, b.mod2Mode, last.mod2Mode);
        move(s.mod2Depth, a.mod2Depth, b.mod2Depth, last.mod2Depth);
        move(s.delayMode, a.delayMode, b.delayMode, last.delayMode);
        move(s.delaySubdiv, a.delaySubdiv, b.delaySubdiv, last.delaySubdiv);
        move(s.delaySubdivB, a.delaySubdivB, b.delaySubdivB, last.delaySubdivB);
        move(s.delaySync, a.delaySync, b.delaySync, last.delaySync);
        move(s.delayTimeAMs, a.delayTimeAMs, b.delayTimeAMs, last.delayTimeAMs, Curve::frequency);
        move(s.delayTimeBMs, a.delayTimeBMs, b.delayTimeBMs, last.delayTimeBMs, Curve::frequency);
        move(s.delayFeedback, a.delayFeedback, b.delayFeedback, last.delayFeedback);
        move(s.delayDucking, a.delayDucking, b.delayDucking, last.delayDucking);
        move(s.delay2Mode, a.delay2Mode, b.delay2Mode, last.delay2Mode);
        move(s.delay2Subdiv, a.delay2Subdiv, b.delay2Subdiv, last.delay2Subdiv);
        move(s.delay2SubdivB, a.delay2SubdivB, b.delay2SubdivB, last.delay2SubdivB);
        move(s.delay2Sync, a.delay2Sync, b.delay2Sync, last.delay2Sync);
        move(s.delay2TimeAMs, a.delay2TimeAMs, b.delay2TimeAMs, last.delay2TimeAMs, Curve::frequency);
        move(s.delay2TimeBMs, a.delay2TimeBMs, b.delay2TimeBMs, last.delay2TimeBMs, Curve::frequency);
        move(s.delay2Feedback, a.delay2Feedback, b.delay2Feedback, last.delay2Feedback);
        move(s.reverbMode, a.reverbMode, b.reverbMode, last.reverbMode);
        move(s.reverbDecay, a.reverbDecay, b.reverbDecay, last.reverbDecay);
        move(s.reverbTone, a.reverbTone, b.reverbTone, last.reverbTone);
        move(s.reverbShimmer, a.reverbShimmer, b.reverbShimmer, last.reverbShimmer);
        move(s.reverbDucking, a.reverbDucking, b.reverbDucking, last.reverbDucking);
        move(s.reverb2Mode, a.reverb2Mode, b.reverb2Mode, last.reverb2Mode);
        move(s.reverb2Decay, a.reverb2Decay, b.reverb2Decay, last.reverb2Decay);
        move(s.reverb2Shimmer, a.reverb2Shimmer, b.reverb2Shimmer, last.reverb2Shimmer);
        move(s.reverbPreDelayMs, a.reverbPreDelayMs, b.reverbPreDelayMs, last.reverbPreDelayMs);
        move(s.reverbMod, a.reverbMod, b.reverbMod, last.reverbMod);
        move(s.reverbDuckReleaseMs, a.reverbDuckReleaseMs, b.reverbDuckReleaseMs, last.reverbDuckReleaseMs, Curve::frequency);
        move(s.reverbTrails, a.reverbTrails, b.reverbTrails, last.reverbTrails);
        move(s.reverb2PreDelayMs, a.reverb2PreDelayMs, b.reverb2PreDelayMs, last.reverb2PreDelayMs);
        move(s.reverb2Tone, a.reverb2Tone, b.reverb2Tone, last.reverb2Tone);
        move(s.reverb2Mod, a.reverb2Mod, b.reverb2Mod, last.reverb2Mod);
        move(s.reverb2Ducking, a.reverb2Ducking, b.reverb2Ducking, last.reverb2Ducking);
        move(s.reverb2DuckReleaseMs, a.reverb2DuckReleaseMs, b.reverb2DuckReleaseMs, last.reverb2DuckReleaseMs, Curve::frequency);
        move(s.reverb2Trails, a.reverb2Trails, b.reverb2Trails, last.reverb2Trails);
        for (size_t i=0;i<HexSettings::Count;++i)
        {
            move(s.hex.values[i],a.hex.values[i],b.hex.values[i],last.hex.values[i]);
            move(s.hex2.values[i],a.hex2.values[i],b.hex2.values[i],last.hex2.values[i]);
        }
        move(s.codex.bloom, a.codex.bloom, b.codex.bloom, last.codex.bloom);
        move(s.codex.width, a.codex.width, b.codex.width, last.codex.width);
        move(s.codex.lowCutHz, a.codex.lowCutHz, b.codex.lowCutHz, last.codex.lowCutHz, Curve::frequency);
        move(s.codex.fifth, a.codex.fifth, b.codex.fifth, last.codex.fifth);
        move(s.codex.sub, a.codex.sub, b.codex.sub, last.codex.sub);
        move(s.codex.drift, a.codex.drift, b.codex.drift, last.codex.drift);
        move(s.codex2.bloom, a.codex2.bloom, b.codex2.bloom, last.codex2.bloom);
        move(s.codex2.width, a.codex2.width, b.codex2.width, last.codex2.width);
        move(s.codex2.lowCutHz, a.codex2.lowCutHz, b.codex2.lowCutHz, last.codex2.lowCutHz, Curve::frequency);
        move(s.codex2.fifth, a.codex2.fifth, b.codex2.fifth, last.codex2.fifth);
        move(s.codex2.sub, a.codex2.sub, b.codex2.sub, last.codex2.sub);
        move(s.codex2.drift, a.codex2.drift, b.codex2.drift, last.codex2.drift);
        move(s.shimmer.pitchA, a.shimmer.pitchA, b.shimmer.pitchA, last.shimmer.pitchA);
        move(s.shimmer.pitchB, a.shimmer.pitchB, b.shimmer.pitchB, last.shimmer.pitchB);
        move(s.shimmer.balance, a.shimmer.balance, b.shimmer.balance, last.shimmer.balance);
        move(s.shimmer.regen, a.shimmer.regen, b.shimmer.regen, last.shimmer.regen);
        move(s.shimmer.colour, a.shimmer.colour, b.shimmer.colour, last.shimmer.colour);
        move(s.shimmer2.pitchA, a.shimmer2.pitchA, b.shimmer2.pitchA, last.shimmer2.pitchA);
        move(s.shimmer2.pitchB, a.shimmer2.pitchB, b.shimmer2.pitchB, last.shimmer2.pitchB);
        move(s.shimmer2.balance, a.shimmer2.balance, b.shimmer2.balance, last.shimmer2.balance);
        move(s.shimmer2.regen, a.shimmer2.regen, b.shimmer2.regen, last.shimmer2.regen);
        move(s.shimmer2.colour, a.shimmer2.colour, b.shimmer2.colour, last.shimmer2.colour);
        if (!pedal && position>=1) running=false;
        return true;
    }
private:
    enum class Curve { normal, frequency, enter, exit, change, trail };
    SceneSnapshot a,b,last;
    std::bitset<256> released;
    double since=0;
    int duration=0;
    float position=0;
    bool running=false,pedal=false,switched=false;
};
}
