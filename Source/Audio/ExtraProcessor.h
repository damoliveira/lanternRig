#pragma once
#include "Audio/CabRouting.h"
#include "Audio/AssetLibraryManager.h"
#include "DSP/AmpSection.h"
#include "DSP/CabSection.h"
#include "DSP/DriveSection.h"
#include "DSP/ChainEq.h"
#include "DSP/AutoSwell.h"
#include "DSP/InputSection.h"
#include "DSP/ParallelCompressor.h"
#include "DSP/PitchSection.h"
#include "DSP/WahSection.h"
#include "DSP/StereoDelay.h"
#include "DSP/StereoModulation.h"
#include "DSP/StereoReverb.h"

namespace worship
{
// Construct and retire on the message thread. Only the chosen effect owns buffers.
class ExtraProcessor
{
    using N = ChainNodeType;
public:
    const N type;
    const std::shared_ptr<RigState> params;
    std::unique_ptr<ChainEq> eq;
    AutoSwell swell;
    std::unique_ptr<AmpSection> amp;
    std::unique_ptr<CabSection> cab;
    ExtraProcessor(N t, std::shared_ptr<RigState> s) : type(t), params(std::move(s))
    {
        switch (type)
        {
            case N::Delay: delay = std::make_unique<StereoDelay>(false); break;
            case N::Reverb: reverb = std::make_unique<StereoReverb>(false); break;
            case N::Mod: mod = std::make_unique<StereoModulation>(false); break;
            case N::Gate: gate = std::make_unique<InputSection>(); break;
            case N::Comp: comp = std::make_unique<ParallelCompressor>(); break;
            case N::Pog: pitch = std::make_unique<PitchSection>(); break;
            case N::Wah: wah = std::make_unique<WahSection>(); break;
            case N::Bb: drive = std::make_unique<DriveSection>(); amp = std::make_unique<AmpSection>(); break;
            case N::AmpA: amp = std::make_unique<AmpSection>(); break;
            case N::CabA: cab = std::make_unique<CabSection>(); break;
            case N::Eq: eq = std::make_unique<ChainEq>(); break;
            default: break;
        }
    }
    void prepare(double sr,int capacity,int host)
    {
        if (delay) delay->prepare(sr,capacity);
        if (reverb) reverb->prepare(sr,capacity);
        if (mod) mod->prepare(sr,capacity);
        if (gate) gate->prepare(sr,capacity);
        if (comp) comp->prepare(sr,capacity);
        if (pitch) pitch->prepare(sr,capacity);
        if (wah) wah->prepare(sr,capacity);
        if (drive) drive->prepare(sr,capacity);
        if (amp) amp->prepare(sr,capacity);
        if (cab) cab->prepare(sr,host);
        if (eq) eq->prepare(sr);
        if (type==N::Swell) swell.prepare(sr);
        boost.reset(sr,.015);
        params->sampleRate = sr;
        if ((amp || cab) && params->instanceAsset.isNotEmpty())
        {
            const auto asset = AssetLibrary::resolveAssetPath(params->instanceAsset,cab ? AssetType::IR : AssetType::Model,true);
            if (asset.exists) load(asset.file);
        }
    }
    void load(const juce::File& f)
    {
        if (amp) amp->loadNamFileAsync(f);
        if (cab) cab->loadIrFile(f);
    }
    void process(float* l,float* r,bool& stereo,CabRoute& route,const float* di,int n,const RigState& global,AmbientHold* smartGain=nullptr) noexcept
    {
        auto& s = *params;
        s.bpm.store(global.bpm.load(),std::memory_order_relaxed);
        if (eq) { eq->process(l,stereo ? r : nullptr,n,s.chainEq); return; }
        if (type==N::Swell)
        {
            swell.process(l,stereo ? r : nullptr,n,s.instanceOn,s.swellAttack,s.swellRelease,
                          s.swellSensitivity,s.swellCurve);
            return;
        }
        if (delay || mod || reverb)
        {
            if (!stereo) juce::FloatVectorOperations::copy(r,l,n);
            stereo = true;
            if (delay) delay->processStereo(l,r,n,s,di,smartGain);
            if (reverb) reverb->processStereo(l,r,n,s,di,smartGain);
            if (mod) mod->processStereo(l,r,n,s);
            return;
        }
        if (type==N::SoloBoost)
        {
            boost.setTargetValue(s.instanceOn ? juce::Decibels::decibelsToGain(s.soloBoostDb.load()) : 1.f);
            for (int i=0;i<n;++i)
            {
                const float g = boost.getNextValue();
                l[i]*=g;
                if (stereo) r[i]*=g;
            }
            return;
        }
        if (cab)
        {
            s.cabAutoBypassed = route.fullRig;
            if (route.fullRig) { cab->skipSlot(false); return; }
        }
        if (stereo)
        {
            if (!s.instanceOn) return;
            for (int i=0;i<n;++i) l[i]=.5f*(l[i]+r[i]);
            stereo=false;
        }
        if (amp)
        {
            s.inputChannel = global.inputChannel.load();
            for (int i=0;i<2;++i) s.namInterfaceDbu[i] = global.namInterfaceDbu[i].load();
        }
        switch (type)
        {
            case N::Gate: gate->processNoiseGate(l,di,n,s); break;
            case N::Comp: comp->process(l,n,s); break;
            case N::Pog:
                pitch->processPog(l,n,s);
                pitch->processOctave(l,n,s);
                pitch->processWhammy(l,n,s);
                break;
            case N::Wah: wah->process(l,di,n,s); break;
            case N::Bb:
                s.audioQualityMode=global.audioQualityMode.load(std::memory_order_relaxed);
                s.autoProtectTripped=global.autoProtectTripped.load(std::memory_order_relaxed);
                if (s.od1Model==int(OdModel::Nam)) amp->processOd(l,n,s,0,s.bbEnabled.load());
                else drive->processSingleBb(l,n,s);
                break;
            case N::AmpA:
                amp->process(l,n,s);
                route.visitAmp(s.ampEnabled && (amp->isNamCurrentlyActive() || amp->isDspAmpCurrentlyActive()),amp->isFullRigActive());
                break;
            case N::CabA:
                cab->beginBlock();
                cab->processSlot(false,l,n,s);
                break;
            default: break;
        }
    }
private:
    juce::SmoothedValue<float> boost {1.f};
    std::unique_ptr<StereoDelay> delay;
    std::unique_ptr<StereoReverb> reverb;
    std::unique_ptr<StereoModulation> mod;
    std::unique_ptr<InputSection> gate;
    std::unique_ptr<ParallelCompressor> comp;
    std::unique_ptr<PitchSection> pitch;
    std::unique_ptr<WahSection> wah;
    std::unique_ptr<DriveSection> drive;
};
}
