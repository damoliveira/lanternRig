![LanternRig • Guitarra para Windows. Do primeiro som ao palco](Assets/readme_banner.svg)

# LanternRig

Monte sua pedaleira no Windows, carregue capturas NAM e prepare até **oito cenas por música**. Com o LanternRig aberto, você pode trocar de timbre pelo teclado, por uma controladora MIDI ou pelo navegador do celular.

**[Abrir o guia em PDF](docs/LanternRig_Manual_Oficial.pdf)** · [Ler o manual online](docs/MANUAL_LANTERNRIG.md) · [Atalhos](#atalhos) · [Compilar](#compilar-no-windows)

## Comece por aqui

1. **Baixe o [LanternRig.exe](https://github.com/damoliveira/lanternRig/raw/refs/heads/main/LanternRig.exe)** e coloque-o em uma pasta com permissão de escrita. A versão Release é para Windows x64 com AVX2. Para atualizar, feche o app e guarde uma cópia da pasta inteira.
2. **Conecte a guitarra** à entrada de instrumento da interface. Abaixe o Master, abra **Audio** e escolha o driver, a entrada da guitarra e o par de saídas dos fones. Comece com 48 kHz e 128 amostras se a interface permitir.
3. **Abra LIB** e escolha um preset. Se preferir começar do zero, use **CHAIN → + Add Block** para montar um amp e gabinete. Confira o ganho de entrada tocando forte e suba o Master aos poucos.
4. **Salve uma cópia** em **EDIT → Salvar Patch Como** antes de editar. Use **V** para alternar entre a cadeia e a pedaleira.

> Os arquivos de guitarra, como capturas `.nam` e respostas de impulso `.wav`, são independentes do executável. Para testar sem uma captura NAM, escolha um amp AC30, Fender, Marshall ou Fusion.

## Monte o caminho do som

![Exemplo de cadeia com compressor, amplificador e gabinete em série, delay e reverb em paralelo e mixer na saída](Assets/readme_signal_flow.svg)

Cada cadeia nova tem **16 vagas no total**, contando os dois ramos de cada divisão. Repita os efeitos que quiser dentro desse limite. Para ouvir as repetições passando pelo reverb, mova o delay para antes dele na mesma via.

| Se você quer… | Experimente | Guia |
|---|---|---|
| Controlar ruído, ataque e sustentação | Gate e compressores Dyna OTA, Optical, FET 1176 e VCA Studio | [Dinâmica](docs/MANUAL_LANTERNRIG.md#dinâmica-fx-e-wah) |
| Criar oitavas e movimentos com o pé | FX com POG, Whammy ou Octave, Wah manual e Auto-Wah | [FX e Wah](docs/MANUAL_LANTERNRIG.md#dinâmica-fx-e-wah) |
| Montar uma base ou solo | Dez drives nativos, capturas NAM, dois amps em paralelo e Solo Boost | [Drives e amps](docs/MANUAL_LANTERNRIG.md#drives-e-amplificadores) |
| Comparar uma captura | NAM SETUP, REFERENCE, pós-EQ, IRs e IR ALIGN | [NAM](docs/MANUAL_LANTERNRIG.md#capturas-nam) · [Gabinetes](docs/MANUAL_LANTERNRIG.md#gabinetes-e-ir-align) |
| Ajustar o som da sala | Studio EQ móvel, espectro, perfis PHONES e PA/FOH, largura, correlação e Mono Check | [EQ e estéreo](docs/MANUAL_LANTERNRIG.md#equalização-e-estéreo) |
| Dar movimento ao timbre | Stereo Chorus, Harmonic Trem, Optical Trem, MicroPitch e Phaser | [Modulação](docs/MANUAL_LANTERNRIG.md#bpm-e-modulação) |
| Escolher o padrão de ecos | Dual Stereo, Digital, Analog BBD, Tape Echo, Multi Head, Ping Pong, Ducking e Reverse | [Delays](docs/MANUAL_LANTERNRIG.md#oito-delays) |
| Desenhar o espaço da guitarra | Tight Room, Spring, Plate, Hall, Cloud, Supernova, Shimmer e Codex | [Reverbs](docs/MANUAL_LANTERNRIG.md#oito-reverbs) |
| Construir o próprio reverb | HEX com duas vozes de pitch, reflexões e cauda independentes, Tail Solo e Wet Mono | [HEX +](docs/MANUAL_LANTERNRIG.md#hex-reverb) |

**Para sincronizar**, digite de 40 a 240 no campo BPM ou marque o tempo com a barra de espaço. Ative **BPM GLOBAL** nos delays e modulações que devem seguir o andamento. Desmarque para voltar ao tempo livre. O Dual Stereo aceita duas figuras independentes.

## Controladoras MIDI

Em **MIDI → Controladoras MIDI**, escolha a entrada da pedaleira. O LanternRig guarda um perfil por porta MIDI. Duas pedaleiras podem enviar o mesmo CC e acionar cenas diferentes.

![Painel de controladoras com quatro footswitches simulados](Assets/midi_controllers.png)

1. Clique em **GUIADO** e pressione o botão físico correspondente a **FOOT 1**.
2. Escolha o destino e clique em **SALVAR** para avançar. Use **PULAR** para deixar um controle como está.
3. Para um pedal de expressão, percorra todo o curso antes de salvar. Para mudar só um botão, selecione-o e use **LEARN**.

O painel aprende CC, Program Change e notas. Configure CC 0 e 32 manualmente, pois a captura ignora mensagens de seleção de banco. Se nada aparecer, confira a entrada MIDI ativa e o filtro de canal.

Por padrão, comandos sem vínculo seguem o mapa global. Marque **Somente perfil** para ignorá-los. Você pode reutilizar destinos do mapa global e exportar ou importar perfis do LanternRig. O aprendizado usa as mensagens transmitidas pela pedaleira e não lê os Assigns internos do fabricante.

## Setlist para tocar ao vivo

Abra **SETLIST** na barra principal. No primeiro uso, preencha a ficha vazia. Depois, use **+ NOVA** para cada música ou parte. Escolha banco e preset, cena A–H, tom, andamento de 40 a 240 BPM e comportamento do pad. O tom serve como referência e define a nota do pad em **Ligar no tom**. A guitarra mantém a afinação original.

- **SALVAR** grava a ficha em `Settings/setlist.json`. **UP** e **DN** mudam a ordem. **REMOVER** tira a entrada da lista e preserva o preset.
- **CARREGAR** aplica a ficha selecionada. O topo mostra a entrada em execução e a próxima. Use uma entrada por parte se precisar de cenas diferentes na mesma música.
- **PALCO** direciona os comandos MIDI **Patch Prev / Patch Next** e as teclas **Page Up / Page Down** para a setlist. Fechar a janela desativa esse modo. A navegação para nos extremos da lista.
- Salve ou reverta edições do preset antes de mudar de música. Se renomear ou mover o arquivo de um preset, selecione o novo destino na ficha e salve de novo.

## MIDI Learn direto no knob

1. Clique com o botão direito no knob e escolha **MIDI Learn (global)**. Para digitar um número, escolha **Editar valor**.
2. Mova o pedal de expressão em até 15 segundos. **Esc** cancela a espera.
3. Confira o CC e os vínculos que serão substituídos. **Vincular** salva o novo mapa global para todos os presets. **Cancelar** preserva o mapa anterior.
4. O número do CC aparece no knob. Use **Desvincular CC** no mesmo menu para remover o vínculo.

O recurso está disponível em parâmetros compatíveis de compressor, POG, Whammy, Wah, drives, amplificadores, modulação, delay e reverb. O segundo delay, a segunda modulação, o segundo reverb e as instâncias extras ainda não têm destinos individuais nesse mapa. Os perfis de controladora têm prioridade. Se um CC já aciona uma função no perfil, escolha outro CC livre. Para limites e curvas por preset, use **ASSIGN**.

## Pedal de expressão e curvas no ASSIGN

Clique com o botão direito em um knob compatível e escolha **ASSIGN (preset)**. A janela mostra somente as regras daquele parâmetro. Abrir a janela não cria regras. Edite uma regra existente ou clique em **+ EXP PEDAL**, **+ MIDI CC** ou **+ CTRL**. Cada regra ocupa uma das 16 vagas do preset. **INVERTER** troca os valores mínimo e máximo. Salve o preset para conservar os ajustes.

O indicador **ASG** marca uma regra habilitada no preset. **CC** identifica um vínculo MIDI global. Se os dois aparecerem, confira as fontes para evitar que comandem o mesmo parâmetro ao mesmo tempo.

1. Em **ASSIGN**, use **+ ADD** e escolha **EXP PEDAL** para aproveitar a calibração da controladora. Para aprender um CC direto, selecione o destino, clique em **LEARN CC**, mova o pedal e escolha **CONT**. Clique em **CANCELAR** para interromper. A captura usa Omni e respeita o filtro global. Se o perfil já redireciona o CC para outra ação, confira o vínculo em MIDI.
2. Ajuste o destino no editor do efeito. Em **ASSIGN**, clique em **SET MIN** para copiar o valor atual. Repita com outra regulagem e **SET MAX**. Os dois botões leem o parâmetro de destino, não a posição do pedal. Inverta os limites para reduzir o efeito ao avançar o pedal.
3. Escolha uma curva por regra. **Linear** acompanha o curso do pedal, **Exponencial** concentra a mudança no final e **Logarítmica** no início. Salve o preset com **SAVE**.

Para abrir a ambiência, use duas regras com a mesma origem. Experimente **HEX 1 → Width** de 40% a 90% em Linear e **HEX 1 → LevelA** de 0% a 25% em Exponencial. Selecione HEX no primeiro reverb para ouvir as mudanças. HEX 2 controla o segundo reverb. Cada grupo oferece 40 parâmetros em escala normalizada de 0 a 100%.

## Central NAM / IR

Em **NAM/IR**, escolha NAM ou IR. A busca inclui subpastas de Models e IRs. Use **Atualizar** depois de copiar novos arquivos.

1. Escolha um arquivo, preencha o fabricante e marque seus favoritos. Para uma captura NAM, selecione a categoria, os ganhos, o modo de saída e o IR preferido. Clique em **Salvar ficha** antes de trocar de arquivo. Faça backup de `Settings/capture_catalog.json` junto com a biblioteca.
2. Selecione o destino A ou B e clique em **Carregar** para aplicar a ficha ao Amp ou Cab correspondente. Os blocos precisam existir na cadeia. Salve o preset para guardar a escolha. A calibração da interface continua em **NAM Setup**.
3. Para comparar, escolha uma captura e clique em **Fixar 1**. Selecione outra e clique em **Fixar 2**. Alterne entre **Ouvir 1** e **Ouvir 2**. Ambos usam o mesmo Amp, ganhos NAM em 0 dB e o gabinete atual, sujeito ao bypass automático de Full Rig. A normalização depende dos dados de loudness do modelo. O último som ouvido permanece ativo. Use **Carregar** para reaplicar os ajustes da ficha selecionada.

## Drives

Escolha **Overdrive → MODE** na **CHAIN**. Ao trocar de modelo ou adicionar um drive pela busca em **+ Add Block**, o LanternRig aplica a regulagem inicial desse pedal. Cada bloco é independente, inclusive quando você repete um modelo em série ou em paralelo.

| Modelo | Ponto de partida | Gain / Drive | Volume / Level | Bass (dB) | Treble (dB) |
| --- | --- | ---: | ---: | ---: | ---: |
| TS8 | Empurrar o amp com pouco drive e Tone em 52% | 8% | 74% | — | — |
| BB | Base encorpada com médios presentes | 40% | 35% | +0,5 | +1 |
| Klon | Boost com um pouco de saturação | 20% | 61% | −0,5 | +1 |
| Timmy | Base transparente com graves firmes | 38% | 55% | −1 | −0,5 |
| Morning Glory | Crunch leve e sensível à palhetada | 32% | 56% | 0 | +0,5 |
| OCD | Crunch de rock com graves presentes | 45% | 60% | +0,5 | −0,5 |
| RAT | Distorção com agudos suavizados | 52% | 50% | 0 | −2 |
| Big Muff | Fuzz encorpado e sustentado | 68% | 52% | +1 | −1 |
| Fuzz Face | Fuzz intenso para limpar pelo volume da guitarra | 87% | 51% | −1 | 0 |
| EP Booster | Realce leve para empurrar o amp | 14% | 61% | 0 | +0,5 |

Para usar seus ajustes sempre que escolher o modelo, clique com o botão direito no bloco e selecione **Current model default → Save current settings**. Esse padrão tem prioridade. **Reset settings** recupera a regulagem de fábrica do drive nativo atual. Salve como favorito antes de trocar de modelo se quiser guardar outra versão.

Os presets e favoritos mantêm os valores gravados. Em **NAM**, o timbre depende da captura carregada. Compare o volume com o bypass usando sua guitarra e seu amp. OD 1 e OD 2 também oferecem controles em ASSIGN e nas cenas.

## Auto Swell

Em **Adicionar bloco → Dynamics**, procure **Auto Swell**. Coloque antes de delay e reverb para suavizar a palhetada sem cortar as caudas. Para preservar a resposta do drive, coloque depois do amplificador e do gabinete.

| Controle | Efeito |
| --- | --- |
| Attack | Tempo até o volume pleno. Comece com 350 ms. |
| Release | Tempo para voltar ao silêncio quando a nota cai abaixo do limiar. Reduza para separar notas próximas. |
| Sensitivity | Aumente para captar notas fracas. Reduza se o ruído mantiver o efeito aberto. |
| Curve | Em 50% a subida é linear. Abaixo disso o som aparece mais cedo. Acima disso, cresce mais perto do fim. |

Notas ligadas mantêm o volume aberto. Para reiniciar a subida, abafe as cordas entre os acordes.

## Níveis por bloco

Abra **CPU → Signal levels** e toque o mesmo trecho com o efeito ligado e desligado. **IN** mostra o pico de entrada e **OUT** o de saída no último segundo, em dBFS. A barra superior indica entrada e a inferior indica saída. Os blocos aparecem na ordem de processamento. Dois drives processados juntos aparecem como **OD 1 + 2**.

O vermelho indica um pico igual ou superior a 0 dBFS. O processamento interno em ponto flutuante pode passar desse nível sem distorcer. Confira também a saída final. Use **Copy report** para copiar os níveis e o custo de CPU.

## Global Input Trim

Clique em **TRIM** na barra principal, ao lado de **CALL**. Ajuste de −24 a +12 dB ou clique em **AUTO** e toque seus acordes mais fortes por seis segundos. **APLICAR** aceita a sugestão para um pico de −12 dBFS, dentro dos limites do controle. Se RAW saturar, reduza o ganho na interface e repita. **0 dB** remove a compensação da interface ativa.

RAW mede o canal selecionado sem correção. TRIM mostra o pico após o ajuste global, antes do ganho do preset. O app memoriza o valor por driver e nome da entrada, compartilhado pelos canais da mesma interface. Mudar de preset preserva a compensação. Se trocar de guitarra ou alterar o ganho físico, repita a medida.

## HEX Reverb

Clique em **B**, ajuste o timbre e volte a **A** para ouvir o original. **A = B** indica que os 44 controles estão iguais. **COPY > B** substitui B pelos ajustes de A e mantém A ativa. A comparação continua disponível ao reabrir o mesmo bloco sem outras mudanças. **SAVE** grava só a versão ativa. Trocar de preset encerra a comparação.

Em **Reverb → HEX → HEX +**, escolha o espaço e depois as vozes. Comece com **Horizon** em Space e **Aurora** em Pitch. Compare usando **Mute Voices**. O botão silencia as duas camadas adicionais e preserva a configuração do espaço.

| Space | Pitch |
|---|---|
| ![Editor do espaço e da cauda](Assets/hex_space.png) | ![Editor das duas vozes de pitch](Assets/hex_pitch.png) |

Em **MOTION**, comece com **Breeze** para movimento discreto, **Tidal** para pulsação lenta ou **Vortex** para deslocamento estéreo intenso. Com MOD aberto, Drift varia a velocidade das linhas e Shape aproxima a onda de um triângulo. Speed regula a velocidade de Pulse (volume) e Orbit (panorama). **Reset Motion** restaura apenas esses cinco parâmetros.

![Movimento da cauda do HEX com Tidal](Assets/hex_motion.png)

Em **TEXTURE**, Drive satura a cauda base. As vozes de PITCH entram depois do Drive para evitar distorção entre as harmonias. Grain mistura fragmentos estéreo, Length regula a duração de 20 a 120 ms, Scatter varia o ponto de leitura e Reverse mistura os fragmentos invertidos. Experimente **Velvet** para saturação suave, **Stardust** para fragmentos curtos ou **Backwash** para movimento invertido. Use **Tail Solo** para comparar. **Reset Texture** restaura apenas os cinco controles novos. Os filtros e a segunda fileira são compartilhados com as outras abas.

![Textura da cauda do HEX com Stardust](Assets/hex_texture.png)

Em **DYNAMICS**, use **Breath** para destacar a palhetada, **Bloom** para fazer a cauda crescer depois do ataque ou **Infinite** para triplicar o tempo de Decay. Infinite ainda decai naturalmente. Use Freeze para segurar a ambiência.

- **Ducking** reduz o reverb enquanto o sinal passa de **Threshold**. **Attack** controla a velocidade da redução e **Release** regula o retorno nas pausas. Se o ducking geral estiver ativo, prevalece a maior redução.
- **Swell** suaviza a entrada da cauda. Aumente **Sensitivity** para disparar o efeito com notas mais suaves.
- **Compress** controla picos da cauda nos dois canais. **Sustain** multiplica o Decay de 1 a 3 vezes.
- **Reset Dynamics** restaura apenas esses oito controles. Pre-delay, Rise, Width, Tail, Decay e Mix são compartilhados com as outras abas.

![Dinâmica do HEX com Bloom](Assets/hex_dynamics.png)

## Experimente uma transição de palco

Use um preset com delay e reverb e abra **AMBIENT**.

| Parte da música | Como preparar |
|---|---|
| **A · Verso** | Ajuste Ambience em 30%. Salve a cena com o botão direito e grave o preset com SAVE. |
| **B · Refrão** | Copie A para B, selecione B e suba Ambience para 100%. Grave com SAVE. |
| **Passagem** | Em Scene Morph, ajuste a ida para 3 s. Confirme com Apply e use SAVE. Volte para A, toque um acorde e pressione F2. |
| **Final** | Espere a palhetada passar, pressione G e improvise sobre o acorde sustentado. Pressione G de novo para soltar. |

- **[Ambient Engine](docs/MANUAL_LANTERNRIG.md#ambient-engine)** reúne a macro de ambiência por cena, Smart Ducking, Infinite Freeze e os indicadores de repetições, cauda, redução e LFO.
- **[Scene Morph](docs/MANUAL_LANTERNRIG.md#scene-morph-e-cadeados)** permite tempos diferentes de ida e volta ou controle por pedal de expressão. Use LOCK para manter um bloco nas trocas compatíveis.
- **[Spillover](docs/MANUAL_LANTERNRIG.md#freeze-pad-e-spillover)** conserva até quatro efeitos de ambiência no fim da cadeia anterior, por até 12 segundos, com Trails ligado e carga de áudio disponível. Um EQ no fim da cadeia impede o spillover.

> Os blocos adicionais são salvos no preset. Confira quais parâmetros aparecem nas cenas e no mapa MIDI antes de programar uma apresentação. O suporte individual às vagas extras ainda é parcial.

## Edite, compare e leve para o palco

| Onde encontrar | O que fazer |
|---|---|
| **[LIB e cenas](docs/MANUAL_LANTERNRIG.md#bancos-presets-e-cenas)** | Organize bancos, nomeie e copie cenas ou recupere presets de fábrica ausentes com Restore missing presets. |
| **[Botão direito no bloco](docs/MANUAL_LANTERNRIG.md#favoritos-e-comparação-ab)** | Copie ajustes, crie favoritos e defina padrões para novos blocos ou modelos compatíveis. |
| **EDIT A ou EDIT B** | Compare A e B com até 32 passos de histórico por lado. SAVE grava o lado ativo. |
| **[Smart Level Match e Auto Gain Match](docs/MANUAL_LANTERNRIG.md#volume-entre-timbres)** | Compare o volume entre presets ou com um bloco ligado e desligado. Ouça a prévia antes de aplicar. |
| **[ASSIGN e MIDI](docs/MANUAL_LANTERNRIG.md#midi-e-assign-matrix)** | Configure MIDI Learn, trocas de banco e preset, quatro controles CTRL e até 16 regras por preset. |
| **[PAD, Metronome e afinador](docs/MANUAL_LANTERNRIG.md#freeze-pad-e-spillover)** | Sustente uma base em uma das 12 tonalidades, ensaie com o clique e confira a afinação. |
| **[Phone Wi-Fi Remote e CALL](docs/MANUAL_LANTERNRIG.md#palco-celular-e-chamada)** | Controle o computador pelo celular na rede local ou envie guitarra e microfone para uma chamada com cabo virtual. |

## Atalhos

| Teclas | Ação |
|---|---|
| **V** · **T** · **M** | Alternar CHAIN/BOARD · Afinador · Metrônomo |
| **Espaço** · **F** · **G** | TAP · Freeze do reverb · Infinite Freeze |
| **1–8** · **F1–F8** | Primeiros oito presets da lista · Cenas A–H do preset atual |
| **Q / W / E / R** | Acionar CTRL 1 a 4 |
| **Ctrl+Z** · **Ctrl+Y** · **Ctrl+B** | Desfazer · Refazer · Alternar A/B |
| **Esc** | Sair de MIDI Learn ou cancelar a edição do BPM |

## Cuide da biblioteca

Antes de mudar de computador, feche o LanternRig e copie a pasta inteira. Inclua `Library/`, `Presets/`, `BlockFavorites/`, `Models/`, `IRs/`, `Settings/` e os modelos ou IRs que estiverem em outros locais.

Se houver **estalos**, experimente Balanced e um buffer maior. Se o som perder corpo em paralelo, confira a polaridade, o alinhamento dos IRs e a soma mono. **Mono Check também afeta o PA**. [Consulte o diagnóstico e o backup](docs/MANUAL_LANTERNRIG.md#desempenho-e-backup).

## Onde encontrar cada coisa

| Pasta | Conteúdo |
| --- | --- |
| [docs](docs/) | Manual em Markdown e PDF |
| [docs/planejamento](docs/planejamento/ROADMAP_ANTIGRAVITY.md) | Roadmap e fichas de tarefas |
| [Assets/Icons](Assets/Icons/) | Nove tropas com lanterna (`_lantern`) e anel (`_ring`) |
| `Shortcuts/` | Atalho local criado pelo seletor de tropa |
| `Settings/` | Configurações de áudio, MIDI, sessão e catálogo local |

Escolha a tropa e a forma no seletor. A janela e os atalhos existentes mudam na hora. Ao fechar normalmente no Windows, o LanternRig prepara o ícone do próprio EXE e usa o Windows PowerShell para concluir a troca depois que o processo termina. Aguarde alguns segundos antes de reabrir. Se o Explorador ainda mostrar a imagem anterior, pressione **F5**.

A sincronização requer permissão de escrita na pasta e preserva executáveis assinados. Como o Git acompanha `LanternRig.exe`, uma troca de ícone pode aparecer como alteração local. Para reaplicar a seleção salva após compilar, feche o app e execute `.\LanternRig.exe --sync-icon` na raiz. Para recriar os 18 arquivos de `Assets/Icons/` a partir de `Assets/Corps/`, use `.\LanternRig.exe --export-icons`.

O app migra as configurações antigas para `Settings/` ao acessá-las. Se já existir uma cópia nessa pasta, ela tem prioridade e o arquivo antigo permanece na raiz.

## Compilar no Windows

Use Git, CMake 3.22 ou mais recente e Visual Studio 2022 com desenvolvimento para desktop em C++ e Windows SDK. A primeira configuração baixa as dependências. Feche o LanternRig para liberar o EXE da raiz.

```powershell
git clone https://github.com/damoliveira/lanternRig.git
cd lanternRig
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON
cmake --build build --config Release --target WorshipRig LanternRigTests
ctest --test-dir build -C Release --output-on-failure
.\LanternRig.exe
```

O alvo interno `WorshipRig` gera `LanternRig.exe`. O projeto usa C++20, JUCE, NeuralAmpModelerCore, Eigen e Signalsmith Stretch. Consulte [CMakeLists.txt](CMakeLists.txt) para as versões e a configuração do ASIO.

### Atualizar a documentação

Edite [MANUAL_LANTERNRIG.md](docs/MANUAL_LANTERNRIG.md). O [gerador do PDF](tools/gerar_guia.py) usa Python 3, ReportLab e as fontes de `Assets/Fonts/`. Para mudar a ordem ou a quantidade de capítulos, ajuste também o índice e os diagramas no gerador.

```powershell
py -m pip install reportlab
py tools/gerar_guia.py
```

[![LanternRig • Voltar ao guia do usuário](Assets/readme_footer.svg)](docs/LanternRig_Manual_Oficial.pdf)
