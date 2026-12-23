#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

namespace worship
{
// Session controls. Only the audio thread touches the buffers and envelope.
class AmbientHold
{
public:
    std::atomic<int> depthDb{0};
    std::atomic<bool> hold{false};
    std::atomic<float> repeats{0},tail{0},phase{-1},reduction{0};

    void prepare(double sr,int capacity)
    {
        length=int(sr*.60);
        overlap=length/4;
        for (auto& buffer:history) buffer.assign(2*length,0.f);
        gains.assign(capacity,1.f);
        amounts.assign(capacity,1.f);
        amount=1.f;
        step=float(1./(.025*sr));
        meterDecay=float(std::exp(-1./(.18*sr)));
        attack=float(std::exp(-1./(.005*sr)));
        release=float(std::exp(-1./(.22*sr)));
        rise=float(1./(.060*sr));
        fall=float(1./(.18*sr));
        env=level=depth=0;
        write=read=origin=record=valid=missing=0;
        playing=false;
        hold=false;
    }

    void detect(const float* di,int n,float targetLevel=1.f) noexcept
    {
        echoPeak=spacePeak=0;
        oscillator=-1;
        const float target=float(depthDb.load());
        for (int i=0;i<n;++i)
        {
            amount+=std::clamp(targetLevel-amount,-step,step);
            amounts[i]=amount;
            const float x=std::abs(di[i]);
            env=x+(env-x)*(x>env ? attack : release);
            depth=target+(depth-target)*attack;
            const float over=std::max(0.f,env-.006f);
            gains[i]=depth<.001f ? 1.f : std::exp(-.11512925f*depth*over/(.035f+over));
        }
    }
    const float* duck() const noexcept { return gains.data(); }
    float wet(int i) const noexcept { return amounts[i]; }
    void echo(float peak,float radians) noexcept
    {
        if (oscillator<0) oscillator=radians;
        echoPeak=std::max(echoPeak,peak);
    }
    void space(float l,float r) noexcept
    {
        spacePeak=std::max(spacePeak,std::max(std::abs(l),std::abs(r)));
    }
    void publish(int n) noexcept
    {
        const float decay=std::pow(meterDecay,float(n));
        repeats.store(std::max(echoPeak,repeats.load()*decay));
        tail.store(std::max(spacePeak,tail.load()*decay));
        phase.store(oscillator);
        reduction.store(1.f-gains[n-1]);
    }

    // Swap the last 600 ms into playback without copying a buffer. A raised
    // cosine crossfade joins the end to the first 150 ms on every pass.
    void mix(float* l,float* r,int n,float muteStart,float muteEnd) noexcept
    {
        const bool on=hold.load();
        if (on && !playing)
        {
            origin=write;
            missing=length-valid;
            valid=0;
            record=1-record;
            read=overlap;
            playing=true;
        }
        auto& input=history[record];
        const auto& pad=history[1-record];
        for (int i=0;i<n;++i)
        {
            input[write]=l[i];
            input[length+write]=r[i];
            if (valid<length) ++valid;
            if (++write==length) write=0;
            if (!playing) continue;
            level=on ? std::min(1.f,level+rise) : std::max(0.f,level-fall);
            if (level==0.f) { playing=false; continue; }
            const int a=(origin+read)%length;
            const int j=read-(length-overlap);
            const float blend=j<0 ? 0.f : .5f-.5f*std::cos(3.14159265f*j/overlap);
            const int b=(origin+std::max(0,j))%length;
            const float gain=.40f*level*gains[i]*amounts[i]*(muteStart+(muteEnd-muteStart)*(i+1)/n);
            const float ga=read>=missing ? gain*(1.f-blend) : 0.f;
            const float gb=j>=missing ? gain*blend : 0.f;
            l[i]+=ga*pad[a]+gb*pad[b];
            r[i]+=ga*pad[length+a]+gb*pad[length+b];
            if (++read==length) read=overlap;
        }
    }
private:
    std::vector<float> history[2],gains,amounts;
    float amount=1,step=0,meterDecay=0,echoPeak=0,spacePeak=0,oscillator=-1;
    float attack{},release{},rise{},fall{},env{},level{},depth{};
    int length{},overlap{},write{},read{},origin{},record{},valid{},missing{};
    bool playing=false;
};
}
