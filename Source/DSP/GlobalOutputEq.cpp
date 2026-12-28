#include "DSP/GlobalOutputEq.h"
#include <algorithm>
#include <cmath>
#include <complex>

namespace worship
{

namespace
{
double evalBiquadMagSq(double b0, double b1, double b2, double a1, double a2, double w) noexcept
{
    const std::complex<double> z1(std::cos(-w), std::sin(-w));
    const std::complex<double> z2(std::cos(-2.0 * w), std::sin(-2.0 * w));
    const auto num = b0 + b1 * z1 + b2 * z2;
    const auto den = 1.0 + a1 * z1 + a2 * z2;
    const double denSq = std::norm(den);
    return (denSq > 1.0e-18) ? (std::norm(num) / denSq) : 1.0;
}
} // namespace

GlobalOutputEq::GlobalOutputEq()
{
    profiles[0] = makeDefaultPhonesProfile();
    profiles[1] = makeDefaultPaProfile();
}

GlobalEqProfileData GlobalOutputEq::makeDefaultPhonesProfile() noexcept
{
    GlobalEqProfileData p;
    p.hpfHz       = 40.0f;
    p.lowShelfDb  = 0.0f;
    p.lowMidDb    = 0.0f;
    p.highMidDb   = 0.0f;
    p.highShelfDb = 0.0f;
    p.lpfHz       = 18000.0f;
    return p;
}

GlobalEqProfileData GlobalOutputEq::makeDefaultPaProfile() noexcept
{
    // Live Church PA / FOH starting point: tight 80 Hz HPF, subtle -1.5 dB room-mud tidy, smooth 11 kHz LPF
    GlobalEqProfileData p;
    p.hpfHz       = 80.0f;
    p.lowShelfDb  = 0.0f;
    p.lowMidDb    = -1.5f;
    p.highMidDb   = 0.0f;
    p.highShelfDb = 0.0f;
    p.lpfHz       = 11000.0f;
    return p;
}

void GlobalOutputEq::prepare(double sampleRate, int /*maxBlockSize*/) noexcept
{
    fs = std::max(8000.0, sampleRate);

    eqBypass.prepare(fs, 0.012);
    eqBypass.reset(true);

    hpfSmooth.reset(fs, 0.020);
    loSmooth.reset(fs, 0.020);
    lmSmooth.reset(fs, 0.020);
    hmSmooth.reset(fs, 0.020);
    hiSmooth.reset(fs, 0.020);
    lpfSmooth.reset(fs, 0.020);

    cachedHpf = cachedLpf = -1.0f;
    cachedLo = cachedLm = cachedHm = cachedHi = -999.0f;

    reset();
}

void GlobalOutputEq::reset() noexcept
{
    hpfL.reset(); hpfR.reset();
    lowShelfL.reset(); lowShelfR.reset();
    lowMidL.reset(); lowMidR.reset();
    highMidL.reset(); highMidR.reset();
    highShelfL.reset(); highShelfR.reset();
    lpfL.reset(); lpfR.reset();
}

void GlobalOutputEq::updateFiltersIfNeeded(float hpfHz, float loDb, float lmDb, float hmDb, float hiDb, float lpfHz) noexcept
{
    if (std::abs(hpfHz - cachedHpf) > 0.3f)
    {
        hpfL.setHighPass(fs, static_cast<double>(hpfHz), 0.7071);
        hpfR.setHighPass(fs, static_cast<double>(hpfHz), 0.7071);
        cachedHpf = hpfHz;
    }
    if (std::abs(loDb - cachedLo) > 0.05f)
    {
        lowShelfL.setLowShelf(fs, 100.0, static_cast<double>(loDb), 0.7071);
        lowShelfR.setLowShelf(fs, 100.0, static_cast<double>(loDb), 0.7071);
        cachedLo = loDb;
    }
    if (std::abs(lmDb - cachedLm) > 0.05f)
    {
        lowMidL.setPeak(fs, 350.0, 1.0, static_cast<double>(lmDb));
        lowMidR.setPeak(fs, 350.0, 1.0, static_cast<double>(lmDb));
        cachedLm = lmDb;
    }
    if (std::abs(hmDb - cachedHm) > 0.05f)
    {
        highMidL.setPeak(fs, 2800.0, 1.2, static_cast<double>(hmDb));
        highMidR.setPeak(fs, 2800.0, 1.2, static_cast<double>(hmDb));
        cachedHm = hmDb;
    }
    if (std::abs(hiDb - cachedHi) > 0.05f)
    {
        highShelfL.setHighShelf(fs, 7500.0, static_cast<double>(hiDb), 0.7071);
        highShelfR.setHighShelf(fs, 7500.0, static_cast<double>(hiDb), 0.7071);
        cachedHi = hiDb;
    }
    if (std::abs(lpfHz - cachedLpf) > 10.0f)
    {
        lpfL.setLowPass(fs, static_cast<double>(lpfHz), 0.7071);
        lpfR.setLowPass(fs, static_cast<double>(lpfHz), 0.7071);
        cachedLpf = lpfHz;
    }
}

void GlobalOutputEq::processStereo(float* left, float* right, int numSamples, const RigState& state) noexcept
{
    if (left == nullptr || right == nullptr || numSamples <= 0)
        return;

    const bool active = !state.namReferenceActive.load() && !state.globalEqBypass.load(std::memory_order_relaxed);
    eqBypass.setEngaged(active);
    if (eqBypass.isFullyBypassed())
        return;

    const float hpfHz = std::clamp(state.globalEqHpfHz.load(std::memory_order_relaxed), 20.0f, 150.0f);
    const float loDb  = std::clamp(state.globalEqLowShelfDb.load(std::memory_order_relaxed), -12.0f, 12.0f);
    const float lmDb  = std::clamp(state.globalEqLowMidDb.load(std::memory_order_relaxed), -12.0f, 12.0f);
    const float hmDb  = std::clamp(state.globalEqHighMidDb.load(std::memory_order_relaxed), -12.0f, 12.0f);
    const float hiDb  = std::clamp(state.globalEqHighShelfDb.load(std::memory_order_relaxed), -12.0f, 12.0f);
    const float lpfHz = std::clamp(state.globalEqLpfHz.load(std::memory_order_relaxed), 5000.0f, 20000.0f);

    hpfSmooth.setTargetValue(hpfHz);
    loSmooth.setTargetValue(loDb);
    lmSmooth.setTargetValue(lmDb);
    hmSmooth.setTargetValue(hmDb);
    hiSmooth.setTargetValue(hiDb);
    lpfSmooth.setTargetValue(lpfHz);

    updateFiltersIfNeeded(hpfSmooth.skip(numSamples),
                          loSmooth.skip(numSamples),
                          lmSmooth.skip(numSamples),
                          hmSmooth.skip(numSamples),
                          hiSmooth.skip(numSamples),
                          lpfSmooth.skip(numSamples));

    for (int i = 0; i < numSamples; ++i)
    {
        const float dryL = left[i];
        const float dryR = right[i];

        float wL = hpfL.processSample(dryL);
        wL = lowShelfL.processSample(wL);
        wL = lowMidL.processSample(wL);
        wL = highMidL.processSample(wL);
        wL = highShelfL.processSample(wL);
        wL = lpfL.processSample(wL);

        float wR = hpfR.processSample(dryR);
        wR = lowShelfR.processSample(wR);
        wR = lowMidR.processSample(wR);
        wR = highMidR.processSample(wR);
        wR = highShelfR.processSample(wR);
        wR = lpfR.processSample(wR);

        const float g = eqBypass.getNextWetGain();
        left[i]  = dryL + g * (wL - dryL);
        right[i] = dryR + g * (wR - dryR);
    }
}

void GlobalOutputEq::syncActiveProfileFromState(const RigState& state)
{
    const int idx = std::clamp(state.globalEqProfile.load(std::memory_order_relaxed), 0, 1);
    auto& p = profiles[static_cast<size_t>(idx)];
    p.hpfHz       = state.globalEqHpfHz.load(std::memory_order_relaxed);
    p.lowShelfDb  = state.globalEqLowShelfDb.load(std::memory_order_relaxed);
    p.lowMidDb    = state.globalEqLowMidDb.load(std::memory_order_relaxed);
    p.highMidDb   = state.globalEqHighMidDb.load(std::memory_order_relaxed);
    p.highShelfDb = state.globalEqHighShelfDb.load(std::memory_order_relaxed);
    p.stereoWidth = state.stereoWidth.load(std::memory_order_relaxed);
    p.lpfHz       = state.globalEqLpfHz.load(std::memory_order_relaxed);
}

void GlobalOutputEq::selectProfile(int profileIdx, RigState& state)
{
    syncActiveProfileFromState(state);
    const int idx = std::clamp(profileIdx, 0, 1);
    state.globalEqProfile.store(idx, std::memory_order_relaxed);

    const auto& p = profiles[static_cast<size_t>(idx)];
    state.globalEqHpfHz.store(p.hpfHz, std::memory_order_relaxed);
    state.globalEqLowShelfDb.store(p.lowShelfDb, std::memory_order_relaxed);
    state.globalEqLowMidDb.store(p.lowMidDb, std::memory_order_relaxed);
    state.globalEqHighMidDb.store(p.highMidDb, std::memory_order_relaxed);
    state.globalEqHighShelfDb.store(p.highShelfDb, std::memory_order_relaxed);
    state.stereoWidth.store(p.stereoWidth, std::memory_order_relaxed);
    state.globalEqLpfHz.store(p.lpfHz, std::memory_order_relaxed);
    saveToDisk(state);
}

void GlobalOutputEq::resetProfileToDefault(int profileIdx, RigState& state)
{
    const int idx = std::clamp(profileIdx, 0, 1);
    profiles[static_cast<size_t>(idx)] = (idx == 0) ? makeDefaultPhonesProfile() : makeDefaultPaProfile();
    if (state.globalEqProfile.load(std::memory_order_relaxed) == idx)
    {
        const auto& p = profiles[static_cast<size_t>(idx)];
        state.globalEqHpfHz.store(p.hpfHz, std::memory_order_relaxed);
        state.globalEqLowShelfDb.store(p.lowShelfDb, std::memory_order_relaxed);
        state.globalEqLowMidDb.store(p.lowMidDb, std::memory_order_relaxed);
        state.globalEqHighMidDb.store(p.highMidDb, std::memory_order_relaxed);
        state.globalEqHighShelfDb.store(p.highShelfDb, std::memory_order_relaxed);
        state.stereoWidth.store(p.stereoWidth, std::memory_order_relaxed);
        state.globalEqLpfHz.store(p.lpfHz, std::memory_order_relaxed);
    }
    saveToDisk(state);
}

GlobalEqProfileData GlobalOutputEq::getProfileCopy(int profileIdx) const
{
    return profiles[static_cast<size_t>(std::clamp(profileIdx, 0, 1))];
}

void GlobalOutputEq::selectInputDevice(const juce::String& device, RigState& state)
{
    const juce::ScopedLock lock(calibrationLock);
    inputDevice=device;
    const auto it=inputTrims.find(device);
    state.globalInputDb.store(it==inputTrims.end() ? 0.f : it->second);
    state.rawInputPeak=0;
    state.trimmedInputPeak=0;
}

juce::String GlobalOutputEq::currentInputDevice() const
{
    const juce::ScopedLock lock(calibrationLock);
    return inputDevice;
}

bool GlobalOutputEq::setInputTrim(const juce::String& device, float db, RigState& state)
{
    const juce::ScopedLock lock(calibrationLock);
    if(device.isEmpty() || device!=inputDevice || !std::isfinite(db)) return false;
    db=std::clamp(db,-24.f,12.f);
    inputTrims[device]=db;
    state.globalInputDb.store(db);
    return true;
}

void GlobalOutputEq::selectNamDevice(const juce::String& device, RigState& state)
{
    const juce::ScopedLock lock(calibrationLock);
    namDevice = device;
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto entry = calibration.find(device + "/" + juce::String(ch));
        state.namInterfaceDbu[ch].store(entry == calibration.end() ? RigState::noCalibration : entry->second);
    }
}

void GlobalOutputEq::setNamCalibration(int channel, float dbu, RigState& state)
{
    const juce::ScopedLock lock(calibrationLock);
    if (channel < 0 || channel > 1 || namDevice.isEmpty()) return;
    const auto key = namDevice + "/" + juce::String(channel);
    if (dbu >= -30 && dbu <= 36) calibration[key] = dbu;
    else { calibration.erase(key); dbu = RigState::noCalibration; }
    state.namInterfaceDbu[channel].store(dbu);
}

void GlobalOutputEq::loadFromDisk(RigState& state)
{
    profiles[0] = makeDefaultPhonesProfile();
    profiles[1] = makeDefaultPaProfile();

    int activeProf = 0;
    bool bypass = false;
    int textSizeMode = 0;
    int qualityMode = 0;
    bool autoProtect = true;

    if (settingsFile != juce::File() && settingsFile.existsAsFile())
    {
        const auto parsed = juce::JSON::parse(settingsFile);
        if (auto* root = parsed.getDynamicObject())
        {
            const auto trims=root->getProperty("globalInputTrims");
            if(auto* list=trims.getArray())
                for(const auto& entry:*list)
                {
                    const auto key=entry.getProperty("device","").toString();
                    const auto db=entry.getProperty("db",juce::var());
                    if(key.isNotEmpty() && (db.isDouble() || db.isInt()) && float(db)>=-24 && float(db)<=12)
                        inputTrims[key]=float(db);
                }
            const auto entries = root->getProperty("namCalibration");
            if (auto* list = entries.getArray())
                for (const auto& entry : *list)
                {
                    const auto key = entry.getProperty("device", "").toString();
                    const float level = float(entry.getProperty("dBu", RigState::noCalibration));
                    if (key.isNotEmpty() && level >= -30 && level <= 36) calibration[key] = level;
                }
            if (root->hasProperty("activeProfile"))
                activeProf = std::clamp(static_cast<int>(root->getProperty("activeProfile")), 0, 1);
            if (root->hasProperty("bypass"))
                bypass = static_cast<bool>(root->getProperty("bypass"));
            if (root->hasProperty("textSizeMode"))
                textSizeMode = std::clamp(static_cast<int>(root->getProperty("textSizeMode")), 0, 2);
            if (root->hasProperty("audioQualityMode"))
                qualityMode = std::clamp(static_cast<int>(root->getProperty("audioQualityMode")), 0, 1);
            if (root->hasProperty("autoProtectEnabled"))
                autoProtect = static_cast<bool>(root->getProperty("autoProtectEnabled"));

            // Call Mode preferences (Call Mode itself ALWAYS boots OFF on startup!)
            if (root->hasProperty("callTargetDeviceName"))
                callTargetDeviceName = root->getProperty("callTargetDeviceName").toString();
            if (root->hasProperty("callSendLevelDb"))
                state.callSendLevelDb.store(std::clamp(static_cast<float>(root->getProperty("callSendLevelDb")), -24.0f, 6.0f), std::memory_order_relaxed);
            if (root->hasProperty("callAutoSwitchShared"))
                state.callAutoSwitchShared.store(static_cast<bool>(root->getProperty("callAutoSwitchShared")), std::memory_order_relaxed);
            if (root->hasProperty("callMicIn1Enabled"))
                state.callMicIn1Enabled.store(static_cast<bool>(root->getProperty("callMicIn1Enabled")), std::memory_order_relaxed);
            if (root->hasProperty("callMicLevelDb"))
                state.callMicLevelDb.store(std::clamp(static_cast<float>(root->getProperty("callMicLevelDb")), -24.0f, 12.0f), std::memory_order_relaxed);
            state.callModeEnabled.store(false, std::memory_order_relaxed);
            state.callStreamActive.store(false, std::memory_order_relaxed);

            auto readProf = [&](const char* key, GlobalEqProfileData& dst)
            {
                if (auto* o = root->getProperty(key).getDynamicObject())
                {
                    if (o->hasProperty("hpfHz"))       dst.hpfHz       = std::clamp(static_cast<float>(o->getProperty("hpfHz")), 20.0f, 150.0f);
                    if (o->hasProperty("lowShelfDb"))  dst.lowShelfDb  = std::clamp(static_cast<float>(o->getProperty("lowShelfDb")), -12.0f, 12.0f);
                    if (o->hasProperty("lowMidDb"))    dst.lowMidDb    = std::clamp(static_cast<float>(o->getProperty("lowMidDb")), -12.0f, 12.0f);
                    if (o->hasProperty("highMidDb"))   dst.highMidDb   = std::clamp(static_cast<float>(o->getProperty("highMidDb")), -12.0f, 12.0f);
                    if (o->hasProperty("highShelfDb")) dst.highShelfDb = std::clamp(static_cast<float>(o->getProperty("highShelfDb")), -12.0f, 12.0f);
                    if (o->hasProperty("lpfHz"))       dst.lpfHz       = std::clamp(static_cast<float>(o->getProperty("lpfHz")), 5000.0f, 20000.0f);
                    const auto width = o->getProperty("stereoWidth");
                    dst.stereoWidth = width.isDouble() || width.isInt() ? std::clamp(float(width), 0.f, 2.f) : 1.f;
                }
            };
            readProf("phones", profiles[0]);
            readProf("paFoh",  profiles[1]);
        }
    }

    state.globalEqBypass.store(bypass, std::memory_order_relaxed);
    state.globalEqProfile.store(activeProf, std::memory_order_relaxed);
    state.textSizeMode.store(textSizeMode, std::memory_order_relaxed);
    state.audioQualityMode.store(qualityMode, std::memory_order_relaxed);
    state.autoProtectEnabled.store(autoProtect, std::memory_order_relaxed);
    const auto& p = profiles[static_cast<size_t>(activeProf)];
    state.globalEqHpfHz.store(p.hpfHz, std::memory_order_relaxed);
    state.globalEqLowShelfDb.store(p.lowShelfDb, std::memory_order_relaxed);
    state.globalEqLowMidDb.store(p.lowMidDb, std::memory_order_relaxed);
    state.globalEqHighMidDb.store(p.highMidDb, std::memory_order_relaxed);
    state.globalEqHighShelfDb.store(p.highShelfDb, std::memory_order_relaxed);
    state.stereoWidth.store(p.stereoWidth, std::memory_order_relaxed);
    state.globalEqLpfHz.store(p.lpfHz, std::memory_order_relaxed);

    if (settingsFile != juce::File() && !settingsFile.existsAsFile())
        saveToDisk(state);
}

void GlobalOutputEq::saveToDisk(const RigState& state) const
{
    if (settingsFile == juce::File())
        return;

    auto profToVar = [](const GlobalEqProfileData& p) -> juce::var
    {
        auto* o = new juce::DynamicObject();
        o->setProperty("hpfHz",       p.hpfHz);
        o->setProperty("lowShelfDb",  p.lowShelfDb);
        o->setProperty("lowMidDb",    p.lowMidDb);
        o->setProperty("highMidDb",   p.highMidDb);
        o->setProperty("highShelfDb", p.highShelfDb);
        o->setProperty("lpfHz",       p.lpfHz);
        o->setProperty("stereoWidth", p.stereoWidth);
        return juce::var(o);
    };

    auto p0 = profiles[0];
    auto p1 = profiles[1];
    const int activeIdx = std::clamp(state.globalEqProfile.load(std::memory_order_relaxed), 0, 1);
    auto& activeRef = (activeIdx == 0) ? p0 : p1;
    activeRef.hpfHz       = state.globalEqHpfHz.load(std::memory_order_relaxed);
    activeRef.lowShelfDb  = state.globalEqLowShelfDb.load(std::memory_order_relaxed);
    activeRef.lowMidDb    = state.globalEqLowMidDb.load(std::memory_order_relaxed);
    activeRef.highMidDb   = state.globalEqHighMidDb.load(std::memory_order_relaxed);
    activeRef.highShelfDb = state.globalEqHighShelfDb.load(std::memory_order_relaxed);
    activeRef.stereoWidth = state.stereoWidth.load(std::memory_order_relaxed);
    activeRef.lpfHz       = state.globalEqLpfHz.load(std::memory_order_relaxed);

    auto* root = new juce::DynamicObject();
    juce::Array<juce::var> entries;
    {
        const juce::ScopedLock lock(calibrationLock);
        juce::Array<juce::var> trims;
        for(const auto& [device,db]:inputTrims)
        {
            auto* item=new juce::DynamicObject();
            item->setProperty("device",device);
            item->setProperty("db",db);
            trims.add(juce::var(item));
        }
        root->setProperty("globalInputTrims",trims);
        for (const auto& [device, level] : calibration)
        {
            auto* entry = new juce::DynamicObject();
            entry->setProperty("device", device);
            entry->setProperty("dBu", level);
            entries.add(juce::var(entry));
        }
    }
    root->setProperty("namCalibration", entries);
    root->setProperty("schemaVersion",      2);
    root->setProperty("activeProfile",      activeIdx);
    root->setProperty("bypass",             state.globalEqBypass.load(std::memory_order_relaxed));
    root->setProperty("textSizeMode",       std::clamp(state.textSizeMode.load(std::memory_order_relaxed), 0, 2));
    root->setProperty("audioQualityMode",   std::clamp(state.audioQualityMode.load(std::memory_order_relaxed), 0, 1));
    root->setProperty("autoProtectEnabled",   state.autoProtectEnabled.load(std::memory_order_relaxed));
    root->setProperty("callTargetDeviceName", callTargetDeviceName);
    root->setProperty("callSendLevelDb",      std::clamp(state.callSendLevelDb.load(std::memory_order_relaxed), -24.0f, 6.0f));
    root->setProperty("callAutoSwitchShared", state.callAutoSwitchShared.load(std::memory_order_relaxed));
    root->setProperty("callMicIn1Enabled",    state.callMicIn1Enabled.load(std::memory_order_relaxed));
    root->setProperty("callMicLevelDb",       std::clamp(state.callMicLevelDb.load(std::memory_order_relaxed), -24.0f, 12.0f));
    root->setProperty("phones",        profToVar(p0));
    root->setProperty("paFoh",         profToVar(p1));

    settingsFile.getParentDirectory().createDirectory();
    settingsFile.replaceWithText(juce::JSON::toString(juce::var(root), false));
}

float GlobalOutputEq::computeMagnitudeDb(const GlobalEqProfileData& prof, double sampleRate, double freqHz) noexcept
{
    const double sr = std::max(8000.0, sampleRate);
    const double w  = 2.0 * juce::MathConstants<double>::pi * std::clamp(freqHz, 15.0, sr * 0.49) / sr;

    auto hpMagSq = [&](double fc, double q) noexcept -> double
    {
        const double w0 = 2.0 * juce::MathConstants<double>::pi * std::clamp(fc, 10.0, sr * 0.48) / sr;
        const double c = std::cos(w0), a = std::sin(w0) / (2.0 * q), a0 = 1.0 + a;
        return evalBiquadMagSq(((1.0 + c) * 0.5) / a0, -(1.0 + c) / a0, ((1.0 + c) * 0.5) / a0,
                               (-2.0 * c) / a0, (1.0 - a) / a0, w);
    };
    auto lpMagSq = [&](double fc, double q) noexcept -> double
    {
        const double w0 = 2.0 * juce::MathConstants<double>::pi * std::clamp(fc, 10.0, sr * 0.48) / sr;
        const double c = std::cos(w0), a = std::sin(w0) / (2.0 * q), a0 = 1.0 + a;
        return evalBiquadMagSq(((1.0 - c) * 0.5) / a0, (1.0 - c) / a0, ((1.0 - c) * 0.5) / a0,
                               (-2.0 * c) / a0, (1.0 - a) / a0, w);
    };
    auto peakMagSq = [&](double fc, double q, double db) noexcept -> double
    {
        const double A = std::pow(10.0, db / 40.0);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * fc / sr;
        const double c = std::cos(w0), a = std::sin(w0) / (2.0 * q), a0 = 1.0 + a / A;
        return evalBiquadMagSq((1.0 + a * A) / a0, (-2.0 * c) / a0, (1.0 - a * A) / a0,
                               (-2.0 * c) / a0, (1.0 - a / A) / a0, w);
    };
    auto lsMagSq = [&](double fc, double db) noexcept -> double
    {
        const double A = std::pow(10.0, db / 40.0);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * fc / sr;
        const double c = std::cos(w0), a = std::sin(w0) / std::sqrt(2.0), t = 2.0 * std::sqrt(A) * a;
        const double a0 = (A + 1.0) + (A - 1.0) * c + t;
        return evalBiquadMagSq((A * ((A + 1.0) - (A - 1.0) * c + t)) / a0,
                               (2.0 * A * ((A - 1.0) - (A + 1.0) * c)) / a0,
                               (A * ((A + 1.0) - (A - 1.0) * c - t)) / a0,
                               (-2.0 * ((A - 1.0) + (A + 1.0) * c)) / a0,
                               ((A + 1.0) + (A - 1.0) * c - t) / a0, w);
    };
    auto hsMagSq = [&](double fc, double db) noexcept -> double
    {
        const double A = std::pow(10.0, db / 40.0);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * fc / sr;
        const double c = std::cos(w0), a = std::sin(w0) / std::sqrt(2.0), t = 2.0 * std::sqrt(A) * a;
        const double a0 = (A + 1.0) - (A - 1.0) * c + t;
        return evalBiquadMagSq((A * ((A + 1.0) + (A - 1.0) * c + t)) / a0,
                               (-2.0 * A * ((A - 1.0) + (A + 1.0) * c)) / a0,
                               (A * ((A + 1.0) + (A - 1.0) * c - t)) / a0,
                               (2.0 * ((A - 1.0) - (A + 1.0) * c)) / a0,
                               ((A + 1.0) - (A - 1.0) * c - t) / a0, w);
    };

    double totalSq = hpMagSq(prof.hpfHz, 0.7071)
                   * lsMagSq(100.0, prof.lowShelfDb)
                   * peakMagSq(350.0, 1.0, prof.lowMidDb)
                   * peakMagSq(2800.0, 1.2, prof.highMidDb)
                   * hsMagSq(7500.0, prof.highShelfDb)
                   * lpMagSq(prof.lpfHz, 0.7071);

    return static_cast<float>(10.0 * std::log10(std::max(1.0e-6, totalSq)));
}

} // namespace worship
