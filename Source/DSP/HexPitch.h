#pragma once
#include <vector>
#include <cmath>
#include <algorithm>

namespace worship
{
// Two overlapping read heads on a circular delay. The feedback is local
// to this voice and never re-enters the main reverberator.
class HexPitch
{
    std::vector<float> buffer;
    int mask=0,write=0,valid=0;
    float phase=0,window=1,rate=48000,increment=0,desired=0;
    float hp=0,lp=0,lp2=0,feedback=0,cut=0,desiredCut=0,slew=0,dc=0;
public:
    void prepare(float sr)
    {
        rate=sr;
        window=.080f*sr;
        buffer.resize(size_t(juce::nextPowerOfTwo(int(window)+8)));
        mask=int(buffer.size())-1;
        slew=1.f-std::exp(-1.f/(sr*.012f));
        dc=1.f-std::exp(-6.2831853f*100.f/sr);
        reset();
    }
    void reset() noexcept
    {
        write=valid=0;
        phase=.25f;
        hp=lp=lp2=feedback=0;
    }
    void tune(float pitch,float brightness) noexcept
    {
        const float ratio=std::exp2(std::round(36*pitch-12)/12.f);
        desired=(1-ratio)/window;
        const float hz=std::min(900.f+9400.f*brightness*brightness,rate*.38f/ratio);
        desiredCut=1.f-std::exp(-6.2831853f*hz/rate);
    }
    float process(float x,float regen) noexcept
    {
        if(!valid) { increment=desired; cut=desiredCut; }
        increment+=slew*(desired-increment);
        cut+=slew*(desiredCut-cut);
        x+=feedback*(.65f*regen);
        hp+=dc*(x-hp);
        lp+=cut*(x-hp-lp);
        lp2+=cut*(lp-lp2);
        buffer[size_t(write)]=lp2;
        write=(write+1)&mask;
        valid=std::min(valid+1,mask);
        auto read=[&](float t)
        {
            const float delay=3+window*t;
            const int i=int(delay);
            if(i>valid) return 0.f;
            float a=buffer[size_t((write-i)&mask)];
            float b=i<valid ? buffer[size_t((write-i-1)&mask)] : 0.f;
            return a+(b-a)*(delay-i);
        };
        phase+=increment;
        if(phase<0) phase+=1;
        if(phase>=1) phase-=1;
        float w=1-std::abs(2*phase-1);
        w=w*w*(3-2*w);
        float y=w*read(phase)+(1-w)*read(phase<.5f ? phase+.5f : phase-.5f);
        feedback=y/(1.f+std::abs(y));
        return y;
    }
};
}