#include "UI/PixelArtAssets.h"
#include "BinaryData.h"
#include <algorithm>
#include <cmath>

namespace worship
{

namespace
{
inline int snap2(int v) noexcept { return (v / 2) * 2; }
}

PixelArtAssets::PixelArtAssets()
{
    // Cache HD-2D Ultra-Legible Typefaces ONCE at startup (ZERO allocations in paint!)
    if constexpr (BinaryData::AtkinsonHyperlegibleRegular_ttfSize > 0)
        regularTypeface = juce::Typeface::createSystemTypefaceFor(
            BinaryData::AtkinsonHyperlegibleRegular_ttf,
            static_cast<size_t>(BinaryData::AtkinsonHyperlegibleRegular_ttfSize));

    if constexpr (BinaryData::AtkinsonHyperlegibleBold_ttfSize > 0)
        boldTypeface = juce::Typeface::createSystemTypefaceFor(
            BinaryData::AtkinsonHyperlegibleBold_ttf,
            static_cast<size_t>(BinaryData::AtkinsonHyperlegibleBold_ttfSize));

    if constexpr (BinaryData::JetBrainsMonoSemiBold_ttfSize > 0)
        monoSemiBoldTypeface = juce::Typeface::createSystemTypefaceFor(
            BinaryData::JetBrainsMonoSemiBold_ttf,
            static_cast<size_t>(BinaryData::JetBrainsMonoSemiBold_ttfSize));

    if constexpr (BinaryData::JetBrainsMonoBold_ttfSize > 0)
        monoBoldTypeface = juce::Typeface::createSystemTypefaceFor(
            BinaryData::JetBrainsMonoBold_ttf,
            static_cast<size_t>(BinaryData::JetBrainsMonoBold_ttfSize));

    buildCanvasTile();
    buildKnobAndFaderSprites();
    buildModuleEmblems();
    buildAnimatedSprites();
}

void PixelArtAssets::setTextSizeMode(int mode) noexcept
{
    textSizeMode = std::clamp(mode, 0, 2);
    static constexpr float kScales[3] = { 1.00f, 1.15f, 1.30f };
    textScale = kScales[textSizeMode];
}

const char* PixelArtAssets::getTextSizeBadge(int mode) noexcept
{
    switch (std::clamp(mode, 0, 2))
    {
        case 1:  return "A+";
        case 2:  return "A++";
        default: return "A";
    }
}

juce::Font PixelArtAssets::makeFont(float heightPx, bool bold) const
{
    const float scaled = std::max(11.0f, heightPx * textScale);
    auto tf = (bold && boldTypeface != nullptr) ? boldTypeface : regularTypeface;
    if (tf != nullptr)
        return juce::Font(juce::FontOptions(tf).withHeight(scaled)).withExtraKerningFactor(0.03f);

    // Clean high-legibility system fallback (NEVER cramped pixel fonts)
    return juce::Font(juce::FontOptions("Segoe UI", scaled, bold ? juce::Font::bold : juce::Font::plain))
        .withExtraKerningFactor(0.03f);
}

juce::Font PixelArtAssets::makeMonoFont(float heightPx, bool bold) const
{
    const float scaled = std::max(11.0f, heightPx * textScale);
    auto tf = (bold && monoBoldTypeface != nullptr) ? monoBoldTypeface : monoSemiBoldTypeface;
    if (tf != nullptr)
        return juce::Font(juce::FontOptions(tf).withHeight(scaled)).withExtraKerningFactor(0.02f);

    return juce::Font(juce::FontOptions("Consolas", scaled, juce::Font::bold))
        .withExtraKerningFactor(0.02f);
}

juce::Image PixelArtAssets::buildFromAsciiArt(const char* const* rows,
                                              int width, int height,
                                              const std::array<juce::Colour, 128>& palette)
{
    juce::Image img(juce::Image::ARGB, width, height, true);
    for (int y = 0; y < height; ++y)
    {
        const char* row = rows[y];
        for (int x = 0; x < width && row[x] != '\0'; ++x)
        {
            const unsigned char ch = static_cast<unsigned char>(row[x]);
            if (ch == '.' || ch == ' ' || ch >= 128)
                continue;
            const auto col = palette[ch];
            if (col.getAlpha() > 0)
                img.setPixelAt(x, y, col);
        }
    }
    return img;
}

void PixelArtAssets::buildCanvasTile()
{
    // 128x128 Deep Cosmic Oa Obsidian Starfield + Faint Emerald Hex/Sector Grid (blitted 2x = 256x256 tile)
    constexpr int kSz = 128;
    canvasTile = juce::Image(juce::Image::RGB, kSz, kSz, false);
    juce::Graphics g(canvasTile);
    g.fillAll(PixelPalette::bgCanvas);

    // Subtle geometric emerald hex / Oa sector lattice (#0F241D — zero clutter behind text!)
    const juce::Colour hexCol(0xFF0E211A);
    const juce::Colour nodeCol(0xFF163529);
    for (int y = 0; y < kSz; ++y)
    {
        for (int x = 0; x < kSz; ++x)
        {
            // Repeating 32x24 pixel hex honeycomb lattice
            const int row = y / 12;
            const int lx  = (x + ((row & 1) ? 16 : 0)) % 32;
            const int ly  = y % 12;
            const bool isHoriz = (ly == 0 && lx >= 6 && lx <= 20);
            const bool isDiagL = (lx < 6 && (ly == lx * 2 || ly == 11 - lx * 2));
            const bool isDiagR = (lx > 20 && lx < 26 && (ly == (lx - 20) * 2 || ly == 11 - (lx - 20) * 2));
            if (isHoriz || isDiagL || isDiagR)
                canvasTile.setPixelAt(x, y, hexCol);
            if (ly == 0 && (lx == 6 || lx == 20))
                canvasTile.setPixelAt(x, y, nodeCol);
        }
    }

    // Deterministic calm deep-space Oa starfield (soft emerald, hope-blue, and solar-gold specks)
    struct Star { int x, y; uint32_t argb; bool cross; };
    static constexpr Star kStars[] = {
        {  9,  11, 0xFF1F543F, false }, { 27,  5, 0xFF287356, false }, { 45, 22, 0xFF1A4234, false },
        { 71,  14, 0xFF34D399, true  }, { 99,  8, 0xFF245E48, false }, {118, 25, 0xFF2E7A5D, false },
        { 14,  43, 0xFF215241, false }, { 38, 57, 0xFF38BDF8, false }, { 62, 41, 0xFF1B4535, false },
        { 89,  52, 0xFFCA8A04, false }, {111, 46, 0xFF225B45, false }, { 21, 77, 0xFF4ADE80, true  },
        { 53,  71, 0xFF1F4E3C, false }, { 79, 84, 0xFF2A6C52, false }, {105, 74, 0xFF38BDF8, false },
        {  7, 106, 0xFF205440, false }, { 33,115, 0xFF1B4234, false }, { 66,102, 0xFF34D399, false },
        { 91, 118, 0xFF20513E, false }, {121,109, 0xFFEAB308, false }
    };

    for (const auto& s : kStars)
    {
        const juce::Colour c(s.argb);
        canvasTile.setPixelAt(s.x, s.y, c);
        if (s.cross)
        {
            const auto glow = PixelPalette::bgCanvas.interpolatedWith(c, 0.42f);
            if (s.x > 0)       canvasTile.setPixelAt(s.x - 1, s.y, glow);
            if (s.x < kSz - 1) canvasTile.setPixelAt(s.x + 1, s.y, glow);
            if (s.y > 0)       canvasTile.setPixelAt(s.x, s.y - 1, glow);
            if (s.y < kSz - 1) canvasTile.setPixelAt(s.x, s.y + 1, glow);
        }
    }
}

void PixelArtAssets::buildKnobAndFaderSprites()
{
    // 18x18 Dark Titanium / Emerald Metallic Power-Ring Knob (blitted 2x = 36x36)
    constexpr int kK = 18;
    knobSprite = juce::Image(juce::Image::ARGB, kK, kK, true);
    const float cx = 8.5f;
    const float cy = 8.5f;

    const juce::Colour kOut    (0xFF050A08); // crisp obsidian pixel outline
    const juce::Colour kRimHi  (0xFF6EE7B7); // top-left emerald-titanium specular rim
    const juce::Colour kRimMid (0xFF255946); // emerald-titanium mid rim
    const juce::Colour kRimLo  (0xFF0E221B); // lower-right rim shadow
    const juce::Colour kCapHi  (0xFF2E5C4A); // top-left face highlight
    const juce::Colour kCapMid (0xFF173026); // dark emerald titanium core
    const juce::Colour kCapLo  (0xFF0C1A14); // bottom-right face shadow
    const juce::Colour kSpec   (0xFFD1FAE5); // crisp 16-bit emerald-white specular glint

    for (int y = 0; y < kK; ++y)
    {
        for (int x = 0; x < kK; ++x)
        {
            const float dx = static_cast<float>(x) - cx;
            const float dy = static_cast<float>(y) - cy;
            const float r  = std::sqrt(dx * dx + dy * dy);

            if (r > 8.6f)
                continue;

            if (r > 7.5f)
            {
                knobSprite.setPixelAt(x, y, kOut);
            }
            else if (r > 6.1f)
            {
                const float light = -(dx * 0.7f + dy * 0.7f);
                if (light > 1.8f)       knobSprite.setPixelAt(x, y, kRimHi);
                else if (light > -2.0f) knobSprite.setPixelAt(x, y, kRimMid);
                else                    knobSprite.setPixelAt(x, y, kRimLo);
            }
            else if (r > 5.3f)
            {
                knobSprite.setPixelAt(x, y, kOut);
            }
            else
            {
                const float light = -(dx * 0.65f + dy * 0.75f);
                const bool dither = ((x + y) & 1) == 0;
                if (light > 2.4f)
                    knobSprite.setPixelAt(x, y, kCapHi);
                else if (light > 0.6f)
                    knobSprite.setPixelAt(x, y, dither ? kCapHi : kCapMid);
                else if (light > -1.8f)
                    knobSprite.setPixelAt(x, y, kCapMid);
                else if (light > -3.1f)
                    knobSprite.setPixelAt(x, y, dither ? kCapMid : kCapLo);
                else
                    knobSprite.setPixelAt(x, y, kCapLo);
            }
        }
    }

    // Crisp 16-bit specular glint pixels at upper-left
    knobSprite.setPixelAt(6, 5, kSpec);
    knobSprite.setPixelAt(7, 5, kSpec);
    knobSprite.setPixelAt(5, 6, kSpec);

    // 16x10 Chunky Emerald Energy-Cell Fader Cap (drawn 2x = 32x20)
    static const char* kFaderArt[10] = {
        ".OOOOOOOOOOOOOO.",
        "OSSSSSSSSSSSSSSO",
        "OSHHHHHHHHHHHHSO",
        "OSMMMMMMMMMMMMSO",
        "OOGGGGGGGGGGGGOO",
        "OOGGGGGGGGGGGGOO",
        "OSDDDDDDDDDDDDSO",
        "OSDDDDDDDDDDDDSO",
        "OLLLLLLLLLLLLLLO",
        ".OOOOOOOOOOOOOO."
    };
    std::array<juce::Colour, 128> fp {};
    fp['O'] = juce::Colour(0xFF050A08);
    fp['S'] = juce::Colour(0xFF86EFAC);
    fp['H'] = juce::Colour(0xFF3A7D62);
    fp['M'] = juce::Colour(0xFF1F4738);
    fp['G'] = juce::Colour(0xFFEAF5EF); // Bright center grip line
    fp['D'] = juce::Colour(0xFF132C23);
    fp['L'] = juce::Colour(0xFF0A1712);
    faderCapSprite = buildFromAsciiArt(kFaderArt, 16, 10, fp);

    // 10x10 Faceted Gem LED (ON and OFF)
    static const char* kGemArt[10] = {
        "..OOOOOO..",
        ".OHHHHHHO.",
        "OHSSBBBBBO",
        "OHSBBBBBOO",
        "OHBBBBBBDO",
        "OBBBBBBDDO",
        "OBBBBBDDDO",
        "OBBBBDDDDO",
        ".ODDDDDDO.",
        "..OOOOOO.."
    };
    std::array<juce::Colour, 128> gOn {};
    gOn['O'] = juce::Colour(0xFF050A08);
    gOn['S'] = juce::Colour(0xFFFFFFFF);
    gOn['H'] = juce::Colour(0xFFD1FAE5);
    gOn['B'] = juce::Colour(0xFFA7F3D0); // Bright emerald-neutral crystal (tinted on blit!)
    gOn['D'] = juce::Colour(0xFF10B981);
    ledGemOn = buildFromAsciiArt(kGemArt, 10, 10, gOn);

    std::array<juce::Colour, 128> gOff {};
    gOff['O'] = juce::Colour(0xFF050A08);
    gOff['S'] = juce::Colour(0xFF284D3E);
    gOff['H'] = juce::Colour(0xFF1A352A);
    gOff['B'] = juce::Colour(0xFF12241D);
    gOff['D'] = juce::Colour(0xFF091410);
    ledGemOff = buildFromAsciiArt(kGemArt, 10, 10, gOff);
}

void PixelArtAssets::buildModuleEmblems()
{
    // 0. Top HUD Emerald Lantern Guitar Shield Emblem (decoded ONCE from BinaryData!)
    if constexpr (BinaryData::lantern_icon_64_pngSize > 0)
    {
        worshipEmblem = juce::ImageFileFormat::loadFrom(
            BinaryData::lantern_icon_64_png,
            static_cast<size_t>(BinaryData::lantern_icon_64_pngSize));
    }
    if (!worshipEmblem.isValid())
    {
        // Clean procedural Emerald Lantern Shield fallback (20x20)
        static const char* kFallbackLantern[20] = {
            "......OOOOOOOO......",
            "....OOGGGGGGGGOO....",
            "...OGGWWWWWWWWGGO...",
            "..OGWWDDDDDDDDWWGO..",
            ".OGWDDGGGGGGGGDDWGO.",
            ".OGWDDGWWWWWWGDDWGO.",
            ".OGWDDGDDDDDDGDDWGO.",
            ".OGWDDGDGGGGDGDDWGO.",
            ".OGWDDGDGWWGDGDDWGO.",
            ".OGWDDGDGWWGDGDDWGO.",
            ".OGWDDGDGGGGDGDDWGO.",
            ".OGWDDGDDDDDDGDDWGO.",
            ".OGWDDGWWWWWWGDDWGO.",
            ".OGWDDGGGGGGGGDDWGO.",
            "..OGWWDDDDDDDDWWGO..",
            "...OGGWWWWWWWWGGO...",
            "....OOGGGGGGGGOO....",
            "......OOOOOOOO......",
            "....................",
            "...................."
        };
        std::array<juce::Colour, 128> cp {};
        cp['O'] = juce::Colour(0xFF050A08);
        cp['G'] = juce::Colour(0xFF22C55E);
        cp['W'] = juce::Colour(0xFF86EFAC);
        cp['D'] = juce::Colour(0xFF0B291E);
        worshipEmblem = buildFromAsciiArt(kFallbackLantern, 20, 20, cp);
    }

    // 1. Input / Gate: Willpower Emerald Ring Shield (16x16 — Emerald #22C55E / #4ADE80)
    static const char* kShieldArt[16] = {
        "....OOOOOOOO....",
        "..OOWWWWWWWWOO..",
        ".OWWGGGGGGGGWWO.",
        ".OWGGWWWWWWGGWO.",
        ".OWGGWDDDDWGGWO.",
        ".OWGGWDWWDDGGWO.",
        ".OWGGWDWWDDGGWO.",
        ".OWGGWDDDDWGGWO.",
        "..OWGGDDDDGGWO..",
        "..OWGGDDDDGGWO..",
        "...OWGGDDGGWO...",
        "...OOWGGGGWOO...",
        "....OOWGGWOO....",
        ".....OOWWOO.....",
        "......OOOO......",
        "................"
    };
    std::array<juce::Colour, 128> p1 {};
    p1['O'] = juce::Colour(0xFF050A08);
    p1['W'] = juce::Colour(0xFFD1FAE5);
    p1['G'] = juce::Colour(0xFF34D399);
    p1['D'] = juce::Colour(0xFF047857);
    inputShieldIcon = buildFromAsciiArt(kShieldArt, 16, 16, p1);

    // 2. POG: Psychic Crystal / Prism (16x16 — Mystic Violet #A855F7 / #E879F9)
    static const char* kPrismArt[16] = {
        ".......OO.......",
        "......OWWO......",
        ".....OWPPWO.....",
        "....OWPPPPWO....",
        "...OWPPWWPPVO...",
        "..OWPPWWWWPPVO..",
        ".OWPPWWPPWWPPVO.",
        ".OWPPPWWWWPPDVO.",
        ".OVPPPPPPPPDDVO.",
        "..OVPPPPPPDDVO..",
        "...OVPPPPDDVO...",
        "....OVPPDDVO....",
        ".....OVDDVO.....",
        "......ODDO......",
        ".......OO.......",
        "................"
    };
    std::array<juce::Colour, 128> p2 {};
    p2['O'] = juce::Colour(0xFF0B0D17);
    p2['W'] = juce::Colour(0xFFFDF4FF);
    p2['P'] = juce::Colour(0xFFE879F9);
    p2['V'] = juce::Colour(0xFFA855F7);
    p2['D'] = juce::Colour(0xFF6B21A8);
    pogPrismIcon = buildFromAsciiArt(kPrismArt, 16, 16, p2);

    // 3. Whammy: Speedster Lightning Bolt (16x16 — Crimson Red #EF4444 & Gold #FACC15)
    static const char* kBoltArt[16] = {
        "....OOOOOOOO....",
        "..OORRRRRRRROO..",
        ".ORRRRRYYWWWWRO.",
        ".ORRRRYYWWYYRRO.",
        ".ORRRYYWWYYRRRO.",
        ".ORRYYWWYYYYRRO.",
        ".ORRYYYYYYYYRRO.",
        ".ORRRRRRYYWWRRO.",
        ".ORRRRRYYWWRRRO.",
        ".ORRRRYYWWRRRRO.",
        ".ORRRYYWWRRRRRO.",
        ".ORRYYWWRRRRRRO.",
        ".ORRYWRRRRRRRRO.",
        "..OORRRRRRRROO..",
        "....OOOOOOOO....",
        "................"
    };
    std::array<juce::Colour, 128> p3 {};
    p3['O'] = juce::Colour(0xFF0B0D17);
    p3['R'] = juce::Colour(0xFFDC2626);
    p3['Y'] = juce::Colour(0xFFFACC15);
    p3['W'] = juce::Colour(0xFFFEF9C3);
    whammyBoltIcon = buildFromAsciiArt(kBoltArt, 16, 16, p3);

    // 4. TS8: Emerald Aura Ring / Power Lantern (16x16 — Emerald Green #22C55E / #4ADE80)
    static const char* kRingArt[16] = {
        "....OOOOOOOO....",
        "...OGGGGGGGGO...",
        "..OGWWWWWWWWGO..",
        ".OGWWDDDDDDWWGO.",
        ".OGWDGGGGGGDWGO.",
        ".OGWDGWWWWGDWGO.",
        ".OGWDGWGGWGDWGO.",
        ".OGWDGWWWWGDWGO.",
        ".OGWDGGGGGGDWGO.",
        ".OGWWDDDDDDWWGO.",
        "..OGGGGGGGGGGO..",
        "...OOGGGGGGOO...",
        "....OODDDDOO....",
        ".....OOOOOO.....",
        "................",
        "................"
    };
    std::array<juce::Colour, 128> p4 {};
    p4['O'] = juce::Colour(0xFF0B0D17);
    p4['W'] = juce::Colour(0xFFDCFCE7);
    p4['G'] = juce::Colour(0xFF4ADE80);
    p4['D'] = juce::Colour(0xFF15803D);
    ts8RingIcon = buildFromAsciiArt(kRingArt, 16, 16, p4);

    // 5. BB Preamp: Solar Crest / Golden Star (16x16 — Heroic Gold #F59E0B & Royal Blue #3B82F6)
    static const char* kSolarArt[16] = {
        ".......OO.......",
        "......OYYO......",
        ".....OYWWYO.....",
        ".OOOOYWWWWYOOOO.",
        "OYYYYYWWWWYYYYYO",
        ".OYYBBBBBBBBYYO.",
        "..OYBBYYYYBBYO..",
        "...OBBYYYYBBO...",
        "..OYBBWWWWBBYO..",
        ".OYYBBBBBBBBYYO.",
        ".OYYYYYYYYYYYYO.",
        "..OOOYWWWWYOOO..",
        "....OYYOOYYO....",
        "...OYYO..OYYO...",
        "...OOO....OOO...",
        "................"
    };
    std::array<juce::Colour, 128> p5 {};
    p5['O'] = juce::Colour(0xFF0B0D17);
    p5['W'] = juce::Colour(0xFFFEF3C7);
    p5['Y'] = juce::Colour(0xFFF59E0B);
    p5['B'] = juce::Colour(0xFF2563EB);
    bbCrestIcon = buildFromAsciiArt(kSolarArt, 16, 16, p5);

    // 6. Stereo Delay: Chrono Portal / Time Vortex (16x16 — Neon Teal #14B8A6 / #2DD4BF)
    static const char* kPortalArt[16] = {
        "....OOOOOOOO....",
        "..OOTTTTTTTTOO..",
        ".OTTNNNNNNNNTTO.",
        ".OTNWWTTTTTTNTO.",
        ".OTNWDDDDDDTNTO.",
        ".OTNTDDNNDDTNTO.",
        ".OTNTDNWWNDTNTO.",
        ".OTNTDNWWNDTNTO.",
        ".OTNTDDNNDDTNTO.",
        ".OTNTDTTTTWWNTO.",
        ".OTNTTDDDDWWNTO.",
        ".OTTNNNNNNNNTTO.",
        "..OOTTTTTTTTOO..",
        "....OOOOOOOO....",
        "................",
        "................"
    };
    std::array<juce::Colour, 128> p6 {};
    p6['O'] = juce::Colour(0xFF0B0D17);
    p6['W'] = juce::Colour(0xFFCCFBF1);
    p6['N'] = juce::Colour(0xFF2DD4BF);
    p6['T'] = juce::Colour(0xFF14B8A6);
    p6['D'] = juce::Colour(0xFF115E59);
    delayPortalIcon = buildFromAsciiArt(kPortalArt, 16, 16, p6);

    // 7. Stereo Reverb: Celestial Cloud & Starlight (16x16 — Cosmic Indigo #6366F1 & Gold #FDE047)
    static const char* kCloudArt[16] = {
        "..O........Y....",
        ".OYO......YYY...",
        "..O...OOOO.Y....",
        "....OOWWWWOO....",
        "...OWWIIIIWWO...",
        "..OWIIIIIIIIWO..",
        ".OWWIIIIIIIIIWO.",
        "OWWWIIIIIIIIIIWO",
        "OWIIIIIIIIIIIIWO",
        "OIIIDDDDDDDDIIIO",
        ".OODDDDDDDDDDOO.",
        "...OOOOOOOOOO...",
        ".....Y....Y.....",
        "....YYY.........",
        ".....Y..........",
        "................"
    };
    std::array<juce::Colour, 128> p7 {};
    p7['O'] = juce::Colour(0xFF050A08);
    p7['W'] = juce::Colour(0xFFE0F2FE);
    p7['I'] = juce::Colour(0xFF38BDF8); // Hope Blue Lantern Cloud!
    p7['D'] = juce::Colour(0xFF0369A1);
    p7['Y'] = juce::Colour(0xFFFDE047);
    reverbCloudIcon = buildFromAsciiArt(kCloudArt, 16, 16, p7);

    // 8. Output Core: Green Lantern Power Battery (16x16 — Willpower Emerald #22C55E / #4ADE80)
    static const char* kOutArt[16] = {
        ".....OOOOOO.....",
        "....OGGGGGGO....",
        "..OOGGGGGGGGOO..",
        ".OGGWWWWWWWWGGO.",
        ".OODDDDDDDDDDOO.",
        "..ODGWWWWWWGDO..",
        "..ODWGGGGGGWDO..",
        "..ODWGWWWWGWDO..",
        "..ODWGWWWWGWDO..",
        "..ODWGGGGGGWDO..",
        "..ODGWWWWWWGDO..",
        ".OODDDDDDDDDDOO.",
        ".OGGGGGGGGGGGGO.",
        "..OOGGGGGGGGOO..",
        "....OOOOOOOO....",
        "................"
    };
    std::array<juce::Colour, 128> p8 {};
    p8['O'] = juce::Colour(0xFF050A08);
    p8['W'] = juce::Colour(0xFFDCFCE7);
    p8['G'] = juce::Colour(0xFF22C55E);
    p8['D'] = juce::Colour(0xFF0B2E20);
    outputCoreIcon = buildFromAsciiArt(kOutArt, 16, 16, p8);

    // 9. Assign Matrix: Tactical Link / Routing Grid Emblem (16x16 — Heroic Gold & Cyan)
    static const char* kMatrixArt[16] = {
        ".OOOO......OOOO.",
        "OYYYYO....OCCCCO",
        "OYWWYO....OCWWCO",
        "OYYYYOOOOOOCCCCO",
        ".OOOO..CC..OOOO.",
        "....O..CC..O....",
        ".....OYYYYO.....",
        "....OOYWWYOO....",
        "....OOYWWYOO....",
        ".....OYYYYO.....",
        "....O..CC..O....",
        ".OOOO..CC..OOOO.",
        "OCCCCOOOOOOYYYYO",
        "OCWWCO....OYWWYO",
        "OCCCCO....OYYYYO",
        ".OOOO......OOOO."
    };
    std::array<juce::Colour, 128> p9 {};
    p9['O'] = juce::Colour(0xFF0B0D17);
    p9['W'] = juce::Colour(0xFFFFFFFF);
    p9['Y'] = juce::Colour(0xFFFACC15);
    p9['C'] = juce::Colour(0xFF38BDF8);
    assignMatrixIcon = buildFromAsciiArt(kMatrixArt, 16, 16, p9);

    // 10. Parallel Comp: Golden Gauntlet / Energy Core (16x16 — Electric Sky Blue & Gold)
    static const char* kCompArt[16] = {
        ".....OOOOOO.....",
        "...OOBBBBBBOO...",
        "..OBBWWWWWWBBO..",
        ".OBWWYYYYYYWWBO.",
        ".OBWYDDDDDDYWBO.",
        "OBWYDCWWWWCDYWBO",
        "OBWYDWCCCCWDYWBO",
        "OBWYDWCWWCWDYWBO",
        "OBWYDWCWWCWDYWBO",
        "OBWYDWCCCCWDYWBO",
        "OBWYDCWWWWCDYWBO",
        ".OBWYDDDDDDYWBO.",
        ".OBWWYYYYYYWWBO.",
        "..OBBBBBBBBBBO..",
        "...OOBBBBBBOO...",
        ".....OOOOOO....."
    };
    std::array<juce::Colour, 128> p10 {};
    p10['O'] = juce::Colour(0xFF0B0D17);
    p10['W'] = juce::Colour(0xFFE0F2FE);
    p10['C'] = juce::Colour(0xFF38BDF8);
    p10['B'] = juce::Colour(0xFF0284C7);
    p10['Y'] = juce::Colour(0xFFFACC15);
    p10['D'] = juce::Colour(0xFF0C4A6E);
    compGauntletIcon = buildFromAsciiArt(kCompArt, 16, 16, p10);

    // 11. Stereo Modulation: Twin Spiral Vortex (16x16 — Neon Magenta #EC4899 & Cyan #22D3EE)
    static const char* kModArt[16] = {
        "....OOOOOOOO....",
        "..OOMMMMMMMMOO..",
        ".OMMMWWWWMMMMMO.",
        ".OMMWCCCCCCMMMO.",
        ".OMWCWWWWWWCCMO.",
        ".OMWCWMMMMWCCMO.",
        "OOMWCWMCCMWCCMO.",
        "OMMWCWMWWMWCCMO.",
        "OMMWCCWWWWCCMMO.",
        "OOMMWCCCCCCMMOO.",
        ".OMMMMWWWMMMMMO.",
        ".OMMMMMMMMMCCMO.",
        "..OOMMMMMCCCOO..",
        "....OOOOOOOO....",
        "................",
        "................"
    };
    std::array<juce::Colour, 128> p11 {};
    p11['O'] = juce::Colour(0xFF050A08);
    p11['W'] = juce::Colour(0xFFF3E8FF);
    p11['M'] = juce::Colour(0xFFA855F7); // Compassion Violet
    p11['C'] = juce::Colour(0xFF38BDF8); // Hope Cyan
    modVortexIcon = buildFromAsciiArt(kModArt, 16, 16, p11);

    // 12. Worship Pad Synth: Celestial Harp & Starlight (16x16 — Starlight Gold #FBBF24)
    static const char* kPadArt[16] = {
        "..O........Y....",
        ".OYYO.....YYY...",
        ".OYWYO.....Y....",
        ".OYWWYOOOOOO....",
        ".OYWWYYWWWWYOO..",
        ".OYWYSYSYSWWYYO.",
        ".OYWYSYSYSWYYO..",
        ".OYWYSYSYSYYO...",
        ".OYWYSYSYSYO....",
        ".OYWYSYSYYO.....",
        ".OYWYSYSYO......",
        ".OYWWYYYO.......",
        ".OYYYYYO........",
        ".OYYYYYYOO......",
        "..OOOOOOOO......",
        "................"
    };
    std::array<juce::Colour, 128> p12 {};
    p12['O'] = juce::Colour(0xFF0B0F1A);
    p12['W'] = juce::Colour(0xFFFEF9C3);
    p12['Y'] = juce::Colour(0xFFFBBF24);
    p12['S'] = juce::Colour(0xFF38BDF8);
    padHarpIcon = buildFromAsciiArt(kPadArt, 16, 16, p12);

    // 13. Looper: Chrono Loop Ring (16x16 — Neutral Silver/White core for crisp state tinting!)
    static const char* kLoopArt[16] = {
        "....OOOOOOOO....",
        "..OOWWWWWWWWOO..",
        ".OWWCCCCCCCCWWO.",
        ".OWCCOOOOOOCCWO.",
        "OWCCOO....OOCCWO",
        "OWCO..OOOO..OCWO",
        "OWCO.O....O.OCWO",
        "OWCO..O..O.WWCWO",
        "OWCWW.O..O..OCWO",
        "OWCO..OOOO..OCWO",
        "OWCCOO....OOCCWO",
        ".OWCCOOOOOOCCWO.",
        ".OWWCCCCCCCCWWO.",
        "..OOWWWWWWWWOO..",
        "....OOOOOOOO....",
        "................"
    };
    std::array<juce::Colour, 128> p13 {};
    p13['O'] = juce::Colour(0xFF0B0F1A);
    p13['W'] = juce::Colour(0xFFEAF0F6);
    p13['C'] = juce::Colour(0xFF94A3B8);
    loopRingIcon = buildFromAsciiArt(kLoopArt, 16, 16, p13);

    // 14. Metronome: Crystal Pendulum / Beat Gem (16x16 — Heroic Gold & Neon Cyan)
    static const char* kMetroArt[16] = {
        ".......OO.......",
        "......OYYO......",
        ".....OYWWYO.....",
        "....OYCCCCYO....",
        "....OYCWWCYO....",
        "...OYCCYYCCYO...",
        "...OYCYYYYCYO...",
        "..OYCCYYYYCCYO..",
        "..OYCCYWWYCCYO..",
        ".OYCCCYYYYCCCYO.",
        ".OYCCCCCCCCCCYO.",
        ".OYYYYYYYYYYYYO.",
        "OODDDDDDDDDDDDOO",
        "ODDDDDDDDDDDDDDO",
        ".OOOOOOOOOOOOOO.",
        "................"
    };
    std::array<juce::Colour, 128> p14 {};
    p14['O'] = juce::Colour(0xFF0B0F1A);
    p14['W'] = juce::Colour(0xFFEAF0F6);
    p14['Y'] = juce::Colour(0xFFFACC15);
    p14['C'] = juce::Colour(0xFF38BDF8);
    p14['D'] = juce::Colour(0xFF334155);
    metronomeGemIcon = buildFromAsciiArt(kMetroArt, 16, 16, p14);

    // 15. Wah / Auto-Wah: Funk Sonic Wave / Resonance Prism (16x16 — Electric Lime #84CC16 & Magenta #F43F5E)
    static const char* kWahArt[16] = {
        "......OOOO......",
        "....OOLLLLOO....",
        "...OLWWWWWWLO...",
        "..OLWLLMMLLWLO..",
        ".OLWLMMWWMMLLWO.",
        ".OLWMWWWWWWMLLO.",
        "OLWLMWMLLMWMLWLO",
        "OLWLMMLWWLMMLWLO",
        "OLWLMWMLLMWMLWLO",
        ".OLWMWWWWWWMLLO.",
        ".ODLLMMWWMMLLDO.",
        "..ODLLMLLMMLLDO.",
        "...ODLLLLLLDO...",
        "....OODDDDOO....",
        "......OOOO......",
        "................"
    };
    std::array<juce::Colour, 128> p15 {};
    p15['O'] = juce::Colour(0xFF050A08);
    p15['W'] = juce::Colour(0xFFFCE7F3);
    p15['L'] = juce::Colour(0xFFEC4899); // Star Sapphire Magenta
    p15['D'] = juce::Colour(0xFF831843);
    p15['M'] = juce::Colour(0xFFF472B6);
    wahPrismIcon = buildFromAsciiArt(kWahArt, 16, 16, p15);
}

void PixelArtAssets::buildAnimatedSprites()
{
    // 4 Animated Vacuum Tube Frames (12x18) — Idle -> Warm -> Glowing -> Hot Overdrive
    static const char* kTubeArt[18] = {
        "....OOOO....",
        "...OGGGGO...",
        "..OGWGGGGGO.",
        ".OGWGGGGGGGO",
        ".OGWGGFFGGGO",
        ".OGWGFHHFGGO",
        ".OGWGFCCFGGO",
        ".OGWGFCCFGGO",
        ".OGWGFHHFGGO",
        ".OGWGGFFGGGO",
        ".OGWGGMMGGGO",
        ".OGGGMMMMGGO",
        ".OOMMMMMMMOO",
        ".OOMBBBBBMOO",
        ".OOBBBBBBBBO",
        "..OOBBBBBBO.",
        "...O.O..O.O.",
        "............"
    };

    const std::array<juce::Colour, 4> filamentCol = {
        juce::Colour(0xFF7C2D12), // Frame 0: dim standby
        juce::Colour(0xFFEA580C), // Frame 1: warm idle
        juce::Colour(0xFFFB923C), // Frame 2: glowing crunch
        juce::Colour(0xFFFACC15)  // Frame 3: hot lead saturation
    };
    const std::array<juce::Colour, 4> hotCoreCol = {
        juce::Colour(0xFF9A3412),
        juce::Colour(0xFFFB923C),
        juce::Colour(0xFFFDE047),
        juce::Colour(0xFFFFFBEB)
    };
    const std::array<juce::Colour, 4> glassTintCol = {
        juce::Colour(0xFF283047),
        juce::Colour(0xFF3A3142),
        juce::Colour(0xFF4F383D),
        juce::Colour(0xFF694338)
    };

    for (size_t f = 0; f < 4; ++f)
    {
        std::array<juce::Colour, 128> tp {};
        tp['O'] = juce::Colour(0xFF050A08);
        tp['G'] = glassTintCol[f];
        tp['W'] = juce::Colour(0xFFCBD5E1);
        tp['F'] = filamentCol[f];
        tp['H'] = hotCoreCol[f];
        tp['C'] = (f >= 2) ? juce::Colour(0xFFFFFFFF) : hotCoreCol[f];
        tp['M'] = juce::Colour(0xFF64748B);
        tp['B'] = juce::Colour(0xFF1F382F);
        vacuumTubeFrames[f] = buildFromAsciiArt(kTubeArt, 12, 18, tp);
    }

    // 4 Animated Emerald Power-Core Tubes (12x18 — matching the 4 glowing corner tubes in lantern_icon.png!)
    const std::array<juce::Colour, 4> emFil = {
        juce::Colour(0xFF0F4C35), juce::Colour(0xFF10B981), juce::Colour(0xFF34D399), juce::Colour(0xFF86EFAC)
    };
    const std::array<juce::Colour, 4> emCore = {
        juce::Colour(0xFF14532D), juce::Colour(0xFF4ADE80), juce::Colour(0xFFBBF7D0), juce::Colour(0xFFFFFFFF)
    };
    const std::array<juce::Colour, 4> emGlass = {
        juce::Colour(0xFF132620), juce::Colour(0xFF18362C), juce::Colour(0xFF1F4D3D), juce::Colour(0xFF286651)
    };
    for (size_t f = 0; f < 4; ++f)
    {
        std::array<juce::Colour, 128> etp {};
        etp['O'] = juce::Colour(0xFF050A08);
        etp['G'] = emGlass[f];
        etp['W'] = juce::Colour(0xFFD1FAE5);
        etp['F'] = emFil[f];
        etp['H'] = emCore[f];
        etp['C'] = (f >= 2) ? juce::Colour(0xFFFFFFFF) : emCore[f];
        etp['M'] = juce::Colour(0xFF52796F);
        etp['B'] = juce::Colour(0xFF1B332A);
        emeraldTubeFrames[f] = buildFromAsciiArt(kTubeArt, 12, 18, etp);
    }

    // 4 Animated Central Power Battery Frames (20x24 — Oa Neural Core / NAM Faceplate!)
    static const char* kBattArt[24] = {
        ".......OOOOOO.......",
        "......OYYYYYYO......",
        ".....OOGGGGGGOO.....",
        "...OOGGWWWWWWGGOO...",
        "..OGGDDDDDDDDDDGGO..",
        "..OODDDDDDDDDDDDOO..",
        "....ODGGGGGGGGDO....",
        "...ODGWWWWWWWWGDO...",
        "...ODGWFFFFFFWGDO...",
        "..ODGWFHHHHHHFWGDO..",
        "..ODGWFHCCCCCHWGDO..",
        "..ODGWFHCWWCCHWGDO..",
        "..ODGWFHCWWCCHWGDO..",
        "..ODGWFHCCCCCHWGDO..",
        "..ODGWFHHHHHHFWGDO..",
        "...ODGWFFFFFFWGDO...",
        "...ODGWWWWWWWWGDO...",
        "....ODGGGGGGGGDO....",
        "..OODDDDDDDDDDDDOO..",
        "..OGGDDDDDDDDDDGGO..",
        "...OOGGWWWWWWGGOO...",
        "....OOGGGGGGGGOO....",
        ".....OYYYYYYYYO.....",
        "......OOOOOOOO......"
    };
    for (size_t f = 0; f < 4; ++f)
    {
        std::array<juce::Colour, 128> bp {};
        bp['O'] = juce::Colour(0xFF050A08);
        bp['Y'] = juce::Colour(0xFFFACC15);
        bp['G'] = (f == 0) ? juce::Colour(0xFF15803D) : juce::Colour(0xFF22C55E);
        bp['D'] = juce::Colour(0xFF0B241A);
        bp['W'] = (f >= 2) ? juce::Colour(0xFFDCFCE7) : juce::Colour(0xFF86EFAC);
        bp['F'] = emFil[f];
        bp['H'] = emCore[f];
        bp['C'] = (f >= 2) ? juce::Colour(0xFFFFFFFF) : emCore[f];
        lanternBatteryFrames[f] = buildFromAsciiArt(kBattArt, 20, 24, bp);
    }

    // 2 Animated Cab Speaker Frames (16x16 — Warm Copper/Silver with soundwave pulse)
    static const char* kCabArt0[16] = {
        ".OOOOOOOOOOOO...",
        "OCCCCCCCCCCCCO..",
        "OCDDDDDDDDDDCO..",
        "OCDSSSSSSSSDC...",
        "OCDSDDDDDDSDCO..",
        "OCDSDCCCCDSDCO..",
        "OCDSDCWWCDSDCO..",
        "OCDSDCWWCDSDCO..",
        "OCDSDCCCCDSDCO..",
        "OCDSDDDDDDSDCO..",
        "OCDSSSSSSSSDC...",
        "OCDDDDDDDDDDCO..",
        "OCCCCCCCCCCCCO..",
        ".OOOOOOOOOOOO...",
        "................",
        "................"
    };
    static const char* kCabArt1[16] = {
        ".OOOOOOOOOOOO...",
        "OCCCCCCCCCCCCO..",
        "OCDDDDDDDDDDCO.A",
        "OCDSSSSSSSSDC..A",
        "OCDSDDDDDDSDCOA.",
        "OCDSDCCCCDSDCOA.",
        "OCDSDCWWCDSDCOAA",
        "OCDSDCWWCDSDCOAA",
        "OCDSDCCCCDSDCOA.",
        "OCDSDDDDDDSDCOA.",
        "OCDSSSSSSSSDC..A",
        "OCDDDDDDDDDDCO.A",
        "OCCCCCCCCCCCCO..",
        ".OOOOOOOOOOOO...",
        "................",
        "................"
    };
    std::array<juce::Colour, 128> cabPal {};
    cabPal['O'] = juce::Colour(0xFF0B0D17);
    cabPal['C'] = juce::Colour(0xFFF97316);
    cabPal['S'] = juce::Colour(0xFFCBD5E1);
    cabPal['W'] = juce::Colour(0xFFFFF7ED);
    cabPal['D'] = juce::Colour(0xFF2B2430);
    cabPal['A'] = juce::Colour(0xFFFDBA74);
    cabSpeakerFrames[0] = buildFromAsciiArt(kCabArt0, 16, 16, cabPal);
    cabSpeakerFrames[1] = buildFromAsciiArt(kCabArt1, 16, 16, cabPal);

    // 2 Animated Retro Pixel Cassette Tape Frames (16x16 — Twin Spinning Reels!)
    static const char* kCassArt0[16] = {
        "................",
        ".OOOOOOOOOOOOOO.",
        "OBBBBBBBBBBBBBBO",
        "OBYYYYYYYYYYYYBO",
        "OBYWWWWWWWWWWYBO",
        "OBBDDDDDDDDDDBBO",
        "OBDWWDDDDDDWWDBO",
        "OBDWODDDDDDOWDBO",
        "OBDWWDDDDDDWWDBO",
        "OBBDDDDDDDDDDBBO",
        "OBBBBBBBBBBBBBBO",
        "OBBBOOOOOOOOBBBO",
        "OBBO.O....O.OBBO",
        ".OOOOOOOOOOOOOO.",
        "................",
        "................"
    };
    static const char* kCassArt1[16] = {
        "................",
        ".OOOOOOOOOOOOOO.",
        "OBBBBBBBBBBBBBBO",
        "OBYYYYYYYYYYYYBO",
        "OBYWWWWWWWWWWYBO",
        "OBBDDDDDDDDDDBBO",
        "OBDOWDDDDDDWODBO",
        "OBDWWDDDDDDWWDBO",
        "OBDOWDDDDDDWODBO",
        "OBBDDDDDDDDDDBBO",
        "OBBBBBBBBBBBBBBO",
        "OBBBOOOOOOOOBBBO",
        "OBBO.O....O.OBBO",
        ".OOOOOOOOOOOOOO.",
        "................",
        "................"
    };
    std::array<juce::Colour, 128> cassPal {};
    cassPal['O'] = juce::Colour(0xFF050A08);
    cassPal['B'] = juce::Colour(0xFF1F4738); // Emerald-teal retro cassette housing
    cassPal['Y'] = juce::Colour(0xFF2DD4BF); // Hope teal label stripe
    cassPal['W'] = juce::Colour(0xFFEAF5EF);
    cassPal['D'] = juce::Colour(0xFF0A1813);
    cassetteFrames[0] = buildFromAsciiArt(kCassArt0, 16, 16, cassPal);
    cassetteFrames[1] = buildFromAsciiArt(kCassArt1, 16, 16, cassPal);

    // 3 Animated Twinkling Pixel Stars (7x7 — Freeze/Pad & In-Tune Sparkles)
    static const char* kStar0[7] = {
        ".......",
        ".......",
        "...Y...",
        "..YWY..",
        "...Y...",
        ".......",
        "......."
    };
    static const char* kStar1[7] = {
        ".......",
        "...Y...",
        "..YWY..",
        ".YWWWY.",
        "..YWY..",
        "...Y...",
        "......."
    };
    static const char* kStar2[7] = {
        "...Y...",
        "...Y...",
        "..YWY..",
        "YYWWWYY",
        "..YWY..",
        "...Y...",
        "...Y..."
    };
    std::array<juce::Colour, 128> sp {};
    sp['Y'] = juce::Colour(0xFFFDE047);
    sp['W'] = juce::Colour(0xFFFFFFFF);
    starTwinkleFrames[0] = buildFromAsciiArt(kStar0, 7, 7, sp);
    starTwinkleFrames[1] = buildFromAsciiArt(kStar1, 7, 7, sp);
    starTwinkleFrames[2] = buildFromAsciiArt(kStar2, 7, 7, sp);
}

const juce::Image& PixelArtAssets::getVacuumTubeFrame(int frameIdx) const noexcept
{
    return vacuumTubeFrames[static_cast<size_t>(std::clamp(frameIdx, 0, 3))];
}

const juce::Image& PixelArtAssets::getEmeraldTubeFrame(int frameIdx) const noexcept
{
    return emeraldTubeFrames[static_cast<size_t>(std::clamp(frameIdx, 0, 3))];
}

const juce::Image& PixelArtAssets::getLanternBatteryFrame(int frameIdx) const noexcept
{
    return lanternBatteryFrames[static_cast<size_t>(std::clamp(frameIdx, 0, 3))];
}

const juce::Image& PixelArtAssets::getCabSpeakerFrame(int frameIdx) const noexcept
{
    return cabSpeakerFrames[static_cast<size_t>(std::clamp(frameIdx, 0, 1))];
}

const juce::Image& PixelArtAssets::getCassetteFrame(int frameIdx) const noexcept
{
    return cassetteFrames[static_cast<size_t>(std::clamp(frameIdx, 0, 1))];
}

const juce::Image& PixelArtAssets::getStarTwinkleFrame(int frameIdx) const noexcept
{
    return starTwinkleFrames[static_cast<size_t>(std::clamp(frameIdx, 0, 2))];
}

void PixelArtAssets::drawPixelBlit(juce::Graphics& g,
                                   const juce::Image& sprite,
                                   int destX, int destY,
                                   int integerScale,
                                   juce::Colour tintMultiply) noexcept
{
    if (!sprite.isValid() || integerScale <= 0)
        return;

    g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
    if (tintMultiply == juce::Colours::white)
    {
        g.setColour(juce::Colours::white);
        g.drawImage(sprite,
                    destX, destY,
                    sprite.getWidth() * integerScale,
                    sprite.getHeight() * integerScale,
                    0, 0,
                    sprite.getWidth(),
                    sprite.getHeight(),
                    false);
    }
    else
    {
        g.setColour(tintMultiply);
        g.drawImage(sprite,
                    destX, destY,
                    sprite.getWidth() * integerScale,
                    sprite.getHeight() * integerScale,
                    0, 0,
                    sprite.getWidth(),
                    sprite.getHeight(),
                    true);
    }
}

void PixelArtAssets::drawPixelFrame(juce::Graphics& g,
                                    juce::Rectangle<int> bounds,
                                    juce::Colour fillCol,
                                    juce::Colour outlineCol,
                                    juce::Colour topHighlight,
                                    juce::Colour bottomShadow,
                                    bool drawHardDropShadow) noexcept
{
    constexpr int p = 2; // 2px macro-pixel grid
    const int x = snap2(bounds.getX());
    const int y = snap2(bounds.getY());
    const int w = std::max(8, snap2(bounds.getWidth()));
    const int h = std::max(8, snap2(bounds.getHeight()));

    // Hard pixel drop shadow (no blur!)
    if (drawHardDropShadow)
    {
        g.setColour(juce::Colour(0xFF040806));
        g.fillRect(x + p * 2, y + h, w - p * 2, p);
        g.fillRect(x + w, y + p * 2, p, h - p * 2);
    }

    // Chamfered pixel body fill (missing 2x2 outer corner pixels)
    g.setColour(fillCol);
    g.fillRect(x + p, y, w - p * 2, h);
    g.fillRect(x, y + p, w, h - p * 2);

    // 2px crisp dark outline with chamfered corners
    g.setColour(outlineCol);
    g.fillRect(x + p, y, w - p * 2, p);             // top edge
    g.fillRect(x + p, y + h - p, w - p * 2, p);     // bottom edge
    g.fillRect(x, y + p, p, h - p * 2);             // left edge
    g.fillRect(x + w - p, y + p, p, h - p * 2);     // right edge
    // Inner corner notch pixels
    g.fillRect(x + p, y + p, p, p);
    g.fillRect(x + w - p * 2, y + p, p, p);
    g.fillRect(x + p, y + h - p * 2, p, p);
    g.fillRect(x + w - p * 2, y + h - p * 2, p, p);

    // 2px top & left inner highlight bevel
    g.setColour(topHighlight);
    g.fillRect(x + p * 2, y + p, w - p * 4, p);
    g.fillRect(x + p, y + p * 2, p, h - p * 4);

    // 2px bottom & right inner shadow bevel
    g.setColour(bottomShadow);
    g.fillRect(x + p * 2, y + h - p * 2, w - p * 4, p);
    g.fillRect(x + w - p * 2, y + p * 2, p, h - p * 4);
}

void PixelArtAssets::drawBayerDitherBar(juce::Graphics& g,
                                        juce::Rectangle<int> area,
                                        juce::Colour leftCol,
                                        juce::Colour rightCol,
                                        int pixelSize) noexcept
{
    if (area.isEmpty() || pixelSize <= 0)
        return;

    // Fill base with rightCol, then stamp leftCol via authentic 2x2 Bayer checkerboard matrix
    g.setColour(rightCol);
    g.fillRect(area);

    static constexpr float kBayer2x2[2][2] = {
        { 0.15f, 0.65f },
        { 0.85f, 0.35f }
    };

    const int x0 = area.getX();
    const int y0 = area.getY();
    const int w  = area.getWidth();
    const int h  = area.getHeight();
    const float invW = 1.0f / static_cast<float>(std::max(1, w));

    g.setColour(leftCol);
    for (int py = 0; py < h; py += pixelSize)
    {
        const int rowBit = (py / pixelSize) & 1;
        for (int px = 0; px < w; px += pixelSize)
        {
            const float t = 1.0f - static_cast<float>(px) * invW; // 1.0 left -> 0.0 right
            const int colBit = (px / pixelSize) & 1;
            if (t >= kBayer2x2[rowBit][colBit])
                g.fillRect(x0 + px, y0 + py, std::min(pixelSize, w - px), std::min(pixelSize, h - py));
        }
    }
}

void PixelArtAssets::drawPixelButton(juce::Graphics& g,
                                     juce::Rectangle<int> bounds,
                                     juce::Colour bodyCol,
                                     juce::Colour accentBorderCol,
                                     bool isHovered,
                                     bool isPressed,
                                     bool isToggledOn) noexcept
{
    const auto baseCol = isToggledOn
        ? bodyCol.brighter(isHovered ? 0.18f : 0.08f)
        : (isHovered ? bodyCol.brighter(0.14f) : bodyCol);

    const auto hiCol = isPressed ? baseCol.darker(0.35f) : baseCol.brighter(0.38f);
    const auto loCol = isPressed ? baseCol.brighter(0.15f) : baseCol.darker(0.45f);
    const auto outCol = isToggledOn ? accentBorderCol.darker(0.45f) : PixelPalette::outlineDark;

    auto rect = isPressed ? bounds.translated(0, 1) : bounds;
    drawPixelFrame(g, rect, baseCol, outCol, hiCol, loCol, !isPressed);

    if (isToggledOn)
    {
        // Inner luminous top accent strip for active RPG/arcade toggle
        g.setColour(accentBorderCol);
        g.fillRect(snap2(rect.getX()) + 4, snap2(rect.getY()) + 2, std::max(2, snap2(rect.getWidth()) - 8), 2);
    }
}

void PixelArtAssets::drawMidiLearnHighlight(juce::Graphics& g,
                                            juce::Rectangle<int> bounds,
                                            bool isArmed,
                                            float pulsePhase) noexcept
{
    const float alpha = isArmed
        ? (0.65f + 0.35f * std::sin(pulsePhase * 10.0f))
        : (0.45f + 0.30f * std::sin(pulsePhase * 4.5f));
    const auto col = isArmed
        ? juce::Colour(0xFFFEF08A).withAlpha(alpha)
        : PixelPalette::learnGold.withAlpha(alpha);

    const int x = snap2(bounds.getX());
    const int y = snap2(bounds.getY());
    const int w = snap2(bounds.getWidth());
    const int h = snap2(bounds.getHeight());
    constexpr int p = 2;

    g.setColour(col);
    // Crisp dashed/solid pixel perimeter
    g.fillRect(x, y, w, p);
    g.fillRect(x, y + h - p, w, p);
    g.fillRect(x, y, p, h);
    g.fillRect(x + w - p, y, p, h);
}

} // namespace worship
