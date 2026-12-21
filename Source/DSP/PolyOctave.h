#pragma once

#include "DSP/DspUtils.h"
#include <signalsmith-linear/fft.h>
#include <complex>
#include <vector>

namespace worship
{
// Additive octave bank. Analyse the strings once, then transpose each resolved
// partial separately. No monophonic note detector, grain looping or quantisation.
class PolyOctave
{
public:
    using Frame = std::array<float, 4>; // -2, -1, +1, +2
    void prepare(double sampleRate)
    {
        rate = static_cast<float>(sampleRate);
        // An integer number of decimated samples per hop, even at 44.1 kHz.
        const int stride = std::max(1, int(std::round(rate / 24000.0f)));
        const int bassStride = stride * 4;
        hop = bassStride * std::max(1, int(std::round(rate * 0.004f / bassStride)));
        bass.prepare(rate, bassStride, hop, 16, 52.0f, 530.0f);
        treble.prepare(rate, stride, hop, 8, 490.0f, 7200.0f);
        reset();
    }

    void reset() noexcept
    {
        bass.reset();
        treble.reset();
        partials.fill({});
        remaining = hop;
        detune = 0;
    }

    // Window centre plus one hop to interpolate between successive estimates.
    float latencyMs() const noexcept { return 9000.0f * float(hop) / rate; }

    void process(const float* input, Frame* output, int count, bool balanced, float cents,
                 const std::array<bool,4>& enabled) noexcept
    {
        while (count > 0)
        {
            const int n = std::min(remaining, count);
            std::fill_n(output, n, Frame{});
            bass.push(input, n);
            treble.push(input, n);
            render(output, n, enabled);
            remaining -= n;
            if (remaining == 0)
            {
                remaining = hop;
                detune += 0.22f * (cents - detune);
                const float spread = std::exp2(detune / 1200.0f);
                const Frame ratios { 0.25f, 0.5f, 2.0f * spread, 4.0f / spread };
                update(ratios, balanced);
            }
            input += n;
            output += n;
            count -= n;
        }
    }

private:
    struct Partial
    {
        float hz = 0;
        int referenceBin = 0;
        Frame re {}, im {}, cosine {}, sine {}, gain {}, slope {}, target {};
        bool matched = false, upper = false;
    };

    // A single oscillator pool carries phase across the two time resolutions.
    // Bass gets first choice in the overlap, including on bends across 530 Hz.
    using Pool = std::array<Partial, 66>;
    Pool partials {};
    void update(const Frame& ratios, bool balanced) noexcept
    {
        for (auto& p : partials)
        {
            if (!p.matched) p.hz = 0; // the previous fade-out is complete
            p.matched = false;
            p.gain = p.target;
            p.target.fill(0);
        }
        bass.analyse(partials, ratios, balanced, 22, false);
        treble.analyse(partials, ratios, balanced, 44, true);
        for (auto& p : partials)
            for (size_t v = 0; v < 4; ++v)
                p.slope[v] = (p.target[v] - p.gain[v]) / float(hop);
    }

    void render(Frame* output, int n, const std::array<bool,4>& enabled) noexcept
    {
        // Continuous quadrature oscillators avoid the low-frequency loss of
        // precision of a second-order cosine recurrence. Spread work over callbacks.
        for (auto& p : partials)
        {
            if (p.hz == 0) continue;
            for (size_t v = 0; v < 4; ++v)
            {
                if (!enabled[v] || (p.gain[v] == 0 && p.target[v] == 0))
                {
                    p.gain[v] = 0;
                    continue;
                }
                float r = p.re[v], q = p.im[v], g = p.gain[v];
                const float c = p.cosine[v], s = p.sine[v], dg = p.slope[v];
                for (int i = 0; i < n; ++i)
                {
                    output[i][v] += g * r;
                    const float next = c * r - s * q;
                    q = c * q + s * r;
                    r = next;
                    g += dg;
                }
                p.re[v] = r; p.im[v] = q; p.gain[v] = g;
            }
        }
    }

    struct Band
    {
        using Complex = std::complex<float>;
        signalsmith::linear::RealFFT<float> fft;
        std::vector<float> history, window, samples, power;
        std::vector<Complex> spectrum, previous, advance;
        BiquadFilter low1, low2, low3;
        float rate = 0, binHz = 0, minHz = 0, maxHz = 0, framesPerRadian = 0;
        int stride = 1, decimation = 0, hop = 1, write = 0, bins = 0;
        static constexpr float tau = juce::MathConstants<float>::twoPi;

        void prepare(float sr, int decimate, int interval, int hops, float lo, float hi)
        {
            rate = sr;
            stride = decimate;
            hop = interval;
            const float reducedRate = sr / float(stride);
            minHz = lo;
            maxHz = std::min(hi, reducedRate * 0.38f);
            const int length = hops * (hop / stride);
            const int size = juce::nextPowerOfTwo(length + length / 4);
            binHz = reducedRate / float(size);
            bins = std::min(size / 2 - 1, int(maxHz / binHz) + 2);
            framesPerRadian = rate / (tau * float(hop));
            fft.resize(size);
            history.resize(length);
            window.resize(length);
            samples.assign(size, 0);
            power.resize(size / 2);
            spectrum.resize(size / 2);
            previous.resize(size / 2);
            advance.resize(size / 2);
            for (int i = 0; i < length; ++i)
                window[i] = (2.0f - 2.0f * std::cos(tau * float(i) / float(length))) / float(length);
            for (int k = 0; k <= bins; ++k)
                advance[k] = std::polar(1.0f, -float(k) * binHz / framesPerRadian);

            // Sixth order Butterworth before the decimator. Bass needs no pick noise.
            const double corner = std::min(double(hi * 1.55f), double(reducedRate * 0.32f));
            low1.setLowPass(sr, corner, 0.51763809);
            low2.setLowPass(sr, corner, 0.70710678);
            low3.setLowPass(sr, corner, 1.93185165);
        }

        void reset() noexcept
        {
            write = decimation = 0;
            low1.reset(); low2.reset(); low3.reset();
            std::fill(history.begin(), history.end(), 0.0f);
            std::fill(previous.begin(), previous.end(), Complex{});
        }

        void push(const float* input, int n) noexcept
        {
            for (int i = 0; i < n; ++i)
            {
                const float x = low3.processSample(low2.processSample(low1.processSample(input[i])));
                if (++decimation == stride)
                {
                    decimation = 0;
                    history[write] = x;
                    if (++write == int(history.size())) write = 0;
                }
            }
        }

        static float fade(float t) noexcept
        {
            t = std::clamp(t, 0.0f, 1.0f);
            return t*t*(3.0f - 2.0f*t);
        }

        void analyse(Pool& partials, const Frame& ratios, bool balanced, int capacity, bool upper) noexcept
        {
            const int length = int(history.size());
            int pos = write;
            for (int i = 0; i < length; ++i)
            {
                samples[i] = history[pos] * window[i];
                if (++pos == length) pos = 0;
            }
            fft.fft(samples.data(), spectrum.data());
            // RealFFT packs DC and Nyquist into bin zero.
            power[0] = 0;
            float strongest = 1.0e-14f;
            for (int k = 1; k <= bins; ++k)
            {
                power[k] = std::norm(spectrum[k]);
                strongest = std::max(strongest, power[k]);
            }

            const float floor = std::max(1.0e-14f, strongest * (balanced ? 0.0001f : 0.000018f));
            const float width = rate / (float(length) * float(stride));
            int budget = balanced ? capacity * 2 / 3 : capacity;
            for (int k = std::max(1, int(minHz / binHz)); k < bins && budget > 0; ++k)
            {
                const float mid = power[k];
                if (mid < floor || mid < power[k-1] || mid <= power[k+1]) continue;

                // Interpolate a new peak, then use inter-frame phase at the SAME
                // bin for fine tuning. A changed maximum bin never resets a note.
                const float left = std::log(std::max(1.0e-24f, power[k-1]));
                const float centre = std::log(mid);
                const float right = std::log(std::max(1.0e-24f, power[k+1]));
                const float offset = 0.5f * (left-right) / std::min(-1.0e-6f, left+right-2*centre);
                const float coarse = (float(k) + offset) * binHz;
                float hz = coarse;
                if (std::norm(previous[k]) > mid * 0.05f)
                {
                    const Complex delta = spectrum[k] * std::conj(previous[k]) * advance[k];
                    const float fine = float(k) * binHz + std::arg(delta) * framesPerRadian;
                    if (std::abs(fine - coarse) < width * 0.6f) hz = fine;
                }
                if (hz < minHz || hz >= maxHz) continue;

                if (upper && hz < 565.0f)
                {
                    bool duplicate = false;
                    for (const auto& p : partials)
                        if (p.matched && std::abs(p.hz - hz) < width) { duplicate = true; break; }
                    if (duplicate) continue;
                }

                Partial* match = nullptr;
                Partial* free = nullptr;
                float distance = std::max(0.85f * width, hz * 0.015f);
                for (auto& p : partials)
                {
                    if (p.hz == 0) { if (!free) free = &p; continue; }
                    const float d = std::abs(p.hz - hz);
                    if (!p.matched && d < distance) { match = &p; distance = d; }
                }
                if (!match && !free) continue;
                auto& p = match ? *match : *free;
                // Keep the phase reference on one bin as neighbours beat against
                // each other. Hysteresis prevents cumulative tuning error near half bins.
                if (match && p.upper == upper && p.referenceBin != k && std::abs(coarse - p.referenceBin * binHz) < 0.85f * binHz)
                {
                    const int ref = p.referenceBin;
                    const Complex delta = spectrum[ref] * std::conj(previous[ref]) * advance[ref];
                    const float fine = float(ref) * binHz + std::arg(delta) * framesPerRadian;
                    if (std::abs(fine - coarse) < width * 0.6f) hz = fine;
                    else p.referenceBin = k;
                }
                else p.referenceBin = k;
                --budget;
                p.matched = true;
                p.upper = upper;
                // Soft floor instead of hard chopping quiet harmonics in decays.
                const float amp = std::exp(0.5f * (centre - 0.25f * offset * (left-right)))
                                * fade((mid/floor - 1.0f) * 0.33f);
                const float phase = match ? 0.0f : std::remainder(std::arg(spectrum[k]) + float(k) * binHz * tau * 0.5f / width, tau);
                p.hz = hz;
                for (size_t v = 0; v < 4; ++v)
                {
                    const float f = hz * ratios[v];
                    const float top = std::min(rate * 0.455f, v == 0 ? 1200.0f : v == 1 ? 3100.0f : 15500.0f);
                    p.target[v] = amp * fade((top - f) / (0.28f * top));
                    const float delta = tau * f / rate;
                    p.cosine[v] = std::cos(delta);
                    p.sine[v] = std::sin(delta);
                    if (!match)
                    {
                        const float a = phase * ratios[v];
                        p.re[v] = std::cos(a);
                        p.im[v] = std::sin(a);
                    }
                    else
                    {
                        const float norm = 1.0f / std::sqrt(p.re[v]*p.re[v] + p.im[v]*p.im[v]);
                        p.re[v] *= norm;
                        p.im[v] *= norm;
                    }
                }
            }
            previous.swap(spectrum);
        }
    };

    Band bass, treble;
    int remaining = 1, hop = 1;
    float rate = 48000, detune = 0;
};
} // namespace worship
