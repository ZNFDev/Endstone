#include "world/gen/Noise.hpp"

#include <cmath>

#include "core/MathHelper.hpp"

namespace mc::gen {

namespace {

constexpr int kGrad[16][3] = {{1, 1, 0},  {-1, 1, 0}, {1, -1, 0}, {-1, -1, 0}, {1, 0, 1},  {-1, 0, 1},
                              {1, 0, -1}, {-1, 0, -1}, {0, 1, 1},  {0, -1, 1},  {0, 1, -1}, {0, -1, -1},
                              {1, 1, 0},  {0, -1, 1},  {-1, 1, 0}, {0, -1, -1}};

inline double dotGrad(const int* g, double x, double y, double z) { return g[0] * x + g[1] * y + g[2] * z; }

const double kSqrt3 = std::sqrt(3.0);
const double kF2 = 0.5 * (kSqrt3 - 1.0);
const double kG2 = (3.0 - kSqrt3) / 6.0;

}  // namespace

// ------------------------------------------------------------------ ImprovedNoise
ImprovedNoise::ImprovedNoise(JavaRandom& rng) {
    xCoord = rng.nextDouble() * 256.0;
    yCoord = rng.nextDouble() * 256.0;
    zCoord = rng.nextDouble() * 256.0;
    for (int i = 0; i < 256; ++i) perm_[i] = static_cast<uint8_t>(i);
    for (int k = 0; k < 256; ++k) {
        const int j = rng.nextInt(256 - k);
        std::swap(perm_[k], perm_[k + j]);
    }
}

double ImprovedNoise::noise(double x, double y, double z, double yAmp, double yMax) const {
    const double d0 = x + xCoord, d1 = y + yCoord, d2 = z + zCoord;
    const int i = math::floorInt(d0), j = math::floorInt(d1), k = math::floorInt(d2);
    const double fx = d0 - i, fy = d1 - j, fz = d2 - k;
    const double ux = math::perlinFade(fx), uy = math::perlinFade(fy), uz = math::perlinFade(fz);
    double yOff;
    if (yAmp != 0.0) {
        const double t = std::min(yMax, fy);
        yOff = math::floorInt(t / yAmp) * yAmp;
    } else {
        yOff = 0.0;
    }
    return sample(i, j, k, fx, fy - yOff, fz, ux, uy, uz);
}

double ImprovedNoise::sample(int gx, int gy, int gz, double fx, double fy, double fz, double ux, double uy,
                             double uz) const {
    const int i = perm(gx) + gy;
    const int j = perm(i) + gz;
    const int k = perm(i + 1) + gz;
    const int l = perm(gx + 1) + gy;
    const int i1 = perm(l) + gz;
    const int j1 = perm(l + 1) + gz;
    const double d0 = dotGrad(kGrad[perm(j) & 15], fx, fy, fz);
    const double d1 = dotGrad(kGrad[perm(i1) & 15], fx - 1.0, fy, fz);
    const double d2 = dotGrad(kGrad[perm(k) & 15], fx, fy - 1.0, fz);
    const double d3 = dotGrad(kGrad[perm(j1) & 15], fx - 1.0, fy - 1.0, fz);
    const double d4 = dotGrad(kGrad[perm(j + 1) & 15], fx, fy, fz - 1.0);
    const double d5 = dotGrad(kGrad[perm(i1 + 1) & 15], fx - 1.0, fy, fz - 1.0);
    const double d6 = dotGrad(kGrad[perm(k + 1) & 15], fx, fy - 1.0, fz - 1.0);
    const double d7 = dotGrad(kGrad[perm(j1 + 1) & 15], fx - 1.0, fy - 1.0, fz - 1.0);
    return math::lerp3(ux, uy, uz, d0, d1, d2, d3, d4, d5, d6, d7);
}

// ------------------------------------------------------------------ SimplexNoise
SimplexNoise::SimplexNoise(JavaRandom& rng) {
    xo = rng.nextDouble() * 256.0;
    yo = rng.nextDouble() * 256.0;
    zo = rng.nextDouble() * 256.0;
    for (int i = 0; i < 256; ++i) p_[i] = i;
    for (int l = 0; l < 256; ++l) {
        const int j = rng.nextInt(256 - l);
        std::swap(p_[l], p_[j + l]);
    }
}

double SimplexNoise::getValue(double x, double y) const {
    auto corner = [&](int gi, double cx, double cy) {
        double t = 0.5 - cx * cx - cy * cy;
        if (t < 0.0) return 0.0;
        t *= t;
        return t * t * dotGrad(kGrad[gi], cx, cy, 0.0);
    };
    const double s = (x + y) * kF2;
    const int i = math::floorInt(x + s);
    const int j = math::floorInt(y + s);
    const double t = (i + j) * kG2;
    const double x0 = x - (i - t);
    const double y0 = y - (j - t);
    int i1, j1;
    if (x0 > y0) { i1 = 1; j1 = 0; } else { i1 = 0; j1 = 1; }
    const double x1 = x0 - i1 + kG2, y1 = y0 - j1 + kG2;
    const double x2 = x0 - 1.0 + 2.0 * kG2, y2 = y0 - 1.0 + 2.0 * kG2;
    const int ii = i & 255, jj = j & 255;
    const int gi0 = perm(ii + perm(jj)) % 12;
    const int gi1 = perm(ii + i1 + perm(jj + j1)) % 12;
    const int gi2 = perm(ii + 1 + perm(jj + 1)) % 12;
    return 70.0 * (corner(gi0, x0, y0) + corner(gi1, x1, y1) + corner(gi2, x2, y2));
}

// ------------------------------------------------------------------ PerlinNoise
PerlinNoise::PerlinNoise(JavaRandom& rng, int levels) {
    levels_.reserve(levels);
    for (int i = 0; i < levels; ++i) levels_.emplace_back(rng);
}

double PerlinNoise::getValue(double x, double z, bool useOffsets) const {
    double sum = 0.0, scale = 1.0;
    for (const auto& level : levels_) {
        sum += level.getValue(x * scale + (useOffsets ? level.xo : 0.0),
                              z * scale + (useOffsets ? level.yo : 0.0)) / scale;
        scale /= 2.0;
    }
    return sum;
}

// ------------------------------------------------------------------ OctavesNoise
OctavesNoise::OctavesNoise(JavaRandom& rng, int octaves) {
    octaves_.reserve(octaves);
    for (int i = 0; i < octaves; ++i) octaves_.emplace_back(rng);
}

double OctavesNoise::maintainPrecision(double v) {
    return v - static_cast<double>(math::floorInt(v / 3.3554432E7 + 0.5)) * 3.3554432E7;
}

double OctavesNoise::noise(double x, double y, double z, double yAmp, double yMax, bool flatY) const {
    double sum = 0.0, scale = 1.0;
    for (const auto& o : octaves_) {
        sum += o.noise(maintainPrecision(x * scale), flatY ? -o.yCoord : maintainPrecision(y * scale),
                       maintainPrecision(z * scale), yAmp * scale, yMax * scale) / scale;
        scale /= 2.0;
    }
    return sum;
}

}  // namespace mc::gen
