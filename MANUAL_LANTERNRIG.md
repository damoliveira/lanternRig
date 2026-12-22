# Manual Completo do LanternRig

Guia técnico e prático de **todos os módulos, parâmetros, modos, roteamentos, automações e recursos** do **LanternRig** — rig standalone de guitarra em C++20 / JUCE 8 para Windows 11, otimizado para latência ultrabaixa (ASIO / WASAPI Exclusive @ 48 kHz), Modern Worship, Gospel Groove e Fusion.

---

## 1. Visão Geral e Arquitetura de Áudio

### Fluxo de Sinal Completo (Padrão e Modular)

```mermaid
flowchart LR
    IN["Entrada Mono (IN 1 / IN 2)"] --> TRIM["Input Trim + DC Block"]
    TRIM --> TUN["Afinador YIN (Pre-Gate)"]
    TRIM --> HPF["HPF 80 Hz + Sidechain Limpo"]
    HPF --> CHAIN["Cadeia Modular Livre (ate 16 Estagios + Multi-Splits Paralelos)"]
    CHAIN --> MUTE["Tuner Mute Fade (12 ms)"]
    MUTE --> PAD["+ 12-Key Worship Pad Synth"]
    PAD --> GEQ["Global Output EQ (Phones / PA-FOH)"]
    GEQ --> REF["+ Metronomo"]
    REF --> MASTER["Master Volume -> Sanitizer NaN -> Brickwall Limiter -1.0 dBFS"]
    MASTER --> OUT["Saida Estereo (ASIO / WASAPI)"]
    MASTER --> CALL["Call Mode Stream (VB-Cable + Mic IN 1)"]
```

### Garantias de Tempo Real (Zero Cliques / Zero Travamentos)
- **Zero alocação de memória, zero mutexes e zero acesso a disco** na thread de áudio (`processBlock`).
- **True Smart-Sleep (0% CPU):** qualquer módulo em bypass ou removido da cadeia entra em repouso completo (`0% CPU`).
- **Auto-Sleep de Trails:** em `Delay` e `Reverb`, quando desligados com `Trails ON`, assim que a cauda cai abaixo de `-90 dBFS` por `500 ms`, o tank entra em sleep (`0% CPU`).
- **Proteção de Saída:** sanitizador bit-exato IEEE-754 de NaN/Inf + **Brickwall Safety Limiter fixo em `-1.0 dBFS`** no final da cadeia.
- **Prioridade MMCSS `"Pro Audio"` + `THREAD_PRIORITY_TIME_CRITICAL`** + build MSVC **Release AVX2 + LTCG**.

---

## 2. Interface Principal (Layout Unificado)

O LanternRig oferece **duas visões sincronizadas** (atalho **`V`** ou botões **`CHAIN` | `BOARD`** no topo):

| Visão | Para que serve |
| :--- | :--- |
| **`CHAIN` (Editor Modular + Amp Realista)** | Topo com cadeia visual de pedais e cabos curvos (séries + splits paralelos + drag-and-drop); centro com **cabeçote de estúdio realista** (AC30 / Fender / Marshall / Fusion / NAM) ou gabinete/pedal em destaque com knobs 3D. |
| **`BOARD` (Pedalboard All-In-One)** | Todos os 13 blocos simultâneos na tela em estilo **High-Bit Pixel Art (Lanterna Verde / HD-2D)** com válvulas animadas, medidores HP e acesso imediato a todos os knobs. |

### Barra Superior (Command Header + Stage Strip)
- **Esquerda:** Escudo Pixel Art + `LanternRig` + troca `CHAIN` / `BOARD`.
- **Centro:** Seletor de **Banco** (`01 - Worship`, `02 - Gospel Groove`, etc.), setas `<` / `>`, seletor de **Patch**, **`SAVE`** (`SAVE*` indica alterações não salvas) e **`LIB`** (Gerenciador de Bancos e Patches).
- **Direita:** Medidores `IN` / `OUT`, LED **`CLIP!`** (clique para limpar), LED **`LIM`** (acende quando o limiter de `-1.0 dBFS` atua), botão **`CPU`** (abre a Telemetria/Qualidade), badge **`LAT`** (latência total = Driver + DSP; passe o mouse para ver o detalhamento) e **`Audio`** (configuração ASIO / WASAPI + botão `Open ASIO Control Panel`).
- **Segunda Barra (Stage Strip):**
  - Badge do driver (`ASIO | 64 smp | 48.0 kHz`)
  - **`PAD: OFF`** (Sintetizador de Worship Pad em 12 tons)
  - **`Metronome`** (Configurações do metrônomo)
  - **`PA/FOH` + `EQ`** (Perfil e Console de EQ Global de saída)
  - **`ASSIGN`** (Matriz de Assign estilo Boss GT-1000)
  - **`MIDI / +`** (Menu unificado: `MIDI Learn`, `Mapa MIDI CC`, `Phone Wi-Fi Remote :8080`, `Salvar Como`, `Reverter`, `Biblioteca`)
  - **`CALL`** (Modo Chamada para Discord / Google Meet via VB-Cable)
  - **`SOLO 0.0 dB`** (indicador do Clean Solo Boost) e **`A` / `A+` / `A++`** (Zoom de fonte para leitura a 1 metro).

### Dock Inferior Unificado (Fixo em `CHAIN` e `BOARD`)
- **Abas à esquerda (`CENAS` | `CTRL`):**
  - **`CENAS`:** 8 footswitches quadrados **`A`..`H`** (`F1`–`F8`) com troca sem corte (`0 ms`, preserva caudas de Delay e Reverb). **Clique direito** em qualquer cena abre menu: *Salvar estado atual na cena*, *Renomear/Cor*, *Copiar cena*, *Colar cena*.
  - **`CTRL`:** mostra **`Q` (CTRL 1)**, **`W` (CTRL 2)**, **`E` (CTRL 3)**, **`R` (CTRL 4)**, **`M` (CLICK)** e **`ASSIGN`**.
- **Tempo manual** — Clique no número abaixo de `TAP` ou no BPM do metrônomo. Digite de 40 a 240 BPM. `Enter` confirma e `Esc` cancela.
- **`TAP`** — Clique no círculo para marcar o tempo. Segure por 450 ms para alternar o afinador ou clique com o botão direito para abrir o menu de BPM.
- **Tile `AFINADOR`:** Clique na nota/agulha = liga/desliga o afinador cromático YIN; mini-pill **`MUTE`** silencia a guitarra ao afinar (mantendo Pads e metrônomo tocando!); mini-pill **`440`** alterna a referência (`440` / `432` / `442 Hz`).

---

## 3. Cadeia Modular Livre (`CHAIN` View) e Pool de Efeitos

Na visão **`CHAIN`**, a cadeia não é fixa — você pode **reordenar, adicionar, remover e criar múltiplos splits paralelos** (até **16 estágios**, com crossfade sem clique de 15 ms ao alterar a topologia):

- **Pool pré-alocado (0% CPU quando fora da cadeia):**
  - `Gate`, `Parallel Comp`, `POG`, `Whammy`, `Wah / Env`
  - `TS8 / TS9`, `BB Preamp`, `Solo Boost`
  - **`Amp A` + `Amp B`** (Dual Amp independente!)
  - **`Cab A` e `Cab B`** (um IR por bloco)
  - **`Mod 1` + `Mod 2`** (ex.: Chorus em paralelo com Phaser!)
  - **`Delay 1` + `Delay 2`** (dois delays independentes!)
  - **`Reverb 1` + `Reverb 2`** (dois reverbs independentes!)
- **Interações no Canvas Visual:**
  - **Arrastar bloco** sobre a linha: reordena em série.
  - **Arrastar bloco acima/abaixo de outro bloco** (`DROP FOR PARALLEL`): cria um split paralelo instantâneo.
  - **Passar o mouse nos cabos (`+`)**: insere qualquer módulo disponível exatamente naquele ponto.
  - **Clicar no ponto de junção (Merge Dot)**: abre o **Mixer Paralelo** daquele split específico.
  - Use **+ Add Block** e **Split** para montar dois caminhos manualmente. **Multi-Split** e **Series** aplicam configurações predefinidas à cadeia.

### Parâmetros do Mixer Paralelo (Merge Junction — por Split)
| Parâmetro | Faixa | O que faz |
| :--- | :--- | :--- |
| **`A/B BLEND`** | `0%` a `100%` | Balanço equal-power entre o trilho superior (A) e o inferior (B). `50%` = mistura igual. |
| **`TOP PAN`** | `-100%` (L) a `+100%` (R) | Posicionamento estéreo do trilho superior. |
| **`BOT PAN`** | `-100%` (L) a `+100%` (R) | Posicionamento estéreo do trilho inferior. |
| **`TOP LVL`** | `-24.0` a `+12.0 dB` | Ganho independente do trilho superior. |
| **`BOT LVL`** | `-24.0` a `+12.0 dB` | Ganho independente do trilho inferior. |
| **`Phase Invert Bottom (Ø)`** | `ON / OFF` | Inverte a fase em 180° do trilho inferior para corrigir cancelamento de fase entre amps/efeitos paralelos. |

---

## 4. Todos os Módulos DSP e Parâmetros (Detalhado)

### 4.1 Input & Smart Noise Gate (Otimizado para Teyun Q12)
O detector do Gate (e do Ducking de Delay/Reverb) lê o sinal **limpo da guitarra (Clean DI) logo após o HPF**, antes de drives e amps — assim o gate fecha com precisão mesmo com alto ganho.

| Parâmetro | Opções / Faixa | Padrão | Significado |
| :--- | :--- | :--- | :--- |
| **`IN 1` / `IN 2`** | Canal `1` ou `2` | `IN 1` | Seleciona qual entrada mono da interface recebe a guitarra (na Teyun Q12, normalmente `IN 2` Hi-Z). |
| **`TRIM` (Input Gain)** | `-12.0` a `+24.0 dB` | `0.0 dB` | Compensa nível de captadores fracos (single-coils) ou quentes (humbuckers) antes de toda a cadeia. |
| **`80HZ` (HPF)** | `ON / OFF` | `ON` | Filtro passa-altas Butterworth de 2ª ordem em 80 Hz; remove graves embolados, ruído de rede e vibração de palco. |
| **`GATE`** | `ON / OFF` | `ON` | Liga/desliga o Smart Noise Gate (crossfade sem clique). |
| **`THRESH`** | `-80.0` a `-10.0 dB` | `-52.0 dB` | Limiar abaixo do qual o gate fecha. Mais alto = corta mais ruído (cuidado para não matar o sustain). |
| **`HOLD`** | `0` a `500 ms` | `60 ms` | Tempo que o gate permanece aberto após o sinal cair abaixo do threshold antes de começar a fechar. |
| **`RELEASE`** | `10` a `1000 ms` | `160 ms` | Velocidade com que o gate fecha (curto para funk/staccato; mais longo para cleans/worship). |
| **`GATE GR`** | Medidor `0` a `-80 dB` | — | Mostra em tempo real quantos dB de redução de ruído o gate está aplicando. |

---

### 4.2 Multi-Topology Studio & Stompbox Compressor (4 Topologias)
Compressor paralelo calibrado especificamente para sinal de guitarra (`-36 dBFS` a `-6 dBFS`), com **Sidechain HPF interno em 90 Hz** (evita que a corda Mi grave embole ou bombee o detector), **Auto-Makeup inteligente**, **Soft-Clipper transparente em `-1.0 dBFS`** e **4 topologias analógicas distintas**:

| Topologia (`TYPE`) | Circuito Inspirado | Característica |
| :--- | :--- | :--- |
| **`DYNA / OTA`** | Ross / MXR Dyna Comp | Detector OTA rápido (`0.2–28 ms`), release não-linear com bloom de sustain, saturação sutil de harmônicos pares e *snap/squish* clássico. |
| **`OPTICAL`** | Diamond / LA-2A | Release program-dependent de 2 estágios (recuperação inicial rápida + memória lenta para acordes), soft-knee amplo (`10 dB`) e agudos sedosos. |
| **`1176 FET`** | Origin Cali76 / Urei 1176 | Ataque ultrarrápido (`0.05–12 ms`), ratio progressivo `4:1 → 8:1 → 12:1 → 20:1 (All-Button)`, presença nos médios (`1.6 kHz`) e saturação Classe-A. |
| **`VCA STUDIO`** | Keeley Plus / DBX 160 | Detector híbrido RMS + Peak de alta precisão, transparência linear e controle firme de graves. |

| Parâmetro | Faixa | Padrão | Significado |
| :--- | :--- | :--- | :--- |
| **`ON`** | `ON / OFF` | `OFF` | Liga/desliga com crossfade sem clique (`0% CPU` em bypass). |
| **`TYPE`** | `DYNA/OTA` \| `OPTICAL` \| `1176 FET` \| `VCA STUDIO` | `DYNA / OTA` | Seleciona o circuito detector, curva de knee, release e saturação. |
| **`SUST / COMP`** | `0%` a `100%` | `45%` | Threshold agressivo para guitarra (`-12 dB` a `-44 dB`) + ratio dinâmico por topologia. |
| **`ATK` (Attack)** | `0.1` a `80.0 ms` | `15.0 ms` | Escalado por topologia: de clamp instantâneo (funk/lead) até estalo percussivo (country). |
| **`REL` & `AUTO`** | `30` a `800 ms` + `AUTO` | `140 ms` / `ON` | Release manual ou adaptativo dependente do programa (memória LA-2A / bloom OTA). |
| **`TONE`** | `-6.0` a `+6.0 dB` | `0.0 dB` | EQ Tilt de estúdio (`420 Hz / 1.8 kHz`). |
| **`BLEND`** | `0%` a `100%` | `65%` | Compressão paralela New York (mantém ataque natural da palheta + sustain pesado por baixo). |
| **`LVL` (Level)** | `-12.0` a `+18.0 dB` | `0.0 dB` | Volume de saída combinado com Auto-Makeup e soft-clipper em `-1.0 dBFS`. |
| **`COMP GR`** | Medidor `0` a `-20 dB` | — | Redução de ganho em tempo real (visível na barra do `BOARD` e no cabeçalho do `CHAIN`). |

---

### 4.3 POG (Polyphonic Octave Generator — Worship Edition)
O **Dry** permanece direto. O POG acompanha os harmônicos da guitarra, com janelas maiores para os graves e menores para os agudos. Em 48 kHz, a latência nominal das vozes geradas é de 36 ms nos graves e 20 ms nos agudos. Balanced reduz a quantidade de harmônicos simultâneos.

| Controle | Uso |
| --- | --- |
| DRY | Nível da guitarra original. |
| −2 e −1 | Duas e uma oitavas abaixo. Comece com −2 entre 5 e 10% para reforçar o grave. |
| +1 e +2 | Uma e duas oitavas acima. |
| TONE | Ajusta o brilho das oitavas entre 800 e 14000 Hz. |
| DETUNE | De 0 a 15 cents. Sobe +1 e desce +2 na mesma medida. Use zero para oitavas justas. |
| SWELL | Ataque de 0 a 800 ms. WET mantém a palhetada do Dry. ALL aplica o envelope também à guitarra original. |

Na Chain, selecione o POG e escolha **12 Strings**, **Oct Bass**, **Organ** ou **Cathedral**. Os botões alteram somente os parâmetros do POG e preservam o bypass. Salve a cena ou o patch para guardar seu ajuste.

---

### 4.4 Whammy (Pitch Bend Polifônico + MIDI Expression)
Com **Smart Heel-Bypass**: mesmo ligado (`ON`), quando o `Treadle` está em **`0%` (`+0.0 ST`)**, o áudio passa direto em **`0.0 ms` / `0% CPU`**. Ao mover o pedal, entra sem clique em `13.3 ms` (Ultra) ou `10.7 ms` (Balanced).

| Parâmetro | Opções / Faixa | Padrão | Significado |
| :--- | :--- | :--- | :--- |
| **`ON`** | `ON / OFF` | `OFF` | Liga/desliga com bypass de latência zero. |
| **Modo** | `+1 Oct` (`+12 st`) \| `+2 Oct` (`+24 st`) \| `-1 Oct` (`-12 st`) \| `+5th` (`+7 st`) \| `Dive Bomb` (`-24 st`) | `+1 Oct` | Intervalo máximo atingido quando o Treadle chega a `100%`. |
| **`Treadle`** | `0%` a `100%` | `0%` | Posição contínua do pedal (controlável por slider, scroll do mouse, MIDI CC ou Assign Matrix). |
| **`MIX`** | `0%` a `100%` | `100%` | `100%` = Whammy clássico; `30–50%` = Harmonizer paralelo (ex.: com modo `+5th` ou `+1 Oct`). |
| **`LEARN` / `CLR`** | CC `0–127` / `NONE` | `CC 11` | Aprendizado direto de pedal de expressão MIDI dedicado ao Whammy. |

---

### 4.5 Wah / Auto-Wah Envelope Filter (Pré-Drive)
Filtro SVF ressonante com saturação analógica de indutor. No modo `Auto-Wah`, o detector lê o **sinal limpo pré-compressor**, preservando a sensibilidade da palhetada mesmo com compressor ligado!

| Parâmetro | Opções / Faixa | Padrão | Significado |
| :--- | :--- | :--- | :--- |
| **`ON`** | `ON / OFF` | `OFF` | Liga/desliga o Wah. |
| **Modo** | `Auto-Wah` \| `Manual Wah` | `Auto-Wah` | `Auto-Wah` abre pela dinâmica da palhetada; `Manual Wah` segue o knob/pedal `Position`. |
| **`Voice`** | `Cry Classic` \| `Vox Vocal` \| `Funk Envelope` | `Cry Classic` | Curva de ressonância e faixa vocal do indutor. |
| **`UP` / `DOWN`** *(Auto-Wah)* | `UP` ou `DOWN` | `UP` | `UP` = quack funk clássico (abre para agudos); `DOWN` = varredura synth/vocal invertida. |
| **`AUTO-ENG`** *(Manual Wah)* | `ON / OFF` | `OFF` | Estilo Helix/Fractal: mover o pedal de expressão acima de `5%` liga o Wah sozinho; estacionar no calcanhar (`< 4%` por `400 ms`) desliga sem clique. |
| **`POS` (Position)** | `0%` (~320 Hz) a `100%` (~2.2 kHz) | `50%` | Varredura manual calcanhar -> ponta (também animada ao vivo no modo Auto-Wah). |
| **`SENS`** | `0%` a `100%` | `55%` | Sensibilidade do disparo do Auto-Wah (para captadores baixos ou quentes). |
| **`Q` (Resonance)** | `0%` a `100%` | `55%` | Largura/pico do filtro (baixo = vocal suave; alto = quack funk agressivo). |
| **`RNG` (Range)** | `0%` a `100%` | `65%` | Teto máximo de frequência da abertura do filtro. |
| **`MIX`** | `0%` a `100%` | `85%` | Mistura paralela com o sinal limpo para manter peso nos graves. |

---

### 4.6 Pool Unificado `OD` (Overdrive) — `OD 1` e `OD 2` (Oversampling 4x IIR)
Unifica **`BB Preamp`** e **`TS8`** em uma única categoria **`OD (Overdrive)`** com **2 instâncias independentes (`OD 1` e `OD 2`)** pré-alocadas (`0% CPU` em sleep quando desligadas/fora da cadeia). Cada slot permite escolher o circuito (`TS8` ou `BB`) diretamente no Inspector, e quando adjacentes compartilham um único estágio de oversampling 4x/2x IIR (zero aliasing entre pedais).

- **Cadeia padrão de fábrica:** **`OD 1 (BB)` → `OD 2 (TS8)` → `AMP`** (BB de estágio 1–2 empurrando o TS8 limpo para saturar o amp com foco de médios!).

#### `OD 1` — Modelo Padrão: `BB` (Xotic BB Preamp Voiced)
| Parâmetro | Faixa | Padrão | Significado |
| :--- | :--- | :--- | :--- |
| **`GAIN`** | `0%` a `100%` | `50%` | `0%` = clean boost transparente; `50%` = breakup quente estágio 1–2 sensível ao toque (limpa no volume da guitarra); compensação interna de ganho para não disparar o volume. |
| **`VOL`** | `0%` a `100%` | `55%` | `50%` = unity real (`0 dB`), `55%` = `+1.2 dB` empurrando suavemente o próximo estágio (`TS8`), até `+12 dB` em `100%`. |
| **`BASS`** | `-15.0` a `+15.0 dB` | `+0.5 dB` | Shelf ativo Baxandall em ~110 Hz (corpo cheio sem embolar). |
| **`TREB`** | `-15.0` a `+15.0 dB` | `+1.5 dB` | Shelf ativo Baxandall em ~2.8 kHz (ataque articulado e definição de notas). |

#### `OD 2` — Modelo Padrão: `TS8` (Ibanez TS808 Clean Amp Pusher)
| Parâmetro | Faixa | Padrão | Significado |
| :--- | :--- | :--- | :--- |
| **`DRIVE`** | `0%` a `100%` | `0%` | Em `0%` opera limpo (sem saturação artificial) com HPF suave em `110 Hz` e foco de médios em `720 Hz` (mid-boost autêntico). |
| **`TONE`** | `0%` a `100%` | `50%` | Varredura autêntica `900 Hz` (`0%`) → `~2225 Hz` (`50%` neutro/definido) → `5500 Hz` (`100%`) + tilt suave `±3 dB`. |
| **`LEVEL`** | `0%` a `100%` | `100%` | `50%` = unity (`0 dB`), `100%` = `+8.5 dB` de boost musical real de TS808 para empurrar o amplificador/NAM sem estourar o headroom. |

---

### 4.7 Seção de Amplificadores — `Amp A` e `Amp B` (Dual Amp Independente)
Tanto `Amp A` quanto `Amp B` (que dorme em `0% CPU` quando não usado) oferecem **5 modos** com troca sem clique:

| Modo | Descrição / Característica Sonora |
| :--- | :--- |
| **`NAM` (Neural Amp Modeler)** | Carrega arquivos reais `.nam` (WaveNet / LSTM / ConvNet / Feather / Standard) da pasta `Models/` ou de qualquer pasta, com carregamento assíncrono em background (zero travamento de áudio) e reamostragem automática caso o `.nam` não seja 48 kHz. |
| **`AC30` (Vox AC30 Top Boost)** | DSP 4x oversampled com múltiplos estágios valvulados, chime britânico brilhante, edge-of-breakup clássico worship e controle **Tone Cut** (corta agudos no power amp). |
| **`Fender` (Blackface Deluxe/Twin)** | Clean cristalino com headroom largo, médios levemente cavados, chave **`Bright`** e breakup quente de válvulas 6L6/6V6. |
| **`Marshall` (Plexi / JTM)** | Crunch britânico encorpado, médios agressivos, power-stage punchy com controle **`Presence`**. |
| **`Fusion` (Boutique Dumble / ODS)** | Timbre líquido e cantado para gospel fusion e solos; possui chave **`Jazz / Rock`** (voicing do tone stack) e **`PAB` (Preamp Boost, +4.5 dB vocal lift)**. |

#### Controles no Modo `NAM`
| Parâmetro | Faixa / Opções | Padrão | Significado |
| :--- | :--- | :--- | :--- |
| **Seletor `.nam` / `LOAD` / `REF`** | Arquivos `.nam` em `Models/` | — | Escolhe ou carrega qualquer captura `.nam` em background. |
| **`REFERENCE`** | Ligado ou desligado | Desligado | Compara o preset com uma configuração de referência comum aos dois amps NAM. |
| **`NAM SETUP`** | Raw, Normalized, Calibrated | Conforme o preset | Mostra a taxa, o tipo de captura, os picos de entrada e saída e a calibração. |
| **`IN`** | `-18.0` a `+18.0 dB` | `0.0 dB` | Ganho de entrada antes da rede neural (aumentar = mais saturação no `.nam`). |
| **`OUT`** | `-24.0` a `+24.0 dB` | `0.0 dB` | Volume de saída pós-rede neural. |
| **`EQ` (Post-NAM 3-Band)** | `ON / OFF` + `BASS`, `MID`, `TREBLE` (`-12` a `+12 dB`) | `OFF` / `0 dB` | Equalizador rápido de 3 bandas pós-NAM para ajustes de palco sem trocar captura. |

#### Comparar o som da captura

Na tela **CHAIN**, selecione um amplificador NAM com uma captura carregada. Comece com o volume de monitoração baixo. Toque a mesma frase alternando **REFERENCE** e compare em volumes percebidos semelhantes.

Com pelo menos um amp NAM ativo, **REFERENCE** suspende o filtro de entrada de 80 Hz e o EQ global, usa cortes de 45 Hz e 12 kHz nos gabinetes ativos e coloca os amps NAM em **Raw** com o pós-EQ desligado. O bloqueador de DC continua ativo. A escolha afeta o preset inteiro, inclusive os caminhos paralelos. Os ganhos manuais, a calibração de entrada, os IRs e os demais efeitos continuam valendo. Desligue **REFERENCE** para recuperar as regulagens anteriores. Salve o preset para lembrar a escolha.

Em **NAM SETUP**, com **REFERENCE** desligado, escolha a saída de cada amp.

- **Raw** mantém o nível da captura antes do ganho manual de saída.
- **Normalized** usa o loudness informado pelo autor, com alvo de -18 dB e ajuste limitado a ±18 dB.
- **Calibrated** usa o nível de retorno da captura e a referência da interface. Sem dados suficientes, a saída permanece em **Raw**.

#### Calibrar a entrada

Em **NAM SETUP**, informe em dBu o nível máximo da entrada de instrumento que corresponde a 0 dBFS no ajuste de ganho utilizado. Clique em **APPLY**. Se desconhecer esse valor, mantenha **CAL OFF**. A leitura em dBFS do medidor enquanto você toca é diferente dessa especificação.

A calibração fica salva por driver, dispositivo e canal de entrada, fora dos presets. Confira o valor se mudar o ganho físico, o pad ou o hardware associado ao mesmo driver. **OFF** remove a calibração dessa entrada. A compensação de entrada depende do nível de envio gravado no modelo. Nos pedais NAM com nível de retorno disponível, o sinal volta à referência da interface antes de seguir para o próximo bloco. Cada compensação é limitada a ±36 dB.

#### Controles nos Modos DSP (`AC30` / `Fender` / `Marshall` / `Fusion`)
| Parâmetro | Faixa | Padrão | Significado |
| :--- | :--- | :--- | :--- |
| **`GAIN`** | `0%` a `100%` | `42%` | Drive do pré-amplificador valvulado. |
| **`BASS` / `MID` / `TREBLE`** | `0%` a `100%` | `52 / 55 / 58%` | Tone stack modelado por circuito específico de cada amplificador (`MID` oculto no AC30 Top Boost, onde o circuito real só tem Bass/Treble/Cut). |
| **`CUT` / `PRES`** | `0%` a `100%` | `35%` | No `AC30`: **Tone Cut** (mais alto = mais doce/escuro). No `Marshall` e `Fusion`: **Presence** (mais alto = mais ataque/presença no power amp). |
| **`MASTER`** | `0%` a `100%` | `65%` | Volume e compressão/sag do estágio de potência. |
| **Chaves especiais** | `Bright` (Fender), `Jazz/Rock` e `PAB` (Fusion) | `ON / Rock / ON` | Voicings autênticos do hardware original. |

---

### 4.8 Gabinetes na Chain

Cada bloco usa **um IR** ou a caixa interna 2x12. Na Board você edita o Cab A. Na Chain clique no próprio Cab A ou Cab B para escolher o WAV, ajustar o volume e os cortes. Um arquivo selecionado para B só toca se o bloco B estiver na Chain.

Para combinar dois amps ou dois IRs, use **Split** e coloque os blocos em caminhos separados. Ajuste o balanço, o panorama, o nível e a fase em Merge. Excluir um amp mantém os demais blocos. Patches antigos que misturavam dois IRs dentro de um Cab passam a usar apenas o IR do bloco. Para ouvir o segundo, adicione o Cab B.

**Full Rig** — Quando o NAM ativo declara `gear_type: amp_cab`, o Cab seguinte no mesmo caminho entra em bypass automático. O botão indica FULL RIG ou AUTO. Ao voltar para um modelo só de amp, o ajuste manual de bypass volta a valer. Sem identificação de tipo, nomes com “Full Rig” também são reconhecidos. Para outras capturas sem identificação, desligue o Cab manualmente.

Em uma combinação de Full Rig e amp sem caixa, coloque o Cab **antes do Merge**, no caminho do amp sem caixa. Um Cab comum depois do Merge processa a soma quando apenas uma das duas vias é Full Rig.

| Parâmetro | Faixa | Padrão | Uso |
| --- | --- | --- | --- |
| **CAB ON** | ON / OFF | ON | Ativa o bloco selecionado. |
| **LO CUT** | 20 a 250 Hz | 80 Hz | Corte de graves. |
| **HI CUT** | 3000 a 18000 Hz | 8500 Hz | Corte de agudos. |
| **CAB LVL** | −12 a +12 dB | +12 dB | Nível independente por bloco. |
| **`Full IR`** | `45ms Trim` / `Full` | `45ms Trim` | `45ms Trim` mantém 99,9% do timbre com CPU mínima; `Full` carrega caudas longas de sala do arquivo `.wav`. |

---

### 4.9 Clean Solo Boost (Pós-Cab / Pré-Ambiência)
| Parâmetro | Faixa | Padrão | Significado |
| :--- | :--- | :--- | :--- |
| **`SOLO BOOST`** | `0.0` a `+6.0 dB` | `0.0 dB` | Levanta o volume do solo limpo **após o amp/cab** (não altera a distorção, apenas destaca na mix e alimenta Delay/Reverb). Ideal para acionar via **`CTRL 1 (SOLO)`** ou cena de Solo! |

---

### 4.10 Stereo Modulation (`Mod 1` e `Mod 2`)
True Stereo com 5 algoritmos clássicos. Com `Mod 2` na cadeia (`CHAIN`), você pode combinar dois ao mesmo tempo (ex.: Chorus em paralelo com Phaser!).

| Modo | Característica Sonora |
| :--- | :--- |
| **`Chorus`** | Chorus estéreo estilo Boss CE-2/Dimension, quente e espaçoso. |
| **`Harm Trem`** | Tremolo Harmônico com crossover Linkwitz-Riley em 800 Hz (graves e agudos modulam 180° fora de fase — movimento tridimensional estilo Fender Brownface/Strymon Flint). |
| **`Opt Trem`** | Tremolo Óptico clássico de fotocélula com curva assimétrica suave. |
| **`MicroPitch`** | Detune estéreo estilo **Eventide H3000** (Esquerda levemente abaixo em cents, Direita levemente acima + micro-spread — engorda solos fusion e cleans sem parecer chorus!). |
| **`Phaser`** | Phaser estéreo analógico de 4 estágios all-pass com feedback ressonante. |

| Parâmetro | Faixa / Opções | Padrão | Significado |
| :--- | :--- | :--- | :--- |
| **`FREE` / `SYNC`** | `Hz` livre ou sincronizado ao `BPM` | `FREE` | No modo `SYNC`, escolhe subdivisão: `1/2`, `1/4`, `1/8`, `.1/8`, `1/16`. |
| **`RATE`** | `0.15` a `8.00 Hz` | `0.65 Hz` | Velocidade da modulação (no `MicroPitch`, controla o spread estéreo). |
| **`DEPTH`** | `0%` a `100%` | `55%` | Profundidade da modulação (no `MicroPitch`, controla o detune de `±2` a `±25 cents`). |
| **`TONE / RES`** | `0%` a `100%` | `60%` | Brilho do sinal wet (ou ressonância/feedback no modo `Phaser`). |
| **`MIX`** | `0%` a `100%` | `50%` | Mistura entre sinal limpo e modulado. |

---

### 4.11 Stereo Delay (`Delay 1` e `Delay 2` — 8 Modelos + Modulação Estéreo `0–100%`)
Delay estéreo verdadeiro com linhas fracionárias Lagrange de 3ª ordem (até 5 s por canal), LFO estéreo em quadratura ajustável (`MOD 0%` = 100% pitch-locked; `>0%` = movimento estéreo/chorus/tape orgânico), curva de mix estilo Strymon, **Dynamic Ducking** no DI limpo e **8 modelos clássicos**:

| Modo (`TYPE`) | Característica |
| :--- | :--- |
| **`Dual Stereo`** *(Padrão)* | Duas linhas estéreo independentes (`A` na Esquerda + `B` na Direita) com padrão assinatura **`1/8` + `2/3`** e largura ajustável via `SPREAD`. |
| **`Digital`** | Estúdio 2290 transparente e cristalino, com `LO CUT`/`HI CUT` cirúrgicos e chorus estéreo opcional via `MOD`. |
| **`Analog BBD`** | Estilo BOSS DM-2: escurecimento progressivo (~2.85 kHz), saturação suave e modulação quente BBD via `MOD`. |
| **`Tape Echo`** | Estilo EP-3 / RE-201: saturação de pré de fita, corte firme em 120 Hz, calor nos médio-agudos e wow+flutter orgânico ajustável via `MOD`. |
| **`Multi-Head`** | Estilo Binson Echorec: 4 cabeças rítmicas (`0.25x`, `0.50x`, `0.75x`, `1.00x`) panoramizadas em estéreo. |
| **`Ping-Pong`** | As repetições alternam entre esquerda e direita com um tempo comum. |
| **`Ducking`** | Delay dinâmico de estúdio com ducking extra-responsivo: sai da frente durante frases rápidas e abre nas pausas. |
| **`Reverse`** | Eco reverso com janelas Hann em crossfade duplo, sincronizado ao tempo. |

| Parâmetro | Faixa / Opções | Padrão | Significado |
| :--- | :--- | :--- | :--- |
| **`TAP SYNC`** | Ligado ou desligado | Por preset | Cada delay pode seguir o BPM global ou usar milissegundos livres. |
| **`TIME`** | 20–2000 ms | Por preset | Com TAP SYNC desligado, ajuste o tempo livre. Dual Stereo oferece TIME A e TIME B. |
| **`SUBDIV`** | 16 opções | Por preset | Com TAP SYNC ligado, escolha uma figura rítmica. Dual Stereo oferece SUBDIV A e SUBDIV B. |
| **`FDBK`** | `0%` a `95%` | `42%` | Quantidade de repetições com proteção anti-runaway. |
| **`MIX`** | `0%` a `100%` | `30%` | Nível das repetições (`0–50%` = Dry unity; `50–100%` = até Kill-Dry). |
| **`MOD`** | `0%` a `100%` | `28%` | Modulação estéreo em quadratura (`0%` = 100% pitch-locked; `>0%` = chorus/BBD/wow+flutter musical). |
| **`SPREAD`** | `0%` a `100%` | `85%` | Largura estéreo entre Linha A (L) e Linha B (R) (`0%` mono centralizado → `100%` estéreo amplo). |
| **`LO CUT` / `HI CUT`** | `40–600 Hz` / `1500–16000 Hz` | `140 Hz` / `5500 Hz` | Filtros dentro do loop de feedback. |
| **`DUCK` & `REL`** | `0%–100%` / `50–400 ms` | `0%` / `180 ms` | Dynamic Ducking no DI limpo disponível em todos os 8 modelos. |
| **`TRAILS`** | `ON / OFF` | `ON` | Preserva o decaimento das caudas ao desligar (`0% CPU` Auto-Sleep após 500 ms abaixo de -90 dBFS). |

---

### 4.12 Worship Stereo Reverb (`Reverb 1` e `Reverb 2` — 6 Espaços + Modulação FDN `0–100%`)
Motor de reverb worship combinando **Tank Mecânico Dual-Spring**, matriz **FDN 8-Canais Walsh-Hadamard** com **8 LFOs independentes em fases espalhadas** (`MOD 0%` = tank estático; `>0%` = profundidade viva estilo BigSky/Lexicon), difusores em cascata, curva Strymon, Dynamic Ducking, Trails Auto-Sleep e **Freeze / Infinite Pad**!

| Modo (`TYPE`) | Característica |
| :--- | :--- |
| **`Spring`** | **Tank Mecânico Dual-Spring:** HPF de entrada em `150 Hz` (zero lama na corda Mi), 6 estágios de dispersão allpass por mola para *chirp/boing* autêntico, damping progressivo e controle **`DRIP`** sem ressonância metálica áspera. |
| **`Cloud`** | Colchão ambiente worship ultra-denso (difusão alta, controle de médio-graves em 135 Hz e agudos sedosos até 20 s). |
| **`Shimmer`** | Oitava superior (`+12 st`) filtrada em `250 Hz – 5.2 kHz` com saturação suave e controle independente **`SHIM`**. |
| **`Plate`** | Estilo Lexicon/EMT: difusão metálica rápida e densa, brilho limpo nos transientes e graves controlados (`150 Hz`) para solos e bases definidas. |
| **`Hall`** | Catedral/sala de concerto ampla (`0.55–10.5 s`) com ótima separação de pre-delay. |
| **`Room`** | Sala natural e curta de estúdio (`0.22–1.8 s`, HPF `180 Hz`), zero sonoridade encaixotada. |

| Parâmetro | Faixa / Opções | Padrão | Significado |
| :--- | :--- | :--- | :--- |
| **`PRE` (Pre-Delay)** | `0` a `250 ms` | `28 ms` | Separa a palhetada seca do início da cauda de ambiência. |
| **`DECAY`** | `0%` a `100%` | `58%` | Duração da cauda (`0.22 s` até `20 s` em Cloud/Shimmer). |
| **`TONE`** | `0%` a `100%` | `55%` | Amortecimento de agudos / brilho na cauda. |
| **`MOD`** | `0%` a `100%` | `35%` | Modulação de 8 fases no FDN tank (vida, largura e movimento orgânico; `0%` = tank estático). |
| **`DRIP`** *(Spring)* | `0%` a `100%` | `48%` | Intensidade de dispersão e *splash* mecânico do tank de molas. |
| **`SHIM`** *(Shimmer)* | `0%` a `100%` | `35%` | Quantidade de oitava superior no modo `Shimmer` (`0% CPU` nos demais modos). |
| **`MIX`** | `0%` a `100%` | `34%` | Curva Strymon (`0–50%` Dry unity; `50–100%` até Kill-Dry). |
| **`DUCK` & `REL`** | `0%–100%` / `50–400 ms` | `0%` / `180 ms` | Dynamic Ducking das caudas enquanto você toca. |
| **`FREEZE/PAD`** | `LATCH` ou `HOLD` (`F`) | `OFF` | Congela o acorde em pad infinito com servo RMS estável. |
| **`TRAILS`** | `ON / OFF` | `ON` | Preserva o decaimento da cauda ao desligar (`0% CPU` Auto-Sleep). |

---

## 5. Módulos Globais de Palco & Estúdio (Independentes de Patch)

Estes recursos **não são interrompidos** quando você muda de patch ou liga o Afinador com Mute!

### 5.1 12-Key Worship Pad Synth (`PAD`)
Sintetizador drone analógico-quente em 12 tonalidades (`C`, `C#`, `D`, `Eb`, `E`, `F`, `F#`, `G`, `Ab`, `A`, `Bb`, `B`) com 8 osciladores por voz (Sub, Raiz L/R detuned, Quinta, Oitava L/R, Shimmer +2 Oct e +1 Oct+5ª) e crossfade suave de `2.5 s` ao trocar de tom.
- **Parâmetros:** `ON/OFF`, **Tom (`C..B`)**, **`Level`** (`-36` a `0 dB`), **`Tone`** (`250` a `2800 Hz`), **`Shimmer`** (`0%` a `100%`).

### 5.2 Global Output EQ (`PA/FOH` vs. `PHONES`)
Equalizador de console 5 bandas + HPF + LPF salvo em `global_settings.json` para compensar instantaneamente entre tocar de **Fones** e ligar direto na **Mesa / PA (FOH)** sem mexer em nenhum preset!
- **Parâmetros (por perfil):** `Bypass`, `HPF` (`20–150 Hz`), `Low Shelf 100 Hz`, `Low Mid 350 Hz`, `High Mid 2.8 kHz`, `High Shelf 7.5 kHz` (todos `±12 dB`), `LPF` (`5–20 kHz`) + curva de resposta desenhada ao vivo.

### 5.3 Metrônomo sincronizado ao BPM (`CLICK` — tecla `M`)
- **Compassos:** `4/4`, `3/4`, `6/8`, `2/4`.
- **Subdivisões:** `1/4`, `1/8`, `.1/8`, `1/8T` (tercinas), `1/16`.
- **Swing %:** `50%` (reto) até `67%` (shuffle/groove gospel-funk).
- **Timbres:** `Woodblock`, `Digital`, `ShakerHat` + `Accent Beat 1` + `Volume` (`-36` a `0 dB`).

### 5.4 CALL MODE (`CALL` — Discord / Google Meet / Zoom)
Transmite sua guitarra processada em tempo real para um cabo virtual (ex.: **`CABLE Input (VB-Audio Virtual Cable)`**) via ring-buffer lock-free (`AbstractFifo`) sem travar seu fone:
- **Troca Inteligente 1-Clique:** ao ligar o `CALL`, salva sua config ASIO/Exclusive e muda a saída principal para `WASAPI Shared` para você ouvir seus amigos no Discord/Meet junto da guitarra; ao desligar o `CALL`, restaura automaticamente seu ASIO de baixíssima latência!
- **Parâmetros:** `Target Device` (detecta VB-Cable automaticamente), `Auto-Switch Shared`, `Send Level` (`-24` a `+6 dB`), `Call Mute`, **`+ Mic (IN 1)`** (mistura um microfone limpo da Entrada 1 **apenas para a chamada**, sem eco no seu fone!) + `Mic Level` (`-24` a `+12 dB`).

### 5.5 Output Master & Telemetria (`CPU` HUD)
- **`Master Volume`:** `-60.0` a `+12.0 dB` (travado em **`-18.0 dB`** por padrão em todos os patches para segurança dos ouvidos e headroom na Teyun Q12).
- **Janela de Telemetria (clique no botão `CPU`):**
  - **`ULTRA` (4x OS)** vs. **`BALANCED` (2x OS + pitch mais curto e leve)**
  - **`IR: 45ms Trim`** vs. **`IR: Full Length`**
  - **`Auto-Protect` (Watchdog Anti-Freeze):** se a CPU passar de `92%` por mais de `1.5 s`, reduz automaticamente oversampling/shimmer para o Windows nunca travar.
  - **Profiler de pico por estágio** (`Input/Gate`, `Pitch/Mod`, `Drives`, `Amps`, `Cab IR`, `Delay/Reverb`), contagem de `XRuns`, `Worst Block ms / Budget ms`, RAM em MB e matriz de 16 módulos mostrando `ACTIVE` vs `SLEEP (0%)`.

---

## 6. Automação Profissional: Bancos, Cenas, Boss Assign Matrix, MIDI e Celular

### 6.1 Hierarquia `Bancos -> Patches -> 8 Cenas`
- **4 Bancos de Fábrica** (`01 - Worship`, `02 - Gospel Groove`, `03 - Live Setlist`, `04 - User`) + **9 Patches de Fábrica** (incluindo `01 - AC30 Edge of Breakup`, `06 - Gospel Funk Groove`, `07 - Fusion Liquid Lead`, `08 - Stereo Dual Amp Worship`, `09 - Multi-Split Visual Studio`).
- Cada Patch guarda sua própria topologia modular, seus 4 macros `CTRL`, até 16 regras de `Assign` e **8 Cenas independentes** com troca instantânea `0 ms`.

### 6.2 Boss-Style Assign Matrix (`ASSIGN` — até 16 slots por Patch)
Permite que **1 único acionamento** altere vários parâmetros ao mesmo tempo (inclusive com faixas invertidas — ex.: ligar `SOLO` aumenta `Solo Boost` para `+3 dB`, liga o `TS8` e **diminui** o `Reverb Mix` de `48%` para `24%`):
- **Fontes (`Source`):** `CTRL 1..4`, `MIDI CC` direto, `EXP Pedal` (contínuo — 1 pedal de expressão controla múltiplos knobs!), ou **Gatilhos Internos** (`TS8`, `BB`, `POG`, `Whammy`, `Freeze`, `Comp`, `Mod`, `Wah` — ex.: só de ligar o TS8, o Delay muda sozinho para Warm Tape!).
- **Modos de Disparo:** `Toggle`, `Momentary` (só enquanto segura) ou `Continuous` (mapeia 0–127 entre `Min` e `Max`).
- **Alvos (`Target`):** praticamente todos os parâmetros booleanos, discretos e contínuos do rig (mais de 70 alvos!).

### 6.3 Protocolo MIDI Completo (`MIDI / +`)
- **Bank Select (`CC 0` / `CC 32`) + Program Change (`PC 0–127`):** troca instantânea de Banco e Patch por pedaleira MIDI.
- **Multi-Ação por Footswitch (por CC):** cada botão da sua pedaleira MIDI suporta **Single Tap** (`0 ms` imediato), **Double-Tap** (`200–450 ms`) e **Long-Press** (`400–1200 ms`), além de modo `Toggle` vs. `Switch` e filtro de canal (`Omni` ou `Ch 1–16`).
- **Global MIDI Learn:** ative em `MIDI / + -> Ativar MIDI Learn`, clique em qualquer knob/pedal destacado na tela e mexa no pedal/botão MIDI.

### 6.4 Controle Remoto Wi-Fi no Celular (`PHONE :8080`)
- Servidor HTTP embutido na porta `8080` acessível por qualquer celular/tablet na mesma rede Wi-Fi (com QR Code em `MIDI / + -> Phone Wi-Fi Remote`).
- Controla Bancos, Patches, 8 Cenas, CTRL 1–4, Bypass dos pedais, Metrônomo, Worship Pads, Tap Tempo e sliders de Mix/Treadle/Wah em tempo real.

---

## 7. Atalhos de Teclado e Pastas de Arquivos

### Atalhos Globais de Teclado
| Tecla | Ação |
| :--- | :--- |
| **`V`** | Alterna entre visão **`CHAIN`** e visão **`BOARD`** |
| **`F1` a `F8`** | Troca instantânea das **Cenas A..H** (`0 ms`, com trails) |
| **`1` a `8`** | Carrega os **Patches 1..8** do banco ativo |
| **`Q`, `W`, `E`, `R`** | Aciona os macros **`CTRL 1`..`CTRL 4`** |
| **`Espaço`** | **Tap Tempo** |
| **`T`** | Liga / desliga o **Afinador** |
| **`F`** | Liga / desliga **Reverb Freeze / Pad** |
| **`M`** | Liga / desliga **Metrônomo** |
| **`Esc`** | Sai do modo **Global MIDI Learn** |
| **Duplo clique em qualquer knob** | Restaura o valor padrão do parâmetro |

### Pastas de Dados (ao lado do `LanternRig.exe`)
- `Models/` — Coloque seus arquivos **`.nam`** aqui.
- `IRs/` — Coloque seus arquivos **`.wav`** de Impulse Response de gabinete aqui.
- `Library/` e `Presets/` — Bancos e patches `.json`.
- `assets/amps/` — *(Opcional)* Coloque imagens PNG customizadas (`ac30_head.png`, `fender_head.png`, `marshall_head.png`, `fusion_head.png`, `nam_head.png`) para substituir o visual procedural dos cabeçotes no `CHAIN`.
- `global_settings.json`, `midi_map.json`, `worshiprig_audio.xml` — Configurações globais salvas automaticamente.
