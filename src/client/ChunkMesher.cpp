#include "client/ChunkMesher.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "client/TextureAtlas.hpp"
#include "world/Biome.hpp"
#include "world/Block.hpp"
#include "world/BlockModel.hpp"
#include "world/Fluids.hpp"
#include "world/World.hpp"

namespace mc::client {

namespace {

constexpr int S = MeshSnapshot::kSpan;
constexpr int kMaxVerts = 65000;

inline int I(int x, int y, int z) { return (y * S + z) * S + x; }

// Corners of each face, counter-clockwise when seen from outside, starting bottom-left.
constexpr int kCorner[6][4][3] = {
    /* Down  */ {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}},
    /* Up    */ {{0, 1, 0}, {0, 1, 1}, {1, 1, 1}, {1, 1, 0}},
    /* North */ {{1, 0, 0}, {0, 0, 0}, {0, 1, 0}, {1, 1, 0}},
    /* South */ {{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}},
    /* West  */ {{0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0}},
    /* East  */ {{1, 0, 1}, {1, 0, 0}, {1, 1, 0}, {1, 1, 1}},
};
constexpr float kFaceShade[6] = {0.5f, 1.0f, 0.8f, 0.8f, 0.6f, 0.6f};
constexpr float kAoFactor[4] = {0.55f, 0.72f, 0.87f, 1.0f};
constexpr int kNormalAxis[6] = {1, 1, 2, 2, 0, 0};  // axis index (x=0,y=1,z=2) of each face normal

struct Rgb { float r, g, b; };

Rgb unpack(uint32_t c) { return {((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f}; }

// RedstoneWireBlock.colorMultiplier (1.14): white dust texture tinted by the wire's power.
Rgb redstoneColor(int power) {
    const float f = static_cast<float>(power) / 15.0f;
    const float r = power == 0 ? 0.3f : f * 0.6f + 0.4f;
    return {r, std::max(0.0f, f * f * 0.7f - 0.5f), std::max(0.0f, f * f * 0.6f - 0.7f)};
}

// ----------------------------------------------------------------------------- build context
struct Context {
    const MeshSnapshot& snap;
    std::vector<uint8_t> sky;
    std::vector<uint8_t> blk;  // block light
    uint8_t opacity[kMaxBlockIds];
    uint8_t emission[kMaxBlockIds];
    bool opaque[kMaxBlockIds];
    bool waterLike[kMaxBlockIds];  // water and waterlogged plants (hide water faces)
    ChunkPos chunk;
    static constexpr int kTints = static_cast<int>(Tint::Redstone) + 1;  // every Tint value
    Rgb tintCache[kTints][256];
    bool tintKnown[kTints][256];

    explicit Context(const MeshSnapshot& s) : snap(s), chunk(s.pos) {
        for (int i = 0; i < kMaxBlockIds; ++i) {
            const bool valid = i < blockCount();
            opacity[i] = valid ? blockInfo(i).lightOpacity : 0;
            emission[i] = valid ? blockInfo(i).lightEmission : 0;
            opaque[i] = valid ? blockInfo(i).opaque : false;
            waterLike[i] = i == static_cast<int>(BlockId::Water) || (valid && blockInfo(i).waterlogged);
        }
        std::memset(tintKnown, 0, sizeof(tintKnown));
    }

    uint16_t block(int x, int y, int z) const {
        if (y < 0) return static_cast<uint16_t>(BlockId::Stone);
        if (y >= kChunkHeight) return 0;
        return snap.blocks[I(x, y, z)];
    }
    bool isOpaque(int x, int y, int z) const { return opaque[block(x, y, z)]; }
    int light(int x, int y, int z) const {
        if (y >= kChunkHeight) return 15;
        if (y < 0) return 0;
        return sky[I(x, y, z)];
    }
    int blockLight(int x, int y, int z) const {
        if (y < 0 || y >= kChunkHeight) return 0;
        return blk[I(x, y, z)];
    }

    Rgb tint(Tint t, int lx, int lz) {
        if (t == Tint::None) return {1, 1, 1};
        if (t == Tint::Redstone) return redstoneColor(15);  // per-quad override in emitModel
        const int ti = static_cast<int>(t), key = lz * 16 + lx;
        if (tintKnown[ti][key]) return tintCache[ti][key];
        Rgb out{1, 1, 1};
        if (t == Tint::LilyPad) out = unpack(0x71C35C);
        else if (t == Tint::BirchFoliage) out = unpack(0x80A755);
        else if (t == Tint::SpruceFoliage) out = unpack(0x619961);
        else {
            float r = 0, g = 0, b = 0;
            for (int dz = -2; dz <= 2; ++dz)  // default biome blend: 5x5 columns
                for (int dx = -2; dx <= 2; ++dx) {
                    const BiomeInfo& bi = biomeInfo(static_cast<BiomeId>(snap.biomes[(lz + 16 + dz) * S + lx + 16 + dx]));
                    Rgb u;
                    if (t == Tint::Water) u = unpack(bi.waterColor);
                    else if (t == Tint::Grass) {
                        if (bi.grassColor) u = unpack(bi.grassColor);
                        else {
                            Rgb8 c = sampleColormap(true, bi.temperature, bi.downfall);
                            if (bi.darkForestTint) {  // DarkForestBiome.getGrassColor
                                const uint32_t v = (c.r << 16) | (c.g << 8) | c.b;
                                const uint32_t m = (((v & 0xFEFEFE) + 0x28340A) >> 1);
                                c = {static_cast<uint8_t>(m >> 16), static_cast<uint8_t>(m >> 8), static_cast<uint8_t>(m)};
                            }
                            u = {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f};
                        }
                    } else {
                        if (bi.foliageColor) u = unpack(bi.foliageColor);
                        else { const Rgb8 c = sampleColormap(false, bi.temperature, bi.downfall); u = {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f}; }
                    }
                    r += u.r; g += u.g; b += u.b;
                }
            out = {r / 25, g / 25, b / 25};
        }
        tintKnown[ti][key] = true;
        return tintCache[ti][key] = out;
    }
};

void computeSkyLight(Context& c) {
    const auto& blocks = c.snap.blocks;
    c.sky.assign(static_cast<size_t>(S) * kChunkHeight * S, 0);
    int shadowTop = 0;
    for (int z = 0; z < S; ++z) {
        for (int x = 0; x < S; ++x) {
            int level = 15;
            for (int y = kChunkHeight - 1; y >= 0; --y) {
                const int op = c.opacity[blocks[I(x, y, z)]];
                if (op > 0) {
                    level = std::max(0, level - op);
                    shadowTop = std::max(shadowTop, y);
                }
                c.sky[I(x, y, z)] = static_cast<uint8_t>(level);
            }
        }
    }

    // Flood fill sideways / downwards into shadowed areas.
    std::vector<int32_t> queue;
    queue.reserve(1 << 16);
    const int maxY = std::min(kChunkHeight - 1, shadowTop + 1);
    auto canGive = [&](int fromLevel, int nx, int ny, int nz) {
        const int op = c.opacity[blocks[I(nx, ny, nz)]];
        return op < 15 && fromLevel - std::max(1, op) > c.sky[I(nx, ny, nz)];
    };
    for (int y = 0; y <= maxY; ++y) {
        for (int z = 1; z < S - 1; ++z) {
            for (int x = 1; x < S - 1; ++x) {
                const int L = c.sky[I(x, y, z)];
                if (L <= 1) continue;
                if (canGive(L, x - 1, y, z) || canGive(L, x + 1, y, z) || canGive(L, x, y, z - 1) ||
                    canGive(L, x, y, z + 1) || (y > 0 && canGive(L, x, y - 1, z)) ||
                    (y < kChunkHeight - 1 && canGive(L, x, y + 1, z)))
                    queue.push_back(I(x, y, z));
            }
        }
    }
    static const int dx[6] = {-1, 1, 0, 0, 0, 0}, dy[6] = {0, 0, 0, 0, -1, 1}, dz[6] = {0, 0, -1, 1, 0, 0};
    for (size_t head = 0; head < queue.size(); ++head) {
        const int cell = queue[head];
        const int x = cell % S, z = (cell / S) % S, y = cell / (S * S);
        const int L = c.sky[cell];
        for (int i = 0; i < 6; ++i) {
            const int nx = x + dx[i], ny = y + dy[i], nz = z + dz[i];
            if (nx < 0 || nx >= S || nz < 0 || nz >= S || ny < 0 || ny >= kChunkHeight) continue;
            const int op = c.opacity[blocks[I(nx, ny, nz)]];
            if (op >= 15) continue;
            const int nl = L - std::max(1, op);
            if (nl > c.sky[I(nx, ny, nz)]) {
                c.sky[I(nx, ny, nz)] = static_cast<uint8_t>(nl);
                queue.push_back(I(nx, ny, nz));
            }
        }
    }
}

// Block light: flood fill from every emitter in the 3x3-chunk snapshot (emitters reach 14 blocks, so the centre chunk
// sees every light that can touch it).
void computeBlockLight(Context& c) {
    const auto& blocks = c.snap.blocks;
    c.blk.assign(static_cast<size_t>(S) * kChunkHeight * S, 0);
    std::vector<int32_t> queue;
    for (size_t i = 0; i < blocks.size(); ++i)
        if (const uint8_t e = c.emission[blocks[i]]) {
            c.blk[i] = e;
            queue.push_back(static_cast<int32_t>(i));
        }
    if (queue.empty()) return;
    static const int dx[6] = {-1, 1, 0, 0, 0, 0}, dy[6] = {0, 0, 0, 0, -1, 1}, dz[6] = {0, 0, -1, 1, 0, 0};
    for (size_t head = 0; head < queue.size(); ++head) {
        const int cell = queue[head];
        const int x = cell % S, z = (cell / S) % S, y = cell / (S * S);
        const int L = c.blk[cell];
        if (L <= 1) continue;
        for (int i = 0; i < 6; ++i) {
            const int nx = x + dx[i], ny = y + dy[i], nz = z + dz[i];
            if (nx < 0 || nx >= S || nz < 0 || nz >= S || ny < 0 || ny >= kChunkHeight) continue;
            const int op = c.opacity[blocks[I(nx, ny, nz)]];
            if (op >= 15) continue;
            const int nl = L - std::max(1, op);
            if (nl > c.blk[I(nx, ny, nz)]) {
                c.blk[I(nx, ny, nz)] = static_cast<uint8_t>(nl);
                queue.push_back(I(nx, ny, nz));
            }
        }
    }
}

// ----------------------------------------------------------------------------- geometry output
struct Builder {
    std::vector<MeshBatch>* batches;

    void quad(const float p[4][3], const float uv[4][2], const uint8_t col[4][4], bool flip, const float* block = nullptr) {
        if (batches->empty() || (*batches).back().positions.size() / 3 + 4 > kMaxVerts) batches->emplace_back();
        MeshBatch& b = batches->back();
        const uint16_t base = static_cast<uint16_t>(b.positions.size() / 3);
        for (int i = 0; i < 4; ++i) {
            b.positions.insert(b.positions.end(), p[i], p[i] + 3);
            b.uvs.insert(b.uvs.end(), uv[i], uv[i] + 2);
            b.colors.insert(b.colors.end(), col[i], col[i] + 4);
            b.light2.push_back(block ? block[i] : 0.0f);
            b.light2.push_back(0.0f);
        }
        static const uint16_t normal[6] = {0, 1, 2, 0, 2, 3}, flipped[6] = {1, 2, 3, 1, 3, 0};
        for (uint16_t i : flip ? flipped : normal) b.indices.push_back(base + i);
    }
};

uint8_t toByte(float v) { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

struct FaceParams {
    int face;
    Tile tile;
    Tint tint;
    float offset = 0.0f;      // push the quad outwards (overlay layers)
    bool ambientOcclusion = true;
    int rot = 0;              // 1 = rotate the texture by 90 degrees
    float topHeight = 1.0f;   // for liquids
    bool emissive = false;    // lava: ignore sky light
    bool selfLight = false;   // use this cell's light (vines) instead of the cell across the face
};

void emitFace(Builder& out, Context& ctx, int rx, int ry, int rz, const FaceParams& fp) {
    const int f = fp.face;
    const int nx = rx + kFaceDx[f], ny = ry + kFaceDy[f], nz = rz + kFaceDz[f];
    const int axis = kNormalAxis[f];
    const int tA = (axis + 1) % 3, tB = (axis + 2) % 3;
    const TileUV uv = tileUV(fp.tile);
    const Rgb tint = ctx.tint(fp.tint, rx - 16, rz - 16);
    const int centerLight = fp.emissive ? 15 : (fp.selfLight ? ctx.light(rx, ry, rz) : ctx.light(nx, ny, nz));
    const int centerBlock = fp.emissive ? 15 : (fp.selfLight ? ctx.blockLight(rx, ry, rz) : ctx.blockLight(nx, ny, nz));
    float blockAvg[4];

    float pos[4][3], tex[4][2];
    uint8_t col[4][4];
    float ao[4];
    const int wx = ctx.chunk.x * 16 + (rx - 16), wz = ctx.chunk.z * 16 + (rz - 16);

    for (int v = 0; v < 4; ++v) {
        const int* c = kCorner[f][v];
        float py = static_cast<float>(c[1]);
        if (c[1] == 1) py = fp.topHeight;
        pos[v][0] = wx + c[0] + kFaceDx[f] * fp.offset;
        pos[v][1] = ry + py + kFaceDy[f] * fp.offset;
        pos[v][2] = wz + c[2] + kFaceDz[f] * fp.offset;

        if (f >= FaceNorth) {
            static const float su[4] = {0, 1, 1, 0}, sv[4] = {1, 1, 0, 0};
            const float fu = fp.rot ? sv[v] : su[v], fv = fp.rot ? 1.0f - su[v] : sv[v];
            tex[v][0] = uv.u0 + (uv.u1 - uv.u0) * fu;
            tex[v][1] = uv.v0 + (uv.v1 - uv.v0) * fv;
        } else {
            const float fu = fp.rot ? static_cast<float>(c[2]) : static_cast<float>(c[0]);
            const float fv = fp.rot ? 1.0f - static_cast<float>(c[0]) : static_cast<float>(c[2]);
            tex[v][0] = uv.u0 + (uv.u1 - uv.u0) * fu;
            tex[v][1] = uv.v0 + (uv.v1 - uv.v0) * fv;
        }

        float lightAvg = static_cast<float>(centerLight);
        blockAvg[v] = static_cast<float>(centerBlock);
        float aoFactor = 1.0f;
        if (fp.ambientOcclusion) {
            int da[3] = {0, 0, 0}, db[3] = {0, 0, 0};
            da[tA] = c[tA] ? 1 : -1;
            db[tB] = c[tB] ? 1 : -1;
            const bool o1 = ctx.isOpaque(nx + da[0], ny + da[1], nz + da[2]);
            const bool o2 = ctx.isOpaque(nx + db[0], ny + db[1], nz + db[2]);
            const bool oc = ctx.isOpaque(nx + da[0] + db[0], ny + da[1] + db[1], nz + da[2] + db[2]);
            const int level = (o1 && o2) ? 0 : 3 - (o1 + o2 + oc);
            aoFactor = kAoFactor[level];
            const int l1 = o1 ? centerLight : ctx.light(nx + da[0], ny + da[1], nz + da[2]);
            const int l2 = o2 ? centerLight : ctx.light(nx + db[0], ny + db[1], nz + db[2]);
            const int lc = (o1 && o2) || oc ? centerLight
                                            : ctx.light(nx + da[0] + db[0], ny + da[1] + db[1], nz + da[2] + db[2]);
            lightAvg = fp.emissive ? 15.0f : (centerLight + l1 + l2 + lc) * 0.25f;
            const int b1 = o1 ? centerBlock : ctx.blockLight(nx + da[0], ny + da[1], nz + da[2]);
            const int b2 = o2 ? centerBlock : ctx.blockLight(nx + db[0], ny + db[1], nz + db[2]);
            const int bc = (o1 && o2) || oc ? centerBlock : ctx.blockLight(nx + da[0] + db[0], ny + da[1] + db[1], nz + da[2] + db[2]);
            blockAvg[v] = fp.emissive ? 15.0f : (centerBlock + b1 + b2 + bc) * 0.25f;
        }
        ao[v] = aoFactor;
        const float shade = kFaceShade[f] * aoFactor;
        col[v][0] = toByte(tint.r * shade);
        col[v][1] = toByte(tint.g * shade);
        col[v][2] = toByte(tint.b * shade);
        col[v][3] = toByte(lightAvg / 15.0f);
    }
    for (float& b : blockAvg) b /= 15.0f;
    out.quad(pos, tex, col, ao[0] + ao[2] < ao[1] + ao[3], blockAvg);
}

void emitCross(Builder& out, Context& ctx, int rx, int ry, int rz, const BlockInfo& info, int id) {
    const TileUV uv = tileUV(info.top);
    const Rgb tint = ctx.tint(info.topTint, rx - 16, rz - 16);
    const int wx = ctx.chunk.x * 16 + (rx - 16), wz = ctx.chunk.z * 16 + (rz - 16);
    float jx = 0, jz = 0;
    if (id == static_cast<int>(BlockId::TallGrass)) {  // small deterministic offset, like vanilla
        const uint32_t h = static_cast<uint32_t>(wx) * 3129871u ^ static_cast<uint32_t>(wz) * 116129781u;
        jx = (static_cast<int>(h & 15) - 7.5f) / 30.0f;
        jz = (static_cast<int>((h >> 4) & 15) - 7.5f) / 30.0f;
    }
    const uint8_t l = toByte(ctx.light(rx, ry, rz) / 15.0f);
    const float bl = ctx.blockLight(rx, ry, rz) / 15.0f;
    const float blk4[4] = {bl, bl, bl, bl};
    const uint8_t c8[4] = {toByte(tint.r * 0.95f), toByte(tint.g * 0.95f), toByte(tint.b * 0.95f), l};
    uint8_t col[4][4];
    for (auto& c : col) std::memcpy(c, c8, 4);

    const float planes[2][4] = {{0.1f, 0.1f, 0.9f, 0.9f}, {0.1f, 0.9f, 0.9f, 0.1f}};  // x0 z0 x1 z1
    for (const auto& pl : planes) {
        const float x0 = wx + pl[0] + jx, z0 = wz + pl[1] + jz, x1 = wx + pl[2] + jx, z1 = wz + pl[3] + jz;
        const float y0 = static_cast<float>(ry), y1 = ry + 1.0f;
        const float front[4][3] = {{x0, y0, z0}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z0}};
        const float uvF[4][2] = {{uv.u0, uv.v1}, {uv.u1, uv.v1}, {uv.u1, uv.v0}, {uv.u0, uv.v0}};
        out.quad(front, uvF, col, false, blk4);
        const float back[4][3] = {{x1, y0, z1}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z1}};
        const float uvB[4][2] = {{uv.u0, uv.v1}, {uv.u1, uv.v1}, {uv.u1, uv.v0}, {uv.u0, uv.v0}};
        out.quad(back, uvB, col, false, blk4);
    }
}

// Baked resource-pack model: quads with cullfaces are hidden by opaque neighbours and lit from that side;
// the rest use this cell's light. Directional shading as in vanilla (unless the element sets shade=false).
void emitModel(Builder& out, Context& ctx, int rx, int ry, int rz, const BlockInfo& info) {
    const BakedModel& m = bakedModel(info.model);
    const int wx = ctx.chunk.x * 16 + (rx - 16), wz = ctx.chunk.z * 16 + (rz - 16);
    const Rgb tint = info.topTint == Tint::Redstone ? redstoneColor(info.tintPower)
                                                    : ctx.tint(info.topTint, rx - 16, rz - 16);
    const int own = ctx.light(rx, ry, rz);
    for (const ModelQuad& q : m.quads) {
        int light = own, blockL = ctx.blockLight(rx, ry, rz);
        if (q.cull >= 0) {
            const int nx = rx + kFaceDx[q.cull], ny = ry + kFaceDy[q.cull], nz = rz + kFaceDz[q.cull];
            if (ctx.isOpaque(nx, ny, nz)) continue;
            light = std::max(own, ctx.light(nx, ny, nz));
            blockL = std::max(blockL, ctx.blockLight(nx, ny, nz));
        }
        if (info.lightEmission) blockL = std::max<int>(blockL, info.lightEmission);
        const float bl = blockL / 15.0f;
        const float blk4[4] = {bl, bl, bl, bl};
        const float shade = q.shade ? kFaceShade[q.face] : 1.0f;
        const float r = q.tint ? tint.r : 1.0f, g = q.tint ? tint.g : 1.0f, b = q.tint ? tint.b : 1.0f;
        const uint8_t c8[4] = {toByte(r * shade), toByte(g * shade), toByte(b * shade), toByte(light / 15.0f)};
        uint8_t col[4][4];
        for (auto& c : col) std::memcpy(c, c8, 4);
        const TileUV uv = tileUV(q.tile);
        float pos[4][3], tex[4][2];
        for (int v = 0; v < 4; ++v) {
            pos[v][0] = wx + q.pos[v][0];
            pos[v][1] = ry + q.pos[v][1];
            pos[v][2] = wz + q.pos[v][2];
            tex[v][0] = uv.u0 + (uv.u1 - uv.u0) * q.uv[v][0];
            tex[v][1] = uv.v0 + (uv.v1 - uv.v0) * q.uv[v][1];
        }
        out.quad(pos, tex, col, false, blk4);
    }
}

// FluidBlockRenderer.render: corner heights averaged over the four cells around each corner, a flowing top
// texture turned along the flow, sides cut at the corner heights, faces hidden next to the same fluid.
void emitFluid(Builder& out, Context& ctx, int rx, int ry, int rz, const BlockInfo& info, int id) {
    const FluidState fs = fluidState(static_cast<BlockId>(id));
    if (fs.empty()) return;
    const bool lava = fs.type == FluidType::Lava;
    const BlockInfo& fi = blockInfo(lava ? BlockId::Lava : BlockId::Water);  // still / flow tiles
    auto fluidAt = [&](int x, int y, int z) { return fluidState(static_cast<BlockId>(ctx.block(x, y, z))); };
    auto same = [&](int x, int y, int z) { return fluidAt(x, y, z).type == fs.type; };
    auto hidden = [&](int x, int y, int z) { return same(x, y, z) || ctx.opaque[ctx.block(x, y, z)]; };
    const bool up = !same(rx, ry + 1, rz);
    const bool down = !hidden(rx, ry - 1, rz);
    const bool side[4] = {!hidden(rx, ry, rz - 1), !hidden(rx, ry, rz + 1), !hidden(rx - 1, ry, rz), !hidden(rx + 1, ry, rz)};
    if (!up && !down && !side[0] && !side[1] && !side[2] && !side[3]) return;

    auto corner = [&](int px, int pz) {  // getFluidHeight
        float f = 0.0f;
        int n = 0;
        for (int j = 0; j < 4; ++j) {
            const int bx = px - (j & 1), bz = pz - ((j >> 1) & 1);
            if (same(bx, ry + 1, bz)) return 1.0f;
            const FluidState o = fluidAt(bx, ry, bz);
            if (o.type == fs.type) {
                const float h = o.height();
                if (h >= 0.8f) { f += h * 10.0f; n += 10; }
                else { f += h; ++n; }
            } else if (!blockInfo(ctx.block(bx, ry, bz)).materialSolid) {
                ++n;
            }
        }
        return n ? f / static_cast<float>(n) : 0.0f;
    };
    float h00 = corner(rx, rz), h01 = corner(rx, rz + 1), h11 = corner(rx + 1, rz + 1), h10 = corner(rx + 1, rz);

    const Rgb tint = lava ? Rgb{1, 1, 1} : ctx.tint(info.topTint == Tint::Water ? info.topTint : Tint::Water, rx - 16, rz - 16);
    const int wx = ctx.chunk.x * 16 + (rx - 16), wz = ctx.chunk.z * 16 + (rz - 16);
    auto lightOf = [&](int x, int y, int z, float& sky, float& blk) {  // getCombinedLightUpMax
        sky = lava ? 1.0f : std::max(ctx.light(x, y, z), ctx.light(x, y + 1, z)) / 15.0f;
        blk = lava ? 1.0f : std::max(ctx.blockLight(x, y, z), ctx.blockLight(x, y + 1, z)) / 15.0f;
    };
    auto emit = [&](const float p[4][3], const float uv[4][2], float shade, float sky, float blk, bool both) {
        uint8_t col[4][4];
        for (auto& c : col) { c[0] = toByte(tint.r * shade); c[1] = toByte(tint.g * shade); c[2] = toByte(tint.b * shade); c[3] = toByte(sky); }
        const float b4[4] = {blk, blk, blk, blk};
        out.quad(p, uv, col, false, b4);
        if (both) {
            const float rp[4][3] = {{p[0][0], p[0][1], p[0][2]}, {p[3][0], p[3][1], p[3][2]}, {p[2][0], p[2][1], p[2][2]}, {p[1][0], p[1][1], p[1][2]}};
            const float ruv[4][2] = {{uv[0][0], uv[0][1]}, {uv[3][0], uv[3][1]}, {uv[2][0], uv[2][1]}, {uv[1][0], uv[1][1]}};
            out.quad(rp, ruv, col, false, b4);
        }
    };
    auto U = [](const TileUV& t, float u) { return t.u0 + (t.u1 - t.u0) * u / 16.0f; };
    auto V = [](const TileUV& t, float v) { return t.v0 + (t.v1 - t.v0) * v / 16.0f; };
    const TileUV still = tileUV(fi.top), flow = tileUV(fi.side);

    if (up && !(ctx.opaque[ctx.block(rx, ry + 1, rz)] && std::min(std::min(h00, h01), std::min(h11, h10)) >= 1.0f)) {
        h00 -= 0.001f; h01 -= 0.001f; h11 -= 0.001f; h10 -= 0.001f;
        float fx = 0, fz = 0;
        fluidFlow([&](int x, int y, int z) { return static_cast<BlockId>(ctx.block(x, y, z)); }, rx, ry, rz, fx, fz);
        float uv[4][2];
        if (fx == 0.0f && fz == 0.0f) {
            const float u[4] = {0, 0, 16, 16}, v[4] = {0, 16, 16, 0};
            for (int i = 0; i < 4; ++i) { uv[i][0] = U(still, u[i]); uv[i][1] = V(still, v[i]); }
        } else {
            const float a = std::atan2(fz, fx) - 1.5707964f, s = std::sin(a) * 0.25f, c = std::cos(a) * 0.25f;
            const float u[4] = {8 + (-c - s) * 16, 8 + (-c + s) * 16, 8 + (c + s) * 16, 8 + (c - s) * 16};
            const float v[4] = {8 + (-c + s) * 16, 8 + (c + s) * 16, 8 + (c - s) * 16, 8 + (-c - s) * 16};
            for (int i = 0; i < 4; ++i) { uv[i][0] = U(flow, u[i]); uv[i][1] = V(flow, v[i]); }
        }
        const float p[4][3] = {{float(wx), ry + h00, float(wz)}, {float(wx), ry + h01, wz + 1.0f}, {wx + 1.0f, ry + h11, wz + 1.0f}, {wx + 1.0f, ry + h10, float(wz)}};
        float sky, blk;
        lightOf(rx, ry, rz, sky, blk);
        emit(p, uv, 1.0f, sky, blk, true);
    }
    if (down) {
        const float p[4][3] = {{float(wx), float(ry), wz + 1.0f}, {float(wx), float(ry), float(wz)}, {wx + 1.0f, float(ry), float(wz)}, {wx + 1.0f, float(ry), wz + 1.0f}};
        const float uv[4][2] = {{still.u0, still.v1}, {still.u0, still.v0}, {still.u1, still.v0}, {still.u1, still.v1}};
        float sky, blk;
        lightOf(rx, ry - 1, rz, sky, blk);
        emit(p, uv, 0.5f, sky, blk, false);
    }
    for (int l = 0; l < 4; ++l) {
        if (!side[l]) continue;
        float ha, hb, x0, z0, x1, z1;
        int nx = rx, nz = rz;
        const float e = 0.001f;
        if (l == 0) { ha = h00; hb = h10; x0 = 0; x1 = 1; z0 = z1 = e; nz -= 1; }
        else if (l == 1) { ha = h11; hb = h01; x0 = 1; x1 = 0; z0 = z1 = 1 - e; nz += 1; }
        else if (l == 2) { ha = h01; hb = h00; x0 = x1 = e; z0 = 1; z1 = 0; nx -= 1; }
        else { ha = h10; hb = h11; x0 = x1 = 1 - e; z0 = 0; z1 = 1; nx += 1; }
        const float p[4][3] = {{wx + x0, ry + ha, wz + z0}, {wx + x1, ry + hb, wz + z1}, {wx + x1, float(ry), wz + z1}, {wx + x0, float(ry), wz + z0}};
        const float uv[4][2] = {{U(flow, 0), V(flow, (1 - ha) * 8)}, {U(flow, 8), V(flow, (1 - hb) * 8)}, {U(flow, 8), V(flow, 8)}, {U(flow, 0), V(flow, 8)}};
        float sky, blk;
        lightOf(nx, ry, nz, sky, blk);
        emit(p, uv, l < 2 ? 0.8f : 0.6f, sky, blk, true);
    }
}

}  // namespace

// ----------------------------------------------------------------------------- public API
MeshSnapshot makeSnapshot(const World& world, ChunkPos pos, uint32_t version) {
    MeshSnapshot s;
    s.pos = pos;
    s.version = version;
    s.blocks.assign(static_cast<size_t>(S) * kChunkHeight * S, 0);
    s.biomes.assign(S * S, static_cast<uint8_t>(BiomeId::Plains));
    for (int cz = 0; cz < 3; ++cz) {
        for (int cx = 0; cx < 3; ++cx) {
            const Chunk* c = world.getChunk(pos.x + cx - 1, pos.z + cz - 1);
            if (!c) continue;
            for (int y = 0; y < kChunkHeight; ++y)
                for (int z = 0; z < 16; ++z)
                    std::memcpy(&s.blocks[I(cx * 16, y, cz * 16 + z)], c->data() + ((y << 8) | (z << 4)), 16 * sizeof(uint16_t));
            for (int z = 0; z < 16; ++z)
                for (int x = 0; x < 16; ++x)
                    s.biomes[(cz * 16 + z) * S + cx * 16 + x] = static_cast<uint8_t>(c->biome(x, z));
        }
    }
    if (const Chunk* center = world.getChunk(pos.x, pos.z))
        for (int i = 0; i < kSectionCount; ++i) s.sectionEmpty[i] = center->sectionEmpty(i);
    else
        s.sectionEmpty.fill(true);
    return s;
}

ChunkMeshResult buildChunkMesh(const MeshSnapshot& snap) {
    ChunkMeshResult result;
    result.pos = snap.pos;
    result.version = snap.version;

    Context ctx(snap);
    computeSkyLight(ctx);
    computeBlockLight(ctx);

    for (int sec = 0; sec < kSectionCount; ++sec) {
        if (snap.sectionEmpty[sec]) continue;
        Builder opaque{&result.sections[sec].opaque};
        Builder water{&result.sections[sec].water};

        for (int y = sec * 16; y < sec * 16 + 16; ++y) {
            for (int z = 0; z < 16; ++z) {
                for (int x = 0; x < 16; ++x) {
                    const int rx = x + 16, rz = z + 16;
                    const uint16_t id = snap.blocks[I(rx, y, rz)];
                    if (id == 0) continue;
                    const BlockInfo& info = blockInfo(id);
                    if (info.shape == RenderShape::None) continue;  // barrier, end_portal/gateway: no block-model geometry

                    if (info.shape == RenderShape::Liquid) {
                        emitFluid(info.translucent ? water : opaque, ctx, rx, y, rz, info, id);
                        continue;
                    }
                    if (ctx.waterLike[id] || fluidState(static_cast<BlockId>(id)).type == FluidType::Water)  // waterlogged
                        emitFluid(water, ctx, rx, y, rz, info, id);
                    if (info.shape == RenderShape::Model) {
                        emitModel(info.translucent ? water : opaque, ctx, rx, y, rz, info);
                        continue;
                    }
                    if (info.shape == RenderShape::Cross) {
                        emitCross(opaque, ctx, rx, y, rz, info, id);
                        continue;
                    }
                    if (info.shape == RenderShape::Wall) {  // vine: a plane just inside the face it is attached to, both sides
                        const int f = info.wallFace;
                        const int opp = f ^ 1;
                        emitFace(opaque, ctx, rx, y, rz, {f, info.top, info.topTint, -0.0625f, false, 0, 1.0f, false, true});
                        emitFace(opaque, ctx, rx, y, rz, {opp, info.top, info.topTint, -0.9375f, false, 0, 1.0f, false, true});
                        continue;
                    }
                    if (info.shape == RenderShape::Flat) {  // lily pad: one flat quad just above the water
                        emitFace(opaque, ctx, rx, y, rz, {FaceUp, info.top, info.topTint, 0.0f, false, 0, 0.0156f});
                        continue;
                    }
                    const bool isLayer = info.shape == RenderShape::Layer;
                    const bool translucent = info.translucent;

                    for (int f = 0; f < 6; ++f) {
                        const uint16_t nid = ctx.block(rx + kFaceDx[f], y + kFaceDy[f], rz + kFaceDz[f]);
                        if (ctx.opaque[nid]) continue;
                        if (info.cullSame && nid == id) continue;
                        const Tile tile = info.tileFor(f);
                        const Tint tint = f == FaceUp ? info.topTint : info.sideTint;
                        Builder& target = translucent ? water : opaque;
                        emitFace(target, ctx, rx, y, rz, {f, tile, tint, 0.0f, true, info.uvRot[f], isLayer ? 0.125f : 1.0f});
                        if (f >= FaceNorth && info.sideOverlay != kNoTile)
                            emitFace(opaque, ctx, rx, y, rz, {f, info.sideOverlay, info.topTint, 0.002f});
                    }
                }
            }
        }
    }
    return result;
}

}  // namespace mc::client
