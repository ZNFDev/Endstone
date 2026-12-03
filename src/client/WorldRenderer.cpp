#include "client/WorldRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <raymath.h>
#include <rlgl.h>

#include "world/World.hpp"

namespace mc::client {

namespace {

const char* kVertexShader = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
in vec2 vertexTexCoord2;
uniform mat4 mvp;
uniform vec3 viewPos;
out vec2 fragTexCoord;
out vec4 fragColor;
out float fragDist;
out float fragBlock;
void main() {
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    fragBlock = vertexTexCoord2.x;
    fragDist = length(vertexPosition - viewPos);
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

// rgb = biome tint * face shade * ambient occlusion, a = sky light / 15.
const char* kFragmentShader = R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
in float fragDist;
in float fragBlock;
uniform sampler2D texture0;
uniform float daylight;
uniform float ambient;
uniform float gamma;
uniform vec3 fogColor;
uniform float fogStart;
uniform float fogEnd;
uniform float fogDensity;
out vec4 finalColor;
void main() {
    vec4 tex = texture(texture0, fragTexCoord);
    if (tex.a < 0.1) discard;
    float level = max(fragColor.a * 15.0 - (1.0 - daylight) * 11.0, 0.0);
    float light = max(pow(0.8, 15.0 - level), 0.045);
    light = max(light, ambient);  // nether ambient light: vanilla WorldProvider.hasSkyLight = false
    light = clamp(mix(light, 1.0 - pow(1.0 - light, 4.0), gamma), 0.0, 1.0);  // vanilla "Brightness" option
    // block light (torches, lava...): vanilla's warm lightmap colour, combined with the sky light
    float bLevel = fragBlock * 15.0;
    float bl = max(pow(0.8, 15.0 - bLevel), 0.0);
    bl = clamp(mix(bl, 1.0 - pow(1.0 - bl, 4.0), gamma), 0.0, 1.0);
    vec3 blockRgb = vec3(bl, bl * ((bl * 0.6 + 0.4) * 0.6 + 0.4), bl * (bl * bl * 0.6 + 0.4));
    if (bLevel < 0.5) blockRgb = vec3(0.0);
    vec3 c = tex.rgb * fragColor.rgb * max(vec3(light), blockRgb);
    float fog = fogDensity > 0.0 ? 1.0 - exp(-(fragDist * fogDensity) * (fragDist * fogDensity))
                                 : clamp((fragDist - fogStart) / (fogEnd - fogStart), 0.0, 1.0);
    finalColor = vec4(mix(c, fogColor, fog), tex.a);
}
)";

struct Plane { float a, b, c, d; };

void extractFrustum(const Matrix& m, Plane out[6]) {
    // Gribb/Hartmann extraction. raymath stores the matrix column-major as m0..m15.
    out[0] = {m.m3 + m.m0, m.m7 + m.m4, m.m11 + m.m8, m.m15 + m.m12};    // left
    out[1] = {m.m3 - m.m0, m.m7 - m.m4, m.m11 - m.m8, m.m15 - m.m12};    // right
    out[2] = {m.m3 + m.m1, m.m7 + m.m5, m.m11 + m.m9, m.m15 + m.m13};    // bottom
    out[3] = {m.m3 - m.m1, m.m7 - m.m5, m.m11 - m.m9, m.m15 - m.m13};    // top
    out[4] = {m.m3 + m.m2, m.m7 + m.m6, m.m11 + m.m10, m.m15 + m.m14};   // near
    out[5] = {m.m3 - m.m2, m.m7 - m.m6, m.m11 - m.m10, m.m15 - m.m14};   // far
}

bool aabbVisible(const Plane planes[6], float x0, float y0, float z0, float x1, float y1, float z1) {
    for (int i = 0; i < 6; ++i) {
        const Plane& p = planes[i];
        const float px = p.a >= 0 ? x1 : x0, py = p.b >= 0 ? y1 : y0, pz = p.c >= 0 ? z1 : z0;
        if (p.a * px + p.b * py + p.c * pz + p.d < 0) return false;
    }
    return true;
}

}  // namespace

WorldRenderer::WorldRenderer(World& world, Texture2D atlas, int meshThreads)
    : world_(world), atlas_(atlas), worker_(meshThreads) {
    SetTextureFilter(atlas_, TEXTURE_FILTER_POINT);
    SetTextureWrap(atlas_, TEXTURE_WRAP_CLAMP);

    shader_ = LoadShaderFromMemory(kVertexShader, kFragmentShader);
    locViewPos_ = GetShaderLocation(shader_, "viewPos");
    locDaylight_ = GetShaderLocation(shader_, "daylight");
    locAmbient_ = GetShaderLocation(shader_, "ambient");
    locGamma_ = GetShaderLocation(shader_, "gamma");
    locFogColor_ = GetShaderLocation(shader_, "fogColor");
    locFogStart_ = GetShaderLocation(shader_, "fogStart");
    locFogEnd_ = GetShaderLocation(shader_, "fogEnd");
    locFogDensity_ = GetShaderLocation(shader_, "fogDensity");

    material_ = LoadMaterialDefault();
    material_.shader = shader_;
    material_.maps[MATERIAL_MAP_DIFFUSE].texture = atlas_;
}

WorldRenderer::~WorldRenderer() {
    for (auto& [pos, cr] : chunks_)
        for (auto& s : cr.sections) freeSection(s);
    RL_FREE(material_.maps);  // keep the shader/texture alive; they are unloaded below
    UnloadShader(shader_);
}

void WorldRenderer::freeSection(GpuSection& s) {
    for (Mesh& m : s.opaque) UnloadMesh(m);
    for (Mesh& m : s.water) UnloadMesh(m);
    s.opaque.clear();
    s.water.clear();
}

void WorldRenderer::uploadBatches(const std::vector<MeshBatch>& src, std::vector<Mesh>& dst) {
    for (const MeshBatch& b : src) {
        if (b.empty()) continue;
        Mesh m{};
        m.vertexCount = static_cast<int>(b.positions.size() / 3);
        m.triangleCount = static_cast<int>(b.indices.size() / 3);
        m.vertices = static_cast<float*>(RL_MALLOC(b.positions.size() * sizeof(float)));
        m.texcoords = static_cast<float*>(RL_MALLOC(b.uvs.size() * sizeof(float)));
        m.colors = static_cast<unsigned char*>(RL_MALLOC(b.colors.size()));
        m.indices = static_cast<unsigned short*>(RL_MALLOC(b.indices.size() * sizeof(unsigned short)));
        std::memcpy(m.vertices, b.positions.data(), b.positions.size() * sizeof(float));
        std::memcpy(m.texcoords, b.uvs.data(), b.uvs.size() * sizeof(float));
        std::memcpy(m.colors, b.colors.data(), b.colors.size());
        m.texcoords2 = static_cast<float*>(RL_MALLOC(b.light2.size() * sizeof(float)));
        std::memcpy(m.texcoords2, b.light2.data(), b.light2.size() * sizeof(float));
        std::memcpy(m.indices, b.indices.data(), b.indices.size() * sizeof(unsigned short));
        UploadMesh(&m, false);
        // The GPU owns the vertex data now; keep only the index array (DrawMesh checks it).
        RL_FREE(m.vertices);  m.vertices = nullptr;
        RL_FREE(m.texcoords); m.texcoords = nullptr;
        RL_FREE(m.colors);    m.colors = nullptr;
        RL_FREE(m.texcoords2); m.texcoords2 = nullptr;
        dst.push_back(m);
    }
}

void WorldRenderer::upload(ChunkRender& cr, ChunkMeshResult& result) {
    for (int i = 0; i < kSectionCount; ++i) {
        freeSection(cr.sections[i]);
        uploadBatches(result.sections[i].opaque, cr.sections[i].opaque);
        uploadBatches(result.sections[i].water, cr.sections[i].water);
    }
    cr.meshed = true;
}

void WorldRenderer::markDirty(ChunkPos p, bool priority) {
    auto it = chunks_.find(p);
    if (it == chunks_.end()) return;  // never meshed yet; the normal scheduler will pick it up
    it->second.dirty = true;
    ++it->second.version;
    if (priority && std::find(priority_.begin(), priority_.end(), p) == priority_.end()) priority_.push_back(p);
}

void WorldRenderer::update(int pcx, int pcz, int renderDistance) {
    // 1. Free meshes of unloaded chunks.
    for (ChunkPos p : world_.takeUnloadedChunks()) {
        auto it = chunks_.find(p);
        if (it == chunks_.end()) continue;
        for (auto& s : it->second.sections) freeSection(s);
        chunks_.erase(it);
    }
    // 2. Edited chunks get rebuilt first.
    for (ChunkPos p : world_.takeEditedChunks()) markDirty(p, true);

    // 3. Upload finished meshes (limited per frame to avoid hitches).
    int uploads = 0;
    for (auto& res : worker_.takeResults()) {
        auto it = chunks_.find(res->pos);
        if (it == chunks_.end()) continue;
        ChunkRender& cr = it->second;
        cr.inFlight = false;
        if (res->version != cr.version) continue;  // stale: chunk changed meanwhile, already re-dirtied
        upload(cr, *res);
        cr.dirty = false;
        ++uploads;
    }
    (void)uploads;

    // 4. Schedule new work: edits first, then nearest chunks first.
    const int maxPending = 8;
    auto submit = [&](ChunkPos p, bool urgent) {
        ChunkRender& cr = chunks_[p];
        if (cr.inFlight || !cr.dirty) return false;
        if (!world_.isMeshable(p.x, p.z)) return false;
        cr.inFlight = true;
        worker_.submit(makeSnapshot(world_, p, cr.version), urgent);
        return true;
    };
    for (auto it = priority_.begin(); it != priority_.end();) {
        auto cit = chunks_.find(*it);
        if (cit == chunks_.end() || !cit->second.dirty) { it = priority_.erase(it); continue; }
        if (cit->second.inFlight) { ++it; continue; }  // retried after the in-flight job returns
        if (submit(*it, true)) it = priority_.erase(it); else ++it;
    }
    static std::vector<std::pair<int, int>> offsets;
    static int offsetsRadius = -1;
    if (offsetsRadius != renderDistance) {
        offsets.clear();
        for (int dx = -renderDistance; dx <= renderDistance; ++dx)
            for (int dz = -renderDistance; dz <= renderDistance; ++dz)
                if (dx * dx + dz * dz <= renderDistance * renderDistance + renderDistance) offsets.emplace_back(dx, dz);
        std::sort(offsets.begin(), offsets.end(), [](auto& a, auto& b) {
            return a.first * a.first + a.second * a.second < b.first * b.first + b.second * b.second;
        });
        offsetsRadius = renderDistance;
    }
    for (auto [dx, dz] : offsets) {
        if (worker_.pending() >= maxPending) break;
        const ChunkPos p{pcx + dx, pcz + dz};
        if (!world_.getChunk(p.x, p.z)) continue;
        submit(p, false);
    }
}

bool WorldRenderer::areaReady(int cx, int cz, int radius) const {
    for (int dx = -radius; dx <= radius; ++dx)
        for (int dz = -radius; dz <= radius; ++dz) {
            auto it = chunks_.find({cx + dx, cz + dz});
            if (it == chunks_.end() || !it->second.meshed) return false;
        }
    return true;
}

int WorldRenderer::meshedChunkCount() const {
    int n = 0;
    for (const auto& [p, cr] : chunks_) n += cr.meshed ? 1 : 0;
    return n;
}

void WorldRenderer::draw(const Camera3D& camera, float aspect, const SkyState& sky, int renderDistance) {
    const float fogEnd = renderDistance * 16.0f;
    const float fogStart = fogEnd * (sky.nether || sky.end ? 0.82f : 0.6f);
    // Underwater: FogRenderer's EXP2 water fog, density 0.05 minus 0.03 x waterBrightness^2 (fully adapted = 0.02)
    const float fogDensity = sky.underwater ? 0.02f : 0.0f;
    const float fogColor[3] = {sky.skyColor.r / 255.0f, sky.skyColor.g / 255.0f, sky.skyColor.b / 255.0f};
    const float view[3] = {camera.position.x, camera.position.y, camera.position.z};
    SetShaderValue(shader_, locViewPos_, view, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader_, locDaylight_, &sky.daylight, SHADER_UNIFORM_FLOAT);
    const float ambient = sky.nether ? 0.30f : (sky.end ? 0.28f : 0.0f);
    SetShaderValue(shader_, locAmbient_, &ambient, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, locGamma_, &sky.gamma, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, locFogColor_, fogColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader_, locFogStart_, &fogStart, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, locFogEnd_, &fogEnd, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, locFogDensity_, &fogDensity, SHADER_UNIFORM_FLOAT);

    const Matrix proj = MatrixPerspective(camera.fovy * DEG2RAD, aspect, rlGetCullDistanceNear(), rlGetCullDistanceFar());
    const Matrix vp = MatrixMultiply(GetCameraMatrix(camera), proj);
    Plane planes[6];
    extractFrustum(vp, planes);

    struct WaterDraw { float dist; const Mesh* mesh; };
    std::vector<WaterDraw> waterDraws;
    drawnSections_ = 0;

    for (const auto& [pos, cr] : chunks_) {
        if (!cr.meshed) continue;
        for (int s = 0; s < kSectionCount; ++s) {
            const GpuSection& sec = cr.sections[s];
            if (sec.opaque.empty() && sec.water.empty()) continue;
            const float x0 = pos.x * 16.0f, y0 = s * 16.0f, z0 = pos.z * 16.0f;
            if (!aabbVisible(planes, x0, y0, z0, x0 + 16, y0 + 16, z0 + 16)) continue;
            ++drawnSections_;
            for (const Mesh& m : sec.opaque) DrawMesh(m, material_, MatrixIdentity());
            if (!sec.water.empty()) {
                const float dx = x0 + 8 - camera.position.x, dy = y0 + 8 - camera.position.y, dz = z0 + 8 - camera.position.z;
                for (const Mesh& m : sec.water) waterDraws.push_back({dx * dx + dy * dy + dz * dz, &m});
            }
        }
    }
    std::sort(waterDraws.begin(), waterDraws.end(), [](const WaterDraw& a, const WaterDraw& b) { return a.dist > b.dist; });
    for (const WaterDraw& w : waterDraws) DrawMesh(*w.mesh, material_, MatrixIdentity());
}

}  // namespace mc::client
