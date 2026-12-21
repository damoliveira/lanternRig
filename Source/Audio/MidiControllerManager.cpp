#include "Audio/MidiControllerManager.h"
#include <algorithm>
#include <cmath>

namespace worship
{

MidiControllerManager::MidiControllerManager()
{
    for (auto& slot : ccSlots)
        slot.store(0ull, std::memory_order_relaxed);
    prevCcValues.fill(0);
    // Default out-of-the-box expression pedal mapping: CC 11 -> Whammy Treadle
    setMapping(11, MidiTarget::WhammyTreadle, MidiTriggerMode::Toggle);
}

uint64_t MidiControllerManager::packSlot(const MidiMappingEntry& e) noexcept
{
    if (e.target == MidiTarget::None && e.doubleTapTarget == MidiTarget::None && e.longPressTarget == MidiTarget::None)
        return 0ull;

    const uint64_t t1   = static_cast<uint64_t>(static_cast<int>(e.target)          & 0xFF);
    const uint64_t t2   = static_cast<uint64_t>(static_cast<int>(e.doubleTapTarget) & 0xFF);
    const uint64_t t3   = static_cast<uint64_t>(static_cast<int>(e.longPressTarget) & 0xFF);
    const uint64_t mode = static_cast<uint64_t>(static_cast<int>(e.triggerMode)     & 0x03);
    const uint64_t inst = e.instantTap ? 1ull : 0ull;
    return (1ull << 27) | (inst << 26) | (mode << 24) | (t3 << 16) | (t2 << 8) | t1;
}

MidiMappingEntry MidiControllerManager::unpackSlot(int ccNum, uint64_t packed) noexcept
{
    MidiMappingEntry e;
    e.ccNumber = ccNum;
    if ((packed & (1ull << 27)) == 0ull)
        return e;

    auto decode = [](int raw) noexcept -> MidiTarget
    {
        return (raw > 0 && raw < static_cast<int>(MidiTarget::Count))
            ? static_cast<MidiTarget>(raw)
            : MidiTarget::None;
    };

    e.target          = decode(static_cast<int>(packed & 0xFFull));
    e.doubleTapTarget = decode(static_cast<int>((packed >> 8) & 0xFFull));
    e.longPressTarget = decode(static_cast<int>((packed >> 16) & 0xFFull));
    const int m       = static_cast<int>((packed >> 24) & 0x03ull);
    e.triggerMode     = (m == static_cast<int>(MidiTriggerMode::Switch)) ? MidiTriggerMode::Switch : MidiTriggerMode::Toggle;
    e.instantTap      = ((packed & (1ull << 26)) != 0ull);
    return e;
}

void MidiControllerManager::setMapFile(const juce::File& file)
{
    mapFile = file;
}

void MidiControllerManager::resetDefaults()
{
    for (auto& slot : ccSlots)
        slot.store(0ull, std::memory_order_relaxed);
    channelFilter.store(0, std::memory_order_relaxed);
    doubleTapWindowMs.store(300, std::memory_order_relaxed);
    longPressThresholdMs.store(600, std::memory_order_relaxed);
    setMapping(11, MidiTarget::WhammyTreadle, MidiTriggerMode::Toggle);
    saveToDisk();
}

void MidiControllerManager::clearAllMappings()
{
    for (auto& slot : ccSlots)
        slot.store(0ull, std::memory_order_relaxed);
    saveToDisk();
}

void MidiControllerManager::setGlobalLearnMode(bool active) noexcept
{
    globalLearnMode.store(active, std::memory_order_relaxed);
    if (!active)
        disarmLearn();
}

void MidiControllerManager::armTargetForLearn(MidiTarget target) noexcept
{
    rawCcLearnArmed.store(false, std::memory_order_relaxed);
    armedTarget.store(static_cast<int>(target), std::memory_order_release);
}

void MidiControllerManager::setMapping(int ccNum, MidiTarget target, MidiTriggerMode mode) noexcept
{
    if (ccNum < 0 || ccNum >= kNumCc)
        return;

    if (target != MidiTarget::None)
        clearTargetMapping(target);

    auto cur = unpackSlot(ccNum, ccSlots[static_cast<size_t>(ccNum)].load(std::memory_order_relaxed));
    cur.target      = target;
    cur.triggerMode = mode;
    if (!isButtonTarget(target))
    {
        cur.doubleTapTarget = MidiTarget::None;
        cur.longPressTarget = MidiTarget::None;
        cur.instantTap      = false;
    }
    ccSlots[static_cast<size_t>(ccNum)].store(packSlot(cur), std::memory_order_release);
}

void MidiControllerManager::setMultiMapping(const MidiMappingEntry& entry) noexcept
{
    if (entry.ccNumber < 0 || entry.ccNumber >= kNumCc)
        return;
    MidiMappingEntry sanitized = entry;
    if (sanitized.target != MidiTarget::None && !isButtonTarget(sanitized.target))
    {
        sanitized.doubleTapTarget = MidiTarget::None;
        sanitized.longPressTarget = MidiTarget::None;
        sanitized.instantTap      = false;
    }
    ccSlots[static_cast<size_t>(sanitized.ccNumber)].store(packSlot(sanitized), std::memory_order_release);
}

void MidiControllerManager::clearCcMapping(int ccNum) noexcept
{
    if (ccNum >= 0 && ccNum < kNumCc)
        ccSlots[static_cast<size_t>(ccNum)].store(0ull, std::memory_order_release);
}

void MidiControllerManager::clearTargetMapping(MidiTarget target) noexcept
{
    if (target == MidiTarget::None)
        return;

    for (int cc = 0; cc < kNumCc; ++cc)
    {
        auto e = unpackSlot(cc, ccSlots[static_cast<size_t>(cc)].load(std::memory_order_relaxed));
        if (e.target == target)
        {
            e.target = MidiTarget::None;
            ccSlots[static_cast<size_t>(cc)].store(packSlot(e), std::memory_order_release);
        }
    }
}

void MidiControllerManager::setCcTriggerMode(int ccNum, MidiTriggerMode mode) noexcept
{
    if (ccNum < 0 || ccNum >= kNumCc)
        return;

    auto e = unpackSlot(ccNum, ccSlots[static_cast<size_t>(ccNum)].load(std::memory_order_relaxed));
    if (e.target != MidiTarget::None || e.doubleTapTarget != MidiTarget::None || e.longPressTarget != MidiTarget::None)
    {
        e.triggerMode = mode;
        ccSlots[static_cast<size_t>(ccNum)].store(packSlot(e), std::memory_order_release);
    }
}

int MidiControllerManager::getCcForTarget(MidiTarget target) const noexcept
{
    if (target == MidiTarget::None)
        return -1;

    for (int cc = 0; cc < kNumCc; ++cc)
    {
        const auto e = unpackSlot(cc, ccSlots[static_cast<size_t>(cc)].load(std::memory_order_relaxed));
        if (e.target == target || e.doubleTapTarget == target || e.longPressTarget == target)
            return cc;
    }
    return -1;
}

MidiMappingEntry MidiControllerManager::getMappingForCc(int ccNum) const noexcept
{
    if (ccNum < 0 || ccNum >= kNumCc)
        return {};
    return unpackSlot(ccNum, ccSlots[static_cast<size_t>(ccNum)].load(std::memory_order_relaxed));
}

std::vector<MidiMappingEntry> MidiControllerManager::getAllMappings() const
{
    std::vector<MidiMappingEntry> list;
    for (int cc = 0; cc < kNumCc; ++cc)
    {
        const auto e = unpackSlot(cc, ccSlots[static_cast<size_t>(cc)].load(std::memory_order_relaxed));
        if (e.target != MidiTarget::None || e.doubleTapTarget != MidiTarget::None || e.longPressTarget != MidiTarget::None)
            list.push_back(e);
    }
    return list;
}

void MidiControllerManager::loadFromDisk()
{
    if (mapFile == juce::File() || !mapFile.existsAsFile())
    {
        resetDefaults();
        return;
    }

    const auto parsed = juce::JSON::parse(mapFile);
    auto* obj = parsed.getDynamicObject();
    if (obj == nullptr)
    {
        resetDefaults();
        return;
    }

    for (auto& slot : ccSlots)
        slot.store(0ull, std::memory_order_relaxed);

    if (obj->hasProperty("channelFilter"))
        setChannelFilter(static_cast<int>(obj->getProperty("channelFilter")));
    if (obj->hasProperty("doubleTapWindowMs"))
        setDoubleTapWindowMs(static_cast<int>(obj->getProperty("doubleTapWindowMs")));
    if (obj->hasProperty("longPressThresholdMs"))
        setLongPressThresholdMs(static_cast<int>(obj->getProperty("longPressThresholdMs")));

    if (obj->hasProperty("mappings"))
    {
        if (auto* arr = obj->getProperty("mappings").getArray())
        {
            for (const auto& item : *arr)
            {
                if (auto* mObj = item.getDynamicObject())
                {
                    MidiMappingEntry e;
                    e.ccNumber        = static_cast<int>(mObj->getProperty("cc"));
                    e.target          = targetFromKey(mObj->getProperty("target").toString());
                    e.doubleTapTarget = mObj->hasProperty("doubleTapTarget") ? targetFromKey(mObj->getProperty("doubleTapTarget").toString()) : MidiTarget::None;
                    e.longPressTarget = mObj->hasProperty("longPressTarget") ? targetFromKey(mObj->getProperty("longPressTarget").toString()) : MidiTarget::None;
                    const auto modeStr = mObj->getProperty("triggerMode").toString();
                    e.triggerMode     = (modeStr == "Switch") ? MidiTriggerMode::Switch : MidiTriggerMode::Toggle;
                    e.instantTap      = mObj->hasProperty("instantTap") ? static_cast<bool>(mObj->getProperty("instantTap")) : false;
                    if (e.ccNumber >= 0 && e.ccNumber < kNumCc)
                        setMultiMapping(e);
                }
            }
        }
    }
}

void MidiControllerManager::saveToDisk() const
{
    if (mapFile == juce::File())
        return;

    auto* root = new juce::DynamicObject();
    root->setProperty("schemaVersion", 2);
    root->setProperty("channelFilter", getChannelFilter());
    root->setProperty("doubleTapWindowMs", getDoubleTapWindowMs());
    root->setProperty("longPressThresholdMs", getLongPressThresholdMs());

    juce::Array<juce::var> mappingsArr;
    for (const auto& entry : getAllMappings())
    {
        auto* mObj = new juce::DynamicObject();
        mObj->setProperty("cc", entry.ccNumber);
        mObj->setProperty("target", getTargetKey(entry.target));
        mObj->setProperty("doubleTapTarget", getTargetKey(entry.doubleTapTarget));
        mObj->setProperty("longPressTarget", getTargetKey(entry.longPressTarget));
        mObj->setProperty("triggerMode", entry.triggerMode == MidiTriggerMode::Switch ? "Switch" : "Toggle");
        mObj->setProperty("instantTap", entry.instantTap);
        mappingsArr.add(juce::var(mObj));
    }
    root->setProperty("mappings", mappingsArr);

    mapFile.getParentDirectory().createDirectory();
    mapFile.replaceWithText(juce::JSON::toString(juce::var(root), false));
}

bool MidiControllerManager::consumePendingBankAndPatch(int& outBank, int& outPatch) noexcept
{
    const int packed = pendingBankAndPatch.exchange(-1, std::memory_order_acq_rel);
    if (packed < 0)
        return false;
    outBank  = (packed >> 8) - 1; // -1 = stay in active bank, >=0 = target bank index
    outPatch = (packed & 0xFF);
    return true;
}

void MidiControllerManager::pushGestureEdgeLockFree(uint8_t cc, bool pressed, double timeMs) noexcept
{
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    gestureFifo.prepareToWrite(1, start1, size1, start2, size2);
    if (size1 > 0)
    {
        gestureQueue[static_cast<size_t>(start1)] = { cc, static_cast<uint8_t>(pressed ? 1 : 0), timeMs };
        gestureFifo.finishedWrite(1);
    }
}

// =============================================================================
// REAL-TIME MIDI CALLBACK (100% LOCK-FREE & ZERO ALLOCATION)
// =============================================================================
void MidiControllerManager::processIncomingMidiMessage(const juce::MidiMessage& message,
                                                       RigState& state,
                                                       AssignManager* assignManager) noexcept
{
    const int filterCh = channelFilter.load(std::memory_order_relaxed);
    if (filterCh > 0 && message.getChannel() != filterCh)
        return;

    // 1. MIDI Program Change (PC 0..127) + optional preceding Bank Select (CC 0 / CC 32)
    if (message.isProgramChange())
    {
        const int pc   = std::clamp(message.getProgramChangeNumber(), 0, 127);
        const int bank = midiHasBankSelected ? std::clamp(midiBankSelected, 0, 127) : -1;
        midiHasBankSelected = false;
        const int packed = ((bank + 1) << 8) | pc;
        pendingBankAndPatch.store(packed, std::memory_order_release);
        pendingProgramChange.store(pc, std::memory_order_release);
        return;
    }

    // 2. MIDI Control Change (CC 0..127)
    if (!message.isController())
        return;

    const int ccNum = std::clamp(message.getControllerNumber(), 0, kNumCc - 1);
    const int ccVal = std::clamp(message.getControllerValue(), 0, 127);

    // 2a. Row-level Raw CC Capture inside Multi-Action MIDI Map Dialog
    if (rawCcLearnArmed.exchange(false, std::memory_order_acq_rel))
    {
        capturedRawCc.store(ccNum, std::memory_order_release);
        prevCcValues[static_cast<size_t>(ccNum)] = static_cast<uint8_t>(ccVal);
        return;
    }

    // 2b. Global Learn OR Whammy-local Learn
    int armed = armedTarget.load(std::memory_order_acquire);
    if (armed == 0 && state.whammyMidiLearn.load(std::memory_order_relaxed))
        armed = static_cast<int>(MidiTarget::WhammyTreadle);

    if (armed > 0 && armed < static_cast<int>(MidiTarget::Count))
    {
        const auto target = static_cast<MidiTarget>(armed);
        for (int i = 0; i < kNumCc; ++i)
        {
            auto existing = unpackSlot(i, ccSlots[static_cast<size_t>(i)].load(std::memory_order_relaxed));
            if (existing.target == target)
            {
                existing.target = MidiTarget::None;
                ccSlots[static_cast<size_t>(i)].store(packSlot(existing), std::memory_order_release);
            }
        }

        auto slotCfg = unpackSlot(ccNum, ccSlots[static_cast<size_t>(ccNum)].load(std::memory_order_relaxed));
        slotCfg.target      = target;
        slotCfg.triggerMode = MidiTriggerMode::Toggle;
        if (!isButtonTarget(target))
        {
            slotCfg.doubleTapTarget = MidiTarget::None;
            slotCfg.longPressTarget = MidiTarget::None;
            slotCfg.instantTap      = false;
        }
        ccSlots[static_cast<size_t>(ccNum)].store(packSlot(slotCfg), std::memory_order_release);
        armedTarget.store(0, std::memory_order_release);
        state.whammyMidiLearn.store(false, std::memory_order_relaxed);

        if (target == MidiTarget::WhammyTreadle)
            state.whammyMidiCc.store(ccNum, std::memory_order_relaxed);

        lastLearnedCc.store(ccNum, std::memory_order_relaxed);
        lastLearnedTarget.store(armed, std::memory_order_relaxed);
        mappingDirtyToSave.store(true, std::memory_order_release);
        uiSyncDirty.store(true, std::memory_order_release);
        prevCcValues[static_cast<size_t>(ccNum)] = static_cast<uint8_t>(ccVal);
        return;
    }

    // 2c. Normal CC Dispatch
    const uint8_t prevVal = prevCcValues[static_cast<size_t>(ccNum)];
    prevCcValues[static_cast<size_t>(ccNum)] = static_cast<uint8_t>(ccVal);

    const auto cfg = unpackSlot(ccNum, ccSlots[static_cast<size_t>(ccNum)].load(std::memory_order_acquire));

    // Standard MIDI Bank Select (CC 0 MSB / CC 32 LSB) when unmapped!
    if (cfg.target == MidiTarget::None && cfg.doubleTapTarget == MidiTarget::None && cfg.longPressTarget == MidiTarget::None)
    {
        if (ccNum == 0 || ccNum == 32)
        {
            midiBankSelected    = ccVal;
            midiHasBankSelected = true;
        }
    }

    const bool isExpPedal = (cfg.target == MidiTarget::ExpPedal) || (cfg.target == MidiTarget::WhammyTreadle)
                         || (cfg.target == MidiTarget::WahPosition) || (ccNum == 11);

    const bool hasMultiGesture = (cfg.doubleTapTarget != MidiTarget::None) || (cfg.longPressTarget != MidiTarget::None);

    if (hasMultiGesture)
    {
        // Enqueue rising / falling edge into wait-free SPSC queue for precision gesture state machine!
        const bool risingEdge  = (ccVal >= 64 && prevVal < 64);
        const bool fallingEdge = (ccVal < 64  && prevVal >= 64);
        if (risingEdge || fallingEdge)
            pushGestureEdgeLockFree(static_cast<uint8_t>(ccNum), risingEdge, juce::Time::getMillisecondCounterHiRes());
    }
    else if (cfg.target != MidiTarget::None)
    {
        // ZERO-LATENCY SMART TIMING: Single-Tap-only footswitch fires IMMEDIATELY (0 ms delay)!
        if (isButtonTarget(cfg.target))
        {
            const bool isHigh     = (ccVal >= 64);
            const bool risingEdge = (ccVal >= 64 && prevVal < 64);
            applyButtonTarget(cfg.target, isHigh, risingEdge, cfg.triggerMode, state);
        }
        else
        {
            const float norm01 = static_cast<float>(ccVal) / 127.0f;
            applyContinuousTarget(cfg.target, norm01, state);
        }
    }

    // Evaluate per-preset direct MIDI_CC and EXP_PEDAL Boss Assigns (100% lock-free!)
    if (assignManager != nullptr)
    {
        if (assignManager->processMidiCcLockFree(ccNum, ccVal, message.getChannel(), isExpPedal, state))
            uiSyncDirty.store(true, std::memory_order_release);
    }
}

// =============================================================================
// Gesture State Machine (UI / Timer Thread — Zero Locks, Zero Allocations)
// =============================================================================
void MidiControllerManager::tickGestureTimers(RigState& state) noexcept
{
    const double dblWindow  = static_cast<double>(doubleTapWindowMs.load(std::memory_order_relaxed));
    const double longThresh = static_cast<double>(longPressThresholdMs.load(std::memory_order_relaxed));

    auto fireOnce = [&](MidiTarget tgt) noexcept
    {
        if (tgt != MidiTarget::None && isButtonTarget(tgt))
            applyButtonTarget(tgt, true, true, MidiTriggerMode::Toggle, state);
    };

    // 1. Drain wait-free SPSC edge queue from MIDI thread
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    const int avail = gestureFifo.getNumReady();
    if (avail > 0)
    {
        gestureFifo.prepareToRead(avail, start1, size1, start2, size2);
        auto handleRange = [&](int start, int count) noexcept
        {
            for (int i = 0; i < count; ++i)
            {
                const auto& evt = gestureQueue[static_cast<size_t>(start + i)];
                if (evt.cc >= kNumCc)
                    continue;
                const auto cfg = unpackSlot(evt.cc, ccSlots[evt.cc].load(std::memory_order_acquire));
                auto& st = gestureStates[evt.cc];

                if (evt.pressed != 0)
                {
                    if (st.waitingSecondTap)
                    {
                        if ((evt.timeMs - st.firstPressMs) <= dblWindow && cfg.doubleTapTarget != MidiTarget::None)
                        {
                            // Valid DOUBLE-TAP! Cancel pending single tap and fire Double-Tap action!
                            st.waitingSecondTap = false;
                            st.isHeld           = false;
                            st.longFired        = false;
                            st.suppressRelease  = true;
                            fireOnce(cfg.doubleTapTarget);
                            continue;
                        }
                        // Previous window expired before this press -> flush single tap if not instant
                        st.waitingSecondTap = false;
                        if (!cfg.instantTap && cfg.target != MidiTarget::None)
                            fireOnce(cfg.target);
                    }

                    // Start fresh 1st press
                    st.isHeld          = true;
                    st.longFired       = false;
                    st.suppressRelease = false;
                    st.pressTimeMs     = evt.timeMs;

                    if (cfg.doubleTapTarget != MidiTarget::None && cfg.instantTap && cfg.target != MidiTarget::None)
                        fireOnce(cfg.target);
                }
                else
                {
                    if (st.suppressRelease)
                    {
                        st.suppressRelease = false;
                        st.isHeld          = false;
                        continue;
                    }
                    if (st.isHeld)
                    {
                        st.isHeld = false;
                        if (!st.longFired)
                        {
                            if (cfg.doubleTapTarget == MidiTarget::None)
                            {
                                // Long-press ONLY (no double-tap): fire Single Tap immediately on quick release!
                                fireOnce(cfg.target);
                            }
                            else
                            {
                                // Double-tap armed: wait up to dblWindow to disambiguate
                                st.waitingSecondTap = true;
                                st.firstPressMs     = st.pressTimeMs;
                            }
                        }
                    }
                }
            }
        };
        handleRange(start1, size1);
        handleRange(start2, size2);
        gestureFifo.finishedRead(size1 + size2);
    }

    // 2. Check active hold & double-tap timers against wall-clock ms
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    for (int cc = 0; cc < kNumCc; ++cc)
    {
        auto& st = gestureStates[static_cast<size_t>(cc)];
        if (!st.isHeld && !st.waitingSecondTap)
            continue;

        const auto cfg = unpackSlot(cc, ccSlots[static_cast<size_t>(cc)].load(std::memory_order_acquire));

        if (st.isHeld && !st.longFired && cfg.longPressTarget != MidiTarget::None)
        {
            if ((nowMs - st.pressTimeMs) >= longThresh)
            {
                st.longFired        = true;
                st.waitingSecondTap = false;
                fireOnce(cfg.longPressTarget);
            }
        }

        if (st.waitingSecondTap && !st.isHeld)
        {
            if ((nowMs - st.firstPressMs) > dblWindow)
            {
                st.waitingSecondTap = false;
                if (!cfg.instantTap && cfg.target != MidiTarget::None)
                    fireOnce(cfg.target);
            }
        }
    }
}

void MidiControllerManager::applyContinuousTarget(MidiTarget target, float norm01, RigState& state) noexcept
{
    const float n = std::clamp(norm01, 0.0f, 1.0f);
    switch (target)
    {
        case MidiTarget::ExpPedal:
            state.expPedalValue.store(n, std::memory_order_relaxed);
            break;
        case MidiTarget::WhammyTreadle:
            state.whammyPosition.store(n, std::memory_order_relaxed);
            state.whammyUiDirty.store(true, std::memory_order_relaxed);
            break;
        case MidiTarget::WhammyMix:     state.whammyMix.store(n, std::memory_order_relaxed); break;
        case MidiTarget::WahPosition:
            state.wahPosition.store(n, std::memory_order_relaxed);
            state.wahUiDirty.store(true, std::memory_order_relaxed);
            break;
        case MidiTarget::MasterVolume:  state.masterVolumeDb.store(-60.0f + n * 72.0f, std::memory_order_relaxed); break;
        case MidiTarget::InputTrim:     state.inputGainDb.store(-12.0f + n * 36.0f, std::memory_order_relaxed); break;
        case MidiTarget::PogDry:        state.pogDry.store(n, std::memory_order_relaxed); break;
        case MidiTarget::PogSub2:        state.pogSub2Oct.store(n, std::memory_order_relaxed); break;
        case MidiTarget::PogDetune:        state.pogDetune.store(n * 15.0f, std::memory_order_relaxed); break;
        case MidiTarget::PogSub:        state.pogSubOct.store(n, std::memory_order_relaxed); break;
        case MidiTarget::PogUp1:        state.pogOctUp.store(n, std::memory_order_relaxed); break;
        case MidiTarget::PogUp2:        state.pogOct2Up.store(n, std::memory_order_relaxed); break;
        case MidiTarget::PogAttack:     state.pogAttackMs.store(n * 800.0f, std::memory_order_relaxed); break;
        case MidiTarget::Ts8Drive:      state.ts8Drive.store(n, std::memory_order_relaxed); break;
        case MidiTarget::BbGain:        state.bbGain.store(n, std::memory_order_relaxed); break;
        case MidiTarget::AmpGain:       state.ampGain.store(n, std::memory_order_relaxed); break;
        case MidiTarget::AmpBGain:      state.ampBGain.store(n, std::memory_order_relaxed); break;
        case MidiTarget::MergeBalance:  state.mergeBalance.store(n, std::memory_order_relaxed); break;
        case MidiTarget::DelayFeedback: state.delayFeedback.store(n * 0.95f, std::memory_order_relaxed); break;
        case MidiTarget::DelayMix:      state.delayMix.store(n, std::memory_order_relaxed); break;
        case MidiTarget::ReverbDecay:   state.reverbDecay.store(n, std::memory_order_relaxed); break;
        case MidiTarget::ReverbShimmer: state.reverbShimmer.store(n, std::memory_order_relaxed); break;
        case MidiTarget::ReverbMix:     state.reverbMix.store(n, std::memory_order_relaxed); break;
        case MidiTarget::CompSustain:   state.compSustain.store(n, std::memory_order_relaxed); break;
        case MidiTarget::ModDepth:      state.modDepth.store(n, std::memory_order_relaxed); break;
        case MidiTarget::ModMix:        state.modMix.store(n, std::memory_order_relaxed); break;
        case MidiTarget::PadLevel:        state.padLevelDb.store(-36.0f + n * 36.0f, std::memory_order_relaxed); break;
        case MidiTarget::PadTone:         state.padTone.store(n, std::memory_order_relaxed); break;
        case MidiTarget::LooperLevel:     state.looperLevelDb.store(-36.0f + n * 42.0f, std::memory_order_relaxed); break;
        case MidiTarget::TrackVolume:     state.trackVolumeDb.store(-36.0f + n * 36.0f, std::memory_order_relaxed); break;
        case MidiTarget::MetronomeVolume: state.metroVolumeDb.store(-36.0f + n * 36.0f, std::memory_order_relaxed); break;
        default: return;
    }
    uiSyncDirty.store(true, std::memory_order_release);
}

void MidiControllerManager::applyButtonTarget(MidiTarget target,
                                              bool isHigh,
                                              bool risingEdge,
                                              MidiTriggerMode mode,
                                              RigState& state) noexcept
{
    auto applyBool = [&](std::atomic<bool>& flag) noexcept
    {
        if (mode == MidiTriggerMode::Toggle)
        {
            if (risingEdge)
            {
                const bool cur = flag.load(std::memory_order_relaxed);
                flag.store(!cur, std::memory_order_relaxed);
                uiSyncDirty.store(true, std::memory_order_release);
            }
        }
        else
        {
            flag.store(isHigh, std::memory_order_relaxed);
            uiSyncDirty.store(true, std::memory_order_release);
        }
    };

    auto applyBoolWithInternal = [&](std::atomic<bool>& flag, int internalBit) noexcept
    {
        const bool oldVal = flag.load(std::memory_order_relaxed);
        applyBool(flag);
        const bool newVal = flag.load(std::memory_order_relaxed);
        if (internalBit >= 0 && newVal != oldVal)
            pendingInternalTrigMask.fetch_or(1u << internalBit, std::memory_order_release);
    };

    auto applyCtrl = [&](int ctrlIdx) noexcept
    {
        if (mode == MidiTriggerMode::Toggle)
        {
            if (risingEdge)
                pendingCtrlToggleMask.fetch_or(1u << ctrlIdx, std::memory_order_release);
        }
        else
        {
            const uint32_t bitDirty = (1u << ctrlIdx);
            const uint32_t bitVal   = isHigh ? (1u << (ctrlIdx + 4)) : 0u;
            uint32_t expected = pendingCtrlSwitchMask.load(std::memory_order_relaxed);
            uint32_t desired = 0u;
            do
            {
                desired = (expected & ~(1u << (ctrlIdx + 4))) | bitDirty | bitVal;
            } while (!pendingCtrlSwitchMask.compare_exchange_weak(expected, desired, std::memory_order_acq_rel));
        }
    };

    switch (target)
    {
        case MidiTarget::PogBypass:    applyBoolWithInternal(state.pogEnabled,    2); break;
        case MidiTarget::WhammyBypass: applyBoolWithInternal(state.whammyEnabled, 3); break;
        case MidiTarget::Ts8Bypass:    applyBoolWithInternal(state.ts8Enabled,    0); break;
        case MidiTarget::BbBypass:     applyBoolWithInternal(state.bbEnabled,     1); break;
        case MidiTarget::DriveSwap:    applyBool(state.driveOrderBbFirst); break;
        case MidiTarget::AmpBypass:    applyBool(state.ampEnabled); break;
        case MidiTarget::AmpBBypass:   applyBool(state.ampBEnabled); break;
        case MidiTarget::CabBypass:    applyBool(state.cabEnabled); break;
        case MidiTarget::CabBBypass:   applyBool(state.cabBEnabled); break;
        case MidiTarget::DelayBypass:  applyBool(state.delayEnabled); break;
        case MidiTarget::ReverbBypass: applyBool(state.reverbEnabled); break;
        case MidiTarget::ReverbFreeze: applyBoolWithInternal(state.reverbFreeze,  4); break;
        case MidiTarget::Ctrl1:        applyCtrl(0); break;
        case MidiTarget::Ctrl2:        applyCtrl(1); break;
        case MidiTarget::Ctrl3:        applyCtrl(2); break;
        case MidiTarget::Ctrl4:        applyCtrl(3); break;
        case MidiTarget::CompBypass:   applyBoolWithInternal(state.compEnabled, 5); break;
        case MidiTarget::ModBypass:    applyBoolWithInternal(state.modEnabled,  6); break;
        case MidiTarget::PadToggle:    applyBool(state.padEnabled); break;

        case MidiTarget::PadNextKey:
            if (risingEdge)
            {
                const int nextKey = (state.padKey.load(std::memory_order_relaxed) + 1) % 12;
                state.padKey.store(nextKey, std::memory_order_relaxed);
                state.padEnabled.store(true, std::memory_order_relaxed);
                uiSyncDirty.store(true, std::memory_order_release);
            }
            break;

        case MidiTarget::SoloBoostToggle:
            if (risingEdge)
            {
                const float cur = state.soloBoostDb.load(std::memory_order_relaxed);
                state.soloBoostDb.store(cur > 0.5f ? 0.0f : 3.0f, std::memory_order_relaxed);
                uiSyncDirty.store(true, std::memory_order_release);
            }
            break;

        case MidiTarget::Scene1: case MidiTarget::Scene2: case MidiTarget::Scene3: case MidiTarget::Scene4:
        case MidiTarget::Scene5: case MidiTarget::Scene6: case MidiTarget::Scene7: case MidiTarget::Scene8:
            if (risingEdge)
                pendingSceneRecall.store(static_cast<int>(target) - static_cast<int>(MidiTarget::Scene1), std::memory_order_release);
            break;

        case MidiTarget::ScenePrev:
            if (risingEdge) pendingSceneStep.fetch_sub(1, std::memory_order_release);
            break;
        case MidiTarget::SceneNext:
            if (risingEdge) pendingSceneStep.fetch_add(1, std::memory_order_release);
            break;

        case MidiTarget::BankPrev:
            if (risingEdge) pendingBankStep.fetch_sub(1, std::memory_order_release);
            break;
        case MidiTarget::BankNext:
            if (risingEdge) pendingBankStep.fetch_add(1, std::memory_order_release);
            break;

        case MidiTarget::GlobalEqProfileToggle:
            if (mode == MidiTriggerMode::Toggle)
            {
                if (risingEdge)
                    pendingGlobalEqProfileToggle.store(true, std::memory_order_release);
            }
            else
            {
                const int cur = state.globalEqProfile.load(std::memory_order_relaxed);
                if ((cur == 1) != isHigh)
                    pendingGlobalEqProfileToggle.store(true, std::memory_order_release);
            }
            break;

        case MidiTarget::LooperRecPlayDub:
            if (risingEdge) pendingStudioCmdMask.fetch_or(1u << 0, std::memory_order_release);
            break;
        case MidiTarget::LooperStop:
            if (risingEdge) pendingStudioCmdMask.fetch_or(1u << 1, std::memory_order_release);
            break;
        case MidiTarget::LooperUndo:
            if (risingEdge) pendingStudioCmdMask.fetch_or(1u << 2, std::memory_order_release);
            break;
        case MidiTarget::LooperClear:
            if (risingEdge) pendingStudioCmdMask.fetch_or(1u << 3, std::memory_order_release);
            break;
        case MidiTarget::TrackPlayPause:
            if (risingEdge) pendingStudioCmdMask.fetch_or(1u << 4, std::memory_order_release);
            break;
        case MidiTarget::TrackRewind:
            if (risingEdge) pendingStudioCmdMask.fetch_or(1u << 5, std::memory_order_release);
            break;
        case MidiTarget::MetronomeToggle:
            applyBool(state.metroEnabled);
            break;
        case MidiTarget::WahBypass:
            applyBoolWithInternal(state.wahEnabled, 7);
            break;

        case MidiTarget::TunerToggle:
            if (mode == MidiTriggerMode::Toggle)
            {
                if (risingEdge)
                    pendingTunerToggle.store(true, std::memory_order_release);
            }
            else
            {
                const bool cur = state.tunerEnabled.load(std::memory_order_relaxed);
                if (cur != isHigh)
                    pendingTunerToggle.store(true, std::memory_order_release);
            }
            break;

        case MidiTarget::TapTempo:
            if (risingEdge)
                pendingTapTempo.fetch_add(1, std::memory_order_release);
            break;

        case MidiTarget::PresetPrev:
            if (risingEdge)
                pendingPresetStep.fetch_sub(1, std::memory_order_release);
            break;

        case MidiTarget::PresetNext:
            if (risingEdge)
                pendingPresetStep.fetch_add(1, std::memory_order_release);
            break;

        default:
            break;
    }
}

bool MidiControllerManager::isButtonTarget(MidiTarget target) noexcept
{
    const int id = static_cast<int>(target);
    return id >= static_cast<int>(MidiTarget::PogBypass)
        && id <= static_cast<int>(MidiTarget::SoloBoostToggle);
}

bool MidiControllerManager::isActionOnlyTarget(MidiTarget target) noexcept
{
    const int id = static_cast<int>(target);
    if (id >= static_cast<int>(MidiTarget::Scene1) && id <= static_cast<int>(MidiTarget::SceneNext))
        return true;

    return target == MidiTarget::TapTempo
        || target == MidiTarget::PresetPrev
        || target == MidiTarget::PresetNext
        || target == MidiTarget::BankPrev
        || target == MidiTarget::BankNext
        || target == MidiTarget::PadNextKey
        || target == MidiTarget::SoloBoostToggle
        || target == MidiTarget::LooperRecPlayDub
        || target == MidiTarget::LooperStop
        || target == MidiTarget::LooperUndo
        || target == MidiTarget::LooperClear
        || target == MidiTarget::TrackPlayPause
        || target == MidiTarget::TrackRewind;
}

juce::String MidiControllerManager::getTargetDisplayName(MidiTarget target)
{
    switch (target)
    {
        case MidiTarget::PogBypass:             return "POG Bypass";
        case MidiTarget::WhammyBypass:          return "Whammy Bypass";
        case MidiTarget::Ts8Bypass:             return "TS8 Bypass";
        case MidiTarget::BbBypass:              return "BB Preamp Bypass";
        case MidiTarget::DriveSwap:             return "Drive Order Swap";
        case MidiTarget::AmpBypass:             return "Amp A Bypass";
        case MidiTarget::AmpBBypass:            return "Amp B Bypass";
        case MidiTarget::CabBypass:             return "Cab A Bypass";
        case MidiTarget::CabBBypass:            return "Cab B Bypass";
        case MidiTarget::DelayBypass:           return "Delay Bypass";
        case MidiTarget::ReverbBypass:          return "Reverb Bypass";
        case MidiTarget::ReverbFreeze:          return "Reverb Freeze / Pad";
        case MidiTarget::TunerToggle:           return "Chromatic Tuner";
        case MidiTarget::TapTempo:              return "Tap Tempo";
        case MidiTarget::PresetPrev:            return "Patch Prev";
        case MidiTarget::PresetNext:            return "Patch Next";
        case MidiTarget::BankPrev:              return "Bank Prev";
        case MidiTarget::BankNext:              return "Bank Next";
        case MidiTarget::Scene1:                return "Scene 1";
        case MidiTarget::Scene2:                return "Scene 2";
        case MidiTarget::Scene3:                return "Scene 3";
        case MidiTarget::Scene4:                return "Scene 4";
        case MidiTarget::Scene5:                return "Scene 5";
        case MidiTarget::Scene6:                return "Scene 6";
        case MidiTarget::Scene7:                return "Scene 7";
        case MidiTarget::Scene8:                return "Scene 8";
        case MidiTarget::ScenePrev:             return "Scene Prev";
        case MidiTarget::SceneNext:             return "Scene Next";
        case MidiTarget::Ctrl1:                 return "CTRL 1 Macro";
        case MidiTarget::Ctrl2:                 return "CTRL 2 Macro";
        case MidiTarget::Ctrl3:                 return "CTRL 3 Macro";
        case MidiTarget::Ctrl4:                 return "CTRL 4 Macro";
        case MidiTarget::CompBypass:            return "Parallel Comp Bypass";
        case MidiTarget::ModBypass:             return "Stereo Mod Bypass";
        case MidiTarget::PadToggle:             return "Worship Pad ON/OFF";
        case MidiTarget::PadNextKey:            return "Worship Pad Next Key";
        case MidiTarget::GlobalEqProfileToggle: return "Global EQ PHONES/PA";
        case MidiTarget::LooperRecPlayDub:      return "Looper Rec/Play/Dub";
        case MidiTarget::LooperStop:            return "Looper Stop";
        case MidiTarget::LooperUndo:            return "Looper Undo/Redo";
        case MidiTarget::LooperClear:           return "Looper Clear";
        case MidiTarget::TrackPlayPause:        return "Track Play/Pause";
        case MidiTarget::TrackRewind:           return "Track Rewind";
        case MidiTarget::MetronomeToggle:       return "Metronome ON/OFF";
        case MidiTarget::WahBypass:             return "Wah / Auto-Wah Bypass";
        case MidiTarget::SoloBoostToggle:       return "Solo Boost (+3 dB)";
        case MidiTarget::ExpPedal:              return "Assign EXP Pedal";
        case MidiTarget::WhammyTreadle:         return "Whammy Treadle";
        case MidiTarget::WhammyMix:             return "Whammy Mix";
        case MidiTarget::WahPosition:           return "Wah Position";
        case MidiTarget::MasterVolume:          return "Master Volume";
        case MidiTarget::InputTrim:             return "Input Trim";
        case MidiTarget::PogDry:                return "POG Dry";
        case MidiTarget::PogSub2:                return "POG -2 Oct";
        case MidiTarget::PogDetune:                return "POG Detune";
        case MidiTarget::PogSub:                return "POG Sub Oct";
        case MidiTarget::PogUp1:                return "POG +1 Oct";
        case MidiTarget::PogUp2:                return "POG +2 Oct";
        case MidiTarget::PogAttack:             return "POG Swell Attack";
        case MidiTarget::Ts8Drive:              return "TS8 Drive";
        case MidiTarget::BbGain:                return "BB Preamp Gain";
        case MidiTarget::AmpGain:               return "Amp A Gain";
        case MidiTarget::AmpBGain:              return "Amp B Gain";
        case MidiTarget::MergeBalance:          return "Merge Balance A/B";
        case MidiTarget::DelayFeedback:         return "Delay Feedback";
        case MidiTarget::DelayMix:              return "Delay Mix";
        case MidiTarget::ReverbDecay:           return "Reverb Decay";
        case MidiTarget::ReverbShimmer:         return "Reverb Shimmer";
        case MidiTarget::ReverbMix:             return "Reverb Mix";
        case MidiTarget::CompSustain:           return "Comp Sustain";
        case MidiTarget::ModDepth:              return "Mod Depth";
        case MidiTarget::ModMix:                return "Mod Mix";
        case MidiTarget::PadLevel:              return "Worship Pad Level";
        case MidiTarget::PadTone:               return "Worship Pad Tone";
        case MidiTarget::LooperLevel:           return "Looper Level";
        case MidiTarget::TrackVolume:           return "Backing Track Volume";
        case MidiTarget::MetronomeVolume:       return "Metronome Volume";
        default:                                return "None";
    }
}

juce::String MidiControllerManager::getTargetKey(MidiTarget target)
{
    switch (target)
    {
        case MidiTarget::PogBypass:             return "PogBypass";
        case MidiTarget::WhammyBypass:          return "WhammyBypass";
        case MidiTarget::Ts8Bypass:             return "Ts8Bypass";
        case MidiTarget::BbBypass:              return "BbBypass";
        case MidiTarget::DriveSwap:             return "DriveSwap";
        case MidiTarget::AmpBypass:             return "AmpBypass";
        case MidiTarget::AmpBBypass:            return "AmpBBypass";
        case MidiTarget::CabBypass:             return "CabBypass";
        case MidiTarget::CabBBypass:            return "CabBBypass";
        case MidiTarget::DelayBypass:           return "DelayBypass";
        case MidiTarget::ReverbBypass:          return "ReverbBypass";
        case MidiTarget::ReverbFreeze:          return "ReverbFreeze";
        case MidiTarget::TunerToggle:           return "TunerToggle";
        case MidiTarget::TapTempo:              return "TapTempo";
        case MidiTarget::PresetPrev:            return "PresetPrev";
        case MidiTarget::PresetNext:            return "PresetNext";
        case MidiTarget::BankPrev:              return "BankPrev";
        case MidiTarget::BankNext:              return "BankNext";
        case MidiTarget::Scene1:                return "Scene1";
        case MidiTarget::Scene2:                return "Scene2";
        case MidiTarget::Scene3:                return "Scene3";
        case MidiTarget::Scene4:                return "Scene4";
        case MidiTarget::Scene5:                return "Scene5";
        case MidiTarget::Scene6:                return "Scene6";
        case MidiTarget::Scene7:                return "Scene7";
        case MidiTarget::Scene8:                return "Scene8";
        case MidiTarget::ScenePrev:             return "ScenePrev";
        case MidiTarget::SceneNext:             return "SceneNext";
        case MidiTarget::Ctrl1:                 return "Ctrl1";
        case MidiTarget::Ctrl2:                 return "Ctrl2";
        case MidiTarget::Ctrl3:                 return "Ctrl3";
        case MidiTarget::Ctrl4:                 return "Ctrl4";
        case MidiTarget::CompBypass:            return "CompBypass";
        case MidiTarget::ModBypass:             return "ModBypass";
        case MidiTarget::PadToggle:             return "PadToggle";
        case MidiTarget::PadNextKey:            return "PadNextKey";
        case MidiTarget::GlobalEqProfileToggle: return "GlobalEqProfileToggle";
        case MidiTarget::LooperRecPlayDub:      return "LooperRecPlayDub";
        case MidiTarget::LooperStop:            return "LooperStop";
        case MidiTarget::LooperUndo:            return "LooperUndo";
        case MidiTarget::LooperClear:           return "LooperClear";
        case MidiTarget::TrackPlayPause:        return "TrackPlayPause";
        case MidiTarget::TrackRewind:           return "TrackRewind";
        case MidiTarget::MetronomeToggle:       return "MetronomeToggle";
        case MidiTarget::WahBypass:             return "WahBypass";
        case MidiTarget::SoloBoostToggle:       return "SoloBoostToggle";
        case MidiTarget::ExpPedal:              return "ExpPedal";
        case MidiTarget::WhammyTreadle:         return "WhammyTreadle";
        case MidiTarget::WhammyMix:             return "WhammyMix";
        case MidiTarget::WahPosition:           return "WahPosition";
        case MidiTarget::MasterVolume:          return "MasterVolume";
        case MidiTarget::InputTrim:             return "InputTrim";
        case MidiTarget::PogDry:                return "PogDry";
        case MidiTarget::PogSub2:                return "PogSub2";
        case MidiTarget::PogDetune:                return "PogDetune";
        case MidiTarget::PogSub:                return "PogSub";
        case MidiTarget::PogUp1:                return "PogUp1";
        case MidiTarget::PogUp2:                return "PogUp2";
        case MidiTarget::PogAttack:             return "PogAttack";
        case MidiTarget::Ts8Drive:              return "Ts8Drive";
        case MidiTarget::BbGain:                return "BbGain";
        case MidiTarget::AmpGain:               return "AmpGain";
        case MidiTarget::AmpBGain:              return "AmpBGain";
        case MidiTarget::MergeBalance:          return "MergeBalance";
        case MidiTarget::DelayFeedback:         return "DelayFeedback";
        case MidiTarget::DelayMix:              return "DelayMix";
        case MidiTarget::ReverbDecay:           return "ReverbDecay";
        case MidiTarget::ReverbShimmer:         return "ReverbShimmer";
        case MidiTarget::ReverbMix:             return "ReverbMix";
        case MidiTarget::CompSustain:           return "CompSustain";
        case MidiTarget::ModDepth:              return "ModDepth";
        case MidiTarget::ModMix:                return "ModMix";
        case MidiTarget::PadLevel:              return "PadLevel";
        case MidiTarget::PadTone:               return "PadTone";
        case MidiTarget::LooperLevel:           return "LooperLevel";
        case MidiTarget::TrackVolume:           return "TrackVolume";
        case MidiTarget::MetronomeVolume:       return "MetronomeVolume";
        default:                                return "None";
    }
}

MidiTarget MidiControllerManager::targetFromKey(const juce::String& key)
{
    for (int i = 1; i < static_cast<int>(MidiTarget::Count); ++i)
    {
        const auto t = static_cast<MidiTarget>(i);
        if (getTargetKey(t) == key)
            return t;
    }
    return MidiTarget::None;
}

} // namespace worship
