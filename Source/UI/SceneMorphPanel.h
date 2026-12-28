#pragma once
#include "Audio/RigState.h"
#include "UI/PixelArtAssets.h"

namespace worship
{
class SceneMorphPanel final : public juce::Component
{
public:
    SceneMorphPanel(SceneMorphSettings settings, int mappedCC, std::function<void(SceneMorphSettings)> accept)
        : cc(mappedCC)
    {
        setSize(434,300);
        auto init=[&](juce::Slider& slider,int y,int ms)
        {
            slider.setBounds(133,y,282,32);
            slider.setSliderStyle(juce::Slider::LinearHorizontal);
            slider.setTextBoxStyle(juce::Slider::TextBoxRight,false,80,26);
            slider.setRange(0,15,.01);
            slider.setSkewFactorFromMidPoint(2);
            slider.setTextValueSuffix(" s");
            slider.setDoubleClickReturnValue(true,0);
            slider.setValue(ms*.001,juce::dontSendNotification);
            slider.setColour(juce::Slider::trackColourId,PixelPalette::ts8Glow);
            slider.setColour(juce::Slider::thumbColourId,PixelPalette::ts8Glow);
            addAndMakeVisible(slider);
        };
        init(forward,60,settings.forwardMs);
        forward.setTooltip("Transition time when moving to a higher Scene (e.g., A -> H). Set to 0 s for instant switch.");
        init(back,103,settings.returnMs);
        back.setTooltip("Transition time when returning to a lower Scene (e.g., H -> A). Set to 0 s for instant switch.");
        pedal.setBounds(16,148,400,30);
        pedal.setTooltip("Sweep smoothly between Scenes with the expression pedal mapped to Scene Morph in MIDI CC.");
        pedal.setToggleState(settings.pedal,juce::dontSendNotification);
        pedal.onClick=[this]{ refresh(); };
        addAndMakeVisible(pedal);
        cancel.setBounds(173,248,108,34);
        cancel.setTooltip("Close without changing Scene Morph settings.");
        apply.setBounds(291,248,122,34);
        apply.setTooltip("Apply these Scene Morph settings to the current patch (click SAVE to keep permanently).");
        apply.setColour(juce::TextButton::buttonColourId,PixelPalette::ts8Glow);
        apply.setColour(juce::TextButton::textColourOffId,PixelPalette::textDarkInk);
        addAndMakeVisible(cancel);
        addAndMakeVisible(apply);
        cancel.onClick=[this]{ dismiss(); };
        apply.onClick=[this,accept=std::move(accept)]
        {
            accept({juce::roundToInt(forward.getValue()*1000),juce::roundToInt(back.getValue()*1000),pedal.getToggleState()});
            dismiss();
        };
        refresh();
    }
    void paint(juce::Graphics& g) override
    {
        g.setColour(PixelPalette::panelBody);
        g.fillRoundedRectangle(getLocalBounds().toFloat(),10);
        g.setColour(LanternUI::line);
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f),10,1.f);
        g.setColour(PixelPalette::ts8Glow);
        g.setFont(juce::FontOptions(19.f,juce::Font::bold));
        g.drawText("Scene Morph",20,10,230,32,juce::Justification::centredLeft);
        g.setFont(juce::FontOptions(12.f,juce::Font::bold));
        g.drawText("PER PRESET",256,10,154,32,juce::Justification::centredRight);
        g.setColour(PixelPalette::ts8Glow.withAlpha(.28f));
        g.drawHorizontalLine(46,20,414);
        g.setFont(juce::FontOptions(14.f,juce::Font::bold));
        g.setColour(PixelPalette::textPrimary);
        g.drawText("A  >  H",22,60,108,32,juce::Justification::centredLeft);
        g.drawText("H  >  A",22,103,108,32,juce::Justification::centredLeft);
        const bool manual=pedal.getToggleState();
        g.setColour(manual && cc<0 ? PixelPalette::textGold : PixelPalette::textSecondary);
        g.setFont(14.f);
        const juce::String help = !manual ? "Higher and lower scene numbers use separate times. Set both to 0 for instant switching."
            : cc<0 ? "Map Scene Morph (Expression) in MIDI CC first. Until then the two times above apply."
            : "CC " + juce::String(cc) + "   /   Select a scene, then move the pedal from heel to toe. Tap the scene again to finish.";
        g.drawFittedText(help,22,180,390,56,juce::Justification::centredLeft,3);
        g.setColour(PixelPalette::textGold);
        g.drawText("SAVE to keep",22,248,142,34,juce::Justification::centredLeft);
    }
private:
    void refresh()
    {
        const bool timed=!pedal.getToggleState() || cc<0;
        forward.setEnabled(timed);
        back.setEnabled(timed);
        repaint();
    }
    void dismiss()
    {
        if (auto* box=findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    }
    const int cc;
    juce::Slider forward,back;
    juce::ToggleButton pedal {"Control with expression pedal"};
    juce::TextButton apply {"Apply"}, cancel {"Cancel"};
};
}
