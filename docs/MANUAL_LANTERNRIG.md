# LanternRig • Guia do usuário

## Primeiro som
Leve a guitarra da entrada da interface até os fones. Comece com um som simples para ouvir o que cada ajuste faz.

### Prepare a pasta
No Windows x64, coloque LanternRig.exe em uma pasta local com permissão de escrita. A compilação Release usa AVX2. Mantenha a estrutura de pastas ao lado do programa. Para atualizar, feche o app, faça um backup e substitua o executável.

### Escolha o dispositivo
Conecte a guitarra na entrada de instrumento ou Hi-Z. Ligue os fones à interface e reduza o Master. Abra Audio, escolha o driver e selecione o canal em que a guitarra está ligada e o par de saídas que alimenta seus fones.

### Ajuste o ganho
Na barra principal, clique em TRIM e depois AUTO. Toque forte por seis segundos e clique em APLICAR para mirar picos de -12 dBFS. RAW mostra a entrada original. Se saturar, baixe o ganho físico. O ajuste fica salvo por driver e entrada, antes do TRIM do preset. Abra o Master aos poucos.

### Monte uma referência
Em CHAIN, use um amp AC30 ou Fender com ganho baixo e um gabinete com IR válido. Deixe os efeitos desligados por enquanto. Toque notas graves e acordes abertos, depois salve o timbre com outro nome em EDIT → Salvar Patch Como.

> Para o primeiro teste, use 48 kHz e 128 amostras se a interface permitir. Se houver estalos, tente 256 amostras antes de acrescentar efeitos.

## Mapa do aplicativo
Use CHAIN para montar o som e BOARD para tocar. A tecla V alterna as duas visualizações sem carregar outro preset.

### Barra superior
Escolha banco e preset, confira entrada e saída e encontre os controles globais. LIB abre a biblioteca. SAVE grava a edição. Use EDIT para comparar A/B, NAM/IR para capturas, MATCH para volume, MORPH para cenas, AMBIENT para ambiência e PHONE para o controle remoto.

### Editor em CHAIN
Clique em um bloco para abrir seus parâmetros. A lista MODE troca o modelo dentro da família. Os controles disponíveis mudam com a seleção. Em controles compatíveis, use o botão direito para digitar um valor e o duplo clique para restaurar o padrão.

### Pedaleira e atalhos
Em BOARD, confira quais efeitos estão ligados antes de começar. Use A, A+ ou A++ para ampliar o texto de palco. Selecione uma cena com F1 a F8 ou dispare um dos quatro controles CTRL com Q, W, E e R.

### O que fica salvo
O preset guarda a cadeia, os ajustes e as cenas. O perfil de saída e a calibração de entrada têm vida própria. Os cadeados e a captura de Infinite Freeze duram apenas na sessão. Antes de trocar de música, use SAVE para guardar as edições.

> Se uma tecla estiver escrevendo em um campo, confirme ou encerre a edição e clique na área da cadeia antes de usar os atalhos.

## Cadeia e caminhos paralelos
Em uma ligação em série, cada bloco recebe o resultado do anterior. Em paralelo, duas vias recebem o sinal e se reencontram no mixer.

### Adicione e mova
Em CHAIN, abra + Add Block e digite para filtrar por nome, categoria ou modelo (como ts8, codex ou 1176). Use as setas e Enter para inserir, ou Esc para fechar. Arraste o bloco até a posição desejada e use o bypass para ouvir a diferença antes de remover qualquer efeito.

### Conte os blocos
Uma cadeia nova aceita até 16 blocos no total, incluindo as duas vias de cada divisão. Você pode repetir uma família até ocupar as vagas. Cada instância tem parâmetros e bypass próprios. O custo depende dos modelos ligados.

### Ajuste a divisão
Crie uma divisão na cadeia e coloque um efeito em cada ramo. No ponto de união, ajuste o equilíbrio e o panorama. Comece com as duas vias no centro. Teste a inversão de polaridade do ramo inferior se os graves desaparecerem na soma.

### Escolha a ordem
Para ouvir ecos que entram na mesma sala, ligue Delay e Reverb em série. Para manter as repetições nítidas, coloque um em cada via. Compare com o mesmo volume e observe se os dois caminhos estão somando sinal direto demais.

> As instâncias adicionais ficam no preset. Ainda há limitações de edição individual dessas vagas por cena e MIDI. Confira os alvos disponíveis antes de programar o show.

## Dinâmica, FX e Wah
O começo da cadeia define como a palhetada chega ao drive. Acerte essa resposta antes de tentar compensar o timbre com EQ.

### Gate
Com as cordas abafadas, suba o limiar até conter o ruído. Toque uma nota longa e ouça o final. Se a nota sumir de repente, reduza o limiar ou aumente o tempo de liberação. Refine com o captador mais silencioso.

### Compressor
Dyna OTA dá ataque de pedal. Optical suaviza a resposta. FET 1176 controla transientes rápidos e VCA Studio ajuda a nivelar a execução. Ajuste a compressão, recupere parte da palhetada com a mistura e compare o volume com o bypass.

### FX • POG, Whammy e Octave
Escolha POG para empilhar oitavas em acordes, Octave para reforçar uma linha e Whammy para deslocar a afinação com o pedal. No Whammy, selecione oitava acima ou abaixo, duas acima, quinta ou Dive Bomb. Varra Treadle do mínimo ao máximo.

### Wah
Manual Wah acompanha a posição do controle. Auto-Wah responde à intensidade da guitarra. Experimente as vozes Cry Classic, Vox Vocal e Funk Envelope. Toque fraco e forte para regular a sensibilidade antes de ligar o compressor.

> Para engrossar uma introdução, experimente uma oitava grave discreta antes do drive. Toque também acordes nas cordas graves para conferir a definição.

## Drives e amplificadores
Separe a quantidade de saturação do volume percebido. Aumentar o sinal antes do amp e elevar o volume depois dele têm efeitos diferentes.

### OD • Escolha o drive
Em Overdrive → MODE, cada drive nativo abre com seu próprio ajuste. Teste Klon para boost, Morning Glory para crunch e Big Muff para sustain. Para guardar seu padrão, clique com o botão direito no bloco e use Current model default → Save current settings. Em NAM, carregue a captura de pedal.

### Amp • AC30, Fender, Marshall e Fusion
Comece com o equalizador centralizado. Compare AC30 e Fender no limite do som limpo. Passe para Marshall ou Fusion ao procurar mais saturação. Ajuste Gain com a força da mão direita e iguale o volume de saída antes de escolher.

### Dois amplificadores
Em ramos paralelos, teste um amp limpo no caminho superior e outro com drive no inferior. Ouça cada via isolada e depois misture. Com dois gabinetes, confira a soma em mono e use IR ALIGN se necessário.

### Solo Boost
Depois do gabinete, o boost eleva o nível que chega às ambiências. Antes do amp, pode gerar mais distorção. Para destacar uma frase sem aumentar demais o sinal, comece com um ajuste pequeno e confira a margem de saída.

> Se a guitarra perder definição ao ligar um segundo drive, diminua o ganho do primeiro. Compare uma frase com acordes e outra com notas isoladas.

## Capturas NAM
Compare capturas com a mesma guitarra e a mesma frase. Se ambas exigirem um gabinete, use o mesmo IR.

### Carregue o arquivo
Selecione NAM no amp ou OD. Use LOAD para escolher o arquivo .nam ou procure na lista de Models. Confira se o modelo carregou. Uma captura só de amplificador costuma pedir um IR. Se a captura já inclui caixa e microfone, ouça primeiro sem outro gabinete.

### Isole a referência
Com um amp NAM ativo, alterne REFERENCE. Ele coloca os amps NAM em Raw, desliga o pós-EQ deles, suspende o filtro de entrada de 80 Hz e o EQ global e usa cortes de 45 Hz e 12 kHz nos gabinetes ativos. A mudança alcança as duas vias.

### Escolha a saída em NAM SETUP
Raw preserva o nível da captura antes do ganho manual. Normalized usa a informação de loudness do modelo. Calibrated depende dos dados de nível fornecidos com a captura. Confira a disponibilidade no painel e compare em volumes próximos.

### Calibre a interface
Informe o nível máximo em dBu que corresponde a 0 dBFS na entrada e no ganho físico em uso. Clique em APPLY. Se desconhecer essa especificação, mantenha CAL OFF. O pico indicado enquanto você toca não fornece esse valor.

> REFERENCE mantém os ganhos manuais, os IRs e outros efeitos. Desligue esses blocos se quiser avaliar apenas o amp. Revise a calibração ao trocar de canal, ganho ou pad físico.

## Gabinetes e IR ALIGN
O IR registra o som de uma caixa e a posição do microfone. Dois IRs podem soar bem separados e perder corpo na soma.

### Escolha um IR
Em Cab, carregue um WAV de resposta de impulso. Toque uma base com o EQ neutro. Ajuste o corte grave para controlar o excesso de peso e o agudo para reduzir aspereza. Salve o arquivo junto da pasta IRs ao transportar o preset.

### Prepare o par
Coloque Cab A e Cab B em vias opostas da mesma divisão, com um WAV em cada um. Centralize os panoramas, aproxime os níveis e abra IR ALIGN. A análise considera a polaridade manual já selecionada.

### Compare a correção
Alterne Preview e Original enquanto toca. A análise procura diferenças de até 5 ms em cada direção e pode recusar um par com sinal fraco ou ambíguo. Se a proposta tirar definição, mantenha o original.

### Confirme em mono
Abra o EQ global e escute com Mono Check. Volte ao estéreo antes de tocar ao vivo. Use Apply para aceitar o alinhamento e SAVE para gravar. Reset Align remove a correção. Reanalise depois de trocar um WAV ou o modo de corte.

> O alinhamento atua nos ramos antes da mistura. Se a via também tem modulação, faça uma segunda comparação com a modulação desligada.

## Equalização e estéreo
O Studio EQ acompanha o timbre. O equalizador global adapta o conjunto ao sistema de escuta, como fones ou PA.

### Studio EQ
Em + Add Block, escolha EQ e Studio EQ. Antes do drive, o bloco muda quais frequências saturam primeiro. Depois do gabinete, corrige o timbre pronto. Arraste os pontos ou selecione uma banda e digite o valor.

### Três maneiras de editar
Low/High Cut limita os extremos. O gráfico oferece dez bandas. O paramétrico permite escolher frequência, ganho e largura Q em seis bandas. Marcadores dourados controlam os cortes. Reset limpa as curvas e os cortes.

### Leia o espectro
A escala de ganho da curva fica à esquerda, em dB. A leitura do espectro de saída fica à direita, em dBFS. Faça cortes pequenos e confira por ouvido. Um pico no gráfico pode ser apenas a nota que você está tocando.

### Perfil de saída
Escolha PHONES ou PA/FOH. A largura vai de 0 a 200%, com 100% como referência. O controle continua ativo ao desligar as bandas. Se a correlação cair abaixo de zero e a soma perder corpo, reduza a largura e revise as vias paralelas.

> Mono Check muda a saída principal, inclusive o PA. Use na passagem de som. A transmissão CALL permanece independente e a escuta volta a estéreo ao fechar o painel.


## BPM e modulação
O andamento global pode vir da sua mão ou de um valor digitado. Cada delay e modulação decide se acompanha esse relógio.

### Defina o andamento
Clique no campo BPM, digite um valor entre 40 e 240 e confirme com Enter. Esc cancela. Para seguir a banda, pressione TAP ou a barra de espaço algumas vezes em pulsos regulares. Ative o metrônomo com M para conferir.

### Escolha entre livre e sincronizado
Marque a caixa BPM GLOBAL no bloco para usar figuras rítmicas. Desmarque para voltar aos milissegundos no delay ou à velocidade livre na modulação. Se o TAP não alterar um efeito, confira primeiro essa caixa.

### Movimento e largura
Stereo Chorus cria movimento por pequenas diferenças de afinação. MicroPitch abre o estéreo com desvios discretos. No Phaser, o deslocamento dos filtros produz uma varredura. Comece com Mix baixo e confira o corpo em mono.

### Dois tipos de tremolo
Optical Trem varia o volume. Harmonic Trem alterna regiões do espectro. Ajuste a profundidade com acordes sustentados. Em modo sincronizado, alterne semínima e colcheia para sentir como o pulso muda sem alterar o BPM.

> Em 120 BPM, uma semínima dura 500 ms. Uma colcheia dura 250 ms e uma colcheia pontuada, 375 ms. Use esses valores para comparar os modos livre e sincronizado.

## Oito delays
Escolha primeiro o desenho rítmico, depois a textura das repetições. Feedback controla a persistência e Mix define quanto eco entra na mistura.

### Digital e Analog BBD
Digital mantém o ataque evidente. Use em frases rápidas com poucos retornos. Analog BBD deixa as repetições mais escuras. Para abrir espaço para a nota nova, reduza os agudos dos ecos antes de baixar todo o Mix.

### Tape Echo e Multi Head
Tape Echo acrescenta a cor da fita. Multi Head cria um padrão de ecos em posições diferentes. Toque notas curtas com pausas, ajuste o tempo e só então aumente o Feedback. Ouça como o desenho ocupa os intervalos.

### Dual Stereo e Ping Pong
Dual Stereo aceita dois tempos livres ou duas figuras independentes. Teste colcheia pontuada em A e semínima em B. Ping Pong alterna as repetições entre canais. Verifique a largura com os dois lados ligados e depois em mono.

### Ducking e Reverse
Ducking reduz as repetições durante a execução e as revela nas pausas. Ajuste Release para controlar o retorno. Reverse inverte trechos de áudio e funciona bem com notas espaçadas. Nos modelos diferentes de Dual, a sincronia usa uma figura.

> Para uma base pontuada, comece com Digital, BPM global ligado, colcheia pontuada, Mix em 20% e Feedback em 30%. Toque colcheias retas e deixe os ecos completar a frase.

## Oito reverbs
Pré-delay separa a palhetada do começo da ambiência. Decay regula a duração. Mix e Ducking determinam o espaço que a cauda ocupa enquanto você toca.

### Tight Room e Spring
Tight Room aproxima a sensação de uma sala pequena. Use em bases secas. Spring traz o caráter de mola, evidente nas notas curtas. Teste com a guitarra limpa e deixe espaço entre os acordes para ouvir a resposta.

### Plate e Hall
Plate cria uma cauda densa que ajuda o solo a permanecer presente. Hall sugere um espaço maior. Se o ataque desaparecer, aumente o pré-delay antes de reduzir a duração. Se os acordes se misturarem, diminua o Decay.

### Cloud e Supernova
Cloud funciona como uma camada contínua atrás da guitarra. Suba a modulação aos poucos e corte o excesso de graves. Supernova produz uma ambiência ampla. Comece com Mix baixo e aumente até a cauda preencher a pausa entre duas frases.

### Shimmer e Codex
No Shimmer, as vozes nascem da cauda. Comece com Pitch A em +12 e A/B Blend baixo. Suba Regen para prolongar as harmonias e reduza Bright para suavizar os agudos. No Codex, use Bloom, Width e Drift para ajustar crescimento, largura e movimento.

> Para comparar Cloud e Codex, use uma cena por modelo com o mesmo acorde e volumes próximos. Julgue tanto o ataque quanto os segundos de silêncio depois da última nota.

## HEX Reverb
Abra Reverb → HEX → HEX +. Combine SPACE, PITCH, MOTION, TEXTURE e DYNAMICS.

### Escolha o ponto de partida
Chamber aproxima as reflexões, Halo abre o estéreo e Horizon cresce devagar. Original restaura os 44 knobs de abertura na versão ativa.

A e B começam iguais. Clique em B, ajuste as vozes e alterne A e B. COPY > B substitui B por A. Reabrir o mesmo bloco sem mudanças mantém a comparação. SAVE grava só a versão ativa.

### Desenhe o ataque
Size altera o tamanho do espaço. Density muda a contribuição das linhas secundárias. Diffusion espalha o ataque. Early controla o nível das primeiras reflexões. Para ouvi-las isoladas, zere Tail e teste com Mix em 100%.

### Modele a cauda
Tail Solo isola a cauda ao vivo. Ajuste Tail para o volume e Rise para o crescimento. PRE-DLY atrasa o efeito. Low decay e High decay regulam a duração dos graves e agudos. TONE amortece o brilho. Low Cut e High Cut filtram o efeito em Hz. Leve cada controle ao extremo marcado Off para desativar.

### Adicione vozes e salve
Em PITCH, escolha Octaves, Fifths ou Aurora. Cada voz tem intervalo de -12 a +24 semitons, Level, Pan, Brightness e Regen. PRE-DELAY, DECAY, MOD e MIX são comuns ao bloco. Mute Voices zera os dois níveis. Tail Solo e Wet Mono afetam a saída ao vivo até fechar o painel. Use SAVE para gravar.

> Em DYNAMICS, teste Breath para abrir espaço entre as notas e Bloom para suavizar a entrada da cauda. Infinite triplica o Decay. Use Freeze para manter o som.

## Ambient Engine
Abra AMBIENT. O painel reúne o nível de ambiência da cena, o controle dinâmico e a sustentação de um acorde.

### Ambience • por cena
Em 100%, os ajustes dos blocos passam integralmente. Desça a macro para reduzir a parte processada dos delays, reverbs e Infinite Freeze. Em zero, o efeito fica inaudível, mas a memória continua. O sinal direto depende do Mix de cada bloco.

### Smart Ducking • por sessão
Escolha Off ou redução máxima de 6, 12 ou 18 dB. O detector acompanha a guitarra limpa antes do gate, com ataque de 5 ms e recuperação de 220 ms. Em cada efeito ao vivo, prevalece a maior redução entre o controle local e o global.

### Leia os indicadores
Repeats mostra o maior pico dos ecos e Tail, o das caudas dos reverbs ao vivo, antes da soma das vias. Duck acompanha a redução global. Delay LFO indica a fase do primeiro delay processado. O movimento pode existir mesmo com pouca modulação audível.

### Faça uma transição
Salve a cena A com Ambience em 30% e a cena B em 100%. Em Scene Morph, ajuste a ida para três segundos. Toque um acorde em A e selecione B. Use o pedal de expressão se quiser controlar o percurso com o pé.

> Em série, o reverb recebe as repetições já ajustadas pela macro. Para uma mudança mais independente entre eco e sala, experimente caminhos paralelos.

## Freeze, PAD e spillover
O Freeze do reverb sustenta a cauda, o Infinite Freeze captura o áudio da cadeia e o PAD gera uma nota própria.

### F • Freeze do reverb
Deixe o reverb ativo e toque um acorde. Pressione F para sustentar a cauda do primeiro reverb. No controle do bloco, LATCH alterna o estado a cada clique e HOLD mantém o efeito durante a pressão. Solte antes de mudar a harmonia.

### G • Infinite Freeze
Espere a palhetada passar e pressione G. O motor repete os últimos 600 ms estéreo com 150 ms de sobreposição. Toque por cima ou mude de preset. O aviso FREEZE [G] indica que a captura continua. Pressione G de novo para liberar.

### PAD • base independente
Abra PAD e escolha uma das 12 tonalidades. Ajuste Level, Tone e Shimmer. Use para apoiar a introdução ou preencher uma troca de instrumento. Confira o tom da próxima música antes de deixar o PAD ligado.

### Trails • troca de preset
Ative Trails nos delays e reverbs no fim da cadeia de saída. Até quatro efeitos do último preset podem continuar por até 12 segundos, mantendo o tempo anterior. Um EQ no final interrompe essa seleção. Etapas paralelas entram inteiras ou ficam de fora.

> Com carga de áudio a partir de 70%, o spillover não começa. A partir de 82% ou com a proteção acionada, a cauda em curso termina com uma rampa curta.

## Bancos, presets e cenas
Organize o repertório por banco. Use um preset para definir a cadeia de uma música e oito cenas para variar o som entre as partes.

### Organize a biblioteca
Abra LIB e selecione o banco de trabalho. Para editar uma cópia, abra EDIT e escolha Salvar Patch Como. Use nomes que indiquem a música e a função. As teclas de 1 a 8 chamam os primeiros presets da lista atual.

### Grave uma cena
Ajuste os blocos e clique com o botão direito na cena de destino. Escolha Save Current Tone into Scene. Em Rename Scene & Pick Color, dê um nome curto e escolha uma cor. Finalize com SAVE no preset.

### Reaproveite uma parte
No mesmo menu, use Copy Scene na origem e Paste Copied Scene here no destino. Edite apenas o que muda, como o nível do delay no refrão. Use F1 a F8 para verificar cada parte antes de salvar.

### Recupere conteúdo de fábrica
Em LIB, Restore missing presets repõe arquivos ausentes sem sobrescrever os que já existem. Os bancos 01 - Worship e 02 - Gospel Groove têm proteção de exclusão por nome. Mantenha cópias externas dos bancos de autoria própria.

> SAVE atualiza a cena ativa. Para preparar outra cena sem perder a anterior, grave a primeira antes de mudar. Reverter o patch descarta as edições ainda não gravadas.

## Scene Morph e cadeados
O Morph liga duas cenas do mesmo preset. O cadeado permite manter um bloco específico enquanto o restante da configuração muda.

### Transição por tempo
Abra MORPH. A para H define o tempo ao subir o índice da cena. H para A controla a volta. Ajuste de 0 a 15 segundos por direção. Zero faz a troca imediata. Confirme com Apply e grave com SAVE.

### Transição por expressão
No mapa MIDI, atribua um CC contínuo a Scene Morph (Expression). Marque Control with expression pedal. Selecione o destino e mova o pedal do calcanhar à ponta. Para concluir, acione de novo a cena de destino. Sem CC mapeado valem os tempos.

### Durante o percurso
A barra no acionador da cena mostra o progresso. Se você mover um controle manualmente durante a passagem, ele assume o valor editado. Trocar de preset ou acessar o histórico encerra a transição.

### Mantenha um bloco
Use LOCK no editor ou o menu do botão direito. O bloco conserva os parâmetros e o bypass nas trocas compatíveis. O destino decide o roteamento e o BPM. Se faltar vaga ou houver conflito, o bloqueio fica suspenso. Use UNLOCK ou Unlock all blocks para liberar.

> SAVE grava os parâmetros que você está ouvindo. Os cadeados terminam ao fechar o aplicativo. Ao desbloquear, o som atual permanece até a próxima troca.

## Favoritos e comparação A/B
Um favorito reaproveita um ajuste de bloco. A comparação A/B mantém duas versões do preset inteiro enquanto você decide qual prefere.

### Copie um ajuste
Clique com o botão direito no bloco e escolha Copy settings. No destino compatível, use Paste settings. Para guardar o timbre, escolha Save favorite. O menu Favorites aparece quando há itens na família. Use Manage favorites para organizá-los.

### Escolha o padrão
Set default for new blocks aplica o ajuste ao inserir novos blocos. Load my default recupera o padrão manualmente. Current model default, quando disponível, guarda o ajuste do modelo selecionado. Reset settings restaura os controles do bloco.

### Compare versões
Abra EDIT A ou EDIT B. A e B partem do mesmo som. Pressione Ctrl+B para alternar e altere apenas um lado. Copy A to B ou Copy B to A substitui o destino. Restore original recupera a última gravação.

### Volte atrás
Ctrl+Z desfaz e Ctrl+Y refaz. Cada lado mantém até 32 passos das edições registradas. Para guardar ambos, use SAVE no primeiro, mude de lado e use Salvar Patch Como no segundo. Fechar ou carregar outro preset encerra a comparação.

> Favoritos de amp, OD e gabinete podem depender de arquivos externos. Se o app avisar que um arquivo mudou, confira se a captura ou o IR é realmente o mesmo antes de aplicar.


## Volume entre timbres
Compare usando a mesma guitarra, captador, posição de volume e frase. Evite mudar o Master entre as tomadas.

### Smart Level Match
Em MATCH, abra Smart Level Match. Meça a referência, carregue o preset de destino e repita o mesmo riff na segunda medição. Alterne Preview e Original. Se o ajuste funcionar com a banda, escolha Apply e depois SAVE.

### Interprete a medição
A estimativa compara energia estéreo ponderada durante três segundos de sinal útil. Variações de entrada acima de 6 dB pedem uma nova tomada. A referência pode ser usada em outros presets da sessão. O resultado é relativo e não equivale a uma medição LUFS.

### Auto Gain Match by Block
No mesmo menu, escolha o bloco na lista inferior. Desligue-o, espere as caudas terminarem e toque com Measure OFF. Ligue apenas esse bloco e repita com Measure ON. Ouça a prévia, aplique e grave. Reset trim zera o ajuste escolhido.

### Onde o ajuste atua
O ganho acompanha o estado do bloco e atua na saída conjunta da guitarra, inclusive nas vias paralelas. A soma das compensações com o ajuste do preset fica entre -12 e +6 dB. Depois de trocar a ordem dos efeitos, repita a medição.

> Se o objetivo do Solo Boost é ganhar destaque, nivele a base com ele desligado. Depois ligue o boost e confira a diferença com a banda tocando.

## MIDI e Assign Matrix
Use MIDI Learn para associar um controle físico a um alvo. A matriz permite que uma única ação mova vários parâmetros do preset.

### Aprenda um comando
Abra MIDI → Controladoras MIDI, escolha a entrada e clique em GUIADO. Pressione o footswitch indicado, escolha o destino e clique em SALVAR. Para expressão, percorra todo o curso do pedal. Use LEARN para editar um controle por vez. O perfil fica salvo por entrada.

### Programe o acionamento
Use um toque, toque duplo ou pressão longa quando a função permitir. Para escolher bancos e presets, confira Bank Select por CC 0 e CC 32 e a mensagem Program Change. Teste a primeira posição, pois controladoras podem exibir a numeração começando em 1.

### Crie uma regra
Em ASSIGN, escolha EXP PEDAL ou use LEARN CC e mova o pedal. Selecione CONT para CC contínuo. Escolha o destino, inclusive HEX 1 ou HEX 2. SET MIN e SET MAX copiam o valor atual do destino. A curva exponencial muda mais no final e a logarítmica no início.

### Monte um botão de solo
Use CTRL 1 como fonte de duas regras. Na primeira, ligue o Solo Boost. Na segunda, diminua o Mix do reverb com a faixa invertida. Teste a ida e a volta com Q. Grave com SAVE e confira novamente depois de recarregar o preset.

> Se um parâmetro mudar duas vezes por toque, verifique se o mesmo CC está no mapa global e na matriz. Teste uma atribuição por vez.

## Palco, celular e chamada
Prepare primeiro a monitoração da guitarra. Depois acrescente o metrônomo, o controle remoto ou a transmissão para uma chamada.

### Afinação e clique
Use T para abrir o afinador e confira o mute antes de afinar no palco. Pressione M para ligar ou desligar o clique. Em Metronome, escolha 4/4, 3/4, 6/8 ou 2/4 e ajuste subdivisão, som e volume. Confira o destino do clique antes de abrir o PA.

### Controle pelo celular
Conecte computador e celular à mesma rede local de confiança. Abra PHONE e leia o QR Code ou digite o endereço exibido no navegador. O computador executa o áudio. Use a tela do celular para controlar a sessão.

### Envie a guitarra com CALL
Com um cabo virtual instalado, escolha em Target Device o lado de reprodução, como CABLE Input. Na chamada, selecione o lado de gravação, como CABLE Output, como microfone. Mantenha a saída da reunião nos fones para evitar realimentação.

### Ajuste o retorno
Use Send Level para regular o envio e Call Mute para silenciá-lo. A opção + Mic acrescenta a entrada 1 à chamada. Auto-Switch Shared permite compartilhar o áudio com outros programas. Ao encerrar CALL, confira se o driver e o buffer voltaram ao ajuste esperado.

> Se o telefone não conectar, confira a rede, a porta exibida e a permissão do aplicativo na rede privada. Redes de convidados podem impedir a comunicação entre dispositivos.

## Desempenho e backup
Teste a música mais pesada do repertório antes da apresentação. Inclua mudanças rápidas de cena e preset durante uma cauda longa.

### Estalos ou atraso
Observe CPU e o estado da proteção. Experimente Balanced em vez de Ultra e aumente o buffer um passo. Se o atraso ficar grande, teste o driver ASIO da interface e reduza o buffer gradualmente. Verifique a taxa de amostragem após usar CALL.

### Sem áudio ou com som fino
Confira o canal de entrada, a saída, Master, mute do afinador e os medidores. Se houver sinal, teste um único amp e gabinete. Desligue o monitoramento direto. Se o problema surgir em paralelo, centralize as vias, compare em mono e revise a polaridade.

### Copie a pasta completa
Feche o aplicativo. Guarde Library, Presets, BlockFavorites, Models e IRs junto da pasta Settings, que inclui o catálogo capture_catalog.json, a sessão, o áudio e os mapas MIDI. Preserve as subpastas de Models e IRs para manter as referências dos presets. Copie também capturas e IRs usados fora dessas pastas.

### Restaure com conferência
Abra a cópia em uma pasta gravável. Selecione a interface do computador de destino, confira o canal e teste um preset com NAM e IR. Se faltar um arquivo, carregue o original e salve a referência atualizada. Verifique também os favoritos que usam esse arquivo.

> Antes de atualizar o EXE, guarde uma cópia da pasta que você já testou. O repositório do programa não substitui o backup da sua biblioteca pessoal.

## Atalhos e passagem de som
Use esta página como referência rápida. Os atalhos funcionam com o foco na janela principal e fora dos campos de texto.

### Navegação e edição
V alterna CHAIN e BOARD. Ctrl+Z desfaz, Ctrl+Y refaz e Ctrl+B alterna as versões de comparação. Em CHAIN, Ctrl+C copia e Ctrl+V cola ajustes entre blocos da mesma família. Esc encerra MIDI Learn, fecha o menu de busca ou cancela a digitação do BPM. Enter confirma o andamento digitado.

### Repertório e macros
1 a 8 escolhem os oito primeiros presets da lista atual. F1 a F8 chamam as cenas A a H dentro do preset. Q, W, E e R acionam CTRL 1, 2, 3 e 4, respectivamente. Confira o banco atual antes de usar as teclas numéricas.

### Tempo e sustentação
Espaço marca o TAP. M alterna o metrônomo e T chama o afinador. F sustenta o reverb. G captura ou solta o acorde do Infinite Freeze. Se uma nota continuar após a troca de preset, confira também o estado do PAD.

### Antes da primeira música
Confira a saída PA ou PHONES, desligue o Mono Check, teste o volume do solo e toque a transição mais exigente. Confirme o andamento, o estado dos cadeados e a cena inicial. Salve as alterações e volte ao primeiro preset do repertório.

> Para ensaiar a troca, sustente um acorde com G, selecione a próxima cena com F2 e solte com G. Ouça o que permanece durante a passagem e ajuste a macro Ambience.
