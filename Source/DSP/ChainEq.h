#pragma once
#include "Audio/ChainEqSettings.h"
#include <complex>

namespace worship
{
struct EqBank
{
    struct Section
    {
        double b0, b1, b2, a1, a2;
        double z1[2] {}, z2[2] {};
        double tick(double x, int c) noexcept
        {
            const double y = b0*x + z1[c];
            z1[c] = b1*x - a1*y + z2[c];
            z2[c] = b2*x - a2*y;
            return y;
        }
    };
    std::array<Section,12> sections {};
    int count = 0;
    double rate = 48000;
    void configure(const ChainEqSettings& s, double sr) noexcept
    {
        rate = sr;
        count = 0;
        if (!s.enabled) return;
        // RBJ peaking and second-order Butterworth cut filters.
        auto add = [&](double hz, double q, double db, int cut = 0)
        {
            if (!cut && db == 0) return;
            const double w = juce::MathConstants<double>::twoPi * std::min(hz / sr, .475);
            const double c = std::cos(w), alpha = std::sin(w)/(2*q);
            const double a = std::pow(10., db/40.);
            const double k = 1./(1.+alpha/a);
            const double b = .5*(1.+cut*c)*k;
            sections[count++] = {cut ? b : (1.+alpha*a)*k, cut ? -2*cut*b : -2*c*k,
                                 cut ? b : (1.-alpha*a)*k, -2*c*k, (1.-alpha/a)*k};
        };
        if (s.low > 20) add(s.low, .70710678, 0, 1);
        if (s.high < 20000) add(s.high, .70710678, 0, -1);
        if (s.mode == 0)
            for (int i=0; i<6; ++i) add(s.freq[i], s.q[i], s.gain[i]);
        if (s.mode == 1)
            for (int i=0; i<10; ++i) add(s.centres[i], 1.41421356, s.graphic[i]);
    }
    float tick(double x, int channel) noexcept
    {
        for (int i=0; i<count; ++i) x = sections[i].tick(x, channel);
        return float(x);
    }
    float response(double hz) const
    {
        const auto z = std::polar(1., -juce::MathConstants<double>::twoPi * hz / rate);
        double power = 1;
        for (int i=0; i<count; ++i)
        {
            const auto& f = sections[i];
            power *= std::norm((f.b0 + z*(f.b1 + z*f.b2))/(1. + z*(f.a1 + z*f.a2)));
        }
        return float(10*std::log10(std::max(1.e-12, power)));
    }
};

class ChainEq
{
public:
    std::atomic<bool> analyse {false};
    std::atomic<double> rate {48000};
    void prepare(double sr) noexcept
    {
        rate = sr;
        fade = std::max(1, int(sr * .012));
        sleep();
    }
    void sleep() noexcept { initial = true; }
    void process(float* l, float* r, int n, const ChainEqControl& control) noexcept
    {
        if (initial || remaining == 0)
        {
            const auto next = control.load(last);
            if (initial || next != last)
            {
                if (!initial) previous = current;
                current.configure(next, rate.load());
                remaining = initial ? 0 : fade;
                initial = false;
                last = next;
            }
        }
        if (current.count || remaining)
            for (int i=0; i<n; ++i)
            {
                auto apply = [&](float x, int ch)
                {
                    const float y = current.tick(x, ch);
                    return remaining ? y + (previous.tick(x,ch)-y)*float(remaining)/fade : y;
                };
                l[i] = apply(l[i],0);
                if (r) r[i] = apply(r[i],1);
                if (remaining) --remaining;
            }
        if (!analyse.load(std::memory_order_relaxed)) return;
        auto write = fifo.write(n);
        int i = 0;
        write.forEach([&](int pos)
        {
            data[pos] = {l[i], r ? r[i] : l[i]};
            ++i;
        });
    }
    using Frame = std::array<float,2>;
    int drain(Frame* out, int capacity)
    {
        auto read = fifo.read(capacity);
        int i = 0;
        read.forEach([&](int pos) { out[i++] = data[pos]; });
        return i;
    }
private:
    ChainEqSettings last;
    EqBank previous, current;
    int remaining = 0, fade = 1;
    bool initial = true;
    juce::AbstractFifo fifo {16384};
    std::array<Frame,16384> data {};
};
}
