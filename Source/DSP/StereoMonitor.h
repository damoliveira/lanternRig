#pragma once
#include "Audio/RigState.h"
#include "DSP/DspUtils.h"
#include <cmath>

namespace worship
{
class StereoMonitor
{
    struct Energy
    {
        double ll = 0, rr = 0, lr = 0;
        void push(double l, double r, double k) noexcept
        {
            ll += k * (l*l - ll);
            rr += k * (r*r - rr);
            lr += k * (l*r - lr);
        }
        float correlation() const noexcept
        {
            if (std::min(ll, rr) < 1.e-10) return -2.f;
            return float(std::clamp(lr / std::sqrt(ll*rr), -1., 1.));
        }
        float loss() const noexcept
        {
            // Power of (L+R)/2 relative to the mean power of both channels.
            if (ll + rr < 2.e-10) return 1.f;
            return float(10. * std::log10(std::clamp(.5 + lr / (ll + rr), 1.e-6, 1.)));
        }
    };
    struct Bands
    {
        BiquadFilter low, midHp, midLp, high;
        void prepare(double sr)
        {
            low.setLowPass(sr, 200., .7071);
            midHp.setHighPass(sr, 200., .7071);
            midLp.setLowPass(sr, 3000., .7071);
            high.setHighPass(sr, 3000., .7071);
            low.reset(); midHp.reset(); midLp.reset(); high.reset();
        }
    };
    Energy energy[4];
    Bands l, r;
    double coefficient = 0;
    juce::SmoothedValue<float> width { 1.f }, audition { 0.f };
public:
    void prepare(double sr)
    {
        l.prepare(sr); r.prepare(sr);
        for (auto& e : energy) e = {};
        coefficient = 1. - std::exp(-1. / (.22 * sr));
        width.reset(sr, .02);
        width.setCurrentAndTargetValue(1.f);
        audition.reset(sr, .012);
        audition.setCurrentAndTargetValue(0.f);
    }

    // Apply only the change in side gain. Unity leaves every sample untouched.
    void processWidth(float* left, float* right, int n, const RigState& s) noexcept
    {
        const auto target = s.stereoWidth.load(std::memory_order_relaxed);
        width.setTargetValue(s.namReferenceActive.load() || !std::isfinite(target)
                              ? 1.f : std::clamp(target, 0.f, 2.f));
        if (!width.isSmoothing() && width.getCurrentValue() == 1.f) return;
        for (int i = 0; i < n; ++i)
        {
            const float delta = .5f * (left[i] - right[i]) * (width.getNextValue() - 1.f);
            left[i] += delta;
            right[i] -= delta;
        }
    }

    // Measure the limited stereo signal before local audition. Filters never feed the output.
    void monitor(float* left, float* right, int n, RigState& s) noexcept
    {
        audition.setTargetValue(s.monoCheck.load() ? 1.f : 0.f);
        for (int i = 0; i < n; ++i)
        {
            const float a = left[i], b = right[i];
            energy[0].push(a, b, coefficient);
            energy[1].push(l.low.processSample(a), r.low.processSample(b), coefficient);
            energy[2].push(l.midLp.processSample(l.midHp.processSample(a)),
                           r.midLp.processSample(r.midHp.processSample(b)), coefficient);
            energy[3].push(l.high.processSample(a), r.high.processSample(b), coefficient);
            const float blend = audition.getNextValue();
            if (blend > 0.f)
            {
                const float mid = .5f * (a + b);
                left[i] = blend == 1.f ? mid : a + blend * (mid - a);
                right[i] = blend == 1.f ? mid : b + blend * (mid - b);
            }
        }
        s.stereoCorrelation.store(energy[0].correlation(), std::memory_order_relaxed);
        for (int i = 0; i < 4; ++i)
            s.monoLossDb[i].store(energy[i].loss(), std::memory_order_relaxed);
    }
};
}
