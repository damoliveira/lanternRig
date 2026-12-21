#pragma once
#include <JuceHeader.h>

namespace worship
{
// Called on the model loader thread only. Trust a declared amp-only capture
// over marketing terms in the filename. Unknown models retain manual bypass.
inline bool captureIncludesCab(juce::String gear, juce::String name)
{
    const auto normalise = [](juce::String s)
    {
        return s.trim().toLowerCase().replaceCharacters("_-+", "   ");
    };
    gear = normalise(gear);
    if (gear == "amp cab" || gear == "full rig" || gear == "fullrig" || gear == "amp and cab") return true;
    if (gear.isNotEmpty() && gear != "unknown") return false;
    name = normalise(name);
    return name.containsWholeWord("full rig") || name.containsWholeWord("fullrig");
}

// A split forks the signal's cabinet history, not the identities A and B.
// A shared cab after a merge is skipped only if both contributing lanes are full rigs.
struct CabRoute
{
    bool fullRig = false;
    bool hasAmp = false, activeAmp = false;
    CabRoute fork() const noexcept { return { fullRig }; }
    void visitAmp(bool active, bool includesCab) noexcept
    {
        hasAmp = true;
        if (active) { activeAmp = true; fullRig = includesCab; }
    }
    enum class Mix { both, top, bottom };
    Mix merge(const CabRoute& top, const CabRoute& bottom, bool topEmpty, bool bottomEmpty) noexcept
    {
        if (top.activeAmp && !bottom.activeAmp && (bottom.hasAmp || bottomEmpty))
        {
            fullRig = top.fullRig;
            return Mix::top;
        }
        if (bottom.activeAmp && !top.activeAmp && (top.hasAmp || topEmpty))
        {
            fullRig = bottom.fullRig;
            return Mix::bottom;
        }
        fullRig = top.fullRig && bottom.fullRig;
        return Mix::both;
    }
};
}
