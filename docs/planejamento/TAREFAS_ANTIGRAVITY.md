# Antigravity • Biblioteca

Leia a distribuição ativa em ROADMAP_ANTIGRAVITY.md. Edite somente esta ficha e `Source/UI/LibraryManagerDialog.h`. Preserve o tema, o idioma predominante da janela e o comportamento dos botões.

- [x] **AG-01 • Salvar presets.** Adicione dicas curtas a Save Over e Save As. Confira os callbacks e deixe claro qual ação atualiza o preset atual e qual cria uma cópia.
- [x] **AG-02 • Banco ou preset.** Diferencie nas dicas o que é exportado ou importado em cada área. Confira os quatro botões. Preserve as dicas de proteção dos bancos de fábrica.
- [x] **AG-03 • Legibilidade.** Confira os textos de ações e avisos de LIB no menor tamanho permitido e com fonte ampliada. Encurte apenas os rótulos que cortarem. Se a solução exigir mudar o layout geral, registre a reprodução para o Codex.

Confira o diff. Mantenha callbacks, seleção, permissões e arquivos dos usuários intactos. Informe quais rótulos foram alterados e quais verificações visuais continuam pendentes para a compilação integrada.

## Entrega

Registre ID, alteração, verificação realizada, pendência e commit local.

- **AG-01 (Salvar presets)** — *Branch:* `gemini/lanternrig` | *Commit local:* `bcc6c76`
  - **Alteração:** adicionados tooltips curtos em `Source/UI/LibraryManagerDialog.h` para `saveOverBtn` (`"Overwrite the selected Patch with the current rig and its 8 Scenes."`) e `saveAsBtn` (`"Save the current rig as a new Patch copy in the selected Bank."`).
  - **Verificação:** conferidos os callbacks `saveOverSelectedPatch()` (passa `patch->file` para sobrescrever o preset selecionado, caindo em `promptSaveAsPatch()` apenas quando não há preset selecionado) e `promptSaveAsPatch()` (passa `juce::File()` para criar novo arquivo/cópia no banco selecionado); `git diff` e `git diff --check` limpos.
  - **Pendência (compilação integrada):** validar visualmente a exibição dos tooltips ao passar o mouse em `Save Over` e `Save As...` nas escalas `A`, `A+` e `A++`.

- **AG-02 (Banco ou preset)** — *Branch:* `gemini/lanternrig` | *Commit local:* `bcc6c76`
  - **Alteração:** adicionados tooltips diferenciando banco completo vs. preset único nos quatro botões de `Source/UI/LibraryManagerDialog.h`:
    - `expBankBtn`: `"Export the entire selected Bank (all its Patches) to a .worshipbank.json file."`
    - `impBankBtn`: `"Import a Bank file (.worshipbank.json) as a new Bank in Library/."`
    - `expPatchBtn`: `"Export only the selected Patch (with its 8 Scenes) to a single .json file."`
    - `impPatchBtn`: `"Import a single Patch .json file into the currently selected Bank."`
    - Preservados intactos os tooltips de proteção dos bancos de fábrica em `restoreBankBtn` e `updateBankActions()` (`renameBankBtn` e `delBankBtn`).
  - **Verificação:** conferidos os quatro callbacks (`exportSelectedBank`, `importBankFile`, `exportSelectedPatch`, `importPatchFile`) e as proteções de `01 - Worship` / `02 - Gospel Groove`; `git diff --check` limpo.
  - **Pendência (compilação integrada):** confirmar visualmente os quatro tooltips e confirmar que as dicas de proteção continuam alternando corretamente ao selecionar bancos de fábrica vs. bancos do usuário.

- **AG-03 (Legibilidade em menor tamanho e fonte ampliada)** — *Branch:* `gemini/lanternrig` | *Commit local:* `bcc6c76`
  - **Rótulos e textos alterados (somente onde havia corte/aperto em `A++` 130% e larguras compactas):**
    - Cabeçalho interno: `"RIG DOS LANTERNA // LIBRARY MANAGER (BANKS -> PATCHES -> 8 SCENES)"` → `"RIG DOS LANTERNA // LIBRARY MANAGER"` (cortava com reticências em `A++` mesmo no tamanho padrão `940 px`).
    - Botão `newBankBtn`: `"+ New Bank"` → `"+ Bank"`.
    - Botão `expPatchBtn`: `"Export .json"` → `"Export"`.
    - Botão `impPatchBtn`: `"Import .json"` → `"Import"`.
    - Badge `"DUAL AMP"` em `PatchListModel`: trocado `drawText(..., false)` por `drawFittedText(..., 1, 0.72f)` para evitar corte lateral em fonte monoespaçada `A++`.
    - Avisos longos de linha única em `statusLabel` encurtados sem perda de sentido:
      - Inicial: `"Double-click any Patch to load immediately. Banks stored in Library/."` → `"Double-click a Patch to load. Banks live in Library/."`
      - Banco protegido: `"Factory banks are protected. Use Duplicate to create a custom copy."` → `"Factory banks are protected. Use Duplicate instead."`
      - Erro de gravação: `"Patch write failed. Check for duplicate names or write restrictions."` → `"Patch write failed. Check name or permissions."`
      - Cópia de preset: `"Copied Patch to clipboard — select any Bank and click Paste!"` → `"Patch copied. Select a Bank and click Paste."`
      - Erro ao excluir preset: `"Could not delete patch. Check the file and permissions."` → `"Could not delete patch. Check permissions."`
  - **Reprodução registrada para o Codex (layout / limite mínimo da janela):** em `LibraryManagerDialog::show()` (`Source/UI/LibraryManagerDialog.h`), `opts.resizable = true` é lançado via `opts.launchAsync()` **sem** `window->setResizeLimits(...)` (diferente de `AssignMatrixDialog.h`, que usa `820x420`, e `AudioSettingsDialog.h`, que usa `580x520`). **Passos para reproduzir:** abrir `LIB`, ativar fonte `A++` (130%) e arrastar a borda da janela abaixo de ~`760x360` (o JUCE permite reduzir até ~`128x128`); abaixo dessa faixa, as linhas fixas de 3 botões (`BANKS`) e 5 botões (`PATCHES`) e os `ListBox` colapsam. Como definir `setResizeLimits` ou quebrar as fileiras de botões altera o comportamento/layout geral da janela, fica registrado para o Codex na integração.
  - **Verificação:** auditoria estática de larguras de botões, cabeçalho, `PatchListModel` e `statusLabel` usando `PixelArtAssets::makeFont` (`1.00x / 1.15x / 1.30x`) e `PixelHeroLookAndFeel::getTextButtonFont` / `drawButtonText` (`minHorizontalScale = 0.64f`); callbacks, seleção, permissões e arquivos de usuário mantidos intactos; `git diff --check` limpo. Sem recompilação/binário conforme a ficha.
  - **Pendência (compilação integrada):** validar visualmente no `LanternRig.exe` compilado pelo Codex a janela `LIB` em `A`, `A+` e `A++`, tanto no tamanho padrão (`940x580`) quanto no menor tamanho definido após `setResizeLimits`, verificando `Restore missing presets...`, `Export Bank`, `Import Bank`, `Protected`, `LOAD PATCH`, badge `DUAL AMP` e todas as mensagens da barra de status.
