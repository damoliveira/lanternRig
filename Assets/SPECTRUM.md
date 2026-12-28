# Spectrum · LanternRig

A coleção tem 54 ilustrações. O gerador de imagens integrado criou seis pranchas originais, cada uma com uma grade de 3 × 3. A numeração da [galeria](spectrum.png) segue a leitura de cada prancha da esquerda para a direita e de cima para baixo. A ilustração 30 é o farol do tremolo óptico.

## Integração

O CMake incorpora as seis pranchas e as fotos de amp e gabinete no executável. O catálogo em [Faceplates.h](../Source/UI/Faceplates.h) associa cada modelo a um recorte, uma tropa e uma cor de LED. As artes pertencem ao modelo, então o mesmo efeito pode aparecer em qualquer posição da cadeia sem mudar de aparência. A interface lê os valores do bloco e dispensa alteração no formato de presets.

Se substituir uma prancha, confira as divisórias em milésimos na tabela `sheets`. Para gerar a galeria de novo no PowerShell, a partir da raiz do projeto, compile o alvo `LanternRigTests` em Release e execute

```powershell
& build/LanternRigTests_artefacts/Release/LanternRigTests.exe faceplates (Join-Path (Get-Location) 'Assets/spectrum.png')
```

## Prompts finais

Cada chamada ao gerador integrado usou a instrução comum abaixo seguida do texto específico de uma prancha, com fundo opaco.

Generate ONE square sprite atlas, a 3 by 3 grid of EXACTLY NINE equally sized, edge-to-edge SQUARE full bleed illustrations. Exact gridlines at 1/3 and 2/3 in both axes, no gutters, borders, no outer margins. This is a production texture sheet for a collector series of boutique guitar pedal faceplates. Only the art! NO lettering, NO text, NO logo words, NO hardware, NO knobs, NO poster mockup. Each individual square is an exquisite, dramatic graphic novel silkscreen illustration in luminous colored enamel and metallic etched lines against near black, like a cosmic Art Deco tarot print by a master currency engraver. Bold highly readable iconic silhouettes at thumbnail size, imaginative three-dimensional perspective, super sharp graphic details, premium punchy saturated colors and tiny brilliant glints. A distinct focal subject CENTERED and fully contained inside each square, taking ~75% of width. Celestial energy, arcs, rays and stars towards the outer edges. Darken all outer edges of each tile to near black. Harmonious visual language of the nine emotional Lantern Corps, each tile with a distinct dominant color of light. No repetitive frames, no humans. Layout left to right, top to bottom:

### 1–9 · [spectrum_drives.png](Hardware/spectrum_drives.png)

Top row: 1. Emerald green willpower energy lantern with a cylindrical glass core blasting huge emerald lightning bolts, two horizontal cap bars and glowing ring on the front. 2. Fiery orange and gold snarling Bengal tiger head emerging from black stripes and flames. 3. Icy electric blue neural network faceted human skull with radiant circuit traces.

Middle row: 4. Majestic rearing mythical centaur archer shooting a golden beam on a gold sunburst, bronze and yellow. 5. Glowing blue and turquoise cut diamond floating over clear crystalline mountain peaks, moon. 6. A large golden morning glory flower in bloom with an ivory sunrise and curled vines over a mountain valley, warm honey gold.

Bottom row: 7. White and silver screaming mechanical hurricane of torn interlocking watch gears emerging from a clock. 8. Wicked black sewer rat seen in profile with ruby-red glowing eyes and a curling tail lit by crimson lightning. 9. Massive volcanic eruption of molten red lava in dense silver smoke, stylized white-hot fissures.

### 10–18 · [spectrum_dynamics.png](Hardware/spectrum_dynamics.png)

Top row: 1. A wild round grinning red sun face with two large hypnotic eyes and long swirling red fuzz rays. 2. Black vintage glowing vacuum tube with brilliant amber filament and a swirling copper tape ribbon, amber and gold. 3. Black armored sentinel raven with silver beak and wings blocking a monumental barred gothic gate under a silver total eclipse.

Middle row: 4. Huge crimson forging hammer slamming into a red hot steel anvil, flying red sparks. 5. Giant ornate faceted camera lens with a yellow sun reflected at center, concentric gold radiance. 6. An electric blue and silver peregrine falcon diving through the sound barrier, sonic boom.

Bottom row: 7. Precision white mechanical scales balancing two suspended tiny moons in perfect symmetry. 8. A bioluminescent emerald wave curling around a green crescent moon, elaborate sea foam. 9. A brilliant golden rocket shooting straight up through a yellow solar corona, flame trail.

### 19–27 · [spectrum_pitch.png](Hardware/spectrum_pitch.png)

Top row: 1. A ruby red ornate pipe organ made from colossal red crystal towers with divine rays emanating. 2. A scarlet firebird diving like a shooting star with long angled wings making a jagged bolt of lightning. 3. A leviathan deep indigo whale diving down into an abyss below shimmering purple water.

Middle row: 4. A howling wolf in profile, silver engraved fur against a giant blue moon. 5. A vintage gilded gramophone with a wide-open horn sending out spiraling golden waves. 6. A wildly colorful green and chartreuse chameleon curled on a vine, spiraling tail, electric zap.

Bottom row: 7. Futuristic silver tuning fork refracting a brilliant white ray of light into the nine colors of the spectrum. 8. Green energy lion heraldry with a detailed emerald mane facing forward. 9. Blue energy eagle head with piercing ice eyes and a sweeping sapphire feather crest.

### 28–36 · [spectrum_mod.png](Hardware/spectrum_mod.png)

Top row: 1. Two mirrored luminous dolphins spiraling gracefully around each other through cyan ocean currents. 2. Yin-yang intertwined red sun and golden moon, elaborate curling solar flares. 3. A tall ornate classical golden coastal lighthouse built on weathered rock casting two horizontal beams of yellow light over a dark heaving sea. No eye imagery, no triangles, no occult symbols anywhere.

Middle row: 4. Two perfectly mirrored indigo purple crystal mountain spires hovering almost touching point to point with a tiny star between them. 5. Fiery orange nautilus shell with spiraling glowing chambers and curling tentacles. 6. Regal lion crowned with a royal crown and a swinging antique brass bell, bronze amp diamond weave pattern in background, copper and orange.

Bottom row: 7. A classic American silver convertible car with dramatic tailfins cruising by tall palm trees along a Californian shoreline in blue moonlight. 8. A roaring gilded dragon with black scales and huge wings breathing gold fire above a stone castle. 9. Celestial glowing emerald and white double helix twisting around a great radiant star in space.

### 37–45 · [spectrum_delay.png](Hardware/spectrum_delay.png)

Top row: 1. Two glowing blue spiral galaxies of equal size entwined through a cosmic bridge in a star field. 2. A floating white cube of intense blue-white light surrounded by smaller pixel cubes and glowing metallic circuitry. 3. Crimson metallic coiled snake looping around a row of antique red electronic chips.

Middle row: 4. An ornate vintage double reel-to-reel tape recorder with long fluttering loops of tape, gold brass and green. 5. Four glowing round gems spaced around a single spinning bronze drum disc of a vintage magnetic echo machine, deep amber and copper. 6. Two opposing comets with mirrored curved trails bouncing back and forth, one hot pink and one electric violet.

Bottom row: 7. A sapphire kingfisher plunging beak-first under a waterline with luminous blue splashes encircling. 8. Beautiful ornate upside-down indigo hourglass with sand flowing UPWARDS into a purple starry nebula, engraved silver details. 9. Mint-green glowing cybernetic brain with a glowing audio vacuum tube in the center, antennae and neural circuits.

### 46–54 · [spectrum_space.png](Hardware/spectrum_space.png)

Top row: 1. A vast gothic cathedral nave of soaring sapphire blue arches with a radiant rose window. 2. Polished curved silver steel plates reflecting a shimmering pearl white star with concentric ripples of light in liquid metal. 3. Enormous billowing heavenly blue and white cumulus clouds framing a tiny floating citadel in the sky lit by a radiant azure sunrise.

Middle row: 4. A luminous violet and hot pink star sapphire with gleaming angel wings spreading into hundreds of tiny glittering stars. 5. Cozy retro amber-lit wooden recording chamber, wood slats receding to a single glowing vintage microphone at center. 6. A bright chrome spring coiling through a cresting emerald surf wave and white sea spray.

Bottom row: 7. Supernova explosion of a red and gold collapsing star, blazing corona and flying meteorites. 8. A mysterious indigo grimoire book open with ethereal violet streams of runes spiraling out into an ornate moon. 9. A perfect six-sided hexagonal white prism breaking into six radiant spectral colors, each ray leading to a different facet, a dazzling symmetrical kaleidoscope of lights.
