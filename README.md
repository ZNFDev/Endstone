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
| ![Double chest](screenshots/qa_tile.png) | ![Enchanting](screenshots/qa_enchant.png) |
| ![Iron golem](screenshots/qa_iron_golem.png) | ![Farming](screenshots/screenshot_growth.png) |

## Resource pack + data pack

The game loads real Minecraft textures at runtime. Unzip your `mc_assets.zip` so that `textures/` sits at
`./assets/textures/...` (next to where you run the game, or anywhere with `--assets <folder>`); a folder holding the
jar layout (`assets/` + `data/`, e.g. `minecraftassets/`) is found too. The data pack next to it (`data/minecraft/`)
provides the structure templates (`structures/*.nbt`), recipes, loot tables and tags; without it, fossils and template
structures are skipped. Used from the pack: block textures (stitched into one atlas, animated ones such as water
advance every tick), `colormap/grass.png` + `foliage.png` (biome tinting by temperature/downfall, 5x5 blend),
`gui/widgets.png` + `icons.png`, `font/ascii.png` (vanilla bitmap font and widths), `environment/` sun, moon phases
and clouds. The pack is not bundled here.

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

Options: `./minecraft --help` (seed, render distance, spawn, time, screenshot mode, ...). Dev QA flags include
`--test-mob <name>`, `--test-redstone`, `--test-tile`, `--test-trade`, `--test-enchant`, `--test-gear`, `--test-drops`.

### End fight QA on Termux

Use a fresh world name for the first capture. Reuse the victory world for gateway travel. In screenshot mode the three
fight flags advance one game tick per rendered frame, so frame 190 shows the death animation and frame 215 shows the reward.

```sh
export DISPLAY=:7 LIBGL_ALWAYS_SOFTWARE=1
timeout 300 ./build/minecraft --seed 12345 --world arena_qa --test-dragon --fly --spawn 4 44 --y 108 --yaw -118 --pitch 12 --distance 8 --frames 54 --screenshot arena.png
timeout 300 ./build/minecraft --seed 12345 --world victory_qa --test-dragon-kill --fly --distance 8 --frames 215 --screenshot victory.png
timeout 300 ./build/minecraft --world victory_qa --test-gateway --fly --yaw -30 --pitch 4 --distance 8 --frames 75 --screenshot arrival.png
```

| Arena and boss bar | Healing crystal |
|---|---|
| ![Dragon above the spikes](screenshots/end_dragon_front.png) | ![Crystal on a spike](screenshots/end_crystal.png) |
| ![Dragon death particles](screenshots/end_dragon_death.png) | ![Active exit portal and egg](screenshots/end_victory.png) |
| ![Main gateway](screenshots/end_gateway.png) | ![Outer island arrival](screenshots/end_gateway_arrival.png) |

The beam connects the dragon to the nearby crystal that supplies healing. [Healing beam screenshot](screenshots/end_dragon.png)

### End city QA on Termux

`--test-endcity` finds the nearest built city start for the seed, ensures its chunks and parks the camera
south-east of the house tower looking back at it (override with `--spawn` / `--yaw` / `--pitch`).

```sh
export DISPLAY=:7 LIBGL_ALWAYS_SOFTWARE=1
timeout 300 ./build/minecraft --assets minecraftassets --seed 12345 --world endcity_qa --test-endcity --fly --distance 8 --frames 6 --screenshot screenshots/end_city.png
```

| End city towers | Outer island city |
|---|---|
| ![End city](screenshots/end_city.png) | ![End city alternate](screenshots/end_city2.png) |

## Controls

WASD move · Space jump (double-tap = creative flight) · Shift sneak / descend · Ctrl or double-tap W sprint ·
LMB break · RMB use / place (sneak to place against doors, levers...) · MMB pick block · 1-9 / wheel hotbar ·
E creative inventory (every item, vanilla order) · T skip time ·
F swap main/off hand (non-creative) · [ ] render distance · F3 debug · F2 screenshot · Esc pause (Q quits from the pause screen)

## Layout

    src/core/      JavaRandom (bit-exact java.util.Random + SharedSeedRandom), MathHelper, shared types, Json reader,
                   Nbt (NBT reader with a built-in gzip/DEFLATE decoder)
    src/world/     Block registry + vanilla block states, BlockModel (blockstates/ + models/ JSON baking), Template
                   (structure templates + placement), Biome table, Chunk storage, World, Crafting, Redstone, Farming,
                   Trading, TileEntities, Enchantments, PotionTypes, Survival
    src/world/gen/ Noise (Improved/Simplex/Perlin/Octaves), Layers (biome layer stack), BiomeProvider, SurfaceBuilders,
                   OverworldGenerator, Features (decorator), Structures (starts, pieces, every ported structure)
    src/entity/    Player: movement physics, collision, step-up, water, flight; mobs, AI goals, attributes, potions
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
- **Overworld mobs**: 48 registered mob types including wolves, ocelots, horses, llamas, pandas, polar bears,
  dolphins, turtles, pufferfish, tropical fish, cave spiders, zombie villagers, silverfish, endermites, guardians,
  phantoms, ravagers, magma cubes, villagers and iron golems. Generic `CreatureEntity` AI (wander, panic, look,
  melee, player targeting), biome-aware world-gen and day/night spawning with working population caps, loot-table
  drops with the `killed_by_player` condition, and box models on the vanilla entity textures.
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
- **Interactive world (phase 5)**: persistent tile-entity inventories (chests incl. 54-slot double chests, barrels,
  shulker boxes, hoppers, dispensers, droppers, furnaces, blast furnaces, smokers, brewing stands), furnace fuel and
  smelting recipes, hopper item transport, dispenser/dropper output, redstone wire power with diodes, pistons,
  observers, pressure plates, daylight detectors and scheduled updates, crop growth and farmland hydration through
  world ticks, animal feeding/taming/breeding, villager professions from workstations, trade restocking, gossip and
  iron golems, enchanting (37 enchantments, table, anvil, grindstone, XP levels), and brewing with potion effects,
  splash and lingering potions.
- **World persistence** (`src/client/GameSave.cpp`, `src/core/SaveStream.hpp`): one versioned binary save per world
  (`saves/<name>/level.dat`) holding the seed, world/game time, spawn, player position/rotation/motion, health,
  hunger, air, fire, XP, inventory/hotbar/crafting/ender chest, player-made block edits (overlaid on regenerated
  terrain), container contents (including enchantments), mobs, ported entities (including villager professions and
  trade uses), dropped items and arrows. Saves on leaving a world, on F6 and from the pause menu; a world with an
  existing save is loaded automatically when started (`--world <name>`).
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
  lily pads, seagrass, kelp, freeze-top-layer (snow layers + ice), emerald ore, every tree type, huge mushrooms, ice
  spikes, ice patches, blue ice, icebergs, bamboo (with podzol patches), sweet berry bushes, coral reefs (tree / claw /
  mushroom shapes with plants, fans, wall fans and sea pickles), sea pickles, desert wells, dungeons (monster rooms)
  and fossils (data-pack templates).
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
- Structure mobs that are not ported yet (iron golems are now ported; cats, snow golems and wandering traders are not)
  leave their structure slots empty; the activated end portal draws the vanilla layered starfield top face (a port
  of EndPortalTileEntityRenderer). Vanilla fossils use the
  world's shared Random, so they are not seed-reproducible even in vanilla; here that Random is seeded per chunk.
- Dungeons: spawners spawn nothing yet. Coral picks from the block tags in their JSON order (vanilla's tag order is a
  hash order).
- Liquids flow, but the full vanilla flow scheduler (waterlogged spread, infinite sources) is simplified.
- **The Nether is playable** (terrain, lava sea, caves, glowstone/quartz/springs, portals and dimension travel),
  including its mobs (zombie pigmen, ghasts, blazes, wither skeletons, cave spiders, magma cubes), fortress
  generation with blaze spawners and nether wart rooms, nether wart growth on soul sand, bed explosions outside the
  overworld and soul sand's 0.4x horizontal motion damping. The End is reachable: vanilla density/biome terrain,
  obsidian spikes with guarded iron-bar cages, the exit podium, 12-eyed frame activation and two-way travel with an
  obsidian arrival platform. Defeating the dragon opens the exit and a gateway to the outer islands, where End cities and ships generate.
  Raids, several remaining passive mobs (cat, snow golem, wandering trader, parrot, fox...),
  commands, advancements and statistics are still missing.
- No multiplayer/networking. World saving is single-player and stores player edits rather than whole chunks.
- Pack JSON models (`blockstates/` + `models/`: parents, texture variables, element/face uv, uv rotation, element
  rotation with rescale, cullface, tintindex, shade, variant x/y rotation, multipart) are used for the newer blocks:
  bamboo, berries, coral, sea pickles, slabs, the spawner and every vanilla block state that structures use
  (stairs, doors, fences, walls, trapdoors, torches, ...). Older blocks are still built in code. Beds, banners, signs
  and skulls (tile-entity rendered) are not drawn. Model blocks collide and get picked as full cubes, and model quads
  are flat-lit (no AO). Entity textures (mobs), sounds and particles are in the pack but unused for some mobs.
- 16x16 tiles only (higher-resolution packs are point-sampled down); no mipmapping.
- Lighting: sky light plus **block light** (torches, lava, glowstone, sea lanterns, sea pickles... vanilla emission
  values, flood-filled per chunk mesh and blended with vanilla's warm lightmap colour), smooth-lit with ambient
  occlusion. Light is computed when a chunk is meshed (no incremental light engine). Water, ice and waterlogged
  blocks absorb 1 sky light level per block like vanilla. Underwater fog is vanilla's EXP2 water fog (fully adapted)
  in the biome's water fog colour.
- Redstone uses a global per-tick relaxation rather than vanilla's event-driven update queue; pistons move blocks but
  do not push entities, and comparators/repeaters use simplified directional rules. Villager schedules and gossip are
  simplified (no full memory/sensor system). Enchanting uses a weighted approximation of the vanilla table.

## Status

- **Overall completion**: ~75%
- **Overworld survival**: ~92%
- **Phase 6 added**: the Nether dimension — vanilla density/surface generation, netherrack caves and the y≤31 lava
  sea (NetherCaveWorldCarver), lava springs, glowstone/quartz/fire decoration, obsidian portals with flint-and-steel
  ignition and 8:1 coordinate travel, dimension-aware sky/fog/lighting, its hostile mobs and spawning rules
  (fortress-only blaze/wither skeleton/skeleton/magma cube table), the full 12-piece nether fortress (bridges,
  corridors, stairs, throne room with blaze spawner, nether wart room, chest corridors), nether wart growth on soul
  sand, soul sand damping and nether bed explosions. Save format v9 added mob spawner type/delay to containers
  (format v8 added the active dimension, per-dimension player state/edits and portal cooldown).
- **Phase 6c-1 added**: the End dimension foundation — EndChunkGenerator density/shelf terrain and EndBiomeProvider
  biome placement, the 10 obsidian spikes with seeded heights/cages and the inactive exit podium with wall torches,
  a fixed starfield sky (end_sky.png cube), ender-eye frame filling with the vanilla 5x5 12-frame shape check, two-way
  end-portal travel with the obsidian arrival platform, the layered end-portal starfield face, and three-world save
  format v10 (the End's player state, edits and containers persist). Selftest covers terrain/biomes/spikes/podium; QA shots `end_platform.png`, `end_podium.png`,
  `end_arrival.png`, `end_portal_fixed.png`, `end_stars.png`.
- **Phase 6c-2** adds the 200-HP Ender Dragon, ten destructible healing crystals, the boss bar and the animated death sequence.
  Use a bow or sword to break the crystals and damage the dragon. The first victory lights the podium, places the dragon egg
  and grants 12,000 XP. Enter the gateway near the edge of the arena to travel to its partner on the 1,024-block ring.
  Place an End Crystal on each of the four cardinal bedrock rim blocks to start another fight. Each rematch grants 500 XP
  and opens another gateway pair. Save v11 records health, crystal locations still occupied, death timer and gateway links.
- **Phase 6c-3** adds End cities on the outer islands — vanilla 20-chunk grid (separation 11, salt 10387313),
  EndMidlands/EndHighlands starts with surface y ≥ 60, recursive template assembly (house tower / tower / bridge /
  fat tower / ship) from `structures/end_city/*.nbt`, and `chests/end_city_treasure` on every End chest first open.
  Selftest covers the grid, start bounds, purpur assembly and loot; QA flag `--test-endcity`, shot `end_city.png`.
- **Phase 6c-4** populates End city sentry markers with shulkers. Their homing bullets inflict Levitation.
  Punch the frame in an End ship to release its Elytra. Equip it in the chest slot, press jump while falling,
  then steer with the camera. Diving builds speed and pitching up trades speed for height.
- Place a minecart on rails or a boat on water and right-click to board. Use forward/back to drive,
  left/right to steer a boat, and sneak or jump to dismount. Ordinary rails connect across corners and slopes.
  Powered rails accelerate moving carts, detector rails sense them, and powered activator rails eject the rider.
- Save v12 records which city markers have already spawned, frame contents, sentry health, vehicles and the
  player's mount. A looted ship stays looted after reloading or travelling between dimensions.
- Termux screenshots show the [ship treasure room](screenshots/end_ship_elytra.png),
  [Elytra flight](screenshots/elytra_glide.png) and [rail and boat course](screenshots/rail_and_boat.png).
