# Known issues at hand-off

Model bugs seen in the `--test-hostile` lineup (client/MobRenderer.cpp):
1. Vindicator and pillager legs look wrong (IllagerModel legs: box (-2,0,-2,4,12,4) UV (0,22), rp (-2,12,0) / (2,12,0), left leg mirrored, swing = cos(limbSwing*0.6662)*1.4*amt*0.5). Not diagnosed yet.
2. Thrown potions are not drawn yet (the `potion` entity has no model). Evoker fangs now render with the ported EvokerFangsModel and the vanilla rise/bite animation (`--test-fangs`).

Fixed in earlier passes:
- Evoker fangs: ported EvokerFangsRenderer/Model (base + two jaws, rise animation, ground-transform scale), fixed the spawn height (air above a solid floor -> y + 1) and added `--test-fangs` for QA.
- Enderman face: the jaw now copies the head's rotation point every frame (EndermanModel.setRotationAngles), and mob passes run under an alpha-test shader (alphaFunc GREATER 0.1) so the jaw's transparent texels no longer punch a hole through the lower face. `--test-mob enderman --mob-dist 2.2` is the QA shot.
- Vex model: now the real VexModel (BipedModel with hidden left leg/headwear, custom right leg, two 20x12 wings at rp (0,1,2) with the vanilla wing rotations) and VexRenderer's 0.4 scale. `--test-mob vex --mob-dist 1.8` is the QA shot.
- Dropped items: `Game::drawDrops` now renders the item's 3D block/entity model under the GROUND display transform (scale 0.25, y 3/16) for blocks and a spinning flat quad for item/generated sprites, with the vanilla bob, hover phase, Y spin and up-to-five stack copies (`--test-drops`).
- Held item: `Game::drawHand` draws block items as their real 3D model with the block/block `firstperson_righthand` transform (rotate y 45, scale 0.4) instead of the GUI icon (`--hold <item>`).
- First-person offhand: `GameHand.cpp` rewritten with `drawSide(held, side, swing)` lambda; side=+1 main hand (right), side=-1 offhand (left); mirrored Y/Z rotations, side translate and final ±45° Y twist; X swing rotation unmirrored; offhand drawn at rest (swing=0). Verified `qa_gear2` (creative) and `qa_gear3` (survival) — shield appears lower-left, clipped like vanilla.
- Armour points bug fixed in `Survival.cpp`: old table gave diamond chest 6/legs 5 = 17 points; now vanilla 3/6/8/3 = 20. Selftest updated (`armorPoints == 8`, `damageAfterAbsorb(10.0f, 20.0f, 2.0f)`); `qa_gear4` shows all 10 armour icons full.
- Trading UI fixed (`src/client/Hud.cpp`, `src/client/Game.cpp`): panel width 276 for screen 5, offer rows 60–64, output slot 65, villager2 blit source `{0,0,276,166}`, labels, custom offer rows, removed duplicate full-texture draw; `d.title = screen_ == 5 ? "Trading" : containerTitle_`. Verified `qa_trade4.png`.
- HUD hidden while a container is open: hotbar, stats and item-name text gated on `!inventoryOpen` (vanilla behavior).
- Redstone: wire renders with power-based red tint, connections to adjacent wires/sources, lamps are consumers (no feedback), lever→wire→lamp verified in selftest and `qa_redstone.png`.

Fixed in phase 6c-1 (End foundation):
- End terrain/biomes: `EndGenerator` ports `EndChunkGenerator` (density constants, shelf noise via `SimplexNoise` seeded after `JavaRandom.skip(17292)`, top/bottom blends) and `EndBiomeProvider` (chunk-radius 4096 TheEnd, shelf thresholds for islands/midlands/highlands/barrens). `--scan-end` prints block counts.
- End features: all 10 `EndSpikeFeature` spikes (seed `nextLong() & 65535`, shuffled `76 + 3*l` heights, radii `2 + l/3`, guarded spikes 1-2 get iron-bar cages, bedrock caps) and the inactive `EndPodiumFeature` podium (bedrock column, 3x3 air, four wall torches); block-center distance approximation of `BlockPos.withinDistance`.
- End portal: eye filling on `end_portal_frame`, the 12-frame 5x5 shape/facing check and 3x3 `end_portal` fill, both travel directions, obsidian arrival platform at (100, 49, 0), creative 1-tick / survival 80-tick wait, End sky/fog/lighting, the fixed `end_sky.png` star cube and a port of `EndPortalTileEntityRenderer` (15 distance-scaled end_sky/end_portal passes on the top face, texgen-scale UVs, pass-only random colours). Chunk meshes now skip element-less blocks (end_portal/end_gateway/barrier). `--test-end` and `--test-endportal` QA flags.
- Three worlds: save format v10 stores the End's player state, edits and containers alongside the Overworld and Nether; v9 saves load through the legacy fallback. Cross-dimension travel resets fall distance (`dimensionSwitched_`) so arrivals no longer take phantom fall damage. Selftest covers biomes, terrain height, spike data and the podium.

Phase 6c-2 implements the dragon fight, exit rewards and paired gateway travel. The simplified dragon uses one hitbox and
cycles through holding, strafing, landing and takeoff. Strafe contact damages the player. Dragon fireballs, breath clouds,
multipart damage and the vanilla respawn ceremony remain open. Four crystals on the podium rim restart the fight immediately.
On reload, a living dragon resumes with its saved health at the arena spawn. Save v11 also preserves destroyed crystals,
partially placed respawn crystals, elapsed death ticks and the coordinates of both ends of every gateway.

The far gateway searches for an island on the 1,024-block ring. Each endpoint has a small landing platform.

Fixed in phase 6c-3 (End cities):
- `EndCity.cpp` ports `EndCityStructure` + `EndCityPieces`: averaged 20-chunk grid (separation 11, salt 10387313),
  pure `getYPosForStructure` (min of four terrain corners, y ≥ 60, EndMidlands/EndHighlands only), recursive
  assembly (startHouseTower / tower / tower bridge / fat tower / ship) with vanilla depth-8 and componentType
  conflict rules, seed-keyed start cache, and chunk-local piece placement under `World::decorate`.
- Templates: all 20 `structures/end_city/*.nbt` (OVERWRITE vs INSERT processors, structure_block markers ignored).
- Loot: every End chest rolls `chests/end_city_treasure` on first open (`World::container` routes by dimension);
  overworld structure chests keep the nine-table position hash. Fixed a bug where slot resize ran before the
  loot emptiness probe, so structure chests never filled.
- QA: `--test-endcity` (camera to nearest built start), selftest grid/bounds/purpur/chest/loot checks,
  `screenshots/end_city.png`.

### Phase 6c-4 on Termux

Seed 12345 has an Elytra frame at approximately (−7621, 110, −5883) inside an End ship. Load a fresh
world on display 7 to inspect the generated ship room with the stock resource pack.

```sh
DISPLAY=:7 LIBGL_ALWAYS_SOFTWARE=1 timeout 90 ./build/minecraft --assets minecraftassets \
  --seed 12345 --world qa_ship_64 --test-endcity --fly --distance 8 --spawn -7621 -5888 \
  --y 109 --yaw 0 --pitch 5 --frames 30 --screenshot ship.png
```

Termux gameplay checks covered collecting and equipping the ship's Elytra, gliding, boarding and
steering both vehicles, dismounting, loading a mounted save, and revisiting the looted ship.
Shulkers stay attached at their marker and bullets steer directly toward visible players.
Vanilla shulker teleportation, firework boosts, powered-rail signal relay, redstone junction switching
and specialized minecart payloads remain open.

Termux QA used seed 12345, software GL on display 7 and creative flight at render distance 8. The first pair linked
(96, 75, 0) to (1004, 52, 200). Reloading at death tick 190 completed the first payout at tick 200.
Returning through the far gateway landed at (96.5, 76, 0.5). A four-crystal rematch raised total XP from 12,000 to 12,500.
Migration checks used a synthetic v9 world with XP and an inactive Nether edit, and a copy of a v10 End save.

Fixed in phase 6 (Nether):
- Nether terrain, caves and lava sea: `NetherGenerator` matches the vanilla density/surface constants; `Carvers::carveNether` ports `NetherCaveWorldCarver` (0.2 probability, `nextInt(128)` start, radius `(f*2+f)*2`, y-scale 5.0, max height 128) and fills carved cells at y≤31 with lava. `NetherBiome` spring/glowstone/quartz/fire decoration runs after carving.
- Portals: obsidian frame lighting with flint and steel, 8:1 coordinate scaling, creative 1-tick / survival 80-tick wait, 80-tick post-travel cooldown; `--test-portal` and `--test-travel` QA flags.
- Dimension state: save format v8 stores the active dimension, both worlds' edits/containers and player states, and the portal cooldown (a reload inside a portal no longer bounces back). A copied save keeps its own folder name.
- Nether mobs: zombie pigmen (neutral, group retaliate), ghasts (fireball projectiles, explosion power 1), blazes (3-shot fireball bursts), wither skeletons (wither effect on hit), cave spiders (poison), magma cubes; fortress-only spawning applies the vanilla weight/group table, nether spawning runs in both dimensions' tick loop and converts staged mobs into real entities.
- Nether fortress: all 12 `FortressPieces` ported (Straight, Crossing3, Crossing, Stairs, Throne, Entrance, NetherStalkRoom, Corridor5, Corridor2/Corridor, Corridor3, Corridor4, Crossing2, End) with the vanilla primary/secondary piece-weight pools, `getNextComponentNormal/X/Z`, start RNG (`setLargeFeatureSeed`), 1/3 start chance per 16x16 cell, 48..70 vertical shift and chunk-local piece placement (cache searched ±8 cells, like `StructureManager`). Throne rooms place a blaze spawner container (`spawnType`, `spawnDelay`), stalk rooms place soul sand + nether wart, corridors place loot chests; `insideFortress` gates the fortress spawn table.
- Nether interactions: nether wart random-ticks on soul sand (age 0..3, 1/10 chance); beds used outside the overworld remove both halves and create a power-5 explosion; soul sand damps an entity's horizontal motion to 0.4x per tick (SoulSandBlock.onEntityCollision). Covered by selftest (`qa_fortress_hero.png`).

Fixed in phase 5:
- Tile entities: `Container` gained cooldown/fuel/brew/signal fields (save format v4); `containerSize` covers hoppers (5), dispensers/droppers (9), enchanting tables (2), anvils/grindstones (3) and brewing stands (5). Double chests share one 54-slot inventory keyed by the lower x/z half, with `type=left/right/single` block states and a 256px-tall GUI (`qa_tile.png`). Hoppers pull from containers/drops above and push into the faced container; dispensers/droppers dispense on a redstone rising edge.
- Redstone completed: repeaters (directional input, scheduled delay), comparators (side input, compare/subtract), pistons (real block movement with head and retraction), observers (neighbor-change pulse), pressure plates (entity presence), daylight detectors (sky-darken power), wooden buttons, wall torches, redstone blocks, iron door/trapdoor halves, and every-tick polling. Covered by selftest.
- Farming: bone meal now works on `carrots`/`potatoes` (registry names), farmland, sugar cane, cactus, bamboo, saplings and sweet berry bushes; tilling seeds moisture from nearby water; water placement hydrates farmland immediately. Generic passive mobs (wolf, ocelot, horse, llama, panda...) now feed, tame and breed; wolves hunt sheep/rabbits and ocelots hunt chickens; passive spawning requires daylight.
- Villagers: dedicated `VillagerEntity` with 14 professions, workstation detection, level-based trades, restocking, gossip/reputation pricing, a day/night schedule and breeding; iron golems are a new mob type with a model, AI and village-spawn path. Save format v5 persists profession, trade uses and reputation. `qa_trade4.png`, `qa_iron_golem.png`.
- Enchanting/brewing: 37 enchantments with generation, compatibility and gameplay hooks (Sharpness, Protection, Efficiency, Unbreaking, Fortune, Silk Touch, Looting, Knockback), XP levels, enchanting table/anvil/grindstone GUIs (`qa_enchant.png`), brewing stand with ingredient→potion recipes, potion effects on drink, splash/lingering potion throwing. Save format v6 persists enchantments and XP.

Known remaining gaps:
- Redstone uses a global per-tick relaxation instead of vanilla's event-driven update queue; pistons do not push entities; comparator/repeater rules are simplified.
- Villager schedules and gossip are simplified (no full memory/sensor system); raids are not ported.
- Iron golem model proportions are approximate (`qa_iron_golem.png`).
- Thrown potion entity has no visual model; lingering clouds are not rendered.
- The Nether has its mobs, fortresses and farming, but some Nether decoration
  details (e.g. fortress chest loot tables) are incomplete; portals still simplify vanilla's placement/eligibility
  rules. Multiplayer, commands, advancements and statistics remain open.

Environment notes: build with CMake + raylib 5.5 (FETCHCONTENT_SOURCE_DIR_RAYLIB), run the selftest from minecraftassets/ (cd minecraftassets && ../build/selftest).

Screenshots under Xvnc: `Xvnc :7 -geometry 1280x720 -depth 24 -SecurityTypes None`, then
`DISPLAY=:7 LIBGL_ALWAYS_SOFTWARE=1 ./build/minecraft --assets minecraftassets --seed 12345 --creative --test-hostile --yaw 0 --pitch 6 --screenshot out.png --frames 6`
