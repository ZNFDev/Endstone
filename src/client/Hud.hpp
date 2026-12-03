#pragma once
#include <array>

#include "world/Item.hpp"
#include <string>
#include <vector>

#include <raylib.h>

#include "world/Block.hpp"
#include "world/Survival.hpp"
#include "world/Trading.hpp"

namespace mc::client {

struct HudData {
    int screenW = 0, screenH = 0;
    Texture2D atlas{};
    std::array<ItemId, 9> hotbar{};
    std::array<int, 9> hotbarDamage{};  // durability used, for the hotbar overlay
    int selected = 0;
    float nameTimer = 0;               // seconds the selected block's name stays visible
    bool showDebug = false;
    std::vector<std::string> debugLines;
    bool underwater = false;
    bool inventoryOpen = false;
    bool paused = false;
    const std::vector<ItemId>* inventory = nullptr;
    int inventoryScroll = 0;           // first visible row
    // survival
    std::array<int, 9> counts{};       // hotbar stack sizes
    bool survival = false;
    float bossHealth = 0;
    float health = 20.0f;
    int food = 20, air = 300, hurtTime = 0;
    float saturation = 5.0f;
    int armorPoints = 0;
    bool showAir = false, dead = false;
    const std::array<ItemStack, 36>* inv = nullptr;  // survival inventory screen (0-8 hotbar, 9-35 main)
    ItemStack cursor;                  // stack held by the mouse
    int craftSize = 2;                 // 2 = inventory crafting, 3 = crafting table
    const std::array<ItemStack, 9>* grid = nullptr;  // crafting grid (craftSize^2 used), slots 36..44
    const std::array<ItemStack, 4>* armor = nullptr;  // armour slots 49..52 (helmet, chest, legs, boots)
    const ItemStack* offhand = nullptr;               // offhand slot 53
    ItemStack craftOut;                // slot 45
    // 0 inventory, 1 crafting table, 2 furnace, 3 chest, 4 shulker box, 5 trading, 6 hopper, 7 dispenser,
    // 8 enchanting table, 9 anvil, 10 grindstone, 11 brewing stand
    int screen = 0;
    std::string title;                 // container title ("Chest", "Furnace"...)
    std::string furnaceGui = "furnace";
    std::vector<ItemStack>* container = nullptr;  // slots 46+ (furnace: 46 input, 47 fuel, 48 result)
    const std::vector<TradeOffer>* trades = nullptr;  // villager trading (slots 60..64 offers, 65 result)
    int tradeSelected = 0;
    std::vector<ItemStack> enchantOffers;  // enchanting table: three clickable results (slots 60..62)
    std::vector<int> enchantCosts;         // levels for each offer
    float burnFrac = 0, cookFrac = 0;
};

namespace hud {

constexpr int kInventoryRows = 6;
constexpr int kInventoryCols = 9;

bool load(const std::string& assetsRoot);   // widgets.png, icons.png, ascii font
void unload();
int guiScale(int screenW, int screenH);
void setGuiScale(int scale);  // options "GUI Scale" (0 = auto)
int inventoryRowCount(const HudData& d);
// Absolute index of the inventory slot under the mouse, or -1.
int inventorySlotAt(const HudData& d, Vector2 mouse);
void draw(const HudData& d, Vector2 mouse);
// Survival screen slot under the mouse: 0-35 inventory, 36-44 crafting grid, 45 result; -1 if none
int survivalSlotAt(const HudData& d, Vector2 mouse);

}  // namespace hud

}  // namespace mc::client
