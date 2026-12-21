#pragma once
#include <JuceHeader.h>
#include "Audio/RigState.h"
#include "DSP/CodexTank.h"

namespace worship
{
// In-window editor. It owns no audio state and never opens another audio device.
class CodexPanel final : public juce::Component, private juce::Timer
{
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
            const auto accent = getButtonText() == "GLORY" ? gold() : ice();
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
        juce::String label, tip;

        juce::String valueLabel() const
        {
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

    RigState& state;
    bool second;
    std::array<Dial, 14> dials;
    Key glory, close, enabled, hold, trails;
    juce::Rectangle<int> panel;
    juce::String hint;
    std::atomic<bool>& power() { return second ? state.reverb2Enabled : state.reverbEnabled; }
    std::atomic<bool>& freeze() { return second ? state.reverb2Freeze : state.reverbFreeze; }
    std::atomic<bool>& trail() { return second ? state.reverb2Trails : state.reverbTrails; }

    void changed()
    {
        if (onEdit) onEdit();
        repaint();
    }

    void dismiss()
    {
        stopTimer();
        setVisible(false);
        if (onClose) onClose();
    }

    void sync()
    {
        enabled.setToggleState(power().load(), juce::dontSendNotification);
        hold.setToggleState(freeze().load(), juce::dontSendNotification);
        trails.setToggleState(trail().load(), juce::dontSendNotification);
        juce::String nextHint;
        for (auto& dial : dials)
        {
            if (dial.isMouseOverOrDragging()) nextHint = dial.tip;
            if (!dial.isMouseButtonDown())
            {
                const auto before = dial.getValue();
                dial.setValue(dial.source->load(), juce::dontSendNotification);
                if (before != dial.getValue()) repaint();
            }
        }
        if (nextHint != hint) { hint = nextHint; repaint(); }
    }

    void timerCallback() override
    {
        if ((second ? state.reverb2Mode : state.reverbMode).load() != static_cast<int>(ReverbMode::Codex))
            dismiss();
        else sync();
    }

public:
    std::function<void()> onEdit, onClose;

    CodexPanel(RigState& s, bool slotB) : state(s), second(slotB)
    {
        setWantsKeyboardFocus(true);
        auto button = [this](Key& k, const char* name, std::function<void()> action)
        {
            k.setButtonText(name);
            k.setWantsKeyboardFocus(false);
            k.onClick = std::move(action);
            addAndMakeVisible(k);
        };
        button(glory, "GLORY", [this] { loadCodexGlory(state, second); sync(); changed(); });
        button(close, "DONE", [this] { dismiss(); });
        button(enabled, "ON", [this] { power().store(!power().load()); sync(); changed(); });
        button(hold, "FREEZE", [this] { freeze().store(!freeze().load()); sync(); changed(); });
        button(trails, "TRAILS", [this] { trail().store(!trail().load()); sync(); changed(); });
        glory.setTooltip("Recall the Codex signature sound");
        int index = 0;
        auto dial = [&](const char* name, const char* tip, std::atomic<float>& v, double lo, double hi, double def)
        {
            auto& d = dials[static_cast<size_t>(index)];
            d.index = index++;
            d.label = name;
            d.tip = tip;
            d.source = &v;
            d.setName(name);
            d.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            d.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
            d.setRange(lo, hi, hi > 2 ? 1.0 : 0.005);
            d.setDoubleClickReturnValue(true, def);
            d.setValue(v.load(), juce::dontSendNotification);
            d.onValueChange = [this, ptr = &d]
            {
                ptr->source->store(static_cast<float>(ptr->getValue()), std::memory_order_relaxed);
                changed();
            };
            addAndMakeVisible(d);
        };
        auto& c = second ? s.codex2 : s.codex;
        dial("PRE-DELAY", "Leave space for the pick before the reflections arrive.", second ? s.reverb2PreDelayMs : s.reverbPreDelayMs, 0, 250, 54);
        dial("DECAY", "Target decay time of the late field. Tone also shapes the audible tail.", second ? s.reverb2Decay : s.reverbDecay, 0, 1, 0.75);
        dial("TONE", "Open the high end and let the upper harmonics linger.", second ? s.reverb2Tone : s.reverbTone, 0, 1, 0.68);
        dial("MOD", "Set the depth of the sixteen independent delay sweeps.", second ? s.reverb2Mod : s.reverbMod, 0, 1, 0.42);
        dial("OCT +1", "Shimmer. Add a soft upper octave to the late field.", second ? s.reverb2Shimmer : s.reverbShimmer, 0, 1, 0.46);
        dial("MIX", "Dry stays at unity up to 50%. At 100% only the reverb remains.", second ? s.reverb2Mix : s.reverbMix, 0, 1, 0.44);
        dial("BLOOM", "Move energy from the first reflections into a slower, denser swell.", c.bloom, 0, 1, 0.74);
        dial("WIDTH", "Wet stereo spread. 0% is mono, 100% is natural, 150% is extra wide.", c.width, 0, 1.5, 1.16);
        dial("LOW CUT", "Thin the low end before it enters the reverb. The dry path stays intact.", c.lowCutHz, 60, 480, 168);
        dial("DRIFT", "Set the speed of the slow movement. Requires MOD above zero.", c.drift, 0, 1, 0.42);
        dial("FIFTH", "Add a perfect fifth. Reduce for suspended chords and close voicings.", c.fifth, 0, 1, 0.18);
        dial("OCT -1", "Blend a lower octave into the cloud for a darker foundation.", c.sub, 0, 1, 0.11);
        dial("DUCK", "Move the reverb behind the guitar while you play.", second ? s.reverb2Ducking : s.reverbDucking, 0, 1, 0.22);
        dial("RELEASE", "Time for the ambience to return after a phrase.", second ? s.reverb2DuckReleaseMs : s.reverbDuckReleaseMs, 50, 400, 380);
        sync();
        startTimerHz(12);
    }

    void resized() override
    {
        panel = getLocalBounds().withSizeKeepingCentre(856, 506);
        const int x = panel.getX(), y = panel.getY();
        glory.setBounds(x + 590, y + 26, 90, 32);
        enabled.setBounds(x + 688, y + 26, 58, 32);
        close.setBounds(x + 754, y + 26, 78, 32);
        for (int i = 0; i < 14; ++i)
        {
            const int id = i == 6 ? 12 : (i > 6 && i < 13 ? i - 1 : i);
            dials[static_cast<size_t>(id)].setBounds(x + 28 + (i % 7) * 115,
                                                     y + 155 + (i / 7) * 147, 110, 124);
        }
        trails.setBounds(x + 619, y + 450, 96, 32);
        hold.setBounds(x + 723, y + 450, 108, 32);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(Colour(0xd5040812));
        g.setOrigin(panel.getPosition());
        auto box = panel.withZeroOrigin();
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
        const float rise = static_cast<float>(dials[6].getValue());
        const float depth = static_cast<float>(dials[3].getValue());
        const float spread = static_cast<float>(dials[7].getValue());
        for (int row = 0; row < 20; ++row)
        {
            juce::Path wave;
            const float t = static_cast<float>(row) / 19;
            for (int i = 0; i <= 210; ++i)
            {
                const float u = static_cast<float>(i) / 210;
                const float v = u - (0.31f + 0.24f * rise + t * 0.18f);
                const float h = std::exp(-v * v * (22.0f - spread * 8.0f));
                const float y = 119 + 12 * t - h * (53 - t * 28 + (5 + depth * 9) * std::sin(26 * u - 7 * t));
                if (i == 0) wave.startNewSubPath(14, y);
                else wave.lineTo(14 + u * 828, y);
            }
            g.setColour(ice().interpolatedWith(gold(), t).withAlpha(0.42f - t * 0.19f));
            g.strokePath(wave, juce::PathStrokeType(1.0f));
        }
        g.setColour(text());
        g.setFont(font(39, true));
        g.drawText("C O D E X", 29, 18, 215, 45, juce::Justification::centredLeft);
        g.setColour(gold());
        g.setFont(font(13, true));
        g.drawText(second ? "STEREO REVERB    /    02" : "STEREO REVERB    /    01", 32, 60, 205, 20, juce::Justification::centredLeft);
        g.setColour(Colour(0xff2d394c));
        g.fillRect(27, 286, 802, 1);
        g.fillRect(27, 435, 802, 1);
        g.setFont(font(15));
        g.setColour(Colour(0xffb9ccdc));
        g.drawFittedText(hint.isEmpty() ? "GLORY recalls the signature sound. Double-click a dial to reset it." : hint,
                         30, 444, 579, 44, juce::Justification::centredLeft, 2);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!panel.contains(e.getPosition())) dismiss();
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey) { dismiss(); return true; }
        return false;
    }
};
} // namespace worship
