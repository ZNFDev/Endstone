#pragma once
// Bit-exact port of java.util.Random plus net.minecraft.util.SharedSeedRandom.
// World generation depends on this LCG producing the same sequence as the JVM.
#include <cmath>
#include <cstdint>

namespace mc {

class JavaRandom {
public:
    JavaRandom() { setSeed(0); }
    explicit JavaRandom(int64_t seed) { setSeed(seed); }

    void setSeed(int64_t seed) {
        seed_ = (static_cast<uint64_t>(seed) ^ kMultiplier) & kMask;
        haveNextGaussian_ = false;
    }

    int32_t next(int bits) {
        seed_ = (seed_ * kMultiplier + kAddend) & kMask;
        return static_cast<int32_t>(seed_ >> (48 - bits));
    }

    int32_t nextInt() { return next(32); }

    int32_t nextInt(int32_t bound) {
        int32_t r = next(31);
        const int32_t m = bound - 1;
        if ((bound & m) == 0) {
            return static_cast<int32_t>((static_cast<int64_t>(bound) * static_cast<int64_t>(r)) >> 31);
        }
        for (int32_t u = r; static_cast<int64_t>(u) - (r = u % bound) + m > INT32_MAX; u = next(31)) {
        }
        return r;
    }

    int64_t nextLong() {
        // Evaluation order matters in Java (left to right); keep the calls sequenced.
        const int64_t hi = next(32);
        const int64_t lo = next(32);
        return static_cast<int64_t>((static_cast<uint64_t>(hi) << 32) + static_cast<uint64_t>(lo));
    }

    bool nextBoolean() { return next(1) != 0; }
    float nextFloat() { return next(24) / static_cast<float>(1 << 24); }

    double nextDouble() {
        const int64_t a = next(26);
        const int64_t b = next(27);
        return static_cast<double>((a << 27) + b) * (1.0 / static_cast<double>(1LL << 53));
    }

    double nextGaussian() {
        if (haveNextGaussian_) {
            haveNextGaussian_ = false;
            return nextNextGaussian_;
        }
        double v1, v2, s;
        do {
            v1 = 2 * nextDouble() - 1;
            v2 = 2 * nextDouble() - 1;
            s = v1 * v1 + v2 * v2;
        } while (s >= 1 || s == 0);
        const double mul = std::sqrt(-2 * std::log(s) / s);
        nextNextGaussian_ = v2 * mul;
        haveNextGaussian_ = true;
        return v1 * mul;
    }

    // ---- net.minecraft.util.SharedSeedRandom ----
    void skip(int count) {
        for (int i = 0; i < count; ++i) next(1);
    }

    int64_t setBaseChunkSeed(int x, int z) {
        const int64_t s = static_cast<int64_t>(
            static_cast<uint64_t>(static_cast<int64_t>(x)) * 341873128712ULL +
            static_cast<uint64_t>(static_cast<int64_t>(z)) * 132897987541ULL);
        setSeed(s);
        return s;
    }

    int64_t setLargeFeatureSeedWithSalt(int64_t baseSeed, int x, int z, int modifier) {
        const uint64_t i = static_cast<uint64_t>(static_cast<int64_t>(x)) * 341873128712ULL +
                           static_cast<uint64_t>(static_cast<int64_t>(z)) * 132897987541ULL + static_cast<uint64_t>(baseSeed) +
                           static_cast<uint64_t>(static_cast<int64_t>(modifier));
        setSeed(static_cast<int64_t>(i));
        return static_cast<int64_t>(i);
    }
    int64_t setLargeFeatureSeed(int64_t seed, int x, int z) {
        setSeed(seed);
        const uint64_t i = static_cast<uint64_t>(nextLong());
        const uint64_t j = static_cast<uint64_t>(nextLong());
        const uint64_t k = (static_cast<uint64_t>(static_cast<int64_t>(x)) * i) ^ (static_cast<uint64_t>(static_cast<int64_t>(z)) * j) ^
                           static_cast<uint64_t>(seed);
        setSeed(static_cast<int64_t>(k));
        return static_cast<int64_t>(k);
    }

    int64_t setFeatureSeed(int64_t baseSeed, int index, int stage) {
        const int64_t i = baseSeed + index + 10000LL * stage;
        setSeed(i);
        return i;
    }

    int64_t setDecorationSeed(int64_t baseSeed, int x, int z) {
        setSeed(baseSeed);
        const uint64_t i = static_cast<uint64_t>(nextLong()) | 1ULL;
        const uint64_t j = static_cast<uint64_t>(nextLong()) | 1ULL;
        const uint64_t k = (static_cast<uint64_t>(static_cast<int64_t>(x)) * i +
                            static_cast<uint64_t>(static_cast<int64_t>(z)) * j) ^
                           static_cast<uint64_t>(baseSeed);
        setSeed(static_cast<int64_t>(k));
        return static_cast<int64_t>(k);
    }

private:
    static constexpr uint64_t kMultiplier = 0x5DEECE66DULL;
    static constexpr uint64_t kAddend = 0xBULL;
    static constexpr uint64_t kMask = (1ULL << 48) - 1;

    uint64_t seed_ = 0;
    double nextNextGaussian_ = 0;
    bool haveNextGaussian_ = false;
};

}  // namespace mc
