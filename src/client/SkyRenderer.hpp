#pragma once
#include <string>
#include <vector>

#include <raylib.h>

namespace mc {
class World;
}

namespace mc::client {

// Sun, moon, stars and clouds, drawn from the resource pack (environment/*.png).
class SkyRenderer {
public:
    ~SkyRenderer();
    bool load(const std::string& assetsRoot);
    // All must be called inside BeginMode3D().
    void drawCelestials(const Camera3D& cam, long long worldTime, float daylight);
    void drawClouds(const Camera3D& cam, long long worldTime, float partialTick, float daylight, int renderDistance);
    // RenderEndSky: a fixed starfield cube (end_sky.png), drawn before terrain.
    void drawEndSky(const Camera3D& cam);
    // EndPortalTileEntityRenderer: layered starfield top faces of nearby end_portal blocks.
    void drawEndPortalFaces(const Camera3D& cam, class World& world);

private:
    Texture2D sun_{}, moon_{}, endSky_{}, endPortal_{};
    std::vector<bool> clouds_;           // 256 x 256 cell mask from clouds.png
    std::vector<Vector3> stars_;         // unit directions
    bool loaded_ = false;
};

}  // namespace mc::client
