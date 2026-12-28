#pragma once
#include <JuceHeader.h>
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


    static void drawBackdrop(juce::Graphics& g,juce::Rectangle<int> box,float rise,float depth,float spread,float waveScale=1.f)
    {
        g.setGradientFill(juce::ColourGradient(Colour(0xff23395a), 0, 0, Colour(0xff0d1321), 0, 270, false));
        g.fillRoundedRectangle(box.toFloat(), 20);
        g.setColour(Colour(0xff496279));
        g.drawRoundedRectangle(box.toFloat().reduced(0.7f), 20, 1.4f);
        // A stylised ridge follows the shape controls; this is not a level meter.
        for (int k = 0; k < 115; ++k)
        {
            g.setColour(text().withAlpha(0.16f + 0.09f * static_cast<float>(k % 5)));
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
            g.setColour(ice().interpolatedWith(gold(), t).withAlpha(0.42f - t * 0.19f));
            g.strokePath(wave, juce::PathStrokeType(1.0f));
        }
    }
};
}
