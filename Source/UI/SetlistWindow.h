#pragma once
#include "Audio/Setlist.h"
#include "Audio/AssetLibraryManager.h"
#include "UI/PixelArtAssets.h"

namespace worship
{
class SetlistWindow final : public juce::DocumentWindow
{
public:
    using Load = std::function<juce::String(const SetSong&)>;
    SetlistWindow(PresetManager& pm, Load fn)
        : DocumentWindow("LanternRig   /   SETLIST", PixelPalette::bgCanvas, closeButton),
          library(pm), load(std::move(fn))
    {
        setUsingNativeTitleBar(false);
        panel.setSize(696,490);
        setContentNonOwned(&panel,true);
        auto place = [this](juce::Component& c,int x,int y,int w,int h)
        {
            panel.addAndMakeVisible(c);
            c.setBounds(x,y,w,h);
        };
        auto label = [&](juce::Label& l,int x,int y,int w,int h,float size,juce::Colour colour)
        {
            place(l,x,y,w,h);
            l.setFont(juce::FontOptions(size,juce::Font::bold));
            l.setColour(juce::Label::textColourId,colour);
        };
        label(now,18,10,658,38,25,PixelPalette::ts8Glow);
        label(next,18,49,658,26,15,PixelPalette::textGold);
        place(previous,22,86,134,38);
        place(activate,164,86,152,38);
        place(forward,324,86,134,38);
        place(stage,476,86,198,38);
        stage.setTooltip("Preset Prev/Next e Page Up/Down passam a navegar pelas musicas.");
        place(order,22,142,352,34);
        place(up,382,142,48,34);
        place(down,436,142,48,34);
        place(add,492,142,86,34);
        place(remove,586,142,88,34);
        auto field = [&](juce::Component& c,const juce::String& caption,int x,int y,int w,int h=32)
        {
            auto* l = captions.add(new juce::Label({},caption));
            label(*l,x,y,w,21,12,PixelPalette::textSecondary);
            place(c,x,y+22,w,h);
        };
        field(name,"MUSICA / PARTE",22,190,316);
        field(key,"TOM",348,190,92);
        field(bpm,"BPM",450,190,74);
        field(scene,"CENA",534,190,140);
        field(preset,"BANCO  /  PRESET",22,254,436);
        field(pad,"PAD",468,254,206);
        field(notes,"NOTAS DA MUSICA",22,318,652,60);
        notes.setMultiLine(true,true);
        notes.setReturnKeyStartsNewLine(true);
        name.setInputRestrictions(100);
        bpm.setInputRestrictions(3,"0123456789");
        for (int i=0;i<24;++i) { SetSong s; s.key=i; key.addItem(s.keyName(),i+1); }
        for (int i=0;i<8;++i) scene.addItem(juce::String::charToString(juce::juce_wchar('A'+i)),i+1);
        pad.addItemList({"Manter","Desligar","Ligar no tom"},1);
        label(status,18,414,412,60,14,PixelPalette::textGold);
        place(cancel,436,424,100,36);
        place(save,544,424,130,36);
        for (auto* btn : {&save,&activate})
        {
            btn->setColour(juce::TextButton::buttonColourId,PixelPalette::ts8Glow);
            btn->setColour(juce::TextButton::textColourOffId,PixelPalette::bgCanvas);
        }
        for (auto* btn : {&previous,&forward,&activate,&add,&up,&down,&remove,&cancel,&save})
            btn->setWantsKeyboardFocus(false);
        for (auto* t : {&name,&bpm,&notes}) t->onTextChange=[this]{ edited(); };
        for (auto* c : {&key,&scene,&preset,&pad}) c->onChange=[this]{ edited(); };
        previous.onClick=[this]{ step(-1); };
        forward.onClick=[this]{ step(1); };
        activate.onClick=[this]{ play(selected); };
        stage.onClick=[this]{ refresh(); };
        order.onChange=[this]{ display(order.getSelectedItemIndex()); };
        add.onClick=[this]{ display(-1); edited(); name.grabKeyboardFocus(); };
        cancel.onClick=[this]{ display(active>=0 ? active : (list.songs.empty() ? -1 : 0)); };
        save.onClick=[this]{ commit(); };
        up.onClick=[this]{ move(-1); };
        down.onClick=[this]{ move(1); };
        remove.onClick=[this]
        {
            const int index=selected;
            if (!inRange(index)) return;
            juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::QuestionIcon,
                "Remover da setlist?",list.songs[size_t(index)].name,"Remover","Cancelar",this,
                juce::ModalCallbackFunction::create([safe=juce::Component::SafePointer<SetlistWindow>(this),index](int result)
                {
                    if (!safe || !result || safe->selected!=index || !safe->inRange(index)) return;
                    auto copy=safe->list;
                    copy.songs.erase(copy.songs.begin()+index);
                    if (!safe->store(copy)) return;
                    if (safe->active==index) safe->active=-1;
                    else if (safe->active>index) --safe->active;
                    safe->display(std::min(index,int(copy.songs.size())-1));
                }));
        };
        readable=list.read(file);
        centreWithSize(getWidth(),getHeight());
    }
    ~SetlistWindow() override { clearContentComponent(); }
    void open(int patch,int initialScene,int tempo)
    {
        defaultPatch=patch;
        defaultScene=initialScene;
        defaultTempo=tempo;
        if (!dirty) display(inRange(active) ? active : (list.songs.empty() ? -1 : 0));
        setVisible(true);
        toFront(true);
        if (list.songs.empty()) name.grabKeyboardFocus();
    }
    void closeButtonPressed() override
    {
        stage.setToggleState(false,juce::dontSendNotification);
        setVisible(false);
    }
    void detachSong()
    {
        active=-1;
        if (isVisible()) refresh();
    }
    bool stageOn() const { return isVisible() && stage.getToggleState(); }
    bool keyPressed(const juce::KeyPress& k) override
    {
        if (stageOn() && (k==juce::KeyPress::pageUpKey || k==juce::KeyPress::pageDownKey))
        {
            step(k==juce::KeyPress::pageUpKey ? -1 : 1);
            return true;
        }
        return false;
    }
    void step(int delta)
    {
        if (dirty || juce::ModalComponentManager::getInstance()->getNumModalComponents()>0)
        { message("Finalize a edicao antes de trocar."); return; }
        play(active<0 ? selected : active+delta);
    }
private:
    bool inRange(int i) const { return i>=0 && i<int(list.songs.size()); }
    void message(const juce::String& s) { status.setText(s,juce::dontSendNotification); }
    bool store(const Setlist& updated)
    {
        if (!readable || !updated.save(file)) { message("Falha ao salvar Settings/setlist.json"); return false; }
        list=updated;
        return true;
    }
    void play(int i)
    {
        if (!inRange(i)) { message("Limite da setlist."); return; }
        const auto error=load(list.songs[size_t(i)]);
        if (error.isNotEmpty()) { message(error); return; }
        active=i;
        display(i);
        grabKeyboardFocus();
    }
    void move(int delta)
    {
        int dest=selected+delta;
        if (!inRange(dest) || !inRange(selected)) return;
        auto copy=list;
        std::swap(copy.songs[size_t(selected)],copy.songs[size_t(dest)]);
        if (!store(copy)) return;
        if (active==selected) active=dest;
        else if (active==dest) active=selected;
        display(dest);
    }
    void commit()
    {
        const int p=preset.getSelectedItemIndex();
        if (p<0 || p>=int(paths.size())) { message("Escolha um preset disponivel."); return; }
        SetSong s{name.getText().trim(),paths[size_t(p)].first,paths[size_t(p)].second,notes.getText(),
                  bpm.getText().getIntValue(),key.getSelectedItemIndex(),scene.getSelectedItemIndex(),pad.getSelectedItemIndex()};
        if (!s.valid()) { message("Informe nome e BPM entre 40 e 240."); return; }
        auto copy=list;
        const int i=selected<0 ? int(copy.songs.size()) : selected;
        if (selected<0) copy.songs.push_back(s);
        else copy.songs[size_t(i)]=s;
        if (!store(copy)) return;
        if (active==i) active=-1;
        display(i);
        message("Salvo. Use CARREGAR para tocar.");
    }
    void edited()
    {
        if (populating) return;
        dirty=true;
        refresh();
        message("Salve ou cancele antes de navegar.");
    }
    void display(int index)
    {
        const juce::ScopedValueSetter<bool> filling(populating,true);
        selected=index;
        dirty=false;
        SetSong s;
        if (inRange(index)) s=list.songs[size_t(index)];
        else { s.bpm=defaultTempo; s.scene=defaultScene; }
        order.clear(juce::dontSendNotification);
        for (int i=0;i<int(list.songs.size());++i)
            order.addItem(juce::String(i+1)+"    "+list.songs[size_t(i)].name,i+1);
        order.setTextWhenNothingSelected("Nova musica");
        order.setSelectedId(index+1,juce::dontSendNotification);
        name.setText(s.name,false);
        notes.setText(s.notes,false);
        bpm.setText(juce::String(s.bpm),false);
        key.setSelectedId(s.key+1,juce::dontSendNotification);
        scene.setSelectedId(s.scene+1,juce::dontSendNotification);
        pad.setSelectedId(s.pad+1,juce::dontSendNotification);
        paths.clear();
        preset.clear(juce::dontSendNotification);
        int id=0;
        for (const auto& b : library.getBanks())
            for (const auto& p : b.patches)
            {
                paths.emplace_back(b.folder.getFileName(),p.file.getFileName());
                int n=int(paths.size());
                preset.addItem(b.name+"   /   "+p.name,n);
                if (index<0 ? (library.getPatch(library.getActiveBankIndex(),defaultPatch)==&p)
                            : (paths.back().first==s.bank && paths.back().second==s.patch)) id=n;
            }
        preset.setTextWhenNothingSelected(index<0 ? "Escolha um preset" : "Ausente: "+s.patch);
        preset.setSelectedId(id,juce::dontSendNotification);
        refresh();
        message(!readable ? "Setlist ilegivel. Arquivo preservado." :
                index>=0 && !id ? "Preset ausente. Selecione outro e salve." :
                "SALVAR grava a lista. CARREGAR muda o som.");
    }
    void refresh()
    {
        auto title=[this](int i)
        {
            const auto& s=list.songs[size_t(i)];
            return juce::String(i+1)+"   "+s.name+"    /    "+s.keyName()+"    "+juce::String(s.bpm)+" BPM";
        };
        now.setText(inRange(active) ? title(active) : "SETLIST   /   Repertorio",juce::dontSendNotification);
        next.setText(inRange(active+1) ? "A SEGUIR     "+title(active+1) : "FIM DA LISTA",juce::dontSendNotification);
        const bool ready=!dirty && readable && inRange(selected);
        for (auto* c : {&activate,&remove}) c->setEnabled(ready);
        previous.setEnabled(ready && active>0);
        forward.setEnabled(ready && inRange(active+1));
        up.setEnabled(ready && selected>0);
        down.setEnabled(ready && inRange(selected+1));
        order.setEnabled(!dirty && !list.songs.empty());
        add.setEnabled(!dirty && readable);
        save.setEnabled(readable && dirty);
        cancel.setEnabled(dirty);
    }
    PresetManager& library;
    Load load;
    Setlist list;
    juce::File file=AssetLibrary::getSettingsFile("setlist.json");
    std::vector<std::pair<juce::String,juce::String>> paths;
    int active=-1,selected=-1,defaultPatch=-1,defaultScene=0,defaultTempo=100;
    bool dirty=false,populating=false,readable=true;
    juce::Component panel;
    juce::OwnedArray<juce::Label> captions;
    juce::Label now,next,status;
    juce::ComboBox order,key,scene,preset,pad;
    juce::TextEditor name,bpm,notes;
    juce::ToggleButton stage{"PALCO   /   MIDI + PgUp/Dn"};
    juce::TextButton previous{"< ANTERIOR"},forward{"PROXIMA >"},activate{"CARREGAR"},
        up{"UP"},down{"DN"},add{"+ NOVA"},remove{"REMOVER"},save{"SALVAR"},cancel{"CANCELAR"};
};
}
