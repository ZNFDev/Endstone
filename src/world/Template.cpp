#include "world/Template.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>

#include "core/Json.hpp"
#include "world/World.hpp"

namespace mc {

int64_t coordinateRandom(int x, int y, int z) {
    int64_t i = static_cast<int64_t>(static_cast<int32_t>(static_cast<uint32_t>(x) * 3129871u)) ^
                static_cast<int64_t>(z) * 116129781LL ^ static_cast<int64_t>(y);
    i = static_cast<int64_t>(static_cast<uint64_t>(i) * static_cast<uint64_t>(i) * 42317861ULL + static_cast<uint64_t>(i) * 11ULL);
    return i >> 16;
}

namespace {

std::mutex g_mutex;
std::unordered_map<std::string, std::unique_ptr<Template>> g_templates;
std::string g_loadedFor;  // data root the cache belongs to

std::unique_ptr<Template> readTemplate(const std::string& name, const std::string& path) {
    auto t = std::make_unique<Template>();
    t->root = Nbt::load(path);
    if (t->root.type != Nbt::Compound) return nullptr;
    t->name = name;
    const Nbt& size = t->root["size"];
    if (size.list.size() >= 3) t->size = {size.list[0].asInt(), size.list[1].asInt(), size.list[2].asInt()};
    auto readPalette = [](const Nbt& list) {
        std::vector<std::pair<std::string, StateProps>> out;
        for (const Nbt& e : list.list) {
            StateProps props;
            for (const auto& [k, v] : e["Properties"].compound) props[k] = v.s;
            std::string n = e["Name"].s;
            if (const size_t c = n.find(':'); c != std::string::npos) n = n.substr(c + 1);
            out.emplace_back(std::move(n), std::move(props));
        }
        return out;
    };
    if (const Nbt* pals = t->root.find("palettes"))
        for (const Nbt& p : pals->list) t->palettes.push_back(readPalette(p));
    else
        t->palettes.push_back(readPalette(t->root["palette"]));
    std::vector<Template::Block> blocks;
    for (const Nbt& b : t->root["blocks"].list) {
        const Nbt& pos = b["pos"];
        if (pos.list.size() < 3) continue;
        Template::Block tb;
        tb.pos = {pos.list[0].asInt(), pos.list[1].asInt(), pos.list[2].asInt()};
        tb.state = b["state"].asInt();
        tb.nbt = b.find("nbt");
        blocks.push_back(tb);
    }
    std::stable_sort(blocks.begin(), blocks.end(), [](const Template::Block& a, const Template::Block& b) { return a.pos.y < b.pos.y; });
    // Every palette shares the block list (one state index space per palette).
    t->blocks.assign(t->palettes.size(), blocks);
    t->resolved.resize(t->palettes.size());
    return t;
}

void ensureRoot() {
    if (g_loadedFor != dataRoot()) {
        g_templates.clear();
        g_loadedFor = dataRoot();
    }
}

}  // namespace

BlockId Template::stateId(int palette, int state) const {
    auto& ids = resolved[palette];
    if (ids.size() != palettes[palette].size()) {
        ids.resize(palettes[palette].size());
        for (size_t i = 0; i < ids.size(); ++i) ids[i] = blockState(palettes[palette][i].first, palettes[palette][i].second);
    }
    return state >= 0 && state < static_cast<int>(ids.size()) ? ids[state] : BlockId::Air;
}

BlockPos Template::transformedSize(int rotation) const {
    return (rotation == 1 || rotation == 3) ? BlockPos{size.z, size.y, size.x} : size;
}

const Template* loadTemplate(const std::string& name) {
    std::lock_guard<std::mutex> lock(g_mutex);
    ensureRoot();
    auto it = g_templates.find(name);
    if (it != g_templates.end()) return it->second.get();
    std::unique_ptr<Template> t;
    if (!dataRoot().empty()) t = readTemplate(name, dataRoot() + "structures/" + name + ".nbt");
    const Template* out = t.get();
    g_templates[name] = std::move(t);
    return out;
}

std::vector<std::pair<std::string, StateProps>> templatePaletteStates() {
    std::vector<std::pair<std::string, StateProps>> out;
    if (dataRoot().empty()) return out;
    const std::filesystem::path base = dataRoot() + "structures";
    std::error_code ec;
    if (!std::filesystem::is_directory(base, ec)) return out;
    std::vector<std::string> names;
    for (auto it = std::filesystem::recursive_directory_iterator(base, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (it->path().extension() != ".nbt") continue;
        std::string rel = std::filesystem::relative(it->path(), base, ec).generic_string();
        names.push_back(rel.substr(0, rel.size() - 4));
    }
    std::sort(names.begin(), names.end());
    std::set<std::pair<std::string, StateProps>> seen;
    for (const std::string& n : names) {
        const Template* t = loadTemplate(n);
        if (!t) continue;
        for (const auto& pal : t->palettes)
            for (const auto& st : pal)
                if (seen.insert(st).second) out.push_back(st);
        // jigsaw blocks turn into their final_state when placed
        for (const auto& b : t->blocks[0]) {
            if (!b.nbt || t->palettes[0][b.state].first != "jigsaw") continue;
            const std::string fs = (*b.nbt)["final_state"].s;
            std::string name = fs.substr(0, fs.find('['));
            if (const size_t c = name.find(':'); c != std::string::npos) name = name.substr(c + 1);
            StateProps props;
            if (const size_t br = fs.find('['); br != std::string::npos) {
                const std::string inner = fs.substr(br + 1, fs.find(']') - br - 1);
                size_t st = 0;
                while (st < inner.size()) {
                    size_t e = inner.find(',', st);
                    if (e == std::string::npos) e = inner.size();
                    const std::string kv = inner.substr(st, e - st);
                    if (const size_t eq = kv.find('='); eq != std::string::npos) props[kv.substr(0, eq)] = kv.substr(eq + 1);
                    st = e + 1;
                }
            }
            if (seen.insert({name, props}).second) out.push_back({name, props});
        }
    }
    return out;
}

BlockPos templateTransformedPos(const PlacementSettings& s, BlockPos p) {
    int i = p.x, j = p.y, k = p.z;
    bool flag = true;
    if (s.mirror == Mirror::LeftRight) k = -k;
    else if (s.mirror == Mirror::FrontBack) i = -i;
    else flag = false;
    const int l = s.centerOffset.x, i1 = s.centerOffset.z;
    switch (s.rotation) {
        case Rotation::Ccw90: return {l - i1 + k, j, l + i1 - i};
        case Rotation::Cw90: return {l + i1 - k, j, i1 - l + i};
        case Rotation::Cw180: return {l + l - i, j, i1 + i1 - k};
        default: return flag ? BlockPos{i, j, k} : p;
    }
}

BlockPos templateZeroPosition(BlockPos p, Mirror m, Rotation r, int sizeX, int sizeZ) {
    --sizeX;
    --sizeZ;
    const int i = m == Mirror::FrontBack ? sizeX : 0;
    const int j = m == Mirror::LeftRight ? sizeZ : 0;
    switch (r) {
        case Rotation::Ccw90: return {p.x + j, p.y, p.z + sizeX - i};
        case Rotation::Cw90: return {p.x + sizeZ - j, p.y, p.z + i};
        case Rotation::Cw180: return {p.x + sizeX - i, p.y, p.z + sizeZ - j};
        default: return {p.x + i, p.y, p.z + j};
    }
}

BoundingBox templateBox(const Template& t, const PlacementSettings& s, BlockPos pos) {
    const BlockPos sz = t.transformedSize(static_cast<int>(s.rotation));
    const int i = s.centerOffset.x, j = s.centerOffset.z;
    const int k = sz.x - 1, l = sz.y - 1, i1 = sz.z - 1;
    BoundingBox b;
    switch (s.rotation) {
        case Rotation::Ccw90: b = {i - j, 0, i + j - i1, i - j + k, l, i + j}; break;
        case Rotation::Cw90: b = {i + j - k, 0, j - i, i + j, l, j - i + i1}; break;
        case Rotation::Cw180: b = {i + i - k, 0, j + j - i1, i + i, l, j + j}; break;
        default: b = {0, 0, 0, k, l, i1}; break;
    }
    // func_215385_a: mirrored boxes shift by the size along the mirrored axis
    auto shift = [&](int dirIndex, int n) {  // 0 north, 1 east, 2 south, 3 west
        static const int dx[4] = {0, 1, 0, -1}, dz[4] = {-1, 0, 1, 0};
        b.offset(dx[dirIndex] * n, 0, dz[dirIndex] * n);
    };
    auto mirrorShift = [&](int a, int bb, int first, int second) {
        if (s.rotation == Rotation::Cw90 || s.rotation == Rotation::Ccw90) shift((first + static_cast<int>(s.rotation)) & 3, bb);
        else if (s.rotation == Rotation::Cw180) shift(second, a);
        else shift(first, a);
    };
    if (s.mirror == Mirror::LeftRight) mirrorShift(i1, k, 0, 2);
    else if (s.mirror == Mirror::FrontBack) mirrorShift(k, i1, 3, 1);
    b.offset(pos.x, pos.y, pos.z);
    return b;
}

namespace {

int choosePalette(const Template& t, PlacementSettings& s, BlockPos pos) {
    if (s.paletteIndex >= 0 && s.paletteIndex < static_cast<int>(t.palettes.size())) return s.paletteIndex;
    const int n = static_cast<int>(t.palettes.size());
    if (s.random) s.paletteIndex = s.random->nextInt(n);
    else { JavaRandom r(coordinateRandom(pos.x, pos.y, pos.z)); s.paletteIndex = r.nextInt(n); }
    return s.paletteIndex;
}

struct Placed {
    BlockPos pos;
    BlockId id;
    std::string name;  // vanilla block name ("air" for air)
    const Nbt* nbt;
};

std::string nameOf(BlockId id) { return id == BlockId::Air ? std::string("air") : stateDesc(id).name; }

bool ruleTest(const RuleTest& t, BlockId id, const std::string& name, JavaRandom& r) {
    switch (t.type) {
        case RuleTest::Type::Always: return true;
        case RuleTest::Type::Block: return name == t.block;
        case RuleTest::Type::RandomBlock: return name == t.block && r.nextFloat() < t.probability;
        case RuleTest::Type::Tag: return blockInTag(t.block, name);
        case RuleTest::Type::State: return id == t.state;
        case RuleTest::Type::RandomState: return id == t.state && r.nextFloat() < t.probability;
    }
    return false;
}

// Template.func_215387_a: transformed positions run through the processors
std::vector<Placed> processBlocks(World& w, const Template& t, int palette, BlockPos pos, PlacementSettings& s) {
    std::vector<Placed> out;
    for (const Template::Block& b : t.blocks[palette]) {
        BlockPos p = templateTransformedPos(s, b.pos);
        p = {p.x + pos.x, p.y + pos.y, p.z + pos.z};
        Placed cur{p, t.stateId(palette, b.state), t.palettes[palette][b.state].first, b.nbt};
        bool keep = true;
        for (const StructureProcessor& proc : s.processors) {
            switch (proc.kind) {
                case StructureProcessor::Kind::IgnoreBlocks:
                    if (std::find(proc.blocks.begin(), proc.blocks.end(), cur.name) != proc.blocks.end()) keep = false;
                    break;
                case StructureProcessor::Kind::Integrity:
                    if (proc.integrity < 1.0f) {
                        float f;
                        if (s.random) f = s.random->nextFloat();
                        else { JavaRandom r(coordinateRandom(cur.pos.x, cur.pos.y, cur.pos.z)); f = r.nextFloat(); }
                        if (!(f <= proc.integrity)) keep = false;
                    }
                    break;
                case StructureProcessor::Kind::Gravity:
                    cur.pos.y = w.getHeight(proc.heightmap, cur.pos.x, cur.pos.z) + proc.offset + b.pos.y;
                    break;
                case StructureProcessor::Kind::JigsawReplace:
                    if (cur.name == "jigsaw") {
                        std::string fs = cur.nbt ? (*cur.nbt)["final_state"].s : std::string("minecraft:air");
                        std::string fname = fs.substr(0, fs.find('['));
                        if (const size_t c = fname.find(':'); c != std::string::npos) fname = fname.substr(c + 1);
                        if (fname == "structure_void") { keep = false; break; }
                        cur.id = blockStateFromString(fs);
                        cur.name = fname;
                        cur.nbt = nullptr;
                    }
                    break;
                case StructureProcessor::Kind::Rule: {
                    JavaRandom r(coordinateRandom(cur.pos.x, cur.pos.y, cur.pos.z));
                    const BlockId here = w.getBlock(cur.pos.x, cur.pos.y, cur.pos.z);
                    const std::string hereName = nameOf(here);
                    for (const StructureRule& rule : *proc.rules) {
                        if (ruleTest(rule.input, cur.id, cur.name, r) && ruleTest(rule.location, here, hereName, r)) {
                            cur.id = rule.output;
                            cur.name = nameOf(rule.output);
                            cur.nbt = nullptr;
                            break;
                        }
                    }
                    break;
                }
            }
            if (!keep) break;
        }
        if (keep) out.push_back(cur);
    }
    return out;
}

}  // namespace

bool placeTemplate(World& w, const Template& t, BlockPos pos, PlacementSettings& s) {
    if (t.palettes.empty() || t.blocks[0].empty()) return false;
    if (t.size.x < 1 || t.size.y < 1 || t.size.z < 1) return false;
    const int palette = choosePalette(t, s, pos);
    const std::vector<Placed> list = processBlocks(w, t, palette, pos, s);
    for (const Placed& b : list) {
        if (s.hasBox && !s.box.contains(b.pos)) continue;
        if (b.pos.y < 0 || b.pos.y >= kChunkHeight) continue;
        BlockId id = transformState(b.id, s.mirror, s.rotation);
        if (s.keepLiquids && w.getBlock(b.pos.x, b.pos.y, b.pos.z) == BlockId::Water && id != BlockId::Air) {
            // ILiquidContainer.receiveFluid: blocks with a waterlogged property fill with the water they replace
            const StateDesc& d = stateDesc(id);
            if (!d.name.empty() && !blockInfo(id).waterlogged) {
                StateProps wet = d.props;
                wet["waterlogged"] = "true";
                const BlockId wid = blockState(d.name, wet);
                if (wid != BlockId::Air && blockInfo(wid).waterlogged) id = wid;
            }
        }
        w.setBlock(b.pos.x, b.pos.y, b.pos.z, id);
    }
    return true;
}

std::vector<TemplateBlockInfo> templateBlocksOf(const Template& t, BlockPos pos, Rotation rotation, const std::string& blockName) {
    std::vector<TemplateBlockInfo> out;
    if (t.palettes.empty()) return out;
    PlacementSettings s;
    s.rotation = rotation;
    const int palette = choosePalette(t, s, pos);
    for (const Template::Block& b : t.blocks[palette]) {
        if (t.palettes[palette][b.state].first != blockName) continue;
        const BlockPos p = templateTransformedPos(s, b.pos);
        out.push_back({{p.x + pos.x, p.y + pos.y, p.z + pos.z}, transformProps(t.palettes[palette][b.state].second, Mirror::None, rotation), b.nbt});
    }
    return out;
}

// ---- block tags
namespace {
std::unordered_map<std::string, std::set<std::string>> g_tags;
std::string g_tagsRoot;

const std::set<std::string>& loadTag(const std::string& tag, int depth = 0) {
    if (g_tagsRoot != dataRoot()) { g_tags.clear(); g_tagsRoot = dataRoot(); }
    auto it = g_tags.find(tag);
    if (it != g_tags.end()) return it->second;
    std::set<std::string> out;
    std::ifstream f(dataRoot() + "tags/blocks/" + tag + ".json");
    if (f && depth < 8) {
        std::stringstream ss;
        ss << f.rdbuf();
        const Json j = Json::parse(ss.str());
        for (const Json& v : j["values"].arr) {
            std::string n = v.string();
            const bool isTag = !n.empty() && n[0] == '#';
            if (isTag) n = n.substr(1);
            if (const size_t c = n.find(':'); c != std::string::npos) n = n.substr(c + 1);
            if (isTag) { const auto& sub = loadTag(n, depth + 1); out.insert(sub.begin(), sub.end()); }
            else out.insert(n);
        }
    }
    return g_tags[tag] = std::move(out);
}
}  // namespace

bool blockInTag(const std::string& tag, const std::string& blockName) {
    std::lock_guard<std::mutex> lock(g_mutex);
    return loadTag(tag).count(blockName) != 0;
}

std::vector<std::pair<BlockPos, std::string>> templateDataMarkers(const Template& t, BlockPos pos, PlacementSettings& s) {
    std::vector<std::pair<BlockPos, std::string>> out;
    if (t.palettes.empty()) return out;
    const int palette = choosePalette(t, s, pos);
    for (const Template::Block& b : t.blocks[palette]) {
        if (t.palettes[palette][b.state].first != "structure_block" || !b.nbt) continue;
        if ((*b.nbt)["mode"].s != "DATA") continue;
        BlockPos p = templateTransformedPos(s, b.pos);
        out.push_back({{p.x + pos.x, p.y + pos.y, p.z + pos.z}, (*b.nbt)["metadata"].s});
    }
    return out;
}

}  // namespace mc
