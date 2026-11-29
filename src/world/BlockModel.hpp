#pragma once
// Resource-pack block models: reads blockstates/<block>.json + models/block/*.json (parent chains, texture
// variables, elements with per-face uv / uv rotation / cullface / tintindex / shade, element rotation with
// rescale, variant x/y rotation, multipart) and bakes them into quads in block-local space (0..1).
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace mc {

using Tile = uint16_t;

struct ModelQuad {
    float pos[4][3];   // counter-clockwise seen from the front, block-local 0..1
    float uv[4][2];    // 0..1 inside the tile
    Tile tile = 0;
    int8_t cull = -1;  // Face that hides this quad when the neighbour there is opaque, or -1
    int8_t face = 1;   // facing used for directional shading
    bool shade = true;
    bool tint = false;
};

struct BakedModel {
    std::vector<ModelQuad> quads;
    bool ambientOcclusion = true;
};

using ModelTileResolver = std::function<Tile(const std::string& textureName)>;

// Folder that contains blockstates/ and models/ (the unpacked resource pack). Empty = models disabled.
void setModelRoot(const std::string& root);
bool modelsAvailable();
void clearBakedModels();

// Bakes the block state `block` with properties `props` ("facing" -> "north", ...). For variants, the entry
// whose key properties all match is used (first model of a weighted list). For multipart, every matching
// part is added. Returns a model id, or -1 if the files are missing.
int bakeBlockState(const std::string& block, const std::map<std::string, std::string>& props, const ModelTileResolver& tile);

// A plain box (coordinates in 1/16 block) with one texture on every face; for blocks without JSON geometry.
int bakeBox(const std::array<float, 3>& from, const std::array<float, 3>& to, Tile tile);

// ItemTransformVec3f for the GUI (display.gui): vanilla block.json default
struct GuiTransform {
    float rotation[3] = {30.0f, 225.0f, 0.0f};
    float translation[3] = {0.0f, 0.0f, 0.0f};
    float scale[3] = {0.625f, 0.625f, 0.625f};
};
// Bakes models/item/<item>.json when it is a 3D (element) model and reads its GUI transform; -1 for flat (layer0)
// items and tile-entity rendered ones (chests, beds...), whose `gui` still receives the chain's transform.
int bakeItemModel(const std::string& item, const ModelTileResolver& tile, GuiTransform& gui);

const BakedModel& bakedModel(int id);

}  // namespace mc
