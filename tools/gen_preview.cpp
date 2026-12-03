// Headless generator check: prints a biome map (first letter of each biome key), a histogram and timing.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#include "world/gen/OverworldGenerator.hpp"
#include "world/World.hpp"
#include "world/gen/Structures.hpp"
using namespace mc;
int main(int argc, char** argv) {
    std::string assets;  // optional resource pack + data pack (for structure templates)
    for (const char* c : {"assets/", "../assets/", "minecraftassets/assets/", "../minecraftassets/assets/"})
        if (std::ifstream(std::string(c) + "models/block/cube.json")) { assets = c; break; }
    mc::initBlocks([](const std::string&) { return mc::Tile(0); },
                   [&](const std::string& n) { return !assets.empty() && static_cast<bool>(std::ifstream(assets + "textures/block/" + n + ".png")); }, assets);
    int64_t seed = argc > 1 ? atoll(argv[1]) : 12345;
    gen::OverworldGenerator g(seed);
    if (argc > 2 && std::string(argv[2]) == "--check-states") {  // structure-code states that resolve to air
        for (const std::string& t : gen::unresolvedStructureStates()) printf("unresolved: %s\n", t.c_str());
        return 0;
    }
    if (argc > 5 && (std::string(argv[2]) == "--scan" || std::string(argv[2]) == "--scan-nether" || std::string(argv[2]) == "--scan-end")) {  // gen_preview <seed> --scan[-nether|-end] <x> <z> <radiusChunks> name...
        const int bx = atoi(argv[3]), bz = atoi(argv[4]), r = atoi(argv[5]);
        std::vector<std::string> names(argv + 6, argv + argc);
        const std::string mode = argv[2];
        World w(seed, mode == "--scan-nether" ? Dimension::Nether : (mode == "--scan-end" ? Dimension::End : Dimension::Overworld));
        for (int i = 0; i < 4000; ++i) w.updateLoading(bx >> 4, bz >> 4, r + 2, 100000.0);
        std::vector<int> counts(names.size());
        for (int cx = (bx >> 4) - r; cx <= (bx >> 4) + r; ++cx)
            for (int cz = (bz >> 4) - r; cz <= (bz >> 4) + r; ++cz) {
                if (!w.isFinal(cx, cz)) continue;
                for (int x = 0; x < 16; ++x)
                    for (int z = 0; z < 16; ++z)
                        for (int y = 1; y < 250; ++y) {
                            const StateDesc& d = stateDesc(w.getBlock(cx * 16 + x, y, cz * 16 + z));
                            for (size_t k = 0; k < names.size(); ++k)
                                if (d.name == names[k] && counts[k]++ < 3) {
                                    printf("%s at %d %d %d", d.name.c_str(), cx * 16 + x, y, cz * 16 + z);
                                    for (const auto& [pk, pv] : d.props) printf(" %s=%s", pk.c_str(), pv.c_str());
                                    printf("\n");
                                }
                        }
            }
        for (size_t k = 0; k < names.size(); ++k) printf("%-24s %d\n", names[k].c_str(), counts[k]);
        return 0;
    }
    if (argc > 3 && std::string(argv[2]) == "--structure") {  // gen_preview <seed> --structure <NAME>: nearest starts
        World w(seed);
        int type = -1;
        for (int t = 0; t < static_cast<int>(gen::StructureType::Count); ++t)
            if (std::string(argv[3]) == gen::structureName(static_cast<gen::StructureType>(t))) type = t;
        if (type < 0) { printf("unknown structure\n"); return 1; }
        int found = 0;
        const int maxR = argc > 4 ? atoi(argv[4]) : 160;
        for (int r = 0; r < maxR && found < 5; ++r)
            for (int cx = -r; cx <= r && found < 5; ++cx)
                for (int cz = -r; cz <= r && found < 5; ++cz) {
                    if (std::abs(cx) != r && std::abs(cz) != r) continue;
                    BoundingBox bb;
                    if (gen::structureStartAt(w, static_cast<gen::StructureType>(type), cx, cz, &bb)) {
                        printf("%s at chunk %d %d  box %d %d %d .. %d %d %d\n", argv[3], cx, cz, bb.minX, bb.minY, bb.minZ, bb.maxX, bb.maxY, bb.maxZ);
                        ++found;
                    }
                }
        return found ? 0 : 1;
    }
    if (argc > 3 && std::string(argv[2]) == "--find") {  // gen_preview <seed> --find <biome_key>: nearest point whose surroundings (+-40 blocks) are that biome
        const std::string want = argv[3];
        for (int r = 0; r < 2500; r += 4)
            for (int x = -r; x <= r; x += 4)
                for (int z = -r; z <= r; z += 4) {
                    if (std::abs(x) != r && std::abs(z) != r) continue;
                    auto is = [&](int bx, int bz) { return want == biomeInfo(g.biomes().getBiome(bx, bz)).key; };
                    if (is(x * 4, z * 4) && is(x * 4 + 40, z * 4) && is(x * 4 - 40, z * 4) && is(x * 4, z * 4 + 40) && is(x * 4, z * 4 - 40)) { printf("%d %d\n", x * 4, z * 4); return 0; }
                }
        printf("not found\n");
        return 1;
    }
    std::map<int, int> hist;
    for (int z = -48; z < 48; ++z) {
        for (int x = -96; x < 96; ++x) {
            const BiomeInfo& b = biomeInfo(g.biomes().getBiome(x * 16, z * 16));
            if (z % 2 == 0) putchar(b.key[0] == 'd' && b.key[1] == 'e' && b.key[2] == 'e' ? '~' : b.key[0]);
            hist[b.id]++;
        }
        if (z % 2 == 0) putchar('\n');
    }
    for (auto& [k, v] : hist) printf("%-28s %5.1f%%\n", biomeInfo(k).key, 100.0 * v / (192 * 96));
    auto t0 = std::chrono::steady_clock::now();
    int n = 0;
    for (int cz = -4; cz < 4; ++cz) for (int cx = -4; cx < 4; ++cx) { Chunk c({cx, cz}); g.generateBase(c); ++n; }
    printf("%d chunks, %.2f ms/chunk\n", n, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / n);
    return 0;
}
