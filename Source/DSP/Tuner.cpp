#include "DSP/Tuner.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace worship
{

namespace
{
const char* kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
constexpr float kSilenceRmsThreshold = 0.001778f; // -55 dBFS RMS silence gate
constexpr float kYinConfidenceThresh = 0.15f;     // Rejects noisy/octave-ambiguous frames
}

ChromaticTuner::ChromaticTuner()
{
    fifoStorage.assign(static_cast<size_t>(kFifoCapacity), 0.0f);
    rollingWindow.assign(static_cast<size_t>(kAnalysisWindow), 0.0f);
    yinCmnd.assign(static_cast<size_t>(kAnalysisWindow / 2 + 2), 1.0f);
    reset();
}

void ChromaticTuner::prepare(double sampleRate)
{
    fs.store(std::max(8000.0, sampleRate), std::memory_order_relaxed);
    if (fifoStorage.size() != static_cast<size_t>(kFifoCapacity))
        fifoStorage.assign(static_cast<size_t>(kFifoCapacity), 0.0f);
    if (rollingWindow.size() != static_cast<size_t>(kAnalysisWindow))
        rollingWindow.assign(static_cast<size_t>(kAnalysisWindow), 0.0f);
    if (yinCmnd.size() != static_cast<size_t>(kAnalysisWindow / 2 + 2))
        yinCmnd.assign(static_cast<size_t>(kAnalysisWindow / 2 + 2), 1.0f);
    reset();
}

void ChromaticTuner::reset() noexcept
{
    fifo.reset();
    std::fill(rollingWindow.begin(), rollingWindow.end(), 0.0f);
    medianHist.fill(0.0f);
    medianCount    = 0;
    medianWriteIdx = 0;
    smoothedFreqHz = 0.0f;
    smoothedCents  = 0.0f;
    lastMidiNote   = -1;
    holdFrames     = 0;
}

void ChromaticTuner::pushSamplesFromAudioThread(const float* monoSamples, int numSamples) noexcept
{
    if (monoSamples == nullptr || numSamples <= 0)
        return;

    const int n = std::min(numSamples, kFifoCapacity);
    const auto scope = fifo.write(n);
    if (scope.blockSize1 > 0)
        juce::FloatVectorOperations::copy(fifoStorage.data() + scope.startIndex1,
                                          monoSamples, scope.blockSize1);
    if (scope.blockSize2 > 0)
        juce::FloatVectorOperations::copy(fifoStorage.data() + scope.startIndex2,
                                          monoSamples + scope.blockSize1, scope.blockSize2);
}

TunerResult ChromaticTuner::analyseOnUiThread(float refA4Hz)
{
    // 1. Drain newly arrived samples from lock-free ring buffer into rollingWindow
    const int available = fifo.getNumReady();
    if (available > 0)
    {
        const int toRead = std::min(available, kFifoCapacity);
        const auto scope = fifo.read(toRead);

        auto appendChunk = [this](const float* src, int count)
        {
            if (count <= 0)
                return;
            if (count >= kAnalysisWindow)
            {
                std::memcpy(rollingWindow.data(),
                            src + (count - kAnalysisWindow),
                            static_cast<size_t>(kAnalysisWindow) * sizeof(float));
            }
            else
            {
                const int keep = kAnalysisWindow - count;
                std::memmove(rollingWindow.data(),
                             rollingWindow.data() + count,
                             static_cast<size_t>(keep) * sizeof(float));
                std::memcpy(rollingWindow.data() + keep,
                            src,
                            static_cast<size_t>(count) * sizeof(float));
            }
        };

        appendChunk(fifoStorage.data() + scope.startIndex1, scope.blockSize1);
        appendChunk(fifoStorage.data() + scope.startIndex2, scope.blockSize2);
    }

    TunerResult result;

    // 2. RMS silence gate (-55 dBFS) on most recent 2048 samples so decay response stays snappy
    double sumSq = 0.0;
    const int rmsStart = kAnalysisWindow - 2048;
    for (int i = rmsStart; i < kAnalysisWindow; ++i)
    {
        const double s = static_cast<double>(rollingWindow[static_cast<size_t>(i)]);
        sumSq += s * s;
    }
    const float rms = static_cast<float>(std::sqrt(sumSq / 2048.0));

    if (rms < kSilenceRmsThreshold)
    {
        if (holdFrames > 0)
        {
            --holdFrames;
        }
        else
        {
            smoothedFreqHz = 0.0f;
            medianCount    = 0;
            lastMidiNote   = -1;
        }

        if (smoothedFreqHz <= 0.0f)
            return result;
    }

    // 3. YIN pitch detection (40 Hz .. 1400 Hz)
    const double sampleRate = fs.load(std::memory_order_relaxed);
    constexpr int halfW = kAnalysisWindow / 2; // 2048 frames
    const int minTau = std::max(8, static_cast<int>(std::floor(sampleRate / 1450.0)));
    const int maxTau = std::min(halfW - 2, static_cast<int>(std::ceil(sampleRate / 39.0)));

    float detectedHz = 0.0f;
    if (rms >= kSilenceRmsThreshold && maxTau > minTau + 2)
    {
        yinCmnd[0] = 1.0f;
        double runningSum = 0.0;
        const float* win = rollingWindow.data();

        for (int tau = 1; tau <= maxTau; ++tau)
        {
            float diff = 0.0f;
            const float* shifted = win + tau;
            for (int j = 0; j < halfW; ++j)
            {
                const float d = win[j] - shifted[j];
                diff += d * d;
            }
            runningSum += static_cast<double>(diff);
            yinCmnd[static_cast<size_t>(tau)] = (runningSum > 1.0e-12)
                ? static_cast<float>((static_cast<double>(diff) * static_cast<double>(tau)) / runningSum)
                : 1.0f;
        }

        // First local minimum below strict YIN threshold (< 0.15) avoids octave errors!
        int bestTau = -1;
        for (int tau = minTau; tau < maxTau; ++tau)
        {
            if (yinCmnd[static_cast<size_t>(tau)] < kYinConfidenceThresh)
            {
                while (tau + 1 < maxTau && yinCmnd[static_cast<size_t>(tau + 1)] < yinCmnd[static_cast<size_t>(tau)])
                    ++tau;
                bestTau = tau;
                break;
            }
        }

        if (bestTau > minTau && bestTau < maxTau)
        {
            // Parabolic interpolation around local minimum for sub-0.3 cent accuracy
            const float s0 = yinCmnd[static_cast<size_t>(bestTau - 1)];
            const float s1 = yinCmnd[static_cast<size_t>(bestTau)];
            const float s2 = yinCmnd[static_cast<size_t>(bestTau + 1)];
            const float denom = 2.0f * (2.0f * s1 - s2 - s0);
            float refinedTau = static_cast<float>(bestTau);
            if (std::abs(denom) > 1.0e-6f)
                refinedTau += std::clamp((s2 - s0) / denom, -0.5f, 0.5f);

            const float hz = static_cast<float>(sampleRate / static_cast<double>(refinedTau));
            if (hz >= 40.0f && hz <= 1400.0f)
                detectedHz = hz;
        }
    }

    if (detectedHz >= 40.0f && detectedHz <= 1400.0f)
    {
        // Reset median buffer immediately on large note jumps (> ~1.2 semitones) for instant response
        if (smoothedFreqHz <= 0.0f || std::abs(std::log2(detectedHz / smoothedFreqHz)) > 0.07f)
        {
            medianHist.fill(detectedHz);
            medianCount    = 1;
            medianWriteIdx = 1;
            smoothedFreqHz = detectedHz;
        }
        else
        {
            medianHist[static_cast<size_t>(medianWriteIdx)] = detectedHz;
            medianWriteIdx = (medianWriteIdx + 1) % static_cast<int>(medianHist.size());
            medianCount    = std::min(medianCount + 1, static_cast<int>(medianHist.size()));

            std::array<float, 5> sorted = medianHist;
            std::sort(sorted.begin(), sorted.begin() + medianCount);
            const float medFreq = sorted[static_cast<size_t>(medianCount / 2)];
            smoothedFreqHz = 0.60f * smoothedFreqHz + 0.40f * medFreq;
        }
        holdFrames = 14;
    }

    if (smoothedFreqHz >= 40.0f)
    {
        const double refA4     = std::clamp(static_cast<double>(refA4Hz), 432.0, 445.0);
        const double midiFloat = 69.0 + 12.0 * std::log2(static_cast<double>(smoothedFreqHz) / refA4);
        const int nearestMidi  = static_cast<int>(std::round(midiFloat));
        const float rawCents   = std::clamp(static_cast<float>((midiFloat - static_cast<double>(nearestMidi)) * 100.0),
                                            -50.0f, 50.0f);

        if (nearestMidi != lastMidiNote)
        {
            lastMidiNote  = nearestMidi;
            smoothedCents = rawCents;
        }
        else
        {
            smoothedCents = 0.55f * smoothedCents + 0.45f * rawCents;
        }

        const int noteIdx = ((nearestMidi % 12) + 12) % 12;
        const int octave  = (nearestMidi / 12) - 1;

        result.hasPitch    = true;
        result.frequencyHz = smoothedFreqHz;
        result.midiNote    = nearestMidi;
        result.cents       = smoothedCents;
        result.noteName    = juce::String(kNoteNames[noteIdx]) + juce::String(octave);
    }

    return result;
}

} // namespace worship
