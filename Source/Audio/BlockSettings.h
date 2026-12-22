#pragma once
#include "Audio/RigState.h"
#include "Audio/SignalChainGraph.h"

namespace worship::blockSettings
{
using Node = ChainNodeType;

inline juce::String family(Node n)
{
    switch (n)
    {
        case Node::Pog: case Node::Whammy: return "FX";
        case Node::Mod: case Node::Mod2: return "Mod";
        case Node::Delay: case Node::Delay2: return "Delay";
        case Node::Reverb: case Node::Reverb2: return "Reverb";
        case Node::Gate: case Node::Comp: case Node::Wah: case Node::SoloBoost:
            return ChainTopology::getNodeKey(n);
        default: return {};
    }
}

// Bypass, Freeze, global tempo, routing and controller assignments stay local.
template<class Visitor>
void fields(RigState& s, Node node, Visitor visit, int fx = 0)
{
    switch (node)
    {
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
            visit("Mode", b ? s.reverb2Mode : s.reverbMode, 0, 7);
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
    if (node == Node::Whammy) fx = 1;
    if (node == Node::Pog && fx < 0) fx = s.fxMode.load();
    if (node == Node::Pog || node == Node::Whammy) data->setProperty("FxModel", fx);
    fields(s, node, [data](const char* key, auto& value, double, double)
    { data->setProperty(key, value.load()); }, fx);
    return juce::var(data);
}

inline bool apply(RigState& s, Node node, const juce::var& data, bool separateWhammy = false)
{
    if (family(node).isEmpty() || data.getProperty("family", "").toString() != family(node)
        || int(data.getProperty("version", 0)) != 1) return false;
    int fx = 0;
    if (node == Node::Pog || node == Node::Whammy)
    {
        const auto model = data.getProperty("FxModel", -1);
        if (!model.isInt() || int(model) < 0 || int(model) > 2) return false;
        fx = int(model);
        if (node == Node::Whammy ? fx != 1 : separateWhammy && fx == 1) return false;
    }
    bool valid = true;
    fields(s, node, [&](const char* key, auto& value, double lo, double hi)
    {
        const auto v = data.getProperty(key, juce::var());
        const double number = double(v);
        if (!(v.isBool() || v.isInt() || v.isDouble() || v.isInt64())
            || !(number >= lo - 0.00001 && number <= hi + 0.00001)
            || (std::is_integral_v<decltype(value.load())> && number != std::floor(number)))
            valid = false;
    }, fx);
    if (!valid) return false;
    fields(s, node, [&](const char* key, auto& value, double, double)
    { value.store(static_cast<decltype(value.load())>(data.getProperty(key, 0))); }, fx);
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
}
