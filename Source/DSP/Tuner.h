#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <vector>

namespace worship
{

struct TunerResult
{
    bool         hasPitch    { false };
    float        frequencyHz { 0.0f };
    int          midiNote    { 0 };
    float        cents       { 0.0f }; // -50 .. +50 cents
    juce::String noteName    { "--" };
};

/**
 * Studio-accurate Chromatic Guitar Tuner powered by the YIN pitch-detection algorithm.
 *
 * Strict RT separation:
 * - Audio thread ONLY copies pre-gate mono samples into a pre-allocated lock-free
 *   juce::AbstractFifo ring buffer (ZERO allocations, ZERO locks, ZERO analysis).
 * - UI timer thread drains the FIFO and runs 4096-sample YIN (40 Hz .. 1400 Hz)
 *   with -55 dBFS RMS gate, < 0.15 CMND confidence threshold, parabolic interpolation,
 *   5-frame median outlier rejection, exponential needle smoothing, and A4 432-445 Hz ref.
 */
class ChromaticTuner
{
public:
    ChromaticTuner();

    void prepare(double sampleRate);
    void reset() noexcept;

    /** Called on the REAL-TIME AUDIO THREAD: strictly lock-free, zero allocations. */
    void pushSamplesFromAudioThread(const float* monoSamples, int numSamples) noexcept;

    /** Called on the UI TIMER THREAD: drains FIFO and runs YIN pitch detection. */
    TunerResult analyseOnUiThread(float refA4Hz = 440.0f);

private:
    static constexpr int kFifoCapacity   = 16384;
    static constexpr int kAnalysisWindow = 4096; // 85.3 ms at 48 kHz -> accurate down to 40 Hz!

    std::atomic<double> fs { 48000.0 };

    // Pre-allocated lock-free SPSC ring buffer (Audio -> UI)
    juce::AbstractFifo fifo { kFifoCapacity };
    std::vector<float> fifoStorage;

    // UI-thread-only analysis buffers
    std::vector<float> rollingWindow;
    std::vector<float> yinCmnd;

    // Median-of-5 + exponential smoothing for jitter-free needle readability
    std::array<float, 5> medianHist {};
    int   medianCount    { 0 };
    int   medianWriteIdx { 0 };
    float smoothedFreqHz { 0.0f };
    float smoothedCents  { 0.0f };
    int   lastMidiNote   { -1 };
    int   holdFrames     { 0 };
};

} // namespace worship
