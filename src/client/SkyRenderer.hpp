#pragma once
#include <string>
#include <vector>

#include <raylib.h>

namespace mc::client {

// Sun, moon, stars and clouds, drawn from the resource pack (environment/*.png).
class SkyRenderer {
public:
    ~SkyRenderer();
    bool load(const std::string& assetsRoot);
    // Both must be called inside BeginMode3D().
    void drawCelestials(const Camera3D& cam, long long worldTime, float daylight);
    void drawClouds(const Camera3D& cam, long long worldTime, float partialTick, float daylight, int renderDistance);

private:
    Texture2D sun_{}, moon_{};
    std::vector<bool> clouds_;           // 256 x 256 cell mask from clouds.png
    std::vector<Vector3> stars_;         // unit directions
    bool loaded_ = false;
};

}  // namespace mc::client
