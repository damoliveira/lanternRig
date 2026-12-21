#include "Audio/PresetManager.h"
#include "Audio/ChainTransition.h"
#include "DSP/DspUtils.h"
#include "DSP/StereoReverb.h"
#include "UI/CodexPanel.h"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

namespace
{
using namespace worship;

void check(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}

void presets()
{
    struct Sandbox
    {
        juce::File root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("LanternRig-" + juce::Uuid().toString());
        ~Sandbox() { root.deleteRecursively(); }
    } temp;
    check(temp.root.createDirectory().wasOk(), "temp directory");
    PresetManager library(temp.root.getChildFile("legacy"), temp.root.getChildFile("library"));
    const int bank = library.createBank("Test");
    check(bank >= 0 && library.getBanks().at(static_cast<size_t>(bank)).name == "Test", "create bank");
    check(library.createBlankPatch(bank, "A"), "create A");
    check(library.createBlankPatch(bank, "B:C"), "create B");
    const auto a = library.getPatch(bank, 0)->file;
    const auto b = library.getPatch(bank, 1)->file;
    const auto original = b.loadFileAsString();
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
}

void topology()
{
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

void transitions()
{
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
    const auto snap = SceneSnapshot::captureFromState(s, "Codex", CtrlColor::Gold);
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

void reverb()
{
    supernovaDryPath();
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

void dsp()
{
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

int main(int argc, char** argv)
{
    try
    {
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
        const juce::String test = argc == 2 ? argv[1] : "";
        if (test == "presets") presets();
        else if (test == "codex") codex();
        else if (test == "codex-controls") codexControls();
        else if (test == "topology") topology();
        else if (test == "dsp") dsp();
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
