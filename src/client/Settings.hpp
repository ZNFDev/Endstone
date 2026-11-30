#pragma once
// GameSettings (options.txt in vanilla's "key:value" format) and KeyBinding (key_<name>:key.keyboard.w ...).
#include <string>
#include <vector>

namespace mc::client {

struct KeyBind {
    const char* name;      // "key.forward" (also the lang key)
    const char* category;  // "key.categories.movement"
    int def;               // default code: raylib KEY_*, or -1/-2/-3 for the left / right / middle mouse button
    int code;
};

struct Settings {
    float fov = 70.0f;
    int renderDistance = 8;
    float gamma = 0.0f;
    int guiScale = 0;        // 0 = auto
    int maxFps = 120;        // 260 = unlimited
    bool vsync = true, viewBobbing = true, clouds = true, fullscreen = false, fancyGraphics = true, smoothLighting = true;
    bool autoJump = false;
    float sensitivity = 0.5f;
    float soundVolume = 0.5f;
    bool invertMouse = false;
    int thirdPerson = 0;     // 0 first person, 1 back, 2 front (F5)
    std::vector<KeyBind> keys;

    Settings();
    void load(const std::string& path);
    void save(const std::string& path) const;
    int key(const char* name) const;
    bool down(const char* name) const;
    bool pressed(const char* name) const;
};

// "key.keyboard.w" <-> code
std::string keyCodeName(int code);
int keyCodeFromName(const std::string& name);
// What the controls screen shows ("W", "Left Shift", "Button 1")
std::string keyDisplayName(int code);

}  // namespace mc::client
