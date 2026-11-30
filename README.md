# Minecraft 1.14 → C++ / raylib

A from-scratch C++17 port of the core of the decompiled Minecraft 1.14 client/server source
(`minecraft_1_14.zip`, ~3,700 Java files). Rendering uses raylib (OpenGL 3.3 underneath) with a custom
shader and meshes; everything else is plain C++ with no other dependencies.

![Title screen](screenshots/screenshot_title.png)

| | |
|---|---|
| ![World](screenshots/qa_main.png) | ![Village](screenshots/screenshot_village.png) |
| ![Mobs](screenshots/screenshot_mobs.png) | ![Crafting](screenshots/screenshot_crafting.png) |
| ![Inventory](screenshots/screenshot_inventory.png) | ![Fluids](screenshots/screenshot_fluids.png) |
| ![Illusioner](screenshots/mob_illusioner.png) | ![Dropped items](screenshots/drops3.png) |
| ![Held block](screenshots/hand_block.png) | ![Vex](screenshots/mob_vex5.png) |
| ![Enderman](screenshots/mob_enderman.png) | ![Evoker fangs](screenshots/fangs.png) |
| ![Saved world](screenshots/persist_load3.png) | ![Saved survival state](screenshots/persist_surv_load.png) |
| ![Durability and armour](screenshots/survival_gear.png) | ![Crafting](screenshots/survival_craft.png) |
| ![Armour slots](screenshots/survival_gear_inv3.png) | ![Death screen](screenshots/survival_death4.png) |
| ![Particles](screenshots/particles2.png) | ![Wolf](screenshots/mob_wolf.png) |
| ![Guardian](screenshots/mob_guardian.png) | ![Natural spawns](screenshots/natural_spawns.png) |
| ![Redstone](screenshots/qa_redstone.png) | ![Trading](screenshots/qa_trade4.png) |
| ![Offhand + Armour](screenshots/qa_gear_inv.png) | ![Sheep](screenshots/qa_sheep.png) |

## Resource pack + data pack

The game loads real Minecraft textures at runtime. Unzip your `mc_assets.zip` so that `textures/` sits at
`./assets/textures/...` (next to where you run the game, or anywhere with `--assets <folder>`); a folder holding the
jar layout (`assets/` + `data/`, e.g. `minecraftassets/`) is found too. The data pack next to it (`data/minecraft/`)
provides the structure templates (`structures/*.nbt`); without it, fossils and template structures are skipped. Used from the pack:
block textures (stitched into one atlas, animated ones such as water advance every tick), `colormap/grass.png` +
`foliage.png` (biome tinting by temperature/downfall, 5x5 blend), `gui/widgets.png` + `icons.png`, `font/ascii.png`
(vanilla bitmap font and widths), `environment/` sun, moon phases and clouds. The pack is not bundled here.

## Build & run

    cmake -B build && cmake --build build -j
    ./build/minecraft --seed 12345

CMake uses an installed raylib (>= 5.0) if found, otherwise downloads raylib 5.5 automatically.
On Termux (Android) it builds against X11; run it inside an X server (termux-x11, or headless `Xvnc :7` +
`DISPLAY=:7` for `--screenshot` runs).
Linux needs the usual X11/GL dev packages (`libgl1-mesa-dev libx11-dev libxrandr-dev libxinerama-dev
libxcursor-dev libxi-dev`). Windows / macOS work through raylib's normal setup.

Extra targets: `selftest` (RNG parity, physics, meshing, JSON models, no window) and `gen_preview` (prints a biome map;
`gen_preview <seed> --find <biome_key>` prints the nearest spot well inside that biome).

Options: `./minecraft --help` (seed, render distance, spawn, time, screenshot mode, ...).

## Controls

WASD move · Space jump (double-tap = creative flight) · Shift sneak / descend · Ctrl or double-tap W sprint ·
LMB break · RMB use / place (sneak to place against doors, levers...) · MMB pick block · 1-9 / wheel hotbar ·
E creative inventory (every item, vanilla order) · T skip time ·
F swap main/off hand (non-creative) · [ ] render distance · F3 debug · F2 screenshot · Esc pause (Q quits from the pause screen)

## Layout

    src/core/      JavaRandom (bit-exact java.util.Random + SharedSeedRandom), MathHelper, shared types, Json reader,
                   Nbt (NBT reader with a built-in gzip/DEFLATE decoder)
    src/world/     Block registry + vanilla block states, BlockModel (blockstates/ + models/ JSON baking), Template
                   (structure templates + placement), Biome table, Chunk storage, World
    src/world/gen/ Noise (Improved/Simplex/Perlin/Octaves), Layers (biome layer stack), BiomeProvider, SurfaceBuilders,
                   OverworldGenerator, Features (decorator), Structures (starts, pieces, every ported structure)
    src/entity/    Player: movement physics, collision, step-up, water, flight
    src/client/    Game loop, WorldRenderer (shader, frustum culling), ChunkMesher (light + AO), MeshWorker (threads),
                   TextureAtlas (resource-pack loader/colormaps), SkyRenderer, BitmapFont, Hud, Raycast
    tools/ tests/  generator preview (`--find <biome>`, `--structure <NAME> [radius]`, `--scan x z r blocks...`,
                   `--check-states`), self tests, port_java.py (whole-file Java -> C++ translation), port_piece.py (mechanical
                   Java -> C++ translation of StructurePiece code), gen_jigsaw_pools.py (pool data from the Java)

## What is ported faithfully (from the Java source)

- **The complete block registry**: all 676 blocks of `Blocks.java` in registration order with all 11,341 block states
  in vanilla's global state-id order (properties sorted by name, values in vanilla order), so a block id *is* the
  vanilla state id (stone 1, grass_block 9, water 34, glass 230...). Default states, material flags, hardness,
  resistance, sound type, light, slipperiness and random ticking come from `Block.Properties`; the class hierarchy is
  kept for behaviour. Generated by `tools/gen_blocks.py` into `src/world/VanillaBlocks.inc`.
- **All 877 items** of `Items.java` in order (item ids, creative-tab order): class, creative tab, stack size,
  durability (tool tiers / armour materials), food values, the block (and wall variant) they place; icons from the
  pack's item models, names from `lang/en_us.json`. Generated by `tools/gen_items.py`.
- **Overworld mobs** (phase 3/4): 47 registered mob types including wolves, ocelots, horses, llamas, pandas, polar
  bears, dolphins, turtles, pufferfish, tropical fish, cave spiders, zombie villagers, silverfish, endermites,
  guardians, phantoms, ravagers and magma cubes. Generic `CreatureEntity` AI (wander, panic, look, melee, player
  targeting), biome-aware world-gen and day/night spawning with working population caps, loot-table drops with the
  `killed_by_player` condition, and box models on the vanilla entity textures.
- **Sound and particles**: procedural waveform sound effects (block, hit, hurt, eat, step, bow, explosion, splash,
  UI) with a master volume in options, and a billboard particle system (block shards, smoke, flame, splash, crits,
  hearts, explosions) hooked into mining, combat, eating and explosions.
- **Entities and mobs** (`src/entity`): `Entity`/`LivingEntity`/`MobEntity`/`CreatureEntity` with vanilla movement,
  collision, step-up, water/lava, fall damage, knockback and attributes; ported pathfinding (`src/pathfinding`) and
  the goal system (`ai/goal`: random walk, tempt, breed, panic, melee, ranged bow/crossbow, creeper swell, target
  goals...). Spawned and ticked: zombie, husk, drowned, skeleton, stray, wither skeleton, creeper, spider, slime,
  enderman, witch, vindicator, pillager, evoker, vex, illusioner (with mirror copies), pig, cow, sheep, chicken,
  mooshroom, rabbit, squid, cod, salmon and bat. Combat, arrows, hurt/death animations and loot drops.
- **Survival gameplay**: health, hunger, saturation, air/drowning, fire/lava/cactus/void/fall damage, death and
  respawn; mining with tool tiers and break progress; block loot tables as dropped item entities with pickup,
  physics and stack merging; 36-slot inventory + hotbar, 2x2 and 3x3 crafting (data-pack recipes), furnaces,
  chests/barrels/shulker boxes, creative inventory.
- **Complete survival loop**: tool and armour durability (`ItemStack.damage`, wear on mining/attacking/damage,
  break at maxDamage, HUD durability bars), four armour slots with vanilla armour points/toughness and damage
  absorption, damage sources with death messages, food effects (golden apple regeneration, rotten flesh/raw
  chicken hunger, pufferfish poison), saturation shimmer, void damage and a full death/respawn reset.
- **World persistence** (`src/client/GameSave.cpp`, `src/core/SaveStream.hpp`): one versioned binary save per world
  (`saves/<name>/level.dat`) holding the seed, world/game time, spawn, player position/rotation/motion, health,
  hunger, air, fire, inventory/hotbar/crafting/ender chest, player-made block edits (overlaid on regenerated
  terrain), container contents, mobs, ported entities and dropped items and arrows. Saves on leaving a world, on F6
  and from the pause menu; a world with an existing save is loaded automatically when started (`--world <name>`).
- **World rendering**: chunk meshing with sky/block light and AO, sun/moon/clouds, biome colours, animated atlas
  tiles, first-person hand and real 3D held block models, dropped items as spinning 3D block models or flat item
  sprites, mob models with per-mob animations, vanilla-style HUD and screens.
- **Block mechanics** (`BlockBehaviour`): `getStateForPlacement` rules (log axis, facing rules per class - player
  facing / opposite / rotated / look direction / clicked face, stair & slab & trapdoor halves, wall vs floor variants
  for torches / signs / skulls / coral fans, lever & button faces, sign / banner rotation, lanterns, bells,
  waterlogging), slab and snow-layer merging, two-block doors / tall plants / beds, `isValidPosition` survival rules
  (plants need soil, crops farmland, torches & ladders a wall, cactus & sugar cane rules...), cascading neighbour
  updates (unsupported blocks break, sand / gravel / concrete powder / anvils fall), shape updates (fence / pane /
  wall connections, stair shapes, snowy grass), and right-click interactions (doors, trapdoors, fence gates, levers,
  buttons, repeaters, comparators, note blocks, daylight detectors, cake).
- `java.util.Random` / `SharedSeedRandom` — verified against known JVM outputs in `selftest`.
- `ImprovedNoiseGenerator`, `SimplexNoiseGenerator`, `PerlinNoiseGenerator`, `OctavesNoiseGenerator`.
- `NoiseChunkGenerator` + `OverworldChunkGenerator`: 3D density field, biome depth/scale blending (5x5
  weighted kernel), depth noise, trilinear interpolation, sea level 63, plus the column height query.
- **The complete biome layer stack** (`LayerUtil.buildOverworldProcedure`: island, zoom, add-island, snow, edges, ocean
  temperature, deep ocean, mushroom islands, biome pick, hills/mutations, rivers, shores, smooth, Voronoi zoom) and the
  full registry of 75 biomes with real ids, depth, scale, climate, category and mutation parents. Same seed = same
  biome map as vanilla 1.14.
- **Cave, canyon and ocean-ravine carvers** (`CaveWorldCarver`, `CanyonWorldCarver`, `UnderwaterCave/CanyonWorldCarver`)
  with vanilla's seeding, the 17x17 chunk neighbourhood scan, lava below y=11, grass re-spreading at cave mouths and
  vanilla's table-based `MathHelper.sin/cos`.
- **The feature system** (`ConfiguredFeature` + `Placement`): vanilla's decoration driver (chunk-origin seed, per-feature
  reseed by stage/index, lazy position streams), the full ordered feature list of every biome (generated from the
  Java constructors + all 69 `DefaultBiomeFeatures` builders), 3x3 chunk-region decoration, and the features ported so
  far: ores, stone/dirt/gravel veins, sediment disks, lakes (water/lava), springs, forest rocks, grass/fern/flowers
  (plains/swamp/forest/default variants), double plants, mushrooms, sugar cane, pumpkins, melons, cacti, dead bushes,
  lily pads, seagrass, kelp, freeze-top-layer (snow layers + ice), emerald ore, every tree type, huge mushrooms, ice spikes, ice patches,
  blue ice, icebergs, bamboo (with podzol patches), sweet berry bushes, coral reefs (tree / claw / mushroom shapes with plants, fans,
  wall fans and sea pickles), sea pickles, desert wells, dungeons (monster rooms) and fossils (data-pack templates).
- **Structures** (`Structure` / `StructureStart` / `StructurePiece` / `TemplateStructurePiece`): vanilla start grids
  (spacing, separation, salts), biome checks from every biome's `addStructure` list, per-chunk generation from the
  structure feature slots with the decoration Random, pieces clipped to the chunk. Ported: swamp huts, desert pyramids,
  jungle temples (code-built pieces, translated with `tools/port_piece.py`), igloos (with basements), shipwrecks
  (beached and ocean), ocean ruins (warm / cold, big ones with clusters), buried treasure, and the jigsaw structures:
  **villages** (plains, desert, savanna, taiga, snowy, with zombie variants) and **pillager outposts**, plus
  **mineshafts** (normal and mesa), **strongholds** (128 on vanilla's rings, nudged by `findBiomePosition`; full piece
  set incl. libraries and the portal room), **ocean monuments** (room graph, wings, penthouse) and **woodland
  mansions** (floor-plan grids, three floors of mirrored room templates). Every structure in 1.14's overworld is in.
  The big piece files were translated with `tools/port_java.py` (whole-file Java -> C++ starting point) and fixed by
  hand. Fences / iron bars / panes placed by structure code are connected afterwards like vanilla's post-processing.
- **Jigsaw system** (`JigsawManager`, pools, single / list / feature / empty pieces, rule / integrity / gravity /
  jigsaw-replacement processors, block tags from the data pack): the pools are converted from the Java
  `*VillagePools` / `PillagerOutpostPieces` registrations by `tools/gen_jigsaw_pools.py`. The free-space check
  (vanilla's VoxelShape) is an outer box minus the placed boxes. Terrain adapts around villages and outposts like
  1.14 (`NoiseChunkGenerator.makeBase` density kernel around rigid pieces and jigsaw junctions).
- **Vanilla block states**: every state used by the data pack's templates (in all rotations, plus waterlogged twins)
  and by structure code (all mirror/rotation combinations) gets an id, drawn with the pack's model; `BlockState.rotate`
  / `mirror` are ported for facing, axis, rotation, side connections, rail and stair shapes.
- All overworld surface builders: default, mountain, shattered savanna, gravelly mountains, giant tree taiga, swamp,
  badlands / wooded / eroded (clay bands), frozen ocean; bedrock layer.
- `OreFeature` vein algorithm and the ore counts/ranges from `DefaultBiomeFeatures`.
- Player physics from `LivingEntity.travel` / `Entity.move`: gravity 0.08, drag 0.98, friction 0.91 x
  slipperiness, jump 0.42, sprint-jump boost, step height 0.6, sneak edge protection, water, creative flight.
  Jump height measures 1.252 blocks, matching vanilla.

## What is simplified or missing (be aware)

- **Terrain is close to, but not guaranteed bit-identical with, vanilla**: biomes, terrain shape, surface, carvers,
  lakes, springs/lava pools, dungeons, all overworld features and every overworld structure (villages, mineshafts,
  temples, monuments, mansions, strongholds...) are ported, but feature order inside a chunk can differ where
  vanilla depends on Java HashMap iteration.
- **All tree shapes are ported exactly** (oak, fancy oak, birch, super birch, swamp, savanna, spruce, pine, mega
  spruce/pine with podzol, jungle, mega jungle, jungle bush, dark oak, vines, angled fancy-oak branches). Cocoa pods
  are not placed yet (their RNG draws are kept).
- **Block states**: every distinct state (log axes, each of the 64 huge-mushroom face combinations, ...) is its own
  16-bit block id with per-face textures and texture rotation; this is the foundation for stairs, slabs, fences, doors.
- Structure mobs that are not ported yet (villagers, iron golems, wolves, cats...) leave their structure slots
  empty; chests hold no loot (their loot-seed draws are kept); the end portal (tile-entity rendered) is not drawn.
  Vanilla fossils use the world's shared Random, so they are not seed-reproducible even in vanilla; here that
  Random is seeded per chunk.
- Dungeons: chests hold no loot; spawners spawn nothing yet. Coral picks from the block tags in their JSON order
  (vanilla's tag order is a hash order).
- Liquids flow, but the full vanilla flow scheduler (waterlogged spread, infinite sources) is simplified.
- **Not ported yet: redstone power and most redstone components (pistons, observers, hoppers...), the Nether and the
  End dimensions and their mobs/bosses, villagers/trading/raids, enchanting/brewing/potions beyond the ported
  effect instances, boats/minecarts, most remaining passive mobs (wolf, cat, horse, dolphin, turtle, panda...),
  shulker/phantom/ravager/blaze/ghast/zombie pigman/endermite/... , sounds and particles.**
- No multiplayer/networking. World saving is single-player and stores player edits rather than whole chunks.
- Pack JSON models (`blockstates/` + `models/`: parents, texture variables, element/face uv, uv rotation, element
  rotation with rescale, cullface, tintindex, shade, variant x/y rotation, multipart) are used for the newer blocks:
  bamboo, berries, coral, sea pickles, slabs, the spawner and every vanilla block state that structures use
  (stairs, doors, fences, walls, trapdoors, torches, ...). Older blocks are still built in code. Beds, banners, signs
  and skulls (tile-entity rendered) are not drawn. Model blocks
  collide and get picked as full cubes, and model quads are flat-lit (no AO). Stairs, fences and doors still need
  their block states registered. Entity textures (mobs), sounds and particles are in the pack but unused.
- 16x16 tiles only (higher-resolution packs are point-sampled down); no mipmapping.
- Lighting: sky light plus **block light** (torches, lava, glowstone, sea lanterns, sea pickles... vanilla emission
  values, flood-filled per chunk mesh and blended with vanilla's warm lightmap colour), smooth-lit with ambient
  occlusion. Light is computed when a chunk is meshed (no incremental light engine). Water, ice and waterlogged
  blocks absorb 1 sky light level per block like vanilla. Underwater fog is vanilla's EXP2 water fog (fully adapted)
  in the biome's water fog colour.

## Status

- **Overall completion**: ~64%
- **Overworld survival**: ~80%
- **Phase 4 added**: redstone basics (wire power propagation, lamps, levers/buttons, connection states), farming
  (hoe tilling, bone meal crop growth), stonecutting, villager trading (simplified emerald exchanges), structure chest
  loot, offhand rendering (first-person mirroring), armour HUD values (vanilla 1.14 points/toughness), trading UI
  panel alignment, HUD hiding behind containers, redstone tint and feedback bugfix.

## Resource pack + data pack

The game loads real Minecraft textures at runtime. Unzip your `mc_assets.zip` so that `textures/` sits at
`./assets/textures/...` (next to where you run the game, or anywhere with `--assets <folder>`); a folder holding the
jar layout (`assets/` + `data/`, e.g. `minecraftassets/`) is found too. The data pack next to it (`data/minecraft/`)
provides the structure templates (`structures/*.nbt`); without it, fossils and template structures are skipped. Used from the pack:
block textures (stitched into one atlas, animated ones such as water advance every tick), `colormap/grass.png` +
`foliage.png` (biome tinting by temperature/downfall, 5x5 blend), `gui/widgets.png` + `icons.png`, `font/ascii.png`
(vanilla bitmap font and widths), `environment/` sun, moon phases and clouds. The pack is not bundled here.

## Build & run

    cmake -B build && cmake --build build -j
    ./build/minecraft --seed 12345

CMake uses an installed raylib (>= 5.0) if found, otherwise downloads raylib 5.5 automatically.
On Termux (Android) it builds against X11; run it inside an X server (termux-x11, or headless `Xvnc :7` +
`DISPLAY=:7` for `--screenshot` runs).
Linux needs the usual X11/GL dev packages (`libgl1-mesa-dev libx11-dev libxrandr-dev libxinerama-dev
libxcursor-dev libxi-dev`). Windows / macOS work through raylib's normal setup.

Extra targets: `selftest` (RNG parity, physics, meshing, JSON models, no window) and `gen_preview` (prints a biome map;
`gen_preview <seed> --find <biome_key>` prints the nearest spot well inside that biome).

Options: `./minecraft --help` (seed, render distance, spawn, time, screenshot mode, ...).

## Controls

WASD move · Space jump (double-tap = creative flight) · Shift sneak / descend · Ctrl or double-tap W sprint ·
LMB break · RMB use / place (sneak to place against doors, levers...) · MMB pick block · 1-9 / wheel hotbar ·
E creative inventory (every item, vanilla order) · T skip time ·
F swap main/off hand (non-creative) · [ ] render distance · F3 debug · F2 screenshot · Esc pause (Q quits from the pause screen)

## Layout

    src/core/      JavaRandom (bit-exact java.util.Random + SharedSeedRandom), MathHelper, shared types, Json reader,
                   Nbt (NBT reader with a built-in gzip/DEFLATE decoder)
    src/world/     Block registry + vanilla block states, BlockModel (blockstates/ + models/ JSON baking), Template
                   (structure templates + placement), Biome table, Chunk storage, World
    src/world/gen/ Noise (Improved/Simplex/Perlin/Octaves), Layers (biome layer stack), BiomeProvider, SurfaceBuilders,
                   OverworldGenerator, Features (decorator), Structures (starts, pieces, every ported structure)
    src/entity/    Player: movement physics, collision, step-up, water, flight
    src/client/    Game loop, WorldRenderer (shader, frustum culling), ChunkMesher (light + AO), MeshWorker (threads),
                   TextureAtlas (resource-pack loader/colormaps), SkyRenderer, BitmapFont, Hud, Raycast
    tools/ tests/  generator preview (`--find <biome>`, `--structure <NAME> [radius]`, `--scan x z r blocks...`,
                   `--check-states`), self tests, port_java.py (whole-file Java -> C++ translation), port_piece.py (mechanical
                   Java -> C++ translation of StructurePiece code), gen_jigsaw_pools.py (pool data from the Java)

## What is ported faithfully (from the Java source)

- **The complete block registry**: all 676 blocks of `Blocks.java` in registration order with all 11,341 block states
  in vanilla's global state-id order (properties sorted by name, values in vanilla order), so a block id *is* the
  vanilla state id (stone 1, grass_block 9, water 34, glass 230...). Default states, material flags, hardness,
  resistance, sound type, light, slipperiness and random ticking come from `Block.Properties`; the class hierarchy is
  kept for behaviour. Generated by `tools/gen_blocks.py` into `src/world/VanillaBlocks.inc`.
- **All 877 items** of `Items.java` in order (item ids, creative-tab order): class, creative tab, stack size,
  durability (tool tiers / armour materials), food values, the block (and wall variant) they place; icons from the
  pack's item models, names from `lang/en_us.json`. Generated by `tools/gen_items.py`.
- **Overworld mobs** (phase 3/4): 47 registered mob types including wolves, ocelots, horses, llamas, pandas, polar
  bears, dolphins, turtles, pufferfish, tropical fish, cave spiders, zombie villagers, silverfish, endermites,
  guardians, phantoms, ravagers and magma cubes. Generic `CreatureEntity` AI (wander, panic, look, melee, player
  targeting), biome-aware world-gen and day/night spawning with working population caps, loot-table drops with the
  `killed_by_player` condition, and box models on the vanilla entity textures.
- **Sound and particles**: procedural waveform sound effects (block, hit, hurt, eat, step, bow, explosion, splash,
  UI) with a master volume in options, and a billboard particle system (block shards, smoke, flame, splash, crits,
  hearts, explosions) hooked into mining, combat, eating and explosions.
- **Entities and mobs** (`src/entity`): `Entity`/`LivingEntity`/`MobEntity`/`CreatureEntity` with vanilla movement,
  collision, step-up, water/lava, fall damage, knockback and attributes; ported pathfinding (`src/pathfinding`) and
  the goal system (`ai/goal`: random walk, tempt, breed, panic, melee, ranged bow/crossbow, creeper swell, target
  goals...). Spawned and ticked: zombie, husk, drowned, skeleton, stray, wither skeleton, creeper, spider, slime,
  enderman, witch, vindicator, pillager, evoker, vex, illusioner (with mirror copies), pig, cow, sheep, chicken,
  mooshroom, rabbit, squid, cod, salmon and bat. Combat, arrows, hurt/death animations and loot drops.
- **Survival gameplay**: health, hunger, saturation, air/drowning, fire/lava/cactus/void/fall damage, death and
  respawn; mining with tool tiers and break progress; block loot tables as dropped item entities with pickup,
  physics and stack merging; 36-slot inventory + hotbar, 2x2 and 3x3 crafting (data-pack recipes), furnaces,
  chests/barrels/shulker boxes, creative inventory.
- **Complete survival loop**: tool and armour durability (`ItemStack.damage`, wear on mining/attacking/damage,
  break at maxDamage, HUD durability bars), four armour slots with vanilla armour points/toughness and damage
  absorption, damage sources with death messages, food effects (golden apple regeneration, rotten flesh/raw
  chicken hunger, pufferfish poison), saturation shimmer, void damage and a full death/respawn reset.
- **World persistence** (`src/client/GameSave.cpp`, `src/core/SaveStream.hpp`): one versioned binary save per world
  (`saves/<name>/level.dat`) holding the seed, world/game time, spawn, player position/rotation/motion, health,
  hunger, air, fire, inventory/hotbar/crafting/ender chest, player-made block edits (overlaid on regenerated
  terrain), container contents, mobs, ported entities and dropped items and arrows. Saves on leaving a world, on F6
  and from the pause menu; a world with an existing save is loaded automatically when started (`--world <name>`).
- **World rendering**: chunk meshing with sky/block light and AO, sun/moon/clouds, biome colours, animated atlas
  tiles, first-person hand and real 3D held block models, dropped items as spinning 3D block models or flat item
  sprites, mob models with per-mob animations, vanilla-style HUD and screens.
- **Block mechanics** (`BlockBehaviour`): `getStateForPlacement` rules (log axis, facing rules per class - player
  facing / opposite / rotated / look direction / clicked face, stair & slab & trapdoor halves, wall vs floor variants
  for torches / signs / skulls / coral fans, lever & button faces, sign / banner rotation, lanterns, bells,
  waterlogging), slab and snow-layer merging, two-block doors / tall plants / beds, `isValidPosition` survival rules
  (plants need soil, crops farmland, torches & ladders a wall, cactus & sugar cane rules...), cascading neighbour
  updates (unsupported blocks break, sand / gravel / concrete powder / anvils fall), shape updates (fence / pane /
  wall connections, stair shapes, snowy grass), and right-click interactions (doors, trapdoors, fence gates, levers,
  buttons, repeaters, comparators, note blocks, daylight detectors, cake).
- `java.util.Random` / `SharedSeedRandom` — verified against known JVM outputs in `selftest`.
- `ImprovedNoiseGenerator`, `SimplexNoiseGenerator`, `PerlinNoiseGenerator`, `OctavesNoiseGenerator`.
- `NoiseChunkGenerator` + `OverworldChunkGenerator`: 3D density field, biome depth/scale blending (5x5
  weighted kernel), depth noise, trilinear interpolation, sea level 63, plus the column height query.
- **The complete biome layer stack** (`LayerUtil.buildOverworldProcedure`: island, zoom, add-island, snow, edges, ocean
  temperature, deep ocean, mushroom islands, biome pick, hills/mutations, rivers, shores, smooth, Voronoi zoom) and the
  full registry of 75 biomes with real ids, depth, scale, climate, category and mutation parents. Same seed = same
  biome map as vanilla 1.14.
- **Cave, canyon and ocean-ravine carvers** (`CaveWorldCarver`, `CanyonWorldCarver`, `UnderwaterCave/CanyonWorldCarver`)
  with vanilla's seeding, the 17x17 chunk neighbourhood scan, lava below y=11, grass re-spreading at cave mouths and
  vanilla's table-based `MathHelper.sin/cos`.
- **The feature system** (`ConfiguredFeature` + `Placement`): vanilla's decoration driver (chunk-origin seed, per-feature
  reseed by stage/index, lazy position streams), the full ordered feature list of every biome (generated from the
  Java constructors + all 69 `DefaultBiomeFeatures` builders), 3x3 chunk-region decoration, and the features ported so
  far: ores, stone/dirt/gravel veins, sediment disks, lakes (water/lava), springs, forest rocks, grass/fern/flowers
  (plains/swamp/forest/default variants), double plants, mushrooms, sugar cane, pumpkins, melons, cacti, dead bushes,
  lily pads, seagrass, kelp, freeze-top-layer (snow layers + ice), emerald ore, every tree type, huge mushrooms, ice spikes,
  ice patches, blue ice, icebergs, bamboo (with podzol patches), sweet berry bushes, coral reefs (tree / claw / mushroom shapes with plants, fans,
  wall fans and sea pickles), sea pickles, desert wells, dungeons (monster rooms) and fossils (data-pack templates).
- **Structures** (`Structure` / `StructureStart` / `StructurePiece` / `TemplateStructurePiece`): vanilla start grids
  (spacing, separation, salts), biome checks from every biome's `addStructure` list, per-chunk generation from the
  structure feature slots with the decoration Random, pieces clipped to the chunk. Ported: swamp huts, desert pyramids,
  jungle temples (code-built pieces, translated with `tools/port_piece.py`), igloos (with basements), shipwrecks
  (beached and ocean), ocean ruins (warm / cold, big ones with clusters), buried treasure, and the jigsaw structures:
  **villages** (plains, desert, savanna, taiga, snowy, with zombie variants) and **pillager outposts**, plus
  **mineshafts** (normal and mesa), **strongholds** (128 on vanilla's rings, nudged by `findBiomePosition`; full piece
  set incl. libraries and the portal room), **ocean monuments** (room graph, wings, penthouse) and **woodland
  mansions** (floor-plan grids, three floors of mirrored room templates). Every structure in 1.14's overworld is in.
  The big piece files were translated with `tools/port_java.py` (whole-file Java -> C++ starting point) and fixed by
  hand. Fences / iron bars / panes placed by structure code are connected afterwards like vanilla's post-processing.
- **Jigsaw system** (`JigsawManager`, pools, single / list / feature / empty pieces, rule / integrity / gravity /
  jigsaw-replacement processors, block tags from the data pack): the pools are converted from the Java
  `*VillagePools` / `PillagerOutpostPieces` registrations by `tools/gen_jigsaw_pools.py`. The free-space check
  (vanilla's VoxelShape) is an outer box minus the placed boxes. Terrain adapts around villages and outposts like
  1.14 (`NoiseChunkGenerator.makeBase` density kernel around rigid pieces and jigsaw junctions).
- **Vanilla block states**: every state used by the data pack's templates (in all rotations, plus waterlogged twins)
  and by structure code (all mirror/rotation combinations) gets an id, drawn with the pack's model; `BlockState.rotate`
  / `mirror` are ported for facing, axis, rotation, side connections, rail and stair shapes.
- All overworld surface builders: default, mountain, shattered savanna, gravelly mountains, giant tree taiga, swamp,
  badlands / wooded / eroded (clay bands), frozen ocean; bedrock layer.
- `OreFeature` vein algorithm and the ore counts/ranges from `DefaultBiomeFeatures`.
- Player physics from `LivingEntity.travel` / `Entity.move`: gravity 0.08, drag 0.98, friction 0.91 x
  slipperiness, jump 0.42, sprint-jump boost, step height 0.6, sneak edge protection, water, creative flight.
  Jump height measures 1.252 blocks, matching vanilla.

## What is simplified or missing (be aware)

- **Terrain is close to, but not guaranteed bit-identical with, vanilla**: biomes, terrain shape, surface, carvers,
  lakes, springs/lava pools, dungeons, all overworld features and every overworld structure (villages, mineshafts,
  temples, monuments, mansions, strongholds...) are ported, but feature order inside a chunk can differ where
  vanilla depends on Java HashMap iteration.
- **All tree shapes are ported exactly** (oak, fancy oak, birch, super birch, swamp, savanna, spruce, pine, mega
  spruce/pine with podzol, jungle, mega jungle, jungle bush, dark oak, vines, angled fancy-oak branches). Cocoa pods
  are not placed yet (their RNG draws are kept).
- **Block states**: every distinct state (log axes, each of the 64 huge-mushroom face combinations, ...) is its own
  16-bit block id with per-face textures and texture rotation; this is the foundation for stairs, slabs, fences, doors.
- Structure mobs that are not ported yet (villagers, iron golems, wolves, cats...) leave their structure slots
  empty; chests hold no loot (their loot-seed draws are kept); the end portal (tile-entity rendered) is not drawn.
  Vanilla fossils use the world's shared Random, so they are not seed-reproducible even in vanilla; here that
  Random is seeded per chunk.
- Dungeons: chests hold no loot; spawners spawn nothing yet. Coral picks from the block tags in their JSON order
  (vanilla's tag order is a hash order).
- Liquids flow, but the full vanilla flow scheduler (waterlogged spread, infinite sources) is simplified.
- **Not ported yet: redstone power and most redstone components (pistons, observers, hoppers...), the Nether and the
  End dimensions and their mobs/bosses, villagers/trading/raids, enchanting/brewing/potions beyond the ported
  effect instances, boats/minecarts, most remaining passive mobs (wolf, cat, horse, dolphin, turtle, panda...),
  shulker/phantom/ravager/blaze/ghast/zombie pigman/endermite/... , sounds and particles.**
- No multiplayer/networking. World saving is single-player and stores player edits rather than whole chunks.
- Pack JSON models (`blockstates/` + `models/`: parents, texture variables, element/face uv, uv rotation, element
  rotation with rescale, cullface, tintindex, shade, variant x/y rotation, multipart) are used for the newer blocks:
  bamboo, berries, coral, sea pickles, slabs, the spawner and every vanilla block state that structures use
  (stairs, doors, fences, walls, trapdoors, torches, ...). Older blocks are still built in code. Beds, banners, signs
  and skulls (tile-entity rendered) are not drawn. Model blocks
  collide and get picked as full cubes, and model quads are flat-lit (no AO). Stairs, fences and doors still need
  their block states registered. Entity textures (mobs), sounds and particles are in the pack but unused.
- 16x16 tiles only (higher-resolution packs are point-sampled down); no mipmapping.
- Lighting: sky light plus **block light** (torches, lava, glowstone, sea lanterns, sea pickles... vanilla emission
  values, flood-filled per chunk mesh and blended with vanilla's warm lightmap colour), smooth-lit with ambient
  occlusion. Light is computed when a chunk is meshed (no incremental light engine). Water, ice and waterlogged
  blocks absorb 1 sky light level per block like vanilla. Underwater fog is vanilla's EXP2 water fog (fully adapted)
  in the biome's water fog colour.

## Status

- **Overall completion**: ~64%
- **Overworld survival**: ~80%
- **Phase 4 added**: redstone basics (wire power propagation, lamps, levers/buttons, connection states), farming
  (hoe tilling, bone meal crop growth), stonecutting, villager trading (simplified emerald exchanges), structure chest
  loot, offhand rendering (first-person mirroring), armour HUD values (vanilla 1.14 points/toughness), trading UI
  panel alignment, HUD hiding behind containers, redstone tint and feedback bugfix.