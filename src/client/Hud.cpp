#include "client/Hud.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include <rlgl.h>

#include "client/BitmapFont.hpp"
#include "client/ItemIcons.hpp"
#include "client/TextureAtlas.hpp"

namespace mc::client::hud {

namespace {

Texture2D g_widgets{}, g_icons{};
std::string g_root;
bool g_loaded = false;

// An item in a slot
void drawIcon(const HudData& d, ItemId item, float x, float y, float size) { icons::draw(d.atlas, item, x, y, size); }

Rectangle inventoryPanel(const HudData& d, int s) {
    const float w = (kInventoryCols * 18 + 14) * s, h = (kInventoryRows * 18 + 28) * s;
    return {(d.screenW - w) / 2, (d.screenH - h) / 2, w, h};
}

Rectangle slotRect(const Rectangle& p, int s, int col, int row) {
    return {p.x + (7 + col * 18) * s, p.y + (20 + row * 18) * s, 18.0f * s, 18.0f * s};
}

std::map<std::string, Texture2D> g_gui;

Texture2D gui(const std::string& name) {
    auto it = g_gui.find(name);
    if (it != g_gui.end()) return it->second;
    Texture2D t = LoadTexture((g_root + "textures/gui/container/" + name + ".png").c_str());
    SetTextureFilter(t, TEXTURE_FILTER_POINT);
    return g_gui[name] = t;
}

int panelHeight(const HudData& d) {
    if (d.screen == 3 && d.container && d.container->size() > 27) return 256;  // double chest
    return d.screen == 3 ? 168 : 166;
}
int panelWidth(const HudData& d) { return d.screen == 5 ? 276 : 176; }  // MerchantScreen.xSize

// A double chest is 256 GUI pixels tall; shrink the scale so it still fits a 720p window.
int panelScale(const HudData& d) {
    const int s = guiScale(d.screenW, d.screenH);
    return d.inventoryOpen && d.inv ? std::min(s, std::max(1, (d.screenH - 8) / panelHeight(d))) : s;
}

Rectangle survivalPanel(const HudData& d, int s) {
    const float w = panelWidth(d) * s, h = static_cast<float>(panelHeight(d)) * s;
    return {(d.screenW - w) / 2, (d.screenH - h) / 2, w, h};
}

// Container slot positions (PlayerContainer, WorkbenchContainer, AbstractFurnaceContainer, ChestContainer,
// ShulkerBoxContainer); the item corner, the slot frame being one pixel outside
Rectangle survivalSlot(const HudData& d, const Rectangle& p, int s, int i) {
    // MerchantScreen: inventory starts at x=108 (100 px right of the other containers), trade list on the left.
    const bool bigChest = d.screen == 3 && d.container && d.container->size() > 27;
    const int craft = d.screen == 1 ? 3 : 2, invY = bigChest ? 172 : d.screen == 3 ? 85 : 84;
    const int xoff = d.screen == 5 ? 100 : 0;
    int x = 0, y = 0;
    if (i < 9) { x = 8 + i * 18; y = invY + 58; }
    else if (i < 36) { x = 8 + (i - 9) % 9 * 18; y = invY + (i - 9) / 9 * 18; }
    else if (i < 45) {
        const int g = i - 36, c = g % craft, r = g / craft;
        x = (craft == 3 ? 30 : 98) + c * 18;
        y = (craft == 3 ? 17 : 18) + r * 18;
    } else if (i == 45) { x = craft == 3 ? 124 : 154; y = craft == 3 ? 35 : 28; }
    else if (d.screen == 2) { const int k = i - 46; x = k == 2 ? 116 : 56; y = k == 0 ? 17 : k == 1 ? 53 : 35; }
    else if (d.screen == 8) { x = 8; y = (i - 46) == 0 ? 18 : 38; }  // enchanting table: item + lapis
    else if (d.screen == 9) { const int k = i - 46; x = k == 2 ? 144 : 12; y = k == 2 ? 45 : k == 0 ? 30 : 60; }
    else if (d.screen == 10) { const int k = i - 46; x = k == 0 ? 27 : k == 1 ? 76 : 134; y = 42; }
    else if (d.screen == 11) { const int k = i - 46; x = k < 3 ? 56 : k == 3 ? 56 : 17; y = k < 3 ? 12 + k * 18 : k == 3 ? 66 : 42; }
    else { const int k = i - 46; x = 8 + k % 9 * 18; y = 18 + k / 9 * 18; }
    if (d.screen == 8 && i >= 60 && i <= 62)
        return {p.x + (80.0f + (i - 60) * 30.0f) * s, p.y + 40.0f * s, 20.0f * s, 20.0f * s};
    if (i >= 60 && i <= 65) {
        const int k = i - 60;
        if (k < 5) return {p.x + 8.0f * s, p.y + (16.0f + k * 20.0f) * s, 90.0f * s, 20.0f * s};  // offer row
        return {p.x + 219.0f * s, p.y + 36.0f * s, 18.0f * s, 18.0f * s};                        // selected output
    }
    if (i >= 49 && i <= 52) {  // inventory.png armour slots, top (helmet) to bottom (boots)
        return {p.x + 7.0f * s, p.y + (7.0f + (i - 49) * 18.0f) * s, 18.0f * s, 18.0f * s};
    }
    if (i == 53) return {p.x + 76.0f * s, p.y + 61.0f * s, 18.0f * s, 18.0f * s};
    return {p.x + (x + xoff - 1) * s, p.y + (y - 1) * s, 18.0f * s, 18.0f * s};
}

bool slotUsed(const HudData& d, int i) {
    if (i < 36) return true;
    if (d.screen == 8 && i >= 60 && i <= 62) return i - 60 < static_cast<int>(d.enchantOffers.size());
    if (i >= 60 && i <= 65) return d.trades && (i - 60 < static_cast<int>(d.trades->size()) || i == 65);
    if (i >= 49 && i <= 52) return d.screen == 0 && d.armor != nullptr;
    if (i == 53) return d.screen == 0 && d.offhand != nullptr;
    if (i < 46) return d.screen <= 1 && (i == 45 || (i - 36) < (d.screen == 1 ? 9 : 4));
    return d.container && (i - 46) < static_cast<int>(d.container->size());
}

const ItemStack* slotStack(const HudData& d, int i) {
    if (i < 36) return &(*d.inv)[i];
    if (i >= 60 && i <= 65) {
        if (!d.trades) return nullptr;
        static ItemStack out;
        if (i == 65) { out = (*d.trades)[static_cast<size_t>(d.tradeSelected)].output; return &out; }
        if (i - 60 >= static_cast<int>(d.trades->size())) return nullptr;
        return &(*d.trades)[static_cast<size_t>(i - 60)].input;
    }
    if (i >= 49 && i <= 52) return d.armor ? &(*d.armor)[3 - (i - 49)] : nullptr;
    if (i == 53) return d.offhand;
    if (i < 45) return d.grid ? &(*d.grid)[i - 36] : nullptr;
    if (i == 45) return &d.craftOut;
    return d.container ? &(*d.container)[i - 46] : nullptr;
}

// ItemRenderer.renderItemOverlayIntoGUI: the stack size, bottom right
void drawCount(int count, float x, float y, int s) {
    if (count <= 1) return;
    const std::string t = std::to_string(count);
    font::draw(t, static_cast<int>(x + 17 * s - font::width(t, s)), static_cast<int>(y + 9 * s), s, WHITE);
}

// ItemRenderer.renderItemOverlayIntoGUI: the durability bar under the stack count
void drawDurability(ItemId id, int damage, float x, float y, int s) {
    const int max = itemInfo(id).maxDamage;
    if (max <= 0 || damage <= 0) return;
    const float left = std::max(0.0f, 1.0f - static_cast<float>(damage) / max);
    const int w = static_cast<int>(13.0f * s * left);
    const unsigned char r = static_cast<unsigned char>(255 * (1.0f - left));
    const unsigned char g = static_cast<unsigned char>(255 * left);
    DrawRectangle(static_cast<int>(x + 2 * s), static_cast<int>(y + 14 * s), w, s, {r, g, 0, 255});
}

// IngameGui.renderPlayerStats: hearts (left), food (right), air bubbles above the food
void drawStats(const HudData& d, int s) {
    const float left = d.screenW / 2.0f - 91 * s, right = d.screenW / 2.0f + 91 * s, y = d.screenH - 39.0f * s;
    auto icon = [&](float u, float v, float x, float yy) { DrawTexturePro(g_icons, {u, v, 9, 9}, {x, yy, 9.0f * s, 9.0f * s}, {0, 0}, 0, WHITE); };
    const int hp = static_cast<int>(std::ceil(d.health));
    const bool flash = d.hurtTime > 0 && (d.hurtTime / 3) % 2 == 1;
    for (int i = 0; i < 10; ++i) {
        const float x = left + i * 8 * s;
        icon(flash ? 25 : 16, 0, x, y);
        if (i * 2 + 1 < hp) icon(52, 0, x, y);
        else if (i * 2 + 1 == hp) icon(61, 0, x, y);
    }
    for (int i = 0; i < 10; ++i) {
        const float x = right - i * 8 * s - 9 * s;
        icon(16, 27, x, y);
        if (i * 2 + 1 < d.food) icon(52, 27, x, y);
        else if (i * 2 + 1 == d.food) icon(61, 27, x, y);
    }
    if (d.saturation > 0.0f && d.food > 0) {  // FoodStats saturation shimmer
        const int n = std::min(10, static_cast<int>(std::ceil(d.saturation / 2.0f)));
        for (int i = 0; i < n; ++i) {
            const float x = right - i * 8 * s - 9 * s;
            const unsigned char a = static_cast<unsigned char>(80 + 60 * (1.0f + std::sin(static_cast<float>(i) * 0.7f)));
            DrawTexturePro(g_icons, {52, 27, 9, 9}, {x, y, 9.0f * s, 9.0f * s}, {0, 0}, 0, {255, 255, 255, a});
        }
    }
    if (!d.showAir && d.armorPoints > 0) {  // armour bar above the food bar: 10 icons, 2 points each
        const int armor = std::clamp(d.armorPoints, 0, 20);
        for (int i = 0; i < 10; ++i) {
            const float x = right - i * 8 * s - 9 * s;
            icon(16, 9, x, y - 10 * s);  // empty
            if (i * 2 + 1 < armor) icon(34, 9, x, y - 10 * s);
            else if (i * 2 + 1 == armor) icon(25, 9, x, y - 10 * s);
        }
    }
    if (d.showAir) {
        const int full = static_cast<int>(std::ceil((d.air - 2) * 10.0 / 300.0)), part = static_cast<int>(std::ceil(d.air * 10.0 / 300.0)) - full;
        for (int i = 0; i < full + part; ++i) icon(i < full ? 16 : 25, 18, right - i * 8 * s - 9 * s, y - 10 * s);
    }
}

}  // namespace

int survivalSlotAt(const HudData& d, Vector2 m) {
    if (!d.inv) return -1;
    const int s = panelScale(d);
    const Rectangle p = survivalPanel(d, s);
    const int n = 66 + (d.container ? static_cast<int>(d.container->size()) : 0);
    for (int i = 0; i < n; ++i)
        if (slotUsed(d, i) && CheckCollisionPointRec(m, survivalSlot(d, p, s, i))) return i;
    return -1;
}

bool load(const std::string& root) {
    g_root = root;
    g_widgets = LoadTexture((root + "textures/gui/widgets.png").c_str());
    g_icons = LoadTexture((root + "textures/gui/icons.png").c_str());
    if (g_widgets.id == 0 || g_icons.id == 0) return false;
    SetTextureFilter(g_widgets, TEXTURE_FILTER_POINT);
    SetTextureFilter(g_icons, TEXTURE_FILTER_POINT);
    g_loaded = true;
    icons::load(root);
    return font::load(root);
}

void unload() {
    icons::unload();
    for (auto& [n, t] : g_gui) UnloadTexture(t);
    g_gui.clear();
    if (g_loaded) { UnloadTexture(g_widgets); UnloadTexture(g_icons); }
    g_loaded = false;
    font::unload();
}

namespace { int g_guiScaleSetting = 0; }
void setGuiScale(int scale) { g_guiScaleSetting = scale; }

// Minecraft.getScaleFactor: the largest scale that keeps 320x240 GUI pixels, capped by the option
int guiScale(int w, int h) {
    int s = std::max(1, std::min(w / 320, h / 240));
    if (g_guiScaleSetting > 0) s = std::min(s, g_guiScaleSetting);
    return s;
}

int inventoryRowCount(const HudData& d) {
    return d.inventory ? static_cast<int>((d.inventory->size() + kInventoryCols - 1) / kInventoryCols) : 0;
}

int inventorySlotAt(const HudData& d, Vector2 m) {
    if (!d.inventoryOpen || !d.inventory) return -1;
    const int s = guiScale(d.screenW, d.screenH);
    const Rectangle p = inventoryPanel(d, s);
    for (int row = 0; row < kInventoryRows; ++row)
        for (int col = 0; col < kInventoryCols; ++col) {
            const size_t i = static_cast<size_t>((row + d.inventoryScroll) * kInventoryCols + col);
            if (i < d.inventory->size() && CheckCollisionPointRec(m, slotRect(p, s, col, row))) return static_cast<int>(i);
        }
    return -1;
}

void draw(const HudData& d, Vector2 mouse) {
    const int s = panelScale(d);
    icons::prepare(d.atlas, s);

    if (d.bossHealth > 0) {
        const int x = d.screenW / 2 - 91 * s;
        font::draw("Ender Dragon", (d.screenW - font::width("Ender Dragon", s)) / 2, 4*s, s, WHITE);
        DrawRectangle(x, 15*s, 182*s, 5*s, {62, 19, 52, 255});
        DrawRectangle(x+s, 16*s, int(180*s*d.bossHealth/200), 3*s, {239, 57, 177, 255});
    }
    if (d.underwater) DrawRectangle(0, 0, d.screenW, d.screenH, {20, 50, 140, 30});

    // Crosshair: vanilla inverts the colour behind it
    if (!d.inventoryOpen && !d.paused) {
        rlSetBlendFactors(RL_ONE_MINUS_DST_COLOR, RL_ONE_MINUS_SRC_COLOR, RL_FUNC_ADD);
        BeginBlendMode(BLEND_CUSTOM);
        DrawTexturePro(g_icons, {0, 0, 15, 15}, {d.screenW / 2.0f - 7.5f * s, d.screenH / 2.0f - 7.5f * s, 15.0f * s, 15.0f * s}, {0, 0}, 0, WHITE);
        EndBlendMode();
    }

    // The HUD hotbar and player stats are hidden while a container GUI is open (the GUI draws its own hotbar row).
    if (!d.inventoryOpen) {
        const float bx = (d.screenW - 182.0f * s) / 2, by = d.screenH - 22.0f * s;
        DrawTexturePro(g_widgets, {0, 0, 182, 22}, {bx, by, 182.0f * s, 22.0f * s}, {0, 0}, 0, WHITE);
        DrawTexturePro(g_widgets, {0, 22, 24, 24}, {bx - 1.0f * s + d.selected * 20.0f * s, by - 1.0f * s, 24.0f * s, 24.0f * s}, {0, 0}, 0, WHITE);
        for (int i = 0; i < 9; ++i)
            if (d.hotbar[i] != kNoItem) drawIcon(d, d.hotbar[i], bx + (3 + i * 20) * s, by + 3.0f * s, 16.0f * s);
        for (int i = 0; i < 9; ++i)
            if (d.hotbar[i] != kNoItem) {
                drawCount(d.counts[i], bx + (3 + i * 20) * s, by + 3.0f * s, s);
                drawDurability(d.hotbar[i], d.hotbarDamage[i], bx + (3 + i * 20) * s, by + 3.0f * s, s);
            }
        if (d.survival) drawStats(d, s);
    }

    if (!d.inventoryOpen && d.nameTimer > 0 && d.hotbar[d.selected] != kNoItem) {
        const std::string name = itemInfo(d.hotbar[d.selected]).displayName;
        const unsigned char a = static_cast<unsigned char>(255 * std::min(1.0f, d.nameTimer));
        font::draw(name, (d.screenW - font::width(name, s)) / 2, d.screenH - 59 * s, s, {255, 255, 255, a});
    }

    // Creative inventory (a world container takes precedence when one is open)
    if (d.inventoryOpen && d.inventory && !d.container) {
        DrawRectangle(0, 0, d.screenW, d.screenH, {16, 16, 16, 160});
        const Rectangle p = inventoryPanel(d, s);
        DrawRectangleRec(p, {198, 198, 198, 255});
        DrawRectangle(static_cast<int>(p.x), static_cast<int>(p.y), static_cast<int>(p.width), 2 * s, {255, 255, 255, 255});
        DrawRectangle(static_cast<int>(p.x), static_cast<int>(p.y + p.height - 2 * s), static_cast<int>(p.width), 2 * s, {85, 85, 85, 255});
        DrawRectangleLinesEx(p, static_cast<float>(s), {0, 0, 0, 255});
        font::draw("Creative Inventory", static_cast<int>(p.x + 7 * s), static_cast<int>(p.y + 6 * s), s, {64, 64, 64, 255}, false);
        const int hover = inventorySlotAt(d, mouse);
        for (int row = 0; row < kInventoryRows; ++row)
            for (int col = 0; col < kInventoryCols; ++col) {
                const size_t i = static_cast<size_t>((row + d.inventoryScroll) * kInventoryCols + col);
                if (i >= d.inventory->size()) continue;
                const Rectangle r = slotRect(p, s, col, row);
                DrawRectangleRec(r, {139, 139, 139, 255});
                DrawRectangle(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.width), s, {55, 55, 55, 255});
                DrawRectangle(static_cast<int>(r.x), static_cast<int>(r.y), s, static_cast<int>(r.height), {55, 55, 55, 255});
                DrawRectangle(static_cast<int>(r.x), static_cast<int>(r.y + r.height - s), static_cast<int>(r.width), s, {255, 255, 255, 255});
                DrawRectangle(static_cast<int>(r.x + r.width - s), static_cast<int>(r.y), s, static_cast<int>(r.height), {255, 255, 255, 255});
                drawIcon(d, (*d.inventory)[i], r.x + s, r.y + s, 16.0f * s);
                if (static_cast<int>(i) == hover) DrawRectangleRec({r.x + s, r.y + s, 16.0f * s, 16.0f * s}, {255, 255, 255, 130});
            }
        // scroll bar
        const int rows = inventoryRowCount(d);
        if (rows > kInventoryRows) {
            const float trackX = p.x + p.width - 6.0f * s, trackY = p.y + 20.0f * s, trackH = kInventoryRows * 18.0f * s;
            DrawRectangle(static_cast<int>(trackX), static_cast<int>(trackY), 2 * s, static_cast<int>(trackH), {139, 139, 139, 255});
            const float th = std::max(8.0f * s, trackH * kInventoryRows / rows);
            const float ty = trackY + (trackH - th) * d.inventoryScroll / (rows - kInventoryRows);
            DrawRectangle(static_cast<int>(trackX), static_cast<int>(ty), 2 * s, static_cast<int>(th), {240, 240, 240, 255});
        }
        if (hover >= 0) {
            const std::string name = itemInfo((*d.inventory)[hover]).displayName;
            const int tw = font::width(name, s);
            const int tx = static_cast<int>(mouse.x) + 12 * s, ty = static_cast<int>(mouse.y) - 12 * s;
            DrawRectangle(tx - 3 * s, ty - 3 * s, tw + 6 * s, 14 * s, {16, 0, 16, 230});
            DrawRectangleLinesEx({static_cast<float>(tx - 3 * s), static_cast<float>(ty - 3 * s), static_cast<float>(tw + 6 * s), 14.0f * s}, static_cast<float>(s), {40, 0, 90, 255});
            font::draw(name, tx, ty, s, WHITE);
        }
    }

    if (d.inventoryOpen && d.inv) {
        DrawRectangle(0, 0, d.screenW, d.screenH, {16, 16, 16, 160});
        const Rectangle p = survivalPanel(d, s);
        const Color text{64, 64, 64, 255};
        auto blit = [&](Texture2D t, float u, float v, float w, float h, float x, float y) {
            DrawTexturePro(t, {u, v, w, h}, {p.x + x * s, p.y + y * s, w * s, h * s}, {0, 0}, 0, WHITE);
        };
        if (d.screen == 5) {  // MerchantScreen: 276x166 panel (villager2.png is 512x256)
            const Texture2D t = gui("villager2");
            if (t.id) blit(t, 0, 0, 276, 166, 0, 0);
        } else if (d.screen == 3) {  // generic_54: three (single) or six (double) container rows
            const Texture2D t = gui("generic_54");
            if (d.container && d.container->size() > 27) blit(t, 0, 0, 176, 256, 0, 0);
            else {
                blit(t, 0, 0, 176, 3 * 18 + 17, 0, 0);
                blit(t, 0, 126, 176, 96, 0, 3 * 18 + 17);
            }
        } else {
            const std::string tex = d.screen == 0 ? "inventory" : d.screen == 1 ? "crafting_table"
                                  : d.screen == 2 ? d.furnaceGui : d.screen == 6 ? "hopper"
                                  : d.screen == 7 ? "dispenser" : d.screen == 8 ? "enchanting_table"
                                  : d.screen == 9 ? "anvil" : d.screen == 10 ? "grindstone"
                                  : d.screen == 11 ? "brewing_stand" : "shulker_box";
            blit(gui(tex), 0, 0, 176, 166, 0, 0);
        }
        const int ys = panelHeight(d);
        auto label = [&](const std::string& t, float x, float y) { font::draw(t, static_cast<int>(p.x + x * s), static_cast<int>(p.y + y * s), s, text, false); };
        if (d.screen == 0) label("Crafting", 97, 8);
        else if (d.screen == 1) { label("Crafting", 28, 6); label("Inventory", 8, ys - 94); }
        else if (d.screen == 5) {  // MerchantScreen labels: title over the trade area, "Trades" over the list
            label(d.title, 187 - font::width(d.title, 1) / 2.0f, 6);
            label("Trades", 53 - font::width("Trades", 1) / 2.0f, 6);
            label("Inventory", 107, ys - 94);
        } else {
            if (d.screen == 2) label(d.title, (176 - font::width(d.title, 1)) / 2.0f, 6);
            else label(d.title, 8, 6);
            label("Inventory", 8, ys - 94);
        }
        if (d.screen == 2) {  // AbstractFurnaceScreen: flame (burn left) and arrow (cook progress)
            const Texture2D t = gui(d.furnaceGui);
            if (d.burnFrac > 0) {
                const int k = static_cast<int>(d.burnFrac * 13);
                blit(t, 176, static_cast<float>(12 - k), 14, static_cast<float>(k + 1), 56, static_cast<float>(36 + 12 - k));
            }
            const int l = static_cast<int>(d.cookFrac * 24);
            if (l > 0) blit(t, 176, 14, static_cast<float>(l + 1), 16, 79, 34);
        }
        const int hover = survivalSlotAt(d, mouse);
        const int n = 66 + (d.container ? static_cast<int>(d.container->size()) : 0);
        for (int i = 0; i < n; ++i) {
            if (!slotUsed(d, i)) continue;
            if (d.screen == 5 && i >= 60) continue;  // drawn with the trade rows below
            const Rectangle r = survivalSlot(d, p, s, i);
            const ItemStack* st = slotStack(d, i);
            if (st && !st->empty()) drawIcon(d, st->id, r.x + s, r.y + s, 16.0f * s);
            if (i == hover) DrawRectangleRec({r.x + s, r.y + s, 16.0f * s, 16.0f * s}, {255, 255, 255, 130});
        }
        for (int i = 0; i < n; ++i) {
            if (!slotUsed(d, i)) continue;
            if (d.screen == 5 && i >= 60) continue;
            const Rectangle r = survivalSlot(d, p, s, i);
            const ItemStack* st = slotStack(d, i);
            if (st && !st->empty()) {
                drawCount(st->count, r.x + s, r.y + s, s);
                drawDurability(st->id, st->damage, r.x + s, r.y + s, s);
            }
        }
        if (d.screen == 5 && d.trades) {  // MerchantScreen: five offer rows on the left, the selected trade on the right
            for (size_t k = 0; k < d.trades->size() && k < 5; ++k) {
                const TradeOffer& o = (*d.trades)[k];
                const Rectangle row = survivalSlot(d, p, s, 60 + static_cast<int>(k));
                if (static_cast<int>(k) == d.tradeSelected) DrawRectangleRec(row, {255, 255, 255, 70});
                else if (hover == 60 + static_cast<int>(k)) DrawRectangleRec(row, {255, 255, 255, 110});
                drawIcon(d, o.input.id, row.x + 4 * s, row.y + 2 * s, 16.0f * s);
                drawCount(o.input.count, row.x + 4 * s, row.y + 2 * s, s);
                font::draw(">", static_cast<int>(row.x + 40 * s), static_cast<int>(row.y + 6 * s), s, {64, 64, 64, 255}, false);
                drawIcon(d, o.output.id, row.x + 68 * s, row.y + 2 * s, 16.0f * s);
                drawCount(o.output.count, row.x + 68 * s, row.y + 2 * s, s);
            }
            if (d.tradeSelected >= 0 && d.tradeSelected < static_cast<int>(d.trades->size())) {
                const TradeOffer& o = (*d.trades)[static_cast<size_t>(d.tradeSelected)];
                drawIcon(d, o.input.id, p.x + 137 * s, p.y + 38 * s, 16.0f * s);
                drawCount(o.input.count, p.x + 137 * s, p.y + 38 * s, s);
                font::draw(">", static_cast<int>(p.x + 181 * s), static_cast<int>(p.y + 42 * s), s, {64, 64, 64, 255}, false);
                drawIcon(d, o.output.id, p.x + 221 * s, p.y + 38 * s, 16.0f * s);
                drawCount(o.output.count, p.x + 221 * s, p.y + 38 * s, s);
                if (hover == 65) DrawRectangleRec({p.x + 220 * s, p.y + 37 * s, 18.0f * s, 18.0f * s}, {255, 255, 255, 110});
            }
        }
        if (d.screen == 8) {  // EnchantmentScreen: three clickable offers with level costs
            for (size_t k = 0; k < d.enchantOffers.size() && k < 3; ++k) {
                const Rectangle r = survivalSlot(d, p, s, 60 + static_cast<int>(k));
                if (hover == 60 + static_cast<int>(k)) DrawRectangleRec(r, {255, 255, 255, 110});
                drawIcon(d, d.enchantOffers[k].id, r.x + 2 * s, r.y + 2 * s, 16.0f * s);
                if (k < d.enchantCosts.size())
                    font::draw(std::to_string(d.enchantCosts[k]), static_cast<int>(r.x + 2 * s), static_cast<int>(r.y + 20 * s), s, {64, 64, 64, 255}, false);
            }
        }
        if (!d.cursor.empty()) {
            drawIcon(d, d.cursor.id, mouse.x - 8 * s, mouse.y - 8 * s, 16.0f * s);
            drawCount(d.cursor.count, mouse.x - 8 * s, mouse.y - 8 * s, s);
        } else if (hover >= 0 && slotStack(d, hover) && !slotStack(d, hover)->empty()) {
            const std::string name = itemInfo(slotStack(d, hover)->id).displayName;
            const int tx = static_cast<int>(mouse.x) + 12 * s, ty = static_cast<int>(mouse.y) - 12 * s;
            DrawRectangle(tx - 3 * s, ty - 3 * s, font::width(name, s) + 6 * s, 14 * s, {16, 0, 16, 230});
            font::draw(name, tx, ty, s, WHITE);
        }
    }
    if (d.hurtTime > 0) DrawRectangle(0, 0, d.screenW, d.screenH, {255, 0, 0, static_cast<unsigned char>(d.hurtTime * 6)});
    if (d.dead) {  // DeathScreen
        DrawRectangleGradientV(0, 0, d.screenW, d.screenH, {80, 0, 0, 96}, {48, 0, 0, 160});
        const std::string l1 = "You died!", l2 = "Click to respawn";
        font::draw(l1, (d.screenW - font::width(l1, 2 * s)) / 2, d.screenH / 4, 2 * s, WHITE);
        font::draw(l2, (d.screenW - font::width(l2, s)) / 2, d.screenH / 2, s, WHITE);
    }

    if (d.showDebug) {
        const int ds = std::max(1, s - 1) ;
        int y = 2 * ds;
        for (const std::string& line : d.debugLines) {
            DrawRectangle(ds, y - ds, font::width(line, ds) + 2 * ds, 9 * ds, {80, 80, 80, 130});
            font::draw(line, 2 * ds, y, ds, {224, 224, 224, 255});
            y += 10 * ds;
        }
    }

    if (d.paused) {
        DrawRectangle(0, 0, d.screenW, d.screenH, {0, 0, 0, 140});
        const std::string l1 = "Game Menu", l2 = "Click to resume  -  Q to quit";
        font::draw(l1, (d.screenW - font::width(l1, 2 * s)) / 2, d.screenH / 2 - 14 * s, 2 * s, WHITE);
        font::draw(l2, (d.screenW - font::width(l2, s)) / 2, d.screenH / 2 + 6 * s, s, {170, 170, 170, 255});
    }
}

}  // namespace mc::client::hud
