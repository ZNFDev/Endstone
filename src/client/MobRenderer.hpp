#pragma once
#include <string>

#include <raylib.h>

#include "entity/Mob.hpp"

namespace mc::client {

void loadMobTextures(const std::string& assetsRoot);
void unloadMobTextures();
// Draws a mob inside BeginMode3D; `brightness` 0..1 from the light where it stands.
void drawVehicle(Vector3 pos,float yaw,bool boat,const std::string& item,float stroke);
void drawItemFrame(Vector3 pos, int face, ItemId item, int rotation, Texture2D atlas);
void drawShulkerBullet(Vector3 pos,float age);
void drawDragon(Vector3 pos, float yaw, float age);
void drawEndCrystal(Vector3 pos, float age);
void drawCrystalBeam(Vector3 from, Vector3 to);
void drawEndGatewayFaces(Vector3 center);
void drawMob(const entity::Mob& m, float alpha, float brightness);

// ArrowRenderer (inside BeginMode3D); yaw / pitch in degrees
void drawArrow(double x, double y, double z, float yaw, float pitch, float brightness);
// EvokerFangsRenderer: the animated bone jaws rising from the ground (progress 0..1).
void drawEvokerFangs(double x, double y, double z, float yawDeg, float progress, float brightness);

// First-person right arm for an empty hand (inside BeginMode3D with the camera at the origin looking down -z)
void drawFirstPersonArm(float swingProgress, float equipProgress, float brightness);

// PlayerRenderer / PlayerModel (default skin, steve.png)
struct PlayerPose {
    float bodyYaw = 0, headYaw = 0, pitch = 0;  // degrees (headYaw absolute)
    float swing = 0, swingAmount = 0, age = 0;
    bool sneaking = false, elytra = false, gliding = false;
};
// `root` = the 3x4 transform (row-major) the entity renderer starts from: a world translation, or a GUI mapping.
// `gui` uses InventoryScreen's lighting.
void drawPlayer(const float root[12], const PlayerPose& pose, float brightness, bool gui);

}  // namespace mc::client
