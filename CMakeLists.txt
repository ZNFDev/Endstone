cmake_minimum_required(VERSION 3.16)
project(MinecraftCpp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# raylib: use an installed copy if there is one, otherwise download and build it.
find_package(raylib 5.0 QUIET)
if(NOT raylib_FOUND)
  include(FetchContent)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(raylib GIT_REPOSITORY https://github.com/raysan5/raylib.git GIT_TAG 5.5)
  FetchContent_MakeAvailable(raylib)
  # Termux reports CMAKE_SYSTEM_NAME=Android, so GLFW's X11 build misses the Linux joystick backend it references.
  if(CMAKE_SYSTEM_NAME STREQUAL "Android" AND TARGET glfw)
    target_sources(glfw PRIVATE ${raylib_SOURCE_DIR}/src/external/glfw/src/linux_joystick.c)
  endif()
endif()

find_package(Threads REQUIRED)

file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS src/*.cpp)
add_executable(minecraft ${GAME_SOURCES})
target_include_directories(minecraft PRIVATE src)
target_link_libraries(minecraft PRIVATE raylib Threads::Threads)
if(MSVC)
  target_compile_options(minecraft PRIVATE /W3)
else()
  target_compile_options(minecraft PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# Headless generator check (no window): ./gen_preview [seed]
add_executable(gen_preview tools/gen_preview.cpp
  src/world/gen/Noise.cpp src/world/gen/Layers.cpp src/world/gen/SurfaceBuilders.cpp src/world/gen/Carvers.cpp src/world/gen/OverworldGenerator.cpp src/world/gen/NetherGenerator.cpp src/world/gen/EndGenerator.cpp
  src/world/Biome.cpp src/world/Block.cpp src/world/BlockModel.cpp src/world/Template.cpp src/world/World.cpp src/world/Item.cpp src/world/BlockBehaviour.cpp src/world/Fluids.cpp src/world/Ticking.cpp src/world/Crafting.cpp src/world/Survival.cpp src/world/Redstone.cpp src/world/Farming.cpp src/world/Trading.cpp src/world/TileEntities.cpp src/world/Enchantments.cpp src/world/PotionTypes.cpp src/core/Nbt.cpp src/potion/Effects.cpp src/entity/ai/attributes/Attributes.cpp src/util/DamageSource.cpp   src/world/gen/Features.cpp src/world/gen/Structures.cpp src/world/gen/Jigsaw.cpp src/world/gen/Mineshaft.cpp src/world/gen/Stronghold.cpp src/world/gen/OceanMonument.cpp src/world/gen/Mansion.cpp src/world/gen/NetherFortress.cpp src/world/gen/EndCity.cpp src/entity/WorldHooks.cpp)
target_include_directories(gen_preview PRIVATE src)

# Non-graphical sanity tests (RNG parity, physics, meshing): ./selftest
add_executable(selftest tests/selftest.cpp src/entity/TravelEntities.cpp
  src/entity/boss/EnderDragonEntity.cpp src/entity/boss/EndCrystalEntity.cpp
  src/world/World.cpp src/world/Chunk.hpp src/world/Block.cpp src/world/BlockModel.cpp src/world/Template.cpp src/world/Item.cpp src/world/BlockBehaviour.cpp src/world/Fluids.cpp src/world/Ticking.cpp src/world/Survival.cpp src/world/Crafting.cpp src/world/Redstone.cpp src/world/Farming.cpp src/world/Trading.cpp src/world/TileEntities.cpp src/world/Enchantments.cpp src/world/PotionTypes.cpp src/core/Nbt.cpp src/world/Biome.cpp
  src/world/gen/Noise.cpp src/world/gen/Layers.cpp src/world/gen/SurfaceBuilders.cpp src/world/gen/Carvers.cpp src/world/gen/OverworldGenerator.cpp src/world/gen/NetherGenerator.cpp src/world/gen/EndGenerator.cpp src/world/gen/Features.cpp src/world/gen/Structures.cpp src/world/gen/Jigsaw.cpp src/world/gen/Mineshaft.cpp src/world/gen/Stronghold.cpp src/world/gen/OceanMonument.cpp src/world/gen/Mansion.cpp src/world/gen/NetherFortress.cpp src/world/gen/EndCity.cpp src/entity/WorldHooks.cpp
  src/pathfinding/PathFinder.cpp src/pathfinding/PathNavigator.cpp src/pathfinding/WalkNodeProcessor.cpp src/pathfinding/SwimNodeProcessor.cpp src/pathfinding/FlyingNodeProcessor.cpp src/entity/ai/attributes/Attributes.cpp src/entity/Entity.cpp src/entity/LivingEntity.cpp src/entity/MobEntity.cpp src/potion/Effects.cpp src/entity/projectile/AbstractArrowEntity.cpp src/entity/projectile/PotionEntity.cpp src/entity/ai/controller/Controllers.cpp src/entity/ai/EntitySenses.cpp src/entity/EntityPredicate.cpp src/entity/ai/RandomPositionGenerator.cpp src/util/DamageSource.cpp
  src/entity/Player.cpp src/entity/Mob.cpp src/client/ChunkMesher.cpp src/client/TextureAtlas.cpp)
target_include_directories(selftest PRIVATE src)
target_link_libraries(selftest PRIVATE raylib Threads::Threads)
