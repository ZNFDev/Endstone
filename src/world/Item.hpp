#pragma once
// Vanilla items (Items.java registration order = item ids = creative-tab order), generated into VanillaItems.inc by
// tools/gen_items.py. Icons come from the resource pack's item models: "layer0" textures for flat items, the block's
// own look for block items with a 3D model.
#include <cstdint>
#include <string>

#include "world/Block.hpp"
#include "world/BlockModel.hpp"

namespace mc {

using ItemId = uint16_t;
constexpr ItemId kNoItem = 0;  // minecraft:air

struct ItemInfo {
    const char* name = "air";        // registry name ("oak_stairs", "iron_pickaxe")
    const char* displayName = "";    // en_us name ("Oak Stairs")
    const char* cls = "Item";        // item class: BlockItem, WallOrFloorItem, TallBlockItem, SwordItem...
    const char* group = "";          // creative tab (ItemGroup) or "" when hidden
    int maxStack = 64;
    int maxDamage = 0;               // durability (tools, armour)
    int hunger = 0;
    float saturation = 0.0f;
    int block = -1;                  // vanilla block index it places, or -1
    int wallBlock = -1;              // wall variant (torches, signs, skulls, coral fans)
    // icon
    bool flatIcon = true;            // false: draw the block (isometric cube / block icon)
    Tile icon = 0;
    Tint iconTint = Tint::None;
    Tile icon2 = kNoTile;            // flat icons: "layer1" (potion bottle, spawn egg spots, leather overlay)
    int layerRgb[2] = {-1, -1};      // ItemColors per layer (0xRRGGBB), -1 = untinted / block tint (iconTint)
    int model = -1;                  // 3D icon: baked item model (bakedModel()), drawn with `gui` like ItemRenderer
    bool entityIcon = false;         // builtin/entity: drawn by ItemStackTileEntityRenderer (chests, beds, skulls...)
    GuiTransform gui;                // display.gui of the item model chain
    int eggColor[2] = {-1, -1};      // spawn eggs: primary, secondary
};

// Builds the item table; call after initBlocks(). `assetRoot` (resource pack) gives icons and names.
void initItems(const TileResolver& tile, const std::string& assetRoot);
int itemCount();
const ItemInfo& itemInfo(ItemId id);
ItemId findItem(const std::string& name);       // kNoItem if unknown
ItemId itemForBlock(int vanillaBlock);           // Item.BLOCK_TO_ITEM (wall variants map to their item); kNoItem if none
ItemId itemForState(BlockId state);

}  // namespace mc
