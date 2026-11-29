#include "client/TextureAtlas.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

namespace mc::client {

namespace {

struct Colormaps {
    std::vector<uint8_t> grass, foliage;  // 256*256*3
    bool loaded = false;
};
Colormaps g_colormaps;

bool loadColormap(const std::string& path, std::vector<uint8_t>& out) {
    Image img = LoadImage(path.c_str());
    if (!img.data) return false;
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if (img.width != 256 || img.height != 256) { UnloadImage(img); return false; }
    out.resize(256 * 256 * 3);
    const uint8_t* src = static_cast<const uint8_t*>(img.data);
    for (int i = 0; i < 256 * 256; ++i) {
        out[i * 3] = src[i * 4]; out[i * 3 + 1] = src[i * 4 + 1]; out[i * 3 + 2] = src[i * 4 + 2];
    }
    UnloadImage(img);
    return true;
}

int readFrameTime(const std::string& mcmetaPath) {
    std::ifstream f(mcmetaPath);
    if (!f) return 1;
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string s = ss.str();
    const size_t p = s.find("\"frametime\"");
    if (p == std::string::npos) return 1;
    const size_t colon = s.find(':', p);
    return colon == std::string::npos ? 1 : std::max(1, std::atoi(s.c_str() + colon + 1));
}

bool fileExists(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return f.good();
}

}  // namespace

TileUV tileUV(Tile tile) {
    const float inset = 0.02f / kAtlasPixels;
    const float s = 1.0f / kAtlasTiles;
    const float u = (tile % kAtlasTiles) * s, v = (tile / kAtlasTiles) * s;
    return {u + inset, v + inset, u + s - inset, v + s - inset};
}

Rectangle tileRect(Tile tile) {
    return {static_cast<float>((tile % kAtlasTiles) * kTilePixels), static_cast<float>((tile / kAtlasTiles) * kTilePixels),
            static_cast<float>(kTilePixels), static_cast<float>(kTilePixels)};
}

Rgb8 sampleColormap(bool grass, float temperature, float downfall) {
    if (!g_colormaps.loaded) return {120, 190, 80};
    temperature = std::clamp(temperature, 0.0f, 1.0f);
    downfall = std::clamp(downfall, 0.0f, 1.0f) * temperature;
    const int x = static_cast<int>((1.0f - temperature) * 255.0f);
    const int y = static_cast<int>((1.0f - downfall) * 255.0f);
    const auto& map = grass ? g_colormaps.grass : g_colormaps.foliage;
    const size_t i = (static_cast<size_t>(y) * 256 + x) * 3;
    return {map[i], map[i + 1], map[i + 2]};
}

TextureAtlas::~TextureAtlas() {
    if (image_.data) UnloadImage(image_);
    if (finalized_) UnloadTexture(texture_);
}

bool TextureAtlas::init(const std::string& assetsDir, std::string& error) {
    root_ = assetsDir;
    if (!root_.empty() && root_.back() != '/' && root_.back() != '\\') root_ += '/';
    if (!fileExists(root_ + "textures/block/stone.png")) {
        error = "resource pack not found at '" + assetsDir + "' (expected textures/block/stone.png)";
        return false;
    }
    g_colormaps.loaded = loadColormap(root_ + "textures/colormap/grass.png", g_colormaps.grass) &&
                         loadColormap(root_ + "textures/colormap/foliage.png", g_colormaps.foliage);
    if (!g_colormaps.loaded) { error = "could not read textures/colormap/{grass,foliage}.png"; return false; }

    image_ = GenImageColor(kAtlasPixels, kAtlasPixels, BLANK);
    // Tile 0 is the "missing texture" checkerboard (also used for unknown names).
    uint8_t* px = static_cast<uint8_t*>(image_.data);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) {
            const bool a = ((x / 8) + (y / 8)) % 2 == 0;
            uint8_t* p = px + (y * kAtlasPixels + x) * 4;
            p[0] = a ? 248 : 0; p[1] = 0; p[2] = a ? 248 : 0; p[3] = 255;
        }
    next_ = 1;
    return true;
}

// "stone" -> textures/block/stone.png; names with a folder ("item/stick", "entity/...") are relative to textures/
std::string TextureAtlas::texturePath(const std::string& name) const {
    if (name.find('/') != std::string::npos) return root_ + "textures/" + name + ".png";
    return root_ + "textures/block/" + name + ".png";
}

bool TextureAtlas::exists(const std::string& name) const {
    return tiles_.count(name) || fileExists(texturePath(name));
}

Tile TextureAtlas::tile(const std::string& name) {
    auto it = tiles_.find(name);
    if (it != tiles_.end()) return it->second;
    const std::string path = texturePath(name);
    Image img = LoadImage(path.c_str());
    if (!img.data || img.width < 16 || next_ >= kAtlasTiles * kAtlasTiles) {
        if (img.data) UnloadImage(img);
        return tiles_[name] = 0;
    }
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const Tile t = static_cast<Tile>(next_++);
    tiles_[name] = t;

    // Textures taller than wide are animation strips: the first frame goes into the atlas.
    const int frameSize = img.width;
    const int frames = std::max(1, img.height / frameSize);
    const uint8_t* src = static_cast<const uint8_t*>(img.data);
    uint8_t* dst = static_cast<uint8_t*>(image_.data);
    const int ox = (t % kAtlasTiles) * kTilePixels, oy = (t / kAtlasTiles) * kTilePixels;
    // Higher-resolution packs are point-sampled down to 16x16.
    const int step = std::max(1, frameSize / kTilePixels);
    auto copyFrame = [&](int frame, uint8_t* out, int outStride, bool toAtlas) {
        for (int y = 0; y < kTilePixels; ++y)
            for (int x = 0; x < kTilePixels; ++x) {
                const uint8_t* s = src + ((frame * frameSize + y * step) * img.width + x * step) * 4;
                uint8_t* d = toAtlas ? out + ((oy + y) * kAtlasPixels + ox + x) * 4 : out + (y * outStride + x) * 4;
                std::memcpy(d, s, 4);
            }
    };
    copyFrame(0, dst, 0, true);
    if (frames > 1) {
        Animation a;
        a.tile = t;
        a.frames = frames;
        a.frameTime = readFrameTime(path + ".mcmeta");
        a.pixels.resize(static_cast<size_t>(frames) * 16 * 16 * 4);
        for (int f = 0; f < frames; ++f) copyFrame(f, a.pixels.data() + static_cast<size_t>(f) * 16 * 16 * 4, 16, false);
        animations_.push_back(std::move(a));
    }
    UnloadImage(img);
    return t;
}

void TextureAtlas::finalize() {
    if (finalized_) return;
    texture_ = LoadTextureFromImage(image_);
    SetTextureFilter(texture_, TEXTURE_FILTER_POINT);
    SetTextureWrap(texture_, TEXTURE_WRAP_CLAMP);
    finalized_ = true;
}

void TextureAtlas::tickAnimations() {
    if (!finalized_) return;
    for (Animation& a : animations_) {
        if (++a.counter < a.frameTime) continue;
        a.counter = 0;
        a.current = (a.current + 1) % a.frames;
        UpdateTextureRec(texture_, tileRect(a.tile), a.pixels.data() + static_cast<size_t>(a.current) * 16 * 16 * 4);
    }
}

}  // namespace mc::client
