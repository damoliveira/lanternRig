#pragma once
#include <array>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <memory>

namespace worship
{
struct HexSettings
{
    enum Index : size_t { Size, Density, Diffusion, Early, Rise, Tail, Width, Rate, Bass, Treble, LowCut, HighCut,
        PitchA, LevelA, PanA, BrightA, RegenA, PitchB, LevelB, PanB, BrightB, RegenB,
        Drift, Shape, Speed, Pulse, Orbit, Drive, Grain, Span, Scatter, Reverse,
        Duck, Threshold, Attack, Release, Swell, Sensitivity, Compression, Sustain, Count };
    static constexpr const char* keys[Count]={"hexSize","hexDensity","hexDiffusion","hexEarly","hexRise",
                                               "hexTail","hexWidth","hexRate","hexBass","hexTreble","hexLowCut","hexHighCut",
        "hexPitchA","hexLevelA","hexPanA","hexBrightA","hexRegenA",
        "hexPitchB","hexLevelB","hexPanB","hexBrightB","hexRegenB",
        "hexDrift","hexShape","hexSpeed","hexPulse","hexOrbit",
        "hexDrive","hexGrain","hexSpan","hexScatter","hexReverse",
        "hexDuck","hexThreshold","hexAttack","hexRelease","hexSwell","hexSensitivity","hexCompression","hexSustain"};
    std::array<float,Count> values{.65f,.80f,.73f,.35f,.28f,.68f,.64f,.22f,.45f,.55f,0,0,
        24.f/36,0,.35f,.55f,.25f,31.f/36,0,.65f,.52f,.18f,0,0,.3f,0,0,0,0,.45f,.35f,0,
        0,.5f,.25f,.4f,0,.5f,0,0};

    static float thresholdDb(float v) { return -60.f+54.f*v; }
    static float attackMs(float v) { return 2.f+198.f*v*v; }
    static float releaseMs(float v) { return 50.f+1950.f*v*v; }

    juce::var encode() const
    {
        auto* obj=new juce::DynamicObject();
        obj->setProperty("version",6);
        for (size_t i=0;i<Count;++i) obj->setProperty(keys[i],values[i]);
        return juce::var(obj);
    }
    static HexSettings decode(const juce::var& v)
    {
        HexSettings result;
        const int version=int(v.getProperty("version",0));
        constexpr size_t ends[]={0,LowCut,PitchA,Drift,Drive,Duck,Count};
        if (version<1 || version>6) return result;
        for (size_t i=0;i<ends[version];++i)
        {
            float x=float(v.getProperty(keys[i],result.values[i]));
            if (std::isfinite(x)) result.values[i]=std::clamp(x,0.f,1.f);
        }
        return result;
    }
};

struct HexControls
{
    // The editor owns the audition lifetime. Never serialize monitor switches.
    std::shared_ptr<std::atomic<int>> listen=std::make_shared<std::atomic<int>>(0);
    std::array<std::atomic<float>,HexSettings::Count> values{};
    HexControls() { set({}); }
    HexSettings read() const noexcept
    {
        HexSettings s;
        for (size_t i=0;i<values.size();++i) s.values[i]=values[i].load(std::memory_order_relaxed);
        return s;
    }
    void set(const HexSettings& s) noexcept
    {
        for (size_t i=0;i<values.size();++i)
            values[i].store(std::clamp(s.values[i],0.f,1.f),std::memory_order_relaxed);
    }
};
}
