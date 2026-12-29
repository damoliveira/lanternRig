#include "Audio/PresetManager.h"
#include "Audio/BlockProfiler.h"
#include "Audio/CaptureCatalog.h"
#include "DSP/AutoSwell.h"
#include "Audio/BlockSettings.h"
#include "Audio/ChainTransition.h"
#include "DSP/DspUtils.h"
#include "DSP/DriveSection.h"
#include "DSP/LevelMatch.h"
#include "DSP/ChainEq.h"
#include "Audio/ExtraProcessor.h"
#include "Audio/Spillover.h"
#include "Audio/AmbientHold.h"
#include "Audio/PatchHistory.h"
#include "Audio/BlockLocks.h"
#include "Audio/SceneMorph.h"
#include "Audio/MidiControllerManager.h"
#include "Audio/Setlist.h"
#include "DSP/PitchSection.h"
#include "DSP/CabSection.h"
#include "DSP/AmpSection.h"
#include "DSP/InputSection.h"
#include "DSP/GlobalOutputEq.h"
#include "DSP/StereoMonitor.h"
#include "NAM/get_dsp.h"
#include <filesystem>
#include "Audio/CabRouting.h"
#include "DSP/StereoReverb.h"
#include "DSP/Hadamard.h"
#include "DSP/StereoDelay.h"
#include "DSP/StereoModulation.h"
#include "UI/CodexPanel.h"
#include "UI/HexPanel.h"
#include "UI/GlobalInputPanel.h"
#include "UI/TextInputFocus.h"
#include "UI/MidiControllers.h"
#include "UI/BpmField.h"
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <thread>

std::unique_ptr<nam::DSP> loadReferenceA2(const std::filesystem::path& file);

namespace
{
using namespace worship;

void check(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}

// Null the loaded amp against an independent instance of the linked NAM core.
// Both see identical mono samples at the capture rate, without cab or global EQ.
void compareNam(const juce::File& file)
{
    constexpr int block = 64;
    constexpr int maxBlock = 4096;
    auto reference = nam::get_dsp(std::filesystem::path(file.getFullPathName().toWideCharPointer()));
    check(reference && reference->NumInputChannels() == 1 && reference->NumOutputChannels() == 1,
          "Expected a mono NAM");
    double rate = reference->GetExpectedSampleRate();
    if (rate <= 1000) rate = 48000;
    reference->SetPrewarmOnReset(true);
    reference->Reset(rate, maxBlock);

    RigState state;
    state.ampMode = int(AmpMode::NAM);
    state.namNormalize = false;
    state.namEqEnabled = true; // neutral post-EQ must be transparent
    AmpSection amp;
    amp.prepare(rate, maxBlock);
    amp.loadNamFileAsync(file);
    for (int i = 0; i < 5000 && amp.getNamStatusText().startsWith("Loading:"); ++i)
        juce::Thread::sleep(2);
    if (amp.getNamStatusText().startsWith("NAM Error:"))
        throw std::runtime_error(amp.getNamStatusText().toStdString());

    double signal = 0, residual = 0, peak = 0;
    for (int b = 0; b < 224; ++b)
    {
        std::array<float, block> actual {};
        std::array<double, block> input {}, output {};
        // Silence during the intentional amp-switch fade, then a guitar-range multitone.
        if (b >= 32)
            for (int i = 0; i < block; ++i)
            {
                const double t = (b * block + i) * juce::MathConstants<double>::twoPi / rate;
                actual[i] = float(0.08 * std::sin(82.41*t) + 0.04 * std::sin(196*t)
                                + 0.02 * std::sin(659*t) + 0.01 * std::sin(3150*t));
                input[i] = actual[i];
            }
        double* in = input.data();
        double* out = output.data();
        reference->process(&in, &out, block);
        amp.process(actual.data(), block, state);
        check(amp.isNamCurrentlyActive() && !state.namRateMismatch, "NAM not running natively");
        if (b < 32) continue;
        for (int i = 0; i < block; ++i)
        {
            const double diff = actual[i] - float(output[i]);
            signal += output[i] * output[i];
            residual += diff * diff;
            peak = std::max(peak, std::abs(diff));
        }
    }
    std::cout << file.getFileName() << " fullRig=" << amp.isFullRigActive()
              << " peakError=" << peak << " relativeRMS=" << std::sqrt(residual / signal) << std::endl;
    check(signal > 0 && std::isfinite(signal) && residual < 1.e-10 * signal, "NAM null test failed");
}

void compareA2(const juce::File& file, bool benchmark)
{
    juce::ScopedNoDenormals noDenormals;
    check(file.existsAsFile(), "NAM A2 file not found");
    const auto path = std::filesystem::path(file.getFullPathName().toWideCharPointer());
    auto original = loadReferenceA2(path);
    auto current = nam::get_dsp(path);
    check(original && current && current->NumInputChannels() == 1 && current->NumOutputChannels() == 1,
          "Expected a mono NAM A2");
    const double rate = current->GetExpectedSampleRate();
    check(std::isfinite(rate) && rate > 1000, "NAM A2 needs a valid sample rate");
    std::array<double, 512> input {}, a {}, b {};
    auto* in = input.data();
    auto* outA = a.data();
    auto* outB = b.data();
    for (const int size : { 64, 128, 256, 512 })
    {
        original->Reset(rate, size);
        current->Reset(rate, size);
        double peak = 0, residual = 0, energy = 0;
        const int blocks = benchmark ? 96000 / size : size;
        std::vector<double> before(blocks), after(blocks);
        int pos = 0;
        for (int block = -16; block < blocks; ++block)
        {
            // Odd stride visits each length 1..size once for these power-of-two capacities.
            const int n = benchmark || block < 0 ? size : 1 + (73 * block) % size;
            for (int i = 0; i < n; ++i, ++pos)
            {
                const double t = juce::MathConstants<double>::twoPi * pos / rate;
                input[i] = block < 0 ? 0.0 : ((pos % 1499 == 0) ? 0.8
                    : 0.10 * std::sin(110 * t) + 0.04 * std::sin(597.3 * t) + 0.01 * std::sin(4250 * t));
            }
            const auto run = [&](nam::DSP& engine, double** out)
            {
                const auto start = juce::Time::getHighResolutionTicks();
                engine.process(&in, out, n);
                return 1.e6 * juce::Time::highResolutionTicksToSeconds(juce::Time::getHighResolutionTicks() - start);
            };
            double ta, tb;
            if (block % 2) { ta = run(*original, &outA); tb = run(*current, &outB); }
            else { tb = run(*current, &outB); ta = run(*original, &outA); }
            if (block >= 0) { before[block] = ta; after[block] = tb; }
            for (int i = 0; i < n; ++i)
            {
                const double delta = a[i] - b[i];
                peak = std::max(peak, std::abs(delta));
                residual += delta * delta;
                energy += a[i] * a[i];
            }
        }
        std::cout << file.getFileName() << " frames=" << size << " peak=" << peak
                  << " relative=" << std::sqrt(residual / energy);
        if (benchmark)
        {
            std::sort(before.begin(), before.end());
            std::sort(after.begin(), after.end());
            std::cout << " median_us=" << before[blocks / 2] << "/" << after[blocks / 2]
                      << " p95_us=" << before[blocks * 95 / 100] << "/" << after[blocks * 95 / 100];
        }
        std::cout << std::endl;
        check(energy > 0 && std::isfinite(energy) && residual == 0, "NAM A2 differs from the original core");
    }
}

void namProfile(const juce::File& file)
{
    RigState s;
    s.namReference = true;
    s.namBCalibrated = true;
    s.namBNormalize = false;
    s.cabLowCutHz = 112;
    s.cabHighCutHz = 5325;
    s.globalEqHpfHz = 80;
    s.globalEqBypass = false;
    AssignManager assigns;
    auto json = PresetManager::toJsonVar(PresetManager::captureFromState("NAM", s, assigns, {}, {}));
    PresetData p;
    check(PresetManager::fromJsonVar(json, p) && p.namReference && p.namBCalibrated
          && !p.namBNormalize && p.cabLowCutHz == 112, "NAM preset overlay");
    json.getDynamicObject()->removeProperty("namReference");
    check(PresetManager::fromJsonVar(json, p) && !p.namReference, "Legacy NAM preset");

    GlobalOutputEq eq;
    eq.prepare(48000, 64);
    InputSection input;
    input.prepare(48000, 64);
    auto cab = std::make_unique<CabSection>();
    cab->prepare(48000, 64);
    s.cabEnabled = true;
    s.cabUseCustomIr = false;
    const auto measure = [&](bool enabled)
    {
        s.namReferenceActive = enabled;
        double energy = 0;
        for (int b = 0; b < 375; ++b)
        {
            std::array<float,64> x {};
            for (int i = 0; i < 64; ++i)
                x[i] = 0.05f * std::sin(float(juce::MathConstants<double>::twoPi * 82 * (b*64+i) / 48000));
            input.processInputConditioning(x.data(), 64, s);
            cab->processSlot(false, x.data(), 64, s);
            auto right = x;
            eq.processStereo(x.data(), right.data(), 64, s);
            if (b >= 125) for (float sample : x) energy += sample * sample;
        }
        return energy;
    };
    const double before = measure(false), after = measure(true), restored = measure(false);
    std::cout << "82 Hz filter change (dB): " << 10*std::log10(after/before) << std::endl;
    check(after > 9*before && std::abs(restored/before - 1) < 0.002 && s.cabLowCutHz == 112
          && s.hpf80Enabled && !s.globalEqBypass, "Reference filter restoration");

    juce::TemporaryFile config(".json");
    eq.setSettingsFile(config.getFile());
    eq.selectNamDevice("test", s);
    eq.selectInputDevice("ASIO/MK300",s);
    check(s.globalInputDb==0 && eq.setInputTrim("ASIO/MK300",-6.f,s),"New interface neutral");
    eq.selectInputDevice("ASIO/Q12",s);
    check(s.globalInputDb==0 && !eq.setInputTrim("ASIO/MK300",4,s),"Ignore stale trim panel");
    eq.setInputTrim("ASIO/Q12",2.5f,s);
    eq.setNamCalibration(0, 12.f, s);
    s.stereoWidth = 1.35f;
    eq.selectProfile(1, s);
    check(s.stereoWidth == 1.f, "PA width isolated");
    s.stereoWidth = .75f;
    eq.selectProfile(0, s);
    check(s.stereoWidth == 1.35f, "Phones width restored");
    eq.saveToDisk(s);
    GlobalOutputEq copy;
    copy.setSettingsFile(config.getFile());
    copy.loadFromDisk(s);
    copy.selectInputDevice("ASIO/Q12",s);
    check(s.globalInputDb==2.5f,"Q12 trim persisted");
    copy.selectInputDevice("ASIO/MK300",s);
    check(s.globalInputDb==-6.f,"MK300 trim persisted");
    {
        InputSection stage;
        stage.prepare(48000,64);
        float samples[64]{.5f};
        stage.processInputConditioning(samples,64,s);
        check(s.rawInputPeak==.5f && std::abs(s.trimmedInputPeak.load()-.250594f)<.00001f,
              "Global input before preset trim");
        const float previous=s.inputGainDb;
        s.inputGainDb=6.f;
        for(int i=0;i<14;++i)
        {
            std::fill_n(samples,64,.5f);
            stage.processInputConditioning(samples,64,s);
        }
        check(std::abs(s.inputPeakLinear.load()-.5f)<.001f,"Global and preset trims stack");
        s.inputGainDb=previous;
    }
    copy.selectInputDevice("WASAPI/MK300",s);
    check(s.globalInputDb==0,"Separate driver trim");
    check(s.stereoWidth == 1.35f && copy.getProfileCopy(1).stereoWidth == .75f, "Width profile persistence");
    copy.selectNamDevice("other", s);
    check(s.namInputReference() == RigState::noCalibration, "Calibration leaked to another device");
    copy.selectNamDevice("test", s);
    check(s.namInputReference() == 12 && s.namInterfaceDbu[1] == RigState::noCalibration, "Device calibration");

    juce::TemporaryFile fixture(".nam");
    check(fixture.getFile().replaceWithText(R"({"version":"0.5.4","architecture":"Linear","sample_rate":48000,
          "metadata":{"input_level_dbu":6,"output_level_dbu":9,"loudness":-24,"gear_type":"amp"},
          "config":{"receptive_field":1,"bias":false},"weights":[1.0]})"), "NAM fixture");
    auto load = [](AmpSection& amp, const juce::File& model, double rate)
    {
        amp.prepare(rate, 128);
        amp.loadNamFileAsync(model);
        for (int i = 0; i < 3000 && amp.getNamStatusText().startsWith("Loading:"); ++i)
            juce::Thread::sleep(2);
        if (!amp.captureInfo().rate) throw std::runtime_error(amp.getNamStatusText().toStdString());
    };
    s.ampMode = int(AmpMode::NAM);
    AmpSection amp;
    load(amp, fixture.getFile(), 48000);
    auto gain = [&](bool pedal)
    {
        std::array<float,64> x {};
        for (int b = 0; b < 60; ++b)
        {
            x.fill(0.05f);
            if (pedal) amp.processOd(x.data(), 64, s, 0, true);
            else amp.process(x.data(), 64, s);
        }
        return juce::Decibels::gainToDecibels(x.back()/0.05f);
    };
    s.namNormalize = false;
    check(std::abs(gain(false)-6) < .02f, "Input calibration gain");
    s.namCalibrated = true;
    check(std::abs(gain(false)-3) < .02f, "Calibrated return");
    s.namNormalize = true;
    s.namCalibrated = false;
    check(std::abs(gain(false)-12) < .02f, "Normalized return");
    s.namReferenceActive = true;
    s.namBass = 1.f;
    check(std::abs(gain(false)-6) < .02f, "Reference overrides normalization and EQ");
    check(std::abs(gain(true)-3) < .02f, "Pedal return");

    for (double rate : {44100., 96000.})
    {
        auto render = [&](int block)
        {
            AmpSection other;
            load(other, file, rate);
            std::vector<float> x(16384);
            for (int i = 0; i < int(x.size()); ++i)
                x[i] = float(0.1 * std::sin(i * 2 * juce::MathConstants<double>::pi * 220 / rate));
            for (int i = 0; i < int(x.size()); i += block)
                other.process(x.data()+i, std::min(block, int(x.size())-i), s);
            check(s.namRateMismatch, "Missing rate conversion");
            return x;
        };
        const auto x = render(64), y = render(113);
        double error = 0, energy = 0;
        for (size_t i = 2048; i < x.size(); ++i)
        {
            error += (x[i]-y[i])*(x[i]-y[i]);
            energy += x[i]*x[i];
        }
        std::cout << rate << " Hz block relative RMS: " << std::sqrt(error/energy) << std::endl;
        check(energy > 0 && error < 1.e-6 * energy, "NAM rate conversion block dependence");
    }
}

void cab()
{
    {
        juce::TemporaryFile a(".wav"), b(".wav");
        auto writeImpulse = [](const juce::File& path, int rate, int offset, float sign)
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> stream = path.createOutputStream();
            auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions{}.withSampleRate(rate)
                                              .withNumChannels(1).withBitsPerSample(24));
            juce::AudioBuffer<float> impulse(1, rate / 10);
            impulse.clear();
            impulse.setSample(0, 0, .02f); // preserve attack when JUCE trims leading silence
            for (int i = 0; i < rate/100; ++i)
                impulse.setSample(0, offset + i, sign * .7f * float(std::exp(-4000.*i/rate)));
            check(writer && writer->writeFromAudioSampleBuffer(impulse, 0, impulse.getNumSamples()), "IR test WAV");
        };
        writeImpulse(a.getFile(), 48000, 48, 1);
        writeImpulse(b.getFile(), 96000, 192, -1);
        for (bool full : {false, true})
        {
            const auto match = CabSection::analysePair(a.getFile(), b.getFile(), 48000, full);
            check(match.reliable && match.flipB(false) && std::abs(match.delayMs+1) < .05f,
                  "WAV polarity and delay after resampling");
        }
        const auto same = CabSection::analysePair(a.getFile(), a.getFile(), 48000, false);
        check(same.reliable && same.delayMs == 0 && !same.flipB(false), "Aligned IR unchanged");
    }
    for (const int rate : {44100, 48000, 96000})
    {
        const int lag = rate / 1000;
        std::vector<float> a(2048), b(2048);
        check(!IrAlignment::estimate(a,b,rate).reliable, "Silent IR");
        a[12] = 1; b[12+lag] = -.5f;
        const auto result = IrAlignment::estimate(a,b,rate);
        check(result.reliable && result.flipB(false) && !result.flipB(true)
              && std::abs(result.delayMs * rate / 1000 + lag) < .001, "Delayed inverted B");
        b[12+lag] = .5f;
        const auto other = IrAlignment::estimate(b,a,rate);
        check(other.reliable && !other.flipB(false) && std::abs(other.delayMs + result.delayMs) < .001, "Delayed A");
        std::fill(b.begin(), b.end(), .1f);
        check(!IrAlignment::estimate(a,b,rate).reliable, "Unrelated IR");
        IrTapDelay tap;
        tap.prepare(rate);
        float left[137] {}, right[137] {};
        for (int i = 0; i < 14; ++i) tap.process(left, right, 137, other.delayMs);
        left[0] = 1.f; right[0] = -.25f;
        tap.process(left, right, 137, other.delayMs);
        check(std::abs(left[lag]-1.f) < .001f && std::abs(right[lag]+.25f) < .001f, "IR delay tap");
    }
    auto dual = ChainTopology::makeDualAmpStereo();
    int stage = -1, lane = -1;
    bool bottom = false;
    check(dual.findNode(ChainNodeType::CabB, stage, bottom, lane)
          && dual.stages[size_t(stage)].cabOrientation() == 1, "Parallel IR routing");
    auto& m = dual.stages[size_t(stage)].merge;
    m.irDelayMs = -1.5f; m.irFlipB = true; m.irPair = 321;
    ChainTopology restoredGraph;
    check(ChainTopology::fromJsonVar(juce::JSON::parse(juce::JSON::toString(dual.toJsonVar())), restoredGraph)
          && restoredGraph.stages[size_t(stage)].merge.irPair == 321
          && restoredGraph.stages[size_t(stage)].merge.irFlipB
          && restoredGraph.stages[size_t(stage)].merge.irDelayMs == -1.5f, "IR preset recall");
    check(captureIncludesCab("amp_cab", "Match C30"), "NAM amp_cab");
    check(!captureIncludesCab("amp", "Full Rig"), "explicit amp tag wins");
    check(captureIncludesCab({}, "Clean FULL_RIG"), "untagged full rig");
    check(!captureIncludesCab({}, "Clean"), "unknown NAM");
    CabRoute route;
    auto a = route.fork(), b = route.fork();
    a.visitAmp(true, true);
    b.visitAmp(true, false);
    check(a.fullRig && !b.fullRig, "cab routing leaked across lanes");
    check(route.merge(a,b,false,false) == CabRoute::Mix::both && !route.fullRig, "both amps");
    b = route.fork();
    check(route.merge(a,b,false,false) == CabRoute::Mix::both, "manual non-amp branch muted");
    b.visitAmp(false, false);
    check(route.merge(a,b,false,false) == CabRoute::Mix::top && route.fullRig, "single amp centering");
    check(route.merge(b,a,false,false) == CabRoute::Mix::bottom && route.fullRig, "single B centering");
    route.visitAmp(true, false);
    check(!route.fullRig, "amp change did not restore cab");

    RigState s;
    s.cabEnabled = false;
    s.cabBEnabled = true;
    s.cabBOutputDb = -4;
    s.cabBLowCutHz = 140;
    s.cabBHighCutHz = 5200;
    auto cab = std::make_unique<CabSection>();
    auto reference = std::make_unique<CabSection>();
    cab->prepare(48000, 64);
    reference->prepare(48000, 64);
    std::array<float, 128> x {}, y {}, z {};
    for (int block = 0; block < 32; ++block)
    {
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = float(0.04 * std::sin(0.04 * double(block*x.size()+i)));
        y = z = x;
        cab->processSlot(false, y.data(), int(y.size()), s);
        if (block > 5) check(y == x, "Cab A failed bypass");
        cab->processSlot(true, z.data(), int(z.size()), s);
        y = x;
        reference->processSlot(true, y.data(), int(y.size()), s);
        check(z == y && z != x, "Cab B depends on Cab A");
    }
    AssignManager assigns;
    const auto patch = PresetManager::captureFromState("Cabs", s, assigns, {}, {});
    auto json = PresetManager::toJsonVar(patch);
    PresetData p;
    check(PresetManager::fromJsonVar(json,p) && p.cabBLowCutHz == 140 && p.cabBHighCutHz == 5200
          && p.cabBOutputDb == -4, "Cab B recall");
    json.getDynamicObject()->removeProperty("cabBOutputDb");
    check(PresetManager::fromJsonVar(json,p) && p.cabBOutputDb == p.cabOutputDb, "legacy shared level");
}

void pog()
{
    juce::ScopedNoDenormals denormals;
    constexpr double tau = juce::MathConstants<double>::twoPi;
    auto fx = std::make_unique<PitchSection>();
    RigState s;
    s.pogEnabled = true;
    const auto voice = [&s](int v)
    {
        s.pogDry = v < 0 ? 1.0f : 0.0f;
        s.pogSub2Oct = v == 0 ? 1.0f : 0.0f;
        s.pogSubOct = v == 1 ? 1.0f : 0.0f;
        s.pogOctUp = v == 2 ? 1.0f : 0.0f;
        s.pogOct2Up = v == 3 ? 1.0f : 0.0f;
    };
    const auto run = [&](std::vector<float> x, int block)
    {
        for (int i = 0; i < int(x.size()); i += block)
            fx->processPog(x.data() + i, std::min(block, int(x.size()) - i), s);
        for (auto sample : x)
            check(std::isfinite(sample) && std::abs(sample) <= 1, "POG invalid sample");
        return x;
    };

    // Project onto each expected partial with a Hann window. A wrong pitch,
    // missing inner chord tone or octave collapsing into dry must fail.
    const auto amplitude = [&](const std::vector<float>& x, double hz, int sr)
    {
        double a = 0, b = 0;
        const int n = sr;
        for (int i = 0; i < n; ++i)
        {
            const double y = x[sr/4+i] * (1 - std::cos(tau * i / n));
            a += y * std::cos(tau * hz * i / sr);
            b += y * std::sin(tau * hz * i / sr);
        }
        return 2 * std::hypot(a,b) / n;
    };
    for (int sr : { 44100, 48000, 96000 })
    {
        fx->prepare(sr, 128);
        s.octaveDry = 0;
        std::vector<float> x(sr * 5 / 4);
        for (int voiceIndex : { 1, 2 })
        {
            s.octaveEnabled = true;
            s.octaveSub = voiceIndex == 1 ? 1.f : 0.f;
            s.octaveSub2 = voiceIndex == 2 ? 1.f : 0.f;
            for (int i = 0; i < int(x.size()); ++i)
                x[i] = float(0.25 * std::sin(tau * 220 * i / sr));
            for (int i = 0; i < int(x.size()); i += 113)
                fx->processOctave(x.data() + i, std::min(113, int(x.size()) - i), s);
            check(amplitude(x, voiceIndex == 1 ? 110 : 55, sr) > 0.1
                  && amplitude(x, 220, sr) < 0.005, "Octave divider pitch");
        }
        s.octaveEnabled = false;
        std::fill(x.begin(), x.end(), 0.125f);
        fx->processOctave(x.data(), int(x.size()), s);
        check(x.back() == 0.125f, "Octave bypass");
    }
    constexpr double chord[] { 82.407, 123.471, 164.814, 207.652, 246.942, 329.628 };
    constexpr double ratios[] { 0.25, 0.5, 2, 4 };
    for (int sr : { 44100, 48000, 96000 })
    {
        fx->prepare(sr, 128);
        std::vector<float> input(sr * 5 / 4);
        for (int i = 0; i < int(input.size()); ++i)
            for (double f : chord)
                input[i] += float(0.05 * std::sin(tau * f * i / sr));
        voice(-1);
        check(run(input, 64) == input, "POG dry must be bit exact");
        for (int quality : { 0, 1 })
        {
            s.audioQualityMode = quality;
            for (int v = 0; v < 4; ++v)
            {
                fx->reset();
                voice(v);
                const auto x = run(input, quality == 0 ? 64 : 127);
                for (double hz : chord)
                    check(amplitude(x, hz * ratios[v], sr) > 0.014, "POG missing octave in chord");
            }
        }
    }
    fx->prepare(48000, 128);
    std::vector<float> glide(96000);
    double phase = 0;
    for (int i = 0; i < int(glide.size()); ++i)
    {
        phase += tau * (70 + 530.0 * i / glide.size()) / 48000;
        glide[i] = float(0.13 * std::sin(phase));
    }
    voice(2);
    const auto shifted = run(glide, 32);
    fx->reset();
    const auto other = run(glide, 257); // larger than the prepared block
    for (int i = 0; i < int(glide.size()); ++i)
        check(std::abs(shifted[i] - other[i]) < 0.0001f, "POG buffer-dependent pitch");
    for (int i = 80000; i < 88000; i += 240)
    {
        double power = 0;
        for (int j = i; j < i+240; ++j) power += shifted[j] * shifted[j];
        check(power / 240 > 0.0018 && power / 240 < 0.009, "POG bend crossover dropout or doubling");
    }
    s.autoProtectTripped = true;
    run(glide, 64);
    check(run(glide, 32) == glide, "POG protection bypass");
    s.autoProtectTripped = false;
    std::vector<float> note(60000);
    for (int i = 0; i < 60000; ++i) note[i] = float(0.12 * std::sin(tau * 220 * i / 48000));
    s.pogDetune = 12;
    for (int v : {2, 3})
    {
        fx->reset();
        voice(v);
        auto x = run(note, 96);
        check(amplitude(x, 220 * ratios[v] * std::exp2((v == 2 ? 12.0 : -12.0)/1200), 48000) > 0.04,
              "POG detune direction");
    }
    fx->reset();
    voice(-1);
    s.pogAttackMs = 100;
    s.pogSwellAll = true;
    auto pad = run(note, 64);
    check(std::abs(pad[50]) < 0.002f, "POG swell leaked initial attack");
    for (int i = 6000; i < 60000; ++i)
        check(std::abs(note[i]-pad[i]) < 0.001f, "POG retriggered on sustain");

    s.pogToneHz = 3150;
    s.fxMode = 2;
    s.octaveTone = 0.67f;
    s.pogSub2Oct = 0.21f;
    AssignManager assigns;
    auto patch = PresetManager::captureFromState("Octaves", s, assigns, {}, {});
    auto json = PresetManager::toJsonVar(patch);
    PresetData copy;
    check(PresetManager::fromJsonVar(juce::JSON::parse(juce::JSON::toString(json)), copy)
          && copy.fxMode == 2 && copy.octaveTone == 0.67f && copy.pogSub2Oct == 0.21f && copy.pogDetune == 12, "POG patch recall");
    json.getDynamicObject()->removeProperty("pogSub2Oct");
    json.getDynamicObject()->removeProperty("pogDetune");
    check(PresetManager::fromJsonVar(json, copy) && copy.pogSub2Oct == 0 && copy.pogDetune == 0,
          "POG legacy patch");
    SceneSnapshot scene;
    RigState restored;
    check(SceneSnapshot::fromJsonVar(SceneSnapshot::captureFromState(s, "Pad", SceneColor::Gold).toJsonVar(), scene),
          "POG scene load");
    SceneSnapshot::applyToStateGapless(scene, restored);
    check(restored.fxMode == 2 && restored.octaveTone == 0.67f, "Octave scene recall");
    check(restored.pogSub2Oct == 0.21f && restored.pogDetune == 12 && restored.pogToneHz == 3150
          && restored.pogSwellAll, "POG scene recall");
}

void presets()
{
    {
        juce::TemporaryFile temp(".json");
        Setlist saved, loaded;
        saved.songs.push_back({"Intro","Live","clean.json","Acento",92,14,3,2});
        saved.songs.push_back({"Final","Live","lead.json","",138,7,7,1});
        check(saved.save(temp.getFile()) && loaded.read(temp.getFile()) && loaded.songs.size()==2,
              "Setlist JSON round trip");
        const auto& s=loaded.songs.front();
        check(s.name=="Intro" && s.notes=="Acento" && s.bpm==92 && s.keyName()=="Dm"
              && s.scene==3 && s.pad==2,"Setlist song metadata");
        std::vector<BankData> banks(2);
        banks[1].folder=temp.getFile().getSiblingFile("Live");
        banks[1].patches.resize(2);
        banks[1].patches[0].file=banks[1].folder.getChildFile("clean.json");
        banks[1].patches[1].file=banks[1].folder.getChildFile("lead.json");
        check(s.locate(banks)==std::make_pair(1,0),"Setlist preset path");
        std::swap(banks[1].patches[0],banks[1].patches[1]);
        std::swap(banks[0],banks[1]);
        check(s.locate(banks)==std::make_pair(0,1),"Reordered library");
        banks[0].patches.pop_back();
        check(s.locate(banks).first<0,"Missing preset cannot load a different patch");
        saved.songs[0].bpm=0;
        check(!saved.save(temp.getFile()) && loaded.read(temp.getFile()),"Invalid song preserves existing list");
        temp.getFile().replaceWithText("broken");
        check(!loaded.read(temp.getFile()) && loaded.songs.size()==2,"Reject malformed setlist");
    }
    {
        juce::TemporaryFile storage(".json");
        CaptureCatalog library(storage.getFile());
        CaptureCatalog::Entry model;
        model.maker="Lantern";
        model.ir="IRs/Room.wav";
        model.input=-4.5f;
        model.output=3.f;
        model.mode=2;
        model.favourite=true;
        model.category=3;
        check(library.save("Models/A/amp.nam",model) && library.save("Models/B/amp.nam",{}),
              "Store separate capture profiles");
        CaptureCatalog restored(storage.getFile());
        auto a=restored.get("Models/A/amp.nam");
        check(a.matches("Models/A/amp.nam","lanTERN",3,true) && a.matches("Models/A/amp.nam","a/amp",0,false)
              && !a.matches("","",1,false) && !restored.get("Models/B/amp.nam").favourite,
              "Filter captures by folder, maker, category and favourite");
        check(a.input==-4.5f && a.output==3.f && a.mode==2 && a.ir==model.ir,"Restore NAM profile");
        storage.getFile().replaceWithText("invalid");
        check(!restored.save("Models/C.nam",{}) && storage.getFile().loadFileAsString()=="invalid",
              "Never overwrite a malformed capture catalog");
    }
    {
        using N = ChainNodeType;
        BlockLocks locks;
        PresetData a,b;
        a.delayEnabled=false;
        a.delayFeedback=.72f;
        a.delayTimeBMs=631.f;
        a.delaySync=true;
        a.blockTrimDb[int(N::Delay)]=-2.5f;
        a.namFilePath="Models/held.nam";
        a.cabIrPath="IR/held.wav";
        b.bpm=128;
        b.reverbMix=.19f;
        for (auto n : {N::Delay,N::AmpA,N::CabA}) locks.toggle(n,a);
        check(locks.overlay(b)==0 && !b.delayEnabled && b.delaySync && b.delayTimeBMs==631.f
              && b.delayFeedback==.72f && b.blockTrimDb[int(N::Delay)]==-2.5f
              && b.namFilePath==a.namFilePath && b.cabIrPath==a.cabIrPath
              && b.bpm==128 && b.reverbMix==.19f,"lock patch and preserve tempo");
        RigState live;
        live.delayMix=.6f;
        live.delayEnabled=true;
        SceneSnapshot scene;
        scene.delayMix=.1f;
        scene.delayEnabled=false;
        scene.reverbMix=.32f;
        locks.applyScene(scene,live,a.chainTopology);
        check(live.delayMix==.6f && live.delayEnabled && live.reverbMix==.32f && scene.delayMix==.1f,
              "scene preserves locked block only");
        locks.toggle(N::Delay,a);
        locks.applyScene(scene,live,a.chainTopology);
        check(live.delayMix==.1f && !live.delayEnabled,"unlock releases next recall");
        locks.clear();
        check(!locks.any(),"unlock all");
        locks.toggle(N::Delay,a);
        b.chainTopology.removeNode(N::Delay);
        check(locks.overlay(b)==0 && b.chainTopology.contains(N::Delay),"insert missing locked block");
        b.chainTopology={};
        for (int i=0;i<16;++i)
        {
            auto n=b.chainTopology.available(N::Reverb);
            if (isExtra(n)) b.chainTopology.kinds[extraIndex(n)]=N::Reverb;
            b.chainTopology.insertSeriesAt(n,i);
        }
        check(locks.overlay(b)==1 && !b.chainTopology.contains(N::Delay)
              && b.chainTopology.totalNodeCount()==16,"full graph does not evict");
        locks.clear();
        a.chainTopology.insertSeriesAt(N::Extra,1);
        a.chainTopology.kinds[0]=N::Delay;
        a.instances[0]=juce::var(123);
        locks.toggle(N::Extra,a);
        check(locks.overlay(b)==1 && b.chainTopology.kinds[0]==N::Reverb && b.instances[0].isVoid(),
              "occupied instance of another type stays intact");
        b.chainTopology.removeNode(N::Extra);
        check(locks.overlay(b)==0 && b.chainTopology.kind(N::Extra)==N::Delay && int(b.instances[0])==123,
              "suspended lock returns when space opens");
        AssignManager manager;
        PresetData boost;
        boost.soloBoostDb=4.5f;
        PresetManager::applyToState(boost,live,manager);
        check(live.soloBoostDb==0.f,"ordinary preset disarms solo");
        PresetManager::applyToState(boost,live,manager,nullptr,false,1ull<<int(N::SoloBoost));
        check(live.soloBoostDb==4.5f,"locked solo survives assign reset");
        live.soloBoostDb=0.f;
        PresetManager::applyToState(boost,live,manager,nullptr,true);
        check(live.soloBoostDb==4.5f,"history restores solo gain");
    }
    {
        using H = PatchHistory;
        H h;
        PresetData p;
        p.delayMix=.1f;
        h.reset(p);
        h.record(p);
        check(!h.canUndo() && !h.dirty(),"ignore identical edit");
        p.delayMix=.5f;
        p.chainTopology.insertSeriesAt(ChainNodeType::Eq,0);
        h.record(p);
        check(h.perform(H::toggle)->delayMix==.1f && h.sideB() && !h.dirty(),"B starts on original");
        check(h.perform(H::toggle)->chainTopology.contains(ChainNodeType::Eq),"A stores graph");
        h.perform(H::copyOther);
        check(h.perform(H::toggle)->delayMix==.5f && h.perform(H::undo)->delayMix==.1f,"copy undoable");
        check(h.perform(H::redo)->delayMix==.5f && h.perform(H::restore)->delayMix==.1f,"redo and original");
        h.markSaved(p);
        check(!h.dirty() && h.perform(H::toggle)->delayMix==.5f,"saving retains opposite side");
        for (int i=0;i<45;++i) { p.delayMix=.01f*i; h.record(p); }
        int count=0;
        while (h.perform(H::undo)) ++count;
        check(count==32,"history bounded");
        p.delayMix=.91f;
        h.record(p);
        check(!h.canRedo(),"new edit discards redo");
        h.reset(p);
        check(!h.canUndo() && !h.canRedo() && !h.sideB() && !h.dirty(),"preset boundary");
    }
    {
        RigState s;
        AssignManager assigns;
        s.presetTrimDb = -4.25f;
        ChainEqSettings eq;
        eq.gain[2] = -4.5f;
        eq.q[2] = 3;
        eq.low = 75;
        eq.graphic[1] = 6;
        s.chainEq.store(eq);
        const auto savedEq = juce::JSON::parse(juce::JSON::toString(blockSettings::capture(s, ChainNodeType::Eq)));
        s.chainEq.store({});
        check(blockSettings::apply(s, ChainNodeType::Eq, savedEq) && s.chainEq.load()==eq, "EQ block library");
        constexpr int mod = int(ChainNodeType::Mod);
        constexpr int delay = int(ChainNodeType::Delay);
        s.blockTrimDb[mod] = 4.f;
        s.blockTrimDb[delay] = 3.f;
        s.modEnabled = false;
        s.delayEnabled = true;
        auto mask = s.activeMatchBlocks((1u << mod) | (1u << delay));
        check(s.outputTrim(mask) == -1.25f, "bypass ignores compensation");
        s.modEnabled = true;
        mask = s.activeMatchBlocks((1u << mod) | (1u << delay));
        check(s.outputTrim(mask) == 2.75f && s.outputTrim(mask, mod, -1.f) == -2.25f, "preview replaces block");
        check(s.outputTrim(mask, 0, 5.f) == 6.f && s.outputTrim(0) == -4.25f, "cap stacked trims and ignore removed blocks");
        s.previewTrimDb = 3.f;
        auto data = PresetManager::toJsonVar(PresetManager::captureFromState("Level", s, assigns, {}, {}));
        PresetData patch;
        check(PresetManager::fromJsonVar(data, patch) && patch.presetTrimDb == -4.25f, "save committed trim only");
        PresetManager::applyToState(patch, s, assigns);
        check(s.previewTrimDb == -100.f, "clear preview on load");
        check(patch.chainEq == eq, "EQ preset round trip");
        data.getDynamicObject()->removeProperty("chainEq");
        check(s.blockTrimDb[mod] == 4.f && s.blockTrimDb[delay] == 3.f, "block trims persisted");
        data.getDynamicObject()->removeProperty("blockTrimDb");
        data.getDynamicObject()->removeProperty("presetTrimDb");
        check(PresetManager::fromJsonVar(data, patch) && patch.presetTrimDb == 0.f, "legacy unity trim");
        check(patch.blockTrimDb[mod] == 0.f, "legacy block unity");
        check(patch.chainEq == ChainEqSettings{}, "legacy EQ flat");
    }
    {
        RigState src, dst;
        src.shimmer.pitchB = 7;
        src.codex.width = 1.32f;
        src.delaySync = true;
        src.delayTimeBMs = 612;
        src.modSubdiv = 4;
        dst.bpm = 117;
        dst.reverb2Freeze = true;
        using N = ChainNodeType;
        src.bbGain = .77f;
        src.ts8Level = .32f;
        src.ampGain = .63f;
        dst.ampBEnabled = false;
        check(blockSettings::apply(dst, N::Ts8, blockSettings::capture(src, N::Bb))
              && dst.od2Model == int(OdModel::Bb) && dst.od2BbGain == .77f && !dst.ts8Enabled, "BB to OD2");
        check(blockSettings::apply(dst, N::Bb, blockSettings::capture(src, N::Ts8))
              && dst.od1Ts8Level == .32f && dst.bbGain == .5f, "TS8 to OD1");
        check(blockSettings::apply(dst, N::AmpB, blockSettings::capture(src, N::AmpA))
              && dst.ampBGain == .63f && !dst.ampBEnabled, "Amp A to B");
        src.cabUseCustomIr = false;
        src.cabOutputDb = -3;
        check(blockSettings::apply(dst, N::CabB, blockSettings::capture(src, N::CabA))
              && !dst.cabUseCustomIrB && dst.cabBOutputDb == -3, "Built-in cab");
        src.cabUseCustomIr = true;
        src.ampMode = int(AmpMode::NAM);
        src.namInputDb = 6;
        src.od1Model = int(OdModel::Nam);
        src.odNam[0].outputDb = -4;
        for (const auto node : {N::CabA, N::AmpA, N::Bb})
        {
            const auto target = node == N::CabA ? N::CabB : node == N::AmpA ? N::AmpB : N::Ts8;
            const auto dir = AssetLibrary::getDirectoryForType(blockSettings::assetType(node));
            const auto name = juce::Uuid().toString() + (node == N::CabA ? ".wav" : ".nam");
            const auto file = dir.getChildFile(name);
            const auto moved = dir.getChildFile("moved-" + juce::Uuid().toString()).getChildFile(name);
            auto data = blockSettings::capture(src, node);
            juce::File resolved;
            check(dir.createDirectory().wasOk() && file.replaceWithText("fixture")
                  && blockSettings::attachAsset(node, data, file), "Attach favorite file");
            data = juce::JSON::parse(juce::JSON::toString(data));
            const auto before = juce::JSON::toString(blockSettings::capture(dst, target));
            check(file.replaceWithText("changed") && !blockSettings::apply(dst, target, data, false, &resolved)
                  && file.deleteFile() && !blockSettings::apply(dst, target, data, false, &resolved)
                  && before == juce::JSON::toString(blockSettings::capture(dst, target)), "Missing or changed asset");
            check(moved.getParentDirectory().createDirectory().wasOk() && moved.replaceWithText("fixture")
                  && blockSettings::apply(dst, target, data, false, &resolved) && resolved == moved, "Moved favorite file");
            moved.deleteFile();
            moved.getParentDirectory().deleteFile();
        }
        check(dst.cabUseCustomIrB && dst.namBInputDb == 6 && dst.odNam[1].outputDb == -4, "Favorite slots");
        src.pogDetune = 13;
        src.whammyMode = 4;
        src.octaveTone = .73f;
        dst.whammyMidiCc = 22;
        dst.octaveEnabled = true;
        auto fxData = [&](int mode)
        {
            return juce::JSON::parse(juce::JSON::toString(blockSettings::capture(src, N::Pog, mode)));
        };
        check(blockSettings::apply(dst, N::Pog, fxData(0)) && dst.pogEnabled && !dst.octaveEnabled
              && dst.pogDetune == 13, "POG favorite");
        check(blockSettings::apply(dst, N::Pog, fxData(1)) && dst.whammyEnabled && !dst.pogEnabled
              && dst.whammyMode == 4 && dst.whammyMidiCc == 22, "Whammy favorite and MIDI");
        dst.whammyEnabled = false;
        check(blockSettings::apply(dst, N::Pog, fxData(2)) && !dst.octaveEnabled && dst.fxMode == 2
              && dst.octaveTone == .73f && dst.pogDetune == 13, "Octave favorite while bypassed");
        auto brokenFx = fxData(1);
        brokenFx.getDynamicObject()->setProperty("Interval", 7);
        check(!blockSettings::apply(dst, N::Pog, brokenFx) && dst.fxMode == 2
              && !blockSettings::apply(dst, N::Pog, fxData(1), true)
              && !blockSettings::apply(dst, N::Whammy, fxData(0))
              && blockSettings::apply(dst, N::Whammy, fxData(1)) && dst.fxMode == 2, "Legacy FX isolation");
        for (auto node : {N::Delay, N::Mod, N::Reverb, N::Gate, N::Wah, N::Comp, N::SoloBoost})
        {
            auto data = juce::JSON::parse(juce::JSON::toString(blockSettings::capture(src,node)));
            auto target = node == N::Delay ? N::Delay2 : node == N::Mod ? N::Mod2 : node == N::Reverb ? N::Reverb2 : node;
            check(blockSettings::apply(dst,target,data), "Block settings JSON");
        }
        check(dst.shimmer2.pitchB == 7 && dst.codex2.width == 1.32f && dst.delay2Sync
              && dst.delay2TimeBMs == 612 && dst.mod2Subdiv == 4 && dst.bpm == 117
              && dst.reverb2Freeze && !dst.delay2Enabled, "Block isolation");
        auto bad = blockSettings::capture(src,N::Delay);
        bad.getDynamicObject()->setProperty("Feedback", 2);
        check(!blockSettings::apply(dst,N::Delay,bad) && !dst.delaySync
              && !blockSettings::apply(dst,N::Mod,bad), "Invalid block data");
    }
    {
        RigState original, restored;
        AssignManager assigns;
        original.od1Model = int(OdModel::Nam);
        original.od2Model = int(OdModel::Nam);
        original.odNam[0].path = "Models/Driv\xc3\xa9.nam";
        original.odNam[1].path = "Models/Boost.nam";
        original.odNam[0].bass = 0.25f;
        original.odNam[1].mid = 0.75f;
        original.odNam[1].treble = 0.125f;
        original.odNam[0].eq = false;
        original.odNam[1].inputDb = -3.f;
        original.odNam[0].outputDb = 4.f;
        auto patch = PresetManager::captureFromState("OD", original, assigns, {}, {});
        PresetData copy;
        auto json = juce::JSON::toString(PresetManager::toJsonVar(patch));
        check(PresetManager::fromJsonVar(juce::JSON::parse(json), copy), "OD NAM JSON");
        PresetManager::applyToState(copy, restored, assigns);
        check(restored.od1Model == int(OdModel::Nam) && restored.od2Model == int(OdModel::Nam)
              && restored.odNam[0].path == original.odNam[0].path
              && restored.odNam[1].path == original.odNam[1].path
              && restored.odNam[0].bass == 0.25f && restored.odNam[1].mid == 0.75f
              && restored.odNam[1].treble == 0.125f && restored.odNam[1].inputDb == -3.f
              && restored.odNam[0].outputDb == 4.f && !restored.odNam[0].eq && restored.odNam[1].eq
              && restored.namEqEnabled && restored.namBEqEnabled, "OD NAM independent patch recall");
    }
    struct Sandbox
    {
        juce::File root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("LanternRig-" + juce::Uuid().toString());
        ~Sandbox() { root.deleteRecursively(); }
    } temp;
    check(temp.root.createDirectory().wasOk(), "temp directory");
    PresetManager library(temp.root.getChildFile("legacy"), temp.root.getChildFile("library"));
    check(library.isFactoryBank(0) && library.isFactoryBank(1)
          && !library.renameBank(0, "Renamed") && !library.renameBank(1, "Renamed")
          && !library.deleteBank(0) && !library.deleteBank(1), "protect factory banks");
    const auto edited = library.getPatch(0, 0)->file;
    const auto editedJson = edited.loadFileAsString() + "  ";
    const auto missing = library.getPatch(0, 1)->file;
    const auto gospel = library.getPatch(1, 0)->file;
    check(edited.replaceWithText(editedJson) && missing.deleteFile() && gospel.deleteFile(), "stage recovery");
    check(library.restoreMissingPresets(PresetManager::FactoryBank::Worship) == 1
          && missing.existsAsFile() && !gospel.exists() && edited.loadFileAsString() == editedJson,
          "restore Worship alone without overwriting edits");
    check(library.restoreMissingPresets(PresetManager::FactoryBank::Gospel) == 1
          && gospel.existsAsFile() && library.getBanks()[1].patches.size() == 2
          && library.restoreMissingPresets(PresetManager::FactoryBank::Gospel) == 0, "restore Gospel once");
    const int bank = library.createBank("Test");
    check(bank >= 0 && library.getBanks().at(static_cast<size_t>(bank)).name == "Test", "create bank");
    check(library.createBlankPatch(bank, "A"), "create A");
    check(library.createBlankPatch(bank, "B:C"), "create B");
    const auto a = library.getPatch(bank, 0)->file;
    const auto b = library.getPatch(bank, 1)->file;
    const auto original = b.loadFileAsString();
    check(library.createBank("Test") == -1 && library.createBank("..") == -1
          && library.createBank(".hidden") == -1 && !library.renameBank(bank, ".hidden")
          && library.duplicateBank(bank, "01 - Worship") == -1
          && library.duplicateBank(0, "Test") == -1
          && library.duplicateBank(bank, "Test") == -1, "reject bank collisions");
    const int clone = library.duplicateBank(bank, "Test Copy");
    check(clone >= 0 && library.getPatch(clone, 1) != nullptr
          && library.getPatch(clone, 1)->file.loadFileAsString() == original, "duplicate complete bank");
    const auto exported = temp.root.getChildFile("Test.worshipbank.json");
    check(library.exportBankToFile(bank, exported), "export test bank");
    const int imported = library.importBankFromFile(exported);
    check(imported >= 0 && imported != bank && library.getPatch(imported, 1) != nullptr
          && library.getPatch(imported, 1)->name == "B:C" && b.loadFileAsString() == original,
          "import into separate bank without overwriting");
    const auto count = library.getNumBanks();
    check(exported.replaceWithText(R"({"bankName":"Invalid","patches":[{"name":"B:C"},{"name":"B?C"}]})")
          && library.importBankFromFile(exported) == -1
          && !temp.root.getChildFile("library/Invalid").exists(), "no partial bank on patch collision");
    check(exported.replaceWithText(R"({"bankName":"Invalid","patches":false})")
          && library.importBankFromFile(exported) == -1 && library.getNumBanks() == count,
          "reject malformed patch collection");
    check(!library.renamePatch(bank, 0, "B?C"), "rename collision");
    check(!library.createBlankPatch(bank, "B-C"), "create collision");
    check(library.getPatch(bank, 0)->name == "A" && a.existsAsFile()
          && b.loadFileAsString() == original, "collision changed data");
    check(library.renamePatch(bank, 0, "AA") && !a.exists(), "rename A");
    const auto renamed = library.getPatch(bank, 0)->file;
    auto copy = *library.getPatch(bank, 0);
    check(library.savePatchObject(bank, copy, renamed), "explicit overwrite");
    check(library.deletePatch(bank, 0) && !renamed.exists(), "delete AA");
    check(b.deleteFile() && !library.deletePatch(bank, 0), "missing patch reported as deleted");
    check(library.duplicateBank(bank, "Incomplete") == -1
          && !temp.root.getChildFile("library/Incomplete").exists(), "no partial copy on missing file");
}

void topology()
{
    {
        using N = ChainNodeType;
        for (auto family : {N::Gate,N::Comp,N::Pog,N::Wah,N::Bb,N::AmpA,N::CabA,N::SoloBoost,
                            N::Mod,N::Reverb,N::Delay,N::Eq})
        {
            ChainTopology t;
            for (int i=0;i<16;++i)
            {
                auto id = t.available(family);
                if (isExtra(id)) t.kinds[extraIndex(id)] = family;
                check(i==0 ? t.insertSeriesAt(id,0) : t.insertIntoParallelLane(id,0,true,i), "16 repeated blocks");
            }
            check(t.totalNodeCount()==16 && t.available(N::Gate)==N::None
                  && !t.insertSeriesAt(N::Whammy,1),"16 including parallel lanes");
            ChainTopology parsed;
            check(ChainTopology::fromJsonVar(t.toJsonVar(),parsed) && parsed.totalNodeCount()==16
                  && parsed.kinds==t.kinds, "repeated block routing persists");
        }
        ChainTopology t;
        RigState s;
        AssignManager assigns;
        for (int i=0;i<16;++i)
        {
            const auto family = i%2 ? N::Delay : N::Reverb;
            auto id = t.available(family);
            if (isExtra(id))
            {
                int k=extraIndex(id);
                t.kinds[k]=family;
                auto& slot = *(s.instances[k]=std::make_shared<RigState>());
                slot.delayTimeAMs = 100+i;
                slot.reverbMix = .01f*i;
                slot.enableInstance(family,i!=6);
            }
            check(t.insertSeriesAt(id,i),"mixed chain");
        }
        auto saved = PresetManager::captureFromState("Multi",s,assigns,{},{},{},&t);
        PresetData decoded;
        check(PresetManager::fromJsonVar(juce::JSON::parse(juce::JSON::toString(PresetManager::toJsonVar(saved))),decoded),"multi JSON");
        PresetManager::applyToState(decoded,s,assigns);
        check(s.instances[1] && s.instances[11] && s.instances[1]->delayTimeAMs==105
              && s.instances[11]->delayTimeAMs==115 && !s.instances[2]->instanceOn
              && std::abs(s.instances[4]->reverbMix-.08f)<.0001f,"independent instance settings");
        SignalChainGraph graph;
        graph.publishTopology(decoded.chainTopology);
        auto retained=s.instances[1];
        retained->delayTimeAMs=355;
        s.masterVolumeDb=-26;
        PresetManager::applyToState(decoded,s,assigns,&graph,true);
        check(s.masterVolumeDb==-26 && s.instances[1]==retained && retained->delayTimeAMs==105,
              "revision preserves master and reuses matching slots");
    }
    {
        auto t = ChainTopology::makeDefaultSeries();
        t.insertSeriesAt(ChainNodeType::Eq, 2);
        ChainTopology parsed;
        check(ChainTopology::fromJsonVar(t.toJsonVar(), parsed)
              && parsed.stages[2].contains(ChainNodeType::Eq), "EQ position round trip");
        check(parsed.moveNodeToParallelWith(ChainNodeType::Eq, ChainNodeType::Delay, true)
              && parsed.removeNode(ChainNodeType::Eq), "EQ split and remove");
    }
    ChainTopology migrated;
    check(ChainTopology::fromJsonVar(juce::JSON::parse(R"({"preSplit":["pog","whammy"]})"), migrated)
          && migrated.totalNodeCount() == 1 && migrated.contains(ChainNodeType::Pog), "FX migration");
    check(ChainTopology::fromJsonVar(juce::JSON::parse(R"({"preSplit":["pog","wah","whammy"]})"), migrated)
          && migrated.totalNodeCount() == 3, "custom pitch routing");
    check(ChainTopology::fromJsonVar(juce::JSON::parse(R"({"preSplit":["gate","transpose","pog"]})"), migrated)
          && migrated.totalNodeCount() == 2 && migrated.contains(ChainNodeType::Gate)
          && migrated.contains(ChainNodeType::Pog), "legacy capo removal");
    std::vector<AssignSlot> slots;
    AssignManager::assignSlotsFromJson(juce::JSON::parse(
        R"([{"source":"MIDI_CC","target":"TransposeSemitones"},{"target":"SoloBoostDb"},
            {"source":"MIDI_CC","target":"SoloBoostDb","midiCc":73}])"), slots);
    check(slots.size() == 1 && slots.front().target == RigParamId::SoloBoostDb
          && slots.front().midiCc == 73, "skip obsolete targets and rules without a source");

    SignalChainGraph graph;
    ChainTopology result = graph.getCurrentTopology();
    check(!graph.fetchForAudioThread(result), "unexpected initial publication");
    constexpr int count = 250000;
    std::atomic<bool> done { false };
    std::jthread producer([&]
    {
        auto t = ChainTopology::makeDefaultSeries();
        for (int i = 1; i <= count; ++i)
        {
            for (auto& stage : t.stages)
                stage.merge.levelTopDb = static_cast<float>(i);
            graph.publishTopology(t);
            if (i % 256 == 0)
                std::this_thread::yield();
        }
        done.store(true, std::memory_order_release);
    });
    int last = 0;
    for (;;)
    {
        const bool finished = done.load(std::memory_order_acquire);
        if (!graph.fetchForAudioThread(result))
        {
            if (finished) break;
            continue;
        }
        const int id = static_cast<int>(result.stages.front().merge.levelTopDb);
        check(id > last, "out-of-order snapshot");
        for (const auto& stage : result.stages)
            check(stage.merge.levelTopDb == static_cast<float>(id), "torn snapshot");
        last = id;
    }
    check(last == count, "dropped final update");
}

void testSpillover()
{
    using N=ChainNodeType;
    constexpr int sr=48000,n=128;
    RigState s;
    s.delayEnabled=true;
    s.delaySync=false;
    s.delayMode=0;
    s.delayTimeAMs=200;
    s.delayTimeBMs=200;
    s.delayMix=.45f;
    s.delayFeedback=.35f;
    s.delayMod=0;
    s.delayDucking=0;
    s.delayTrails=true;
    ChainTopology t;
    t.insertSeriesAt(N::Delay,0);
    auto bank=std::make_unique<AmbienceBank>();
    bank->prepare(sr,n);
    for (int i=-120;i<4;++i)
    {
        float l[n]{},r[n]{};
        if (i==0) l[0]=r[0]=.3f;
        bank->delay->processStereo(l,r,n,s);
    }
    bank->seal(s,t,0,{});
    s.delayTimeAMs=50;
    s.delayMix=0;
    Spillover player;
    player.prepare(sr,n);
    player.begin(bank.get(),75,false);
    check(!player.active,"CPU prevents spillover");
    player.begin(bank.get(),0,false);
    float early=0,peak=0;
    for (int i=0;i<120;++i)
    {
        float l[n]{},r[n]{};
        player.mix(l,r,n,0,false);
        for (float v:l)
        {
            check(std::isfinite(v),"tail finite");
            if (i<40) early+=std::abs(v);
            if (i>=65 && i<=80) peak=std::max(peak,std::abs(v));
        }
    }
    check(early<.0001f && peak>.0001f,"old delay persists at original tempo");
    for (int i=0;i<12;++i)
    {
        float l[n]{},r[n]{};
        player.mix(l,r,n,90,false);
    }
    check(!player.active && !bank->inTail,"CPU fade releases bank");
    AmbienceBank locked,off;
    locked.seal(s,t,1ull<<int(N::Delay),{});
    s.delayTrails=false;
    off.seal(s,t,0,{});
    check(!locked.cost && !off.cost,"locked and trails off excluded");

    auto next=std::make_unique<AmbienceBank>();
    next->prepare(sr,n);
    s.reverbEnabled=true;
    s.reverbTrails=true;
    s.reverbMix=.6f;
    s.reverbPreDelayMs=20;
    for (int i=-120;i<=0;++i)
    {
        float l[n]{},r[n]{};
        if (i==0) l[0]=r[0]=.5f;
        next->reverb->processStereo(l,r,n,s);
    }
    t.splitStageWithParallel(0,N::Reverb,true);
    next->seal(s,t,0,{});
    player.begin(bank.get(),0,false);
    player.begin(next.get(),0,false);
    check(!bank->inTail && next->inTail && next->cost==1,"rapid switch retains only newest tail");
    float energy=0;
    for (int i=0;i<180;++i)
    {
        float l[n]{},r[n]{};
        player.mix(l,r,n,0,false);
        for (float v:r) energy+=v*v;
    }
    check(std::isfinite(energy) && energy>1.e-9f,"parallel reverb tail audible");
    player.reset();
    t.insertSeriesAt(N::Eq,t.stageCount);
    AmbienceBank incompatible;
    incompatible.seal(s,t,0,{});
    check(!incompatible.cost,"terminal EQ prevents unfiltered spillover");
}

void testAutoSwell()
{
    for (int rate : {44100, 48000, 96000})
    {
        AutoSwell fx;
        fx.prepare(rate);
        auto run = [&](int n, float value, bool on = true)
        {
            float l[137], r[137], last = 0;
            while (n > 0)
            {
                const int size = std::min(n,137);
                std::fill_n(l,size,value);
                std::fill_n(r,size,-value*.5f);
                fx.process(l,r,size,on,100,50,60,50);
                for (int i=0;i<size;++i)
                    check(std::isfinite(l[i]) && r[i]==-.5f*l[i] && std::abs(l[i])<=std::abs(value),
                          "Auto Swell stereo link and headroom");
                last = l[size-1];
                n -= size;
            }
            return last;
        };
        check(run(rate/10,.0001f)==0,"Swell noise floor");
        check(std::abs(run(rate/20,.5f)-.25f)<.001f,"Swell attack duration");
        check(run(rate/10,.5f)==.5f,"Swell sustain");
        run(rate/100,0);
        check(run(1,.25f)==.25f,"Swell legato");
        run(rate/4,0);
        check(run(1,.5f)<.001f,"Swell new attack");
        check(run(rate/50,.5f,false)==.5f,"Swell bypass");
    }
    using N = ChainNodeType;
    ChainTopology graph;
    RigState state;
    AssignManager assigns;
    for(int i=0;i<2;++i)
    {
        auto id=graph.available(N::Swell);
        check(isExtra(id) && graph.insertSeriesAt(id,i),"Insert Auto Swell");
        graph.kinds[extraIndex(id)]=N::Swell;
        auto& slot=state.instances[extraIndex(id)];
        slot=std::make_shared<RigState>();
        slot->swellAttack=500.f+i;
        slot->instanceOn=i==0;
    }
    auto patch=PresetManager::captureFromState("Swell",state,assigns,{}, {}, {}, &graph);
    PresetData restored;
    check(PresetManager::fromJsonVar(juce::JSON::parse(juce::JSON::toString(PresetManager::toJsonVar(patch))),restored)
          && restored.chainTopology.kinds[1]==N::Swell,"Auto Swell preset");
    PresetManager::applyToState(restored,state,assigns);
    check(state.instances[0] && state.instances[1] && state.instances[0]->swellAttack==500.f
          && state.instances[1]->swellAttack==501.f && !state.instances[1]->instanceOn,"Auto Swell settings");
}

void transitions()
{
    {
        AssignManager mgr;
        RigState rig;
        MidiControllerManager router;
        for(int i=int(RigParamId::Hex1); i<int(RigParamId::Od2Gain); ++i)
        {
            auto id=RigParamId(i);
            check(AssignManager::paramFromKey(AssignManager::getParamKey(id))==id,"HEX target key");
            AssignManager::writeParamToState(id,.37f,rig);
            check(AssignManager::readParamFromState(id,rig)==.37f,"HEX target access");
        }
        AssignSlot a;
        a.source=AssignSourceType::ExpPedal;
        a.target=AssignManager::paramFromKey("R1_hexWidth");
        a.curve=AssignCurve::Exponential;
        a.minValue=.9f;
        a.maxValue=.1f;
        auto b=a;
        b.target=AssignManager::paramFromKey("R2_hexWidth");
        b.curve=AssignCurve::Logarithmic;
        mgr.addSlot(a);
        mgr.addSlot(b);
        mgr.evaluateExpPedalUi(.5f,rig);
        check(rig.hex.values[HexSettings::Width]>.5f && rig.hex2.values[HexSettings::Width]<.5f,"Inverse Assign curves");
        mgr.processMidiCcLockFree(11,127,1,true,rig);
        check(std::abs(rig.hex.values[HexSettings::Width]-.1f)<.0001f,"Assign endpoint");
        std::vector<AssignSlot> decoded;
        AssignManager::assignSlotsFromJson(AssignManager::assignSlotsToJson({a,b,AssignSlot{}}),decoded);
        check(decoded.size()==3 && decoded[0].curve==a.curve && decoded[1].curve==b.curve &&
              decoded[2].curve==AssignCurve::Linear,"Assign curve persistence and legacy default");
        {
            auto pedal = a;
            pedal.target = RigParamId::AmpBGain;
            auto cc = b;
            cc.target = RigParamId::Od1Ts8Drive;
            cc.source = AssignSourceType::MidiCc;
            cc.triggerMode = AssignTriggerMode::Continuous;
            cc.midiCc = 71;
            std::vector<AssignSlot> saved;
            AssignManager::assignSlotsFromJson(AssignManager::assignSlotsToJson({pedal,cc}),saved);
            AssignManager restored;
            for (const auto& rule : saved) restored.addSlot(rule);
            const auto ampA = rig.ampGain.load(), drive2 = rig.ts8Drive.load();
            restored.evaluateExpPedalUi(.5f,rig);
            restored.processMidiCcLockFree(71,127,1,false,rig);
            check(std::abs(rig.ampBGain-(.9f-.8f*AssignManager::shape(.5f,pedal.curve)))<.0001f
                  && std::abs(rig.od1Ts8Drive-.1f)<.0001f && rig.ampGain==ampA && rig.ts8Drive==drive2,
                  "Restored knob assignments keep inverted curves and independent slots");
        }
        mgr.beginLearn();
        router.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(1,32,1),rig,&mgr);
        check(mgr.learnedCc()==-2,"Ignore bank prefix");
        router.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(1,73,95),rig,&mgr);
        check(mgr.learnedCc()==73,"Learn CC in Assign");
        mgr.cancelLearn();
        b.source=AssignSourceType::MidiCc;
        b.triggerMode=AssignTriggerMode::Continuous;
        b.midiCc=73;
        mgr.loadPresetConfig({b},rig);
        auto legacy = AssignManager::assignSlotsToJson({b,b});
        legacy[0].getDynamicObject()->setProperty("source","CTRL_1");
        AssignManager::assignSlotsFromJson(legacy,decoded);
        check(decoded.size()==1 && decoded.front().source==b.source && decoded.front().target==b.target,
              "Retired source must not become a MIDI mapping");
        router.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(1,73,64),rig,&mgr);
        check(std::abs(rig.hex2.values[HexSettings::Width]-(.9f-.8f*AssignManager::shape(64.f/127,b.curve)))<.0001f,
              "Continuous MIDI CC curve");
    }
    testAutoSwell();
    {
        AmbientHold pad;
        constexpr int n=480;
        pad.prepare(48000,n);
        float di[n]{},l[n]{},r[n]{};
        auto run=[&](float x,float mute=1.f)
        {
            std::fill_n(l,n,x);
            std::fill_n(r,n,-x);
            pad.detect(di,n);
            pad.mix(l,r,n,mute,mute);
        };
        for (int i=0;i<65;++i) run(.25f);
        check(l[0]==.25f && r[0]==-.25f,"freeze bypass");
        pad.hold=true;
        for (int i=0;i<150;++i) run(.05f);
        check(std::abs(l[0]-.15f)<.0001f && std::abs(r[0]+.15f)<.0001f,"independent stereo freeze");
        run(0,0);
        check(l[0]==0 && r[0]==0,"tuner mutes held chord");
        pad.depthDb=12;
        std::fill_n(di,n,.2f);
        for (int i=0;i<10;++i) run(.05f);
        check(l[n-1]>.05f && l[n-1]<.09f,"duck pad without reducing dry guitar");
        std::fill_n(di,n,0.f);
        for (int i=0;i<120;++i) run(0);
        check(std::abs(l[0]-.1f)<.0001f,"duck release");
        for(int i=0;i<5;++i)
        {
            std::fill_n(l,n,.2f);
            std::fill_n(r,n,.2f);
            pad.detect(di,n,0);
            pad.mix(l,r,n,1,1);
        }
        check(l[n-1]==.2f && pad.wet(n-1)==0,"ambient macro preserves dry");
        pad.hold=false;
        for (int i=0;i<20;++i) run(0);
        check(l[0]==0 && r[0]==0,"freeze release");
    }
    testSpillover();
    {
        RigState live;
        live.ampGain=.1f;
        live.modRateHz=.5f;
        live.reverbEnabled=false;
        live.reverbMix=.7f;
        live.delayEnabled=true;
        live.delayMode=1;
        live.delayMix=.35f;
        live.codex.bloom=.2f;
        const auto source=SceneSnapshot::captureFromState(live,"A",SceneColor::Gold);
        auto target=source;
        target.ampGain=.9f;
        target.modRateHz=8.f;
        target.reverbEnabled=true;
        target.reverbMix=.6f;
        target.delayMode=2;
        target.codex.bloom=.8f;
        SceneMorph morph;
        morph.start(live,target,0,1000,false);
        morph.tick(live,500);
        check(std::abs(live.ampGain-.5f)<.0001f && std::abs(live.modRateHz-2.f)<.001f
              && live.reverbEnabled && live.reverbMix==.3f && live.delayMix==0
              && std::abs(live.codex.bloom-.5f)<.001f,"halfway curve, wet fade and logarithmic rate");
        morph.start(live,source,500,200,false);
        check(std::abs(live.ampGain-.5f)<.0001f,"no jump on reversal");
        morph.tick(live,600);
        check(std::abs(live.ampGain-.3f)<.0001f,"return from current sound");
        live.ampGain=.77f;
        morph.tick(live,710);
        check(!morph.active() && live.ampGain==.77f && !live.reverbEnabled,"manual takeover");
        morph.start(live,source,800,0,false);
        check(!morph.active() && live.ampGain==.1f,"instant legacy scene");
        target.ambientLevel=.2f;
        morph.start(live,target,900,0,true);
        check(!morph.tick(live,1000) && live.ampGain==.1f,"pedal waits");
        morph.tick(live,1010,1);
        check(live.ampGain==.9f && live.delayMode==2,"pedal toe");
        morph.tick(live,1020,.5f);
        check(std::abs(live.ambientLevel-.6f)<.0001f,"ambient expression midpoint");
        check(live.delayMode==2,"selector hysteresis");
        morph.tick(live,1030,0);
        check(live.ampGain==.1f && live.delayMode==1,"pedal heel");
        BlockLocks locks;
        PresetData patch;
        locks.toggle(ChainNodeType::AmpA,patch);
        morph.start(live,locks.resolveScene(target,live,patch.chainTopology),0,500,false);
        morph.tick(live,600);
        check(live.ampGain==.1f && live.modRateHz==8.f && !morph.active(),"morph keeps locked amp");
        live.sceneMorph={1200,350,true};
        live.ambientLevel=.4f;
        SceneSnapshot restored;
        check(SceneSnapshot::fromJsonVar(target.toJsonVar(),restored) && restored.ambientLevel==.2f,"ambient scene saved");
        AssignManager manager;
        const auto data=PresetManager::toJsonVar(PresetManager::captureFromState("Morph",live,manager,{},{}));
        PresetData read;
        check(PresetManager::fromJsonVar(data,read) && read.sceneMorph.forwardMs==1200
              && read.sceneMorph.returnMs==350 && read.sceneMorph.pedal,"morph patch settings");
        check(read.ambientLevel==.4f,"ambient patch saved");
        for (auto key:{"sceneForwardMs","sceneReturnMs","scenePedal","ambientLevel"})
            data.getDynamicObject()->removeProperty(key);
        check(PresetManager::fromJsonVar(data,read) && !read.sceneMorph.forwardMs
              && !read.sceneMorph.returnMs && !read.sceneMorph.pedal && read.ambientLevel==1.f,"old presets recall instantly");
        MidiControllerManager midi;
        {
            using Port=MidiPortProfile;
            MidiControllerManager router;
            auto& one=router.registerPort("usb1","Controller");
            auto& two=router.registerPort("usb2","Controller");
            const int cc=Port::key(Port::CC,1,80);
            check(one.set(0,{cc,MidiTarget::Scene1}) && two.set(0,{cc,MidiTarget::Scene2}),"Profiles independent");
            check(!one.set(1,{cc,MidiTarget::Scene4}),"Reject duplicate foot");
            const auto down=juce::MidiMessage::controllerEvent(1,80,127);
            router.processIncomingMidiMessage(down,live,nullptr,"usb1");
            check(router.consumePendingSceneRecall()==0,"First controller scene");
            router.processIncomingMidiMessage(down,live,nullptr,"usb2");
            check(router.consumePendingSceneRecall()==1,"Second controller same CC");
            one.learning=0;
            router.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(1,0,1),live,nullptr,"usb1");
            router.processIncomingMidiMessage(juce::MidiMessage::programChange(2,3),live,nullptr,"usb1");
            check(one.learning==Port::key(Port::PC,2,3) && router.consumePendingSceneRecall()==-1,"PC learn skips bank");
            check(one.set(1,{one.learning.load(),MidiTarget::Scene4}),"Bind program");
            one.learning=-1;
            router.processIncomingMidiMessage(juce::MidiMessage::programChange(2,3),live,nullptr,"usb1");
            check(router.consumePendingSceneRecall()==3,"Mapped program");
            one.set(6,{Port::key(Port::CC,1,11),MidiTarget::ExpPedal,0,20,100});
            router.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(1,11,60),live,nullptr,"usb1");
            check(live.expPedalValue==.5f,"Calibrated expression");
            one.labels[0]="Intro";
            Port restored("usb3","New");
            check(restored.import(juce::JSON::parse(juce::JSON::toString(one.encode())))
                  && restored.labels[0]=="Intro" && restored.get(6).low==20
                  && restored.get(1).target==MidiTarget::Scene4,"MIDI profile roundtrip");
            check(!restored.import(juce::var()) && restored.get(0).event==cc,"Invalid import keeps bindings");
            auto oldProfile = one.encode();
            oldProfile["controls"][0].getDynamicObject()->setProperty("target","Ctrl1");
            check(restored.import(oldProfile) && restored.get(0).event==0
                  && restored.get(1).target==MidiTarget::Scene4 && restored.get(6).low==20,
                  "Retired MIDI destination leaves scenes and expression intact");
        }
        check(midi.isGt100("BOSS GT-100") && midi.isGt100("2- GT 100 MIDI")
              && !midi.isGt100("GT-1000") && !midi.isGt100("ASIO4ALL v2"),"GT-100 driver matching");
        midi.setChannelFilter(2);
        {
            MidiControllerManager learn;
            learn.setChannelFilter(2);
            learn.setMapping(75, MidiTarget::DelayMix);
            const auto before = live.delayMix.load();
            check(learn.startKnobCapture() && !learn.startKnobCapture(), "one knob capture at a time");
            for (auto cc : {0,32})
                learn.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(2,cc,0),live,nullptr);
            learn.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(1,75,127),live,nullptr);
            check(learn.previewKnobCc()==-1, "ignore bank select and other channels");
            for (auto value : {0,127})
                learn.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(2,75,value),live,nullptr);
            check(learn.previewKnobCc()==75 && live.delayMix.load()==before, "silent CC preview");
            learn.cancelKnobCapture();
            check(learn.getCcForTarget(MidiTarget::DelayMix)==75, "cancel keeps mapping");
            learn.setMapping(75,MidiTarget::ReverbMix);
            learn.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(2,75,127),live,nullptr);
            check(live.reverbMix.load()==1.f && learn.getCcForTarget(MidiTarget::DelayMix)<0, "reassign continuous CC");
            learn.clearTargetMapping(MidiTarget::ReverbMix);
            check(learn.getCcForTarget(MidiTarget::ReverbMix)<0, "unlink knob");
            RigState swapped;
            swapped.od1Model = int(OdModel::Ts8);
            swapped.od2Model = int(OdModel::Bb);
            learn.setMapping(75, MidiTarget::BbGain);
            learn.setMapping(76, MidiTarget::Ts8Drive);
            learn.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(2,75,127),swapped,nullptr);
            learn.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(2,76,0),swapped,nullptr);
            check(swapped.od1Ts8Drive==1.f && swapped.od2BbGain==0.f, "MIDI gain follows swapped drive models");
        }
        midi.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(1,80,127),live,nullptr);
        check(midi.monitorCc.load()==((1<<16)|(80<<8)|127),"monitor before MIDI filter");
        midi.setPcScenes(true);
        midi.processIncomingMidiMessage(juce::MidiMessage::programChange(1,3),live,nullptr);
        check(midi.consumePendingSceneRecall()==-1 && midi.monitorPc.load()==65539,"filtered PC visible only");
        midi.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(2,0,4),live,nullptr);
        midi.processIncomingMidiMessage(juce::MidiMessage::programChange(2,10),live,nullptr);
        int bankIndex=-1,patchIndex=-1;
        check(midi.consumePendingSceneRecall()==2 && !midi.consumePendingBankAndPatch(bankIndex,patchIndex),"PC scene only");
        midi.setPcScenes(false);
        midi.processIncomingMidiMessage(juce::MidiMessage::programChange(2,10),live,nullptr);
        check(midi.consumePendingBankAndPatch(bankIndex,patchIndex) && bankIndex==-1 && patchIndex==10,"PC patch restored");
        midi.setChannelFilter(0);
        midi.setMapping(74,MidiTarget::SceneMorph);
        midi.setMapping(75,MidiTarget::Scene3);
        midi.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(1,75,127),live,nullptr);
        check(midi.consumePendingSceneRecall()==2 && midi.getCcForTarget(MidiTarget::SceneMorph)==74
              && midi.getCcForTarget(MidiTarget::WhammyTreadle)==11,"scene footswitch and expression mapping");
        morph.start(live,source,0,0,true);
        for (int value : {0,32,64,127,91,0})
        {
            midi.processIncomingMidiMessage(juce::MidiMessage::controllerEvent(1,74,value),live,nullptr);
            morph.tick(live,0,live.morphPedal.exchange(-1.f));
            check(std::abs(morph.progress()-value/127.f)<.0001f,"MIDI scene morph travel");
        }
    }
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        SignalChainGraph graph;
        ChainTransition fade;
        fade.prepare(rate);
        const auto first = graph.getCurrentTopology();
        const auto second = ChainTopology::makeDualAmpStereo();
        auto edited = first;
        edited.stages[0].merge.balance = 0.1f;
        graph.publishTopology(edited);
        fade.poll(graph);
        float l = 1, r = 1;
        check(!fade.apply(&l, &r, 1) && l == 1, "mix edit muted signal");

        const int length = juce::roundToInt(0.004 * rate);
        float previous = 1;
        int changes = 0;
        std::array<float, 127> left, right;
        for (int offset = 0; offset < 3 * length;)
        {
            graph.publishTopology(second);
            fade.poll(graph);
            const int n = fade.chunkSize(127);
            check(n > 0 && n <= 127, "bad chunk");
            left.fill(1);
            right.fill(-1);
            if (fade.apply(left.data(), right.data(), n))
            {
                check(offset + n == length && left[n - 1] == 0, "nonzero switch");
                ++changes;
            }
            for (int i = 0; i < n; ++i)
            {
                check(left[i] == -right[i] && std::abs(left[i] - previous) < 0.01f, "stereo discontinuity");
                previous = left[i];
            }
            offset += n;
        }
        check(changes == 1 && previous == 1, "fade did not recover");

        MergeGains gains;
        gains.prepare(rate);
        left.fill(1);
        right.fill(1);
        std::array<float, 127> silent {};
        gains.mix(left.data(), right.data(), silent.data(), silent.data(), 1, { 1, 1, 0, 0 });
        gains.mix(left.data(), right.data(), silent.data(), silent.data(), 127, { 0, 1, 1, 0 });
        check(left[0] > 0.99f && left[126] < left[0] && right[126] == 1, "gain ramp");
    }
}

// Drive the actual UI controls and compare the rendered samples to a
// repeatable reference. A visible dial with a disconnected DSP path must fail.
void codexControls()
{
    juce::ScopedJuceInitialiser_GUI gui;
    RigState tempo;
    BpmField bpm(tempo);
    bpm.setBounds(0, 0, 90, 24);
    bpm.onApply = [&tempo](float value) { tempo.bpm.store(value); };
    for (int value : { 40, 123, 240, 241, 39 })
    {
        const auto before = tempo.bpm.load();
        bpm.showEditor();
        auto* editor = bpm.getCurrentTextEditor();
        check(editor != nullptr, "BPM editor");
        editor->setText(juce::String(value), false);
        bpm.refresh();
        check(editor->getText() == juce::String(value), "pulse overwrote BPM");
        bpm.hideEditor(false);
        const int expected = value >= 40 && value <= 240 ? value : juce::roundToInt(before);
        check(tempo.bpm == expected && bpm.getText() == juce::String(expected) + " BPM", "BPM range");
    }
    bpm.showEditor();
    bpm.getCurrentTextEditor()->setText("110", false);
    bpm.hideEditor(true);
    check(tempo.bpm == 240 && bpm.getText() == "240 BPM", "BPM cancellation");
    juce::ScopedNoDenormals noDenormals;
    RigState s;
    loadCodexGlory(s, false);
    CodexPanel panel(s, false);
    panel.setBounds(0, 0, 856, 506);
    StereoReverb effect;
    auto render = [&]()
    {
        effect.prepare(48000, 128);
        std::vector<float> output(128 * 480);
        std::array<float, 128> right, detector;
        for (int i = 0; i < 480; ++i)
        {
            auto* left = output.data() + i * 128;
            detector.fill(i < 140 ? 0.18f : 0.0f);
            right.fill(0);
            if (i == 0 || i == 90) left[0] = right[0] = 0.25f;
            effect.processStereo(left, right.data(), 128, s, detector.data());
        }
        return output;
    };
    const auto reference = render();
    check(render() == reference, "Codex reference is not repeatable");
    int count = 0;
    for (auto* child : panel.getChildren())
    {
        auto* slider = dynamic_cast<juce::Slider*>(child);
        if (slider == nullptr) continue;
        check(panel.getLocalBounds().contains(slider->getBounds()), "off-screen dial");
        const auto saved = slider->getValue();
        slider->setValue(slider->getMinimum(), juce::sendNotificationSync);
        const auto variant = render();
        double difference = 0;
        for (size_t i = 0; i < variant.size(); ++i)
        {
            const float d = variant[i] - reference[i];
            difference += d * d;
        }
        std::cout << slider->getName() << " delta " << difference << std::endl;
        check(std::isfinite(difference) && difference > 1.0e-10, "unresponsive Codex dial");
        slider->setValue(saved, juce::sendNotificationSync);
        ++count;
    }
    check(count == 14, "missing Codex dial");
    s.reverbMix = 1;
    s.reverbTrails = false;
    s.reverbEnabled = false;
    const auto bypassed = render();
    check(bypassed[90 * 128] == 0.25f, "bypass lost dry signal");
}

void codex()
{
    juce::ScopedNoDenormals noDenormals;
    RigState s;
    loadCodexGlory(s, false);
    loadCodexGlory(s, true);
    s.codex2.width = 0.45f;
    s.codex2.fifth = 0.56f;
    s.reverb2Shimmer = 0.84f;
    s.reverb2Freeze = true;
    const auto snap = SceneSnapshot::captureFromState(s, "Codex", SceneColor::Gold);
    SceneSnapshot copy;
    check(SceneSnapshot::fromJsonVar(juce::JSON::parse(juce::JSON::toString(snap.toJsonVar())), copy), "scene read");
    RigState restored;
    SceneSnapshot::applyToStateGapless(copy, restored);
    check(restored.reverbPreDelayMs == 54.0f && restored.reverb2Mod == 0.42f && restored.reverb2Tone == 0.68f
          && restored.reverb2Ducking == 0.22f && restored.reverbDuckReleaseMs == 380.0f, "Codex scene controls");
    check(restored.reverb2Freeze && !restored.reverbFreeze, "Codex independent hold");
    check(restored.reverbMode == 7 && restored.reverb2Mode == 7 && restored.codex2.width == 0.45f
          && restored.codex2.fifth == 0.56f && restored.codex.bloom == 0.74f && restored.reverb2Shimmer == 0.84f,
          "Codex scene recall");
    AssignManager assigns;
    const auto patch = PresetManager::captureFromState("Codex", s, assigns, {}, {});
    PresetData roundtrip;
    check(PresetManager::fromJsonVar(juce::JSON::parse(juce::JSON::toString(PresetManager::toJsonVar(patch))), roundtrip),
          "Codex patch read");
    check(roundtrip.reverbMode == 7 && roundtrip.reverb2Mode == 7 && roundtrip.codex.lowCutHz == 168.0f
          && roundtrip.codex2.width == 0.45f && roundtrip.codex2.fifth == 0.56f, "Codex patch recall");

    CodexTank tank;
    tank.prepare(48000);
    tank.setTargets({}, 0.58f, 0.55f, false);
    double ll = 0, rr = 0, lr = 0, early = 0, late = 0, held = 0, end = 0;
    for (int i = 0; i < 48000 * 9; ++i)
    {
        float l = i == 0 ? 1.0f : 0.0f, r = l;
        tank.process(l, r, 0.4f, 0.35f, i >= 96000 && i < 240000 ? 1.0f : 0.0f);
        check(std::isfinite(l + r), "Codex unstable");
        ll += l*l; rr += r*r; lr += l*r;
        const double energy = l*l + r*r;
        if (i < 48000) early += energy;
        if (i >= 48000 && i < 96000) late += energy;
        if (i >= 192000 && i < 240000) held += energy;
        if (i >= 384000) end += energy;
    }
    std::cout << "Impulse L/R energy " << ll << " " << rr << " correlation " << lr / std::sqrt(ll * rr)
              << " decay " << early << " " << late << " freeze " << held << " release " << end << std::endl;
    check(early > 0.01 && late > 0.00001 && late < early && held > late * 0.03 && held < late * 2 && end < held * 0.1,
          "Codex sustain / freeze / decay");
    check(std::abs(lr) < 0.8 * std::sqrt(ll * rr), "Codex stereo collapse");
    tank.reset();
    tank.setTargets({ 1, 0, 480, 1, 1, 1 }, 1, 1, false);
    for (int i = 0; i < 96000; ++i)
    {
        float l = 0, r = 0;
        tank.process(l, r, 1, 1, 0);
        check(l == 0 && r == 0, "Codex stale samples after reset");
    }
}

// Render exactly the input length. Supply silence at the end for decay.
void renderCodex(const juce::File& source, const juce::File& destination)
{
    juce::ScopedNoDenormals noDenormals;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> input(wav.createReaderFor(source.createInputStream().release(), true));
    check(input && input->numChannels <= 2 && !destination.exists(), "expected a mono/stereo WAV and a new output file");
    std::unique_ptr<juce::OutputStream> stream = destination.createOutputStream();
    check(stream != nullptr, "output stream");
    auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions{}.withSampleRate(input->sampleRate)
                                     .withNumChannels(2).withBitsPerSample(24));
    check(writer != nullptr, "output WAV");
    RigState state;
    loadCodexGlory(state, false);
    StereoReverb effect;
    effect.prepare(input->sampleRate, 128);
    juce::AudioBuffer<float> block(2, 128);
    std::array<float, 128> envelope {};
    float peak = 0;
    for (juce::int64 pos = 0; pos < input->lengthInSamples; pos += 128)
    {
        const int n = static_cast<int>(std::min<juce::int64>(128, input->lengthInSamples - pos));
        check(input->read(&block, 0, n, pos, true, true), "WAV read");
        auto* l = block.getWritePointer(0);
        auto* r = block.getWritePointer(1);
        for (int i = 0; i < n; ++i) envelope[i] = std::max(std::abs(l[i]), std::abs(r[i]));
        effect.processStereo(l, r, n, state, envelope.data());
        check(sanitizeStereoBlock(l, r, n) == 0, "nonfinite render");
        peak = std::max(peak, block.getMagnitude(0, n));
        check(peak < 1.0f && writer->writeFromAudioSampleBuffer(block, 0, n), "clipping or write failure");
    }
    std::cout << "Codex render peak " << peak << std::endl;
}

// A floating-point amp/cab signal may exceed unity before master volume.
void supernovaTail()
{
    RigState state;
    state.reverbEnabled = true;
    state.reverbMode = static_cast<int>(ReverbMode::Supernova);
    state.reverbDecay = 0.55f;
    state.reverbMix = 0.30f;
    state.reverbShimmer = 0.25f;
    StereoReverb effect;
    constexpr int rate = 48000, block = 96;
    effect.prepare(rate, block);
    std::array<float, block> left {}, right {};
    double sum[3] {};
    for (int pos = 0; pos < rate * 3; pos += block)
    {
        for (int i = 0; i < block; ++i)
        {
            const double t = double(pos + i) / rate;
            const double phase = juce::MathConstants<double>::twoPi * t;
            left[i] = right[i] = t < 1.0 ? float(0.1 * std::exp(-3 * t)
                * (std::sin(110 * phase) + std::sin(164.81 * phase) + std::sin(277.18 * phase))) : 0.0f;
        }
        effect.processStereo(left.data(), right.data(), block, state);
        for (int i = 0; i < block; ++i)
            sum[pos / rate] += 0.5 * (left[i] * left[i] + right[i] * right[i]);
    }
    for (double energy : sum)
        std::cout << "Supernova RMS dBFS " << 10 * std::log10(energy / rate) << std::endl;
    check(sum[1] > 0.002 * sum[0] && sum[1] < 0.05 * sum[0], "Supernova tail balance");
    check(sum[2] > 0.02 * sum[1] && sum[2] < 0.5 * sum[1], "Supernova sustain");
}

void supernovaDryPath()
{
    RigState state;
    state.reverbEnabled = true;
    state.reverbMode = static_cast<int>(ReverbMode::Supernova);
    state.reverbDecay = state.reverbMod = state.reverbShimmer = 1.0f;
    state.reverbPreDelayMs = 100.0f;
    for (int block : { 64, 96, 128, 192 })
    {
        for (float mix : { 0.0f, 0.36f, 0.5f })
        {
            StereoReverb reverb;
            state.reverbMix = mix;
            reverb.prepare(48000, 4096);
            std::array<float, 192> l {}, r {};
            for (int i = 0; i < 4800; i += block)
                reverb.processStereo(l.data(), r.data(), block, state);
            l[0] = 1.5f;
            r[0] = -1.2f;
            reverb.processStereo(l.data(), r.data(), block, state);
            std::cout << "Supernova block " << block << " mix " << mix
                      << " dry peaks " << l[0] << " " << r[0] << std::endl;
            check(l[0] == 1.5f && r[0] == -1.2f, "Supernova clipped the amp before master gain");
        }
    }
}

double shimmerOnset(int capacity,int chunk,int preMs,bool second)
{
    RigState s;
    (second?s.reverb2Mode:s.reverbMode)=int(ReverbMode::Shimmer);
    (second?s.reverb2Enabled:s.reverbEnabled)=true;
    (second?s.reverb2Mix:s.reverbMix)=1;
    (second?s.reverb2PreDelayMs:s.reverbPreDelayMs)=float(preMs);
    (second?s.reverb2Mod:s.reverbMod)=0;
    (second?s.shimmer2:s.shimmer).regen=0;
    StereoReverb wet(second),reference(second);
    wet.prepare(48000,capacity);
    reference.prepare(48000,capacity);
    auto& level=second?s.reverb2Shimmer:s.reverbShimmer;
    double onset=-1,energy=0;
    std::array<float,4096> l{},r{},dryL{},dryR{};
    for(int pos=-12000;pos<16000;)
    {
        int n=std::min(chunk,16000-pos);
        for(int i=0;i<n;++i)
            l[i]=r[i]=dryL[i]=dryR[i]=pos+i<0 ? 0.f : .15f*std::sin(.028798f*(pos+i));
        level=0;
        reference.processStereo(dryL.data(),dryR.data(),n,s);
        level=1;
        wet.processStereo(l.data(),r.data(),n,s);
        for(int i=0;i<n;++i)
        {
            float diff=l[i]-dryL[i];
            if(pos+i>=0 && onset<0 && std::abs(diff)>.003f) onset=(pos+i)/48.;
            energy+=diff*diff;
        }
        pos+=n;
    }
    std::cout<<"Shimmer onset "<<capacity<<"/"<<chunk<<" pre "<<preMs<<" ms: "<<onset<<" ms, energy "<<energy<<std::endl;
    check(onset>0 && energy>1,"Shimmer present");
    return onset;
}

void shimmerVoices()
{
    // Short guitar-like excitation at the M-VAVE rate. Compare with the
    // unpitched space: harmonies must be absent on attack but survive note-off.
    for(bool secondSlot:{false,true})
    {
        RigState s;
        (secondSlot?s.reverb2Mode:s.reverbMode)=int(ReverbMode::Shimmer);
        (secondSlot?s.reverb2Enabled:s.reverbEnabled)=true;
        (secondSlot?s.reverb2PreDelayMs:s.reverbPreDelayMs)=0;
        (secondSlot?s.reverb2Mix:s.reverbMix)=.34f;
        auto& amount=secondSlot?s.reverb2Shimmer:s.reverbShimmer;
        StereoReverb wet(secondSlot),plain(secondSlot);
        wet.prepare(44100,4096);
        plain.prepare(44100,4096);
        double attack=0,tail=0,base=0,side=0;
        for(int pos=-16384;pos<66150;pos+=64)
        {
            float l[64],r[64],refL[64],refR[64];
            for(int i=0;i<64;++i)
            {
                const double t=(pos+i)/44100.;
                const auto phase=juce::MathConstants<double>::twoPi*t;
                l[i]=r[i]=refL[i]=refR[i]=t>=0 && t<.25
                    ? float(.12*std::exp(-12*t)*(std::sin(phase*110)+std::sin(phase*164.81)+std::sin(phase*277.18))) : 0.f;
            }
            amount=0;
            plain.processStereo(refL,refR,64,s);
            amount=1;
            wet.processStereo(l,r,64,s);
            for(int i=0;i<64;++i)
            {
                const double a=l[i]-refL[i],b=r[i]-refR[i];
                if(pos+i>=0 && pos+i<2205) attack+=a*a+b*b;
                if(pos+i>15435)
                {
                    tail+=a*a+b*b;
                    base+=refL[i]*refL[i]+refR[i]*refR[i];
                    side+=(a-b)*(a-b);
                }
            }
        }
        std::cout<<"Shimmer chord attack delta "<<attack<<" late pitch "<<tail<<" late base "<<base<<" stereo "<<side<<std::endl;
        check(attack<1.e-10 && tail>.001*base && base>0 && side>.01*tail,"Shimmer harmonies confined to stereo tail");
    }
    const double onset=shimmerOnset(4096,64,0,false);
    const double small=shimmerOnset(240,240,0,false);
    const double second=shimmerOnset(4096,1024,25,true);
    check(onset>50 && onset<170 && std::abs(onset-small)<1,"Shimmer follows late field independently of block capacity");
    check(std::abs(second-onset-25)<1,"Shimmer respects secondary pre-delay");
    RigState state;
    state.shimmer.set({ 12, 19, 0.32f, 0.65f, 0.75f });
    state.shimmer2.set({ -12, 7, 0.1f, 0.25f, 0.3f });
    SceneSnapshot scene;
    check(SceneSnapshot::fromJsonVar(SceneSnapshot::captureFromState(state, "Shimmer", SceneColor::Gold).toJsonVar(), scene),
          "Shimmer scene read");
    RigState restored;
    SceneSnapshot::applyToStateGapless(scene, restored);
    check(restored.shimmer.balance == 0.32f && restored.shimmer2.pitchA == -12
          && restored.shimmer2.pitchB == 7 && restored.shimmer.colour == 0.75f, "Shimmer scene recall");
    AssignManager assigns;
    const auto patch = PresetManager::captureFromState("Shimmer", state, assigns, {}, {});
    PresetData copy;
    check(PresetManager::fromJsonVar(PresetManager::toJsonVar(patch), copy)
          && copy.shimmer.regen == 0.65f && copy.shimmer2.colour == 0.3f, "Shimmer preset recall");

    state.reverbEnabled = true;
    state.reverbMode = static_cast<int>(ReverbMode::Shimmer);
    state.reverbMix = 1.0f;
    state.reverbShimmer = 1.0f;
    state.reverbMod = 0.0f;
    state.shimmer.regen = 0.0f;
    for (int voice = 0; voice < 2; ++voice)
    {
        state.shimmer.balance = float(voice);
        StereoReverb effect;
        effect.prepare(48000, 240);
        double real[2] {}, imag[2] {};
        for (int pos = 0; pos < 96000; pos += 240)
        {
            std::array<float, 240> left {}, right {};
            for (int i = 0; i < 240; ++i)
                left[i] = right[i] = 0.1f * std::sin(juce::MathConstants<double>::twoPi * 220 * (pos + i) / 48000);
            effect.processStereo(left.data(), right.data(), 240, state);
            if (pos < 48000) continue;
            for (int k = 0; k < 2; ++k)
            {
                const double hz = k == 0 ? 440.0 : 220.0 * std::exp2(19.0 / 12.0);
                for (int i = 0; i < 240; ++i)
                {
                    const double phase = juce::MathConstants<double>::twoPi * hz * (pos + i) / 48000;
                    real[k] += left[i] * std::cos(phase);
                    imag[k] += left[i] * std::sin(phase);
                }
            }
        }
        std::cout<<"Shimmer voice "<<voice<<" target "<<std::hypot(real[voice],imag[voice])<<" other "<<std::hypot(real[1-voice],imag[1-voice])<<std::endl;
        check(std::hypot(real[voice], imag[voice]) > 10 * std::hypot(real[1 - voice], imag[1 - voice]) + 1,
              "Shimmer voice isolation");
    }
}

void basicReverbResponses()
{
    RigState state;
    state.reverbEnabled = true;
    state.reverbMix = 1.0f;
    state.reverbPreDelayMs = 0.0f;
    state.reverbDecay = 0.55f;
    state.reverbShimmer = 0.4f;
    for (auto mode : { ReverbMode::TightRoom, ReverbMode::Plate, ReverbMode::Hall,
                       ReverbMode::Cloud, ReverbMode::Shimmer, ReverbMode::Spring })
    {
        StereoReverb effect;
        state.reverbMode = static_cast<int>(mode);
        effect.prepare(48000, 240);
        std::array<float, 240> left {}, right {};
        double early = 0, body = 0, tail = 0;
        double mid = 0, side = 0, onset = 0;
        for (int block = -30; block < 400; ++block)
        {
            left.fill(0);
            right.fill(0);
            if (block == 0) left[0] = right[0] = 0.5f;
            effect.processStereo(left.data(), right.data(), 240, state);
            auto& energy = block < 4 ? early : block < 100 ? body : tail;
            for (int i = 0; i < 240; ++i)
            {
                energy += left[i] * left[i] + right[i] * right[i];
                if (block >= 4 && block < 12)
                    onset += left[i] * left[i] + right[i] * right[i];
                if (block >= 100)
                {
                    mid += (left[i] + right[i]) * (left[i] + right[i]);
                    side += (left[i] - right[i]) * (left[i] - right[i]);
                }
            }
        }
        check(body > 0.001 && std::isfinite(tail), "missing reverb body");
        const double attackRatio = early / body;
        const double tailRatio = tail / body;
        switch (mode)
        {
            case ReverbMode::TightRoom:
                check(attackRatio > 0.8 && tailRatio < 0.001, "room reflections");
                break;
            case ReverbMode::Plate:
                check(attackRatio > 0.05 && tailRatio < 0.015, "plate attack");
                break;
            case ReverbMode::Hall:
                check(attackRatio > 0.04 && tailRatio > 0.015 && tailRatio < 0.08, "hall depth");
                break;
            case ReverbMode::Cloud:
                std::cout << "Cloud onset " << onset << " body " << body << " tail " << tail
                          << " side/mid " << side / mid << std::endl;
                check(attackRatio < 0.01 && onset > early && onset < body * 0.08, "cloud swell");
                check(tailRatio > 0.32 && tailRatio < 0.85, "cloud sustain");
                check(side > mid * 0.5 && side < mid * 2.5, "cloud stereo and mono balance");
                break;
            case ReverbMode::Shimmer:
                check(attackRatio < 0.01 && tailRatio > 0.05, "shimmer sustain");
                break;
            case ReverbMode::Spring:
                check(attackRatio > 0.1 && tailRatio < 0.01, "spring splash");
                break;
            default: break;
        }
    }
}

// Use the same excitation and alternate the order so both schedules run
// against the same CPU load. Timings are diagnostic, never pass/fail criteria.
void shimmerSchedule(bool benchmark)
{
    juce::ScopedNoDenormals noDenormals;
    for (int rate : {44100, 48000, 96000})
    for (int size : {64, 128, 256})
    {
        if (!benchmark && size != 128) continue;
        RigState s;
        s.sampleRate = rate;
        s.bufferSize = size;
        s.reverbEnabled = true;
        s.reverbMode = int(ReverbMode::Shimmer);
        s.reverbMix = s.reverbShimmer = 1.f;
        s.reverbMod = .47f;
        s.reverbDecay = .72f;
        s.shimmer.set({12, 19, .4f, .62f, .65f});
        StereoReverb oldFx, newFx;
        oldFx.prepare(rate, size, false);
        newFx.prepare(rate, size);
        const int count = rate * 3 / size;
        std::vector<double> before(count), after(count);
        double error = 0, energy = 0, peak = 0;
        int pos = 0;
        for (int b = -rate / (4*size); b < count; ++b)
        {
            if (!benchmark && b == count/5)
            {
                s.shimmer.balance = .75f;
                s.shimmer.colour = .3f;
                s.reverbMod = .2f;
                s.reverbShimmer = .8f;
            }
            if (!benchmark && b == count/3) s.shimmer.pitchB = 0;
            if (!benchmark && b == count/2) s.reverbShimmer = 0.f;
            if (!benchmark && b == 3*count/5)
            {
                s.shimmer.pitchA = s.shimmer.pitchB = -12;
                s.reverbShimmer = .9f;
            }
            std::array<float,256> l, r, a, d;
            const int n = benchmark ? size : 1 + (73*(b+count) % size);
            for (int i = 0; i < n; ++i, ++pos)
            {
                const double t = pos * juce::MathConstants<double>::twoPi / rate;
                l[i] = r[i] = a[i] = d[i] = (!benchmark && b > 3*count/4) ? 0.f
                    : float(.11*std::sin(110*t) + .04*std::sin(277.18*t) + .03*std::sin(659*t));
            }
            auto measure = [&](StereoReverb& fx, float* left, float* right)
            {
                const auto start = juce::Time::getHighResolutionTicks();
                fx.processStereo(left, right, n, s);
                return 1.e6 * juce::Time::highResolutionTicksToSeconds(juce::Time::getHighResolutionTicks()-start);
            };
            double ta, tb;
            if (b % 2) { ta = measure(oldFx, l.data(), r.data()); tb = measure(newFx, a.data(), d.data()); }
            else { tb = measure(newFx, a.data(), d.data()); ta = measure(oldFx, l.data(), r.data()); }
            if (b >= 0) { before[b] = ta; after[b] = tb; }
            for (int i = 0; i < n; ++i)
            {
                const double dl = l[i]-a[i], dr = r[i]-d[i];
                error += dl*dl + dr*dr;
                energy += l[i]*l[i] + r[i]*r[i];
                peak = std::max({peak, std::abs(dl), std::abs(dr)});
            }
        }
        std::cout << "Shimmer rate=" << rate << " buffer=" << size
                  << " relative=" << std::sqrt(error/energy) << " peak=" << peak;
        if (benchmark)
        {
            std::sort(before.begin(), before.end());
            std::sort(after.begin(), after.end());
            const auto mean = [count](const auto& x) { return std::accumulate(x.begin(),x.end(),0.)/count; };
            std::cout << " mean=" << mean(before) << "/" << mean(after)
                      << " p95=" << before[count*95/100] << "/" << after[count*95/100]
                      << " p99=" << before[count*99/100] << "/" << after[count*99/100];
        }
        std::cout << std::endl;
        check(energy > 0 && std::isfinite(energy) && error == 0,
              "Staged Shimmer differs from the original signal");
    }
}

void shimmerWake()
{
    juce::ScopedNoDenormals noDenormals;
    for (int rate : { 44100, 48000, 96000 })
    {
        RigState s;
        s.reverbEnabled = true;
        s.reverbMode = int(ReverbMode::Shimmer);
        s.reverbDecay = s.reverbPreDelayMs = s.reverbMod = 0;
        s.reverbMix = s.reverbShimmer = 1;
        s.shimmer.set({12, 12, 1.f, 0.f, 0.6f});
        StereoReverb fx, reference;
        fx.prepare(rate, 256);
        reference.prepare(rate, 256, false);
        std::array<float, 256> left {}, right {};
        double peakInPause = 0, peakDifference = 0;
        constexpr int sizes[] { 64, 127, 17, 256, 93 };
        int block = 0;
        for (int pass = 0; pass < 2; ++pass)
        {
            const double hz = 220.0 * std::exp2((pass == 0 ? 12.0 : 19.0) / 12.0);
            double real = 0, imag = 0;
            // A long silent interval separates identical input tones. Change
            // voice B while asleep, then measure its pitch after wake-up.
            if (pass == 1) s.shimmer.pitchB = 19;
            const int end = (pass == 0 ? 4 : 1) * rate;
            for (int pos = 0; pos < end;)
            {
                const int n = std::min(sizes[block++ % 5], end - pos);
                for (int i = 0; i < n; ++i)
                    left[i] = right[i] = pos + i < rate
                        ? float(0.12 * std::sin(juce::MathConstants<double>::twoPi * 220 * (pos + i) / rate)) : 0.f;
                auto oldL = left, oldR = right;
                reference.processStereo(oldL.data(), oldR.data(), n, s);
                fx.processStereo(left.data(), right.data(), n, s);
                for (int i = 0; i < n; ++i)
                {
                    check(std::isfinite(left[i] + right[i]), "Shimmer wake produced invalid sample");
                    peakDifference = std::max({peakDifference, double(std::abs(left[i]-oldL[i])),
                                               double(std::abs(right[i]-oldR[i]))});
                    if (pos + i >= rate / 2 && pos + i < rate)
                    {
                        const double phase = juce::MathConstants<double>::twoPi * hz * (pos + i) / rate;
                        real += left[i] * std::cos(phase);
                        imag += left[i] * std::sin(phase);
                    }
                    if (pos + i > rate * 7 / 2)
                        peakInPause = std::max(peakInPause, double(std::max(std::abs(left[i]), std::abs(right[i]))));
                }
                pos += n;
            }
            check(std::hypot(real, imag) / rate > .0001, "Shimmer pitch missing on either side of pause");
        }
        check(peakInPause < 1.e-6, "Shimmer left audible samples during silence");
        std::cout << "Shimmer wake " << rate << " Hz peak difference=" << peakDifference << std::endl;
        check(peakDifference < 1.e-6, "Shimmer wake differs from original");
    }
}

void shimmerExtremes()
{
    for (bool unison : {false, true})
    {
        RigState s;
        s.reverb2Enabled = true;
        s.reverb2Mode = int(ReverbMode::Shimmer);
        s.reverb2PreDelayMs = 0;
        s.reverb2Decay = s.reverb2Shimmer = s.reverb2Mix = s.reverb2Tone = 1.f;
        s.reverb2Mod = unison ? 0.f : 1.f;
        s.shimmer2.set({unison ? 0 : 12, unison ? 0 : 19, .5f, 1.f, 1.f});
        StereoReverb verb(true);
        verb.prepare(48000, 512);
        double start = 0, finish = 0, pitched = 0, quadrature = 0;
        float peak = 0;
        for (int pos = 0, block = 0; pos < 48000*9; ++block)
        {
            float l[512] {}, r[512] {};
            const int n = std::min(48000*9 - pos, block % 3 == 0 ? 512 : block % 3 == 1 ? 63 : 137);
            for (int i = 0; i < n && pos+i < 48000; ++i)
                l[i] = r[i] = .1f * std::sin(juce::MathConstants<double>::twoPi * 220 * (pos+i) / 48000);
            verb.processStereo(l, r, n, s);
            for (int i = 0; i < n; ++i)
            {
                const double energy = .5 * (l[i]*l[i] + r[i]*r[i]);
                peak = std::max({peak, std::abs(l[i]), std::abs(r[i])});
                if (pos+i >= 24000 && pos+i < 48000)
                {
                    const double phase = juce::MathConstants<double>::twoPi * 440 * (pos+i) / 48000;
                    pitched += l[i] * std::sin(phase);
                    quadrature += l[i] * std::cos(phase);
                }
                if (pos+i >= 48000 && pos+i < 96000) start += energy;
                if (pos+i >= 48000*8) finish += energy;
            }
            pos += n;
        }
        std::cout << "Shimmer unison=" << unison << " peak=" << peak << " final/initial=" << finish/start
                  << " octave=" << std::hypot(pitched, quadrature)/12000 << std::endl;
        check(unison || std::hypot(pitched, quadrature)/12000 > .01, "Max regen loses octave");
        check(peak < 1.5 && start > 0 && finish < start * .25, "Shimmer regeneration must decay");
    }
}

void reverbTailLevels()
{
    for (int mode = 0; mode < int(ReverbMode::Count); ++mode)
    {
        RigState s;
        s.reverbEnabled = true;
        s.reverbMode = mode;
        s.reverbDecay = .72f;
        s.reverbMix = 1.f;
        s.reverbShimmer = .65f;
        s.reverbMod = .58f;
        StereoReverb verb;
        verb.prepare(48000, 240);
        double power[4] {}, mono = 0;
        float peak = 0;
        for (int b = -40; b < 1000; ++b)
        {
            float l[240] {}, r[240] {};
            if (b >= 0 && b < 200)
                for (int i = 0; i < 240; ++i)
                {
                    const double t = (b*240 + i) / 48000.;
                    double x = 0;
                    for (double f : {110., 164.81, 220., 277.18, 329.63})
                        for (int h = 1; h <= 5; ++h)
                            x += .035 * std::sin(juce::MathConstants<double>::twoPi*f*h*t) / h;
                    l[i] = r[i] = float(x * std::min(1., 100.*(1.-t)));
                }
            verb.processStereo(l, r, 240, s);
            if (b < 0) continue;
            for (int i = 0; i < 240; ++i)
            {
                peak = std::max({peak, std::abs(l[i]), std::abs(r[i])});
                const double p = .5 * (l[i]*l[i] + r[i]*r[i]);
                power[b < 200 ? 0 : b < 300 ? 1 : b < 600 ? 2 : 3] += p;
                if (b >= 200 && b < 300) mono += .25 * (l[i]+r[i])*(l[i]+r[i]);
            }
        }
        std::cout << "Mode " << mode << " peak " << peak << " body " << 10*std::log10(power[0]/48000)
                  << " tail " << 10*std::log10(power[1]/24000) << " mono " << 10*std::log10(mono/24000)
                  << " late " << 10*std::log10(power[2]/72000) << " end " << 10*std::log10(power[3]/96000) << std::endl;
        check(std::isfinite(power[3]) && peak < 2.f, "Reverb tail headroom");
        if (mode==int(ReverbMode::Hex))
            check(power[1]/24000>.0025 && mono>.25*power[1] && power[3]<power[2],"HEX tail level and mono");
        if (mode == int(ReverbMode::Cloud) || mode == int(ReverbMode::Shimmer))
        {
            check(power[1]/24000 > .0025 && power[2]/72000 > .0005, "Ambient tail recessed");
            check(mono > .25 * power[1] && power[3] < power[2], "Ambient tail mono or decay");
        }
    }
}

double measureHex(HexSettings settings)
{
    HexTank tank;
    tank.prepare(48000);
    double energy=0;
    const auto start=juce::Time::getMillisecondCounterHiRes();
    for(int n=0;n<144000;)
    {
        const int count=std::min(144000-n,1+(n*37+17)%257);
        tank.setTargets(settings,1,.85f);
        for(int i=0;i<count;++i,++n)
        {
            float l=n%383==0 ? .6f : 0.f,r=l;
            tank.process(l,r,1,n>=48000 && n<96000 ? 1.f:0.f);
            check(std::abs(l)<=1.301f && std::abs(r)<=1.301f,"HEX stress peak");
            energy+=l*l+r*r;
        }
    }
    std::cout<<"HEX 3s / 48 kHz: "<<juce::Time::getMillisecondCounterHiRes()-start<<" ms, energy "<<energy<<std::endl;
    check(energy>0,"HEX stress silence");
    return energy;
}

// Null the independent contributions of both voices against their combined
// output. Measure only the decay after the excitation has completely stopped.
double hexVoiceResidual(float drive)
{
    using H=HexSettings;
    std::array<HexTank,4> tanks;
    for(int mask=0;mask<4;++mask)
    {
        H cfg;
        cfg.values={.93f,.98f,.90f,.16f,.77f,.82f,.85f,.16f,.46f,.73f,0,0,
            24.f/36,mask&1 ? .58f:0.f,.18f,.68f,.45f,31.f/36,mask&2 ? .38f:0.f,.82f,.61f,.38f,
            .54f,.18f,.28f,.43f,.52f,drive,.12f,.78f,.14f,0,.26f,.46f,.28f,.48f,.84f,.64f,.24f,.35f};
        tanks[mask].prepare(48000);
        tanks[mask].setTargets(cfg,.72f,.6f);
    }
    double residual=0,energy=0,voices=0;
    for(int n=0;n<144000;++n)
    {
        float x=0;
        if(n<48000)
            for(float f:{110.f,164.81f,220.f,277.18f,329.63f})
                x+=.055f*std::sin(6.2831853f*f*n/48000.f);
        float y[4][2]{};
        for(int j=0;j<4;++j)
        {
            y[j][0]=y[j][1]=x;
            tanks[j].process(y[j][0],y[j][1],.35f,0);
        }
        if(n<54000) continue;
        for(int ch=0;ch<2;++ch)
        {
            const double error=double(y[3][ch])-y[2][ch]-y[1][ch]+y[0][ch];
            const double pitched=y[3][ch]-y[0][ch];
            residual+=error*error;
            energy+=y[3][ch]*y[3][ch];
            voices+=pitched*pitched;
        }
    }
    const double db=10*std::log10((residual+1.e-20)/energy);
    std::cout<<"HEX drive "<<drive<<" voice residual "<<db<<" dB, tail "<<energy<<", voices "<<voices<<std::endl;
    check(energy>1 && voices>energy*.01,"HEX tail and voices present");
    return db;
}

void hexRegression()
{
    using H=HexSettings;
    const auto cleanResidual=hexVoiceResidual(0);
    const auto velvetResidual=hexVoiceResidual(.52f);
    check(velvetResidual<-39 && velvetResidual<cleanResidual+6,"HEX pitch intermodulation with Velvet");
    H stress;
    measureHex(stress);
    stress.values[H::LevelA]=stress.values[H::LevelB]=1;
    stress.values[H::RegenA]=stress.values[H::RegenB]=1;
    const auto reference=measureHex(stress);
    std::fill(stress.values.begin()+H::Drift,stress.values.begin()+H::Drive,1.f);
    const auto motionEnergy=measureHex(stress);
    check(std::abs(motionEnergy-reference)>1,"HEX motion audible");
    stress.values[H::Drive]=1;
    const auto driveEnergy=measureHex(stress);
    check(std::abs(driveEnergy-motionEnergy)>.01,"HEX drive audible");
    std::fill(stress.values.begin()+H::Grain,stress.values.begin()+H::Duck,1.f);
    check(std::abs(measureHex(stress)-driveEnergy)>.01,"HEX reverse grain audible");
    std::fill(stress.values.begin()+H::Duck,stress.values.end(),1.f);
    measureHex(stress);
    auto response=[](H cfg)
    {
        HexTank probe;
        probe.prepare(48000);
        cfg.values[H::Early]=0;
        cfg.values[H::Tail]=1;
        probe.setTargets(cfg,.3f,.82f);
        std::array<double,4> result{};
        for(int i=0;i<96000;++i)
        {
            float l=i<12000 ? .65f*std::sin(.041f*i) : 0.f,r=l;
            probe.process(l,r,0,0,i<12000 ? .3f : 0.f);
            if(i==11999) result[0]=probe.duckGain();
            if(i<12000) result[1]+=l*l+r*r;
            if(i>=48000) result[2]+=l*l+r*r;
        }
        result[3]=probe.duckGain();
        return result;
    };
    H dynamicSettings;
    const auto neutral=response(dynamicSettings);
    dynamicSettings.values[H::Duck]=1;
    const auto ducked=response(dynamicSettings);
    check(ducked[0]<.2 && ducked[3]>.95,"HEX duck and release");
    dynamicSettings=H{};
    dynamicSettings.values[H::Swell]=1;
    check(response(dynamicSettings)[1]<.2*neutral[1],"HEX swell softens attack");
    dynamicSettings=H{};
    dynamicSettings.values[H::Compression]=1;
    check(response(dynamicSettings)[1]<neutral[1],"HEX linked compression");
    dynamicSettings=H{};
    dynamicSettings.values[H::Sustain]=1;
    check(response(dynamicSettings)[2]>2*neutral[2],"HEX sustain extends tail");
    for (int semitones : {-12,0,7,12,19,24})
    {
        HexPitch voice;
        voice.prepare(48000);
        voice.tune((semitones+12)/36.f,.8f);
        int crossings=0;
        float prev=0;
        for(int i=0;i<60000;++i)
        {
            float y=voice.process(.15f*std::sin(6.2831853f*400*i/48000.f),0);
            if(i>=12000 && y>0 && prev<=0) ++crossings;
            prev=y;
        }
        check(std::abs(crossings-400*std::exp2(semitones/12.f))<4,"HEX pitch frequency");
    }
    RigState s;
    s.reverbMode=int(ReverbMode::Hex);
    s.hex.values[H::Size]=.22f;
    s.hex.values[H::LowCut]=.4f;
    s.hex.values[H::HighCut]=.6f;
    s.hex.values[H::LevelB]=.41f;
    s.hex.values[H::Orbit]=.8f;
    s.hex.values[H::Grain]=.72f;
    s.hex.values[H::Reverse]=.64f;
    s.hex.values[H::Duck]=.4f;
    s.hex.values[H::Sustain]=.7f;
    auto fav=blockSettings::capture(s,ChainNodeType::Reverb);
    check(blockSettings::apply(s,ChainNodeType::Reverb2,fav)
          && s.reverb2Mode==int(ReverbMode::Hex) && s.hex2.values[H::Size]==.22f,"HEX favorite cross slot");
    s.hex2.values[H::Size]=.89f;
    check(s.hex2.values[H::HighCut]==.6f,"HEX favorite filters");
    check(s.hex2.values[H::LevelB]==.41f,"HEX voice copy");
    check(s.hex2.values[H::Orbit]==.8f,"HEX motion copy");
    check(s.hex2.values[H::Grain]==.72f && s.hex2.values[H::Reverse]==.64f,"HEX texture copy");
    check(s.hex2.values[H::Duck]==.4f && s.hex2.values[H::Sustain]==.7f,"HEX dynamics copy");
    for(size_t i=H::Duck;i<H::Count;++i)
        fav.getDynamicObject()->removeProperty(H::keys[i]);
    RigState v5;
    check(blockSettings::apply(v5,ChainNodeType::Reverb,fav) && v5.hex.values[H::Grain]==.72f
          && v5.hex.values[H::Duck]==0 && v5.hex.values[H::Sustain]==0,"HEX v5 favorite");
    for(size_t i=H::Drive;i<H::Count;++i)
        fav.getDynamicObject()->removeProperty(H::keys[i]);
    RigState v4;
    check(blockSettings::apply(v4,ChainNodeType::Reverb,fav) && v4.hex.values[H::Orbit]==.8f
          && v4.hex.values[H::Grain]==0 && v4.hex.values[H::Drive]==0,"HEX v4 favorite");
    for(size_t i=H::Drift;i<H::Count;++i)
        fav.getDynamicObject()->removeProperty(H::keys[i]);
    RigState v3;
    check(blockSettings::apply(v3,ChainNodeType::Reverb,fav) && v3.hex.values[H::Orbit]==0
          && v3.hex.values[H::LevelB]==.41f,"HEX v3 favorite");
    for(size_t i=H::PitchA;i<H::Count;++i)
        fav.getDynamicObject()->removeProperty(H::keys[i]);
    fav.getDynamicObject()->removeProperty("hexLowCut");
    fav.getDynamicObject()->removeProperty("hexHighCut");
    RigState old;
    check(blockSettings::apply(old,ChainNodeType::Reverb,fav) && old.hex.values[H::HighCut]==0,"HEX v1 favorite");
    SceneSnapshot sc;
    auto data=SceneSnapshot::captureFromState(s,"HEX",SceneColor::Gold).toJsonVar();
    check(SceneSnapshot::fromJsonVar(data,sc) && sc.hex.values[H::Size]==.22f
          && sc.hex2.values[H::Size]==.89f,"HEX scene");
    AssignManager mgr;
    PresetData preset;
    auto json=PresetManager::toJsonVar(PresetManager::captureFromState("Space",s,mgr,{},{}));
    check(PresetManager::fromJsonVar(juce::JSON::parse(juce::JSON::toString(json)),preset)
          && preset.hex2.values[H::Size]==.89f && preset.reverbMode==int(ReverbMode::Hex),"HEX preset");
    data.getDynamicObject()->removeProperty("hex");
    check(sc.hex.values[H::LowCut]==.4f && preset.hex2.values[H::HighCut]==.6f,"HEX filter persistence");
    check(sc.hex.values[H::LevelB]==.41f && preset.hex2.values[H::LevelB]==.41f,"HEX pitch persistence");
    auto legacy=sc.hex.encode();
    check(sc.hex.values[H::Duck]==.4f && preset.hex2.values[H::Sustain]==.7f,"HEX dynamics persistence");
    legacy.getDynamicObject()->setProperty("version",5);
    check(H::decode(legacy).values==v5.hex.read().values,"HEX v5 dynamics neutral");
    check(sc.hex.values[H::Grain]==.72f && preset.hex2.values[H::Reverse]==.64f,"HEX texture persistence");
    legacy.getDynamicObject()->setProperty("version",4);
    check(H::decode(legacy).values==v4.hex.read().values,"HEX v4 texture neutral");
    check(sc.hex.values[H::Orbit]==.8f && preset.hex2.values[H::Orbit]==.8f,"HEX motion persistence");
    legacy.getDynamicObject()->setProperty("version",3);
    check(H::decode(legacy).values[H::Orbit]==0,"HEX v3 motion neutral");
    legacy.getDynamicObject()->setProperty("version",2);
    check(H::decode(legacy).values[H::LevelB]==0 && old.hex.values[H::LevelB]==0,"legacy HEX voices silent");
    check(SceneSnapshot::fromJsonVar(data,sc) && sc.hex.values==H{}.values,"HEX legacy defaults");
    HexTank tank;
    tank.prepare(48000);
    auto band=[&](float frequency,float hp,float lp)
    {
        tank.reset();
        H settings;
        settings.values[H::LowCut]=hp;
        settings.values[H::HighCut]=lp;
        settings.values[H::Tail]=0;
        tank.setTargets(settings,.5f,.5f,2);
        double energy=0;
        for(int i=0;i<12000;++i)
        {
            float l=.1f*std::sin(6.2831853f*frequency*i/48000.f),r=l;
            tank.process(l,r,0,0);
            if(i>4800) { check(l==r,"HEX wet mono"); energy+=l*l; }
        }
        return energy;
    };
    check(band(140,1,0)<.1*band(140,0,0) && band(9000,0,1)<.1*band(9000,0,0),"HEX low/high cut");
    s.reverbEnabled=true;
    s.reverbMix=0;
    s.hex.values[H::Tail]=0;
    StereoReverb audition;
    audition.prepare(48000,128);
    for(int block=0;block<180;++block)
    {
        s.hex.listen->store(block>=40 && block<120 ? 1 : 0);
        float l[128],r[128];
        std::fill_n(l,128,.1f); std::fill_n(r,128,-.1f);
        audition.processStereo(l,r,128,s);
        if(block==110) check(std::abs(l[127])<1.e-5f,"HEX solo excludes dry and early");
        if(block==179) check(l[127]==.1f && r[127]==-.1f,"HEX solo release restores dry");
    }
    for(int test=0;test<4;++test)
    {
        tank.reset();
        H settings;
        if(test==0) settings.values[H::Tail]=0;
        if(test==1) settings.values[H::Early]=0;
        if(test==2) settings.values.fill(1);
        if(test==3) settings.values[H::Width]=0;
        tank.setTargets(settings,1,1);
        double early=0,late=0,side=0;
        for(int i=0;i<96000;++i)
        {
            float l=i==0 ? 1.f : 0.f,r=l;
            tank.process(l,r,1.f,test==2 && i>24000 ? 1.f : 0.f);
            (i<1800 ? early:late)+=l*l+r*r;
            side+=(l-r)*(l-r);
        }
        std::cout<<"HEX "<<test<<" early "<<early<<" late "<<late<<" side "<<side<<std::endl;
        check(early+late>0 && early+late<100,"HEX bounded response");
        if(test==0) check(early>.1 && late==0,"HEX isolated early reflections");
        if(test==1) check(early==0 && late>.01 && side>.001,"HEX isolated stereo tail");
        if(test==3) check(side==0,"HEX mono");
    }
}

// Offline DSP path, without a driver, GUI, disk access or model loading in
// the timed interval. Keep host buffer sizes independent of the pitch hop.
void benchmarkShimmerChain(const juce::File& model, int rate)
{
    juce::ScopedNoDenormals noDenormals;
    check(model.existsAsFile(), "Provide a mono 48 kHz NAM file");
    check(rate == 44100 || rate == 48000 || rate == 96000, "Use 44100, 48000 or 96000 Hz");
    for (int n : {64, 128, 256})
    {
        RigState state;
        state.sampleRate = rate;
        state.bufferSize = n;
        state.gateEnabled = state.bbEnabled = state.ampEnabled = true;
        state.ampMode = int(AmpMode::NAM);
        state.namReference = true;
        state.namNormalize = false;
        state.modEnabled = state.delayEnabled = state.reverbEnabled = true;
        state.modMode = int(ModMode::StereoChorus);
        state.delayMode = int(DelayMode::DualStereo);
        state.reverbMode = int(ReverbMode::Shimmer);
        state.reverbShimmer = 0.65f;
        state.reverbMix = 0.45f;
        state.reverbDecay = 0.72f;
        InputSection input;
        DriveSection drive;
        AmpSection amp;
        CabSection cab;
        StereoModulation chorus;
        StereoDelay delay;
        StereoReverb reverb;
        GlobalOutputEq eq;
        BrickwallSafetyLimiter limiter;
        input.prepare(rate, n);
        drive.prepare(rate, n);
        amp.prepare(rate, n);
        cab.prepare(rate, n);
        chorus.prepare(rate, n);
        delay.prepare(rate, n);
        reverb.prepare(rate, n);
        eq.prepare(rate, n);
        limiter.prepare(rate);
        amp.loadNamFileAsync(model);
        for (int i = 0; i < 5000 && amp.getNamStatusText().startsWith("Loading:"); ++i)
            juce::Thread::sleep(2);
        if (amp.getNamStatusText().startsWith("NAM Error:"))
            throw std::runtime_error(amp.getNamStatusText().toStdString());

        const int blocks = rate * 6 / n;
        std::array<float, 256> l {}, r {}, sidechain {};
        std::vector<double> total(blocks), pitch(blocks), nam(blocks);
        double energy = 0;
        const auto us = [](juce::int64 ticks) { return 1.0e6 * juce::Time::highResolutionTicksToSeconds(ticks); };
        const int warmup = ((rate + 255) / 256) * 256; // Same input history for all buffer sizes.
        for (int b = -(warmup / n); b < blocks; ++b)
        {
            for (int i = 0; i < n; ++i)
            {
                const double t = (b * n + i) * juce::MathConstants<double>::twoPi / rate;
                l[i] = float(0.08 * std::sin(82.41*t) + 0.04 * std::sin(196*t) + 0.02 * std::sin(659*t));
            }
            const auto start = juce::Time::getHighResolutionTicks();
            input.processInputConditioning(l.data(), n, state, nullptr, sidechain.data());
            input.processNoiseGate(l.data(), sidechain.data(), n, state);
            drive.processSingleBb(l.data(), n, state);
            const auto ampStart = juce::Time::getHighResolutionTicks();
            amp.process(l.data(), n, state);
            const auto ampEnd = juce::Time::getHighResolutionTicks();
            cab.beginBlock();
            if (amp.isFullRigActive()) cab.skipSlot(false);
            else cab.processSlot(false, l.data(), n, state);
            std::copy_n(l.data(), n, r.data());
            chorus.processStereo(l.data(), r.data(), n, state);
            delay.processStereo(l.data(), r.data(), n, state, sidechain.data());
            const auto reverbStart = juce::Time::getHighResolutionTicks();
            reverb.processStereo(l.data(), r.data(), n, state, sidechain.data());
            const auto reverbEnd = juce::Time::getHighResolutionTicks();
            eq.processStereo(l.data(), r.data(), n, state);
            limiter.processStereo(l.data(), r.data(), n);
            const auto end = juce::Time::getHighResolutionTicks();
            if (b < 0) continue;
            check(amp.isNamCurrentlyActive() && reverb.isShimmerCurrentlyActive()
                  && state.namRateMismatch.load() == (rate != 48000),
                  "Benchmark requires an active 48 kHz NAM and Shimmer");
            total[b] = us(end - start);
            nam[b] = us(ampEnd - ampStart);
            pitch[b] = us(reverbEnd - reverbStart);
            for (int i = 0; i < n; ++i) energy += l[i]*l[i] + r[i]*r[i];
        }
        check(std::isfinite(energy) && energy > 0, "Invalid chain signal");
        std::cout << "Model=" << model.getFileName() << " fullRig=" << amp.isFullRigActive()
                  << " host_hz=" << rate << " resampled=" << state.namRateMismatch.load()
                  << " buffer=" << n << " deadline_us=" << 1.e6 * n / rate
                  << " rms=" << std::sqrt(energy / (2 * n * blocks)) << std::endl;
        const auto report = [blocks](const char* label, std::vector<double>& times)
        {
            std::sort(times.begin(), times.end());
            std::cout << label << " mean_us=" << std::accumulate(times.begin(), times.end(), 0.0) / blocks
                      << " median_us=" << times[blocks / 2] << " p95_us=" << times[blocks * 95 / 100]
                      << " p99_us=" << times[blocks * 99 / 100] << " max_us=" << times.back() << std::endl;
        };
        report("NAM", nam);
        report("Shimmer", pitch);
        report("Chain", total);
    }
}

// Manual comparison on a single machine. Wall-clock timings are not CI gates.
void benchmarkReverbs()
{
    juce::ScopedNoDenormals noDenormals;
    constexpr int n = 128, blocks = 1500;
    std::array<float, n> input {};
    for (int i = 0; i < n; ++i)
        input[i] = 0.08f * std::sin(0.049087385f * i) + 0.03f * std::sin(0.147262156f * i);

    for (int mode = 0; mode <= lastReverbMode; ++mode)
    {
        RigState state;
        state.reverbEnabled = true;
        state.reverbMode = mode;
        state.reverbDecay = 0.72f;
        state.reverbMix = 0.65f;
        state.reverbShimmer = 0.65f;
        state.reverbMod = 0.58f;
        StereoReverb fx;
        fx.prepare(48000, n);
        double energy = 0;
        std::uint64_t fingerprint = 14695981039346656037ULL;
        std::array<double, blocks> times {};
        for (int b = -200; b < blocks; ++b)
        {
            auto left = input, right = input;
            const auto start = juce::Time::getHighResolutionTicks();
            fx.processStereo(left.data(), right.data(), n, state);
            const auto end = juce::Time::getHighResolutionTicks();
            if (b < 0) continue;
            times[size_t(b)] = 1.e6 * juce::Time::highResolutionTicksToSeconds(end - start);
            // Compare every byte of both channels outside the timed interval.
            for (const auto* channel : { left.data(), right.data() })
            {
                const auto* bytes = reinterpret_cast<const unsigned char*>(channel);
                for (size_t i = 0; i < n * sizeof(float); ++i)
                    fingerprint = (fingerprint ^ bytes[i]) * 1099511628211ULL;
            }
            for (int i = 0; i < n; ++i)
                energy += left[i] * left[i] + right[i] * right[i];
        }
        std::array<double, 101> resets {};
        for (auto& time : resets)
        {
            const auto start = juce::Time::getHighResolutionTicks();
            fx.reset();
            const auto end = juce::Time::getHighResolutionTicks();
            time = 1.e6 * juce::Time::highResolutionTicksToSeconds(end - start);
            auto left = input, right = input;
            fx.processStereo(left.data(), right.data(), n, state);
        }
        std::sort(times.begin(), times.end());
        std::sort(resets.begin(), resets.end());
        check(std::isfinite(energy) && energy > 0, "Reverb benchmark signal");
        std::cout << getReverbModeName(mode) << " median_us=" << times[blocks / 2]
                  << " p95_us=" << times[blocks * 95 / 100] << " reset_us=" << resets[resets.size() / 2]
                  << " energy=" << juce::String(energy, 9)
                  << " hash=" << std::hex << fingerprint << std::dec << std::endl;
    }
}

template<size_t N>
void checkReverbMatrix()
{
    // Each column must retain the sign and gain of the original Walsh matrix.
    const float gain = N == 8 ? 0.353553391f : 0.25f;
    for (size_t column = 0; column < N; ++column)
    {
        std::array<float, N> v {};
        v[column] = 1.0f;
        reverbMix::hadamard(v);
        for (size_t row = 0; row < N; ++row)
        {
            float expected = gain;
            for (auto bits = column & row; bits != 0; bits &= bits - 1)
                expected = -expected;
            check(v[row] == expected, "Reverb matrix polarity or normalization");
        }
    }
}

void reverbResetAfterSwitch()
{
    juce::ScopedNoDenormals noDenormals;
    RigState state;
    state.reverbEnabled = true;
    state.reverbMix = 1.0f;
    state.reverbShimmer = 0.85f;
    state.reverbDecay = 0.9f;
    StereoReverb fx;
    std::array<float, 127> left {}, right {};
    for (int rate : { 44100, 48000, 96000 })
    {
        fx.prepare(rate, int(left.size()));
        const auto pass = [&](bool excite)
        {
            for (int mode = 0; mode <= lastReverbMode; ++mode)
            {
                state.reverbMode = mode;
                for (int pos = 0; pos < rate / 3; pos += int(left.size()))
                {
                    left.fill(0);
                    right.fill(0);
                    if (excite && pos % (127 * 13) == 0)
                    {
                        left[0] = 0.3f;
                        right[0] = -0.15f;
                    }
                    fx.processStereo(left.data(), right.data(), int(left.size()), state);
                    if (!excite)
                        for (size_t i = 0; i < left.size(); ++i)
                            check(left[i] == 0 && right[i] == 0, "stale reverb tail after switching and clearing");
                }
            }
        };
        pass(true);
        fx.reset();
        pass(false);
    }
}

void reverb()
{
    checkReverbMatrix<8>();
    checkReverbMatrix<16>();
    reverbResetAfterSwitch();
    hexRegression();
    reverbTailLevels();
    shimmerVoices();
    shimmerSchedule(false);
    shimmerWake();
    shimmerExtremes();
    basicReverbResponses();
    supernovaDryPath();
    supernovaTail();
    juce::ScopedNoDenormals noDenormals;
    RigState state;
    state.reverbEnabled = true;
    state.reverb2Enabled = true;
    StereoReverb main, secondary(true);
    std::array<float, 512> left {}, right {};
    constexpr int modes = static_cast<int>(ReverbMode::Count);
    for (int rate : { 44100, 48000, 96000 })
    {
        main.prepare(rate, 512);
        secondary.prepare(rate, 512);
        for (int mode = 0; mode < modes; ++mode)
        {
            state.reverbMode = mode;
            state.reverb2Mode = (mode + 1) % modes;
            float peak = 0;
            for (int pos = 0; pos < rate * 3;)
            {
                const int n = std::min(rate * 3 - pos, pos < rate ? 64 : (pos < rate * 2 ? 127 : 512));
                state.reverbFreeze = pos >= rate && pos < rate * 2;
                for (int i = 0; i < n; ++i)
                {
                    const float sample = pos + i < rate ? 0.15f * std::sin(1382.3f * (pos + i) / rate) : 0;
                    left[i] = right[i] = sample;
                }
                main.processStereo(left.data(), right.data(), n, state);
                check(sanitizeStereoBlock(left.data(), right.data(), n) == 0, "nonfinite reverb");
                secondary.processStereo(left.data(), right.data(), n, state);
                check(sanitizeStereoBlock(left.data(), right.data(), n) == 0, "nonfinite secondary reverb");
                for (int i = 0; i < n; ++i)
                    peak = std::max(peak, std::max(std::abs(left[i]), std::abs(right[i])));
                pos += n;
            }
            check(peak > 0.0001f && peak < 8.0f, "silent or runaway signal");
        }
    }
}

void delayTiming()
{
    RigState state;
    state.delayEnabled = true;
    state.delayMix = 1.0f;
    state.delayMod = 0.0f;
    state.delaySpread = 1.0f;
    state.delayFeedback = 0.0f;
    state.delayTimeAMs = 91;
    state.delayTimeBMs = 137;
    state.delaySubdiv = int(DelaySubdivision::Eighth);
    state.delaySubdivB = int(DelaySubdivision::Quarter);
    state.delay2Sync = true;
    state.delay2TimeBMs = 731;
    state.modSync = true;
    state.modSubdiv = int(ModSubdivision::Sixteenth);
    state.mod2RateHz = 2.75f;
    state.mod2Mode = int(ModMode::MicroPitch);
    AssignManager assigns;
    const auto patch = PresetManager::captureFromState("Tempo", state, assigns, {}, {});
    PresetData decoded;
    auto json = PresetManager::toJsonVar(patch);
    check(PresetManager::fromJsonVar(json, decoded) && !decoded.delaySync && decoded.delay2Sync
          && decoded.delayTimeBMs == 137 && decoded.delay2TimeBMs == 731, "delay preset recall");
    json.getDynamicObject()->removeProperty("delaySync");
    json.getDynamicObject()->removeProperty("delay2Sync");
    json.getDynamicObject()->setProperty("delay2Subdiv", 0);
    check(PresetManager::fromJsonVar(json, decoded) && decoded.delaySync && !decoded.delay2Sync,
          "legacy rhythm and free times");
    SceneSnapshot scene;
    check(SceneSnapshot::fromJsonVar(SceneSnapshot::captureFromState(state, "Tempo", SceneColor::Gold).toJsonVar(), scene),
          "delay scene read");
    RigState recalled;
    SceneSnapshot::applyToStateGapless(scene, recalled);
    check(recalled.modSync && !recalled.mod2Sync && recalled.mod2RateHz == 2.75f
          && recalled.mod2Mode == int(ModMode::MicroPitch)
          && recalled.modSubdiv == int(ModSubdivision::Sixteenth), "independent modulation timing");
    check(!recalled.delaySync && recalled.delay2Sync && recalled.delayTimeAMs == 91
          && recalled.delayTimeBMs == 137 && recalled.delay2TimeBMs == 731, "independent delay timing");
    for (auto mode : { DelayMode::DualStereo, DelayMode::Digital, DelayMode::PingPong })
    for (bool sync : { false, true })
    for (int bpm : { 120, 150 })
    {
        state.delayMode = int(mode);
        state.delaySync = sync;
        state.bpm = float(bpm);
        StereoDelay effect;
        effect.prepare(48000, 96);
        int firstL = -1, firstR = -1;
        for (int pos = -4800; pos < 26000; pos += 96)
        {
            std::array<float, 96> l {}, r {};
            if (pos == 0) l[0] = r[0] = 0.25f;
            effect.processStereo(l.data(), r.data(), 96, state);
            for (int i = 0; i < 96; ++i)
            {
                if (firstL < 0 && std::abs(l[i]) > 0.0001f) firstL = pos + i;
                if (firstR < 0 && std::abs(r[i]) > 0.0001f) firstR = pos + i;
            }
        }
        const int expectedA = sync ? 48000 * 30 / bpm : 48 * 91;
        const int expectedB = sync ? 48000 * 60 / bpm : 48 * 137;
        check(std::abs(firstL - expectedA) <= 2, "delay A time");
        if (mode != DelayMode::PingPong)
            check(std::abs(firstR - (mode == DelayMode::DualStereo ? expectedB : expectedA)) <= 2, "delay B time");
    }
}

// Exercise the actual stereo paths. Only synced models should respond to a BPM change.
template<class Effect>
void verifyBpmResponse(int models)
{
    for (bool second : { false, true })
    for (int mode = 0; mode < models; ++mode)
    for (bool sync : { false, true })
    {
        auto render = [=](float bpm)
        {
            RigState s;
            s.bpm = bpm;
            (second ? s.mod2Enabled : s.modEnabled) = true;
            (second ? s.delay2Enabled : s.delayEnabled) = true;
            (second ? s.mod2Mode : s.modMode) = mode;
            (second ? s.delay2Mode : s.delayMode) = mode;
            (second ? s.mod2Sync : s.modSync) = sync;
            (second ? s.delay2Sync : s.delaySync) = sync;
            (second ? s.delay2Subdiv : s.delaySubdiv) = int(DelaySubdivision::Eighth);
            Effect effect(second);
            effect.prepare(48000, 128);
            std::vector<float> l(48000), r(48000);
            for (int i = 0; i < 48000; ++i)
                l[i] = r[i] = 0.15f * std::sin(0.0341f * i);
            for (int i = 0; i < 48000; i += 128)
                effect.processStereo(l.data() + i, r.data() + i, 128, s);
            return l;
        };
        const auto a = render(100), b = render(150);
        double diff = 0;
        for (size_t i = 0; i < a.size(); ++i) diff += std::abs(a[i] - b[i]);
        check(sync ? diff > 0.01 : diff == 0, "global BPM response");
    }
}

void testStereoMonitor()
{
    RigState s;
    for (const int rate : {44100, 48000, 96000})
    {
        StereoMonitor m;
        float l[137], r[137];
        const auto run = [&](float a, float b)
        {
            for (int block = 0; block < 20; ++block)
            {
                std::fill_n(l, 137, a);
                std::fill_n(r, 137, b);
                m.processWidth(l, r, 137, s);
                m.monitor(l, r, 137, s);
            }
        };
        s.stereoWidth = 1; s.monoCheck = false; s.namReferenceActive = false;
        m.prepare(rate);
        run(.2f, .2f);
        check(s.stereoCorrelation > .999f && s.monoLossDb[0] > -.001f && l[136] == .2f, "In-phase mono");
        m.prepare(rate);
        run(.2f, -.2f);
        check(s.stereoCorrelation < -.999f && s.monoLossDb[0] <= -59 && r[136] == -.2f, "Opposite polarity");
        s.monoCheck = true;
        run(.2f, -.2f);
        check(l[136] == 0 && r[136] == 0 && s.stereoCorrelation < -.999f, "Mono after metering");
        s.monoCheck = false;
        m.prepare(rate);
        run(.5f, 0);
        check(std::abs(s.monoLossDb[0] + 3.0103f) < .001f && s.stereoCorrelation < -1, "Single channel loss");
        s.stereoWidth = 2;
        run(.4f, .2f);
        check(std::abs(l[136] - .5f) < .0001f && std::abs(r[136] - .1f) < .0001f, "Side gain preserves mid");
        s.namReferenceActive = true;
        run(.4f, .2f);
        check(l[136] == .4f && r[136] == .2f, "NAM reference unity");
        m.prepare(rate);
        run(0, 0);
        check(s.monoLossDb[0] > 0 && s.stereoCorrelation < -1, "Silent meter");
        for (int start = 0; start < rate; start += 137)
        {
            const int n = std::min(137, rate - start);
            for (int i = 0; i < n; ++i)
            {
                const double t = juce::MathConstants<double>::twoPi * (start + i) / rate;
                const float bass = float(.2 * std::sin(70*t)), high = float(.2 * std::sin(6000*t));
                l[i] = high + bass;
                r[i] = high - bass;
            }
            m.monitor(l, r, n, s);
        }
        check(s.monoLossDb[1] < -30 && s.monoLossDb[3] > -.1f && s.monoLossDb[3] <= 0,
              "Detect low-band cancellation independently");
    }
}

void modulationLevels()
{
    struct Setting { int mode; float mix, depth; };
    const Setting settings[] = {
        {0,.5f,.6f}, {1,.5f,.6f}, {2,.5f,.6f}, {3,.5f,.6f}, {4,.5f,.6f},
        // Gospel Funk, Fusion Lead, Multi-Split, Bethel Swells and both Hillsong patches
        {3,.38f,.30f}, {3,.34f,.34f}, {0,.55f,.55f}, {0,.38f,.42f}, {1,.72f,.62f}, {2,.78f,.68f}
    };
    for (const auto& setting : settings)
    for (const int rate : { 44100, 48000, 96000 })
    for (double tone : {0., 110., 800.})
    {
        if (rate != 48000 && tone != 0) continue;
        const bool second = rate != 48000;
        RigState s;
        (second ? s.mod2Enabled : s.modEnabled) = true;
        (second ? s.mod2Mode : s.modMode) = setting.mode;
        auto& mix = second ? s.mod2Mix : s.modMix;
        mix = setting.mix;
        (second ? s.mod2Depth : s.modDepth) = setting.depth;
        (second ? s.mod2RateHz : s.modRateHz) = 1;
        (second ? s.mod2Sync : s.modSync) = false;
        StereoModulation mod(second);
        mod.prepare(rate, 137);
        double dry = 0, stereo = 0, mono = 0;
        float l[137], r[137], input[137];
        for (int start = -rate / 2; start < 2*rate; start += 137)
        {
            const int n = std::min(137, 2*rate - start);
            for (int i = 0; i < n; ++i)
            {
                const double t = juce::MathConstants<double>::twoPi * (start + i) / rate;
                double value = 0;
                if (tone) value = .13 * std::sin(tone*t);
                else for (double hz : {82.41, 123.47, 164.81, 207.65, 246.94, 329.63})
                    for (int h = 1; h <= 8; ++h) value += .035 * std::sin(hz*h*t) / h;
                input[i] = l[i] = r[i] = float(value);
            }
            mod.processStereo(l, r, n, s);
            for (int i = 0; i < n; ++i)
            {
                if (start + i < 0) continue;
                dry += input[i]*input[i];
                stereo += .5*(l[i]*l[i] + r[i]*r[i]);
                mono += .25*(l[i]+r[i])*(l[i]+r[i]);
            }
        }
        const double db = 10*std::log10(stereo/dry), sumDb = 10*std::log10(mono/dry);
        if (rate == 48000)
            std::cout << setting.mode << " mix " << setting.mix << " tone " << tone << " stereo " << db << " mono " << sumDb << "\n";
        check(std::abs(db) < 1.5 && std::abs(sumDb) < 2., "Modulation body and mono level");
        mix = 0;
        for (int block = 0; block < 15; ++block)
        {
            std::fill_n(l, 137, .13f);
            std::fill_n(r, 137, -.09f);
            mod.processStereo(l, r, 137, s);
        }
        check(l[136] == .13f && r[136] == -.09f, "Zero mix preserves stereo input");
    }
}

void testDriveVoices()
{
    using N=ChainNodeType;
    {
        RigState rig;
        DriveSection section;
        section.prepare(48000,240);
        rig.odNam[0].inputDb=-5.f;
        for(int model=0;model<=lastOdModel;++model)
        {
            rig.bbEnabled=false;
            rig.ts8Enabled=false;
            rig.od2BbGain=.99f;
            blockSettings::selectDrive(rig,N::Bb,model);
            check(rig.od2BbGain==.99f && rig.od1Model==model && !rig.bbEnabled,"Isolated OD selection");
            blockSettings::selectDrive(rig,N::Ts8,model);
            check(!rig.ts8Enabled && rig.od2Model==model && rig.odNam[0].inputDb==-5.f,"Drive bypass and NAM trim");
            if(model==int(OdModel::Nam)) continue;
            auto start=blockSettings::driveStart(OdModel(model));
            if(model==int(OdModel::Ts8))
                check(rig.ts8Drive==.08f && rig.od1Ts8Tone==.52f && rig.ts8Level==.74f,"TS8 boost defaults");
            else
                check(start.output>0 && rig.bbGain==start.gain/100.f && rig.od2BbGain==rig.bbGain
                      && rig.od2BbVolume==start.output/100.f && rig.bbBassDb==start.bass
                      && rig.od2BbTrebleDb==start.treble,"Model-specific defaults");
            rig.bbEnabled=true;
            double in=0,out=0;
            for(int block=0;block<40;++block)
            {
                float data[240];
                for(int j=0;j<240;++j)
                {
                    const double t=(240*block+j)*juce::MathConstants<double>::twoPi/48000;
                    data[j]=float(.085*std::sin(110*t)+.055*std::sin(330*t)+.035*std::sin(880*t));
                    if(block>=20) in+=data[j]*data[j];
                }
                section.processSingleBb(data,240,rig);
                if(block>=20) for(float y:data) out+=y*y;
            }
            double delta=10*std::log10(out/in);
            std::cout<<odNames[model]<<" starting level "<<delta<<" dB\n";
            check(delta>-1 && delta<3,"Drive starting level");
        }
        rig.bbGain=.79f;
        const auto personal=blockSettings::capture(rig,N::Bb);
        blockSettings::selectDrive(rig,N::Ts8,int(OdModel::EpBoost),personal);
        check(rig.od2BbGain==.79f,"Personal default across drive slots");
        blockSettings::selectDrive(rig,N::Ts8,int(OdModel::Klon),personal);
        check(rig.od2BbGain==.20f,"Ignore default from another model");
        blockSettings::selectDrive(rig,N::Bb,int(OdModel::EpBoost));
        check(rig.bbGain==.14f && rig.bbVolume==.61f,"Selecting a drive again restores the starting point");
    }
    RigState s;
    AssignManager assigns;
    ChainTopology graph;
    for (int i=0;i<3;++i)
    {
        const auto n=graph.available(N::Bb);
        check(graph.insertSeriesAt(n,i),"Insert third OD");
        if(isExtra(n)) graph.kinds[extraIndex(n)]=N::Bb;
    }
    s.instances[0]=std::make_shared<RigState>();
    s.instances[0]->bbVolume=.43f;
    for (int model=int(OdModel::Klon);model<=lastOdModel;++model)
    {
        s.od1Model=model;
        s.bbGain=.66f;
        s.instances[0]->od1Model=model;
        check(blockSettings::apply(s,N::Ts8,blockSettings::capture(s,N::Bb))
              && s.od2Model==model && s.od2BbGain==.66f,"Drive favorite across slots");
        auto p=PresetManager::captureFromState("Drives",s,assigns,{}, {}, {}, &graph);
        PresetData saved;
        check(PresetManager::fromJsonVar(juce::JSON::parse(juce::JSON::toString(PresetManager::toJsonVar(p))),saved),
              "Read drive preset");
        s.od1Model=0; s.od2Model=1;
        s.instances[0].reset();
        PresetManager::applyToState(saved,s,assigns);
        check(s.od1Model==model && s.od2Model==model && s.instances[0] && s.instances[0]->od1Model==model
              && s.instances[0]->bbVolume==.43f,"Restore three drive slots");
        SceneSnapshot scene;
        check(SceneSnapshot::fromJsonVar(SceneSnapshot::captureFromState(s,"Lead",SceneColor::Gold).toJsonVar(),scene),
              "Drive scene round trip");
        for (auto id : {RigParamId::AmpBGain, RigParamId::Od1Ts8Drive})
        {
            check(AssignManager::paramFromKey(AssignManager::getParamKey(id))==id, "assign target key round trip");
            AssignManager::writeParamToState(id,.37f,s);
            check(AssignManager::readParamFromState(id,s)==.37f, "independent amp B and TS8 targets");
        }
        AssignManager::writeParamToState(AssignManager::paramFromKey("Od2Gain"),.24f,s);
        check(s.od2BbGain==.24f && s.bbGain==.66f,"Independent OD2 assign");
        SceneSnapshot::applyToStateGapless(scene,s);
        check(s.od2BbGain==.66f,"Recall OD2 gain");
    }
    for(int rate:{44100,48000,96000})
    for(int quality:{0,1})
    {
        DriveSection drive;
        drive.prepare(rate,257);
        s.audioQualityMode=quality;
        s.autoProtectTripped=false;
        s.bbGain=.5f; s.bbVolume=.5f; s.bbBassDb=0; s.bbTrebleDb=0;
        float buf[257];
        for(int model=int(OdModel::Klon);model<=lastOdModel;++model)
        {
            s.bbEnabled=true;
            s.od1Model=model;
            double dry=0,wet=0;
            for(int pos=0;pos<rate/5;)
            {
                const int n=std::min(pos%2 ? 127 : 257,rate/5-pos);
                for(int i=0;i<n;++i)
                {
                    buf[i]=.125f*std::sin(float(2*juce::MathConstants<double>::pi*330*(pos+i)/rate));
                    if(pos+i>=rate/10) dry+=buf[i]*buf[i];
                }
                drive.processSingleBb(buf,n,s);
                for(int i=0;i<n;++i)
                {
                    check(std::isfinite(buf[i]) && std::abs(buf[i])<1.f,"Drive overload");
                    if(pos+i>=rate/10) wet+=buf[i]*buf[i];
                }
                pos+=n;
            }
            const double db=10*std::log10(wet/dry);
            if(rate==48000 && quality==0) std::cout<<odNames[model]<<" RMS delta "<<db<<" dB\n";
            check(std::abs(db)<1.0,"Drive reference level at 330 Hz");
            if(rate==48000)
            {
                // Coherent tone. Exclude DC and the harmonics below Nyquist.
                constexpr int size=1024, bin=137;
                constexpr double step=juce::MathConstants<double>::twoPi*bin/size;
                double energy=0,dc=0,cosine[4]{},sine[4]{};
                s.bbGain=1.f;
                for(int pos=0;pos<12*size;pos+=256)
                {
                    for(int j=0;j<256;++j) buf[j]=float(.25*std::sin(step*(pos+j)));
                    drive.processSingleBb(buf,256,s);
                    if(pos<11*size) continue;
                    for(int j=0;j<256;++j)
                    {
                        double y=buf[j];
                        energy+=y*y;
                        dc+=y;
                        for(int k=1;k<=3;++k)
                        {
                            cosine[k]+=y*std::cos(k*step*(pos+j));
                            sine[k]+=y*std::sin(k*step*(pos+j));
                        }
                    }
                }
                double residual=energy-dc*dc/size;
                for(int k=1;k<=3;++k) residual-=2*(cosine[k]*cosine[k]+sine[k]*sine[k])/size;
                double ratio=10*std::log10(std::max(1.e-13,residual/energy));
                std::cout<<odNames[model]<<" quality "<<quality<<" residual "<<ratio<<" dB\n";
                check(energy>.0001 && ratio<-30,"Drive high frequency residual");
                s.bbGain=.5f;
            }
            for(int block=0;block<rate/1000;++block)
            {
                std::fill_n(buf,257,0.f);
                drive.processSingleBb(buf,257,s);
            }
            check(BlockProfiler::magnitude(buf,nullptr,257)<.0001f,"Drive silence");
        }
        s.ts8Enabled=true;
        s.od1Model=int(OdModel::Klon); s.od2Model=int(OdModel::Muff);
        for(int i=0;i<30;++i)
        {
            for(int j=0;j<257;++j) buf[j]=.2f*std::sin(float(i*257+j)*.045f);
            drive.processStackedPair(buf,257,s,i<15);
            for(float v:buf) check(std::isfinite(v) && std::abs(v)<2,"Drive stack");
        }
        s.bbEnabled=false; s.ts8Enabled=false;
        for(int i=0;i<10;++i)
        {
            std::fill_n(buf,257,.123f);
            drive.processStackedPair(buf,257,s,true);
        }
        check(!drive.isCurrentlyActive() && buf[0]==.123f && buf[256]==.123f,"Drive bypass");
    }
}

void testDsp()
{
    testDriveVoices();
    {
        using N = ChainNodeType;
        RigState global;
        global.bpm=130;
        std::vector<std::unique_ptr<ExtraProcessor>> processors;
        for (int i=0;i<16;++i)
        {
            const auto kind = i%2 ? N::Delay : N::Reverb;
            auto slot = std::make_shared<RigState>();
            slot->enableInstance(kind,true);
            slot->delayMode = int(DelayMode::Digital);
            slot->delaySync = false;
            slot->delayTimeAMs = 45+i;
            auto& p = processors.emplace_back(std::make_unique<ExtraProcessor>(kind,slot));
            p->prepare(48000,128,128);
        }
        double wet[16] {};
        for (int frame=0;frame<160;++frame)
            for (int i=0;i<16;++i)
            {
                float l[128]{},r[128]{},di[128]{};
                if (frame==20 && i<14) l[0]=.15f;
                bool stereo=false;
                CabRoute route;
                processors[i]->process(l,r,stereo,route,di,128,global);
                check(stereo && processors[i]->params->bpm==130,"instance stereo and tempo");
                if (frame>25) for (float x : l) wet[i]+=double(x)*x;
            }
        for (int i=0;i<16;++i)
            check(std::isfinite(wet[i]) && (i<14 ? wet[i]>1.e-10 : wet[i]<1.e-10), "isolated delay/reverb tails");
    }
    for (int sr : {44100, 48000, 96000})
    {
        auto eq = std::make_unique<ChainEq>();
        ChainEqControl control;
        for (int mode : {0,1,2})
        {
            ChainEqSettings s;
            s.mode = mode;
            s.low = 68;
            s.high = 9000;
            s.gain[2] = 6;
            s.graphic[6] = -5;
            control.store(s);
            EqBank curve;
            curve.configure(s, sr);
            eq->prepare(sr);
            std::vector<float> l(16384), r(l);
            l[0] = 1;
            eq->process(l.data(), r.data(), int(l.size()), control);
            check(std::all_of(r.begin(), r.end(), [](float x){return x==0;}), "EQ stereo separation");
            for (double hz : {40., 500., 2000., 12000.})
            {
                std::complex<double> response {};
                for (int i=0; i<int(l.size()); ++i)
                    response += double(l[i])*std::polar(1., -juce::MathConstants<double>::twoPi*hz*i/sr);
                check(std::abs(20*std::log10(std::abs(response))-curve.response(hz)) < .01, "EQ impulse vs curve");
            }
            ChainEq::Frame sample;
            check(eq->drain(&sample,1)==0, "analyser sleeps");
            control.store({});
            std::fill(l.begin(),l.end(),.125f);
            eq->analyse = true;
            eq->process(l.data(), nullptr, int(l.size()), control);
            check(l.back()==.125f && eq->drain(&sample,1)==1 && sample[0]==sample[1], "flat EQ and mono FIFO");
            eq->analyse = false;
            while (eq->drain(&sample,1)) {}
        }
    }
    for (int rate : {44100, 48000, 96000})
    {
        LevelMatch meter;
        meter.prepare(rate);
        float l[137], r[137], di[137];
        auto render = [&](float scale, bool playing, bool muted, float trim)
        {
            for (int n = 0; n < rate * 3 + 137; n += 137)
            {
                for (int i = 0; i < 137; ++i)
                {
                    float x = .25f * std::sin(juce::MathConstants<double>::twoPi * 440 * (n+i) / rate);
                    l[i] = r[i] = scale * x;
                    di[i] = playing ? x : 0.f;
                }
                meter.process(l, r, di, 137, trim, muted);
            }
        };
        auto id = meter.start();
        render(1, false, false, 0);
        render(1, true, true, 0);
        check(meter.progress(id) == 0, "ignore tails and mute");
        render(1, true, false, 0);
        LevelMatch::Reading a, b;
        check(meter.read(id, a) && l[40] == di[40], "reference at unity");
        meter.cancel();
        check(!meter.read(id, b), "discard cancelled result");
        id = meter.start();
        render(.5f, true, false, 0);
        check(meter.read(id, b) && std::abs(a.level-b.level-6.0206f) < .01f, "relative power");
        check(LevelMatch::suggest(a.level, b, 0, -18) == 6.f, "cap boost");
        b.peak = -4.f;
        check(LevelMatch::suggest(a.level, b, 0, 0) == 1.f, "peak margin");
        render(1, true, false, -6.0206f);
        check(std::abs(r[40] - di[40]*.5f) < .0001f, "trim settles");
    }
    {
        BlockProfiler profiler;
        BlockProfiler::Snapshot data;
        const float left[] = {0.f,-.5f}, right[] = {-1.25f,.1f};
        profiler.record(ChainNodeType::AmpA, 40, BlockProfiler::magnitude(left,nullptr,2),
                        BlockProfiler::magnitude(left,right,2));
        profiler.record(ChainNodeType::AmpA, 10);
        profiler.finish(true, .25, 1000);
        check(!profiler.read(data), "Partial profile published");
        profiler.record(ChainNodeType::AmpA, 75, .75f, .25f);
        profiler.record(ChainNodeType::None, 30);
        profiler.finish(true, .75, 1000);
        check(profiler.read(data), "Missing profile");
        const auto amp = data.rows[size_t(ChainNodeType::AmpA)];
        check(amp.input == .75f && amp.output == 1.25f && amp.order == 1 && data.rows[0].order == 2,
              "Stereo peaks and processing order");
        check(amp.average == 12.5f && amp.peak == 20.f && data.rows[0].average == 3.f
              && data.rows[0].peak == 4.f && !profiler.read(data), "Weighted block profile");
        profiler.record(ChainNodeType::Reverb2, 20);
        profiler.finish(true, .25, 1000);
        profiler.finish(false, .25, 0);
        profiler.finish(true, 1., 1000);
        check(profiler.read(data) && data.rows[size_t(ChainNodeType::Reverb2)].peak == 0.f,
              "Stale CPU measurements after closing telemetry");
        check(data.rows[size_t(ChainNodeType::AmpA)].output == 0 && data.rows[0].order == 0, "Stale signal peaks");
    }
    modulationLevels();
    testStereoMonitor();
    delayTiming();
    verifyBpmResponse<StereoModulation>(5);
    verifyBpmResponse<StereoDelay>(int(DelayMode::Count));
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        BrickwallSafetyLimiter limiter;
        limiter.prepare(rate);
        for (int n : { 1, 32, 64, 127, 256, 512, 2048 })
        {
            std::vector<float> l(n), r(n);
            limiter.processStereo(l.data(), r.data(), n);
            check(l.back() == 0 && r.back() == 0, "silence");
            l.front() = std::numeric_limits<float>::quiet_NaN();
            r.front() = std::numeric_limits<float>::infinity();
            if (n > 1) l.back() = -12.0f;
            check(sanitizeStereoBlock(l.data(), r.data(), n) == 2, "nonfinite count");
            limiter.processStereo(l.data(), r.data(), n);
            for (int i = 0; i < n; ++i)
                check(std::abs(l[i]) <= limiter.kCeilingLinear && std::abs(r[i]) <= limiter.kCeilingLinear,
                      "invalid limiter output");
        }
    }
}
}

#if JUCE_WINDOWS && defined(_MSC_VER)
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    if (argc == 4 && juce::String(argv[1]) == "ir-align")
    {
        for (const bool full : {false, true})
        {
            const auto result = CabSection::analysePair(juce::File(argv[2]), juce::File(argv[3]), 48000, full);
            std::cout << "Full " << full << " original " << result.original << " peak " << result.correlation
                      << " delay " << result.delayMs << " reliable " << result.reliable << std::endl;
        }
        return 0;
    }
    try
    {
        const auto namPath = [argv]
        {
            return juce::File::getCurrentWorkingDirectory().getChildFile(juce::String(argv[2]));
        };
        if (argc == 3 && (juce::String(argv[1]) == "nam-a2" || juce::String(argv[1]) == "perf-nam"))
        {
            compareA2(namPath(), juce::String(argv[1]) == "perf-nam");
            return 0;
        }
        if ((argc == 3 || argc == 4) && juce::String(argv[1]) == "perf-shimmer")
        {
            benchmarkShimmerChain(namPath(), argc == 4 ? juce::String(argv[3]).getIntValue() : 48000);
            return 0;
        }
        if (argc == 3 && juce::String(argv[1]) == "nam-profile")
        {
            namProfile(namPath());
            return 0;
        }
        if (argc == 3 && juce::String(argv[1]) == "nam")
        {
            const auto path = namPath();
            if (path.isDirectory())
            {
                const auto files = path.findChildFiles(juce::File::findFiles, true, "*.nam");
                check(!files.isEmpty(), "No NAM files");
                for (const auto& file : files) compareNam(file);
            }
            else compareNam(path);
            return 0;
        }
        if (argc==3 && juce::String(argv[1])=="preview-midi")
        {
            juce::ScopedJuceInitialiser_GUI gui;
            using namespace worship;
            const juce::File folder(argv[2]);
            if(!folder.isDirectory() || folder.getChildFile("midi_controllers.json").exists()) return 2;
            MidiControllerManager router;
            router.setMapFile(folder.getChildFile("midi_map.json"));
            auto& profile=router.registerPort("demo","BOSS GT-100  /  DEMO");
            RigState rig;
            MidiControllers panel(router,[](auto){return true;},[](auto){});
            panel.refresh({"demo"});
            auto click=[&](juce::String name)
            {
                for(auto* child:panel.getChildren())
                    if(auto* key=dynamic_cast<juce::TextButton*>(child);key && key->getButtonText()==name && key->isEnabled())
                    { key->onClick();return; }
                throw std::runtime_error("missing MIDI button");
            };
            click("GUIADO");
            for(int i=0;i<4;++i)
            {
                router.processIncomingMidiMessage(juce::MidiMessage::programChange(1,i),rig,nullptr,"demo");
                if(i%2) panel.refreshMessages();
                click("SALVAR >");
                check(profile.get(i).target==MidiTarget(int(MidiTarget::Scene1)+i),"Guided MIDI learning");
            }
            click("CANCELAR");
            click("FOOT 1");
            router.processIncomingMidiMessage(juce::MidiMessage::programChange(1,0),rig,nullptr,"demo");
            panel.refreshMessages();
            check(router.consumePendingSceneRecall()==0,"Guided scene action");
            MidiControllerManager restored;
            restored.setMapFile(router.getMapFile());
            restored.loadProfiles();
            check(restored.findPort("demo") && restored.findPort("demo")->get(3).target==MidiTarget::Scene4,"Profile disk reload");
            auto stream=folder.getChildFile("midi.png").createOutputStream();
            if(!stream || !juce::PNGImageFormat().writeImageToStream(panel.createComponentSnapshot(panel.getLocalBounds()),*stream)) return 1;
            return 0;
        }
        if (argc==2 && juce::String(argv[1])=="text-focus")
        {
            juce::ScopedJuceInitialiser_GUI gui;
            worship::BlockSearchEditor filter;
            filter.setText("Auto Swell", false);
            filter.moveCaretToEnd();
            check(filter.keyPressed(juce::KeyPress('A', juce::ModifierKeys::commandModifier, 1))
                  && filter.getHighlightedText() == "Auto Swell", "Select all in block search");
            check(filter.keyPressed(juce::KeyPress(juce::KeyPress::backspaceKey))
                  && filter.isEmpty(), "Search clears the complete selection");
            filter.insertTextAtCaret("zzzinexistente");
            for (int key : { juce::KeyPress::upKey, juce::KeyPress::downKey,
                             juce::KeyPress::returnKey, juce::KeyPress::escapeKey })
                check(!filter.keyPressed(juce::KeyPress(key)), "Picker handles navigation and confirmation");
            check(filter.getText() == "zzzinexistente", "Navigation leaves filter untouched");
            for(const auto* id:{"val","name","filter","presetName","scName","value"})
            {
                juce::AlertWindow dialog("Edit","",juce::MessageBoxIconType::NoIcon);
                dialog.addTextEditor(id,"Original");
                dialog.addComboBox("choice",{"One","Two"});
                dialog.addButton("OK",1,juce::KeyPress(juce::KeyPress::returnKey));
                dialog.addButton("Cancel",0,juce::KeyPress(juce::KeyPress::escapeKey));
                worship::focusDialogInput(dialog,id);
                auto* field=dialog.getTextEditor(id);
                check(juce::KeyboardFocusTraverser().getDefaultComponent(&dialog)==field,"Initial text focus");
                static_cast<juce::Component*>(field)->focusGained(juce::Component::focusChangedDirectly);
                field->insertTextAtCaret("Novo");
                check(dialog.getTextEditorContents(id)=="Novo","First input replaces existing name");
            }
            return 0;
        }
        if (argc==2 && juce::String(argv[1])=="input-auto")
        {
            juce::ScopedJuceInitialiser_GUI gui;
            worship::RigState state;
            worship::GlobalOutputEq settings;
            juce::TemporaryFile file(".json");
            settings.setSettingsFile(file.getFile());
            settings.selectInputDevice("test/input",state);
            worship::GlobalInputPanel panel(settings,state);
            auto click=[&](juce::String name)
            {
                for(auto* child:panel.getChildren())
                    if(auto* b=dynamic_cast<juce::TextButton*>(child); b && b->getButtonText().startsWith(name) && b->isEnabled())
                    { b->onClick(); return; }
                throw std::runtime_error("missing input calibration button");
            };
            click("AUTO");
            state.rawInputPeak=.5f;
            juce::Thread::sleep(6150);
            juce::Timer::callPendingTimersSynchronously();
            check(state.globalInputDb==0,"AUTO changed gain before confirmation");
            click("APLICAR");
            check(state.globalInputDb==-6.f,"AUTO failed to reach target");
            worship::GlobalOutputEq restored;
            restored.setSettingsFile(file.getFile());
            restored.loadFromDisk(state);
            restored.selectInputDevice("test/input",state);
            check(state.globalInputDb==-6.f,"AUTO persistence");
            click("0 dB");
            check(state.globalInputDb==0,"Reset input trim");
            return 0;
        }
        if (argc==3 && juce::String(argv[1])=="preview-hex")
        {
            juce::ScopedJuceInitialiser_GUI gui;
            worship::RigState state;
            state.reverbMode=int(worship::ReverbMode::Hex);
            state.reverbEnabled=true;
            worship::HexPanel panel(state,false);
            panel.setBounds(0,0,856,570);
            auto click=[&](juce::String name)
            {
                for(auto* child:panel.getChildren())
                    if(auto* b=dynamic_cast<juce::TextButton*>(child); b && b->getButtonText()==name)
                    { b->onClick(); return; }
                throw std::runtime_error("missing HEX button");
            };
            const auto original=state.hex.read();
            const float mix=state.reverbMix.load();
            click("HORIZON");
            state.reverbMix=.61f;
            const auto horizon=state.hex.read();
            click("B");
            if(state.hex.read().values!=original.values || state.reverbMix.load()!=mix) return 3;
            click("A");
            if(state.hex.read().values!=horizon.values || state.reverbMix.load()!=.61f) return 4;
            click("COPY > B");
            click("ORIGINAL");
            click("B");
            if(state.hex.read().values!=horizon.values || state.reverbMix.load()!=.61f) return 5;
            click("A");
            if(state.hex.read().values!=original.values || state.reverbMix.load()!=mix) return 6;
            for(bool second:{false,true})
            {
                worship::RigState live;
                worship::HexComparisons cache;
                (second ? live.reverb2Mode:live.reverbMode)=int(worship::ReverbMode::Hex);
                (second ? live.reverb2Enabled:live.reverbEnabled)=true;
                auto& amount=second ? live.reverb2Mix:live.reverbMix;
                amount=0;
                worship::StereoReverb engine(second);
                engine.prepare(48000,128);
                auto compare=[&](worship::HexPanel& editor,const char* label,float expected)
                {
                    editor.setBounds(0,0,856,570);
                    editor.setVisible(true);
                    for(auto* child:editor.getChildren())
                    {
                        auto* key=dynamic_cast<juce::TextButton*>(child);
                        if(!key || key->getButtonText()!=label) continue;
                        check(editor.getComponentAt(key->getBounds().getCentre())==key && key->isEnabled(),"HEX hit test");
                        key->onClick();
                        check(key->getToggleState() && amount.load()==expected,"HEX selected version");
                        engine.reset();
                        float l[128],r[128];
                        for(int block=0;block<120;++block)
                        {
                            std::fill_n(l,128,0.f); std::fill_n(r,128,0.f);
                            if(block==119) l[127]=r[127]=.1f;
                            engine.processStereo(l,r,128,live);
                        }
                        check(std::abs(l[127]-.1f*(1-expected))<.001f,"HEX A/B audio mix");
                        return;
                    }
                    throw std::runtime_error("Missing HEX comparison key");
                };
                {
                    worship::HexPanel editor(live,second,&cache);
                    compare(editor,"B",0);
                    amount=1;
                    compare(editor,"A",0);
                    compare(editor,"B",1);
                    editor.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
                }
                worship::HexPanel reopened(live,second,&cache);
                compare(reopened,"A",0);
                compare(reopened,"B",1);
            }
            for(auto page:{"space","pitch","motion","texture","dynamics"})
            {
                if(juce::String(page)=="pitch") { click("PITCH"); click("AURORA"); }
                if(juce::String(page)=="motion")
                {
                    click("MOTION"); click("TIDAL");
                    const auto tidal=state.hex.read();
                    if(tidal.values[worship::HexSettings::Orbit]!=.52f) return 7;
                    click("B"); click("VORTEX"); click("RESET MOTION"); click("A");
                    if(state.hex.read().values!=tidal.values) return 8;
                }
                if(juce::String(page)=="texture")
                {
                    const auto before=state.hex.read();
                    click("TEXTURE"); click("BACKWASH");
                    check(state.hex.read().values[worship::HexSettings::Reverse]==1,"HEX backwash");
                    click("RESET TEXTURE");
                    check(state.hex.read().values==before.values,"HEX isolated texture reset");
                    click("STARDUST");
                    const auto textured=state.hex.read();
                    click("B"); click("VELVET"); click("A");
                    check(state.hex.read().values==textured.values,"HEX texture A/B");
                }
                if(juce::String(page)=="dynamics")
                {
                    const auto before=state.hex.read();
                    click("DYNAMICS"); click("INFINITE");
                    check(state.hex.read().values[worship::HexSettings::Sustain]==1,"HEX infinite");
                    click("RESET DYNAMICS");
                    check(state.hex.read().values==before.values,"HEX isolated dynamics reset");
                    click("BLOOM");
                    const auto bloom=state.hex.read();
                    click("B"); click("BREATH"); click("A");
                    check(state.hex.read().values==bloom.values,"HEX dynamics A/B");
                }
                const auto image=panel.createComponentSnapshot(panel.getLocalBounds());
                auto file=juce::File(argv[2]).getChildFile(juce::String(page)+".png");
                if(file.exists()) return 2;
                auto stream=file.createOutputStream();
                if(!stream || !juce::PNGImageFormat().writeImageToStream(image,*stream)) return 1;
            }
            return 0;
        }
        if (argc == 3 && juce::String(argv[1]) == "preview-codex")
        {
            juce::ScopedJuceInitialiser_GUI gui;
            worship::RigState state;
            worship::loadCodexGlory(state, false);
            worship::CodexPanel panel(state, false);
            panel.setBounds(0, 0, 856, 506);
            const auto snapshot = panel.createComponentSnapshot(panel.getLocalBounds());
            const juce::File dest(argv[2]);
            if (dest.exists()) return 2;
            auto stream = dest.createOutputStream();
            return stream && juce::PNGImageFormat().writeImageToStream(snapshot, *stream) ? 0 : 1;
        }
        if (argc == 4 && juce::String(argv[1]) == "render-codex")
        {
            renderCodex(juce::File(argv[2]), juce::File(argv[3]));
            return 0;
        }
        const auto test = argc == 2 ? juce::String(argv[1]) : juce::String();
        if (test == "perf-reverb") benchmarkReverbs();
        else if (test == "perf-shimmer-pair") shimmerSchedule(true);
        else if (test == "presets") presets();
        else if (test == "pog") pog();
        else if (test == "cab") cab();
        else if (test == "codex") codex();
        else if (test == "codex-controls") codexControls();
        else if (test == "topology") topology();
        else if (test == "dsp") testDsp();
        else if (test == "reverb") reverb();
        else if (test == "transitions") transitions();
        else return 2;
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << std::endl;
        return 1;
    }
}
