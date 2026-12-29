#pragma once

#include "Audio/RigState.h"
#include "DSP/Hadamard.h"
#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <vector>

namespace worship
{
// Codex: an eight-channel, two-depth diffuser feeds a separate sixteen-line
// late field. The pitched sends are upstream of the feedback matrix, so a
// sustained chord cannot climb in pitch or accumulate fifths on each repeat.
class CodexTank
{
    using Smooth = juce::SmoothedValue<float>;
    using Field = std::array<float, 8>;

    struct Delay
    {
        std::vector<float> samples;
        unsigned mask = 0;

        void prepare(float n)
        {
            const int length = std::max(4, juce::roundToInt(n));
            const auto capacity = juce::nextPowerOfTwo(length + 8);
            samples.assign(static_cast<size_t>(capacity), 0.0f);
            mask = static_cast<unsigned>(capacity - 1);
        }

        float at(unsigned cursor, unsigned age, unsigned delay) const noexcept
        {
            return delay <= age ? samples[(cursor - delay) & mask] : 0.0f;
        }

        // Four-point Lagrange delay. Integral reads are exact during hold.
        float tap(unsigned cursor, unsigned age, float delay) const noexcept
        {
            const int integral = static_cast<int>(delay);
            const float t = delay - static_cast<float>(integral);
            const auto i = static_cast<unsigned>(integral);
            const unsigned pos = cursor - i;
            float a, b, c, d;
            if (age >= i + 2)
            {
                a = samples[(pos + 1) & mask];
                b = samples[pos & mask];
                c = samples[(pos - 1) & mask];
                d = samples[(pos - 2) & mask];
            }
            else
            {
                // The read window may straddle the last logical clear.
                a = at(cursor, age, i - 1);
                b = at(cursor, age, i);
                c = at(cursor, age, i + 1);
                d = 0.0f;
            }
            const float slope = (c - a) * 0.5f;
            const float curve = (a + c) * 0.5f - b;
            const float cubic = (d - a + 3.0f * (b - c)) / 6.0f;
            return b + t * (slope + t * curve + (t * t - 1.0f) * cubic);
        }

        void put(unsigned cursor, float x) noexcept { samples[cursor & mask] = x; }
    };

    struct Line
    {
        Delay delay;
        Smooth gain;
        float length = 0, seconds = 0, phase = 0, speed = 0;
        float low = 0, high = 0;
    };

    struct Voice
    {
        float phase = 0, window = 0, step = 0;

        float process(const Delay& history, unsigned cursor, unsigned age) noexcept
        {
            const float p = phase;
            const float q = p < 0.5f ? p + 0.5f : p - 0.5f;
            // Two complementary smooth windows. Each head wraps at zero gain.
            const float x = 1.0f - std::abs(2.0f * p - 1.0f);
            const float w = x * x * (3.0f - 2.0f * x);
            phase += step;
            if (phase >= 1.0f) phase -= 1.0f;
            if (phase < 0.0f) phase += 1.0f;
            return w * history.tap(cursor, age, 4.0f + window * p)
                 + (1.0f - w) * history.tap(cursor, age, 4.0f + window * q);
        }
    };

    struct Choir
    {
        Delay history;
        std::array<Voice, 3> voices;
        float hp = 0, lp1 = 0, lp2 = 0;
    };

    // The 56 unmodulated lines only need their exact length. Read the
    // oldest sample and replace it at the same address in one allocation.
    struct FixedDelay
    {
        unsigned first = 0, end = 0, pos = 0;
    };
    std::array<std::array<FixedDelay, 8>, 7> diffusion;
    std::vector<float> diffusionData;
    std::array<Line, 16> lines;
    std::array<Choir, 2> choir;
    Smooth bloom, width, cut, fifth, sub, drift, air, inputGain, trebleLoss;
    float rate = 48000, lowCoeff = 0, highCoeff = 0, pitchHP = 0, pitchLP = 0;
    float inputLowL = 0, inputLowR = 0, outputL = 0, outputR = 0;
    unsigned cursor = 0, age = 0, maxAge = 0;
    bool starting = true;

    float pole(float hz) const noexcept
    {
        return 1.0f - std::exp(-juce::MathConstants<float>::twoPi * hz / rate);
    }

    void diffuse(Field& f, size_t stage) noexcept
    {
        auto& row = diffusion[stage];
        for (size_t j = 0; j < f.size(); ++j)
        {
            auto& d = row[j];
            const unsigned pos = d.pos;
            const float delayed = age >= d.end - d.first ? diffusionData[pos] : 0.0f;
            diffusionData[pos] = f[j];
            d.pos = pos + 1 == d.end ? d.first : pos + 1;
            f[j] = ((j + 3 * stage) & 2) != 0 ? -delayed : delayed;
        }
        reverbMix::hadamard(f);
    }

    float harmonise(Choir& ch, float x, float octave, float interval, float lower) noexcept
    {
        ch.hp += pitchHP * (x - ch.hp);
        ch.lp1 += pitchLP * (x - ch.hp - ch.lp1);
        ch.lp2 += pitchLP * (ch.lp1 - ch.lp2);
        ch.history.put(cursor, ch.lp2);
        float y = 0;
        if (octave > 0.0001f) y += octave * ch.voices[0].process(ch.history, cursor, age);
        if (interval > 0.0001f) y += interval * ch.voices[1].process(ch.history, cursor, age);
        if (lower > 0.0001f) y += 0.78f * lower * ch.voices[2].process(ch.history, cursor, age);
        return y;
    }

public:
    static float decaySeconds(float decay) noexcept
    {
        return 1.65f * std::pow(24.0f, std::clamp(decay, 0.0f, 1.0f));
    }

    void prepare(double fs)
    {
        rate = static_cast<float>(fs);
        maxAge = static_cast<unsigned>(rate);
        lowCoeff = pole(165.0f);
        highCoeff = pole(4200.0f);
        pitchHP = pole(195.0f);
        pitchLP = pole(std::min(4800.0f, rate * 0.16f));
        // Lengths in ms. Successive spreads grow from early reflections to
        // a wide, delayed cloud without audible taps at a fixed tempo.
        constexpr float ms[7][8] = {
            { 0.71f, 2.83f, 1.31f, 4.47f, 3.23f, 1.73f, 5.11f, 3.91f },
            { 7.49f, 1.07f, 9.79f, 4.09f, 6.17f, 8.53f, 2.41f, 5.21f },
            { 5.27f, 13.43f, 2.27f, 8.39f, 16.31f, 10.09f, 6.89f, 14.81f },
            { 17.47f, 8.93f, 24.73f, 4.51f, 20.77f, 12.37f, 28.19f, 15.17f },
            { 8.21f, 34.67f, 15.61f, 42.43f, 22.91f, 47.27f, 29.33f, 12.83f },
            { 54.31f, 28.93f, 70.39f, 43.79f, 16.61f, 62.27f, 35.17f, 79.19f },
            { 93.37f, 53.83f, 122.11f, 29.71f, 82.61f, 109.57f, 67.43f, 41.03f }
        };
        unsigned total = 0;
        for (size_t i = 0; i < diffusion.size(); ++i)
            for (size_t j = 0; j < 8; ++j)
            {
                const auto length = static_cast<unsigned>(std::max(4, juce::roundToInt(ms[i][j] * 0.001f * rate)));
                diffusion[i][j] = { total, total + length, total };
                total += length;
            }
        diffusionData.resize(total);

        constexpr float times[] = { 47.71f, 89.41f, 67.73f, 121.39f, 59.81f, 139.03f, 79.97f, 106.57f,
                                    96.17f, 52.37f, 128.83f, 73.19f, 149.87f, 85.09f, 113.51f, 63.07f };
        for (size_t i = 0; i < lines.size(); ++i)
        {
            auto& l = lines[i];
            l.length = std::round(times[i] * rate * 0.001f);
            l.seconds = l.length / rate;
            l.delay.prepare(l.length + rate * 0.004f);
            l.speed = (0.61f + 0.057f * static_cast<float>((i * 7) % 16)) / rate;
            l.gain.reset(fs, 0.08);
        }
        for (size_t i = 0; i < choir.size(); ++i)
        {
            auto& ch = choir[i];
            ch.history.prepare(0.145f * rate);
            constexpr float shifts[] = { -1.0f, -0.5f, 0.5f }; // 2:1, 3:2, 1:2
            constexpr float windows[] = { 0.083f, 0.107f, 0.127f };
            for (size_t j = 0; j < 3; ++j)
            {
                auto& v = ch.voices[j];
                v.window = windows[j] * rate * (i == 0 ? 1.0f : 1.061f);
                v.step = shifts[j] / v.window;
            }
        }
        for (auto* p : { &bloom, &width, &cut, &fifth, &sub, &drift, &air, &inputGain, &trebleLoss })
            p->reset(fs, 0.055);
        reset();
    }

    // Logical clear. Old samples remain unreadable until replaced.
    void reset() noexcept
    {
        cursor = age = 0;
        for (auto& row : diffusion)
            for (auto& d : row) d.pos = d.first;
        starting = true;
        inputLowL = inputLowR = outputL = outputR = 0.0f;
        for (size_t i = 0; i < lines.size(); ++i)
        {
            auto& l = lines[i];
            l.low = l.high = 0;
            l.phase = static_cast<float>((i * 11) % 16) / 16.0f;
        }
        for (auto& ch : choir)
        {
            ch.hp = ch.lp1 = ch.lp2 = 0;
            for (auto& v : ch.voices) v.phase = 0;
        }
    }

    void setTargets(CodexSettings c, float decay, float tone, bool protect) noexcept
    {
        const auto set = [this](Smooth& v, float x)
        {
            if (starting) v.setCurrentAndTargetValue(x);
            else v.setTargetValue(x);
        };
        set(bloom, c.bloom);
        set(width, c.width);
        set(cut, pole(c.lowCutHz));
        set(fifth, protect ? 0.0f : c.fifth);
        set(sub, protect ? 0.0f : c.sub);
        set(drift, 0.035f + 0.65f * c.drift * c.drift);
        set(air, pole(2200.0f + tone * 10300.0f));
        set(trebleLoss, 0.42f - 0.375f * tone);
        const float exponent = -6.90775528f / decaySeconds(decay);
        for (auto& l : lines) set(l.gain, std::exp(exponent * l.seconds));
        // Compensate for the greater energy stored at long decay times.
        set(inputGain, 0.58f * std::sqrt(1.0f - std::exp(exponent * 0.18f)));
        starting = false;
    }

    void process(float& l, float& r, float motion, float octave, float freeze) noexcept
    {
        const float hp = cut.getNextValue();
        inputLowL += hp * (l - inputLowL);
        inputLowR += hp * (r - inputLowR);
        const float a = l - inputLowL, b = r - inputLowR;
        Field f { a, b, -b, a, -a, b, a, -b };
        for (size_t i = 0; i < 4; ++i) diffuse(f, i);
        const Field early = f;
        const float v5 = fifth.getNextValue(), vSub = sub.getNextValue();
        const float voiceL = harmonise(choir[0], f[0], octave, v5, vSub);
        const float voiceR = harmonise(choir[1], f[5], octave, v5, vSub);
        for (size_t i = 0; i < 8; ++i)
            f[i] += (i & 2 ? -1.0f : 1.0f) * (i & 1 ? voiceL : voiceR);
        for (size_t i = 4; i < diffusion.size(); ++i) diffuse(f, i);

        const float rise = bloom.getNextValue();
        const float earlyGain = 0.97f - 0.92f * rise;
        const float lateGain = std::sqrt(1.0f - earlyGain * earlyGain);
        const float travel = drift.getNextValue();
        const float excursion = motion * rate * 0.00215f;
        const float damping = trebleLoss.getNextValue();
        const float send = inputGain.getNextValue() * (1.0f - freeze);
        std::array<float, 16> feedback;
        float mid = 0, side = 0;
        for (size_t i = 0; i < lines.size(); ++i)
        {
            auto& line = lines[i];
            // Smooth free-running triangular phase shaped into a sinusoid.
            line.phase += travel * line.speed;
            if (line.phase >= 1.0f) line.phase -= 1.0f;
            const float u = 4.0f * std::abs(line.phase - 0.5f) - 1.0f;
            const float offset = excursion * u * (1.5f - 0.5f * u * u);
            const float fixed = line.delay.at(cursor, age, static_cast<unsigned>(line.length));
            const float moving = line.delay.tap(cursor, age, line.length + offset);
            line.low += lowCoeff * (moving - line.low);
            line.high += highCoeff * (moving - line.high);
            const float shaped = moving - 0.065f * line.low - damping * (moving - line.high);
            const float normal = shaped * line.gain.getNextValue();
            // In freeze the matrix is lossless, with integer delays, no fresh
            // excitation and no repeated interpolation or modulation losses.
            feedback[i] = normal + freeze * (fixed - normal);
            const float wet = moving + freeze * (fixed - moving);
            mid += (i & 2) ? -wet : wet;
            side += (i & 4) ? -wet : wet;
        }
        reverbMix::hadamard(feedback);
        for (size_t i = 0; i < lines.size(); ++i)
        {
            const size_t j = i & 7;
            const float feed = earlyGain * early[j] + lateGain * f[(j + 3) & 7];
            const float x = feedback[(i * 5 + 3) & 15] + (i & 8 ? -send : send) * feed;
            lines[i].delay.put(cursor, std::clamp(x, -3.0f, 3.0f));
        }
        // Orthogonal projections, plus a softer early field. Mono keeps the mid.
        const float direct = 1.0f - freeze;
        mid = mid * 0.355f + direct * (earlyGain * early[2] * 0.37f + lateGain * f[0] * 0.34f);
        side = side * 0.355f + direct * (earlyGain * early[6] * 0.37f + lateGain * f[7] * 0.34f);
        const float w = width.getNextValue();
        const float norm = std::sqrt(2.0f / (1.0f + w * w));
        const float lp = air.getNextValue();
        outputL += lp * (norm * (mid + w * side) - outputL);
        outputR += lp * (norm * (mid - w * side) - outputR);
        l = outputL;
        r = outputR;
        ++cursor;
        if (age < maxAge) ++age;
    }
};
} // namespace worship
