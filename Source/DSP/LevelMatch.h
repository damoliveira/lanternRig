#pragma once
#include "DSP/DspUtils.h"
#include <array>
#include <atomic>
#include <cmath>

namespace worship
{
// Relative, frequency-weighted power, not a broadcast LUFS meter.
// The message thread requests a take. Only the audio thread touches its filters.
class LevelMatch
{
public:
    static constexpr int frames = 30;
    struct Reading { float level = 0, peak = 0, input = 0; };
    static float suggest(float reference, Reading target, float trim, float master)
    {
        // Limit the total preset trim and leave 3 dB on the measured guitar peaks.
        const float ceiling = std::min(6.f, trim - 3.f - target.peak - master);
        return std::clamp(std::min(trim + reference - target.level, ceiling), -12.f, 6.f);
    }

    unsigned start() noexcept
    {
        const auto id = ++sequence;
        request.store(id);
        return id;
    }
    void cancel() noexcept { request.store(0); }
    int progress(unsigned id) const noexcept
    {
        return active.load() == id ? complete.load() : 0;
    }
    bool read(unsigned id, Reading& out) const noexcept
    {
        if (!id || published.load() != id || request.load() != id) return false;
        out = {levelDb.load(), peakDb.load(), inputDb.load()};
        return published.load() == id && request.load() == id;
    }
    void prepare(double sr)
    {
        frameLength = std::max(1, juce::roundToInt(.1 * sr));
        for (auto& f : hp) f.setHighPass(sr, 38., .50);
        for (auto& f : shelf) f.setHighShelf(sr, 1682., 4., 1.);
        gain.reset(sr, .025);
        gain.setCurrentAndTargetValue(1.f);
        current = 0;
        published = 0;
    }
    void process(float* l, float* r, const float* di, int n, float trimDb, bool muted) noexcept
    {
        const unsigned id = request.load();
        if (id != current)
        {
            current = id;
            used = samples = 0;
            power = inputPower = sumInput = peak = 0;
            for (auto& f : hp) f.reset();
            for (auto& f : shelf) f.reset();
            complete = 0;
            active = id;
        }
        gain.setTargetValue(juce::Decibels::decibelsToGain(std::clamp(trimDb, -12.f, 6.f)));
        const bool capture = id && !muted && used < frames;
        if (!capture && !gain.isSmoothing() && gain.getCurrentValue() == 1.f) return;
        for (int i = 0; i < n; ++i)
        {
            const float g = gain.getNextValue();
            l[i] *= g;
            r[i] *= g;
            if (!capture || used >= frames || gain.isSmoothing()) continue;
            if (!std::isfinite(l[i]) || !std::isfinite(r[i]) || !std::isfinite(di[i])) continue;
            const double a = hp[0].processSample(shelf[0].processSample(l[i]));
            const double b = hp[1].processSample(shelf[1].processSample(r[i]));
            peak = std::max({peak, std::abs(l[i]), std::abs(r[i])});
            inputPower += double(di[i])*di[i];
            power += .5*(a*a+b*b);
            if (++samples != frameLength) continue;
            // An audible tail without a new DI signal must not count as playing.
            if (inputPower > samples*1.e-6 && power > samples*1.e-7)
            {
                energy[used++] = power / samples;
                sumInput += inputPower / samples;
                complete.store(used);
                if (used == frames) publish();
            }
            samples = 0;
            inputPower = power = 0;
        }
    }
private:
    void publish() noexcept
    {
        double sum = 0;
        for (double value : energy) sum += value;
        const double gate = sum / frames * .1;
        sum = 0;
        int count = 0;
        for (double value : energy)
            if (value >= gate) { sum += value; ++count; }
        levelDb.store(float(10.*std::log10(sum / std::max(1, count))));
        peakDb.store(float(20.*std::log10(std::max(peak, 1.e-9f))));
        inputDb.store(float(10.*std::log10(sumInput / frames)));
        published.store(current);
    }
    std::atomic<unsigned> request {0}, active {0}, published {0};
    std::atomic<int> complete {0};
    std::atomic<float> levelDb {0}, peakDb {0}, inputDb {0};
    unsigned current = 0, sequence = 0;
    int samples = 0, used = 0, frameLength = 4800;
    double inputPower = 0, sumInput = 0, power = 0;
    float peak = 0;
    std::array<double, frames> energy {};
    BiquadFilter hp[2], shelf[2];
    juce::SmoothedValue<float> gain { 1.f };
};
}
