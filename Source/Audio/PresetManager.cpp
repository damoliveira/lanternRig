#include "Audio/PresetManager.h"
#include "Audio/BlockSettings.h"
#include "Audio/AssetLibraryManager.h"
#include <algorithm>

namespace worship
{

namespace
{
juce::var encodeShimmer(ShimmerSettings s)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("pitchA", s.pitchA);
    o->setProperty("pitchB", s.pitchB);
    o->setProperty("balance", s.balance);
    o->setProperty("regen", s.regen);
    o->setProperty("colour", s.colour);
    return juce::var(o);
}

ShimmerSettings decodeShimmer(const juce::var& value)
{
    ShimmerSettings s;
    if (auto* o = value.getDynamicObject())
    {
        const auto read = [o](const char* key, float fallback, float lo = 0, float hi = 1)
        {
            if (!o->hasProperty(key)) return fallback;
            const float v = static_cast<float>(o->getProperty(key));
            return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
        };
        s.pitchA = juce::roundToInt(read("pitchA", 12, -12, 24));
        s.pitchB = juce::roundToInt(read("pitchB", 19, -12, 24));
        s.balance = read("balance", s.balance);
        s.regen = read("regen", s.regen);
        s.colour = read("colour", s.colour);
    }
    return s;
}

juce::var encodeCodex(CodexSettings c)
{
    auto* o = new juce::DynamicObject();
    o->setProperty("bloom", c.bloom);
    o->setProperty("width", c.width);
    o->setProperty("lowCutHz", c.lowCutHz);
    o->setProperty("fifth", c.fifth);
    o->setProperty("sub", c.sub);
    o->setProperty("drift", c.drift);
    return juce::var(o);
}

CodexSettings decodeCodex(const juce::var& v)
{
    CodexSettings c;
    if (auto* o = v.getDynamicObject())
    {
        auto read = [o](const char* key, float fallback, float lo = 0.0f, float hi = 1.0f)
        {
            if (!o->hasProperty(key)) return fallback;
            const float x = static_cast<float>(o->getProperty(key));
            return std::isfinite(x) ? std::clamp(x, lo, hi) : fallback;
        };
        c.bloom = read("bloom", c.bloom);
        c.width = read("width", c.width, 0.0f, 1.5f);
        c.lowCutHz = read("lowCutHz", c.lowCutHz, 60.0f, 480.0f);
        c.fifth = read("fifth", c.fifth);
        c.sub = read("sub", c.sub);
        c.drift = read("drift", c.drift);
    }
    return c;
}

constexpr float kLockedMasterVolumeDb = -18.0f;
constexpr float kDefaultCabOutputDb   = 12.0f;

juce::String getDefaultCabIrPath()
{
    const auto irFile = AssetLibrary::getIrsDirectory()
                            .getChildFile("TJ 69MARSH412 GRN 121-545.wav");
    return irFile.existsAsFile() ? AssetLibrary::toPortablePath(irFile) : juce::String();
}

void applyDefaultCabAndMaster(PresetData& p)
{
    const auto defaultIr = getDefaultCabIrPath();
    const bool hasIr     = defaultIr.isNotEmpty();
    p.compEnabled        = false;
    p.cabEnabled         = true;
    p.cabUseCustomIr     = hasIr;
    p.cabUseCustomIrB    = hasIr;
    p.cabIrPath          = defaultIr;
    p.cabIrBPath         = defaultIr;
    p.cabOutputDb        = kDefaultCabOutputDb;
    p.masterVolumeDb     = kLockedMasterVolumeDb;
}
} // namespace

// =============================================================================
// SceneSnapshot — 0 ms Gapless Snapshot (NEVER reloads NAM/IR or resets trails!)
// =============================================================================
SceneSnapshot SceneSnapshot::captureFromState(const RigState& s, const juce::String& sceneName, CtrlColor col) noexcept
{
    SceneSnapshot sc;
    sc.name       = sceneName.isNotEmpty() ? sceneName : "Scene";
    sc.color      = col;
    sc.configured = true;

    sc.gateEnabled   = s.gateEnabled.load(std::memory_order_relaxed);
    sc.compEnabled   = s.compEnabled.load(std::memory_order_relaxed);
    sc.fxMode = s.fxMode.load(std::memory_order_relaxed);
    sc.octaveEnabled = s.octaveEnabled.load(std::memory_order_relaxed);
    sc.octaveDry = s.octaveDry.load(std::memory_order_relaxed);
    sc.octaveSub = s.octaveSub.load(std::memory_order_relaxed);
    sc.octaveSub2 = s.octaveSub2.load(std::memory_order_relaxed);
    sc.octaveTone = s.octaveTone.load(std::memory_order_relaxed);
    sc.pogEnabled    = s.pogEnabled.load(std::memory_order_relaxed);
    sc.whammyEnabled = s.whammyEnabled.load(std::memory_order_relaxed);
    sc.wahEnabled    = s.wahEnabled.load(std::memory_order_relaxed);
    sc.ts8Enabled    = s.ts8Enabled.load(std::memory_order_relaxed);
    sc.bbEnabled     = s.bbEnabled.load(std::memory_order_relaxed);
    sc.ampEnabled    = s.ampEnabled.load(std::memory_order_relaxed);
    sc.ampBEnabled   = s.ampBEnabled.load(std::memory_order_relaxed);
    sc.cabEnabled    = s.cabEnabled.load(std::memory_order_relaxed);
    sc.cabBEnabled   = s.cabBEnabled.load(std::memory_order_relaxed);
    sc.modEnabled     = s.modEnabled.load(std::memory_order_relaxed);
    sc.mod2Enabled    = s.mod2Enabled.load(std::memory_order_relaxed);
    sc.delayEnabled   = s.delayEnabled.load(std::memory_order_relaxed);
    sc.delay2Enabled  = s.delay2Enabled.load(std::memory_order_relaxed);
    sc.reverbEnabled  = s.reverbEnabled.load(std::memory_order_relaxed);
    sc.reverb2Enabled = s.reverb2Enabled.load(std::memory_order_relaxed);
    sc.reverbFreeze   = s.reverbFreeze.load(std::memory_order_relaxed);
    sc.reverb2Freeze  = s.reverb2Freeze.load(std::memory_order_relaxed);

    sc.compSustain        = s.compSustain.load(std::memory_order_relaxed);
    sc.compBlend          = s.compBlend.load(std::memory_order_relaxed);
    sc.pogDry             = s.pogDry.load(std::memory_order_relaxed);
    sc.pogSub2Oct          = s.pogSub2Oct.load(std::memory_order_relaxed);
    sc.pogDetune          = s.pogDetune.load(std::memory_order_relaxed);
    sc.pogSubOct          = s.pogSubOct.load(std::memory_order_relaxed);
    sc.pogOctUp           = s.pogOctUp.load(std::memory_order_relaxed);
    sc.pogOct2Up          = s.pogOct2Up.load(std::memory_order_relaxed);
    sc.pogAttackMs        = s.pogAttackMs.load(std::memory_order_relaxed);
    sc.pogToneHz          = s.pogToneHz.load(std::memory_order_relaxed);
    sc.pogSwellAll        = s.pogSwellAll.load(std::memory_order_relaxed);
    sc.whammyMode         = s.whammyMode.load(std::memory_order_relaxed);
    sc.whammyPosition     = s.whammyPosition.load(std::memory_order_relaxed);
    sc.whammyMix          = s.whammyMix.load(std::memory_order_relaxed);
    sc.wahMode            = s.wahMode.load(std::memory_order_relaxed);
    sc.wahPosition        = s.wahPosition.load(std::memory_order_relaxed);
    sc.wahMix             = s.wahMix.load(std::memory_order_relaxed);
    sc.ts8Drive           = s.ts8Drive.load(std::memory_order_relaxed);
    sc.ts8Tone            = s.ts8Tone.load(std::memory_order_relaxed);
    sc.ts8Level           = s.ts8Level.load(std::memory_order_relaxed);
    sc.bbGain             = s.bbGain.load(std::memory_order_relaxed);
    sc.bbVolume           = s.bbVolume.load(std::memory_order_relaxed);
    sc.bbBassDb           = s.bbBassDb.load(std::memory_order_relaxed);
    sc.bbTrebleDb         = s.bbTrebleDb.load(std::memory_order_relaxed);
    sc.hasOd2Eq = s.od2Model.load()>=int(OdModel::Klon);
    sc.od2BbGain = s.od2BbGain.load();
    sc.od2BbVolume = s.od2BbVolume.load();
    sc.od2BbBassDb = s.od2BbBassDb.load();
    sc.od2BbTrebleDb = s.od2BbTrebleDb.load();
    sc.soloBoostDb        = s.soloBoostDb.load(std::memory_order_relaxed);

    sc.ampMode            = s.ampMode.load(std::memory_order_relaxed);
    sc.namInputDb         = s.namInputDb.load(std::memory_order_relaxed);
    sc.namOutputDb        = s.namOutputDb.load(std::memory_order_relaxed);
    sc.ampGain            = s.ampGain.load(std::memory_order_relaxed);
    sc.ampBass            = s.ampBass.load(std::memory_order_relaxed);
    sc.ampMid             = s.ampMid.load(std::memory_order_relaxed);
    sc.ampTreble          = s.ampTreble.load(std::memory_order_relaxed);
    sc.ampCutOrPresence   = s.ampCutOrPresence.load(std::memory_order_relaxed);
    sc.ampBright          = s.ampBright.load(std::memory_order_relaxed);
    sc.ampFusionRock      = s.ampFusionRock.load(std::memory_order_relaxed);
    sc.ampFusionMidBoost  = s.ampFusionMidBoost.load(std::memory_order_relaxed);
    sc.ampMaster          = s.ampMaster.load(std::memory_order_relaxed);

    sc.ampBMode           = s.ampBMode.load(std::memory_order_relaxed);
    sc.namBInputDb        = s.namBInputDb.load(std::memory_order_relaxed);
    sc.namBOutputDb       = s.namBOutputDb.load(std::memory_order_relaxed);
    sc.ampBGain           = s.ampBGain.load(std::memory_order_relaxed);
    sc.ampBBass           = s.ampBBass.load(std::memory_order_relaxed);
    sc.ampBMid            = s.ampBMid.load(std::memory_order_relaxed);
    sc.ampBTreble         = s.ampBTreble.load(std::memory_order_relaxed);
    sc.ampBCutOrPresence  = s.ampBCutOrPresence.load(std::memory_order_relaxed);
    sc.ampBBright         = s.ampBBright.load(std::memory_order_relaxed);
    sc.ampBFusionRock     = s.ampBFusionRock.load(std::memory_order_relaxed);
    sc.ampBFusionMidBoost = s.ampBFusionMidBoost.load(std::memory_order_relaxed);
    sc.ampBMaster         = s.ampBMaster.load(std::memory_order_relaxed);

    sc.mergeBalance       = s.mergeBalance.load(std::memory_order_relaxed);
    sc.mergePanA          = s.mergePanA.load(std::memory_order_relaxed);
    sc.mergePanB          = s.mergePanB.load(std::memory_order_relaxed);
    sc.mergeLevelADb      = s.mergeLevelADb.load(std::memory_order_relaxed);
    sc.mergeLevelBDb      = s.mergeLevelBDb.load(std::memory_order_relaxed);
    sc.mergePhaseInvertB  = s.mergePhaseInvertB.load(std::memory_order_relaxed);

    sc.modSync = s.modSync.load();
    sc.modRateHz = s.modRateHz.load();
    sc.modSubdiv = s.modSubdiv.load();
    sc.mod2Sync = s.mod2Sync.load();
    sc.mod2RateHz = s.mod2RateHz.load();
    sc.mod2Subdiv = s.mod2Subdiv.load();
    sc.modMode            = s.modMode.load(std::memory_order_relaxed);
    sc.modDepth           = s.modDepth.load(std::memory_order_relaxed);
    sc.modMix             = s.modMix.load(std::memory_order_relaxed);
    sc.mod2Mode           = s.mod2Mode.load(std::memory_order_relaxed);
    sc.mod2Depth          = s.mod2Depth.load(std::memory_order_relaxed);
    sc.mod2Mix            = s.mod2Mix.load(std::memory_order_relaxed);
    sc.delayMode          = s.delayMode.load(std::memory_order_relaxed);
    sc.delaySubdiv        = s.delaySubdiv.load(std::memory_order_relaxed);
    sc.delaySubdivB       = s.delaySubdivB.load(std::memory_order_relaxed);
    sc.delaySync = s.delaySync.load();
    sc.delayTimeAMs = s.delayTimeAMs.load();
    sc.delayTimeBMs = s.delayTimeBMs.load();
    sc.delayFeedback      = s.delayFeedback.load(std::memory_order_relaxed);
    sc.ambientLevel=s.ambientLevel.load();
    sc.delayMix           = s.delayMix.load(std::memory_order_relaxed);
    sc.delayDucking       = s.delayDucking.load(std::memory_order_relaxed);
    sc.delay2Mode         = s.delay2Mode.load(std::memory_order_relaxed);
    sc.delay2Subdiv       = s.delay2Subdiv.load(std::memory_order_relaxed);
    sc.delay2SubdivB      = s.delay2SubdivB.load(std::memory_order_relaxed);
    sc.delay2Sync = s.delay2Sync.load();
    sc.delay2TimeAMs = s.delay2TimeAMs.load();
    sc.delay2TimeBMs = s.delay2TimeBMs.load();
    sc.delay2Feedback     = s.delay2Feedback.load(std::memory_order_relaxed);
    sc.delay2Mix          = s.delay2Mix.load(std::memory_order_relaxed);
    sc.reverbMode         = s.reverbMode.load(std::memory_order_relaxed);
    sc.codex = s.codex.read();
    sc.hex = s.hex.read();
    sc.shimmer = s.shimmer.read();
    sc.codex2 = s.codex2.read();
    sc.hex2 = s.hex2.read();
    sc.shimmer2 = s.shimmer2.read();
    sc.reverbDecay        = s.reverbDecay.load(std::memory_order_relaxed);
    sc.reverbTone         = s.reverbTone.load(std::memory_order_relaxed);
    sc.reverbShimmer      = s.reverbShimmer.load(std::memory_order_relaxed);
    sc.reverbMix          = s.reverbMix.load(std::memory_order_relaxed);
    sc.reverbDucking      = s.reverbDucking.load(std::memory_order_relaxed);
    sc.reverb2Mode        = s.reverb2Mode.load(std::memory_order_relaxed);
    sc.reverb2Decay       = s.reverb2Decay.load(std::memory_order_relaxed);
    sc.reverb2Mix         = s.reverb2Mix.load(std::memory_order_relaxed);
    sc.reverb2Shimmer = s.reverb2Shimmer.load(std::memory_order_relaxed);
    sc.reverbPreDelayMs = s.reverbPreDelayMs.load(std::memory_order_relaxed);
    sc.reverbMod = s.reverbMod.load(std::memory_order_relaxed);
    sc.reverbDuckReleaseMs = s.reverbDuckReleaseMs.load(std::memory_order_relaxed);
    sc.reverbTrails = s.reverbTrails.load(std::memory_order_relaxed);
    sc.reverb2PreDelayMs = s.reverb2PreDelayMs.load(std::memory_order_relaxed);
    sc.reverb2Tone = s.reverb2Tone.load(std::memory_order_relaxed);
    sc.reverb2Mod = s.reverb2Mod.load(std::memory_order_relaxed);
    sc.reverb2Ducking = s.reverb2Ducking.load(std::memory_order_relaxed);
    sc.reverb2DuckReleaseMs = s.reverb2DuckReleaseMs.load(std::memory_order_relaxed);
    sc.reverb2Trails = s.reverb2Trails.load(std::memory_order_relaxed);

    return sc;
}

void SceneSnapshot::applyToStateGapless(const SceneSnapshot& sc, RigState& s) noexcept
{
    // Pure lock-free atomic updates -> SmoothedValues handle 0 ms clickless morph with Trails intact!
    s.gateEnabled.store(sc.gateEnabled, std::memory_order_relaxed);
    s.compEnabled.store(sc.compEnabled, std::memory_order_relaxed);
    s.fxMode.store(sc.fxMode, std::memory_order_relaxed);
    s.octaveEnabled.store(sc.octaveEnabled, std::memory_order_relaxed);
    s.octaveDry.store(sc.octaveDry, std::memory_order_relaxed);
    s.octaveSub.store(sc.octaveSub, std::memory_order_relaxed);
    s.octaveSub2.store(sc.octaveSub2, std::memory_order_relaxed);
    s.octaveTone.store(sc.octaveTone, std::memory_order_relaxed);
    s.pogEnabled.store(sc.pogEnabled, std::memory_order_relaxed);
    s.whammyEnabled.store(sc.whammyEnabled, std::memory_order_relaxed);
    s.wahEnabled.store(sc.wahEnabled, std::memory_order_relaxed);
    s.ts8Enabled.store(sc.ts8Enabled, std::memory_order_relaxed);
    s.bbEnabled.store(sc.bbEnabled, std::memory_order_relaxed);
    s.ampEnabled.store(sc.ampEnabled, std::memory_order_relaxed);
    s.ampBEnabled.store(sc.ampBEnabled, std::memory_order_relaxed);
    s.cabEnabled.store(sc.cabEnabled, std::memory_order_relaxed);
    s.cabBEnabled.store(sc.cabBEnabled, std::memory_order_relaxed);
    s.modEnabled.store(sc.modEnabled, std::memory_order_relaxed);
    s.mod2Enabled.store(sc.mod2Enabled, std::memory_order_relaxed);
    s.delayEnabled.store(sc.delayEnabled, std::memory_order_relaxed);
    s.delay2Enabled.store(sc.delay2Enabled, std::memory_order_relaxed);
    s.reverbEnabled.store(sc.reverbEnabled, std::memory_order_relaxed);
    s.reverb2Enabled.store(sc.reverb2Enabled, std::memory_order_relaxed);
    s.reverbFreeze.store(sc.reverbFreeze, std::memory_order_relaxed);
    s.reverb2Freeze.store(sc.reverb2Freeze, std::memory_order_relaxed);

    s.compSustain.store(sc.compSustain, std::memory_order_relaxed);
    s.compBlend.store(sc.compBlend, std::memory_order_relaxed);
    s.pogDry.store(sc.pogDry, std::memory_order_relaxed);
    s.pogSub2Oct.store(sc.pogSub2Oct, std::memory_order_relaxed);
    s.pogDetune.store(sc.pogDetune, std::memory_order_relaxed);
    s.pogSubOct.store(sc.pogSubOct, std::memory_order_relaxed);
    s.pogOctUp.store(sc.pogOctUp, std::memory_order_relaxed);
    s.pogOct2Up.store(sc.pogOct2Up, std::memory_order_relaxed);
    s.pogAttackMs.store(sc.pogAttackMs, std::memory_order_relaxed);
    if (sc.pogToneHz > 0)
    {
        s.pogToneHz.store(sc.pogToneHz, std::memory_order_relaxed);
        s.pogSwellAll.store(sc.pogSwellAll, std::memory_order_relaxed);
    }
    s.whammyMode.store(sc.whammyMode, std::memory_order_relaxed);
    s.whammyPosition.store(sc.whammyPosition, std::memory_order_relaxed);
    s.whammyMix.store(sc.whammyMix, std::memory_order_relaxed);
    s.wahMode.store(sc.wahMode, std::memory_order_relaxed);
    s.wahPosition.store(sc.wahPosition, std::memory_order_relaxed);
    s.wahMix.store(sc.wahMix, std::memory_order_relaxed);
    s.ts8Drive.store(sc.ts8Drive, std::memory_order_relaxed);
    s.ts8Tone.store(sc.ts8Tone, std::memory_order_relaxed);
    s.ts8Level.store(sc.ts8Level, std::memory_order_relaxed);
    s.bbGain.store(sc.bbGain, std::memory_order_relaxed);
    s.bbVolume.store(sc.bbVolume, std::memory_order_relaxed);
    s.bbBassDb.store(sc.bbBassDb, std::memory_order_relaxed);
    s.bbTrebleDb.store(sc.bbTrebleDb, std::memory_order_relaxed);
    if (sc.hasOd2Eq && s.od2Model.load()>=int(OdModel::Klon))
    {
        s.od2BbGain=sc.od2BbGain;
        s.od2BbVolume=sc.od2BbVolume;
        s.od2BbBassDb=sc.od2BbBassDb;
        s.od2BbTrebleDb=sc.od2BbTrebleDb;
    }
    s.soloBoostDb.store(sc.soloBoostDb, std::memory_order_relaxed);

    s.ampMode.store(sc.ampMode, std::memory_order_relaxed);
    s.namInputDb.store(sc.namInputDb, std::memory_order_relaxed);
    s.namOutputDb.store(sc.namOutputDb, std::memory_order_relaxed);
    s.ampGain.store(sc.ampGain, std::memory_order_relaxed);
    s.ampBass.store(sc.ampBass, std::memory_order_relaxed);
    s.ampMid.store(sc.ampMid, std::memory_order_relaxed);
    s.ampTreble.store(sc.ampTreble, std::memory_order_relaxed);
    s.ampCutOrPresence.store(sc.ampCutOrPresence, std::memory_order_relaxed);
    s.ampBright.store(sc.ampBright, std::memory_order_relaxed);
    s.ampFusionRock.store(sc.ampFusionRock, std::memory_order_relaxed);
    s.ampFusionMidBoost.store(sc.ampFusionMidBoost, std::memory_order_relaxed);
    s.ampMaster.store(sc.ampMaster, std::memory_order_relaxed);

    s.ampBMode.store(sc.ampBMode, std::memory_order_relaxed);
    s.namBInputDb.store(sc.namBInputDb, std::memory_order_relaxed);
    s.namBOutputDb.store(sc.namBOutputDb, std::memory_order_relaxed);
    s.ampBGain.store(sc.ampBGain, std::memory_order_relaxed);
    s.ampBBass.store(sc.ampBBass, std::memory_order_relaxed);
    s.ampBMid.store(sc.ampBMid, std::memory_order_relaxed);
    s.ampBTreble.store(sc.ampBTreble, std::memory_order_relaxed);
    s.ampBCutOrPresence.store(sc.ampBCutOrPresence, std::memory_order_relaxed);
    s.ampBBright.store(sc.ampBBright, std::memory_order_relaxed);
    s.ampBFusionRock.store(sc.ampBFusionRock, std::memory_order_relaxed);
    s.ampBFusionMidBoost.store(sc.ampBFusionMidBoost, std::memory_order_relaxed);
    s.ampBMaster.store(sc.ampBMaster, std::memory_order_relaxed);

    s.mergeBalance.store(sc.mergeBalance, std::memory_order_relaxed);
    s.mergePanA.store(sc.mergePanA, std::memory_order_relaxed);
    s.mergePanB.store(sc.mergePanB, std::memory_order_relaxed);
    s.mergeLevelADb.store(sc.mergeLevelADb, std::memory_order_relaxed);
    s.mergeLevelBDb.store(sc.mergeLevelBDb, std::memory_order_relaxed);
    s.mergePhaseInvertB.store(sc.mergePhaseInvertB, std::memory_order_relaxed);

    s.modSync.store(sc.modSync);
    s.modRateHz.store(sc.modRateHz);
    s.modSubdiv.store(sc.modSubdiv);
    s.mod2Sync.store(sc.mod2Sync);
    s.mod2RateHz.store(sc.mod2RateHz);
    s.mod2Subdiv.store(sc.mod2Subdiv);
    s.modMode.store(sc.modMode, std::memory_order_relaxed);
    s.modDepth.store(sc.modDepth, std::memory_order_relaxed);
    s.modMix.store(sc.modMix, std::memory_order_relaxed);
    s.mod2Mode.store(sc.mod2Mode, std::memory_order_relaxed);
    s.mod2Depth.store(sc.mod2Depth, std::memory_order_relaxed);
    s.mod2Mix.store(sc.mod2Mix, std::memory_order_relaxed);
    s.delayMode.store(sc.delayMode, std::memory_order_relaxed);
    s.delaySubdiv.store(sc.delaySubdiv, std::memory_order_relaxed);
    s.delaySubdivB.store(sc.delaySubdivB, std::memory_order_relaxed);
    s.delaySync.store(sc.delaySync);
    s.delayTimeAMs.store(sc.delayTimeAMs);
    s.delayTimeBMs.store(sc.delayTimeBMs);
    s.delayFeedback.store(sc.delayFeedback, std::memory_order_relaxed);
    s.ambientLevel=sc.ambientLevel;
    s.delayMix.store(sc.delayMix, std::memory_order_relaxed);
    s.delayDucking.store(sc.delayDucking, std::memory_order_relaxed);
    s.delay2Mode.store(sc.delay2Mode, std::memory_order_relaxed);
    s.delay2Subdiv.store(sc.delay2Subdiv, std::memory_order_relaxed);
    s.delay2SubdivB.store(sc.delay2SubdivB, std::memory_order_relaxed);
    s.delay2Sync.store(sc.delay2Sync);
    s.delay2TimeAMs.store(sc.delay2TimeAMs);
    s.delay2TimeBMs.store(sc.delay2TimeBMs);
    s.delay2Feedback.store(sc.delay2Feedback, std::memory_order_relaxed);
    s.delay2Mix.store(sc.delay2Mix, std::memory_order_relaxed);
    s.reverbMode.store(sc.reverbMode, std::memory_order_relaxed);
    s.codex.set(sc.codex);
    s.hex.set(sc.hex);
    s.shimmer.set(sc.shimmer);
    s.codex2.set(sc.codex2);
    s.hex2.set(sc.hex2);
    s.shimmer2.set(sc.shimmer2);
    s.reverbDecay.store(sc.reverbDecay, std::memory_order_relaxed);
    s.reverbTone.store(sc.reverbTone, std::memory_order_relaxed);
    s.reverbShimmer.store(sc.reverbShimmer, std::memory_order_relaxed);
    s.reverbMix.store(sc.reverbMix, std::memory_order_relaxed);
    s.reverbDucking.store(sc.reverbDucking, std::memory_order_relaxed);
    s.reverb2Mode.store(sc.reverb2Mode, std::memory_order_relaxed);
    s.reverb2Decay.store(sc.reverb2Decay, std::memory_order_relaxed);
    s.reverb2Mix.store(sc.reverb2Mix, std::memory_order_relaxed);
    s.reverb2Shimmer.store(sc.reverb2Shimmer, std::memory_order_relaxed);
    s.reverbPreDelayMs.store(sc.reverbPreDelayMs, std::memory_order_relaxed);
    s.reverbMod.store(sc.reverbMod, std::memory_order_relaxed);
    s.reverbDuckReleaseMs.store(sc.reverbDuckReleaseMs, std::memory_order_relaxed);
    s.reverbTrails.store(sc.reverbTrails, std::memory_order_relaxed);
    s.reverb2PreDelayMs.store(sc.reverb2PreDelayMs, std::memory_order_relaxed);
    s.reverb2Tone.store(sc.reverb2Tone, std::memory_order_relaxed);
    s.reverb2Mod.store(sc.reverb2Mod, std::memory_order_relaxed);
    s.reverb2Ducking.store(sc.reverb2Ducking, std::memory_order_relaxed);
    s.reverb2DuckReleaseMs.store(sc.reverb2DuckReleaseMs, std::memory_order_relaxed);
    s.reverb2Trails.store(sc.reverb2Trails, std::memory_order_relaxed);
}

juce::var SceneSnapshot::toJsonVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty("name", name);
    o->setProperty("color", static_cast<int>(color));
    o->setProperty("configured", configured);

    o->setProperty("gateEnabled", gateEnabled);
    o->setProperty("compEnabled", compEnabled);
    o->setProperty("fxMode", fxMode);
    o->setProperty("octaveEnabled", octaveEnabled);
    o->setProperty("octaveDry", octaveDry);
    o->setProperty("octaveSub", octaveSub);
    o->setProperty("octaveSub2", octaveSub2);
    o->setProperty("octaveTone", octaveTone);
    o->setProperty("pogEnabled", pogEnabled);
    o->setProperty("whammyEnabled", whammyEnabled);
    o->setProperty("wahEnabled", wahEnabled);
    o->setProperty("ts8Enabled", ts8Enabled);
    o->setProperty("bbEnabled", bbEnabled);
    o->setProperty("ampEnabled", ampEnabled);
    o->setProperty("ampBEnabled", ampBEnabled);
    o->setProperty("cabEnabled", cabEnabled);
    o->setProperty("cabBEnabled", cabBEnabled);
    o->setProperty("modEnabled", modEnabled);
    o->setProperty("mod2Enabled", mod2Enabled);
    o->setProperty("delayEnabled", delayEnabled);
    o->setProperty("delay2Enabled", delay2Enabled);
    o->setProperty("reverbEnabled", reverbEnabled);
    o->setProperty("reverb2Enabled", reverb2Enabled);
    o->setProperty("reverbFreeze", reverbFreeze);
    o->setProperty("reverb2Freeze", reverb2Freeze);

    o->setProperty("compSustain", compSustain);
    o->setProperty("compBlend", compBlend);
    o->setProperty("pogDry", pogDry);
    o->setProperty("pogSub2Oct", pogSub2Oct);
    o->setProperty("pogDetune", pogDetune);
    o->setProperty("pogSubOct", pogSubOct);
    o->setProperty("pogOctUp", pogOctUp);
    o->setProperty("pogOct2Up", pogOct2Up);
    o->setProperty("pogAttackMs", pogAttackMs);
    o->setProperty("pogToneHz", pogToneHz);
    o->setProperty("pogSwellAll", pogSwellAll);
    o->setProperty("whammyMode", whammyMode);
    o->setProperty("whammyPosition", whammyPosition);
    o->setProperty("whammyMix", whammyMix);
    o->setProperty("wahMode", wahMode);
    o->setProperty("wahPosition", wahPosition);
    o->setProperty("wahMix", wahMix);
    o->setProperty("ts8Drive", ts8Drive);
    o->setProperty("ts8Tone", ts8Tone);
    o->setProperty("ts8Level", ts8Level);
    o->setProperty("bbGain", bbGain);
    o->setProperty("bbVolume", bbVolume);
    o->setProperty("bbBassDb", bbBassDb);
    o->setProperty("bbTrebleDb", bbTrebleDb);
    if (hasOd2Eq)
    {
        o->setProperty("od2BbGain",od2BbGain);
        o->setProperty("od2BbVolume",od2BbVolume);
        o->setProperty("od2BbBassDb",od2BbBassDb);
        o->setProperty("od2BbTrebleDb",od2BbTrebleDb);
    }
    o->setProperty("soloBoostDb", soloBoostDb);

    o->setProperty("ampMode", ampMode);
    o->setProperty("namInputDb", namInputDb);
    o->setProperty("namOutputDb", namOutputDb);
    o->setProperty("ampGain", ampGain);
    o->setProperty("ampBass", ampBass);
    o->setProperty("ampMid", ampMid);
    o->setProperty("ampTreble", ampTreble);
    o->setProperty("ampCutOrPresence", ampCutOrPresence);
    o->setProperty("ampBright", ampBright);
    o->setProperty("ampFusionRock", ampFusionRock);
    o->setProperty("ampFusionMidBoost", ampFusionMidBoost);
    o->setProperty("ampMaster", ampMaster);

    o->setProperty("ampBMode", ampBMode);
    o->setProperty("namBInputDb", namBInputDb);
    o->setProperty("namBOutputDb", namBOutputDb);
    o->setProperty("ampBGain", ampBGain);
    o->setProperty("ampBBass", ampBBass);
    o->setProperty("ampBMid", ampBMid);
    o->setProperty("ampBTreble", ampBTreble);
    o->setProperty("ampBCutOrPresence", ampBCutOrPresence);
    o->setProperty("ampBBright", ampBBright);
    o->setProperty("ampBFusionRock", ampBFusionRock);
    o->setProperty("ampBFusionMidBoost", ampBFusionMidBoost);
    o->setProperty("ampBMaster", ampBMaster);

    o->setProperty("mergeBalance", mergeBalance);
    o->setProperty("mergePanA", mergePanA);
    o->setProperty("mergePanB", mergePanB);
    o->setProperty("mergeLevelADb", mergeLevelADb);
    o->setProperty("mergeLevelBDb", mergeLevelBDb);
    o->setProperty("mergePhaseInvertB", mergePhaseInvertB);

    o->setProperty("modSync", modSync);
    o->setProperty("modRateHz", modRateHz);
    o->setProperty("modSubdiv", modSubdiv);
    o->setProperty("mod2Sync", mod2Sync);
    o->setProperty("mod2RateHz", mod2RateHz);
    o->setProperty("mod2Subdiv", mod2Subdiv);
    o->setProperty("modMode", modMode);
    o->setProperty("modDepth", modDepth);
    o->setProperty("modMix", modMix);
    o->setProperty("mod2Mode", mod2Mode);
    o->setProperty("mod2Depth", mod2Depth);
    o->setProperty("mod2Mix", mod2Mix);
    o->setProperty("delayMode", delayMode);
    o->setProperty("delaySubdiv", delaySubdiv);
    o->setProperty("delaySubdivB", delaySubdivB);
    o->setProperty("delaySync", delaySync);
    o->setProperty("delayTimeAMs", delayTimeAMs);
    o->setProperty("delayTimeBMs", delayTimeBMs);
    o->setProperty("delayFeedback", delayFeedback);
    o->setProperty("ambientLevel",ambientLevel);
    o->setProperty("delayMix", delayMix);
    o->setProperty("delayDucking", delayDucking);
    o->setProperty("delay2Mode", delay2Mode);
    o->setProperty("delay2Subdiv", delay2Subdiv);
    o->setProperty("delay2SubdivB", delay2SubdivB);
    o->setProperty("delay2Sync", delay2Sync);
    o->setProperty("delay2TimeAMs", delay2TimeAMs);
    o->setProperty("delay2TimeBMs", delay2TimeBMs);
    o->setProperty("delay2Feedback", delay2Feedback);
    o->setProperty("delay2Mix", delay2Mix);
    o->setProperty("reverbMode", reverbMode);
    o->setProperty("reverbDecay", reverbDecay);
    o->setProperty("reverbTone", reverbTone);
    o->setProperty("reverbShimmer", reverbShimmer);
    o->setProperty("reverbMix", reverbMix);
    o->setProperty("reverbDucking", reverbDucking);
    o->setProperty("reverb2Mode", reverb2Mode);
    o->setProperty("reverb2Decay", reverb2Decay);
    o->setProperty("reverb2Mix", reverb2Mix);
    o->setProperty("reverb2Shimmer", reverb2Shimmer);
    o->setProperty("reverbPreDelayMs", reverbPreDelayMs);
    o->setProperty("reverbMod", reverbMod);
    o->setProperty("reverbDuckReleaseMs", reverbDuckReleaseMs);
    o->setProperty("reverbTrails", reverbTrails);
    o->setProperty("reverb2PreDelayMs", reverb2PreDelayMs);
    o->setProperty("reverb2Tone", reverb2Tone);
    o->setProperty("reverb2Mod", reverb2Mod);
    o->setProperty("reverb2Ducking", reverb2Ducking);
    o->setProperty("reverb2DuckReleaseMs", reverb2DuckReleaseMs);
    o->setProperty("reverb2Trails", reverb2Trails);
    o->setProperty("codex", encodeCodex(codex));
    o->setProperty("hex", hex.encode());
    o->setProperty("shimmer", encodeShimmer(shimmer));
    o->setProperty("codex2", encodeCodex(codex2));
    o->setProperty("hex2", hex2.encode());
    o->setProperty("shimmer2", encodeShimmer(shimmer2));

    return juce::var(o);
}

bool SceneSnapshot::fromJsonVar(const juce::var& v, SceneSnapshot& out)
{
    auto* o = v.getDynamicObject();
    if (o == nullptr)
        return false;

    auto gF = [&](const char* k, float d) { return o->hasProperty(k) ? static_cast<float>(o->getProperty(k)) : d; };
    auto gI = [&](const char* k, int d)   { return o->hasProperty(k) ? static_cast<int>(o->getProperty(k))   : d; };
    auto gB = [&](const char* k, bool d)  { return o->hasProperty(k) ? static_cast<bool>(o->getProperty(k))  : d; };

    out.name       = o->hasProperty("name") ? o->getProperty("name").toString() : "Scene";
    out.color      = static_cast<CtrlColor>(std::clamp(gI("color", static_cast<int>(CtrlColor::Cyan)), 0, 4));
    out.configured = gB("configured", true);

    out.gateEnabled   = gB("gateEnabled", true);
    out.compEnabled   = gB("compEnabled", false);
    out.fxMode = gI("fxMode", 0);
    out.octaveEnabled = gB("octaveEnabled", false);
    out.octaveDry = gF("octaveDry", 0.85f);
    out.octaveSub = gF("octaveSub", 0.70f);
    out.octaveSub2 = gF("octaveSub2", 0.15f);
    out.octaveTone = gF("octaveTone", 0.45f);
    out.pogEnabled    = gB("pogEnabled", false);
    out.whammyEnabled = gB("whammyEnabled", false);
    out.wahEnabled    = gB("wahEnabled", false);
    out.ts8Enabled    = gB("ts8Enabled", false);
    out.bbEnabled     = gB("bbEnabled", true);
    out.ampEnabled    = gB("ampEnabled", true);
    out.ampBEnabled   = gB("ampBEnabled", false);
    out.cabEnabled    = gB("cabEnabled", true);
    out.cabBEnabled   = gB("cabBEnabled", true);
    out.modEnabled     = gB("modEnabled", false);
    out.mod2Enabled    = gB("mod2Enabled", false);
    out.delayEnabled   = gB("delayEnabled", true);
    out.delay2Enabled  = gB("delay2Enabled", false);
    out.reverbEnabled  = gB("reverbEnabled", true);
    out.reverb2Enabled = gB("reverb2Enabled", false);
    out.reverbFreeze   = gB("reverbFreeze", false);
    out.reverb2Freeze  = gB("reverb2Freeze", false);

    out.compSustain        = gF("compSustain", 0.45f);
    out.compBlend          = gF("compBlend", 0.65f);
    out.pogDry             = gF("pogDry", 1.0f);
    out.pogSub2Oct          = gF("pogSub2Oct", 0.0f);
    out.pogDetune          = gF("pogDetune", 0.0f);
    out.pogSubOct          = gF("pogSubOct", 0.35f);
    out.pogOctUp           = gF("pogOctUp", 0.55f);
    out.pogOct2Up          = gF("pogOct2Up", 0.25f);
    out.pogAttackMs        = gF("pogAttackMs", 0.0f);
    out.pogToneHz          = gF("pogToneHz", 0.0f);
    out.pogSwellAll        = gB("pogSwellAll", false);
    out.whammyMode         = gI("whammyMode", 0);
    out.whammyPosition     = gF("whammyPosition", 0.0f);
    out.whammyMix          = gF("whammyMix", 1.0f);
    out.wahMode            = gI("wahMode", 0);
    out.wahPosition        = gF("wahPosition", 0.50f);
    out.wahMix             = gF("wahMix", 0.85f);
    out.ts8Drive           = gF("ts8Drive", 0.35f);
    out.ts8Tone            = gF("ts8Tone", 0.55f);
    out.ts8Level           = gF("ts8Level", 0.60f);
    out.bbGain             = gF("bbGain", 0.30f);
    out.bbVolume           = gF("bbVolume", 0.58f);
    out.bbBassDb           = gF("bbBassDb", 1.5f);
    out.bbTrebleDb         = gF("bbTrebleDb", 2.0f);
    out.hasOd2Eq = o->hasProperty("od2BbGain");
    out.od2BbGain = std::clamp(gF("od2BbGain",.5f),0.f,1.f);
    out.od2BbVolume = std::clamp(gF("od2BbVolume",.55f),0.f,1.f);
    out.od2BbBassDb = std::clamp(gF("od2BbBassDb",.5f),-15.f,15.f);
    out.od2BbTrebleDb = std::clamp(gF("od2BbTrebleDb",1.5f),-15.f,15.f);
    out.soloBoostDb        = gF("soloBoostDb", 0.0f);

    out.ampMode            = gI("ampMode", static_cast<int>(AmpMode::AC30));
    out.namInputDb         = gF("namInputDb", 0.0f);
    out.namOutputDb        = gF("namOutputDb", 0.0f);
    out.ampGain            = gF("ampGain", 0.42f);
    out.ampBass            = gF("ampBass", 0.52f);
    out.ampMid             = gF("ampMid", 0.55f);
    out.ampTreble          = gF("ampTreble", 0.58f);
    out.ampCutOrPresence   = gF("ampCutOrPresence", 0.35f);
    out.ampBright          = gB("ampBright", true);
    out.ampFusionRock      = gB("ampFusionRock", true);
    out.ampFusionMidBoost  = gB("ampFusionMidBoost", true);
    out.ampMaster          = gF("ampMaster", 0.65f);

    out.ampBMode           = gI("ampBMode", static_cast<int>(AmpMode::Fender));
    out.namBInputDb        = gF("namBInputDb", 0.0f);
    out.namBOutputDb       = gF("namBOutputDb", 0.0f);
    out.ampBGain           = gF("ampBGain", 0.36f);
    out.ampBBass           = gF("ampBBass", 0.52f);
    out.ampBMid            = gF("ampBMid", 0.50f);
    out.ampBTreble         = gF("ampBTreble", 0.60f);
    out.ampBCutOrPresence  = gF("ampBCutOrPresence", 0.40f);
    out.ampBBright         = gB("ampBBright", true);
    out.ampBFusionRock     = gB("ampBFusionRock", true);
    out.ampBFusionMidBoost = gB("ampBFusionMidBoost", true);
    out.ampBMaster         = gF("ampBMaster", 0.65f);

    out.mergeBalance       = gF("mergeBalance", 0.50f);
    out.mergePanA          = gF("mergePanA", -0.75f);
    out.mergePanB          = gF("mergePanB", +0.75f);
    out.mergeLevelADb      = gF("mergeLevelADb", 0.0f);
    out.mergeLevelBDb      = gF("mergeLevelBDb", 0.0f);
    out.mergePhaseInvertB  = gB("mergePhaseInvertB", false);

    out.modSync = gB("modSync", false);
    out.modRateHz = std::clamp(gF("modRateHz", 0.65f), 0.15f, 8.f);
    out.modSubdiv = std::clamp(gI("modSubdiv", static_cast<int>(ModSubdivision::Quarter)), 0, 4);
    out.mod2Sync = gB("mod2Sync", false);
    out.mod2RateHz = std::clamp(gF("mod2RateHz", 0.45f), 0.15f, 8.f);
    out.mod2Subdiv = std::clamp(gI("mod2Subdiv", static_cast<int>(ModSubdivision::Quarter)), 0, 4);
    out.mod2Mode = std::clamp(gI("mod2Mode", static_cast<int>(ModMode::Phaser)), 0, 4);
    out.mod2Depth = gF("mod2Depth", 0.68f);
    out.mod2Mix = gF("mod2Mix", 0.55f);
    out.modMode            = gI("modMode", 0);
    out.modDepth           = gF("modDepth", 0.55f);
    out.modMix             = gF("modMix", 0.50f);
    out.delayMode          = gI("delayMode", static_cast<int>(DelayMode::DualStereo));
    out.delaySubdiv        = gI("delaySubdiv", static_cast<int>(DelaySubdivision::Eighth));
    out.delaySubdivB       = gI("delaySubdivB", static_cast<int>(DelaySubdivision::TwoThirds));
    out.delaySync = gB("delaySync", out.delaySubdiv != 0);
    out.delayTimeAMs = std::clamp(gF("delayTimeAMs", 375.0f), 20.0f, 2000.0f);
    out.delayTimeBMs = std::clamp(gF("delayTimeBMs", 500.0f), 20.0f, 2000.0f);
    out.delay2Mode = std::clamp(gI("delay2Mode", 1), 0, 7);
    out.delay2Subdiv = gI("delay2Subdiv", static_cast<int>(DelaySubdivision::Quarter));
    out.delay2SubdivB = gI("delay2SubdivB", static_cast<int>(DelaySubdivision::EighthDot));
    out.delay2Sync = gB("delay2Sync", out.delay2Subdiv != 0);
    out.delay2TimeAMs = std::clamp(gF("delay2TimeAMs", 500.0f), 20.0f, 2000.0f);
    out.delay2TimeBMs = std::clamp(gF("delay2TimeBMs", 375.0f), 20.0f, 2000.0f);
    out.delay2Feedback = gF("delay2Feedback", 0.36f);
    out.delay2Mix = gF("delay2Mix", 0.26f);
    out.delayFeedback      = gF("delayFeedback", 0.42f);
    out.ambientLevel=std::clamp(gF("ambientLevel",1.f),0.f,1.f);
    out.delayMix           = gF("delayMix", 0.30f);
    out.delayDucking       = gF("delayDucking", 0.0f);
    out.reverbMode = std::clamp(gI("reverbMode", static_cast<int>(ReverbMode::Hall)), 0, lastReverbMode);
    out.reverb2Mode = std::clamp(gI("reverb2Mode", static_cast<int>(ReverbMode::Cloud)), 0, lastReverbMode);
    out.reverb2Decay = gF("reverb2Decay", 0.75f);
    out.reverb2Mix = gF("reverb2Mix", 0.38f);
    out.reverb2Shimmer = gF("reverb2Shimmer", 0.30f);
    out.reverbPreDelayMs = std::clamp(gF("reverbPreDelayMs", 28.0f), 0.0f, 250.0f);
    out.reverbMod = std::clamp(gF("reverbMod", 0.35f), 0.0f, 1.0f);
    out.reverbDuckReleaseMs = std::clamp(gF("reverbDuckReleaseMs", 180.0f), 50.0f, 400.0f);
    out.reverbTrails = gB("reverbTrails", true);
    out.reverb2PreDelayMs = std::clamp(gF("reverb2PreDelayMs", 35.0f), 0.0f, 250.0f);
    out.reverb2Tone = std::clamp(gF("reverb2Tone", 0.58f), 0.0f, 1.0f);
    out.reverb2Mod = std::clamp(gF("reverb2Mod", 0.40f), 0.0f, 1.0f);
    out.reverb2Ducking = std::clamp(gF("reverb2Ducking", 0.0f), 0.0f, 1.0f);
    out.reverb2DuckReleaseMs = std::clamp(gF("reverb2DuckReleaseMs", 180.0f), 50.0f, 400.0f);
    out.reverb2Trails = gB("reverb2Trails", true);
    out.codex = decodeCodex(o->getProperty("codex"));
    out.hex = HexSettings::decode(o->getProperty("hex"));
    out.shimmer = decodeShimmer(o->getProperty("shimmer"));
    out.codex2 = decodeCodex(o->getProperty("codex2"));
    out.hex2 = HexSettings::decode(o->getProperty("hex2"));
    out.shimmer2 = decodeShimmer(o->getProperty("shimmer2"));
    out.reverbDecay        = gF("reverbDecay", 0.58f);
    out.reverbTone         = gF("reverbTone", 0.55f);
    out.reverbShimmer      = gF("reverbShimmer", 0.35f);
    out.reverbMix          = gF("reverbMix", 0.34f);
    out.reverbDucking      = gF("reverbDucking", 0.0f);
    return true;
}

// =============================================================================
// PresetData Helpers — Default 8 Musical Scenes & Blank Patch
// =============================================================================
void PresetData::ensureDefaultScenesPopulated()
{
    bool anyConfigured = false;
    for (const auto& sc : scenes)
        if (sc.configured) { anyConfigured = true; break; }
    if (anyConfigured)
        return;

    auto makeBase = [&]() -> SceneSnapshot
    {
        SceneSnapshot sc;
        sc.configured = true;
        sc.gateEnabled = gateEnabled; sc.compEnabled = compEnabled; sc.pogEnabled = pogEnabled;
        sc.whammyEnabled = whammyEnabled; sc.wahEnabled = wahEnabled;
        sc.ts8Enabled = ts8Enabled; sc.bbEnabled = bbEnabled;
        sc.ampEnabled = ampEnabled; sc.ampBEnabled = ampBEnabled;
        sc.cabEnabled = cabEnabled; sc.cabBEnabled = cabBEnabled;
        sc.modEnabled = modEnabled; sc.delayEnabled = delayEnabled; sc.reverbEnabled = reverbEnabled;
        sc.reverbFreeze = false;
        sc.compSustain = compSustain; sc.compBlend = compBlend;
        sc.pogToneHz = pogToneHz; sc.pogSwellAll = pogSwellAll;
        sc.pogSub2Oct = pogSub2Oct; sc.pogDetune = pogDetune;
        sc.fxMode = fxMode;
        sc.octaveEnabled = octaveEnabled;
        sc.octaveDry = octaveDry;
        sc.octaveSub = octaveSub;
        sc.octaveSub2 = octaveSub2;
        sc.octaveTone = octaveTone;
        sc.pogDry = pogDry; sc.pogSubOct = pogSubOct; sc.pogOctUp = pogOctUp; sc.pogOct2Up = pogOct2Up; sc.pogAttackMs = pogAttackMs;
        sc.whammyMode = whammyMode; sc.whammyPosition = whammyPosition; sc.whammyMix = whammyMix;
        sc.wahMode = wahMode; sc.wahPosition = wahPosition; sc.wahMix = wahMix;
        sc.ts8Drive = ts8Drive; sc.ts8Tone = ts8Tone; sc.ts8Level = ts8Level;
        sc.bbGain = bbGain; sc.bbVolume = bbVolume; sc.bbBassDb = bbBassDb; sc.bbTrebleDb = bbTrebleDb;
        sc.hasOd2Eq = od2Model>=int(OdModel::Klon);
        sc.od2BbGain=od2BbGain; sc.od2BbVolume=od2BbVolume;
        sc.od2BbBassDb=od2BbBassDb; sc.od2BbTrebleDb=od2BbTrebleDb;
        sc.soloBoostDb = soloBoostDb;
        sc.ampMode = ampMode; sc.namInputDb = namInputDb; sc.namOutputDb = namOutputDb;
        sc.ampGain = ampGain; sc.ampBass = ampBass; sc.ampMid = ampMid; sc.ampTreble = ampTreble;
        sc.ampCutOrPresence = ampCutOrPresence; sc.ampBright = ampBright;
        sc.ampFusionRock = ampFusionRock; sc.ampFusionMidBoost = ampFusionMidBoost; sc.ampMaster = ampMaster;
        sc.ampBMode = ampBMode; sc.namBInputDb = namBInputDb; sc.namBOutputDb = namBOutputDb;
        sc.ampBGain = ampBGain; sc.ampBBass = ampBBass; sc.ampBMid = ampBMid; sc.ampBTreble = ampBTreble;
        sc.ampBCutOrPresence = ampBCutOrPresence; sc.ampBBright = ampBBright;
        sc.ampBFusionRock = ampBFusionRock; sc.ampBFusionMidBoost = ampBFusionMidBoost; sc.ampBMaster = ampBMaster;
        sc.mergeBalance = mergeBalance; sc.mergePanA = mergePanA; sc.mergePanB = mergePanB;
        sc.mergeLevelADb = mergeLevelADb; sc.mergeLevelBDb = mergeLevelBDb; sc.mergePhaseInvertB = mergePhaseInvertB;
        sc.modSync = modSync;
        sc.modRateHz = modRateHz;
        sc.modSubdiv = modSubdiv;
        sc.mod2Sync = mod2Sync;
        sc.mod2RateHz = mod2RateHz;
        sc.mod2Subdiv = mod2Subdiv;
        sc.mod2Enabled = mod2Enabled;
        sc.mod2Mode = mod2Mode; sc.mod2Depth = mod2Depth; sc.mod2Mix = mod2Mix;
        sc.modMode = modMode; sc.modDepth = modDepth; sc.modMix = modMix;
        sc.delayMode = delayMode; sc.delaySubdiv = delaySubdiv; sc.delayFeedback = delayFeedback;
        sc.delaySubdivB = delaySubdivB;
        sc.delaySync = delaySync;
        sc.delayTimeAMs = delayTimeAMs;
        sc.delayTimeBMs = delayTimeBMs;
        sc.delay2Mode = delay2Mode;
        sc.delay2Enabled = delay2Enabled;
        sc.delay2Feedback = delay2Feedback;
        sc.delay2Mix = delay2Mix;
        sc.delay2Subdiv = delay2Subdiv;
        sc.delay2SubdivB = delay2SubdivB;
        sc.delay2Sync = delay2Sync;
        sc.delay2TimeAMs = delay2TimeAMs;
        sc.delay2TimeBMs = delay2TimeBMs;
        sc.ambientLevel=ambientLevel;
        sc.delayMix = delayMix; sc.delayDucking = delayDucking;
        sc.codex = codex; sc.codex2 = codex2;
        sc.hex = hex; sc.hex2 = hex2;
        sc.shimmer = shimmer; sc.shimmer2 = shimmer2;
        sc.reverbPreDelayMs = reverbPreDelayMs;
        sc.reverbMod = reverbMod;
        sc.reverbDuckReleaseMs = reverbDuckReleaseMs;
        sc.reverbTrails = reverbTrails;
        sc.reverb2PreDelayMs = reverb2PreDelayMs;
        sc.reverb2Tone = reverb2Tone;
        sc.reverb2Mod = reverb2Mod;
        sc.reverb2Ducking = reverb2Ducking;
        sc.reverb2DuckReleaseMs = reverb2DuckReleaseMs;
        sc.reverb2Trails = reverb2Trails;
        sc.reverb2Enabled = reverb2Enabled; sc.reverb2Mode = reverb2Mode;
        sc.reverb2Decay = reverb2Decay; sc.reverb2Mix = reverb2Mix; sc.reverb2Shimmer = reverb2Shimmer;
        sc.reverbMode = reverbMode; sc.reverbDecay = reverbDecay; sc.reverbTone = reverbTone;
        sc.reverbShimmer = reverbShimmer; sc.reverbMix = reverbMix; sc.reverbDucking = reverbDucking;
        return sc;
    };

    const SceneSnapshot base = makeBase();

    // S1: Main Patch Baseline (Clean / Edge)
    scenes[0] = base;
    scenes[0].name = "Main"; scenes[0].color = CtrlColor::Cyan;

    // S2: Clean Verse (drives off, clean headroom)
    scenes[1] = base;
    scenes[1].name = "Clean"; scenes[1].color = CtrlColor::Emerald;
    scenes[1].ts8Enabled = false; scenes[1].bbEnabled = false; scenes[1].soloBoostDb = 0.0f;
    scenes[1].compEnabled = false; scenes[1].ampGain = std::max(0.22f, base.ampGain * 0.72f);

    // S3: Drive Rhythm (BB Preamp + punchy delay)
    scenes[2] = base;
    scenes[2].name = "Drive"; scenes[2].color = CtrlColor::Gold;
    scenes[2].bbEnabled = true; scenes[2].ts8Enabled = false; scenes[2].soloBoostDb = 0.5f;

    // S4: Worship Solo (TS8 + BB + +2.5 dB Solo Boost + Warm Tape + Plate)
    scenes[3] = base;
    scenes[3].name = "Solo"; scenes[3].color = CtrlColor::Crimson;
    scenes[3].ts8Enabled = true; scenes[3].bbEnabled = true; scenes[3].soloBoostDb = 2.5f;
    scenes[3].delayEnabled = true; scenes[3].delayMode = static_cast<int>(DelayMode::WarmTape);
    scenes[3].delayMix = 0.24f;
    scenes[3].reverbEnabled = true; scenes[3].reverbMode = static_cast<int>(ReverbMode::Plate);
    scenes[3].reverbDecay = 0.44f; scenes[3].reverbMix = 0.28f;

    // S5: Cloud Swell (POG Wet Swell + Cloud Wash)
    scenes[4] = base;
    scenes[4].name = "Swell"; scenes[4].color = CtrlColor::Violet;
    scenes[4].pogEnabled = true; scenes[4].pogAttackMs = 380.0f;
    scenes[4].delayEnabled = true; scenes[4].delayMode = static_cast<int>(DelayMode::DualWorship);
    scenes[4].delayMix = 0.40f;
    scenes[4].reverbEnabled = true; scenes[4].reverbMode = static_cast<int>(ReverbMode::Cloud);
    scenes[4].reverbDecay = 0.82f; scenes[4].reverbMix = 0.48f;

    // S6: Shimmer Pad
    scenes[5] = base;
    scenes[5].name = "Shimmer"; scenes[5].color = CtrlColor::Violet;
    scenes[5].reverbEnabled = true; scenes[5].reverbMode = static_cast<int>(ReverbMode::Shimmer);
    scenes[5].reverbShimmer = 0.48f; scenes[5].reverbDecay = 0.78f; scenes[5].reverbMix = 0.46f;

    // S7: Funk Groove (MicroPitch + Tight Room, Comp OFF by default)
    scenes[6] = base;
    scenes[6].name = "Funk"; scenes[6].color = CtrlColor::Emerald;
    scenes[6].ts8Enabled = false; scenes[6].bbEnabled = false;
    scenes[6].compEnabled = false; scenes[6].compSustain = 0.58f;
    scenes[6].modEnabled = true; scenes[6].modMode = static_cast<int>(ModMode::MicroPitch); scenes[6].modMix = 0.36f;
    scenes[6].delayEnabled = false;
    scenes[6].reverbMode = static_cast<int>(ReverbMode::TightRoom); scenes[6].reverbMix = 0.22f;

    // S8: Outro Ambient Wash
    scenes[7] = base;
    scenes[7].name = "Outro"; scenes[7].color = CtrlColor::Cyan;
    scenes[7].ts8Enabled = false; scenes[7].bbEnabled = false;
    scenes[7].modEnabled = true; scenes[7].modMode = static_cast<int>(ModMode::StereoChorus); scenes[7].modMix = 0.45f;
    scenes[7].delayEnabled = true; scenes[7].delayFeedback = 0.58f; scenes[7].delayMix = 0.42f;
    scenes[7].reverbEnabled = true; scenes[7].reverbMode = static_cast<int>(ReverbMode::Cloud);
    scenes[7].reverbDecay = 0.86f; scenes[7].reverbMix = 0.52f;
}

PresetData PresetData::makeBlankPatch(const juce::String& patchName)
{
    PresetData p;
    p.name          = patchName.isNotEmpty() ? patchName : "New Patch";
    p.isFactory     = false;
    p.chainTopology = ChainTopology::makeDefaultSeries(false);
    applyDefaultCabAndMaster(p);
    p.ts8Enabled    = false;
    p.bbEnabled     = false;
    p.ampEnabled    = true;
    p.ampMode       = static_cast<int>(AmpMode::AC30);
    p.ampGain       = 0.32f;
    p.delayEnabled  = false;
    p.reverbEnabled = true;
    p.reverbMode    = static_cast<int>(ReverbMode::Hall);
    p.reverbMix     = 0.25f;
    p.ensureDefaultScenesPopulated();
    return p;
}

// =============================================================================
// PresetManager — 3-Tier Library (Banks -> Patches -> 8 Gapless Scenes)
// =============================================================================
PresetManager::PresetManager(const juce::File& legacyPresetsDirectory, const juce::File& libraryDirectory)
    : legacyPresetsDir(legacyPresetsDirectory),
      libraryDir(libraryDirectory != juce::File()
                     ? libraryDirectory
                     : legacyPresetsDirectory.getParentDirectory().getChildFile("Library"))
{
    legacyPresetsDir.createDirectory();
    libraryDir.createDirectory();
    migrateLegacyPresetsIfNeeded();
    ensureFactoryPresetsInstalled();
    scanLibrary();
}

juce::String PresetManager::sanitizeFileName(const juce::String& name)
{
    auto clean = name.trim();
    clean = clean.replaceCharacters("\\/:*?\"<>|", "---------");
    if (clean.isEmpty())
        clean = "Custom Patch";
    return clean;
}

void PresetManager::migrateLegacyPresetsIfNeeded()
{
    const auto bank01Dir = libraryDir.getChildFile("01 - Worship");
    const auto marker    = libraryDir.getChildFile(".migrated_v10");
    if (marker.existsAsFile())
        return;

    bank01Dir.createDirectory();
    // Non-destructively copy any Phase 6-9 user/factory presets into Library/01 - Worship/
    juce::Array<juce::File> legacyFiles;
    legacyPresetsDir.findChildFiles(legacyFiles, juce::File::findFiles, false, "*.json");
    for (const auto& f : legacyFiles)
    {
        const auto dst = bank01Dir.getChildFile(f.getFileName());
        if (!dst.existsAsFile())
            f.copyFileTo(dst);
    }

    // Create default Bank folders cleanly
    libraryDir.getChildFile("02 - Gospel Groove").createDirectory();
    libraryDir.getChildFile("03 - Live Setlist").createDirectory();
    libraryDir.getChildFile("04 - User").createDirectory();
    marker.replaceWithText("migrated");
}

std::vector<PresetData> PresetManager::buildFactoryPresets()
{
    std::vector<PresetData> list;

    // 1. AC30 Edge of Breakup
    {
        PresetData p;
        p.name = "01 - AC30 Edge of Breakup";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeDefaultSeries(true);
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -54.0f;
        p.pogEnabled = false; p.whammyEnabled = false;
        p.driveOrderBbFirst = true;
        p.od1Model = static_cast<int>(OdModel::Bb);
        p.od2Model = static_cast<int>(OdModel::Ts8);
        p.ts8Enabled = false; p.ts8Drive = 0.00f; p.ts8Tone = 0.50f; p.ts8Level = 1.00f;
        p.bbEnabled  = true;  p.bbGain   = 0.50f; p.bbVolume = 0.55f; p.bbBassDb = 0.5f; p.bbTrebleDb = 1.5f;
        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::AC30);
        p.ampGain = 0.42f; p.ampBass = 0.50f; p.ampTreble = 0.62f; p.ampCutOrPresence = 0.34f; p.ampMaster = 0.68f;
        applyDefaultCabAndMaster(p); p.cabLowCutHz = 85.0f; p.cabHighCutHz = 8200.0f;
        p.delayEnabled = true; p.delayMode = static_cast<int>(DelayMode::DualStereo);
        p.delaySubdiv = static_cast<int>(DelaySubdivision::Eighth); p.delaySubdivB = static_cast<int>(DelaySubdivision::TwoThirds);
        p.bpm = 74.0f; p.delayFeedback = 0.42f; p.delayMix = 0.30f; p.delaySpread = 0.85f;
        p.delayLowCutHz = 150.0f; p.delayHighCutHz = 4500.0f; p.delayTrails = true;
        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::Hall);
        p.reverbPreDelayMs = 28.0f; p.reverbDecay = 0.55f; p.reverbTone = 0.58f;
        p.reverbDrip = 0.48f; p.reverbShimmer = 0.20f; p.reverbMix = 0.32f; p.reverbTrails = true;

        p.ctrlMacros = AssignManager::makeDefaultCtrlMacros();
        p.ctrlMacros[0] = { "SOLO",    CtrlColor::Gold,   false };
        p.ctrlMacros[1] = { "AMBIENT", CtrlColor::Cyan,   false };
        p.assigns = {
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::Ts8Enabled,   0.0f,  1.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::SoloBoostDb,  0.0f,  2.5f / 6.0f, AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::DelayMode,    3.0f,  1.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::DelayMix,     0.30f, 0.22f,       AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::ReverbMode,   0.0f,  1.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::ReverbDecay,  0.55f, 0.38f,       AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl2, 21, 0, RigParamId::ReverbMode,   0.0f,  2.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl2, 21, 0, RigParamId::ReverbDecay,  0.55f, 0.82f,       AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl2, 21, 0, RigParamId::ReverbMix,    0.32f, 0.46f,       AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl2, 21, 0, RigParamId::PogEnabled,   0.0f,  1.0f,        AssignTriggerMode::Toggle }
        };
        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Edge";
        list.push_back(p);
    }

    // 2. Ambient Cloud Swells
    {
        PresetData p;
        p.name = "02 - Ambient Cloud Swells";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeDefaultSeries(false);
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -58.0f; p.gateReleaseMs = 240.0f;
        p.pogEnabled = true;
        p.pogDry = 1.00f; p.pogSubOct = 0.35f; p.pogOctUp = 0.55f; p.pogOct2Up = 0.25f;
        p.pogToneHz = 3500.0f; p.pogAttackMs = 420.0f; p.pogSwellAll = false;
        p.whammyEnabled = false;
        p.ts8Enabled = false; p.bbEnabled = false;
        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::AC30);
        p.ampGain = 0.28f; p.ampBass = 0.52f; p.ampTreble = 0.60f; p.ampCutOrPresence = 0.42f; p.ampMaster = 0.68f;
        applyDefaultCabAndMaster(p); p.cabLowCutHz = 90.0f; p.cabHighCutHz = 7600.0f;
        p.delayEnabled = true; p.delayMode = static_cast<int>(DelayMode::DualStereo);
        p.delaySubdiv = static_cast<int>(DelaySubdivision::Eighth); p.delaySubdivB = static_cast<int>(DelaySubdivision::TwoThirds);
        p.bpm = 72.0f; p.delayFeedback = 0.54f; p.delayMix = 0.40f; p.delaySpread = 0.90f;
        p.delayLowCutHz = 170.0f; p.delayHighCutHz = 3800.0f; p.delayTrails = true;
        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::Cloud);
        p.reverbPreDelayMs = 42.0f; p.reverbDecay = 0.80f; p.reverbTone = 0.54f;
        p.reverbDrip = 0.48f; p.reverbShimmer = 0.25f; p.reverbMix = 0.48f; p.reverbTrails = true;

        p.ctrlMacros = AssignManager::makeDefaultCtrlMacros();
        p.ctrlMacros[0] = { "LEAD CUT", CtrlColor::Crimson, false };
        p.assigns = {
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::PogAttackMs, 420.0f / 800.0f, 0.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::BbEnabled,   0.0f,            1.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::SoloBoostDb, 0.0f,            2.5f / 6.0f, AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::ReverbMix,   0.48f,           0.30f,       AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::DelayMode,   3.0f,            0.0f,        AssignTriggerMode::Toggle }
        };
        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Swell";
        list.push_back(p);
    }

    // 3. Shimmer Pad Lead
    {
        PresetData p;
        p.name = "03 - Shimmer Pad Lead";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeDefaultSeries(false);
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -48.0f; p.gateHoldMs = 70.0f;
        p.pogEnabled = false; p.whammyEnabled = false;
        p.driveOrderBbFirst = false;
        p.ts8Enabled = true; p.ts8Drive = 0.45f; p.ts8Tone = 0.58f; p.ts8Level = 0.62f;
        p.bbEnabled  = true; p.bbGain   = 0.42f; p.bbVolume = 0.56f; p.bbBassDb = 1.5f; p.bbTrebleDb = 2.5f;
        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::AC30);
        p.ampGain = 0.48f; p.ampBass = 0.48f; p.ampTreble = 0.60f; p.ampCutOrPresence = 0.38f; p.ampMaster = 0.70f;
        applyDefaultCabAndMaster(p); p.cabLowCutHz = 95.0f; p.cabHighCutHz = 7400.0f;
        p.delayEnabled = true; p.delayMode = static_cast<int>(DelayMode::TapeEcho);
        p.delaySubdiv = static_cast<int>(DelaySubdivision::EighthDot);
        p.bpm = 76.0f; p.delayFeedback = 0.46f; p.delayMix = 0.35f; p.delaySpread = 0.80f;
        p.delayLowCutHz = 160.0f; p.delayHighCutHz = 4000.0f; p.delayTrails = true;
        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::Shimmer);
        p.reverbPreDelayMs = 36.0f; p.reverbDecay = 0.72f; p.reverbTone = 0.60f;
        p.reverbDrip = 0.48f; p.reverbShimmer = 0.45f; p.reverbMix = 0.42f; p.reverbTrails = true;

        p.ctrlMacros = AssignManager::makeDefaultCtrlMacros();
        p.ctrlMacros[0] = { "SOLO+", CtrlColor::Gold, false };
        p.assigns = {
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::SoloBoostDb,   0.0f,  3.0f / 6.0f, AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::Ts8Drive,      0.45f, 0.72f,       AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::ReverbShimmer, 0.45f, 0.20f,       AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::ReverbMix,     0.42f, 0.28f,       AssignTriggerMode::Toggle }
        };
        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Shimmer";
        list.push_back(p);
    }

    // 4. Fender Clean & POG Organ
    {
        PresetData p;
        p.name = "04 - Fender Clean & POG Organ";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeDefaultSeries(false);
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -56.0f;
        p.pogEnabled = true;
        p.pogDry = 0.90f; p.pogSubOct = 0.58f; p.pogOctUp = 0.65f; p.pogOct2Up = 0.38f;
        p.pogToneHz = 5200.0f; p.pogAttackMs = 0.0f; p.pogSwellAll = false;
        p.whammyEnabled = false;
        p.ts8Enabled = false; p.bbEnabled = false;
        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::Fender);
        p.ampGain = 0.28f; p.ampBass = 0.56f; p.ampMid = 0.48f; p.ampTreble = 0.64f;
        p.ampCutOrPresence = 0.50f; p.ampBright = true; p.ampMaster = 0.72f;
        applyDefaultCabAndMaster(p); p.cabLowCutHz = 75.0f; p.cabHighCutHz = 9200.0f;
        p.delayEnabled = false; p.delayMode = static_cast<int>(DelayMode::TapeEcho);
        p.delaySubdiv = static_cast<int>(DelaySubdivision::EighthDot);
        p.bpm = 110.0f; p.delayFeedback = 0.32f; p.delayMix = 0.28f; p.delaySpread = 0.80f;
        p.delayLowCutHz = 130.0f; p.delayHighCutHz = 5000.0f; p.delayTrails = true;
        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::Plate);
        p.reverbPreDelayMs = 18.0f; p.reverbDecay = 0.54f; p.reverbTone = 0.64f;
        p.reverbDrip = 0.48f; p.reverbShimmer = 0.0f; p.reverbMix = 0.30f; p.reverbTrails = true;

        p.ctrlMacros = AssignManager::makeDefaultCtrlMacros();
        p.ctrlMacros[0] = { "DRIVE", CtrlColor::Emerald, false };
        p.assigns = {
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::PogEnabled,   1.0f,  0.0f,  AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::BbEnabled,    0.0f,  1.0f,  AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::DelayEnabled, 0.0f,  1.0f,  AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::DelayMode,    0.0f,  1.0f,  AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::DelayMix,     0.20f, 0.28f, AssignTriggerMode::Toggle }
        };
        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Organ";
        list.push_back(p);
    }

    // 5. Marshall Worship Arena
    {
        PresetData p;
        p.name = "05 - Marshall Worship Arena";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeDefaultSeries(true);
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -46.0f; p.gateHoldMs = 60.0f;
        p.pogEnabled = false; p.whammyEnabled = false;
        p.driveOrderBbFirst = true;
        p.ts8Enabled = false;
        p.bbEnabled = true; p.bbGain = 0.38f; p.bbVolume = 0.62f; p.bbBassDb = 0.5f; p.bbTrebleDb = 2.0f;
        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::Marshall);
        p.ampGain = 0.62f; p.ampBass = 0.54f; p.ampMid = 0.64f; p.ampTreble = 0.58f;
        p.ampCutOrPresence = 0.56f; p.ampBright = false; p.ampMaster = 0.72f;
        applyDefaultCabAndMaster(p); p.cabLowCutHz = 95.0f; p.cabHighCutHz = 7600.0f;
        p.delayEnabled = true; p.delayMode = static_cast<int>(DelayMode::PingPong);
        p.delaySubdiv = static_cast<int>(DelaySubdivision::EighthDot);
        p.bpm = 128.0f; p.delayFeedback = 0.45f; p.delayMix = 0.32f; p.delaySpread = 0.90f;
        p.delayLowCutHz = 160.0f; p.delayHighCutHz = 4600.0f; p.delayTrails = true;
        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::Hall);
        p.reverbPreDelayMs = 34.0f; p.reverbDecay = 0.68f; p.reverbTone = 0.56f;
        p.reverbDrip = 0.48f; p.reverbShimmer = 0.20f; p.reverbMix = 0.35f; p.reverbTrails = true;

        p.ctrlMacros = AssignManager::makeDefaultCtrlMacros();
        p.ctrlMacros[0] = { "SOLO", CtrlColor::Crimson, false };
        p.assigns = {
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::Ts8Enabled,    0.0f,          1.0f,          AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::SoloBoostDb,   0.0f,          3.0f / 6.0f,   AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::DelayMode,     2.0f,          1.0f,          AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::DelayFeedback, 0.45f / 0.95f, 0.35f / 0.95f, AssignTriggerMode::Toggle }
        };
        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Arena";
        list.push_back(p);
    }

    // 6. Gospel Funk Groove
    {
        PresetData p;
        p.name = "06 - Gospel Funk Groove";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeDefaultSeries(false);
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -56.0f; p.gateHoldMs = 45.0f; p.gateReleaseMs = 120.0f;
        p.compEnabled = false; p.compSustain = 0.62f; p.compAttackMs = 22.0f; p.compToneDb = 2.0f; p.compBlend = 0.70f; p.compLevelDb = 1.5f;
        p.pogEnabled = false; p.whammyEnabled = false;
        p.wahEnabled = false; p.wahMode = static_cast<int>(WahMode::AutoWah); p.wahVoice = static_cast<int>(WahVoice::FunkEnvelope);
        p.wahDirectionDown = false; p.wahPosition = 0.45f; p.wahSensitivity = 0.62f; p.wahResonance = 0.62f; p.wahRange = 0.72f; p.wahMix = 0.85f; p.wahAutoEngage = false;
        p.driveOrderBbFirst = false;
        p.ts8Enabled = false;
        p.bbEnabled = false; p.bbGain = 0.36f; p.bbVolume = 0.62f; p.bbBassDb = 0.5f; p.bbTrebleDb = 2.0f;
        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::Fender);
        p.ampGain = 0.26f; p.ampBass = 0.54f; p.ampMid = 0.52f; p.ampTreble = 0.64f;
        p.ampCutOrPresence = 0.55f; p.ampBright = true; p.ampMaster = 0.74f;
        applyDefaultCabAndMaster(p); p.cabLowCutHz = 85.0f; p.cabHighCutHz = 9500.0f;
        p.modEnabled = true; p.modMode = static_cast<int>(ModMode::MicroPitch); p.modSync = false;
        p.modRateHz = 0.65f; p.modDepth = 0.30f; p.modTone = 0.68f; p.modMix = 0.38f;
        p.delayEnabled = false; p.delayMode = static_cast<int>(DelayMode::Digital);
        p.delaySubdiv = static_cast<int>(DelaySubdivision::Eighth);
        p.bpm = 104.0f; p.delayFeedback = 0.30f; p.delayMix = 0.22f; p.delaySpread = 0.85f;
        p.delayLowCutHz = 180.0f; p.delayHighCutHz = 5600.0f; p.delayDucking = 0.45f; p.delayDuckReleaseMs = 120.0f; p.delayTrails = true;
        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::TightRoom);
        p.reverbPreDelayMs = 12.0f; p.reverbDecay = 0.42f; p.reverbTone = 0.64f;
        p.reverbDrip = 0.48f; p.reverbShimmer = 0.0f; p.reverbMix = 0.22f; p.reverbDucking = 0.25f; p.reverbDuckReleaseMs = 120.0f; p.reverbTrails = true;

        p.ctrlMacros = AssignManager::makeDefaultCtrlMacros();
        p.ctrlMacros[0] = { "LEAD", CtrlColor::Gold,    false };
        p.ctrlMacros[1] = { "WAH",  CtrlColor::Emerald, false };
        p.assigns = {
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::BbEnabled,    0.0f, 1.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::SoloBoostDb,  0.0f, 2.5f / 6.0f, AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::DelayEnabled, 0.0f, 1.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::ReverbMode,   4.0f, 1.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::ReverbMix,    0.22f, 0.30f,      AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl2, 21, 0, RigParamId::WahEnabled,   0.0f, 1.0f,        AssignTriggerMode::Toggle }
        };
        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Groove";
        list.push_back(p);
    }

    // 7. Fusion Liquid Lead
    {
        PresetData p;
        p.name = "07 - Fusion Liquid Lead";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeDefaultSeries(false);
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -48.0f; p.gateHoldMs = 65.0f; p.gateReleaseMs = 150.0f;
        p.compEnabled = false; p.compSustain = 0.38f; p.compAttackMs = 18.0f; p.compToneDb = 1.0f; p.compBlend = 0.50f; p.compLevelDb = 1.0f;
        p.pogEnabled = false; p.whammyEnabled = false;
        p.wahEnabled = false; p.wahMode = static_cast<int>(WahMode::ManualWah); p.wahVoice = static_cast<int>(WahVoice::VoxVocal);
        p.wahDirectionDown = false; p.wahPosition = 0.0f; p.wahSensitivity = 0.55f; p.wahResonance = 0.58f; p.wahRange = 0.70f; p.wahMix = 1.00f; p.wahAutoEngage = true;
        p.driveOrderBbFirst = false;
        p.ts8Enabled = false; p.ts8Drive = 0.38f; p.ts8Tone = 0.56f; p.ts8Level = 0.64f;
        p.bbEnabled  = true;  p.bbGain   = 0.28f; p.bbVolume = 0.60f; p.bbBassDb = 0.5f; p.bbTrebleDb = 1.5f;
        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::Fusion);
        p.ampGain = 0.66f; p.ampBass = 0.50f; p.ampMid = 0.64f; p.ampTreble = 0.58f;
        p.ampCutOrPresence = 0.54f; p.ampBright = false; p.ampFusionRock = true; p.ampFusionMidBoost = true; p.ampMaster = 0.72f;
        applyDefaultCabAndMaster(p); p.cabLowCutHz = 95.0f; p.cabHighCutHz = 7400.0f;
        p.modEnabled = true; p.modMode = static_cast<int>(ModMode::MicroPitch); p.modSync = false;
        p.modRateHz = 0.85f; p.modDepth = 0.34f; p.modTone = 0.62f; p.modMix = 0.34f;
        p.delayEnabled = true; p.delayMode = static_cast<int>(DelayMode::DualStereo);
        p.delaySubdiv = static_cast<int>(DelaySubdivision::Eighth); p.delaySubdivB = static_cast<int>(DelaySubdivision::TwoThirds);
        p.bpm = 96.0f; p.delayFeedback = 0.44f; p.delayMix = 0.34f; p.delaySpread = 0.85f;
        p.delayLowCutHz = 160.0f; p.delayHighCutHz = 4400.0f; p.delayDucking = 0.55f; p.delayDuckReleaseMs = 140.0f; p.delayTrails = true;
        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::Plate);
        p.reverbPreDelayMs = 24.0f; p.reverbDecay = 0.56f; p.reverbTone = 0.60f;
        p.reverbDrip = 0.48f; p.reverbShimmer = 0.0f; p.reverbMix = 0.32f; p.reverbDucking = 0.45f; p.reverbDuckReleaseMs = 160.0f; p.reverbTrails = true;

        p.ctrlMacros = AssignManager::makeDefaultCtrlMacros();
        p.ctrlMacros[0] = { "SUSTAIN+", CtrlColor::Crimson, false };
        p.ctrlMacros[1] = { "CLEAN",    CtrlColor::Cyan,    false };
        p.assigns = {
            { true, AssignSourceType::Ctrl1,    20, 0, RigParamId::Ts8Enabled,        0.0f,  1.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1,    20, 0, RigParamId::SoloBoostDb,       0.0f,  2.5f / 6.0f, AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1,    20, 0, RigParamId::AmpFusionMidBoost, 1.0f,  1.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1,    20, 0, RigParamId::DelayMix,          0.34f, 0.26f,       AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl2,    21, 0, RigParamId::AmpFusionRock,     1.0f,  0.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl2,    21, 0, RigParamId::AmpFusionMidBoost, 1.0f,  0.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl2,    21, 0, RigParamId::AmpGain,           0.66f, 0.28f,       AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl2,    21, 0, RigParamId::BbEnabled,         1.0f,  0.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl2,    21, 0, RigParamId::ReverbMode,        1.0f,  4.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::ExpPedal, 11, 0, RigParamId::WahPosition,       0.0f,  1.0f,        AssignTriggerMode::Continuous }
        };
        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Liquid";
        list.push_back(p);
    }

    // -------------------------------------------------------------------------
    // 8. PHASE 10 NEW FACTORY DUAL-AMP PATCH: Stereo Dual Amp Worship
    //    Path A = Vox AC30 (Left -80%) || Path B = Fender Blackface Bright (Right +80%)
    // -------------------------------------------------------------------------
    {
        PresetData p;
        p.name = "08 - Stereo Dual Amp Worship";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeDualAmpStereo();
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -54.0f;
        p.compEnabled = false; p.compSustain = 0.42f; p.compAttackMs = 18.0f; p.compToneDb = 1.0f; p.compBlend = 0.60f;
        p.pogEnabled = false; p.pogDry = 1.0f; p.pogSubOct = 0.30f; p.pogOctUp = 0.55f; p.pogOct2Up = 0.22f; p.pogAttackMs = 340.0f;
        p.whammyEnabled = false;
        p.driveOrderBbFirst = false;
        p.ts8Enabled = false; p.ts8Drive = 0.42f; p.ts8Tone = 0.58f; p.ts8Level = 0.62f;
        p.bbEnabled  = false; p.bbGain   = 0.30f; p.bbVolume = 0.58f; p.bbBassDb = 1.0f; p.bbTrebleDb = 2.0f;

        // Path A: AC30 Chime (Panned Left)
        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::AC30);
        p.ampGain = 0.38f; p.ampBass = 0.50f; p.ampTreble = 0.62f; p.ampCutOrPresence = 0.35f; p.ampMaster = 0.68f;

        // Path B: Fender Blackface Sparkling Clean (Panned Right)
        p.ampBEnabled = true; p.ampBMode = static_cast<int>(AmpMode::Fender);
        p.ampBGain = 0.30f; p.ampBBass = 0.56f; p.ampBMid = 0.48f; p.ampBTreble = 0.64f;
        p.ampBCutOrPresence = 0.50f; p.ampBBright = true; p.ampBMaster = 0.70f;

        // Stereo Merge: Wide 80% L/R Dual Amp Soundstage!
        p.mergeBalance = 0.50f; p.mergePanA = -0.80f; p.mergePanB = +0.80f;
        p.mergeLevelADb = 0.0f; p.mergeLevelBDb = 0.0f; p.mergePhaseInvertB = false;

        applyDefaultCabAndMaster(p); p.cabBEnabled = true;
        p.cabLowCutHz = 82.0f; p.cabHighCutHz = 8400.0f;

        p.modEnabled = false; p.modMode = static_cast<int>(ModMode::StereoChorus); p.modDepth = 0.45f; p.modMix = 0.38f;
        p.delayEnabled = true; p.delayMode = static_cast<int>(DelayMode::DualStereo);
        p.delaySubdiv = static_cast<int>(DelaySubdivision::Eighth); p.delaySubdivB = static_cast<int>(DelaySubdivision::TwoThirds);
        p.bpm = 74.0f; p.delayFeedback = 0.44f; p.delayMix = 0.32f; p.delaySpread = 0.85f;
        p.delayLowCutHz = 150.0f; p.delayHighCutHz = 4400.0f; p.delayDucking = 0.20f; p.delayTrails = true;

        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::Hall);
        p.reverbPreDelayMs = 30.0f; p.reverbDecay = 0.60f; p.reverbTone = 0.58f;
        p.reverbDrip = 0.48f; p.reverbShimmer = 0.25f; p.reverbMix = 0.34f; p.reverbTrails = true;

        p.ctrlMacros = AssignManager::makeDefaultCtrlMacros();
        p.ctrlMacros[0] = { "SOLO",  CtrlColor::Gold,   false };
        p.ctrlMacros[1] = { "SWELL", CtrlColor::Violet, false };
        p.assigns = {
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::Ts8Enabled,  0.0f,  1.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::BbEnabled,   0.0f,  1.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::SoloBoostDb, 0.0f,  2.5f / 6.0f, AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl2, 21, 0, RigParamId::PogEnabled,  0.0f,  1.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl2, 21, 0, RigParamId::ReverbMode,  0.0f,  2.0f,        AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl2, 21, 0, RigParamId::ReverbMix,   0.34f, 0.48f,       AssignTriggerMode::Toggle }
        };

        // Populate 8 bespoke Dual-Amp Stereo Scenes!
        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Stereo Clean"; p.scenes[0].color = CtrlColor::Cyan;
        p.scenes[1] = p.scenes[0];
        p.scenes[1].name = "Edge Stack"; p.scenes[1].color = CtrlColor::Gold;
        p.scenes[1].bbEnabled = true; p.scenes[1].ampGain = 0.48f; p.scenes[1].ampBGain = 0.40f;
        p.scenes[2] = p.scenes[1];
        p.scenes[2].name = "Liquid Solo"; p.scenes[2].color = CtrlColor::Crimson;
        p.scenes[2].ts8Enabled = true; p.scenes[2].soloBoostDb = 2.8f;
        p.scenes[2].delayMode = static_cast<int>(DelayMode::WarmTape); p.scenes[2].delayMix = 0.25f;
        p.scenes[2].reverbMode = static_cast<int>(ReverbMode::Plate); p.scenes[2].reverbDecay = 0.46f;
        p.scenes[3] = p.scenes[0];
        p.scenes[3].name = "Cloud Swell"; p.scenes[3].color = CtrlColor::Violet;
        p.scenes[3].pogEnabled = true; p.scenes[3].pogAttackMs = 420.0f;
        p.scenes[3].reverbMode = static_cast<int>(ReverbMode::Cloud); p.scenes[3].reverbDecay = 0.84f; p.scenes[3].reverbMix = 0.50f;
        p.scenes[4] = p.scenes[3];
        p.scenes[4].name = "Shimmer Pad"; p.scenes[4].color = CtrlColor::Violet;
        p.scenes[4].reverbMode = static_cast<int>(ReverbMode::Shimmer); p.scenes[4].reverbShimmer = 0.48f;
        p.scenes[5] = p.scenes[0];
        p.scenes[5].name = "AC30 Focus"; p.scenes[5].color = CtrlColor::Gold;
        p.scenes[5].mergeBalance = 0.15f; p.scenes[5].mergePanA = 0.0f;
        p.scenes[6] = p.scenes[0];
        p.scenes[6].name = "Fender Focus"; p.scenes[6].color = CtrlColor::Emerald;
        p.scenes[6].mergeBalance = 0.85f; p.scenes[6].mergePanB = 0.0f;
        p.scenes[7].name = "Outro Wash";

        list.push_back(p);
    }

    // -------------------------------------------------------------------------
    // 9. Multi-Split Visual Studio (Reference Pedalboard Layout!)
    //    GATE -> TS9 -> [CHORUS || PHASER] -> AC30 AMP -> CAB IR -> [DELAY 1 || REVERB] -> DELAY 2
    // -------------------------------------------------------------------------
    {
        PresetData p;
        p.name = "09 - Multi-Split Visual Studio";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeReferenceMultiSplit();
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -54.0f;
        p.ts8Enabled = true; p.ts8Drive = 0.36f; p.ts8Tone = 0.58f; p.ts8Level = 0.60f;
        p.bbEnabled  = false;
        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::AC30);
        p.ampGain = 0.44f; p.ampBass = 0.52f; p.ampTreble = 0.62f; p.ampCutOrPresence = 0.34f; p.ampMaster = 0.68f;
        applyDefaultCabAndMaster(p); p.cabLowCutHz = 82.0f; p.cabHighCutHz = 8400.0f;

        // Parallel Pre-Amp Mod: Chorus (Top) || Phaser (Bottom)
        p.modEnabled  = true; p.modMode  = static_cast<int>(ModMode::StereoChorus); p.modRateHz  = 0.65f; p.modDepth  = 0.55f; p.modMix  = 0.55f;
        p.mod2Enabled = true; p.mod2Mode = static_cast<int>(ModMode::Phaser);       p.mod2RateHz = 0.40f; p.mod2Depth = 0.65f; p.mod2Mix = 0.50f;

        // Parallel Ambience: Delay 1 (Dotted 1/8) || Reverb (Cloud) -> Cascaded Delay 2 (1/4 Digital)
        p.bpm = 74.0f;
        p.delayEnabled  = true; p.delayMode  = static_cast<int>(DelayMode::WarmTape); p.delaySubdiv  = static_cast<int>(DelaySubdivision::Dotted8th);
        p.delayFeedback = 0.44f; p.delayMix  = 0.36f; p.delayTrails = true;
        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::Cloud);
        p.reverbDecay   = 0.72f; p.reverbMix = 0.40f; p.reverbTrails = true;
        p.delay2Enabled = true; p.delay2Mode = static_cast<int>(DelayMode::Digital); p.delay2Subdiv = static_cast<int>(DelaySubdivision::Quarter);
        p.delay2Feedback= 0.34f; p.delay2Mix = 0.24f; p.delay2Trails = true;

        p.ctrlMacros = AssignManager::makeDefaultCtrlMacros();
        p.ctrlMacros[0] = { "SOLO", CtrlColor::Gold, false };
        p.assigns = {
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::SoloBoostDb, 0.0f, 2.5f / 6.0f, AssignTriggerMode::Toggle },
            { true, AssignSourceType::Ctrl1, 20, 0, RigParamId::Ts8Drive,    0.36f, 0.72f,      AssignTriggerMode::Toggle }
        };
        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Studio";
        p.scenes[0].mod2Enabled   = true;
        p.scenes[0].delay2Enabled = true;
        list.push_back(p);
    }

    // -------------------------------------------------------------------------
    // 10. Bethel Dual AC30 Codex (Wide Stereo Anthem Rig — Codex 16-line Reverb)
    //     [AC30 || Fender] + OD1(BB) -> OD2(TS8 0/50/100) + Delay(1/8 + 2/3) + Codex
    // -------------------------------------------------------------------------
    {
        PresetData p;
        p.name = "10 - Bethel Dual AC30 Codex";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeDualAmpStereo();
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -54.0f;

        p.compEnabled = true; p.compType = 1; // OPTICAL smooth sustain
        p.compSustain = 0.42f; p.compAttackMs = 22.0f; p.compReleaseMs = 180.0f; p.compAutoRelease = true;
        p.compToneDb = 1.0f; p.compBlend = 0.55f; p.compLevelDb = 0.5f;

        p.bbEnabled = true;  p.bbGain = 0.48f; p.bbVolume = 0.55f; p.bbBassDb = 0.5f; p.bbTrebleDb = 1.5f;
        p.ts8Enabled = false; p.ts8Drive = 0.00f; p.ts8Tone = 0.50f; p.ts8Level = 1.00f;

        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::AC30);
        p.ampGain = 0.46f; p.ampBass = 0.50f; p.ampTreble = 0.62f; p.ampCutOrPresence = 0.36f; p.ampMaster = 0.70f;
        p.ampBEnabled = true; p.ampBMode = static_cast<int>(AmpMode::Fender);
        p.ampBGain = 0.32f; p.ampBBass = 0.54f; p.ampBMid = 0.48f; p.ampBTreble = 0.64f; p.ampBBright = true; p.ampBMaster = 0.72f;
        applyDefaultCabAndMaster(p); p.cabLowCutHz = 80.0f; p.cabHighCutHz = 8500.0f;

        p.bpm = 74.0f;
        p.delayEnabled = true; p.delayMode = static_cast<int>(DelayMode::DualStereo);
        p.delaySubdiv = static_cast<int>(DelaySubdivision::Eighth);
        p.delaySubdivB = static_cast<int>(DelaySubdivision::TwoThirds);
        p.delayFeedback = 0.46f; p.delayMix = 0.34f; p.delayMod = 0.30f; p.delaySpread = 0.88f;
        p.delayLowCutHz = 160.0f; p.delayHighCutHz = 5200.0f; p.delayTrails = true;

        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::Codex);
        p.reverbPreDelayMs = 32.0f; p.reverbDecay = 0.78f; p.reverbTone = 0.60f; p.reverbMod = 0.38f;
        p.reverbMix = 0.46f; p.reverbTrails = true;
        p.codex = { 0.72f, 1.12f, 155.0f, 0.14f, 0.08f, 0.40f };

        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Verse";
        p.scenes[0].bbEnabled = false; p.scenes[0].ts8Enabled = false;
        p.scenes[0].reverbMode = static_cast<int>(ReverbMode::Codex); p.scenes[0].reverbMix = 0.42f;
        p.scenes[1].name = "Pre-Chor";
        p.scenes[1].bbEnabled = true; p.scenes[1].ts8Enabled = false;
        p.scenes[1].reverbMode = static_cast<int>(ReverbMode::Codex); p.scenes[1].reverbMix = 0.46f;
        p.scenes[2].name = "Chorus";
        p.scenes[2].bbEnabled = true; p.scenes[2].ts8Enabled = true;
        p.scenes[2].reverbMode = static_cast<int>(ReverbMode::Codex); p.scenes[2].reverbMix = 0.48f;
        p.scenes[3].name = "Swell";
        p.scenes[3].pogEnabled = true; p.scenes[3].pogAttackMs = 360.0f;
        p.scenes[3].reverbMode = static_cast<int>(ReverbMode::Codex); p.scenes[3].reverbDecay = 0.88f; p.scenes[3].reverbMix = 0.56f;
        p.scenes[4].name = "Anthem";
        p.scenes[4].bbEnabled = true; p.scenes[4].ts8Enabled = true; p.scenes[4].soloBoostDb = 2.0f;
        p.scenes[4].reverbMode = static_cast<int>(ReverbMode::Codex); p.scenes[4].reverbMix = 0.52f;
        p.scenes[5].name = "AC30";
        p.scenes[5].mergeBalance = 0.15f; p.scenes[5].mergePanA = 0.0f;
        p.scenes[6].name = "Fender";
        p.scenes[6].mergeBalance = 0.85f; p.scenes[6].mergePanB = 0.0f;
        p.scenes[7].name = "Outro";
        p.scenes[7].reverbMode = static_cast<int>(ReverbMode::Codex); p.scenes[7].reverbDecay = 0.92f; p.scenes[7].reverbMix = 0.60f;
        list.push_back(p);
    }

    // -------------------------------------------------------------------------
    // 11. Bethel Supernova Swells (PolyOctave POG + Modulated Supernova Cloud)
    //     Optical Comp -> PolyOctave POG -> BB -> TS8 -> AC30 -> Chorus -> Delay -> Supernova
    // -------------------------------------------------------------------------
    {
        PresetData p;
        p.name = "11 - Bethel Supernova Swells";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeDefaultSeries(true);
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -56.0f;

        p.compEnabled = true; p.compType = 1; // OPTICAL
        p.compSustain = 0.50f; p.compAttackMs = 28.0f; p.compReleaseMs = 220.0f; p.compAutoRelease = true;
        p.compToneDb = 1.5f; p.compBlend = 0.60f; p.compLevelDb = 0.5f;

        p.pogEnabled = true; p.pogDry = 0.85f; p.pogSubOct = 0.32f; p.pogOctUp = 0.52f; p.pogOct2Up = 0.28f;
        p.pogToneHz = 5200.0f; p.pogAttackMs = 340.0f; p.pogSwellAll = false;

        p.bbEnabled = false; p.bbGain = 0.45f; p.bbVolume = 0.55f; p.bbBassDb = 0.5f; p.bbTrebleDb = 1.5f;
        p.ts8Enabled = false; p.ts8Drive = 0.00f; p.ts8Tone = 0.50f; p.ts8Level = 1.00f;

        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::AC30);
        p.ampGain = 0.38f; p.ampBass = 0.52f; p.ampTreble = 0.60f; p.ampCutOrPresence = 0.38f; p.ampMaster = 0.72f;
        applyDefaultCabAndMaster(p); p.cabLowCutHz = 82.0f; p.cabHighCutHz = 8200.0f;

        p.modEnabled = true; p.modMode = static_cast<int>(ModMode::StereoChorus);
        p.modRateHz = 0.55f; p.modDepth = 0.42f; p.modMix = 0.38f;

        p.bpm = 68.0f;
        p.delayEnabled = true; p.delayMode = static_cast<int>(DelayMode::DualStereo);
        p.delaySubdiv = static_cast<int>(DelaySubdivision::Eighth);
        p.delaySubdivB = static_cast<int>(DelaySubdivision::TwoThirds);
        p.delayFeedback = 0.54f; p.delayMix = 0.38f; p.delayMod = 0.34f; p.delaySpread = 0.92f;
        p.delayLowCutHz = 160.0f; p.delayHighCutHz = 4800.0f; p.delayTrails = true;

        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::Supernova);
        p.reverbPreDelayMs = 24.0f; p.reverbDecay = 0.84f; p.reverbTone = 0.60f; p.reverbMod = 0.48f;
        p.reverbShimmer = 0.62f; p.reverbMix = 0.50f; p.reverbTrails = true; // 50% knob = 80% effective mix w/ 100% dry!

        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Pad Swell";
        p.scenes[0].pogEnabled = true; p.scenes[0].reverbMode = static_cast<int>(ReverbMode::Supernova); p.scenes[0].reverbMix = 0.50f;
        p.scenes[1].name = "Clean Air";
        p.scenes[1].pogEnabled = false; p.scenes[1].reverbMode = static_cast<int>(ReverbMode::Supernova); p.scenes[1].reverbMix = 0.42f;
        p.scenes[2].name = "Drive Wash";
        p.scenes[2].bbEnabled = true; p.scenes[2].pogEnabled = true; p.scenes[2].reverbMix = 0.50f;
        p.scenes[3].name = "Cinema";
        p.scenes[3].pogEnabled = true; p.scenes[3].reverbMode = static_cast<int>(ReverbMode::Supernova); p.scenes[3].reverbMix = 0.82f;
        list.push_back(p);
    }

    // -------------------------------------------------------------------------
    // 12. Bethel Anthemic Codex Lead (Singing Stadium Lead + Ducking Delay)
    //     1176 FET Comp -> BB -> TS8 (0/50/100) -> Fusion ODS (Rock+PAB) -> Delay(Duck) -> Codex
    // -------------------------------------------------------------------------
    {
        PresetData p;
        p.name = "12 - Bethel Anthemic Codex Lead";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeDefaultSeries(true);
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -52.0f;

        p.compEnabled = true; p.compType = 2; // 1176 FET energetic sustain
        p.compSustain = 0.46f; p.compAttackMs = 12.0f; p.compReleaseMs = 130.0f; p.compAutoRelease = false;
        p.compToneDb = 0.5f; p.compBlend = 0.50f; p.compLevelDb = 0.0f;

        p.bbEnabled = true;  p.bbGain = 0.58f; p.bbVolume = 0.58f; p.bbBassDb = 0.5f; p.bbTrebleDb = 1.5f;
        p.ts8Enabled = true; p.ts8Drive = 0.00f; p.ts8Tone = 0.50f; p.ts8Level = 1.00f;

        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::Fusion);
        p.ampGain = 0.52f; p.ampBass = 0.50f; p.ampMid = 0.62f; p.ampTreble = 0.60f; p.ampCutOrPresence = 0.54f;
        p.ampFusionRock = true; p.ampFusionMidBoost = true; p.ampMaster = 0.70f;
        applyDefaultCabAndMaster(p); p.cabLowCutHz = 85.0f; p.cabHighCutHz = 8600.0f;

        p.bpm = 72.0f;
        p.delayEnabled = true; p.delayMode = static_cast<int>(DelayMode::DualStereo);
        p.delaySubdiv = static_cast<int>(DelaySubdivision::Eighth);
        p.delaySubdivB = static_cast<int>(DelaySubdivision::TwoThirds);
        p.delayFeedback = 0.44f; p.delayMix = 0.34f; p.delayMod = 0.28f; p.delaySpread = 0.86f;
        p.delayDucking = 0.28f; p.delayDuckReleaseMs = 160.0f; p.delayTrails = true;

        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::Codex);
        p.reverbPreDelayMs = 36.0f; p.reverbDecay = 0.74f; p.reverbTone = 0.58f; p.reverbMod = 0.32f;
        p.reverbMix = 0.42f; p.reverbTrails = true;
        p.codex = { 0.68f, 1.10f, 160.0f, 0.10f, 0.07f, 0.32f };

        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Lead";
        p.scenes[0].bbEnabled = true; p.scenes[0].ts8Enabled = true; p.scenes[0].soloBoostDb = 1.5f;
        p.scenes[1].name = "Rhythm";
        p.scenes[1].bbEnabled = true; p.scenes[1].ts8Enabled = false; p.scenes[1].soloBoostDb = 0.0f;
        p.scenes[2].name = "Big Solo";
        p.scenes[2].bbEnabled = true; p.scenes[2].ts8Enabled = true; p.scenes[2].soloBoostDb = 3.5f;
        p.scenes[2].reverbMode = static_cast<int>(ReverbMode::Codex); p.scenes[2].reverbMix = 0.48f;
        list.push_back(p);
    }

    // -------------------------------------------------------------------------
    // 13. Hillsong Fat Tremolo Base (Victory VKX Voiced — Full & Chewy Rhythm)
    //     Optical Comp -> BB(Bass+) -> TS8(0/50/100) -> Fusion ODS (VKX voice)
    //     -> Harmonic Trem (BPM Sync 1/8) -> Delay(1/8 + 2/3) -> Codex(warm/sub)
    // -------------------------------------------------------------------------
    {
        PresetData p;
        p.name = "13 - Hillsong Fat Tremolo Base";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeDefaultSeries(true);
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -54.0f;

        p.compEnabled = true; p.compType = 1; // OPTICAL for thick, glued chord base
        p.compSustain = 0.48f; p.compAttackMs = 24.0f; p.compReleaseMs = 190.0f; p.compAutoRelease = true;
        p.compToneDb = -0.5f; p.compBlend = 0.60f; p.compLevelDb = 0.5f;

        p.bbEnabled = true;  p.bbGain = 0.54f; p.bbVolume = 0.58f; p.bbBassDb = 1.5f; p.bbTrebleDb = 0.5f;
        p.ts8Enabled = false; p.ts8Drive = 0.00f; p.ts8Tone = 0.50f; p.ts8Level = 1.00f;

        // Fusion ODS voiced for Victory VKX-style fat mids, chewy lows & warm top
        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::Fusion);
        p.ampGain = 0.48f; p.ampBass = 0.58f; p.ampMid = 0.64f; p.ampTreble = 0.54f; p.ampCutOrPresence = 0.46f;
        p.ampFusionRock = true; p.ampFusionMidBoost = true; p.ampMaster = 0.72f;
        applyDefaultCabAndMaster(p); p.cabLowCutHz = 72.0f; p.cabHighCutHz = 7900.0f;

        // Lush Linkwitz-Riley Harmonic Tremolo synced to tempo
        p.modEnabled = true; p.modMode = static_cast<int>(ModMode::HarmonicTrem);
        p.modSync = true; p.modSubdiv = static_cast<int>(ModSubdivision::Eighth);
        p.modRateHz = 2.6f; p.modDepth = 0.62f; p.modTone = 0.55f; p.modMix = 0.72f;

        p.bpm = 76.0f;
        p.delayEnabled = true; p.delayMode = static_cast<int>(DelayMode::DualStereo);
        p.delaySubdiv = static_cast<int>(DelaySubdivision::Eighth);
        p.delaySubdivB = static_cast<int>(DelaySubdivision::TwoThirds);
        p.delayFeedback = 0.42f; p.delayMix = 0.30f; p.delayMod = 0.28f; p.delaySpread = 0.86f;
        p.delayLowCutHz = 120.0f; p.delayHighCutHz = 4600.0f; p.delayTrails = true;

        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::Codex);
        p.reverbPreDelayMs = 26.0f; p.reverbDecay = 0.68f; p.reverbTone = 0.52f; p.reverbMod = 0.35f;
        p.reverbMix = 0.38f; p.reverbTrails = true;
        p.codex = { 0.66f, 1.10f, 130.0f, 0.08f, 0.12f, 0.34f };

        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Trem Base";
        p.scenes[0].modEnabled = true; p.scenes[0].bbEnabled = true; p.scenes[0].ts8Enabled = false;
        p.scenes[1].name = "Fat Dry";
        p.scenes[1].modEnabled = false; p.scenes[1].bbEnabled = true; p.scenes[1].ts8Enabled = false;
        p.scenes[2].name = "Big Push";
        p.scenes[2].modEnabled = true; p.scenes[2].bbEnabled = true; p.scenes[2].ts8Enabled = true; p.scenes[2].soloBoostDb = 1.5f;
        p.scenes[3].name = "Chorus";
        p.scenes[3].modEnabled = false; p.scenes[3].bbEnabled = true; p.scenes[3].ts8Enabled = true; p.scenes[3].soloBoostDb = 2.0f;
        p.scenes[3].reverbMode = static_cast<int>(ReverbMode::Codex); p.scenes[3].reverbMix = 0.44f;
        list.push_back(p);
    }

    // -------------------------------------------------------------------------
    // 14. Hillsong Dual Tremolo Swell (Stereo Fusion VKX || AC30 + Optical Trem)
    //     Optical Comp -> PolyOctave POG -> BB -> TS8 -> [Fusion || AC30]
    //     -> Optical Trem (BPM Sync) -> Dual Delay (1/8 + 2/3) -> Codex Reverb
    // -------------------------------------------------------------------------
    {
        PresetData p;
        p.name = "14 - Hillsong Dual Tremolo Swell";
        p.isFactory = true;
        p.chainTopology = ChainTopology::makeDualAmpStereo();
        p.hpf80Enabled = true; p.gateEnabled = true; p.gateThresholdDb = -54.0f;

        p.compEnabled = true; p.compType = 1; // OPTICAL
        p.compSustain = 0.46f; p.compAttackMs = 26.0f; p.compReleaseMs = 210.0f; p.compAutoRelease = true;
        p.compToneDb = 0.0f; p.compBlend = 0.58f; p.compLevelDb = 0.5f;

        p.pogEnabled = false; p.pogDry = 0.90f; p.pogSubOct = 0.34f; p.pogOctUp = 0.36f; p.pogOct2Up = 0.14f;
        p.pogToneHz = 4400.0f; p.pogAttackMs = 280.0f; p.pogSwellAll = false;

        p.bbEnabled = true;  p.bbGain = 0.50f; p.bbVolume = 0.56f; p.bbBassDb = 1.2f; p.bbTrebleDb = 1.0f;
        p.ts8Enabled = false; p.ts8Drive = 0.00f; p.ts8Tone = 0.50f; p.ts8Level = 1.00f;

        // Dual Amp: Fusion (Victory VKX body) || AC30 (sparkle & width)
        p.ampEnabled = true; p.ampMode = static_cast<int>(AmpMode::Fusion);
        p.ampGain = 0.46f; p.ampBass = 0.56f; p.ampMid = 0.62f; p.ampTreble = 0.56f; p.ampCutOrPresence = 0.48f;
        p.ampFusionRock = true; p.ampFusionMidBoost = true; p.ampMaster = 0.72f;
        p.ampBEnabled = true; p.ampBMode = static_cast<int>(AmpMode::AC30);
        p.ampBGain = 0.42f; p.ampBBass = 0.54f; p.ampBTreble = 0.60f; p.ampBCutOrPresence = 0.38f; p.ampBMaster = 0.70f;
        applyDefaultCabAndMaster(p); p.cabLowCutHz = 74.0f; p.cabHighCutHz = 8200.0f;

        // Deep Optical Tremolo synced to tempo
        p.modEnabled = true; p.modMode = static_cast<int>(ModMode::OpticalTrem);
        p.modSync = true; p.modSubdiv = static_cast<int>(ModSubdivision::Eighth);
        p.modRateHz = 3.2f; p.modDepth = 0.68f; p.modTone = 0.60f; p.modMix = 0.78f;

        p.bpm = 128.0f;
        p.delayEnabled = true; p.delayMode = static_cast<int>(DelayMode::DualStereo);
        p.delaySubdiv = static_cast<int>(DelaySubdivision::Eighth);
        p.delaySubdivB = static_cast<int>(DelaySubdivision::TwoThirds);
        p.delayFeedback = 0.48f; p.delayMix = 0.34f; p.delayMod = 0.32f; p.delaySpread = 0.90f;
        p.delayLowCutHz = 130.0f; p.delayHighCutHz = 5000.0f; p.delayTrails = true;

        p.reverbEnabled = true; p.reverbMode = static_cast<int>(ReverbMode::Codex);
        p.reverbPreDelayMs = 30.0f; p.reverbDecay = 0.78f; p.reverbTone = 0.56f; p.reverbMod = 0.38f;
        p.reverbMix = 0.44f; p.reverbTrails = true;
        p.codex = { 0.72f, 1.15f, 140.0f, 0.12f, 0.10f, 0.36f };

        p.ensureDefaultScenesPopulated();
        p.scenes[0].name = "Trem Swell";
        p.scenes[0].modEnabled = true; p.scenes[0].pogEnabled = false;
        p.scenes[1].name = "POG Trem";
        p.scenes[1].modEnabled = true; p.scenes[1].pogEnabled = true;
        p.scenes[2].name = "Anthem";
        p.scenes[2].modEnabled = false; p.scenes[2].bbEnabled = true; p.scenes[2].ts8Enabled = true;
        p.scenes[2].reverbMode = static_cast<int>(ReverbMode::Codex); p.scenes[2].reverbMix = 0.48f;
        p.scenes[3].name = "VKX Focus";
        p.scenes[3].mergeBalance = 0.18f; p.scenes[3].mergePanA = 0.0f;
        list.push_back(p);
    }

    return list;
}

void PresetManager::ensureFactoryPresetsInstalled()
{
    const auto bank01Dir = libraryDir.getChildFile("01 - Worship");
    bank01Dir.createDirectory();

    const auto factoryList = buildFactoryPresets();
    for (const auto& fp : factoryList)
    {
        const auto targetFile = bank01Dir.getChildFile(sanitizeFileName(fp.name) + ".json");
        bool shouldWrite = !targetFile.existsAsFile();
        if (!shouldWrite)
        {
            const auto parsed = juce::JSON::parse(targetFile);
            if (auto* obj = parsed.getDynamicObject())
            {
                const bool isFac = static_cast<bool>(obj->getProperty("isFactory"));
                const int  ver   = static_cast<int>(obj->getProperty("schemaVersion"));
                // Upgrade untouched factory presets cleanly to schema v8 (Multi-Split Visual Studio + Mod2/Delay2/Reverb2)
                if (isFac && ver < 8)
                    shouldWrite = true;
            }
        }
        if (shouldWrite)
            targetFile.replaceWithText(juce::JSON::toString(toJsonVar(fp), false));
    }

    // Seed Bank 02 - Gospel Groove if currently empty
    const auto bank02Dir = libraryDir.getChildFile("02 - Gospel Groove");
    bank02Dir.createDirectory();
    if (bank02Dir.getNumberOfChildFiles(juce::File::findFiles, "*.json") == 0 && factoryList.size() >= 7)
    {
        for (size_t idx : { size_t(5), size_t(6) })
        {
            const auto& fp = factoryList[idx];
            bank02Dir.getChildFile(sanitizeFileName(fp.name) + ".json")
                .replaceWithText(juce::JSON::toString(toJsonVar(fp), false));
        }
    }

    libraryDir.getChildFile("03 - Live Setlist").createDirectory();
    libraryDir.getChildFile("04 - User").createDirectory();
}

void PresetManager::restoreFactoryPresets()
{
    const auto bank01Dir = libraryDir.getChildFile("01 - Worship");
    bank01Dir.createDirectory();
    for (const auto& fp : buildFactoryPresets())
    {
        const auto targetFile = bank01Dir.getChildFile(sanitizeFileName(fp.name) + ".json");
        targetFile.replaceWithText(juce::JSON::toString(toJsonVar(fp), false));
    }
    scanLibrary();
}

void PresetManager::scanLibrary()
{
    const juce::String prevBankName = (activeBankIndex >= 0 && activeBankIndex < static_cast<int>(banks.size()))
        ? banks[static_cast<size_t>(activeBankIndex)].name
        : juce::String();

    banks.clear();
    juce::Array<juce::File> bankDirs;
    libraryDir.findChildFiles(bankDirs, juce::File::findDirectories, false);
    bankDirs.sort();

    for (const auto& dir : bankDirs)
    {
        if (dir.getFileName().startsWithChar('.'))
            continue;

        BankData bank;
        bank.name   = dir.getFileName();
        bank.folder = dir;

        juce::Array<juce::File> files;
        dir.findChildFiles(files, juce::File::findFiles, false, "*.json");
        files.sort();

        for (const auto& f : files)
        {
            const auto parsed = juce::JSON::parse(f);
            PresetData p;
            if (fromJsonVar(parsed, p))
            {
                p.file = f;
                if (p.name.isEmpty())
                    p.name = f.getFileNameWithoutExtension();
                p.ensureDefaultScenesPopulated();
                bank.patches.push_back(std::move(p));
            }
        }
        banks.push_back(std::move(bank));
    }

    if (banks.empty())
    {
        ensureFactoryPresetsInstalled();
        BankData b;
        b.name    = "01 - Worship";
        b.folder  = libraryDir.getChildFile(b.name);
        b.patches = buildFactoryPresets();
        banks.push_back(std::move(b));
    }

    activeBankIndex = 0;
    if (prevBankName.isNotEmpty())
    {
        for (size_t i = 0; i < banks.size(); ++i)
            if (banks[i].name == prevBankName) { activeBankIndex = static_cast<int>(i); break; }
    }
}

bool PresetManager::selectBank(int bankIdx)
{
    if (bankIdx < 0 || bankIdx >= static_cast<int>(banks.size()))
        return false;
    activeBankIndex = bankIdx;
    return true;
}

int PresetManager::createBank(const juce::String& bankName)
{
    const auto clean = sanitizeFileName(bankName);
    const auto dir   = libraryDir.getChildFile(clean);
    dir.createDirectory();
    scanLibrary();
    for (size_t i = 0; i < banks.size(); ++i)
        if (banks[i].folder == dir) return static_cast<int>(i);
    return activeBankIndex;
}

bool PresetManager::renameBank(int bankIdx, const juce::String& newName)
{
    if (bankIdx < 0 || bankIdx >= static_cast<int>(banks.size()))
        return false;
    const auto clean = sanitizeFileName(newName);
    const auto dst   = libraryDir.getChildFile(clean);
    if (dst.exists())
        return false;
    const bool ok = banks[static_cast<size_t>(bankIdx)].folder.moveFileTo(dst);
    scanLibrary();
    if (ok)
    {
        for (size_t i = 0; i < banks.size(); ++i)
            if (banks[i].folder == dst) { activeBankIndex = static_cast<int>(i); break; }
    }
    return ok;
}

int PresetManager::duplicateBank(int bankIdx, const juce::String& newName)
{
    if (bankIdx < 0 || bankIdx >= static_cast<int>(banks.size()))
        return -1;
    const auto clean = sanitizeFileName(newName);
    const auto dst   = libraryDir.getChildFile(clean);
    dst.createDirectory();
    const auto& src = banks[static_cast<size_t>(bankIdx)];
    for (const auto& p : src.patches)
    {
        if (p.file.existsAsFile())
            p.file.copyFileTo(dst.getChildFile(p.file.getFileName()));
    }
    scanLibrary();
    for (size_t i = 0; i < banks.size(); ++i)
        if (banks[i].folder == dst) return static_cast<int>(i);
    return -1;
}

bool PresetManager::isFactoryBank(int bankIdx) const
{
    if (bankIdx < 0 || bankIdx >= getNumBanks()) return false;
    const auto& name = banks[static_cast<size_t>(bankIdx)].folder.getFileName();
    return name.equalsIgnoreCase("01 - Worship") || name.equalsIgnoreCase("02 - Gospel Groove");
}

int PresetManager::restoreMissingPresets(FactoryBank bank)
{
    const bool gospel = bank == FactoryBank::Gospel;
    const auto dir = libraryDir.getChildFile(gospel ? "02 - Gospel Groove" : "01 - Worship");
    if (dir.createDirectory().failed()) return -1;
    int added = 0;
    const auto factory = buildFactoryPresets();
    for (size_t i = 0; i < factory.size(); ++i)
    {
        if (gospel && i != 5 && i != 6) continue;
        const auto& patch = factory[i];
        const auto file = dir.getChildFile(sanitizeFileName(patch.name) + ".json");
        if (file.existsAsFile()) continue;
        if (!file.replaceWithText(juce::JSON::toString(toJsonVar(patch), false)))
        {
            added = -1;
            break;
        }
        ++added;
    }
    scanLibrary();
    return added;
}

bool PresetManager::deleteBank(int bankIdx)
{
    if (bankIdx < 0 || bankIdx >= static_cast<int>(banks.size()) || banks.size() <= 1 || isFactoryBank(bankIdx))
        return false;
    const bool ok = banks[static_cast<size_t>(bankIdx)].folder.moveToTrash();
    scanLibrary();
    activeBankIndex = std::clamp(activeBankIndex, 0, static_cast<int>(banks.size()) - 1);
    return ok;
}

bool PresetManager::exportBankToFile(int bankIdx, const juce::File& destJsonFile) const
{
    if (bankIdx < 0 || bankIdx >= static_cast<int>(banks.size()))
        return false;
    const auto& bank = banks[static_cast<size_t>(bankIdx)];
    auto* root = new juce::DynamicObject();
    root->setProperty("schemaVersion", 6);
    root->setProperty("type", "WorshipRigBank");
    root->setProperty("bankName", bank.name);
    juce::Array<juce::var> arr;
    for (const auto& p : bank.patches)
        arr.add(toJsonVar(p));
    root->setProperty("patches", arr);
    return destJsonFile.replaceWithText(juce::JSON::toString(juce::var(root), false));
}

int PresetManager::importBankFromFile(const juce::File& srcJsonFile)
{
    if (!srcJsonFile.existsAsFile())
        return -1;
    const auto imported = AssetLibrary::importAssetToLibrary(srcJsonFile, AssetType::Preset);
    const auto fileToParse = (imported.success && imported.managedFile.existsAsFile())
                                 ? imported.managedFile
                                 : srcJsonFile;
    const auto parsed = juce::JSON::parse(fileToParse);
    auto* obj = parsed.getDynamicObject();
    if (obj == nullptr || !obj->hasProperty("patches"))
        return -1;

    const auto bName = sanitizeFileName(obj->hasProperty("bankName")
                                            ? obj->getProperty("bankName").toString()
                                            : fileToParse.getFileNameWithoutExtension());
    const int newIdx = createBank(bName);
    if (newIdx < 0 || newIdx >= static_cast<int>(banks.size()))
        return -1;

    if (auto* arr = obj->getProperty("patches").getArray())
    {
        for (const auto& item : *arr)
        {
            PresetData p;
            if (fromJsonVar(item, p))
            {
                if (p.namFilePath.isNotEmpty())
                {
                    const auto r = AssetLibrary::resolveAssetPath(p.namFilePath, AssetType::Model, true);
                    if (r.exists) p.namFilePath = r.portablePath;
                }
                if (p.namBFilePath.isNotEmpty())
                {
                    const auto r = AssetLibrary::resolveAssetPath(p.namBFilePath, AssetType::Model, true);
                    if (r.exists) p.namBFilePath = r.portablePath;
                }
                if (p.cabIrPath.isNotEmpty())
                {
                    const auto r = AssetLibrary::resolveAssetPath(p.cabIrPath, AssetType::IR, true);
                    if (r.exists) p.cabIrPath = r.portablePath;
                }
                if (p.cabIrBPath.isNotEmpty())
                {
                    const auto r = AssetLibrary::resolveAssetPath(p.cabIrBPath, AssetType::IR, true);
                    if (r.exists) p.cabIrBPath = r.portablePath;
                }
                p.isFactory = false;
                if (!savePatchObject(newIdx, p))
                    return -1;
            }
        }
    }
    scanLibrary();
    return newIdx;
}

const std::vector<PresetData>& PresetManager::getPresets() const noexcept
{
    if (activeBankIndex >= 0 && activeBankIndex < static_cast<int>(banks.size()))
        return banks[static_cast<size_t>(activeBankIndex)].patches;
    return emptyFallback;
}

int PresetManager::getNumPresets() const noexcept
{
    return static_cast<int>(getPresets().size());
}

const PresetData* PresetManager::getPatch(int bankIdx, int patchIdx) const noexcept
{
    if (bankIdx < 0 || bankIdx >= static_cast<int>(banks.size()))
        return nullptr;
    const auto& list = banks[static_cast<size_t>(bankIdx)].patches;
    if (patchIdx < 0 || patchIdx >= static_cast<int>(list.size()))
        return nullptr;
    return &list[static_cast<size_t>(patchIdx)];
}

PresetData* PresetManager::getPatchMutable(int bankIdx, int patchIdx) noexcept
{
    if (bankIdx < 0 || bankIdx >= static_cast<int>(banks.size()))
        return nullptr;
    auto& list = banks[static_cast<size_t>(bankIdx)].patches;
    if (patchIdx < 0 || patchIdx >= static_cast<int>(list.size()))
        return nullptr;
    return &list[static_cast<size_t>(patchIdx)];
}

bool PresetManager::savePreset(const juce::String& name,
                               const RigState& state,
                               const AssignManager& assignManager,
                               const juce::File& currentNamFile,
                               const juce::File& currentIrFile,
                               const juce::File& currentIrFileB,
                               const ChainTopology* topology,
                               const juce::File& currentNamFileB,
                               const std::array<SceneSnapshot, SceneSnapshot::kNumScenes>* scenesOverride,
                               int activeSceneIdx, const juce::File& overwriteFile)
{
    auto cleanName = name.trim();
    if (cleanName.isEmpty())
        return false;

    auto preset = captureFromState(cleanName, state, assignManager,
                                   currentNamFile, currentIrFile, currentIrFileB,
                                   topology, currentNamFileB);
    preset.activeSceneIndex = std::clamp(activeSceneIdx, 0, SceneSnapshot::kNumScenes - 1);
    if (scenesOverride != nullptr)
        preset.scenes = *scenesOverride;
    else
        preset.ensureDefaultScenesPopulated();

    return savePatchObject(activeBankIndex, preset, overwriteFile);
}

bool PresetManager::savePatchObject(int bankIdx, const PresetData& patch, const juce::File& overwriteFile)
{
    if (bankIdx < 0 || bankIdx >= static_cast<int>(banks.size()))
        return false;
    const auto& dir = banks[static_cast<size_t>(bankIdx)].folder;
    dir.createDirectory();

    const auto targetFile = (overwriteFile != juce::File())
        ? overwriteFile
        : dir.getChildFile(sanitizeFileName(patch.name) + ".json");
    // Only an explicit Save Over may replace a patch in the selected bank.
    if (targetFile.getParentDirectory() != dir || (overwriteFile == juce::File() && targetFile.exists()))
        return false;
    const bool ok = targetFile.replaceWithText(juce::JSON::toString(toJsonVar(patch), false));
    scanLibrary();
    return ok;
}

bool PresetManager::createBlankPatch(int bankIdx, const juce::String& name)
{
    const auto blank = PresetData::makeBlankPatch(name);
    return savePatchObject(bankIdx, blank);
}

bool PresetManager::renamePatch(int bankIdx, int patchIdx, const juce::String& newName)
{
    const auto* p = getPatch(bankIdx, patchIdx);
    if (p == nullptr || newName.trim().isEmpty() || !p->file.existsAsFile())
        return false;

    const auto oldFile = p->file;
    const auto newFile = oldFile.getSiblingFile(sanitizeFileName(newName) + ".json");
    if (newFile != oldFile && newFile.exists())
        return false;

    auto renamed = *p;
    renamed.name = newName.trim();
    renamed.isFactory = false;
    if (!newFile.replaceWithText(juce::JSON::toString(toJsonVar(renamed), false)))
        return false;

    const bool ok = oldFile == newFile || oldFile.deleteFile();
    scanLibrary();
    return ok;
}

bool PresetManager::deletePatch(int bankIdx, int patchIdx)
{
    const auto* p = getPatch(bankIdx, patchIdx);
    if (p == nullptr)
        return false;
    if (!p->file.existsAsFile() || !p->file.deleteFile())
        return false;
    scanLibrary();
    return true;
}

void PresetManager::copyPatchToClipboard(int bankIdx, int patchIdx)
{
    if (const auto* p = getPatch(bankIdx, patchIdx))
    {
        clipboardPatch = *p;
        clipboardValid = true;
    }
}

bool PresetManager::pasteClipboardPatch(int bankIdx, const juce::String& overrideName)
{
    if (!clipboardValid || bankIdx < 0 || bankIdx >= static_cast<int>(banks.size()))
        return false;
    PresetData copy = clipboardPatch;
    copy.isFactory = false;
    copy.name = overrideName.trim().isNotEmpty() ? overrideName.trim() : (copy.name + " (Copy)");
    copy.file = juce::File();
    return savePatchObject(bankIdx, copy);
}

bool PresetManager::exportPatchToFile(int bankIdx, int patchIdx, const juce::File& destJsonFile) const
{
    const auto* p = getPatch(bankIdx, patchIdx);
    if (p == nullptr)
        return false;
    return destJsonFile.replaceWithText(juce::JSON::toString(toJsonVar(*p), false));
}

bool PresetManager::importPatchFromFile(int bankIdx, const juce::File& srcJsonFile)
{
    if (!srcJsonFile.existsAsFile() || bankIdx < 0 || bankIdx >= static_cast<int>(banks.size()))
        return false;
    const auto imported = AssetLibrary::importAssetToLibrary(srcJsonFile, AssetType::Preset);
    const auto fileToParse = (imported.success && imported.managedFile.existsAsFile())
                                 ? imported.managedFile
                                 : srcJsonFile;
    const auto parsed = juce::JSON::parse(fileToParse);
    PresetData p;
    if (!fromJsonVar(parsed, p))
        return false;
    if (p.name.isEmpty())
        p.name = fileToParse.getFileNameWithoutExtension();
    if (p.namFilePath.isNotEmpty())
    {
        const auto r = AssetLibrary::resolveAssetPath(p.namFilePath, AssetType::Model, true);
        if (r.exists) p.namFilePath = r.portablePath;
    }
    if (p.namBFilePath.isNotEmpty())
    {
        const auto r = AssetLibrary::resolveAssetPath(p.namBFilePath, AssetType::Model, true);
        if (r.exists) p.namBFilePath = r.portablePath;
    }
    if (p.cabIrPath.isNotEmpty())
    {
        const auto r = AssetLibrary::resolveAssetPath(p.cabIrPath, AssetType::IR, true);
        if (r.exists) p.cabIrPath = r.portablePath;
    }
    if (p.cabIrBPath.isNotEmpty())
    {
        const auto r = AssetLibrary::resolveAssetPath(p.cabIrBPath, AssetType::IR, true);
        if (r.exists) p.cabIrBPath = r.portablePath;
    }
    p.isFactory = false;
    p.file = juce::File();
    return savePatchObject(bankIdx, p);
}

// =============================================================================
// Full Rig State Capture & Apply (with SignalChainGraph + Amp B + Merge + Scenes)
// =============================================================================
PresetData PresetManager::captureFromState(const juce::String& name,
                                           const RigState& s,
                                           const AssignManager& assignManager,
                                           const juce::File& namFile,
                                           const juce::File& irFile,
                                           const juce::File& irFileB,
                                           const ChainTopology* topology,
                                           const juce::File& namFileB)
{
    PresetData p;
    p.name      = name;
    p.isFactory = false;
    p.chainTopology = (topology != nullptr)
        ? *topology
        : ChainTopology::makeDefaultSeries(s.driveOrderBbFirst.load(std::memory_order_relaxed));

    p.inputGainDb        = s.inputGainDb.load(std::memory_order_relaxed);
    p.hpf80Enabled       = s.hpf80Enabled.load(std::memory_order_relaxed);
    p.gateEnabled        = s.gateEnabled.load(std::memory_order_relaxed);
    p.gateThresholdDb    = s.gateThresholdDb.load(std::memory_order_relaxed);
    p.gateHoldMs         = s.gateHoldMs.load(std::memory_order_relaxed);
    p.gateReleaseMs      = s.gateReleaseMs.load(std::memory_order_relaxed);

    p.compEnabled        = s.compEnabled.load(std::memory_order_relaxed);
    p.compType           = s.compType.load(std::memory_order_relaxed);
    p.compSustain        = s.compSustain.load(std::memory_order_relaxed);
    p.compAttackMs       = s.compAttackMs.load(std::memory_order_relaxed);
    p.compReleaseMs      = s.compReleaseMs.load(std::memory_order_relaxed);
    p.compAutoRelease    = s.compAutoRelease.load(std::memory_order_relaxed);
    p.compToneDb         = s.compToneDb.load(std::memory_order_relaxed);
    p.compBlend          = s.compBlend.load(std::memory_order_relaxed);
    p.compLevelDb        = s.compLevelDb.load(std::memory_order_relaxed);

    p.fxMode = s.fxMode.load(std::memory_order_relaxed);
    p.octaveEnabled = s.octaveEnabled.load(std::memory_order_relaxed);
    p.octaveDry = s.octaveDry.load(std::memory_order_relaxed);
    p.octaveSub = s.octaveSub.load(std::memory_order_relaxed);
    p.octaveSub2 = s.octaveSub2.load(std::memory_order_relaxed);
    p.octaveTone = s.octaveTone.load(std::memory_order_relaxed);
    p.pogEnabled       = s.pogEnabled.load(std::memory_order_relaxed);
    p.pogDry           = s.pogDry.load(std::memory_order_relaxed);
    p.pogSub2Oct        = s.pogSub2Oct.load(std::memory_order_relaxed);
    p.pogDetune        = s.pogDetune.load(std::memory_order_relaxed);
    p.pogSubOct        = s.pogSubOct.load(std::memory_order_relaxed);
    p.pogOctUp         = s.pogOctUp.load(std::memory_order_relaxed);
    p.pogOct2Up        = s.pogOct2Up.load(std::memory_order_relaxed);
    p.pogToneHz        = s.pogToneHz.load(std::memory_order_relaxed);
    p.pogAttackMs      = s.pogAttackMs.load(std::memory_order_relaxed);
    p.pogSwellAll      = s.pogSwellAll.load(std::memory_order_relaxed);

    p.whammyEnabled    = s.whammyEnabled.load(std::memory_order_relaxed);
    p.whammyMode       = s.whammyMode.load(std::memory_order_relaxed);
    p.whammyPosition   = s.whammyPosition.load(std::memory_order_relaxed);
    p.whammyMix        = s.whammyMix.load(std::memory_order_relaxed);

    p.wahEnabled       = s.wahEnabled.load(std::memory_order_relaxed);
    p.wahMode          = s.wahMode.load(std::memory_order_relaxed);
    p.wahVoice         = s.wahVoice.load(std::memory_order_relaxed);
    p.wahDirectionDown = s.wahDirectionDown.load(std::memory_order_relaxed);
    p.wahPosition      = s.wahPosition.load(std::memory_order_relaxed);
    p.wahSensitivity   = s.wahSensitivity.load(std::memory_order_relaxed);
    p.wahResonance     = s.wahResonance.load(std::memory_order_relaxed);
    p.wahRange         = s.wahRange.load(std::memory_order_relaxed);
    p.wahMix           = s.wahMix.load(std::memory_order_relaxed);
    p.wahAutoEngage    = s.wahAutoEngage.load(std::memory_order_relaxed);

    p.driveOrderBbFirst = s.driveOrderBbFirst.load(std::memory_order_relaxed);
    for (int i = 0; i < 2; ++i)
    {
        p.odNam[i].inputDb = s.odNam[i].inputDb.load();
        p.odNam[i].outputDb = s.odNam[i].outputDb.load();
        p.odNam[i].bass = s.odNam[i].bass.load();
        p.odNam[i].mid = s.odNam[i].mid.load();
        p.odNam[i].treble = s.odNam[i].treble.load();
        p.odNam[i].eq = s.odNam[i].eq.load();
        p.odNam[i].path = juce::String::fromUTF8(s.odNam[i].path.c_str());
    }
    p.od1Model          = s.od1Model.load(std::memory_order_relaxed);
    p.od2Model          = s.od2Model.load(std::memory_order_relaxed);
    p.ts8Enabled        = s.ts8Enabled.load(std::memory_order_relaxed);
    p.ts8Drive          = s.ts8Drive.load(std::memory_order_relaxed);
    p.ts8Tone           = s.ts8Tone.load(std::memory_order_relaxed);
    p.ts8Level          = s.ts8Level.load(std::memory_order_relaxed);

    p.bbEnabled        = s.bbEnabled.load(std::memory_order_relaxed);
    p.bbGain           = s.bbGain.load(std::memory_order_relaxed);
    p.bbVolume         = s.bbVolume.load(std::memory_order_relaxed);
    p.bbBassDb         = s.bbBassDb.load(std::memory_order_relaxed);
    p.bbTrebleDb       = s.bbTrebleDb.load(std::memory_order_relaxed);

    p.od1Ts8Drive      = s.od1Ts8Drive.load(std::memory_order_relaxed);
    p.od1Ts8Tone       = s.od1Ts8Tone.load(std::memory_order_relaxed);
    p.od1Ts8Level      = s.od1Ts8Level.load(std::memory_order_relaxed);
    p.od2BbGain        = s.od2BbGain.load(std::memory_order_relaxed);
    p.od2BbVolume      = s.od2BbVolume.load(std::memory_order_relaxed);
    p.od2BbBassDb      = s.od2BbBassDb.load(std::memory_order_relaxed);
    p.od2BbTrebleDb    = s.od2BbTrebleDb.load(std::memory_order_relaxed);

    p.ampEnabled       = s.ampEnabled.load(std::memory_order_relaxed);
    p.ampMode          = s.ampMode.load(std::memory_order_relaxed);
    p.namInputDb       = s.namInputDb.load(std::memory_order_relaxed);
    p.namOutputDb      = s.namOutputDb.load(std::memory_order_relaxed);
    p.namEqEnabled     = s.namEqEnabled.load(std::memory_order_relaxed);
    p.namReference = s.namReference.load();
    p.namCalibrated = s.namCalibrated.load();
    p.namBCalibrated = s.namBCalibrated.load();
    p.namNormalize     = s.namNormalize.load(std::memory_order_relaxed);
    p.namBass          = s.namBass.load(std::memory_order_relaxed);
    p.namMid           = s.namMid.load(std::memory_order_relaxed);
    p.namTreble        = s.namTreble.load(std::memory_order_relaxed);
    if (namFile.existsAsFile())
        p.namFilePath = AssetLibrary::toPortablePath(namFile);

    p.ampGain           = s.ampGain.load(std::memory_order_relaxed);
    p.ampBass           = s.ampBass.load(std::memory_order_relaxed);
    p.ampMid            = s.ampMid.load(std::memory_order_relaxed);
    p.ampTreble         = s.ampTreble.load(std::memory_order_relaxed);
    p.ampCutOrPresence  = s.ampCutOrPresence.load(std::memory_order_relaxed);
    p.ampBright         = s.ampBright.load(std::memory_order_relaxed);
    p.ampFusionRock     = s.ampFusionRock.load(std::memory_order_relaxed);
    p.ampFusionMidBoost = s.ampFusionMidBoost.load(std::memory_order_relaxed);
    p.ampMaster         = s.ampMaster.load(std::memory_order_relaxed);

    p.ampBEnabled        = s.ampBEnabled.load(std::memory_order_relaxed);
    p.ampBMode           = s.ampBMode.load(std::memory_order_relaxed);
    p.namBInputDb        = s.namBInputDb.load(std::memory_order_relaxed);
    p.namBOutputDb       = s.namBOutputDb.load(std::memory_order_relaxed);
    p.namBEqEnabled      = s.namBEqEnabled.load(std::memory_order_relaxed);
    p.namBNormalize      = s.namBNormalize.load(std::memory_order_relaxed);
    p.namBBass           = s.namBBass.load(std::memory_order_relaxed);
    p.namBMid            = s.namBMid.load(std::memory_order_relaxed);
    p.namBTreble         = s.namBTreble.load(std::memory_order_relaxed);
    if (namFileB.existsAsFile())
        p.namBFilePath = AssetLibrary::toPortablePath(namFileB);

    p.ampBGain           = s.ampBGain.load(std::memory_order_relaxed);
    p.ampBBass           = s.ampBBass.load(std::memory_order_relaxed);
    p.ampBMid            = s.ampBMid.load(std::memory_order_relaxed);
    p.ampBTreble         = s.ampBTreble.load(std::memory_order_relaxed);
    p.ampBCutOrPresence  = s.ampBCutOrPresence.load(std::memory_order_relaxed);
    p.ampBBright         = s.ampBBright.load(std::memory_order_relaxed);
    p.ampBFusionRock     = s.ampBFusionRock.load(std::memory_order_relaxed);
    p.ampBFusionMidBoost = s.ampBFusionMidBoost.load(std::memory_order_relaxed);
    p.ampBMaster         = s.ampBMaster.load(std::memory_order_relaxed);

    p.mergeBalance       = s.mergeBalance.load(std::memory_order_relaxed);
    p.mergePanA          = s.mergePanA.load(std::memory_order_relaxed);
    p.mergePanB          = s.mergePanB.load(std::memory_order_relaxed);
    p.mergeLevelADb      = s.mergeLevelADb.load(std::memory_order_relaxed);
    p.mergeLevelBDb      = s.mergeLevelBDb.load(std::memory_order_relaxed);
    p.mergePhaseInvertB  = s.mergePhaseInvertB.load(std::memory_order_relaxed);

    p.cabEnabled        = s.cabEnabled.load(std::memory_order_relaxed);
    p.cabBEnabled       = s.cabBEnabled.load(std::memory_order_relaxed);
    p.cabUseCustomIr    = s.cabUseCustomIr.load(std::memory_order_relaxed);
    p.cabUseCustomIrB   = s.cabUseCustomIrB.load(std::memory_order_relaxed);
    p.cabIrBlend        = s.cabIrBlend.load(std::memory_order_relaxed);
    p.cabIrBPhaseInvert = s.cabIrBPhaseInvert.load(std::memory_order_relaxed);
    p.cabIrBAlignMs     = s.cabIrBAlignMs.load(std::memory_order_relaxed);
    p.cabStereoSpread   = s.cabStereoSpread.load(std::memory_order_relaxed);
    p.cabLowCutHz       = s.cabLowCutHz.load(std::memory_order_relaxed);
    p.cabBLowCutHz       = s.cabBLowCutHz.load(std::memory_order_relaxed);
    p.cabHighCutHz      = s.cabHighCutHz.load(std::memory_order_relaxed);
    p.cabBHighCutHz      = s.cabBHighCutHz.load(std::memory_order_relaxed);
    p.cabOutputDb       = s.cabOutputDb.load(std::memory_order_relaxed);
    p.cabBOutputDb       = s.cabBOutputDb.load(std::memory_order_relaxed);
    if (irFile.existsAsFile())
        p.cabIrPath = AssetLibrary::toPortablePath(irFile);
    if (irFileB.existsAsFile())
        p.cabIrBPath = AssetLibrary::toPortablePath(irFileB);

    p.modEnabled       = s.modEnabled.load(std::memory_order_relaxed);
    p.modMode          = s.modMode.load(std::memory_order_relaxed);
    p.modSync          = s.modSync.load(std::memory_order_relaxed);
    p.modRateHz        = s.modRateHz.load(std::memory_order_relaxed);
    p.modSubdiv        = s.modSubdiv.load(std::memory_order_relaxed);
    p.modDepth         = s.modDepth.load(std::memory_order_relaxed);
    p.modTone          = s.modTone.load(std::memory_order_relaxed);
    p.modMix           = s.modMix.load(std::memory_order_relaxed);

    p.mod2Enabled      = s.mod2Enabled.load(std::memory_order_relaxed);
    p.mod2Mode         = s.mod2Mode.load(std::memory_order_relaxed);
    p.mod2Sync         = s.mod2Sync.load(std::memory_order_relaxed);
    p.mod2RateHz       = s.mod2RateHz.load(std::memory_order_relaxed);
    p.mod2Subdiv       = s.mod2Subdiv.load(std::memory_order_relaxed);
    p.mod2Depth        = s.mod2Depth.load(std::memory_order_relaxed);
    p.mod2Tone         = s.mod2Tone.load(std::memory_order_relaxed);
    p.mod2Mix          = s.mod2Mix.load(std::memory_order_relaxed);

    p.delayEnabled       = s.delayEnabled.load(std::memory_order_relaxed);
    p.delayMode          = s.delayMode.load(std::memory_order_relaxed);
    p.delaySubdiv        = s.delaySubdiv.load(std::memory_order_relaxed);
    p.delaySubdivB       = s.delaySubdivB.load(std::memory_order_relaxed);
    p.delaySync = s.delaySync.load();
    p.delayTimeAMs       = s.delayTimeAMs.load(std::memory_order_relaxed);
    p.delayTimeBMs       = s.delayTimeBMs.load(std::memory_order_relaxed);
    p.bpm                = s.bpm.load(std::memory_order_relaxed);
    p.delayFeedback      = s.delayFeedback.load(std::memory_order_relaxed);
    p.ambientLevel=s.ambientLevel.load();
    p.delayMix           = s.delayMix.load(std::memory_order_relaxed);
    p.delayMod           = s.delayMod.load(std::memory_order_relaxed);
    p.delaySpread        = s.delaySpread.load(std::memory_order_relaxed);
    p.delayLowCutHz      = s.delayLowCutHz.load(std::memory_order_relaxed);
    p.delayHighCutHz     = s.delayHighCutHz.load(std::memory_order_relaxed);
    p.delayDucking       = s.delayDucking.load(std::memory_order_relaxed);
    p.delayDuckReleaseMs = s.delayDuckReleaseMs.load(std::memory_order_relaxed);
    p.delayTrails        = s.delayTrails.load(std::memory_order_relaxed);

    p.delay2Enabled       = s.delay2Enabled.load(std::memory_order_relaxed);
    p.delay2Mode          = s.delay2Mode.load(std::memory_order_relaxed);
    p.delay2Subdiv        = s.delay2Subdiv.load(std::memory_order_relaxed);
    p.delay2SubdivB       = s.delay2SubdivB.load(std::memory_order_relaxed);
    p.delay2Sync = s.delay2Sync.load();
    p.delay2TimeAMs       = s.delay2TimeAMs.load(std::memory_order_relaxed);
    p.delay2TimeBMs       = s.delay2TimeBMs.load(std::memory_order_relaxed);
    p.delay2Feedback      = s.delay2Feedback.load(std::memory_order_relaxed);
    p.delay2Mix           = s.delay2Mix.load(std::memory_order_relaxed);
    p.delay2Mod           = s.delay2Mod.load(std::memory_order_relaxed);
    p.delay2Spread        = s.delay2Spread.load(std::memory_order_relaxed);
    p.delay2LowCutHz      = s.delay2LowCutHz.load(std::memory_order_relaxed);
    p.delay2HighCutHz     = s.delay2HighCutHz.load(std::memory_order_relaxed);
    p.delay2Ducking       = s.delay2Ducking.load(std::memory_order_relaxed);
    p.delay2DuckReleaseMs = s.delay2DuckReleaseMs.load(std::memory_order_relaxed);
    p.delay2Trails        = s.delay2Trails.load(std::memory_order_relaxed);

    p.reverbEnabled       = s.reverbEnabled.load(std::memory_order_relaxed);
    p.reverbMode          = s.reverbMode.load(std::memory_order_relaxed);
    p.codex = s.codex.read();
    p.hex = s.hex.read();
    p.shimmer = s.shimmer.read();
    p.codex2 = s.codex2.read();
    p.hex2 = s.hex2.read();
    p.shimmer2 = s.shimmer2.read();
    p.reverbPreDelayMs    = s.reverbPreDelayMs.load(std::memory_order_relaxed);
    p.reverbDecay         = s.reverbDecay.load(std::memory_order_relaxed);
    p.reverbTone          = s.reverbTone.load(std::memory_order_relaxed);
    p.reverbMod           = s.reverbMod.load(std::memory_order_relaxed);
    p.reverbDrip          = s.reverbDrip.load(std::memory_order_relaxed);
    p.reverbShimmer       = s.reverbShimmer.load(std::memory_order_relaxed);
    p.reverbMix           = s.reverbMix.load(std::memory_order_relaxed);
    p.reverbDucking       = s.reverbDucking.load(std::memory_order_relaxed);
    p.reverbDuckReleaseMs = s.reverbDuckReleaseMs.load(std::memory_order_relaxed);
    p.reverbTrails        = s.reverbTrails.load(std::memory_order_relaxed);

    p.reverb2Enabled       = s.reverb2Enabled.load(std::memory_order_relaxed);
    p.reverb2Mode          = s.reverb2Mode.load(std::memory_order_relaxed);
    p.reverb2PreDelayMs    = s.reverb2PreDelayMs.load(std::memory_order_relaxed);
    p.reverb2Decay         = s.reverb2Decay.load(std::memory_order_relaxed);
    p.reverb2Tone          = s.reverb2Tone.load(std::memory_order_relaxed);
    p.reverb2Mod           = s.reverb2Mod.load(std::memory_order_relaxed);
    p.reverb2Drip          = s.reverb2Drip.load(std::memory_order_relaxed);
    p.reverb2Shimmer       = s.reverb2Shimmer.load(std::memory_order_relaxed);
    p.reverb2Mix           = s.reverb2Mix.load(std::memory_order_relaxed);
    p.reverb2Ducking       = s.reverb2Ducking.load(std::memory_order_relaxed);
    p.reverb2DuckReleaseMs = s.reverb2DuckReleaseMs.load(std::memory_order_relaxed);
    p.reverb2Trails        = s.reverb2Trails.load(std::memory_order_relaxed);

    p.masterVolumeDb   = kLockedMasterVolumeDb;
    p.presetTrimDb = s.presetTrimDb.load();
    p.chainEq = s.chainEq.load();
    p.sceneMorph = s.sceneMorph;
    for (int i=0; i<16; ++i)
    {
        auto id = ChainNodeType(int(ChainNodeType::Extra)+i);
        if (!s.instances[i] || !p.chainTopology.contains(id)) continue;
        auto& slot = *s.instances[i];
        p.instances[i] = blockSettings::capture(slot,p.chainTopology.kind(id));
        auto* obj = p.instances[i].getDynamicObject();
        obj->setProperty("active",slot.instanceOn.load());
        obj->setProperty("file",slot.instanceAsset);
    }
    for (int i = 1; i < RigState::trimCount; ++i) p.blockTrimDb[i] = s.blockTrimDb[i].load();
    p.soloBoostDb      = s.soloBoostDb.load(std::memory_order_relaxed);
    assignManager.exportPresetConfig(p.ctrlMacros, p.assigns);
    p.ensureDefaultScenesPopulated();
    return p;
}

void PresetManager::applyToState(const PresetData& p,
                                 RigState& s,
                                 AssignManager& assignManager,
                                 SignalChainGraph* chainGraph, bool revision, uint64_t retained)
{
    const auto before = chainGraph ? chainGraph->getCurrentTopology() : ChainTopology{};
    for (int i=0; i<16; ++i)
    {
        const auto id = ChainNodeType(int(ChainNodeType::Extra)+i);
        if (!p.chainTopology.contains(id)) { s.instances[i].reset(); continue; }
        const auto type = p.chainTopology.kind(id);
        const auto& data = p.instances[i];
        const auto file = data.getProperty("file","").toString();
        if ((!revision && !(retained & (1ull<<int(id)))) || !s.instances[i] || !before.contains(id) || before.kind(id)!=type ||
            s.instances[i]->instanceAsset!=file)
            s.instances[i]=std::make_shared<RigState>();
        auto& slot = *s.instances[i];
        slot.instanceAsset = file;
        if (type == ChainNodeType::Eq)
            slot.chainEq.store(ChainEqSettings::decode(data.getProperty("eq",{})));
        slot.fxMode = std::clamp(int(data.getProperty("FxModel",0)),0,2);
        const int model = std::clamp(int(data.getProperty("Mode",0)),0,type==ChainNodeType::Bb ? lastOdModel : 7);
        blockSettings::fields(slot,type,[&](const char* key, auto& value, double lo, double hi)
        {
            const auto v = data.getProperty(key,juce::var());
            if ((v.isInt() || v.isInt64() || v.isBool() || v.isDouble()) && std::isfinite(double(v)))
                value.store(static_cast<decltype(value.load())>(std::clamp(double(v),lo,hi)));
        },slot.fxMode.load(),model);
        slot.enableInstance(type,bool(data.getProperty("active",true)));
    }
    s.inputGainDb.store(p.inputGainDb, std::memory_order_relaxed);
    s.hpf80Enabled.store(p.hpf80Enabled, std::memory_order_relaxed);
    s.gateEnabled.store(p.gateEnabled, std::memory_order_relaxed);
    s.gateThresholdDb.store(p.gateThresholdDb, std::memory_order_relaxed);
    s.gateHoldMs.store(p.gateHoldMs, std::memory_order_relaxed);
    s.gateReleaseMs.store(p.gateReleaseMs, std::memory_order_relaxed);

    s.compEnabled.store(p.compEnabled, std::memory_order_relaxed);
    s.compType.store(std::clamp(p.compType, 0, 3), std::memory_order_relaxed);
    s.compSustain.store(p.compSustain, std::memory_order_relaxed);
    s.compAttackMs.store(p.compAttackMs, std::memory_order_relaxed);
    s.compReleaseMs.store(p.compReleaseMs, std::memory_order_relaxed);
    s.compAutoRelease.store(p.compAutoRelease, std::memory_order_relaxed);
    s.compToneDb.store(p.compToneDb, std::memory_order_relaxed);
    s.compBlend.store(p.compBlend, std::memory_order_relaxed);
    s.compLevelDb.store(p.compLevelDb, std::memory_order_relaxed);

    s.fxMode.store(p.fxMode, std::memory_order_relaxed);
    s.octaveEnabled.store(p.octaveEnabled, std::memory_order_relaxed);
    s.octaveDry.store(p.octaveDry, std::memory_order_relaxed);
    s.octaveSub.store(p.octaveSub, std::memory_order_relaxed);
    s.octaveSub2.store(p.octaveSub2, std::memory_order_relaxed);
    s.octaveTone.store(p.octaveTone, std::memory_order_relaxed);
    s.pogEnabled.store(p.pogEnabled, std::memory_order_relaxed);
    s.pogDry.store(p.pogDry, std::memory_order_relaxed);
    s.pogSub2Oct.store(p.pogSub2Oct, std::memory_order_relaxed);
    s.pogDetune.store(p.pogDetune, std::memory_order_relaxed);
    s.pogSubOct.store(p.pogSubOct, std::memory_order_relaxed);
    s.pogOctUp.store(p.pogOctUp, std::memory_order_relaxed);
    s.pogOct2Up.store(p.pogOct2Up, std::memory_order_relaxed);
    s.pogToneHz.store(p.pogToneHz, std::memory_order_relaxed);
    s.pogAttackMs.store(p.pogAttackMs, std::memory_order_relaxed);
    s.pogSwellAll.store(p.pogSwellAll, std::memory_order_relaxed);

    s.whammyEnabled.store(p.whammyEnabled, std::memory_order_relaxed);
    s.whammyMode.store(p.whammyMode, std::memory_order_relaxed);
    s.whammyPosition.store(p.whammyPosition, std::memory_order_relaxed);
    s.whammyMix.store(p.whammyMix, std::memory_order_relaxed);

    s.wahEnabled.store(p.wahEnabled, std::memory_order_relaxed);
    s.wahMode.store(p.wahMode, std::memory_order_relaxed);
    s.wahVoice.store(p.wahVoice, std::memory_order_relaxed);
    s.wahDirectionDown.store(p.wahDirectionDown, std::memory_order_relaxed);
    s.wahPosition.store(p.wahPosition, std::memory_order_relaxed);
    s.wahSensitivity.store(p.wahSensitivity, std::memory_order_relaxed);
    s.wahResonance.store(p.wahResonance, std::memory_order_relaxed);
    s.wahRange.store(p.wahRange, std::memory_order_relaxed);
    s.wahMix.store(p.wahMix, std::memory_order_relaxed);
    s.wahAutoEngage.store(p.wahAutoEngage, std::memory_order_relaxed);

    s.driveOrderBbFirst.store(p.driveOrderBbFirst, std::memory_order_relaxed);
    for (int i = 0; i < 2; ++i)
    {
        s.odNam[i].inputDb = p.odNam[i].inputDb;
        s.odNam[i].outputDb = p.odNam[i].outputDb;
        s.odNam[i].bass = p.odNam[i].bass;
        s.odNam[i].mid = p.odNam[i].mid;
        s.odNam[i].treble = p.odNam[i].treble;
        s.odNam[i].eq = p.odNam[i].eq;
        s.odNam[i].path = p.odNam[i].path.toStdString();
    }
    s.od1Model.store(std::clamp(p.od1Model, 0, lastOdModel), std::memory_order_relaxed);
    s.od2Model.store(std::clamp(p.od2Model, 0, lastOdModel), std::memory_order_relaxed);
    s.ts8Enabled.store(p.ts8Enabled, std::memory_order_relaxed);
    s.ts8Drive.store(p.ts8Drive, std::memory_order_relaxed);
    s.ts8Tone.store(p.ts8Tone, std::memory_order_relaxed);
    s.ts8Level.store(p.ts8Level, std::memory_order_relaxed);

    s.bbEnabled.store(p.bbEnabled, std::memory_order_relaxed);
    s.bbGain.store(p.bbGain, std::memory_order_relaxed);
    s.bbVolume.store(p.bbVolume, std::memory_order_relaxed);
    s.bbBassDb.store(p.bbBassDb, std::memory_order_relaxed);
    s.bbTrebleDb.store(p.bbTrebleDb, std::memory_order_relaxed);

    s.od1Ts8Drive.store(p.od1Ts8Drive, std::memory_order_relaxed);
    s.od1Ts8Tone.store(p.od1Ts8Tone, std::memory_order_relaxed);
    s.od1Ts8Level.store(p.od1Ts8Level, std::memory_order_relaxed);
    s.od2BbGain.store(p.od2BbGain, std::memory_order_relaxed);
    s.od2BbVolume.store(p.od2BbVolume, std::memory_order_relaxed);
    s.od2BbBassDb.store(p.od2BbBassDb, std::memory_order_relaxed);
    s.od2BbTrebleDb.store(p.od2BbTrebleDb, std::memory_order_relaxed);

    s.ampEnabled.store(p.ampEnabled, std::memory_order_relaxed);
    s.ampMode.store(p.ampMode, std::memory_order_relaxed);
    s.namInputDb.store(p.namInputDb, std::memory_order_relaxed);
    s.namOutputDb.store(p.namOutputDb, std::memory_order_relaxed);
    s.namEqEnabled.store(p.namEqEnabled, std::memory_order_relaxed);
    s.namReference.store(p.namReference);
    s.namCalibrated.store(p.namCalibrated);
    s.namBCalibrated.store(p.namBCalibrated);
    s.namNormalize.store(p.namNormalize, std::memory_order_relaxed);
    s.namBass.store(p.namBass, std::memory_order_relaxed);
    s.namMid.store(p.namMid, std::memory_order_relaxed);
    s.namTreble.store(p.namTreble, std::memory_order_relaxed);

    s.ampGain.store(p.ampGain, std::memory_order_relaxed);
    s.ampBass.store(p.ampBass, std::memory_order_relaxed);
    s.ampMid.store(p.ampMid, std::memory_order_relaxed);
    s.ampTreble.store(p.ampTreble, std::memory_order_relaxed);
    s.ampCutOrPresence.store(p.ampCutOrPresence, std::memory_order_relaxed);
    s.ampBright.store(p.ampBright, std::memory_order_relaxed);
    s.ampFusionRock.store(p.ampFusionRock, std::memory_order_relaxed);
    s.ampFusionMidBoost.store(p.ampFusionMidBoost, std::memory_order_relaxed);
    s.ampMaster.store(p.ampMaster, std::memory_order_relaxed);

    s.ampBEnabled.store(p.ampBEnabled, std::memory_order_relaxed);
    s.ampBMode.store(p.ampBMode, std::memory_order_relaxed);
    s.namBInputDb.store(p.namBInputDb, std::memory_order_relaxed);
    s.namBOutputDb.store(p.namBOutputDb, std::memory_order_relaxed);
    s.namBEqEnabled.store(p.namBEqEnabled, std::memory_order_relaxed);
    s.namBNormalize.store(p.namBNormalize, std::memory_order_relaxed);
    s.namBBass.store(p.namBBass, std::memory_order_relaxed);
    s.namBMid.store(p.namBMid, std::memory_order_relaxed);
    s.namBTreble.store(p.namBTreble, std::memory_order_relaxed);

    s.ampBGain.store(p.ampBGain, std::memory_order_relaxed);
    s.ampBBass.store(p.ampBBass, std::memory_order_relaxed);
    s.ampBMid.store(p.ampBMid, std::memory_order_relaxed);
    s.ampBTreble.store(p.ampBTreble, std::memory_order_relaxed);
    s.ampBCutOrPresence.store(p.ampBCutOrPresence, std::memory_order_relaxed);
    s.ampBBright.store(p.ampBBright, std::memory_order_relaxed);
    s.ampBFusionRock.store(p.ampBFusionRock, std::memory_order_relaxed);
    s.ampBFusionMidBoost.store(p.ampBFusionMidBoost, std::memory_order_relaxed);
    s.ampBMaster.store(p.ampBMaster, std::memory_order_relaxed);

    s.mergeBalance.store(p.mergeBalance, std::memory_order_relaxed);
    s.mergePanA.store(p.mergePanA, std::memory_order_relaxed);
    s.mergePanB.store(p.mergePanB, std::memory_order_relaxed);
    s.mergeLevelADb.store(p.mergeLevelADb, std::memory_order_relaxed);
    s.mergeLevelBDb.store(p.mergeLevelBDb, std::memory_order_relaxed);
    s.mergePhaseInvertB.store(p.mergePhaseInvertB, std::memory_order_relaxed);

    s.cabEnabled.store(p.cabEnabled, std::memory_order_relaxed);
    s.cabBEnabled.store(p.cabBEnabled, std::memory_order_relaxed);
    s.cabUseCustomIr.store(p.cabUseCustomIr, std::memory_order_relaxed);
    s.cabUseCustomIrB.store(p.cabUseCustomIrB, std::memory_order_relaxed);
    s.cabIrBlend.store(p.cabIrBlend, std::memory_order_relaxed);
    s.cabIrBPhaseInvert.store(p.cabIrBPhaseInvert, std::memory_order_relaxed);
    s.cabIrBAlignMs.store(p.cabIrBAlignMs, std::memory_order_relaxed);
    s.cabStereoSpread.store(p.cabStereoSpread, std::memory_order_relaxed);
    s.cabLowCutHz.store(p.cabLowCutHz, std::memory_order_relaxed);
    s.cabBLowCutHz.store(p.cabBLowCutHz, std::memory_order_relaxed);
    s.cabHighCutHz.store(p.cabHighCutHz, std::memory_order_relaxed);
    s.cabBHighCutHz.store(p.cabBHighCutHz, std::memory_order_relaxed);
    s.cabOutputDb.store(p.cabOutputDb, std::memory_order_relaxed);
    s.cabBOutputDb.store(p.cabBOutputDb, std::memory_order_relaxed);

    s.modEnabled.store(p.modEnabled, std::memory_order_relaxed);
    s.modMode.store(p.modMode, std::memory_order_relaxed);
    s.modSync.store(p.modSync, std::memory_order_relaxed);
    s.modRateHz.store(p.modRateHz, std::memory_order_relaxed);
    s.modSubdiv.store(p.modSubdiv, std::memory_order_relaxed);
    s.modDepth.store(p.modDepth, std::memory_order_relaxed);
    s.modTone.store(p.modTone, std::memory_order_relaxed);
    s.modMix.store(p.modMix, std::memory_order_relaxed);

    s.mod2Enabled.store(p.mod2Enabled, std::memory_order_relaxed);
    s.mod2Mode.store(p.mod2Mode, std::memory_order_relaxed);
    s.mod2Sync.store(p.mod2Sync, std::memory_order_relaxed);
    s.mod2RateHz.store(p.mod2RateHz, std::memory_order_relaxed);
    s.mod2Subdiv.store(p.mod2Subdiv, std::memory_order_relaxed);
    s.mod2Depth.store(p.mod2Depth, std::memory_order_relaxed);
    s.mod2Tone.store(p.mod2Tone, std::memory_order_relaxed);
    s.mod2Mix.store(p.mod2Mix, std::memory_order_relaxed);

    s.delayEnabled.store(p.delayEnabled, std::memory_order_relaxed);
    s.delayMode.store(std::clamp(p.delayMode, 0, 7), std::memory_order_relaxed);
    s.delaySubdiv.store(std::clamp(p.delaySubdiv, 0, 16), std::memory_order_relaxed);
    s.delaySubdivB.store(std::clamp(p.delaySubdivB, 0, 16), std::memory_order_relaxed);
    s.delaySync.store(p.delaySync);
    s.delayTimeAMs.store(p.delayTimeAMs, std::memory_order_relaxed);
    s.delayTimeBMs.store(p.delayTimeBMs, std::memory_order_relaxed);
    s.bpm.store(p.bpm, std::memory_order_relaxed);
    s.delayFeedback.store(p.delayFeedback, std::memory_order_relaxed);
    s.ambientLevel=p.ambientLevel;
    s.delayMix.store(p.delayMix, std::memory_order_relaxed);
    s.delayMod.store(p.delayMod, std::memory_order_relaxed);
    s.delaySpread.store(p.delaySpread, std::memory_order_relaxed);
    s.delayLowCutHz.store(p.delayLowCutHz, std::memory_order_relaxed);
    s.delayHighCutHz.store(p.delayHighCutHz, std::memory_order_relaxed);
    s.delayDucking.store(p.delayDucking, std::memory_order_relaxed);
    s.delayDuckReleaseMs.store(p.delayDuckReleaseMs, std::memory_order_relaxed);
    s.delayTrails.store(p.delayTrails, std::memory_order_relaxed);

    s.delay2Enabled.store(p.delay2Enabled, std::memory_order_relaxed);
    s.delay2Mode.store(std::clamp(p.delay2Mode, 0, 7), std::memory_order_relaxed);
    s.delay2Subdiv.store(std::clamp(p.delay2Subdiv, 0, 16), std::memory_order_relaxed);
    s.delay2SubdivB.store(std::clamp(p.delay2SubdivB, 0, 16), std::memory_order_relaxed);
    s.delay2Sync.store(p.delay2Sync);
    s.delay2TimeAMs.store(p.delay2TimeAMs, std::memory_order_relaxed);
    s.delay2TimeBMs.store(p.delay2TimeBMs, std::memory_order_relaxed);
    s.delay2Feedback.store(p.delay2Feedback, std::memory_order_relaxed);
    s.delay2Mix.store(p.delay2Mix, std::memory_order_relaxed);
    s.delay2Mod.store(p.delay2Mod, std::memory_order_relaxed);
    s.delay2Spread.store(p.delay2Spread, std::memory_order_relaxed);
    s.delay2LowCutHz.store(p.delay2LowCutHz, std::memory_order_relaxed);
    s.delay2HighCutHz.store(p.delay2HighCutHz, std::memory_order_relaxed);
    s.delay2Ducking.store(p.delay2Ducking, std::memory_order_relaxed);
    s.delay2DuckReleaseMs.store(p.delay2DuckReleaseMs, std::memory_order_relaxed);
    s.delay2Trails.store(p.delay2Trails, std::memory_order_relaxed);

    s.reverbEnabled.store(p.reverbEnabled, std::memory_order_relaxed);
    s.reverbMode.store(p.reverbMode, std::memory_order_relaxed);
    s.codex.set(p.codex);
    s.hex.set(p.hex);
    s.shimmer.set(p.shimmer);
    s.codex2.set(p.codex2);
    s.hex2.set(p.hex2);
    s.shimmer2.set(p.shimmer2);
    s.reverbPreDelayMs.store(p.reverbPreDelayMs, std::memory_order_relaxed);
    s.reverbDecay.store(p.reverbDecay, std::memory_order_relaxed);
    s.reverbTone.store(p.reverbTone, std::memory_order_relaxed);
    s.reverbMod.store(p.reverbMod, std::memory_order_relaxed);
    s.reverbDrip.store(p.reverbDrip, std::memory_order_relaxed);
    s.reverbShimmer.store(p.reverbShimmer, std::memory_order_relaxed);
    s.reverbMix.store(p.reverbMix, std::memory_order_relaxed);
    s.reverbDucking.store(p.reverbDucking, std::memory_order_relaxed);
    s.reverbDuckReleaseMs.store(p.reverbDuckReleaseMs, std::memory_order_relaxed);
    s.reverbTrails.store(p.reverbTrails, std::memory_order_relaxed);
    if (!(retained & (1ull<<int(ChainNodeType::Reverb)))) s.reverbFreeze.store(false, std::memory_order_relaxed);

    s.reverb2Enabled.store(p.reverb2Enabled, std::memory_order_relaxed);
    s.reverb2Mode.store(p.reverb2Mode, std::memory_order_relaxed);
    s.reverb2PreDelayMs.store(p.reverb2PreDelayMs, std::memory_order_relaxed);
    s.reverb2Decay.store(p.reverb2Decay, std::memory_order_relaxed);
    s.reverb2Tone.store(p.reverb2Tone, std::memory_order_relaxed);
    s.reverb2Mod.store(p.reverb2Mod, std::memory_order_relaxed);
    s.reverb2Drip.store(p.reverb2Drip, std::memory_order_relaxed);
    s.reverb2Shimmer.store(p.reverb2Shimmer, std::memory_order_relaxed);
    s.reverb2Mix.store(p.reverb2Mix, std::memory_order_relaxed);
    s.reverb2Ducking.store(p.reverb2Ducking, std::memory_order_relaxed);
    s.reverb2DuckReleaseMs.store(p.reverb2DuckReleaseMs, std::memory_order_relaxed);
    s.reverb2Trails.store(p.reverb2Trails, std::memory_order_relaxed);
    if (!(retained & (1ull<<int(ChainNodeType::Reverb2)))) s.reverb2Freeze.store(false, std::memory_order_relaxed);

    s.previewTrimDb.store(-100.f);
    s.chainEq.store(p.chainEq);
    s.sceneMorph=p.sceneMorph;
    s.morphPedal=-1.f;
    for (int i = 1; i < RigState::trimCount; ++i)
        s.blockTrimDb[i].store(std::clamp(p.blockTrimDb[i], -12.f, 6.f));
    s.presetTrimDb.store(std::clamp(p.presetTrimDb, -12.f, 6.f));
    if (!revision) s.masterVolumeDb.store(kLockedMasterVolumeDb, std::memory_order_relaxed);
    assignManager.loadPresetConfig(p.ctrlMacros, p.assigns, s);
    // A regular patch load disarms the solo macro. An explicit revision or
    // a pinned boost restores its actual gain after the macro reset.
    if (revision || (retained & (1ull<<int(ChainNodeType::SoloBoost))))
        s.soloBoostDb.store(p.soloBoostDb, std::memory_order_relaxed);
    if (chainGraph != nullptr)
        chainGraph->publishTopology(p.chainTopology);
}

juce::var PresetManager::toJsonVar(const PresetData& p)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty("schemaVersion",     8);
    obj->setProperty("name",              p.name);
    obj->setProperty("isFactory",         p.isFactory);
    obj->setProperty("chainTopology",     p.chainTopology.toJsonVar());

    obj->setProperty("inputGainDb",       p.inputGainDb);
    obj->setProperty("hpf80Enabled",      p.hpf80Enabled);
    obj->setProperty("gateEnabled",       p.gateEnabled);
    obj->setProperty("gateThresholdDb",   p.gateThresholdDb);
    obj->setProperty("gateHoldMs",        p.gateHoldMs);
    obj->setProperty("gateReleaseMs",     p.gateReleaseMs);

    obj->setProperty("compEnabled",       p.compEnabled);
    obj->setProperty("compType",          p.compType);
    obj->setProperty("compSustain",       p.compSustain);
    obj->setProperty("compAttackMs",      p.compAttackMs);
    obj->setProperty("compReleaseMs",     p.compReleaseMs);
    obj->setProperty("compAutoRelease",   p.compAutoRelease);
    obj->setProperty("compToneDb",        p.compToneDb);
    obj->setProperty("compBlend",         p.compBlend);
    obj->setProperty("compLevelDb",       p.compLevelDb);

    obj->setProperty("fxMode", p.fxMode);
    obj->setProperty("octaveEnabled", p.octaveEnabled);
    obj->setProperty("octaveDry", p.octaveDry);
    obj->setProperty("octaveSub", p.octaveSub);
    obj->setProperty("octaveSub2", p.octaveSub2);
    obj->setProperty("octaveTone", p.octaveTone);
    obj->setProperty("pogEnabled",        p.pogEnabled);
    obj->setProperty("pogDry",            p.pogDry);
    obj->setProperty("pogSub2Oct",         p.pogSub2Oct);
    obj->setProperty("pogDetune",         p.pogDetune);
    obj->setProperty("pogSubOct",         p.pogSubOct);
    obj->setProperty("pogOctUp",          p.pogOctUp);
    obj->setProperty("pogOct2Up",         p.pogOct2Up);
    obj->setProperty("pogToneHz",         p.pogToneHz);
    obj->setProperty("pogAttackMs",       p.pogAttackMs);
    obj->setProperty("pogSwellAll",       p.pogSwellAll);

    obj->setProperty("whammyEnabled",     p.whammyEnabled);
    obj->setProperty("whammyMode",        p.whammyMode);
    obj->setProperty("whammyPosition",    p.whammyPosition);
    obj->setProperty("whammyMix",         p.whammyMix);

    obj->setProperty("wahEnabled",        p.wahEnabled);
    obj->setProperty("wahMode",           p.wahMode);
    obj->setProperty("wahVoice",          p.wahVoice);
    obj->setProperty("wahDirectionDown",  p.wahDirectionDown);
    obj->setProperty("wahPosition",       p.wahPosition);
    obj->setProperty("wahSensitivity",    p.wahSensitivity);
    obj->setProperty("wahResonance",      p.wahResonance);
    obj->setProperty("wahRange",          p.wahRange);
    obj->setProperty("wahMix",            p.wahMix);
    obj->setProperty("wahAutoEngage",     p.wahAutoEngage);

    obj->setProperty("driveOrderBbFirst", p.driveOrderBbFirst);
    for (int i = 0; i < 2; ++i)
    {
        const auto key = juce::String("od") + juce::String(i+1) + "Nam";
        obj->setProperty((key + "InputDb"), p.odNam[i].inputDb);
        obj->setProperty((key + "OutputDb"), p.odNam[i].outputDb);
        obj->setProperty((key + "Bass"), p.odNam[i].bass);
        obj->setProperty((key + "Mid"), p.odNam[i].mid);
        obj->setProperty((key + "Treble"), p.odNam[i].treble);
        obj->setProperty((key + "Eq"), p.odNam[i].eq);
        obj->setProperty((key + "Path"), p.odNam[i].path);
    }
    obj->setProperty("od1Model",          p.od1Model);
    obj->setProperty("od2Model",          p.od2Model);
    obj->setProperty("ts8Enabled",        p.ts8Enabled);
    obj->setProperty("ts8Drive",          p.ts8Drive);
    obj->setProperty("ts8Tone",           p.ts8Tone);
    obj->setProperty("ts8Level",          p.ts8Level);

    obj->setProperty("bbEnabled",         p.bbEnabled);
    obj->setProperty("bbGain",            p.bbGain);
    obj->setProperty("bbVolume",          p.bbVolume);
    obj->setProperty("bbBassDb",          p.bbBassDb);
    obj->setProperty("bbTrebleDb",        p.bbTrebleDb);

    obj->setProperty("od1Ts8Drive",       p.od1Ts8Drive);
    obj->setProperty("od1Ts8Tone",        p.od1Ts8Tone);
    obj->setProperty("od1Ts8Level",       p.od1Ts8Level);
    obj->setProperty("od2BbGain",         p.od2BbGain);
    obj->setProperty("od2BbVolume",       p.od2BbVolume);
    obj->setProperty("od2BbBassDb",       p.od2BbBassDb);
    obj->setProperty("od2BbTrebleDb",     p.od2BbTrebleDb);

    obj->setProperty("ampEnabled",        p.ampEnabled);
    obj->setProperty("ampMode",           p.ampMode);
    obj->setProperty("namInputDb",        p.namInputDb);
    obj->setProperty("namOutputDb",       p.namOutputDb);
    obj->setProperty("namEqEnabled",      p.namEqEnabled);
    obj->setProperty("namReference", p.namReference);
    obj->setProperty("namCalibrated", p.namCalibrated);
    obj->setProperty("namBCalibrated", p.namBCalibrated);
    obj->setProperty("namNormalize",      p.namNormalize);
    obj->setProperty("namBass",           p.namBass);
    obj->setProperty("namMid",            p.namMid);
    obj->setProperty("namTreble",         p.namTreble);
    obj->setProperty("namFilePath",       p.namFilePath);
    obj->setProperty("ampGain",           p.ampGain);
    obj->setProperty("ampBass",           p.ampBass);
    obj->setProperty("ampMid",            p.ampMid);
    obj->setProperty("ampTreble",         p.ampTreble);
    obj->setProperty("ampCutOrPresence",  p.ampCutOrPresence);
    obj->setProperty("ampBright",         p.ampBright);
    obj->setProperty("ampFusionRock",     p.ampFusionRock);
    obj->setProperty("ampFusionMidBoost", p.ampFusionMidBoost);
    obj->setProperty("ampMaster",         p.ampMaster);

    obj->setProperty("ampBEnabled",        p.ampBEnabled);
    obj->setProperty("ampBMode",           p.ampBMode);
    obj->setProperty("namBInputDb",        p.namBInputDb);
    obj->setProperty("namBOutputDb",       p.namBOutputDb);
    obj->setProperty("namBEqEnabled",      p.namBEqEnabled);
    obj->setProperty("namBNormalize",      p.namBNormalize);
    obj->setProperty("namBBass",           p.namBBass);
    obj->setProperty("namBMid",            p.namBMid);
    obj->setProperty("namBTreble",         p.namBTreble);
    obj->setProperty("namBFilePath",       p.namBFilePath);
    obj->setProperty("ampBGain",           p.ampBGain);
    obj->setProperty("ampBBass",           p.ampBBass);
    obj->setProperty("ampBMid",            p.ampBMid);
    obj->setProperty("ampBTreble",         p.ampBTreble);
    obj->setProperty("ampBCutOrPresence",  p.ampBCutOrPresence);
    obj->setProperty("ampBBright",         p.ampBBright);
    obj->setProperty("ampBFusionRock",     p.ampBFusionRock);
    obj->setProperty("ampBFusionMidBoost", p.ampBFusionMidBoost);
    obj->setProperty("ampBMaster",         p.ampBMaster);

    obj->setProperty("mergeBalance",       p.mergeBalance);
    obj->setProperty("mergePanA",          p.mergePanA);
    obj->setProperty("mergePanB",          p.mergePanB);
    obj->setProperty("mergeLevelADb",      p.mergeLevelADb);
    obj->setProperty("mergeLevelBDb",      p.mergeLevelBDb);
    obj->setProperty("mergePhaseInvertB",  p.mergePhaseInvertB);

    obj->setProperty("cabEnabled",        p.cabEnabled);
    obj->setProperty("cabBEnabled",       p.cabBEnabled);
    obj->setProperty("cabUseCustomIr",    p.cabUseCustomIr);
    obj->setProperty("cabUseCustomIrB",   p.cabUseCustomIrB);
    obj->setProperty("cabIrBlend",        p.cabIrBlend);
    obj->setProperty("cabIrBPhaseInvert", p.cabIrBPhaseInvert);
    obj->setProperty("cabIrBAlignMs",     p.cabIrBAlignMs);
    obj->setProperty("cabStereoSpread",   p.cabStereoSpread);
    obj->setProperty("cabLowCutHz",       p.cabLowCutHz);
    obj->setProperty("cabBLowCutHz",       p.cabBLowCutHz);
    obj->setProperty("cabHighCutHz",      p.cabHighCutHz);
    obj->setProperty("cabBHighCutHz",      p.cabBHighCutHz);
    obj->setProperty("cabOutputDb",       p.cabOutputDb);
    obj->setProperty("cabBOutputDb",       p.cabBOutputDb);
    obj->setProperty("cabIrPath",         p.cabIrPath);
    obj->setProperty("cabIrBPath",        p.cabIrBPath);

    obj->setProperty("modEnabled",        p.modEnabled);
    obj->setProperty("modMode",           p.modMode);
    obj->setProperty("modSync",           p.modSync);
    obj->setProperty("modRateHz",         p.modRateHz);
    obj->setProperty("modSubdiv",         p.modSubdiv);
    obj->setProperty("modDepth",          p.modDepth);
    obj->setProperty("modTone",           p.modTone);
    obj->setProperty("modMix",            p.modMix);

    obj->setProperty("mod2Enabled",       p.mod2Enabled);
    obj->setProperty("mod2Mode",          p.mod2Mode);
    obj->setProperty("mod2Sync",          p.mod2Sync);
    obj->setProperty("mod2RateHz",        p.mod2RateHz);
    obj->setProperty("mod2Subdiv",        p.mod2Subdiv);
    obj->setProperty("mod2Depth",         p.mod2Depth);
    obj->setProperty("mod2Tone",          p.mod2Tone);
    obj->setProperty("mod2Mix",           p.mod2Mix);

    obj->setProperty("delayEnabled",       p.delayEnabled);
    obj->setProperty("delayMode",          p.delayMode);
    obj->setProperty("delaySubdiv",        p.delaySubdiv);
    obj->setProperty("delaySubdivB",       p.delaySubdivB);
    obj->setProperty("delaySync", p.delaySync);
    obj->setProperty("delayTimeAMs",       p.delayTimeAMs);
    obj->setProperty("delayTimeBMs",       p.delayTimeBMs);
    obj->setProperty("bpm",                p.bpm);
    obj->setProperty("delayFeedback",      p.delayFeedback);
    obj->setProperty("ambientLevel",p.ambientLevel);
    obj->setProperty("delayMix",           p.delayMix);
    obj->setProperty("delayMod",           p.delayMod);
    obj->setProperty("delaySpread",        p.delaySpread);
    obj->setProperty("delayLowCutHz",      p.delayLowCutHz);
    obj->setProperty("delayHighCutHz",     p.delayHighCutHz);
    obj->setProperty("delayDucking",       p.delayDucking);
    obj->setProperty("delayDuckReleaseMs", p.delayDuckReleaseMs);
    obj->setProperty("delayTrails",        p.delayTrails);

    obj->setProperty("delay2Enabled",       p.delay2Enabled);
    obj->setProperty("delay2Mode",          p.delay2Mode);
    obj->setProperty("delay2Subdiv",        p.delay2Subdiv);
    obj->setProperty("delay2SubdivB",       p.delay2SubdivB);
    obj->setProperty("delay2Sync", p.delay2Sync);
    obj->setProperty("delay2TimeAMs",       p.delay2TimeAMs);
    obj->setProperty("delay2TimeBMs",       p.delay2TimeBMs);
    obj->setProperty("delay2Feedback",      p.delay2Feedback);
    obj->setProperty("delay2Mix",           p.delay2Mix);
    obj->setProperty("delay2Mod",           p.delay2Mod);
    obj->setProperty("delay2Spread",        p.delay2Spread);
    obj->setProperty("delay2LowCutHz",      p.delay2LowCutHz);
    obj->setProperty("delay2HighCutHz",     p.delay2HighCutHz);
    obj->setProperty("delay2Ducking",       p.delay2Ducking);
    obj->setProperty("delay2DuckReleaseMs", p.delay2DuckReleaseMs);
    obj->setProperty("delay2Trails",        p.delay2Trails);

    obj->setProperty("reverbEnabled",       p.reverbEnabled);
    obj->setProperty("reverbMode",          p.reverbMode);
    obj->setProperty("codex", encodeCodex(p.codex));
    obj->setProperty("hex", p.hex.encode());
    obj->setProperty("shimmer", encodeShimmer(p.shimmer));
    obj->setProperty("codex2", encodeCodex(p.codex2));
    obj->setProperty("hex2", p.hex2.encode());
    obj->setProperty("shimmer2", encodeShimmer(p.shimmer2));
    obj->setProperty("reverbPreDelayMs",    p.reverbPreDelayMs);
    obj->setProperty("reverbDecay",         p.reverbDecay);
    obj->setProperty("reverbTone",          p.reverbTone);
    obj->setProperty("reverbMod",           p.reverbMod);
    obj->setProperty("reverbDrip",          p.reverbDrip);
    obj->setProperty("reverbShimmer",       p.reverbShimmer);
    obj->setProperty("reverbMix",           p.reverbMix);
    obj->setProperty("reverbDucking",       p.reverbDucking);
    obj->setProperty("reverbDuckReleaseMs", p.reverbDuckReleaseMs);
    obj->setProperty("reverbTrails",        p.reverbTrails);

    obj->setProperty("reverb2Enabled",       p.reverb2Enabled);
    obj->setProperty("reverb2Mode",          p.reverb2Mode);
    obj->setProperty("reverb2PreDelayMs",    p.reverb2PreDelayMs);
    obj->setProperty("reverb2Decay",         p.reverb2Decay);
    obj->setProperty("reverb2Tone",          p.reverb2Tone);
    obj->setProperty("reverb2Mod",           p.reverb2Mod);
    obj->setProperty("reverb2Drip",          p.reverb2Drip);
    obj->setProperty("reverb2Shimmer",       p.reverb2Shimmer);
    obj->setProperty("reverb2Mix",           p.reverb2Mix);
    obj->setProperty("reverb2Ducking",       p.reverb2Ducking);
    obj->setProperty("reverb2DuckReleaseMs", p.reverb2DuckReleaseMs);
    obj->setProperty("reverb2Trails",        p.reverb2Trails);

    obj->setProperty("masterVolumeDb",    p.masterVolumeDb);
    obj->setProperty("presetTrimDb", p.presetTrimDb);
    obj->setProperty("chainEq", p.chainEq.encode());
    obj->setProperty("sceneForwardMs",p.sceneMorph.forwardMs);
    obj->setProperty("sceneReturnMs",p.sceneMorph.returnMs);
    obj->setProperty("scenePedal",p.sceneMorph.pedal);
    for (int i=0;i<16;++i)
        if (!p.instances[i].isVoid()) obj->setProperty("extra"+juce::String(i),p.instances[i]);
    auto* trims = new juce::DynamicObject();
    for (int i = 1; i < RigState::trimCount; ++i)
        if (p.blockTrimDb[i] != 0.f)
            trims->setProperty(ChainTopology::getNodeKey(ChainNodeType(i)), p.blockTrimDb[i]);
    obj->setProperty("blockTrimDb", juce::var(trims));
    obj->setProperty("soloBoostDb",       p.soloBoostDb);
    obj->setProperty("ctrlMacros",        AssignManager::ctrlMacrosToJson(p.ctrlMacros));
    obj->setProperty("assigns",           AssignManager::assignSlotsToJson(p.assigns));

    obj->setProperty("activeSceneIndex",  p.activeSceneIndex);
    juce::Array<juce::var> scenesArr;
    for (const auto& sc : p.scenes)
        scenesArr.add(sc.toJsonVar());
    obj->setProperty("scenes", scenesArr);

    return juce::var(obj);
}

bool PresetManager::fromJsonVar(const juce::var& v, PresetData& out)
{
    auto* obj = v.getDynamicObject();
    if (obj == nullptr)
        return false;

    auto getF = [&](const char* k, float def) -> float { return obj->hasProperty(k) ? static_cast<float>(obj->getProperty(k)) : def; };
    auto getI = [&](const char* k, int def)   -> int   { return obj->hasProperty(k) ? static_cast<int>(obj->getProperty(k)) : def; };
    auto getB = [&](const char* k, bool def)  -> bool  { return obj->hasProperty(k) ? static_cast<bool>(obj->getProperty(k)) : def; };
    auto getS = [&](const char* k) -> juce::String     { return obj->hasProperty(k) ? obj->getProperty(k).toString() : juce::String(); };

    out.name              = getS("name");
    out.isFactory         = getB("isFactory", false);

    out.inputGainDb       = getF("inputGainDb", 0.0f);
    out.hpf80Enabled      = getB("hpf80Enabled", true);
    out.gateEnabled       = getB("gateEnabled", true);
    out.gateThresholdDb   = getF("gateThresholdDb", -52.0f);
    out.gateHoldMs        = getF("gateHoldMs", 60.0f);
    out.gateReleaseMs     = getF("gateReleaseMs", 160.0f);

    out.compEnabled        = getB("compEnabled", false);
    out.compType           = std::clamp(getI("compType", static_cast<int>(CompType::DynaOta)), 0, 3);
    out.compSustain        = getF("compSustain", 0.45f);
    out.compAttackMs       = getF("compAttackMs", 15.0f);
    out.compReleaseMs      = getF("compReleaseMs", 140.0f);
    out.compAutoRelease    = getB("compAutoRelease", true);
    out.compToneDb         = getF("compToneDb", 0.0f);
    out.compBlend          = getF("compBlend", 0.65f);
    out.compLevelDb        = getF("compLevelDb", 0.0f);

    out.fxMode = getI("fxMode", 0);
    out.octaveEnabled = getB("octaveEnabled", false);
    out.octaveDry = getF("octaveDry", 0.85f);
    out.octaveSub = getF("octaveSub", 0.70f);
    out.octaveSub2 = getF("octaveSub2", 0.15f);
    out.octaveTone = getF("octaveTone", 0.45f);
    out.pogEnabled        = getB("pogEnabled", false);
    out.pogDry            = getF("pogDry", 1.0f);
    out.pogSub2Oct         = getF("pogSub2Oct", 0.0f);
    out.pogDetune         = getF("pogDetune", 0.0f);
    out.pogSubOct         = getF("pogSubOct", 0.35f);
    out.pogOctUp          = getF("pogOctUp", 0.55f);
    out.pogOct2Up         = getF("pogOct2Up", 0.25f);
    out.pogToneHz         = getF("pogToneHz", 4500.0f);
    out.pogAttackMs       = getF("pogAttackMs", 0.0f);
    out.pogSwellAll       = getB("pogSwellAll", false);

    out.whammyEnabled     = getB("whammyEnabled", false);
    out.whammyMode        = getI("whammyMode", 0);
    out.whammyPosition    = getF("whammyPosition", 0.0f);
    out.whammyMix         = getF("whammyMix", 1.0f);

    out.wahEnabled        = getB("wahEnabled", false);
    out.wahMode           = std::clamp(getI("wahMode", 0), 0, 1);
    out.wahVoice          = std::clamp(getI("wahVoice", 0), 0, 2);
    out.wahDirectionDown  = getB("wahDirectionDown", false);
    out.wahPosition       = getF("wahPosition", 0.50f);
    out.wahSensitivity    = getF("wahSensitivity", 0.55f);
    out.wahResonance      = getF("wahResonance", 0.55f);
    out.wahRange          = getF("wahRange", 0.65f);
    out.wahMix            = getF("wahMix", 0.85f);
    out.wahAutoEngage     = getB("wahAutoEngage", false);

    out.driveOrderBbFirst = getB("driveOrderBbFirst", true);
    for (int i = 0; i < 2; ++i)
    {
        const auto key = juce::String("od") + juce::String(i+1) + "Nam";
        out.odNam[i].inputDb = getF((key + "InputDb").toRawUTF8(), 0.0f);
        out.odNam[i].outputDb = getF((key + "OutputDb").toRawUTF8(), 0.0f);
        out.odNam[i].bass = getF((key + "Bass").toRawUTF8(), 0.5f);
        out.odNam[i].mid = getF((key + "Mid").toRawUTF8(), 0.5f);
        out.odNam[i].treble = getF((key + "Treble").toRawUTF8(), 0.5f);
        out.odNam[i].eq = getB((key + "Eq").toRawUTF8(), true);
        out.odNam[i].path = getS((key + "Path").toRawUTF8());
    }
    out.od1Model          = std::clamp(getI("od1Model", static_cast<int>(OdModel::Bb)), 0, lastOdModel);
    out.od2Model          = std::clamp(getI("od2Model", static_cast<int>(OdModel::Ts8)), 0, lastOdModel);
    out.ts8Enabled        = getB("ts8Enabled", false);
    out.ts8Drive          = getF("ts8Drive", 0.00f);
    out.ts8Tone           = getF("ts8Tone", 0.50f);
    out.ts8Level          = getF("ts8Level", 1.00f);

    out.bbEnabled         = getB("bbEnabled", true);
    out.bbGain            = getF("bbGain", 0.50f);
    out.bbVolume          = getF("bbVolume", 0.55f);
    out.bbBassDb          = getF("bbBassDb", 0.5f);
    out.bbTrebleDb        = getF("bbTrebleDb", 1.5f);

    out.od1Ts8Drive       = getF("od1Ts8Drive", 0.00f);
    out.od1Ts8Tone        = getF("od1Ts8Tone", 0.50f);
    out.od1Ts8Level       = getF("od1Ts8Level", 1.00f);
    out.od2BbGain         = getF("od2BbGain", 0.50f);
    out.od2BbVolume       = getF("od2BbVolume", 0.55f);
    out.od2BbBassDb       = getF("od2BbBassDb", 0.5f);
    out.od2BbTrebleDb     = getF("od2BbTrebleDb", 1.5f);

    out.ampEnabled        = getB("ampEnabled", true);
    out.ampMode           = getI("ampMode", static_cast<int>(AmpMode::AC30));
    out.namInputDb        = getF("namInputDb", 0.0f);
    out.namOutputDb       = getF("namOutputDb", 0.0f);
    out.namEqEnabled      = getB("namEqEnabled", true);
    out.namReference = getB("namReference", false);
    out.namCalibrated = getB("namCalibrated", false);
    out.namBCalibrated = getB("namBCalibrated", false);
    out.namNormalize      = getB("namNormalize", true);
    out.namBass           = getF("namBass", 0.5f);
    out.namMid            = getF("namMid", 0.5f);
    out.namTreble         = getF("namTreble", 0.5f);
    out.namFilePath       = getS("namFilePath");
    out.ampGain           = getF("ampGain", 0.42f);
    out.ampBass           = getF("ampBass", 0.52f);
    out.ampMid            = getF("ampMid", 0.55f);
    out.ampTreble         = getF("ampTreble", 0.58f);
    out.ampCutOrPresence  = getF("ampCutOrPresence", 0.35f);
    out.ampBright         = getB("ampBright", true);
    out.ampFusionRock     = getB("ampFusionRock", true);
    out.ampFusionMidBoost = getB("ampFusionMidBoost", true);
    out.ampMaster         = getF("ampMaster", 0.65f);

    out.ampBEnabled        = getB("ampBEnabled", false);
    out.ampBMode           = getI("ampBMode", static_cast<int>(AmpMode::Fender));
    out.namBInputDb        = getF("namBInputDb", 0.0f);
    out.namBOutputDb       = getF("namBOutputDb", 0.0f);
    out.namBEqEnabled      = getB("namBEqEnabled", true);
    out.namBNormalize      = getB("namBNormalize", true);
    out.namBBass           = getF("namBBass", 0.5f);
    out.namBMid            = getF("namBMid", 0.5f);
    out.namBTreble         = getF("namBTreble", 0.5f);
    out.namBFilePath       = getS("namBFilePath");
    out.ampBGain           = getF("ampBGain", 0.36f);
    out.ampBBass           = getF("ampBBass", 0.52f);
    out.ampBMid            = getF("ampBMid", 0.50f);
    out.ampBTreble         = getF("ampBTreble", 0.60f);
    out.ampBCutOrPresence  = getF("ampBCutOrPresence", 0.40f);
    out.ampBBright         = getB("ampBBright", true);
    out.ampBFusionRock     = getB("ampBFusionRock", true);
    out.ampBFusionMidBoost = getB("ampBFusionMidBoost", true);
    out.ampBMaster         = getF("ampBMaster", 0.65f);

    out.mergeBalance       = getF("mergeBalance", 0.50f);
    out.mergePanA          = getF("mergePanA", -0.75f);
    out.mergePanB          = getF("mergePanB", +0.75f);
    out.mergeLevelADb      = getF("mergeLevelADb", 0.0f);
    out.mergeLevelBDb      = getF("mergeLevelBDb", 0.0f);
    out.mergePhaseInvertB  = getB("mergePhaseInvertB", false);

    out.cabEnabled        = getB("cabEnabled", true);
    out.cabBEnabled       = getB("cabBEnabled", true);
    out.cabUseCustomIr    = getB("cabUseCustomIr", false);
    out.cabUseCustomIrB   = getB("cabUseCustomIrB", false);
    out.cabIrBlend        = getF("cabIrBlend", 0.50f);
    out.cabIrBPhaseInvert = getB("cabIrBPhaseInvert", false);
    out.cabIrBAlignMs     = getF("cabIrBAlignMs", 0.0f);
    out.cabStereoSpread   = getB("cabStereoSpread", false);
    out.cabLowCutHz       = getF("cabLowCutHz", 80.0f);
    out.cabBLowCutHz       = getF("cabBLowCutHz", out.cabLowCutHz);
    out.cabHighCutHz      = getF("cabHighCutHz", 8500.0f);
    out.cabBHighCutHz      = getF("cabBHighCutHz", out.cabHighCutHz);
    out.cabOutputDb       = getF("cabOutputDb", kDefaultCabOutputDb);
    out.cabBOutputDb       = getF("cabBOutputDb", out.cabOutputDb);
    out.cabIrPath         = getS("cabIrPath");
    out.cabIrBPath        = getS("cabIrBPath");

    out.modEnabled        = getB("modEnabled", false);
    out.modMode           = getI("modMode", static_cast<int>(ModMode::StereoChorus));
    out.modSync           = getB("modSync", false);
    out.modRateHz         = getF("modRateHz", 0.65f);
    out.modSubdiv         = getI("modSubdiv", static_cast<int>(ModSubdivision::Quarter));
    out.modDepth          = getF("modDepth", 0.55f);
    out.modTone           = getF("modTone", 0.60f);
    out.modMix            = getF("modMix", 0.50f);

    out.mod2Enabled       = getB("mod2Enabled", false);
    out.mod2Mode          = std::clamp(getI("mod2Mode", static_cast<int>(ModMode::Phaser)), 0, 4);
    out.mod2Sync          = getB("mod2Sync", false);
    out.mod2RateHz        = getF("mod2RateHz", 0.45f);
    out.mod2Subdiv        = getI("mod2Subdiv", static_cast<int>(ModSubdivision::Quarter));
    out.mod2Depth         = getF("mod2Depth", 0.68f);
    out.mod2Tone          = getF("mod2Tone", 0.55f);
    out.mod2Mix           = getF("mod2Mix", 0.55f);

    out.delayEnabled       = getB("delayEnabled", true);
    out.delayMode          = std::clamp(getI("delayMode", static_cast<int>(DelayMode::DualStereo)), 0, 7);
    out.delaySubdiv        = std::clamp(getI("delaySubdiv", static_cast<int>(DelaySubdivision::Eighth)), 0, 16);
    out.delaySubdivB       = std::clamp(getI("delaySubdivB", static_cast<int>(DelaySubdivision::TwoThirds)), 0, 16);
    out.delaySync = getB("delaySync", out.delaySubdiv != 0);
    out.delayTimeAMs       = std::clamp(getF("delayTimeAMs", 375.0f), 20.0f, 2000.0f);
    out.delayTimeBMs       = std::clamp(getF("delayTimeBMs", 500.0f), 20.0f, 2000.0f);
    out.bpm                = getF("bpm", 74.0f);
    out.delayFeedback      = getF("delayFeedback", 0.42f);
    out.ambientLevel=std::clamp(getF("ambientLevel",1.f),0.f,1.f);
    out.delayMix           = getF("delayMix", 0.30f);
    out.delayMod           = std::clamp(getF("delayMod", 0.28f), 0.0f, 1.0f);
    out.delaySpread        = std::clamp(getF("delaySpread", 0.85f), 0.0f, 1.0f);
    out.delayLowCutHz      = std::clamp(getF("delayLowCutHz", 140.0f), 40.0f, 600.0f);
    out.delayHighCutHz     = std::clamp(getF("delayHighCutHz", 5500.0f), 1500.0f, 16000.0f);
    out.delayDucking       = getF("delayDucking", 0.0f);
    out.delayDuckReleaseMs = std::clamp(getF("delayDuckReleaseMs", 180.0f), 50.0f, 400.0f);
    out.delayTrails        = getB("delayTrails", true);

    out.delay2Enabled       = getB("delay2Enabled", false);
    out.delay2Mode          = std::clamp(getI("delay2Mode", static_cast<int>(DelayMode::Digital)), 0, 7);
    out.delay2Subdiv        = std::clamp(getI("delay2Subdiv", static_cast<int>(DelaySubdivision::Quarter)), 0, 16);
    out.delay2SubdivB       = std::clamp(getI("delay2SubdivB", static_cast<int>(DelaySubdivision::EighthDot)), 0, 16);
    out.delay2Sync = getB("delay2Sync", out.delay2Subdiv != 0);
    out.delay2TimeAMs       = std::clamp(getF("delay2TimeAMs", 500.0f), 20.0f, 2000.0f);
    out.delay2TimeBMs       = std::clamp(getF("delay2TimeBMs", 375.0f), 20.0f, 2000.0f);
    out.delay2Feedback      = getF("delay2Feedback", 0.36f);
    out.delay2Mix           = getF("delay2Mix", 0.26f);
    out.delay2Mod           = std::clamp(getF("delay2Mod", 0.25f), 0.0f, 1.0f);
    out.delay2Spread        = std::clamp(getF("delay2Spread", 0.85f), 0.0f, 1.0f);
    out.delay2LowCutHz      = std::clamp(getF("delay2LowCutHz", 140.0f), 40.0f, 600.0f);
    out.delay2HighCutHz     = std::clamp(getF("delay2HighCutHz", 5500.0f), 1500.0f, 16000.0f);
    out.delay2Ducking       = getF("delay2Ducking", 0.0f);
    out.delay2DuckReleaseMs = std::clamp(getF("delay2DuckReleaseMs", 180.0f), 50.0f, 400.0f);
    out.delay2Trails        = getB("delay2Trails", true);

    out.reverbEnabled       = getB("reverbEnabled", true);
    out.codex = decodeCodex(obj->getProperty("codex"));
    out.hex = HexSettings::decode(obj->getProperty("hex"));
    out.shimmer = decodeShimmer(obj->getProperty("shimmer"));
    out.codex2 = decodeCodex(obj->getProperty("codex2"));
    out.hex2 = HexSettings::decode(obj->getProperty("hex2"));
    out.shimmer2 = decodeShimmer(obj->getProperty("shimmer2"));
    out.reverbMode          = std::clamp(getI("reverbMode", static_cast<int>(ReverbMode::Hall)), 0, lastReverbMode);
    out.reverbPreDelayMs    = std::clamp(getF("reverbPreDelayMs", 28.0f), 0.0f, 250.0f);
    out.reverbDecay         = getF("reverbDecay", 0.58f);
    out.reverbTone          = getF("reverbTone", 0.55f);
    out.reverbMod           = std::clamp(getF("reverbMod", 0.35f), 0.0f, 1.0f);
    out.reverbDrip          = std::clamp(getF("reverbDrip", 0.48f), 0.0f, 1.0f);
    out.reverbShimmer       = getF("reverbShimmer", 0.35f);
    out.reverbMix           = getF("reverbMix", 0.34f);
    out.reverbDucking       = getF("reverbDucking", 0.0f);
    out.reverbDuckReleaseMs = std::clamp(getF("reverbDuckReleaseMs", 180.0f), 50.0f, 400.0f);
    out.reverbTrails        = getB("reverbTrails", true);

    out.reverb2Enabled       = getB("reverb2Enabled", false);
    out.reverb2Mode          = std::clamp(getI("reverb2Mode", static_cast<int>(ReverbMode::Cloud)), 0, lastReverbMode);
    out.reverb2PreDelayMs    = std::clamp(getF("reverb2PreDelayMs", 35.0f), 0.0f, 250.0f);
    out.reverb2Decay         = getF("reverb2Decay", 0.75f);
    out.reverb2Tone          = getF("reverb2Tone", 0.58f);
    out.reverb2Mod           = std::clamp(getF("reverb2Mod", 0.40f), 0.0f, 1.0f);
    out.reverb2Drip          = std::clamp(getF("reverb2Drip", 0.48f), 0.0f, 1.0f);
    out.reverb2Shimmer       = getF("reverb2Shimmer", 0.30f);
    out.reverb2Mix           = getF("reverb2Mix", 0.38f);
    out.reverb2Ducking       = getF("reverb2Ducking", 0.0f);
    out.reverb2DuckReleaseMs = std::clamp(getF("reverb2DuckReleaseMs", 180.0f), 50.0f, 400.0f);
    out.reverb2Trails        = getB("reverb2Trails", true);

    out.masterVolumeDb    = kLockedMasterVolumeDb;
    out.presetTrimDb = std::clamp(getF("presetTrimDb", 0.f), -12.f, 6.f);
    out.blockTrimDb.fill(0.f);
    out.chainEq = ChainEqSettings::decode(obj->getProperty("chainEq"));
    out.sceneMorph.forwardMs=std::clamp(getI("sceneForwardMs",0),0,15000);
    out.sceneMorph.returnMs=std::clamp(getI("sceneReturnMs",0),0,15000);
    out.sceneMorph.pedal=getB("scenePedal",false);
    for (int i=0;i<16;++i) out.instances[i]=obj->getProperty("extra"+juce::String(i));
    if (auto* trims = obj->getProperty("blockTrimDb").getDynamicObject())
        for (int i = 1; i < RigState::trimCount; ++i)
        {
            const float value = float(trims->getProperty(ChainTopology::getNodeKey(ChainNodeType(i))));
            if (std::isfinite(value)) out.blockTrimDb[i] = std::clamp(value, -12.f, 6.f);
        }
    out.soloBoostDb       = getF("soloBoostDb", 0.0f);

    if (obj->hasProperty("chainTopology") && ChainTopology::fromJsonVar(obj->getProperty("chainTopology"), out.chainTopology))
    {
        // Loaded saved modular chain topology!
    }
    else
    {
        out.chainTopology = ChainTopology::makeDefaultSeries(out.driveOrderBbFirst);
    }

    if (obj->hasProperty("ctrlMacros"))
        AssignManager::ctrlMacrosFromJson(obj->getProperty("ctrlMacros"), out.ctrlMacros);
    else
        out.ctrlMacros = AssignManager::makeDefaultCtrlMacros();

    if (obj->hasProperty("assigns"))
        AssignManager::assignSlotsFromJson(obj->getProperty("assigns"), out.assigns);
    else
        out.assigns.clear();

    out.activeSceneIndex = std::clamp(getI("activeSceneIndex", 0), 0, SceneSnapshot::kNumScenes - 1);
    for (auto& sc : out.scenes) sc.configured = false;
    if (obj->hasProperty("scenes"))
    {
        if (auto* arr = obj->getProperty("scenes").getArray())
        {
            const int cnt = std::min(static_cast<int>(arr->size()), SceneSnapshot::kNumScenes);
            for (int i = 0; i < cnt; ++i)
            {
                auto& sc = out.scenes[static_cast<size_t>(i)];
                if (SceneSnapshot::fromJsonVar((*arr)[i], sc))
                {
                    if (!(*arr)[i].hasProperty("modSync")) sc.modSync = out.modSync;
                    if (!(*arr)[i].hasProperty("modRateHz")) sc.modRateHz = out.modRateHz;
                    if (!(*arr)[i].hasProperty("modSubdiv")) sc.modSubdiv = out.modSubdiv;
                    if (!(*arr)[i].hasProperty("mod2Sync")) sc.mod2Sync = out.mod2Sync;
                    if (!(*arr)[i].hasProperty("mod2RateHz")) sc.mod2RateHz = out.mod2RateHz;
                    if (!(*arr)[i].hasProperty("mod2Subdiv")) sc.mod2Subdiv = out.mod2Subdiv;
                    if (!(*arr)[i].hasProperty("delayTimeAMs")) sc.delayTimeAMs = out.delayTimeAMs;
                    if (!(*arr)[i].hasProperty("delayTimeBMs")) sc.delayTimeBMs = out.delayTimeBMs;
                    if (!(*arr)[i].hasProperty("delay2TimeAMs")) sc.delay2TimeAMs = out.delay2TimeAMs;
                    if (!(*arr)[i].hasProperty("delay2TimeBMs")) sc.delay2TimeBMs = out.delay2TimeBMs;
                    if (!(*arr)[i].hasProperty("codex")) sc.codex = out.codex;
                    if (!(*arr)[i].hasProperty("hex")) sc.hex = out.hex;
                    if (!(*arr)[i].hasProperty("shimmer")) sc.shimmer = out.shimmer;
                    if (!(*arr)[i].hasProperty("codex2")) sc.codex2 = out.codex2;
                    if (!(*arr)[i].hasProperty("hex2")) sc.hex2 = out.hex2;
                    if (!(*arr)[i].hasProperty("shimmer2")) sc.shimmer2 = out.shimmer2;
                    if (!(*arr)[i].hasProperty("reverb2Shimmer")) sc.reverb2Shimmer = out.reverb2Shimmer;
                    if (!(*arr)[i].hasProperty("reverbPreDelayMs")) sc.reverbPreDelayMs = out.reverbPreDelayMs;
                    if (!(*arr)[i].hasProperty("reverbMod")) sc.reverbMod = out.reverbMod;
                    if (!(*arr)[i].hasProperty("reverbDuckReleaseMs")) sc.reverbDuckReleaseMs = out.reverbDuckReleaseMs;
                    if (!(*arr)[i].hasProperty("reverbTrails")) sc.reverbTrails = out.reverbTrails;
                    if (!(*arr)[i].hasProperty("reverb2PreDelayMs")) sc.reverb2PreDelayMs = out.reverb2PreDelayMs;
                    if (!(*arr)[i].hasProperty("reverb2Tone")) sc.reverb2Tone = out.reverb2Tone;
                    if (!(*arr)[i].hasProperty("reverb2Mod")) sc.reverb2Mod = out.reverb2Mod;
                    if (!(*arr)[i].hasProperty("reverb2Ducking")) sc.reverb2Ducking = out.reverb2Ducking;
                    if (!(*arr)[i].hasProperty("reverb2DuckReleaseMs")) sc.reverb2DuckReleaseMs = out.reverb2DuckReleaseMs;
                    if (!(*arr)[i].hasProperty("reverb2Trails")) sc.reverb2Trails = out.reverb2Trails;
                }
            }
        }
    }
    out.ensureDefaultScenesPopulated();
    return true;
}

} // namespace worship
