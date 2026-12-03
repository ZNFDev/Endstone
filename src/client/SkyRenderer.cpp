#include "client/SkyRenderer.hpp"

#include <algorithm>
#include <cmath>

#include <rlgl.h>

#include "core/JavaRandom.hpp"
#include "world/Block.hpp"
#include "world/World.hpp"

namespace mc::client {

namespace {

constexpr float kCloudCell = 12.0f;
constexpr float kCloudHeight = 128.0f;
constexpr float kCloudThickness = 4.0f;

void quad(Vector3 c, Vector3 u, Vector3 v, float su, float sv, float u0, float v0, float u1, float v1) {
    const Vector3 p[4] = {
        {c.x - u.x * su - v.x * sv, c.y - u.y * su - v.y * sv, c.z - u.z * su - v.z * sv},
        {c.x + u.x * su - v.x * sv, c.y + u.y * su - v.y * sv, c.z + u.z * su - v.z * sv},
        {c.x + u.x * su + v.x * sv, c.y + u.y * su + v.y * sv, c.z + u.z * su + v.z * sv},
        {c.x - u.x * su + v.x * sv, c.y - u.y * su + v.y * sv, c.z - u.z * su + v.z * sv}};
    const float uv[4][2] = {{u0, v1}, {u1, v1}, {u1, v0}, {u0, v0}};
    for (int i = 0; i < 4; ++i) { rlTexCoord2f(uv[i][0], uv[i][1]); rlVertex3f(p[i].x, p[i].y, p[i].z); }
}

}  // namespace

SkyRenderer::~SkyRenderer() {
    if (loaded_) { UnloadTexture(sun_); UnloadTexture(moon_); }
    if (endSky_.id != 0) UnloadTexture(endSky_);
    if (endPortal_.id != 0) UnloadTexture(endPortal_);
}

bool SkyRenderer::load(const std::string& root) {
    sun_ = LoadTexture((root + "textures/environment/sun.png").c_str());
    moon_ = LoadTexture((root + "textures/environment/moon_phases.png").c_str());
    Image c = LoadImage((root + "textures/environment/clouds.png").c_str());
    if (sun_.id == 0 || moon_.id == 0 || !c.data) return false;
    SetTextureFilter(sun_, TEXTURE_FILTER_POINT);
    SetTextureFilter(moon_, TEXTURE_FILTER_POINT);
    // End sky star texture; a missing file degrades to the flat sky colour.
    endSky_ = LoadTexture((root + "textures/environment/end_sky.png").c_str());
    if (endSky_.id != 0) {
        SetTextureFilter(endSky_, TEXTURE_FILTER_POINT);
        SetTextureWrap(endSky_, TEXTURE_WRAP_REPEAT);  // vanilla tiles it 16x across each cube face
    }
    endPortal_ = LoadTexture((root + "textures/entity/end_portal.png").c_str());
    if (endPortal_.id != 0) {
        SetTextureFilter(endPortal_, TEXTURE_FILTER_POINT);
        SetTextureWrap(endPortal_, TEXTURE_WRAP_REPEAT);
    }
    ImageFormat(&c, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    clouds_.assign(256 * 256, false);
    const unsigned char* px = static_cast<const unsigned char*>(c.data);
    for (int i = 0; i < 256 * 256 && i < c.width * c.height; ++i) clouds_[i] = px[i * 4 + 3] >= 128;
    UnloadImage(c);

    JavaRandom rng(10842);  // same seed vanilla uses for its star field
    for (int i = 0; i < 1500; ++i) {
        float x = rng.nextFloat() * 2 - 1, y = rng.nextFloat() * 2 - 1, z = rng.nextFloat() * 2 - 1;
        const float len = std::sqrt(x * x + y * y + z * z);
        if (len < 0.1f || len > 1.0f) continue;
        stars_.push_back({x / len, y / len, z / len});
    }
    loaded_ = true;
    return true;
}

void SkyRenderer::drawCelestials(const Camera3D& cam, long long time, float daylight) {
    if (!loaded_) return;
    const double angle = std::fmod(static_cast<double>(time), 24000.0) / 24000.0 * 2.0 * 3.14159265358979;
    const float ca = static_cast<float>(std::cos(angle)), sa = static_cast<float>(std::sin(angle));
    const Vector3 eye = cam.position;

    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    BeginBlendMode(BLEND_ADDITIVE);

    // Stars (rotate with the sky, fade in at night)
    // WorldProvider.getStarBrightness: f = 1 - (cos(angle) * 2 + 0.25); brightness = f^2 * 0.5
    const float f = std::clamp(1.0f - (sa * 2.0f + 0.25f), 0.0f, 1.0f);
    const float night = f * f * 0.5f;
    if (night > 0.02f) {
        rlSetTexture(rlGetTextureIdDefault());
        rlBegin(RL_QUADS);
        rlColor4f(1, 1, 1, night);
        for (const Vector3& s : stars_) {
            const Vector3 d{s.x * ca - s.y * sa, s.x * sa + s.y * ca, s.z};  // rotate about Z
            const Vector3 c{eye.x + d.x * 100, eye.y + d.y * 100, eye.z + d.z * 100};
            Vector3 u{-d.z, 0, d.x};
            const float ul = std::sqrt(u.x * u.x + u.z * u.z);
            if (ul < 1e-4f) continue;
            u = {u.x / ul, 0, u.z / ul};
            const Vector3 v{d.y * u.z, d.z * u.x - d.x * u.z, -d.y * u.x};
            quad(c, u, v, 0.22f, 0.22f, 0, 0, 1, 1);
        }
        rlEnd();
        rlDrawRenderBatchActive();
        rlSetTexture(0);
    }

    auto body = [&](Texture2D tex, Vector3 dir, float half, float u0, float v0, float u1, float v1) {
        if (dir.y < -0.12f) return;
        const Vector3 c{eye.x + dir.x * 100, eye.y + dir.y * 100, eye.z + dir.z * 100};
        const Vector3 u{0, 0, 1}, v{-dir.y, dir.x, 0};
        rlSetTexture(tex.id);
        rlBegin(RL_QUADS);
        rlColor4ub(255, 255, 255, 255);
        quad(c, u, v, half, half, u0, v0, u1, v1);
        rlEnd();
        rlDrawRenderBatchActive();
        rlSetTexture(0);
    };
    body(sun_, {ca, sa, 0}, 30.0f, 0, 0, 1, 1);
    const int phase = static_cast<int>((time / 24000) % 8);
    const float pu = (phase % 4) * 0.25f, pv = (phase / 4) * 0.5f;
    body(moon_, {-ca, -sa, 0}, 20.0f, pu, pv, pu + 0.25f, pv + 0.5f);

    EndBlendMode();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
    rlEnableDepthTest();
}

void SkyRenderer::drawEndSky(const Camera3D& cam) {
    if (endSky_.id == 0) return;
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    rlSetTexture(endSky_.id);
    // RenderEndSky renders the six cube faces centred on the camera, each rotated into place.
    for (int i = 0; i < 6; ++i) {
        rlPushMatrix();
        rlTranslatef(cam.position.x, cam.position.y, cam.position.z);
        if (i == 1) rlRotatef(90, 1, 0, 0);
        if (i == 2) rlRotatef(-90, 1, 0, 0);
        if (i == 3) rlRotatef(180, 1, 0, 0);
        if (i == 4) rlRotatef(90, 0, 0, 1);
        if (i == 5) rlRotatef(-90, 0, 0, 1);
        rlBegin(RL_QUADS);
        rlColor4ub(40, 40, 40, 255);
        rlTexCoord2f(0, 0);    rlVertex3f(-100, -100, -100);
        rlTexCoord2f(0, 16);   rlVertex3f(-100, -100, 100);
        rlTexCoord2f(16, 16);  rlVertex3f(100, -100, 100);
        rlTexCoord2f(16, 0);   rlVertex3f(100, -100, -100);
        rlEnd();
        rlPopMatrix();
    }
    rlSetTexture(0);
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
    rlEnableDepthTest();
}

namespace {
// EndPortalTileEntityRenderer.getPasses: more layers when the player is close.
int portalPasses(float distSq) {
    if (distSq > 36864.0f) return 1;
    if (distSq > 25600.0f) return 3;
    if (distSq > 16384.0f) return 5;
    if (distSq > 9216.0f) return 7;
    if (distSq > 4096.0f) return 9;
    if (distSq > 1024.0f) return 11;
    if (distSq > 576.0f) return 13;
    if (distSq > 256.0f) return 14;
    return 15;
}
}  // namespace

void SkyRenderer::drawEndPortalFaces(const Camera3D& cam, World& world) {
    if (endPortal_.id == 0) return;
    const int px = static_cast<int>(std::floor(cam.position.x));
    const int py = static_cast<int>(std::floor(cam.position.y));
    const int pz = static_cast<int>(std::floor(cam.position.z));
    const BlockId portal = blockState("end_portal");
    struct Slot { int x, y, z; };
    std::vector<Slot> slots;
    for (int y = py - 10; y <= py + 10; ++y)
        for (int z = pz - 12; z <= pz + 12; ++z)
            for (int x = px - 12; x <= px + 12; ++x)
                if (world.getBlock(x, y, z) == portal) slots.push_back({x, y, z});
    if (slots.empty()) return;

    const int millis = static_cast<int>(GetTime() * 1000.0) % 800000;
    const float scrollPhase = static_cast<float>(millis) / 800000.0f;
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    rlDisableBackfaceCulling();

    for (const Slot& s : slots) {
        const float dx = s.x + 0.5f - cam.position.x;
        const float dy = s.y + 0.75f - cam.position.y;
        const float dz = s.z + 0.5f - cam.position.z;
        const int passes = portalPasses(dx * dx + dy * dy + dz * dz);
        for (int pass = 0; pass < passes; ++pass) {
            const float f2 = static_cast<float>(pass + 1);
            const float f1 = pass == 0 ? 0.15f : 2.0f / (18.0f - static_cast<float>(pass));
            // EndPortalTileEntityRenderer reseeds Random(31100) per tile, so colours depend only on the pass.
            const uint32_t h = static_cast<uint32_t>(pass * 2654435761u + 31100u);
            auto rnd = [&](int shift) { return ((h >> shift) & 255u) / 255.0f; };
            const float cr = (0.1f + 0.5f * rnd(0)) * f1;
            const float cg = (0.4f + 0.5f * rnd(8)) * f1;
            const float cb = (0.5f + 0.5f * rnd(16)) * f1;
            BeginBlendMode(pass == 0 ? BLEND_ALPHA : BLEND_ADDITIVE);
            rlSetTexture(pass == 0 ? endSky_.id : endPortal_.id);
            const float angle = std::fmod((f2 * f2 * 4321.0f + f2 * 9.0f) * 2.0f, 360.0f) * DEG2RAD;
            const float ca = std::cos(angle), sa = std::sin(angle);
            const float scale = (4.5f - f2 / 4.0f) * 0.5f;  // texgen S/T scale, eye-space units
            const float su = 17.0f / f2 + scrollPhase * 3.0f;
            const float sv = (2.0f + f2 / 1.5f) * scrollPhase * 2.0f;
            auto uv = [&](float wx, float wz, float& u, float& v) {
                const float rx = wx - cam.position.x, rz = wz - cam.position.z;
                u = (rx * ca + rz * sa) * scale + su;
                v = (-rx * sa + rz * ca) * scale + sv;
            };
            rlBegin(RL_QUADS);
            rlColor4f(cr, cg, cb, 1.0f);
            float u, v;
            const float yTop = s.y + 0.75f;
            uv(static_cast<float>(s.x), static_cast<float>(s.z), u, v); rlTexCoord2f(u, v); rlVertex3f(static_cast<float>(s.x), yTop, static_cast<float>(s.z));
            uv(static_cast<float>(s.x), static_cast<float>(s.z + 1), u, v); rlTexCoord2f(u, v); rlVertex3f(static_cast<float>(s.x), yTop, static_cast<float>(s.z + 1));
            uv(static_cast<float>(s.x + 1), static_cast<float>(s.z + 1), u, v); rlTexCoord2f(u, v); rlVertex3f(static_cast<float>(s.x + 1), yTop, static_cast<float>(s.z + 1));
            uv(static_cast<float>(s.x + 1), static_cast<float>(s.z), u, v); rlTexCoord2f(u, v); rlVertex3f(static_cast<float>(s.x + 1), yTop, static_cast<float>(s.z));
            rlEnd();
            rlDrawRenderBatchActive();
        }
    }
    rlSetTexture(0);
    EndBlendMode();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
}

void SkyRenderer::drawClouds(const Camera3D& cam, long long time, float partial, float daylight, int renderDistance) {
    if (!loaded_) return;
    const float drift = (static_cast<float>(time) + partial) * 0.03f;
    const int R = std::min(30, static_cast<int>(std::ceil(renderDistance * 16.0f / kCloudCell)) + 3);
    const int ccx = static_cast<int>(std::floor((cam.position.x - drift) / kCloudCell));
    const int ccz = static_cast<int>(std::floor(cam.position.z / kCloudCell));
    const float tone = 0.12f + 0.88f * daylight;
    auto solid = [&](int x, int z) { return clouds_[((z & 255) << 8) | (x & 255)]; };

    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    rlSetTexture(rlGetTextureIdDefault());
    rlBegin(RL_QUADS);
    const float y0 = kCloudHeight, y1 = kCloudHeight + kCloudThickness;
    auto face = [&](float shade, float a, float x0, float yA, float z0, float x1, float yB, float z1, bool horizontal) {
        rlColor4f(tone * shade, tone * shade, tone * shade, a);
        if (horizontal) {
            rlVertex3f(x0, yA, z0); rlVertex3f(x0, yA, z1); rlVertex3f(x1, yA, z1); rlVertex3f(x1, yA, z0);
        } else if (x0 == x1) {
            rlVertex3f(x0, yA, z0); rlVertex3f(x0, yB, z0); rlVertex3f(x0, yB, z1); rlVertex3f(x0, yA, z1);
        } else {
            rlVertex3f(x0, yA, z0); rlVertex3f(x0, yB, z0); rlVertex3f(x1, yB, z0); rlVertex3f(x1, yA, z0);
        }
    };
    for (int dz = -R; dz <= R; ++dz) {
        for (int dx = -R; dx <= R; ++dx) {
            const int cx = ccx + dx, cz = ccz + dz;
            if (!solid(cx, cz)) continue;
            const float wx = cx * kCloudCell + drift, wz = cz * kCloudCell;
            const float dist = std::sqrt(static_cast<float>(dx * dx + dz * dz)) / R;
            const float a = 0.8f * std::clamp((1.0f - dist) * 3.0f, 0.0f, 1.0f);
            if (a <= 0.01f) continue;
            const float ex = wx + kCloudCell, ez = wz + kCloudCell;
            face(1.0f, a, wx, y1, wz, ex, y1, ez, true);   // top
            face(0.7f, a, wx, y0, wz, ex, y0, ez, true);   // bottom
            if (!solid(cx - 1, cz)) face(0.8f, a, wx, y0, wz, wx, y1, ez, false);
            if (!solid(cx + 1, cz)) face(0.8f, a, ex, y0, wz, ex, y1, ez, false);
            if (!solid(cx, cz - 1)) face(0.9f, a, wx, y0, wz, ex, y1, wz, false);
            if (!solid(cx, cz + 1)) face(0.9f, a, wx, y0, ez, ex, y1, ez, false);
        }
    }
    rlEnd();
    rlDrawRenderBatchActive();
    rlSetTexture(0);
    rlEnableBackfaceCulling();
}

}  // namespace mc::client
