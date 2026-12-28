#pragma once
#include "DSP/ChainEq.h"
#include "UI/PixelArtAssets.h"
#include "UI/Faceplates.h"

namespace worship
{
class ChainEqView final : public juce::Component, private juce::Timer
{
public:
    ChainEqView(ChainEq& processor, ChainEqControl& parameters, std::function<void()> edited)
        : dsp(processor), control(parameters), changed(std::move(edited))
    {
        setOpaque(true);
        mode.addItemList({"Parametric 6", "Graphic 10", "Cuts only"},1);
        for (juce::Component* c : std::array<juce::Component*,5>{&mode,&band,&reset,&spectrum,&power})
            addAndMakeVisible(c);
        spectrum.setClickingTogglesState(true);
        spectrum.setToggleState(true, juce::dontSendNotification);
        spectrum.onClick = [this]{ updateCapture(); };
        power.onClick = [this]{ settings.enabled = !settings.enabled; commit(); };
        reset.onClick = [this]
        {
            const auto old = settings;
            settings = {};
            settings.mode = old.mode;
            settings.enabled = old.enabled;
            commit();
        };
        mode.onChange = [this]{ settings.mode = mode.getSelectedId()-1; selected = 0; commit(); };
        band.onChange = [this]{ selected = std::max(0, band.getSelectedId()-1); sync(); };
        auto setup = [this](juce::Slider& slider, double lo, double hi, double step, const char* suffix)
        {
            slider.setSliderStyle(juce::Slider::LinearHorizontal);
            slider.setRange(lo,hi,step);
            slider.setTextBoxStyle(juce::Slider::TextBoxRight,false,80,23);
            slider.setTextValueSuffix(suffix);
            if (lo > 0) slider.setSkewFactorFromMidPoint(std::sqrt(lo*hi));
            slider.setColour(juce::Slider::trackColourId, PixelPalette::ts8Glow);
            addAndMakeVisible(slider);
        };
        setup(low,20,1000,1," Hz");
        setup(high,1000,20000,1," Hz");
        setup(freq,20,20000,1," Hz");
        setup(gain,-12,12,.1," dB");
        setup(q,.2,12,.01,"");
        low.onValueChange = [this]{ settings.low = float(low.getValue()); commit(); };
        high.onValueChange = [this]{ settings.high = float(high.getValue()); commit(); };
        gain.onValueChange = [this]{ level() = float(gain.getValue()); commit(); };
        freq.onValueChange = [this]{ if (!settings.mode) { settings.freq[selected] = float(freq.getValue()); commit(); } };
        q.onValueChange = [this]{ if (!settings.mode) { settings.q[selected] = float(q.getValue()); commit(); } };
        sync();
    }
    ~ChainEqView() override { stopTimer(); dsp.analyse = false; }
    void visibilityChanged() override
    {
        if (isShowing()) { sync(); startTimerHz(24); }
        else stopTimer();
        updateCapture();
    }
    void parentHierarchyChanged() override { visibilityChanged(); }
    void resized() override
    {
        auto area = getLocalBounds().reduced(12,6);
        auto top = area.removeFromTop(32);
        mode.setBounds(top.removeFromLeft(std::min(160, top.getWidth()/5)).reduced(3,1));
        for (auto* b : {&reset,&spectrum,&power})
            b->setBounds(top.removeFromRight(std::min(94,getWidth()/10)).reduced(3,1));
        auto bottom = area.removeFromBottom(32);
        band.setBounds(bottom.removeFromLeft(std::min(138,bottom.getWidth()/5)).reduced(3,1));
        auto place = [](juce::Slider& s, juce::Rectangle<int> box, int label)
        {
            s.setBounds(box.withTrimmedLeft(label));
        };
        place(low, top.removeFromLeft(top.getWidth()/2),64);
        place(high,top,64);
        place(freq,bottom.removeFromLeft(bottom.getWidth()/3),42);
        place(gain,bottom.removeFromLeft(bottom.getWidth()/2),42);
        place(q,bottom,22);
        artwork = {};
        if (area.getWidth() >= 800 && area.getHeight() >= 108)
        {
            const int side = std::min(198,area.getHeight()-8);
            artwork = area.removeFromRight(side).withSizeKeepingCentre(side,side).toFloat();
        }
        plot = area.reduced(40,3).withTrimmedBottom(18).toFloat();
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(PixelPalette::bgCanvas);
        if (plot.isEmpty()) return;
        faceplates::inlay(g,faceplates::eq,artwork,8.f);
        g.setFont(12.f);
        g.setColour(PixelPalette::textPrimary);
        auto label = [&](juce::Slider& s, juce::String text, int w)
        {
            if (s.isVisible()) g.drawText(text,s.getX()-w,s.getY(),w,32,juce::Justification::centredRight);
        };
        label(low,settings.low==20 ? "LO OFF" : "LO CUT",64);
        label(high,settings.high==20000 ? "HI OFF" : "HI CUT",64);
        label(freq,"FREQ",42);
        label(gain,"GAIN",42);
        label(q,"Q",22);
        if (settings.mode == 2)
            g.drawText("Drag the gold handles to adjust the cuts",0,getHeight()-38,getWidth(),32,juce::Justification::centred);
        g.setColour(juce::Colour(0xff102125));
        g.fillRoundedRectangle(plot,6);
        for (int hz : {20,50,100,200,500,1000,2000,5000,10000,20000})
        {
            int x = int(xFor(float(hz)));
            g.setColour(juce::Colours::white.withAlpha(.09f));
            g.drawVerticalLine(x,plot.getY(),plot.getBottom());
            g.setColour(PixelPalette::textSecondary);
            g.drawText(hz>=1000 ? juce::String(hz/1000)+"k" : juce::String(hz),x-19,int(plot.getBottom()),38,18,juce::Justification::centred);
        }
        for (int db : {-12,-6,0,6,12})
        {
            int y = int(yFor(float(db)));
            g.setColour(juce::Colours::white.withAlpha(db ? .10f : .35f));
            g.drawHorizontalLine(y,plot.getX(),plot.getRight());
            g.setColour(PixelPalette::textSecondary);
            g.drawText(juce::String(db),int(plot.getX())-36,y-8,30,16,juce::Justification::centredRight);
        }
        if (spectrum.getToggleState())
        {
            juce::Path fill;
            fill.startNewSubPath(plot.getX(),plot.getBottom());
            for (int i=0;i<bins;++i)
                fill.lineTo(plot.getX()+plot.getWidth()*i/(bins-1),plot.getBottom()-plot.getHeight()*trace[i]);
            fill.lineTo(plot.getRight(),plot.getBottom());
            fill.closeSubPath();
            g.setColour(PixelPalette::inputCyan.withAlpha(.28f));
            g.fillPath(fill);
            g.setColour(PixelPalette::inputCyan);
            for (int db : {0, -24, -48, -72})
                g.drawText(juce::String(db),int(plot.getRight())+5,int(plot.getY()-plot.getHeight()*db/96)-6,34,14,juce::Justification::centredLeft);
        }
        EqBank bank;
        bank.configure(settings,dsp.rate.load());
        juce::Path curve;
        for (int i=0;i<=400;++i)
        {
            float x = plot.getX()+plot.getWidth()*i/400;
            float y = yFor(std::clamp(bank.response(hzAt(x)),-15.f,15.f));
            if (!i) curve.startNewSubPath(x,y);
            else curve.lineTo(x,y);
        }
        g.setColour(settings.enabled ? PixelPalette::ts8Glow : PixelPalette::textSecondary);
        g.strokePath(curve, juce::PathStrokeType(2.2f));
        for (int i=0;i<number();++i)
        {
            auto p = point(i);
            g.setColour(i==selected ? PixelPalette::ts8Glow : PixelPalette::textPrimary);
            g.fillEllipse(p.x-8,p.y-8,16,16);
            g.setColour(PixelPalette::bgCanvas);
            g.drawText(juce::String(i+1),int(p.x)-9,int(p.y)-8,18,16,juce::Justification::centred);
        }
        g.setColour(PixelPalette::textGold);
        for (float hz : {settings.low,settings.high})
            g.fillRoundedRectangle(xFor(hz)-6,plot.getBottom()-12,12,12,3);
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        drag = -1;
        float best = 16;
        for (int i=0;i<number();++i)
        {
            const float d = point(i).getDistanceFrom(e.position);
            if (d < best) { best = d; drag = i; }
        }
        if (std::abs(e.position.y-plot.getBottom()+6)<10)
        {
            if (std::abs(xFor(settings.low)-e.position.x)<10) drag = 10;
            else if (std::abs(xFor(settings.high)-e.position.x)<10) drag = 11;
        }
        if (drag>=0 && drag<10) { selected = drag; sync(); }
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (drag < 0 || plot.isEmpty()) return;
        float hz = std::round(hzAt(e.position.x));
        if (drag==10) settings.low = std::clamp(hz,20.f,1000.f);
        else if (drag==11) settings.high = std::clamp(hz,1000.f,20000.f);
        else
        {
            if (!settings.mode) settings.freq[selected] = hz;
            level() = std::clamp(std::round((plot.getCentreY()-e.position.y)*300/plot.getHeight())*.1f,-12.f,12.f);
        }
        commit();
    }
private:
    juce::Rectangle<float> artwork;
    void commit() { control.store(settings); sync(); changed(); }
    int number() const { return settings.mode==0 ? 6 : settings.mode==1 ? 10 : 0; }
    float& level() { return settings.mode==1 ? settings.graphic[selected] : settings.gain[selected]; }
    float xFor(float hz) const { return plot.getX()+plot.getWidth()*std::log10(hz/20)/3; }
    float yFor(float db) const { return plot.getCentreY()-plot.getHeight()*db/30; }
    float hzAt(float x) const { return 20*std::pow(1000.f,std::clamp((x-plot.getX())/plot.getWidth(),0.f,1.f)); }
    juce::Point<float> point(int i) const
    {
        return settings.mode==1 ? juce::Point<float>(xFor(settings.centres[i]),yFor(settings.graphic[i]))
                                : juce::Point<float>(xFor(settings.freq[i]),yFor(settings.gain[i]));
    }
    void sync()
    {
        settings = control.load();
        const auto silent = juce::dontSendNotification;
        mode.setSelectedId(settings.mode+1,silent);
        power.setButtonText(settings.enabled ? "EQ ON" : "BYPASS");
        low.setValue(settings.low,silent);
        high.setValue(settings.high,silent);
        if (selected>=number()) selected=0;
        if (band.getNumItems()!=number())
        {
            band.clear(silent);
            for (int i=1;i<=number();++i) band.addItem("Band "+juce::String(i),i);
        }
        band.setVisible(number()>0);
        gain.setVisible(number()>0);
        freq.setVisible(number()>0);
        q.setVisible(settings.mode==0);
        if (number())
        {
            band.setSelectedId(selected+1,silent);
            gain.setValue(level(),silent);
            freq.setEnabled(settings.mode==0);
            freq.setValue(settings.mode ? settings.centres[selected] : settings.freq[selected],silent);
            if (!settings.mode) q.setValue(settings.q[selected],silent);
        }
        repaint();
    }
    void updateCapture()
    {
        dsp.analyse = isShowing() && spectrum.getToggleState();
        if (!dsp.analyse) { trace.fill(0); history.fill({}); }
        repaint();
    }
    void timerCallback() override
    {
        if (settings != control.load()) sync();
        if (!dsp.analyse) return;
        const int n = dsp.drain(incoming.data(),int(incoming.size()));
        for (int i=0;i<n;++i) { history[pos] = incoming[i]; pos=(pos+1)%size; }
        if (!n) { for (auto& v : trace) v *= .9f; repaint(); return; }
        std::array<float,bins> peak {};
        const float sr = float(dsp.rate.load());
        for (int ch=0;ch<2;++ch)
        {
            for (int i=0;i<size;++i) fftData[i] = history[(pos+i)%size][ch];
            window.multiplyWithWindowingTable(fftData.data(),size);
            fft.performFrequencyOnlyForwardTransform(fftData.data(),true);
            for (int k=1;k<size/2;++k)
            {
                float hz = sr*k/size;
                if (hz<20 || hz>20000) continue;
                int i = int(std::log10(hz/20)*(bins-1)/3);
                peak[i] = std::max(peak[i],fftData[k]*2/size);
            }
        }
        for (int i=0;i<bins;++i)
            trace[i] = std::max(trace[i]*.93f, std::clamp(1+juce::Decibels::gainToDecibels(peak[i])/96.f,0.f,1.f));
        repaint();
    }
    ChainEq& dsp;
    ChainEqControl& control;
    std::function<void()> changed;
    ChainEqSettings settings;
    juce::ComboBox mode,band;
    juce::TextButton reset {"Reset"}, spectrum {"Spectrum"}, power {"EQ ON"};
    juce::Slider low,high,freq,gain,q;
    juce::Rectangle<float> plot;
    int selected=0, drag=-1, pos=0;
    static constexpr int order=12, size=1<<order, bins=240;
    juce::dsp::FFT fft {order};
    juce::dsp::WindowingFunction<float> window {size,juce::dsp::WindowingFunction<float>::hann};
    std::array<ChainEq::Frame,16384> incoming {};
    std::array<ChainEq::Frame,size> history {};
    std::array<float,size*2> fftData {};
    std::array<float,bins> trace {};
};
}
