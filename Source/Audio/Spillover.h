#pragma once
#include "Audio/ExtraProcessor.h"

namespace worship
{
// Owned by the message thread. A published graph borrows one bank. A retired
// bank stays alive until the audio thread acknowledges both graph and tail.
class AmbienceBank
{
    using N=ChainNodeType;
public:
    std::shared_ptr<StereoDelay> delay, delay2;
    std::shared_ptr<StereoReverb> reverb, reverb2;
    std::atomic<bool> inTail {false};
    std::atomic<bool> frozen {false};
    RigState saved;
    ChainTopology graph;
    int firstStage=0, cost=0;
    uint64_t chosen=0;
    float trim=1.f;
    bool hasDelay=false;

    // Construct fresh delay lines only for unpinned primary slots.
    void prepare(double sr,int capacity,AmbienceBank* old=nullptr,uint64_t pinned=0)
    {
        auto init=[&](auto& ptr,N n,bool second,auto member)
        {
            if (old && (pinned & (1ull<<int(n)))) { ptr=old->*member; return; }
            using Engine=typename std::decay_t<decltype(ptr)>::element_type;
            ptr=std::make_shared<Engine>(second);
            ptr->prepare(sr,capacity);
        };
        init(delay,N::Delay,false,&AmbienceBank::delay);
        init(delay2,N::Delay2,true,&AmbienceBank::delay2);
        init(reverb,N::Reverb,false,&AmbienceBank::reverb);
        init(reverb2,N::Reverb2,true,&AmbienceBank::reverb2);
    }
    RigState& controls(RigState& live) noexcept
    {
        return frozen.load(std::memory_order_acquire) ? saved : live;
    }

    void seal(const RigState& live,const ChainTopology& route,uint64_t pinned,
              const std::array<std::shared_ptr<ExtraProcessor>,16>& processors)
    {
        graph=route;
        saved.bpm=live.bpm.load();
        saved.autoProtectTripped=live.autoProtectTripped.load();
        saved.delayEnabled=live.delayEnabled.load();
        saved.delayTrails=live.delayTrails.load();
        saved.delayMode=live.delayMode.load();
        saved.delaySync=live.delaySync.load();
        saved.delaySubdiv=live.delaySubdiv.load();
        saved.delaySubdivB=live.delaySubdivB.load();
        saved.delayTimeAMs=live.delayTimeAMs.load();
        saved.delayTimeBMs=live.delayTimeBMs.load();
        saved.delayFeedback=live.delayFeedback.load();
        saved.delayMix=live.delayMix.load();
        saved.delayMod=live.delayMod.load();
        saved.delaySpread=live.delaySpread.load();
        saved.delayLowCutHz=live.delayLowCutHz.load();
        saved.delayHighCutHz=live.delayHighCutHz.load();
        saved.delayDucking=live.delayDucking.load();
        saved.delayDuckReleaseMs=live.delayDuckReleaseMs.load();
        saved.delay2Enabled=live.delay2Enabled.load();
        saved.delay2Trails=live.delay2Trails.load();
        saved.delay2Mode=live.delay2Mode.load();
        saved.delay2Sync=live.delay2Sync.load();
        saved.delay2Subdiv=live.delay2Subdiv.load();
        saved.delay2SubdivB=live.delay2SubdivB.load();
        saved.delay2TimeAMs=live.delay2TimeAMs.load();
        saved.delay2TimeBMs=live.delay2TimeBMs.load();
        saved.delay2Feedback=live.delay2Feedback.load();
        saved.delay2Mix=live.delay2Mix.load();
        saved.delay2Mod=live.delay2Mod.load();
        saved.delay2Spread=live.delay2Spread.load();
        saved.delay2LowCutHz=live.delay2LowCutHz.load();
        saved.delay2HighCutHz=live.delay2HighCutHz.load();
        saved.delay2Ducking=live.delay2Ducking.load();
        saved.delay2DuckReleaseMs=live.delay2DuckReleaseMs.load();
        saved.reverbEnabled=live.reverbEnabled.load();
        saved.reverbTrails=live.reverbTrails.load();
        saved.reverbMode=live.reverbMode.load();
        saved.reverbPreDelayMs=live.reverbPreDelayMs.load();
        saved.reverbDecay=live.reverbDecay.load();
        saved.reverbTone=live.reverbTone.load();
        saved.reverbMod=live.reverbMod.load();
        saved.reverbDrip=live.reverbDrip.load();
        saved.reverbShimmer=live.reverbShimmer.load();
        saved.reverbMix=live.reverbMix.load();
        saved.reverbDucking=live.reverbDucking.load();
        saved.reverbDuckReleaseMs=live.reverbDuckReleaseMs.load();
        saved.reverb2Enabled=live.reverb2Enabled.load();
        saved.reverb2Trails=live.reverb2Trails.load();
        saved.reverb2Mode=live.reverb2Mode.load();
        saved.reverb2PreDelayMs=live.reverb2PreDelayMs.load();
        saved.reverb2Decay=live.reverb2Decay.load();
        saved.reverb2Tone=live.reverb2Tone.load();
        saved.reverb2Mod=live.reverb2Mod.load();
        saved.reverb2Drip=live.reverb2Drip.load();
        saved.reverb2Shimmer=live.reverb2Shimmer.load();
        saved.reverb2Mix=live.reverb2Mix.load();
        saved.reverb2Ducking=live.reverb2Ducking.load();
        saved.reverb2DuckReleaseMs=live.reverb2DuckReleaseMs.load();
        saved.hex.set(live.hex.read());
        saved.hex2.set(live.hex2.read());
        saved.codex.set(live.codex.read());
        saved.codex2.set(live.codex2.read());
        saved.shimmer.set(live.shimmer.read());
        saved.shimmer2.set(live.shimmer2.read());
        trim=live.ambientLevel.load()*juce::Decibels::decibelsToGain(live.outputTrim(live.matchActiveMask.load()));
        // A terminal ambience suffix can run on silence without duplicating
        // amps, dry guitar, or a pinned processor. Budget entire split stages.
        firstStage=graph.stageCount;
        while (firstStage>0)
        {
            const auto& stage=graph.stages[firstStage-1];
            int count=0;
            uint64_t candidates=0;
            bool includesDelay=false;
            auto inspect=[&](const auto& nodes,int length)
            {
                for (int i=0;i<length;++i)
                {
                    const auto id=nodes[i], kind=graph.kind(id);
                    const bool echo=kind==N::Delay || kind==N::Delay2;
                    if (!echo && kind!=N::Reverb && kind!=N::Reverb2) return false;
                    if (pinned & (1ull<<int(id))) continue;
                    const RigState* s=&saved;
                    if (isExtra(id))
                    {
                        auto& p=processors[extraIndex(id)];
                        if (!p || p->type!=kind) return false;
                        s=p->params.get();
                    }
                    const bool trails=echo ? (kind==N::Delay ? s->delayTrails.load() : s->delay2Trails.load())
                        : (kind==N::Reverb ? s->reverbTrails.load() : s->reverb2Trails.load());
                    if (!trails) continue;
                    candidates|=1ull<<int(id);
                    includesDelay |= echo;
                    ++count;
                }
                return true;
            };
            if (!inspect(stage.topNodes,stage.topCount)
                || (stage.isParallel && !inspect(stage.bottomNodes,stage.bottomCount))
                || cost+count>4) break;
            --firstStage;
            cost+=count;
            chosen |= candidates;
            hasDelay |= includesDelay;
        }
        for (int i=0;i<16;++i)
            if (chosen & (1ull<<(int(N::Extra)+i))) extras[i]=processors[i];
        frozen.store(true,std::memory_order_release);
    }

    // One independent pass through the previous effects. The input is always
    // silence, but echoes may still feed the reverb behind them.
    void render(float* l,float* r,float* bl,float* br,int n) noexcept
    {
        using V=juce::FloatVectorOperations;
        V::clear(l,n);
        V::clear(r,n);
        auto lane=[&](const auto& nodes,int length,float* x,float* y)
        {
            for (int i=0;i<length;++i)
            {
                const auto id=nodes[i];
                if (!(chosen & (1ull<<int(id)))) continue;
                switch (id)
                {
                    case N::Delay: delay->processStereo(x,y,n,saved); break;
                    case N::Delay2: delay2->processStereo(x,y,n,saved); break;
                    case N::Reverb: reverb->processStereo(x,y,n,saved); break;
                    case N::Reverb2: reverb2->processStereo(x,y,n,saved); break;
                    default:
                    {
                        auto& extra=*extras[extraIndex(id)];
                        bool stereo=true;
                        CabRoute unused;
                        extra.params->reverbFreeze=false;
                        extra.process(x,y,stereo,unused,nullptr,n,saved);
                        break;
                    }
                }
            }
        };
        for (int i=firstStage;i<graph.stageCount;++i)
        {
            const auto& stage=graph.stages[i];
            if (stage.isParallel) { V::copy(bl,l,n); V::copy(br,r,n); }
            lane(stage.topNodes,stage.topCount,l,r);
            if (!stage.isParallel) continue;
            lane(stage.bottomNodes,stage.bottomCount,bl,br);
            const auto& m=stage.merge;
            const float angle=juce::MathConstants<float>::halfPi*std::clamp(m.balance,0.f,1.f);
            const float a=std::cos(angle)*juce::Decibels::decibelsToGain(std::clamp(m.levelTopDb,-24.f,12.f));
            const float b=std::sin(angle)*juce::Decibels::decibelsToGain(std::clamp(m.levelBottomDb,-24.f,12.f))*(m.phaseInvertBottom?-1.f:1.f);
            auto pan=[](float p){return (std::clamp(p,-1.f,1.f)+1)*juce::MathConstants<float>::pi*.25f;};
            constexpr float root2=1.41421356f;
            V::multiply(l,root2*a*std::cos(pan(m.panTop)),n);
            V::multiply(r,root2*a*std::sin(pan(m.panTop)),n);
            V::addWithMultiply(l,bl,root2*b*std::cos(pan(m.panBottom)),n);
            V::addWithMultiply(r,br,root2*b*std::sin(pan(m.panBottom)),n);
        }
    }
private:
    std::array<std::shared_ptr<ExtraProcessor>,16> extras;
};

// Audio-thread player. Only the immediately preceding patch may render.
// No heap allocation, waiting or destruction on the audio thread.
class Spillover
{
public:
    void prepare(double sr,int capacity)
    {
        reset();
        rate=sr;
        scratch.setSize(4,capacity);
    }
    void reset() noexcept
    {
        if (tail) tail->inTail.store(false,std::memory_order_release);
        tail=nullptr;
        age=quiet=limit=0;
        active.store(false,std::memory_order_relaxed);
    }
    void begin(AmbienceBank* previous,float cpu,bool protect) noexcept
    {
        reset();
        if (!previous || !previous->frozen.load(std::memory_order_acquire)
            || !previous->cost || protect || cpu>=70.f) return;
        tail=previous;
        tail->inTail.store(true,std::memory_order_release);
        limit=int(rate*12);
        release=int(rate*.6);
        active.store(true,std::memory_order_relaxed);
    }
    void mix(float* l,float* r,int n,float cpu,bool protect,float muteFrom=1,float muteTo=1,const float* smartGain=nullptr) noexcept
    {
        if (!tail || n<=0) return;
        if ((protect || cpu>=82.f) && limit-age>release)
        {
            release=std::max(1,int(rate*.025));
            limit=age+release;
        }
        const int count=std::min(n,limit-age);
        auto* x=scratch.getWritePointer(0);
        auto* y=scratch.getWritePointer(1);
        tail->render(x,y,scratch.getWritePointer(2),scratch.getWritePointer(3),count);
        const float attack=1.f/float(.004*rate);
        const float muteStep=(muteTo-muteFrom)/float(n);
        for (int i=0;i<count;++i)
        {
            if (!std::isfinite(x[i]) || !std::isfinite(y[i])) { reset(); return; }
            const float env=std::min({1.f,(age+1)*attack,float(limit-age)/release});
            const float gain=tail->trim*env*(smartGain ? smartGain[i] : 1.f)*(muteFrom+(i+1)*muteStep);
            l[i]+=gain*x[i];
            r[i]+=gain*y[i];
            quiet=std::max(std::abs(x[i]),std::abs(y[i]))<.00003162f ? quiet+1 : 0;
            ++age;
        }
        // Whole notes at 40 BPM can be six seconds apart.
        if (age>=limit || quiet>int(rate*(tail->hasDelay ? 6.1 : .75))) reset();
    }
    std::atomic<bool> active {false};
private:
    AmbienceBank* tail=nullptr;
    juce::AudioBuffer<float> scratch;
    double rate=48000;
    int age=0,quiet=0,limit=0,release=1;
};
}
