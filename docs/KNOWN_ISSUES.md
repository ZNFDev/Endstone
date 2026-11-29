# Known issues at hand-off

Model bugs seen in the `--test-hostile` lineup (client/MobRenderer.cpp):
1. Enderman face looks wrong. Findings so far: the port matches EndermanModel.java numerically (head rp -13, jaw = head-wear box UV (0,16) with delta -0.5, same rp). In enderman.png the head front
   has only 6 opaque rows (rows 14-15 transparent) and the jaw front is mostly transparent (only rows 29-31 opaque), so a hole shows through the lower face. Check whether the jaw box is actually drawn
   (Drawer::box with negative delta) and whether the vanilla renderer draws the jaw before the head / with different UV mapping; compare against a vanilla screenshot.
2. Vindicator and pillager legs look wrong (IllagerModel legs: box (-2,0,-2,4,12,4) UV (0,22), rp (-2,12,0) / (2,12,0), left leg mirrored, swing = cos(limbSwing*0.6662)*1.4*amt*0.5). Not diagnosed yet.
3. Evoker fangs and thrown potions are not drawn at all.

Fixed in this pass:
- Vex model: now the real VexModel (BipedModel with hidden left leg/headwear, custom right leg, two 20x12 wings at rp (0,1,2) with the vanilla wing rotations) and VexRenderer's 0.4 scale. `--test-mob vex --mob-dist 1.8` is the QA shot.
- Dropped items: `Game::drawDrops` now renders the item's 3D block/entity model under the GROUND display transform (scale 0.25, y 3/16) for blocks and a spinning flat quad for item/generated sprites, with the vanilla bob, hover phase, Y spin and up-to-five stack copies (`--test-drops`).
- Held item: `Game::drawHand` draws block items as their real 3D model with the block/block `firstperson_righthand` transform (rotate y 45, scale 0.4) instead of the GUI icon (`--hold <item>`).

Environment notes: build with CMake + raylib 5.5 (FETCHCONTENT_SOURCE_DIR_RAYLIB), run the selftest from minecraftassets/ (cd minecraftassets && ../build/selftest).
Screenshots under Xvnc: `Xvnc :7 -geometry 1280x720 -depth 24 -SecurityTypes None`, then
`DISPLAY=:7 LIBGL_ALWAYS_SOFTWARE=1 ./build/minecraft --assets minecraftassets --seed 12345 --creative --test-hostile --yaw 0 --pitch 6 --screenshot out.png --frames 6`
