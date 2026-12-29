#pragma once
#include "Audio/PresetManager.h"

namespace worship
{
struct SetSong
{
    juce::String name, bank, patch, notes;
    int bpm = 100, key = 0, scene = 0, pad = 0; // 0 preserve, 1 off, 2 follow key
    bool valid() const
    {
        return name.trim().isNotEmpty() && bank.isNotEmpty() && patch.isNotEmpty()
            && bpm >= 40 && bpm <= 240 && key >= 0 && key < 24
            && scene >= 0 && scene < SceneSnapshot::kNumScenes && pad >= 0 && pad <= 2;
    }
    juce::String keyName() const
    {
        static const char* names[] = {"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};
        return juce::String(names[key % 12]) + (key >= 12 ? "m" : "");
    }
    // Resolve only against the scanned library. Never open paths supplied by JSON.
    std::pair<int,int> locate(const std::vector<BankData>& banks) const
    {
        for (int b=0; b<int(banks.size()); ++b)
        {
            const auto& group = banks[size_t(b)];
            if (group.folder.getFileName() != bank) continue;
            for (int p=0; p<int(group.patches.size()); ++p)
                if (group.patches[size_t(p)].file.getFileName() == patch) return {b,p};
        }
        return {-1,-1};
    }
};

struct Setlist
{
    std::vector<SetSong> songs;
    bool read(const juce::File& file)
    {
        if (!file.exists()) { songs.clear(); return true; }
        auto root = juce::JSON::parse(file);
        auto* items = root["songs"].getArray();
        if (int(root["version"]) != 1 || !items) return false;
        std::vector<SetSong> loaded;
        for (const auto& row : *items)
        {
            SetSong song {row["name"].toString(),row["bank"].toString(),row["patch"].toString(),
                          row["notes"].toString(),int(row["bpm"]),int(row["key"]),int(row["scene"]),int(row["pad"])};
            if (!song.valid()) return false;
            loaded.push_back(song);
        }
        songs.swap(loaded);
        return true;
    }
    bool save(const juce::File& file) const
    {
        juce::Array<juce::var> items;
        for (const auto& s : songs)
        {
            if (!s.valid()) return false;
            auto* row = new juce::DynamicObject();
            items.add(juce::var(row));
            row->setProperty("name",s.name);
            row->setProperty("bank",s.bank);
            row->setProperty("patch",s.patch);
            row->setProperty("notes",s.notes);
            row->setProperty("key",s.key);
            row->setProperty("scene",s.scene);
            row->setProperty("bpm",s.bpm);
            row->setProperty("pad",s.pad);
        }
        auto* data = new juce::DynamicObject();
        juce::var root(data);
        data->setProperty("version",1);
        data->setProperty("songs",items);
        juce::TemporaryFile tmp(file);
        return tmp.getFile().replaceWithText(juce::JSON::toString(root)) && tmp.overwriteTargetFileWithTemporary();
    }
};
}
