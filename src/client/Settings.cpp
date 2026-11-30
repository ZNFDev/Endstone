#include "client/Settings.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include <raylib.h>

namespace mc::client {

namespace {

struct KeyName { int code; const char* id; const char* display; };

const std::vector<KeyName>& keyNames() {
    static const std::vector<KeyName> names = [] {
        std::vector<KeyName> v = {
            {-1, "key.mouse.left", "Button 1"}, {-2, "key.mouse.right", "Button 2"}, {-3, "key.mouse.middle", "Button 3"},
            {KEY_SPACE, "key.keyboard.space", "Space"}, {KEY_LEFT_SHIFT, "key.keyboard.left.shift", "Left Shift"},
            {KEY_RIGHT_SHIFT, "key.keyboard.right.shift", "Right Shift"}, {KEY_LEFT_CONTROL, "key.keyboard.left.control", "Left Control"},
            {KEY_RIGHT_CONTROL, "key.keyboard.right.control", "Right Control"}, {KEY_LEFT_ALT, "key.keyboard.left.alt", "Left Alt"},
            {KEY_RIGHT_ALT, "key.keyboard.right.alt", "Right Alt"}, {KEY_TAB, "key.keyboard.tab", "Tab"},
            {KEY_ENTER, "key.keyboard.enter", "Enter"}, {KEY_BACKSPACE, "key.keyboard.backspace", "Backspace"},
            {KEY_UP, "key.keyboard.up", "Up Arrow"}, {KEY_DOWN, "key.keyboard.down", "Down Arrow"}, {KEY_LEFT, "key.keyboard.left", "Left Arrow"},
            {KEY_RIGHT, "key.keyboard.right", "Right Arrow"}, {KEY_SLASH, "key.keyboard.slash", "/"}, {KEY_GRAVE, "key.keyboard.grave.accent", "`"},
            {KEY_COMMA, "key.keyboard.comma", ","}, {KEY_PERIOD, "key.keyboard.period", "."}, {KEY_MINUS, "key.keyboard.minus", "-"},
            {KEY_EQUAL, "key.keyboard.equal", "="}, {KEY_LEFT_BRACKET, "key.keyboard.left.bracket", "["},
            {KEY_RIGHT_BRACKET, "key.keyboard.right.bracket", "]"}, {KEY_SEMICOLON, "key.keyboard.semicolon", ";"},
            {KEY_APOSTROPHE, "key.keyboard.apostrophe", "'"}, {KEY_BACKSLASH, "key.keyboard.backslash", "\\"}, {KEY_CAPS_LOCK, "key.keyboard.caps.lock", "Caps Lock"},
        };
        static std::vector<std::string> store;
        store.reserve(200);
        auto add = [&](int code, const std::string& id, const std::string& disp) {
            store.push_back(id);
            const char* i = store.back().c_str();
            store.push_back(disp);
            v.push_back({code, i, store.back().c_str()});
        };
        for (char c = 'a'; c <= 'z'; ++c) add(KEY_A + (c - 'a'), std::string("key.keyboard.") + c, std::string(1, static_cast<char>(c - 32)));
        for (int d = 0; d <= 9; ++d) add(KEY_ZERO + d, "key.keyboard." + std::to_string(d), std::to_string(d));
        for (int f = 1; f <= 12; ++f) add(KEY_F1 + f - 1, "key.keyboard.f" + std::to_string(f), "F" + std::to_string(f));
        return v;
    }();
    return names;
}

std::string fmt(float v) {
    char b[32];
    std::snprintf(b, sizeof(b), "%g", v);
    return b;
}

}  // namespace

std::string keyCodeName(int code) {
    for (const KeyName& k : keyNames())
        if (k.code == code) return k.id;
    return "key.keyboard.unknown";
}

int keyCodeFromName(const std::string& name) {
    for (const KeyName& k : keyNames())
        if (name == k.id) return k.code;
    return 0;
}

std::string keyDisplayName(int code) {
    for (const KeyName& k : keyNames())
        if (k.code == code) return k.display;
    return code ? "Key " + std::to_string(code) : "Not bound";
}

// KeyBinding registrations of 1.14 GameSettings, in order
Settings::Settings() {
    const char* mv = "key.categories.movement";
    const char* gp = "key.categories.gameplay";
    const char* inv = "key.categories.inventory";
    const char* misc = "key.categories.misc";
    keys = {
        {"key.forward", mv, KEY_W, 0}, {"key.left", mv, KEY_A, 0}, {"key.back", mv, KEY_S, 0}, {"key.right", mv, KEY_D, 0},
        {"key.jump", mv, KEY_SPACE, 0}, {"key.sneak", mv, KEY_LEFT_SHIFT, 0}, {"key.sprint", mv, KEY_LEFT_CONTROL, 0},
        {"key.attack", gp, -1, 0}, {"key.use", gp, -2, 0}, {"key.pickItem", gp, -3, 0},
        {"key.drop", inv, KEY_Q, 0}, {"key.inventory", inv, KEY_E, 0},
        {"key.hotbar.1", inv, KEY_ONE, 0}, {"key.hotbar.2", inv, KEY_TWO, 0}, {"key.hotbar.3", inv, KEY_THREE, 0},
        {"key.hotbar.4", inv, KEY_FOUR, 0}, {"key.hotbar.5", inv, KEY_FIVE, 0}, {"key.hotbar.6", inv, KEY_SIX, 0},
        {"key.hotbar.7", inv, KEY_SEVEN, 0}, {"key.hotbar.8", inv, KEY_EIGHT, 0}, {"key.hotbar.9", inv, KEY_NINE, 0},
        {"key.screenshot", misc, KEY_F2, 0}, {"key.togglePerspective", misc, KEY_F5, 0}, {"key.fullscreen", misc, KEY_F11, 0},
    };
    for (KeyBind& k : keys) k.code = k.def;
}

void Settings::load(const std::string& path) {
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        const size_t c = line.find(':');
        if (c == std::string::npos) continue;
        const std::string k = line.substr(0, c), v = line.substr(c + 1);
        const float n = static_cast<float>(std::atof(v.c_str()));
        const bool b = v == "true";
        if (k == "fov") fov = 70.0f + n * 40.0f;  // stored as (fov - 70) / 40
        else if (k == "renderDistance") renderDistance = static_cast<int>(n);
        else if (k == "gamma") gamma = n;
        else if (k == "guiScale") guiScale = static_cast<int>(n);
        else if (k == "maxFps") maxFps = static_cast<int>(n);
        else if (k == "enableVsync") vsync = b;
        else if (k == "bobView") viewBobbing = b;
        else if (k == "renderClouds") clouds = v != "\"false\"" && v != "false";
        else if (k == "fullscreen") fullscreen = b;
        else if (k == "fancyGraphics") fancyGraphics = b;
        else if (k == "ao") smoothLighting = v != "0";
        else if (k == "autoJump") autoJump = b;
        else if (k == "mouseSensitivity") sensitivity = n;
        else if (k == "soundCategory_master") soundVolume = n;
        else if (k == "invertYMouse") invertMouse = b;
        else if (k.rfind("key_", 0) == 0)
            for (KeyBind& kb : keys)
                if (k.substr(4) == kb.name) kb.code = keyCodeFromName(v);
    }
}

void Settings::save(const std::string& path) const {
    std::ofstream f(path);
    if (!f) return;
    f << "version:1976\n";
    f << "autoJump:" << (autoJump ? "true" : "false") << "\n";
    f << "invertYMouse:" << (invertMouse ? "true" : "false") << "\n";
    f << "mouseSensitivity:" << fmt(sensitivity) << "\n";
    f << "soundCategory_master:" << fmt(soundVolume) << "\n";
    f << "fov:" << fmt((fov - 70.0f) / 40.0f) << "\n";
    f << "gamma:" << fmt(gamma) << "\n";
    f << "renderDistance:" << renderDistance << "\n";
    f << "guiScale:" << guiScale << "\n";
    f << "bobView:" << (viewBobbing ? "true" : "false") << "\n";
    f << "maxFps:" << maxFps << "\n";
    f << "fancyGraphics:" << (fancyGraphics ? "true" : "false") << "\n";
    f << "ao:" << (smoothLighting ? 2 : 0) << "\n";
    f << "renderClouds:\"" << (clouds ? "true" : "false") << "\"\n";
    f << "enableVsync:" << (vsync ? "true" : "false") << "\n";
    f << "fullscreen:" << (fullscreen ? "true" : "false") << "\n";
    for (const KeyBind& k : keys) f << "key_" << k.name << ":" << keyCodeName(k.code) << "\n";
}

int Settings::key(const char* name) const {
    for (const KeyBind& k : keys)
        if (std::string(k.name) == name) return k.code;
    return 0;
}

bool Settings::down(const char* name) const {
    const int c = key(name);
    if (c < 0) return IsMouseButtonDown(c == -1 ? MOUSE_BUTTON_LEFT : c == -2 ? MOUSE_BUTTON_RIGHT : MOUSE_BUTTON_MIDDLE);
    return c > 0 && IsKeyDown(c);
}

bool Settings::pressed(const char* name) const {
    const int c = key(name);
    if (c < 0) return IsMouseButtonPressed(c == -1 ? MOUSE_BUTTON_LEFT : c == -2 ? MOUSE_BUTTON_RIGHT : MOUSE_BUTTON_MIDDLE);
    return c > 0 && IsKeyPressed(c);
}

}  // namespace mc::client
