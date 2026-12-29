#include "Audio/AssetLibraryManager.h"

#include <array>

namespace worship
{

namespace
{
juce::String normalizePathForCompare(const juce::File& f)
{
    auto p = f.getFullPathName().replaceCharacter('\\', '/');
    while (p.endsWithChar('/') && p.length() > 3)
        p = p.dropLastCharacters(1);
#if JUCE_WINDOWS
    return p.toLowerCase();
#else
    return p;
#endif
}

juce::String extractFileNameFromAnyPath(const juce::String& rawPath)
{
    auto norm = rawPath.trim().replaceCharacter('\\', '/');
    if (norm.containsChar('/'))
        return norm.fromLastOccurrenceOf("/", false, false);
    return norm;
}
} // namespace

juce::File AssetLibrary::getRootDirectory()
{
    // Anchor strictly to the executable's directory (where existing user IRs/, Models/,
    // Library/, Presets/, and Settings/ live).
    // Never rely on juce::File::getCurrentWorkingDirectory().
    return juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
}

juce::File AssetLibrary::getModelsDirectory()    { return getRootDirectory().getChildFile("Models"); }
juce::File AssetLibrary::getIrsDirectory()       { return getRootDirectory().getChildFile("IRs"); }
juce::File AssetLibrary::getPresetsDirectory()   { return getRootDirectory().getChildFile("Presets"); }
juce::File AssetLibrary::getLibraryDirectory()   { return getRootDirectory().getChildFile("Library"); }
juce::File AssetLibrary::getSettingsFile(const juce::String& name)
{
    const auto root = getRootDirectory();
    const auto legacy = root.getChildFile(name);
    const auto folder = root.getChildFile("Settings");
    const auto file = folder.getChildFile(name);
    if (file.existsAsFile())
        return file;
    // Keep using the original if the folder or migration is blocked.
    if (folder.createDirectory().failed() || (legacy.existsAsFile() && !legacy.moveFileTo(file)))
        return legacy;
    return file;
}

juce::File AssetLibrary::getMidiMapFile()
{
    // MidiControllerManager looks for its profiles alongside the map.
    getSettingsFile("midi_controllers.json");
    return getSettingsFile("midi_map.json");
}
juce::File AssetLibrary::getGlobalSettingsFile() { return getSettingsFile("global_settings.json"); }
juce::File AssetLibrary::getLastSessionFile()    { return getSettingsFile("last_session.json"); }
juce::File AssetLibrary::getAudioSettingsFile()  { return getSettingsFile("worshiprig_audio.xml"); }

juce::File AssetLibrary::getDirectoryForType(AssetType type)
{
    switch (type)
    {
        case AssetType::IR:     return getIrsDirectory();
        case AssetType::Model:  return getModelsDirectory();
        case AssetType::Preset: return getPresetsDirectory();
    }
    return getRootDirectory();
}

juce::String AssetLibrary::getFolderNameForType(AssetType type)
{
    switch (type)
    {
        case AssetType::IR:     return "IRs";
        case AssetType::Model:  return "Models";
        case AssetType::Preset: return "Presets";
    }
    return {};
}

juce::String AssetLibrary::getWildcardForType(AssetType type)
{
    switch (type)
    {
        case AssetType::IR:     return "*.wav";
        case AssetType::Model:  return "*.nam";
        case AssetType::Preset: return "*.json";
    }
    return "*";
}

bool AssetLibrary::isSupportedExtension(const juce::File& file, AssetType type)
{
    const auto ext = file.getFileExtension().toLowerCase();
    switch (type)
    {
        case AssetType::IR:
            return ext == ".wav";
        case AssetType::Model:
            return ext == ".nam";
        case AssetType::Preset:
            return ext == ".json";
    }
    return false;
}

bool AssetLibrary::isSameFile(const juce::File& a, const juce::File& b)
{
    if (a == juce::File() || b == juce::File())
        return false;
    return normalizePathForCompare(a) == normalizePathForCompare(b);
}

bool AssetLibrary::isInsideDirectory(const juce::File& file, const juce::File& directory)
{
    if (file == juce::File() || directory == juce::File())
        return false;
    const auto fileNorm = normalizePathForCompare(file);
    auto dirNorm        = normalizePathForCompare(directory);
    if (!dirNorm.endsWithChar('/'))
        dirNorm += "/";
    return fileNorm.startsWith(dirNorm);
}

bool AssetLibrary::filesHaveIdenticalContent(const juce::File& a, const juce::File& b)
{
    if (!a.existsAsFile() || !b.existsAsFile())
        return false;
    if (isSameFile(a, b))
        return true;

    const auto sizeA = a.getSize();
    const auto sizeB = b.getSize();
    if (sizeA != sizeB)
        return false;
    if (sizeA == 0)
        return true;

    juce::FileInputStream streamA(a);
    juce::FileInputStream streamB(b);
    if (!streamA.openedOk() || !streamB.openedOk())
        return false;

    std::array<uint8_t, 65536> bufA {};
    std::array<uint8_t, 65536> bufB {};
    while (!streamA.isExhausted())
    {
        const int readA = streamA.read(bufA.data(), static_cast<int>(bufA.size()));
        const int readB = streamB.read(bufB.data(), static_cast<int>(bufB.size()));
        if (readA != readB)
            return false;
        if (readA <= 0)
            break;
        if (std::memcmp(bufA.data(), bufB.data(), static_cast<size_t>(readA)) != 0)
            return false;
    }
    return true;
}

void AssetLibrary::ensureWorkspaceFolders()
{
    getModelsDirectory().createDirectory();
    getIrsDirectory().createDirectory();
    getPresetsDirectory().createDirectory();
    getLibraryDirectory().createDirectory();

    static bool migratedOnce = false;
    if (!migratedOnce)
    {
        migratedOnce = true;
        migrateLegacyAppDataIfPresent();
    }
}

void AssetLibrary::migrateLegacyAppDataIfPresent()
{
    const auto legacyRoot = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                                .getChildFile("LanternRig");
    if (!legacyRoot.isDirectory() || isSameFile(legacyRoot, getRootDirectory()))
        return;

    const std::array<AssetType, 3> types {
        AssetType::IR, AssetType::Model, AssetType::Preset
    };
    for (const auto t : types)
    {
        const auto legacyDir = legacyRoot.getChildFile(getFolderNameForType(t));
        if (!legacyDir.isDirectory())
            continue;
        juce::Array<juce::File> files;
        legacyDir.findChildFiles(files, juce::File::findFiles, true, getWildcardForType(t));
        for (const auto& src : files)
        {
            const auto res = importAssetToLibrary(src, t);
            if (res.success && res.copied)
            {
                DBG("AssetLibrary: Migrated legacy file -> " + res.relativePath);
            }
        }
    }
}

AssetImportResult AssetLibrary::importAssetToLibrary(const juce::File& sourceFile, AssetType type)
{
    AssetImportResult result;

    if (!sourceFile.existsAsFile())
    {
        result.statusMessage = "Missing: " + sourceFile.getFileName();
        return result;
    }

    if (!isSupportedExtension(sourceFile, type))
    {
        result.statusMessage = "Unsupported file type: " + sourceFile.getFileName();
        return result;
    }

    const auto targetDir = getDirectoryForType(type);
    targetDir.createDirectory();

    // 1. Already inside the managed target folder (including subfolders): use directly.
    if (isInsideDirectory(sourceFile, targetDir))
    {
        result.success       = true;
        result.reused        = true;
        result.managedFile   = sourceFile;
        result.relativePath  = toPortablePath(sourceFile);
        result.statusMessage = "Loaded " + result.relativePath;
        return result;
    }

    // 2. Outside the managed folder: copy with content-aware collision handling.
    const auto stem = sourceFile.getFileNameWithoutExtension();
    const auto ext  = sourceFile.getFileExtension();

    juce::File destFile = targetDir.getChildFile(sourceFile.getFileName());
    if (destFile.existsAsFile())
    {
        if (filesHaveIdenticalContent(sourceFile, destFile))
        {
            result.success       = true;
            result.reused        = true;
            result.managedFile   = destFile;
            result.relativePath  = toPortablePath(destFile);
            result.statusMessage = "Saved to " + result.relativePath;
            return result;
        }

        // Different content with same name: find unique suffix (_2, _3, ...)
        bool matchedExisting = false;
        for (int suffix = 2; suffix < 10000; ++suffix)
        {
            auto candidate = targetDir.getChildFile(stem + "_" + juce::String(suffix) + ext);
            if (!candidate.existsAsFile())
            {
                destFile = candidate;
                break;
            }
            if (filesHaveIdenticalContent(sourceFile, candidate))
            {
                destFile        = candidate;
                matchedExisting = true;
                break;
            }
        }

        if (matchedExisting)
        {
            result.success       = true;
            result.reused        = true;
            result.managedFile   = destFile;
            result.relativePath  = toPortablePath(destFile);
            result.statusMessage = "Saved to " + result.relativePath;
            return result;
        }
    }

    if (!sourceFile.copyFileTo(destFile) || !destFile.existsAsFile())
    {
        result.statusMessage = "Copy failed: " + sourceFile.getFileName();
        return result;
    }

    result.success       = true;
    result.copied        = true;
    result.managedFile   = destFile;
    result.relativePath  = toPortablePath(destFile);
    result.statusMessage = "Saved to " + result.relativePath;
    return result;
}

juce::String AssetLibrary::toPortablePath(const juce::File& file)
{
    if (file == juce::File())
        return {};

    const auto root = getRootDirectory();
    if (isInsideDirectory(file, root))
    {
        auto rel = file.getRelativePathFrom(root).replaceCharacter('\\', '/');
        while (rel.startsWith("./"))
            rel = rel.substring(2);
        return rel;
    }

    return file.getFullPathName();
}

ResolvedAsset AssetLibrary::resolveAssetPath(const juce::String& storedPath,
                                             AssetType type,
                                             bool autoImportExternal)
{
    ResolvedAsset out;
    const auto trimmed = storedPath.trim();
    if (trimmed.isEmpty())
        return out;

    const auto root      = getRootDirectory();
    const auto targetDir = getDirectoryForType(type);
    juce::File candidate;

    // 1. Portable relative path rooted at canonical library directory (e.g. "IRs/MyCab.wav")
    if (!juce::File::isAbsolutePath(trimmed))
    {
        const auto relCandidate = root.getChildFile(trimmed);
        if (relCandidate.existsAsFile())
            candidate = relCandidate;
        else
        {
            const auto inTypeDir = targetDir.getChildFile(trimmed);
            if (inTypeDir.existsAsFile())
                candidate = inTypeDir;
        }
    }
    else
    {
        // 2. Legacy absolute path
        const juce::File absCandidate(trimmed);
        if (absCandidate.existsAsFile())
            candidate = absCandidate;
    }

    // 3. Fallback: search managed folder recursively by exact filename (handles moved install dir)
    if (!candidate.existsAsFile())
    {
        const auto leafName = extractFileNameFromAnyPath(trimmed);
        if (leafName.isNotEmpty() && targetDir.isDirectory())
        {
            const auto scanned = scanLibraryFolder(type);
            for (const auto& f : scanned)
            {
                if (f.getFileName().equalsIgnoreCase(leafName))
                {
                    candidate = f;
                    break;
                }
            }
        }
    }

    if (!candidate.existsAsFile())
    {
        out.exists       = false;
        out.portablePath = trimmed;
        const auto leaf  = extractFileNameFromAnyPath(trimmed);
        out.missingLabel = "Missing: " + (leaf.isNotEmpty() ? leaf : trimmed);
        return out;
    }

    // 4. If resolved file is outside the managed folder, auto-import it into the managed library
    if (autoImportExternal && !isInsideDirectory(candidate, targetDir) && isSupportedExtension(candidate, type))
    {
        const auto imported = importAssetToLibrary(candidate, type);
        if (imported.success && imported.managedFile.existsAsFile())
        {
            out.file         = imported.managedFile;
            out.portablePath = imported.relativePath;
            out.exists       = true;
            out.migrated     = true;
            return out;
        }
    }

    out.file         = candidate;
    out.portablePath = toPortablePath(candidate);
    out.exists       = true;
    out.migrated     = (out.portablePath != trimmed);
    return out;
}

juce::Array<juce::File> AssetLibrary::scanLibraryFolder(AssetType type)
{
    juce::Array<juce::File> files;
    const auto dir = getDirectoryForType(type);
    if (dir.isDirectory())
    {
        dir.findChildFiles(files, juce::File::findFiles, true, getWildcardForType(type));
        files.sort();
    }
    return files;
}

juce::String AssetLibrary::getDisplayName(const juce::File& file, AssetType type)
{
    const auto dir = getDirectoryForType(type);
    if (isInsideDirectory(file, dir))
    {
        auto rel = file.getRelativePathFrom(dir).replaceCharacter('\\', '/');
        if (rel.containsChar('/'))
        {
            const auto ext = file.getFileExtension();
            if (ext.isNotEmpty() && rel.endsWithIgnoreCase(ext))
                rel = rel.dropLastCharacters(ext.length());
            return rel;
        }
    }
    return file.getFileNameWithoutExtension();
}

bool AssetLibrary::saveLastSession(const LastSessionState& session)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty("schemaVersion",   1);
    obj->setProperty("bankIndex",       session.bankIndex);
    obj->setProperty("presetIndex",     session.presetIndex);
    obj->setProperty("bankName",        session.bankName);
    obj->setProperty("presetName",      session.presetName);
    obj->setProperty("ampMode",         session.ampMode);
    obj->setProperty("ampBMode",        session.ampBMode);
    obj->setProperty("namAPath",        session.namAPath);
    obj->setProperty("namBPath",        session.namBPath);
    obj->setProperty("cabUseCustomIr",    session.cabUseCustomIr);
    obj->setProperty("cabUseCustomIrB",   session.cabUseCustomIrB);
    obj->setProperty("irAPath",           session.irAPath);
    obj->setProperty("irBPath",           session.irBPath);
    obj->setProperty("corpsThemeId",      session.corpsThemeId.isNotEmpty() ? session.corpsThemeId : "green");
    obj->setProperty("iconShape",         session.iconShape.isNotEmpty() ? session.iconShape : "lantern");
    obj->setProperty("syncIconWithTheme", session.syncIconWithTheme);
    obj->setProperty("customIconCorpsId", session.customIconCorpsId.isNotEmpty() ? session.customIconCorpsId : "green");

    return getLastSessionFile().replaceWithText(juce::JSON::toString(juce::var(obj), false));
}

LastSessionState AssetLibrary::loadLastSession()
{
    LastSessionState s;
    const auto f = getLastSessionFile();
    if (!f.existsAsFile())
        return s;

    const auto parsed = juce::JSON::parse(f);
    auto* obj = parsed.getDynamicObject();
    if (obj == nullptr)
        return s;

    auto getS = [&](const char* k) { return obj->hasProperty(k) ? obj->getProperty(k).toString() : juce::String(); };
    auto getI = [&](const char* k, int def) { return obj->hasProperty(k) ? static_cast<int>(obj->getProperty(k)) : def; };
    auto getB = [&](const char* k, bool def) { return obj->hasProperty(k) ? static_cast<bool>(obj->getProperty(k)) : def; };

    s.valid           = true;
    s.bankIndex       = getI("bankIndex", -1);
    s.presetIndex     = getI("presetIndex", -1);
    s.bankName        = getS("bankName");
    s.presetName      = getS("presetName");
    s.ampMode         = getI("ampMode", -1);
    s.ampBMode        = getI("ampBMode", -1);
    s.namAPath        = getS("namAPath");
    s.namBPath        = getS("namBPath");
    s.cabUseCustomIr  = getB("cabUseCustomIr", false);
    s.cabUseCustomIrB = getB("cabUseCustomIrB", false);
    s.irAPath         = getS("irAPath");
    s.irBPath         = getS("irBPath");

    const auto themeSlug = getS("corpsThemeId");
    const auto shapeSlug = getS("iconShape");
    const auto custSlug  = getS("customIconCorpsId");
    s.corpsThemeId      = themeSlug.isNotEmpty() ? themeSlug : "green";
    s.iconShape         = shapeSlug.isNotEmpty() ? shapeSlug : "lantern";
    s.syncIconWithTheme = getB("syncIconWithTheme", true);
    s.customIconCorpsId = custSlug.isNotEmpty()  ? custSlug  : s.corpsThemeId;
    return s;
}

} // namespace worship
