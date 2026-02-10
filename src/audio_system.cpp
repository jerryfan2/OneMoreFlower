#include "audio_system.hpp"
#include <iostream>

AudioSystem audioSystem;

void AudioSystem::loadSound(const std::string& name, const std::string& filename) {
    Mix_Chunk* chunk = Mix_LoadWAV(audio_path(filename).c_str());
    if (chunk == nullptr) {
        std::cerr << "Failed to load sound " << name << ": " << Mix_GetError() << std::endl;
        return;
    }
    sounds[name] = chunk;
}

void AudioSystem::playSound(const std::string& name) {
    auto it = sounds.find(name);
    if (it != sounds.end()) {
        Mix_PlayChannel(-1, it->second, 0);
    }
}

void AudioSystem::cleanup() {
    for (auto& [name, chunk] : sounds) {
        Mix_FreeChunk(chunk);
    }
    sounds.clear();
}
