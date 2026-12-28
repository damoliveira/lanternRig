#pragma once
#include <bit>
#include "Audio/CabRouting.h"
#include "Audio/ExtraProcessor.h"
#include "Audio/Spillover.h"
#include "Audio/AmbientHold.h"
#include "Audio/BlockProfiler.h"

#include <JuceHeader.h>
#include <vector>
#include "Audio/AssetLibraryManager.h"
#include "Audio/AssignManager.h"
#include "Audio/CallAudioBroadcaster.h"
#include "Audio/MidiControllerManager.h"
#include "Audio/RigState.h"
#include "Audio/ChainTransition.h"
#include "DSP/AmpSection.h"
#include "DSP/CabSection.h"
#include "DSP/DriveSection.h"
#include "DSP/DspUtils.h"
#include "DSP/GlobalOutputEq.h"
#include "DSP/StereoMonitor.h"
#include "DSP/LevelMatch.h"
#include "DSP/ChainEq.h"
#include "DSP/InputSection.h"
#include "DSP/ParallelCompressor.h"
#include "DSP/PitchSection.h"
#include "DSP/WahSection.h"
#include "DSP/StereoDelay.h"
#include "DSP/StereoModulation.h"
#include "DSP/StereoReverb.h"
#include "DSP/Tuner.h"
#include "DSP/WorshipMetronome.h"
#include "DSP/WorshipPadSynth.h"

namespace worship
{

/**
 * Owns JUCE AudioDeviceManager, configures WASAPI Exclusive (48 kHz / 128-192 smp)
 * or optional ASIO, elevates the real-time audio thread with Windows MMCSS "Pro Audio",
 * and runs the strict zero-allocation signal chain.
 */
class AudioEngine final : public juce::AudioIODeviceCallback,
                          public juce::MidiInputCallback
{
public:
    explicit AudioEngine(RigState& rigState);
    ~AudioEngine() override;

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    void initialiseAudio();
    void shutdownAudio();
    void reinitialiseAudio();
    void saveAudioSettings() const;

    bool isCurrentDeviceAsio() const noexcept;
    bool openAsioControlPanel();
    juce::StringArray getAvailableDeviceTypeNames();

    // CALL MODE (Secondary Virtual Mic Stream + Smart ASIO/Exclusive <-> Shared Switching)
    bool setCallModeEnabled(bool enable);
    void setCallTargetDeviceName(const juce::String& deviceName);
    juce::String getCallTargetDeviceName() const { return globalOutputEq.getCallTargetDeviceName(); }
    bool wasSwitchedToSharedForCall() const noexcept { return switchedPrimaryToSharedForCall; }
    CallAudioBroadcaster& getCallBroadcaster() noexcept { return callBroadcaster; }
    const CallAudioBroadcaster& getCallBroadcaster() const noexcept { return callBroadcaster; }

    /** Called periodically from the UI timer to free retired NAM/Track objects off the RT thread. */
    void performPeriodicHousekeeping();
    void resetTelemetryCounters() noexcept;
    const BlockProfiler& getBlockProfiler() const noexcept { return blockProfiler; }
    LevelMatch& getLevelMatch() noexcept { return levelMatch; }
    ChainEq& getChainEq() noexcept { return chainEq; }
    AmbientHold ambience;
    void preparePresetAmbience(uint64_t pinned);
    bool hasSpillover() const noexcept { return spill.active.load(std::memory_order_relaxed); }
    std::shared_ptr<ExtraProcessor> getExtraProcessor(int i) const { return extraProcessors[i]; }
    void clearOverloadAndAutoProtect() noexcept;

    juce::AudioDeviceManager& getDeviceManager() noexcept { return deviceManager; }
    const juce::AudioDeviceManager& getDeviceManager() const noexcept { return deviceManager; }

    ChromaticTuner&        getTuner() noexcept            { return tuner; }
    PitchSection&          getPitchSection() noexcept     { return pitchSection; }
    AmpSection& getOdNam(int index) noexcept { return odNam[index]; }
    AmpSection&            getAmpSection() noexcept     { return ampSection; }
    AmpSection&            getAmpSectionB() noexcept    { return ampSectionB; }
    CabSection&            getCabSection() noexcept     { return cabSection; }
    SignalChainGraph&      getSignalChainGraph() noexcept { return chainGraph; }
    GlobalOutputEq&        getGlobalOutputEq() noexcept { return globalOutputEq; }
    WorshipMetronome&      getMetronome() noexcept      { return metronome; }
    MidiControllerManager& getMidiController() noexcept { return midiController; }
    AssignManager&         getAssignManager() noexcept  { return assignManager; }

    juce::String getActiveDriverSummary() const;

    static void ensureWorkspaceFolders();
    static juce::File getAppDataDirectory();
    static juce::File getModelsDirectory();
    static juce::File getIrsDirectory();
    static juce::File getPresetsDirectory();
    static juce::File getLibraryDirectory();
    static juce::File getMidiMapFile();
    static juce::File getGlobalSettingsFile();

    // juce::AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    // juce::MidiInputCallback (lock-free MIDI CC Expression & MIDI Learn)
    void handleIncomingMidiMessage(juce::MidiInput* source, const juce::MidiMessage& message) override;

private:
    static constexpr int kMaxInternalBlockSize = 4096;

    bool tryOpenWithDeviceType(const juce::String& deviceTypeName,
                               double preferredRate,
                               int preferredBufferSize,
                               bool requireInput);
    juce::File getAudioSettingsFile() const;

    RigState& state;
    juce::AudioDeviceManager deviceManager;
    CallAudioBroadcaster     callBroadcaster;
    std::unique_ptr<juce::XmlElement> savedNormalAudioXml;
    bool                     switchedPrimaryToSharedForCall { false };
    MidiControllerManager    midiController;
    AssignManager            assignManager;
    SignalChainGraph         chainGraph;
    juce::CriticalSection instanceLock;
    std::array<std::shared_ptr<ExtraProcessor>,16> extraProcessors;
    std::vector<std::pair<uint64_t,std::shared_ptr<ExtraProcessor>>> retiredProcessors;
    uint64_t generation = 0;
    std::atomic<uint64_t> renderedGeneration {0};

    // Pre-allocated real-time scratch buffers (NEVER resized in audio callback)
    juce::AudioBuffer<float> monoBuffer;
    juce::AudioBuffer<float> stereoBuffer;
    juce::AudioBuffer<float> railBBuffer; // Parallel Path B stereo scratch buffer (pre-allocated!)
    std::vector<float>       sidechainEnvBuffer;
    std::vector<float>       metroScratchL;
    std::vector<float>       metroScratchR;

    // Real-time modular chain snapshot & clickless 15 ms graph-swap crossfade
    void executeChainLane(const ChainNodeType* nodes,
                          int count,
                          float* bufL,
                          float* bufR,
                          bool& isStereo,
                          CabRoute& route,
                          int numSamples,
                          uint64_t& executedMask,
                          bool profileStages,
                          juce::int64 stageTicks[6]) noexcept;

    ChainTransition transition;
    IrTapDelay irDelayA, irDelayB;
    std::array<MergeGains, ChainTopology::kMaxStages> mergeGains {};

    // Signal-chain DSP modules (Dual Amp A & Amp B!)
    InputSection           inputSection;
    ChromaticTuner         tuner;
    ParallelCompressor     parallelComp;
    PitchSection           pitchSection;
    WahSection             wahSection;
    DriveSection           driveSection;
    AmpSection odNam[2];
    AmpSection             ampSection  { AmpSlotId::AmpA };
    AmpSection             ampSectionB { AmpSlotId::AmpB };
    CabSection             cabSection;
    StereoModulation       stereoMod   { false };
    StereoModulation       stereoMod2  { true };
    std::unique_ptr<AmbienceBank> liveBank=std::make_unique<AmbienceBank>();
    std::vector<std::pair<uint64_t,std::unique_ptr<AmbienceBank>>> retiredBanks;
    Spillover spill;
    bool bankReady=false;
    WorshipPadSynth        worshipPadSynth;
    GlobalOutputEq         globalOutputEq;
    StereoMonitor          stereoMonitor;
    LevelMatch             levelMatch;
    ChainEq chainEq;
    WorshipMetronome       metronome;
    BrickwallSafetyLimiter safetyLimiter;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> soloBoostSmoothed  { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>         tunerMuteSmoothed  { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> masterGainSmoothed { 1.0f };

    // Output meters, CPU telemetry & Anti-Freeze Overload Watchdog
    MeterBallistics outMeterL;
    MeterBallistics outMeterR;
    double currentSampleRate       { 48000.0 };
    float  smoothedCpuPercent      { 0.0f };
    float  peakCpuPercent          { 0.0f };
    double profilerWindowSec       { 0.0 };
    BlockProfiler blockProfiler;
    float  windowWorstBlockMs      { 0.0f };
    float  windowStagePeakMs[6]    { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    double sustainedOverloadSec    { 0.0 };
    bool   lastOverloadTripLatched { false };
    bool   isInitialised           { false };
    void refreshMidiInputs();
    juce::StringArray attachedInputs;
    juce::MidiDeviceListConnection inputChanges=juce::MidiDeviceListConnection::make([this]
    {
        if(isInitialised) refreshMidiInputs();
    });
};

} // namespace worship
