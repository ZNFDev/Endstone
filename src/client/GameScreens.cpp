// Screens (1.14 MainMenuScreen, CreateWorldScreen, OptionsScreen, VideoSettingsScreen, ControlsScreen,
// IngameMenuScreen, DeathScreen) drawn with the vanilla widgets.png buttons / sliders and en_us strings, plus the
// title panorama (RenderSkyboxCube) and the world lifecycle around them.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#include <unordered_map>

#include "client/BitmapFont.hpp"
#include "client/Game.hpp"
#include "client/Sound.hpp"
#include "core/Json.hpp"

#include <raymath.h>
#include <rlgl.h>

namespace mc::client {

namespace {

std::unordered_map<std::string, std::string> g_lang;
Texture2D g_widgets{}, g_bg{}, g_logo{}, g_edition{}, g_overlay{}, g_pano[6];
bool g_uiLoaded = false;

std::string tr(const std::string& key) {
    auto it = g_lang.find(key);
    return it == g_lang.end() ? key : it->second;
}

void loadUi(const std::string& root) {
    if (g_uiLoaded) return;
    g_uiLoaded = true;
    std::ifstream f(root + "lang/en_us.json", std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    const Json j = Json::parse(ss.str());
    for (const auto& [k, v] : j.obj) g_lang[k] = v.string();
    auto tex = [&](const std::string& p) {
        Texture2D t = LoadTexture((root + "textures/" + p).c_str());
        SetTextureFilter(t, TEXTURE_FILTER_POINT);
        return t;
    };
    g_widgets = tex("gui/widgets.png");
    g_bg = tex("gui/options_background.png");
    g_logo = tex("gui/title/minecraft.png");
    g_edition = tex("gui/title/edition.png");
    g_overlay = tex("gui/title/background/panorama_overlay.png");
    for (int i = 0; i < 6; ++i) {
        g_pano[i] = LoadTexture((root + "textures/gui/title/background/panorama_" + std::to_string(i) + ".png").c_str());
        SetTextureFilter(g_pano[i], TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(g_pano[i], TEXTURE_WRAP_CLAMP);
    }
}

// Immediate-mode widgets in GUI pixels (s = GUI scale)
struct Ui {
    int s, w, h;
    float mx, my;
    bool click;
    int* drag;
    bool changed = false;
};

void blit(const Ui& u, Texture2D t, float x, float y, float sx, float sy, float sw, float sh, Color c = WHITE) {
    DrawTexturePro(t, {sx, sy, sw, sh}, {x * u.s, y * u.s, sw * u.s, sh * u.s}, {0, 0}, 0, c);
}

void text(const Ui& u, const std::string& t, float x, float y, Color c, bool shadow = true) {
    font::draw(t, static_cast<int>(x * u.s), static_cast<int>(y * u.s), u.s, c, shadow);
}

void centered(const Ui& u, const std::string& t, float cx, float y, Color c) {
    text(u, t, cx - font::width(t, 1) / 2.0f, y, c);
}

bool hover(const Ui& u, float x, float y, float w, float h) { return u.mx >= x && u.my >= y && u.mx < x + w && u.my < y + h; }

// AbstractButton.renderButton: two halves of the 200-wide button texture
void buttonFrame(const Ui& u, float x, float y, float w, float h, int state) {
    const float v = 46.0f + state * 20.0f;
    blit(u, g_widgets, x, y, 0, v, w / 2, h);
    blit(u, g_widgets, x + w / 2, y, 200 - w / 2, v, w / 2, h);
}

bool button(Ui& u, const std::string& label, float x, float y, float w, float h = 20, bool enabled = true, Color textColor = {224, 224, 224, 255}) {
    const bool hov = enabled && hover(u, x, y, w, h);
    buttonFrame(u, x, y, w, h, !enabled ? 0 : hov ? 2 : 1);
    const Color c = !enabled ? Color{160, 160, 160, 255} : hov && textColor.r == 224 ? Color{255, 255, 160, 255} : textColor;
    centered(u, label, x + w / 2, y + (h - 8) / 2, c);
    return hov && u.click;
}

// AbstractSlider: value 0..1
bool slider(Ui& u, const std::string& label, float& value, float x, float y, float w, int id) {
    const float h = 20;
    buttonFrame(u, x, y, w, h, 0);
    if (u.click && hover(u, x, y, w, h)) *u.drag = id;
    bool moved = false;
    if (*u.drag == id) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            const float nv = std::clamp((u.mx - (x + 4)) / (w - 8), 0.0f, 1.0f);
            moved = nv != value;
            value = nv;
        } else {
            *u.drag = -1;
        }
    }
    const float kx = x + value * (w - 8);
    blit(u, g_widgets, kx, y, 0, 66, 4, 20);
    blit(u, g_widgets, kx + 4, y, 196, 66, 4, 20);
    const bool hov = hover(u, x, y, w, h) || *u.drag == id;
    centered(u, label, x + w / 2, y + 6, hov ? Color{255, 255, 160, 255} : Color{224, 224, 224, 255});
    if (moved) u.changed = true;
    return moved;
}

// TextFieldWidget
void textField(Ui& u, std::string& value, float x, float y, float w, float h, int id, int& focus, size_t maxLen = 32) {
    DrawRectangle(static_cast<int>((x - 1) * u.s), static_cast<int>((y - 1) * u.s), static_cast<int>((w + 2) * u.s), static_cast<int>((h + 2) * u.s), {160, 160, 160, 255});
    DrawRectangle(static_cast<int>(x * u.s), static_cast<int>(y * u.s), static_cast<int>(w * u.s), static_cast<int>(h * u.s), BLACK);
    if (u.click) {
        if (hover(u, x, y, w, h)) focus = id;
        else if (focus == id) focus = -1;
    }
    if (focus == id) {
        for (int c = GetCharPressed(); c > 0; c = GetCharPressed())
            if (c >= 32 && c < 127 && value.size() < maxLen) value += static_cast<char>(c);
        if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !value.empty()) value.pop_back();
    }
    const bool caret = focus == id && static_cast<int>(GetTime() * 3) % 2 == 0;
    text(u, value + (caret ? "_" : ""), x + 4, y + (h - 8) / 2, {224, 224, 224, 255});
}

// Screen.renderDirtBackground / renderBackground (in game: a dark gradient over the world)
void background(const Ui& u, bool inWorld) {
    if (inWorld) {
        DrawRectangleGradientV(0, 0, u.w * u.s, u.h * u.s, {16, 16, 16, 192}, {16, 16, 16, 208});
        return;
    }
    for (int y = 0; y < u.h; y += 32)
        for (int x = 0; x < u.w; x += 32) blit(u, g_bg, static_cast<float>(x), static_cast<float>(y), 0, 0, 32, 32, {64, 64, 64, 255});
}

std::string onOff(bool b) { return b ? tr("options.on") : tr("options.off"); }

// String.hashCode, for text seeds
int64_t javaHash(const std::string& s) {
    int32_t h = 0;
    for (char c : s) h = 31 * h + static_cast<unsigned char>(c);
    return h;
}

}  // namespace

void Game::applySettings() {
    cfg_.renderDistance = std::clamp(settings_.renderDistance, 3, 16);
    cfg_.gamma = settings_.gamma;
    camera_.fovy = settings_.fov;
    SetTargetFPS(settings_.maxFps >= 260 ? 0 : settings_.maxFps);
    hud::setGuiScale(settings_.guiScale);
    if (settings_.fullscreen != IsWindowFullscreen()) ToggleFullscreen();
    sound::setMasterVolume(settings_.soundVolume);
}

void Game::openMenu(Menu m) {
    if (m == Menu::Options && menu_ != Menu::Video && menu_ != Menu::Controls) menuParent_ = menu_;
    menu_ = m;
    bindingKey_ = -1;
    focusField_ = -1;
    if (world_) paused_ = true;
    captureMouse(false);
}

void Game::closeMenu() {
    menu_ = Menu::None;
    paused_ = false;
    settings_.save("options.txt");
    if (world_) captureMouse(true);
}

// RenderSkyboxCube: six panorama faces around the camera, slowly turning. Projected on the CPU (85 degree
// perspective, rotate(180, x) * rotate(pitch, x) * rotate(yaw, y)) and drawn as finely subdivided 2D quads.
void Game::drawPanorama() {
    panoramaTime_ += GetFrameTime() * 20.0;
    const float pitch = (std::sin(static_cast<float>(panoramaTime_) * 0.001f) * 5.0f + 25.0f) * DEG2RAD;
    const float yaw = static_cast<float>(-panoramaTime_ * 0.1) * DEG2RAD;
    const float W = static_cast<float>(GetScreenWidth()), H = static_cast<float>(GetScreenHeight());
    const float f = 1.0f / std::tan(85.0f * DEG2RAD / 2.0f), aspect = W / H;
    auto rotX = [](Vector3 v, float a) { return Vector3{v.x, v.y * std::cos(a) - v.z * std::sin(a), v.y * std::sin(a) + v.z * std::cos(a)}; };
    auto rotY = [](Vector3 v, float a) { return Vector3{v.x * std::cos(a) + v.z * std::sin(a), v.y, -v.x * std::sin(a) + v.z * std::cos(a)}; };
    auto project = [&](Vector3 v, int k, Vector2& out) {
        if (k == 1) v = rotY(v, PI / 2);
        if (k == 2) v = rotY(v, PI);
        if (k == 3) v = rotY(v, -PI / 2);
        if (k == 4) v = rotX(v, PI / 2);
        if (k == 5) v = rotX(v, -PI / 2);
        v = rotX(rotX(rotY(v, yaw), pitch), PI);
        if (v.z > -0.01f) return false;  // behind the eye (looking down -z)
        out = {(v.x * f / aspect / -v.z * 0.5f + 0.5f) * W, (0.5f - v.y * f / -v.z * 0.5f) * H};
        return true;
    };
    constexpr int N = 12;
    for (int k = 0; k < 6; ++k) {
        rlSetTexture(g_pano[k].id);
        rlBegin(RL_QUADS);
        rlColor4ub(255, 255, 255, 255);
        for (int i = 0; i < N; ++i)
            for (int j = 0; j < N; ++j) {
                const float u0 = static_cast<float>(i) / N, u1 = static_cast<float>(i + 1) / N, v0 = static_cast<float>(j) / N, v1 = static_cast<float>(j + 1) / N;
                const float uv[4][2] = {{u0, v0}, {u0, v1}, {u1, v1}, {u1, v0}};
                Vector2 p[4];
                bool ok = true;
                for (int c = 0; c < 4 && ok; ++c) ok = project({uv[c][0] * 2 - 1, uv[c][1] * 2 - 1, 1}, k, p[c]);
                if (!ok) continue;
                for (int c = 0; c < 4; ++c) { rlTexCoord2f(uv[c][0], uv[c][1]); rlVertex2f(p[c].x, p[c].y); }
            }
        rlEnd();
        rlSetTexture(0);
    }
    rlDrawRenderBatchActive();
    DrawTexturePro(g_overlay, {0, 0, static_cast<float>(g_overlay.width), static_cast<float>(g_overlay.height)}, {0, 0, W, H}, {0, 0}, 0, WHITE);
}

// The title screen until a world is created (true) or the game is quit (false)
bool Game::titleLoop() {
    loadUi(atlas_->root());
    if (splash_.empty()) {  // SplashTextResourceSupplier
        std::ifstream f(atlas_->root() + "texts/splashes.txt");
        std::vector<std::string> lines;
        for (std::string l; std::getline(f, l);)
            if (!l.empty()) lines.push_back(l);
        splash_ = lines.empty() ? "missingno" : lines[std::random_device{}() % lines.size()];
    }
    menu_ = Menu::Title;
    if (cfg_.menu == "options") menu_ = Menu::Options;
    else if (cfg_.menu == "video") menu_ = Menu::Video;
    else if (cfg_.menu == "controls") menu_ = Menu::Controls;
    else if (cfg_.menu == "create") menu_ = Menu::CreateWorld;
    menuParent_ = Menu::Title;
    startRequested_ = false;
    captureMouse(false);
    int frame = 0;
    while (!WindowShouldClose() && !quit_) {
        BeginDrawing();
        ClearBackground(BLACK);
        if (menu_ == Menu::Title) drawPanorama();
        drawMenu(false);
        EndDrawing();
        if (!cfg_.screenshotPath.empty() && ++frame >= cfg_.frames) {
            Image shot = LoadImageFromScreen();
            ExportImage(shot, cfg_.screenshotPath.c_str());
            UnloadImage(shot);
            quit_ = true;
        }
        if (startRequested_) return true;
    }
    return false;
}

void Game::drawMenu(bool inWorld) {
    loadUi(atlas_->root());
    const int s = hud::guiScale(GetScreenWidth(), GetScreenHeight());
    const Vector2 m = GetMousePosition();
    Ui u{s, GetScreenWidth() / s, GetScreenHeight() / s, m.x / s, m.y / s, IsMouseButtonPressed(MOUSE_BUTTON_LEFT), &dragSlider_};
    const int w = u.w, h = u.h;
    const Color white{255, 255, 255, 255}, gray{160, 160, 160, 255};
    const bool esc = IsKeyPressed(KEY_ESCAPE) && bindingKey_ < 0;
    auto done = [&] {  // back to the previous screen
        if (menu_ == Menu::Video || menu_ == Menu::Controls) { menu_ = Menu::Options; return; }
        if (menu_ == Menu::Options) { menu_ = menuParent_; settings_.save("options.txt"); if (menu_ == Menu::Pause || menu_ == Menu::Title) return; }
        if (menu_ == Menu::CreateWorld) { menu_ = Menu::Title; return; }
        if (menu_ == Menu::Pause || menu_ == Menu::None) closeMenu();
    };

    switch (menu_) {
        case Menu::Title: {  // MainMenuScreen
            const float x0 = w / 2.0f - 137;
            blit(u, g_logo, x0, 30, 0, 0, 155, 44);
            blit(u, g_logo, x0 + 155, 30, 0, 45, 155, 44);
            DrawTexturePro(g_edition, {0, 0, static_cast<float>(g_edition.width), static_cast<float>(g_edition.height)},
                           {(x0 + 88) * s, 67.0f * s, 98.0f * s, 14.0f * s}, {0, 0}, 0, WHITE);
            // splash: yellow, tilted -20 degrees, pulsing
            rlPushMatrix();
            rlTranslatef((w / 2.0f + 90) * s, 70.0f * s, 0);
            rlRotatef(-20.0f, 0, 0, 1);
            float sc = 1.8f - std::fabs(std::sin(static_cast<float>(std::fmod(GetTime(), 1.0)) * 2.0f * PI) * 0.1f);
            sc = sc * 100.0f / (font::width(splash_, 1) + 32);
            rlScalef(sc, sc, 1);
            font::draw(splash_, -font::width(splash_, s) / 2, -8 * s, s, {255, 255, 0, 255}, true);
            rlPopMatrix();
            const float j = h / 4.0f + 48;
            if (button(u, tr("menu.singleplayer"), w / 2.0f - 100, j, 200)) { menu_ = Menu::CreateWorld; seedText_.clear(); }
            button(u, tr("menu.multiplayer"), w / 2.0f - 100, j + 24, 200, 20, false);
            button(u, tr("menu.online"), w / 2.0f - 100, j + 48, 200, 20, false);
            if (button(u, tr("menu.options"), w / 2.0f - 100, j + 84, 98)) openMenu(Menu::Options);
            if (button(u, tr("menu.quit"), w / 2.0f + 2, j + 84, 98)) quit_ = true;
            text(u, "Minecraft 1.14", 2, h - 10.0f, white);
            const std::string c = "Copyright Mojang AB. Do not distribute!";
            text(u, c, w - font::width(c, 1) - 2.0f, h - 10.0f, white);
            break;
        }
        case Menu::CreateWorld: {  // CreateWorldScreen (with the seed field of "More World Options")
            background(u, inWorld);
            centered(u, tr("selectWorld.create"), w / 2.0f, 20, white);
            text(u, tr("selectWorld.enterName"), w / 2.0f - 100, 47, gray);
            textField(u, worldName_, w / 2.0f - 100, 60, 200, 20, 0, focusField_);
            const std::string mode = tr("selectWorld.gameMode") + ": " + tr(cfg_.creative ? "selectWorld.gameMode.creative" : "selectWorld.gameMode.survival");
            if (button(u, mode, w / 2.0f - 75, 100, 150)) cfg_.creative = !cfg_.creative;
            text(u, tr(cfg_.creative ? "selectWorld.gameMode.creative.line1" : "selectWorld.gameMode.survival.line1"), w / 2.0f - 100, 122, gray);
            text(u, tr("selectWorld.enterSeed"), w / 2.0f - 100, 140, gray);
            textField(u, seedText_, w / 2.0f - 100, 152, 200, 20, 1, focusField_);
            text(u, tr("selectWorld.seedInfo"), w / 2.0f - 100, 176, gray);
            if (button(u, tr("selectWorld.create"), w / 2.0f - 155, h - 28.0f, 150) || (IsKeyPressed(KEY_ENTER) && menu_ == Menu::CreateWorld)) {
                // CreateWorldScreen.createWorld: a number, else the text's hash, else random
                char* end = nullptr;
                const long long n = std::strtoll(seedText_.c_str(), &end, 10);
                if (seedText_.empty()) cfg_.seed = static_cast<int64_t>(std::random_device{}()) << 32 ^ std::random_device{}();
                else if (end && *end == 0 && n != 0) cfg_.seed = n;
                else cfg_.seed = javaHash(seedText_);
                cfg_.hasSpawn = false;
                menu_ = Menu::None;
                startRequested_ = true;
            }
            if (button(u, tr("gui.cancel"), w / 2.0f + 5, h - 28.0f, 150) || esc) menu_ = Menu::Title;
            break;
        }
        case Menu::Options: {  // OptionsScreen
            background(u, inWorld);
            centered(u, tr("options.title"), w / 2.0f, 15, white);
            float fov = (settings_.fov - 30.0f) / 80.0f;
            const int f = static_cast<int>(settings_.fov + 0.5f);
            const std::string fovLabel = tr("options.fov") + ": " + (f == 70 ? tr("options.fov.min") : f == 110 ? tr("options.fov.max") : std::to_string(f));
            if (slider(u, fovLabel, fov, w / 2.0f - 155, h / 6.0f - 12, 150, 1)) settings_.fov = std::round(30.0f + fov * 80.0f);
            button(u, tr("options.difficulty") + ": " + tr("options.difficulty.normal"), w / 2.0f + 5, h / 6.0f - 12, 150, 20, false);
            const float i = h / 6.0f + 42;
            button(u, tr("options.skinCustomisation"), w / 2.0f - 155, i, 150, 20, false);
            button(u, tr("options.sounds"), w / 2.0f + 5, i, 150, 20, false);
            if (button(u, tr("options.video"), w / 2.0f - 155, i + 24, 150)) menu_ = Menu::Video;
            if (button(u, tr("options.controls"), w / 2.0f + 5, i + 24, 150)) { menu_ = Menu::Controls; controlsScroll_ = 0; }
            button(u, tr("options.language"), w / 2.0f - 155, i + 48, 150, 20, false);
            button(u, tr("options.chat.title"), w / 2.0f + 5, i + 48, 150, 20, false);
            button(u, tr("options.resourcepack"), w / 2.0f - 155, i + 72, 150, 20, false);
            button(u, tr("options.accessibility.title"), w / 2.0f + 5, i + 72, 150, 20, false);
            if (button(u, tr("gui.done"), w / 2.0f - 100, h / 6.0f + 168, 200) || esc) done();
            break;
        }
        case Menu::Video: {  // VideoSettingsScreen
            background(u, inWorld);
            centered(u, tr("options.videoTitle"), w / 2.0f, 5, white);
            const float L = w / 2.0f - 155, R = w / 2.0f + 5;
            auto row = [&](int r) { return 32.0f + r * 24; };
            if (button(u, tr("options.graphics") + ": " + tr(settings_.fancyGraphics ? "options.graphics.fancy" : "options.graphics.fast"), L, row(0), 150))
                settings_.fancyGraphics = !settings_.fancyGraphics;
            float rd = (settings_.renderDistance - 2) / 30.0f;
            if (slider(u, tr("options.renderDistance") + ": " + std::to_string(settings_.renderDistance) + " chunks", rd, R, row(0), 150, 2))
                settings_.renderDistance = std::clamp(static_cast<int>(std::round(2 + rd * 30)), 3, 16);
            if (button(u, tr("options.ao") + ": " + onOff(settings_.smoothLighting), L, row(1), 150)) settings_.smoothLighting = !settings_.smoothLighting;
            float fps = (settings_.maxFps - 10) / 250.0f;
            if (slider(u, tr("options.framerateLimit") + ": " + (settings_.maxFps >= 260 ? tr("options.framerateLimit.max") : std::to_string(settings_.maxFps) + " fps"),
                       fps, R, row(1), 150, 3))
                settings_.maxFps = 10 + static_cast<int>(std::round(fps * 25)) * 10;
            if (button(u, tr("options.vsync") + ": " + onOff(settings_.vsync), L, row(2), 150)) settings_.vsync = !settings_.vsync;
            if (button(u, tr("options.viewBobbing") + ": " + onOff(settings_.viewBobbing), R, row(2), 150)) settings_.viewBobbing = !settings_.viewBobbing;
            if (button(u, tr("options.guiScale") + ": " + (settings_.guiScale == 0 ? tr("options.guiScale.auto") : std::to_string(settings_.guiScale)), L, row(3), 150)) {
                settings_.guiScale = (settings_.guiScale + 1) % 5;
                u.changed = true;
            }
            float gm = settings_.gamma;
            const int pct = static_cast<int>(settings_.gamma * 100 + 0.5f);
            if (slider(u, tr("options.gamma") + ": " + (pct == 0 ? tr("options.gamma.min") : pct == 100 ? tr("options.gamma.max") : "+" + std::to_string(pct) + "%"),
                       gm, R, row(3), 150, 4))
                settings_.gamma = gm;
            if (button(u, tr("options.renderClouds") + ": " + onOff(settings_.clouds), L, row(4), 150)) settings_.clouds = !settings_.clouds;
            if (button(u, tr("options.fullscreen") + ": " + onOff(settings_.fullscreen), R, row(4), 150)) { settings_.fullscreen = !settings_.fullscreen; u.changed = true; }
            if (button(u, tr("gui.done"), w / 2.0f - 100, h - 27.0f, 200) || esc) done();
            break;
        }
        case Menu::Controls: {  // ControlsScreen + KeyBindingList
            background(u, inWorld);
            centered(u, tr("controls.title"), w / 2.0f, 8, white);
            float sens = settings_.sensitivity;
            const int sp = static_cast<int>(settings_.sensitivity * 200 + 0.5f);
            if (slider(u, tr("options.sensitivity") + ": " + (sp == 0 ? tr("options.sensitivity.min") : sp == 200 ? tr("options.sensitivity.max") : std::to_string(sp) + "%"),
                       sens, w / 2.0f - 155, 18, 150, 5))
                settings_.sensitivity = sens;
            if (button(u, tr("options.invertMouse") + ": " + onOff(settings_.invertMouse), w / 2.0f + 5, 18, 150)) settings_.invertMouse = !settings_.invertMouse;
            // the list: category headers and one row per key
            const float top = 44, bottom = h - 36.0f;
            std::vector<std::pair<int, std::string>> rows;  // (key index or -1 for a header, text)
            std::string cat;
            for (size_t k = 0; k < settings_.keys.size(); ++k) {
                if (cat != settings_.keys[k].category) { cat = settings_.keys[k].category; rows.push_back({-1, tr(cat)}); }
                rows.push_back({static_cast<int>(k), tr(settings_.keys[k].name)});
            }
            const int maxScroll = std::max(0, static_cast<int>(rows.size()) * 22 - static_cast<int>(bottom - top));
            controlsScroll_ = std::clamp(controlsScroll_ - static_cast<int>(GetMouseWheelMove() * 22), 0, maxScroll);
            BeginScissorMode(0, static_cast<int>(top * s), w * s, static_cast<int>((bottom - top) * s));
            const bool inList = u.my >= top && u.my < bottom;
            Ui lu = u;
            lu.click = u.click && inList;
            for (size_t r = 0; r < rows.size(); ++r) {
                const float y = top + 2 + r * 22.0f - controlsScroll_;
                if (y < top - 22 || y > bottom) continue;
                if (rows[r].first < 0) { centered(lu, rows[r].second, w / 2.0f, y + 6, white); continue; }
                KeyBind& kb = settings_.keys[static_cast<size_t>(rows[r].first)];
                text(lu, rows[r].second, w / 2.0f - 10 - font::width(rows[r].second, 1), y + 6, white);
                bool dup = false;
                for (const KeyBind& o : settings_.keys) dup = dup || (&o != &kb && o.code == kb.code && kb.code != 0);
                const bool waiting = bindingKey_ == rows[r].first;
                const std::string label = waiting ? "> " + keyDisplayName(kb.code) + " <" : keyDisplayName(kb.code);
                if (button(lu, label, w / 2.0f + 5, y, 75, 20, true, waiting ? Color{255, 255, 85, 255} : dup ? Color{255, 85, 85, 255} : Color{224, 224, 224, 255}))
                    bindingKey_ = rows[r].first;
                if (button(lu, tr("controls.reset"), w / 2.0f + 85, y, 50, 20, kb.code != kb.def)) kb.code = kb.def;
            }
            EndScissorMode();
            if (bindingKey_ >= 0) {  // the next key or mouse button becomes the binding (Escape unbinds)
                KeyBind& kb = settings_.keys[static_cast<size_t>(bindingKey_)];
                const int k = GetKeyPressed();
                int code = 0;
                if (k == KEY_ESCAPE) code = -100;
                else if (k > 0) code = k;
                else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !u.click) code = -1;
                else if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) code = -2;
                else if (IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE)) code = -3;
                if (code != 0) { kb.code = code == -100 ? 0 : code; bindingKey_ = -1; settings_.save("options.txt"); }
            }
            if (button(u, tr("controls.resetAll"), w / 2.0f - 155, h - 29.0f, 150))
                for (KeyBind& kb : settings_.keys) kb.code = kb.def;
            if (button(u, tr("gui.done"), w / 2.0f + 5, h - 29.0f, 150) || esc) done();
            break;
        }
        case Menu::Pause: {  // IngameMenuScreen
            background(u, true);
            centered(u, tr("menu.game"), w / 2.0f, 40, white);
            const float y = h / 4.0f + 8;
            if (button(u, tr("menu.returnToGame"), w / 2.0f - 102, y, 204) || esc) { closeMenu(); break; }
            button(u, tr("gui.advancements"), w / 2.0f - 102, y + 24, 98, 20, false);
            button(u, tr("gui.stats"), w / 2.0f + 4, y + 24, 98, 20, false);
            button(u, tr("menu.sendFeedback"), w / 2.0f - 102, y + 48, 98, 20, false);
            button(u, tr("menu.reportBugs"), w / 2.0f + 4, y + 48, 98, 20, false);
            if (button(u, tr("menu.options"), w / 2.0f - 102, y + 72, 98)) openMenu(Menu::Options);
            button(u, tr("menu.shareToLan"), w / 2.0f + 4, y + 72, 98, 20, false);
            if (button(u, "Save World", w / 2.0f - 102, y + 120, 204)) saveWorld(savePath());
            if (button(u, tr("menu.returnToMenu"), w / 2.0f - 102, y + 96, 204)) { toTitle_ = true; menu_ = Menu::None; paused_ = false; }
            break;
        }
        case Menu::Death: {  // DeathScreen
            DrawRectangleGradientV(0, 0, w * s, h * s, {80, 0, 0, 96}, {48, 0, 0, 160});
            const std::string t = tr("deathScreen.title");
            font::draw(t, (w * s - font::width(t, 2 * s)) / 2, 30 * s, 2 * s, white, true);
            centered(u, tr("deathScreen.score") + ": 0", w / 2.0f, 100, white);
            if (!deathCause_.empty()) {
                static const std::pair<const char*, const char*> kCauses[] = {
                    {"death.attack.fall", "You hit the ground too hard"}, {"death.attack.generic", "You died"},
                    {"death.attack.lava", "You tried to swim in lava"}, {"death.attack.inFire", "You burned to death"},
                    {"death.attack.onFire", "You burned to death"}, {"death.attack.drown", "You drowned"},
                    {"death.attack.starve", "You starved to death"}, {"death.attack.cactus", "You were pricked by a cactus"},
                    {"death.attack.outOfWorld", "You fell out of the world"}, {"death.attack.mob", "You were slain"},
                    {"death.attack.arrow", "You were shot by an arrow"}, {"death.attack.explosion", "You exploded"},
                };
                std::string cause = deathCause_;
                for (const auto& [key, text] : kCauses) if (cause == key) { cause = text; break; }
                centered(u, cause, w / 2.0f, 124, white);
            }
            if (button(u, tr("deathScreen.respawn"), w / 2.0f - 100, h / 4.0f + 72, 200)) { respawn(); menu_ = Menu::None; paused_ = false; captureMouse(true); }
            if (button(u, tr("deathScreen.titleScreen"), w / 2.0f - 100, h / 4.0f + 96, 200)) { toTitle_ = true; menu_ = Menu::None; dead_ = false; }
            break;
        }
        case Menu::None: break;
    }
    if (menu_ == Menu::Options || menu_ == Menu::Video || menu_ == Menu::Controls) applySettings();
}

}  // namespace mc::client
