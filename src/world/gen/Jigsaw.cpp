#include "world/gen/Jigsaw.hpp"

#include <climits>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>

#include "core/Json.hpp"
#include "world/World.hpp"
#include "world/gen/Features.hpp"

namespace mc::gen {

namespace {
#include "world/gen/JigsawPools.inc"

std::string poolJsonText() {
    std::string s;
    for (const char* part : kJigsawPoolsJson) s += part;
    return s;
}

std::string stripNs(const std::string& n) {
    const size_t c = n.find(':');
    return c == std::string::npos ? n : n.substr(c + 1);
}

}  // namespace

enum class Projection { Rigid, TerrainMatching };

struct JigsawElement {
    enum class Type { Single, List, Feature, Empty } type = Type::Empty;
    std::string location;  // Single: template
    int processorList = -1;
    std::vector<JigsawElement*> elements;  // List
    std::string feature;                   // Feature
    Projection projection = Projection::Rigid;
};

namespace {

struct Pool {
    std::string name, fallback;
    std::vector<JigsawElement*> expanded;  // each element repeated by its weight
    mutable int maxHeight = INT_MIN;
};

struct Pools {
    int version = -1;
    std::deque<JigsawElement> owned;
    std::vector<std::vector<StructureProcessor>> processorLists;
    std::unordered_map<std::string, Pool> byName;
    JigsawElement empty;  // EmptyJigsawPiece.INSTANCE
};

RuleTest parseTest(const Json& j) {
    RuleTest t;
    const std::string type = j["type"].string();
    if (type == "block") { t.type = RuleTest::Type::Block; t.block = j["block"].string(); }
    else if (type == "random_block") { t.type = RuleTest::Type::RandomBlock; t.block = j["block"].string(); t.probability = static_cast<float>(j["p"].number()); }
    else if (type == "tag") { t.type = RuleTest::Type::Tag; t.block = j["tag"].string(); }
    else if (type == "state") { t.type = RuleTest::Type::State; t.state = blockStateFromString(j["state"].string()); }
    else if (type == "random_state") { t.type = RuleTest::Type::RandomState; t.state = blockStateFromString(j["state"].string()); t.probability = static_cast<float>(j["p"].number()); }
    return t;
}

JigsawElement* parseElement(Pools& p, const Json& j) {
    p.owned.emplace_back();
    JigsawElement* e = &p.owned.back();
    const std::string type = j["type"].string();
    if (type == "single") { e->type = JigsawElement::Type::Single; e->location = j["location"].string(); e->processorList = static_cast<int>(j["processors"].number(-1)); }
    else if (type == "list") { e->type = JigsawElement::Type::List; for (const Json& c : j["elements"].arr) e->elements.push_back(parseElement(p, c)); }
    else if (type == "feature") { e->type = JigsawElement::Type::Feature; e->feature = j["feature"].string(); }
    else return &p.empty;
    return e;
}

void setProjection(JigsawElement* e, Projection pr) {
    e->projection = pr;
    for (JigsawElement* c : e->elements) setProjection(c, pr);
}

const Pools& pools() {
    static std::mutex m;
    static Pools p;
    std::lock_guard<std::mutex> lock(m);
    if (p.version == blockRegistryVersion()) return p;
    p.owned.clear();
    p.processorLists.clear();
    p.byName.clear();
    p.empty = JigsawElement{};
    const Json root = Json::parse(poolJsonText());
    for (const Json& list : root["processorLists"].arr) {
        std::vector<StructureProcessor> procs;
        for (const Json& pj : list.arr) {
            if (pj["type"].string() == "integrity") {
                procs.push_back(StructureProcessor::integrityOf(static_cast<float>(pj["value"].number())));
            } else {
                auto rules = std::make_shared<std::vector<StructureRule>>();
                for (const Json& r : pj["rules"].arr)
                    rules->push_back({parseTest(r["input"]), parseTest(r["location"]), blockStateFromString(r["output"].string())});
                procs.push_back(StructureProcessor::rule(rules));
            }
        }
        p.processorLists.push_back(std::move(procs));
    }
    for (const Json& pj : root["patterns"].arr) {
        Pool pool;
        pool.name = pj["name"].string();
        pool.fallback = pj["fallback"].string();
        const Projection pr = pj["projection"].string() == "terrain_matching" ? Projection::TerrainMatching : Projection::Rigid;
        for (const Json& pair : pj["elements"].arr) {
            JigsawElement* e = parseElement(p, pair.arr[0]);
            setProjection(e, pr);  // JigsawPattern's constructor overrides every element's projection
            const int weight = static_cast<int>(pair.arr[1].number());
            for (int k = 0; k < weight; ++k) pool.expanded.push_back(e);
        }
        p.byName[pool.name] = std::move(pool);
    }
    p.version = blockRegistryVersion();
    return p;
}

// Rule outputs and tested states are placed / compared after rotation: register them in every rotation.
void registerJigsawStates() {
    const Json root = Json::parse(poolJsonText());
    auto reg = [](const std::string& text) {
        const BlockId id = blockStateFromString(text);
        const StateDesc& d = stateDesc(id);
        if (d.name.empty()) return;
        const std::string name = d.name;
        const StateProps props = d.props;
        for (int r = 0; r < 4; ++r) blockState(name, transformProps(props, Mirror::None, static_cast<Rotation>(r)));
    };
    for (const Json& list : root["processorLists"].arr)
        for (const Json& pj : list.arr)
            for (const Json& r : pj["rules"].arr) {
                reg(r["output"].string());
                for (const char* k : {"input", "location"})
                    if (const Json* st = r[k].find("state")) reg(st->string());
            }
}
[[maybe_unused]] const bool kRegistered = (addStateRegistrar(&registerJigsawStates), true);

const Pool* findPool(const Pools& p, const std::string& name) {
    const std::string n = stripNs(name);
    auto it = p.byName.find(n);
    return it == p.byName.end() ? nullptr : &it->second;
}

// ---- elements
struct JigsawBlock {
    BlockPos pos;
    int facing;  // Face
    std::string targetPool, attachment;
};

int faceOf(const std::string& f) {
    static const char* names[6] = {"down", "up", "north", "south", "west", "east"};
    for (int i = 0; i < 6; ++i)
        if (f == names[i]) return i;
    return FaceNorth;
}

template <typename T>
void collectionsShuffle(std::vector<T>& v, JavaRandom& r) {
    for (int i = static_cast<int>(v.size()); i > 1; --i) std::swap(v[i - 1], v[r.nextInt(i)]);
}

std::vector<JigsawBlock> jigsawBlocks(const JigsawElement* e, BlockPos pos, Rotation rot, JavaRandom& rand) {
    std::vector<JigsawBlock> out;
    switch (e->type) {
        case JigsawElement::Type::Single: {
            const Template* t = loadTemplate(e->location);
            if (!t) return out;
            for (const TemplateBlockInfo& b : templateBlocksOf(*t, pos, rot, "jigsaw")) {
                auto f = b.props.find("facing");
                out.push_back({b.pos, faceOf(f == b.props.end() ? "north" : f->second), b.nbt ? (*b.nbt)["target_pool"].s : "",
                               b.nbt ? (*b.nbt)["attachement_type"].s : ""});
            }
            collectionsShuffle(out, rand);
            return out;
        }
        case JigsawElement::Type::List: return e->elements.empty() ? out : jigsawBlocks(e->elements[0], pos, rot, rand);
        case JigsawElement::Type::Feature: out.push_back({pos, FaceDown, "minecraft:empty", "minecraft:bottom"}); return out;
        case JigsawElement::Type::Empty: return out;
    }
    return out;
}

BoundingBox invertedBox() { return {INT32_MAX / 2, INT32_MAX / 2, INT32_MAX / 2, INT32_MIN / 2, INT32_MIN / 2, INT32_MIN / 2}; }

BoundingBox elementBox(const JigsawElement* e, BlockPos pos, Rotation rot) {
    switch (e->type) {
        case JigsawElement::Type::Single: {
            const Template* t = loadTemplate(e->location);
            PlacementSettings s;
            s.rotation = rot;
            if (!t) return {pos.x, pos.y, pos.z, pos.x - 1, pos.y - 1, pos.z - 1};
            return templateBox(*t, s, pos);
        }
        case JigsawElement::Type::List: {
            BoundingBox b = invertedBox();
            for (const JigsawElement* c : e->elements) b.expandTo(elementBox(c, pos, rot));
            return b;
        }
        case JigsawElement::Type::Feature: return {pos.x, pos.y, pos.z, pos.x, pos.y, pos.z};
        case JigsawElement::Type::Empty: return invertedBox();
    }
    return invertedBox();
}

int poolMaxHeight(const Pool& p) {  // JigsawPattern.func_214945_a
    if (p.maxHeight == INT_MIN) {
        int m = 0;
        bool any = false;
        for (const JigsawElement* e : p.expanded) {
            const int h = elementBox(e, {0, 0, 0}, Rotation::None).ySize();
            m = any ? std::max(m, h) : h;
            any = true;
        }
        p.maxHeight = any ? m : 0;
    }
    return p.maxHeight;
}

bool placeElement(const JigsawElement* e, World& w, BlockPos pos, Rotation rot, const BoundingBox& chunkBox, JavaRandom& rand) {
    switch (e->type) {
        case JigsawElement::Type::Single: {
            const Template* t = loadTemplate(e->location);
            if (!t) return false;
            PlacementSettings s;
            s.setBox(chunkBox);
            s.rotation = rot;
            s.processors = {StructureProcessor::ignore({"air", "structure_block"}), StructureProcessor::jigsawReplace()};
            const Pools& p = pools();
            if (e->processorList >= 0 && e->processorList < static_cast<int>(p.processorLists.size()))
                for (const StructureProcessor& sp : p.processorLists[e->processorList]) s.processors.push_back(sp);
            if (e->projection == Projection::TerrainMatching) s.processors.push_back(StructureProcessor::gravity(Hm::WorldSurfaceWg, -1));
            return placeTemplate(w, *t, pos, s);
        }
        case JigsawElement::Type::List:
            for (const JigsawElement* c : e->elements)
                if (!placeElement(c, w, pos, rot, chunkBox, rand)) return false;
            return true;
        case JigsawElement::Type::Feature: return placeNamedFeature(w, rand, e->feature, pos);
        case JigsawElement::Type::Empty: return true;
    }
    return true;
}

// The free space of JigsawManager (a VoxelShape): an outer box minus the boxes of placed pieces.
struct Aabb {
    double x0, y0, z0, x1, y1, z1;
    bool overlaps(const Aabb& o) const { return x0 < o.x1 && x1 > o.x0 && y0 < o.y1 && y1 > o.y0 && z0 < o.z1 && z1 > o.z0; }
};
Aabb toAabb(const BoundingBox& b) { return {double(b.minX), double(b.minY), double(b.minZ), double(b.maxX + 1), double(b.maxY + 1), double(b.maxZ + 1)}; }

struct FreeShape {
    bool set = false;
    Aabb outer{};
    std::vector<Aabb> holes;
    bool contains(const Aabb& b) const {  // !VoxelShapes.compare(shape, b, ONLY_SECOND)
        if (!set) return false;
        if (b.x0 < outer.x0 || b.y0 < outer.y0 || b.z0 < outer.z0 || b.x1 > outer.x1 || b.y1 > outer.y1 || b.z1 > outer.z1) return false;
        for (const Aabb& h : holes)
            if (h.overlaps(b)) return false;
        return true;
    }
};

struct Assembler {
    World& world;
    int maxDepth;
    std::vector<std::unique_ptr<StructurePiece>>& out;
    JavaRandom& rand;
    const Pools& p;
    struct Entry { JigsawStructurePiece* piece; std::shared_ptr<FreeShape> free; int l; int depth; };
    std::deque<Entry> queue;

    int height(int x, int z) { return world.generator().terrainHeight(x, z, true); }  // func_222532_b WORLD_SURFACE_WG

    std::vector<JigsawElement*> shuffledPool(const Pool* pool) {  // fastutil ObjectArrays.shuffle
        std::vector<JigsawElement*> v = pool->expanded;
        for (int i = static_cast<int>(v.size()); i-- != 0;) {
            const int k = rand.nextInt(i + 1);
            std::swap(v[i], v[k]);
        }
        return v;
    }

    void process(JigsawStructurePiece* piece, const std::shared_ptr<FreeShape>& parentFree, int parentL, int depth) {
        const JigsawElement* element = piece->element();
        const BlockPos pos = piece->position();
        const Rotation rotation = piece->rotation();
        const bool rigid = element->projection == Projection::Rigid;
        auto localFree = std::make_shared<FreeShape>();
        const BoundingBox box = piece->box;
        const int i = box.minY;
        for (const JigsawBlock& jb : jigsawBlocks(element, pos, rotation, rand)) {
            const int dir = jb.facing;
            const BlockPos p1 = jb.pos;
            const BlockPos p2{p1.x + kFaceDx[dir], p1.y + kFaceDy[dir], p1.z + kFaceDz[dir]};
            const int j = p1.y - i;
            int k = -1;
            const std::string target = stripNs(jb.targetPool);
            const Pool* pattern = findPool(p, target);
            const bool isEmptyPool = target == "empty";
            if (!isEmptyPool && (!pattern || pattern->expanded.empty())) continue;  // INVALID / empty pool
            const Pool* fallback = pattern ? findPool(p, pattern->fallback) : nullptr;
            const bool inside = box.contains(p2);
            std::shared_ptr<FreeShape> free;
            int l;
            if (inside) {
                free = localFree;
                l = i;
                if (!localFree->set) { localFree->set = true; localFree->outer = toAabb(box); }
            } else {
                free = parentFree;
                l = parentL;
            }
            std::vector<JigsawElement*> list;
            if (depth != maxDepth && pattern) for (JigsawElement* e : shuffledPool(pattern)) list.push_back(e);
            if (fallback) for (JigsawElement* e : shuffledPool(fallback)) list.push_back(e);
            bool placed = false;
            for (JigsawElement* candidate : list) {
                if (placed) break;
                if (candidate->type == JigsawElement::Type::Empty) break;
                std::vector<Rotation> rots = {Rotation::None, Rotation::Cw90, Rotation::Cw180, Rotation::Ccw90};
                collectionsShuffle(rots, rand);
                for (Rotation rot1 : rots) {
                    if (placed) break;
                    const std::vector<JigsawBlock> list1 = jigsawBlocks(candidate, {0, 0, 0}, rot1, rand);
                    const BoundingBox box1 = elementBox(candidate, {0, 0, 0}, rot1);
                    int i1 = 0;
                    if (box1.ySize() <= 16) {
                        for (const JigsawBlock& b : list1) {
                            const BlockPos to{b.pos.x + kFaceDx[b.facing], b.pos.y + kFaceDy[b.facing], b.pos.z + kFaceDz[b.facing]};
                            if (!box1.contains(to)) continue;
                            const Pool* p2pool = findPool(p, stripNs(b.targetPool));
                            const Pool* p3pool = p2pool ? findPool(p, p2pool->fallback) : nullptr;
                            i1 = std::max(i1, std::max(p2pool ? poolMaxHeight(*p2pool) : 0, p3pool ? poolMaxHeight(*p3pool) : 0));
                        }
                    }
                    for (const JigsawBlock& jb1 : list1) {
                        // JigsawBlock.func_220171_a: facing opposite and same attachment type
                        if (!(jb.facing == (jb1.facing ^ 1) && jb.attachment == jb1.attachment)) continue;
                        const BlockPos p3 = jb1.pos;
                        const BlockPos p4{p2.x - p3.x, p2.y - p3.y, p2.z - p3.z};
                        const BoundingBox box2 = elementBox(candidate, p4, rot1);
                        const int j1 = box2.minY;
                        const bool rigid1 = candidate->projection == Projection::Rigid;
                        const int k1 = p3.y;
                        const int l1 = j - k1 + kFaceDy[jb.facing];
                        int i2;
                        if (rigid && rigid1) i2 = i + l1;
                        else {
                            if (k == -1) k = height(p1.x, p1.z);
                            i2 = k - k1;
                        }
                        const int j2 = i2 - j1;
                        BoundingBox box3 = box2;
                        box3.offset(0, j2, 0);
                        const BlockPos p5{p4.x, p4.y + j2, p4.z};
                        if (i1 > 0) {
                            const int k2 = std::max(i1 + 1, box3.maxY - box3.minY);
                            box3.maxY = box3.minY + k2;
                        }
                        Aabb shrunk = toAabb(box3);
                        shrunk = {shrunk.x0 + 0.25, shrunk.y0 + 0.25, shrunk.z0 + 0.25, shrunk.x1 - 0.25, shrunk.y1 - 0.25, shrunk.z1 - 0.25};
                        if (!free->contains(shrunk)) continue;
                        free->holes.push_back(toAabb(box3));
                        const int j3 = piece->groundLevelDelta();
                        const int l2 = rigid1 ? j3 - l1 : 1;
                        auto next = std::make_unique<JigsawStructurePiece>(candidate, p5, l2, rot1, box3);
                        int i3;
                        if (rigid) i3 = i + j;
                        else if (rigid1) i3 = i2 + k1;
                        else {
                            if (k == -1) k = height(p1.x, p1.z);
                            i3 = k + l1 / 2;
                        }
                        piece->addJunction({p2.x, i3 - j + j3, p2.z, l1, rigid1});
                        next->addJunction({p1.x, i3 - k1 + l2, p1.z, -l1, rigid});
                        JigsawStructurePiece* raw = next.get();
                        out.push_back(std::move(next));
                        if (depth + 1 <= maxDepth) queue.push_back({raw, free, l, depth + 1});
                        placed = true;
                        break;
                    }
                }
            }
        }
    }
};

}  // namespace

// ============================================================================ JigsawStructurePiece
JigsawStructurePiece::JigsawStructurePiece(const JigsawElement* element, BlockPos pos, int groundLevelDelta, Rotation rotation, const BoundingBox& b)
    : element_(element), pos_(pos), groundLevelDelta_(groundLevelDelta), rotation__(rotation) {
    box = b;
}

bool JigsawStructurePiece::addComponentParts(World& w, JavaRandom& rand, const BoundingBox& chunkBox, ChunkPos) {
    return placeElement(element_, w, pos_, rotation__, chunkBox, rand);
}

void JigsawStructurePiece::offset(int x, int y, int z) {
    StructurePiece::offset(x, y, z);
    pos_ = {pos_.x + x, pos_.y + y, pos_.z + z};
}

bool JigsawStructurePiece::rigid() const { return element_->projection == Projection::Rigid; }

void assembleJigsaw(World& world, const std::string& startPool, int depth, BlockPos pos, std::vector<std::unique_ptr<StructurePiece>>& out,
                    JavaRandom& rand) {
    const Pools& p = pools();
    const Rotation rotation = static_cast<Rotation>(rand.nextInt(4));
    const Pool* pool = findPool(p, startPool);
    if (!pool || pool->expanded.empty()) return;
    const JigsawElement* element = pool->expanded[rand.nextInt(static_cast<int>(pool->expanded.size()))];
    auto start = std::make_unique<JigsawStructurePiece>(element, pos, 1, rotation, elementBox(element, pos, rotation));
    const BoundingBox b = start->box;
    const int i = (b.maxX + b.minX) / 2, j = (b.maxZ + b.minZ) / 2;
    const int k = world.generator().terrainHeight(i, j, true);
    start->offset(0, k - (b.minY + start->groundLevelDelta()), 0);
    JigsawStructurePiece* raw = start.get();
    out.push_back(std::move(start));
    if (depth <= 0) return;
    Assembler a{world, depth, out, rand, p, {}};
    auto free = std::make_shared<FreeShape>();
    free->set = true;
    free->outer = {double(i - 80), double(k - 80), double(j - 80), double(i + 80 + 1), double(k + 80 + 1), double(j + 80 + 1)};
    free->holes.push_back(toAabb(raw->box));
    a.queue.push_back({raw, free, k + 80, 0});
    while (!a.queue.empty()) {
        Assembler::Entry e = a.queue.front();
        a.queue.pop_front();
        a.process(e.piece, e.free, e.l, e.depth);
    }
}

}  // namespace mc::gen
