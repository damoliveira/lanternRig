#pragma once
#include "Audio/HexSettings.h"
#include "UI/PixelArtAssets.h"

namespace worship
{
class HexPanel final : public juce::Component, private juce::Timer
{
    using H=HexSettings;
    std::function<HexControls*()> controls;
    std::function<void()> changed;
    H initial;
    std::shared_ptr<std::atomic<int>> listen;
    juce::TextButton solo{"Tail Solo"},mono{"Wet Mono"};
    static int column(size_t i) { return i>=H::LowCut ? int(i-H::LowCut) : int(i/5); }
    static int row(size_t i) { return i>=H::LowCut ? 5 : int(i%5); }
    static double display(size_t i,float v)
    {
        if (i==H::LowCut) return 120.+880.*v;
        if (i==H::HighCut) return 20000.-18500.*v;
        return 100.*v;
    }
    std::array<juce::Slider,H::Count> sliders;
    juce::TextButton chamber{"Chamber"},halo{"Halo"},horizon{"Horizon"},restore{"Original"};
    static constexpr const char* labels[H::Count]={"Size","Density","Diffusion","Early","Rise","Tail","Width","Rate","Low decay","High decay","Low Cut","High Cut"};
    static constexpr const char* tips[H::Count]={
        "Dimensões do espaço","Quantidade de energia nas linhas secundárias",
        "Dispersão das reflexões","Volume das primeiras reflexões","Crescimento do campo difuso",
        "Volume da cauda, independente do Mix","Abertura estéreo. Zero centraliza a ambiência.",
        "Velocidade da modulação. Ajuste a profundidade em MOD.",
        "Duração relativa dos graves","Duração relativa dos agudos",
        "Corta graves do efeito. Mínimo desliga.","Corta agudos do efeito. Máximo desliga."};
public:
    HexPanel(std::function<HexControls*()> get,std::function<void()> edit)
        : controls(std::move(get)), changed(std::move(edit))
    {
        if (auto* c=controls()) { initial=c->read(); listen=c->listen; }
        for (auto* button:{&solo,&mono})
        {
            button->setClickingTogglesState(true);
            button->setColour(juce::TextButton::buttonOnColourId,PixelPalette::textGold);
            button->setColour(juce::TextButton::textColourOnId,PixelPalette::textDarkInk);
            button->onClick=[this]
            {
                if (listen) listen->store((solo.getToggleState()?1:0)|(mono.getToggleState()?2:0));
            };
            addAndMakeVisible(button);
        }
        solo.setBounds(312,15,119,31);
        mono.setBounds(440,15,119,31);
        solo.setTooltip("Ouvir só a cauda deste bloco, sem som direto ou reflexões iniciais.");
        mono.setTooltip("Somar apenas o efeito em mono sem alterar o som direto.");
        setSize(580,456);
        for (size_t i=0;i<H::Count;++i)
        {
            auto& s=sliders[i];
            s.setBounds(106+column(i)*280,127+row(i)*44,173,34);
            s.setName(labels[i]);
            s.setTooltip(tips[i]);
            s.setSliderStyle(juce::Slider::LinearHorizontal);
            s.setTextBoxStyle(juce::Slider::TextBoxRight,false,54,26);
            s.setRange(0,100,1);
            s.setTextValueSuffix("%");
            if (i>=H::LowCut)
            {
                const bool hp=i==H::LowCut;
                s.setRange(hp ? 120 : 1500,hp ? 1000 : 20000,hp ? 1 : 10);
                s.setTextValueSuffix("");
                s.textFromValueFunction=[hp](double v)
                {
                    if (hp ? v<=120 : v>=20000) return juce::String("Off");
                    return juce::String(int(v))+" Hz";
                };
                s.setTextBoxStyle(juce::Slider::TextBoxRight,false,76,26);
            }
            s.setDoubleClickReturnValue(true,display(i,H{}.values[i]));
            s.setColour(juce::Slider::trackColourId,i<5 ? PixelPalette::ts8Glow : PixelPalette::textGold);
            s.onValueChange=[this,i]
            {
                if (auto* c=controls())
                {
                    c->values[i]=float((sliders[i].getValue()-display(i,0))/(display(i,1)-display(i,0)));
                    changed();
                }
            };
            addAndMakeVisible(s);
        }
        int x=20;
        for (auto* button:{&chamber,&halo,&horizon,&restore})
        {
            button->setBounds(x,59,129,31);
            x+=137;
            addAndMakeVisible(button);
        }
        chamber.onClick=[this]{apply({{.17f,.55f,.54f,.65f,.04f,.46f,.48f,.10f,.35f,.32f}});};
        halo.onClick=[this]{apply(H{});};
        horizon.onClick=[this]{apply({{.93f,.98f,.90f,.16f,.77f,.82f,.85f,.16f,.46f,.73f}});};
        restore.onClick=[this]{apply(initial);};
        refresh(initial);
        startTimerHz(12);
    }
    ~HexPanel() override { stopTimer(); if (listen) listen->store(0); }
    void paint(juce::Graphics& g) override
    {
        g.setColour(PixelPalette::panelBody);
        g.fillRoundedRectangle(getLocalBounds().toFloat(),12);
        g.setColour(PixelPalette::ts8Glow);
        g.setFont(juce::FontOptions(22.f,juce::Font::bold));
        g.drawText("HEX   /   Reverb",20,12,320,36,juce::Justification::centredLeft);
        g.setFont(juce::FontOptions(13.f,juce::Font::bold));
        g.drawText("SPACE",22,99,220,23,juce::Justification::centredLeft);
        g.setColour(PixelPalette::textGold);
        g.drawText("TAIL & MOTION",302,99,224,23,juce::Justification::centredLeft);
        g.setColour(PixelPalette::textPrimary);
        for(size_t i=0;i<H::Count;++i)
            g.drawText(labels[i],22+column(i)*280,127+row(i)*44,85,34,juce::Justification::centredLeft);
        g.setColour(PixelPalette::textSecondary);
        g.drawText("Tail Solo e Wet Mono afetam a saída ao vivo até fechar o painel.",22,399,540,20,juce::Justification::centredLeft);
        g.drawText("Original recupera os ajustes de abertura. Use SAVE para gravar.",22,420,540,20,juce::Justification::centredLeft);
    }
private:
    void refresh(const H& s)
    {
        for (size_t i=0;i<H::Count;++i)
            if (!sliders[i].isMouseButtonDown() && !sliders[i].hasKeyboardFocus(true))
                sliders[i].setValue(display(i,s.values[i]),juce::dontSendNotification);
    }
    void apply(H s)
    {
        if(auto* c=controls()) { c->set(s); refresh(s); changed(); }
    }
    void timerCallback() override
    {
        if(auto* c=controls()) refresh(c->read());
        else if(auto* box=findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    }
};
}