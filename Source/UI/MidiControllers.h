#pragma once
#include "Audio/MidiControllerManager.h"

namespace worship
{
class MidiControllers : public juce::Component, private juce::Timer
{
    using Port=MidiPortProfile;
    using Target=MidiTarget;
    using Manager=MidiControllerManager;
    using String=juce::String;
    using Colour=juce::Colour;
    static constexpr auto silent=juce::dontSendNotification;
    Manager& manager;
    std::function<bool(const String&)> isActive;
    std::function<void(const String&)> activate;
    juce::ComboBox ports,target,mode,kind,number,channel,low,high,global;
    juce::TextEditor label;
    juce::TextButton learn{"LEARN"},guide{"GUIADO"},apply{"SALVAR"},clear{"LIMPAR"},
                     load{"IMPORTAR"},save{"EXPORTAR"},enable{"ATIVAR"},skip{"PULAR"};
    juce::ToggleButton exclusive{"Somente perfil"};
    juce::Label monitor,status;
    juce::StringArray ids;
    int connected=0;
    Port* port=nullptr;
    int selected=0,captured=0,lastSequence=-1;
    bool guided=false;
    std::unique_ptr<juce::FileChooser> chooser;

    struct Foot final:juce::TextButton
    {
        String action,event;
        int lastHit=0,flash=0,value=0;
        bool selected=false;
        void paintButton(juce::Graphics& g,bool over,bool down) override
        {
            auto r=getLocalBounds().toFloat().reduced(1);
            const Colour accent(0xff78e5cd);
            g.setColour(flash || down ? Colour(0xff20554e) : selected || over ? Colour(0xff203642):Colour(0xff15232e));
            g.fillRoundedRectangle(r,9);
            g.setColour(selected ? accent:Colour(0xff35505c));
            g.drawRoundedRectangle(r,9,selected?1.8f:1.f);
            g.setColour(flash ? Colour(0xffffca74):selected?accent:Colour(0xff577281));
            g.fillEllipse(12,13,9,9);
            g.setColour(Colour(0xffedf6fa));
            g.setFont(juce::FontOptions(15.f,juce::Font::bold));
            g.drawFittedText(getButtonText(),28,6,getWidth()-36,22,juce::Justification::centredLeft,1);
            g.setColour(accent);
            g.setFont(juce::FontOptions(13.f));
            g.drawFittedText(action,12,32,getWidth()-24,20,juce::Justification::centredLeft,1);
            g.setColour(Colour(0xffa9becc));
            g.drawText(event,12,55,getWidth()-20,18,juce::Justification::centredLeft);
            g.setColour(accent);
            g.fillRect(12,78,(getWidth()-24)*value/127,2);
        }
    };
    std::array<Foot,Port::count> pads;

    static String title(Target t)
    {
        if(t==Target::None) return "Ignorar";
        if(t>=Target::Scene1 && t<=Target::Scene8)
            return "Cena "+String::charToString(juce::juce_wchar('A'+int(t)-int(Target::Scene1)));
        return Manager::getTargetDisplayName(t);
    }
    static Target suggested(int row)
    {
        static constexpr Target defaults[]{Target::Scene1,Target::Scene2,Target::Scene3,Target::Scene4,
            Target::Scene5,Target::Scene6,Target::ExpPedal,Target::WahPosition,Target::PresetPrev,Target::PresetNext};
        return defaults[row];
    }
    void say(const String& text) {status.setText(text,silent);}
    bool online() const {return port && ports.getSelectedItemIndex()<connected && isActive(port->id);}
    void stopLearn()
    {
        if(port) port->learning=-1;
        guided=false;
        captured=0;
        learn.setButtonText("LEARN");
        skip.setVisible(false);
        apply.setButtonText("SALVAR");
    }
    void saveChanges()
    {
        say(manager.saveProfiles() ? "Perfil salvo neste computador." : "Falha ao gravar midi_controllers.json");
    }
    void setEvent(int event)
    {
        kind.setSelectedId(event ? Port::kind(event) : Port::CC,silent);
        channel.setSelectedId(event ? Port::channel(event):1,silent);
        number.setSelectedId(event ? Port::number(event)+1:0,silent);
        mode.setEnabled(kind.getSelectedId()!=Port::PC);
    }
    void select(int row)
    {
        stopLearn();
        selected=row;
        for(int i=0;i<Port::count;++i)
        {
            auto& pad=pads[i];
            const auto b=port ? port->get(i):Port::Binding{};
            pad.selected=i==row;
            pad.setButtonText(port ? port->labels[i] : Port::defaultName(i));
            pad.action=b.event ? title(b.target):"Livre";
            pad.event=Port::describe(b.event);
            pad.lastHit=port ? port->hits[i].load():0;
            pad.value=port ? port->values[i].load():0;
            pad.flash=0;
            pad.repaint();
        }
        const auto b=port ? port->get(row):Port::Binding{};
        label.setText(pads[row].getButtonText(),false);
        global.setSelectedId(0,silent);
        target.setSelectedId(int(b.event ? b.target:suggested(row))+1,silent);
        mode.setSelectedId(b.mode+1,silent);
        low.setSelectedId(b.low+1,silent);
        high.setSelectedId(b.high+1,silent);
        setEvent(b.event);
        exclusive.setToggleState(port && port->exclusive.load(),silent);
        say(port ? "Escolha LEARN, acione o controle e confirme em SALVAR." : "Conecte uma controladora MIDI para iniciar.");
    }
    void choosePort()
    {
        stopLearn();
        port=ids.isEmpty()?nullptr:manager.findPort(ids[ports.getSelectedItemIndex()]);
        lastSequence=-1;
        monitor.setText({},silent);
        select(0);
        for(auto* c:getChildren()) if(c!=&ports && c!=&status && c!=&monitor) c->setEnabled(port!=nullptr);
        mode.setEnabled(port && kind.getSelectedId()!=Port::PC);
        const bool present=port && ports.getSelectedItemIndex()<connected;
        enable.setEnabled(present && !online());
        enable.setButtonText(online()?"ATIVO":present?"ATIVAR":"OFFLINE");
        guide.setEnabled(online());
        learn.setEnabled(online());
        if(port && !online()) say("Edite o perfil manualmente ou conecte e ative a entrada para usar LEARN.");
    }
public:
    void refresh(const juce::StringArray& attached)
    {
        const auto old=port?port->id:String{};
        ports.clear(silent);
        ids=attached;
        connected=ids.size();
        manager.forEachPort([this](const Port& p)
        {
            if(!ids.contains(p.id)) ids.add(p.id);
        });
        juce::StringArray labels;
        for(int i=0;i<ids.size();++i)
        {
            const auto name=manager.findPort(ids[i])->name;
            auto text=name;
            int suffix=1;
            while(labels.contains(text)) text=name+" ("+String(++suffix)+")";
            labels.add(text);
            ports.addItem(text+(i>=connected?"  [offline]":""),i+1);
        }
        int index=ids.indexOf(old);
        if(index<0 || (index>=connected && connected)) index=0;
        ports.setSelectedItemIndex(index,silent);
        choosePort();
    }
private:
    void arm(bool sequence)
    {
        if(!online()) {say("Ative a entrada MIDI antes de aprender.");return;}
        manager.disarmLearn();
        guided=sequence;
        captured=0;
        port->minSeen=127;
        port->maxSeen=0;
        port->learning=0;
        learn.setButtonText("CANCELAR");
        apply.setButtonText(guided?"SALVAR >":"SALVAR");
        skip.setVisible(guided);
        say("Acione "+port->labels[selected]+". Para calibrar o pedal, percorra todo o curso.");
    }
    void next()
    {
        if(selected==Port::count-1) {select(selected);say("Perfil configurado.");return;}
        select(selected+1);
        arm(true);
    }
    void commit()
    {
        if(port && port->learning.load()>0) refreshMessages();
        if(!port || number.getSelectedId()==0 || port->learning==0)
        {say("Informe o comando MIDI ou acione o controle primeiro.");return;}
        const int event=Port::key(kind.getSelectedId(),channel.getSelectedId(),number.getSelectedId()-1);
        const int duplicate=port->find(event);
        if(duplicate>=0 && duplicate!=selected)
        {say("Comando em uso por "+port->labels[duplicate]+". Use outro ou limpe o anterior.");return;}
        const auto t=Target(target.getSelectedId()-1);
        if(Port::kind(event)==Port::PC && t!=Target::None && !Manager::isButtonTarget(t))
        {say(String::fromUTF8("PC requer uma ação de botão. Para controle contínuo, use CC."));return;}
        if(!port->set(selected,{event,t,mode.getSelectedId()-1,low.getSelectedId()-1,high.getSelectedId()-1}))
        {say("Confira os limites. MIN precisa ser menor que MAX.");return;}
        const auto name=label.getText().trim();
        port->labels[selected]=name.isNotEmpty()?name:String(Port::defaultName(selected));
        const bool advance=guided;
        select(selected);
        if(!manager.saveProfiles()) {say("Falha ao gravar midi_controllers.json");return;}
        if(advance) next(); else say("Perfil salvo neste computador.");
    }
    void transfer(bool importing)
    {
        if(!port) return;
        stopLearn();
        const auto id=port->id;
        chooser=std::make_unique<juce::FileChooser>(importing?"Importar perfil LanternRig":"Exportar perfil LanternRig",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("controller.json"),"*.json");
        using F=juce::FileBrowserComponent;
        chooser->launchAsync(F::canSelectFiles|(importing?F::openMode:F::saveMode|F::warnAboutOverwriting),
            [safe=juce::Component::SafePointer<MidiControllers>(this),id,importing](const juce::FileChooser& fc)
        {
            const auto file=fc.getResult();
            if(!safe || !safe->port || safe->port->id!=id || file==juce::File{}) return;
            if(!importing)
            {
                safe->say(file.replaceWithText(juce::JSON::toString(safe->port->encode()))?"Perfil exportado.":"Erro ao exportar.");
                return;
            }
            const auto data=juce::JSON::parse(file);
            juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::QuestionIcon,"Importar perfil",
                "Substituir os controles de "+safe->port->name+" pelo perfil selecionado?","Importar","Cancelar",safe.getComponent(),
                juce::ModalCallbackFunction::create([safe,id,data](int ok)
            {
                if(!ok || !safe || !safe->port || safe->port->id!=id) return;
                if(!safe->port->import(data)) {safe->say("Falha na leitura. Os controles foram preservados.");return;}
                safe->select(0);
                safe->saveChanges();
            }));
        });
    }
    void timerCallback() override { refreshMessages(); }
public:
    void refreshMessages()
    {
        if(!port) return;
        const int seq=port->sequence.load();
        if(lastSequence!=seq)
        {
            lastSequence=seq;
            const auto ev=port->lastEvent.load();
            String info=ev ? Port::describe(ev)+"   VAL "+String(port->lastValue.load()) : online()?"Aguardando MIDI":"Entrada inativa";
            if(ev && Port::kind(ev)==Port::CC)
            {
                const auto global=manager.getMappingForCc(Port::number(ev));
                if(global.target!=Target::None) info+="    Global: "+title(global.target);
            }
            monitor.setText(info,silent);
        }
        const int ev=port->learning.load();
        if(ev>0)
        {
            if(captured!=ev)
            {
                captured=ev;
                setEvent(ev);
                const auto global=manager.getMappingForCc(Port::number(ev));
                if(Port::kind(ev)==Port::CC && !port->get(selected).event && global.target!=Target::None)
                {
                    target.setSelectedId(int(global.target)+1,silent);
                    mode.setSelectedId(int(global.triggerMode)+1,silent);
                }
                say(Port::describe(ev)+" recebido. Confira o destino e clique em SALVAR.");
            }
            if(!Manager::isButtonTarget(Target(target.getSelectedId()-1)) && port->maxSeen-port->minSeen>=16)
            {
                low.setSelectedId(port->minSeen+1,silent);
                high.setSelectedId(port->maxSeen+1,silent);
            }
        }
        for(int i=0;i<Port::count;++i)
        {
            auto& pad=pads[i];
            const int hits=port->hits[i].load();
            if(hits!=pad.lastHit)
            {
                pad.lastHit=hits;
                pad.flash=5;
                pad.value=port->values[i];
                pad.repaint();
            }
            else if(pad.flash && --pad.flash==0) pad.repaint();
        }
    }
public:
    MidiControllers(Manager& m,std::function<bool(const String&)> active,std::function<void(const String&)> start)
        :manager(m),isActive(std::move(active)),activate(std::move(start))
    {
        setSize(896,548);
        auto add=[this](juce::Component& c,int x,int y,int w,int h=32){addAndMakeVisible(c);c.setBounds(x,y,w,h);};
        add(ports,22,46,284); add(enable,312,46,83); add(monitor,400,46,474);
        ports.setTextWhenNothingSelected("Sem entradas MIDI");
        ports.onChange=[this]{choosePort();};
        enable.onClick=[this]{if(port){activate(port->id);choosePort();if(!online()) say("Falha ao abrir a entrada. Confira o driver.");}};
        for(int i=0;i<Port::count;++i)
        {
            add(pads[i],22+i%5*172,95+i/5*94,164,87);
            pads[i].onClick=[this,i]{select(i);};
        }
        add(label,22,312,147); label.setInputRestrictions(18);
        add(kind,176,312,80); kind.addItemList({"CC","PC","NOTE"},1);
        add(number,263,312,70); add(channel,340,312,64);
        add(target,411,312,210); add(mode,628,312,104); add(low,739,312,63); add(high,809,312,65);
        for(int i=0;i<128;++i) for(auto* c:{&number,&low,&high}) c->addItem(String(i),i+1);
        for(int i=1;i<=16;++i) channel.addItem(String(i),i);
        for(int i=0;i<int(Target::Count);++i) target.addItem(title(Target(i)),i+1);
        mode.addItemList({"Toggle","Switch","Pulse"},1);
        mode.setTooltip("Toggle: alterna ao pressionar. Switch: segue ligado/desligado. Pulse: aceita pulsos repetidos.");
        kind.onChange=[this]{mode.setEnabled(kind.getSelectedId()!=Port::PC);};
        add(learn,22,360,120); add(guide,150,360,118); add(skip,276,360,84);
        add(global,369,360,248);
        global.setTextWhenNothingSelected("Usar CC do mapa global...");
        for(const auto& mapping:manager.getAllMappings())
            if(mapping.target!=Target::None)
                global.addItem("CC "+String(mapping.ccNumber)+"  /  "+title(mapping.target),mapping.ccNumber+1);
        global.onChange=[this]
        {
            const int cc=global.getSelectedId()-1;
            if(cc<0) return;
            const auto mapping=manager.getMappingForCc(cc);
            stopLearn();
            setEvent(Port::key(Port::CC,channel.getSelectedId(),cc));
            target.setSelectedId(int(mapping.target)+1,silent);
            mode.setSelectedId(int(mapping.triggerMode)+1,silent);
            say("Copia o toque simples. Confira o canal antes de salvar. Gestos extras ficam no mapa global.");
        };
        add(clear,627,360,102);add(apply,737,360,137);
        learn.onClick=[this]{if(port && port->learning>=0) select(selected); else arm(false);};
        guide.onClick=[this]{select(0);arm(true);};
        skip.onClick=[this]{next();};
        clear.onClick=[this]{if(port){port->set(selected,{});port->labels[selected]=Port::defaultName(selected);select(selected);saveChanges();}};
        apply.onClick=[this]{commit();};
        label.onReturnKey=[this]{commit();};
        add(status,22,397,852,35);
        add(exclusive,22,453,185);
        exclusive.onClick=[this]{if(port){port->exclusive=exclusive.getToggleState();saveChanges();}};
        add(load,627,453,118);add(save,753,453,121);
        load.onClick=[this]{transfer(true);};
        save.onClick=[this]{transfer(false);};
        startTimerHz(20);
    }
    ~MidiControllers() override {stopTimer();stopLearn();}
    void paint(juce::Graphics& g) override
    {
        g.fillAll(Colour(0xff0e1821));
        g.setColour(Colour(0xff78e5cd));
        g.setFont(juce::FontOptions(17.f,juce::Font::bold));
        g.drawText("CONTROLADORAS MIDI",22,9,360,28,juce::Justification::centredLeft);
        g.setFont(juce::FontOptions(13.f,juce::Font::bold));
        const juce::Component* fields[]{&label,&kind,&number,&channel,&target,&mode,&low,&high};
        const char* names[]{"NOME","TIPO","Nº","CANAL","DESTINO","MODO","MIN","MAX"};
        for(int i=0;i<8;++i)
            g.drawText(String::fromUTF8(names[i]),fields[i]->getX(),288,fields[i]->getWidth(),20,juce::Justification::centredLeft);
        g.setColour(Colour(0xff334654));g.fillRect(22,438,852,1);
        g.setColour(Colour(0xffbaced8));
        g.drawText("Somente perfil ignora comandos sem destino. Desmarcado, eles seguem o mapa MIDI global.",22,496,852,25,juce::Justification::centredLeft);
    }
};
}
