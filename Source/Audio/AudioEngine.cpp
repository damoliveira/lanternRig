#include "Audio/AudioEngine.h"

#include <algorithm>
#include <cmath>

#if JUCE_WINDOWS
    #include <windows.h>
    #include <avrt.h>

    namespace
    {
        struct MmcssProAudioGuard
        {
            HANDLE taskHandle { nullptr };

            MmcssProAudioGuard() noexcept
            {
                DWORD taskIndex = 0;
                taskHandle = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);
                if (taskHandle != nullptr)
                    AvSetMmThreadPriority(taskHandle, AVRT_PRIORITY_CRITICAL);
                // Reinforce thread priority explicitly for ASIO drivers (e.g., ASIO4ALL v2)
                SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
            }

            ~MmcssProAudioGuard() noexcept
            {
                if (taskHandle != nullptr)
                    AvRevertMmThreadCharacteristics(taskHandle);
            }

            MmcssProAudioGuard(const MmcssProAudioGuard&) = delete;
            MmcssProAudioGuard& operator=(const MmcssProAudioGuard&) = delete;
        };

        inline void ensureMmcssProAudioOnCurrentThread() noexcept
        {
            thread_local MmcssProAudioGuard guard;
            (void) guard;
        }
    }
#endif

namespace worship
{

AudioEngine::AudioEngine(RigState& rigState)
    : state(rigState)
{
    monoBuffer.setSize(1, kMaxInternalBlockSize, false, true, false);
    stereoBuffer.setSize(2, kMaxInternalBlockSize, false, true, false);
    railBBuffer.setSize(2, kMaxInternalBlockSize, false, true, false);
    sidechainEnvBuffer.assign(static_cast<size_t>(kMaxInternalBlockSize), 0.0f);
    metroScratchL.assign(static_cast<size_t>(kMaxInternalBlockSize), 0.0f);
    metroScratchR.assign(static_cast<size_t>(kMaxInternalBlockSize), 0.0f);
    chainGraph.bindInstances = [this](ChainTopology& topology)
    {
        const juce::ScopedLock lock(instanceLock);
        topology.generation = ++generation;
        topology.ambience=liveBank.get();
        for (int i=0;i<16;++i)
        {
            const auto id = ChainNodeType(int(ChainNodeType::Extra)+i);
            const bool placed = topology.contains(id);
            auto& owner = extraProcessors[i];
            auto& params = state.instances[i];
            if (owner && (!placed || owner->params!=params || owner->type!=topology.kind(id)))
                retiredProcessors.emplace_back(generation,std::move(owner));
            if (!placed) params.reset();
            if (placed && !owner)
            {
                if (!params) params = std::make_shared<RigState>();
                owner = std::make_shared<ExtraProcessor>(topology.kind(id),params);
                owner->prepare(state.sampleRate.load(),kMaxInternalBlockSize,std::max(16,int(state.bufferSize.load())));
            }
            topology.processors[i] = owner.get();
        }
    };
    chainGraph.publishTopology(chainGraph.getCurrentTopology());
}

AudioEngine::~AudioEngine()
{
    shutdownAudio();
}

juce::File AudioEngine::getAppDataDirectory()   { return AssetLibrary::getRootDirectory(); }
juce::File AudioEngine::getModelsDirectory()    { return AssetLibrary::getModelsDirectory(); }
juce::File AudioEngine::getIrsDirectory()       { return AssetLibrary::getIrsDirectory(); }
juce::File AudioEngine::getPresetsDirectory()   { return AssetLibrary::getPresetsDirectory(); }
juce::File AudioEngine::getLibraryDirectory()   { return AssetLibrary::getLibraryDirectory(); }
juce::File AudioEngine::getMidiMapFile()        { return AssetLibrary::getMidiMapFile(); }
juce::File AudioEngine::getGlobalSettingsFile() { return AssetLibrary::getGlobalSettingsFile(); }

void AudioEngine::ensureWorkspaceFolders()
{
    AssetLibrary::ensureWorkspaceFolders();
}

juce::File AudioEngine::getAudioSettingsFile() const
{
    return AssetLibrary::getAudioSettingsFile();
}

void AudioEngine::preparePresetAmbience(uint64_t pinned)
{
    const juce::ScopedLock lock(instanceLock);
    if (!bankReady) return;
    auto incoming=std::make_unique<AmbienceBank>();
    incoming->prepare(state.sampleRate.load(),kMaxInternalBlockSize,liveBank.get(),pinned);
    liveBank->seal(state,chainGraph.getCurrentTopology(),pinned,extraProcessors);
    retiredBanks.emplace_back(generation+1,std::move(liveBank));
    liveBank=std::move(incoming);
}

void AudioEngine::performPeriodicHousekeeping()
{
    const juce::ScopedLock lock(instanceLock);
    const auto done = renderedGeneration.load(std::memory_order_acquire);
    std::erase_if(retiredBanks,[done](const auto& entry)
    {
        return entry.first<=done && !entry.second->inTail.load(std::memory_order_acquire);
    });
    std::erase_if(retiredProcessors,[done](const auto& entry){ return entry.first<=done; });
    for (auto& slot : extraProcessors)
        if (slot && slot->amp) slot->amp->collectRetiredModels();
    const int freed = ampSection.collectRetiredModels()
                    + odNam[0].collectRetiredModels() + odNam[1].collectRetiredModels()
                    + ampSectionB.collectRetiredModels();
    if (freed > 0)
        state.reapedObjCount.fetch_add(static_cast<uint32_t>(freed), std::memory_order_relaxed);
}

void AudioEngine::resetTelemetryCounters() noexcept
{
    state.xrunCount.store(0u, std::memory_order_relaxed);
    state.nanFaultCount.store(0u, std::memory_order_relaxed);
    peakCpuPercent = smoothedCpuPercent;
    state.cpuPeakPercent.store(peakCpuPercent, std::memory_order_relaxed);
    windowWorstBlockMs = 0.0f;
    state.worstBlockMs.store(0.0f, std::memory_order_relaxed);
    for (float& s : windowStagePeakMs) s = 0.0f;
    state.stagePeakInputMs.store(0.0f, std::memory_order_relaxed);
    state.stagePeakPitchMs.store(0.0f, std::memory_order_relaxed);
    state.stagePeakDriveMs.store(0.0f, std::memory_order_relaxed);
    state.stagePeakAmpMs.store(0.0f, std::memory_order_relaxed);
    state.stagePeakCabMs.store(0.0f, std::memory_order_relaxed);
    state.stagePeakAmbMs.store(0.0f, std::memory_order_relaxed);
}

void AudioEngine::clearOverloadAndAutoProtect() noexcept
{
    sustainedOverloadSec    = 0.0;
    lastOverloadTripLatched = false;
    state.dspOverloadActive.store(false, std::memory_order_relaxed);
    state.autoProtectTripped.store(false, std::memory_order_relaxed);
}

bool AudioEngine::tryOpenWithDeviceType(const juce::String& deviceTypeName,
                                        double preferredRate,
                                        int preferredBufferSize,
                                        bool requireInput)
{
    bool typeExists = false;
    for (auto* type : deviceManager.getAvailableDeviceTypes())
    {
        if (type != nullptr && type->getTypeName() == deviceTypeName)
        {
            typeExists = true;
            break;
        }
    }
    if (!typeExists)
        return false;

    deviceManager.setCurrentAudioDeviceType(deviceTypeName, true);

    auto setup = deviceManager.getAudioDeviceSetup();
    setup.sampleRate = preferredRate;
    setup.bufferSize = preferredBufferSize;
    setup.useDefaultInputChannels  = requireInput;
    setup.useDefaultOutputChannels = true;
    setup.inputChannels.clear();
    if (requireInput)
        setup.inputChannels.setRange(0, 2, true);
    setup.outputChannels.clear();
    setup.outputChannels.setRange(0, 2, true);

    const auto err = deviceManager.setAudioDeviceSetup(setup, true);
    return err.isEmpty() && deviceManager.getCurrentAudioDevice() != nullptr;
}

void AudioEngine::initialiseAudio()
{
    if (isInitialised)
        return;

    ensureWorkspaceFolders();
    midiController.setMapFile(getMidiMapFile());
    midiController.loadFromDisk();
    midiController.loadProfiles();
    state.whammyMidiCc.store(midiController.getCcForTarget(MidiTarget::WhammyTreadle), std::memory_order_relaxed);

    globalOutputEq.setSettingsFile(getGlobalSettingsFile());
    globalOutputEq.loadFromDisk(state);

    std::unique_ptr<juce::XmlElement> savedState;
    const auto settingsFile = getAudioSettingsFile();
    if (settingsFile.existsAsFile())
        savedState = juce::XmlDocument::parse(settingsFile);

    bool opened = false;
    if (savedState != nullptr)
    {
        const auto err = deviceManager.initialise(2, 2, savedState.get(), false);
        opened = err.isEmpty() && deviceManager.getCurrentAudioDevice() != nullptr;
    }

    if (!opened)
    {
        deviceManager.initialise(0, 0, nullptr, false);

        const juce::String wasapiExclusive = "Windows Audio (Exclusive Mode)";
        const juce::String wasapiLowLat    = "Windows Audio (Low Latency Mode)";
        const juce::String wasapiShared    = "Windows Audio";

        opened = tryOpenWithDeviceType(wasapiExclusive, 48000.0, 128, true)
              || tryOpenWithDeviceType(wasapiExclusive, 48000.0, 192, true)
              || tryOpenWithDeviceType(wasapiLowLat,    48000.0, 128, true)
              || tryOpenWithDeviceType(wasapiLowLat,    48000.0, 192, true)
              || tryOpenWithDeviceType(wasapiShared,    48000.0, 192, true)
              || tryOpenWithDeviceType(wasapiExclusive, 48000.0, 128, false)
              || tryOpenWithDeviceType(wasapiShared,    48000.0, 192, false);

        if (!opened)
        {
            deviceManager.initialiseWithDefaultDevices(2, 2);
            if (deviceManager.getCurrentAudioDevice() == nullptr)
                deviceManager.initialiseWithDefaultDevices(0, 2);
        }
    }

    // Auto-enable available MIDI inputs so hardware expression pedals work out of the box
    attachedInputs.clear();
    refreshMidiInputs();

    deviceManager.addMidiInputDeviceCallback({}, this);
    deviceManager.addAudioCallback(this);
    isInitialised = true;
}

void AudioEngine::shutdownAudio()
{
    if (!isInitialised)
        return;

    // Ensure Call Mode is cleanly stopped and original ASIO/Exclusive setup is restored
    // BEFORE saving worshiprig_audio.xml so normal startup always stays low-latency!
    if (state.callModeEnabled.load(std::memory_order_relaxed) || switchedPrimaryToSharedForCall)
        setCallModeEnabled(false);
    else
        callBroadcaster.stopBroadcast();

    saveAudioSettings();
    globalOutputEq.saveToDisk(state);
    deviceManager.removeMidiInputDeviceCallback({}, this);
    deviceManager.removeAudioCallback(this);
    deviceManager.closeAudioDevice();
    ampSection.collectRetiredModels();
    ampSectionB.collectRetiredModels();
    isInitialised = false;
}

void AudioEngine::reinitialiseAudio()
{
    saveAudioSettings();
    if (isInitialised)
    {
        deviceManager.removeMidiInputDeviceCallback({}, this);
        deviceManager.removeAudioCallback(this);
        deviceManager.closeAudioDevice();
        isInitialised = false;
    }
    initialiseAudio();
}

bool AudioEngine::isCurrentDeviceAsio() const noexcept
{
    if (auto* dev = deviceManager.getCurrentAudioDevice())
        return dev->getTypeName().equalsIgnoreCase("ASIO");
    return false;
}

bool AudioEngine::openAsioControlPanel()
{
    if (auto* dev = deviceManager.getCurrentAudioDevice())
    {
        if (dev->hasControlPanel())
            return dev->showControlPanel();
    }
    return false;
}

juce::StringArray AudioEngine::getAvailableDeviceTypeNames()
{
    juce::StringArray names;
    for (auto* t : deviceManager.getAvailableDeviceTypes())
        if (t != nullptr)
            names.add(t->getTypeName());
    return names;
}

bool AudioEngine::setCallModeEnabled(bool enable)
{
    if (enable)
    {
        // 1. Smart 1-Click Main Audio Mode Switch: ASIO / Exclusive -> WASAPI Shared (so Discord/Meet can be heard!)
        const bool autoSwitch = state.callAutoSwitchShared.load(std::memory_order_relaxed);
        if (autoSwitch)
        {
            if (auto* curDev = deviceManager.getCurrentAudioDevice())
            {
                const auto curType = curDev->getTypeName();
                const bool blocksPcAudio = curType.equalsIgnoreCase("ASIO")
                                        || curType.containsIgnoreCase("Exclusive");
                if (blocksPcAudio)
                {
                    if (!switchedPrimaryToSharedForCall)
                        savedNormalAudioXml = deviceManager.createStateXml();

                    const juce::String prevOutName = curDev->getName();
                    const bool okShared = tryOpenWithDeviceType("Windows Audio", 48000.0, 256, true)
                                       || tryOpenWithDeviceType("Windows Audio", 48000.0, 480, true)
                                       || tryOpenWithDeviceType("Windows Audio", 48000.0, 0,   true)
                                       || tryOpenWithDeviceType("Windows Audio", 48000.0, 256, false);
                    if (okShared)
                    {
                        switchedPrimaryToSharedForCall = true;
                        // Re-enable MIDI inputs after device type switch
                        for (const auto& midiInfo : juce::MidiInput::getAvailableDevices())
                            deviceManager.setMidiInputDeviceEnabled(midiInfo.identifier, true);
                    }
                    (void) prevOutName;
                }
            }
        }

        // 2. Start secondary lock-free stream to VB-Cable (or selected virtual cable output)
        const juce::String prefTarget = globalOutputEq.getCallTargetDeviceName();
        const bool streamOk = callBroadcaster.startBroadcast(prefTarget, currentSampleRate);
        if (streamOk)
        {
            const auto activeName = callBroadcaster.getActiveTargetDeviceName();
            if (activeName.isNotEmpty() && activeName != prefTarget)
                globalOutputEq.setCallTargetDeviceName(activeName);
        }

        state.callStreamActive.store(streamOk, std::memory_order_relaxed);
        state.callModeEnabled.store(true, std::memory_order_relaxed);
        globalOutputEq.saveToDisk(state);
        return streamOk;
    }

    // Turning CALL MODE OFF:
    // 1. Close secondary virtual cable device completely (0% CPU, 0 background streams)
    callBroadcaster.stopBroadcast();
    state.callStreamActive.store(false, std::memory_order_relaxed);
    state.callModeEnabled.store(false, std::memory_order_relaxed);
    state.callSendPeakL.store(0.0f, std::memory_order_relaxed);
    state.callSendPeakR.store(0.0f, std::memory_order_relaxed);

    // 2. Restore original low-latency ASIO / Exclusive setup if we switched it
    if (switchedPrimaryToSharedForCall && savedNormalAudioXml != nullptr)
    {
        deviceManager.removeAudioCallback(this);
        deviceManager.initialise(2, 2, savedNormalAudioXml.get(), false);
        for (const auto& midiInfo : juce::MidiInput::getAvailableDevices())
            deviceManager.setMidiInputDeviceEnabled(midiInfo.identifier, true);
        deviceManager.addAudioCallback(this);
        switchedPrimaryToSharedForCall = false;
        savedNormalAudioXml.reset();
    }

    globalOutputEq.saveToDisk(state);
    return true;
}

void AudioEngine::setCallTargetDeviceName(const juce::String& deviceName)
{
    globalOutputEq.setCallTargetDeviceName(deviceName);
    globalOutputEq.saveToDisk(state);

    if (state.callModeEnabled.load(std::memory_order_relaxed))
    {
        const bool ok = callBroadcaster.startBroadcast(deviceName, currentSampleRate);
        state.callStreamActive.store(ok, std::memory_order_relaxed);
    }
}

void AudioEngine::refreshMidiInputs()
{
    juce::StringArray current;
    for(const auto& input:juce::MidiInput::getAvailableDevices())
    {
        current.add(input.identifier);
        auto& profile=midiController.registerPort(input.identifier,input.name);
        if(!attachedInputs.contains(input.identifier))
        {
            for(auto& v:profile.values) v=0;
            deviceManager.setMidiInputDeviceEnabled(input.identifier,true);
        }
    }
    for(const auto& old:attachedInputs)
        if(!current.contains(old))
        {
            deviceManager.setMidiInputDeviceEnabled(old,false);
            if(auto* profile=midiController.findPort(old))
            {
                profile->learning=-1;
                profile->previous.fill(0);
                profile->banks.fill(-1);
            }
        }
    attachedInputs=current;
}

void AudioEngine::handleIncomingMidiMessage(juce::MidiInput* source, const juce::MidiMessage& message)
{
    midiController.processIncomingMidiMessage(message,state,&assignManager,source ? source->getIdentifier() : juce::String{});
}

void AudioEngine::saveAudioSettings() const
{
    if (auto xml = deviceManager.createStateXml())
        xml->writeTo(getAudioSettingsFile());
}

juce::String AudioEngine::getActiveDriverSummary() const
{
    auto* dev = deviceManager.getCurrentAudioDevice();
    if (dev == nullptr)
        return "No Audio Device";

    auto typeName = dev->getTypeName();
    if (typeName == "Windows Audio (Exclusive Mode)")
        typeName = "WASAPI Exclusive";
    else if (typeName == "Windows Audio (Low Latency Mode)")
        typeName = "WASAPI Low-Lat";
    else if (typeName == "Windows Audio")
        typeName = "WASAPI Shared";

    const double srKhz = dev->getCurrentSampleRate() / 1000.0;
    const int bufSize  = dev->getCurrentBufferSizeSamples();
    return typeName + " | " + juce::String(bufSize) + " smp | " + juce::String(srKhz, 1) + " kHz";
}

void AudioEngine::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    if (device == nullptr)
        return;

    globalOutputEq.selectNamDevice(device->getTypeName() + "/" + device->getName(), state);
    auto inputName=device->getName();
    if(auto* type=deviceManager.getCurrentDeviceTypeObject(); type && type->hasSeparateInputsAndOutputs())
        inputName=type->getDeviceNames(true)[type->getIndexOfDevice(device,true)];
    globalOutputEq.selectInputDevice(inputName.isEmpty() ? juce::String{} : device->getTypeName()+"/"+inputName,state);
    currentSampleRate = std::max(8000.0, device->getCurrentSampleRate());
    const int blockSize = std::max(16, device->getCurrentBufferSizeSamples());

    state.sampleRate.store(currentSampleRate, std::memory_order_relaxed);
    state.bufferSize.store(blockSize, std::memory_order_relaxed);

    // Real Driver Round-Trip Latency = (Input Latency + Output Latency) / SampleRate
    const int inLat  = std::max(0, device->getInputLatencyInSamples());
    const int outLat = std::max(0, device->getOutputLatencyInSamples());
    const int effectiveRoundTripSmp = (inLat + outLat) > 0 ? (inLat + outLat) : (blockSize * 2);
    const float drvLatMs = static_cast<float>(
        (static_cast<double>(effectiveRoundTripSmp) / currentSampleRate) * 1000.0);
    state.driverLatencyMs.store(drvLatMs, std::memory_order_relaxed);
    state.dspLatencyMs.store(0.0f, std::memory_order_relaxed);
    state.latencyMs.store(drvLatMs, std::memory_order_relaxed);

    // Prepare DSP chain (off RT thread)
    inputSection.prepare(currentSampleRate, kMaxInternalBlockSize);
    tuner.prepare(currentSampleRate);
    parallelComp.prepare(currentSampleRate, kMaxInternalBlockSize);
    pitchSection.prepare(currentSampleRate, kMaxInternalBlockSize);
    wahSection.prepare(currentSampleRate, kMaxInternalBlockSize);
    driveSection.prepare(currentSampleRate, kMaxInternalBlockSize);
    ampSection.prepare(currentSampleRate, kMaxInternalBlockSize);
    ampSectionB.prepare(currentSampleRate, kMaxInternalBlockSize);
    for (auto& pedal : odNam) pedal.prepare(currentSampleRate, kMaxInternalBlockSize);
    // CRITICAL 64-128 smp ASIO optimization: pass actual host blockSize to CabSection so
    // juce::dsp::Convolution sizes its head FFT to 64/128 smp instead of 4096 smp!
    cabSection.prepare(currentSampleRate, blockSize);
    irDelayA.prepare(currentSampleRate);
    irDelayB.prepare(currentSampleRate);
    stereoMod.prepare(currentSampleRate, kMaxInternalBlockSize);
    stereoMod2.prepare(currentSampleRate, kMaxInternalBlockSize);
    worshipPadSynth.prepare(currentSampleRate, kMaxInternalBlockSize);
    globalOutputEq.prepare(currentSampleRate, kMaxInternalBlockSize);
    metronome.prepare(currentSampleRate, kMaxInternalBlockSize);
    safetyLimiter.prepare(currentSampleRate);
    stereoMonitor.prepare(currentSampleRate);
    levelMatch.prepare(currentSampleRate);
    chainEq.prepare(currentSampleRate);
    {
        const juce::ScopedLock lock(instanceLock);
        spill.prepare(currentSampleRate,kMaxInternalBlockSize);
        ambience.prepare(currentSampleRate,kMaxInternalBlockSize);
        liveBank->prepare(currentSampleRate,kMaxInternalBlockSize);
        transition.prepare(currentSampleRate);
        transition.setInitial(chainGraph.getCurrentTopology());
        bankReady=true;
        for (auto& slot : extraProcessors)
            if (slot) slot->prepare(currentSampleRate,kMaxInternalBlockSize,blockSize);
        for (auto& slot : retiredProcessors)
            slot.second->prepare(currentSampleRate,kMaxInternalBlockSize,blockSize);
    }
    callBroadcaster.preparePrimary(currentSampleRate);

    for (auto& gains : mergeGains)
        gains.prepare(currentSampleRate);

    soloBoostSmoothed.reset(currentSampleRate, 0.015); // Smooth 15 ms clean post-cab Solo Boost
    const float initSoloDb = std::clamp(state.soloBoostDb.load(std::memory_order_relaxed), 0.0f, 6.0f);
    soloBoostSmoothed.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(initSoloDb));

    tunerMuteSmoothed.reset(currentSampleRate, 0.012); // Smooth 12 ms zero-pop Tuner Mute fade
    tunerMuteSmoothed.setCurrentAndTargetValue(1.0f);

    masterGainSmoothed.reset(currentSampleRate, 0.015);
    const float initMasterDb = state.masterVolumeDb.load(std::memory_order_relaxed);
    const float initMasterLin = (initMasterDb <= -59.9f)
        ? 1.0e-5f
        : juce::Decibels::decibelsToGain(initMasterDb);
    masterGainSmoothed.setCurrentAndTargetValue(initMasterLin);

    outMeterL.reset();
    outMeterR.reset();
    smoothedCpuPercent      = 0.0f;
    peakCpuPercent          = 0.0f;
    sustainedOverloadSec    = 0.0;
    lastOverloadTripLatched = false;
}

void AudioEngine::audioDeviceStopped()
{
    globalOutputEq.selectInputDevice({},state);
    {
        const juce::ScopedLock lock(instanceLock);
        bankReady=false;
        spill.reset();
    }
    blockProfiler.reset();
    state.inputPeakLinear.store(0.0f, std::memory_order_relaxed);
    state.inputRmsLinear.store(0.0f, std::memory_order_relaxed);
    state.outputPeakL.store(0.0f, std::memory_order_relaxed);
    state.outputPeakR.store(0.0f, std::memory_order_relaxed);
    state.outputRmsL.store(0.0f, std::memory_order_relaxed);
    state.outputRmsR.store(0.0f, std::memory_order_relaxed);
    state.gateReductionDb.store(0.0f, std::memory_order_relaxed);
    state.compReductionDb.store(0.0f, std::memory_order_relaxed);
    state.delayDuckGrDb.store(0.0f, std::memory_order_relaxed);
    state.reverbDuckGrDb.store(0.0f, std::memory_order_relaxed);
    state.limiterGrDb.store(0.0f, std::memory_order_relaxed);
    state.limiterActive.store(false, std::memory_order_relaxed);
    state.cpuLoadPercent.store(0.0f, std::memory_order_relaxed);
    state.cpuPeakPercent.store(0.0f, std::memory_order_relaxed);
    state.activeModuleMask.store(0u, std::memory_order_relaxed);
    state.dspOverloadActive.store(false, std::memory_order_relaxed);
}

void AudioEngine::executeChainLane(const ChainNodeType* nodes,
                                   int count,
                                   float* bufL,
                                   float* bufR,
                                   bool& isStereo,
                                   CabRoute& route,
                                   int numSamples,
                                   uint64_t& executedMask,
                                   bool profileStages,
                                   juce::int64 stageTicks[6]) noexcept
{
    auto ensureMono = [&](float* l, float* r, bool& stereoFlag) noexcept
    {
        if (stereoFlag)
        {
            for (int i = 0; i < numSamples; ++i)
                l[i] = 0.5f * (l[i] + r[i]);
            stereoFlag = false;
        }
    };

    auto ensureStereo = [&](float* l, float* r, bool& stereoFlag) noexcept
    {
        if (!stereoFlag)
        {
            juce::FloatVectorOperations::copy(r, l, numSamples);
            stereoFlag = true;
        }
    };

    auto stageBucket = [](ChainNodeType n) noexcept -> int
    {
        switch (n)
        {
            case ChainNodeType::Eq:        return 4;
            case ChainNodeType::Gate:      return 0; // Input/Gate
            case ChainNodeType::Comp:
            case ChainNodeType::Pog:
            case ChainNodeType::Whammy:
            case ChainNodeType::Wah:
            case ChainNodeType::Mod:
            case ChainNodeType::Mod2:      return 1; // Pitch/Mod
            case ChainNodeType::Ts8:
            case ChainNodeType::Bb:        return 2; // Drives
            case ChainNodeType::AmpA:
            case ChainNodeType::AmpB:      return 3; // Amps
            case ChainNodeType::CabA:
            case ChainNodeType::CabB:
            case ChainNodeType::SoloBoost: return 4; // Cab IR
            case ChainNodeType::Delay:
            case ChainNodeType::Delay2:
            case ChainNodeType::Reverb:
            case ChainNodeType::Reverb2:   return 5; // Delay/Reverb
            default:                       return 0;
        }
    };

    for (int idx = 0; idx < count; ++idx)
    {
        const auto node = nodes[idx];
        if (node == ChainNodeType::None || node >= ChainNodeType::Count)
            continue;

        const auto signalPeak = [&] { return BlockProfiler::magnitude(bufL, isStereo ? bufR : nullptr, numSamples); };
        const float inputPeak = profileStages ? signalPeak() : 0.f;
        const juce::int64 t0 = profileStages ? juce::Time::getHighResolutionTicks() : 0;

        // Zero inter-pedal aliasing optimization when TS8 & BB sit directly adjacent on the same rail!
        if ((node == ChainNodeType::Ts8 || node == ChainNodeType::Bb) && (idx + 1 < count)
            && state.od1Model.load() != int(OdModel::Nam) && state.od2Model.load() != int(OdModel::Nam))
        {
            const auto nextNode = nodes[idx + 1];
            if ((node == ChainNodeType::Ts8 && nextNode == ChainNodeType::Bb)
                || (node == ChainNodeType::Bb && nextNode == ChainNodeType::Ts8))
            {
                ensureMono(bufL, bufR, isStereo);
                const bool bbFirstOrder = (node == ChainNodeType::Bb);
                driveSection.processStackedPair(bufL, numSamples, state, bbFirstOrder);
                executedMask |= (1u << static_cast<uint32_t>(ChainNodeType::Ts8));
                executedMask |= (1u << static_cast<uint32_t>(ChainNodeType::Bb));
                if (profileStages)
                {
                    const auto elapsed = juce::Time::getHighResolutionTicks() - t0;
                    stageTicks[2] += elapsed;
                    blockProfiler.record(ChainNodeType::None, elapsed, inputPeak, signalPeak());
                }
                ++idx;
                continue;
            }
        }

        executedMask |= (1ull << static_cast<uint32_t>(node));
        if (isExtra(node))
        {
            if (auto* processor = transition.current().processors[extraIndex(node)])
                processor->process(bufL,bufR,isStereo,route,sidechainEnvBuffer.data(),numSamples,state,&ambience);
        }
        else

        switch (node)
        {
            case ChainNodeType::Eq:
                chainEq.process(bufL, isStereo ? bufR : nullptr, numSamples, state.chainEq);
                break;
            case ChainNodeType::Gate:
                ensureMono(bufL, bufR, isStereo);
                inputSection.processNoiseGate(bufL, sidechainEnvBuffer.data(), numSamples, state);
                break;

            case ChainNodeType::Comp:
                ensureMono(bufL, bufR, isStereo);
                parallelComp.process(bufL, numSamples, state);
                break;

            case ChainNodeType::Pog:
                ensureMono(bufL, bufR, isStereo);
                pitchSection.processPog(bufL, numSamples, state);
                pitchSection.processOctave(bufL, numSamples, state);
                if (!transition.current().contains(ChainNodeType::Whammy))
                {
                    pitchSection.processWhammy(bufL, numSamples, state);
                    executedMask |= (1u << static_cast<uint32_t>(ChainNodeType::Whammy));
                }
                break;

            case ChainNodeType::Whammy:
                ensureMono(bufL, bufR, isStereo);
                pitchSection.processWhammy(bufL, numSamples, state);
                break;

            case ChainNodeType::Wah:
                ensureMono(bufL, bufR, isStereo);
                wahSection.process(bufL, sidechainEnvBuffer.data(), numSamples, state);
                break;

            case ChainNodeType::Ts8:
                ensureMono(bufL, bufR, isStereo);
                if (state.od2Model.load() == int(OdModel::Nam))
                {
                    driveSection.markTs8Sleeping();
                    odNam[1].processOd(bufL, numSamples, state, 1, state.ts8Enabled.load());
                }
                else
                    driveSection.processSingleTs8(bufL, numSamples, state);
                break;

            case ChainNodeType::Bb:
                ensureMono(bufL, bufR, isStereo);
                if (state.od1Model.load() == int(OdModel::Nam))
                {
                    driveSection.markBbSleeping();
                    odNam[0].processOd(bufL, numSamples, state, 0, state.bbEnabled.load());
                }
                else
                    driveSection.processSingleBb(bufL, numSamples, state);
                break;

            case ChainNodeType::AmpA:
                ensureMono(bufL, bufR, isStereo);
                ampSection.process(bufL, numSamples, state);
                route.visitAmp(state.ampEnabled.load(std::memory_order_relaxed)
                                && (ampSection.isNamCurrentlyActive() || ampSection.isDspAmpCurrentlyActive()),
                               ampSection.isFullRigActive());
                break;

            case ChainNodeType::AmpB:
                ensureMono(bufL, bufR, isStereo);
                ampSectionB.process(bufL, numSamples, state);
                route.visitAmp(state.ampBEnabled.load(std::memory_order_relaxed)
                                && (ampSectionB.isNamCurrentlyActive() || ampSectionB.isDspAmpCurrentlyActive()),
                               ampSectionB.isFullRigActive());
                break;

            case ChainNodeType::CabA:
            case ChainNodeType::CabB:
            {
                const bool b = node == ChainNodeType::CabB;
                (b ? state.cabBAutoBypassed : state.cabAutoBypassed).store(route.fullRig, std::memory_order_relaxed);
                const bool on = (b ? state.cabBEnabled : state.cabEnabled).load(std::memory_order_relaxed);
                // Bypassed blocks must never fold a stereo split back to mono.
                if (route.fullRig || (!on && isStereo))
                {
                    cabSection.skipSlot(b);
                    break;
                }
                ensureMono(bufL, bufR, isStereo);
                cabSection.processSlot(b, bufL, numSamples, state);
                break;
            }

            case ChainNodeType::SoloBoost:
                if (soloBoostSmoothed.isSmoothing() || std::abs(soloBoostSmoothed.getTargetValue() - 1.0f) > 1.0e-5f)
                {
                    if (isStereo)
                    {
                        for (int i = 0; i < numSamples; ++i)
                        {
                            const float sb = soloBoostSmoothed.getNextValue();
                            bufL[i] *= sb;
                            bufR[i] *= sb;
                        }
                    }
                    else
                    {
                        for (int i = 0; i < numSamples; ++i)
                            bufL[i] *= soloBoostSmoothed.getNextValue();
                    }
                }
                else
                {
                    soloBoostSmoothed.skip(numSamples);
                }
                break;

            case ChainNodeType::Mod:
                ensureStereo(bufL, bufR, isStereo);
                stereoMod.processStereo(bufL, bufR, numSamples, state);
                break;

            case ChainNodeType::Mod2:
                ensureStereo(bufL, bufR, isStereo);
                stereoMod2.processStereo(bufL, bufR, numSamples, state);
                break;

            case ChainNodeType::Delay:
            case ChainNodeType::Delay2:
            case ChainNodeType::Reverb:
            case ChainNodeType::Reverb2:
            {
                ensureStereo(bufL, bufR, isStereo);
                auto& bank=*transition.current().ambience;
                auto& controls=bank.controls(state);
                if (node==ChainNodeType::Delay || node==ChainNodeType::Delay2)
                    (node==ChainNodeType::Delay ? bank.delay : bank.delay2)->processStereo(
                        bufL,bufR,numSamples,controls,sidechainEnvBuffer.data(),&ambience);
                else
                    (node==ChainNodeType::Reverb ? bank.reverb : bank.reverb2)->processStereo(
                        bufL,bufR,numSamples,controls,sidechainEnvBuffer.data(),&ambience);
                break;
            }

            default:
                break;
        }

        if (profileStages)
        {
            const auto elapsed = juce::Time::getHighResolutionTicks() - t0;
            stageTicks[stageBucket(transition.current().kind(node))] += elapsed;
            blockProfiler.record(node, elapsed, inputPeak, signalPeak());
        }
    }
}

void AudioEngine::audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                                   int numInputChannels,
                                                   float* const* outputChannelData,
                                                   int numOutputChannels,
                                                   int numSamples,
                                                   const juce::AudioIODeviceCallbackContext& /*context*/)
{
    juce::ScopedNoDenormals noDenormals;

#if JUCE_WINDOWS
    ensureMmcssProAudioOnCurrentThread();
#endif

    if (numSamples <= 0)
        return;

    const auto startTicks = juce::Time::getHighResolutionTicks();

    for (int ch = 2; ch < numOutputChannels; ++ch)
    {
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear(outputChannelData[ch], numSamples);
    }

    const int selectedInCh = std::clamp(state.inputChannel.load(std::memory_order_relaxed), 0, 1);

    const bool tunerMuted = state.tunerEnabled.load(std::memory_order_relaxed)
                         && state.tunerMute.load(std::memory_order_relaxed);
    tunerMuteSmoothed.setTargetValue(tunerMuted ? 0.0f : 1.0f);

    const float soloDb = std::clamp(state.soloBoostDb.load(std::memory_order_relaxed), 0.0f, 6.0f);
    soloBoostSmoothed.setTargetValue(juce::Decibels::decibelsToGain(soloDb));

    const float masterDb = std::clamp(state.masterVolumeDb.load(std::memory_order_relaxed), -60.0f, 12.0f);
    const bool masterMuted = (masterDb <= -59.9f);
    masterGainSmoothed.setTargetValue(masterMuted ? 1.0e-5f : juce::Decibels::decibelsToGain(masterDb));

    float* monoPtr = monoBuffer.getWritePointer(0);
    float* outL    = stereoBuffer.getWritePointer(0);
    float* outR    = stereoBuffer.getWritePointer(1);
    float* railBL  = railBBuffer.getWritePointer(0);
    float* railBR  = railBBuffer.getWritePointer(1);

    auto* outgoing=transition.current().ambience;
    transition.poll(chainGraph);
    if (outgoing!=transition.current().ambience)
        spill.begin(outgoing,smoothedCpuPercent,state.autoProtectTripped.load());
    const bool profileStages = state.stageProfilerEnabled.load(std::memory_order_relaxed);
    juce::int64 stageTicks[6] { 0, 0, 0, 0, 0, 0 };

    uint32_t blockFaults = 0;
    float worstLimiterGrDb = 0.0f;
    bool blockLimited = false;
    uint64_t lastExecMask = 0u;

    int offset = 0;
    while (offset < numSamples)
    {
        const int chunk = transition.chunkSize(std::min(numSamples - offset, kMaxInternalBlockSize));
        const auto& rtTopology = transition.current();
        const bool reference = state.namReference.load() &&
            ((state.ampEnabled.load() && state.ampMode.load() == int(AmpMode::NAM)
              && state.namModelLoaded.load() && rtTopology.contains(ChainNodeType::AmpA))
          || (state.ampBEnabled.load() && state.ampBMode.load() == int(AmpMode::NAM)
              && state.namBModelLoaded.load() && rtTopology.contains(ChainNodeType::AmpB)));
        state.namReferenceActive.store(reference);
        CabRoute route;
        cabSection.beginBlock();

        // Anchored Stage 0: Mono Input Selection (Ch 1 or Ch 2)
        const float* srcIn = nullptr;
        if (numInputChannels > 0)
        {
            const int chIdx = (selectedInCh < numInputChannels) ? selectedInCh : 0;
            srcIn = inputChannelData[chIdx];
        }

        if (srcIn != nullptr)
            juce::FloatVectorOperations::copy(monoPtr, srcIn + offset, chunk);
        else
            juce::FloatVectorOperations::clear(monoPtr, chunk);

        // Render the metronome separately for the clean practice bus.
        metronome.renderBlock(metroScratchL.data(), metroScratchR.data(), chunk, state);

        // Anchored Stage 1A: Input Trim -> Meter/Clip -> DC Block -> Tuner Tap -> 80 Hz HPF -> Clean Sidechain Env
        const juce::int64 tIn0 = profileStages ? juce::Time::getHighResolutionTicks() : 0;
        inputSection.processInputConditioning(monoPtr, chunk, state, &tuner, sidechainEnvBuffer.data());
        ambience.detect(sidechainEnvBuffer.data(),chunk,state.ambientLevel.load());
        if (profileStages)
            stageTicks[0] += (juce::Time::getHighResolutionTicks() - tIn0);

        // =====================================================================
        // FREE MULTI-INSTANCE & MULTI-SPLIT SIGNAL CHAIN GRAPH (Up to 16 Stages!)
        // =====================================================================
        juce::FloatVectorOperations::copy(outL, monoPtr, chunk);
        bool railAStereo = false;
        uint64_t execMask = 0u;

        constexpr float kHalfPi = juce::MathConstants<float>::halfPi;
        constexpr float kQuarPi = juce::MathConstants<float>::halfPi * 0.5f;
        constexpr float kSqrt2  = 1.41421356f;

        for (int sIdx = 0; sIdx < rtTopology.stageCount; ++sIdx)
        {
            const auto& stage = rtTopology.stages[static_cast<size_t>(sIdx)];
            if (!stage.isParallel)
            {
                executeChainLane(stage.topNodes.data(), stage.topCount, outL, outR, railAStereo,
                                 route, chunk, execMask, profileStages, stageTicks);
            }
            else
            {
                // Copy current signal into pre-allocated parallel bottom rail scratch buffer
                juce::FloatVectorOperations::copy(railBL, outL, chunk);
                if (railAStereo)
                    juce::FloatVectorOperations::copy(railBR, outR, chunk);
                else
                    juce::FloatVectorOperations::copy(railBR, outL, chunk);
                bool railBStereo = railAStereo;

                auto topRoute = route.fork();
                auto bottomRoute = route.fork();
                executeChainLane(stage.topNodes.data(),    stage.topCount,    outL,   outR,   railAStereo,
                                 topRoute, chunk, execMask, profileStages, stageTicks);
                executeChainLane(stage.bottomNodes.data(), stage.bottomCount, railBL, railBR, railBStereo,
                                 bottomRoute, chunk, execMask, profileStages, stageTicks);

                if (!railAStereo)
                    juce::FloatVectorOperations::copy(outR, outL, chunk);
                if (!railBStereo)
                    juce::FloatVectorOperations::copy(railBR, railBL, chunk);

                const auto mix = route.merge(topRoute, bottomRoute, stage.topCount == 0, stage.bottomCount == 0);
                float kAL = 0.0f, kAR = 0.0f, kBL = 0.0f, kBR = 0.0f;
                if (mix == CabRoute::Mix::top)
                {
                    // Only Top Amp is active -> center Top lane cleanly to both L & R
                    kAL = 1.0f;
                    kAR = 1.0f;
                }
                else if (mix == CabRoute::Mix::bottom)
                {
                    // Only Bottom Amp is active -> center Bottom lane cleanly to both L & R
                    kBL = 1.0f;
                    kBR = 1.0f;
                }
                else
                {
                    // Equal-power stereo merge using this split group's own ParallelMergeConfig!
                    const float bal = std::clamp(stage.merge.balance, 0.0f, 1.0f);
                    const float gA  = std::cos(bal * kHalfPi) * juce::Decibels::decibelsToGain(std::clamp(stage.merge.levelTopDb, -24.0f, 12.0f));
                    const float gB  = std::sin(bal * kHalfPi) * juce::Decibels::decibelsToGain(std::clamp(stage.merge.levelBottomDb, -24.0f, 12.0f))
                                    * (stage.merge.phaseInvertBottom ? -1.0f : 1.0f);

                    const float thA = (std::clamp(stage.merge.panTop,    -1.0f, 1.0f) + 1.0f) * kQuarPi;
                    const float thB = (std::clamp(stage.merge.panBottom, -1.0f, 1.0f) + 1.0f) * kQuarPi;
                    const float pAL = std::cos(thA) * kSqrt2;
                    const float pAR = std::sin(thA) * kSqrt2;
                    const float pBL = std::cos(thB) * kSqrt2;
                    const float pBR = std::sin(thB) * kSqrt2;

                    kAL = gA * pAL;
                    kAR = gA * pAR;
                    kBL = gB * pBL;
                    kBR = gB * pBR;
                }

                const int orientation = stage.cabOrientation();
                if (orientation != 0)
                {
                    auto pair = stage.merge.irPair;
                    auto offsetMs = stage.merge.irDelayMs;
                    auto flip = stage.merge.irFlipB;
                    cabSection.readPreview(pair, offsetMs, flip);
                    const bool align = pair != 0 && pair == cabSection.pairId()
                        && mix == CabRoute::Mix::both && state.cabEnabled.load() && state.cabBEnabled.load()
                        && state.cabUseCustomIr.load() && state.cabUseCustomIrB.load()
                        && state.cabIrLoaded.load() && state.cabIrBLoaded.load()
                        && !state.cabAutoBypassed.load() && !state.cabBAutoBypassed.load();
                    const float ms = align ? offsetMs : 0.f;
                    irDelayA.process(orientation > 0 ? outL : railBL, orientation > 0 ? outR : railBR, chunk, -ms);
                    irDelayB.process(orientation > 0 ? railBL : outL, orientation > 0 ? railBR : outR, chunk, ms);
                    if (align && flip)
                    {
                        if (orientation > 0) { kBL = -kBL; kBR = -kBR; }
                        else { kAL = -kAL; kAR = -kAR; }
                    }
                }
                mergeGains[static_cast<size_t>(sIdx)].mix(outL, outR, railBL, railBR, chunk,
                                                          { kAL, kAR, kBL, kBR });
                railAStereo = true;
            }
        }

        if (!railAStereo)
            juce::FloatVectorOperations::copy(outR, outL, chunk);

        ambience.publish(chunk);
        outgoing=rtTopology.ambience;
        const bool replaceTail=transition.changingPreset();
        const float tailStart=replaceTail ? transition.remainingGain() : 1.f;
        if (transition.apply(outL, outR, chunk))
        {
            irDelayA.reset();
            irDelayB.reset();
            for (auto& gains : mergeGains)
                gains.initialized = false;
        }
        lastExecMask  = execMask;

        // Stage 6B-Mute: Smooth Guitar Tuner Mute Fade (12 ms) BEFORE Pad/Track/Click sum!
        const float muteFrom=tunerMuteSmoothed.getCurrentValue();
        if (tunerMuteSmoothed.isSmoothing() || tunerMuted)
        {
            for (int i = 0; i < chunk; ++i)
            {
                const float muteG = tunerMuteSmoothed.getNextValue();
                outL[i] *= muteG;
                outR[i] *= muteG;
            }
        }
        else
        {
            tunerMuteSmoothed.skip(chunk);
        }

        const float preview = state.previewTrimDb.load();
        auto active = state.activeMatchBlocks(execMask);
        for (auto bits = execMask >> int(ChainNodeType::Extra); bits; bits &= bits-1)
        {
            const int i = std::countr_zero(bits);
            if (auto* p = rtTopology.processors[i]; p && p->params->instanceOn && !(p->cab && p->params->cabAutoBypassed))
                active |= (1ull << (i+int(ChainNodeType::Extra)));
        }
        // The FX slot also executes Whammy when there is no standalone node.
        constexpr auto whammyBit = 1u << unsigned(ChainNodeType::Whammy);
        if ((active & whammyBit) && !rtTopology.contains(ChainNodeType::Whammy))
            active = (active & ~whammyBit) | (1u << unsigned(ChainNodeType::Pog));
        state.matchActiveMask.store(active, std::memory_order_relaxed);
        levelMatch.process(outL, outR, sidechainEnvBuffer.data(), chunk,
                           state.outputTrim(active, preview >= -12.f ? state.previewBlock.load() : -1, preview),
                           tunerMuted || masterMuted);

        // Tail owns its old trim. Keep it out of level matching but inside
        // tuner mute, global EQ, master and the final safety limiter.
        ambience.mix(outL,outR,chunk,muteFrom,tunerMuteSmoothed.getCurrentValue());
        spill.mix(outL,outR,chunk,smoothedCpuPercent,state.autoProtectTripped.load(),
                  muteFrom*tailStart,tunerMuteSmoothed.getCurrentValue()*
                  (replaceTail ? transition.remainingGain() : 1.f),ambience.duck());
        if (outgoing!=transition.current().ambience)
            spill.begin(outgoing,smoothedCpuPercent,state.autoProtectTripped.load());

        // Stage 6C: Built-In 12-Key Worship Pad Drone Synth (Preset-Independent, Post-Tuner-Mute!)
        worshipPadSynth.processAndSumStereo(outL, outR, chunk, state);

        // Stage 6D: Preset-Independent Global Output EQ (PHONES vs. PA / FOH) — guitar + pad
        globalOutputEq.processStereo(outL, outR, chunk, state);

        // Stage 6E: Clean Reference Practice Bus (POST-Tuner-Mute & POST-Global-EQ!)
        juce::FloatVectorOperations::add(outL, metroScratchL.data(), chunk);
        juce::FloatVectorOperations::add(outR, metroScratchR.data(), chunk);

        stereoMonitor.processWidth(outL, outR, chunk, state);
        // Stage 7: Stereo Master Volume -> NaN/Inf Sanitizer -> -1.0 dBFS Safety Limiter
        for (int i = 0; i < chunk; ++i)
        {
            const float g = masterGainSmoothed.getNextValue();
            if (masterMuted && !masterGainSmoothed.isSmoothing())
            {
                outL[i] = 0.0f;
                outR[i] = 0.0f;
            }
            else
            {
                outL[i] *= g;
                outR[i] *= g;
            }
        }

        blockFaults += sanitizeStereoBlock(outL, outR, chunk);

        safetyLimiter.processStereo(outL, outR, chunk);
        worstLimiterGrDb = std::min(worstLimiterGrDb, safetyLimiter.getLastBlockGainReductionDb());
        blockLimited = blockLimited || safetyLimiter.wasLimiting();

        // CALL MODE Secondary Lock-Free Stream Tap (ZERO allocations, ZERO locks, 0% CPU when OFF!)
        if (callBroadcaster.isBroadcastActive())
        {
            const float* rawIn1 = (numInputChannels >= 1 && inputChannelData[0] != nullptr)
                ? (inputChannelData[0] + offset)
                : nullptr;
            callBroadcaster.pushFromAudioThread(outL, outR, rawIn1, chunk, state);
        }

        stereoMonitor.monitor(outL, outR, chunk, state);
        outMeterL.update(outL, chunk, currentSampleRate);
        outMeterR.update(outR, chunk, currentSampleRate);

        if (numOutputChannels >= 1 && outputChannelData[0] != nullptr)
            juce::FloatVectorOperations::copy(outputChannelData[0] + offset, outL, chunk);

        if (numOutputChannels >= 2 && outputChannelData[1] != nullptr)
            juce::FloatVectorOperations::copy(outputChannelData[1] + offset, outR, chunk);

        offset += chunk;
    }

    if (blockFaults > 0)
        state.nanFaultCount.fetch_add(blockFaults, std::memory_order_relaxed);

    state.limiterGrDb.store(worstLimiterGrDb, std::memory_order_relaxed);
    state.limiterActive.store(blockLimited, std::memory_order_relaxed);
    state.outputPeakL.store(outMeterL.peak, std::memory_order_relaxed);
    state.outputPeakR.store(outMeterR.peak, std::memory_order_relaxed);
    state.outputRmsL.store(outMeterL.rms, std::memory_order_relaxed);
    state.outputRmsR.store(outMeterR.rms, std::memory_order_relaxed);

    // Guarantee true SLEEP (0% CPU) telemetry for every DSP block currently removed from SignalChainGraph!
    renderedGeneration.store(transition.current().generation,std::memory_order_release);
    auto wasExec = [lastExecMask](ChainNodeType n) noexcept -> bool
    {
        return (lastExecMask & (1ull << static_cast<uint32_t>(n))) != 0u;
    };
    if (!wasExec(ChainNodeType::Gate))      inputSection.markGateSleeping(state);
    if (!wasExec(ChainNodeType::Eq))        chainEq.sleep();
    if (!wasExec(ChainNodeType::Comp))      parallelComp.markSleeping(state);
    if (!wasExec(ChainNodeType::Pog))
    {
        pitchSection.markPogSleeping();
        pitchSection.resetOctave();
    }
    if (!wasExec(ChainNodeType::Whammy))    pitchSection.markWhammySleeping();
    if (!wasExec(ChainNodeType::Wah))       wahSection.markSleeping(state);
    if (!wasExec(ChainNodeType::Ts8))       driveSection.markTs8Sleeping();
    if (!wasExec(ChainNodeType::Bb))        driveSection.markBbSleeping();
    if (!wasExec(ChainNodeType::AmpA))      ampSection.markSleeping(state);
    if (!wasExec(ChainNodeType::AmpB))      ampSectionB.markSleeping(state);
    if (!wasExec(ChainNodeType::CabA)) state.cabAutoBypassed.store(false, std::memory_order_relaxed);
    if (!wasExec(ChainNodeType::CabB)) state.cabBAutoBypassed.store(false, std::memory_order_relaxed);
    if (!wasExec(ChainNodeType::Mod))       stereoMod.markSleeping();
    if (!wasExec(ChainNodeType::Mod2))      stereoMod2.markSleeping();
    auto& bank=*transition.current().ambience;
    auto& stereoDelay=*bank.delay;
    auto& stereoDelay2=*bank.delay2;
    auto& stereoReverb=*bank.reverb;
    auto& stereoReverb2=*bank.reverb2;
    if (!wasExec(ChainNodeType::Delay))     stereoDelay.markSleeping(state);
    if (!wasExec(ChainNodeType::Delay2))    stereoDelay2.markSleeping(state);
    if (!wasExec(ChainNodeType::Reverb))    stereoReverb.markSleeping(state);
    if (!wasExec(ChainNodeType::Reverb2))   stereoReverb2.markSleeping(state);

    // Publish live 17-module ACTIVE vs SLEEP (0%) status bitmask (zero locks, zero allocs)
    uint32_t modMask = 0u;
    if (ampSection.isNamCurrentlyActive() || ampSectionB.isNamCurrentlyActive()) modMask |= ActiveModuleBit::Nam;
    if (ampSection.isDspAmpCurrentlyActive())   modMask |= ActiveModuleBit::DspAmp;
    if (ampSectionB.isNamCurrentlyActive() || ampSectionB.isDspAmpCurrentlyActive()) modMask |= ActiveModuleBit::AmpB;
    if (driveSection.isCurrentlyActive()
        || (wasExec(ChainNodeType::Bb) && state.od1Model.load() == int(OdModel::Nam) && odNam[0].isNamCurrentlyActive())
        || (wasExec(ChainNodeType::Ts8) && state.od2Model.load() == int(OdModel::Nam) && odNam[1].isNamCurrentlyActive()))
        modMask |= ActiveModuleBit::Drives;
    if (pitchSection.isPogCurrentlyActive())    modMask |= ActiveModuleBit::Pog;
    if (pitchSection.isWhammyCurrentlyActive()) modMask |= ActiveModuleBit::Whammy;
    if (wahSection.isCurrentlyActive())         modMask |= ActiveModuleBit::Wah;
    if (parallelComp.isCurrentlyActive())       modMask |= ActiveModuleBit::Comp;
    if (cabSection.isCurrentlyActive())         modMask |= ActiveModuleBit::DualIr;
    if (stereoMod.isCurrentlyActive()    || stereoMod2.isCurrentlyActive())    modMask |= ActiveModuleBit::Mod;
    if (stereoDelay.isCurrentlyActive()  || stereoDelay2.isCurrentlyActive())  modMask |= ActiveModuleBit::Delay;
    if (stereoReverb.isCurrentlyActive() || stereoReverb2.isCurrentlyActive()) modMask |= ActiveModuleBit::Reverb;
    if (stereoReverb.isShimmerCurrentlyActive() || stereoReverb2.isShimmerCurrentlyActive()) modMask |= ActiveModuleBit::Shimmer;
    if (worshipPadSynth.isCurrentlyActive())    modMask |= ActiveModuleBit::Pad;
    state.activeModuleMask.store(modMask, std::memory_order_relaxed);

    // Sum serial conversion delays and use the longer path at each split.
    const auto laneLatency = [&](const auto& nodes, int count)
    {
        float total = 0;
        for (int i = 0; i < count; ++i)
            switch (nodes[size_t(i)])
            {
                case ChainNodeType::AmpA: total += ampSection.resamplingLatencyMs(); break;
                case ChainNodeType::AmpB: total += ampSectionB.resamplingLatencyMs(); break;
                case ChainNodeType::Bb:
                    if (state.od1Model.load() == int(OdModel::Nam)) total += odNam[0].resamplingLatencyMs();
                    break;
                case ChainNodeType::Ts8:
                    if (state.od2Model.load() == int(OdModel::Nam)) total += odNam[1].resamplingLatencyMs();
                    break;
                default: break;
            }
        return total;
    };
    float dspAddedMs = 0.0f;
    const auto& graph = transition.current();
    for (int i = 0; i < graph.stageCount; ++i)
    {
        const auto& stage = graph.stages[size_t(i)];
        dspAddedMs += std::max(laneLatency(stage.topNodes, stage.topCount),
                              laneLatency(stage.bottomNodes, stage.bottomCount));
    }
    if (pitchSection.isWhammyShiftingNow())
        dspAddedMs += pitchSection.getWhammyLatencyMs();
    const float drvMs = state.driverLatencyMs.load(std::memory_order_relaxed);
    state.dspLatencyMs.store(dspAddedMs, std::memory_order_relaxed);
    state.latencyMs.store(drvMs + dspAddedMs, std::memory_order_relaxed);

    const auto endTicks = juce::Time::getHighResolutionTicks();
    const double elapsedSec = juce::Time::highResolutionTicksToSeconds(endTicks - startTicks);
    const double budgetSec  = static_cast<double>(numSamples) / currentSampleRate;
    blockProfiler.finish(profileStages, budgetSec,
                         profileStages ? double(juce::Time::getHighResolutionTicksPerSecond()) : 0.);
    const float  elapsedMs  = static_cast<float>(elapsedSec * 1000.0);
    const float  budgetMs   = static_cast<float>(budgetSec  * 1000.0);
    const float  instantCpu = static_cast<float>((elapsedSec / std::max(1.0e-6, budgetSec)) * 100.0);

    smoothedCpuPercent = 0.90f * smoothedCpuPercent + 0.10f * std::clamp(instantCpu, 0.0f, 100.0f);
    state.cpuLoadPercent.store(smoothedCpuPercent, std::memory_order_relaxed);
    state.audioBudgetMs.store(budgetMs, std::memory_order_relaxed);

    // Rolling 1-second Worst-Case Block Peak Profiler (always active, zero allocs!)
    windowWorstBlockMs = std::max(windowWorstBlockMs, elapsedMs);
    if (profileStages)
    {
        for (int s = 0; s < 6; ++s)
        {
            const float stMs = static_cast<float>(juce::Time::highResolutionTicksToSeconds(stageTicks[s]) * 1000.0);
            windowStagePeakMs[s] = std::max(windowStagePeakMs[s], stMs);
        }
    }
    profilerWindowSec += budgetSec;
    if (profilerWindowSec >= 1.0)
    {
        state.worstBlockMs.store(windowWorstBlockMs, std::memory_order_relaxed);
        windowWorstBlockMs = elapsedMs;
        if (profileStages)
        {
            state.stagePeakInputMs.store(windowStagePeakMs[0], std::memory_order_relaxed);
            state.stagePeakPitchMs.store(windowStagePeakMs[1], std::memory_order_relaxed);
            state.stagePeakDriveMs.store(windowStagePeakMs[2], std::memory_order_relaxed);
            state.stagePeakAmpMs.store(windowStagePeakMs[3],   std::memory_order_relaxed);
            state.stagePeakCabMs.store(windowStagePeakMs[4],   std::memory_order_relaxed);
            state.stagePeakAmbMs.store(windowStagePeakMs[5],   std::memory_order_relaxed);
            for (float& sp : windowStagePeakMs) sp = 0.0f;
        }
        profilerWindowSec = 0.0;
    }
    else if (elapsedMs > state.worstBlockMs.load(std::memory_order_relaxed))
    {
        // Immediate upward spike visibility without waiting for the 1s window to close
        state.worstBlockMs.store(elapsedMs, std::memory_order_relaxed);
    }

    // Peak DSP % with ~2.5 s exponential release
    const float peakDecay = static_cast<float>(std::exp(-budgetSec / 2.5));
    peakCpuPercent = std::max(std::clamp(instantCpu, 0.0f, 150.0f), peakCpuPercent * peakDecay);
    state.cpuPeakPercent.store(std::min(100.0f, peakCpuPercent), std::memory_order_relaxed);

    // Real-time XRun / Overrun detection (callback exceeded 95% of audio buffer deadline)
    if (elapsedMs > budgetMs * 0.95f)
        state.xrunCount.fetch_add(1u, std::memory_order_relaxed);

    // Graceful Anti-Freeze Overload Watchdog (>92% budget for >1.5 s continuous)
    if (instantCpu > 92.0f)
    {
        sustainedOverloadSec += budgetSec;
        if (sustainedOverloadSec >= 1.5)
        {
            state.dspOverloadActive.store(true, std::memory_order_relaxed);
            if (!lastOverloadTripLatched)
            {
                lastOverloadTripLatched = true;
                state.xrunCount.fetch_add(1u, std::memory_order_relaxed);
            }
            if (state.autoProtectEnabled.load(std::memory_order_relaxed))
                state.autoProtectTripped.store(true, std::memory_order_relaxed);
        }
    }
    else
    {
        sustainedOverloadSec = std::max(0.0, sustainedOverloadSec - budgetSec * 2.0);
        if (sustainedOverloadSec <= 0.01)
        {
            lastOverloadTripLatched = false;
            if (!state.autoProtectTripped.load(std::memory_order_relaxed))
                state.dspOverloadActive.store(false, std::memory_order_relaxed);
        }
    }
}

} // namespace worship
