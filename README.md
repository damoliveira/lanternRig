<p align="center">
  <img src="Assets/readme_banner.svg" alt="LanternRig — OA Command Deck Hero Banner" width="100%" />
</p>

<p align="center">
  <img src="https://img.shields.io/badge/C%2B%2B-20-22C55E?style=for-the-badge&logo=cplusplus&logoColor=06100C" alt="C++20"/>
  <img src="https://img.shields.io/badge/JUCE-8-34D399?style=for-the-badge&logoColor=06100C" alt="JUCE 8"/>
  <img src="https://img.shields.io/badge/ASIO%20%2B%20WASAPI-48%20kHz%20%C2%B7%2064%20smp-38BDF8?style=for-the-badge&logoColor=06100C" alt="ASIO + WASAPI"/>
  <img src="https://img.shields.io/badge/SIMD-AVX2%20%2B%20LTCG-FACC15?style=for-the-badge&logoColor=06100C" alt="AVX2 + LTCG"/>
  <img src="https://img.shields.io/badge/NAM-Neural%20Amp%20Core-A855F7?style=for-the-badge&logoColor=FFFFFF" alt="NAM Core"/>
  <img src="https://img.shields.io/badge/DSP%20RT-0%20Alloc%20%C2%B7%200%20XRuns-F97316?style=for-the-badge&logoColor=06100C" alt="Zero Alloc RT"/>
</p>

<p align="center">
  <a href="LanternRig.exe"><b>⬇ Baixar LanternRig.exe</b></a> &nbsp;·&nbsp;
  <a href="#-instalação-e-compilação-windows-11"><b>Instalação &amp; Build</b></a> &nbsp;·&nbsp;
  <a href="#-arquitetura-de-áudio-em-tempo-real"><b>Arquitetura DSP</b></a> &nbsp;·&nbsp;
  <a href="#-todos-os-módulos-e-efeitos"><b>Módulos &amp; Efeitos</b></a> &nbsp;·&nbsp;
  <a href="#-palco-estúdio-e-call-mode"><b>Palco &amp; Call Mode</b></a> &nbsp;·&nbsp;
  <a href="#-automação-boss-assign-matrix-midi-e-celular"><b>MIDI &amp; Celular</b></a> &nbsp;·&nbsp;
  <a href="#-guia-de-baixa-latência-teyun-q12--asio4all"><b>Guia ASIO4ALL</b></a> &nbsp;·&nbsp;
  <a href="LanternRig_Manual_Oficial.pdf"><b>Manual PDF (15 págs.)</b></a>
</p>

---

> [!TIP]
> **Documentação Oficial de Luxo Inclusa no Repositório:**
> Baixe ou abra o [**Manual Técnico Oficial em PDF (15 páginas em High-Bit Pixel Art)**](LanternRig_Manual_Oficial.pdf) ou consulte a versão Markdown completa em [**MANUAL_LANTERNRIG.md**](MANUAL_LANTERNRIG.md).

---

## ⚡ O que é o LanternRig?

O **LanternRig** é um aplicativo **Windows Standalone (x64)** de guitarra escrito do zero em **C++20 / JUCE 8**, projetado para **latência ultrabaixa (`64–128 samples @ 48 kHz`)**, qualidade de estúdio e máxima estabilidade ao vivo — focado em **Modern Worship**, **Gospel Groove** e **Liquid Fusion**.

Ele combina o melhor de dois mundos em uma interface unificada inspirada na estética **Lanterna Verde High-Bit Pixel Art (HD-2D)** com tipografia **astigmatism-safe** (`Atkinson Hyperlegible` + `JetBrains Mono`) legível a 1 metro de distância:

- **`CHAIN` (Editor Modular + Amp de Estúdio):** cadeia visual livre com cabos curvos, drag-and-drop para **múltiplos splits paralelos**, **Dual Amp** e **cabeçote de estúdio realista** (AC30 / Fender / Marshall / Fusion / NAM) com knobs 3D.
- **`BOARD` (Pedalboard All-In-One):** todos os 13 blocos simultâneos na tela com sprites pixel art 16x16, válvulas animadas e medidores estilo RPG.
- **Dock Inferior Unificado (fixo em `CHAIN` e `BOARD`):** 8 footswitches quadrados (**`CENAS A..H`** `0 ms` com trails ou aba **`CTRL` `Q/W/E/R + LOOP + TRACK + CLICK + ASSIGN`**), **`TAP XX BPM`** e **`AFINADOR`** cromático inline com **`MUTE`** e **`440/432/442 Hz`**.

---

## 🎛️ Arquitetura de Áudio em Tempo Real

<p align="center">
  <img src="Assets/readme_signal_flow.svg" alt="LanternRig — Fluxo de Sinal Completo" width="100%" />
</p>

| Garantia Real-Time | Implementação Técnica |
| :--- | :--- |
| **Zero Alocações &amp; Zero Locks** | Nenhum `new`, `malloc`, mutex ou acesso a disco dentro do `processBlock`. Modelos `.nam`, IRs `.wav` e músicas carregam em threads separadas com swap atômico lock-free. |
| **True Smart-Sleep (`0% CPU`)** | Todo bloco em bypass ou fora da cadeia entra em repouso total. `Delay` e `Reverb` com `Trails ON` dormem automaticamente após `500 ms` abaixo de `-90 dBFS`. |
| **Zero-Latency Pitch Bypass** | `Capo = 0 ST`, `POG Dry` e `Whammy` estacionado em `0%` (`+0.0 ST`) operam em passagem direta **`0.0 ms` / `0% CPU`**. |
| **Convolução Zero-Latency + Trim** | Dual Cab IR em `NonUniform { 256 }` com trim automático de `45 ms` (+ fade cosseno de `5 ms`) e skip automático quando IR A = IR B. |
| **Escudo de Segurança de Ouvidos** | Sanitizador bit-exato IEEE-754 (NaN/Inf/denormais) + **Brickwall Safety Limiter em `-1.0 dBFS`** + Master padrão travado em `-18.0 dB`. |
| **Prioridade Máxima Windows** | MMCSS `"Pro Audio"` (`avrt.lib`) + `THREAD_PRIORITY_TIME_CRITICAL` + build MSVC **Release `/O2 /arch:AVX2 /GL /LTCG`**. |

---

## 🚀 Instalação e Compilação (Windows 11)

### ⚡ Opção A — Instalação Rápida (Baixar `.exe` Pronto, Sem Compilar)

O **`LanternRig.exe`** já está disponível diretamente na raiz deste repositório (**100% portátil — não precisa de Visual Studio nem CMake**):

1. Clique em [**`LanternRig.exe`**](LanternRig.exe) na raiz do repositório e depois em **Download raw file**.
2. Coloque o `LanternRig.exe` na pasta de sua preferência (ex.: `C:\LanternRig\`) e dê **duplo clique** para abrir!
3. *(Opcional, recomendado)* Instale [**ASIO4ALL v2**](https://asio4all.org/) para latência mínima (`64–128 smp`) e [**VB-Cable**](https://vb-audio.com/Cable/) se for usar o **Modo Chamada** no Discord/Meet.
4. *(Se um PC recém-formatado pedir `VCRUNTIME140.dll`)* Instale o [Microsoft Visual C++ Redistributable x64](https://aka.ms/vs/17/release/vc_redist.x64.exe).

---

### 🛠️ Opção B — Compilar do Código-Fonte (C++20 / CMake)

O projeto usa **CMake `FetchContent`** para baixar e configurar automaticamente **todas as dependências** (JUCE 8, Eigen 3.4, NeuralAmpModelerCore, Signalsmith Stretch e os headers oficiais do Steinberg ASIO SDK — sem precisar baixar nada manualmente!).

### 1. Pré-requisitos

| Ferramenta | Versão Mínima | Instalação Rápida (`PowerShell`) |
| :--- | :--- | :--- |
| **Windows 11 / 10 (x64)** | CPU com AVX2 | — |
| **Git** | `2.30+` | `winget install Git.Git` |
| **CMake** | `3.22+` | `winget install Kitware.CMake` |
| **Visual Studio 2022** *(Community ou Build Tools)* | Workload **Desenvolvimento para Desktop com C++** | `winget install Microsoft.VisualStudio.2022.BuildTools` |
| **ASIO4ALL v2** *(opcional, recomendado p/ Teyun Q12)* | `v2.15+` | [asio4all.org](https://asio4all.org/) |
| **VB-Cable** *(opcional, para Modo Chamada Discord/Meet)* | Virtual Audio Cable | [vb-audio.com/Cable](https://vb-audio.com/Cable/) |

### 2. Clonar e Compilar em Release (AVX2 + LTCG)

Abra o **PowerShell** e execute os comandos abaixo (o primeiro configure baixa JUCE 8 + NAM + Eigen + Signalsmith + ASIO SDK automaticamente):

```powershell
# 1. Clone seu repositório privado
git clone https://github.com/damoliveira/lanternRig.git
cd lanternRig

# 2. Configure com CMake (Visual Studio 2022 x64)
cmake -B build -G "Visual Studio 17 2022" -A x64

# 3. Compile em modo Release otimizado (AVX2 + LTCG)
cmake --build build --config Release --parallel
```

> [!NOTE]
> Caso o `cmake` não esteja no seu `PATH` global, você pode usar o CMake que já vem dentro do Visual Studio 2022:
> `& "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build build --config Release --parallel`

### 3. Executar o LanternRig

Após a compilação, o executável standalone estará pronto em:

```powershell
.\build\WorshipRig_artefacts\Release\LanternRig.exe
```

Na primeira execução, o `LanternRig` cria automaticamente suas pastas de trabalho ao lado do `.exe` (com **importação gerenciada automática**: qualquer `.wav`, `.nam`, música ou preset carregado de fora é copiado com segurança para a pasta correspondente, aparece imediatamente nos dropdowns e é restaurado na reabertura via `last_session.json`, mesmo sem clicar em `SAVE`):

| Pasta / Arquivo *(ao lado do `.exe`)* | O que colocar aqui |
| :--- | :--- |
| `Models/` | Suas capturas neurais **`.nam`** (importadas automaticamente via `LOAD` ou Drag & Drop; scan recursivo de subpastas). |
| `IRs/` | Seus Impulse Responses **`.wav`** de gabinete (padrão de fábrica: `TJ 69MARSH412 GRN 121-545.wav`; cópia automática + caminhos relativos portáteis). |
| `Tracks/` | Músicas **`.mp3` / `.wav` / `.flac` / `.ogg`** para o Backing Track Player *(ou apenas arraste e solte na janela!)*. |
| `Library/` e `Presets/` | Seus Bancos e Patches `.json` (4 Bancos + 9 Patches de fábrica gerados automaticamente). |
| `last_session.json` | Restaura automaticamente seu último preset, IRs, NAMs e Backing Track ao reabrir o app. |
| `assets/amps/` *(opcional)* | PNGs customizados (`ac30_head.png`, `fender_head.png`, `marshall_head.png`, `fusion_head.png`, `nam_head.png`) para personalizar os cabeçotes no `CHAIN`. |

---

## 🎸 Todos os Módulos e Efeitos

A cadeia modular suporta até **16 estágios**, reordenação livre, **múltiplos splits paralelos** (cada um com seu próprio Mixer `A/B Blend`, `Top/Bot Pan`, `Top/Bot Level` e `Phase Invert Ø`) e **duas instâncias independentes** de Amp, Cab, Mod, Delay e Reverb:

| Categoria | Módulos Disponíveis | Destaques Técnicos |
| :--- | :--- | :--- |
| **Entrada &amp; Dinâmica** | **Input/Gate**, **4-Topology Comp** | Entrada `IN 1/2`, Trim `-12..+24 dB`, HPF `80 Hz`, Gate no DI limpo; **Compressor 4 Topologias** (`DYNA / OTA`, `OPTICAL`, `1176 FET`, `VCA STUDIO`) com `SC HPF 90 Hz`, `REL` + `AUTO`, `Tone`, `Blend` paralelo, soft-clipper `-1.0 dBFS` e medidor `COMP GR` até `-20 dB`. |
| **Pitch Polifônico** | **Virtual Capo**, **POG**, **Whammy** | Capo `-12..+12 st` (`0.0 ms` em `0`); **POG** de alta resolução espectral (`2048/1536` STFT, pré/pós-LPF por voz, detune orgânico `+4c/-6c`, **Dry `0.0 ms`**, Swell sem cliques e soft-limiter); Whammy 5 modos com **Smart Heel-Bypass `0.0 ms`** em `0%`. |
| **Expressão &amp; Overdrive** | **Wah / Auto-Wah**, **`OD 1` &amp; `OD 2`** | Auto-Wah (pré-Comp) + Manual Wah (`Auto-Engage` Helix); **Pool unificado `OD` (Overdrive)** com 2 instâncias independentes (`TS8` ou `BB` em cada slot), cadeia padrão **`OD 1 (BB: 50%/55%/+0.5/+1.5 dB)` → `OD 2 (TS8: 0%/50%/100%)` → `AMP`** em oversampling 4x IIR. |
| **Dual Amp Engine** | **`Amp A`** &amp; **`Amp B`** (Independentes) | **`NAM`** (WaveNet/LSTM/Feather com auto-resample, `Normalize` e EQ 3 bandas) + 4 amps DSP 4x: **`AC30 Top Boost`**, **`Fender Blackface`**, **`Marshall Plexi`** e **`Boutique Fusion ODS`** (`Jazz/Rock` + `PAB`). |
| **Dual Cab IR &amp; Boost** | **`Cab IR`**, **`Cab 2`**, **Solo Boost** | Dual IR Mixer (`IR A` + `IR B`, `Blend`, `Align 0–5 ms`, `Inv B Ø`, `Stereo Spread`, `Lo/Hi Cut`, fallback `2x12 Alnico Blue`) + Clean **Solo Boost `0..+6 dB`** pós-cab. |
| **Modulação Estéreo** | **`Mod 1`** &amp; **`Mod 2`** | 5 modos True Stereo: **`Chorus`**, **`Harmonic Trem`** (Linkwitz-Riley 800 Hz), **`Optical Trem`**, **`H3000 MicroPitch Detune`** e **`Phaser 4-Stage`** + `BPM Sync`. |
| **Ambiência Estéreo** | **`Delay 1/2`** &amp; **`Reverb 1/2`** | **Stereo Delay (8 Modelos + Modulação `0–100%`):** `Dual Stereo` (padrão **`1/8 + 2/3`**), `Digital`, `Analog BBD`, `Tape Echo`, `Multi-Head`, `Ping-Pong`, `Ducking`, `Reverse` + matriz de **17 figuras rítmicas** (`SUBDIV A` + `SUBDIV B`) + LFO estéreo em quadratura (`0%` = 100% pitch-locked). **Worship Reverb (6 Espaços + Modulação `0–100%`):** `Spring` (tank mecânico com `DRIP`), `Cloud`, `Shimmer`, `Plate`, `Hall`, `Room`, FDN 8 fases, `Pre-Delay 0–250 ms`, `Ducking`, `Freeze/Pad` e `Trails Auto-Sleep`. |

<details>
<summary><b>📖 Expandir Resumo Rápido de Parâmetros por Módulo</b></summary>

- **Input / Gate:** `IN 1/2`, `TRIM (-12..+24 dB)`, `80HZ HPF`, `THRESH (-80..-10 dB)`, `HOLD (0..500 ms)`, `RELEASE (10..1000 ms)`.
- **4-Topology Comp:** `TYPE (DYNA/OTA, OPTICAL, 1176 FET, VCA STUDIO)`, `SUST (0..100%)`, `ATK (0.1..80 ms)`, `REL (30..800 ms)`, `AUTO REL`, `TONE (-6..+6 dB)`, `BLEND (0..100%)`, `LVL (-12..+18 dB)`, `COMP GR (0..-20 dB)`.
- **POG:** `DRY`, `SUB (-12 st, 42 Hz HPF + LPF)`, `+1 (+12.04 st, SVF LPF)`, `+2 (+23.94 st, anti-alias pre-LPF + SVF LPF)`, `TONE (800..14000 Hz)`, `SWELL (0..800 ms)`, `WET / ALL`.
- **Whammy:** Modos `+1 Oct`, `+2 Oct`, `-1 Oct`, `+5th`, `Dive Bomb`; `Treadle (0..100%)`, `MIX (0..100%)`, `MIDI Learn`.
- **Wah / Env:** `Auto-Wah` / `Manual Wah`; Voices `Cry Classic`, `Vox Vocal`, `Funk Envelope`; `UP/DOWN`, `AUTO-ENG`, `POS`, `SENS`, `Q`, `RNG`, `MIX`.
- **OD Pool (`OD 1` &amp; `OD 2`):** Cada slot escolhe **`BB`** (padrão `OD 1`: `GAIN 50%`, `VOL 55%`, `BASS +0.5 dB`, `TREB +1.5 dB`) ou **`TS8`** (padrão `OD 2`: `DRIVE 0%`, `TONE 50%`, `LEVEL 100%`), padrão `OD 1 (BB) -> OD 2 (TS8) -> AMP`.
- **Amps (`A` &amp; `B`):** Modo `NAM` (`IN ±18 dB`, `OUT ±24 dB`, `NORM`, `EQ 3-Band ±12 dB`) ou DSP (`GAIN`, `BASS`, `MID`, `TREBLE`, `CUT/PRES`, `MASTER`, `Bright`, `Jazz/Rock`, `PAB`).
- **Dual Cab IR:** `IR A / IR B`, `LO CUT (20..250 Hz)`, `HI CUT (3..18 kHz)`, `CAB LVL (-12..+12 dB)`, `IR A/B`, `ALIGN (0..5 ms)`, `Inv B Ø`, `Stereo Spread`, `Full IR / 45ms Trim`.
- **Mod (`1` &amp; `2`):** `FREE / SYNC (1/2..1/16)`, `RATE (0.15..8 Hz)`, `DEPTH`, `TONE/RES`, `MIX`.
- **Delay (`1` &amp; `2`):** 8 modos (`Dual Stereo`, `Digital`, `Analog BBD`, `Tape Echo`, `Multi-Head`, `Ping-Pong`, `Ducking`, `Reverse`), `SUBDIV A` + `SUBDIV B` (17 figuras: `FREE`, `1/1`..`1/16T`, `2/3`, `3/4`, `GOLDEN`; padrão `1/8` + `2/3`), `BPM (40..240)`, `FDBK (0..95%)`, `MIX`, `MOD (0..100%, 0% = pitch-locked)`, `SPREAD (0..100%)`, `LO CUT (40..600 Hz)`, `HI CUT (1.5..16 kHz)`, `DUCK`, `REL (50..400 ms)`, `TRAILS`.
- **Reverb (`1` &amp; `2`):** 6 modos (`Spring`, `Cloud`, `Shimmer`, `Plate`, `Hall`, `Room`), `PRE (0..250 ms)`, `DECAY`, `TONE`, `MOD (0..100%, 0% = tank estático)`, `DRIP (Spring)`, `SHIM (Shimmer)`, `MIX`, `DUCK`, `REL`, `FREEZE (LATCH/MOM)`, `TRAILS`.

Para todas as tabelas detalhadas e receitas de timbres, consulte o [**Manual PDF Oficial**](LanternRig_Manual_Oficial.pdf).

</details>

---

## 🎤 Palco, Estúdio e Call Mode

Todos os recursos globais abaixo são **independentes de Patch** e sobrevivem à troca de presets e ao **Tuner Mute**:

- **🎹 12-Key Worship Pad Synth (`PAD`):** Drone analógico quente em 12 tons (`C` a `B`), 8 osciladores Chebyshev por voz e crossfade suave de `2.5 s` ao mudar de tonalidade.
- **🎚️ Global Output EQ (`PA/FOH` vs. `PHONES`):** Console paramétrico 5 bandas + HPF/LPF salvo em `global_settings.json` para alternar em 1 clique entre fones e PA de igreja.
- **🔁 Studio &amp; Practice Suite (`Studio / Loop`):**
  - **Pre/Post Looper Estéreo (60 s + Undo/Redo):** modo `PRE` grava DI limpo para soltar a guitarra e testar `.nam`/IRs; modo `POST` grava estéreo final para solar com outro patch por cima; suporta `Sync to Click`.
  - **Backing Track Player (`MP3 / WAV / FLAC / OGG`):** Drag &amp; Drop direto na janela, **`Speed 50–125%`** mantendo o tom, **`Pitch ±6 st`** e **`Loop A–B`** (toca pós-EQ e pós-Tuner Mute!).
  - **Metrônomo Sincronizado (`M`):** `4/4`, `3/4`, `6/8`, `2/4`, subdivisões até `1/16`, **`Swing 50–67%`** (gospel-funk) e 3 timbres (`Woodblock`, `Digital`, `ShakerHat`).
- **🎧 CALL MODE (`CALL` — Discord / Google Meet / Zoom):**
  - Envia cópia estéreo lock-free (`AbstractFifo` + limiter `-1.0 dBFS`) para **`CABLE Input (VB-Cable)`**.
  - **Auto-Switch Inteligente:** salva seu ASIO e muda temporariamente para `WASAPI Shared` para você ouvir seus amigos + guitarra no fone da Teyun Q12; ao desligar `CALL`, restaura seu ASIO automaticamente!
  - **`+ Mic (IN 1)` opcional:** soma voz limpa da Entrada 1 **somente para a chamada** (zero eco no seu fone!).

---

## 🎛️ Automação: Boss Assign Matrix, MIDI e Celular

- **4 Bancos → Patches → 8 Cenas Gapless (`0 ms`):** 9 patches de fábrica prontos (`AC30 Edge`, `Cloud Swells`, `Shimmer Pad`, `Fender + POG`, `Marshall Arena`, `Gospel Funk`, `Fusion Liquid Lead`, `Stereo Dual Amp`, `Multi-Split Studio`).
- **Boss-Style Assign Matrix (`16 Slots/Patch`):** 1 clique em **`CTRL 1..4`**, `MIDI CC`, `EXP Pedal` ou gatilho interno (ex.: ligar o `TS8`) altera vários parâmetros simultaneamente — inclusive com **faixas invertidas** (ex.: subir `Solo Boost +3 dB` enquanto baixa `Reverb Mix 48% -> 24%`).
- **MIDI Multi-Ação (`midi_map.json`):** `Bank Select (CC 0/32) + PC`, **Single Tap (`0 ms`) + Double-Tap + Long-Press** no mesmo botão MIDI e **Global MIDI Learn** visual.
- **📱 Phone Wi-Fi Remote (`:8080`):** servidor web embutido com QR Code em `MIDI / + -> Phone Wi-Fi Remote` para controlar todo o rig pelo navegador do celular no pedestal!

---

## ⚙️ Guia de Baixa Latência (Teyun Q12 + ASIO4ALL)

Nos testes ao vivo em **Windows 11 + Ryzen 7 + Teyun Q12 (`64 samples @ 48 kHz`)**:
- **Cena padrão (`AC30 + BB + Dual Cab + Delay + Reverb`):** `CPU 3.1%` · pior bloco `0.38 ms / 1.33 ms` · **`0 XRuns`** · `DSP = 0.0 ms` · `RAM ~154 MB`.
- **Todos os pedais ligados juntos:** `CPU 7.7%` · pior bloco `0.28 ms / 1.33 ms` · **`0 XRuns`** · `DSP = 0.0 ms`.

> [!IMPORTANT]
> **Para derrubar a latência do driver ASIO4ALL de `~16 ms` para `~6–8 ms`:**
> 1. Clique em **`Audio`** → selecione **`ASIO`** → **`ASIO4ALL v2`** → **`48000 Hz`** → **`64`** ou **`128 samples`**.
> 2. Clique em **`Open ASIO Control Panel`** → clique na **Chave Inglesa (Advanced)** no canto inferior direito do ASIO4ALL.
> 3. Reduza **`Buffer Offset`** de `10 ms` (padrão oculto do ASIO4ALL) para **`2–4 ms`** e mantenha **`Kernel Buffers = 2`**.
> 4. Em **`CPU` (Telemetria)**, mantenha **`IR: 45ms Trim`** ativado (e use **`BALANCED`** se quiser pitch ativo ainda mais rápido: Whammy `10.7 ms`, Capo `13.3 ms`, POG `16.0 ms`).

---

## ⌨️ Atalhos de Teclado

| Tecla | Ação | Tecla | Ação |
| :---: | :--- | :---: | :--- |
| **`V`** | Alternar **`CHAIN` ↔ `BOARD`** | **`F`** | **Reverb Freeze / Pad** |
| **`F1`–`F8`** | **8 Cenas Gapless (`A`..`H`, `0 ms`)** | **`L` / `K`** | Looper **`REC/PLAY/DUB`** / **`STOP`** |
| **`1`–`8`** | Carregar **Patches 1..8** do banco | **`P` / `M`** | **Backing Track** / **Metrônomo** |
| **`Q` `W` `E` `R`** | Macros **`CTRL 1`..`CTRL 4`** | **`Esc`** | Sair do **MIDI Learn** |
| **`Espaço`** | **Tap Tempo** global | **`2x Clique`** | Resetar qualquer knob ao padrão |
| **`T`** | Liga / desliga **Afinador** | **Clique Direito** | Menu de Cena / Menu rápido de BPM |

---

<p align="center">
  <img src="Assets/readme_footer.svg" alt="LanternRig — OA Sector 2814 Footer" width="100%" />
</p>
