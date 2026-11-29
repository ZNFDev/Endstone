#include "client/ItemIcons.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <utility>
#include <vector>

#include <rlgl.h>

#include "client/TextureAtlas.hpp"

namespace mc::client::icons {

namespace {

constexpr float kPi = 3.14159265f;

// ---------------------------------------------------------------------------------------------------------------
// small affine math (column vectors, GL order: M = M * T applies T first)

using V3 = std::array<float, 3>;

struct Mat {
    float m[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    Mat operator*(const Mat& b) const {
        Mat r;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 4; ++j) {
                float s = j == 3 ? m[i][3] : 0.0f;
                for (int k = 0; k < 3; ++k) s += m[i][k] * b.m[k][j];
                r.m[i][j] = s;
            }
        return r;
    }
    V3 point(const V3& p) const {
        V3 r;
        for (int i = 0; i < 3; ++i) r[i] = m[i][0] * p[0] + m[i][1] * p[1] + m[i][2] * p[2] + m[i][3];
        return r;
    }
    V3 dir(const V3& p) const {  // normals: every scale used here is uniform up to sign, so the linear part works
        V3 r;
        for (int i = 0; i < 3; ++i) r[i] = m[i][0] * p[0] + m[i][1] * p[1] + m[i][2] * p[2];
        const float len = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
        if (len > 1e-6f)
            for (float& c : r) c /= len;
        return r;
    }
};

Mat T(float x, float y, float z) {
    Mat r;
    r.m[0][3] = x;
    r.m[1][3] = y;
    r.m[2][3] = z;
    return r;
}
Mat S(float x, float y, float z) {
    Mat r;
    r.m[0][0] = x;
    r.m[1][1] = y;
    r.m[2][2] = z;
    return r;
}
Mat S(float s) { return S(s, s, s); }
// glRotatef(deg, axis) for a unit axis
Mat R(float deg, int axis) {
    const float a = deg * kPi / 180.0f, c = std::cos(a), s = std::sin(a);
    Mat r;
    const int i = (axis + 1) % 3, j = (axis + 2) % 3;
    r.m[i][i] = c;
    r.m[i][j] = -s;
    r.m[j][i] = s;
    r.m[j][j] = c;
    return r;
}

// ---------------------------------------------------------------------------------------------------------------
// icon geometry in item space (ItemRenderer.renderItem, after its translate(-0.5, -0.5, -0.5))

struct IconQuad {
    V3 p[4];
    float uv[4][2];
    V3 n;
    int tex = -1;  // >= 0: index into g_tex; < 0: block atlas tile (-1 - tile)
    bool tint = false;
};

std::string g_root;
std::vector<Texture2D> g_tex;
std::map<std::string, int> g_texByName;

int entityTexture(const std::string& name) {
    if (auto it = g_texByName.find(name); it != g_texByName.end()) return it->second;
    int id = -1;
    const std::string path = g_root + "textures/" + name + ".png";
    if (FileExists(path.c_str())) {
        Texture2D t = LoadTexture(path.c_str());
        if (t.id) {
            SetTextureFilter(t, TEXTURE_FILTER_POINT);
            g_tex.push_back(t);
            id = static_cast<int>(g_tex.size()) - 1;
        }
    }
    g_texByName[name] = id;
    return id;
}

// LayeredColorMaskTexture for a plain banner: banner_base with the "base" pattern mask filled in the dye colour
int bannerTexture(const std::string& color, int rgb) {
    const std::string key = "#banner_" + color;
    if (auto it = g_texByName.find(key); it != g_texByName.end()) return it->second;
    int id = -1;
    Image base = LoadImage((g_root + "textures/entity/banner_base.png").c_str());
    Image mask = LoadImage((g_root + "textures/entity/banner/base.png").c_str());
    if (base.data && mask.data && base.width == mask.width && base.height == mask.height) {
        ImageFormat(&base, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        ImageFormat(&mask, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        auto* dst = static_cast<unsigned char*>(base.data);
        const auto* msk = static_cast<const unsigned char*>(mask.data);
        const int dye[3] = {(rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255};
        for (int i = 0; i < base.width * base.height; ++i) {
            if (msk[i * 4 + 3] == 0) continue;
            const float a = msk[i * 4] / 255.0f;  // the mask's red channel is the pattern's alpha
            for (int c = 0; c < 3; ++c) {
                const float src = dst[i * 4 + c] * dye[c] / 255.0f;
                dst[i * 4 + c] = static_cast<unsigned char>(src * a + dst[i * 4 + c] * (1.0f - a));
            }
        }
        Texture2D t = LoadTextureFromImage(base);
        SetTextureFilter(t, TEXTURE_FILTER_POINT);
        g_tex.push_back(t);
        id = static_cast<int>(g_tex.size()) - 1;
    }
    if (base.data) UnloadImage(base);
    if (mask.data) UnloadImage(mask);
    g_texByName[key] = id;
    return id;
}

// RendererModel / ModelBox (1.14 entity models). Model space is in pixels; render(0.0625) scales to blocks.
struct Box {
    float x, y, z;
    int dx, dy, dz;
    int u, v;
    float delta = 0.0f;
    bool mirror = false;
};
struct Part {
    std::vector<Box> boxes;
    V3 rp{0, 0, 0};
    V3 angle{0, 0, 0};  // radians
    std::vector<Part> children;
    Part(std::vector<Box> b, V3 r = {0, 0, 0}, V3 a = {0, 0, 0}, std::vector<Part> c = {})
        : boxes(std::move(b)), rp(r), angle(a), children(std::move(c)) {}
};

struct ModelBuilder {
    std::vector<IconQuad>& out;
    int tex;
    float texW, texH;

    void box(const Mat& M, const Box& b) {
        float x0 = b.x - b.delta, y0 = b.y - b.delta, z0 = b.z - b.delta;
        float x1 = b.x + b.dx + b.delta, y1 = b.y + b.dy + b.delta, z1 = b.z + b.dz + b.delta;
        if (b.mirror) std::swap(x0, x1);
        const V3 v[8] = {{x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0},
                         {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}};
        const int u = b.u, w = b.v, dx = b.dx, dy = b.dy, dz = b.dz;
        struct F { int vi[4]; int u1, v1, u2, v2; };
        const F faces[6] = {
            {{5, 1, 2, 6}, u + dz + dx, w + dz, u + dz + dx + dz, w + dz + dy},
            {{0, 4, 7, 3}, u, w + dz, u + dz, w + dz + dy},
            {{5, 4, 0, 1}, u + dz, w, u + dz + dx, w + dz},
            {{2, 3, 7, 6}, u + dz + dx, w + dz, u + dz + dx + dx, w},
            {{1, 0, 3, 2}, u + dz, w + dz, u + dz + dx, w + dz + dy},
            {{4, 5, 6, 7}, u + dz + dx + dz, w + dz, u + dz + dx + dz + dx, w + dz + dy},
        };
        const V3 c{(x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2};
        for (const F& f : faces) {
            IconQuad q;
            q.tex = tex;
            const float us[4] = {static_cast<float>(f.u2), static_cast<float>(f.u1), static_cast<float>(f.u1), static_cast<float>(f.u2)};
            const float vs[4] = {static_cast<float>(f.v1), static_cast<float>(f.v1), static_cast<float>(f.v2), static_cast<float>(f.v2)};
            V3 fc{0, 0, 0};
            for (int i = 0; i < 4; ++i) {
                const V3& p = v[f.vi[i]];
                for (int k = 0; k < 3; ++k) fc[k] += p[k] / 4.0f;
                q.p[i] = M.point({p[0] / 16.0f, p[1] / 16.0f, p[2] / 16.0f});
                q.uv[i][0] = us[i] / texW;
                q.uv[i][1] = vs[i] / texH;
            }
            // outward normal of the box face
            V3 n{0, 0, 0};
            int axis = 0;
            float best = -1.0f;
            for (int k = 0; k < 3; ++k) {
                const float h = std::fabs(fc[k] - c[k]) / std::max(1e-3f, std::fabs((k == 0 ? x1 - x0 : k == 1 ? y1 - y0 : z1 - z0)) / 2);
                if (h > best) { best = h; axis = k; }
            }
            n[axis] = fc[axis] >= c[axis] ? 1.0f : -1.0f;
            q.n = M.dir(n);
            out.push_back(q);
        }
    }

    void part(const Mat& M, const Part& p) {
        Mat m = M * T(p.rp[0] / 16.0f, p.rp[1] / 16.0f, p.rp[2] / 16.0f);
        if (p.angle[2] != 0) m = m * R(p.angle[2] * 180.0f / kPi, 2);
        if (p.angle[1] != 0) m = m * R(p.angle[1] * 180.0f / kPi, 1);
        if (p.angle[0] != 0) m = m * R(p.angle[0] * 180.0f / kPi, 0);
        for (const Box& b : p.boxes) box(m, b);
        for (const Part& c : p.children) part(m, c);
    }
};

bool endsWith(const std::string& s, const std::string& e) { return s.size() >= e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0; }

struct Dye { const char* name; int rgb; };
// DyeColor colorValue
constexpr Dye kDyes[16] = {{"white", 16383998}, {"orange", 16351261}, {"magenta", 13061821}, {"light_blue", 3847130},
                           {"yellow", 16701501}, {"lime", 8439583}, {"pink", 15961002}, {"gray", 4673362},
                           {"light_gray", 10329495}, {"cyan", 1481884}, {"purple", 8991416}, {"blue", 3949738},
                           {"brown", 8606770}, {"green", 6192150}, {"red", 11546150}, {"black", 1908001}};

const Dye* dyePrefix(const std::string& n) {
    const Dye* best = nullptr;
    for (const Dye& d : kDyes)
        if (n.rfind(std::string(d.name) + "_", 0) == 0 && (!best || std::strlen(d.name) > std::strlen(best->name))) best = &d;
    return best;
}

// ItemStackTileEntityRenderer.renderByItem, with each tile-entity renderer's renderAsItem transform
void entityQuads(const std::string& n, std::vector<IconQuad>& out) {
    const Mat M0 = T(-0.5f, -0.5f, -0.5f);
    if (n == "chest" || n == "trapped_chest" || n == "ender_chest") {
        const int tex = entityTexture(n == "chest" ? "entity/chest/normal" : n == "trapped_chest" ? "entity/chest/trapped" : "entity/chest/ender");
        if (tex < 0) return;
        ModelBuilder mb{out, tex, 64, 64};
        const Mat m = M0 * T(0, 1, 1) * S(1, -1, -1);  // facing south: no rotation
        mb.part(m, Part{{{0, -5, -14, 14, 5, 14, 0, 0}}, {1, 7, 15}});
        mb.part(m, Part{{{-1, -2, -15, 2, 4, 1, 0, 0}}, {8, 7, 15}});
        mb.part(m, Part{{{0, 0, 0, 14, 10, 14, 0, 19}}, {1, 6, 1}});
    } else if (endsWith(n, "shulker_box")) {
        const Dye* d = dyePrefix(n);
        const int tex = entityTexture(d ? std::string("entity/shulker/shulker_") + d->name : "entity/shulker/shulker");
        if (tex < 0) return;
        ModelBuilder mb{out, tex, 64, 64};
        const Mat m = M0 * T(0.5f, 1.5f, 0.5f) * S(1, -1, -1) * T(0, 1, 0) * S(0.9995f) * T(0, -1, 0);
        mb.part(m, Part{{{-8, -8, -8, 16, 8, 16, 0, 28}}, {0, 24, 0}});
        mb.part(m, Part{{{-8, -16, -8, 16, 12, 16, 0, 0}}, {0, 24, 0}});
    } else if (endsWith(n, "_bed")) {
        const Dye* d = dyePrefix(n);
        const int tex = d ? entityTexture(std::string("entity/bed/") + d->name) : -1;
        if (tex < 0) return;
        ModelBuilder mb{out, tex, 64, 64};
        for (int head = 1; head >= 0; --head) {
            const Mat m = M0 * T(0, 0.5625f, head ? 0.0f : -1.0f) * R(90, 0) * T(0.5f, 0.5f, 0.5f) * R(180, 2) * T(-0.5f, -0.5f, -0.5f);
            if (head) {
                mb.part(m, Part{{{0, 0, 0, 16, 16, 6, 0, 0}}});
                mb.part(m, Part{{{0, 6, 0, 3, 3, 3, 50, 6}}, {0, 0, 0}, {kPi / 2, 0, kPi / 2}});
                mb.part(m, Part{{{-16, 6, 0, 3, 3, 3, 50, 18}}, {0, 0, 0}, {kPi / 2, 0, kPi}});
            } else {
                mb.part(m, Part{{{0, 0, 0, 16, 16, 6, 0, 22}}});
                mb.part(m, Part{{{0, 6, -16, 3, 3, 3, 50, 0}}, {0, 0, 0}, {kPi / 2, 0, 0}});
                mb.part(m, Part{{{-16, 6, -16, 3, 3, 3, 50, 12}}, {0, 0, 0}, {kPi / 2, 0, kPi * 1.5f}});
            }
        }
    } else if (n == "skeleton_skull" || n == "wither_skeleton_skull" || n == "creeper_head" || n == "zombie_head" || n == "player_head") {
        const bool humanoid = n == "zombie_head" || n == "player_head";
        const int tex = entityTexture(n == "skeleton_skull" ? "entity/skeleton/skeleton" : n == "wither_skeleton_skull" ? "entity/skeleton/wither_skeleton"
                                      : n == "creeper_head" ? "entity/creeper/creeper" : n == "zombie_head" ? "entity/zombie/zombie" : "entity/steve");
        if (tex < 0) return;
        ModelBuilder mb{out, tex, 64, humanoid ? 64.0f : 32.0f};
        const Mat m = M0 * T(0.5f, 0, 0.5f) * S(-1, -1, 1);
        Part head{{{-4, -8, -4, 8, 8, 8, 0, 0}}, {0, 0, 0}, {0, kPi, 0}};
        if (humanoid) head.boxes.push_back({-4, -8, -4, 8, 8, 8, 32, 0, 0.25f});
        mb.part(m, head);
    } else if (n == "dragon_head") {
        const int tex = entityTexture("entity/enderdragon/dragon");
        if (tex < 0) return;
        ModelBuilder mb{out, tex, 256, 256};
        const Mat m = M0 * T(0.5f, 0, 0.5f) * S(-1, -1, 1) * T(0, -0.374375f, 0) * S(0.75f);
        Part jaw{{{-6, 0, -16, 12, 4, 16, 176, 65}}, {0, 4, -8}, {0.2f, 0, 0}};
        Part head{{{-6, -1, -24, 12, 5, 16, 176, 44},
                   {-8, -8, -10, 16, 16, 16, 112, 30},
                   {-5, -12, -4, 2, 4, 6, 0, 0, 0, true},
                   {-5, -3, -22, 2, 2, 4, 112, 0, 0, true},
                   {3, -12, -4, 2, 4, 6, 0, 0},
                   {3, -3, -22, 2, 2, 4, 112, 0}},
                  {0, 0, 0},
                  {0, kPi, 0},
                  {jaw}};
        mb.part(m, head);
    } else if (n == "shield") {
        const int tex = entityTexture("entity/shield_base_nopattern");
        if (tex < 0) return;
        ModelBuilder mb{out, tex, 64, 64};
        const Mat m = M0 * S(1, -1, -1);
        mb.part(m, Part{{{-6, -11, -2, 12, 22, 1, 0, 0}}});
        mb.part(m, Part{{{-1, -3, -1, 2, 6, 6, 26, 0}}});
    } else if (n == "conduit") {
        const int tex = entityTexture("entity/conduit/base");
        if (tex < 0) return;
        ModelBuilder mb{out, tex, 32, 16};
        mb.part(M0 * T(0.5f, 0.5f, 0.5f), Part{{{-3, -3, -3, 6, 6, 6, 0, 0}}});
    } else if (endsWith(n, "_banner")) {
        const Dye* d = dyePrefix(n);
        const int tex = d ? bannerTexture(d->name, d->rgb) : -1;
        if (tex < 0) return;
        ModelBuilder mb{out, tex, 64, 64};
        const Mat m = M0 * T(0.5f, 0.5f, 0.5f) * S(2.0f / 3.0f, -2.0f / 3.0f, -2.0f / 3.0f);
        mb.part(m, Part{{{-10, 0, -2, 20, 40, 1, 0, 0}}, {0, -32, 0}, {-0.0025f * kPi, 0, 0}});
        mb.part(m, Part{{{-1, -30, -1, 2, 42, 2, 44, 0}}});
        mb.part(m, Part{{{-10, -32, -1, 20, 2, 2, 0, 42}}});
    }
}

void bakedQuads(const BakedModel& m, std::vector<IconQuad>& out) {
    for (const ModelQuad& mq : m.quads) {
        IconQuad q;
        for (int v = 0; v < 4; ++v) {
            q.p[v] = {mq.pos[v][0] - 0.5f, mq.pos[v][1] - 0.5f, mq.pos[v][2] - 0.5f};
            q.uv[v][0] = mq.uv[v][0];
            q.uv[v][1] = mq.uv[v][1];
        }
        static constexpr float kN[6][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}};
        q.n = {kN[mq.face][0], kN[mq.face][1], kN[mq.face][2]};
        q.tex = -1 - static_cast<int>(mq.tile);  // block atlas tile, encoded as -1 - tile
        q.tint = mq.tint;
        out.push_back(q);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// colours

Color tintColor(Tint t) {
    Rgb8 c{255, 255, 255};
    switch (t) {
        case Tint::Grass: c = sampleColormap(true, 0.5f, 1.0f); break;   // GrassColors.get(0.5, 1.0)
        case Tint::Foliage: c = {0x48, 0xB5, 0x18}; break;               // FoliageColors.getDefault()
        case Tint::BirchFoliage: c = {0x80, 0xA7, 0x55}; break;
        case Tint::SpruceFoliage: c = {0x61, 0x99, 0x61}; break;
        case Tint::Water: c = {0x3F, 0x76, 0xE4}; break;
        case Tint::LilyPad: c = {0x71, 0xC3, 0x5C}; break;
        default: break;
    }
    return {c.r, c.g, c.b, 255};
}

Color rgbColor(int rgb) {
    return {static_cast<unsigned char>((rgb >> 16) & 255), static_cast<unsigned char>((rgb >> 8) & 255), static_cast<unsigned char>(rgb & 255), 255};
}

// ---------------------------------------------------------------------------------------------------------------
// GUI rendering

// RenderHelper.enableGUIStandardItemLighting: LIGHT0/LIGHT1 under rotate(-30, y) * rotate(165, x), GUI eye space
V3 guiLight(V3 l) {
    const float len = std::sqrt(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
    for (float& c : l) c /= len;
    return (R(-30, 1) * R(165, 0)).point(l);
}

// ItemRenderer.renderItemModelIntoGUI: translate(x+8, y+8) scale(16, -16, 16), display.gui (translate, rotate x/y/z,
// scale), then the item-space quads; fixed-function lighting with ambient 0.4 and two 0.6 diffuse lights.
// `u` is pixels per GUI pixel, (x, y) the slot's top-left corner; eye z grows toward the viewer.
void emitIcon(const ItemInfo& it, const std::vector<IconQuad>& quads, Texture2D atlas, float x, float y, float u) {
    static const V3 L0 = guiLight({0.2f, 1.0f, -0.7f}), L1 = guiLight({-0.2f, 1.0f, 0.7f});
    const GuiTransform& g = it.gui;
    V3 t, sc;
    for (int i = 0; i < 3; ++i) {
        t[i] = std::clamp(g.translation[i] / 16.0f, -5.0f, 5.0f);
        sc[i] = std::clamp(g.scale[i], -4.0f, 4.0f);
    }
    const Mat model = T(t[0], t[1], t[2]) * R(g.rotation[0], 0) * R(g.rotation[1], 1) * R(g.rotation[2], 2) * S(sc[0], sc[1], sc[2]);
    const Color tint = tintColor(it.iconTint);
    for (const IconQuad& q : quads) {
        float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
        unsigned texId;
        if (q.tex < 0) {
            const TileUV tu = tileUV(static_cast<Tile>(-1 - q.tex));
            u0 = tu.u0; v0 = tu.v0; u1 = tu.u1; v1 = tu.v1;
            texId = atlas.id;
        } else {
            texId = g_tex[static_cast<size_t>(q.tex)].id;
        }
        V3 n = model.dir(q.n);
        n[1] = -n[1];
        const float light = std::min(1.0f, 0.4f + 0.6f * std::max(0.0f, n[0] * L0[0] + n[1] * L0[1] + n[2] * L0[2]) +
                                               0.6f * std::max(0.0f, n[0] * L1[0] + n[1] * L1[1] + n[2] * L1[2]));
        const Color base = q.tint ? tint : WHITE;
        rlSetTexture(texId);
        rlBegin(RL_QUADS);
        rlColor4ub(static_cast<unsigned char>(base.r * light), static_cast<unsigned char>(base.g * light), static_cast<unsigned char>(base.b * light), 255);
        for (int v = 0; v < 4; ++v) {
            const V3 p = model.point(q.p[v]);
            rlTexCoord2f(u0 + (u1 - u0) * q.uv[v][0], v0 + (v1 - v0) * q.uv[v][1]);
            rlVertex3f(x + (8.0f + p[0] * 16.0f) * u, y + (8.0f - p[1] * 16.0f) * u, p[2] * 16.0f * u);
        }
        rlEnd();
    }
}

const char* kIconVs = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
uniform mat4 mvp;
out vec2 fragTexCoord;
out vec4 fragColor;
void main() {
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";
// alphaFunc(GREATER, 0.1) like ItemRenderer
const char* kIconFs = R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
out vec4 finalColor;
void main() {
    vec4 c = texture(texture0, fragTexCoord) * fragColor;
    if (c.a <= 0.1) discard;
    finalColor = c;
}
)";

struct Cache {
    RenderTexture2D rt{};
    Shader shader{};
    int cell = 0, cols = 0;
    unsigned atlasId = 0;
    std::vector<int> slot;  // per item: cell index, or -1
} g_cache;

// item-space model geometry, shared by the GUI icon cache and the world renderer (held / dropped items)
std::vector<std::vector<IconQuad>> g_geo;

void buildGeometry() {
    if (g_geo.size() == static_cast<size_t>(itemCount())) return;
    g_geo.assign(static_cast<size_t>(itemCount()), {});
    for (int i = 0; i < itemCount(); ++i) {
        const ItemInfo& it = itemInfo(static_cast<ItemId>(i));
        if (it.flatIcon) continue;
        if (it.entityIcon) entityQuads(it.name, g_geo[i]);
        if (g_geo[i].empty() && it.model >= 0) bakedQuads(bakedModel(it.model), g_geo[i]);
    }
}

}  // namespace

void load(const std::string& root) {
    g_root = root;
    if (!g_root.empty() && g_root.back() != '/') g_root += '/';
}

void unload() {
    if (g_cache.rt.id) UnloadRenderTexture(g_cache.rt);
    if (g_cache.shader.id) UnloadShader(g_cache.shader);
    g_cache = Cache{};
    g_geo.clear();
    for (Texture2D& t : g_tex) UnloadTexture(t);
    g_tex.clear();
    g_texByName.clear();
}

void prepare(Texture2D atlas, int s) {
    const int cell = 16 * s;
    if (g_cache.cell == cell && g_cache.atlasId == atlas.id) return;
    if (g_cache.rt.id) UnloadRenderTexture(g_cache.rt);
    if (!g_cache.shader.id) g_cache.shader = LoadShaderFromMemory(kIconVs, kIconFs);
    g_cache.cell = cell;
    g_cache.atlasId = atlas.id;

    // geometry first (entity textures load here, outside texture mode)
    buildGeometry();
    g_cache.slot.assign(static_cast<size_t>(itemCount()), -1);
    int n = 0;
    for (int i = 0; i < itemCount(); ++i)
        if (!g_geo[i].empty()) g_cache.slot[i] = n++;
    g_cache.cols = std::max(1, std::min(n, 4096 / cell));
    const int rows = std::max(1, (n + g_cache.cols - 1) / g_cache.cols);
    g_cache.rt = LoadRenderTexture(g_cache.cols * cell, rows * cell);
    SetTextureFilter(g_cache.rt.texture, TEXTURE_FILTER_POINT);

    BeginTextureMode(g_cache.rt);
    ClearBackground(BLANK);
    rlMatrixMode(RL_PROJECTION);
    rlLoadIdentity();
    rlOrtho(0, g_cache.rt.texture.width, g_cache.rt.texture.height, 0, -1000.0, 1000.0);
    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();
    rlEnableDepthTest();
    rlDisableBackfaceCulling();
    rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD);
    BeginBlendMode(BLEND_CUSTOM_SEPARATE);
    BeginShaderMode(g_cache.shader);
    for (int i = 0; i < itemCount(); ++i) {
        const int c = g_cache.slot[i];
        if (c < 0) continue;
        emitIcon(itemInfo(static_cast<ItemId>(i)), g_geo[i], atlas, static_cast<float>(c % g_cache.cols * cell), static_cast<float>(c / g_cache.cols * cell),
                 static_cast<float>(s));
    }
    rlSetTexture(0);
    EndShaderMode();
    EndBlendMode();
    rlEnableBackfaceCulling();
    rlDisableDepthTest();
    EndTextureMode();
}

bool source(Texture2D atlas, ItemId item, Texture2D& tex, Rectangle& src, Color& tint, bool& premultiplied) {
    const ItemInfo& it = itemInfo(item);
    if (item < g_cache.slot.size() && g_cache.slot[item] >= 0) {
        const int c = g_cache.slot[item], cell = g_cache.cell;
        const float H = static_cast<float>(g_cache.rt.texture.height);
        tex = g_cache.rt.texture;
        src = {static_cast<float>(c % g_cache.cols * cell), H - static_cast<float>(c / g_cache.cols * cell) - cell, static_cast<float>(cell), -static_cast<float>(cell)};
        tint = WHITE;
        premultiplied = true;
        return true;
    }
    if (!it.flatIcon) return false;
    tex = atlas;
    src = tileRect(it.icon);
    tint = it.layerRgb[0] >= 0 ? rgbColor(it.layerRgb[0]) : tintColor(it.iconTint);
    premultiplied = false;
    return true;
}

void draw(Texture2D atlas, ItemId item, float x, float y, float size) {
    const ItemInfo& it = itemInfo(item);
    if (item < g_cache.slot.size() && g_cache.slot[item] >= 0) {
        const int c = g_cache.slot[item], cell = g_cache.cell;
        const float H = static_cast<float>(g_cache.rt.texture.height);
        const Rectangle src{static_cast<float>(c % g_cache.cols * cell), H - static_cast<float>(c / g_cache.cols * cell) - cell, static_cast<float>(cell),
                            -static_cast<float>(cell)};
        BeginBlendMode(BLEND_ALPHA_PREMULTIPLY);
        DrawTexturePro(g_cache.rt.texture, src, {x, y, size, size}, {0, 0}, 0, WHITE);
        EndBlendMode();
        return;
    }
    if (!it.flatIcon && it.block < 0) return;
    // item/generated: layer0, then layer1, each with its ItemColors colour
    const Color c0 = it.layerRgb[0] >= 0 ? rgbColor(it.layerRgb[0]) : tintColor(it.iconTint);
    DrawTexturePro(atlas, tileRect(it.icon), {x, y, size, size}, {0, 0}, 0, c0);
    if (it.icon2 != kNoTile) DrawTexturePro(atlas, tileRect(it.icon2), {x, y, size, size}, {0, 0}, 0, it.layerRgb[1] >= 0 ? rgbColor(it.layerRgb[1]) : WHITE);
}

bool hasWorldModel(ItemId item) {
    const ItemInfo& it = itemInfo(item);
    return !it.flatIcon && (it.entityIcon || it.model >= 0);
}

bool worldModel(Texture2D atlas, ItemId item, const Matrix& t, float brightness) {
    buildGeometry();
    if (item >= g_geo.size() || g_geo[item].empty()) return false;
    // raylib Matrix (row-major fields) -> the icon renderer's Mat (column vectors)
    Mat m;
    m.m[0][0] = t.m0;  m.m[0][1] = t.m4;  m.m[0][2] = t.m8;   m.m[0][3] = t.m12;
    m.m[1][0] = t.m1;  m.m[1][1] = t.m5;  m.m[1][2] = t.m9;   m.m[1][3] = t.m13;
    m.m[2][0] = t.m2;  m.m[2][1] = t.m6;  m.m[2][2] = t.m10;  m.m[2][3] = t.m14;
    static const V3 L0 = [] { V3 v{0.2f, 1.0f, -0.7f}; const float l = std::sqrt(0.04f + 1 + 0.49f); for (float& c : v) c /= l; return v; }();
    static const V3 L1 = [] { V3 v{-0.2f, 1.0f, 0.7f}; const float l = std::sqrt(0.04f + 1 + 0.49f); for (float& c : v) c /= l; return v; }();
    const float b = std::clamp(brightness, 0.0f, 1.0f);
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    BeginBlendMode(BLEND_ALPHA);
    for (const IconQuad& q : g_geo[item]) {
        float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
        unsigned texId;
        if (q.tex < 0) {
            const TileUV tu = tileUV(static_cast<Tile>(-1 - q.tex));
            u0 = tu.u0; v0 = tu.v0; u1 = tu.u1; v1 = tu.v1;
            texId = atlas.id;
        } else {
            texId = g_tex[static_cast<size_t>(q.tex)].id;
        }
        const V3 n = m.dir(q.n);
        const float light = std::min(1.0f, 0.4f + 0.6f * std::max(0.0f, n[0] * L0[0] + n[1] * L0[1] + n[2] * L0[2]) +
                                               0.6f * std::max(0.0f, n[0] * L1[0] + n[1] * L1[1] + n[2] * L1[2]));
        const Color tint = q.tint ? tintColor(itemInfo(item).iconTint) : WHITE;
        const unsigned char cr = static_cast<unsigned char>(tint.r * light * b);
        const unsigned char cg = static_cast<unsigned char>(tint.g * light * b);
        const unsigned char cb = static_cast<unsigned char>(tint.b * light * b);
        rlSetTexture(texId);
        rlBegin(RL_QUADS);
        rlColor4ub(cr, cg, cb, 255);
        for (int v = 0; v < 4; ++v) {
            const V3 p = m.point(q.p[v]);
            rlTexCoord2f(u0 + (u1 - u0) * q.uv[v][0], v0 + (v1 - v0) * q.uv[v][1]);
            rlVertex3f(p[0], p[1], p[2]);
        }
        rlEnd();
    }
    rlSetTexture(0);
    EndBlendMode();
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    return true;
}

}  // namespace mc::client::icons
