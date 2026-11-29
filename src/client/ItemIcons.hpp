#pragma once
// Item icons as vanilla's ItemRenderer.renderItemIntoGUI draws them: flat (item/generated) layers with ItemColors,
// 3D block/item models under their display.gui transform with the GUI item lighting, and builtin/entity items
// (chests, beds, shulker boxes, skulls, banners, shield, conduit) with ports of their tile-entity models.
// 3D icons are rendered once per GUI scale into a cache texture.
#include <string>

#include <raylib.h>

#include "world/Item.hpp"

namespace mc::client::icons {

void load(const std::string& assetsRoot);  // entity textures used by builtin/entity items
void unload();
// (Re)renders the 3D icon cache when the slot size or atlas changes. Call outside of any texture mode.
void prepare(Texture2D atlas, int guiScale);
// Draws `item` into the square (x, y, size).
void draw(Texture2D atlas, ItemId item, float x, float y, float size);
// The texture region showing `item` (for flat item sprites); `premultiplied` for cached 3D icons.
bool source(Texture2D atlas, ItemId item, Texture2D& tex, Rectangle& src, Color& tint, bool& premultiplied);

// World-space item models (first-person hand, dropped item entities). `transform` maps item space (the model
// centred on the origin, 1 block = 1 unit) into world space; `brightness` scales the vertex colour like the
// world lightmap. Draws the block model / builtin entity geometry with vanilla's two-light shading. Returns false
// when the item is a flat sprite (item/generated) and has no 3D geometry. Call outside of texture mode.
bool worldModel(Texture2D atlas, ItemId item, const Matrix& transform, float brightness);
// True when worldModel has geometry for `item` (block models and builtin/entity items).
bool hasWorldModel(ItemId item);

}  // namespace mc::client::icons
