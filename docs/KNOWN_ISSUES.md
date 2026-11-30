# Known issues at hand-off

Model bugs seen in the `--test-hostile` lineup (client/MobRenderer.cpp):
1. Vindicator and pillager legs look wrong (IllagerModel legs: box (-2,0,-2,4,12,4) UV (0,22), rp (-2,12,0) / (2,12,0), left leg mirrored, swing = cos(limbSwing*0.6662)*1.4*amt*0.5). Not diagnosed yet.
2. Thrown potions are not drawn yet (the `potion` entity has no model). Evoker fangs now render with the ported EvokerFangsModel and the vanilla rise/bite animation (`--test-fangs`).

Fixed in this pass:
- Evoker fangs: ported EvokerFangsRenderer/Model (base + two jaws, rise animation, ground-transform scale), fixed the spawn height (air above a solid floor -> y + 1) and added `--test-fangs` for QA.
- Enderman face: the jaw now copies the head's rotation point every frame (EndermanModel.setRotationAngles), and mob passes run under an alpha-test shader (alphaFunc GREATER 0.1) so the jaw's transparent texels no longer punch a hole through the lower face. `--test-mob enderman --mob-dist 2.2` is the QA shot.
- Vex model: now the real VexModel (BipedModel with hidden left leg/headwear, custom right leg, two 20x12 wings at rp (0,1,2) with the vanilla wing rotations) and VexRenderer's 0.4 scale. `--test-mob vex --mob-dist 1.8` is the QA shot.
- Dropped items: `Game::drawDrops` now renders the item's 3D block/entity model under the GROUND display transform (scale 0.25, y 3/16) for blocks and a spinning flat quad for item/generated sprites, with the vanilla bob, hover phase, Y spin and up-to-five stack copies (`--test-drops`).
- Held item: `Game::drawHand` draws block items as their real 3D model with the block/block `firstperson_righthand` transform (rotate y 45, scale 0.4) instead of the GUI icon (`--hold <item>`).
- First-person offhand: `GameHand.cpp` rewritten with `drawSide(held, side, swing)` lambda; side=+1 main hand (right), side=-1 offhand (left); mirrored Y/Z rotations, side translate and final ±45° Y twist; X swing rotation unmirrored; offhand drawn at rest (swing=0). Verified `qa_gear2` (creative) and `qa_gear3` (survival) — shield appears lower-left, clipped like vanilla.
- Armour points bug fixed in `Survival.cpp`: old table gave diamond chest 6/legs 5 = 17 points; now vanilla 3/6/8/3 = 20 (see values above). Selftest updated (`armorPoints == 8`, message "diamond chestplate: slot 2, 8 armour points, 2 toughness", `damageAfterAbsorb(10.0f, 20.0f, 2.0f)`); `qa_gear4` shows all 10 armour icons full.
- Trading UI fixed (`src/client/Hud.cpp`, `src/client/Game.cpp`): panel width 276 for screen 5 (`panelWidth`), `survivalSlot` adds `xoff=100` for inventory, offer rows 60–64 rect `{p.x+8s, p.y+(16+k*20)s, 90s, 20s}`; output slot 65 at `{p.x+219s, p.y+36s, 18s, 18s}`; villager2 blit source `{0,0,276,166}`; labels "Trading" centered at 187−w/2, "Trades" at 53−w/2, "Inventory" at 107; custom offer-row icons/arrows/counts + selected trade at 137/221; removed duplicate full-texture villager2 draw that stretched 512×256 into the panel; `d.title = screen_ == 5 ? "Trading" : containerTitle_`. Verified `qa_trade3.png`/`qa_trade4.png` aligned and usable.
- HUD hidden while container open: hotbar, stats (hearts/food/armor), and item-name text now gated on `!d.inventoryOpen` — vanilla behavior, removes duplicate hotbar/hearts behind GUIs.
- Redstone: redstone wire now renders with power-based red tint (wire colour from `RedstoneWireBlock.colorMultiplier`). Wire connections to adjacent wires and power sources (lever/button/torch etc.) are updated each tick; lamps are consumers and do not feed their feeding wire powered. A pressed lever supplies strong redstone power; a lamp does not keep its feeding wire powered after the lever is released. Connections are set via `north/south/east/west` properties ("side"/"none") based on neighbour blocks.
- Selftest flake: `FAIL: a hurt cow panics and runs (0.7 blocks)` failed once then passed on rerun — pre-existing nondeterminism, not caused by changes.

Environment notes: build with CMake + raylib 5.5 (FETCHCONTENT_SOURCE_DIR_RAYLIB), run the selftest from minecraftassets/ (cd minecraftassets && ../build/selftest).

Screenshots under Xvnc: `Xvnc :7 -geometry 1280x720 -depth 24 -SecurityTypes None`, then
`DISPLAY=:7 LIBGL_ALWAYS_SOFTWARE=1 ./build/minecraft --assets minecraftassets --seed 12345 --creative --test-hostile --yaw 0 --pitch 6 --screenshot out.png --frames 6`