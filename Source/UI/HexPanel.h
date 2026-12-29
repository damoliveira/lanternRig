#pragma once
#include "ReverbEditor.h"
#include <map>

namespace worship
{
// Message-thread comparison memory. The weak key identifies a specific HEX instance.
struct HexComparison
{
    using Snapshot=std::array<float,HexSettings::Count+4>;
    std::array<Snapshot,2> versions{};
    int active=0;
};
using HexComparisons=std::map<std::weak_ptr<std::atomic<int>>,HexComparison,std::owner_less<>>;

class HexPanel final : public ReverbEditor, private juce::Timer
{
    using H=HexSettings;
    RigState& state;
    bool second;
    HexControls& controls;
    using Snapshot=HexComparison::Snapshot;
    Snapshot initial{};
    HexComparison comparison;
    HexComparisons* memory;
    int differences=-1;
    Key compareA,compareB,copy;
    std::array<Dial,H::Count+4> dials;
    Key space,pitch,motion,texture,dynamics,power,done,freeze,trails,solo,mono;
    std::array<Key,4> presets;
    juce::Rectangle<int> panel;
    juce::String hint;
    std::atomic<bool>& enabled() { return second ? state.reverb2Enabled:state.reverbEnabled; }
    std::atomic<bool>& held() { return second ? state.reverb2Freeze:state.reverbFreeze; }
    std::atomic<bool>& trailing() { return second ? state.reverb2Trails:state.reverbTrails; }
    static constexpr const char* labels[H::Count]={"Size","Density","Diffusion","Early","Rise","Tail","Width","Rate","Low decay","High decay","Low Cut","High Cut",
        "Pitch","Level","Pan","Brightness","Regen","Pitch","Level","Pan","Brightness","Regen",
        "Drift","Shape","Speed","Pulse","Orbit","Drive","Grain","Length","Scatter","Reverse",
        "Ducking","Threshold","Attack","Release","Swell","Sensitivity","Compress","Sustain"};
    static constexpr const char* tips[H::Count]={
        "Dimensões do espaço","Quantidade de energia nas linhas secundárias",
        "Dispersão das reflexões","Volume das primeiras reflexões","Crescimento do campo difuso",
        "Volume da cauda, independente do Mix","Abertura estéreo. Zero centraliza a ambiência.",
        "Velocidade da modulação. Ajuste a profundidade em MOD.",
        "Duração relativa dos graves","Duração relativa dos agudos",
        "Corta graves do efeito. Mínimo desliga.","Corta agudos do efeito. Máximo desliga.",
        "Intervalo em semitons","Zero silencia a voz A","Esquerda / direita","Brilho da voz A","Realimentação da voz A",
        "Intervalo em semitons","Zero silencia a voz B","Esquerda / direita","Brilho da voz B","Realimentação da voz B",
        "Varia lentamente a velocidade de linhas alternadas. Requer MOD.",
        "De onda suave a triangular. Requer MOD.","Velocidade de PULSE e ORBIT.",
        "Pulsação de volume na cauda e nas vozes.","Movimento da cauda entre esquerda e direita.",
        "Satura a cauda base. As vozes de PITCH passam limpas pelo Drive.","Mistura dos fragmentos com a cauda original.",
        "Duração de cada fragmento.","Varia a posição de leitura dos fragmentos.",
        "Mistura a leitura invertida dos fragmentos. Requer GRAIN.",
        "Reduz a ambiência enquanto a guitarra toca.","Nível de entrada que inicia o ducking.",
        "Tempo de reação do ducking.","Tempo para a ambiência retornar nas pausas.",
        "Suaviza o ataque e prolonga o crescimento da cauda.","Aumente para disparar o swell com notas suaves.",
        "Controla picos da cauda nos dois canais.","Estende o decay até três vezes, sem congelar a cauda."};

    static juce::String display(size_t i,double v)
    {
        if(i==H::Span) return juce::String(juce::roundToInt(20+100*v))+" ms";
        if(i==H::Threshold) return juce::String(H::thresholdDb(float(v)),1)+" dB";
        if(i==H::Attack || i==H::Release)
            return juce::String(juce::roundToInt(i==H::Attack ? H::attackMs(float(v)) : H::releaseMs(float(v))))+" ms";
        if(i==H::Sustain) return juce::String(1+2*v,2)+"x";
        if(i==H::Speed) return juce::String(.04+3*v*v,2)+" Hz";
        if(i==H::Rate) return juce::String(.055+1.45*v,2)+" Hz";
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
    void updateComparison()
    {
        const bool b=comparison.active==1;
        compareA.setToggleState(!b,juce::dontSendNotification);
        compareB.setToggleState(b,juce::dontSendNotification);
        copy.setButtonText(b ? "COPY > A":"COPY > B");
        const auto& a=comparison.versions[0];
        const auto& other=comparison.versions[1];
        int count=0;
        for(size_t i=0;i<a.size();++i)
            if(std::abs(a[i]-other[i])>1.e-6f) ++count;
        copy.setEnabled(count>0);
        if(count!=differences) { differences=count; repaint(); }
    }
    void selectVersion(int index)
    {
        if(comparison.active==index) return;
        auto& current=comparison.versions[comparison.active];
        current=capture();
        comparison.active=index;
        const auto& target=comparison.versions[index];
        if(current!=target) restore(target);
        else { updateComparison(); repaint(); }
    }
    void changed() { if(onEdit) onEdit(); sync(); repaint(); }
    void dismiss()
    {
        stopTimer();
        if(memory && (second ? state.reverb2Mode:state.reverbMode).load()==int(ReverbMode::Hex))
        {
            comparison.versions[comparison.active]=capture();
            (*memory)[controls.listen]=comparison;
        }
        controls.listen->store(0);
        setVisible(false);
        if(onClose) onClose();
    }
    void sync()
    {
        comparison.versions[comparison.active]=capture();
        updateComparison();
        power.setToggleState(enabled().load(),juce::dontSendNotification);
        freeze.setToggleState(held().load(),juce::dontSendNotification);
        trails.setToggleState(trailing().load(),juce::dontSendNotification);
        juce::String next;
        for(auto& d:dials)
        {
            if(d.isVisible() && d.isMouseOverOrDragging()) next=d.tip;
            if(!d.isMouseButtonDown()) d.setValue(d.source->load(),juce::dontSendNotification);
        }
        if(copy.isMouseOver()) next=juce::String::fromUTF8("Copia todos os knobs para a outra versão e substitui os ajustes dela.");
        if(compareA.isMouseOver() || compareB.isMouseOver()) next=juce::String::fromUTF8("A e B alternam os ajustes. SAVE grava apenas a versão ativa.");
        if(next!=hint) {hint=next; repaint();}
    }
    void timerCallback() override
    {
        if((second ? state.reverb2Mode:state.reverbMode).load()!=int(ReverbMode::Hex)) dismiss();
        else sync();
    }
    enum class Page { Space, Pitch, Motion, Texture, Dynamics };
    void page(Page selected)
    {
        const bool voices=selected==Page::Pitch,moving=selected==Page::Motion;
        space.setToggleState(selected==Page::Space,juce::dontSendNotification);
        texture.setToggleState(selected==Page::Texture,juce::dontSendNotification);
        dynamics.setToggleState(selected==Page::Dynamics,juce::dontSendNotification);
        motion.setToggleState(moving,juce::dontSendNotification);
        pitch.setToggleState(voices,juce::dontSendNotification);
        const char* rooms[]={"CHAMBER","HALO","HORIZON","ORIGINAL"};
        const char* layers[]={"OCTAVES","FIFTHS","AURORA","MUTE VOICES"};
        const char* moves[]={"BREEZE","TIDAL","VORTEX","RESET MOTION"};
        const char* textures[]={"VELVET","STARDUST","BACKWASH","RESET TEXTURE"};
        const char* dynamicNames[]={"BREATH","BLOOM","INFINITE","RESET DYNAMICS"};
        const auto names=selected==Page::Dynamics ? dynamicNames : selected==Page::Texture ? textures : moving ? moves : voices ? layers : rooms;
        for(size_t i=0;i<4;++i) presets[i].setButtonText(names[i]);
        resized();
        repaint();
    }
    void preset(int index)
    {
        H value=controls.read();
        if(dynamics.getToggleState())
        {
            static constexpr float shapes[3][8]={
                {.72f,.50f,.18f,.32f,.10f,.45f,.18f,.10f},
                {.26f,.46f,.28f,.48f,.84f,.64f,.24f,.35f},
                {.18f,.54f,.35f,.65f,.34f,.50f,.52f,1.f}};
            if(index==3) std::copy_n(H{}.values.begin()+H::Duck,8,value.values.begin()+H::Duck);
            else std::copy_n(shapes[index],8,value.values.begin()+H::Duck);
        }
        else if(texture.getToggleState())
        {
            static constexpr float textures[3][5]={
                {.52f,.12f,.78f,.14f,0},{.16f,.58f,.14f,.83f,.26f},{.25f,.78f,.94f,.52f,1.f}};
            if(index==3) std::copy_n(H{}.values.begin()+H::Drive,5,value.values.begin()+H::Drive);
            else std::copy_n(textures[index],5,value.values.begin()+H::Drive);
        }
        else if(motion.getToggleState())
        {
            static constexpr float moves[4][5]={
                {.30f,.08f,.15f,.06f,.18f},{.54f,.18f,.28f,.43f,.52f},
                {.88f,.65f,.51f,.32f,.90f},{0,0,.30f,0,0}};
            std::copy_n(moves[index],5,value.values.begin()+H::Drift);
        }
        else if(pitch.getToggleState())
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
    HexPanel(RigState& s,bool slotB,HexComparisons* cache=nullptr)
        : state(s),second(slotB),controls(second ? s.hex2:s.hex),memory(cache)
    {
        setWantsKeyboardFocus(true);
        auto button=[this](Key& k,const char* name,std::function<void()> click)
        {
            k.setButtonText(name);
            k.onClick=std::move(click);
            k.setWantsKeyboardFocus(false);
            addAndMakeVisible(k);
        };
        button(space,"SPACE",[this]{page(Page::Space);});
        button(pitch,"PITCH",[this]{page(Page::Pitch);});
        button(motion,"MOTION",[this]{page(Page::Motion);});
        button(texture,"TEXTURE",[this]{page(Page::Texture);});
        button(dynamics,"DYNAMICS",[this]{page(Page::Dynamics);});
        button(done,"DONE",[this]{dismiss();});
        button(power,"ON",[this]{enabled()=!enabled().load(); changed();});
        button(compareA,"A",[this]{selectVersion(0);});
        button(compareB,"B",[this]{selectVersion(1);});
        button(copy,"COPY > B",[this]{comparison.versions[1-comparison.active]=capture();sync();});
        button(freeze,"FREEZE",[this]{held()=!held().load(); changed();});
        button(trails,"TRAILS",[this]{trailing()=!trailing().load(); changed();});
        auto monitor=[this]{controls.listen->store(int(solo.getToggleState())+2*int(mono.getToggleState()));};
        button(solo,"TAIL SOLO",monitor);
        button(mono,"WET MONO",monitor);
        solo.setClickingTogglesState(true);
        mono.setClickingTogglesState(true);
        for(int i=0;i<4;++i) button(presets[size_t(i)],"",[this,i]
        {
            if(i==3 && space.getToggleState()) restore(initial);
            else preset(i);
        });
        auto dial=[this](size_t i,std::atomic<float>& v,juce::String name,const char* tip,double def)
        {
            auto& d=dials[i];
            d.source=&v;
            d.label=name.toUpperCase();
            d.tip=juce::String::fromUTF8(tip);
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
        initial=capture();
        comparison.versions.fill(initial);
        if(memory)
        {
            for(auto it=memory->begin();it!=memory->end();)
                if(it->first.expired()) it=memory->erase(it); else ++it;
            auto found=memory->find(controls.listen);
            if(found!=memory->end()
                && found->second.versions[found->second.active]==initial)
                comparison=found->second;
        }
        page(Page::Space);
        sync();
        startTimerHz(12);
    }
    ~HexPanel() override { stopTimer(); controls.listen->store(0); }
    void resized() override
    {
        panel=getLocalBounds().withSizeKeepingCentre(856,570);
        int x=panel.getX(),y=panel.getY();
        int tabX=x+28;
        for(auto* tab:{&space,&pitch,&motion,&texture,&dynamics})
        {
            tab->setBounds(tabX,y+103,154,33);
            tabX+=162;
        }
        compareA.setBounds(x+249,y+18,44,34);
        compareB.setBounds(x+298,y+18,44,34);
        copy.setBounds(x+347,y+18,100,34);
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
        const int movement[]={main+2,H::Rate,H::Drift,H::Shape,H::Diffusion,H::Density,H::Size,
                              H::Speed,H::Pulse,H::Orbit,H::Width,H::Tail,main+1,main+3};
        const int surface[]={H::Drive,H::Grain,H::Span,H::Scatter,H::Reverse,H::LowCut,H::HighCut,
                             H::Density,H::Diffusion,H::Rise,H::Width,H::Tail,main+1,main+3};
        const int response[]={H::Duck,H::Threshold,H::Attack,H::Release,H::Swell,H::Sensitivity,main,
                              H::Compression,H::Sustain,H::Rise,H::Width,H::Tail,main+1,main+3};
        const auto layout=dynamics.getToggleState() ? response : texture.getToggleState() ? surface : motion.getToggleState() ? movement : voices ? layers : room;
        for(int i=0;i<14;++i)
        {
            auto& d=dials[size_t(layout[i])];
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
                     float(dials[H::Count+2].getValue()),float(dials[H::Width].getValue()),.73f,"pedal_art_rev_hex.png",true);
        g.setColour(text());
        g.setFont(font(39,true));
        g.drawText("H E X",29,18,210,45,juce::Justification::centredLeft);
        g.setColour(gold());
        g.setFont(font(13,true));
        g.drawText("STEREO REVERB",32,60,190,20,juce::Justification::centredLeft);
        g.setColour(ink().withAlpha(.94f));
        g.fillRoundedRectangle(454.f,19.f,130.f,32.f,6.f);
        g.setColour(comparison.active ? gold() : ice());
        const auto status=juce::String(comparison.active ? "B  |  " : "A  |  ")
            +(differences==0 ? juce::String("A = B") : juce::String(differences)+" DIF.");
        g.drawText(status,454,19,130,32,juce::Justification::centred);
        bool voices=pitch.getToggleState();
        g.setColour(ice());
        const bool moving=motion.getToggleState();
        const bool textured=texture.getToggleState();
        const bool dynamicPage=dynamics.getToggleState();
        g.drawText(dynamicPage ? "DUCK & SWELL" : textured ? "GRAIN & DRIVE" : moving ? "MODULATION" : voices ? "VOICE A" : "SPACE",30,183,180,20,juce::Justification::centredLeft);
        g.setColour(gold());
        g.drawText(dynamicPage ? "SUSTAIN & MIX" : textured ? "TAIL & MIX" : moving ? "STEREO FLOW" : voices ? "VOICE B" : "TAIL & MOTION",30,333,180,20,juce::Justification::centredLeft);
        g.setColour(Colour(0xff35435a));
        g.fillRect(155,193,672,1);
        g.fillRect(155,343,672,1);
        g.fillRect(28,495,800,1);
        g.setColour(Colour(0xffb9ccdc));
        g.setFont(font(14));
        g.drawFittedText(hint.isEmpty() ? juce::String::fromUTF8(dynamicPage ? "DUCKING abre espaço para as notas. SUSTAIN multiplica o tempo de DECAY." : textured ? "Suba GRAIN para ouvir LENGTH, SCATTER e REVERSE." : moving ? "MOD controla a modulação interna. SPEED move PULSE e ORBIT." : voices ? "Suba LEVEL para ouvir as vozes. SAVE grava o ajuste." : "Duplo clique restaura o knob. ORIGINAL recupera o HEX de abertura.") : hint,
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
