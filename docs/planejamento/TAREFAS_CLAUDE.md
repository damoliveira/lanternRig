# Claude • Guia de uso

Leia a distribuição ativa em ROADMAP_ANTIGRAVITY.md. Edite somente esta ficha, `docs/MANUAL_LANTERNRIG.md` e `README.md`. Consulte os controles reais no código. Mantenha os títulos e a estrutura de páginas do manual para o gerador de PDF.

- [ ] **CL-01 • Backup.** Inclua `capture_catalog.json` na lista do manual. Explique em uma frase por que também se deve guardar Models e IRs com as respectivas subpastas. Confira os nomes em CaptureBrowser.h e AssetLibraryManager.cpp.
- [ ] **CL-02 • Barra principal.** Organize no README uma referência curta para EDIT, NAM/IR, MATCH, MORPH, AMBIENT, ASSIGN, MIDI e PHONE. Reaproveite a tabela existente. Confira os caminhos em MainComponent.cpp e remova instruções antigas que apontem para MIDI / +.
- [ ] **CL-03 • Dúvidas de MIDI.** Explique no README quando usar EXP PEDAL e quando usar LEARN CC. Inclua como cancelar, como selecionar CONT e o que conferir se o perfil da controladora já usa o comando. Evite duplicar o passo a passo existente.

Revise links e nomes dos botões e rode `git diff --check`. Deixe a geração do PDF e a revisão de paginação com o Codex.

## Entrega

Registre ID, seção revisada, fonte consultada, verificação e commit local.
