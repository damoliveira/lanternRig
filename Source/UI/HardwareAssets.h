#pragma once
#include <JuceHeader.h>
#include <map>
#include "BinaryData.h"

namespace worship
{
namespace HardwareAssets
{
// Message thread only. Decode each embedded PNG once, on first use.
inline const juce::Image& getCachedImage(const juce::String& fileName)
{
    static std::map<juce::String, juce::Image> cache;
    auto [it, inserted] = cache.try_emplace(fileName);
    if (inserted)
    {
        int bytes = 0;
        const auto id = fileName.replaceCharacter('.', '_');
        if (const auto* data = BinaryData::getNamedResource(id.toRawUTF8(),bytes))
            it->second = juce::ImageFileFormat::loadFrom(data,size_t(bytes));
        jassert(it->second.isValid());
    }
    return it->second;
}
} // namespace HardwareAssets
}
