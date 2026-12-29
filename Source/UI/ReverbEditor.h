#pragma once
#include <JuceHeader.h>
#include <map>
#include <string>
#include "Audio/RigState.h"
#include "DSP/CodexTank.h"

namespace worship
{
class ReverbEditor : public juce::Component
{
public:
    std::function<void()> onEdit, onClose;
protected:
    using Colour = juce::Colour;
    static Colour ice()  { return Colour(0xff80e4dc); }
    static Colour gold() { return Colour(0xffffce89); }
    static Colour ink()  { return Colour(0xff101827); }
    static Colour text() { return Colour(0xffedf6ff); }

    static juce::Font font(float size, bool bold = false)
    {
        return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
    }

    struct Key final : juce::TextButton
    {
        void paintButton(juce::Graphics& g, bool over, bool down) override
        {
            const auto r = getLocalBounds().toFloat().reduced(1);
            const auto accent = (getButtonText() == "GLORY" || getButtonText() == "AURORA") ? gold() : ice();
            g.setColour(getToggleState() ? accent : accent.withAlpha(down ? 0.38f : over ? 0.23f : 0.08f));
            g.fillRoundedRectangle(r, 7);
            g.setColour(accent.withAlpha(over ? 0.95f : 0.46f));
            g.drawRoundedRectangle(r, 7, 1);
            g.setColour(getToggleState() ? ink() : accent);
            g.setFont(font(14, true));
            g.drawText(getButtonText(), getLocalBounds(), juce::Justification::centred);
        }
    };

    struct Dial final : juce::Slider
    {
        std::atomic<float>* source = nullptr;
        int index = 0;
        std::function<juce::String(double)> formatValue;
        juce::String label, tip;

        juce::String valueLabel() const
        {
            if (formatValue) return formatValue(getValue());
            if (index == 1) return juce::String(CodexTank::decaySeconds(static_cast<float>(getValue())), 1) + " s";
            if (index == 0 || index == 13) return juce::String(juce::roundToInt(getValue())) + " ms";
            if (index == 8) return juce::String(juce::roundToInt(getValue())) + " Hz";
            return juce::String(juce::roundToInt(100.0 * getValue())) + "%";
        }

        void paint(juce::Graphics& g) override
        {
            const auto accent = index < 6 || index > 11 ? ice() : gold();
            const auto rect = getLocalBounds();
            const float x = static_cast<float>(rect.getCentreX());
            const float y = 62;
            const float p = static_cast<float>(valueToProportionOfLength(getValue()));
            g.setFont(font(13.5f, true));
            g.setColour(isMouseOverOrDragging() ? accent : text());
            g.drawText(label, rect.withHeight(20), juce::Justification::centred);
            g.setColour(accent);
            g.setFont(font(16, true));
            g.drawText(valueLabel(), rect.withY(101).withHeight(21), juce::Justification::centred);

            constexpr float start = -2.37f;
            const float angle = start + p * 4.74f;
            auto arc = [&](float end, Colour c)
            {
                juce::Path path;
                path.addCentredArc(x, y, 34, 34, 0, start, end, true);
                g.setColour(c);
                g.strokePath(path, juce::PathStrokeType(3.2f, juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));
            };
            arc(-start, Colour(0xff35435a));
            if (p > 0) arc(angle, accent);
            g.setColour(Colour(0xff060b17));
            g.fillEllipse(x - 29, y - 26, 58, 58);
            g.setGradientFill(juce::ColourGradient(Colour(0xff3c485e), x, y - 27, Colour(0xff172032), x, y + 23, false));
            g.fillEllipse(x - 28, y - 28, 56, 56);
            g.setColour(accent.withAlpha(isMouseOverOrDragging() ? 0.90f : 0.25f));
            g.drawEllipse(x - 28, y - 28, 56, 56, 1);
            g.setColour(text());
            const float dx = std::sin(angle), dy = -std::cos(angle);
            g.drawLine(x + 12 * dx, y + 12 * dy, x + 24 * dx, y + 24 * dy, 2.7f);
        }
    };


    static const juce::Image& getCachedBackdropArt(const char* fileName)
    {
        static std::map<std::string, juce::Image> cache;
        static const juce::Image empty;
        if (fileName == nullptr || *fileName == '\0')
            return empty;
        const std::string key(fileName);
        if (const auto it = cache.find(key); it != cache.end())
            return it->second;

        juce::Image loaded;
        const auto exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
        const juce::File candidates[] = {
            exeDir.getChildFile("Assets").getChildFile("Hardware").getChildFile(fileName),
            exeDir.getParentDirectory().getChildFile("Assets").getChildFile("Hardware").getChildFile(fileName),
            exeDir.getParentDirectory().getParentDirectory().getChildFile("Assets").getChildFile("Hardware").getChildFile(fileName),
            juce::File::getCurrentWorkingDirectory().getChildFile("Assets").getChildFile("Hardware").getChildFile(fileName)
        };
        for (const auto& f : candidates)
        {
            if (f.existsAsFile())
            {
                loaded = juce::ImageFileFormat::loadFrom(f);
                if (loaded.isValid())
                    break;
            }
        }
        return cache.emplace(key, std::move(loaded)).first->second;
    }

    static void drawBackdrop(juce::Graphics& g,juce::Rectangle<int> box,float rise,float depth,float spread,float waveScale=1.f,const char* artworkPng=nullptr,bool holographic=false)
    {
        {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path clip;
            clip.addRoundedRectangle(box.toFloat(), 20.0f);
            g.reduceClipRegion(clip);

            g.setGradientFill(juce::ColourGradient(Colour(0xff23395a), 0, 0, Colour(0xff0d1321), 0, 270, false));
            g.fillRect(box);

            if (artworkPng != nullptr && *artworkPng != '\0')
            {
                const auto& art = getCachedBackdropArt(artworkPng);
                if (art.isValid())
                {
                    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
                    g.drawImage(art, box.toFloat(),
                                juce::RectanglePlacement::fillDestination | juce::RectanglePlacement::xRight | juce::RectanglePlacement::yBottom);
                    // Ultra-light top-left legibility feather — keeps artworks vivid & bright across the entire panel!
                    g.setGradientFill(juce::ColourGradient(Colour(holographic ? 0x44060b14 : 0x54070d19), 0.0f, 0.0f,
                                                           Colour(holographic ? 0x04060b14 : 0x0a070d19),
                                                           static_cast<float>(box.getWidth()), static_cast<float>(box.getHeight()), false));
                    g.fillRect(box);
                }
            }

            if (holographic)
            {
                // Subtle iridescent prism sheen sweeping across the top bezel of HEX+
                juce::ColourGradient sheen(Colour(0x1880e4dc), 0.0f, 0.0f, Colour(0x18ffce89), static_cast<float>(box.getWidth()), 110.0f, false);
                sheen.addColour(0.38, Colour(0x1ac084fc));
                sheen.addColour(0.68, Colour(0x16f472b6));
                g.setGradientFill(sheen);
                g.fillRect(box.withHeight(110));
            }
        }
        if (holographic)
        {
            juce::ColourGradient holoEdge(Colour(0xd080e4dc), 0.0f, 0.0f,
                                          Colour(0xd0ffce89), static_cast<float>(box.getWidth()), static_cast<float>(box.getHeight()), false);
            holoEdge.addColour(0.32, Colour(0xd0a78bfa));
            holoEdge.addColour(0.64, Colour(0xc8f472b6));
            g.setGradientFill(holoEdge);
            g.drawRoundedRectangle(box.toFloat().reduced(0.8f), 20.0f, 1.8f);
        }
        else
        {
            g.setColour(gold().withAlpha(0.45f));
            g.drawRoundedRectangle(box.toFloat().reduced(0.7f), 20, 1.4f);
        }
        // A stylised ridge follows the shape controls; this is not a level meter.
        for (int k = 0; k < 115; ++k)
        {
            g.setColour(text().withAlpha(0.14f + 0.08f * static_cast<float>(k % 5)));
            g.fillEllipse(12.0f + static_cast<float>((k * 137) % 830),
                          7.0f + static_cast<float>((k * k * 17 + 13) % 118), 1.2f, 1.2f);
        }
        for (int row = 0; row < 20; ++row)
        {
            juce::Path wave;
            const float t = static_cast<float>(row) / 19;
            for (int i = 0; i <= 210; ++i)
            {
                const float u = static_cast<float>(i) / 210;
                const float v = u - (0.31f + 0.24f * rise + t * 0.18f);
                const float h = std::exp(-v * v * (22.0f - spread * 8.0f));
                const float y = waveScale*(119 + 12 * t - h * (53 - t * 28 + (5 + depth * 9) * std::sin(26 * u - 7 * t)));
                if (i == 0) wave.startNewSubPath(14, y);
                else wave.lineTo(14 + u * 828, y);
            }
            g.setColour(ice().interpolatedWith(gold(), t).withAlpha(0.38f - t * 0.18f));
            g.strokePath(wave, juce::PathStrokeType(1.0f));
        }
    }
};
}
