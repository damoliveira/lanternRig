#pragma once
#include "ReverbEditor.h"

namespace worship
{
class HexPanel final : public ReverbEditor, private juce::Timer
{
    using H=HexSettings;
    RigState& state;
    bool second;
    HexControls& controls;
    using Snapshot=std::array<float,H::Count+4>;
    Snapshot initial{}, alternate{};
    Key compareA,compareB,copy;
    std::array<Dial,H::Count+4> dials;
    Key space,pitch,power,done,freeze,trails,solo,mono;
    std::array<Key,4> presets;
    juce::Rectangle<int> panel;
    juce::String hint;
    std::atomic<bool>& enabled() { return second ? state.reverb2Enabled:state.reverbEnabled; }
    std::atomic<bool>& held() { return second ? state.reverb2Freeze:state.reverbFreeze; }
    std::atomic<bool>& trailing() { return second ? state.reverb2Trails:state.reverbTrails; }
    static constexpr const char* labels[H::Count]={"Size","Density","Diffusion","Early","Rise","Tail","Width","Rate","Low decay","High decay","Low Cut","High Cut",
        "Pitch","Level","Pan","Brightness","Regen","Pitch","Level","Pan","Brightness","Regen"};
    static constexpr const char* tips[H::Count]={
        "Dimensões do espaço","Quantidade de energia nas linhas secundárias",
        "Dispersão das reflexões","Volume das primeiras reflexões","Crescimento do campo difuso",
        "Volume da cauda, independente do Mix","Abertura estéreo. Zero centraliza a ambiência.",
        "Velocidade da modulação. Ajuste a profundidade em MOD.",
        "Duração relativa dos graves","Duração relativa dos agudos",
        "Corta graves do efeito. Mínimo desliga.","Corta agudos do efeito. Máximo desliga.",
        "Intervalo em semitons","Zero silencia a voz A","Esquerda / direita","Brilho da voz A","Realimentação da voz A",
        "Intervalo em semitons","Zero silencia a voz B","Esquerda / direita","Brilho da voz B","Realimentação da voz B"};

    static juce::String display(size_t i,double v)
    {
        if(i==H::LowCut || i==H::HighCut)
            return v<=0 ? juce::String("Off") : juce::String(juce::roundToInt(i==H::LowCut ? 120+880*v : 20000-18500*v))+" Hz";
        if(i==H::PitchA || i==H::PitchB)
        {
            int st=juce::roundToInt(v*36)-12;
            return juce::String(st>0 ? "+" : "")+juce::String(st)+" st";
        }
        if(i==H::PanA || i==H::PanB)
        {
            int pan=juce::roundToInt(v*200)-100;
            return pan==0 ? juce::String("C") : juce::String(std::abs(pan))+(pan<0 ? " L":" R");
        }
        if(i==H::Count) return juce::String(juce::roundToInt(v))+" ms";
        if(i==H::Count+1) return juce::String(.4+21*v*v,1)+" s";
        return juce::String(juce::roundToInt(100*v))+"%";
    }
    Snapshot capture() const
    {
        Snapshot values{};
        for(size_t i=0;i<values.size();++i) values[i]=dials[i].source->load();
        return values;
    }
    void restore(const Snapshot& values)
    {
        for(size_t i=0;i<values.size();++i) dials[i].source->store(values[i]);
        changed();
    }
    void selectVersion(bool b)
    {
        if(compareB.getToggleState()==b) return;
        compareA.setToggleState(!b,juce::dontSendNotification);
        compareB.setToggleState(b,juce::dontSendNotification);
        copy.setButtonText(b ? "B > A":"A > B");
        auto current=capture();
        current.swap(alternate);
        restore(current);
    }
    void changed() { if(onEdit) onEdit(); sync(); repaint(); }
    void dismiss()
    {
        stopTimer();
        controls.listen->store(0);
        setVisible(false);
        if(onClose) onClose();
    }
    void sync()
    {
        power.setToggleState(enabled().load(),juce::dontSendNotification);
        freeze.setToggleState(held().load(),juce::dontSendNotification);
        trails.setToggleState(trailing().load(),juce::dontSendNotification);
        juce::String next;
        for(auto& d:dials)
        {
            if(d.isVisible() && d.isMouseOverOrDragging()) next=d.tip;
            if(!d.isMouseButtonDown()) d.setValue(d.source->load(),juce::dontSendNotification);
        }
        if(copy.isMouseOver()) next="Copia os 26 knobs para a outra versão e substitui os ajustes dela.";
        if(compareA.isMouseOver() || compareB.isMouseOver()) next="Ao fechar, só a versão ativa fica no bloco. Use SAVE para gravar.";
        if(next!=hint) {hint=next; repaint();}
    }
    void timerCallback() override
    {
        if((second ? state.reverb2Mode:state.reverbMode).load()!=int(ReverbMode::Hex)) dismiss();
        else sync();
    }
    void page(bool voices)
    {
        space.setToggleState(!voices,juce::dontSendNotification);
        pitch.setToggleState(voices,juce::dontSendNotification);
        const char* rooms[]={"CHAMBER","HALO","HORIZON","ORIGINAL"};
        const char* layers[]={"OCTAVES","FIFTHS","AURORA","MUTE VOICES"};
        for(size_t i=0;i<4;++i) presets[i].setButtonText(voices ? layers[i]:rooms[i]);
        resized();
        repaint();
    }
    void preset(int index)
    {
        H value=controls.read();
        if(pitch.getToggleState())
        {
            static constexpr float voices[3][10]={
                {24.f/36,.45f,.32f,.58f,.21f, 0,.24f,.68f,.36f,.09f},
                {19.f/36,.42f,.23f,.56f,.17f,31.f/36,.25f,.77f,.45f,.22f},
                {24.f/36,.58f,.18f,.68f,.45f,31.f/36,.38f,.82f,.61f,.38f}};
            if(index==3) value.values[H::LevelA]=value.values[H::LevelB]=0;
            else std::copy_n(voices[index],10,value.values.begin()+H::PitchA);
        }
        else
        {
            H space;
            if(index==0) space.values={.17f,.55f,.54f,.65f,.04f,.46f,.48f,.10f,.35f,.32f};
            if(index==2) space.values={.93f,.98f,.90f,.16f,.77f,.82f,.85f,.16f,.46f,.73f};
            std::copy_n(space.values.begin(),H::PitchA,value.values.begin());
        }
        controls.set(value);
        changed();
    }

public:
    HexPanel(RigState& s,bool slotB)
        : state(s),second(slotB),controls(second ? s.hex2:s.hex)
    {
        setWantsKeyboardFocus(true);
        auto button=[this](Key& k,const char* name,std::function<void()> click)
        {
            k.setButtonText(name);
            k.onClick=std::move(click);
            k.setWantsKeyboardFocus(false);
            addAndMakeVisible(k);
        };
        button(space,"SPACE",[this]{page(false);});
        button(pitch,"PITCH",[this]{page(true);});
        button(done,"DONE",[this]{dismiss();});
        button(power,"ON",[this]{enabled()=!enabled().load(); changed();});
        button(compareA,"A",[this]{selectVersion(false);});
        button(compareB,"B",[this]{selectVersion(true);});
        compareA.setToggleState(true,juce::dontSendNotification);
        button(copy,"A > B",[this]{alternate=capture();});
        button(freeze,"FREEZE",[this]{held()=!held().load(); changed();});
        button(trails,"TRAILS",[this]{trailing()=!trailing().load(); changed();});
        auto monitor=[this]{controls.listen->store(int(solo.getToggleState())+2*int(mono.getToggleState()));};
        button(solo,"TAIL SOLO",monitor);
        button(mono,"WET MONO",monitor);
        solo.setClickingTogglesState(true);
        mono.setClickingTogglesState(true);
        for(int i=0;i<4;++i) button(presets[size_t(i)],"",[this,i]
        {
            if(i==3 && !pitch.getToggleState()) restore(initial);
            else preset(i);
        });
        auto dial=[this](size_t i,std::atomic<float>& v,juce::String name,juce::String tip,double def)
        {
            auto& d=dials[i];
            d.source=&v;
            d.label=name.toUpperCase();
            d.tip=tip;
            d.setName(name);
            d.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            d.setTextBoxStyle(juce::Slider::NoTextBox,true,0,0);
            d.setRange(0,i==H::Count ? 250.:1.,i==H::Count ? 1. : (i==H::PitchA || i==H::PitchB) ? 1./36. : .005);
            d.setDoubleClickReturnValue(true,def);
            d.formatValue=[i](double value){return display(i,value);};
            d.onValueChange=[this,ptr=&d]{ptr->source->store(float(ptr->getValue()));changed();};
            addAndMakeVisible(d);
        };
        for(size_t i=0;i<H::Count;++i)
            dial(i,controls.values[i],labels[i],tips[i],H{}.values[i]);
        dial(H::Count,second?s.reverb2PreDelayMs:s.reverbPreDelayMs,"Pre-delay","Tempo antes das reflexões.",35);
        dial(H::Count+1,second?s.reverb2Decay:s.reverbDecay,"Decay","Duração base da cauda.",.72);
        dial(H::Count+2,second?s.reverb2Mod:s.reverbMod,"Mod","Profundidade do movimento.",.25);
        dial(H::Count+3,second?s.reverb2Mix:s.reverbMix,"Mix","Mistura do efeito com a guitarra.",.32);
        initial=alternate=capture();
        page(false);
        sync();
        startTimerHz(12);
    }
    ~HexPanel() override { stopTimer(); controls.listen->store(0); }
    void resized() override
    {
        panel=getLocalBounds().withSizeKeepingCentre(856,570);
        int x=panel.getX(),y=panel.getY();
        space.setBounds(x+220,y+26,104,34);
        pitch.setBounds(x+329,y+26,104,34);
        compareA.setBounds(x+459,y+26,44,34);
        compareB.setBounds(x+508,y+26,44,34);
        copy.setBounds(x+557,y+26,84,34);
        power.setBounds(x+667,y+26,68,34);
        done.setBounds(x+742,y+26,86,34);
        for(int i=0;i<4;++i) presets[size_t(i)].setBounds(x+28+i*202,y+145,194,31);
        const bool voices=pitch.getToggleState();
        for(auto& d:dials) d.setVisible(false);
        constexpr int main=H::Count;
        const int room[]={H::Size,H::Density,H::Diffusion,H::Early,H::Rise,H::Tail,main,
                          H::Width,H::Rate,H::Bass,H::Treble,H::LowCut,H::HighCut,main+1};
        const int layers[]={H::PitchA,H::LevelA,H::PanA,H::BrightA,H::RegenA,main,main+1,
                            H::PitchB,H::LevelB,H::PanB,H::BrightB,H::RegenB,main+2,main+3};
        for(int i=0;i<14;++i)
        {
            auto& d=dials[size_t(voices ? layers[i]:room[i])];
            d.index=i<7 ? 0:7;
            d.setBounds(x+28+(i%7)*115,y+209+(i/7)*150,110,124);
            d.setVisible(true);
        }
        solo.setBounds(x+390,y+512,106,33);
        mono.setBounds(x+500,y+512,112,33);
        trails.setBounds(x+616,y+512,98,33);
        freeze.setBounds(x+718,y+512,110,33);
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(Colour(0xd5040812));
        g.setOrigin(panel.getPosition());
        drawBackdrop(g,panel.withZeroOrigin(),float(dials[H::Rise].getValue()),
                     float(dials[H::Count+2].getValue()),float(dials[H::Width].getValue()));
        g.setColour(text());
        g.setFont(font(39,true));
        g.drawText("H E X",29,18,210,45,juce::Justification::centredLeft);
        g.setColour(gold());
        g.setFont(font(13,true));
        g.drawText("STEREO REVERB",32,60,190,20,juce::Justification::centredLeft);
        bool voices=pitch.getToggleState();
        g.setColour(ice());
        g.drawText(voices ? "VOICE A" : "SPACE",30,183,180,20,juce::Justification::centredLeft);
        g.setColour(gold());
        g.drawText(voices ? "VOICE B" : "TAIL & MOTION",30,333,180,20,juce::Justification::centredLeft);
        g.setColour(Colour(0xff35435a));
        g.fillRect(155,193,672,1);
        g.fillRect(155,343,672,1);
        g.fillRect(28,495,800,1);
        g.setColour(Colour(0xffb9ccdc));
        g.setFont(font(14));
        g.drawFittedText(hint.isEmpty() ? (voices ? "Suba LEVEL para ouvir as vozes. SAVE grava o ajuste." : "Duplo clique restaura o knob. ORIGINAL recupera o HEX de abertura.") : hint,
                         30,504,348,46,juce::Justification::centredLeft,2);
    }
    void mouseDown(const juce::MouseEvent& e) override { if(!panel.contains(e.getPosition())) dismiss(); }
    bool keyPressed(const juce::KeyPress& k) override
    {
        if(k!=juce::KeyPress::escapeKey) return false;
        dismiss();
        return true;
    }
};
}
