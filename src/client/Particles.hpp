#pragma once
// Lightweight billboard particles: block-break shards, smoke, flame, splash, crits, hearts and explosions.
// Uses the block atlas for textured particles and flat colours for the rest.
#include <raylib.h>

#include "world/Block.hpp"

namespace mc::client::particles {

void init(Texture2D atlas);
void shutdown();
void tick(float dt);
void draw(const Camera3D& camera, float alpha);

void blockBreak(BlockId state, double x, double y, double z, int count = 12);
void smoke(double x, double y, double z, int count = 4);
void flame(double x, double y, double z, int count = 2);
void splash(double x, double y, double z, int count = 8);
void crit(double x, double y, double z, int count = 8);
void heart(double x, double y, double z, int count = 3);
void explosion(double x, double y, double z, int count = 24);

}  // namespace mc::client::particles
