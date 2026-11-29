#pragma once
#include <string>

#include <raylib.h>

namespace mc::client::font {

// Vanilla bitmap font (textures/font/ascii.png): 16x16 glyphs of 8x8 px with per-glyph widths.
bool load(const std::string& assetsRoot);
void unload();
int width(const std::string& text, int scale);
// Draws with the vanilla drop shadow (colour / 4, offset one font pixel).
void draw(const std::string& text, int x, int y, int scale, Color color, bool shadow = true);

}  // namespace mc::client::font
