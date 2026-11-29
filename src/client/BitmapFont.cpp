#include "client/BitmapFont.hpp"

#include <array>

namespace mc::client::font {

namespace {
Texture2D g_tex{};
bool g_loaded = false;
std::array<int, 256> g_glyphWidth{};  // visible pixel width of each glyph
}  // namespace

bool load(const std::string& root) {
    Image img = LoadImage((root + "textures/font/ascii.png").c_str());
    if (!img.data) return false;
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const int cell = img.width / 16;
    const unsigned char* px = static_cast<const unsigned char*>(img.data);
    for (int c = 0; c < 256; ++c) {
        const int gx = (c % 16) * cell, gy = (c / 16) * cell;
        int w = 0;
        for (int x = cell - 1; x >= 0 && w == 0; --x)
            for (int y = 0; y < cell; ++y)
                if (px[((gy + y) * img.width + gx + x) * 4 + 3] > 0) { w = (x + 1) * 8 / cell; break; }
        g_glyphWidth[c] = c == ' ' ? 3 : w;
    }
    g_tex = LoadTextureFromImage(img);
    SetTextureFilter(g_tex, TEXTURE_FILTER_POINT);
    UnloadImage(img);
    g_loaded = true;
    return true;
}

void unload() {
    if (g_loaded) UnloadTexture(g_tex);
    g_loaded = false;
}

int width(const std::string& text, int scale) {
    int w = 0;
    for (unsigned char c : text) w += g_glyphWidth[c] + 1;
    return w > 0 ? (w - 1) * scale : 0;
}

void draw(const std::string& text, int x, int y, int scale, Color color, bool shadow) {
    if (!g_loaded) { DrawText(text.c_str(), x, y, 8 * scale, color); return; }
    const int cell = g_tex.width / 16;
    for (int pass = shadow ? 0 : 1; pass < 2; ++pass) {
        const Color col = pass == 0 ? Color{static_cast<unsigned char>(color.r / 4), static_cast<unsigned char>(color.g / 4),
                                            static_cast<unsigned char>(color.b / 4), color.a}
                                    : color;
        int cx = x + (pass == 0 ? scale : 0);
        const int cy = y + (pass == 0 ? scale : 0);
        for (unsigned char c : text) {
            const int w = g_glyphWidth[c];
            if (w > 0) {
                const Rectangle src{static_cast<float>((c % 16) * cell), static_cast<float>((c / 16) * cell),
                                    static_cast<float>(w * cell / 8), static_cast<float>(cell)};
                DrawTexturePro(g_tex, src, {static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(w * scale),
                                            static_cast<float>(8 * scale)}, {0, 0}, 0, col);
            }
            cx += (w + 1) * scale;
        }
    }
}

}  // namespace mc::client::font
