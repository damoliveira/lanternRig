#pragma once
#include "UI/PixelArtAssets.h"

namespace worship
{
class AmbientPanel final : public juce::Component, private juce::Timer
{
public:
    struct Reading { float level,echo,tail,phase,duck; int depth; bool frozen; };
    std::function<Reading()> read;
    std::function<void(float)> change;
    std::function<void(int)> setDepth;
    std::function<void()> toggle;

    AmbientPanel()
    {
        setSize(410,330);
        level.setSliderStyle(juce::Slider::LinearHorizontal);
        level.setRange(0,100,1);
        level.setTextBoxStyle(juce::Slider::TextBoxRight,true,64,28);
        level.setTextValueSuffix(" %");
        level.setDoubleClickReturnValue(true,100);
        level.setColour(juce::Slider::trackColourId,PixelPalette::ts8Glow);
        level.setBounds(102,53,288,36);
        level.setTooltip("Global ambience macro for this Scene (scales Delay/Reverb wet and Freeze without changing dry guitar).");
        level.onValueChange=[this]{ if(change) change(float(level.getValue()*.01)); };
        addAndMakeVisible(level);
        duck.addItemList({"Off","-6 dB","-12 dB","-18 dB"},1);
        duck.setBounds(20,254,163,34);
        duck.setTooltip("Shared Smart Ducking depth controlled by clean DI before the gate (Off to -18 dB).");
        duck.onChange=[this]{ if(setDepth) setDepth(6*duck.getSelectedItemIndex()); };
        addAndMakeVisible(duck);
        freeze.setBounds(196,254,194,34);
        freeze.setTooltip("Capture and hold a stereo chord pad that survives preset changes [Shortcut: G].");
        freeze.setColour(juce::TextButton::buttonOnColourId,PixelPalette::ts8Glow);
        freeze.setColour(juce::TextButton::textColourOnId,PixelPalette::textDarkInk);
        freeze.onClick=[this]{ if(toggle) toggle(); refresh(); };
        addAndMakeVisible(freeze);
        startTimerHz(24);
    }
    void refresh()
    {
        if (!read) return;
        value=read();
        if (!level.isMouseButtonDown())
            level.setValue(value.level*100,juce::dontSendNotification);
        duck.setSelectedItemIndex(value.depth/6,juce::dontSendNotification);
        freeze.setToggleState(value.frozen,juce::dontSendNotification);
        freeze.setButtonText(value.frozen ? "Release [G]" : "Infinite Freeze [G]");
        repaint();
    }
    void paint(juce::Graphics& g) override
    {
        g.setColour(PixelPalette::panelBody);
        g.fillRoundedRectangle(getLocalBounds().toFloat(),10);
        g.setColour(LanternUI::line);
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f),10,1.f);
        g.setColour(PixelPalette::ts8Glow);
        g.setFont(juce::FontOptions(19.f,juce::Font::bold));
        g.drawText("Ambient Engine",20,10,250,32,juce::Justification::centredLeft);
        g.setFont(juce::FontOptions(13.f,juce::Font::bold));
        g.drawText("PER SCENE",250,10,140,32,juce::Justification::centredRight);
        g.setColour(PixelPalette::textPrimary);
        g.drawText("Ambience",20,53,80,36,juce::Justification::centredLeft);
        auto meter=[&](const char* name,int y,float v,juce::Colour c)
        {
            g.setColour(PixelPalette::textSecondary);
            g.drawText(name,20,y,90,24,juce::Justification::centredLeft);
            g.setColour(PixelPalette::panelWell);
            g.fillRoundedRectangle(114.f,float(y+8),276.f,8.f,4.f);
            g.setColour(c);
            g.fillRoundedRectangle(114.f,float(y+8),276.f*juce::jlimit(0.f,1.f,v),8.f,4.f);
        };
        auto scale=[](float v){return 1.f+juce::Decibels::gainToDecibels(v,-60.f)/60.f;};
        meter("Repeats",98,scale(value.echo),PixelPalette::ts8Glow);
        meter("Tail",128,scale(value.tail),PixelPalette::reverbStar);
        meter("Duck",158,value.duck,PixelPalette::textGold);
        meter("Delay LFO",188,0,PixelPalette::ts8Glow);
        if (value.phase>=0)
            g.fillEllipse(247.f+133.f*std::sin(value.phase),195.f,10.f,10.f);
        g.setColour(PixelPalette::textSecondary);
        g.drawText("Smart Ducking",20,225,170,24,juce::Justification::centredLeft);
        g.drawText("Session controls",196,225,194,24,juce::Justification::centredLeft);
        g.drawText("SAVE to keep the scene ambience level",20,296,370,24,juce::Justification::centredLeft);
    }
private:
    void timerCallback() override { refresh(); }
    Reading value{};
    juce::Slider level;
    juce::ComboBox duck;
    juce::TextButton freeze;
};
}
