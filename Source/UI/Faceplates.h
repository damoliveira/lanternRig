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
    juce::uint32 led, lacquer;

    juce::Colour accent() const { return juce::Colour(led); }
    juce::Colour base() const { return juce::Colour(lacquer); }
    bool light() const { return base().getPerceivedBrightness() > 0.62f; }
    juce::Colour ink() const { return juce::Colour(light() ? 0xff121820 : 0xfffffbf1); }
};

// Tile order is fixed in the art files. Model order follows RigState, including legacy IDs.
inline constexpr Plate drives[] {
    { 0, C::Green,  "TS8",           "OVERDRIVE", 0xff68fa87, 0xff087442 },
    { 1, C::Orange, "BB PREAMP",     "OVERDRIVE", 0xffff963d, 0xffb34617 },
    { 2, C::Blue,   "NAM DRIVE",     "CAPTURE",   0xff57cbff, 0xff123655 },
    { 3, C::Yellow, "KLON",          "OVERDRIVE", 0xffffc554, 0xff735016 },
    { 4, C::Blue,   "TIMMY",         "OVERDRIVE", 0xff85e2ff, 0xff195995 },
    { 5, C::Yellow, "MORNING GLORY", "OVERDRIVE", 0xffffdc87, 0xffd5ac55 },
    { 6, C::White,  "OCD",           "OVERDRIVE", 0xffe6e9fc, 0xffe1dfd2 },
    { 7, C::Black,  "RAT",           "DISTORTION",0xffff525b, 0xff16151b },
    { 8, C::Red,    "BIG MUFF",      "FUZZ",      0xffff5430, 0xffa93025 },
    { 9, C::Red,    "FUZZ FACE",     "FUZZ",      0xffff4657, 0xff941d32 },
    {10, C::Orange, "EP BOOSTER",    "PREAMP",    0xffffa64f, 0xff292329 }
};
inline constexpr Plate gate {11,C::Black,"NOISE GATE","DYNAMICS",0xffb9b8cc, 0xff1a1e28};
inline constexpr Plate compressors[] {
    {12, C::Red,    "DYNA OTA",     "COMPRESSOR", 0xffff5b4b, 0xffa82328 },
    {13, C::Yellow, "OPTICAL",      "COMPRESSOR", 0xffffcb46, 0xff866013 },
    {14, C::Blue,   "1176 FET",     "COMPRESSOR", 0xff60b1ff, 0xff1a4375 },
    {15, C::White,  "VCA STUDIO",   "COMPRESSOR", 0xffe7e1d7, 0xffc7d4d8 }
};
inline constexpr Plate swell {16,C::Green,"AUTO SWELL","VOLUME",0xff5cfaca, 0xff0c5351};
inline constexpr Plate boost {17,C::Yellow,"SOLO BOOST","LEVEL",0xffffd140, 0xff683415};
inline constexpr Plate pitch[] {
    {18, C::Red,    "POG",          "POLY OCTAVE", 0xffff4559, 0xff902233 },
    {19, C::Red,    "WHAMMY",       "PITCH",       0xffff6233, 0xffb42621 },
    {20, C::Indigo, "OCTAVE",       "SUB OCTAVE",  0xffa38aff, 0xff452667 }
};
inline constexpr Plate wah[] {
    {21, C::Blue,   "CRY CLASSIC",  "WAH", 0xff83baff, 0xff24262b },
    {22, C::Yellow, "VOX VOCAL",    "WAH", 0xffffc061, 0xff725027 },
    {23, C::Green,  "FUNK ENV",     "WAH", 0xff96fd5b, 0xff0a5740 }
};
inline constexpr Plate mods[] {
    {24, C::Blue,    "STEREO CHORUS", "MODULATION", 0xff65deff, 0xff92cdda },
    {25, C::Red,     "HARMONIC TREM", "MODULATION", 0xffff6a45, 0xff6e211d },
    {26, C::Yellow,  "OPTICAL TREM",  "MODULATION", 0xffffd058, 0xff583919 },
    {27, C::Indigo,  "MICROPITCH",    "MODULATION", 0xffad91ff, 0xff30356f },
    {28, C::Orange,  "PHASER",        "MODULATION", 0xffff9341, 0xffad4513 }
};
inline constexpr Plate delays[] {
    {29, C::Blue,    "DUAL STEREO",  "DELAY", 0xff85baff, 0xff152f68 },
    {30, C::White,   "DIGITAL",      "DELAY", 0xffcbf8ff, 0xffd9e3ec },
    {31, C::Red,     "ANALOG BBD",   "DELAY", 0xffff4359, 0xff8b1f39 },
    {32, C::Green,   "TAPE ECHO",    "DELAY", 0xff6df1a3, 0xff114534 },
    {33, C::Orange,  "MULTI-HEAD",   "DELAY", 0xffff9942, 0xff68412a },
    {34, C::Violet,  "PING-PONG",    "DELAY", 0xffff75e4, 0xff5e3065 },
    {35, C::Blue,    "DUCKING",      "DELAY", 0xff52cdff, 0xff083c50 },
    {36, C::Indigo,  "REVERSE",      "DELAY", 0xffb79aff, 0xff322354 }
};
inline constexpr Plate reverbs[] {
    {37, C::Blue,   "HALL",       "REVERB", 0xff629fff, 0xff252654 },
    {38, C::White,  "PLATE",      "REVERB", 0xffe9f4ff, 0xff495864 },
    {39, C::Blue,   "CLOUD",      "REVERB", 0xff72d4ff, 0xff185082 },
    {40, C::Violet, "SHIMMER",    "REVERB", 0xfff18dfd, 0xff5f296f },
    {41, C::Orange, "ROOM",       "REVERB", 0xffffb154, 0xff653324 },
    {42, C::Green,  "SPRING",     "REVERB", 0xff64ffc0, 0xff125548 },
    {43, C::Red,    "SUPERNOVA",  "REVERB", 0xffff654b, 0xff771c30 },
    {44, C::Indigo, "CODEX",      "REVERB", 0xffab8cfa, 0xff291952 },
    {45, C::White,  "HEX",        "REVERB", 0xffcefcff, 0xff272047 }
};
static_assert(std::size(drives)==lastOdModel+1 && std::size(delays)==int(DelayMode::Count)
              && std::size(reverbs)==int(ReverbMode::Count));

template<size_t Count>
inline const Plate& at(const Plate (&list)[Count], int mode)
{
    return list[std::clamp(mode,0,int(Count)-1)];
}

inline const Plate* resolve(N kind, const RigState& s, int fx = -1)
{
    switch (kind)
    {
        case N::Comp:      return &at(compressors,s.compType);
        case N::Bb:        return &at(drives,s.od1Model);
        case N::Ts8:       return &at(drives,s.od2Model);
        case N::Pog:       return &at(pitch,fx<0 ? s.fxMode.load() : fx);
        case N::Whammy:    return &pitch[1];
        case N::Wah:       return &at(wah,s.wahVoice);
        case N::SoloBoost: return &boost;
        case N::Swell:     return &swell;
        case N::Mod:       return &at(mods,s.modMode);
        case N::Mod2:      return &at(mods,s.mod2Mode);
        case N::Delay:     return &at(delays,s.delayMode);
        case N::Delay2:    return &at(delays,s.delay2Mode);
        case N::Reverb:    return &at(reverbs,s.reverbMode);
        case N::Reverb2:   return &at(reverbs,s.reverb2Mode);
        case N::Gate:      return &gate;
        default:           return nullptr;
    }
}

// The sheets contain coverage, not colour. The same ink can follow the
// brushed finish without reproducing a rectangular backing on the pedal.
struct Sheet { const char* name; int x1, x2, y1, y2; };
inline constexpr Sheet sheets[] {
    { "foil_drives.png",   333,666,333,666 },
    { "foil_dynamics.png", 333,666,333,666 },
    { "foil_pitch.png",    333,666,333,666 },
    { "foil_echo.png",     333,666,333,666 },
    { "foil_space.png",    333,666,333,666 }
};
inline constexpr int hexTile = int(std::size(sheets))*9;
enum class Layout { horizontal, vertical };
using Point = juce::Point<float>;
using Box = juce::Rectangle<float>;
using Colour = juce::Colour;
using Graphics = juce::Graphics;
constexpr auto tau = juce::MathConstants<float>::twoPi;

inline const juce::Image& stencil(int tile)
{
    static std::array<juce::Image,hexTile> masks;
    auto& mask = masks.at(size_t(tile));
    if (mask.isValid()) return mask;
    const auto& sheet = sheets[tile/9];
    const auto& src = HardwareAssets::getCachedImage(sheet.name);
    if (!src.isValid()) return mask;
    const int x[] {0, sheet.x1, sheet.x2, 1000}, y[] {0, sheet.y1, sheet.y2, 1000};
    const int col = tile%3, row = (tile%9)/3;
    auto bounds = juce::Rectangle<int>::leftTopRightBottom(
        x[col]*src.getWidth()/1000, y[row]*src.getHeight()/1000,
        x[col+1]*src.getWidth()/1000, y[row+1]*src.getHeight()/1000).reduced(3);
    mask = juce::Image(juce::Image::SingleChannel,bounds.getWidth(),bounds.getHeight(),
                       false,juce::SoftwareImageType());
    juce::Image::BitmapData pixels(src,juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData alpha(mask,juce::Image::BitmapData::writeOnly);
    for (int j=0; j<alpha.height; ++j)
    {
        auto* dst = alpha.getLinePointer(j);
        for (int i=0; i<alpha.width; ++i)
        {
            const int white = pixels.getPixelColour(i+bounds.getX(),j+bounds.getY()).getGreen();
            dst[i] = juce::uint8(std::clamp((white-12)*255/226,0,255));
        }
    }
    return mask;
}

inline Point polar(Point c,float r,float angle)
{
    return c + Point{r*std::sin(angle),-r*std::cos(angle)};
}

inline void star(Graphics& g, Point c, float radius, int points = 4)
{
    juce::Path p;
    p.addStar(c,points,radius*(points==4 ? .23f : .42f),radius);
    g.fillPath(p);
}

inline Box square(Point centre, float radius)
{
    return {centre.x-radius,centre.y-radius,radius*2,radius*2};
}

// Engraving to the left, in the negative space between the lamp and switch.
inline void insignia(Graphics& g,C corps, Point c,float size,Colour foil)
{
    Graphics::ScopedSaveState scope(g);
    g.addTransform(juce::AffineTransform::scale(size/50.f).translated(c.x,c.y));
    g.setColour(foil.withAlpha(.85f));
    auto ring = [&](float r,float stroke) { g.drawEllipse(-r,-r,2*r,2*r,stroke); };
    auto bar = [&](float x,float y,float u,float v,float t=2.f) {g.drawLine(x,y,u,v,t);};
    auto arc = [&](float x,float y,float d,float a,float b)
    {
        juce::Path p;
        p.addCentredArc(x,y,d,d,0,a*tau,b*tau,true);
        g.strokePath(p,juce::PathStrokeType(2.5f));
    };
    switch (corps)
    {
        case C::Green:
            ring(12,4);
            for (float y : {-16.f,16.f}) bar(-17,y,17,y,4);
            break;
        case C::Blue:
            ring(10,3);
            for (float m : {-1.f,1.f})
            {
                bar(-12,14*m,12,14*m,2.8f);
                for (float dx : {-1.f,1.f}) bar(12*dx,14*m,18*dx,6*m,2.8f);
            }
            break;
        case C::Yellow:
            ring(9,3);
            arc(0,0,17,-.14f,.14f);
            for(float d : {-1.f,1.f})
            {
                bar(0,-9,11*d,-14,2.7f);
                bar(6*d,7,13*d,14,3);
                bar(14*d,2,10*d,17,2.7f);
            }
            break;
        case C::Red:
            ring(9,3.5f);
            for(float d : {-1.f,1.f})
            {
                bar(4*d,-8,16*d,-15,3);
                bar(16*d,-15,15*d,1,3);
                bar(15*d,1,8*d,15,3);
                bar(8*d,15,4*d,7,3);
            }
            break;
        case C::Orange:
            ring(7,3);
            for(int i=0;i<6;++i)
            {
                const auto a = float(i)*tau/6;
                g.drawLine({polar({},8,a),polar({},17,a)},2.5f);
                g.drawLine({polar({},17,a),polar({},13,a+.43f)},2.5f);
            }
            break;
        case C::Violet: star(g,{},20,8); break;
        case C::Indigo:
            ring(7,2.7f);
            for(float d : {-1.f,1.f})
            {
                bar(15*d,-14,11*d,12,3);
                bar(11*d,12,3*d,17,3);
                bar(4*d,-16,13*d,-4,3);
            }
            break;
        case C::White:
            ring(6,2.3f);
            for(int i=-3;i<=3;++i)
            {
                float a = float(i)*.39f;
                g.drawLine({polar({},9,a),polar({},19,a)},2);
            }
            arc(0,-3,15,.29f,.71f);
            break;
        case C::Black:
            arc(0,0,15,.2f,.8f);
            for(int i=-1;i<=1;++i) bar(i*7.f,-14,i*7.f,4,3.2f);
            bar(-14,-14,14,-14,2.2f);
            break;
        default: break;
    }
    g.setColour(foil.withAlpha(.44f));
    ring(22,.8f);
    for (int i=0; i<4; ++i) star(g,polar({},23,i*tau/4),2.9f);
}

// A six-voice rose window. Each pair of facets shares a vertex on the inner hexagon.
inline void rose(Graphics& g, Point c,float r, Colour foil)
{
    static constexpr juce::uint32 colours[] {
        0xffff7080,0xffffbd49,0xff70ebb1,0xff45ccff,0xffa597ff,0xffff8cf2
    };
    for (int i=0;i<12;++i)
    {
        const float a=tau*i/12.f, half=tau/24;
        juce::Path facet;
        facet.startNewSubPath(polar(c,r*.19f,a));
        facet.lineTo(polar(c,r*.61f,a-half));
        facet.lineTo(polar(c,r*.93f,a));
        facet.lineTo(polar(c,r*.61f,a+half));
        facet.closeSubPath();
        g.setColour(Colour(colours[i%6]).withAlpha(.38f));
        g.fillPath(facet);
        g.setColour(foil.withAlpha(.87f));
        g.strokePath(facet,juce::PathStrokeType(1.1f));
        g.drawLine({polar(c,r*.93f,a),polar(c,r*1.18f,a+half)},.8f);
        g.drawLine({polar(c,r*.93f,a),polar(c,r*1.18f,a-half)},.8f);
    }
    for (float t : {.2f,.68f,1.f,1.18f}) g.drawEllipse(square(c,t*r),1.2f);
    star(g,c,.18f*r,8);
}

// The pattern is rendered once for the visible size. Hardware, text and LEDs
// are separate JUCE controls and never baked into the print.
inline void silkscreen(Graphics& g, const Plate& p, Box r, Layout layout)
{
    const float w=r.getWidth(), h=r.getHeight(), edge=std::min(w,h);
    const bool portrait=layout==Layout::vertical;
    const bool ambience=p.tile>=37;
    const bool repeat=p.tile>=29 && p.tile<37;
    const bool wahPrint=p.tile>=21 && p.tile<24;
    const bool pale=p.light();
    const auto black=Colour(0xff070814);
    const auto metal=p.base();
    const auto accent=p.accent();
    const auto foil=pale ? Colour(0xff1c2431)
                         : Colour(0xffffdda0).interpolatedWith(accent,.24f);
    const auto cold=pale ? Colour(0xff224a67) : accent.interpolatedWith(juce::Colours::white,.39f);
    const float radius = portrait ? w*.36f : edge*.237f;
    const Point c=portrait ? Point{w*.50f,h*.50f} : Point{w-radius*1.22f,radius*1.23f};
    juce::Random rng(9413 + p.tile*113);
    auto body = juce::ColourGradient(metal.brighter(.12f),0,0,metal.interpolatedWith(black,pale?.12f:.43f),w*.17f,h,false);
    body.addColour(.34,metal);
    body.addColour(.81,metal.interpolatedWith(black,pale?.10f:.35f));
    g.setGradientFill(body);
    g.fillAll();
    // Brushed powder coat. Thin, staggered strokes keep the grain subtle at high DPI.
    for (int i=0;i<int(h*4);++i)
    {
        const float x=rng.nextFloat()*w*1.4f-.4f*w;
        const float y=rng.nextFloat()*h;
        g.setColour((rng.nextBool()?juce::Colours::white:black).withAlpha(.025f+rng.nextFloat()*.045f));
        g.drawLine(x,y,x+w*(.14f+rng.nextFloat()*.45f),y,.44f);
    }
    auto glow = juce::ColourGradient(cold.withAlpha(pale?.09f:.21f),c.x,c.y,
                                    cold.withAlpha(0.f),c.x-radius*2.9f,c.y,true);
    g.setGradientFill(glow);
    g.fillRect(r);
    if (wahPrint)
    {
        // The treadle grooves arc open towards the sweep.
        for(int i=-16;i<=16;++i)
        {
            const float offset=i*5.4f;
            g.setColour(cold.withAlpha(i%4==0?.19f:.085f));
            g.drawLine(0,h*.58f+offset,c.x,c.y+offset*.18f,1.f);
        }
    }
    else if (p.tile>=18 && p.tile<=36)
    {
        // Pitch, modulation and time effects use the travel of their waveforms.
        const int count = repeat ? 7 : 5;
        for(int j=0;j<count;++j)
        {
            juce::Path wave;
            for(int k=0;k<=180;++k)
            {
                const float u=k/180.f;
                const float power=std::sin(u*tau*.5f);
                const float theta=tau*(u*(1.1f+.27f*(p.tile%5))+.041f*j);
                const float env=repeat ? 1.f-u : 1.f;
                const float y=(1-u)*h*(.72f-.048f*j)+u*c.y+h*.26f*std::sin(theta)*power*env;
                if(k==0) wave.startNewSubPath(0,y);
                else wave.lineTo(u*c.x,y);
            }
            g.setColour((j%2 ? cold:foil).withAlpha(.16f));
            g.strokePath(wave,juce::PathStrokeType(j==0 ? 1.45f:.8f));
        }
    }
    else if (!ambience)
    {
        // Long stepped Art Deco traces recall the input and output paths.
        for (int i=0;i<5;++i)
        {
            float y=h*.76f+i*5.f;
            float x=w*.21f+i*12;
            juce::Path line;
            line.startNewSubPath(0,y);
            line.lineTo(x,y);
            line.lineTo(x+h*.23f,y-h*.23f);
            line.lineTo(c.x-radius*1.65f,y-h*.23f);
            line.lineTo(c.x-radius*.75f,c.y+i*3);
            g.setColour((i%2?cold:foil).withAlpha(i==0?.23f:.13f));
            g.strokePath(line,juce::PathStrokeType(i==0?1.6f:.8f));
        }
    }
    if (ambience || p.tile==5 || p.tile==16 || p.tile==17)
    {
        const int n = int(w*h/1260);
        for(int i=0;i<n;++i)
        {
            Point pt {rng.nextFloat()*w,rng.nextFloat()*h};
            if(pt.getDistanceFrom(c)<radius || pt.y<10 || pt.y>h-10) continue;
            g.setColour((i%3?foil:cold).withAlpha(.23f+.42f*rng.nextFloat()));
            if (i%8==0) star(g,pt,2.7f+2.4f*rng.nextFloat());
            else g.fillEllipse(square(pt,.44f+.65f*rng.nextFloat()));
        }
    }

    const int divisions = ambience ? 12 : repeat ? 16 : 8+(p.tile%3)*2;
    // Lines of force and orbital tracks extend under the controls, with no panel seam.
    for(int i=0;i<divisions;++i)
    {
        const float a=tau*i/divisions;
        const auto point=polar(c,radius*1.13f,a);
        g.setColour(foil.withAlpha(.34f));
        g.drawLine({point,polar(c,radius*(i%2?1.8f:2.8f),a)},.8f);
        if (ambience)
        {
            g.drawLine({point,polar(c,radius*1.49f,a+tau/(2*divisions))},.85f);
            g.drawLine({point,polar(c,radius*1.49f,a-tau/(2*divisions))},.85f);
        }
        g.setColour((i%2?foil:cold).withAlpha(.73f));
        if (i%3==0) star(g,point,4.2f);
        else g.fillEllipse(square(point,1.75f));
    }
    for(float v : {1.06f,1.21f,1.49f,1.54f,2.12f,2.69f})
    {
        g.setColour((v<1.5f ? foil:cold).withAlpha(v<=1.21f?.46f:.21f));
        g.drawEllipse(square(c,v*radius),v==1.21f?1.4f:.75f);
    }
    if(repeat || wahPrint || p.tile<12)
        for (int i=0;i<96;++i)
        {
            const float a=tau*i/96;
            g.setColour(foil.withAlpha(.48f));
            g.drawLine({polar(c,radius*1.26f,a),polar(c,radius*(i%4?1.31f:1.39f),a)},.9f);
        }

    if (p.tile==hexTile) rose(g,c,radius*.87f,foil);
    else
    {
        const auto& art=stencil(p.tile);
        const auto target=square(c,radius);
        juce::ColourGradient ink(foil.withAlpha(.96f),target.getX(),target.getY(),
                                 cold.withAlpha(.78f),target.getRight(),target.getBottom(),false);
        ink.addColour(.46,foil.interpolatedWith(p.ink(),.38f).withAlpha(.94f));
        if (portrait) ink.multiplyOpacity(.8f);
        g.setGradientFill(ink);
        g.setImageResamplingQuality(Graphics::highResamplingQuality);
        g.drawImage(art,target,juce::RectanglePlacement::centred,true);
    }

    if (!portrait && h>134)
    {
        const Point emblem {51,h*.435f};
        const float d=std::min(56.f,h*.245f);
        insignia(g,p.corps,emblem,d,foil);
        for(float sign:{-1.f,1.f})
        {
            const float a=emblem.y+sign*(d*.54f);
            const float b=sign<0?48.f:h-90.f;
            if ((b-a)*sign>7.f)
            {
                g.setColour(foil.withAlpha(.57f));
                g.drawLine(51,a,51,b,.85f);
                star(g,{51,b},3.6f);
            }
        }
    }
    for(float sx : {-1.f,1.f})
        for(float sy : {-1.f,1.f})
        {
            if (!portrait && sx<0 && sy>0) continue;
            Point corner {sx>0?9.f:w-9.f,sy>0?8.f:h-8.f};
            for(int j=0;j<2;++j)
            {
                const auto start=corner+Point{sx*(15+4*j),sy*float(j*4)};
                g.setColour((j==0?foil:cold).withAlpha(j==0?.84f:.56f));
                g.drawLine({start,start+Point{sx*(j==0?43.f:25.f),0}},j==0?1.3f:.8f);
                g.drawLine({corner+Point{sx*float(j*4),sy*16},corner+Point{sx*float(j*4),sy*(j==0?39.f:29.f)}},.95f);
            }
            star(g,corner+Point{sx*17.f,sy*6.f},2.8f);
        }
}

// Taper the print under lettering, leaving the brushed finish visible between controls.
inline void protectLabel(Graphics& g,const Plate& plate,Box area)
{
    if (area.isEmpty()) return;
    Graphics::ScopedSaveState guard(g);
    const auto base=plate.base();
    const auto mid=area.getCentre();
    const float radius=area.getHeight()*.95f;
    g.addTransform(juce::AffineTransform::scale(area.getWidth()*.62f/radius,1.f,mid.x,mid.y));
    juce::ColourGradient fade(base.withAlpha(.88f),mid.x,mid.y,base.withAlpha(0.f),mid.x+radius,mid.y,true);
    fade.addColour(.52,base.withAlpha(.79f));
    g.setGradientFill(fade);
    g.fillEllipse(square(mid,radius));
}

class Finish
{
public:
    void draw(Graphics& g,const Plate& p,Box bounds,Layout orientation)
    {
        if (bounds.isEmpty()) return;
        auto size=bounds.toNearestInt().withPosition(0,0);
        if (tile!=p.tile || size!=lastSize || orientation!=lastOrientation)
        {
            tile=p.tile;
            lastSize=size;
            lastOrientation=orientation;
            cache=juce::Image(juce::Image::RGB,size.getWidth()*2,size.getHeight()*2,false,juce::SoftwareImageType());
            Graphics print(cache);
            print.addTransform(juce::AffineTransform::scale(2));
            silkscreen(print,p,size.toFloat(),orientation);
        }
        Graphics::ScopedSaveState guard(g);
        g.setOpacity(1.f);
        g.setImageResamplingQuality(Graphics::mediumResamplingQuality);
        g.drawImage(cache,bounds,juce::RectanglePlacement::stretchToFit);
    }
private:
    int tile=-1;
    juce::Image cache;
    juce::Rectangle<int> lastSize;
    Layout lastOrientation=Layout::horizontal;
};
} // namespace worship::faceplates
