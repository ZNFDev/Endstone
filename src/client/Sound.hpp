#pragma once
// Procedural sound effects. The resource pack has sounds.json but no audio files, so the waveforms are generated
// once at start-up and played through raylib's audio device. Everything no-ops when no audio device is available.
#include <string>

namespace mc::client::sound {

void init();
void shutdown();
void setMasterVolume(float v);
// `pitch` is a multiplier (1 = normal). Unknown names are ignored.
void play(const std::string& name, float volume = 1.0f, float pitch = 1.0f);

}  // namespace mc::client::sound
