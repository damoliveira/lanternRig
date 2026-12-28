#pragma once
#include <JuceHeader.h>
#include <map>

namespace worship
{
// Portable paths identify assets even when different folders have identical file names.
class CaptureCatalog
{
public:
    struct Entry
    {
        juce::String maker, ir;
        int category = 0, mode = 0;
        bool favourite = false;
        float input = 0, output = 0;

        bool matches(const juce::String& path, const juce::String& query, int filter, bool favourites) const
        {
            return (!filter || category == filter) && (!favourites || favourite)
                && (query.isEmpty() || path.containsIgnoreCase(query) || maker.containsIgnoreCase(query));
        }
    };

    explicit CaptureCatalog(juce::File storage) : file(storage) { read(); }
    Entry get(const juce::String& path) const
    {
        auto it = entries.find(path);
        return it == entries.end() ? Entry{} : it->second;
    }
    bool save(const juce::String& path, Entry item)
    {
        if (path.isEmpty() || !read()) return false;
        const auto previous = entries;
        entries[path] = item;
        juce::Array<juce::var> list;
        for (const auto& [key, e] : entries)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty("path",key);
            o->setProperty("maker",e.maker);
            o->setProperty("ir",e.ir);
            o->setProperty("category",e.category);
            o->setProperty("mode",e.mode);
            o->setProperty("favourite",e.favourite);
            o->setProperty("input",e.input);
            o->setProperty("output",e.output);
            list.add(juce::var(o));
        }
        if (file.replaceWithText(juce::JSON::toString(juce::var(list)))) return true;
        entries = previous;
        return false;
    }
private:
    bool read()
    {
        if (!file.existsAsFile()) { entries.clear(); return true; }
        const auto root = juce::JSON::parse(file);
        if (!root.isArray()) return false;
        decltype(entries) next;
        for (const auto& row : *root.getArray())
        {
            auto key = row.getProperty("path","").toString();
            if (key.isEmpty() || next.count(key)) return false;
            auto& e = next[key];
            e.maker = row.getProperty("maker","").toString();
            e.ir = row.getProperty("ir","").toString();
            e.category = std::clamp(int(row.getProperty("category",0)),0,4);
            e.mode = std::clamp(int(row.getProperty("mode",0)),0,3);
            e.favourite = bool(row.getProperty("favourite",false));
            e.input = std::clamp(float(row.getProperty("input",0)),-18.f,18.f);
            e.output = std::clamp(float(row.getProperty("output",0)),-24.f,24.f);
        }
        entries.swap(next);
        return true;
    }
    juce::File file;
    std::map<juce::String,Entry> entries;
};
}
