# LanternRig • Plano de implementação e retomada

## Distribuição ativa

Abra a ficha correspondente em `docs/planejamento/` e comece pelo primeiro item pendente. Esta divisão substitui as atribuições históricas do diário. O plano não inicia agentes automaticamente.

| Responsável | Fila | Entrega |
| --- | --- | --- |
| Antigravity | [TAREFAS_ANTIGRAVITY.md](TAREFAS_ANTIGRAVITY.md) | Textos, dicas e legibilidade da janela LIB |
| Claude | [TAREFAS_CLAUDE.md](TAREFAS_CLAUDE.md) | Instruções de uso e backup no manual e README |
| Hermes | [TAREFAS_HERMES.md](TAREFAS_HERMES.md) | Verificações manuais de interface e registro de falhas |
| Codex | Ordem abaixo | Engenharia, testes automatizados, integração, EXE e PDF |

Base funcional das tarefas em `e9eaef2`. Conferir se o checkout contém esse commit antes de testar o novo Assign. Para execução simultânea, usar checkouts separados. Cada colaborador atualiza apenas a própria ficha e os arquivos indicados nela. Marcar o que foi verificado e registrar bloqueios. Se surgir trabalho de lógica, persistência, áudio ou alteração compartilhada, descrevê-lo para o Codex.

O Codex revisa os resultados, resolve conflitos, atualiza este índice, gera o PDF, roda a compilação Release e CTest e mantém o único LanternRig.exe da raiz. As fichas dos colaboradores não exigem recompilar o aplicativo, alterar testes ou gerar binários. Sem push ou merge até pedido do usuário.

## Codex • motor de áudio e arquitetura

**Ordem aprovada para os próximos desenvolvimentos**

1. Central NAM/IR, entregue para validação com guitarra.
2. MIDI Learn global nos knobs compatíveis com indicador de CC, confirmação e remoção. Validar em pedaleira física. ASSIGN por parâmetro implementado com limites, inversão, curvas por preset e indicador ASG. Validar os controles com pedaleira e conferir a troca de presets. Prever destinos independentes para os segundos slots e as instâncias extras. Manter as macros independentes para uma revisão futura.
3. Setlist implementada. Validar navegação de palco com pedaleira física e troca entre bancos.
4. Oito novos drives implementados a pedido do usuário. Validar a resposta com guitarra.
5. Novas modulações.
6. Novos delays e reverbs.
7. Otimização geral orientada por medições.

As verificações de desempenho e escuta abaixo acompanham as entregas.

**Prioridade para uso pessoal e testes com amigos**

- Primeiro medir os presets reais na janela CPU. A aba Block usage mostra os blocos por custo médio. AVG e PEAK são percentuais do prazo de processamento do buffer, medidos em janelas de um segundo. Um pico de 100% significa que aquele bloco sozinho consumiu o prazo inteiro. Não somar picos de momentos diferentes. Os dois drives adjacentes que compartilham processamento aparecem como OD 1 + 2.
- Para comparar computadores, verificar AVX2 antes de testar o EXE Windows atual. Começar com 48 kHz e 256 amostras se a interface permitir. Tocar o mesmo trecho por 30 s em um preset simples e em outro pesado. Incluir trocas de cenas e deixar as caudas soarem. Usar Copy report durante a passagem mais pesada e anotar nome do preset, processador, interface, driver e se houve estalos. O relatório copia a janela recente e os contadores do motor. Não transmite dados. O contador XRun também inclui alertas próximos do prazo.
- Se houver falhas, repetir com Balanced, mantendo o buffer. Otimizar primeiro o bloco que concentrar custo nas medições. Comparar a mesma DI antes e depois. Se um amigo depender de máquina sem AVX2, avaliar uma base x64 compatível com seleção de instruções em tempo de execução, mantendo o único EXE.
- Com desempenho estável, retomar o alinhamento dos IRs e o roteiro musical abaixo. Adiar versão móvel, perfis adicionais de qualidade e mudanças amplas de arquitetura até haver necessidade concreta.

1. Monitor estéreo, largura independente por perfil e análise de compatibilidade mono por bandas. Validar no PA e em fones.
2. Validar a escuta de IR ALIGN em uma cadeia paralela e conferir Preview, Original, Cancel e Reset Align com guitarra. Validar também os dois modos de compensação de volume.
3. Depois, spillover. Reservar mudanças de DSP, grafo, modelos NAM, persistência e migração para esta fila.

## Ponto de retomada

- Shimmer distribui o cálculo da altura ao longo de cada intervalo de 6 ms. O teste `perf-shimmer-pair` compara a saída e o tempo com o processamento original. Validar com a MK300, guitarra e trocas de cena, principalmente em 44,1 kHz e 64 amostras. Conferir o contador de XRun e o relatório de picos durante a troca e depois de deixar as caudas terminarem.
- O NAM A2 de oito canais ganhou uma rotina AVX2 para Windows x64. Os testes abaixo cobrem a saída contra o motor original e a conversão de taxa. Próxima verificação com a MK300 em 44,1 kHz e 64 amostras, usando o relatório de áudio durante trocas de cena. Na cadeia medida, o Shimmer agora ocupa mais tempo que o NAM.
- A primeira otimização dos reverbs em `e8493af` preservou a saída dos nove modos amostra por amostra em relação a `1743b55`. A etapa seguinte distribuiu o processamento das vozes do Shimmer e mediu a cadeia com NAM. Falta validar a escuta e os picos com guitarra, interface física e trocas de cena.
- LIB agora recusa nomes repetidos em criação e duplicação. Importar um banco com nome existente cria uma cópia numerada. A biblioteca é lida uma vez após a gravação do banco completo. Worship e Gospel Groove também têm proteção contra renomeação no motor. Live Setlist continua editável.
- Verificação manual pendente na CHAIN com a área de transferência do Windows. Repetir HE-02 e conferir os acentos em ASSIGN, LIB e Audio. O teste `text-focus` cobre seleção, exclusão e navegação sem escrever na área de transferência.
- Conferir a base com `git status -sb` e `git log -5 --oneline`. As tarefas atuais ficam no início deste arquivo.
- Em validação nesta entrega: menu de bloco na CHAIN para favoritos, padrão, cópia, colagem e reset de Gate, Comp, Wah, Boost, Mod, Delay e Reverb. Arquivos locais em BlockFavorites/<família>. Os slots 1 e 2 compartilham a mesma família. O ajuste padrão é usado ao inserir um bloco e não ao carregar presets.
- Pendências de validação manual incluem favoritos FX e padrão por modelo, entrada numérica e troca de favoritos NAM e IR com áudio real. Para novas implementações, consultar as filas acima.
- Os cinco presets Bethel e Hillsong em buildFactoryPresets foram aprovados para inclusão em commit separado.
- Não criar variantes do executável. Atualizar o LanternRig.exe da raiz. Usar a branch codex/lanternrig para salvar o trabalho do GPT. Não fazer push ou merge por conta própria. Preservar presets e arquivos pessoais. Capo, Studio, player e looper foram retirados a pedido do usuário.

## Regras de entrega

1. Leia git status -sb, git log -5 --oneline e git diff --stat. Confira a implementação atual antes de criar código paralelo. Use o manual como apoio, o código como referência do estado atual.
2. UI principal em Source/UI/ChainEditorView.h e Source/MainComponent.cpp. Usar PixelHeroLookAndFeel e PixelArtAssets. Seletores de modelo em lista. Testar em janela pequena e maximizada, escala normal e ampliada. Evitar destruir controles dentro do próprio callback. Usar SafePointer em callbacks assíncronos.
3. Estado em Source/Audio/RigState.h. Persistência em PresetManager.h/.cpp. Cobrir captura, aplicação, JSON, migração, cenas e ambos os slots. Não renumerar IDs já publicados de modelos, MIDI, Assign ou grafo. Manter presets antigos audivelmente equivalentes.
4. Áudio em Source/Audio/AudioEngine.cpp e Source/DSP. Nada de arquivos, alocações, locks ou UI no callback. Preparar fora da thread de áudio e suavizar mudanças. Medir CPU, latência, bypass, clipping, silêncio, valores finitos e transições. Testar 44,1/48/96 kHz e blocos irregulares. Usar sinais de teste e gravação DI autorizada para comparar em volumes percebidos próximos.
5. Manter BPM global por checkbox independente em todos os delays e modulações. Desligado usa ms/Hz ou controle original. Ligado usa uma figura por efeito, duas apenas no Dual. Não sobrescrever valores livres. Preservar o modo NAM Reference e o bypass automático de gabinete em Full Rig.
6. Adicionar testes a Tests/Regression.cpp e CMakeLists.txt. Compilar Release, rodar CTest, validar no app, revisar o diff, salvar um commit por entrega. Se o EXE estiver bloqueado, pedir para salvar e fechar normalmente. Não encerrar à força. Registrar resultados e pendências aqui.

### Comandos locais no PowerShell

```powershell
git status -sb
git log -5 --oneline
$cmake = (Select-String CMAKE_COMMAND: build/CMakeCache.txt).Line.Split("=")[1]
& $cmake --build build --config Release --target WorshipRig LanternRigTests
if ($LASTEXITCODE) { throw "Falha no build" }
$ctest = Join-Path (Split-Path $cmake) ctest.exe
& $ctest --test-dir build -C Release --output-on-failure
if ($LASTEXITCODE) { throw "Falha nos testes" }
& ./build/LanternRigTests_artefacts/Release/LanternRigTests.exe text-focus
& ./build/LanternRigTests_artefacts/Release/LanternRigTests.exe perf-reverb
& ./build/LanternRigTests_artefacts/Release/LanternRigTests.exe perf-shimmer-pair
& ./build/LanternRigTests_artefacts/Release/LanternRigTests.exe nam Models
& ./build/LanternRigTests_artefacts/Release/LanternRigTests.exe nam-a2 "Models/94 Match C30 A 3 MV30.nam"
& ./build/LanternRigTests_artefacts/Release/LanternRigTests.exe perf-nam "Models/94 Match C30 A 3 MV30.nam"
& ./build/LanternRigTests_artefacts/Release/LanternRigTests.exe perf-shimmer "Models/94 Match C30 A 3 MV30.nam"
& ./build/LanternRigTests_artefacts/Release/LanternRigTests.exe perf-shimmer "Models/94 Match C30 A 3 MV30.nam" 44100
git diff --check
```

### NAM A2 de oito canais

`Source/DSP/NamA2.cpp` especializa a convolução e a ligação residual 8 × 8 do NeuralAmpModelerCore v0.6.2. Mantém os pesos completos, o histórico, a ativação e a saída do modelo. O A2 Lite e as demais arquiteturas continuam no caminho original. Ao atualizar o NAM ou o Eigen 3.4.0, revisar o layout das matrizes e a ordem das somas antes de aceitar qualquer diferença de áudio.

`nam-a2` compara cada amostra com uma cópia do A2 original compilada apenas nos testes. Alterna blocos de 1 até a capacidade configurada, cobrindo 64, 128, 256 e 512 amostras. O CTest usa o arquivo A2.nam da dependência. O teste `nam-a2-profile` verifica a conversão para 44,1 e 96 kHz. O comando `nam Models` compara o caminho de áudio do aplicativo com o motor vinculado para todas as capturas da pasta.

Na validação local, as 30 capturas A2 deram diferença zero contra o motor original nas 120 combinações de captura e capacidade. As 31 capturas da pasta Models passaram pelo teste de integração do amplificador. A suíte Release passou nos 13 testes.

Tempos em µs com o modelo 94 Match C30 A 3 MV30 a 48 kHz no Ryzen 7 5800H, em Release. O comparativo `perf-nam` alternou a ordem dos motores a cada bloco, usando o mesmo sinal sintético em cinco rodadas. Os valores centrais das cinco rodadas aparecem como original → otimizado.

| Amostras | NAM, mediana | NAM, percentil 95 |
| ---: | ---: | ---: |
| 64 | 208,6 → 38,5 | 245,0 → 48,8 |
| 128 | 304,1 → 58,8 | 466,2 → 95,2 |
| 256 | 610,9 → 119,0 | 889,1 → 181,8 |
| 512 | 1.359,9 → 277,5 | 1.836,9 → 394,1 |

Na cadeia com Shimmer, três rodadas separadas de cada versão a 48 kHz deram medianas de 240,7 → 110,5 µs em 64 amostras, 414,3 → 205,0 µs em 128 e 789,4 → 427,0 µs em 256. O RMS exibido foi 0,25626 em todas. Houve picos isolados acima do prazo nas duas versões, inclusive 31,6 ms em 128 amostras na versão otimizada. O ensaio mede tempo de parede, sujeito à carga do sistema. Em uma rodada a 44,1 kHz com 64 amostras, a cadeia atingiu 214,4 µs no percentil 95 e 536,5 µs no máximo. Falta medir ao vivo com driver e guitarra.

### Shimmer em seis etapas

`Source/DSP/ShimmerPitch.h` divide a análise, a previsão de fase e a síntese em seis etapas. Cada voz usa a mesma janela de 32 ms e reaproveita as diferenças de fase entre frequências vizinhas. O retorno estéreo já tinha pelo menos 7,35 ms de espera. O motor escreve a contribuição das vozes 6 ms atrás na linha, antes da primeira leitura, e mantém a realimentação no tempo original. Os controles acompanham as amostras. Se a linha for curta demais, o motor usa o processamento original.

O comparativo usa duas instâncias do Shimmer com o mesmo sinal sintético e alterna a ordem a cada bloco. A tabela mostra as medianas de cinco rodadas em Release no Ryzen 7 5800H, em µs, original → otimizado. O percentil 95 indica o tempo dentro do qual 95% dos blocos terminaram.

| Taxa | Amostras | Média | Percentil 95 | Percentil 99 |
| --- | ---: | ---: | ---: | ---: |
| 44,1 kHz | 64 | 61,0 → 55,3 | 131,3 → 89,9 | 139,2 → 97,4 |
| 44,1 kHz | 128 | 121,0 → 110,4 | 166,6 → 150,9 | 174,9 → 163,4 |
| 44,1 kHz | 256 | 236,3 → 216,0 | 328,0 → 295,2 | 360,9 → 332,1 |
| 48 kHz | 64 | 58,0 → 52,2 | 135,2 → 89,9 | 142,7 → 97,2 |
| 48 kHz | 128 | 120,2 → 109,6 | 171,8 → 153,9 | 190,9 → 169,0 |
| 48 kHz | 256 | 250,3 → 225,1 | 346,7 → 303,9 | 395,6 → 352,2 |
| 96 kHz | 64 | 61,0 → 54,6 | 236,3 → 97,3 | 251,1 → 105,8 |
| 96 kHz | 128 | 117,8 → 106,6 | 272,3 → 180,1 | 297,7 → 197,7 |
| 96 kHz | 256 | 237,7 → 217,8 | 346,7 → 309,2 | 383,2 → 335,6 |

As 45 comparações deram diferença zero amostra por amostra. O teste com blocos irregulares, mudança de controles e reativação também deu diferença zero. No ensaio separado com pausa prolongada e retomada, a maior diferença absoluta foi 1,73 × 10⁻⁹. A entrada das harmonias permaneceu em 91,75 ms com pré-delay zero a 48 kHz. Rever a ordem das etapas ao atualizar Signalsmith Stretch 1.4.0 e repetir os dois testes.

Na cadeia com o NAM 94 Match C30 e Shimmer a 44,1 kHz com 64 amostras, uma passagem offline registrou 185,2 µs no percentil 95 e 341,6 µs no máximo para um prazo de 1.451,25 µs. Os testes não incluem o driver nem a interface gráfica. Repetir com áudio real antes de concluir sobre estalos.

### Shimmer em uma cadeia com NAM antes da divisão em seis etapas

Ao iniciar com alturas diferentes, o Shimmer adianta o relógio de análise da voz B em meia janela de avanço (3 ms) usando silêncio. A saída desse trecho é descartada. As vozes recebem o mesmo intervalo de áudio real e mantêm a janela de análise de 32 ms. Em uníssono, as duas iniciam alinhadas. O alinhamento é escolhido ao iniciar ou sair do repouso para evitar reinicializações durante uma nota.

O comando `perf-shimmer` aceita o caminho de um NAM mono nativo de 48 kHz e a taxa opcional do sistema (44100, 48000 ou 96000). Mede seis segundos após aproximadamente um segundo de aquecimento, sem interface gráfica ou driver. A cadeia usa sinal sintético, entrada, gate, BB, NAM, gabinete quando aplicável, chorus, delay dual, Shimmer, EQ global e limitador. O modelo local acima inclui gabinete, então o bloco de gabinete foi ignorado.

Comparação com `e8493af` no Ryzen 7 5800H em Release. As versões receberam o mesmo áudio após o delay, alternando a ordem de execução a cada bloco. A tabela mostra a mediana de cinco rodadas em µs, antes → depois. O percentil 95 indica o tempo dentro do qual 95% dos blocos terminaram.

| Buffer | Shimmer, percentil 95 | Cadeia, percentil 95 | Cadeia, média | Cadeia, percentil 99 |
| --- | ---: | ---: | ---: | ---: |
| 64 | 143,1 → 88,8 | 295,2 → 270,4 | 202,41 → 203,04 | 443,4 → 369,8 |
| 128 | 165,5 → 109,1 | 463,4 → 416,0 | 372,61 → 374,01 | 557,6 → 548,4 |
| 256 | 251,1 → 232,7 | 907,6 → 897,2 | 759,38 → 761,93 | 1.237,8 → 1.241,1 |

O tempo médio da cadeia subiu menos de 0,4%. Em 256 amostras ainda podem ocorrer duas análises no mesmo bloco. O nível RMS da cadeia variou −0,019 dB. O teste de início das harmonias passou de 92,77 para 91,75 ms com pré-delay zero. A forma de onda da cauda mudou. O teste `shimmerWake` cobre a retomada após silêncio, a mudança de altura da voz B e blocos irregulares em 44,1, 48 e 96 kHz.

Na conferência da compilação final com as artes atualizadas, os tempos máximos da cadeia foram 1.013, 1.320 e 2.093 µs, respectivamente, para 64, 128 e 256 amostras. Todos ficaram dentro do prazo nessa execução offline. A carga do computador varia entre execuções. Para avaliar o efeito da mudança, use a comparação pareada acima.

### Medição dos reverbs

O comando `perf-reverb` informa a mediana, o percentil 95, o custo mediano de `reset()` em microssegundos e uma assinatura dos dois canais. São 200 blocos de aquecimento e 1.500 medidos por modo, a 48 kHz com 128 amostras. Compare a assinatura na mesma máquina e compilação. O tempo de limpeza é uma operação isolada e não representa a duração da troca de preset.

Em uma comparação separada, as versões anterior e otimizada processaram o mesmo sinal estéreo alternando qual executava primeiro. A tabela mostra a mediana de três rodadas de 2.400 blocos, com 201 limpezas por modo, em Release. Os valores em µs indicam antes → depois.

| Reverb | Mediana por bloco | Percentil 95 | Limpeza |
| --- | ---: | ---: | ---: |
| Hall | 25,4 → 24,1 | 26,1 → 25,0 | 32,0 → 9,1 |
| Plate | 24,3 → 23,3 | 25,0 → 24,1 | 32,3 → 9,2 |
| Cloud | 36,7 → 35,5 | 37,9 → 36,6 | 32,3 → 9,2 |
| Shimmer | 39,1 → 38,3 | 157,4 → 156,8 | 34,3 → 9,9 |
| Room | 25,5 → 23,9 | 26,4 → 24,9 | 32,0 → 9,0 |
| Spring | 10,1 → 10,0 | 10,2 → 10,2 | 32,2 → 2,2 |
| Supernova | 76,2 → 76,4 | 80,1 → 80,5 | 32,2 → 18,1 |
| Codex | 76,0 → 65,9 | 79,1 → 68,8 | 32,8 → 1,6 |
| HEX | 36,4 → 36,5 | 38,2 → 38,0 | 32,5 → 1,6 |

Se não existir build/CMakeCache.txt, configurar primeiro com CMake e BUILD_TESTING=ON conforme README. Para conferir todas as capturas locais após mudanças de áudio, executar build/LanternRigTests_artefacts/Release/LanternRigTests.exe nam Models. Não versionar os modelos.

## Sequência de trabalho

Cada caixa é uma entrega. Dividir efeitos múltiplos em commits por modelo. As referências comerciais indicam a intenção sonora. Usar DSP próprio ou bibliotecas com licença compatível.

### 1 • Edição básica e biblioteca de blocos

- [x] Proteger exclusão de 01 - Worship e 02 - Gospel Groove pelo nome. Recuperar apenas arquivos ausentes pelo botão Restore missing presets na biblioteca. Outros bancos pedem confirmação e usam a Lixeira. CTest Release 11/11 com recuperação isolada e preservação de arquivo editado em Tests/Regression.cpp.
- [ ] Conferir a apresentação da proteção em LIB e o cancelamento sem excluir dados. RESTORE MISSING já foi implementado.

- [ ] Menu de contexto com bypass, copiar, colar, salvar e carregar favoritos, padrão pessoal e reset. Núcleo em Source/Audio/BlockSettings.h. Testar entre slots, famílias incompatíveis, arquivos inválidos, reboot e mudança de preset. Não copiar BPM, bypass, Freeze ou roteamento por acidente.
- [ ] Entrada numérica nos knobs, vírgula e ponto, unidades, limites, Esc, Enter e reset. Preservar o gesto atual de reset e tratar parâmetros com conversão não linear.
- [ ] Validar no app o gerenciador de favoritos implementado em ChainEditorView.h. Buscar, renomear, apagar com confirmação e remover padrão.
- [x] Favoritos FX (POG, Whammy e Octave). Cada captura contém apenas o modelo escolhido. Preservar bypass, MIDI, os outros modelos e Whammy separado em cadeias antigas.
- [x] Padrão manual por modelo em FX, Comp, Wah, Mod, Delay e Reverb. Current model default salva, carrega ou remove o padrão do modelo selecionado. Set default for new blocks continua independente e automático na inserção.
- [x] Favoritos OD, Amp e Cab com AssetLibrary, caminho portátil e verificação de conteúdo. Cobertura de arquivo movido, alterado e ausente antes da aplicação.
- [x] Busca de efeitos e atalhos Ctrl+C/V implementados. Hermes confere os fluxos na interface.
- [ ] Indicadores de alteração não salva, vínculo MIDI e diferenças entre cenas. Menu para atribuir MIDI e Assign por parâmetro.

### 2 • Histórico e controle de edição

- [x] Histórico de edições sinalizadas pela interface, agrupadas ao soltar o mouse. Ctrl+Z/Y, 32 passos por versão, reinício ao carregar outro preset.
- [x] Compare A/B com duas versões, cópia nos dois sentidos, retorno ao original e comparação de volumes via Smart Level Match.
- [x] Bloqueio por bloco na troca de presets e cenas. Cadeado na cadeia, regras de prioridade e testes de conflitos.

### 3 • Utilitários de sinal e palco

- [x] CPU → Signal levels mostra picos de entrada e saída por bloco e destaca 0 dBFS em vermelho. Copy report inclui os dois níveis. Conferir em ensaio com uma cadeia paralela.
- [x] Mono Check, correlação e largura com centro preservado. Testes sintéticos de fase, desequilíbrio, silêncio, perfis e cancelamento seletivo. Pendente escuta em equipamento real.
- [x] Auto Swell independente com ataque, release, sensibilidade e curva. Validar a escuta com guitarra e ruído real.
- [ ] Macros configuráveis Ambience, Drive, Width e Presence sobre Assign. Permitir destinos múltiplos, limites, inversão e expressão.
- [ ] Escala de 80 a 150%, tela cheia, bloqueio de edição no palco e interface consistente nos painéis flutuantes.

### 4 • EQ, biblioteca NAM e gabinete

- [x] EQ móvel na cadeia, modos Low/High Cut, gráfico de 10 bandas e paramétrico de 6 bandas com frequência, ganho e Q. Resposta plana no reset.
- [x] Curva interativa com pontos arrastáveis e espectro em tempo real por FIFO e FFT fora da thread de áudio. Curva verificada contra impulso.
- [x] Central NAM/IR com busca, favoritos, classificação, fabricante, ganhos, IR preferido e comparação normalizada conforme metadados. Tipo, taxa e calibração aparecem para o NAM carregado. Testar a escuta nos dois destinos.
- [x] IR ALIGN em Cab A e Cab B, com prévia e restauração. Validar a soma no Mono Check da janela EQ.

### 5 • Expansão de efeitos

- [x] Oito modelos nativos adicionais em OD 1, OD 2 e instâncias extras, inclusive OD 3. Testes de ganho, resíduos espectrais, silêncio, bypass, empilhamento e persistência.
- [ ] Avaliar com guitarra a dinâmica e o volume percebido. Os destinos individuais de MIDI, Assign e cenas das instâncias extras continuam pendentes.
- [ ] Modulações em ordem crescente de complexidade sugerida: Auto Pan, Vibrato, Flanger, Dimension Chorus, Tri-Chorus, Uni-Vibe, Pattern Tremolo e Rotary com aceleração/desaceleração.
- [ ] Delays: Dotted Worship como regulagem inicial, Filter, Lo-Fi, Swell, Dual Series e Ice com transposição. Dual Series deve ser uma variante do Dual se expuser duas figuras.
- [ ] Reverbs: Dynamic Hall, Bloom, Nonlinear, Reverse, Magneto, Chorale, Convolution com IR de ambiente e Granular. Diferenciar por resposta ao impulso, densidade, envelope e cauda. Testar os dois slots.

### 6 • Apresentação ao vivo e transições

- [x] Setlist com música, ordem, tom, BPM, referência estável ao preset, cenas, pad, observações e partes. Tela de apresentação com música atual/próxima, navegação MIDI e teclado. Tratar preset ausente e reordenação.
- [x] Scene Morph com tempos de ida e volta, footswitch e expressão. Frequências e tempos positivos em escala logarítmica, seletores com histerese e teste de reversão no meio do percurso.
- [x] Smart Level Match entre presets, com prévia e confirmação.
- [x] Auto Gain Match por bloco. Comparar a saída da cadeia com o bloco desligado e ligado para preservar a saturação dos efeitos posteriores.
- [x] Smart Ducking compartilhado de delay e reverb com envelope da DI. Freeze/Infinite independente com captura de acorde, sinal novo livre e rampas de entrada e saída.
- [x] Spillover entre presets com ambiência no fim da cadeia. Validar em ensaio com interface de áudio e pedaleira.
- [x] Ambient Engine com macro por cena, Scene Morph, Freeze e Ducking. Indicadores de LFO do delay, repetições, caudas e redução global.

## HEX Reverb • versão 6

Objetivo: permitir que o guitarrista construa, compare e salve um reverb próprio. HEX é o nome de trabalho. A quantidade de motores e o formato do editor ainda estão em aberto. Preservar o Codex atual como referência sonora.

- [x] Codex — criar uma estrutura de parâmetros versionada para os dois slots e um motor experimental independente. Começar com tamanho, densidade, difusão, reflexões iniciais, pré-delay, tempo de crescimento e volume da cauda separado do Mix. Medir ataque e cauda isolados.
- [x] Codex — expor decay por faixa, amortecimento, filtros, largura, profundidade e velocidade de modulação. Permitir ouvir a cauda sozinha e conferir a soma mono. Manter limites de realimentação e transições suaves.
- [ ] Codex — vozes de pitch com intervalos, níveis, panorama, brilho e regeneração. Testar uníssono, oitavas, quintas, Freeze, troca de cena e blocos irregulares nos dois slots. Verificar CPU e estabilidade nos extremos antes de expandir.
- [ ] Codex — salvar e restaurar a configuração completa em favoritos, presets e cenas. Incluir comparação A/B, cópia entre slots e leitura de versões antigas. Testar após reiniciar.
- [ ] Antigravity — após definição dos controles, revisar nomes, unidades, dicas e tamanhos do editor. Escrever guia com exemplos de ajustes e conferir a navegação.

## Diário de continuidade

### Drives

Os dez drives nativos têm regulagens iniciais próprias em `blockSettings::driveStart`. Ao trocar o modelo ou inserir um bloco, o padrão pessoal do modelo tem prioridade. O painel Boutique acompanha o OD 2. Ao testar, compare os níveis com bypass em guitarras de saídas diferentes e confira os ajustes ao recarregar presets e favoritos.

MODE mantém os IDs 0 a 2 e acrescenta os modelos 3 a 10. As regulagens usam os campos de EQ do BB do respectivo slot. OD 2 tem destinos de Assign e campos opcionais nas cenas para os novos modelos. A busca por nome cria o OD com o modelo selecionado. Repetir o teste em série e em split com as interfaces reais, incluindo limpeza pelo volume da guitarra. A atribuição nos knobs e a Setlist seguem pendentes.

### Assign e MIDI

Curvas por regra de EXP ou CC contínuo, SET MIN e SET MAX, LEARN CC e os 40 controles de cada HEX. Testar a MK300 e a GT-100 com o perfil ligado. Conferir no hardware se o pedal calibrado movimenta duas regras invertidas. A captura manual continua disponível para CC 0 e 32.

### Central NAM/IR

O catálogo local usa caminhos portáteis. A comparação aplica a captura ao Amp escolhido, mantém o gabinete e solicita normalização. Não há compensação automática quando a captura não fornece loudness. Validar a troca entre Full Rig e Amp Only, além da seleção de IR preferido.

### Auto Swell

O bloco usa o pool de instâncias, detecção de pico estéreo com histerese e transição de bypass de 8 ms. Conferir em guitarra com singles e humbuckers antes de HEX e delay.

### Níveis por bloco

O painel mede apenas enquanto a telemetria está aberta. Os testes cobrem picos estéreo, janelas de medição e ordem de execução. Próximo passo em bancada com guitarra e interface é comparar os níveis com modulação ligada e desligada no mesmo trecho.

### Perfis por entrada MIDI

O painel Controladoras MIDI aprende CC, PC e notas. Os testes simulam duas portas e a configuração guiada de quatro footswitches. Falta testar a reconexão física, a troca de bancos e o curso da expressão na GT-100 e na MK300. A importação aceita perfis do LanternRig.

### Shimmer • harmonias na cauda

As vozes recebem apenas o campo tardio do reverb. Após a transposição, quatro linhas com realimentação ortogonal difundem as harmonias. Regen controla a sustentação desse campo e o retorno ao reverb principal. Não há sinal direto da guitarra no pitch. A medição anterior de 28 ms corresponde ao caminho antigo. Agora, com pré-delay zero, o teste a 48 kHz detectou as harmonias por volta de 93 ms. A 44,1 kHz e 64 amostras, o teste de acorde compara o ataque com as vozes desligadas e mede o campo estéreo depois da nota nos dois slots.

### Shimmer • entrada das vozes

O Shimmer dedicado processa as duas vozes em lotes internos de 1 ms, preservando a janela de análise de 32 ms. A fila anterior aguardava a capacidade máxima do bloco. O teste shimmerOnset usa uma senoide a 220 Hz, subtrai o retorno sem vozes e mede a primeira diferença acima de 0,003 a 48 kHz. Com capacidade de 4096 e blocos de 64, o início passou de 108,7 para 28,0 ms com pré-delay zero. No segundo slot, pré-delay de 25 ms levou a 53,0 ms. Esses valores não incluem latência da interface. Validar o timbre com acordes e comparar Colour, Balance e Regen com o mesmo preset.

### HEX • interação das vozes com Drive

Drive agora satura apenas a cauda base. As vozes entram em paralelo antes da granulação. O teste hexVoiceResidual compara quatro renderizações com um acorde sintético em Horizon, Aurora, Tidal, Velvet e Bloom. Mede a diferença entre a soma linear das contribuições e a saída conjunta após soltar o acorde. A interação residual inclui a compressão estéreo. Conferir o resultado em guitarra com Tail Solo, principalmente em acordes sustentados.

### HEX v6 • DYNAMICS

Oito controles novos. Ducking usa a entrada estéreo antes do pré-delay e combina a maior redução com o ducking geral. Swell e compressão atuam na cauda após Texture. Sustain multiplica o tempo de decaimento até 3 vezes. Formatos antigos recebem dinâmica neutra. Conferir Breath, Bloom e Infinite com guitarra em legato, acordes e notas isoladas. A próxima proposta é a aba Matrix.

### HEX v5 • TEXTURE

Drive e Grain atuam na cauda e nas vozes fora da realimentação. Length, Scatter e Reverse controlam dois fragmentos estéreo sobrepostos. Os formatos anteriores abrem com Drive e Grain em zero. A/B inclui 36 controles. Conferir Velvet, Stardust e Backwash com guitarra e testar CPU com várias instâncias. Próxima proposta do HEX é Dynamics.

### HEX • revisão da comparação

Os botões A e B selecionam versões. COPY substitui a inativa. A comparação dos 31 knobs fica na memória ao fechar e reabrir o mesmo bloco sem mudanças. Carregar outro preset limpa essa memória. SAVE continua gravando somente o som ativo.

### HEX v4 • MOTION

Drift e Shape modulam as oito linhas com MOD aberto. Speed controla Pulse e Orbit depois da realimentação, antes dos filtros. A/B agora inclui 31 knobs. Presets e favoritos anteriores carregam com movimento adicional neutro. O teste reverb mede o motor isolado a 48 kHz com blocos irregulares, Freeze, duas vozes e regeneração máxima. Conferir em hardware com cenas e expressão, em estéreo e mono. Próxima proposta do HEX é Texture.

### HEX • comparação A/B

O HEX + compara 26 controles por instância do editor. A cópia substitui a versão inativa. ORIGINAL restaura os 26 valores de abertura na versão selecionada. O comando preview-hex testa troca, cópia e restauração. Ainda falta validar em hardware, conferir reabertura após salvar e testar cópia entre blocos com vozes ativas.

### HEX v3 • editor e vozes

SPACE e PITCH usam os mesmos knobs, botões e fundo do CODEX +. Duas vozes com regeneração local recebem a cauda antes dos cortes. As versões antigas abrem sem vozes. Testes de afinação com -12, 0, +7, +12, +19 e +24 semitons. As imagens do README são geradas pelo comando preview-hex do LanternRigTests. Conferir na pedaleira a carga de CPU, as transições por expressão e a escuta em estéreo.

### HEX Reverb • filtros e escuta

HEX v2 salva Low Cut e High Cut no preset, favoritos e cenas. Arquivos v1 usam os dois filtros desligados. Tail Solo e Wet Mono são temporários e afetam a saída do bloco, inclusive ao vivo. Fechar o painel restaura a mistura. Validar em fones e com guitarra. A próxima etapa é a seção de pitch.

### HEX Reverb • primeira versão

Reverb → HEX → HEX +. Motor independente de oito linhas, reflexões estéreo e difusores. Chamber, Halo e Horizon mudam somente os dez parâmetros do painel. Original restaura a leitura inicial. O formato HEX v1 acompanha os dois slots, cenas, Morph, favoritos, bloqueios e spillover.

CTest Release cobre resposta isolada, largura zero, Freeze, presets antigos e cópia de favorito entre slots. No teste sintético a cauda do HEX mediu -23,70 dB e a do Codex -23,12 dB. Conferir na guitarra e em hardware mais fraco. Pendentes filtros dedicados, vozes de pitch e validação de reabertura na interface.

### 27/12/2026 • gemini/lanternrig • proteção de bancos ao renomear e Restore Missing seguro no Assign

- Escopo: item 3 da fila Antigravity / caixa aberta da Fase 1 — bloqueado o renomeio de bancos protegidos (`01 - Worship`, `02 - Gospel Groove`) em `LibraryManagerDialog.h` com tooltips explicativos e `SafePointer`; substituído o comando destrutivo `RESTORE FACTORY` do `AssignMatrixDialog.h` / `MainComponent.cpp` por `RESTORE MISSING` (usa `restoreMissingPresets` sem sobrescrever presets editados).
- Arquivos: `Source/UI/LibraryManagerDialog.h`, `Source/UI/AssignMatrixDialog.h`, `Source/MainComponent.cpp`, `ROADMAP_ANTIGRAVITY.md` e `LanternRig.exe`.
- Testes: Build Release (`WorshipRig` + `LanternRigTests`), **CTest Release 11/11** e `git diff --check`.
- Próximo passo: validação visual em escala normal e ampliada (`A / A+ / A++`) e avançar para a próxima entrega de UI (indicadores de alteração/MIDI/cenas ou medidores por bloco).

### 27/12/2026 • gemini/lanternrig • busca no menu de inserção, Ctrl+C/V e editor numérico

- Escopo: itens 1, 2 e parte do item 3 da fila Antigravity — busca em tempo real no menu `+ Add Block` / Split (por nome, categoria e modelo, com setas/Enter/Esc, contagem `X / 16` e janela pequena), atalhos `Ctrl+C` / `Ctrl+V` no bloco selecionado na `CHAIN` (reutilizando `BlockSettings`, validação de família/assets e bloqueio em `TextEditor`/diálogos modais), conversão inversa `customDisplayToRaw` no editor numérico de botão direito (`MIX` do `Supernova`) e atualização dos novos atalhos no `MANUAL_LANTERNRIG.md`.
- Arquivos: `Source/UI/ChainEditorView.h`, `Source/MainComponent.cpp`, `Source/UI/RealisticAmpHeadView.h`, `MANUAL_LANTERNRIG.md`, `ROADMAP_ANTIGRAVITY.md` e `LanternRig.exe`.
- Testes: Build Release (`WorshipRig` + `LanternRigTests`) com 0 erros, **CTest Release 11/11** (`100% tests passed`), `git diff --check` limpo.
- Próximo passo: validar manualmente no app (Esc, filtro vazio, janela pequena, Ctrl+C/V entre famílias incompatíveis e clipboard vazio, e escala `A / A+ / A++`), depois revisar `LibraryManagerDialog.h` e o comando antigo `Restore Factory` do Assign.

### Ambient Engine

Abrir AMBIENT. Ambience ajusta de 0 a 100% o sinal processado de cada delay e reverb e o volume do Infinite Freeze. O Mix local continua definindo a proporção de sinal direto. A macro em zero silencia os efeitos e mantém a memória das caudas. Em série, as repetições chegam ao reverb já ajustadas. A cauda de um preset anterior conserva o nível de saída dele.

Salvar uma cena A com 30% e uma cena B com 100%, usando SAVE antes de trocar de cena. Em Scene Morph configurar três segundos ou o pedal de expressão. Testar a ida, a volta e a edição manual durante a transição. Presets antigos começam em 100%. Freeze e Smart Ducking continuam globais na sessão.

O painel atualiza a 24 Hz. Repeats e Tail mostram o maior pico processado dos blocos ao vivo por categoria antes da mistura das vias. Delay LFO segue a fase do primeiro delay processado. Duck mostra a redução global. O áudio fornece valores numéricos e o desenho fica na interface.

### Smart Ducking e Infinite Freeze

Em AMBIENT → Smart Ducking, escolher Off ou redução máxima de 6, 12 ou 18 dB. A DI antes do gate controla a ambiência com ataque de 5 ms e recuperação de 220 ms. Em cada delay e reverb ao vivo prevalece a maior redução entre o ajuste local e o global. O controle global também atua no acorde sustentado e no spillover. Começa desligado e vale para a sessão.

Tocar um acorde, esperar a palhetada passar e apertar G ou AMBIENT → Infinite Freeze. O botão passa a mostrar FREEZE [G]. A captura estéreo dos últimos 600 ms da cadeia usa sobreposição de 150 ms e continua durante mudanças de preset. G solta o acorde. Entrada de 60 ms e saída de 180 ms. F mantém a função anterior do reverb. Reiniciar o dispositivo limpa a captura. Testar acordes sustentados e transições no palco.

### Spillover entre presets

Ativar Trails nos delays e reverbs do preset de saída. Tocar um acorde e mudar para um preset seco com outro BPM. Conferir se as repetições mantêm o tempo original e se a guitarra nova fica seca. Repetir com uma divisão paralela e com três trocas rápidas.

O motor prepara os processadores fora do callback. Só o último preset de saída continua, por até 12 segundos. O motor percorre a cadeia antiga do fim para o início e inclui até quatro efeitos de ambiência, preservando etapas paralelas inteiras. Para ao encontrar outra categoria de efeito ou uma etapa acima do orçamento. Um EQ no final impede o spillover. Blocos travados seguem ao vivo. O limite total do preset continua em 16 blocos.

Com carga de áudio a partir de 70% a cauda não começa. A partir de 82% ou com a proteção acionada, a cauda em curso termina com uma rampa curta. Testar o consumo real em máquinas mais fracas. Cenas e histórico mantêm o comportamento anterior.

### Scene Morph

Na branch codex/lanternrig, abrir MORPH ou clicar com o botão direito em uma cena. Os dois tempos de 0 a 15 segundos valem para todas as cenas do preset. A → H vale para um índice maior e H → A para um menor. Apply atualiza o patch em edição. SAVE grava a configuração. Os presets antigos usam zero nos dois sentidos.

Mapear um CC contínuo para Scene Morph (Expression) e marcar Control with expression pedal. Selecionar a cena de destino e mover o pedal. O mínimo corresponde ao som de partida e o máximo ao destino. Repetir o acionamento da cena para concluir. Sem CC mapeado, o app usa os tempos definidos. A barra no footswitch indica o andamento. A troca de preset e o histórico cancelam o percurso.

Source/Audio/SceneMorph.h atualiza os parâmetros das cenas a 50 Hz pelo relógio da interface, com suavização dos processadores de áudio. Os controles que recebem edição externa durante o percurso cedem ao usuário. Os cadeados são consultados ao iniciar cada troca. Não inclui instâncias extras ainda sem parâmetros de cena. Para Antigravity, validar a posição do painel, a leitura em telas menores e a escuta com pedal físico. Próxima etapa prevista para spillover.

### Cadeado de blocos na sessão

Na branch codex/lanternrig, o editor mostra LOCK e UNLOCK e oferece a mesma opção no botão direito. O cadeado dourado pode ser clicado para soltar o bloco. EDIT → Unlock all blocks também libera bloqueios suspensos. O estado dos cadeados termina ao fechar o app. SAVE grava os parâmetros efetivos no preset, sem gravar cadeados.

BlockLocks.h conserva parâmetros, bypass, referências NAM/IR e ajuste de volume da vaga. O preset de destino define roteamento e BPM. Bloco ausente entra em série perto da posição anterior quando há vaga. Cadeia cheia ou instância com tipo incompatível suspende o bloqueio até a próxima troca compatível. Nenhum bloco é removido para abrir espaço. Arquivos já carregados continuam na memória nas trocas compatíveis. Se for necessário recarregar um arquivo ausente, vale o tratamento de arquivo ausente do preset.

As edições manuais, MIDI, Assign, Undo/Redo e A/B continuam disponíveis. O próximo carregamento usa os valores atuais. O cadeado restringe a troca automática de parâmetros e não altera a cena gravada. Desbloquear mantém o som atual até nova troca. Tests/Regression.cpp cobre cenas, cópias, capacidade, trim e Solo Boost. Antigravity pode conferir a legibilidade do cadeado e testar com guitarra e controladora. Próxima etapa de DSP prevista para transições graduais entre cenas.

### Histórico e comparação A/B

Em EDIT A ou EDIT B, Ctrl+Z desfaz, Ctrl+Y refaz e Ctrl+B alterna os lados. A e B começam com o mesmo preset. Cada lado guarda 32 passos. Copy A to B e Copy B to A substituem o destino e aceitam Undo no destino. Restore original volta à última gravação e também aceita Undo.

O SAVE normal grava o lado ativo e mantém o outro em memória. Carregar outro preset, reverter, salvar como ou fechar encerra a comparação. Para manter ambas as versões, salvar o primeiro lado com SAVE e o segundo com Salvar como. Smart Level Match identifica o lado de cada tomada. O Master não muda ao alternar revisões.

Antigravity pode verificar com mouse e teclado os gestos no editor, restauração de favoritos, alterações no grafo, os dois sentidos de cópia e troca de preset. A captura depende da notificação de edição da interface. Não se destina a gravar automação contínua de MIDI.

### Blocos repetidos

O menu de inserção usa 16 vagas no total, incluindo os dois ramos de cada divisão. Cada família pode ocupar todas as vagas. As instâncias adicionais têm parâmetros, bypass, trim e processamento próprios, com preparação fora do callback. O formato de grafo 3 conserva as chaves anteriores e registra o tipo das vagas extras. Os presets antigos que já excediam 16 são preservados ao abrir.

Validar com guitarra três ou mais delays e reverbs, favoritos, posições paralelas e consumo de CPU no computador de destino. As instâncias adicionais são salvas no preset. Atribuições MIDI e cenas específicas para as novas vagas continuam pendentes.

### Studio EQ

Adicionar pelo menu EQ → Studio EQ. O bloco acompanha o preset e pode ser movido para um ramo paralelo. O EQ global de fones e PA continua independente. Arrastar pontos para editar as bandas ou selecionar a banda e digitar valores. Os marcadores dourados controlam os cortes. Os extremos 20 Hz e 20 kHz desligam os respectivos filtros. Reset limpa as duas curvas e os cortes. SAVE mantém o ajuste.

O espectro mede a saída do bloco com FFT de 4096 amostras por canal na interface. A escala à esquerda representa ganho em dB e a direita representa nível espectral em dBFS. Testes de impulso em 44,1, 48 e 96 kHz. Antigravity pode validar visualmente os três modos em janelas de tamanhos diferentes e conferir a escuta antes e depois do amp.

### Auto Gain Match por bloco

Em MATCH → Auto Gain Match by Block, escolher o bloco na lista inferior. Desligá-lo na cadeia, aguardar as caudas e tocar o riff com Measure OFF. Ligar apenas esse bloco e repetir com Measure ON. Comparar Preview e Original, confirmar com Apply e usar SAVE. Reset trim zera o ajuste selecionado.

O ajuste acompanha o estado do bloco nas cenas do preset. Atua sobre a saída conjunta de guitarra, inclusive nos caminhos paralelos. A soma com o ajuste do preset fica entre −12 e +6 dB. Mudanças de cena ou preset descartam a referência do bloco. Repetir a medição após editar parâmetros ou roteamento. Antigravity pode conferir a escuta com modulação, drive antes do amp e FX em Whammy.

### Smart Level Match

Em MATCH → Smart Level Match, medir a referência, mudar de preset e repetir o riff na segunda medição. Alternar Preview e Original, confirmar com Apply e usar SAVE. Reset trim volta a 0 dB. Cancel descarta a prévia. A referência fica disponível para outros presets na sessão.

Medição relativa estéreo ponderada por frequência, sem calibração LUFS. Conta 30 janelas de 100 ms com sinal de guitarra e saída. Diferenças de entrada acima de 6 dB exigem nova tomada. O ajuste por preset vai de −12 a +6 dB, com rampa de 25 ms. A sugestão considera 3 dB de margem nos picos medidos com o Master, antes do EQ global e sem pad ou clique. Presets antigos usam 0 dB.

Antigravity pode validar a interface e a escuta com guitarra limpa e drive, trocar cenas durante Preview e conferir SAVE após reabrir.

### IR ALIGN • codex/lanternrig

- Em Cab A ou Cab B, abrir IR ALIGN com dois WAVs em ramos opostos do mesmo split. A análise usa os primeiros 45 ms após processamento do JUCE e busca até 5 ms em cada direção. O cálculo roda fora do callback. Recusa sinal fraco ou ambíguo e ignora deslocamentos menores que 0,25 amostra.
- A correção atua nos ramos imediatamente antes do mixer. Considera a inversão manual existente. Preview e Original são temporários. Apply altera a cadeia, Reset Align remove a correção e salvar o preset grava o resultado. Presets antigos não recebem correção automática. A identificação do par usa nomes, tamanhos, datas dos arquivos e modo de corte. Reanalisar após trocar arquivos ou modo.
- Source/DSP/IrAlignment.h e CabSection, AudioEngine, SignalChainGraph, ChainEditorView e Tests/Regression.cpp. Testes de atraso positivo e negativo, silêncio, sinais distintos, polaridade, WAVs com taxas diferentes e persistência no grafo. Os dez pares de IR locais a 48 kHz não exigiram correção. A análise cobre os IRs, sem estimar diferenças de fase dos amps ou demais efeitos.

### 22/12/2026 • codex/lanternrig • presença das caudas

- StereoReverb.cpp/.h e Tests/Regression.cpp. Cloud com difusão modulada na saída. Shimmer com excitação independente de REGEN, duas vozes, retorno estéreo e atraso de realimentação constante por preparação do dispositivo. Rebalanceados os retornos dos demais espaços, exceto Codex. Sem regravar presets.
- reverbTailLevels mede um acorde sintético de 1 s a 48 kHz, Mix 100%, Decay 72%, Mod 58%, Shim 65%, Duck 0%. RMS dos primeiros 500 ms após o acorde em dBFS: Cloud -24,67 para -20,77, Shimmer -31,03 para -23,87 e Codex -23,12 nas duas execuções. Em shimmerExtremes, verificar oitava a 440 Hz e decaimento com regeneração máxima, incluindo uníssono.
- Validar a escuta com guitarra real. Começar com DUCK em zero para avaliar a cauda e conferir picos ao usar os dois slots. O HEX permanece como projeto futuro.

### 22/12/2026 • codex/lanternrig • corpo das modulações

- StereoModulation.cpp/.h nos dois slots. Mistura de Chorus e MicroPitch com proteção das fundamentais e compensação do Phaser. Harmonic Trem usa bandas complementares e preserva o sinal central. Optical Trem tem compensação baseada na curva da fotocélula. Corrigido o retorno da fase nos tremolos e no MicroPitch.
- Tests/Regression.cpp, modulationLevels. Comparação RMS com bypass em acorde sintético, 48 kHz, 1 Hz, Mix 50%, Depth 60%. Chorus estéreo passou de -2,66 para 0,00 dB e MicroPitch de -2,35 para -0,20 dB. No teste de 800 Hz o Harmonic Trem passou de -21,57 para 0,00 dB. O teste também cobre 44,1 e 96 kHz e seis combinações de Mix e Depth de fábrica.
- Avaliar com guitarra real e conferir picos antes dos drives. Presets antigos mantêm seus parâmetros e usam o processamento novo. Não compensar alterando o volume geral dos presets.

### 22/12/2026 • codex/lanternrig • monitor estéreo

- Source/DSP/StereoMonitor.h integrado ao AudioEngine. Largura de 0 a 200% antes do limitador, transição de 20 ms e ganho unitário em NAM Reference. GlobalOutputEq salva por perfil. A largura é independente do botão de bypass das bandas de EQ.
- GlobalEqDialog mostra correlação e perda na soma mono em relação à potência média dos canais. Medição após o limitador, antes do Mono Check. Bandas aproximadas de análise com cortes em 200 Hz e 3 kHz. A escuta mono altera a saída principal inclusive o PA, sem alterar a transmissão CALL. Fecha em estéreo e não persiste.
- Release atualizado no mesmo LanternRig.exe. CTest 11/11. Testes de DSP em 44,1/48/96 kHz com blocos irregulares. Validar visualmente e em fones antes de usar ao vivo. Próximas tarefas nas filas do início.

Acrescentar em cada entrega data, branch, escopo, arquivos, testes, bloqueios e próxima caixa. Ver o hash exato em git log. Não considerar uma etapa pronta só porque compila.

### 22/12/2026 • codex/lanternrig • fase 1

- Implementado o menu de contexto em ChainEditorView.h com BlockSettings.h e pasta local ignorada pelo Git. Em RealisticAmpHeadView.h, clique direito nos controles StudioHardwareKnob com escala direta abre o editor numérico. Aceita ponto ou vírgula, valida limites e mantém o duplo clique. Controles com customTextFormatter ainda precisam da conversão inversa.
- CTest Release passou em 11/11, incluindo os casos em Tests/Regression.cpp. Compilação do código da UI concluída. Após fechar o aplicativo, o build Release atualizou LanternRig.exe na raiz e o CTest passou novamente em 11/11. Código em 47d99d8. O binário inclui também o trabalho local de presets ainda fora do commit.
- Validação manual pendente. Copiar Delay 1 para Delay 2 com BPM livre e sincronizado. Salvar favorito, reabrir e carregar. Validar padrão ao inserir bloco sem alterar preset carregado. Testar número negativo com vírgula, limite inválido, cancelamento e reset. Manter as duas primeiras caixas abertas até concluir a validação e cobrir as conversões.

### 22/12/2026 • codex/lanternrig • gerenciador de favoritos

- Menu junto ao clique aprovado pelo usuário (73549c8). Em Source/UI/ChainEditorView.h foram adicionados Manage favorites e Remove my default. A busca ignora maiúsculas e preserva a seleção quando possível. Exclusões solicitam confirmação e usam a lixeira.
- CTest Release 11/11. EXE atualizado na entrega de proteção dos bancos. Validar manualmente filtro sem resultados, escolha do segundo item filtrado, nome duplicado, cancelamento e remoção do padrão sem alterar o som atual.

### 22/12/2026 • codex/lanternrig • favoritos OD, Amp e Cab

- BlockSettings.h, ChainEditorView.h e Tests/Regression.cpp. Cópia entre slots da mesma família. O arquivo NAM ou IR permanece na biblioteca. Uma mudança de pasta mantendo nome e conteúdo é aceita. Arquivo ausente ou diferente interrompe a carga antes de aplicar parâmetros.
- Release e CTest 11/11, teste nam Models aprovado. Os testes de resolução usam arquivos temporários. Validar manualmente o som e a interface, incluindo a carga assíncrona do NAM. Os favoritos não incorporam arquivos nem fazem rollback de falha posterior do decodificador.
