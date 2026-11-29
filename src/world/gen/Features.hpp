#pragma once
// Port of the 1.14 feature system: ConfiguredFeature + Placement + the per-biome ordered feature lists
// (DefaultBiomeFeatures), driven exactly like ChunkGenerator.decorate / Biome.decorate.
#include <cstdint>
#include <string>

#include "core/JavaRandom.hpp"
#include "core/Types.hpp"

namespace mc {
class World;
}

namespace mc::gen {

// Decorates chunk (cx, cz): origin (cx*16, cz*16), decoration seed, per-feature reseeding by
// (stage, index), biome taken at the chunk centre. Needs the 3x3 chunk region to exist.
void decorateChunk(World& world, int64_t worldSeed, int cx, int cz);

// A ConfiguredFeature by its Feature registry name (NORMAL_TREE, HAY_PILE, ...), for FeatureJigsawPiece.
bool placeNamedFeature(World& world, JavaRandom& rng, const std::string& feature, BlockPos pos);

}  // namespace mc::gen
