#pragma once
#include "Audio/HexSettings.h"
#include <vector>
#include "DSP/HexPitch.h"

namespace worship
{
// Eight modulated feedback paths with orthogonal mixing. All memory is
// allocated at device preparation. Reset invalidates history in constant time.
class HexTank
{
    using H=HexSettings;
    struct Line
    {
        std::vector<float> data;
        int mask=0,pos=0,valid=0;
        void prepare(int samples)
        {
            data.resize(size_t(juce::nextPowerOfTwo(samples+4)));
            mask=int(data.size())-1;
            pos=valid=0;
        }
        float tap(float delay) const noexcept
        {
            int n=int(delay);
            if (n>valid) return 0.f;
            float a=data[size_t((pos-n)&mask)];
            const float b=n<valid ? data[size_t((pos-n-1)&mask)] : 0.f;
            return a+(delay-n)*(b-a);
        }
        void push(float x) noexcept
        {
            data[size_t(pos)]=x;
            pos=(pos+1)&mask;
            valid=std::min(valid+1,mask);
        }
    };
    std::array<Line,8> lines;
    std::array<Line,2> input;
    std::array<Line,6> scatter;
    std::array<float,8> low{},phase{},gain{},lowGain{},highGain{};
    std::array<float,H::Count> p{};
    HexSettings target;
    std::array<HexPitch,2> voices;
    std::array<bool,2> active{};
    float sr=48000,alpha=0,split=0,toneCoeff=0,toneTarget=0;
    bool fresh=true;
    std::array<float,2> hpState{},lpState{},coeff{},goal{},enabled{};
    float solo=0,mono=0;
    float driftPhase=0, motionPhase=0;
    float detector=0, duckEnvelope=0, compressionEnv=0, swellDepth=0;
    float attack=0, release=0, threshold=0, trigger=0, swellReturn=0;
    float quick=0, recovery=0, duckLevel=1;
    int swellHold=0;
    bool armed=true;

    // Listen before pre-delay. A held note triggers a single swell, not a
    // repeated gate. Both channels share the same gain and feedback stays live.
    float dynamics(float inputPeak,float wetPeak,float freeze) noexcept
    {
        detector+= (inputPeak>detector ? quick : recovery)*(inputPeak-detector);
        const float over=std::max(0.f,detector-threshold);
        const float reduction=over/(over+threshold);
        duckEnvelope+=(reduction>duckEnvelope ? attack : release)*(reduction-duckEnvelope);
        duckLevel=1.f-.94f*p[H::Duck]*duckEnvelope*(1.f-freeze);
        if(detector<trigger*.45f) armed=true;
        if(armed && detector>trigger)
        {
            armed=false;
            swellHold=int(sr*.018f);
        }
        if(swellHold>0)
        {
            --swellHold;
            swellDepth+=quick*(1.f-swellDepth);
        }
        else swellDepth-=swellReturn*swellDepth;
        compressionEnv+=(wetPeak>compressionEnv ? quick : recovery)*(wetPeak-compressionEnv);
        const float compression=1.f/(1.f+4.f*p[H::Compression]*std::max(0.f,compressionEnv-.12f));
        return compression*(1.f-p[H::Swell]*swellDepth*(1.f-freeze));
    }
    std::array<Line,2> textureHistory;
    struct GrainHead { float offset=1, age=0; };
    std::array<GrainHead,2> heads{};
    unsigned grainSeed=1;
    float blendPhase=1;

    // Two overlapping stereo grains. Move the silent head only at a window edge.
    void granulate(float& left,float& right) noexcept
    {
        const float mix=p[H::Grain];
        if(mix<1.e-5f)
        {
            if(textureHistory[0].valid)
            {
                for(auto& line:textureHistory) line.valid=0;
                heads={};
                blendPhase=1;
            }
            return;
        }
        if(blendPhase>=1.f)
        {
            blendPhase-=1.f;
            heads[0]=heads[1];
            grainSeed=grainSeed*1664525u+1013904223u;
            const float random=float(grainSeed>>8)/16777216.f;
            heads[1]={1.f+sr*(.008f+.12f*p[H::Scatter]*random),0};
        }
        const float fade=blendPhase*blendPhase*(3.f-2.f*blendPhase);
        auto render=[&](Line& line,float x)
        {
            line.push(x);
            auto read=[&](const GrainHead& head)
            {
                const float forward=line.tap(head.offset);
                const float backward=line.tap(head.offset+2.f*head.age);
                return forward+p[H::Reverse]*(backward-forward);
            };
            const float grain=read(heads[0])*(1.f-fade)+read(heads[1])*fade;
            return x+mix*(grain-x);
        };
        left=render(textureHistory[0],left);
        right=render(textureHistory[1],right);
        for(auto& head:heads) head.age+=1.f;
        blendPhase+=2.f/(sr*(.02f+.10f*p[H::Span]));
    }
    static float wave(float t) noexcept
    {
        const float u=4*std::abs(t-.5f)-1;
        return u*(1.5f-.5f*u*u);
    }
    int audition=0;
    static constexpr float lengths[8]={.0311f,.0367f,.0419f,.0473f,.0539f,.0593f,.0661f,.0731f};

public:
    void prepare(double rate)
    {
        sr=float(rate);
        quick=1.f-std::exp(-1.f/(.003f*sr));
        recovery=1.f-std::exp(-1.f/(.065f*sr));
        for(auto& voice:voices) voice.prepare(sr);
        alpha=1.f-std::exp(-1.f/(sr*.025f));
        split=1.f-std::exp(-6.2831853f*900.f/sr);
        for(auto& l:lines) l.prepare(int(sr*.12f));
        for(auto& l:input) l.prepare(int(sr*.24f));
        for(auto& l:scatter) l.prepare(int(sr*.02f));
        for(auto& line:textureHistory) line.prepare(int(sr*.38f));
        reset();
    }
    void reset() noexcept
    {
        for(auto& l:lines) l.valid=0;
        for(auto& l:input) l.valid=0;
        for(auto& l:scatter) l.valid=0;
        low.fill(0);
        active.fill(false);
        for(auto& voice:voices) voice.reset();
        hpState.fill(0);
        lpState.fill(0);
        solo=mono=0;
        driftPhase=motionPhase=0;
        detector=duckEnvelope=compressionEnv=swellDepth=0;
        duckLevel=1;
        armed=true;
        swellHold=0;
        for(auto& line:textureHistory) line.valid=0;
        heads={};
        blendPhase=1;
        grainSeed=1;
        audition=0;
        for(size_t i=0;i<8;++i) phase[i]=float(i)*.125f;
        fresh=true;
    }
    float soloGain() const noexcept { return solo; }
    float duckGain() const noexcept { return duckLevel; }
    void setTargets(H s,float decay,float tone,int listen=0) noexcept
    {
        target=s;
        attack=1.f-std::exp(-1000.f/(sr*H::attackMs(s.values[H::Attack])));
        release=1.f-std::exp(-1000.f/(sr*H::releaseMs(s.values[H::Release])));
        threshold=juce::Decibels::decibelsToGain(H::thresholdDb(s.values[H::Threshold]));
        trigger=juce::Decibels::decibelsToGain(-12.f-48.f*s.values[H::Sensitivity]);
        swellReturn=1.f-std::exp(-1.f/(sr*(.04f+.76f*s.values[H::Swell])));
        for(size_t j=0;j<2;++j)
        {
            size_t k=j ? H::PitchB:H::PitchA;
            voices[j].tune(s.values[k],s.values[k+3]);
        }
        audition=listen;
        // Trapezoidal one-pole filters, outside the feedback paths.
        for (size_t j=0;j<2;++j)
        {
            const float amount=s.values[H::LowCut+j];
            const float hz=j==0 ? 120.f+880.f*amount : 20000.f-18500.f*amount;
            const float k=std::tan(3.14159265f*std::min(.47f,hz/sr));
            goal[j]=k/(1.f+k);
            if (fresh) { coeff[j]=goal[j]; enabled[j]=amount>0 ? 1.f:0.f; }
        }
        toneTarget=1.f-std::exp(-6.2831853f*(1600.f+13400.f*tone*tone)/sr);
        const float size=.45f+s.values[H::Size];
        const float rt=(.4f+21.f*decay*decay)*(1.f+2.f*s.values[H::Sustain]);
        const float bass=.4f+1.2f*s.values[H::Bass];
        const float treble=.18f+.92f*s.values[H::Treble];
        for(size_t i=0;i<8;++i)
        {
            const float k=-6.907755f*lengths[i]*size/rt;
            lowGain[i]=std::exp(k/bass);
            highGain[i]=std::exp(k/treble);
        }
        if (fresh)
        {
            p=s.values;
            toneCoeff=toneTarget;
            gain=lowGain;
            high=highGain;
            damp.fill(0);
            fresh=false;
        }
    }
    void process(float& l,float& r,float mod,float freeze,float inputPeak=-1.f) noexcept
    {
        for(size_t i=0;i<p.size();++i) p[i]+=alpha*(target.values[i]-p[i]);
        toneCoeff+=alpha*(toneTarget-toneCoeff);
        const float size=.45f+p[H::Size];
        float early[2]{},send[2]{};
        for(size_t ch=0;ch<2;++ch)
        {
            auto& line=input[ch];
            line.push((ch ? r:l)*(1.f-freeze));
            const float d=sr*size*(ch ? .00109f:.001f);
            early[ch]=.68f*line.tap(7*d)+.48f*line.tap(13*d)-.36f*line.tap(23*d)+.27f*line.tap(31*d);
            // Stagger the injection into the late field as Rise increases.
            const float rise=sr*.060f*p[H::Rise];
            float x=.48f*line.tap(1+rise)+.34f*line.tap(1+2*rise)+.18f*line.tap(1+3*rise);
            const float g=.12f+.62f*p[H::Diffusion];
            for(size_t j=0;j<3;++j)
            {
                auto& ap=scatter[3*ch+j];
                float delayed=ap.tap(float(int(sr*(.0037f+.00281f*j+.00039f*ch))));
                float y=delayed-g*x;
                ap.push(x+g*y);
                x=y;
            }
            send[ch]=x;
        }
        float v[8],a=0,b=0;
        driftPhase+=.073f/sr;
        if(driftPhase>=1) driftPhase-=1;
        const float drift=.48f*p[H::Drift]*wave(driftPhase);
        for(size_t i=0;i<8;++i)
        {
            const float increment=(.055f+1.45f*p[H::Rate])*(.79f+.067f*i)/sr;
            phase[i]+=increment*(1.f+((i&1) ? drift : -drift));
            if(phase[i]>=1) phase[i]-=1;
            float u=4*std::abs(phase[i]-.5f)-1;
            float wobble=u*(1.5f-.5f*u*u);
            wobble+=p[H::Shape]*(u-wobble);
            float x=lines[i].tap(sr*(lengths[i]*size+.0017f*mod*wobble));
            const float pickup=i<4 ? 1.f : p[H::Density];
            a+=(i&1 ? -x:x)*pickup;
            b+=(i&2 ? -x:x)*pickup;
            low[i]+=split*(x-low[i]);
            gain[i]+=alpha*(lowGain[i]-gain[i]);
            high[i]+=alpha*(highGain[i]-high[i]);
            float filtered=gain[i]*low[i]+high[i]*(x-low[i]);
            damp[i]+=toneCoeff*(filtered-damp[i]);
            v[i]=damp[i]+freeze*(.99996f*x-damp[i]);
        }
        for(int step=1;step<8;step*=2)
            for(int i=0;i<8;++i)
                if(!(i&step))
                {
                    float x=v[i];
                    v[i]=x+v[i+step];
                    v[i+step]=x-v[i+step];
                }
        for(size_t i=0;i<8;++i)
        {
            float injected=send[i&1]*(i&4 ? -.27f:.27f)*(i<4 ? 1.f:p[H::Density]);
            float x=.35355339f*v[i]+injected;
            lines[i].push(x/(1.f+.012f*std::abs(x)));
        }
        const float tail=1.92f*p[H::Tail];
        const float step=1.f/(sr*.02f);
        solo+=std::clamp(float(audition&1)-solo,-step,step);
        mono+=std::clamp(float((audition>>1)&1)-mono,-step,step);
        for(size_t j=0;j<2;++j)
        {
            coeff[j]+=alpha*(goal[j]-coeff[j]);
            const float on=target.values[H::LowCut+j]>0.f ? 1.f : 0.f;
            enabled[j]+=std::clamp(on-enabled[j],-step,step);
        }
        auto filter=[&](float x,size_t ch)
        {
            const float lo=coeff[0]*(x-hpState[ch]);
            x-=enabled[0]*(hpState[ch]+lo);
            hpState[ch]+=2*lo;
            const float hi=coeff[1]*(x-lpState[ch]);
            x+=enabled[1]*(lpState[ch]+hi-x);
            lpState[ch]+=2*hi;
            return x;
        };
        const float reflections=p[H::Early]*(1.f-solo);
        float pitched[2]{};
        for(size_t j=0;j<2;++j)
        {
            size_t k=j ? H::PitchB:H::PitchA;
            if(p[k+1]<.00001f)
            {
                if(active[j]) voices[j].reset();
                active[j]=false;
                continue;
            }
            active[j]=true;
            float voice=voices[j].process(.5f*(a+b),p[k+4])*p[k+1];
            pitched[0]+=voice*std::sqrt(2.f*(1.f-p[k+2]));
            pitched[1]+=voice*std::sqrt(2.f*p[k+2]);
        }
        // Modulate the wet pickup after feedback, leaving early reflections intact.
        motionPhase+=(.04f+3.f*p[H::Speed]*p[H::Speed])/sr;
        if(motionPhase>=1) motionPhase-=1;
        const float pulse=1.f-.42f*p[H::Pulse]*(1.f-wave(motionPhase));
        const float pan=.85f*p[H::Orbit]*wave(motionPhase<.75f ? motionPhase+.25f : motionPhase-.75f);
        // Saturating the sum generates difference tones between the shifted
        // voices and the tank. Keep pitch parallel to Drive, before grains.
        const float drive=p[H::Drive];
        auto pickup=[&](float base,float harmony,float balance)
        {
            if(drive<=1.e-5f) return tail*(base+harmony)*pulse*balance;
            const float k=12.f*drive*drive;
            const float x=tail*base*pulse*balance;
            const float colour=x*(1.f+.12f*k)/(1.f+k*std::abs(x));
            return colour+tail*harmony*pulse*balance;
        };
        float left=pickup(a,pitched[0],1.f-pan);
        float right=pickup(b,pitched[1],1.f+pan);
        granulate(left,right);
        const float gainWet=dynamics(inputPeak>=0 ? inputPeak : std::max(std::abs(l),std::abs(r)),
                                     std::max(std::abs(left),std::abs(right)),freeze);
        left*=gainWet;
        right*=gainWet;
        left=filter(left+reflections*early[0],0);
        right=filter(right+reflections*early[1],1);
        float mid=.5f*(left+right),side=.8f*p[H::Width]*(left-right)*(1.f-mono);
        // Linked soft knee only on loud wet peaks. Keep stereo balance.
        const float peak=std::abs(mid)+std::abs(side);
        const float over=std::max(0.f,peak-.8f);
        const float scale=over>0.f ? (.8f+over/(1.f+over*2.f))/peak : 1.f;
        l=scale*(mid+side);
        r=scale*(mid-side);
    }
private:
    std::array<float,8> high{},damp{};
};
}
