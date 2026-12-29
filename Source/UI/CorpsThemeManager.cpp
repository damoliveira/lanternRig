#include "UI/CorpsThemeManager.h"
#include "Audio/AssetLibraryManager.h"
#include "UI/PixelArtAssets.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <vector>

#if JUCE_WINDOWS
    #include <windows.h>
    #include <objbase.h>
    #include <shobjidl.h>
    #include <shlobj.h>
#endif

namespace worship
{

namespace
{
// Exact 9 Astigmatism-Safe Studio Dark + Controlled Accent Themes (1-Meter Readability)
constexpr std::array<CorpsThemeSpec, CorpsThemeManager::kNumCorps> kSpecs {{
    { CorpsId::Green,  "green",  "Verde \xE2\x80\x94 Vontade",     "Verde",    "Vontade",    0xFF2ECC71u, 0xFF58D68Du, 0xFF163826u },
    { CorpsId::Yellow, "yellow", "Amarelo \xE2\x80\x94 Medo",      "Amarelo",  "Medo",       0xFFE6B800u, 0xFFF4D03Fu, 0xFF3A300Fu },
    { CorpsId::Red,    "red",    "Vermelho \xE2\x80\x94 Ira",      "Vermelho", "Ira",        0xFFE04338u, 0xFFEC7063u, 0xFF3D1818u },
    { CorpsId::Blue,   "blue",   "Azul \xE2\x80\x94 Esperan\xC3\xA7" "a", "Azul", "Esperan\xC3\xA7" "a", 0xFF3498DBu, 0xFF5DADE2u, 0xFF152E42u },
    { CorpsId::Orange, "orange", "Laranja \xE2\x80\x94 Avareza",   "Laranja",  "Avareza",    0xFFE67E22u, 0xFFF0A04Bu, 0xFF3D2410u },
    { CorpsId::Indigo, "indigo", "\xC3\x8Dndigo \xE2\x80\x94 Compaix\xC3\xA3o", "\xC3\x8Dndigo", "Compaix\xC3\xA3o", 0xFF7E6BFFu, 0xFFA294FFu, 0xFF241E45u },
    { CorpsId::Violet, "violet", "Violeta \xE2\x80\x94 Amor",      "Violeta",  "Amor",       0xFFD46BE8u, 0xFFE396F2u, 0xFF381B3Fu },
    { CorpsId::White,  "white",  "Branco \xE2\x80\x94 Vida",       "Branco",   "Vida",       0xFFDDE6EEu, 0xFFF4F8FBu, 0xFF2B333Bu },
    { CorpsId::Black,  "black",  "Preto \xE2\x80\x94 Morte",       "Preto",    "Morte",      0xFF8D99AEu, 0xFFA895C4u, 0xFF1A1D24u }
}};

#if JUCE_WINDOWS
HICON createWin32AlphaIcon(const juce::Image& srcImg, int targetSize)
{
    if (!srcImg.isValid() || targetSize <= 0)
        return nullptr;

    juce::Image scaled(juce::Image::ARGB, targetSize, targetSize, true);
    {
        juce::Graphics g(scaled);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImageWithin(srcImg, 0, 0, targetSize, targetSize,
                          juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize, false);
    }

    BITMAPV5HEADER bi {};
    bi.bV5Size        = sizeof(BITMAPV5HEADER);
    bi.bV5Width       = targetSize;
    bi.bV5Height      = -targetSize; // Top-down DIB
    bi.bV5Planes      = 1;
    bi.bV5BitCount    = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask     = 0x00FF0000;
    bi.bV5GreenMask   = 0x0000FF00;
    bi.bV5BlueMask    = 0x000000FF;
    bi.bV5AlphaMask   = 0xFF000000;

    void* dibBits = nullptr;
    HDC screenDc = GetDC(nullptr);
    HBITMAP hColor = CreateDIBSection(screenDc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &dibBits, nullptr, 0);
    ReleaseDC(nullptr, screenDc);

    if (hColor == nullptr || dibBits == nullptr)
    {
        if (hColor != nullptr) DeleteObject(hColor);
        return nullptr;
    }

    {
        const juce::Image::BitmapData bmp(scaled, juce::Image::BitmapData::readOnly);
        auto* dst = static_cast<juce::uint32*>(dibBits);
        for (int y = 0; y < targetSize; ++y)
        {
            for (int x = 0; x < targetSize; ++x)
            {
                // getPixelColour() un-premultiplies cleanly for Win32 straight-alpha HICON!
                const juce::Colour c = bmp.getPixelColour(x, y);
                dst[y * targetSize + x] = (static_cast<juce::uint32>(c.getAlpha()) << 24)
                                        | (static_cast<juce::uint32>(c.getRed())   << 16)
                                        | (static_cast<juce::uint32>(c.getGreen()) << 8)
                                        |  static_cast<juce::uint32>(c.getBlue());
            }
        }
    }

    HBITMAP hMask = CreateBitmap(targetSize, targetSize, 1, 1, nullptr);
    ICONINFO ii {};
    ii.fIcon    = TRUE;
    ii.hbmMask  = hMask;
    ii.hbmColor = hColor;

    HICON hIcon = CreateIconIndirect(&ii);

    // Delete temporary bitmaps immediately (CreateIconIndirect duplicates them internally!)
    DeleteObject(hColor);
    if (hMask != nullptr)
        DeleteObject(hMask);

    return hIcon;
}

bool writeWindowsShortcutLnk(const juce::File& lnkFile,
                             const juce::File& targetExe,
                             const juce::File& iconIco)
{
    const HRESULT hrInit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool needUninit = (hrInit == S_OK || hrInit == S_FALSE);

    bool ok = false;
    IShellLinkW* shellLink = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_IShellLinkW, reinterpret_cast<void**>(&shellLink)))
        && shellLink != nullptr)
    {
        shellLink->SetPath(targetExe.getFullPathName().toWideCharPointer());
        shellLink->SetWorkingDirectory(targetExe.getParentDirectory().getFullPathName().toWideCharPointer());
        shellLink->SetDescription(L"Rig Dos Lanterna");
        shellLink->SetIconLocation(iconIco.getFullPathName().toWideCharPointer(), 0);

        IPersistFile* persistFile = nullptr;
        if (SUCCEEDED(shellLink->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&persistFile)))
            && persistFile != nullptr)
        {
            const auto lnkPath = lnkFile.getFullPathName();
            if (SUCCEEDED(persistFile->Save(lnkPath.toWideCharPointer(), TRUE)))
            {
                ok = true;
                SHChangeNotify(SHCNE_UPDATEITEM,
                               SHCNF_PATHW | SHCNF_FLUSHNOWAIT,
                               lnkPath.toWideCharPointer(),
                               nullptr);
            }
            persistFile->Release();
        }
        shellLink->Release();
    }

    if (needUninit)
        CoUninitialize();

    return ok;
}
#endif

} // namespace

CorpsThemeManager& CorpsThemeManager::instance()
{
    static CorpsThemeManager mgr;
    return mgr;
}

CorpsThemeManager::CorpsThemeManager()
{
    applyPalette(CorpsId::Green);
}

CorpsThemeManager::~CorpsThemeManager()
{
    releaseNativeIcons();
}

void CorpsThemeManager::releaseNativeIcons() noexcept
{
#if JUCE_WINDOWS
    if (nativeBigIconHandle != nullptr)
    {
        DestroyIcon(static_cast<HICON>(nativeBigIconHandle));
        nativeBigIconHandle = nullptr;
    }
    if (nativeSmallIconHandle != nullptr)
    {
        DestroyIcon(static_cast<HICON>(nativeSmallIconHandle));
        nativeSmallIconHandle = nullptr;
    }
#endif
}

const std::array<CorpsThemeSpec, CorpsThemeManager::kNumCorps>& CorpsThemeManager::allSpecs() noexcept
{
    return kSpecs;
}

const CorpsThemeSpec& CorpsThemeManager::getSpec(CorpsId id) noexcept
{
    const int idx = std::clamp(static_cast<int>(id), 0, kNumCorps - 1);
    return kSpecs[static_cast<size_t>(idx)];
}

CorpsId CorpsThemeManager::corpsFromSlug(const juce::String& slug) noexcept
{
    const auto s = slug.trim().toLowerCase();
    for (const auto& spec : kSpecs)
        if (s == spec.slug)
            return spec.id;
    return CorpsId::Green;
}

const char* CorpsThemeManager::corpsToSlug(CorpsId id) noexcept
{
    return getSpec(id).slug;
}

CorpsIconShape CorpsThemeManager::shapeFromSlug(const juce::String& slug) noexcept
{
    return slug.trim().equalsIgnoreCase("ring") ? CorpsIconShape::Ring : CorpsIconShape::Lantern;
}

const char* CorpsThemeManager::shapeToSlug(CorpsIconShape shape) noexcept
{
    return (shape == CorpsIconShape::Ring) ? "ring" : "lantern";
}

juce::Colour CorpsThemeManager::contrastingInkFor(juce::Colour fillColour) noexcept
{
    // Relative luminance check guarantees crisp dark #101317 text on White, Yellow, Green, Orange, etc.
    const float r = fillColour.getFloatRed();
    const float g = fillColour.getFloatGreen();
    const float b = fillColour.getFloatBlue();
    const float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    return (lum >= 0.40f) ? juce::Colour(0xFF101317) : juce::Colour(0xFFE8EDF2);
}

void CorpsThemeManager::applyPalette(CorpsId id) noexcept
{
    const auto& spec = getSpec(id);
    const juce::Colour primary(spec.primaryHex);
    const juce::Colour secondary(spec.secondaryHex);
    const juce::Colour deepTint(spec.deepTintHex);

    // Fixed Astigmatism-Safe Studio Dark Matte Charcoal Chassis (#101317 / #161B22 / #1E242D)
    PixelPalette::bgCanvas      = juce::Colour(0xFF101317);
    PixelPalette::bgHudBar      = juce::Colour(0xFF161B22);
    PixelPalette::bgSubBar      = juce::Colour(0xFF14181F);
    PixelPalette::panelBody     = juce::Colour(0xFF161B22).interpolatedWith(deepTint, 0.22f);
    PixelPalette::panelBodyOff  = juce::Colour(0xFF12161C);
    PixelPalette::panelWell     = juce::Colour(0xFF101317);
    PixelPalette::outlineDark   = juce::Colour(0xFF1E242D).interpolatedWith(deepTint, 0.35f);
    PixelPalette::bevelLight    = juce::Colour(0xFF28303C).interpolatedWith(primary, 0.22f);
    PixelPalette::bevelShadow   = juce::Colour(0xFF090B0E);

    // Fixed Crisp 1-Meter Readable Off-White Typography (#E8EDF2)
    PixelPalette::textPrimary   = juce::Colour(0xFFE8EDF2);
    PixelPalette::textSecondary = juce::Colour(0xFFB8C4D0);
    PixelPalette::textMuted     = juce::Colour(0xFF8A97A6);
    PixelPalette::textDarkInk   = juce::Colour(0xFF101317);
    PixelPalette::textShadow    = juce::Colour(0xFF1E242D);

    // Warm secondary accent harmonized with active Corps
    const juce::Colour warmSecondary = (id == CorpsId::Yellow || id == CorpsId::White)
        ? secondary
        : secondary.interpolatedWith(juce::Colour(0xFFF4D03F), 0.45f);
    PixelPalette::textGold      = warmSecondary;
    PixelPalette::learnGold     = juce::Colour(0xFFFFCF8B);

    // Corps Dynamic Accents across BOARD, CHAIN, Inspector, Header, Knobs, LEDs, Cables & Scenes!
    PixelPalette::corpsDeepTint = deepTint;
    PixelPalette::emeraldWill   = primary;
    PixelPalette::emeraldRing   = secondary;
    PixelPalette::emeraldMint   = secondary;
    PixelPalette::hopeBlue      = secondary;

    PixelPalette::inputCyan     = secondary;
    PixelPalette::compSkyBlue   = secondary;
    PixelPalette::pogViolet     = secondary;
    PixelPalette::wahLime       = primary;
    PixelPalette::fusionRoyal   = secondary;
    PixelPalette::ts8Emerald    = primary;
    PixelPalette::ts8Glow       = secondary;
    PixelPalette::bbGold        = warmSecondary;
    PixelPalette::ampCrimson    = primary;
    PixelPalette::modMagenta    = secondary;
    PixelPalette::modCyan       = secondary;
    PixelPalette::delayTeal     = primary;
    PixelPalette::delayNeon     = secondary;
    PixelPalette::reverbIndigo  = primary;
    PixelPalette::reverbStar    = secondary;
    PixelPalette::padGold       = warmSecondary;
    PixelPalette::outputEmerald = primary;

    LanternUI::mint     = primary;
    LanternUI::hover    = secondary;
    LanternUI::deepTint = deepTint;
    LanternUI::gold     = warmSecondary;
    LanternUI::line     = PixelPalette::outlineDark.brighter(0.10f);
    LanternUI::muted    = PixelPalette::textMuted;
}

void CorpsThemeManager::setVisualConfig(const CorpsVisualConfig& cfg,
                                        juce::TopLevelWindow* topWindow,
                                        bool syncShortcuts)
{
    currentConfig = cfg;
    applyPalette(currentConfig.themeCorps);
    loadCorpsIconsIfNeeded(currentConfig.themeCorps);
    loadCorpsIconsIfNeeded(currentConfig.effectiveIconCorps());
    if (topWindow != nullptr)
        applyWindowAndTaskbarIcon(topWindow);
    updateShortcutLinks(syncShortcuts, nullptr);
}

juce::File CorpsThemeManager::locateCorpsAssetsDirectory()
{
    auto dir = AssetLibrary::getRootDirectory().getChildFile("Assets").getChildFile("Corps");
    if (dir.isDirectory())
        return dir;

    auto probe = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    for (int depth = 0; depth < 4; ++depth)
    {
        auto candidate = probe.getChildFile("Assets").getChildFile("Corps");
        if (candidate.isDirectory())
            return candidate;
        probe = probe.getParentDirectory();
    }
    return dir;
}

juce::Image CorpsThemeManager::downscaleSquare(const juce::Image& src, int side)
{
    juce::Image out(juce::Image::ARGB, side, side, true);
    if (!src.isValid())
        return out;
    juce::Graphics g(out);
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.drawImageWithin(src, 0, 0, side, side, juce::RectanglePlacement::centred, false);
    return out;
}

juce::Image CorpsThemeManager::makeFallbackVectorIcon(CorpsId id, CorpsIconShape shape, int side)
{
    juce::Image img(juce::Image::ARGB, side, side, true);
    juce::Graphics g(img);
    const auto& spec = getSpec(id);
    const juce::Colour prim(spec.primaryHex);
    const juce::Colour sec(spec.secondaryHex);
    const juce::Colour deep(spec.deepTintHex);
    const float s = static_cast<float>(side);
    const float cx = s * 0.5f, cy = s * 0.5f;

    if (shape == CorpsIconShape::Ring)
    {
        g.setColour(deep);
        g.fillEllipse(s * 0.14f, s * 0.14f, s * 0.72f, s * 0.72f);
        g.setColour(prim);
        g.drawEllipse(s * 0.16f, s * 0.16f, s * 0.68f, s * 0.68f, s * 0.11f);
        g.setColour(sec);
        g.drawEllipse(s * 0.30f, s * 0.30f, s * 0.40f, s * 0.40f, s * 0.06f);
    }
    else
    {
        g.setColour(deep);
        g.fillRoundedRectangle(s * 0.24f, s * 0.18f, s * 0.52f, s * 0.64f, s * 0.12f);
        g.setColour(prim);
        g.fillRoundedRectangle(s * 0.22f, s * 0.16f, s * 0.56f, s * 0.10f, s * 0.04f);
        g.fillRoundedRectangle(s * 0.22f, s * 0.74f, s * 0.56f, s * 0.10f, s * 0.04f);
        g.drawEllipse(cx - s * 0.20f, cy - s * 0.20f, s * 0.40f, s * 0.40f, s * 0.07f);
        g.setColour(sec);
        g.fillEllipse(cx - s * 0.11f, cy - s * 0.11f, s * 0.22f, s * 0.22f);
    }
    return img;
}

juce::Image CorpsThemeManager::cleanAndNormalizeArtwork(const juce::Image& rawSlice, int targetSide)
{
    if (!rawSlice.isValid() || rawSlice.getWidth() < 8 || rawSlice.getHeight() < 8)
        return {};

    // 1. Pre-scale high-res artwork slice to a crisp working resolution (~420 px max dimension)
    //    so BFS exterior flood-fill completes in ~1.5 ms with 1.6x supersampling for 256x256!
    constexpr int kWorkMax = 420;
    const int srcW = rawSlice.getWidth();
    const int srcH = rawSlice.getHeight();
    const double scale = std::min(1.0, static_cast<double>(kWorkMax) / static_cast<double>(std::max(srcW, srcH)));
    const int w = std::max(16, juce::roundToInt(srcW * scale));
    const int h = std::max(16, juce::roundToInt(srcH * scale));

    juce::Image work(juce::Image::ARGB, w, h, true);
    {
        juce::Graphics g(work);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImage(rawSlice, 0, 0, w, h, 0, 0, srcW, srcH);
    }

    {
        juce::Image::BitmapData bmp(work, juce::Image::BitmapData::readWrite);

        // Check if corners already carry true PNG alpha transparency
        const bool alreadyTransparent =
            bmp.getPixelColour(0, 0).getAlpha() < 20 &&
            bmp.getPixelColour(w - 1, 0).getAlpha() < 20 &&
            bmp.getPixelColour(0, h - 1).getAlpha() < 20 &&
            bmp.getPixelColour(w - 1, h - 1).getAlpha() < 20;

        if (!alreadyTransparent)
        {
            const int total = w * h;
            std::vector<juce::uint8> visited(static_cast<size_t>(total), 0);
            std::vector<int> queue;
            queue.reserve(static_cast<size_t>(total / 2));

            auto isExteriorBgWhite = [&](int px, int py) noexcept -> bool
            {
                const juce::Colour c = bmp.getPixelColour(px, py);
                if (c.getAlpha() < 16) return true;
                const int r = c.getRed(), gg = c.getGreen(), b = c.getBlue();
                const int minC = std::min(r, std::min(gg, b));
                const int maxC = std::max(r, std::max(gg, b));
                return (minC >= 235) && ((maxC - minC) <= 22);
            };

            auto trySeed = [&](int sx, int sy)
            {
                const int idx = sy * w + sx;
                if (!visited[static_cast<size_t>(idx)] && isExteriorBgWhite(sx, sy))
                {
                    visited[static_cast<size_t>(idx)] = 1;
                    queue.push_back(idx);
                }
            };

            // Seed ONLY from the 4 exterior edges — interior lens/emblem white glow is NEVER reached!
            for (int x = 0; x < w; ++x) { trySeed(x, 0); trySeed(x, h - 1); }
            for (int y = 0; y < h; ++y) { trySeed(0, y); trySeed(w - 1, y); }

            size_t head = 0;
            while (head < queue.size())
            {
                const int cur = queue[head++];
                const int cx = cur % w;
                const int cy = cur / w;
                bmp.setPixelColour(cx, cy, juce::Colours::transparentBlack);

                if (cx > 0)     trySeed(cx - 1, cy);
                if (cx + 1 < w) trySeed(cx + 1, cy);
                if (cy > 0)     trySeed(cx, cy - 1);
                if (cy + 1 < h) trySeed(cx, cy + 1);
            }

            // Soft 2-pixel exterior boundary feather + white-halo color decontamination
            for (int pass = 0; pass < 2; ++pass)
            {
                const juce::uint8 prevMark = static_cast<juce::uint8>(pass + 1);
                const juce::uint8 nextMark = static_cast<juce::uint8>(pass + 2);
                for (int y = 1; y + 1 < h; ++y)
                {
                    for (int x = 1; x + 1 < w; ++x)
                    {
                        const int idx = y * w + x;
                        if (visited[static_cast<size_t>(idx)] != 0)
                            continue;
                        const bool touchesBg =
                            visited[static_cast<size_t>(idx - 1)] == prevMark ||
                            visited[static_cast<size_t>(idx + 1)] == prevMark ||
                            visited[static_cast<size_t>(idx - w)] == prevMark ||
                            visited[static_cast<size_t>(idx + w)] == prevMark;
                        if (!touchesBg)
                            continue;

                        visited[static_cast<size_t>(idx)] = nextMark;
                        const juce::Colour c = bmp.getPixelColour(x, y);
                        const int r = c.getRed(), gg = c.getGreen(), b = c.getBlue();
                        const int minC = std::min(r, std::min(gg, b));
                        const int maxC = std::max(r, std::max(gg, b));
                        const int sat  = maxC - minC;
                        if (minC >= 195 && sat <= 46)
                        {
                            const float darkFactor = std::clamp((244.0f - static_cast<float>(minC)) / 48.0f
                                                              + static_cast<float>(sat) / 56.0f, 0.0f, 1.0f);
                            if (darkFactor <= 0.02f)
                            {
                                bmp.setPixelColour(x, y, juce::Colours::transparentBlack);
                            }
                            else
                            {
                                // Un-matte white background from semi-transparent anti-aliased edge pixel
                                const float invA = 1.0f / std::max(0.12f, darkFactor);
                                const float bgW  = 255.0f * (1.0f - darkFactor);
                                const auto unmat = [&](int ch) -> juce::uint8
                                {
                                    return static_cast<juce::uint8>(std::clamp(juce::roundToInt((static_cast<float>(ch) - bgW) * invA), 0, 255));
                                };
                                bmp.setPixelColour(x, y, juce::Colour(unmat(r), unmat(gg), unmat(b),
                                                                      static_cast<juce::uint8>(juce::roundToInt(darkFactor * 255.0f))));
                            }
                        }
                    }
                }
            }
        }
    }

    // 2. Trim tight non-transparent bounding box & center cleanly in targetSide x targetSide square
    int minX = w, minY = h, maxX = -1, maxY = -1;
    {
        const juce::Image::BitmapData bmp(work, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                if (bmp.getPixelColour(x, y).getAlpha() > 14)
                {
                    if (x < minX) minX = x;
                    if (x > maxX) maxX = x;
                    if (y < minY) minY = y;
                    if (y > maxY) maxY = y;
                }
            }
        }
    }

    if (maxX < minX || maxY < minY)
        return {};

    const juce::Rectangle<int> crop(minX, minY, maxX - minX + 1, maxY - minY + 1);
    const juce::Image trimmed = work.getClippedImage(crop);

    juce::Image out(juce::Image::ARGB, targetSide, targetSide, true);
    {
        juce::Graphics g(out);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        const int pad = std::max(2, juce::roundToInt(targetSide * 0.04f));
        g.drawImageWithin(trimmed, pad, pad, targetSide - pad * 2, targetSide - pad * 2,
                          juce::RectanglePlacement::centred, false);
    }
    return out;
}

void CorpsThemeManager::loadCorpsIconsIfNeeded(CorpsId id)
{
    const int idx = std::clamp(static_cast<int>(id), 0, kNumCorps - 1);
    auto& slot = iconCache[static_cast<size_t>(idx)];
    if (slot.loaded)
        return;
    slot.loaded = true;

    const auto corpsDir = locateCorpsAssetsDirectory();
    const juce::String slug(getSpec(id).slug);

    const auto indivLantern = corpsDir.getChildFile("lantern_" + slug + ".png");
    const auto indivRing    = corpsDir.getChildFile("ring_" + slug + ".png");

    if (indivLantern.existsAsFile())
        slot.lantern256 = cleanAndNormalizeArtwork(juce::ImageFileFormat::loadFrom(indivLantern), 256);
    if (indivRing.existsAsFile())
        slot.ring256 = cleanAndNormalizeArtwork(juce::ImageFileFormat::loadFrom(indivRing), 256);

    if (!slot.lantern256.isValid() || !slot.ring256.isValid())
    {
        const auto combinedFile = corpsDir.getChildFile(slug + ".png");
        if (combinedFile.existsAsFile())
        {
            const juce::Image combined = juce::ImageFileFormat::loadFrom(combinedFile);
            if (combined.isValid() && combined.getWidth() >= 16 && combined.getHeight() >= 16)
            {
                const int midX = combined.getWidth() / 2;
                if (!slot.lantern256.isValid())
                    slot.lantern256 = cleanAndNormalizeArtwork(
                        combined.getClippedImage({ 0, 0, midX, combined.getHeight() }), 256);
                if (!slot.ring256.isValid())
                    slot.ring256 = cleanAndNormalizeArtwork(
                        combined.getClippedImage({ midX, 0, combined.getWidth() - midX, combined.getHeight() }), 256);
            }
        }
    }

    if (!slot.lantern256.isValid())
        slot.lantern256 = makeFallbackVectorIcon(id, CorpsIconShape::Lantern, 256);
    if (!slot.ring256.isValid())
        slot.ring256 = makeFallbackVectorIcon(id, CorpsIconShape::Ring, 256);

    slot.lantern64 = downscaleSquare(slot.lantern256, 64);
    slot.lantern36 = downscaleSquare(slot.lantern256, 36);
    slot.ring64    = downscaleSquare(slot.ring256, 64);
    slot.ring36    = downscaleSquare(slot.ring256, 36);
}

void CorpsThemeManager::ensureAllIconsLoaded()
{
    for (int i = 0; i < kNumCorps; ++i)
        loadCorpsIconsIfNeeded(static_cast<CorpsId>(i));
}

const juce::Image& CorpsThemeManager::getIcon256(CorpsId id, CorpsIconShape shape)
{
    loadCorpsIconsIfNeeded(id);
    const auto& slot = iconCache[static_cast<size_t>(std::clamp(static_cast<int>(id), 0, kNumCorps - 1))];
    return (shape == CorpsIconShape::Ring) ? slot.ring256 : slot.lantern256;
}

const juce::Image& CorpsThemeManager::getIcon64(CorpsId id, CorpsIconShape shape)
{
    loadCorpsIconsIfNeeded(id);
    const auto& slot = iconCache[static_cast<size_t>(std::clamp(static_cast<int>(id), 0, kNumCorps - 1))];
    return (shape == CorpsIconShape::Ring) ? slot.ring64 : slot.lantern64;
}

const juce::Image& CorpsThemeManager::getIcon36(CorpsId id, CorpsIconShape shape)
{
    loadCorpsIconsIfNeeded(id);
    const auto& slot = iconCache[static_cast<size_t>(std::clamp(static_cast<int>(id), 0, kNumCorps - 1))];
    return (shape == CorpsIconShape::Ring) ? slot.ring36 : slot.lantern36;
}

const juce::Image& CorpsThemeManager::getActiveHeaderIcon36()
{
    return getIcon36(currentConfig.effectiveIconCorps(), currentConfig.iconShape);
}

const juce::Image& CorpsThemeManager::getActiveIcon256()
{
    return getIcon256(currentConfig.effectiveIconCorps(), currentConfig.iconShape);
}

const juce::Image& CorpsThemeManager::getActiveIcon64()
{
    return getIcon64(currentConfig.effectiveIconCorps(), currentConfig.iconShape);
}

void CorpsThemeManager::applyWindowAndTaskbarIcon(juce::TopLevelWindow* topWindow)
{
    const auto& img256 = getActiveIcon256();
    if (!img256.isValid())
        return;

    if (auto* docWin = dynamic_cast<juce::DocumentWindow*>(topWindow))
        docWin->setIcon(img256);

#if JUCE_WINDOWS
    if (topWindow == nullptr || topWindow->getPeer() == nullptr)
        return;

    HWND hwnd = static_cast<HWND>(topWindow->getPeer()->getNativeHandle());
    if (hwnd == nullptr || !IsWindow(hwnd))
        return;

    HICON newBig   = createWin32AlphaIcon(img256, 256);
    HICON newSmall = createWin32AlphaIcon(img256, 32);

    if (newBig != nullptr)
        SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(newBig));
    if (newSmall != nullptr)
        SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(newSmall));

    // Destroy previous HICON handles AFTER swapping so Windows never sees a dangling handle and zero GDI objects leak
    if (nativeBigIconHandle != nullptr)
        DestroyIcon(static_cast<HICON>(nativeBigIconHandle));
    if (nativeSmallIconHandle != nullptr)
        DestroyIcon(static_cast<HICON>(nativeSmallIconHandle));

    nativeBigIconHandle   = newBig;
    nativeSmallIconHandle = newSmall;
#endif
}

bool CorpsThemeManager::exportShortcutIco(CorpsId corps, CorpsIconShape shape, juce::File& outFile)
{
    const auto& src256 = getIcon256(corps, shape);
    if (!src256.isValid())
        return false;

    const auto rootDir = AssetLibrary::getRootDirectory();
    const juce::String fileName = "RigDosLanterna_"
                                + juce::String(corpsToSlug(corps))
                                + "_"
                                + juce::String(shapeToSlug(shape))
                                + ".ico";
    outFile = rootDir.getChildFile("Assets/Icons").getChildFile(fileName);
    if (outFile.getParentDirectory().createDirectory().failed())
        return false;

    static constexpr int kSizes[5] = { 16, 32, 48, 64, 256 };
    std::array<juce::MemoryBlock, 5> pngStreams;
    juce::PNGImageFormat pngFmt;

    for (size_t i = 0; i < 5; ++i)
    {
        const juce::Image frame = (kSizes[i] == 256) ? src256 : downscaleSquare(src256, kSizes[i]);
        juce::MemoryOutputStream mos(pngStreams[i], false);
        if (!pngFmt.writeImageToStream(frame, mos))
            return false;
    }

    juce::MemoryBlock icoData;
    juce::MemoryOutputStream out(icoData, false);

    // ICONDIR header (6 bytes, little-endian)
    out.writeShort(0); // reserved
    out.writeShort(1); // type = 1 (ICO)
    out.writeShort(5); // count = 5 sizes

    juce::uint32 dataOffset = 6u + 5u * 16u;
    for (size_t i = 0; i < 5; ++i)
    {
        const int sz = kSizes[i];
        const auto bytes = static_cast<juce::uint32>(pngStreams[i].getSize());
        out.writeByte(static_cast<char>(sz == 256 ? 0 : sz)); // width (0 = 256)
        out.writeByte(static_cast<char>(sz == 256 ? 0 : sz)); // height (0 = 256)
        out.writeByte(0);                                     // colorCount
        out.writeByte(0);                                     // reserved
        out.writeShort(1);                                    // planes
        out.writeShort(32);                                   // bitCount
        out.writeInt(static_cast<int>(bytes));                // bytesInRes
        out.writeInt(static_cast<int>(dataOffset));           // imageOffset
        dataOffset += bytes;
    }

    for (size_t i = 0; i < 5; ++i)
        out.write(pngStreams[i].getData(), pngStreams[i].getSize());

    out.flush(); // Trim unused stream capacity before comparing or saving the ICO.
    juce::MemoryBlock existing;
    if (outFile.getSize() == static_cast<juce::int64>(icoData.getSize())
        && outFile.loadFileAsData(existing) && existing == icoData)
        return true;

    return outFile.replaceWithData(icoData.getData(), icoData.getSize());
}

bool CorpsThemeManager::syncExecutableIcon(const CorpsVisualConfig& cfg)
{
#if JUCE_WINDOWS
    const auto exe = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    if (!exe.getFileName().equalsIgnoreCase("LanternRig.exe")) return false;
    const auto module = GetModuleHandleW(nullptr);
    const auto* base = reinterpret_cast<const BYTE*>(module);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    // Changing a signed image would invalidate Authenticode.
    if (nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_SECURITY].Size) return false;

    juce::File ico;
    juce::MemoryBlock bytes;
    if (!exportShortcutIco(cfg.effectiveIconCorps(),cfg.iconShape,ico) || !ico.loadFileAsData(bytes))
        return false;
    constexpr int count = 5;
    constexpr WORD language = 0x409;
    const auto* data = static_cast<const BYTE*>(bytes.getData());
    if (bytes.getSize() < 6+16*count || std::memcmp(data,"\0\0\1\0\5\0",6)) return false;
    // JUCE generates two named groups. Both can share the same five PNG frames.
    const wchar_t* groups[] = { L"IDI_ICON1", L"IDI_ICON2" };
    BYTE group[6+14*count] {};
    std::memcpy(group,data,6);
    DWORD sizes[count]{}, offsets[count]{};
    for (int i=0; i<count; ++i)
    {
        const auto* entry = data+6+i*16;
        std::memcpy(&sizes[i],entry+8,4);
        std::memcpy(&offsets[i],entry+12,4);
        if (!sizes[i] || size_t(offsets[i])+sizes[i]>bytes.getSize()) return false;
        std::memcpy(group+6+i*14,entry,12);
        group[6+i*14+12] = BYTE(i+1);
    }
    auto matches = [&](HMODULE image)
    {
        auto same = [image](LPCWSTR type,LPCWSTR name,const void* expected,DWORD length)
        {
            auto res = FindResourceExW(image,type,name,0x409);
            if (!res || SizeofResource(image,res)!=length) return false;
            const auto* raw = LockResource(LoadResource(image,res));
            return raw && !std::memcmp(raw,expected,length);
        };
        for (auto name : groups)
            if (!same(MAKEINTRESOURCEW(14),name,group,sizeof(group))) return false;
        for (int i=0; i<count; ++i)
            if (!same(MAKEINTRESOURCEW(3),MAKEINTRESOURCEW(i+1),data+offsets[i],sizes[i])) return false;
        return true;
    };
    if (matches(module)) return true;
    for (auto name : groups)
        if (!FindResourceExW(module,MAKEINTRESOURCEW(14),name,language)) return false;

    // Prepare and verify a sibling temporary file before releasing the running image.
    const auto folder = exe.getParentDirectory();
    const auto token = juce::Uuid().toString();
    const auto temp = folder.getChildFile(".lantern-" + token + ".tmp");
    if (!CopyFileW(exe.getFullPathName().toWideCharPointer(),temp.getFullPathName().toWideCharPointer(),TRUE))
        return false;
    auto fail = [&] { temp.deleteFile(); return false; };
    auto update = BeginUpdateResourceW(temp.getFullPathName().toWideCharPointer(),FALSE);
    if (!update) return fail();
    bool ok = true;
    for (int i=0; i<count; ++i)
        ok = ok && UpdateResourceW(update,MAKEINTRESOURCEW(3),MAKEINTRESOURCEW(i+1),language,
                                   const_cast<BYTE*>(data+offsets[i]),sizes[i]);
    for (auto name : groups)
        ok = ok && UpdateResourceW(update,MAKEINTRESOURCEW(14),name,language,group,sizeof(group));
    if (!EndUpdateResourceW(update,!ok) || !ok) return fail();
    auto check = LoadLibraryExW(temp.getFullPathName().toWideCharPointer(),nullptr,
                               LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!check) return fail();
    ok = matches(check) && FindResourceW(check,MAKEINTRESOURCEW(1),MAKEINTRESOURCEW(16));
    FreeLibrary(check);
    if (!ok) return fail();

    // Windows holds the image until process exit. Use the system PowerShell only
    // for the deferred replacement. Paths are never interpolated into the command.
    wchar_t systemDir[MAX_PATH]{};
    if (!GetSystemDirectoryW(systemDir,MAX_PATH)) return fail();
    const auto shell = juce::File(juce::String(systemDir)).getChildFile("WindowsPowerShell/v1.0/powershell.exe");
    const auto script = juce::String("$ErrorActionPreference='Stop';$owner=")
        + juce::String(int(GetCurrentProcessId())) + ";$tmp='.lantern-" + token + ".tmp';"
        + "$stamp=" + juce::String(exe.getLastModificationTime().toMilliseconds()) + ";"
        + R"ps($dir=[Environment]::CurrentDirectory;
            $src=[IO.Path]::Combine($dir,$tmp);
            $dst=[IO.Path]::Combine($dir,'LanternRig.exe');
            try {
                $p=Get-Process -Id $owner -ErrorAction SilentlyContinue;
                if ($p -and !$p.WaitForExit(15000)) { return };
                if ([DateTimeOffset]::new([IO.File]::GetLastWriteTimeUtc($dst)).ToUnixTimeMilliseconds() -ne $stamp) { return };
                $backup=$src+'.bak';
                [IO.File]::Replace($src,$dst,$backup);
                [IO.File]::Delete($backup);
                $decl='[System.Runtime.InteropServices.DllImport(@shell32.dll@,CharSet=System.Runtime.InteropServices.CharSet.Unicode,ExactSpelling=true)] public static extern void SHChangeNotify(int e,uint f,string p,System.IntPtr q);';
                Add-Type -Namespace LanternRig -Name Shell -MemberDefinition ($decl.Replace('@',[string][char]34));
                [LanternRig.Shell]::SHChangeNotify(0x08000000,0x1000,$null,[IntPtr]::Zero);
                [LanternRig.Shell]::SHChangeNotify(0x2000,0x1005,$dst,[IntPtr]::Zero)
            } finally { if ([IO.File]::Exists($src)) { [IO.File]::Delete($src) } })ps";
    std::wstring cmd = (shell.getFullPathName().quoted() + " -NoProfile -NonInteractive -Command \"" + script + "\"").toWideCharPointer();
    STARTUPINFOW start {};
    start.cb=sizeof(start);
    PROCESS_INFORMATION child {};
    if (!CreateProcessW(shell.getFullPathName().toWideCharPointer(),cmd.data(),nullptr,nullptr,FALSE,
                        CREATE_NO_WINDOW,nullptr,folder.getFullPathName().toWideCharPointer(),&start,&child))
        return fail();
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return true;
#else
    juce::ignoreUnused(cfg);
    return false;
#endif
}

bool CorpsThemeManager::updateShortcutLinks(bool createIfMissing, juce::String* outSummary)
{
#if JUCE_WINDOWS
    const auto desktopDir = juce::File::getSpecialLocation(juce::File::userDesktopDirectory);
    const auto rootDir    = AssetLibrary::getRootDirectory();
    const auto desktopLnk = desktopDir.getChildFile("Rig Dos Lanterna.lnk");
    const auto appLnk     = rootDir.getChildFile("Shortcuts/Rig Dos Lanterna.lnk");

    const bool wantDesktop = createIfMissing || desktopLnk.existsAsFile();
    const bool wantApp     = createIfMissing || appLnk.existsAsFile();
    if (!wantDesktop && !wantApp)
        return false;

    juce::File icoFile;
    if (!exportShortcutIco(currentConfig.effectiveIconCorps(), currentConfig.iconShape, icoFile) || !icoFile.existsAsFile())
        return false;

    const auto exeFile = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    if (!exeFile.existsAsFile())
        return false;

    bool okDesktop = false;
    bool okApp     = false;
    if (wantDesktop && desktopDir.isDirectory())
        okDesktop = writeWindowsShortcutLnk(desktopLnk, exeFile, icoFile);
    if (wantApp && appLnk.getParentDirectory().createDirectory().wasOk())
        okApp = writeWindowsShortcutLnk(appLnk, exeFile, icoFile);

    if (outSummary != nullptr)
    {
        if (okDesktop && okApp)
            *outSummary = juce::String::fromUTF8("\xE2\x9C\x93 Atalhos (Desktop + Pasta) atualizados com ") + icoFile.getFileName();
        else if (okDesktop)
            *outSummary = juce::String::fromUTF8("\xE2\x9C\x93 Atalho no Desktop atualizado com ") + icoFile.getFileName();
        else if (okApp)
            *outSummary = juce::String::fromUTF8("\xE2\x9C\x93 Atalho na pasta atualizado com ") + icoFile.getFileName();
        else
            *outSummary = juce::String::fromUTF8("\xE2\x9C\x93 .ICO salvo em ") + icoFile.getFileName();
    }

    return okDesktop || okApp;
#else
    juce::ignoreUnused(createIfMissing, outSummary);
    return false;
#endif
}

} // namespace worship
