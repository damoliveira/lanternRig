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
    enum Index : size_t { Size, Density, Diffusion, Early, Rise, Tail, Width, Rate, Bass, Treble, LowCut, HighCut, Count };
    static constexpr const char* keys[Count]={"hexSize","hexDensity","hexDiffusion","hexEarly","hexRise",
                                               "hexTail","hexWidth","hexRate","hexBass","hexTreble","hexLowCut","hexHighCut"};
    std::array<float,Count> values{.65f,.80f,.73f,.35f,.28f,.68f,.64f,.22f,.45f,.55f};

    juce::var encode() const
    {
        auto* obj=new juce::DynamicObject();
        obj->setProperty("version",2);
        for (size_t i=0;i<Count;++i) obj->setProperty(keys[i],values[i]);
        return juce::var(obj);
    }
    static HexSettings decode(const juce::var& v)
    {
        HexSettings result;
        const int version=int(v.getProperty("version",0));
        if (version!=1 && version!=2) return result;
        for (size_t i=0;i<(version==1 ? LowCut : Count);++i)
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
