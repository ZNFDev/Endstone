#include "client/Particles.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include <raymath.h>
#include <rlgl.h>

#include "client/TextureAtlas.hpp"
#include "world/Block.hpp"

namespace mc::client::particles {

namespace {

struct Particle {
    Vector3 pos{}, vel{};
    float age = 0, life = 1, size = 0.1f, gravity = 0.04f;
    Tile tile = kNoTile;  // kNoTile: flat colour
    Color color = WHITE;
};

std::vector<Particle> g_particles;
Texture2D g_atlas{};

float rnd(float a, float b) { return a + static_cast<float>(std::rand()) / RAND_MAX * (b - a); }

void add(const Particle& p) {
    if (g_particles.size() < 2000) g_particles.push_back(p);
}

Particle base(double x, double y, double z, float life, float size) {
    Particle p;
    p.pos = {static_cast<float>(x) + rnd(-0.3f, 0.3f), static_cast<float>(y) + rnd(-0.2f, 0.2f), static_cast<float>(z) + rnd(-0.3f, 0.3f)};
    p.vel = {rnd(-0.08f, 0.08f), rnd(0.02f, 0.12f), rnd(-0.08f, 0.08f)};
    p.life = life;
    p.size = size;
    return p;
}

}  // namespace

void init(Texture2D atlas) { g_atlas = atlas; }

void shutdown() { g_particles.clear(); }

void tick(float dt) {
    const float steps = std::max(1.0f, std::ceil(dt / 0.05f));
    const float h = dt / steps;
    for (auto it = g_particles.begin(); it != g_particles.end();) {
        Particle& p = *it;
        for (int i = 0; i < static_cast<int>(steps); ++i) {
            p.vel.y -= p.gravity * h * 20.0f;
            p.vel.x *= 1.0f - 0.02f * h * 20.0f;
            p.vel.z *= 1.0f - 0.02f * h * 20.0f;
            p.pos = Vector3Add(p.pos, Vector3Scale(p.vel, h * 20.0f));
        }
        p.age += dt;
        if (p.age >= p.life) it = g_particles.erase(it);
        else ++it;
    }
}

void draw(const Camera3D& camera, float alpha) {
    if (g_particles.empty()) return;
    const Vector3 f = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(f, camera.up));
    const Vector3 up = Vector3CrossProduct(right, f);
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    BeginBlendMode(BLEND_ALPHA);
    for (const Particle& p : g_particles) {
        const float t = std::clamp((p.age + alpha * 0.05f) / p.life, 0.0f, 1.0f);
        const float sz = p.size * (p.tile == kNoTile ? (1.0f - t * 0.5f) : 1.0f);
        const Vector3 r = Vector3Scale(right, sz), u = Vector3Scale(up, sz);
        const Vector3 c = Vector3Add(p.pos, Vector3Scale(p.vel, alpha * 0.05f));
        const Vector3 q[4] = {Vector3Add(Vector3Subtract(c, r), u), Vector3Subtract(Vector3Subtract(c, r), u),
                              Vector3Subtract(Vector3Add(c, r), u), Vector3Add(Vector3Add(c, r), u)};
        const unsigned char a = static_cast<unsigned char>(255 * (1.0f - t * t));
        if (p.tile == kNoTile) {
            rlSetTexture(0);
            rlBegin(RL_QUADS);
            rlColor4ub(p.color.r, p.color.g, p.color.b, a);
            for (int i = 0; i < 4; ++i) rlVertex3f(q[i].x, q[i].y, q[i].z);
            rlEnd();
        } else {
            const TileUV uv = tileUV(p.tile);
            rlSetTexture(g_atlas.id);
            rlBegin(RL_QUADS);
            rlColor4ub(255, 255, 255, a);
            rlTexCoord2f(uv.u0, uv.v0); rlVertex3f(q[0].x, q[0].y, q[0].z);
            rlTexCoord2f(uv.u0, uv.v1); rlVertex3f(q[1].x, q[1].y, q[1].z);
            rlTexCoord2f(uv.u1, uv.v1); rlVertex3f(q[2].x, q[2].y, q[2].z);
            rlTexCoord2f(uv.u1, uv.v0); rlVertex3f(q[3].x, q[3].y, q[3].z);
            rlEnd();
        }
    }
    rlSetTexture(0);
    EndBlendMode();
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
}

void blockBreak(BlockId state, double x, double y, double z, int count) {
    const Tile tile = blockInfo(state).icon;
    for (int i = 0; i < count; ++i) {
        Particle p = base(x, y, z, rnd(0.4f, 0.8f), rnd(0.06f, 0.12f));
        p.tile = tile;
        p.vel.y = rnd(0.04f, 0.16f);
        add(p);
    }
}

void smoke(double x, double y, double z, int count) {
    for (int i = 0; i < count; ++i) {
        Particle p = base(x, y, z, rnd(0.6f, 1.2f), rnd(0.08f, 0.18f));
        p.color = {80, 80, 80, 255};
        p.gravity = -0.01f;
        p.vel.y = rnd(0.02f, 0.06f);
        add(p);
    }
}

void flame(double x, double y, double z, int count) {
    for (int i = 0; i < count; ++i) {
        Particle p = base(x, y, z, rnd(0.2f, 0.5f), rnd(0.04f, 0.09f));
        p.color = {255, static_cast<unsigned char>(rnd(120, 200)), 40, 255};
        p.gravity = -0.02f;
        p.vel.y = rnd(0.06f, 0.12f);
        add(p);
    }
}

void splash(double x, double y, double z, int count) {
    for (int i = 0; i < count; ++i) {
        Particle p = base(x, y, z, rnd(0.3f, 0.6f), rnd(0.04f, 0.09f));
        p.color = {120, 180, 255, 255};
        p.vel.y = rnd(0.08f, 0.2f);
        add(p);
    }
}

void crit(double x, double y, double z, int count) {
    for (int i = 0; i < count; ++i) {
        Particle p = base(x, y, z, rnd(0.25f, 0.45f), rnd(0.05f, 0.09f));
        p.color = {255, 220, 80, 255};
        p.vel = {rnd(-0.15f, 0.15f), rnd(0.05f, 0.18f), rnd(-0.15f, 0.15f)};
        add(p);
    }
}

void heart(double x, double y, double z, int count) {
    for (int i = 0; i < count; ++i) {
        Particle p = base(x, y, z, rnd(0.6f, 1.0f), rnd(0.08f, 0.12f));
        p.color = {255, 80, 120, 255};
        p.gravity = -0.01f;
        p.vel.y = rnd(0.06f, 0.12f);
        add(p);
    }
}

void explosion(double x, double y, double z, int count) {
    for (int i = 0; i < count; ++i) {
        Particle p = base(x, y, z, rnd(0.4f, 1.0f), rnd(0.12f, 0.3f));
        p.color = i % 3 == 0 ? Color{60, 60, 60, 255} : Color{255, static_cast<unsigned char>(rnd(120, 220)), 40, 255};
        p.vel = {rnd(-0.3f, 0.3f), rnd(0.05f, 0.3f), rnd(-0.3f, 0.3f)};
        add(p);
    }
}

}  // namespace mc::client::particles
