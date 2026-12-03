// LivingRenderer + PigModel / CowModel / SheepModel (+ SheepWoolModel layer) / ChickenModel, drawn with rlgl.
#include "client/MobRenderer.hpp"
#include "client/ItemIcons.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

#include <rlgl.h>

namespace mc::client {

namespace {

constexpr float kPi = 3.14159265f;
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
    V3 dir(const V3& p) const {
        V3 r;
        for (int i = 0; i < 3; ++i) r[i] = m[i][0] * p[0] + m[i][1] * p[1] + m[i][2] * p[2];
        const float l = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
        for (float& c : r) c /= l > 1e-6f ? l : 1.0f;
        return r;
    }
};
Mat T(float x, float y, float z) { Mat r; r.m[0][3] = x; r.m[1][3] = y; r.m[2][3] = z; return r; }
Mat S(float x, float y, float z) { Mat r; r.m[0][0] = x; r.m[1][1] = y; r.m[2][2] = z; return r; }
Mat R(float rad, int axis) {
    const float c = std::cos(rad), s = std::sin(rad);
    Mat r;
    const int i = (axis + 1) % 3, j = (axis + 2) % 3;
    r.m[i][i] = c; r.m[i][j] = -s; r.m[j][i] = s; r.m[j][j] = c;
    return r;
}

struct Box { float x, y, z; int dx, dy, dz; int u, v; float delta = 0; bool mirror = false; };
struct Part {
    std::vector<Box> boxes;
    V3 rp{0, 0, 0}, angle{0, 0, 0};
    std::vector<Part> children;
};

struct Drawer {
    float texW, texH;
    Color base;
    V3 l0, l1;
    unsigned char alpha = 255;
    void box(const Mat& M, const Box& b) {
        // ModelBox: a mirrored box swaps its x extent (and flips the u of every face)
        const float xa = b.x - b.delta, xb = b.x + b.dx + b.delta;
        const float x0 = b.mirror ? xb : xa, y0 = b.y - b.delta, z0 = b.z - b.delta;
        const float x1 = b.mirror ? xa : xb, y1 = b.y + b.dy + b.delta, z1 = b.z + b.dz + b.delta;
        const V3 v[8] = {{x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0}, {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}};
        const int u = b.u, w = b.v, dx = b.dx, dy = b.dy, dz = b.dz;
        struct F { int vi[4]; int u1, v1, u2, v2; V3 n; };
        const F faces[6] = {  // ModelBox quads
            {{5, 1, 2, 6}, u + dz + dx, w + dz, u + dz + dx + dz, w + dz + dy, {1, 0, 0}},
            {{0, 4, 7, 3}, u, w + dz, u + dz, w + dz + dy, {-1, 0, 0}},
            {{5, 4, 0, 1}, u + dz, w, u + dz + dx, w + dz, {0, -1, 0}},
            {{2, 3, 7, 6}, u + dz + dx, w + dz, u + dz + dx + dx, w, {0, 1, 0}},
            {{1, 0, 3, 2}, u + dz, w + dz, u + dz + dx, w + dz + dy, {0, 0, -1}},
            {{4, 5, 6, 7}, u + dz + dx + dz, w + dz, u + dz + dx + dz + dx, w + dz + dy, {0, 0, 1}},
        };
        for (const F& f : faces) {
            const V3 n = M.dir(b.mirror ? V3{-f.n[0], f.n[1], f.n[2]} : f.n);
            const float light = std::min(1.0f, 0.4f + 0.6f * (std::max(0.0f, n[0] * l0[0] + n[1] * l0[1] + n[2] * l0[2]) +
                                                              std::max(0.0f, n[0] * l1[0] + n[1] * l1[1] + n[2] * l1[2])));
            rlColor4ub(static_cast<unsigned char>(base.r * light), static_cast<unsigned char>(base.g * light), static_cast<unsigned char>(base.b * light), alpha);
            const float us[4] = {float(b.mirror ? f.u1 : f.u2), float(b.mirror ? f.u2 : f.u1), float(b.mirror ? f.u2 : f.u1), float(b.mirror ? f.u1 : f.u2)}, vs[4] = {float(f.v1), float(f.v1), float(f.v2), float(f.v2)};
            for (int i = 0; i < 4; ++i) {
                const V3& p = v[f.vi[i]];
                const V3 q = M.point({p[0] / 16.0f, p[1] / 16.0f, p[2] / 16.0f});
                rlTexCoord2f(us[i] / texW, vs[i] / texH);
                rlVertex3f(q[0], q[1], q[2]);
            }
        }
    }
    void part(const Mat& M, const Part& p) {
        Mat m = M * T(p.rp[0] / 16.0f, p.rp[1] / 16.0f, p.rp[2] / 16.0f);
        if (p.angle[2] != 0) m = m * R(p.angle[2], 2);
        if (p.angle[1] != 0) m = m * R(p.angle[1], 1);
        if (p.angle[0] != 0) m = m * R(p.angle[0], 0);
        for (const Box& b : p.boxes) box(m, b);
        for (const Part& c : p.children) part(m, c);
    }
};

std::map<std::string, Texture2D> g_tex;
std::string g_root;
Shader g_shader{}, gatewayShader{}, frameShader{};

// RenderHelper / EntityRenderer use alphaFunc(GREATER, 0.1) for entity textures (enderman jaw, spider eyes, ...).
// rlgl immediate mode has no alpha test, so discard in the fragment shader instead.
const char* kMobVs = R"(#version 330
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
const char* kMobFs = R"(#version 330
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

Texture2D tex(const std::string& name) {
    auto it = g_tex.find(name);
    if (it != g_tex.end()) return it->second;
    Texture2D t = LoadTexture((g_root + "textures/entity/" + name + ".png").c_str());
    SetTextureFilter(t, TEXTURE_FILTER_POINT);
    return g_tex[name] = t;
}

// DyeColor.colorComponentValues for fleece
Color fleece(const std::string& c) {
    static const std::map<std::string, int> kColors = {{"white", 16383998}, {"black", 1908001}, {"gray", 4673362},
                                                       {"light_gray", 10329495}, {"brown", 8606770}, {"pink", 15961002}};
    const auto it = kColors.find(c);
    const int v = it == kColors.end() ? 16383998 : it->second;
    return {static_cast<unsigned char>(v >> 16), static_cast<unsigned char>(v >> 8), static_cast<unsigned char>(v), 255};
}

// QuadrupedModel legs (height h): front/back pairs swinging in opposite phase
void legs(std::vector<Part>& out, int h, float sw, float amt, float delta = 0, int legH = -1) {
    const int lh = legH < 0 ? h : legH;
    const float a = std::cos(sw * 0.6662f) * 1.4f * amt, b = std::cos(sw * 0.6662f + kPi) * 1.4f * amt;
    const float y = static_cast<float>(24 - h);
    out.push_back({{{-2, 0, -2, 4, lh, 4, 0, 16, delta}}, {-3, y, 7}, {a, 0, 0}});
    out.push_back({{{-2, 0, -2, 4, lh, 4, 0, 16, delta}}, {3, y, 7}, {b, 0, 0}});
    out.push_back({{{-2, 0, -2, 4, lh, 4, 0, 16, delta}}, {-3, y, -5}, {b, 0, 0}});
    out.push_back({{{-2, 0, -2, 4, lh, 4, 0, 16, delta}}, {3, y, -5}, {a, 0, 0}});
}

// BipedModel.setRotationAngles + the zombie / skeleton arm poses. armMode: 0 swing, 1 zombie (arms out), 2 skeleton drawing a bow
struct BipedArgs { float headPitch, headYaw, swing, swingAmt, age, attack; bool aggressive; int armMode; };
void biped(std::vector<Part>& out, bool skeleton, const BipedArgs& a) {
    float rX = std::cos(a.swing * 0.6662f + kPi) * 2.0f * a.swingAmt * 0.5f, lX = std::cos(a.swing * 0.6662f) * 2.0f * a.swingAmt * 0.5f;
    float rY = 0, lY = 0;
    const float rLeg = std::cos(a.swing * 0.6662f) * 1.4f * a.swingAmt, lLeg = std::cos(a.swing * 0.6662f + kPi) * 1.4f * a.swingAmt;
    if (a.armMode == 1) {  // AbstractZombieModel.setRotationAngles
        const float f = std::sin(a.attack * kPi), f1 = std::sin((1.0f - (1.0f - a.attack) * (1.0f - a.attack)) * kPi);
        rY = -(0.1f - f * 0.6f);
        lY = 0.1f - f * 0.6f;
        rX = lX = -kPi / (a.aggressive ? 1.5f : 2.25f) + f * 1.2f - f1 * 0.4f;
    } else if (a.armMode == 2) {  // ArmPose.BOW_AND_ARROW
        rY = -0.1f + a.headYaw;
        lY = 0.1f + a.headYaw + 0.4f;
        rX = lX = -kPi / 2 + a.headPitch;
    }
    const float zb = std::cos(a.age * 0.09f) * 0.05f + 0.05f, xb = std::sin(a.age * 0.067f) * 0.05f;
    rX += xb; lX -= xb;
    out.push_back({{{-4, -8, -4, 8, 8, 8, 0, 0}}, {0, 0, 0}, {a.headPitch, a.headYaw, 0}});
    out.push_back({{{-4, 0, -2, 8, 12, 4, 16, 16}}, {0, 0, 0}, {0, 0, 0}});
    if (skeleton) {
        out.push_back({{{-1, -2, -2, 2, 12, 2, 40, 16}}, {-5, 2, 0}, {rX, rY, zb}});
        out.push_back({{{-1, -2, -2, 2, 12, 2, 40, 16, 0, true}}, {5, 2, 0}, {lX, lY, -zb}});
        out.push_back({{{-1, 0, -2, 2, 12, 2, 0, 16}}, {-2, 12, 0}, {rLeg, 0, 0}});
        out.push_back({{{-1, 0, -2, 2, 12, 2, 0, 16, 0, true}}, {2, 12, 0}, {lLeg, 0, 0}});
    } else {
        out.push_back({{{-3, -2, -2, 4, 12, 4, 40, 16}}, {-5, 2, 0}, {rX, rY, zb}});
        out.push_back({{{-1, -2, -2, 4, 12, 4, 40, 16, 0, true}}, {5, 2, 0}, {lX, lY, -zb}});
        out.push_back({{{-2, 0, -2, 4, 12, 4, 0, 16}}, {-1.9f, 12, 0}, {rLeg, 0, 0}});
        out.push_back({{{-2, 0, -2, 4, 12, 4, 0, 16, 0, true}}, {1.9f, 12, 0}, {lLeg, 0, 0}});
    }
}

// SpiderModel: head, neck, abdomen and eight legs
void spider(std::vector<Part>& out, float headPitch, float headYaw, float sw, float amt) {
    out.push_back({{{-4, -4, -8, 8, 8, 8, 32, 4}}, {0, 15, -3}, {headPitch, headYaw, 0}});
    out.push_back({{{-3, -3, -3, 6, 6, 6, 0, 0}}, {0, 15, 0}, {0, 0, 0}});
    out.push_back({{{-5, -4, -6, 10, 8, 12, 0, 12}}, {0, 15, 9}, {0, 0, 0}});
    const float f = kPi / 4, f1 = kPi / 8;
    const float zr[8] = {-f, f, -f * 0.74f, f * 0.74f, -f * 0.74f, f * 0.74f, -f, f};
    const float yr[8] = {f1 * 2, -f1 * 2, f1, -f1, -f1, f1, -f1 * 2, f1 * 2};
    const float rz[8] = {2, 2, 1, 1, 0, 0, -1, -1};
    const float sy[4] = {-(std::cos(sw * 1.3324f) * 0.4f) * amt, -(std::cos(sw * 1.3324f + kPi) * 0.4f) * amt,
                         -(std::cos(sw * 1.3324f + kPi / 2) * 0.4f) * amt, -(std::cos(sw * 1.3324f + kPi * 1.5f) * 0.4f) * amt};
    const float sz[4] = {std::fabs(std::sin(sw * 0.6662f) * 0.4f) * amt, std::fabs(std::sin(sw * 0.6662f + kPi) * 0.4f) * amt,
                         std::fabs(std::sin(sw * 0.6662f + kPi / 2) * 0.4f) * amt, std::fabs(std::sin(sw * 0.6662f + kPi * 1.5f) * 0.4f) * amt};
    for (int i = 0; i < 8; ++i) {
        const bool left = i & 1;
        const float sgn = left ? -1.0f : 1.0f;
        const Box leg = left ? Box{-1, -1, -1, 16, 2, 2, 18, 0} : Box{-15, -1, -1, 16, 2, 2, 18, 0};
        out.push_back({{leg}, {left ? 4.0f : -4.0f, 15, rz[i]}, {0, yr[i] + sgn * sy[i / 2], zr[i] + sgn * sz[i / 2]}});
    }
}

}  // namespace

void loadMobTextures(const std::string& assetsRoot) {
    g_root = assetsRoot;
    if (!g_root.empty() && g_root.back() != '/') g_root += '/';
}

void unloadMobTextures() {
    if (g_shader.id) UnloadShader(g_shader);
    g_shader = Shader{};
    if (gatewayShader.id) UnloadShader(gatewayShader);
    gatewayShader = Shader{};
    if (frameShader.id) UnloadShader(frameShader);
    frameShader = {};
    for (auto& [n, t] : g_tex) UnloadTexture(t);
    g_tex.clear();
}

namespace {
void beginBossModel(const char* texture) {
    const auto id = tex(texture).id;
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    if (!g_shader.id)
        g_shader = LoadShaderFromMemory(kMobVs, kMobFs);
    BeginShaderMode(g_shader);
    rlSetTexture(id);
    rlBegin(RL_QUADS);
}
void endBossModel() {
    rlEnd();
    rlSetTexture(0);
    EndShaderMode();
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
}
} // namespace

void drawVehicle(Vector3 pos,float yaw,bool boat,const std::string& item,float stroke) {
    Mat m=T(pos.x,pos.y+.1f,pos.z)*R((90-yaw)*DEG2RAD,1)*S(1,-1,1);
    std::string texture=boat ? "boat/"+item.substr(0,item.size()-5) : "minecart";
    beginBossModel(texture.c_str());
    Drawer d{boat?128.f:64.f,boat?64.f:32.f,WHITE,{0,1,0},{.5f,-.7f,.5f}};
    if (boat) {
        d.box(m*R(kPi/2,0),{-14,-8,-1,28,16,3,0,0});
        for (int side : {-1,1}) {
            d.box(m*T(side*.91f,0,0)*R(kPi/2,1),{-8,-6,-1,16,6,2,0,side<0?19:27});
            d.box(m*T(0,0,side*.55f),{-14,-6,-1,28,6,2,0,side<0?35:43});
            Mat paddle=m*T(0,-.25f,side*.55f)*R(side*(.55f+.2f*std::sin(stroke)),0)*S(1,1,side);
            d.box(paddle,{-1,0,-5,2,2,18,62,0});
            d.box(paddle,{-1,-2,8,1,6,7,62,0});
        }
    } else {
        d.box(m*R(kPi/2,0),{-10,-8,-1,20,16,2,0,10});
        for (int side : {-1,1}) {
            d.box(m*T(side*.56f,0,0)*R(kPi/2,1),{-8,-8,-1,16,8,2,0,0});
            d.box(m*T(0,0,side*.44f),{-8,-8,-1,16,8,2,0,0});
        }
    }
    endBossModel();
}

void drawItemFrame(Vector3 pos, int face, ItemId item, int rotation, Texture2D atlas) {
    float yaw=face==FaceSouth?0:face==FaceWest?-90:face==FaceNorth?180:90;
    Mat m=T(pos.x,pos.y+.25f,pos.z)*R(yaw*DEG2RAD,1);
    // Composite both layers on the frame plane so the icon and backing share a depth value.
    static const char* fragment = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform sampler2D iconTexture;
uniform vec4 iconRegion;
uniform vec4 iconTint;
uniform vec2 iconRotation;
out vec4 finalColor;
void main() {
    vec4 frame = texture(texture0, fragTexCoord);
    vec2 p = (fragTexCoord - 0.5) * 1.5;
    vec2 uv = vec2(dot(p, vec2(iconRotation.x, iconRotation.y)),
                   dot(p, vec2(-iconRotation.y, iconRotation.x))) + 0.5;
    if (iconTint.a > 0.0 && all(greaterThanEqual(uv, vec2(0))) && all(lessThanEqual(uv, vec2(1)))) {
        vec4 icon = texture(iconTexture, iconRegion.xy + uv * iconRegion.zw) * iconTint;
        frame.rgb = mix(frame.rgb, icon.rgb, icon.a);
    }
    finalColor = frame;
}
)";
    if (!frameShader.id) frameShader = LoadShaderFromMemory(kMobVs, fragment);
    auto backing = tex("../block/item_frame");
    Texture2D icon{};
    Rectangle src{};
    Color tint{};
    bool premultiplied = false;
    const bool filled = item && icons::source(atlas, item, icon, src, tint, premultiplied);
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    BeginShaderMode(frameShader);
    if (filled) {
        const float region[] = {src.x/icon.width, (src.y + (src.height<0 ? -src.height : 0))/icon.height,
                                src.width/icon.width, src.height/icon.height};
        const float angle = rotation*kPi/4;
        const float turn[] = {std::cos(angle),std::sin(angle)};
        SetShaderValueTexture(frameShader, GetShaderLocation(frameShader,"iconTexture"), icon);
        SetShaderValue(frameShader,GetShaderLocation(frameShader,"iconRegion"),region,SHADER_UNIFORM_VEC4);
        SetShaderValue(frameShader,GetShaderLocation(frameShader,"iconRotation"),turn,SHADER_UNIFORM_VEC2);
    }
    const float color[] = {tint.r/255.f,tint.g/255.f,tint.b/255.f,filled ? 1.f : 0.f};
    SetShaderValue(frameShader,GetShaderLocation(frameShader,"iconTint"),color,SHADER_UNIFORM_VEC4);
    rlSetTexture(backing.id);
    rlBegin(RL_QUADS);
    for (const auto& c : std::array<V3,4>{{{-1,-1,0},{1,-1,0},{1,1,0},{-1,1,0}}}) {
        auto v = m.point({c[0]*.375f,c[1]*.375f,0});
        rlTexCoord2f((c[0]+1)*.5f,(1-c[1])*.5f);
        rlVertex3f(v[0],v[1],v[2]);
    }
    endBossModel();
}

void drawShulkerBullet(Vector3 pos,float age) {
    beginBossModel("shulker/spark");
    Drawer d{64,32,WHITE,{0,1,0},{.5f,-.7f,.5f}};
    Mat m=T(pos.x,pos.y+.15f,pos.z)*R(age*.12f,1)*R(age*.09f,2);
    for (int axis=0;axis<3;++axis) d.box(m*R(kPi/2,axis),{-1,-4,-1,2,8,2,0,0});
    endBossModel();
}

void drawDragon(Vector3 pos, float yaw, float age) {
    const Mat body = T(pos.x, pos.y + 2, pos.z) * R(yaw * DEG2RAD, 1) * S(1.4f, -1.4f, -1.4f);
    Drawer d{256, 256, WHITE, {0, -1, 0}, {0.4f, 0.6f, 0.6f}};
    const float flap = age * 0.23f;
    beginBossModel("enderdragon/dragon");
    d.box(body, {-12, -12, -24, 24, 24, 64, 0, 0});
    for (int i = 0; i < 4; ++i) {
        d.box(body, {-5, -8, -32.f - i * 9, 10, 10, 10, 192, 104});
        d.box(body, {-1, -12, -30.f - i * 9, 2, 4, 6, 48, 0});
    }
    const Mat head = body * T(0, -0.2f, -4);
    d.box(head, {-8, -8, -10, 16, 16, 16, 112, 30});
    d.box(head, {-6, -1, -24, 12, 5, 16, 176, 44});
    d.box(head, {-6, 5, -24, 12, 4, 16, 176, 65});
    for (int side : {-1, 1}) {
        d.box(head, {float(side * 5 - 1), -12, -4, 2, 4, 6, 0, 0});
        const Mat wing = body * S(float(side), 1, 1) * T(-0.75f, -0.5f, 0) * R(std::sin(flap) * 0.6f, 2);
        d.box(wing, {-56, -4, -4, 56, 8, 8, 112, 88});
        d.box(wing, {-56, 0, 2, 56, 0, 56, -56, 88});
        const Mat tip = wing * T(-3.5f, 0, 0) * R(-0.45f * (1 + std::cos(flap)), 2);
        d.box(tip, {-56, -2, -2, 56, 4, 4, 112, 136});
        d.box(tip, {-56, 0, 2, 56, 0, 56, -56, 144});
        for (float z : {-0.75f, 1.75f}) {
            const Mat leg = body * T(side * 0.6f, 0.5f, z) * R(0.85f, 0);
            d.box(leg, {-4, 0, -4, 8, 24, 8, 112, 104});
            d.box(leg, {-4, 21, -10, 8, 4, 16, 144, 104});
        }
    }
    Mat tail = body * T(0, 0, 2.5f);
    for (int i = 0; i < 10; ++i) {
        tail = tail * R(0.035f * std::sin(flap * 0.35f - i * 0.2f), 1);
        d.box(tail, {-5, -5, 0, 10, 10, 10, 192, 104});
        tail = tail * T(0, 0, 0.57f) * S(0.95f, 0.95f, 1);
    }
    endBossModel();
    beginBossModel("enderdragon/dragon_eyes");
    d.box(head, {-8, -8, -10, 16, 16, 16, 112, 30, 0.04f});
    endBossModel();
}

void drawEndCrystal(Vector3 pos, float age) {
    Drawer d{64, 32, WHITE, {0, 1, 0}, {0.6f, -0.5f, 0.6f}};
    const Mat base = T(pos.x, pos.y, pos.z);
    Mat shell = base * T(0, 1.15f + 0.18f * std::sin(age * 0.12f), 0) * R(age * 0.05f, 1) * R(0.785f, 2) * S(2, 2, 2);
    beginBossModel("end_crystal/end_crystal");
    d.box(base, {-6, 0, -6, 12, 4, 12, 0, 16});
    for (int i = 0; i < 3; ++i) {
        d.box(shell, {-4, -4, -4, 8, 8, 8, i == 2 ? 32 : 0, 0});
        shell = shell * R(1.047f, 2) * R(age * 0.04f, 1) * S(0.84f, 0.84f, 0.84f);
    }
    endBossModel();
}

void drawCrystalBeam(Vector3 from, Vector3 to) { DrawCylinderEx(from, to, 0.12f, 0.18f, 8, {235, 144, 249, 235}); }

void drawEndGatewayFaces(Vector3 p) {
    static const char *fragment = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform float phase;
out vec4 finalColor;
void main() {
    vec2 uv = fragTexCoord;
    vec3 c = vec3(0.018,0.012,0.065);
    for(int i=1;i<=6;++i) {
        float f=float(i);
        uv=mat2(0.8,0.6,-0.6,0.8)*uv;
        c += texture(texture0,fract(uv*(0.55+f*0.17)+phase*vec2(0.013,-0.008)*f)).rgb
             * vec3(0.28,0.58,0.82)/sqrt(f);
    }
    finalColor=vec4(c,1.0);
})";
    if (!gatewayShader.id)
        gatewayShader = LoadShaderFromMemory(kMobVs, fragment);
    const float phase = float(GetTime());
    const auto texture = tex("end_portal");
    SetShaderValue(gatewayShader, GetShaderLocation(gatewayShader, "phase"), &phase, SHADER_UNIFORM_FLOAT);
    BeginShaderMode(gatewayShader);
    rlSetTexture(texture.id);
    rlBegin(RL_QUADS);
    Drawer d{16, 16, WHITE, {0, 1, 0}, {0, 0, 1}};
    d.box(T(p.x, p.y, p.z), {-8, -8, -8, 16, 16, 16, 0, 0});
    rlEnd();
    rlSetTexture(0);
    EndShaderMode();
}

void drawMob(const entity::Mob& m, float alpha, float brightness) {
    using entity::MobType;
    const double x = m.prevX + (m.x - m.prevX) * alpha, y = m.prevY + (m.y - m.prevY) * alpha, z = m.prevZ + (m.z - m.prevZ) * alpha;
    auto lerpAngle = [&](float a, float b) {
        float d = std::fmod(b - a, 360.0f);
        if (d >= 180) d -= 360;
        if (d < -180) d += 360;
        return a + d * alpha;
    };
    const float body = lerpAngle(m.prevBodyYaw, m.bodyYaw), head = lerpAngle(m.prevHeadYaw, m.headYaw);
    const float swingAmt = std::min(1.0f, m.prevLimbSwingAmount + (m.limbSwingAmount - m.prevLimbSwingAmount) * alpha);
    const float swing = m.limbSwing - m.limbSwingAmount * (1.0f - alpha);
    const float headYaw = (head - body) * kPi / 180.0f, headPitch = m.pitch * kPi / 180.0f;

    // LivingRenderer.doRender: translate, applyRotations (rotate(180 - yaw), death roll, per-mob extras),
    // scale(-1, -1, 1), preRenderCallback, translate(0, -1.501, 0)
    const float ageT = m.age + alpha;
    Mat M = T(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
    if (m.type == MobType::Squid) M = M * T(0, 0.5f, 0);
    if (m.type == MobType::Bat && !m.hanging) M = M * T(0, std::cos(ageT * 0.3f) * 0.1f, 0);
    M = M * R((180.0f - body) * kPi / 180.0f, 1);
    if (m.deathTime > 0) {
        const float f = std::min(1.0f, std::sqrt((m.deathTime + alpha - 1.0f) / 20.0f * 1.6f));
        M = M * R(f * 90.0f * kPi / 180.0f, 2);
    }
    if (m.type == MobType::Squid) M = M * T(0, -1.2f, 0);
    if (m.type == MobType::Cod || m.type == MobType::Salmon) {  // CodRenderer / SalmonRenderer: wiggle, flop on land
        M = M * R(4.3f * std::sin(0.6f * ageT) * kPi / 180.0f, 1);
        if (m.type == MobType::Salmon) M = M * T(0, 0, -0.4f);
        if (!m.inWater) M = M * T(m.type == MobType::Salmon ? 0.2f : 0.1f, 0.1f, m.type == MobType::Salmon ? 0.0f : -0.1f) * R(kPi / 2, 2);
    }
    M = M * S(-1, -1, 1);
    if (m.type == MobType::Bat) M = M * S(0.35f, 0.35f, 0.35f);
    if (m.type == MobType::Vex) M = M * S(0.4f, 0.4f, 0.4f);  // VexRenderer.preRenderCallback
    if (m.type == MobType::Bat && m.hanging) M = M * T(0, 1.0f, 0) * R(kPi, 0);  // BatModel (hanging): upside down, wings folded
    float swell = 0;
    if (m.type == MobType::Slime) {  // SlimeRenderer.preRenderCallback: squash and stretch
        const float sz = float(m.slimeSize);
        const float f2 = (m.prevSquish + (m.squish - m.prevSquish) * alpha) / (sz * 0.5f + 1.0f), f3 = 1.0f / (f2 + 1.0f);
        M = M * S(0.999f, 0.999f, 0.999f) * T(0, 0.001f, 0) * S(f3 * sz, 1.0f / f3 * sz, f3 * sz);
    }
    if (m.type == MobType::Creeper) {  // CreeperRenderer.getScale: swell wobble and grow
        swell = (m.prevFuse + (m.fuse - m.prevFuse) * alpha) / 28.0f;
        float f = swell;
        const float f1 = 1.0f + std::sin(f * 100.0f) * f * 0.01f;
        f = std::clamp(f, 0.0f, 1.0f);
        f *= f; f *= f;
        M = M * S((1.0f + f * 0.4f) * f1, (1.0f + f * 0.1f) / f1, (1.0f + f * 0.4f) * f1);
    }
    if (m.type == MobType::Ghast) M = M * S(2.0f, 2.0f, 2.0f);  // GhastRenderer.preRenderCallback
    if (m.type == MobType::Husk) M = M * S(1.0625f, 1.0625f, 1.0625f);
    if (m.type == MobType::WitherSkeleton) M = M * S(1.2f, 1.2f, 1.2f);
    if (m.type == MobType::PolarBear) M = M * S(1.2f, 1.2f, 1.2f);  // PolarBearRenderer.preRenderCallback
    if (m.type == MobType::Horse) M = M * S(1.1f, 1.1f, 1.1f);      // AbstractHorseRenderer scales
    if (m.type == MobType::Donkey) M = M * S(0.87f, 0.87f, 0.87f);
    if (m.type == MobType::Mule) M = M * S(0.92f, 0.92f, 0.92f);
    if (m.type == MobType::Llama) M = M * S(0.7f, 0.7f, 0.7f);
    if (m.type == MobType::Phantom) {  // PhantomRenderer: pitch the whole body, then scale and lift it
        M = M * R(m.pitch * kPi / 180.0f, 0);
        M = M * S(1.15f, 1.15f, 1.15f) * T(0, 1.3125f, 0.1875f);
    }
    if (m.child) M = M * S(0.5f, 0.5f, 0.5f);  // AgeableModel: babies are half-size models
    M = M * T(0, -1.501f, 0);
    if (m.type == MobType::Rabbit) M = M * S(0.6f, 0.6f, 0.6f) * T(0, 1.0f, 0);  // RabbitModel.render (adult)
    float texW = 64, texH = 32;

    std::vector<Part> parts, wool;
    std::string texture, overlayTexture, eyesTexture = "spider_eyes";
    std::vector<Part> overlay;
    bool eyes = false;
    switch (m.type) {
        case MobType::Pig:
            texture = "pig/pig";
            parts.push_back({{{-4, -4, -8, 8, 8, 8, 0, 0}, {-2, 0, -9, 4, 3, 1, 16, 16}}, {0, 12, -6}, {headPitch, headYaw, 0}});
            parts.push_back({{{-5, -10, -7, 10, 16, 8, 28, 8}}, {0, 11, 2}, {kPi / 2, 0, 0}});
            legs(parts, 6, swing, swingAmt);
            break;
        case MobType::Cow:
        case MobType::Mooshroom:
            texture = m.type == MobType::Cow ? "cow/cow" : "cow/" + m.color + "_mooshroom";
            parts.push_back({{{-4, -4, -6, 8, 8, 6, 0, 0}, {-5, -5, -4, 1, 3, 1, 22, 0}, {4, -5, -4, 1, 3, 1, 22, 0}}, {0, 4, -8}, {headPitch, headYaw, 0}});
            parts.push_back({{{-6, -10, -7, 12, 18, 10, 18, 4}, {-2, 2, -8, 4, 6, 1, 52, 0}}, {0, 5, 2}, {kPi / 2, 0, 0}});
            legs(parts, 12, swing, swingAmt);
            break;
        case MobType::Sheep:
            texture = "sheep/sheep";
            parts.push_back({{{-3, -4, -6, 6, 6, 8, 0, 0}}, {0, 6, -8}, {headPitch, headYaw, 0}});
            parts.push_back({{{-4, -10, -7, 8, 16, 6, 28, 8}}, {0, 5, 2}, {kPi / 2, 0, 0}});
            legs(parts, 12, swing, swingAmt);
            if (!m.sheared) {  // SheepWoolLayer
                wool.push_back({{{-3, -4, -4, 6, 6, 6, 0, 0, 0.6f}}, {0, 6, -8}, {headPitch, headYaw, 0}});
                wool.push_back({{{-4, -10, -7, 8, 16, 6, 28, 8, 1.75f}}, {0, 5, 2}, {kPi / 2, 0, 0}});
                legs(wool, 12, swing, swingAmt, 0.5f, 6);
            }
            break;
        case MobType::Rabbit: {
            texture = "rabbit/" + m.color;
            const float j = std::sin((m.prevTentacle + (m.tentacle - m.prevTentacle) * alpha) * kPi), d = kPi / 180.0f;
            parts.push_back({{{-1, 5.5f, -3.7f, 2, 1, 7, 26, 24}}, {3, 17.5f, 3.7f}, {j * 50 * d, 0, 0}});
            parts.push_back({{{-1, 5.5f, -3.7f, 2, 1, 7, 8, 24}}, {-3, 17.5f, 3.7f}, {j * 50 * d, 0, 0}});
            parts.push_back({{{-1, 0, 0, 2, 4, 5, 30, 15}}, {3, 17.5f, 3.7f}, {(j * 50 - 21) * d, 0, 0}});
            parts.push_back({{{-1, 0, 0, 2, 4, 5, 16, 15}}, {-3, 17.5f, 3.7f}, {(j * 50 - 21) * d, 0, 0}});
            parts.push_back({{{-3, -2, -10, 6, 5, 10, 0, 0}}, {0, 19, 8}, {-0.34906584f, 0, 0}});
            parts.push_back({{{-1, 0, -1, 2, 7, 2, 8, 15}}, {3, 17, -1}, {(j * -40 - 11) * d, 0, 0}});
            parts.push_back({{{-1, 0, -1, 2, 7, 2, 0, 15}}, {-3, 17, -1}, {(j * -40 - 11) * d, 0, 0}});
            parts.push_back({{{-2.5f, -4, -5, 5, 4, 5, 32, 0}, {-0.5f, -2.5f, -5.5f, 1, 1, 1, 32, 9}}, {0, 16, -1}, {headPitch, headYaw, 0}});
            parts.push_back({{{-2.5f, -9, -1, 2, 5, 1, 52, 0}}, {0, 16, -1}, {headPitch, headYaw - 0.2617994f, 0}});
            parts.push_back({{{0.5f, -9, -1, 2, 5, 1, 58, 0}}, {0, 16, -1}, {headPitch, headYaw + 0.2617994f, 0}});
            parts.push_back({{{-1.5f, -1.5f, 0, 3, 3, 2, 52, 6}}, {0, 20, 7}, {-0.3490659f, 0, 0}});
            break;
        }
        case MobType::Squid: {
            texture = "squid";
            const float t = m.prevTentacle + (m.tentacle - m.prevTentacle) * alpha;
            parts.push_back({{{-6, -8, -6, 12, 16, 12, 0, 0}}, {0, 8, 0}});
            for (int j = 0; j < 8; ++j) {
                const float a = j * kPi * 2 / 8;
                parts.push_back({{{-1, 0, -1, 2, 18, 2, 48, 0}}, {std::cos(a) * 5, 15, std::sin(a) * 5}, {t, -a + kPi / 2, 0}});
            }
            break;
        }
        case MobType::Cod: {
            texture = "fish/cod";
            texW = texH = 32;
            const float tail = -(m.inWater ? 1.0f : 1.5f) * 0.45f * std::sin(0.6f * ageT);
            parts.push_back({{{-1, -2, 0, 2, 4, 7, 0, 0}}, {0, 22, 0}});
            parts.push_back({{{-1, -2, -3, 2, 4, 3, 11, 0}}, {0, 22, 0}});
            parts.push_back({{{-1, -2, -1, 2, 3, 1, 0, 0}}, {0, 22, -3}});
            parts.push_back({{{-2, 0, -1, 2, 0, 2, 22, 1}}, {-1, 23, 0}, {0, 0, -kPi / 4}});
            parts.push_back({{{0, 0, -1, 2, 0, 2, 22, 4}}, {1, 23, 0}, {0, 0, kPi / 4}});
            parts.push_back({{{0, -2, 0, 0, 4, 4, 22, 3}}, {0, 22, 7}, {0, tail, 0}});
            parts.push_back({{{0, -1, -1, 0, 1, 6, 20, -6}}, {0, 20, 0}});
            break;
        }
        case MobType::Salmon: {
            texture = "fish/salmon";
            texW = texH = 32;
            const float rear = -(m.inWater ? 1.0f : 1.3f) * 0.25f * std::sin((m.inWater ? 1.0f : 1.7f) * 0.6f * ageT);
            Part front{{{-1.5f, -2.5f, 0, 3, 5, 8, 0, 0}}, {0, 20, 0}};
            front.children.push_back({{{0, 0, 0, 0, 2, 3, 2, 1}}, {0, -4.5f, 5}});
            Part back{{{-1.5f, -2.5f, 0, 3, 5, 8, 0, 13}}, {0, 20, 8}, {0, rear, 0}};
            back.children.push_back({{{0, -2.5f, 0, 0, 5, 6, 20, 10}}, {0, 0, 8}});
            back.children.push_back({{{0, 0, 0, 0, 2, 4, 0, 2}}, {0, -4.5f, -1}});
            parts.push_back(front);
            parts.push_back(back);
            parts.push_back({{{-1, -2, -3, 2, 4, 3, 22, 0}}, {0, 20, 0}});
            parts.push_back({{{-2, 0, 0, 2, 0, 2, -4, 0}}, {-1.5f, 21.5f, 0}, {0, 0, -kPi / 4}});
            parts.push_back({{{0, 0, 0, 2, 0, 2, 0, 0}}, {1.5f, 21.5f, 0}, {0, 0, kPi / 4}});
            break;
        }
        case MobType::Bat: {
            texture = "bat";
            texW = texH = 64;
            const float wing = m.hanging ? kPi * 0.4f : std::cos(ageT * 1.3f) * kPi * 0.25f;
            parts.push_back({{{-3, -3, -3, 6, 6, 6, 0, 0}, {-4, -6, -2, 3, 4, 1, 24, 0}, {1, -6, -2, 3, 4, 1, 24, 0}}, {0, 0, 0}, {headPitch, headYaw, 0}});
            Part bodyP{{{-3, 4, -3, 6, 12, 6, 0, 16}, {-5, 16, 0, 10, 6, 1, 0, 34}}, {0, 0, 0}, {kPi / 4 + std::cos(ageT * 0.1f) * 0.15f, 0, 0}};
            Part right{{{-12, 1, 1.5f, 10, 16, 1, 42, 0}}, {0, 0, 0}, {0, wing, 0}};
            right.children.push_back({{{-8, 1, 0, 8, 12, 1, 24, 16}}, {-12, 1, 1.5f}, {0, wing * 0.5f, 0}});
            Part left{{{2, 1, 1.5f, 10, 16, 1, 42, 0}}, {0, 0, 0}, {0, -wing, 0}};
            left.children.push_back({{{0, 1, 0, 8, 12, 1, 24, 16}}, {12, 1, 1.5f}, {0, -wing * 0.5f, 0}});
            bodyP.children.push_back(right);
            bodyP.children.push_back(left);
            parts.push_back(bodyP);
            break;
        }
        case MobType::Zombie:
        case MobType::Husk:
        case MobType::Drowned:
        case MobType::Stray:
        case MobType::WitherSkeleton:
        case MobType::ZombiePigman:
        case MobType::Skeleton: {
            const bool z = m.type == MobType::Zombie || m.type == MobType::Husk || m.type == MobType::Drowned || m.type == MobType::ZombiePigman;
            texture = m.type == MobType::Zombie ? "zombie/zombie" : m.type == MobType::Husk ? "zombie/husk" : m.type == MobType::Drowned ? "zombie/drowned" : m.type == MobType::Stray ? "skeleton/stray"
                    : m.type == MobType::WitherSkeleton ? "skeleton/wither_skeleton" : m.type == MobType::ZombiePigman ? "zombie_pigman" : "skeleton/skeleton";
            texH = z ? 64.0f : 32.0f;
            const float prog = m.swingProgress > 0 ? 1.0f - m.swingProgress : 0.0f;
            biped(parts, !z, {headPitch, headYaw, swing, swingAmt, ageT, prog, m.aggressive, z ? 1 : (m.aggressive ? 2 : 0)});
            if (m.type == MobType::Drowned) {  // DrownedOuterLayer
                overlay = parts;
                for (Part& p : overlay) for (Box& b : p.boxes) b.delta += 0.5f;
                overlayTexture = "zombie/drowned_outer_layer";
            }
            if (m.type == MobType::Stray) {  // StrayClothingLayer: the same model inflated by 0.25 with the overlay texture
                overlay = parts;
                for (Part& p : overlay) for (Box& b : p.boxes) b.delta += 0.25f;
                overlayTexture = "skeleton/stray_overlay";
            }
            break;
        }
        case MobType::Vindicator:
        case MobType::Evoker:
        case MobType::Pillager:
        case MobType::Illusioner: {  // IllagerModel
            texture = m.type == MobType::Vindicator ? "illager/vindicator" : m.type == MobType::Evoker ? "illager/evoker"
                    : m.type == MobType::Illusioner ? "illager/illusioner" : "illager/pillager";
            texH = 64.0f;
            const float lLeg = std::cos(swing * 0.6662f + kPi) * 1.4f * swingAmt * 0.5f, rLeg = std::cos(swing * 0.6662f) * 1.4f * swingAmt * 0.5f;
            Part nose{{{-1, -1, -6, 2, 4, 2, 24, 0}}, {0, -2, 0}, {0, 0, 0}, {}};
            parts.push_back({{{-4, -10, -4, 8, 10, 8, 0, 0}}, {0, 0, 0}, {headPitch, headYaw, 0}, {nose}});
            parts.push_back({{{-4, 0, -3, 8, 12, 6, 16, 20}}, {0, 0, 0}, {0, 0, 0}, {Part{{{-4, 0, -3, 8, 18, 6, 0, 38, 0.5f}}, {0, 0, 0}, {0, 0, 0}, {}}}});
            parts.push_back({{{-2, 0, -2, 4, 12, 4, 0, 22}}, {-2, 12, 0}, {rLeg, 0, 0}, {}});
            parts.push_back({{{-2, 0, -2, 4, 12, 4, 0, 22, 0, true}}, {2, 12, 0}, {lLeg, 0, 0}, {}});
            const float zb = std::cos(ageT * 0.09f) * 0.05f + 0.05f;
            if (m.armPose == 2) {  // spellcasting: both arms raised and swaying
                const float sw2 = std::cos(ageT * 0.6662f) * 0.25f;
                parts.push_back({{{-3, -2, -2, 4, 12, 4, 40, 46}}, {-5, 2, 0}, {sw2, 0, 2.3561945f}, {}});
                parts.push_back({{{-1, -2, -2, 4, 12, 4, 40, 46, 0, true}}, {5, 2, 0}, {sw2, 0, -2.3561945f}, {}});
            } else if (m.armPose == 0) {
                parts.push_back({{{-8, -2, -2, 4, 8, 4, 44, 22}, {4, -2, -2, 4, 8, 4, 44, 22, 0, true}, {-4, 2, -2, 8, 4, 4, 40, 38}}, {0, 3, -1}, {-0.75f, 0, 0}, {}});
            } else {
                float rX, lX, rY = 0, lY = 0;
                if (m.armPose == 3) {  // BOW_AND_ARROW: both arms out front, following the head
                    rY = -0.1f + headYaw; lY = 0.1f + headYaw + 0.4f;
                    rX = -kPi / 2 + headPitch; lX = -kPi / 2 + headPitch;
                } else if (m.armPose >= 4) {  // crossbow hold / charge
                    rY = -0.3f + headYaw; lY = 0.6f + headYaw;
                    rX = -kPi / 2 + headPitch + 0.1f; lX = -1.5f + headPitch;
                } else {  // melee: arms raised and chopping
                    const float sp = m.swingProgress > 0 ? 1.0f - m.swingProgress : 0.0f;
                    const float f = std::sin(sp * kPi), f1 = std::sin((1.0f - (1.0f - sp) * (1.0f - sp)) * kPi);
                    rY = 0.15707964f; lY = -0.15707964f;
                    rX = -1.8849558f + std::cos(ageT * 0.09f) * 0.15f + f * 2.2f - f1 * 0.4f;
                    lX = std::cos(ageT * 0.19f) * 0.5f + f * 1.2f - f1 * 0.4f;
                }
                parts.push_back({{{-3, -2, -2, 4, 12, 4, 40, 46}}, {-5, 2, 0}, {rX, rY, zb}, {}});
                parts.push_back({{{-1, -2, -2, 4, 12, 4, 40, 46, 0, true}}, {5, 2, 0}, {lX, lY, -zb}, {}});
            }
            break;
        }
        case MobType::Vex: {  // VexModel extends BipedModel: hidden left leg + headwear, custom right leg, flapping wings
            texture = "illager/vex";
            texH = 64.0f;
            const float rArm = std::cos(swing * 0.6662f + kPi) * 2.0f * swingAmt * 0.5f;
            const float lArm = std::cos(swing * 0.6662f) * 2.0f * swingAmt * 0.5f;
            const float rLeg = std::cos(swing * 0.6662f) * 1.4f * swingAmt + kPi / 5.0f;  // VexModel extends BipedModel
            const float zb = std::cos(ageT * 0.09f) * 0.05f + 0.05f;
            parts.push_back({{{-4, -8, -4, 8, 8, 8, 0, 0}}, {0, 0, 0}, {headPitch, headYaw, 0}, {}});
            parts.push_back({{{-4, 0, -2, 8, 12, 4, 16, 16}}, {0, 0, 0}, {0, 0, 0}, {}});
            parts.push_back({{{-3, -2, -2, 4, 12, 4, 40, 16}}, {-5, 2, 0}, {rArm, 0, zb}, {}});
            parts.push_back({{{-1, -2, -2, 4, 12, 4, 40, 16, 0, true}}, {5, 2, 0}, {lArm, 0, -zb}, {}});
            parts.push_back({{{-1, -1, -2, 6, 10, 4, 32, 0}}, {-1.9f, 12, 0}, {rLeg, 0, 0}, {}});
            const float wy = 0.47123894f + std::cos(ageT * 0.8f) * kPi * 0.05f;
            parts.push_back({{{-20, 0, 0, 20, 12, 1, 0, 32}}, {0, 1, 2}, {0.47123894f, wy, 0.47123894f}, {}});
            parts.push_back({{{0, 0, 0, 20, 12, 1, 0, 32, 0, true}}, {0, 1, 2}, {0.47123894f, -wy, -0.47123894f}, {}});
            break;
        }
        case MobType::Witch: {  // WitchModel: villager body, crossed arms, long nose with a mole, and the stacked pointed hat
            texture = "witch";
            texH = 128.0f;
            const float lLeg = std::cos(swing * 0.6662f + kPi) * 1.4f * swingAmt * 0.5f, rLeg = std::cos(swing * 0.6662f) * 1.4f * swingAmt * 0.5f;
            Part hat3{{{0, 0, 0, 1, 2, 1, 0, 95, 0.25f}}, {1.75f, -2, 2}, {-0.20943952f, 0, 0.10471976f}, {}};
            Part hat2{{{0, 0, 0, 4, 4, 4, 0, 87}}, {1.75f, -4, 2}, {-0.10471976f, 0, 0.05235988f}, {hat3}};
            Part hat1{{{0, 0, 0, 7, 4, 7, 0, 76}}, {1.75f, -4, 2}, {-0.05235988f, 0, 0.02617994f}, {hat2}};
            Part hat{{{0, 0, 0, 10, 2, 10, 0, 64}}, {-5, -10.03125f, -5}, {0, 0, 0}, {hat1}};
            Part mole{{{0, 3, -6.75f, 1, 1, 1, 0, 0, -0.25f}}, {0, -2, 0}, {0, 0, 0}, {}};
            Part nose{{{-1, -1, -6, 2, 4, 2, 24, 0}}, {0, -2, 0}, {0, 0, 0}, {mole}};
            parts.push_back({{{-4, -10, -4, 8, 10, 8, 0, 0}}, {0, 0, 0}, {headPitch, headYaw, 0}, {nose, hat}});
            parts.push_back({{{-4, 0, -3, 8, 12, 6, 16, 20}}, {0, 0, 0}, {0, 0, 0}, {Part{{{-4, 0, -3, 8, 18, 6, 0, 38, 0.5f}}, {0, 0, 0}, {0, 0, 0}, {}}}});
            parts.push_back({{{-8, -2, -2, 4, 8, 4, 44, 22}, {4, -2, -2, 4, 8, 4, 44, 22, 0, true}, {-4, 2, -2, 8, 4, 4, 40, 38}}, {0, 3, -1}, {-0.75f, 0, 0}, {}});
            parts.push_back({{{-2, 0, -2, 4, 12, 4, 0, 22}}, {-2, 12, 0}, {rLeg, 0, 0}, {}});
            parts.push_back({{{-2, 0, -2, 4, 12, 4, 0, 22, 0, true}}, {2, 12, 0}, {lLeg, 0, 0}, {}});
            break;
        }
        case MobType::Enderman: {  // EndermanModel: a tall biped whose jaw (the head-wear box) stays put while the head lifts when it screams
            texture = "enderman/enderman";
            const float rArm = std::clamp((std::cos(swing * 0.6662f + kPi) * 2.0f * swingAmt * 0.5f + std::sin(ageT * 0.067f) * 0.05f) * 0.5f, -0.4f, 0.4f);
            const float lArm = std::clamp((std::cos(swing * 0.6662f) * 2.0f * swingAmt * 0.5f - std::sin(ageT * 0.067f) * 0.05f) * 0.5f, -0.4f, 0.4f);
            const float rLeg = std::clamp(std::cos(swing * 0.6662f) * 1.4f * swingAmt * 0.5f, -0.4f, 0.4f), lLeg = std::clamp(std::cos(swing * 0.6662f + kPi) * 1.4f * swingAmt * 0.5f, -0.4f, 0.4f);
            const float zb = std::cos(ageT * 0.09f) * 0.05f + 0.05f;
            const float headY = m.aggressive ? -18.0f : -13.0f;
            parts.push_back({{{-4, -8, -4, 8, 8, 8, 0, 0}}, {0, headY, 0}, {headPitch, headYaw, 0}});
            // EndermanModel.setRotationAngles copies the head's rotation point/angles to the jaw every frame
            parts.push_back({{{-4, -8, -4, 8, 8, 8, 0, 16, -0.5f}}, {0, headY, 0}, {headPitch, headYaw, 0}});
            parts.push_back({{{-4, 0, -2, 8, 12, 4, 32, 16}}, {0, -14, 0}, {0, 0, 0}});
            parts.push_back({{{-1, -2, -1, 2, 30, 2, 56, 0}}, {-3, -12, 0}, {rArm, 0, zb}});
            parts.push_back({{{-1, -2, -1, 2, 30, 2, 56, 0, 0, true}}, {5, -12, 0}, {lArm, 0, -zb}});
            parts.push_back({{{-1, 0, -1, 2, 30, 2, 56, 0}}, {-2, -5, 0}, {rLeg, 0, 0}});
            parts.push_back({{{-1, 0, -1, 2, 30, 2, 56, 0, 0, true}}, {2, -5, 0}, {lLeg, 0, 0}});
            eyes = true;
            eyesTexture = "enderman/enderman_eyes";
            break;
        }
        case MobType::Slime:  // SlimeModel: inner body with eyes and mouth, plus the translucent outer shell (SlimeGelLayer)
            texture = "slime/slime";
            parts.push_back({{{-3, 17, -3, 6, 6, 6, 0, 16}, {-3.25f, 18, -3.5f, 2, 2, 2, 32, 0}, {1.25f, 18, -3.5f, 2, 2, 2, 32, 4}, {0, 21, -3.5f, 1, 1, 1, 32, 8}}, {0, 0, 0}, {0, 0, 0}});
            overlay.push_back({{{-4, 16, -4, 8, 8, 8, 0, 0}}, {0, 0, 0}, {0, 0, 0}});
            overlayTexture = "slime/slime";
            break;
        case MobType::Creeper: {
            texture = "creeper/creeper";
            const float hy = 6;
            parts.push_back({{{-4, -8, -4, 8, 8, 8, 0, 0}}, {0, hy, 0}, {headPitch, headYaw, 0}});
            parts.push_back({{{-4, 0, -2, 8, 12, 4, 16, 16}}, {0, hy, 0}, {0, 0, 0}});
            const float a = std::cos(swing * 0.6662f) * 1.4f * swingAmt, b = std::cos(swing * 0.6662f + kPi) * 1.4f * swingAmt;
            parts.push_back({{{-2, 0, -2, 4, 6, 4, 0, 16}}, {-2, 12 + hy, 4}, {a, 0, 0}});
            parts.push_back({{{-2, 0, -2, 4, 6, 4, 0, 16}}, {2, 12 + hy, 4}, {b, 0, 0}});
            parts.push_back({{{-2, 0, -2, 4, 6, 4, 0, 16}}, {-2, 12 + hy, -4}, {b, 0, 0}});
            parts.push_back({{{-2, 0, -2, 4, 6, 4, 0, 16}}, {2, 12 + hy, -4}, {a, 0, 0}});
            break;
        }
        case MobType::Spider:
            texture = "spider/spider";
            spider(parts, headPitch, headYaw, swing, swingAmt);
            eyes = true;
            break;
        case MobType::Wolf: {  // WolfModel
            texture = "wolf/wolf";
            texW = 64; texH = 32;
            const float a = std::cos(swing * 0.6662f) * 1.4f * swingAmt, b = -a;
            parts.push_back({{{-2, -3, -2, 6, 6, 4, 0, 0}, {-2, -5, 0, 2, 2, 1, 16, 14}, {2, -5, 0, 2, 2, 1, 16, 14}, {-0.5f, 0, -5, 3, 3, 4, 0, 10}}, {-1, 13.5f, -7}, {headPitch, headYaw, 0}});
            parts.push_back({{{-3, -2, -3, 6, 9, 6, 18, 14}}, {0, 14, 2}, {kPi / 2, 0, 0}});
            parts.push_back({{{-3, -3, -3, 8, 6, 7, 21, 0}}, {-1, 14, -3}, {kPi / 2, 0, 0}});
            parts.push_back({{{0, 0, -1, 2, 8, 2, 0, 18}}, {-2.5f, 16, 7}, {a, 0, 0}});
            parts.push_back({{{0, 0, -1, 2, 8, 2, 0, 18}}, {0.5f, 16, 7}, {b, 0, 0}});
            parts.push_back({{{0, 0, -1, 2, 8, 2, 0, 18}}, {-2.5f, 16, -4}, {b, 0, 0}});
            parts.push_back({{{0, 0, -1, 2, 8, 2, 0, 18}}, {0.5f, 16, -4}, {a, 0, 0}});
            parts.push_back({{{0, 0, -1, 2, 8, 2, 9, 18}}, {-1, 12, 8}, {ageT, a, 0}});
            break;
        }
        case MobType::Ocelot: {  // OcelotModel
            texture = "cat/ocelot";
            texW = 64; texH = 32;
            const float a = std::cos(swing * 0.6662f) * swingAmt, b = -a;
            parts.push_back({{{-2.5f, -2, -3, 5, 4, 5, 0, 0}, {-1.5f, 0, -4, 3, 2, 2, 0, 24}, {-2, -3, 0, 1, 1, 2, 0, 10}, {1, -3, 0, 1, 1, 2, 6, 10}}, {0, 15, -9}, {headPitch, headYaw, 0}});
            parts.push_back({{{-2, 3, -8, 4, 16, 6, 20, 0}}, {0, 12, -10}, {kPi / 2, 0, 0}});
            parts.push_back({{{-0.5f, 0, 0, 1, 8, 1, 0, 15}}, {0, 15, 8}, {0.9f, 0, 0}});
            parts.push_back({{{-0.5f, 0, 0, 1, 8, 1, 4, 15}}, {0, 20, 14}, {1.7278761f + kPi / 4 * std::cos(swing) * swingAmt, 0, 0}});
            parts.push_back({{{-1, 0, 1, 2, 6, 2, 8, 13}}, {1.1f, 18, 5}, {a, 0, 0}});
            parts.push_back({{{-1, 0, 1, 2, 6, 2, 8, 13}}, {-1.1f, 18, 5}, {b, 0, 0}});
            parts.push_back({{{-1, 0, 0, 2, 10, 2, 40, 0}}, {1.2f, 14.1f, -5}, {b, 0, 0}});
            parts.push_back({{{-1, 0, 0, 2, 10, 2, 40, 0}}, {-1.2f, 14.1f, -5}, {a, 0, 0}});
            break;
        }
        case MobType::Panda: {  // PandaModel
            texture = "panda/panda";
            texW = 64; texH = 64;
            const float a = std::cos(swing * 0.6662f) * 1.4f * swingAmt, b = -a;
            parts.push_back({{{-6.5f, -5, -4, 13, 10, 9, 0, 6}, {-3.5f, 0, -6, 7, 5, 2, 45, 16}, {-8.5f, -8, -1, 5, 4, 1, 52, 25}, {3.5f, -8, -1, 5, 4, 1, 52, 25}}, {0, 11.5f, -17}, {headPitch, headYaw, 0}});
            parts.push_back({{{-9.5f, -13, -6.5f, 19, 26, 13, 0, 25}}, {0, 10, 0}, {kPi / 2, 0, 0}});
            parts.push_back({{{-3, 0, -3, 6, 9, 6, 40, 0}}, {-5.5f, 15, 9}, {a, 0, 0}});
            parts.push_back({{{-3, 0, -3, 6, 9, 6, 40, 0}}, {5.5f, 15, 9}, {b, 0, 0}});
            parts.push_back({{{-3, 0, -3, 6, 9, 6, 40, 0}}, {-5.5f, 15, -9}, {b, 0, 0}});
            parts.push_back({{{-3, 0, -3, 6, 9, 6, 40, 0}}, {5.5f, 15, -9}, {a, 0, 0}});
            break;
        }
        case MobType::PolarBear: {  // PolarBearModel
            texture = "bear/polarbear";
            texW = 128; texH = 64;
            const float a = std::cos(swing * 0.6662f) * 1.4f * swingAmt, b = -a;
            parts.push_back({{{-3.5f, -3, -3, 7, 7, 7, 0, 0}, {-2.5f, 1, -6, 5, 3, 3, 0, 44}, {-4.5f, -4, -1, 2, 2, 1, 26, 0}, {2.5f, -4, -1, 2, 2, 1, 26, 0, 0, true}}, {0, 10, -16}, {headPitch, headYaw, 0}});
            parts.push_back({{{-5, -13, -7, 14, 14, 11, 0, 19}, {-4, -25, -7, 12, 12, 10, 39, 0}}, {-2, 9, 12}, {kPi / 2, 0, 0}});
            parts.push_back({{{-2, 0, -2, 4, 10, 8, 50, 22}}, {-3.5f, 14, 6}, {a, 0, 0}});
            parts.push_back({{{-2, 0, -2, 4, 10, 8, 50, 22}}, {3.5f, 14, 6}, {b, 0, 0}});
            parts.push_back({{{-2, 0, -2, 4, 10, 6, 50, 40}}, {-2.5f, 14, -7}, {b, 0, 0}});
            parts.push_back({{{-2, 0, -2, 4, 10, 6, 50, 40}}, {2.5f, 14, -7}, {a, 0, 0}});
            break;
        }
        case MobType::Horse: case MobType::Donkey: case MobType::Mule: {  // HorseModel
            texW = 64; texH = 64;
            if (m.type == MobType::Donkey) texture = "horse/donkey";
            else if (m.type == MobType::Mule) texture = "horse/mule";
            else {
                static const std::map<std::string, std::string> kHorse = {{"white", "horse_white"}, {"creamy", "horse_creamy"}, {"chestnut", "horse_chestnut"},
                                                                          {"brown", "horse_brown"}, {"black", "horse_black"}, {"gray", "horse_gray"},
                                                                          {"dark_brown", "horse_darkbrown"}};
                const auto it = kHorse.find(m.color);
                texture = "horse/" + (it == kHorse.end() ? std::string("horse_brown") : it->second);
            }
            const float a = std::cos(swing * 0.6662f) * swingAmt;
            Part tail{{{-1.5f, 0, 0, 3, 14, 4, 42, 36}}, {0, -5, 2}, {kPi / 6, 0, 0}};
            parts.push_back({{{-5, -8, -17, 10, 10, 22, 0, 32, 0.05f}}, {0, 11, 5}, {0, 0, 0}, {tail}});
            const float yy = std::clamp(headYaw, -0.3490659f, 0.3490659f);
            parts.push_back({{{-2.05f, -6, -2, 4, 12, 7, 0, 35}, {-3, -11, -2, 6, 5, 7, 0, 13}, {-1, -11, 5.01f, 2, 16, 2, 56, 36},
                              {-2, -11, -7, 4, 5, 5, 0, 25}, {2, -9, -6, 1, 2, 2, 29, 5}, {-3, -9, -6, 1, 2, 2, 29, 5}},
                             {0, 4, -12}, {kPi / 6 + headPitch, yy, 0}});
            parts.push_back({{{-3, -1.01f, -1, 4, 11, 4, 48, 21, 0, true}}, {4, 14, 7}, {0.5f * a, 0, 0}});
            parts.push_back({{{-1, -1.01f, -1, 4, 11, 4, 48, 21}}, {-4, 14, 7}, {-0.5f * a, 0, 0}});
            parts.push_back({{{-3, -1.01f, -1.9f, 4, 11, 4, 48, 21, 0, true}}, {4, 6, -12}, {-0.8f * a, 0, 0}});
            parts.push_back({{{-1, -1.01f, -1.9f, 4, 11, 4, 48, 21}}, {-4, 6, -12}, {0.8f * a, 0, 0}});
            break;
        }
        case MobType::Llama: {  // LlamaModel
            texture = "llama/" + m.color;
            if (texture != "llama/brown" && texture != "llama/creamy" && texture != "llama/gray" && texture != "llama/white") texture = "llama/creamy";
            texW = 128; texH = 64;
            const float a = std::cos(swing * 0.6662f) * 1.4f * swingAmt, b = -a;
            parts.push_back({{{-2, -14, -10, 4, 4, 9, 0, 0}, {-4, -16, -6, 8, 18, 6, 0, 14}, {-4, -19, -4, 3, 3, 2, 17, 0}, {1, -19, -4, 3, 3, 2, 17, 0}}, {0, 7, -6}, {headPitch, headYaw, 0}});
            parts.push_back({{{-6, -10, -7, 12, 18, 10, 29, 0}}, {0, 5, 2}, {kPi / 2, 0, 0}});
            parts.push_back({{{-2, 0, -2, 4, 14, 4, 29, 29}}, {-3.5f, 10, 6}, {a, 0, 0}});
            parts.push_back({{{-2, 0, -2, 4, 14, 4, 29, 29}}, {3.5f, 10, 6}, {b, 0, 0}});
            parts.push_back({{{-2, 0, -2, 4, 14, 4, 29, 29}}, {-3.5f, 10, -5}, {b, 0, 0}});
            parts.push_back({{{-2, 0, -2, 4, 14, 4, 29, 29}}, {3.5f, 10, -5}, {a, 0, 0}});
            break;
        }
        case MobType::Dolphin: {  // DolphinModel
            texture = "dolphin";
            texW = 64; texH = 64;
            const float swim = std::cos(ageT * 0.3f) * 0.1f;
            Part tailFin{{{0, 0, 8, 1, 4, 5, 51, 0}}, {0, 0, 0}, {kPi / 3, 0, 0}};
            Part rightFin{{{-0.5f, -4, 0, 1, 4, 7, 48, 20, 0, true}}, {2, -2, 4}, {kPi / 3, 0, 2.0943952f}};
            Part leftFin{{{-0.5f, -4, 0, 1, 4, 7, 48, 20}}, {-2, -2, 4}, {kPi / 3, 0, -2.0943952f}};
            Part tail{{{-2, -2.5f, 0, 4, 5, 11, 0, 19}}, {0, -2.5f, 11}, {-0.10471976f - swim, 0, 0}};
            Part head{{{-4, -3, -3, 8, 7, 6, 0, 0}, {-1, 2, -7, 2, 2, 4, 0, 13}}, {0, -4, -3}, {0, 0, 0}};
            Part body{{{-4, -7, 0, 8, 7, 13, 22, 0}}, {0, 22, -5}, {headPitch - 0.05f - swim, headYaw, 0}};
            body.children.push_back(tailFin);
            body.children.push_back(rightFin);
            body.children.push_back(leftFin);
            tail.children.push_back(Part{{{-5, -0.5f, 0, 10, 1, 6, 19, 20}}, {0, 0, 9}, {-2 * swim, 0, 0}});
            body.children.push_back(tail);
            body.children.push_back(head);
            parts.push_back(body);
            break;
        }
        case MobType::TropicalFish: {  // TropicalFishAModel
            texture = "fish/tropical_a";
            texW = 32; texH = 32;
            const float tailA = -(m.inWater ? 1.0f : 1.5f) * 0.45f * std::sin(0.6f * ageT);
            parts.push_back({{{-1, -1.5f, -3, 2, 3, 6, 0, 0}}, {0, 22, 0}, {0, 0, 0}});
            parts.push_back({{{0, -1.5f, 0, 0, 3, 6, 22, -6}}, {0, 22, 3}, {0, tailA, 0}});
            parts.push_back({{{-2, -1, 0, 2, 2, 0, 2, 16}}, {-1, 22.5f, 0}, {0, kPi / 4, 0}});
            parts.push_back({{{0, -1, 0, 2, 2, 0, 2, 12}}, {1, 22.5f, 0}, {0, -kPi / 4, 0}});
            parts.push_back({{{0, -3, 0, 0, 3, 6, 10, -5}}, {0, 20.5f, -3}, {0, 0, 0}});
            break;
        }
        case MobType::Pufferfish: {  // PufferFishBigModel
            texture = "fish/pufferfish";
            texW = 32; texH = 32;
            const float finA = std::sin(ageT * 0.2f) * 0.4f;
            parts.push_back({{{-4, -8, -4, 8, 8, 8, 0, 0}}, {0, 22, 0}, {0, 0, 0}});
            parts.push_back({{{-2, 0, -1, 2, 1, 2, 24, 0}}, {-4, 15, -2}, {0, 0, -0.2f + finA}});
            parts.push_back({{{0, 0, -1, 2, 1, 2, 24, 3}}, {4, 15, -2}, {0, 0, 0.2f - finA}});
            parts.push_back({{{-4, -1, 0, 8, 1, 0, 15, 17}}, {0, 14, -4}, {kPi / 4, 0, 0}});
            parts.push_back({{{-4, -1, 0, 8, 1, 1, 14, 16}}, {0, 14, 0}, {0, 0, 0}});
            parts.push_back({{{-4, -1, 0, 8, 1, 0, 23, 18}}, {0, 14, 4}, {-kPi / 4, 0, 0}});
            parts.push_back({{{-1, -8, 0, 1, 8, 0, 5, 17}}, {-4, 22, -4}, {0, -kPi / 4, 0}});
            parts.push_back({{{0, -8, 0, 1, 8, 0, 1, 17}}, {4, 22, -4}, {0, kPi / 4, 0}});
            parts.push_back({{{-4, 0, 0, 8, 1, 0, 15, 20}}, {0, 22, -4}, {-kPi / 4, 0, 0}});
            parts.push_back({{{-4, 0, 0, 8, 1, 0, 15, 20}}, {0, 22, 0}, {0, 0, 0}});
            parts.push_back({{{-4, 0, 0, 8, 1, 0, 15, 20}}, {0, 22, 4}, {kPi / 4, 0, 0}});
            parts.push_back({{{-1, -8, 0, 1, 8, 0, 9, 17}}, {-4, 22, 4}, {0, kPi / 4, 0}});
            parts.push_back({{{0, -8, 0, 1, 8, 0, 9, 17}}, {4, 22, 4}, {0, -kPi / 4, 0}});
            break;
        }
        case MobType::Turtle: {  // TurtleModel
            texture = "turtle/big_sea_turtle";
            texW = 128; texH = 64;
            const float fl = std::cos(swing * 0.6662f * 0.6f) * 0.5f * swingAmt;
            parts.push_back({{{-3, -1, -3, 6, 5, 6, 3, 0}}, {0, 19, -10}, {headPitch, headYaw, 0}});
            parts.push_back({{{-9.5f, 3, -10, 19, 20, 6, 7, 37}, {-5.5f, 3, -13, 11, 18, 3, 31, 1}}, {0, 11, -10}, {kPi / 2, 0, 0}});
            parts.push_back({{{-2, 0, 0, 4, 1, 10, 1, 23}}, {-3.5f, 22, 11}, {fl, 0, 0}});
            parts.push_back({{{-2, 0, 0, 4, 1, 10, 1, 12}}, {3.5f, 22, 11}, {-fl, 0, 0}});
            parts.push_back({{{-13, 0, -2, 13, 1, 5, 27, 30}}, {-5, 21, -4}, {0, 0, -fl}});
            parts.push_back({{{0, 0, -2, 13, 1, 5, 27, 24}}, {5, 21, -4}, {0, 0, fl}});
            break;
        }
        case MobType::CaveSpider: {
            texture = "spider/cave_spider";
            spider(parts, headPitch, headYaw, swing, swingAmt);
            eyes = true;
            break;
        }
        case MobType::ZombieVillager: {
            texture = "zombie/zombie_villager";
            texH = 64.0f;
            biped(parts, false, {headPitch, headYaw, swing, swingAmt, ageT, m.swingProgress > 0 ? 1.0f - m.swingProgress : 0.0f, m.aggressive, 1});
            break;
        }
        case MobType::Silverfish: case MobType::Endermite: {
            texture = m.type == MobType::Silverfish ? "silverfish" : "endermite";
            for (int i = 0; i < 5; ++i)
                parts.push_back({{{-2, -2, -2, 4, 4, 3, 0, 0}}, {0.0f, 4.0f, static_cast<float>(-4 + i * 3)}, {0, 0, 0}});
            break;
        }
        case MobType::Guardian: {  // GuardianModel
            texture = "guardian";
            texW = 64; texH = 64;
            Part body;
            body.boxes = {{-6, 10, -8, 12, 12, 16, 0, 0}, {-8, 10, -6, 2, 12, 12, 0, 28},
                          {6, 10, -6, 2, 12, 12, 0, 28, 0, true}, {-6, 8, -6, 12, 2, 12, 16, 40},
                          {-6, 22, -6, 12, 2, 12, 16, 40}};
            body.angle = {headPitch, headYaw, 0};
            static const float ax[12] = {1.75f, 0.25f, 0, 0, 0.5f, 0.5f, 0.5f, 0.5f, 1.25f, 0.75f, 0, 0};
            static const float ay[12] = {0, 0, 0, 0, 0.25f, 1.75f, 1.25f, 0.75f, 0, 0, 0, 0};
            static const float az[12] = {0, 0, 0.25f, 1.75f, 0, 0, 0, 0, 0, 0, 0.75f, 1.25f};
            static const float px[12] = {0, 0, 8, -8, -8, 8, 8, -8, 0, 0, 8, -8};
            static const float py[12] = {-8, -8, -8, -8, 0, 0, 0, 0, 8, 8, 8, 8};
            static const float pz[12] = {8, -8, 0, 0, -8, -8, 8, 8, 8, -8, 0, 0};
            for (int i = 0; i < 12; ++i) {
                const float spread = 1.0f + std::cos(ageT * 1.5f + i) * 0.01f;
                Part s;
                s.boxes = {{-1, -4.5f, -1, 2, 9, 2, 0, 0}};
                s.angle = {kPi * ax[i], kPi * ay[i], kPi * az[i]};
                s.rp = {px[i] * spread, 16 + py[i] * spread, pz[i] * spread};
                body.children.push_back(s);
            }
            Part eye;
            eye.boxes = {{-1, 15, 0, 2, 2, 1, 8, 0}};
            eye.rp = {0, 0, -8.25f};
            body.children.push_back(eye);
            const float tw = std::sin(ageT * 0.2f);
            Part tail2;
            tail2.boxes = {{0, 14, 0, 2, 2, 6, 41, 32}, {1, 10.5f, 3, 1, 9, 9, 25, 19}};
            tail2.rp = {0.5f, 0.5f, 6};
            tail2.angle = {0, tw * kPi * 0.15f, 0};
            Part tail1;
            tail1.boxes = {{0, 14, 0, 3, 3, 7, 0, 54}};
            tail1.rp = {-1.5f, 0.5f, 14};
            tail1.angle = {0, tw * kPi * 0.1f, 0};
            tail1.children.push_back(tail2);
            Part tail0;
            tail0.boxes = {{-2, 14, 7, 4, 4, 8, 40, 0}};
            tail0.angle = {0, tw * kPi * 0.05f, 0};
            tail0.children.push_back(tail1);
            body.children.push_back(tail0);
            parts.push_back(body);
            break;
        }
        case MobType::Phantom: {  // PhantomModel
            texture = "phantom";
            texW = 64; texH = 64;
            const float f = ageT * 0.13f, wing = std::cos(f) * 16.0f * kPi / 180.0f;
            const float tailA = -(5.0f + std::cos(f * 2) * 5.0f) * kPi / 180.0f;
            Part tail2{{{-1, 0, 0, 1, 1, 6, 4, 29}}, {0, 0.5f, 6}, {tailA, 0, 0}};
            Part tail{{{-2, 0, 0, 3, 2, 6, 3, 20}}, {0, -2, 1}, {tailA, 0, 0}};
            tail.children.push_back(tail2);
            Part rw2{{{0, 0, 0, 13, 1, 9, 16, 24}}, {6, 0, 0}, {0, 0, 0.1f + wing}};
            Part rw{{{0, 0, 0, 6, 2, 9, 23, 12}}, {2, -2, -8}, {0, 0, 0.1f + wing}};
            rw.children.push_back(rw2);
            Part lw2{{{-13, 0, 0, 13, 1, 9, 16, 24, 0, true}}, {-6, 0, 0}, {0, 0, -0.1f - wing}};
            Part lw{{{-6, 0, 0, 6, 2, 9, 23, 12, 0, true}}, {-3, -2, -8}, {0, 0, -0.1f - wing}};
            lw.children.push_back(lw2);
            Part head{{{-4, -2, -5, 7, 3, 5, 0, 0}}, {0, 1, -7}, {0.2f, 0, 0}};
            Part body{{{-3, -2, -8, 5, 3, 9, 0, 8}}, {0, 0, 0}, {-0.1f, 0, 0}};
            body.children.push_back(tail);
            body.children.push_back(rw);
            body.children.push_back(lw);
            body.children.push_back(head);
            parts.push_back(body);
            break;
        }
        case MobType::Ravager: {  // RavagerModel
            texture = "illager/ravager";
            texW = 128; texH = 128;
            const float a = std::cos(swing * 0.6662f) * 0.4f * swingAmt, b = -a;
            Part jaw{{{-8, 0, -16, 16, 3, 16, 0, 36}}, {0, -2, 2}, {kPi * 0.01f, 0, 0}};
            Part head;
            head.boxes = {{-8, -20, -14, 16, 20, 16, 0, 0}, {-2, -6, -18, 4, 8, 4, 0, 0}};
            head.rp = {0, 16, -17};
            head.angle = {headPitch, headYaw, 0};
            head.children.push_back(jaw);
            Part hornL{{{0, -14, -2, 2, 14, 4, 74, 55}}, {-10, -14, -8}, {1.0995574f, 0, 0}};
            Part hornR{{{0, -14, -2, 2, 14, 4, 74, 55, 0, true}}, {8, -14, -8}, {1.0995574f, 0, 0}};
            head.children.push_back(hornL);
            head.children.push_back(hornR);
            Part neck{{{-5, -1, -18, 10, 10, 18, 68, 73}}, {0, -7, -1.5f}, {0, 0, 0}};
            neck.children.push_back(head);
            parts.push_back(neck);
            parts.push_back({{{-7, -10, -7, 14, 16, 20, 0, 55}, {-6, 6, -7, 12, 13, 18, 0, 91}}, {0, 1, 2}, {kPi / 2, 0, 0}});
            parts.push_back({{{-4, 0, -4, 8, 37, 8, 96, 0}}, {-8, -13, 18}, {a, 0, 0}});
            parts.push_back({{{-4, 0, -4, 8, 37, 8, 96, 0, 0, true}}, {8, -13, 18}, {b, 0, 0}});
            parts.push_back({{{-4, 0, -4, 8, 37, 8, 64, 0}}, {-8, -13, -5}, {b, 0, 0}});
            parts.push_back({{{-4, 0, -4, 8, 37, 8, 64, 0, 0, true}}, {8, -13, -5}, {a, 0, 0}});
            break;
        }
        case MobType::Ghast: {  // GhastModel: a 16-cube body with nine swaying tentacles, drawn at 2x
            texture = m.aggressive ? "ghast/ghast_shooting" : "ghast/ghast";
            texH = 64.0f;
            parts.push_back({{{-8, 8, -8, 16, 16, 16, 0, 0}}, {0, 0, 0}, {0, 0, 0}});
            static const int kLens[9] = {8, 13, 9, 11, 11, 10, 12, 9, 12};  // Java Random(1660L).nextInt(7)+8
            for (int j = 0; j < 9; ++j) {
                const float fx = ((((j % 3) - (j / 3 % 2) * 0.5f) + 0.25f) / 2.0f * 2.0f - 1.0f) * 5.0f;
                const float fz = ((j / 3) / 2.0f * 2.0f - 1.0f) * 5.0f;
                const float sway = 0.2f * std::sin(ageT * 0.3f + float(j)) + 0.4f;
                parts.push_back({{{-1.0f, -float(kLens[j]), -1.0f, 2, kLens[j], 2, 0, 0}}, {fx, 8.0f, fz}, {-sway, 0, 0}});
            }
            break;
        }
        case MobType::Shulker:
            texture="shulker/shulker"; texH=64;
            parts.push_back({{{-8,-8,-8,16,8,16,0,28}},{0,24,0}});
            parts.push_back({{{-8,-16,-8,16,12,16,0,0}},{0,24-12*m.squish,0},{0,m.squish*.22f,0}});
            parts.push_back({{{-3,0,-3,6,6,6,0,52}},{0,12,0}});
            break;
        case MobType::Blaze: {  // BlazeModel: a head with three orbiting hoops of four rods each (12 rods, uv 0,16)
            texture = "blaze";
            parts.push_back({{{-4, -4, -4, 8, 8, 8, 0, 0}}, {0, 24, 0}, {headPitch, headYaw, 0}});
            float f = ageT * kPi * -0.1f;
            for (int i = 0; i < 4; ++i, ++f)
                parts.push_back({{{-1, -8, -1, 2, 8, 2, 0, 16}}, {std::cos(f) * 9.0f, 24.0f - (-2.0f + std::cos((float(i * 2) + ageT) * 0.25f)), std::sin(f) * 9.0f}, {0, 0, 0}});
            f = kPi / 4.0f + ageT * kPi * 0.03f;
            for (int j = 4; j < 8; ++j, ++f)
                parts.push_back({{{-1, -8, -1, 2, 8, 2, 0, 16}}, {std::cos(f) * 7.0f, 24.0f - (2.0f + std::cos((float(j * 2) + ageT) * 0.25f)), std::sin(f) * 7.0f}, {0, 0, 0}});
            f = 0.47123894f + ageT * kPi * -0.05f;
            for (int k = 8; k < 12; ++k, ++f)
                parts.push_back({{{-1, -8, -1, 2, 8, 2, 0, 16}}, {std::cos(f) * 5.0f, 24.0f - (11.0f + std::cos((float(k) * 1.5f + ageT) * 0.5f)), std::sin(f) * 5.0f}, {0, 0, 0}});
            break;
        }
        case MobType::MagmaCube: {
            texture = "slime/magmacube";
            parts.push_back({{{-4, 16, -4, 8, 8, 8, 0, 16}, {-4.25f, 17, -4.5f, 2, 2, 2, 32, 0}, {1.25f, 17, -4.5f, 2, 2, 2, 32, 4}}, {0, 0, 0}, {0, 0, 0}});
            overlay.push_back({{{-5, 15, -5, 10, 10, 10, 0, 0}}, {0, 0, 0}, {0, 0, 0}});
            overlayTexture = "slime/magmacube";
            break;
        }
        case MobType::IronGolem: {
            texture = "iron_golem";
            texW = texH = 128.0f;
            const float la = std::cos(swing * 0.6662f) * 1.4f * swingAmt, ra = std::cos(swing * 0.6662f + kPi) * 1.4f * swingAmt;
            parts.push_back({{{-4, -8, -4, 8, 10, 8, 0, 0}}, {0, 26, 0}, {headPitch, headYaw, 0}, {}});
            parts.push_back({{{-9, 0, -6, 18, 12, 11, 0, 40}}, {0, 22, 0}, {0, 0, 0}, {}});
            parts.push_back({{{-3, 0, -3, 6, 12, 6, 60, 0}}, {-11, 24, 0}, {la, 0, 0}, {}});
            parts.push_back({{{-3, 0, -3, 6, 12, 6, 60, 0, 0, true}}, {11, 24, 0}, {ra, 0, 0}, {}});
            parts.push_back({{{-4, 0, -3, 8, 12, 6, 37, 0}}, {-6, 12, 0}, {ra, 0, 0}, {}});
            parts.push_back({{{-4, 0, -3, 8, 12, 6, 37, 0, 0, true}}, {6, 12, 0}, {la, 0, 0}, {}});
            break;
        }
        case MobType::Villager: {
            texture = "villager/villager";
            texH = 64.0f;
            Part nose{{{-1, -1, -6, 2, 4, 2, 24, 0}}, {0, -2, 0}, {0, 0, 0}, {}};
            parts.push_back({{{-4, -10, -4, 8, 10, 8, 0, 0}}, {0, 0, 0}, {headPitch, headYaw, 0}, {nose}});
            parts.push_back({{{-4, 0, -3, 8, 12, 6, 16, 20}}, {0, 0, 0}, {0, 0, 0}, {Part{{{-4, 0, -3, 8, 18, 6, 0, 38, 0.5f}}, {0, 0, 0}, {0, 0, 0}, {}}}});
            parts.push_back({{{-2, 0, -2, 4, 12, 4, 0, 22}}, {-2, 12, 0}, {std::cos(swing * 0.6662f) * 1.4f * swingAmt, 0, 0}, {}});
            parts.push_back({{{-2, 0, -2, 4, 12, 4, 0, 22, 0, true}}, {2, 12, 0}, {std::cos(swing * 0.6662f + kPi) * 1.4f * swingAmt, 0, 0}, {}});
            break;
        }
        case MobType::Chicken: {
            texture = "chicken";
            const float a = std::cos(swing * 0.6662f) * 1.4f * swingAmt, b = std::cos(swing * 0.6662f + kPi) * 1.4f * swingAmt;
            const float flap = m.onGround ? 0.0f : (std::sin((m.age + alpha) * 0.9f) + 1.0f) * 0.7f;  // ChickenEntity wing rotation
            parts.push_back({{{-2, -6, -2, 4, 6, 3, 0, 0}, {-2, -4, -4, 4, 2, 2, 14, 0}, {-1, -2, -3, 2, 2, 2, 14, 4}}, {0, 15, -4}, {headPitch, headYaw, 0}});
            parts.push_back({{{-3, -4, -3, 6, 8, 6, 0, 9}}, {0, 16, 0}, {kPi / 2, 0, 0}});
            parts.push_back({{{-1, 0, -3, 3, 5, 3, 26, 0}}, {-2, 19, 1}, {a, 0, 0}});
            parts.push_back({{{-1, 0, -3, 3, 5, 3, 26, 0}}, {1, 19, 1}, {b, 0, 0}});
            parts.push_back({{{0, 0, -3, 1, 4, 6, 24, 13}}, {-4, 13, 0}, {0, 0, flap}});
            parts.push_back({{{-1, 0, -3, 1, 4, 6, 24, 13}}, {4, 13, 0}, {0, 0, -flap}});
            break;
        }
    }
    // RenderHelper.enableStandardItemLighting in world space; hurt / dying mobs are tinted red
    static const V3 L0 = [] { V3 v{0.2f, 1.0f, -0.7f}; const float l = std::sqrt(0.04f + 1 + 0.49f); for (float& c : v) c /= l; return v; }();
    static const V3 L1 = [] { V3 v{-0.2f, 1.0f, 0.7f}; const float l = std::sqrt(0.04f + 1 + 0.49f); for (float& c : v) c /= l; return v; }();
    const bool red = m.hurtTime > 0 || m.deathTime > 0;
    const unsigned char b = static_cast<unsigned char>(std::clamp(brightness, 0.0f, 1.0f) * 255);
    auto pass = [&](const std::vector<Part>& ps, Texture2D t, Color tint, unsigned char bright = 255, unsigned char alpha = 255, const Mat* mat = nullptr) {
        const unsigned char bb = bright == 255 ? b : bright;
        Drawer d{texW, texH,
                 {static_cast<unsigned char>(tint.r * bb / 255), static_cast<unsigned char>(tint.g * bb / 255 * (red ? 0.6f : 1.0f)),
                  static_cast<unsigned char>(tint.b * bb / 255 * (red ? 0.6f : 1.0f)), 255},
                 L0, L1, alpha};
        rlSetTexture(t.id);
        rlBegin(RL_QUADS);
        for (const Part& p : ps) d.part(mat ? *mat : M, p);
        rlEnd();
        rlSetTexture(0);
    };
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    if (!g_shader.id) g_shader = LoadShaderFromMemory(kMobVs, kMobFs);
    BeginShaderMode(g_shader);
    pass(parts, tex(texture), WHITE);
    if (m.type == MobType::Illusioner && m.invisible) {  // IllusionerRenderer.doRender: four offset copies while invisible
        for (int i = 0; i < 4; ++i) {
            const Mat C = T(m.ghost[i][0] + std::cos(float(i) + ageT * 0.5f) * 0.025f,
                            m.ghost[i][1] + std::cos(float(i) + ageT * 0.75f) * 0.0125f,
                            m.ghost[i][2] + std::cos(float(i) + ageT * 0.7f) * 0.025f) * M;
            rlDrawRenderBatchActive();
            pass(parts, tex(texture), WHITE, 255, 255, &C);
        }
    }
    if (!wool.empty()) pass(wool, tex("sheep/sheep_fur"), fleece(m.color));
    if (!overlay.empty()) pass(overlay, tex(overlayTexture), WHITE);
    if (eyes) {  // SpiderEyesLayer: the glowing eyes ignore the light level
        rlDrawRenderBatchActive();
        pass(parts, tex(eyesTexture), WHITE, 254);
    }
    if (m.type == MobType::Creeper && swell > 0 && static_cast<int>(swell * 10.0f) % 2 != 0) {  // getColorMultiplier: white flash
        rlDrawRenderBatchActive();
        Texture2D white{};  // id 0 = raylib's default 1x1 white texture
        pass(parts, white, WHITE, 254, static_cast<unsigned char>(std::clamp(swell * 0.2f, 0.0f, 1.0f) * 255 + 48));
    }
    rlDrawRenderBatchActive();
    EndShaderMode();
    rlEnableBackfaceCulling();
}

// EvokerFangsRenderer.doRender: the bone jaws rise out of the ground over the 20-tick bite animation
void drawEvokerFangs(double x, double y, double z, float yawDeg, float progress, float brightness) {
    if (progress <= 0.0f) return;
    float sc = 2.0f;
    if (progress > 0.9f) sc = 2.0f * (1.0f - progress) / 0.1f;
    float f = std::min(1.0f, progress * 2.0f);
    f = 1.0f - f * f * f;
    const float rise = (progress + std::sin(progress * 2.7f)) * 0.6f * 12.0f;
    const float jawY = 24.0f - rise;
    std::vector<Part> parts;
    parts.push_back({{{0, 0, 0, 10, 12, 10, 0, 0}}, {-5, jawY, -5}, {0, 0, 0}});
    parts.push_back({{{0, 0, 0, 4, 14, 8, 40, 0}}, {1.5f, jawY, -4}, {0, 0, kPi - f * 0.35f * kPi}});
    parts.push_back({{{0, 0, 0, 4, 14, 8, 40, 0}}, {-1.5f, jawY, 4}, {0, kPi, kPi + f * 0.35f * kPi}});
    // model.render(0.03125) = 0.5/16; Drawer divides model pixels by 16
    Mat M = T(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)) * R((90.0f - yawDeg) * kPi / 180.0f, 1) * S(-sc, -sc, sc) * T(0, -0.626f, 0) * S(0.5f, 0.5f, 0.5f);
    static const V3 L0 = [] { V3 v{0.2f, 1.0f, -0.7f}; const float l = std::sqrt(0.04f + 1 + 0.49f); for (float& c : v) c /= l; return v; }();
    static const V3 L1 = [] { V3 v{-0.2f, 1.0f, 0.7f}; const float l = std::sqrt(0.04f + 1 + 0.49f); for (float& c : v) c /= l; return v; }();
    const unsigned char b = static_cast<unsigned char>(std::clamp(brightness, 0.0f, 1.0f) * 255);
    Drawer d{64, 32, {b, b, b, 255}, L0, L1, 255};
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    if (!g_shader.id) g_shader = LoadShaderFromMemory(kMobVs, kMobFs);
    BeginShaderMode(g_shader);
    rlSetTexture(tex("illager/evoker_fangs").id);
    rlBegin(RL_QUADS);
    if (std::getenv("MC_FANG_DEBUG")) { V3 q = M.point({0.0f, jawY / 16.0f, 0.0f}); std::fprintf(stderr, "fang vertex %.3f %.3f %.3f sc %.2f\n", q[0], q[1], q[2], sc); }
    for (const Part& p : parts) d.part(M, p);
    rlEnd();
    rlSetTexture(0);
    EndShaderMode();
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
}

// ArrowRenderer: two crossed shaft planes plus the fletching plates; yaw / pitch in degrees from the velocity
void drawArrow(double x, double y, double z, float yaw, float pitch, float brightness) {
    Mat M = T(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)) * R((yaw - 90.0f) * kPi / 180.0f, 1) *
            R(pitch * kPi / 180.0f, 2) * R(kPi / 4, 0) * S(0.05625f, 0.05625f, 0.05625f) * T(-4, 0, 0);
    const unsigned char b = static_cast<unsigned char>(std::clamp(brightness, 0.0f, 1.0f) * 255);
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    rlSetTexture(tex("projectiles/arrow").id);
    rlBegin(RL_QUADS);
    rlColor4ub(b, b, b, 255);
    auto vtx = [&](float px, float py, float pz, float u, float v) {
        const V3 q = M.point({px, py, pz});
        rlTexCoord2f(u, v);
        rlVertex3f(q[0], q[1], q[2]);
    };
    for (int sgn = 0; sgn < 2; ++sgn) {  // fletching plate, both faces
        if (sgn == 0) { vtx(-7, -2, -2, 0.0f, 0.15625f); vtx(-7, -2, 2, 0.15625f, 0.15625f); vtx(-7, 2, 2, 0.15625f, 0.3125f); vtx(-7, 2, -2, 0.0f, 0.3125f); }
        else { vtx(-7, 2, -2, 0.0f, 0.15625f); vtx(-7, 2, 2, 0.15625f, 0.15625f); vtx(-7, -2, 2, 0.15625f, 0.3125f); vtx(-7, -2, -2, 0.0f, 0.3125f); }
    }
    for (int i = 0; i < 4; ++i) {  // shaft: one plane rotated four times by 90 degrees about the arrow axis
        const Mat P = M * R(i * kPi / 2, 0);
        auto pv = [&](float px, float py, float u, float v) {
            const V3 q = P.point({px, py, 0});
            rlTexCoord2f(u, v);
            rlVertex3f(q[0], q[1], q[2]);
        };
        pv(-8, -2, 0.0f, 0.0f); pv(8, -2, 0.5f, 0.0f); pv(8, 2, 0.5f, 0.15625f); pv(-8, 2, 0.0f, 0.15625f);
    }
    rlEnd();
    rlSetTexture(0);
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
}

// FirstPersonRenderer.renderArmFirstPerson (right arm, empty hand), drawn in eye space: +x right, +y up, camera looks down -z
void drawFirstPersonArm(float swing, float equip, float brightness) {
    const float f1 = std::sqrt(swing), f2 = -0.3f * std::sin(f1 * kPi), f3 = 0.4f * std::sin(f1 * kPi * 2.0f), f4 = -0.4f * std::sin(swing * kPi);
    const float f5 = std::sin(swing * swing * kPi), f6 = std::sin(f1 * kPi), rad = kPi / 180.0f;
    Mat M = T(f2 + 0.64000005f, f3 - 0.6f + equip * -0.6f, f4 - 0.71999997f) * R(45.0f * rad, 1) * R(f6 * 70.0f * rad, 1) * R(f5 * -20.0f * rad, 2) *
            T(-1.0f, 3.6f, 3.5f) * R(120.0f * rad, 2) * R(200.0f * rad, 0) * R(-135.0f * rad, 1) * T(5.6f, 0, 0);
    std::vector<Part> base, over;
    base.push_back({{{-3, -2, -2, 4, 12, 4, 40, 16}}, {-5, 2, 0}, {0, 0, 0}});
    over.push_back({{{-3, -2, -2, 4, 12, 4, 40, 32, 0.25f}}, {-5, 2, 0}, {0, 0, 0}});
    const V3 L0 = {0.0f, 0.0f, 1.0f}, L1 = {0.0f, 0.0f, 1.0f};  // eye-space light: the arm is lit evenly
    const unsigned char b = static_cast<unsigned char>(std::clamp(brightness, 0.0f, 1.0f) * 255);
    Drawer d{64, 64, {b, b, b, 255}, L0, L1};
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    rlSetTexture(tex("steve").id);
    rlBegin(RL_QUADS);
    for (const Part& part : base) d.part(M, part);
    for (const Part& part : over) d.part(M, part);
    rlEnd();
    rlSetTexture(0);
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
}

void drawPlayer(const float root[12], const PlayerPose& p, float brightness, bool gui) {
    Mat M;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j) M.m[i][j] = root[i * 4 + j];
    M = M * R((180.0f - p.bodyYaw) * kPi / 180.0f, 1);
    if (p.gliding) M=M*T(0,.55f,.7f)*R(-(80+p.pitch)*DEG2RAD,0);
    M = M * S(-1, -1, 1) * S(0.9375f, 0.9375f, 0.9375f) * T(0, -1.501f, 0);
    const float hy = (p.headYaw - p.bodyYaw) * kPi / 180.0f, hp = p.pitch * kPi / 180.0f;
    const float sw = p.swing, a = p.swingAmount;
    // BipedModel.setRotationAngles
    float rArm = std::cos(sw * 0.6662f + kPi) * 2.0f * a * 0.5f, lArm = std::cos(sw * 0.6662f) * 2.0f * a * 0.5f;
    const float rLeg = std::cos(sw * 0.6662f) * 1.4f * a, lLeg = std::cos(sw * 0.6662f + kPi) * 1.4f * a;
    float rArmZ = std::cos(p.age * 0.09f) * 0.05f + 0.05f, lArmZ = -rArmZ;
    rArm += std::sin(p.age * 0.067f) * 0.05f;
    lArm -= std::sin(p.age * 0.067f) * 0.05f;
    float bodyX = 0, legZ = 0.1f, legY = 12, headY = 0;
    if (p.sneaking) { bodyX = 0.5f; rArm += 0.4f; lArm += 0.4f; legZ = 4.0f; legY = 9.0f; headY = 1.0f; }
    std::vector<Part> base, over;
    base.push_back({{{-4, -8, -4, 8, 8, 8, 0, 0}}, {0, headY, 0}, {hp, hy, 0}});
    over.push_back({{{-4, -8, -4, 8, 8, 8, 32, 0, 0.5f}}, {0, headY, 0}, {hp, hy, 0}});
    base.push_back({{{-4, 0, -2, 8, 12, 4, 16, 16}}, {0, 0, 0}, {bodyX, 0, 0}});
    over.push_back({{{-4, 0, -2, 8, 12, 4, 16, 32, 0.25f}}, {0, 0, 0}, {bodyX, 0, 0}});
    base.push_back({{{-3, -2, -2, 4, 12, 4, 40, 16}}, {-5, 2, 0}, {rArm, 0, rArmZ}});
    over.push_back({{{-3, -2, -2, 4, 12, 4, 40, 32, 0.25f}}, {-5, 2, 0}, {rArm, 0, rArmZ}});
    base.push_back({{{-1, -2, -2, 4, 12, 4, 32, 48}}, {5, 2, 0}, {lArm, 0, lArmZ}});
    over.push_back({{{-1, -2, -2, 4, 12, 4, 48, 48, 0.25f}}, {5, 2, 0}, {lArm, 0, lArmZ}});
    base.push_back({{{-2, 0, -2, 4, 12, 4, 0, 16}}, {-1.9f, legY, legZ}, {rLeg, 0, 0}});
    over.push_back({{{-2, 0, -2, 4, 12, 4, 0, 32, 0.25f}}, {-1.9f, legY, legZ}, {rLeg, 0, 0}});
    base.push_back({{{-2, 0, -2, 4, 12, 4, 16, 48}}, {1.9f, legY, legZ}, {lLeg, 0, 0}});
    over.push_back({{{-2, 0, -2, 4, 12, 4, 0, 48, 0.25f}}, {1.9f, legY, legZ}, {lLeg, 0, 0}});

    auto norm = [](V3 v) { const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); for (float& c : v) c /= l; return v; };
    // world: RenderHelper.enableStandardItemLighting; GUI: lights in screen space (y points down there)
    const V3 L0 = gui ? norm({0.2f, -1.0f, 0.7f}) : norm({0.2f, 1.0f, -0.7f}), L1 = gui ? norm({-0.2f, -1.0f, 0.7f}) : norm({-0.2f, 1.0f, 0.7f});
    const unsigned char b = static_cast<unsigned char>(std::clamp(brightness, 0.0f, 1.0f) * 255);
    Drawer d{64, 64, {b, b, b, 255}, L0, L1};
    const Texture2D t = tex("steve");
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    rlSetTexture(t.id);
    rlBegin(RL_QUADS);
    for (const Part& part : base) d.part(M, part);
    for (const Part& part : over) d.part(M, part);
    rlEnd();
    if (p.elytra) {
        rlSetTexture(tex("elytra").id);
        rlBegin(RL_QUADS);
        Drawer wing{64,32,{b,b,b,255},L0,L1};
        for (int side : {-1,1}) {
            Mat shoulder=M*T(side*.28f,0,.16f)*S(float(side),1,1)*R(p.gliding?-.96f:-.22f,2)*R(.15f,0);
            wing.box(shoulder,{0,0,0,10,20,2,22,0});
        }
        rlEnd();
    }
    rlSetTexture(0);
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
}

}  // namespace mc::client
