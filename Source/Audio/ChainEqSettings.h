#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>

namespace worship
{
struct ChainEqSettings
{
    bool enabled = true;
    int mode = 0; // parametric, graphic, cuts only
    float low = 20, high = 20000; // endpoints disable the cuts
    std::array<float, 6> freq { 80, 200, 500, 1200, 3200, 8000 };
    std::array<float, 6> gain {}, q { 1,1,1,1,1,1 };
    std::array<float, 10> graphic {};
    static constexpr std::array<float, 10> centres {31.5f,63,125,250,500,1000,2000,4000,8000,16000};
    bool operator==(const ChainEqSettings&) const = default;

    juce::var encode() const
    {
        auto* o = new juce::DynamicObject;
        o->setProperty("enabled", enabled);
        o->setProperty("mode", mode);
        o->setProperty("low", low);
        o->setProperty("high", high);
        auto put = [&](const char* name, const auto& a)
        {
            juce::Array<juce::var> values;
            for (float v : a) values.add(v);
            o->setProperty(name, values);
        };
        put("freq", freq);
        put("gain", gain);
        put("q", q);
        put("graphic", graphic);
        return juce::var(o);
    }
    static ChainEqSettings decode(const juce::var& value)
    {
        ChainEqSettings s;
        auto* o = value.getDynamicObject();
        if (!o) return s;
        if (o->hasProperty("enabled")) s.enabled = bool(o->getProperty("enabled"));
        s.mode = std::clamp(int(o->getProperty("mode")), 0, 2);
        auto read = [](const juce::var& v, float& dest, float lo, float hi)
        {
            if ((v.isDouble() || v.isInt() || v.isInt64()) && std::isfinite(float(v)))
                dest = std::clamp(float(v), lo, hi);
        };
        read(o->getProperty("low"), s.low, 20, 1000);
        read(o->getProperty("high"), s.high, 1000, 20000);
        auto get = [&](const char* name, auto& a, float lo, float hi)
        {
            if (auto* values = o->getProperty(name).getArray())
                for (int i = 0; i < std::min(int(a.size()), values->size()); ++i)
                    read((*values)[i], a[i], lo, hi);
        };
        get("freq", s.freq, 20, 20000);
        get("gain", s.gain, -12, 12);
        get("q", s.q, .2f, 12);
        get("graphic", s.graphic, -12, 12);
        return s;
    }
};

// Single writer (message thread). The audio callback never waits for an edit.
class ChainEqControl
{
public:
    std::atomic<bool> enabled { true };
    ChainEqControl() { store({}); }
    void store(const ChainEqSettings& s) noexcept
    {
        ++version;
        enabled = s.enabled;
        mode = s.mode;
        low = s.low;
        high = s.high;
        for (int i=0; i<6; ++i) { freq[i]=s.freq[i]; gain[i]=s.gain[i]; q[i]=s.q[i]; }
        for (int i=0; i<10; ++i) graphic[i]=s.graphic[i];
        ++version;
    }
    ChainEqSettings load(const ChainEqSettings& fallback = {}) const noexcept
    {
        const auto v = version.load();
        if (v & 1u) return fallback;
        ChainEqSettings s;
        s.enabled = enabled;
        s.mode = mode;
        s.low = low;
        s.high = high;
        for (int i=0; i<6; ++i) { s.freq[i]=freq[i]; s.gain[i]=gain[i]; s.q[i]=q[i]; }
        for (int i=0; i<10; ++i) s.graphic[i]=graphic[i];
        return v == version.load() ? s : fallback;
    }
private:
    std::atomic<unsigned> version {0};
    std::atomic<int> mode;
    std::atomic<float> low, high;
    std::array<std::atomic<float>,6> freq, gain, q;
    std::array<std::atomic<float>,10> graphic;
};
}
