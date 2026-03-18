#include "audio_system.hpp"
#include <iostream>

AudioSystem audioSystem;

void AudioSystem::loadSoundAtPath(const std::string& name, const std::string& full_path) {
    Mix_Chunk* chunk = Mix_LoadWAV(full_path.c_str());
    if (chunk == nullptr) {
        std::cerr << "Failed to load sound " << name << ": " << Mix_GetError() << std::endl;
        return;
    }
    auto it = sounds.find(name);
    if (it != sounds.end()) {
        Mix_FreeChunk(it->second);
    }
    sounds[name] = chunk;
}

void AudioSystem::loadSound(const std::string& name, const std::string& filename) {
    loadSoundAtPath(name, audio_path(filename));
}

void AudioSystem::playSound(const std::string& name) {
    auto it = sounds.find(name);
    if (it != sounds.end()) {
        Mix_PlayChannel(-1, it->second, 0);
    }
}

void AudioSystem::loadMusic(const std::string& name, const std::string& filename) {
    Mix_Music* mus = Mix_LoadMUS(audio_path(filename).c_str());
    if (mus == nullptr) {
        std::cerr << "Failed to load music " << name << ": " << Mix_GetError() << std::endl;
        return;
    }
    auto it = music.find(name);
    if (it != music.end()) {
        Mix_FreeMusic(it->second);
    }
    music[name] = mus;
}

void AudioSystem::playMusic(const std::string& name, int loops) {
    auto it = music.find(name);
    if (it != music.end()) {
        if (Mix_PlayMusic(it->second, loops) == -1) {
            std::cerr << "Failed to play music " << name << ": " << Mix_GetError() << std::endl;
        } else {
            current_music = it->second;
        }
    }
}

void AudioSystem::setMusicVolume(int volume) {
    Mix_VolumeMusic(volume);
}

void AudioSystem::cleanup() {
    for (auto& [name, chunk] : sounds) {
        Mix_FreeChunk(chunk);
    }
    sounds.clear();
    for (auto& [name, mus] : music) {
        Mix_FreeMusic(mus);
    }
    music.clear();
}
