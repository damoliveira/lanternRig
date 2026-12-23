#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace worship
{
struct IrAlignment
{
    float delayMs = 0, correlation = 0, original = 0;
    bool reliable = false;
    bool flipB(bool manualInvert) const noexcept { return (correlation < 0) != manualInvert; }

    // Offline only. Constant-energy normalization (zero padding) avoids giving
    // a short overlap full confidence when the two responses barely intersect.
    static IrAlignment estimate(const std::vector<float>& a, const std::vector<float>& b, double rate)
    {
        IrAlignment result;
        const int n = int(std::min(a.size(), b.size()));
        if (rate < 8000 || rate > 384000 || n < 8) return result;
        double aa = 0, bb = 0;
        for (int i = 0; i < n; ++i) { aa += double(a[i])*a[i]; bb += double(b[i])*b[i]; }
        const double norm = std::sqrt(aa * bb);
        if (!std::isfinite(norm) || norm < 1.e-12) return result;
        const int radius = std::min(n-2, int(std::floor(rate * .005)));
        std::vector<double> scores(size_t(2*radius+1));
        int best = radius;
        for (int lag = -radius; lag <= radius; ++lag)
        {
            double dot = 0;
            for (int i = std::max(0, lag); i < std::min(n, n+lag); ++i)
                dot += double(a[i]) * b[i-lag];
            scores[lag+radius] = dot/norm;
            if (std::abs(scores[lag+radius]) > std::abs(scores[best])) best = lag+radius;
        }
        result.original = float(scores[radius]);
        result.correlation = float(scores[best]);
        const double peak = std::abs(scores[best]);
        double offset = 0, rival = 0;
        for (int i = 0; i < int(scores.size()); ++i)
            if (std::abs(i-best) > int(rate * .0002)) rival = std::max(rival, std::abs(scores[i]));
        if (best > 0 && best < 2*radius)
        {
            const double l = std::abs(scores[best-1]), r = std::abs(scores[best+1]);
            if (2*peak-l-r > 1.e-9) offset = .5*(r-l)/(2*peak-l-r);
        }
        // Avoid interpolation (and its HF loss) for negligible offsets.
        const double samples = best - radius + offset;
        result.delayMs = std::abs(samples) < .25 ? 0.f : float(samples*1000./rate);
        result.reliable = peak >= .45 && peak - rival >= .04;
        return result;
    }
};

// Crossfade between fixed taps rather than sweeping the pitch of the guitar.
class IrTapDelay
{
public:
    void prepare(double rate)
    {
        samplesPerMs = float(rate * .001);
        ring.assign(size_t(std::ceil(rate * .005)) + 3, std::array<float, 2>{});
        step = float(1. / (.015 * rate));
        reset();
    }
    void reset() noexcept { pos = valid = 0; current = next = 0; fade = 1; }
    void process(float* left, float* right, int n, float ms) noexcept
    {
        const float target = std::clamp(ms, 0.f, 5.f) * samplesPerMs;
        for (int i = 0; i < n; ++i)
        {
            if (fade >= 1 && current != target) { next = target; fade = 0; }
            if (fade >= 1 && current == 0) { valid = 0; return; }
            ring[pos] = {left[i], right[i]};
            valid = std::min(valid+1, int(ring.size()));
            const auto tap = [&](float samples, int channel)
            {
                const int first = int(samples);
                const auto get = [&](int back)
                {
                    if (back >= valid) return 0.f;
                    int index = pos-back;
                    if (index < 0) index += int(ring.size());
                    return ring[size_t(index)][channel];
                };
                return get(first) + (samples-first)*(get(first+1)-get(first));
            };
            const auto sample = [&](int channel)
            {
                const float x = tap(current, channel);
                return fade >= 1 ? x : x + fade*(tap(next, channel)-x);
            };
            left[i] = sample(0);
            right[i] = sample(1);
            if (++pos == int(ring.size())) pos = 0;
            if (fade < 1 && (fade += step) >= 1) current = next;
        }
    }
private:
    std::vector<std::array<float, 2>> ring;
    int pos = 0, valid = 0;
    float step = 1, samplesPerMs = 0, current = 0, next = 0, fade = 1;
};
}
