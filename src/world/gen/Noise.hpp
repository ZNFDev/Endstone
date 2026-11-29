#pragma once
// Ports of net.minecraft.world.gen.{ImprovedNoiseGenerator, SimplexNoiseGenerator,
// PerlinNoiseGenerator, OctavesNoiseGenerator}.
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "core/JavaRandom.hpp"

namespace mc::gen {

class ImprovedNoise {
public:
    explicit ImprovedNoise(JavaRandom& rng);

    // func_215456_a(x, y, z, yAmplitude, yMax)
    double noise(double x, double y, double z, double yAmp, double yMax) const;

    double xCoord, yCoord, zCoord;

private:
    int perm(int i) const { return perm_[i & 255]; }
    double sample(int gx, int gy, int gz, double fx, double fy, double fz, double ux, double uy,
                  double uz) const;
    std::array<uint8_t, 256> perm_{};
};

class SimplexNoise {
public:
    explicit SimplexNoise(JavaRandom& rng);
    double getValue(double x, double y) const;
    double xo, yo, zo;

private:
    int perm(int i) const { return p_[i & 255]; }
    std::array<int, 512> p_{};
};

// Sum of `levels` simplex layers, used for the surface-depth noise.
class PerlinNoise {
public:
    PerlinNoise(JavaRandom& rng, int levels);
    double getValue(double x, double z, bool useOffsets) const;
    // INoiseGenerator.func_215460_a
    double surfaceNoise(double x, double z) const { return getValue(x, z, true) * 0.55; }

private:
    std::vector<SimplexNoise> levels_;
};

class OctavesNoise {
public:
    OctavesNoise(JavaRandom& rng, int octaves);
    double noise(double x, double y, double z, double yAmp, double yMax, bool flatY) const;
    const ImprovedNoise& octave(int i) const { return octaves_[i]; }
    static double maintainPrecision(double v);

private:
    std::vector<ImprovedNoise> octaves_;
};

}  // namespace mc::gen
