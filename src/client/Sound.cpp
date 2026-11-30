// Procedural sound effects for the survival loop (no audio files ship with the resource pack).
#include "client/Sound.hpp"

#include <cmath>
#include <functional>
#include <cstdlib>
#include <map>
#include <random>

#include <raylib.h>

namespace mc::client::sound {

namespace {

constexpr int kRate = 22050;
std::map<std::string, Sound> g_sounds;
bool g_ready = false;
float g_volume = 0.5f;

Wave makeWave(float seconds, const std::function<float(float, std::mt19937&)>& gen) {
    Wave w{};
    w.sampleRate = kRate;
    w.frameCount = static_cast<unsigned int>(seconds * kRate);
    w.channels = 1;
    w.sampleSize = 16;
    w.data = std::malloc(static_cast<size_t>(w.frameCount) * 2);
    auto* p = static_cast<int16_t*>(w.data);
    std::mt19937 rng(12345);
    for (unsigned int i = 0; i < w.frameCount; ++i) {
        const float t = static_cast<float>(i) / kRate;
        const float v = std::max(-1.0f, std::min(1.0f, gen(t, rng)));
        p[i] = static_cast<int16_t>(v * 30000.0f);
    }
    return w;
}

void add(const std::string& name, float seconds, const std::function<float(float, std::mt19937&)>& gen) {
    if (!g_ready) return;
    Wave w = makeWave(seconds, gen);
    g_sounds[name] = LoadSoundFromWave(w);
    MemFree(w.data);
}

float noise(std::mt19937& rng) { return static_cast<float>(rng()) / static_cast<float>(rng.max()) * 2.0f - 1.0f; }

}  // namespace

void init() {
#if defined(__ANDROID__)
    // AAudio's callback thread races process teardown on Android/Termux; keep the game stable and silent there.
    return;
#endif
    if (g_ready) return;
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return;
    g_ready = true;
    // block break / place: filtered noise bursts
    add("break", 0.18f, [](float t, std::mt19937& r) { return noise(r) * std::exp(-t * 22.0f) * 0.8f; });
    add("place", 0.07f, [](float t, std::mt19937& r) { return noise(r) * std::exp(-t * 55.0f) * 0.6f; });
    add("step", 0.05f, [](float t, std::mt19937& r) { return noise(r) * std::exp(-t * 70.0f) * 0.35f; });
    add("hit", 0.12f, [](float t, std::mt19937& r) { return (noise(r) * 0.7f + std::sin(t * 220.0f) * 0.3f) * std::exp(-t * 28.0f); });
    add("hurt", 0.22f, [](float t, std::mt19937& r) {
        (void)r;
        return std::sin(2.0f * 3.14159265f * (320.0f - t * 700.0f) * t) * std::exp(-t * 9.0f) * 0.7f;
    });
    add("eat", 0.28f, [](float t, std::mt19937& r) {
        const float env = (t < 0.12f || (t > 0.16f && t < 0.26f)) ? 1.0f : 0.0f;
        return noise(r) * env * 0.5f;
    });
    add("bow", 0.18f, [](float t, std::mt19937& r) { return noise(r) * std::exp(-t * 12.0f) * (0.3f + t * 3.0f); });
    add("explode", 0.55f, [](float t, std::mt19937& r) { return noise(r) * std::exp(-t * 6.0f) * 0.9f; });
    add("splash", 0.25f, [](float t, std::mt19937& r) { return noise(r) * std::exp(-t * 14.0f) * 0.6f; });
    add("click", 0.04f, [](float t, std::mt19937& r) { (void)r; return std::sin(t * 900.0f) * std::exp(-t * 90.0f) * 0.4f; });
    add("level", 0.5f, [](float t, std::mt19937& r) {
        (void)r;
        const int n = static_cast<int>(t * 8.0f) % 4;
        const float f[] = {523.25f, 659.25f, 783.99f, 1046.5f};
        return std::sin(2.0f * 3.14159265f * f[n] * t) * std::exp(-t * 3.0f) * 0.35f;
    });
}

void shutdown() {
    for (auto& [name, s] : g_sounds) UnloadSound(s);
    g_sounds.clear();
    // Do not CloseAudioDevice(): on Android/AAudio the callback thread can still be inside the device when the
    // process tears down, which trips a destroyed-mutex abort. The OS reclaims it at exit.
    g_ready = false;
}

void setMasterVolume(float v) { g_volume = std::max(0.0f, std::min(1.0f, v)); }

void play(const std::string& name, float volume, float pitch) {
    if (!g_ready || g_volume <= 0.0f) return;
    auto it = g_sounds.find(name);
    if (it == g_sounds.end()) return;
    SetSoundVolume(it->second, std::max(0.0f, std::min(1.0f, volume * g_volume)));
    SetSoundPitch(it->second, std::max(0.5f, std::min(2.0f, pitch)));
    PlaySound(it->second);
}

}  // namespace mc::client::sound
