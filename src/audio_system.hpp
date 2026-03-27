#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include <random>
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_mixer.h>
#include "common.hpp"

class AudioSystem {
public:
    void loadSound(const std::string& name, const std::string& filename);
    void loadSoundAtPath(const std::string& name, const std::string& full_path);
    void playSound(const std::string& name);
    void loadMusic(const std::string& name, const std::string& filename);
    void playMusic(const std::string& name, int loops = -1);
    void stopMusic();
    void setMusicVolume(int volume);
    void cleanup();
private:
    std::unordered_map<std::string, std::vector<Mix_Chunk*>> pitch_variants;
    std::unordered_map<std::string, Mix_Chunk*> sounds;
    std::unordered_map<std::string, Mix_Music*> music;
    Mix_Music* current_music = nullptr;
    std::mt19937 rng{std::random_device{}()};
};

extern AudioSystem audioSystem;
