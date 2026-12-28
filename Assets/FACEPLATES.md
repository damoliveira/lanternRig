# Serigrafia dos pedais

O [catálogo de fundos](faceplates.png) mostra as 46 superfícies de pedal antes da montagem dos controles. A [prévia do painel Boutique](boutique.png) foi renderizada pelo componente do aplicativo.

As cinco pranchas de traços foram criadas com o gerador de imagens integrado. Cada recorte controla a cobertura de tinta. O LanternRig desenha o metal, os filetes, os emblemas e o padrão geométrico do HEX diretamente no JUCE. A versão horizontal e a vertical compartilham a identidade de cada pedal. O catálogo não altera presets, posições de controles nem os ícones da cadeia.

O [código de desenho](../Source/UI/Faceplates.h) associa as artes aos modelos. A numeração interna começa em zero, da esquerda para a direita e de cima para baixo, em grades de três por três. O HEX ocupa a posição 45 e usa uma rosácea com seis cores. Amplificadores, gabinetes e EQ mantêm o acabamento original.

Para atualizar as prévias depois de compilar os testes em Release, execute este comando no PowerShell na raiz do projeto.

```powershell
& build/LanternRigTests_artefacts/Release/LanternRigTests.exe faceplates (Join-Path (Get-Location) 'Assets/faceplates.png')
```

## Prompts de arte

A instrução comum foi combinada com cada descrição abaixo para gerar as máscaras monocromáticas em fundo opaco.

Produce a square 3 x 3 production texture atlas of EXACTLY NINE isolated WHITE LINE-ART stencils on a continuous PURE BLACK field. Invisible equal grid, centers at 1/6, 3/6, 5/6 in both axes. Each white drawing is contained in the central 78 percent of its cell with generous pure black clearance on all sides, no touching. No borders, no grid lines, no background of any kind. Solid black everywhere except the pure white engraved lines. This is a monochrome silkscreen ink separation for limited edition guitar effects, like precise metallic foil hot stamp illustrations on boutique pedals. Graceful luxurious Art Deco geometry, beautifully drawn medium weight clean even white monoline outlines, delicate internal embellishments and graceful tapered flourishes. Clear open negative spaces inside the figures, no solid white fills, no realism, shading, hatching or gradients. Bold elegant unique silhouettes. Each integrates a different cosmic emotional energy ring or a power battery lantern, inspired by Green Lantern Corps iconography, fused with a distinctive guitar effects motif. No words, text, numbers, generic circular frames, scenery, eyes inside triangles, occult symbols, UI or controls anywhere. Do NOT draw a sheet of physical pedals. Every cell is a separate spot drawing entirely surrounded by solid black. Follow this exact grid, reading left to right:

### [foil_drives.png](Hardware/foil_drives.png)

TOP ROW: (1) iconic green lantern power battery, circular core between two flat wide horizontal bars, lightning and a clipped sine wave running through it like a tube screamer. (2) symmetric pair of glowing valve tubes joined by a power ring in the form of an ornate vintage British audio preamp, small flame tips. (3) circuit board traces growing into a luminous digital geometric human brain with a small central lantern.

MIDDLE ROW: (4) a Klon inspired mythical centaur archer in profile drawing a radiant power ring as his bow, very legible. (5) a transparent faceted crystal with clean intersecting vibration waves through its facets, levitating above a thin crescent. (6) a beautiful botanical trumpet-shaped morning glory flower and curling leaves unfolding around a single star sapphire.

BOTTOM ROW: (7) a winged vintage hot rod engine block with an ornate radiant sun crankshaft. (8) an elegant sleek rat in profile with a long curled tail wrapped around a jagged lightning bolt. (9) iconic Greek letter pi formed by a pair of molten lava columns, a power ring behind it and exploding volcanic plume crowning the top.

### [foil_dynamics.png](Hardware/foil_dynamics.png)

TOP ROW: (1) psychedelic happy round sun face with long curled solar flares, two round germanium transistor eyes and groovy wavy smile, 60s style fuzz face. (2) single beautifully detailed glowing triode tube with winding ribbon of vintage magnetic tape spiralling around it like a Saturn ring. (3) gothic double noise gate with ornate barred arches, a lock in its center shaped like a lantern.

MIDDLE ROW: (4) a giant smith hammer striking an anvil, three jagged sparks, burning forge core. (5) a large detailed optical aperture made out of diamond shaped blades embracing a light crystal, two light rays emanating sideways. (6) a sharp streamlined peregrine falcon swooping like a fast attack, two elegant contrails.

BOTTOM ROW: (7) balanced antique scales suspended from the handle of a lantern, small stars in the weighing cups. (8) a luminous curling ocean wave rising around a delicate crescent moon with a small star. (9) a retro rocket with a power ring porthole accelerating upward on a sunbeam, stylized flame trails.

### [foil_pitch.png](Hardware/foil_pitch.png)

TOP ROW: (1) a symmetrical art deco pipe organ of octave-spaced crystal pipes, a ring between two winged horizontal bars at its center. (2) a swooping phoenix shaped like a pitch bending lightning bolt, long flame wings and glinting star. (3) stylized whale diving down over two nested crescents, small bubbles.

MIDDLE ROW: (4) for classic wah - a howling wolf head in profile against a crescent moon, with three ascending ribbed sound waves like a guitar wah treadle. (5) elegant antique gramophone horn with curving sound waves flowing from the bell and a vintage vinyl record. (6) a sinuous chameleon with a curled spiral tail sitting on a wavy guitar string.

BOTTOM ROW: (7) two beautifully curved opposing ocean waves spinning around a water drop and a crescent, balanced stereo chorus. (8) harmonic tremolo motif, intertwined sun and moon with wavy mirrored alternating sun rays in the shape of a yin yang. (9) elegant tall lighthouse on rocks casting two strong perfectly horizontal beams of light, stylized ocean waves below, no eyes and no triangle.

### [foil_echo.png](Hardware/foil_echo.png)

TOP ROW: (1) Two perfectly mirrored crystalline mountain ranges hovering point to point above and below a thin pitch line with a star between them. (2) an ornate nautilus shell cross section swirling into a spiral, long flowing decorative tentacles like phase shifting waves. (3) an elegant figure-eight infinity orbit containing two spiral galaxies with four-point stars, one in each loop.

MIDDLE ROW: (4) a precise isometric floating digital delay cube bursting into small square pixels, rays of digital data. (5) a winding snake looping around a retro bucket brigade analog dual inline integrated circuit chip, a tiny flame at the end. (6) old Echoplex style tape delay, two detailed open tape reels linked by a continuous ribbon passing over small idlers.

BOTTOM ROW: (7) An Italian magnetic drum echo, a spinning elliptical brass wheel seen at a slight angle with four little magnetic heads over the disk. (8) two mirrored comets with curved trajectories bouncing back and forth, swooping opposite directions, a four point star at each tip. (9) beautiful kingfisher diving beak first through a waterline, delicate splashes of water.

### [foil_space.png](Hardware/foil_space.png)

TOP ROW: (1) ornate hourglass with sand flowing upwards into stars, a reverse motion curl on either side. (2) a gothic cathedral facade, high soaring pointed arches and a lantern rose window, elegant and symmetrical. (3) a resonant suspended steel rectangle plate seen at an angle with exactly four suspension springs at its corners and overlapping concentric ripples at its center.

MIDDLE ROW: (4) a heavenly cluster of art deco rolling cumulus clouds with a rising sun and several tiny four-point stars emerging. (5) winged star sapphire, a beautiful luminous eight-pointed diamond with symmetric ethereal feathered angel wings growing out of it, sparkles. (6) vintage ribbon recording microphone in a small isometric room with a geometric parquet floor, sound lines.

BOTTOM ROW: (7) a shiny tightly coiled spring curving along the crest of a breaking surf wave. (8) cosmic supernova, majestic sharp pointed explosive starburst with broken orbital rings and flying fragments. (9) an open book with beautiful flowing strands of celestial light rising from its pages into a crescent moon and a star, no letters.
