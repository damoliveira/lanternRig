#pragma once

#include <JuceHeader.h>
#include <array>

namespace worship
{

enum class CorpsId : int
{
    Green  = 0, // Verde — Vontade (Default)
    Yellow = 1, // Amarelo — Medo
    Red    = 2, // Vermelho — Ira
    Blue   = 3, // Azul — Esperança
    Orange = 4, // Laranja — Avareza
    Indigo = 5, // Índigo — Compaixão
    Violet = 6, // Violeta — Amor
    White  = 7, // Branco — Vida
    Black  = 8, // Preto — Morte
    Count  = 9
};

enum class CorpsIconShape : int
{
    Lantern = 0, // LANTERNA
    Ring    = 1  // ANEL
};

struct CorpsThemeSpec
{
    CorpsId      id;
    const char*  slug;            // "green", "yellow", ...
    const char*  displayNamePtBr; // "Verde — Vontade", ...
    const char*  shortNamePtBr;   // "Verde", ...
    const char*  emotionPtBr;     // "Vontade", ...
    juce::uint32 primaryHex;      // Primary Accent
    juce::uint32 secondaryHex;    // Secondary / Hover
    juce::uint32 deepTintHex;     // Deep Tint (Cards / Borders)
};

struct CorpsVisualConfig
{
    CorpsId        themeCorps        { CorpsId::Green };
    CorpsIconShape iconShape         { CorpsIconShape::Lantern };
    bool           syncIconWithTheme { true };
    CorpsId        customIconCorps   { CorpsId::Green };

    CorpsId effectiveIconCorps() const noexcept
    {
        return syncIconWithTheme ? themeCorps : customIconCorps;
    }
};

/**
 * Central 9-Corps Astigmatism-Safe Theme Engine, Smart Corps PNG Loader (Assets/Corps/),
 * Live Win32 Window/Taskbar Icon Updater, and Multi-Size .ICO Shortcut Exporter.
 *
 * Strictly Message-Thread / UI only — zero audio-thread access or allocations.
 */
class CorpsThemeManager
{
public:
    static constexpr int kNumCorps = static_cast<int>(CorpsId::Count);

    static CorpsThemeManager& instance();

    // Metadata & String Serialization Helpers
    static const std::array<CorpsThemeSpec, kNumCorps>& allSpecs() noexcept;
    static const CorpsThemeSpec& getSpec(CorpsId id) noexcept;

    static CorpsId        corpsFromSlug(const juce::String& slug) noexcept;
    static const char*    corpsToSlug(CorpsId id) noexcept;
    static CorpsIconShape shapeFromSlug(const juce::String& slug) noexcept;
    static const char*    shapeToSlug(CorpsIconShape shape) noexcept;

    /** High-contrast foreground text color (#101317 dark ink vs #E8EDF2 light text) for a filled background. */
    static juce::Colour contrastingInkFor(juce::Colour fillColour) noexcept;

    // Live Theme & Config Application
    void setVisualConfig(const CorpsVisualConfig& cfg,
                         juce::TopLevelWindow* topWindow = nullptr,
                         bool syncShortcuts = false);
    const CorpsVisualConfig& getVisualConfig() const noexcept { return currentConfig; }

    /** Applies the specified Corps palette immediately to PixelPalette & LanternUI globals. */
    void applyPalette(CorpsId id) noexcept;

    // Cached Crisp Transparent Icons (decoded & flood-fill cleaned ONCE per Corps on demand/startup)
    void ensureAllIconsLoaded();
    const juce::Image& getIcon256(CorpsId id, CorpsIconShape shape);
    const juce::Image& getIcon64(CorpsId id, CorpsIconShape shape);
    const juce::Image& getIcon36(CorpsId id, CorpsIconShape shape);

    const juce::Image& getActiveHeaderIcon36();
    const juce::Image& getActiveIcon256();
    const juce::Image& getActiveIcon64();

    /** Updates DocumentWindow icon + Win32 WM_SETICON (ICON_BIG 256 & ICON_SMALL 32) with zero GDI leaks. */
    void applyWindowAndTaskbarIcon(juce::TopLevelWindow* topWindow);

    /** Exports a multi-resolution Windows .ico (16, 32, 48, 64, 256 px) into Assets/Icons. */
    bool exportShortcutIco(CorpsId corps, CorpsIconShape shape, juce::File& outFile);
    bool syncExecutableIcon(const CorpsVisualConfig&);

    /**
     * Creates or updates "Rig Dos Lanterna.lnk" on the Windows Desktop AND in Shortcuts
     * pointing to the active Corps/Shape .ico and notifies Windows Explorer immediately.
     */
    bool updateShortcutLinks(bool createIfMissing, juce::String* outSummary = nullptr);

    static juce::File locateCorpsAssetsDirectory();

private:
    CorpsThemeManager();
    ~CorpsThemeManager();

    struct CachedIconSet
    {
        bool        loaded { false };
        juce::Image lantern256, lantern64, lantern36;
        juce::Image ring256,    ring64,    ring36;
    };

    void loadCorpsIconsIfNeeded(CorpsId id);
    static juce::Image cleanAndNormalizeArtwork(const juce::Image& rawSlice, int targetSide);
    static juce::Image downscaleSquare(const juce::Image& src, int side);
    static juce::Image makeFallbackVectorIcon(CorpsId id, CorpsIconShape shape, int side);
    void releaseNativeIcons() noexcept;

    CorpsVisualConfig currentConfig {};
    std::array<CachedIconSet, kNumCorps> iconCache {};

#if JUCE_WINDOWS
    void* nativeBigIconHandle   { nullptr };
    void* nativeSmallIconHandle { nullptr };
#endif
};

} // namespace worship
