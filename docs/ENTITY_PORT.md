# Entity port tracker (Java `net.minecraft.entity` -> `src/entity`)

Java package | files | lines | C++ status
--|--|--|--
`(root)` | 25 | 8551 | partial: data-driven `Mob`/`Player` in src/entity
`ai` | 2 | 198 | not started
`ai/attributes` | 8 | 549 | ported: src/entity/ai/attributes/Attributes.{hpp,cpp}
`ai/brain` | 2 | 316 | not started
`ai/brain/memory` | 3 | 115 | not started
`ai/brain/schedule` | 5 | 197 | not started
`ai/brain/sensor` | 12 | 454 | not started
`ai/brain/task` | 53 | 3157 | not started
`ai/controller` | 6 | 429 | not started
`ai/goal` | 69 | 4557 | not started
`boss` | 1 | 528 | not started
`boss/dragon` | 2 | 892 | not started
`boss/dragon/phase` | 16 | 1142 | not started
`effect` | 1 | 130 | not started
`item` | 16 | 4390 | not started
`item/minecart` | 9 | 1677 | not started
`merchant` | 3 | 82 | not started
`merchant/villager` | 6 | 1931 | not started
`monster` | 37 | 9271 | partial: data-driven `Mob`/`Player` in src/entity
`passive` | 26 | 8949 | partial: data-driven `Mob`/`Player` in src/entity
`passive/fish` | 6 | 865 | not started
`passive/horse` | 9 | 2410 | not started
`player` | 6 | 4048 | partial: data-driven `Mob`/`Player` in src/entity
`projectile` | 20 | 3665 | not started
`villager` | 2 | 84 | not started

Plan: 1 attributes + enums/small types (attributes done) -> 2 Entity/LivingEntity/MobEntity/CreatureEntity base classes + EntityType registry -> 3 ai/controller + ai/goal + pathfinding -> 4 passive, monster, projectile, item, player -> 5 brain/villager/merchant/boss/horse/fish -> 6 retire the data-driven Mob struct.

## Pathfinding (`net.minecraft.pathfinding` -> `src/pathfinding`, 2615 lines)
File | status
--|--
PathNodeType, PathType | ported (PathNodeType.hpp)
PathPoint, FlaggedPathPoint, PathHeap | ported (PathPoint.hpp)
Path | ported (Path.hpp, without packet IO)
NodeProcessor (base) | ported (NodeProcessor.hpp), talks to the mob through `PathMob` (PathMob.hpp)
PathFinder | ported + tested on a grid with a wall (PathFinder.{hpp,cpp})
WalkNodeProcessor | ported + selftest (wall with a gap on a generated world); collision shapes are full cubes in this port
SwimNodeProcessor, FlyingNodeProcessor | ported + selftest (swim over a submerged wall, fly over a wall)
WalkAndSwimNodeProcessor | not started
PathNavigator, GroundPathNavigator, ClimberPathNavigator, SwimmerPathNavigator, FlyingPathNavigator | not started (needs MobEntity)

Run the selftest from `minecraftassets/` (it resolves `assets` and `../data`): `cd minecraftassets && ../build/selftest`

## Utilities the entity classes need
net.minecraft.util.math | status
--|--
Vec3d | ported (src/util/math/Vec3d.hpp)
AxisAlignedBB | ported incl. ray trace (src/util/math/AxisAlignedBB.hpp), tested
VoxelShape / VoxelShapes | not ported: collisions use full cubes (BlockInfo.collidable)
DamageSource, EntityDamageSource, IndirectEntityDamageSource | ported (src/util/DamageSource.*), tested; death messages are translation keys only
EntityDataManager | deliberately skipped: flags/air/pose are plain fields (nothing is networked)
Potion effects, scoreboard teams, text components | not started

## Entity.java progress (2673 lines)
Part 1 ported (src/entity/Entity.{hpp,cpp}): identity, tags, position + bounding box, rotation, baseTick, fire, out-of-world. Enums/EntitySize/EntityClassification in EntityEnums.hpp, EntityType.hpp (minimal).
Part 2 ported: move(), getAllowedMovement with step-up, sneak edge handling, VoxelShapes.getAllowedOffset (full-cube boxes), fall state, water movement + fluid acceleration, eyes-in-fluid, flammable-within, fire from lava/fire. Tested on a generated world (landing, wall, step, pool).
Known gaps: no sounds/particles, no block entity-collision callbacks (doBlockCollisions), no pistons, no rain, falling water's downward flow, riding, portals, NBT, teams/scoreboard, name/text, glowing.
Next: LivingEntity (attributes, health, potion effects, equipment, knockback, death) then MobEntity.

## LivingEntity.java progress (2782 lines)
Part 1 ported (src/entity/LivingEntity.{hpp,cpp}): attributes + health + absorption, attackEntityFrom (10-tick damage window, revenge target, recently-hit), damageEntity + armour maths (CombatRules), knockback, onDeath / death animation timer, fall damage, drowning + air, baseTick, tick (body yaw, limb swing), livingTick, jump, travel (ground/slippery blocks, water, lava, ladders), sprint speed modifier. Selftest: damage window, knockback, 10-block fall = 7 damage, jump = 1.2522 blocks (vanilla), drowning, death.
Not yet: potion effects, enchantment modifiers, elytra, shields/totems, sleeping, equipment slots + attribute modifiers from gear, combat tracker, loot drops/XP, sounds/particles, collideWithNearbyEntities, swing animation, NBT.
Next: MobEntity (look/move/jump controllers, navigator hook, goal selectors, target handling, spawn rules), then CreatureEntity, then the AI controllers and goals.

## MobEntity + AI framework progress
Ported: MobEntity core (src/entity/MobEntity.*): controllers, goal/target selectors, attack target, path priorities, fall height, home position, despawn check, updateEntityActionState order (despawn, selectors, navigator, mob tick, move, look, jump), faceEntity, attackEntityAsMob, daylight test. ai/goal Goal + PrioritizedGoal + GoalSelector (src/entity/ai/goal/Goal.hpp). ai/controller LookController, MovementController, JumpController, BodyController (Controllers.*). Selftest: goal walks a mob to a target, jumps a ledge, selector preemption + flag disabling.
Construction rule: C++ constructors cannot call virtuals, so concrete entities are created with `spawn<T>(...)`, which runs `init()` (attributes, health, navigator, registerGoals).
Hooks the game must set: `WorldHooks::closestPlayer`, `WorldHooks::isDaytime`, `WorldHooks::difficultyId`.
Not yet: PathNavigator implementations (interface only, createNavigator() returns null), EntitySenses, leashes, equipment pickup, loot, NBT, DolphinLookController, FlyingMovementController, CreatureEntity.
Next: PathNavigator + GroundPathNavigator (+ climber, swimmer, flying), CreatureEntity, EntitySenses, then the 70 goals.

## Status after the navigator / goal / monster round
Ported and tested (selftest): PathNavigator + Ground / Climber / Swimmer / Flying navigators, EntitySenses, EntityPredicate, CreatureEntity,
RandomPositionGenerator, goals: RandomWalking, WaterAvoidingRandomWalking, LookAt, LookRandomly, Swim, Target, NearestAttackableTarget, HurtByTarget,
MeleeAttack, ZombieAttack, LeapAtTarget, RangedBowAttack, FleeSun, RestrictSun, MoveTowardsRestriction, CreeperSwell; MonsterEntity, ZombieEntity,
AbstractSkeletonEntity / SkeletonEntity, CreeperEntity, SpiderEntity, AbstractArrowEntity (plain arrows), PlayerProxy.
In the game (src/client/GameEntities.cpp): hostile spawns become ported entities (spawn positions still come from Mob.cpp), they hunt the PlayerProxy,
arrows are entities, creeper blasts go through Game::explode, player attacks pick and damage entities, loot comes from the same loot tables.
The old Mob struct still runs the animals and the other monsters; the renderer takes a Mob view of each entity.
Known gaps: brightness has no light propagation (open sky + nearby emitters only); collision shapes are full cubes; no baby zombies, reinforcements, door breaking,
wolf avoidance, jockeys, cave spiders, tipped arrows, potion effects, enchantments, equipment on spawn.

## Passive animals round
Ported (src/entity/passive, ai/goal): AgeableEntity, AnimalEntity (love mode, breeding item, interaction), CowEntity (milking), PigEntity, SheepEntity
(weighted fleece colour, shearing, grass regrowth), ChickenEntity (eggs, wing flap), goals PanicGoal, BreedGoal, TemptGoal, FollowParentGoal, EatGrassGoal.
Selftest: breeding spawns a calf and sets the parents' cooldown, a cow follows wheat, a hurt cow panics, a hen lays an egg, shearing drops 1-3 wool once.
In the game: pig / cow / sheep / chicken are ported entities (spawn conversion in convertMobs), babies render at half size, right click feeds / milks / shears.
Still on the old Mob struct: mooshroom, rabbit, squid, cod, salmon, bat.
Not yet: mating colour mix for sheep, dyeing, saddles, jockeys, experience orbs, spawn light rules for animals (the older spawner still places them).

## Water mobs round
Ported (src/entity/passive): WaterMobEntity (breathes water, drowns on land), SquidEntity (random drift vector, jet flee goal, tentacle / rotation animation values),
AbstractFishEntity + CodEntity + SalmonEntity (fish movement controller, swimmer navigator, panic, avoid players, flop on land), goals AvoidEntityGoal and RandomSwimmingGoal.
Selftest: squid drifts and stays wet, cod swims away from a player. In the game: squid, cod and salmon are ported entities.
Still on the old Mob struct: mooshroom, rabbit, bat. Not yet: fish schooling (group leader goals), water bucket pickup, dolphins, turtles, glow squid.

## Retiring the old Mob AI
Ported (src/entity/passive): BatEntity (hangs until a player is within 4 blocks, random flight targets), MooshroomEntity (bowl -> stew, shears -> cow + 5 mushrooms, breeding colour),
RabbitEntity (custom hop move / jump controllers, panic and avoid goals, variant from the biome table of the spawner). Controllers: MovementController::setMoveTo and JumpController::tick are virtual.
Every mob kind the game spawns now runs as a ported entity (zombie, skeleton, creeper, spider, pig, cow, sheep, chicken, squid, cod, salmon, bat, rabbit, mooshroom).
Mob.cpp's tickMob stays only as a fallback; its spawn position logic is still used (convertMobs turns each spawn into an entity).
Not yet: rabbit raiding farms / killer bunny / wolf avoidance, bat Halloween bonus, fish schooling, dolphins, turtles.

## Zombie / skeleton variants
Ported (src/entity/monster): HuskEntity (no daylight burning, desert spawns), StrayEntity (snowy-biome skeleton, clothing overlay layer), WitherSkeletonEntity (2.4 tall,
fire immune, 4 damage, stone sword, lava path priority). The spawn conversion swaps zombies for husks in deserts and skeletons for strays in snowy biomes.
MobType gained Husk, Stray, WitherSkeleton; the renderer scales husks (1.0625) and wither skeletons (1.2) and draws the stray overlay pass.
Not yet: hunger / slowness / wither effects (no potion system), drowned, zombie villagers, zombie pigmen, skull drops, nether spawning.

## Potion effects
Ported (src/potion): Effect, EffectInstance, Effects (all 32 ids of 1.14 with names, colours and attribute modifiers), EffectType. LivingEntity: addPotionEffect / removePotionEffect /
clearActivePotions / isPotionActive, per-tick updating, attribute modifiers applied on start and removed on expiry, undead immunity to poison and regeneration, resistance, fire
resistance, jump boost (jump height and fall damage), slow falling. PlayerProxy carries the player's effects: poison / wither damage and hunger exhaustion reach the game, slowness / speed scale
the player's movement (Player::speedScale). Mobs apply effects: husk hunger, wither skeleton wither, stray slowness arrows (tipped arrows apply one eighth of the duration).
Selftest: speed and slowness stack, expiry removes modifiers, poison stops at half a heart, wither ticks, resistance, fire resistance, jump boost, mob and arrow effects.
Not yet: levitation, night vision, blindness, nausea, glowing, water breathing / dolphin's grace in movement and air, health boost shown on the HUD, effect icons on the HUD, potions and
tipped arrow items, status effect particles, milk clearing effects.

## Slimes
Ported (src/entity/monster/SlimeEntity.hpp): SlimeEntity (size drives health = size^2, speed, bounding box; hop timer with a third of the delay when chasing; squish animation values;
splits into 2-4 halves on death; only size 1 drops slimeballs; touching bites with strength = size, small slimes are harmless) and MagmaCubeEntity (armor, high jumps, no fall damage, fire immune, slower hops).
Entity gained: virtual remove(), getSizeFor / recalculateSize, onCollideWithPlayer (the game calls it for entities overlapping the player), getLootTableName.
In the game: slimes render with the inner body and translucent shell, squash and stretch. Not yet: natural spawning (swamp at night, slime chunks below y 40: needs the slime-chunk seed rule),
iron golem targeting, magma cube renderer (its 8-slice model), squish particles.

## Enderman
Ported (src/entity/monster/EndermanEntity.hpp): gaze aggro (shouldAttackPlayer with the 0.025 / distance cone and a pumpkin-helmet exception), random teleport, teleport toward a far target,
projectile dodging (arrows never hurt it, it teleports instead), water damage, daylight teleport, attack speed boost modifier, goals Stare, FindPlayer, TakeBlock, PlaceBlock (holdable blocks list).
Entity gained attemptTeleport (ground search, free-box and no-liquid check) and getLook. In the game: tall enderman model with the glowing eyes layer, mouth opens (head lifts) when it screams.
Not yet: drawing the carried block, natural spawning (the End and dark overworld spawns), endermites, ender pearl effects on the player.

## Witch and splash potions
Ported: potion::Potions (healing, harming, regeneration, slowness, poison, weakness, swiftness, water breathing, fire resistance), PotionEntity (thrown, gravity 0.05, splash within 4 x 2 x 4 blocks
with distance scaling: instant effects use the factor, timed effects scale the duration and need more than 20 ticks), RangedAttackGoal, WitchEntity (potion choice by range / target state,
drinking potions with the speed penalty, 15% magic damage, no damage from its own potions, 26 health). LivingEntity::applyPotionDamageCalculations is now overridable.
In the game: witch model (villager body, nose with mole, stacked hat). Selftest: harming splash damage and distance falloff, slowness duration, witch damage rules, witch throwing at a player.
Not yet: raids (the witch is a plain monster here), the held potion in its hand, thrown potion model and particles, lingering potions, drinking potions as items, natural spawning in swamps.

## Ocean batch (part 1)
Ported: MoveToBlockGoal (generic search-and-walk base), TridentEntity (8 damage once, then drops), DrownedEntity (zombie that swims with a second navigator and a water movement controller,
trident throwing, hunts at night or when the target is in water, wades back to the sea by day, no daylight burning, 10% start with a trident / fishing rod; goals GoToWater, GoToBeach, SwimUp,
trident attack). MobEntity can now hold two navigators (navOverride_). In the game zombies spawned in ocean or river biomes become drowned; the renderer draws the drowned outer layer.
Not yet in this batch: dolphin, turtle, guardian, elder guardian, pufferfish, tropical fish (and the group-leader schooling goals they share), trident item pickup / loyalty / riptide.

## Ocean batch (part 2): logic only
Ported (src/entity/passive/fish, monster): AbstractGroupFishEntity + FollowSchoolLeaderGoal (cod, salmon and tropical fish now school behind a leader), CodEntity / SalmonEntity moved to their own headers,
TropicalFishEntity (variant packing, 24 special variants), PufferfishEntity (puff state machine and sizes, poison and damage on touch or to mobs), GuardianEntity (swim controller, beam lock-on with 80 / 60 tick charge,
magic + attack damage, thorns for still guardians) and ElderGuardianEntity (80 health, 2.35x size, mining fatigue III aura). Selftest: schooling, puffing and poison, guardian beam damage, thorns.
Client side not done for these: models for pufferfish, tropical fish, guardian (incl. the beam) and elder guardian, so they are not spawned in the game yet (cod and salmon still are, and now school).
Still to do in the batch: dolphin (its own look / move controllers, treasure finding), turtle (eggs, home beach, breeding), the models above.

## Illagers (part 1)
Ported (src/entity/monster): AbstractIllagerEntity (illager creature type, arm pose, illagers are one team; raid and banner logic is not ported), VindicatorEntity (iron axe, 24 health, speed 0.35, 5 damage),
PillagerEntity (crossbow: 25 tick charge, 1-2 second wait, arrow speed 1.6, inaccuracy by difficulty) and RangedCrossbowAttackGoal. In the game: IllagerModel with crossed arms, raised chopping arms and the crossbow hold pose.
Selftest: vindicator hunts and chops a player, pillager shoots, illagers are not hostile to each other.
Not yet: evoker (spells, fangs, vex), vex, illusioner, ravager, raids / patrols / banners, johnny vindicators, door breaking, villager and iron golem targets (they exist as name filters only until those mobs are ported).

## Illagers (part 2): evoker and vex
Ported: SpellcastingIllagerEntity (spell state, CastingASpellGoal, UseSpellGoal base), EvokerEntity (fangs spell: ring at close range, line otherwise, 40 tick cast / 100 tick interval; summon spell: 3 vexes,
100 tick cast / 340 tick interval; avoids players), EvokerFangsEntity (bites after its warmup and 8 ticks later for 6 magic damage, 22 tick life), VexEntity (flies through blocks, charge attack, random flight around its
origin, copies its owner's target, starves after its limited life, 14 health, 4 damage, iron sword). In the game: evoker (illager model with raised swaying arms), vex (small winged model); the fangs are not drawn.
The test lineup (--test-hostile) now builds a flat stone stage so every mob is visible. Not yet: wololo spell, illusioner (blindness spell, mirror images), ravager, raids / patrols.
