#include "world/gen/Layers.hpp"

#include <algorithm>

#include "world/Biome.hpp"

namespace mc::gen {

namespace {

constexpr uint64_t kMulA = 6364136223846793005ULL;
constexpr uint64_t kAddB = 1442695040888963407ULL;

inline void step(uint64_t& f) { f *= f * kMulA + kAddB; }

using B = BiomeId;
constexpr int id(BiomeId b) { return static_cast<int>(b); }

constexpr int OCEAN = id(B::Ocean), DEEP_OCEAN = id(B::DeepOcean), WARM_OCEAN = id(B::WarmOcean),
              LUKEWARM_OCEAN = id(B::LukewarmOcean), COLD_OCEAN = id(B::ColdOcean), FROZEN_OCEAN = id(B::FrozenOcean),
              DEEP_WARM_OCEAN = id(B::DeepWarmOcean), DEEP_LUKEWARM_OCEAN = id(B::DeepLukewarmOcean),
              DEEP_COLD_OCEAN = id(B::DeepColdOcean), DEEP_FROZEN_OCEAN = id(B::DeepFrozenOcean);

bool isOcean(int b) {
    return b == WARM_OCEAN || b == LUKEWARM_OCEAN || b == OCEAN || b == COLD_OCEAN || b == FROZEN_OCEAN ||
           b == DEEP_WARM_OCEAN || b == DEEP_LUKEWARM_OCEAN || b == DEEP_OCEAN || b == DEEP_COLD_OCEAN ||
           b == DEEP_FROZEN_OCEAN;
}
bool isShallowOcean(int b) {
    return b == WARM_OCEAN || b == LUKEWARM_OCEAN || b == OCEAN || b == COLD_OCEAN || b == FROZEN_OCEAN;
}
bool validBiome(int b) { return b >= 0 && b < 256 && biomeInfo(b).id == b; }

// LayerUtil.areBiomesSimilar
bool similar(int a, int b) {
    if (a == b) return true;
    if (!validBiome(a) || !validBiome(b)) return false;
    const BiomeInfo &x = biomeInfo(a), &y = biomeInfo(b);
    if (a != id(B::WoodedBadlandsPlateau) && a != id(B::BadlandsPlateau)) {
        if (x.category != BiomeCategory::NONE && y.category != BiomeCategory::NONE && x.category == y.category) return true;
        return a == b;
    }
    return b == id(B::WoodedBadlandsPlateau) || b == id(B::BadlandsPlateau);
}

using CtxPtr = std::shared_ptr<LayerContext>;

// ---- area transformer wrappers (IAreaTransformer0/1/2 + dimension offsets) ----
AreaPtr make(std::function<int(int, int)> fn) { return std::make_shared<Area>(std::move(fn)); }

AreaPtr transformer0(CtxPtr c, std::function<int(LayerContext&, int, int)> f) {
    return make([c, f](int x, int z) { c->setPosition(x, z); return f(*c, x, z); });
}
// IC0Transformer (offset 0)
AreaPtr c0(CtxPtr c, AreaPtr p, std::function<int(LayerContext&, int)> f) {
    return make([c, p, f](int x, int z) { c->setPosition(x, z); return f(*c, p->get(x, z)); });
}
// IC1Transformer (offset 1: reads the centre cell of the 3x3 neighbourhood)
AreaPtr c1(CtxPtr c, AreaPtr p, std::function<int(LayerContext&, int)> f) {
    return make([c, p, f](int x, int z) {
        c->setPosition(x, z);
        const int v = p->get(x + 1 - 1, z + 1 - 1);
        return f(*c, v);
    });
}
// ICastleTransformer (offset 1): north, west, south, east, centre
using Castle = std::function<int(LayerContext&, int, int, int, int, int)>;
AreaPtr castle(CtxPtr c, AreaPtr p, Castle f) {
    return make([c, p, f](int x, int z) {
        c->setPosition(x, z);
        const int n = p->get(x + 1 - 1, z + 0 - 1), w = p->get(x + 2 - 1, z + 1 - 1), s = p->get(x + 1 - 1, z + 2 - 1),
                  e = p->get(x + 0 - 1, z + 1 - 1), m = p->get(x + 1 - 1, z + 1 - 1);
        return f(*c, n, w, s, e, m);
    });
}
// IBishopTransformer (offset 1)
using Bishop = std::function<int(LayerContext&, int, int, int, int, int)>;
AreaPtr bishop(CtxPtr c, AreaPtr p, Bishop f) {
    return make([c, p, f](int x, int z) {
        c->setPosition(x, z);
        const int a = p->get(x + 0 - 1, z + 2 - 1), b = p->get(x + 2 - 1, z + 2 - 1), cc = p->get(x + 2 - 1, z + 0 - 1),
                  d = p->get(x + 0 - 1, z + 0 - 1), m = p->get(x + 1 - 1, z + 1 - 1);
        return f(*c, a, b, cc, d, m);
    });
}

// ---- layers ----
AreaPtr island(CtxPtr c) {
    return transformer0(c, [](LayerContext& r, int x, int z) {
        if (x == 0 && z == 0) return 1;
        return r.random(10) == 0 ? 1 : OCEAN;
    });
}

AreaPtr zoom(CtxPtr c, AreaPtr p, bool fuzzy) {
    return make([c, p, fuzzy](int x, int z) {
        c->setPosition(x, z);
        const int i = p->get(x >> 1, z >> 1);
        c->setPosition(static_cast<int64_t>((x >> 1) << 1), static_cast<int64_t>((z >> 1) << 1));
        const int j = x & 1, k = z & 1;
        if (j == 0 && k == 0) return i;
        const int l = p->get(x >> 1, (z + 1) >> 1);
        const int i1 = c->pick2(i, l);
        if (j == 0 && k == 1) return i1;
        const int j1 = p->get((x + 1) >> 1, z >> 1);
        const int k1 = c->pick2(i, j1);
        if (j == 1 && k == 0) return k1;
        const int l1 = p->get((x + 1) >> 1, (z + 1) >> 1);
        if (fuzzy) return c->pick4(i, j1, l, l1);
        // ZoomLayer.func_202715_a: majority vote
        const int a = i, b = j1, cc = l, d = l1;
        if (b == cc && cc == d) return b;
        if (a == b && a == cc) return a;
        if (a == b && a == d) return a;
        if (a == cc && a == d) return a;
        if (a == b && cc != d) return a;
        if (a == cc && b != d) return a;
        if (a == d && b != cc) return a;
        if (b == cc && a != d) return b;
        if (b == d && a != cc) return b;
        if (cc == d && a != b) return cc;
        return c->pick4(a, b, cc, d);
    });
}

AreaPtr repeatZoom(int64_t seed, int64_t worldSeed, AreaPtr p, int count) {
    for (int i = 0; i < count; ++i) p = zoom(std::make_shared<LayerContext>(worldSeed, seed + i), p, false);
    return p;
}

AreaPtr addIsland(CtxPtr c, AreaPtr p) {
    return bishop(c, p, [](LayerContext& r, int x, int p3, int p4, int p5, int p6) {
        if (!isShallowOcean(p6) || (isShallowOcean(p5) && isShallowOcean(p4) && isShallowOcean(x) && isShallowOcean(p3))) {
            if (!isShallowOcean(p6) && (isShallowOcean(p5) || isShallowOcean(x) || isShallowOcean(p4) || isShallowOcean(p3)) &&
                r.random(5) == 0) {
                if (isShallowOcean(p5)) return p6 == 4 ? 4 : p5;
                if (isShallowOcean(x)) return p6 == 4 ? 4 : x;
                if (isShallowOcean(p4)) return p6 == 4 ? 4 : p4;
                if (isShallowOcean(p3)) return p6 == 4 ? 4 : p3;
            }
            return p6;
        }
        int i = 1, j = 1;
        if (!isShallowOcean(p5) && r.random(i++) == 0) j = p5;
        if (!isShallowOcean(p4) && r.random(i++) == 0) j = p4;
        if (!isShallowOcean(x) && r.random(i++) == 0) j = x;
        if (!isShallowOcean(p3) && r.random(i++) == 0) j = p3;
        if (r.random(3) == 0) return j;
        return j == 4 ? 4 : p6;
    });
}

AreaPtr removeTooMuchOcean(CtxPtr c, AreaPtr p) {
    return castle(c, p, [](LayerContext& r, int n, int w, int s, int e, int m) {
        return isShallowOcean(m) && isShallowOcean(n) && isShallowOcean(w) && isShallowOcean(e) && isShallowOcean(s) &&
                       r.random(2) == 0 ? 1 : m;
    });
}

AreaPtr oceanLayer(CtxPtr c) {
    return transformer0(c, [](LayerContext& r, int x, int z) {
        const double d = r.noise().noise(x / 8.0, z / 8.0, 0.0, 0.0, 0.0);
        if (d > 0.4) return WARM_OCEAN;
        if (d > 0.2) return LUKEWARM_OCEAN;
        if (d < -0.4) return FROZEN_OCEAN;
        return d < -0.2 ? COLD_OCEAN : OCEAN;
    });
}

AreaPtr addSnow(CtxPtr c, AreaPtr p) {
    return c1(c, p, [](LayerContext& r, int v) {
        if (isShallowOcean(v)) return v;
        const int i = r.random(6);
        if (i == 0) return 4;
        return i == 1 ? 3 : 1;
    });
}

AreaPtr edgeCoolWarm(CtxPtr c, AreaPtr p) {
    return castle(c, p, [](LayerContext&, int n, int w, int s, int e, int m) {
        return (m != 1 || (n != 3 && w != 3 && e != 3 && s != 3 && n != 4 && w != 4 && e != 4 && s != 4)) ? m : 2;
    });
}
AreaPtr edgeHeatIce(CtxPtr c, AreaPtr p) {
    return castle(c, p, [](LayerContext&, int n, int w, int s, int e, int m) {
        return (m != 4 || (n != 1 && w != 1 && e != 1 && s != 1 && n != 2 && w != 2 && e != 2 && s != 2)) ? m : 3;
    });
}
AreaPtr edgeSpecial(CtxPtr c, AreaPtr p) {
    return c0(c, p, [](LayerContext& r, int v) {
        if (!isShallowOcean(v) && r.random(13) == 0) v |= ((1 + r.random(15)) << 8) & 3840;
        return v;
    });
}

AreaPtr addMushroomIsland(CtxPtr c, AreaPtr p) {
    return bishop(c, p, [](LayerContext& r, int x, int p3, int p4, int p5, int p6) {
        return isShallowOcean(p6) && isShallowOcean(p5) && isShallowOcean(x) && isShallowOcean(p4) && isShallowOcean(p3) &&
                       r.random(100) == 0 ? id(B::MushroomFields) : p6;
    });
}

AreaPtr deepOcean(CtxPtr c, AreaPtr p) {
    return castle(c, p, [](LayerContext&, int n, int w, int s, int e, int m) {
        if (isShallowOcean(m)) {
            int i = 0;
            if (isShallowOcean(n)) ++i;
            if (isShallowOcean(w)) ++i;
            if (isShallowOcean(e)) ++i;
            if (isShallowOcean(s)) ++i;
            if (i > 3) {
                if (m == WARM_OCEAN) return DEEP_WARM_OCEAN;
                if (m == LUKEWARM_OCEAN) return DEEP_LUKEWARM_OCEAN;
                if (m == OCEAN) return DEEP_OCEAN;
                if (m == COLD_OCEAN) return DEEP_COLD_OCEAN;
                if (m == FROZEN_OCEAN) return DEEP_FROZEN_OCEAN;
                return DEEP_OCEAN;
            }
        }
        return m;
    });
}

AreaPtr startRiver(CtxPtr c, AreaPtr p) {
    return c0(c, p, [](LayerContext& r, int v) { return isShallowOcean(v) ? v : r.random(299999) + 2; });
}

AreaPtr biomeLayer(CtxPtr c, AreaPtr p) {
    static const int warm[] = {id(B::Desert), id(B::Desert), id(B::Desert), id(B::Savanna), id(B::Savanna), id(B::Plains)};
    static const int medium[] = {id(B::Forest), id(B::DarkForest), id(B::Mountains), id(B::Plains), id(B::BirchForest), id(B::Swamp)};
    static const int cool[] = {id(B::Forest), id(B::Mountains), id(B::Taiga), id(B::Plains)};
    static const int icy[] = {id(B::SnowyTundra), id(B::SnowyTundra), id(B::SnowyTundra), id(B::SnowyTaiga)};
    return c0(c, p, [](LayerContext& r, int v) {
        const int i = (v & 3840) >> 8;
        v &= -3841;
        if (!isOcean(v) && v != id(B::MushroomFields)) {
            switch (v) {
                case 1:
                    if (i > 0) return r.random(3) == 0 ? id(B::BadlandsPlateau) : id(B::WoodedBadlandsPlateau);
                    return warm[r.random(6)];
                case 2:
                    if (i > 0) return id(B::Jungle);
                    return medium[r.random(6)];
                case 3:
                    if (i > 0) return id(B::GiantTreeTaiga);
                    return cool[r.random(4)];
                case 4: return icy[r.random(4)];
                default: return id(B::MushroomFields);
            }
        }
        return v;
    });
}

AreaPtr addBamboo(CtxPtr c, AreaPtr p) {
    return c1(c, p, [](LayerContext& r, int v) {
        const bool roll = r.random(10) == 0;
        return roll && v == id(B::Jungle) ? id(B::BambooJungle) : v;
    });
}
AreaPtr rareBiome(CtxPtr c, AreaPtr p) {
    return c1(c, p, [](LayerContext& r, int v) {
        const bool roll = r.random(57) == 0;
        return roll && v == id(B::Plains) ? id(B::SunflowerPlains) : v;
    });
}

// EdgeBiomeLayer
bool canBeNeighbors(int a, int b) {
    if (similar(a, b)) return true;
    if (!validBiome(a) || !validBiome(b)) return false;
    const TempCategory ta = biomeInfo(a).tempCategory(), tb = biomeInfo(b).tempCategory();
    return ta == tb || ta == TempCategory::Medium || tb == TempCategory::Medium;
}
bool edgeA(int& out, int n, int w, int s, int e, int m, int compare, int edge) {
    if (!similar(m, compare)) return false;
    out = (canBeNeighbors(n, compare) && canBeNeighbors(w, compare) && canBeNeighbors(e, compare) && canBeNeighbors(s, compare)) ? m : edge;
    return true;
}
bool edgeB(int& out, int n, int w, int s, int e, int m, int compare, int edge) {
    if (m != compare) return false;
    out = (similar(n, compare) && similar(w, compare) && similar(e, compare) && similar(s, compare)) ? m : edge;
    return true;
}
AreaPtr edgeBiome(CtxPtr c, AreaPtr p) {
    return castle(c, p, [](LayerContext&, int n, int w, int s, int e, int m) {
        int out = 0;
        if (!edgeA(out, n, w, s, e, m, id(B::Mountains), id(B::MountainEdge)) &&
            !edgeB(out, n, w, s, e, m, id(B::WoodedBadlandsPlateau), id(B::Badlands)) &&
            !edgeB(out, n, w, s, e, m, id(B::BadlandsPlateau), id(B::Badlands)) &&
            !edgeB(out, n, w, s, e, m, id(B::GiantTreeTaiga), id(B::Taiga))) {
            const int tundra = id(B::SnowyTundra);
            if (m != id(B::Desert) || (n != tundra && w != tundra && e != tundra && s != tundra)) {
                if (m == id(B::Swamp)) {
                    const int d = id(B::Desert), st = id(B::SnowyTaiga);
                    if (n == d || w == d || e == d || s == d || n == st || w == st || e == st || s == st ||
                        n == tundra || w == tundra || e == tundra || s == tundra)
                        return id(B::Plains);
                    const int j = id(B::Jungle), bj = id(B::BambooJungle);
                    if (n == j || s == j || w == j || e == j || n == bj || s == bj || w == bj || e == bj) return id(B::JungleEdge);
                }
                return m;
            }
            return id(B::WoodedMountains);
        }
        return out;
    });
}

AreaPtr hills(CtxPtr c, AreaPtr p1, AreaPtr p2) {
    return make([c, p1, p2](int x, int z) {
        c->setPosition(x, z);
        const int i = p1->get(x, z);       // offset 1: (x + 1) - 1
        const int j = p2->get(x, z);
        const int k = (j - 2) % 29;
        if (!isShallowOcean(i) && j >= 2 && k == 1) {
            if (!validBiome(i) || !biomeInfo(i).isMutation()) {
                const int m = mutationOf(i);
                return m < 0 ? i : m;
            }
        }
        if (c->random(3) == 0 || k == 0) {
            int l = i;
            if (i == id(B::Desert)) l = id(B::DesertHills);
            else if (i == id(B::Forest)) l = id(B::WoodedHills);
            else if (i == id(B::BirchForest)) l = id(B::BirchForestHills);
            else if (i == id(B::DarkForest)) l = id(B::Plains);
            else if (i == id(B::Taiga)) l = id(B::TaigaHills);
            else if (i == id(B::GiantTreeTaiga)) l = id(B::GiantTreeTaigaHills);
            else if (i == id(B::SnowyTaiga)) l = id(B::SnowyTaigaHills);
            else if (i == id(B::Plains)) l = c->random(3) == 0 ? id(B::WoodedHills) : id(B::Forest);
            else if (i == id(B::SnowyTundra)) l = id(B::SnowyMountains);
            else if (i == id(B::Jungle)) l = id(B::JungleHills);
            else if (i == id(B::BambooJungle)) l = id(B::BambooJungleHills);
            else if (i == OCEAN) l = DEEP_OCEAN;
            else if (i == LUKEWARM_OCEAN) l = DEEP_LUKEWARM_OCEAN;
            else if (i == COLD_OCEAN) l = DEEP_COLD_OCEAN;
            else if (i == FROZEN_OCEAN) l = DEEP_FROZEN_OCEAN;
            else if (i == id(B::Mountains)) l = id(B::WoodedMountains);
            else if (i == id(B::Savanna)) l = id(B::SavannaPlateau);
            else if (similar(i, id(B::WoodedBadlandsPlateau))) l = id(B::Badlands);
            else if ((i == DEEP_OCEAN || i == DEEP_LUKEWARM_OCEAN || i == DEEP_COLD_OCEAN || i == DEEP_FROZEN_OCEAN) &&
                     c->random(3) == 0)
                l = c->random(2) == 0 ? id(B::Plains) : id(B::Forest);
            if (k == 0 && l != i) {
                const int m = mutationOf(l);
                l = m < 0 ? i : m;
            }
            if (l != i) {
                int n = 0;
                if (similar(p1->get(x + 1 - 1, z + 0 - 1), i)) ++n;
                if (similar(p1->get(x + 2 - 1, z + 1 - 1), i)) ++n;
                if (similar(p1->get(x + 0 - 1, z + 1 - 1), i)) ++n;
                if (similar(p1->get(x + 1 - 1, z + 2 - 1), i)) ++n;
                if (n >= 3) return l;
            }
        }
        return i;
    });
}

AreaPtr riverLayer(CtxPtr c, AreaPtr p) {
    auto filter = [](int v) { return v >= 2 ? 2 + (v & 1) : v; };
    return castle(c, p, [filter](LayerContext&, int n, int w, int s, int e, int m) {
        const int i = filter(m);
        return i == filter(e) && i == filter(n) && i == filter(w) && i == filter(s) ? -1 : id(B::River);
    });
}

AreaPtr smooth(CtxPtr c, AreaPtr p) {
    return castle(c, p, [](LayerContext& r, int n, int w, int s, int e, int m) {
        const bool a = w == e, b = n == s;
        if (a == b) {
            if (a) return r.random(2) == 0 ? e : n;
            return m;
        }
        return a ? e : n;
    });
}

bool jungleCompatible(int b) {
    if (validBiome(b) && biomeInfo(b).category == BiomeCategory::JUNGLE) return true;
    return b == id(B::JungleEdge) || b == id(B::Jungle) || b == id(B::JungleHills) || b == id(B::Forest) ||
           b == id(B::Taiga) || isOcean(b);
}
bool isMesa(int b) {
    return b == id(B::Badlands) || b == id(B::WoodedBadlandsPlateau) || b == id(B::BadlandsPlateau) ||
           b == id(B::ErodedBadlands) || b == id(B::ModifiedWoodedBadlandsPlateau) || b == id(B::ModifiedBadlandsPlateau);
}
AreaPtr shore(CtxPtr c, AreaPtr p) {
    return castle(c, p, [](LayerContext&, int n, int w, int s, int e, int m) {
        const bool anyOcean = isOcean(n) || isOcean(w) || isOcean(s) || isOcean(e);
        if (m == id(B::MushroomFields)) {
            if (isShallowOcean(n) || isShallowOcean(w) || isShallowOcean(s) || isShallowOcean(e)) return id(B::MushroomFieldShore);
        } else if (validBiome(m) && biomeInfo(m).category == BiomeCategory::JUNGLE) {
            if (!jungleCompatible(n) || !jungleCompatible(w) || !jungleCompatible(s) || !jungleCompatible(e)) return id(B::JungleEdge);
            if (anyOcean) return id(B::Beach);
        } else if (m != id(B::Mountains) && m != id(B::WoodedMountains) && m != id(B::MountainEdge)) {
            if (validBiome(m) && biomeInfo(m).rain == RainType::Snow) {
                if (!isOcean(m) && anyOcean) return id(B::SnowyBeach);
            } else if (m != id(B::Badlands) && m != id(B::WoodedBadlandsPlateau)) {
                if (!isOcean(m) && m != id(B::River) && m != id(B::Swamp) && anyOcean) return id(B::Beach);
            } else if (!anyOcean && (!isMesa(n) || !isMesa(w) || !isMesa(s) || !isMesa(e))) {
                return id(B::Desert);
            }
        } else if (!isOcean(m) && anyOcean) {
            return id(B::StoneShore);
        }
        return m;
    });
}

AreaPtr mixRiver(CtxPtr c, AreaPtr p1, AreaPtr p2) {
    return make([c, p1, p2](int x, int z) {
        c->setPosition(x, z);
        const int i = p1->get(x, z), j = p2->get(x, z);
        if (isOcean(i)) return i;
        if (j == id(B::River)) {
            if (i == id(B::SnowyTundra)) return id(B::FrozenRiver);
            return i != id(B::MushroomFields) && i != id(B::MushroomFieldShore) ? (j & 255) : id(B::MushroomFieldShore);
        }
        return i;
    });
}

AreaPtr mixOceans(CtxPtr c, AreaPtr p1, AreaPtr p2) {
    return make([c, p1, p2](int x, int z) {
        c->setPosition(x, z);
        const int i = p1->get(x, z), j = p2->get(x, z);
        if (!isOcean(i)) return i;
        for (int i1 = -8; i1 <= 8; i1 += 4) {
            for (int j1 = -8; j1 <= 8; j1 += 4) {
                const int k1 = p1->get(x + i1, z + j1);
                if (!isOcean(k1)) {
                    if (j == WARM_OCEAN) return LUKEWARM_OCEAN;
                    if (j == FROZEN_OCEAN) return COLD_OCEAN;
                }
            }
        }
        if (i == DEEP_OCEAN) {
            if (j == LUKEWARM_OCEAN) return DEEP_LUKEWARM_OCEAN;
            if (j == OCEAN) return DEEP_OCEAN;
            if (j == COLD_OCEAN) return DEEP_COLD_OCEAN;
            if (j == FROZEN_OCEAN) return DEEP_FROZEN_OCEAN;
        }
        return j;
    });
}

AreaPtr voronoiZoom(CtxPtr c, AreaPtr p) {
    return make([c, p](int x, int z) {
        c->setPosition(x, z);
        const int i = x - 2, j = z - 2;
        const int k = i >> 2, l = j >> 2;
        const int i1 = k << 2, j1 = l << 2;
        auto rnd = [&]() { return (c->random(1024) / 1024.0 - 0.5) * 3.6; };
        c->setPosition(i1, j1);
        const double d0 = rnd(), d1 = rnd();
        c->setPosition(i1 + 4, j1);
        const double d2 = rnd() + 4.0, d3 = rnd();
        c->setPosition(i1, j1 + 4);
        const double d4 = rnd(), d5 = rnd() + 4.0;
        c->setPosition(i1 + 4, j1 + 4);
        const double d6 = rnd() + 4.0, d7 = rnd() + 4.0;
        const int k1 = i & 3, l1 = j & 3;
        const double d8 = (l1 - d1) * (l1 - d1) + (k1 - d0) * (k1 - d0);
        const double d9 = (l1 - d3) * (l1 - d3) + (k1 - d2) * (k1 - d2);
        const double d10 = (l1 - d5) * (l1 - d5) + (k1 - d4) * (k1 - d4);
        const double d11 = (l1 - d7) * (l1 - d7) + (k1 - d6) * (k1 - d6);
        if (d8 < d9 && d8 < d10 && d8 < d11) return p->get(i1 >> 2, j1 >> 2);
        if (d9 < d8 && d9 < d10 && d9 < d11) return p->get((i1 + 4) >> 2, j1 >> 2) & 255;
        if (d10 < d8 && d10 < d9 && d10 < d11) return p->get(i1 >> 2, (j1 + 4) >> 2);
        return p->get((i1 + 4) >> 2, (j1 + 4) >> 2) & 255;
    });
}

}  // namespace

// ------------------------------------------------------------------------------------ context
LayerContext::LayerContext(int64_t worldSeed, int64_t seedModifier) {
    const uint64_t mod = static_cast<uint64_t>(seedModifier);
    base_ = mod;
    step(base_); base_ += mod;
    step(base_); base_ += mod;
    step(base_); base_ += mod;

    seedMix_ = static_cast<uint64_t>(worldSeed);
    step(seedMix_); seedMix_ += base_;
    step(seedMix_); seedMix_ += base_;
    step(seedMix_); seedMix_ += base_;
    JavaRandom rng(worldSeed);
    noise_ = std::make_unique<ImprovedNoise>(rng);
    position_ = seedMix_;
}

void LayerContext::setPosition(int64_t x, int64_t z) {
    position_ = seedMix_;
    step(position_); position_ += static_cast<uint64_t>(x);
    step(position_); position_ += static_cast<uint64_t>(z);
    step(position_); position_ += static_cast<uint64_t>(x);
    step(position_); position_ += static_cast<uint64_t>(z);
}

int LayerContext::random(int bound) {
    int i = static_cast<int>((static_cast<int64_t>(position_) >> 24) % static_cast<int64_t>(bound));
    if (i < 0) i += bound;
    step(position_);
    position_ += seedMix_;
    return i;
}

int Area::get(int x, int z) {
    const int64_t key = (static_cast<int64_t>(x) & 0xFFFFFFFFLL) | ((static_cast<int64_t>(z) & 0xFFFFFFFFLL) << 32);
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    const int v = fn_(x, z);
    if (cache_.size() > 8192) cache_.clear();  // bounded memoisation; results never depend on it
    cache_[key] = v;
    return v;
}

// ------------------------------------------------------------------------------------ the stack
OverworldLayers buildOverworldLayers(int64_t seed, bool largeBiomes) {
    auto ctx = [&](int64_t mod) { return std::make_shared<LayerContext>(seed, mod); };

    AreaPtr a = island(ctx(1));
    a = zoom(ctx(2000), a, true);
    a = addIsland(ctx(1), a);
    a = zoom(ctx(2001), a, false);
    a = addIsland(ctx(2), a);
    a = addIsland(ctx(50), a);
    a = addIsland(ctx(70), a);
    a = removeTooMuchOcean(ctx(2), a);
    AreaPtr oceans = oceanLayer(ctx(2));
    oceans = repeatZoom(2001, seed, oceans, 6);
    a = addSnow(ctx(2), a);
    a = addIsland(ctx(3), a);
    a = edgeCoolWarm(ctx(2), a);
    a = edgeHeatIce(ctx(2), a);
    a = edgeSpecial(ctx(3), a);
    a = zoom(ctx(2002), a, false);
    a = zoom(ctx(2003), a, false);
    a = addIsland(ctx(4), a);
    a = addMushroomIsland(ctx(5), a);
    a = deepOcean(ctx(4), a);

    const int biomeSize = largeBiomes ? 6 : 4;
    const int riverSize = 4;

    AreaPtr rivers = startRiver(ctx(100), a);
    AreaPtr biomes = biomeLayer(ctx(200), a);
    biomes = addBamboo(ctx(1001), biomes);
    biomes = repeatZoom(1000, seed, biomes, 2);
    biomes = edgeBiome(ctx(1000), biomes);
    AreaPtr hillNoise = repeatZoom(1000, seed, rivers, 2);
    biomes = hills(ctx(1000), biomes, hillNoise);
    rivers = repeatZoom(1000, seed, rivers, 2);
    rivers = repeatZoom(1000, seed, rivers, riverSize);
    rivers = riverLayer(ctx(1), rivers);
    rivers = smooth(ctx(1000), rivers);
    biomes = rareBiome(ctx(1001), biomes);
    for (int k = 0; k < biomeSize; ++k) {
        biomes = zoom(ctx(1000 + k), biomes, false);
        if (k == 0) biomes = addIsland(ctx(3), biomes);
        if (k == 1 || biomeSize == 1) biomes = shore(ctx(1000), biomes);
    }
    biomes = smooth(ctx(1000), biomes);
    biomes = mixRiver(ctx(100), biomes, rivers);
    biomes = mixOceans(ctx(100), biomes, oceans);
    AreaPtr voronoi = voronoiZoom(ctx(10), biomes);
    return {biomes, voronoi};
}

}  // namespace mc::gen
