#pragma once
#include "DSP/GlobalOutputEq.h"

namespace worship
{
class GlobalInputPanel final : public juce::Component, private juce::Timer
{
    GlobalOutputEq& settings;
    RigState& state;
    const juce::String device;
    juce::Slider trim;
    juce::TextButton measure{"AUTO  6 s"}, apply{"APLICAR"}, reset{"0 dB"};
    juce::String message{"Toque forte durante AUTO. Alvo de pico: -12 dBFS."};
    float raw=0, after=0, peak=0, suggestion=0;
    double deadline=0;
    int channel=0;

    void change(float db)
    {
        if(!settings.setInputTrim(device,db,state)) return;
        trim.setValue(db,juce::dontSendNotification);
        apply.setEnabled(false);
        message="Ajuste por interface. O TRIM do preset continua independente.";
        if(!trim.isMouseButtonDown()) settings.saveToDisk(state);
    }

    void timerCallback() override
    {
        if(device!=settings.currentInputDevice())
        {
            stopTimer();
            setEnabled(false);
            message="Interface alterada. Abra o painel novamente.";
            repaint();
            return;
        }
        const float sample=state.rawInputPeak.exchange(0);
        raw=std::max(sample,raw*.93f);
        after=std::max(state.trimmedInputPeak.exchange(0),after*.93f);
        if(channel!=state.inputChannel.load())
        {
            channel=state.inputChannel.load();
            deadline=0;
            apply.setEnabled(false);
            message="Canal alterado. Repita a medida.";
        }
        if(deadline>0)
        {
            peak=std::max(peak,sample);
            const auto remaining=deadline-juce::Time::getMillisecondCounterHiRes();
            message="Toque os acordes mais fortes por "+juce::String(remaining*.001,1)+" s";
            if(remaining<=0)
            {
                deadline=0;
                if(peak>=.999f) message="Entrada no limite. Reduza o ganho na interface e repita.";
                else if(peak<.01f) message="Sinal muito baixo. Confira a entrada e repita.";
                else
                {
                    const float target=-12.f-juce::Decibels::gainToDecibels(peak);
                    suggestion=std::clamp(std::round(target*10)*.1f,-24.f,12.f);
                    message="Pico "+juce::String(juce::Decibels::gainToDecibels(peak),1)
                        +" dBFS   /   Trim sugerido "+juce::String(suggestion,1)+" dB";
                    apply.setEnabled(true);
                }
            }
        }
        for(juce::Component* c : std::array<juce::Component*,3>{&measure,&trim,&reset})
            c->setEnabled(deadline==0);
        repaint();
    }

public:
    GlobalInputPanel(GlobalOutputEq& eq,RigState& s)
        : settings(eq),state(s),device(eq.currentInputDevice()),channel(s.inputChannel.load())
    {
        setSize(432,260);
        trim.setSliderStyle(juce::Slider::LinearHorizontal);
        trim.setTextBoxStyle(juce::Slider::TextBoxRight,false,88,28);
        trim.setRange(-24,12,.1);
        trim.setTextValueSuffix(" dB");
        trim.setValue(s.globalInputDb.load(),juce::dontSendNotification);
        trim.onValueChange=[this]{change(float(trim.getValue()));};
        trim.onDragEnd=[this]{settings.saveToDisk(state);};
        trim.setBounds(18,128,396,32);
        trim.setTooltip("Compensacao global de entrada para esta interface de audio (independente do TRIM por preset).");
        addAndMakeVisible(trim);
        int x=18;
        for(auto* b:{&measure,&apply,&reset})
        {
            b->setBounds(x,209,128,34);
            x+=134;
            addAndMakeVisible(b);
        }
        measure.setTooltip("Mede os acordes mais fortes por 6 segundos e sugere o trim para pico em -12 dBFS.");
        apply.setTooltip("Aplica o trim sugerido pela medicao automatica e salva para esta interface.");
        reset.setTooltip("Zera o Global Input Trim desta interface (0.0 dB).");
        reset.onClick=[this]{change(0);};
        apply.setEnabled(false);
        apply.onClick=[this]{change(suggestion);};
        measure.onClick=[this]
        {
            apply.setEnabled(false);
            peak=0;
            state.rawInputPeak.exchange(0);
            deadline=juce::Time::getMillisecondCounterHiRes()+6000;
            timerCallback();
        };
        state.rawInputPeak.exchange(0);
        state.trimmedInputPeak.exchange(0);
        startTimerHz(24);
    }

    void paint(juce::Graphics& g) override
    {
        g.setColour(findColour(juce::TextButton::textColourOffId));
        g.setFont(juce::FontOptions(17.f,juce::Font::bold));
        g.drawText("GLOBAL INPUT TRIM",18,10,396,24,juce::Justification::centredLeft);
        g.setFont(juce::FontOptions(14.f));
        g.drawText(device,18,34,396,22,juce::Justification::centredLeft);
        auto meter=[&](int y,const char* name,float level)
        {
            const float db=juce::Decibels::gainToDecibels(level,-60.f);
            g.setColour(findColour(juce::TextButton::textColourOffId));
            g.drawText(name,18,y,64,22,juce::Justification::centredLeft);
            g.drawText(juce::String(db,1)+" dBFS",313,y,101,22,juce::Justification::centredRight);
            g.setColour(juce::Colours::grey.withAlpha(.35f));
            g.fillRoundedRectangle(85.f,float(y+7),226.f,8.f,4.f);
            g.setColour(level>=.999f ? juce::Colours::tomato : findColour(juce::Slider::trackColourId));
            g.fillRoundedRectangle(85.f,float(y+7),226.f*std::clamp(1+db/60,0.f,1.f),8.f,4.f);
        };
        meter(63,"RAW",raw);
        meter(92,"TRIM",after);
        g.setColour(findColour(juce::TextButton::textColourOffId));
        g.drawFittedText(message,18,163,396,40,juce::Justification::centred,2);
    }
};
}
