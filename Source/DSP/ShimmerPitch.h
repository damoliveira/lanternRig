#pragma once

#include <JuceHeader.h>
#include <signalsmith-stretch/signalsmith-stretch.h>

/* Adapted from Signalsmith Stretch's phase prediction and processing loop.

MIT License

Copyright (c) 2022 Geraint Luff / Signalsmith Audio Ltd.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

// Only the mono Shimmer feed uses this specialization. The generic Stretch
// implementation remains available to other effects and the regression suite.
namespace worship
{
struct ShimmerInput
{
    const float* samples;
    int semitones;
};
}

namespace signalsmith::stretch
{
// Signalsmith Stretch 1.4.0, mono, equal input/output rate, no seek or formants.
// Consume one hop while calculating its spectrum in six bounded stages.
// Staging the *previous* output in the existing scratch buffer keeps the
// first overlap-add window at exactly the same position as unsplit Stretch.
template<> template<>
inline void SignalsmithStretch<float>::process(worship::ShimmerInput&& input, int frames,
                                               float*& output, int outputFrames)
{
    jassert(channels == 1 && frames == outputFrames && splitComputation());
    juce::ignoreUnused(outputFrames);
    static_assert(splitMainPrediction == 8);
    const auto hop = stft.defaultInterval();
    jassert(hop >= 6 && tmpProcessBuffer.size() >= hop);
    // At unit playback speed each pair of neighbouring bins uses the
    // same phase difference twice, in opposite directions. Keep just
    // the next few differences instead of interpolating both ends again.
    const auto predict = [&](int begin, int end, int stride)
    {
        const auto twist = [&](int bin, int distance)
        {
            const auto down = getFractional<&Band::input>(0, outputMap[bin].inputBin - float(distance));
            return _impl::mul<true>(channelPredictions[bin].input, down);
        };
        Complex nearTwist = begin > 0 ? twist(begin, 1) : Complex{};
        std::array<Complex, 16> farTwists;
        for (int b = std::max(begin, stride); b < std::min(end, begin + stride); ++b)
            farTwists[b & 15] = twist(b, stride);
        for (int b = begin; b < end; ++b)
        {
            Complex phase {};
            if (b > 0) phase += _impl::mul(_channelBands[b-1].output, nearTwist);
            if (b >= stride) phase += _impl::mul(_channelBands[b-stride].output, farTwists[b & 15]);
            if (b+1 < bands)
            {
                nearTwist = twist(b+1, 1);
                phase += _impl::mul<true>(_channelBands[b+1].output, nearTwist);
            }
            if (b+stride < bands)
            {
                const auto farTwist = twist(b+stride, stride);
                farTwists[(b+stride) & 15] = farTwist;
                phase += _impl::mul<true>(_channelBands[b+stride].output, farTwist);
            }
            _channelBands[b].output = channelPredictions[b].makeOutput(phase);
        }
    };
    auto& position = blockProcess.samplesSinceLast;
    const auto first = std::numeric_limits<size_t>::max();
    for (size_t i = 0; i < size_t(frames);)
    {
        if (position >= hop)
        {
            if (position == first)
                std::fill_n(tmpProcessBuffer.data(), hop, 0.f);
            else
            {
                stft.readOutput(0, hop, tmpProcessBuffer.data());
                stft.moveOutput(hop);
            }
            position = 0;
            blockProcess.step = 0;  // next spectrum operation
            blockProcess.steps = 0; // next stage, both counters cleared by Stretch::reset
            setTransposeSemitones(float(input.semitones), .18f);
            blockProcess.newSpectrum = true;
            blockProcess.timeFactor = 1.f;
            blockProcess.mappedFrequencies = freqMultiplier != 1.f;
            updateProcessSpectrumSteps();
            stft.analyse();
            const auto* spectrum = stft.spectrum(0);
            for (int k = 0; k < bands; ++k) _channelBands[k].input = spectrum[k];
        }

        // A and B are offset by three stages. Pair FFT with prediction,
        // and spread the eight sequential phase prediction passes across
        // the middle stages. Integer boundaries also cover non-divisible
        // hops such as 265 samples at 44.1 kHz.
        const size_t stage = blockProcess.steps;
        const size_t boundary = (stage + 1) * hop / 6;
        if (position == stage * hop / 6)
        {
            const size_t prediction = processSpectrumSteps - splitMainPrediction - 1;
            const size_t end[] {1, prediction - 1, prediction + 1, prediction + 4,
                                prediction + splitMainPrediction, processSpectrumSteps};
            const size_t limit = end[stage];
            auto& step = blockProcess.step;
            while (step < std::min(limit, prediction)) processSpectrum(step++);
            if (step < limit && step < prediction + splitMainPrediction)
            {
                const int stride = int(std::round(float(stft.fftSamples()) / float(hop)));
                if (stride > 0 && stride <= 16)
                {
                    const auto stop = std::min(limit, prediction + splitMainPrediction);
                    predict(int(bands*(step-prediction)/splitMainPrediction),
                            int(bands*(stop-prediction)/splitMainPrediction), stride);
                    step = stop;
                }
            }
            while (step < limit) processSpectrum(step++);
            if (stage == 5)
            {
                auto* spectrum = stft.spectrum(0);
                for (int k = 0; k < bands; ++k) spectrum[k] = _channelBands[k].output;
                stft.synthesise();
            }
        }
        const size_t length = std::min(boundary - position, size_t(frames) - i);
        stft.writeInput(0, length, input.samples + i);
        stft.moveInput(length);
        std::copy_n(tmpProcessBuffer.data() + position, length, output + i);
        i += length;
        position += length;
        if (position == boundary) ++blockProcess.steps;
    }
}
} // namespace signalsmith::stretch
