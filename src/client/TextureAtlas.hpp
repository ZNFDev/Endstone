#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include <raylib.h>

#include "world/Block.hpp"

namespace mc::client {

constexpr int kAtlasTiles = 64;  // tiles per row (1024 x 1024 atlas, room for 4096 textures)
constexpr int kTilePixels = 16;
constexpr int kAtlasPixels = kAtlasTiles * kTilePixels;

struct TileUV { float u0, v0, u1, v1; };
TileUV tileUV(Tile tile);        // slightly inset to avoid bleeding from neighbouring tiles
Rectangle tileRect(Tile tile);   // pixel rectangle in the atlas (2D drawing)

struct Rgb8 { uint8_t r, g, b; };

// grass.png / foliage.png: biome colour lookup by temperature and downfall (ColorizerGrass).
Rgb8 sampleColormap(bool grass, float temperature, float downfall);

// Loads textures from an unpacked vanilla resource pack (the `assets` folder) and stitches the
// block textures into one atlas. Animated textures (water, ...) are advanced by tickAnimations().
class TextureAtlas {
public:
    ~TextureAtlas();
    // Returns false (with a message) if the pack cannot be found.
    bool init(const std::string& assetsDir, std::string& error);

    bool exists(const std::string& blockTexture) const;  // block texture name, or "item/x" for textures/item
    std::string texturePath(const std::string& name) const;
    Tile tile(const std::string& blockTexture);   // loads on first use
    void finalize();                              // upload to the GPU; call after all tile() calls
    void tickAnimations();                        // once per game tick
    Texture2D texture() const { return texture_; }
    const std::string& root() const { return root_; }

private:
    struct Animation {
        Tile tile;
        int frames, frameTime, counter = 0, current = 0;
        std::vector<uint8_t> pixels;   // frames * 16*16*4
    };
    std::string root_;
    Image image_{};
    Texture2D texture_{};
    bool finalized_ = false;
    int next_ = 0;
    std::unordered_map<std::string, Tile> tiles_;
    std::vector<Animation> animations_;
};

}  // namespace mc::client
