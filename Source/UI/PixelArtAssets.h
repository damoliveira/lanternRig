#pragma once

#include <JuceHeader.h>
#include <array>

namespace worship
{

/**
 * Green Lantern Corps High-Bit Pixel Art palette ("Oa Command Deck / Power Ring").
 * Strict Anti-Halation / Astigmatism-Safe HD-2D dark emerald surfaces (NEVER pure #000000,
 * NEVER neon #00FF00 body text!) with Emotional Spectrum module accents.
 */
namespace PixelPalette
{
    // Deep Oa Cosmic Space & Dark Emerald Armor Surfaces
    inline const juce::Colour bgCanvas      { 0xFF090F12 }; // Deep Cosmic Oa Obsidian
    inline const juce::Colour bgHudBar      { 0xFF101C20 }; // Oa Sector 2814 Command Deck HUD
    inline const juce::Colour bgSubBar      { 0xFF10191D }; // Bank / Patch RPG Bar
    inline const juce::Colour panelBody     { 0xFF162427 }; // Dark Emerald Slate Armor
    inline const juce::Colour panelBodyOff  { 0xFF121D21 }; // Dimmed Bypassed Emerald Armor
    inline const juce::Colour panelWell     { 0xFF0E171B }; // Recessed Emerald Well (never pure #000)
    inline const juce::Colour outlineDark   { 0xFF293B3F }; // Crisp 2px Obsidian Pixel Outline
    inline const juce::Colour bevelLight    { 0xFF34514D }; // Emerald Willpower Inner Bevel
    inline const juce::Colour bevelShadow   { 0xFF060E0B }; // Bottom/Right Inner Shadow

    // Astigmatism-Friendly Anti-Halation Text Palette (Zero neon glare, >= 7:1 contrast!)
    inline const juce::Colour textPrimary   { 0xFFEAF5EF }; // Soft Mint-Alabaster (Titles, Active Values)
    inline const juce::Colour textSecondary { 0xFFBCD4C8 }; // Cool Sage Mist (Knob Labels, Inactive Tabs)
    inline const juce::Colour textMuted     { 0xFF91A9AA }; // Slate Pine (Muted/Disabled — still legible!)
    inline const juce::Colour textDarkInk   { 0xFF07120E }; // Dark Obsidian ink on bright emerald/gold buttons
    inline const juce::Colour textShadow    { 0xFF293B3F }; // Crisp 1px drop shadow behind light text
    inline const juce::Colour textGold      { 0xFFF6CB88 }; // Solar Gold / RPG Highlight
    inline const juce::Colour learnGold     { 0xFFFFCF8B }; // MIDI Learn Pulsing Solar Gold

    // Lantern Emotional Spectrum Accents per Module (Instant 1-Meter Recognition)
    inline const juce::Colour emeraldWill   { 0xFF3FD99C }; // Willpower Emerald Primary
    inline const juce::Colour emeraldRing   { 0xFF66E0B1 }; // Power Ring Radiant Emerald
    inline const juce::Colour emeraldMint   { 0xFF4ADE80 }; // Active Power Ring Aura
    inline const juce::Colour hopeBlue      { 0xFF77DDCB }; // Hope Blue (Reverb / Comp)

    inline const juce::Colour inputCyan     { 0xFF66E0B1 }; // Willpower Emerald-Mint (Gate / Core HUD)
    inline const juce::Colour compSkyBlue   { 0xFF77DDCB }; // Hope Blue (Parallel Comp)
    inline const juce::Colour pogViolet     { 0xFF8FCAC9 }; // Compassion Indigo / Violet (POG)
    inline const juce::Colour pogPink       { 0xFFE879F9 };
    inline const juce::Colour whammyRed     { 0xFFEF4444 }; // Rage Crimson (Whammy / Clip / REC)
    inline const juce::Colour whammyGold    { 0xFFF6CB88 };
    inline const juce::Colour wahLime       { 0xFFEC4899 }; // Star Sapphire Magenta (Wah / Auto-Wah)
    inline const juce::Colour wahMagenta    { 0xFFF472B6 };
    inline const juce::Colour fusionRoyal   { 0xFF8FCAC9 }; // Compassion Violet (Fusion ODS)
    inline const juce::Colour ts8Emerald    { 0xFF3FD99C }; // Willpower Emerald Ring (TS8)
    inline const juce::Colour ts8Glow       { 0xFF4ADE80 }; // Power Ring Mint Glow
    inline const juce::Colour bbGold        { 0xFFECB977 }; // Solar Gold (BB Preamp / Solo Boost)
    inline const juce::Colour bbRoyalBlue   { 0xFFF6CB88 };
    inline const juce::Colour ampCrimson    { 0xFF49D8A1 }; // Oa Emerald Amp Command Deck
    inline const juce::Colour ampTubeAmber  { 0xFFF4C18B }; // Classic Warm Tube Filament
    inline const juce::Colour cabCopper     { 0xFFEABD8B }; // Warm Amber / Orange (Dual Cab IR)
    inline const juce::Colour cabSilver     { 0xFFCBD5E1 };
    inline const juce::Colour modMagenta    { 0xFF8FCAC9 }; // Compassion Violet (Stereo Mod / MicroPitch)
    inline const juce::Colour modCyan       { 0xFF77DDCB };
    inline const juce::Colour delayTeal     { 0xFF5FD4B0 }; // Hope Teal (Stereo Delay)
    inline const juce::Colour delayNeon     { 0xFF8CEACA };
    inline const juce::Colour reverbIndigo  { 0xFF77DDCB }; // Hope Blue (Stereo Reverb / Cloud / Freeze)
    inline const juce::Colour reverbStar    { 0xFFFFCF8B };
    inline const juce::Colour padGold       { 0xFFF6C884 }; // Solar Gold (12-Key Worship Pads)
    inline const juce::Colour outputEmerald { 0xFF3FD99C }; // Willpower Power Battery Output
}

/**
 * Pre-rendered offscreen High-Bit Pixel Art sprite atlas & pixel-grid drawing helpers.
 *
 * ALL juce::Image assets are generated ONCE in the constructor so paint() performs
 * ZERO image allocations and blits purely via nearest-neighbor (lowResamplingQuality).
 */
namespace LanternUI
{
inline const juce::Colour mint(0xff68e6b1), gold(0xffffce8b), line(0xff2b4143), muted(0xff9bb4b4);

inline void dial(juce::Graphics& g, juce::Rectangle<float> bounds, float fraction,
                 juce::Colour accent, bool focused)
{
    const float radius = std::max(2.0f, std::min(bounds.getWidth(), bounds.getHeight()) * 0.46f);
    const float x = bounds.getCentreX(), y = bounds.getCentreY();
    const float angle = -2.37f + 4.74f * fraction;
    const float thick = std::clamp(radius * 0.095f, 1.7f, 4.0f);
    auto arc = [&](float end, juce::Colour colour)
    {
        juce::Path p;
        p.addCentredArc(x, y, radius, radius, 0, -2.37f, end, true);
        g.setColour(colour);
        g.strokePath(p, juce::PathStrokeType(thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    arc(2.37f, juce::Colour(0xff354a50));
    if (fraction > 0.001f) arc(angle, accent);
    const float r = radius * 0.81f;
    const auto cap = juce::Rectangle<float>(x-r,y-r,r*2,r*2);
    g.setColour(juce::Colours::black.withAlpha(0.34f));
    g.fillEllipse(cap.translated(0,2));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff394e52), x, y-r, juce::Colour(0xff142126), x, y+r, false));
    g.fillEllipse(cap);
    g.setColour(accent.withAlpha(focused ? 0.95f : 0.23f));
    g.drawEllipse(cap, 1);
    const float dx = std::sin(angle)*r, dy = -std::cos(angle)*r;
    g.setColour(juce::Colour(0xffeffff9));
    g.drawLine(x+dx*0.34f, y+dy*0.34f, x+dx*0.87f, y+dy*0.87f, thick*0.92f);
}

inline void mark(juce::Graphics& g, juce::Rectangle<float> r)
{
    const float x = r.getCentreX(), y = r.getCentreY(), s = r.getWidth()/36.0f;
    g.setColour(mint);
    g.drawEllipse(x-15*s,y-15*s,30*s,30*s,2*s);
    for (int k = -2; k <= 2; ++k)
    {
        const float h = (k == 0 ? 9 : (k < 0 ? 6 : 5)) * s / std::max(1,std::abs(k));
        g.fillRoundedRectangle(x + k*4.3f*s - 1.2f*s,y-h,2.4f*s,2*h,s);
    }
}
}

class PixelArtAssets
{
public:
    PixelArtAssets();

    // HD-2D Ultra-Legible Typography (Atkinson Hyperlegible + JetBrains Mono, cached once!)
    juce::Font makeFont(float heightPx, bool bold = false) const;
    juce::Font makeMonoFont(float heightPx, bool bold = true) const;

    // Stage Zoom Text Scale (0 = A 100%, 1 = A+ 115%, 2 = A++ 130%)
    void  setTextSizeMode(int mode) noexcept;
    int   getTextSizeMode() const noexcept { return textSizeMode; }
    float getTextScale() const noexcept    { return textScale; }
    static const char* getTextSizeBadge(int mode) noexcept;

    // Pre-rendered cached pixel art bitmaps (low-res offscreen caches, drawn at exact integer scale)
    const juce::Image& getCanvasTile() const noexcept        { return canvasTile; }     // 128x128 tile
    const juce::Image& getKnobSprite() const noexcept        { return knobSprite; }     // 18x18
    const juce::Image& getFaderCapSprite() const noexcept    { return faderCapSprite; } // 16x10
    const juce::Image& getWorshipEmblem() const noexcept     { return worshipEmblem; }  // 64x64 Lantern Shield (cached!)
    const juce::Image& getLanternBatteryFrame(int frameIdx) const noexcept;             // 20x24, 4 frames (Oa Core!)
    const juce::Image& getEmeraldTubeFrame(int frameIdx) const noexcept;                // 12x18, 4 frames (Emerald Tubes!)

    // 16x16 Heroic Module Emblems
    const juce::Image& getInputShieldIcon() const noexcept   { return inputShieldIcon; }
    const juce::Image& getCompGauntletIcon() const noexcept  { return compGauntletIcon; }
    const juce::Image& getPogPrismIcon() const noexcept      { return pogPrismIcon; }
    const juce::Image& getWhammyBoltIcon() const noexcept    { return whammyBoltIcon; }
    const juce::Image& getWahPrismIcon() const noexcept      { return wahPrismIcon; }
    const juce::Image& getTs8RingIcon() const noexcept       { return ts8RingIcon; }
    const juce::Image& getBbCrestIcon() const noexcept       { return bbCrestIcon; }
    const juce::Image& getModVortexIcon() const noexcept     { return modVortexIcon; }
    const juce::Image& getDelayPortalIcon() const noexcept   { return delayPortalIcon; }
    const juce::Image& getReverbCloudIcon() const noexcept   { return reverbCloudIcon; }
    const juce::Image& getPadHarpIcon() const noexcept       { return padHarpIcon; }
    const juce::Image& getLoopRingIcon() const noexcept      { return loopRingIcon; }
    const juce::Image& getMetronomeGemIcon() const noexcept  { return metronomeGemIcon; }
    const juce::Image& getOutputCoreIcon() const noexcept    { return outputCoreIcon; }
    const juce::Image& getAssignMatrixIcon() const noexcept  { return assignMatrixIcon; }

    // Animated sprites
    const juce::Image& getVacuumTubeFrame(int frameIdx) const noexcept;  // 12x18, 4 frames
    const juce::Image& getCabSpeakerFrame(int frameIdx) const noexcept;  // 16x16, 2 frames
    const juce::Image& getCassetteFrame(int frameIdx) const noexcept;    // 16x16, 2 spinning reel frames!
    const juce::Image& getStarTwinkleFrame(int frameIdx) const noexcept; // 7x7, 3 frames
    const juce::Image& getLedGemSprite(bool lit) const noexcept          { return lit ? ledGemOn : ledGemOff; }

    // -------------------------------------------------------------------------
    // Crisp 2px Macro-Pixel Drawing Primitives (ZERO blur, ZERO soft rounding!)
    // -------------------------------------------------------------------------
    static void drawPixelBlit(juce::Graphics& g,
                              const juce::Image& sprite,
                              int destX, int destY,
                              int integerScale = 2,
                              juce::Colour tintMultiply = juce::Colours::white) noexcept;

    /** Draws an authentic chamfered-corner RPG / 16-bit command deck frame snapped to 2px grid. */
    static void drawPixelFrame(juce::Graphics& g,
                               juce::Rectangle<int> bounds,
                               juce::Colour fillCol,
                               juce::Colour outlineCol,
                               juce::Colour topHighlight,
                               juce::Colour bottomShadow,
                               bool drawHardDropShadow = true) noexcept;

    /** Draws a classic 2x2 Bayer checkerboard dithered header gradient strip. */
    static void drawBayerDitherBar(juce::Graphics& g,
                                   juce::Rectangle<int> area,
                                   juce::Colour leftCol,
                                   juce::Colour rightCol,
                                   int pixelSize = 2) noexcept;

    /** Draws a crisp RPG / arcade chamfered button with pressed pixel-shift. */
    static void drawPixelButton(juce::Graphics& g,
                                juce::Rectangle<int> bounds,
                                juce::Colour bodyCol,
                                juce::Colour accentBorderCol,
                                bool isHovered,
                                bool isPressed,
                                bool isToggledOn) noexcept;

    /** Draws a crisp pulsing gold pixel border around MIDI-learnable targets. */
    static void drawMidiLearnHighlight(juce::Graphics& g,
                                       juce::Rectangle<int> bounds,
                                       bool isArmed,
                                       float pulsePhase) noexcept;

private:
    static juce::Image buildFromAsciiArt(const char* const* rows,
                                         int width, int height,
                                         const std::array<juce::Colour, 128>& palette);

    void buildCanvasTile();
    void buildKnobAndFaderSprites();
    void buildModuleEmblems();
    void buildAnimatedSprites();

    juce::Typeface::Ptr regularTypeface;
    juce::Typeface::Ptr boldTypeface;
    juce::Typeface::Ptr monoSemiBoldTypeface;
    juce::Typeface::Ptr monoBoldTypeface;
    int                 textSizeMode { 0 };
    float               textScale    { 1.0f };

    juce::Image canvasTile;
    juce::Image knobSprite;
    juce::Image faderCapSprite;
    juce::Image worshipEmblem;

    juce::Image inputShieldIcon;
    juce::Image compGauntletIcon;
    juce::Image pogPrismIcon;
    juce::Image whammyBoltIcon;
    juce::Image wahPrismIcon;
    juce::Image ts8RingIcon;
    juce::Image bbCrestIcon;
    juce::Image modVortexIcon;
    juce::Image delayPortalIcon;
    juce::Image reverbCloudIcon;
    juce::Image padHarpIcon;
    juce::Image loopRingIcon;
    juce::Image metronomeGemIcon;
    juce::Image outputCoreIcon;
    juce::Image assignMatrixIcon;

    juce::Image ledGemOn;
    juce::Image ledGemOff;

    std::array<juce::Image, 4> vacuumTubeFrames;
    std::array<juce::Image, 4> emeraldTubeFrames;
    std::array<juce::Image, 4> lanternBatteryFrames;
    std::array<juce::Image, 2> cabSpeakerFrames;
    std::array<juce::Image, 2> cassetteFrames;
    std::array<juce::Image, 3> starTwinkleFrames;
};

} // namespace worship
