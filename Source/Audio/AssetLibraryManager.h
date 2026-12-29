#pragma once

#include <JuceHeader.h>

namespace worship
{

enum class AssetType
{
    IR,
    Model,
    Preset
};

struct AssetImportResult
{
    bool         success       { false };
    bool         copied        { false };
    bool         reused        { false };
    juce::File   managedFile;
    juce::String relativePath;
    juce::String statusMessage;
};

struct ResolvedAsset
{
    juce::File   file;
    juce::String portablePath;
    bool         exists       { false };
    bool         migrated     { false };
    juce::String missingLabel;
};

struct LastSessionState
{
    bool         valid             { false };
    int          bankIndex         { -1 };
    int          presetIndex       { -1 };
    juce::String bankName;
    juce::String presetName;
    int          ampMode           { -1 };
    int          ampBMode          { -1 };
    juce::String namAPath;
    juce::String namBPath;
    bool         cabUseCustomIr    { false };
    bool         cabUseCustomIrB   { false };
    juce::String irAPath;
    juce::String irBPath;
    juce::String corpsThemeId      { "green" };
    juce::String iconShape         { "lantern" };
    bool         syncIconWithTheme { true };
    juce::String customIconCorpsId { "green" };
};

/**
 * Single canonical path resolver, managed asset importer, recursive scanner,
 * and last-session persistence helper for LanternRig.
 *
 * Strictly message-thread / background-I/O only — NEVER called on the RT audio thread.
 */
class AssetLibrary
{
public:
    /** Canonical persistent root directory anchored next to LanternRig.exe (never CWD). */
    static juce::File getRootDirectory();
    static juce::File getSettingsFile(const juce::String& name);

    static juce::File getModelsDirectory();
    static juce::File getIrsDirectory();
    static juce::File getPresetsDirectory();
    static juce::File getLibraryDirectory();
    static juce::File getMidiMapFile();
    static juce::File getGlobalSettingsFile();
    static juce::File getLastSessionFile();
    static juce::File getAudioSettingsFile();

    static juce::File   getDirectoryForType(AssetType type);
    static juce::String getFolderNameForType(AssetType type);
    static juce::String getWildcardForType(AssetType type);
    static bool         isSupportedExtension(const juce::File& file, AssetType type);

    /**
     * Ensures Models/, IRs/, Presets/, and Library/ exist under the canonical root.
     * Also safely migrates any legacy user assets from %APPDATA%/LanternRig without deleting
     * or overwriting existing files.
     */
    static void ensureWorkspaceFolders();

    /**
     * Centralized asset import helper.
     * - Validates file existence & extension.
     * - If already inside the target managed folder (including subfolders), reuses directly.
     * - If outside, copies into the managed folder with content-aware collision handling
     *   (reuses identical copy, or suffixes _2, _3, ... when content differs).
     */
    static AssetImportResult importAssetToLibrary(const juce::File& sourceFile, AssetType type);

    /**
     * Converts a file inside the canonical root into a portable forward-slash relative path
     * (e.g. "IRs/MyCab.wav", "IRs/Sub/V30.wav", "Models/AC30.nam").
     * Falls back to full path if the file is outside the canonical root.
     */
    static juce::String toPortablePath(const juce::File& file);

    /**
     * Resolves a stored relative or legacy absolute path.
     * - Checks canonical root + relative path first, then legacy absolute path, then filename
     *   match inside the managed folder.
     * - If autoImportExternal is true and the file exists outside the managed folder,
     *   auto-imports it into the managed folder and sets migrated = true.
     * - If missing on disk, sets exists = false and missingLabel = "Missing: <filename>".
     */
    static ResolvedAsset resolveAssetPath(const juce::String& storedPath,
                                          AssetType type,
                                          bool autoImportExternal = true);

    /** Recursively scans the managed folder for the given AssetType, sorted deterministically. */
    static juce::Array<juce::File> scanLibraryFolder(AssetType type);

    /** Friendly dropdown display name (includes relative subfolder if nested). */
    static juce::String getDisplayName(const juce::File& file, AssetType type);

    /** Case-insensitive path comparison on Windows (normalized). */
    static bool isSameFile(const juce::File& a, const juce::File& b);
    static bool isInsideDirectory(const juce::File& file, const juce::File& directory);

    /** Last-session automatic persistence (restores imported IRs/NAMs even without SAVE). */
    static bool             saveLastSession(const LastSessionState& session);
    static LastSessionState loadLastSession();

private:
    static bool filesHaveIdenticalContent(const juce::File& a, const juce::File& b);
    static void migrateLegacyAppDataIfPresent();
};

} // namespace worship
