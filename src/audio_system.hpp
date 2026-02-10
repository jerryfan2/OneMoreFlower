#pragma once
#include <string>
#include <unordered_map>
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_mixer.h>
#include "common.hpp"

class AudioSystem {
public:
    void loadSound(const std::string& name, const std::string& filename);
    void playSound(const std::string& name);
    void cleanup();
private:
    std::unordered_map<std::string, Mix_Chunk*> sounds;
};

extern AudioSystem audioSystem;
