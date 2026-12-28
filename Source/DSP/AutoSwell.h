#pragma once
#include <algorithm>
#include <cmath>

namespace worship
{
class AutoSwell
{
public:
    void prepare(double sampleRate) noexcept
    {
        msStep = float(1000. / sampleRate);
        decay = std::exp(-msStep / 14.f);
        smoothing = 1.f - std::exp(-msStep / 6.f);
        peak = phase = 0;
        open = started = false;
    }

    void process(float* left, float* right, int count, bool enabled, float attack,
                 float release, float sensitivity, float curve) noexcept
    {
        // More sensitivity lowers the opening threshold from -18 to -68 dBFS.
        const float threshold = std::pow(10.f, -.9f - .025f * std::clamp(sensitivity,0.f,100.f));
        const float rise = msStep / std::clamp(attack,10.f,3000.f);
        const float fall = msStep / std::clamp(release,10.f,1500.f);
        const float shape = std::clamp(curve * .02f - 1.f,-1.f,1.f);
        const float target = enabled ? 1.f : 0.f;
        if (!started) { mix = target; bend = shape; started = true; }
        for (int i=0; i<count; ++i)
        {
            float amplitude = std::abs(left[i]);
            if (right) amplitude = std::max(amplitude, std::abs(right[i]));
            peak = std::max(amplitude, peak * decay);
            if (peak < 1.e-12f) peak = 0;
            // Hysteresis keeps sustained notes open across zero crossings.
            open = peak >= threshold * (open ? .4f : 1.f);
            phase = std::clamp(phase + (open ? rise : -fall), 0.f, 1.f);
            bend += smoothing * (shape - bend);
            const float wet = phase - bend * phase * (1.f - phase);
            mix += std::clamp(target - mix, -msStep / 8.f, msStep / 8.f);
            const float gain = 1.f + mix * (wet - 1.f);
            left[i] *= gain;
            if (right) right[i] *= gain;
        }
    }
private:
    float msStep = 0, decay = 0, smoothing = 0, peak = 0, phase = 0, mix = 0, bend = 0;
    bool open = false, started = false;
};
}
