#pragma once
#include "Audio/RigState.h"
#include "UI/CorpsThemeManager.h"
#include "UI/HardwareAssets.h"

namespace worship::faceplates
{
using C = CorpsId;
using N = ChainNodeType;

struct Plate
{
    int tile;
    C corps;
    const char* name;
    const char* family;
    juce::uint32 enamel;

    juce::Colour accent() const { return juce::Colour(enamel); }
};

// Tile order is fixed in the art files. Model order follows RigState, including legacy IDs.
inline constexpr Plate drives[] {
    { 0, C::Green,  "TS8",           "OVERDRIVE", 0xff68fa87 },
    { 1, C::Orange, "BB PREAMP",     "OVERDRIVE", 0xffff963d },
    { 2, C::Blue,   "NAM DRIVE",     "CAPTURE",   0xff57cbff },
    { 3, C::Yellow, "KLON",          "OVERDRIVE", 0xffffc554 },
    { 4, C::Blue,   "TIMMY",         "OVERDRIVE", 0xff85e2ff },
    { 5, C::Yellow, "MORNING GLORY", "OVERDRIVE", 0xffffdc87 },
    { 6, C::White,  "OCD",           "OVERDRIVE", 0xffe6e9fc },
    { 7, C::Black,  "RAT",           "DISTORTION",0xffff525b },
    { 8, C::Red,    "BIG MUFF",      "FUZZ",      0xffff5430 },
    { 9, C::Red,    "FUZZ FACE",     "FUZZ",      0xffff4657 },
    {10, C::Orange, "EP BOOSTER",    "PREAMP",    0xffffa64f }
};
inline constexpr Plate gate {11,C::Black,"NOISE GATE","DYNAMICS",0xffb9b8cc};
inline constexpr Plate compressors[] {
    {12, C::Red,    "DYNA OTA",     "COMPRESSOR", 0xffff5b4b },
    {13, C::Yellow, "OPTICAL",      "COMPRESSOR", 0xffffcb46 },
    {14, C::Blue,   "1176 FET",     "COMPRESSOR", 0xff60b1ff },
    {15, C::White,  "VCA STUDIO",   "COMPRESSOR", 0xffe7e1d7 }
};
inline constexpr Plate swell {16,C::Green,"AUTO SWELL","VOLUME",0xff5cfaca};
inline constexpr Plate boost {17,C::Yellow,"SOLO BOOST","LEVEL",0xffffd140};
inline constexpr Plate pitch[] {
    {18, C::Red,    "POG",          "POLY OCTAVE", 0xffff4559 },
    {19, C::Red,    "WHAMMY",       "PITCH",       0xffff6233 },
    {20, C::Indigo, "OCTAVE",       "SUB OCTAVE",  0xffa38aff }
};
inline constexpr Plate wah[] {
    {21, C::Blue,   "CRY CLASSIC",  "WAH", 0xff83baff },
    {22, C::Yellow, "VOX VOCAL",    "WAH", 0xffffc061 },
    {23, C::Green,  "FUNK ENV",     "WAH", 0xff96fd5b }
};
inline constexpr Plate eq {24,C::White,"EQUALIZER","SPECTRUM",0xfff8f4de};
inline constexpr Plate cabA {25,C::Green,"CAB A","4x12",0xff44ffa1};
inline constexpr Plate cabB {26,C::Blue, "CAB B","4x12",0xff48acff};
inline constexpr Plate mods[] {
    {27, C::Blue,    "STEREO CHORUS", "MODULATION", 0xff65deff },
    {28, C::Red,     "HARMONIC TREM", "MODULATION", 0xffff6a45 },
    {29, C::Yellow,  "OPTICAL TREM",  "MODULATION", 0xffffd058 },
    {30, C::Indigo,  "MICROPITCH",    "MODULATION", 0xffad91ff },
    {31, C::Orange,  "PHASER",        "MODULATION", 0xffff9341 }
};
inline constexpr Plate amps[] {
    {44, C::Green,   "NAM",          "CAPTURE",   0xff66efab },
    {32, C::Orange,  "AC30",         "AMPLIFIER", 0xffffa056 },
    {33, C::Blue,    "FENDER",       "AMPLIFIER", 0xff7ad7ff },
    {34, C::Yellow,  "MARSHALL",     "AMPLIFIER", 0xffffc74a },
    {35, C::White,   "FUSION",       "AMPLIFIER", 0xffb5ffe4 }
};
inline constexpr Plate delays[] {
    {36, C::Blue,    "DUAL STEREO",  "DELAY", 0xff85baff },
    {37, C::White,   "DIGITAL",      "DELAY", 0xffcbf8ff },
    {38, C::Red,     "ANALOG BBD",   "DELAY", 0xffff4359 },
    {39, C::Green,   "TAPE ECHO",    "DELAY", 0xff6df1a3 },
    {40, C::Orange,  "MULTI-HEAD",   "DELAY", 0xffff9942 },
    {41, C::Violet,  "PING-PONG",    "DELAY", 0xffff75e4 },
    {42, C::Blue,    "DUCKING",      "DELAY", 0xff52cdff },
    {43, C::Indigo,  "REVERSE",      "DELAY", 0xffb79aff }
};
inline constexpr Plate reverbs[] {
    {45, C::Blue,   "HALL",       "REVERB", 0xff629fff },
    {46, C::White,  "PLATE",      "REVERB", 0xffe9f4ff },
    {47, C::Blue,   "CLOUD",      "REVERB", 0xff72d4ff },
    {48, C::Violet, "SHIMMER",    "REVERB", 0xfff18dfd },
    {49, C::Orange, "ROOM",       "REVERB", 0xffffb154 },
    {50, C::Green,  "SPRING",     "REVERB", 0xff64ffc0 },
    {51, C::Red,    "SUPERNOVA",  "REVERB", 0xffff654b },
    {52, C::Indigo, "CODEX",      "REVERB", 0xffab8cfa },
    {53, C::White,  "HEX",        "REVERB", 0xffcefcff }
};
static_assert(std::size(drives)==lastOdModel+1 && std::size(delays)==int(DelayMode::Count)
              && std::size(reverbs)==int(ReverbMode::Count));

template<size_t Count>
inline const Plate& at(const Plate (&list)[Count], int mode)
{
    return list[std::clamp(mode,0,int(Count)-1)];
}

inline const Plate& resolve(N kind, const RigState& s, int fx = -1)
{
    switch (kind)
    {
        case N::Comp:      return at(compressors,s.compType);
        case N::Bb:        return at(drives,s.od1Model);
        case N::Ts8:       return at(drives,s.od2Model);
        case N::Pog:       return at(pitch,fx<0 ? s.fxMode.load() : fx);
        case N::Whammy:    return pitch[1];
        case N::Wah:       return at(wah,s.wahVoice);
        case N::SoloBoost: return boost;
        case N::Swell:     return swell;
        case N::Eq:        return eq;
        case N::CabA:      return cabA;
        case N::CabB:      return cabB;
        case N::AmpA:      return at(amps,s.ampMode);
        case N::AmpB:      return at(amps,s.ampBMode);
        case N::Mod:       return at(mods,s.modMode);
        case N::Mod2:      return at(mods,s.mod2Mode);
        case N::Delay:     return at(delays,s.delayMode);
        case N::Delay2:    return at(delays,s.delay2Mode);
        case N::Reverb:    return at(reverbs,s.reverbMode);
        case N::Reverb2:   return at(reverbs,s.reverb2Mode);
        default:           return gate;
    }
}

// Measurements in thousandths. The printed separators differ slightly between atlases.
struct Sheet { const char* name; int x1, x2, y1, y2; };
inline constexpr Sheet sheets[] {
    { "spectrum_drives.png", 334, 666, 309, 646 },
    { "spectrum_dynamics.png", 333, 666, 333, 666 },
    { "spectrum_pitch.png", 333, 666, 333, 666 },
    { "spectrum_mod.png", 333, 666, 333, 666 },
    { "spectrum_delay.png", 333, 667, 311, 622 },
    { "spectrum_space.png", 333, 666, 333, 666 }
};

// Only accessed on the UI thread. Clipping shares the source bitmap between tiles.
inline const juce::Image& image(const Plate& plate, bool miniature = false)
{
    struct Art { juce::Image full, small; bool loaded = false; };
    static std::array<Art, std::size(sheets)*9> cache;
    auto& art = cache[size_t(plate.tile)];
    if (!art.loaded)
    {
        art.loaded = true;
        const auto sheet = sheets[plate.tile/9];
        const auto& src = HardwareAssets::getCachedImage(sheet.name);
        if (src.isValid())
        {
            const int x[] {0, sheet.x1, sheet.x2, 1000}, y[] {0, sheet.y1, sheet.y2, 1000};
            const int col = plate.tile%3, row = (plate.tile%9)/3;
            auto bounds = juce::Rectangle<int>::leftTopRightBottom(
                x[col]*src.getWidth()/1000, y[row]*src.getHeight()/1000,
                x[col+1]*src.getWidth()/1000, y[row+1]*src.getHeight()/1000);
            art.full = src.getClippedImage(bounds.reduced(5));
        }
    }
    if (!miniature) return art.full;
    if (!art.small.isValid() && art.full.isValid())
        art.small = art.full.rescaled(88,88,juce::Graphics::highResamplingQuality);
    return art.small;
}

inline void inlay(juce::Graphics& g, const Plate& p, juce::Rectangle<float> r,
                  float radius, float opacity = 1.0f)
{
    if (r.isEmpty()) return;
    juce::Graphics::ScopedSaveState ss(g);
    juce::Path clip;
    clip.addRoundedRectangle(r,radius);
    g.reduceClipRegion(clip);
    const auto& art = image(p,r.getWidth() <= 80);
    if (art.isValid())
    {
        g.setOpacity(opacity);
        g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
        g.drawImage(art,r,juce::RectanglePlacement::stretchToFit);
    }
    g.setColour(p.accent().withAlpha(0.62f*opacity));
    g.drawRoundedRectangle(r.reduced(0.6f),radius,1.2f);
}

// The right-hand print has its own reserved width. Keep the control grid usable on small screens.
inline int printWidth(int width, int height, int knobs, int combos, int buttons)
{
    const int keep = std::max({326, std::min(knobs,10)*80, combos*132, buttons*80});
    const int room = std::min({height-16, width-112-keep, width/3});
    return room >= 114 ? room : 0;
}

inline void paintEnamel(juce::Graphics& g, const Plate& p, juce::Rectangle<float> r, int artWidth)
{
    juce::Graphics::ScopedSaveState ss(g);
    const auto accent = p.accent();
    const auto shadow = juce::Colour(0xff080b11);
    const auto enamel = shadow.interpolatedWith(accent, p.corps == C::Black ? 0.11f : 0.25f);
    juce::ColourGradient body(enamel.brighter(0.06f),r.getX(),r.getY(),shadow,r.getRight(),r.getBottom(),false);
    body.addColour(0.45,shadow.interpolatedWith(enamel,0.52f));
    g.setGradientFill(body);
    g.fillRect(r);
    // Brushed grain and paired enamel pinstripes.
    for (int i=0; i<int(r.getHeight()); i+=2)
    {
        g.setColour(juce::Colours::white.withAlpha(0.012f+0.002f*float(i*71%11)));
        g.drawHorizontalLine(int(r.getY())+i,r.getX(),r.getRight());
    }
    const auto right = r.getRight();
    const auto top = r.getY();
    const auto bottom = r.getBottom();
    for (float y : {top+6,bottom-6})
    {
        g.setColour(accent.withAlpha(0.58f));
        g.drawLine(r.getX()+23,y,right-23,y,1.0f);
    }
    if (artWidth <= 0) return;
    const float side = float(artWidth);
    auto print = juce::Rectangle<float>(right-side-8,r.getCentreY()-side*0.5f,side,side);
    const float x = print.getX();
    g.setColour(juce::Colours::black.withAlpha(0.60f));
    g.fillRoundedRectangle(print.expanded(3),8);
    inlay(g,p,print,6);
    for (float inset : {0.f, 4.f})
    {
        const float edge=x-8-inset;
        g.setColour(accent.withAlpha(inset==0 ? 0.68f : 0.30f));
        g.drawLine(edge+7,top,edge,top+21,1.1f);
        g.drawLine(edge,top+21,edge,bottom-21,1.1f);
        g.drawLine(edge,bottom-21,edge+7,bottom,1.1f);
    }
}
} // namespace worship::faceplates
