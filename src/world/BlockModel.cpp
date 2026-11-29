#include "world/BlockModel.hpp"

#include <cmath>
#include <fstream>
#include <sstream>
#include <unordered_map>

#include "core/Json.hpp"

namespace mc {

namespace {

std::string g_root;
std::vector<BakedModel> g_models;
std::unordered_map<std::string, int> g_modelCache;  // resolved variant entries -> model id
std::unordered_map<std::string, Json> g_jsonCache;

const Json* loadJson(const std::string& relPath) {
    auto it = g_jsonCache.find(relPath);
    if (it != g_jsonCache.end()) return it->second.isNull() ? nullptr : &it->second;
    std::ifstream f(g_root + relPath, std::ios::binary);
    Json j;
    if (f) {
        std::stringstream ss;
        ss << f.rdbuf();
        j = Json::parse(ss.str());
    }
    auto& slot = g_jsonCache[relPath] = std::move(j);
    return slot.isNull() ? nullptr : &slot;
}

// "minecraft:block/stone" -> "block/stone"
std::string stripNamespace(const std::string& s) {
    const size_t c = s.find(':');
    return c == std::string::npos ? s : s.substr(c + 1);
}

int faceIndex(const std::string& n) {
    static const char* names[6] = {"down", "up", "north", "south", "west", "east"};
    for (int i = 0; i < 6; ++i)
        if (n == names[i]) return i;
    if (n == "bottom") return 0;
    return -1;
}

// A model with its parent chain flattened: merged texture variables, elements of the nearest model that has any.
struct FlatModel {
    std::map<std::string, std::string> textures;
    const Json* elements = nullptr;
    const Json* gui = nullptr;  // display.gui of the nearest model that has one
    bool ao = true;
};

bool flatten(const std::string& name, FlatModel& out, int depth = 0) {
    if (depth > 16) return false;
    const Json* j = loadJson("models/" + stripNamespace(name) + ".json");
    if (!j) return false;
    if (const Json* t = j->find("textures"))
        for (const auto& [k, v] : t->obj)
            if (!out.textures.count(k)) out.textures[k] = v.string();  // child wins
    if (!out.elements)
        if (const Json* e = j->find("elements")) out.elements = e;
    if (const Json* ao = j->find("ambientocclusion")) out.ao = ao->boolean(true) && out.ao;
    if (!out.gui)
        if (const Json* d = j->find("display"))
            if (const Json* g = d->find("gui")) out.gui = g;
    if (const Json* p = j->find("parent")) return flatten(p->string(), out, depth + 1) || true;
    return true;
}

std::string resolveTexture(const FlatModel& m, std::string ref) {
    for (int i = 0; i < 16 && !ref.empty() && ref[0] == '#'; ++i) {
        auto it = m.textures.find(ref.substr(1));
        if (it == m.textures.end()) return {};
        ref = it->second;
    }
    if (!ref.empty() && ref[0] == '#') return {};
    ref = stripNamespace(ref);
    if (ref.rfind("block/", 0) == 0) ref = ref.substr(6);
    return ref;
}

void vec3(const Json& j, float out[3], float def = 0.0f) {
    for (int i = 0; i < 3; ++i) out[i] = (j.isArray() && j.arr.size() > static_cast<size_t>(i)) ? static_cast<float>(j.arr[i].number()) : def;
}

// Corners of each face in vanilla's FaceBakery order (counter-clockwise from outside), as (use-max-x, use-max-y, use-max-z).
constexpr int kVanillaCorner[6][4][3] = {
    {{0, 0, 1}, {0, 0, 0}, {1, 0, 0}, {1, 0, 1}},  // down
    {{0, 1, 0}, {0, 1, 1}, {1, 1, 1}, {1, 1, 0}},  // up
    {{1, 1, 0}, {1, 0, 0}, {0, 0, 0}, {0, 1, 0}},  // north
    {{0, 1, 1}, {0, 0, 1}, {1, 0, 1}, {1, 1, 1}},  // south
    {{0, 1, 0}, {0, 0, 0}, {0, 0, 1}, {0, 1, 1}},  // west
    {{1, 1, 1}, {1, 0, 1}, {1, 0, 0}, {1, 1, 0}},  // east
};
constexpr int kNormal[6][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}};

int faceFromNormal(const float n[3]) {
    int best = 1;
    float bestDot = -2.0f;
    for (int f = 0; f < 6; ++f) {
        const float d = n[0] * kNormal[f][0] + n[1] * kNormal[f][1] + n[2] * kNormal[f][2];
        if (d > bestDot) { bestDot = d; best = f; }
    }
    return best;
}

// Rotates a block-local point (0..1) or a direction by whole quarter turns: x first, then y (ModelRotation).
void rotatePoint(float p[3], int xSteps, int ySteps, bool isDirection) {
    const float c = isDirection ? 0.0f : 0.5f;
    for (int i = 0; i < xSteps; ++i) {  // up -> north -> down -> south
        const float y = p[1] - c, z = p[2] - c;
        p[1] = z + c;
        p[2] = -y + c;
    }
    for (int i = 0; i < ySteps; ++i) {  // north -> east -> south -> west
        const float x = p[0] - c, z = p[2] - c;
        p[0] = -z + c;
        p[2] = x + c;
    }
}

int rotateFace(int face, int xSteps, int ySteps) {
    float n[3] = {static_cast<float>(kNormal[face][0]), static_cast<float>(kNormal[face][1]), static_cast<float>(kNormal[face][2])};
    rotatePoint(n, xSteps, ySteps, true);
    return faceFromNormal(n);
}

void bakeModelInto(BakedModel& out, const std::string& modelName, int xRot, int yRot, const ModelTileResolver& tile) {
    FlatModel m;
    if (!flatten(modelName, m) || !m.elements) return;
    out.ambientOcclusion = out.ambientOcclusion && m.ao;
    const int xs = ((xRot / 90) % 4 + 4) % 4, ys = ((yRot / 90) % 4 + 4) % 4;

    for (const Json& el : m.elements->arr) {
        float from[3], to[3];
        vec3(el["from"], from);
        vec3(el["to"], to);
        const bool shade = el["shade"].boolean(true);

        // element rotation
        const Json* rot = el.find("rotation");
        float origin[3] = {8, 8, 8}, angle = 0.0f;
        int axis = -1;
        bool rescale = false;
        if (rot) {
            vec3((*rot)["origin"], origin, 8.0f);
            angle = static_cast<float>((*rot)["angle"].number());
            const std::string a = (*rot)["axis"].string();
            axis = a == "x" ? 0 : a == "y" ? 1 : a == "z" ? 2 : -1;
            rescale = (*rot)["rescale"].boolean(false);
        }
        const float rad = angle * 3.14159265f / 180.0f, cs = std::cos(rad), sn = std::sin(rad);
        float scale[3] = {1, 1, 1};
        if (axis >= 0 && rescale) {
            const float s = std::fabs(angle) == 22.5f ? 1.0f / std::cos(3.14159265f / 8.0f) : 1.0f / std::cos(3.14159265f / 4.0f);
            for (int i = 0; i < 3; ++i) scale[i] = i == axis ? 1.0f : s;
        }
        auto rotateEl = [&](float v[3]) {
            if (axis < 0) return;
            float p[3] = {v[0] - origin[0], v[1] - origin[1], v[2] - origin[2]};
            float r[3] = {p[0], p[1], p[2]};
            if (axis == 0) { r[1] = p[1] * cs - p[2] * sn; r[2] = p[1] * sn + p[2] * cs; }
            if (axis == 1) { r[2] = p[2] * cs - p[0] * sn; r[0] = p[2] * sn + p[0] * cs; }
            if (axis == 2) { r[0] = p[0] * cs - p[1] * sn; r[1] = p[0] * sn + p[1] * cs; }
            for (int i = 0; i < 3; ++i) v[i] = r[i] * scale[i] + origin[i];
        };

        const Json* faces = el.find("faces");
        if (!faces) continue;
        for (const auto& [fname, fj] : faces->obj) {
            const int f = faceIndex(fname);
            if (f < 0) continue;
            const std::string tex = resolveTexture(m, fj["texture"].string());
            if (tex.empty()) continue;

            float uv[4];
            if (const Json* u = fj.find("uv"); u && u->arr.size() == 4) {
                for (int i = 0; i < 4; ++i) uv[i] = static_cast<float>(u->arr[i].number());
            } else {  // BlockPart.getFaceUvs defaults
                switch (f) {
                    case 0: uv[0] = from[0]; uv[1] = 16 - to[2]; uv[2] = to[0]; uv[3] = 16 - from[2]; break;
                    case 1: uv[0] = from[0]; uv[1] = from[2]; uv[2] = to[0]; uv[3] = to[2]; break;
                    case 2: uv[0] = 16 - to[0]; uv[1] = 16 - to[1]; uv[2] = 16 - from[0]; uv[3] = 16 - from[1]; break;
                    case 3: uv[0] = from[0]; uv[1] = 16 - to[1]; uv[2] = to[0]; uv[3] = 16 - from[1]; break;
                    case 4: uv[0] = from[2]; uv[1] = 16 - to[1]; uv[2] = to[2]; uv[3] = 16 - from[1]; break;
                    default: uv[0] = 16 - to[2]; uv[1] = 16 - to[1]; uv[2] = 16 - from[2]; uv[3] = 16 - from[1]; break;
                }
            }
            const int uvRot = ((static_cast<int>(fj["rotation"].number()) / 90) % 4 + 4) % 4;

            ModelQuad q;
            q.tile = tile(tex);
            q.tint = fj.find("tintindex") != nullptr;
            q.shade = shade;
            const Json* cf = fj.find("cullface");
            q.cull = cf ? static_cast<int8_t>(rotateFace(faceIndex(cf->string()), xs, ys)) : -1;
            for (int v = 0; v < 4; ++v) {
                float p[3];
                for (int i = 0; i < 3; ++i) p[i] = kVanillaCorner[f][v][i] ? to[i] : from[i];
                rotateEl(p);
                for (int i = 0; i < 3; ++i) p[i] /= 16.0f;
                rotatePoint(p, xs, ys, false);
                for (int i = 0; i < 3; ++i) q.pos[v][i] = p[i];
                const int r = (v + uvRot) % 4;  // BlockFaceUV.getVertexU/V
                q.uv[v][0] = uv[(r == 0 || r == 1) ? 0 : 2] / 16.0f;
                q.uv[v][1] = uv[(r == 0 || r == 3) ? 1 : 3] / 16.0f;
            }
            // facing from the baked geometry (after all rotations)
            const float ax = q.pos[1][0] - q.pos[0][0], ay = q.pos[1][1] - q.pos[0][1], az = q.pos[1][2] - q.pos[0][2];
            const float bx = q.pos[2][0] - q.pos[0][0], by = q.pos[2][1] - q.pos[0][1], bz = q.pos[2][2] - q.pos[0][2];
            float n[3] = {ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx};
            const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            q.face = static_cast<int8_t>(len > 1e-6f ? faceFromNormal(n) : rotateFace(f, xs, ys));
            out.quads.push_back(q);
        }
    }
}

// "facing=north,waterlogged=false" against the requested properties. Missing properties never match.
bool variantMatches(const std::string& key, const std::map<std::string, std::string>& props) {
    if (key.empty() || key == "normal") return true;
    size_t start = 0;
    while (start <= key.size()) {
        size_t end = key.find(',', start);
        if (end == std::string::npos) end = key.size();
        const std::string kv = key.substr(start, end - start);
        const size_t eq = kv.find('=');
        if (eq == std::string::npos) return false;
        auto it = props.find(kv.substr(0, eq));
        if (it == props.end() || it->second != kv.substr(eq + 1)) return false;
        start = end + 1;
    }
    return true;
}

bool whenMatches(const Json& when, const std::map<std::string, std::string>& props) {
    if (const Json* orList = when.find("OR")) {
        for (const Json& alt : orList->arr)
            if (whenMatches(alt, props)) return true;
        return false;
    }
    for (const auto& [k, v] : when.obj) {
        auto it = props.find(k);
        const std::string want = v.isString() ? v.string() : (v.type == Json::Type::Bool ? (v.b ? "true" : "false") : std::to_string(static_cast<int>(v.number())));
        if (it == props.end()) return false;
        bool any = false;
        size_t s = 0;
        while (s <= want.size()) {  // "north|south"
            size_t e = want.find('|', s);
            if (e == std::string::npos) e = want.size();
            if (want.compare(s, e - s, it->second) == 0) any = true;
            s = e + 1;
        }
        if (!any) return false;
    }
    return true;
}

void applyEntry(BakedModel& out, const Json& entry, const ModelTileResolver& tile) {
    const Json& e = entry.isArray() ? (entry.arr.empty() ? entry : entry.arr[0]) : entry;
    if (!e.isObject()) return;
    bakeModelInto(out, e["model"].string(), static_cast<int>(e["x"].number()), static_cast<int>(e["y"].number()), tile);
}

}  // namespace

void setModelRoot(const std::string& root) {
    g_root = root;
    if (!g_root.empty() && g_root.back() != '/' && g_root.back() != '\\') g_root += '/';
    g_jsonCache.clear();
}

bool modelsAvailable() {
    if (g_root.empty()) return false;
    std::ifstream f(g_root + "models/block/cube.json");
    return static_cast<bool>(f);
}

void clearBakedModels() {
    g_models.clear();
    g_modelCache.clear();
}

int bakeBlockState(const std::string& block, const std::map<std::string, std::string>& props, const ModelTileResolver& tile) {
    if (g_root.empty()) return -1;
    const Json* bs = loadJson("blockstates/" + block + ".json");
    if (!bs) return -1;
    // the variant entries that apply; states sharing the same entries share one baked model
    std::vector<const Json*> entries;
    if (const Json* variants = bs->find("variants")) {
        for (const auto& [key, entry] : variants->obj)
            if (variantMatches(key, props)) { entries.push_back(&entry); break; }
    } else if (const Json* multipart = bs->find("multipart")) {
        for (const Json& part : multipart->arr) {
            const Json* when = part.find("when");
            if (when && !whenMatches(*when, props)) continue;
            entries.push_back(&part["apply"]);
        }
    }
    std::string key;
    for (const Json* e : entries) {
        const Json& one = e->isArray() ? (e->arr.empty() ? *e : e->arr[0]) : *e;
        key += one["model"].string() + "|" + std::to_string(static_cast<int>(one["x"].number())) + "|" + std::to_string(static_cast<int>(one["y"].number())) + ";";
    }
    std::unordered_map<std::string, int>& cache = g_modelCache;
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    BakedModel model;
    for (const Json* e : entries) applyEntry(model, *e, tile);
    int id = -1;
    if (!model.quads.empty()) {
        g_models.push_back(std::move(model));
        id = static_cast<int>(g_models.size()) - 1;
    }
    cache[key] = id;
    return id;
}

int bakeBox(const std::array<float, 3>& from, const std::array<float, 3>& to, Tile tile) {
    BakedModel model;
    for (int f = 0; f < 6; ++f) {
        ModelQuad q;
        q.tile = tile;
        q.face = static_cast<int8_t>(f);
        const bool touches = (kNormal[f][0] + kNormal[f][1] + kNormal[f][2]) > 0 ? to[f / 2 == 0 ? 1 : (f / 2 == 1 ? 2 : 0)] >= 16.0f
                                                                                 : from[f / 2 == 0 ? 1 : (f / 2 == 1 ? 2 : 0)] <= 0.0f;
        q.cull = touches ? static_cast<int8_t>(f) : -1;
        for (int v = 0; v < 4; ++v) {
            for (int i = 0; i < 3; ++i) q.pos[v][i] = (kVanillaCorner[f][v][i] ? to[i] : from[i]) / 16.0f;
            q.uv[v][0] = (v == 0 || v == 1) ? 0.0f : 1.0f;
            q.uv[v][1] = (v == 0 || v == 3) ? 0.0f : 1.0f;
        }
        model.quads.push_back(q);
    }
    g_models.push_back(std::move(model));
    return static_cast<int>(g_models.size()) - 1;
}

int bakeItemModel(const std::string& item, const ModelTileResolver& tile, GuiTransform& gui) {
    if (g_root.empty()) return -1;
    FlatModel m;
    if (!flatten("item/" + item, m)) return -1;
    if (m.gui) {
        for (int i = 0; i < 3; ++i) {
            const Json& r = (*m.gui)["rotation"];
            const Json& t = (*m.gui)["translation"];
            const Json& sc = (*m.gui)["scale"];
            if (r.isArray() && r.arr.size() == 3) gui.rotation[i] = static_cast<float>(r.arr[i].number());
            if (t.isArray() && t.arr.size() == 3) gui.translation[i] = static_cast<float>(t.arr[i].number());
            if (sc.isArray() && sc.arr.size() == 3) gui.scale[i] = static_cast<float>(sc.arr[i].number());
        }
    }
    if (!m.elements) return -1;  // flat (layer0) or builtin/entity item
    BakedModel model;
    bakeModelInto(model, "item/" + item, 0, 0, tile);
    if (model.quads.empty()) return -1;
    g_models.push_back(std::move(model));
    return static_cast<int>(g_models.size()) - 1;
}

const BakedModel& bakedModel(int id) {
    static const BakedModel kEmpty;
    return (id >= 0 && id < static_cast<int>(g_models.size())) ? g_models[id] : kEmpty;
}

}  // namespace mc
