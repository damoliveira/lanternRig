#pragma once
#include "Audio/PresetManager.h"
#include <deque>

namespace worship
{
// Message thread only. Each side owns its undo cursor. No audio buffers or model objects.
class PatchHistory
{
    struct Entry
    {
        PresetData patch;
        juce::String json;
    };
    using Item = std::shared_ptr<const Entry>;
    struct Side
    {
        std::deque<Item> items;
        size_t cursor = 0;
        Item current() const { return items.empty() ? nullptr : items[cursor]; }
        void append(Item value)
        {
            if (current() && current()->json==value->json) return;
            if (!items.empty()) items.resize(cursor+1);
            items.push_back(std::move(value));
            if (items.size()>33) items.pop_front();
            cursor=items.size()-1;
        }
    };
    Side sides[2];
    int active=0;
    Item original;
    static Item make(PresetData p)
    {
        p.chainTopology.processors.fill(nullptr);
        p.chainTopology.ambience=nullptr;
        p.chainTopology.generation=0;
        auto json=juce::JSON::toString(PresetManager::toJsonVar(p),true);
        return std::make_shared<Entry>(Entry{std::move(p),std::move(json)});
    }
public:
    enum Action { undo=20, redo, toggle, copyOther, restore };
    void reset(PresetData p)
    {
        original=make(std::move(p));
        for (auto& side:sides) { side=Side{}; side.append(original); }
        active=0;
    }
    bool ready() const { return original!=nullptr; }
    bool sideB() const { return active==1; }
    bool dirty() const { return ready() && sides[active].current()->json!=original->json; }
    bool canUndo() const { return sides[active].cursor>0; }
    bool canRedo() const { return sides[active].cursor+1<sides[active].items.size(); }
    void record(PresetData p) { if (ready()) sides[active].append(make(std::move(p))); }
    void markSaved(PresetData p)
    {
        if (!ready()) { reset(std::move(p)); return; }
        record(std::move(p));
        original=sides[active].current();
    }
    const PresetData* perform(int action)
    {
        if (!ready()) return nullptr;
        auto& side=sides[active];
        switch (action)
        {
            case undo: if (!canUndo()) return nullptr; --side.cursor; break;
            case redo: if (!canRedo()) return nullptr; ++side.cursor; break;
            case toggle: active=1-active; break;
            case copyOther: sides[1-active].append(side.current()); return nullptr;
            case restore: side.append(original); break;
            default: return nullptr;
        }
        return &sides[active].current()->patch;
    }
};
}
