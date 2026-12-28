#pragma once
#include "Audio/CaptureCatalog.h"
#include "Audio/AssetLibraryManager.h"
#include "UI/NamSetup.h"

namespace worship
{
class CaptureBrowser final : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
    using Entry = CaptureCatalog::Entry;
    using File = juce::File;
    using String = juce::String;
    static constexpr auto quiet = juce::dontSendNotification;
    AudioEngine& engine;
    RigState& state;
    std::function<void()> changed;
    CaptureCatalog catalog {AssetLibrary::getRootDirectory().getChildFile("capture_catalog.json")};
    juce::Array<File> models, irs, shown;
    File current, pins[2];
    juce::ListBox list;
    juce::TextEditor query, maker;
    juce::ComboBox type, filter, category, preferred, mode, slot;
    juce::TextButton refresh {"Atualizar"}, save {"Salvar ficha"}, load {"Carregar"}, setup {"NAM Setup"};
    juce::TextButton pin[2], play[2];
    juce::ToggleButton only {"Favoritos"}, star {"Favorito"};
    juce::Slider input, output;
    juce::Label title, selected, status, live, info, captions[6];
    const juce::StringArray groups {"Clean","Crunch","Drive","High Gain"};
    bool nam() const { return type.getSelectedId()==1; }
    bool second() const { return slot.getSelectedId()==2; }
    static String key(const File& f) { return AssetLibrary::toPortablePath(f); }
    AmpSection& amp() { return second() ? engine.getAmpSectionB() : engine.getAmpSection(); }
    void message(const String& s) { status.setText(s,quiet); }
    void scan()
    {
        models=AssetLibrary::scanLibraryFolder(AssetType::Model);
        irs=AssetLibrary::scanLibraryFolder(AssetType::IR);
        rebuild();
    }
    void rebuild()
    {
        auto previous=current;
        list.deselectAllRows();
        shown.clear();
        const auto text=query.getText().trim();
        const auto group=nam() ? filter.getSelectedId()-1 : 0;
        for(const auto& f : nam() ? models : irs)
        {
            auto path=key(f);
            if(catalog.get(path).matches(path,text,group,only.getToggleState())) shown.add(f);
        }
        list.updateContent();
        list.repaint();
        if(shown.isEmpty()) selectedRowsChanged(-1);
        else list.selectRow(std::max(0,shown.indexOf(previous)));
    }
    int getNumRows() override { return shown.size(); }
    void paintListBoxItem(int i,juce::Graphics& g,int w,int h,bool active) override
    {
        if(i<0 || i>=shown.size()) return;
        const auto path=key(shown[i]);
        const auto item=catalog.get(path);
        if(active) g.fillAll(PixelPalette::emeraldMint.withAlpha(.15f));
        g.setColour(item.favourite ? PixelPalette::textGold : PixelPalette::textPrimary);
        g.setFont(juce::FontOptions(14.f,juce::Font::bold));
        g.drawText((item.favourite ? "* " : "")+shown[i].getFileName(),10,1,w-20,22,juce::Justification::centredLeft);
        g.setColour(PixelPalette::textSecondary);
        g.setFont(12.f);
        g.drawText((item.category ? groups[item.category-1]+"   " : String())+item.maker+"   "+path,
                   10,22,w-20,h-23,juce::Justification::centredLeft);
    }
    void selectedRowsChanged(int i) override
    {
        current=i>=0 && i<shown.size() ? shown[i] : File();
        const bool valid=current.existsAsFile();
        auto e=valid ? catalog.get(key(current)) : Entry{};
        selected.setText(valid ? current.getFileName() : "Nenhum resultado",quiet);
        selected.setTooltip(valid ? key(current) : String());
        maker.setText(e.maker,false);
        star.setToggleState(e.favourite,quiet);
        category.setSelectedId(e.category+1,quiet);
        mode.setSelectedId(e.mode+1,quiet);
        input.setValue(e.input,quiet);
        output.setValue(e.output,quiet);
        preferred.clear(quiet);
        preferred.addItem("Manter gabinete atual",1);
        int id=1;
        for(int j=0;j<irs.size();++j)
        {
            preferred.addItem(AssetLibrary::getDisplayName(irs[j],AssetType::IR),j+2);
            if(key(irs[j])==e.ir) id=j+2;
        }
        if(e.ir.isNotEmpty() && id==1) { id=irs.size()+2; preferred.addItem("IR ausente",id); }
        preferred.setSelectedId(id,quiet);
        for(auto* c : std::initializer_list<juce::Component*>{&save,&load,&maker,&star}) c->setEnabled(valid);
        for(auto* c : std::initializer_list<juce::Component*>{&category,&preferred,&mode,&input,&output,&pin[0],&pin[1]})
            c->setEnabled(valid && nam());
        filter.setEnabled(nam());
        for(int j=0;j<2;++j) play[j].setEnabled(nam() && pins[j].existsAsFile());
        message(valid ? "Salvar ficha guarda os ajustes. Carregar aplica o som ao preset." : "Confira Models/ e IRs/ ou altere os filtros.");
    }
    Entry form() const
    {
        auto e=catalog.get(key(current));
        e.maker=maker.getText().trim();
        e.favourite=star.getToggleState();
        if(nam())
        {
            e.category=category.getSelectedId()-1;
            e.mode=mode.getSelectedId()-1;
            e.input=float(input.getValue());
            e.output=float(output.getValue());
            int id=preferred.getSelectedId();
            if(id==1) e.ir.clear();
            else if(id>=2 && id<=irs.size()+1) e.ir=key(irs[id-2]);
        }
        return e;
    }
    void apply(const File& f,bool compare)
    {
        if(!f.existsAsFile()) { message("Arquivo ausente. Clique em Atualizar."); return; }
        const auto graph=engine.getSignalChainGraph().getCurrentTopology();
        const bool b=second();
        using N=ChainNodeType;
        if(nam() && !graph.contains(b ? N::AmpB : N::AmpA))
        { message("Adicione o Amp escolhido na cadeia antes de carregar."); return; }
        auto e=compare ? Entry{} : form();
        File cab=nam() ? File() : f;
        if(nam() && e.ir.isNotEmpty())
        {
            for(const auto& ir:irs) if(key(ir)==e.ir) { cab=ir; break; }
            if(!cab.existsAsFile()) { message("IR preferido ausente. Escolha outro gabinete."); return; }
        }
        if(cab!=File() && !graph.contains(b ? N::CabB : N::CabA))
        { message("Adicione o Cab escolhido ou mantenha o gabinete atual."); return; }
        if(nam())
        {
            if(compare && state.namReference.load())
            { message("Desative Reference no NAM Setup para comparar com normalizacao."); return; }
            if(compare) e.mode=2;
            amp().loadNamFileAsync(f);
            (b ? state.ampBMode : state.ampMode)=int(AmpMode::NAM);
            (b ? state.ampBEnabled : state.ampEnabled)=true;
            (b ? state.namBInputDb : state.namInputDb)=e.input;
            (b ? state.namBOutputDb : state.namOutputDb)=e.output;
            if(e.mode)
            {
                (b ? state.namBNormalize : state.namNormalize)=e.mode==2;
                (b ? state.namBCalibrated : state.namCalibrated)=e.mode==3;
            }
        }
        if(cab!=File())
        {
            if(b) engine.getCabSection().loadIrFileB(cab);
            else engine.getCabSection().loadIrFile(cab);
            (b ? state.cabUseCustomIrB : state.cabUseCustomIr)=true;
            (b ? state.cabBEnabled : state.cabEnabled)=true;
        }
        changed();
        message(compare ? "Comparando no mesmo Amp com ganhos em 0 dB. A escolha fica no preset."
                        : "Carregamento solicitado. Salve o preset para manter a escolha.");
        timerCallback();
    }
    void timerCallback() override
    {
        if(!nam())
        {
            auto& cab=engine.getCabSection();
            live.setText("IR   /   "+(second()?cab.getCurrentIrFileB():cab.getCurrentIrFile()).getFileName(),quiet);
            info.setText("O IR preferido de cada modelo pode ser definido na ficha NAM.",quiet);
            return;
        }
        auto meta=amp().captureInfo();
        live.setText(amp().getNamStatusText(),quiet);
        String detail=meta.type+"   "+(meta.rate>0 ? String(meta.rate/1000.,1)+" kHz" : String());
        if(state.namReference.load()) detail+="   /   Reference ativo";
        else if((second()?state.namBNormalize:state.namNormalize).load())
            detail+=meta.normalized ? "   /   Normalizado" : "   /   Sem loudness para compensar";
        if(meta.input!=RigState::noCalibration) detail+="   /   Entrada "+String(meta.input,1)+" dBu";
        info.setText(detail,quiet);
    }
public:
    CaptureBrowser(AudioEngine& audio,RigState& rig,std::function<void()> edited)
        : engine(audio),state(rig),changed(std::move(edited))
    {
        title.setText("CENTRAL   /   NAM + IR",quiet);
        title.setFont(juce::FontOptions(18.f,juce::Font::bold));
        title.setColour(juce::Label::textColourId,PixelPalette::emeraldMint);
        status.setColour(juce::Label::textColourId,PixelPalette::textGold);
        for(auto* c : std::initializer_list<juce::Component*>{&title,&query,&type,&filter,&only,&refresh,&list,&selected,&maker,
            &star,&category,&preferred,&mode,&slot,&input,&output,&load,&save,&setup,&status,&live,&info}) addAndMakeVisible(c);
        list.setModel(this);
        list.setRowHeight(45);
        list.setColour(juce::ListBox::backgroundColourId,PixelPalette::panelWell);
        query.setTextToShowWhenEmpty("Buscar arquivo, pasta ou fabricante",PixelPalette::textSecondary);
        maker.setTextToShowWhenEmpty("Fabricante",PixelPalette::textSecondary);
        type.addItemList({"NAM","IR"},1);
        slot.addItemList({"Destino A","Destino B"},1);
        filter.addItem("Todos",1);
        category.addItem("Sem categoria",1);
        for(auto* box:{&category,&filter}) box->addItemList(groups,2);
        mode.addItemList({"Manter modo","Raw","Normalized","Calibrated"},1);
        for(auto* box:{&type,&slot,&filter}) box->setSelectedId(1,quiet);
        const char* names[]={"Categoria","IR preferido","Saida NAM","Input","Output","Comparar"};
        for(int i=0;i<6;++i) { addAndMakeVisible(captions[i]); captions[i].setText(names[i],quiet); }
        for(auto* slider:{&input,&output})
        {
            const double bound=slider==&input ? 18 : 24;
            slider->setRange(-bound,bound,.1);
            slider->setTextBoxStyle(juce::Slider::TextBoxRight,false,78,26);
            slider->setTextValueSuffix(" dB");
            slider->setDoubleClickReturnValue(true,0.);
        }
        for(int i=0;i<2;++i)
        {
            addAndMakeVisible(pin[i]); addAndMakeVisible(play[i]);
            pin[i].setButtonText("Fixar "+String(i+1));
            play[i].setButtonText("Ouvir "+String(i+1));
            pin[i].setTooltip("Fixa a captura NAM selecionada na posicao "+String(i+1)+" para comparacao A/B.");
            play[i].setTooltip("Carrega a captura fixada na posicao "+String(i+1)+" com normalizacao em 0 dB.");
            pin[i].onClick=[this,i]
            {
                pins[i]=current;
                play[i].setEnabled(true);
                play[i].setTooltip(key(current));
                message("Posicao "+String(i+1)+"   /   "+current.getFileName());
            };
            play[i].onClick=[this,i]{apply(pins[i],true);};
        }
        query.onTextChange=[this]{rebuild();};
        filter.onChange=type.onChange=only.onClick=[this]{rebuild();};
        refresh.setTooltip("Reescaneia as pastas Models/ e IRs/ para listar novos arquivos.");
        refresh.onClick=[this]{scan();};
        save.setTooltip("Salva fabricante, favorito, categoria, ganhos e IR preferido na ficha local (capture_catalog.json).");
        save.onClick=[this]
        {
            if(!catalog.save(key(current),form())) { message("Falha ao salvar. Confira capture_catalog.json."); return; }
            rebuild();
            message("Ficha salva na biblioteca local.");
        };
        load.setTooltip("Carrega a captura selecionada no Amp/Cab de destino (use SAVE para gravar no preset).");
        load.onClick=[this]{apply(current,false);};
        setup.setTooltip("Abre o NAM Setup para calibracao, modo Reference e normalizacao.");
        setup.onClick=[this]{NamSetup::show(*this,engine,state,second()?1:0,changed);};
        scan();
        setSize(860,510);
        startTimerHz(3);
        focusTextOnOpen(query);
    }
    ~CaptureBrowser() override { stopTimer(); list.setModel(nullptr); }
    void paint(juce::Graphics& g) override { g.fillAll(PixelPalette::bgCanvas); }
    void resized() override
    {
        auto body=getLocalBounds().reduced(16);
        auto head=body.removeFromTop(34);
        setup.setBounds(head.removeFromRight(120)); slot.setBounds(head.removeFromRight(146).reduced(6,0));
        title.setBounds(head);
        body.removeFromTop(10);
        status.setBounds(body.removeFromBottom(26));
        info.setBounds(body.removeFromBottom(23));
        live.setBounds(body.removeFromBottom(23));
        auto left=body.removeFromLeft(380);
        body.removeFromLeft(16);
        auto tools=left.removeFromTop(34);
        type.setBounds(tools.removeFromLeft(78));
        filter.setBounds(tools.removeFromLeft(114).reduced(4,0));
        only.setBounds(tools.removeFromLeft(94));
        refresh.setBounds(tools);
        query.setBounds(left.removeFromTop(42).reduced(0,5));
        list.setBounds(left);
        selected.setBounds(body.removeFromTop(32));
        auto row=body.removeFromTop(34);
        star.setBounds(row.removeFromRight(112)); maker.setBounds(row);
        for(int i=0;i<6;++i)
        {
            row=body.removeFromTop(43).reduced(0,5);
            captions[i].setBounds(row.removeFromLeft(102));
            if(i<5)
            {
                juce::Component* fields[]={&category,&preferred,&mode,&input,&output};
                fields[i]->setBounds(row);
            }
            else for(int j=0;j<2;++j)
            {
                pin[j].setBounds(row.removeFromLeft(82).reduced(2,0));
                play[j].setBounds(row.removeFromLeft(82).reduced(2,0));
            }
        }
        save.setBounds(body.removeFromLeft(body.getWidth()/2).reduced(3,3));
        load.setBounds(body.reduced(3,3));
    }
};
}
