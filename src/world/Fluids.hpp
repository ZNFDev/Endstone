#pragma once
// Fluids (1.14 FlowingFluid / WaterFluid / LavaFluid / FlowingFluidBlock): the fluid state of every block state
// (water and lava blocks by their "level", waterlogged blocks, underwater plants), spreading on scheduled ticks,
// sources multiplying, lava meeting water, and the heights / flow vector the renderer needs.
#include <cmath>
#include <cstdint>

#include "core/JavaRandom.hpp"
#include "core/Types.hpp"
#include "world/Block.hpp"

namespace mc {

class World;

enum class FluidType : uint8_t { Empty, Water, Lava };

struct FluidState {
    FluidType type = FluidType::Empty;
    uint8_t level = 0;     // 1..8 (IFluidState.getLevel: sources are 8)
    bool falling = false;
    bool source = false;
    bool empty() const { return type == FluidType::Empty; }
    bool operator==(const FluidState& o) const { return type == o.type && level == o.level && falling == o.falling && source == o.source; }
    bool operator!=(const FluidState& o) const { return !(*this == o); }
    float height() const { return level / 9.0f; }  // IFluidState.func_223408_f
};

FluidState fluidState(BlockId state);
// FlowingFluid.getBlockState: water / lava with the matching "level"
BlockId fluidBlock(const FluidState& f);
// Fluid.getTickRate: water 5, lava 30 (overworld)
int fluidTickRate(FluidType t);

// FlowingFluid.tick (scheduled fluid tick at `pos`).
void fluidTick(World& w, BlockPos pos, JavaRandom& rng);
// FlowingFluidBlock.reactWithNeighbors: lava touching water becomes obsidian / cobblestone. Returns false if it reacted.
bool fluidReact(World& w, BlockPos pos);

// FluidBlockRenderer helpers (height of a fluid cell, 0..1, with fluid above counting as full)
float fluidActualHeight(BlockId self, BlockId above);
// FlowingFluid.getFlow: horizontal flow (x, z) of the fluid in cell (x, y, z), `get(x, y, z)` reads block states.
template <class Get>
void fluidFlow(Get get, int x, int y, int z, float& fx, float& fz) {
    const FluidState self = fluidState(get(x, y, z));
    double d0 = 0, d1 = 0;
    static constexpr int kDx[4] = {0, 1, 0, -1}, kDz[4] = {-1, 0, 1, 0};  // north, east, south, west
    for (int d = 0; d < 4; ++d) {
        const int nx = x + kDx[d], nz = z + kDz[d];
        const BlockId ns = get(nx, y, nz);
        const FluidState f = fluidState(ns);
        if (!f.empty() && f.type != self.type) continue;  // isSameOrEmpty
        float h = f.height(), f1 = 0.0f;
        if (h == 0.0f) {
            if (!blockInfo(ns).materialBlocksMovement) {
                const FluidState below = fluidState(get(nx, y - 1, nz));
                if (below.empty() || below.type == self.type) {
                    h = below.height();
                    if (h > 0.0f) f1 = self.height() - (h - 0.8888889f);
                }
            }
        } else if (h > 0.0f) {
            f1 = self.height() - h;
        }
        if (f1 != 0.0f) { d0 += kDx[d] * f1; d1 += kDz[d] * f1; }
    }
    const double len = std::sqrt(d0 * d0 + d1 * d1);
    fx = len > 1e-4 ? static_cast<float>(d0 / len) : 0.0f;
    fz = len > 1e-4 ? static_cast<float>(d1 / len) : 0.0f;
}

}  // namespace mc
