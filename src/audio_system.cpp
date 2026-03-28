#include "audio_system.hpp"
#include <cmath>
#include <iostream>

AudioSystem audioSystem;

namespace {
struct PitchRange {
    float min = 1.f;
    float max = 1.f;
};

bool get_random_pitch_range(const std::string& name, PitchRange& out_range) {
    if (name == "boomerang") {
        out_range = {1.02f, 1.14f};
        return true;
    }

    if (name == "arrow" || name == "hit" || name == "pigdeath" ||
        name == "playerdamage" || name == "roll" || name == "whoosh" ||
        name == "block" || name == "crit_strike") {
        out_range = {0.9f, 1.1f};
        return true;
    }
    return false;
}

Mix_Chunk* create_pitch_variant(Mix_Chunk* source, float pitch_factor) {
    if (source == nullptr || pitch_factor <= 0.f) {
        return nullptr;
    }

    int mixer_frequency = 0;
    Uint16 mixer_format = 0;
    int mixer_channels = 0;
    if (Mix_QuerySpec(&mixer_frequency, &mixer_format, &mixer_channels) == 0) {
        return nullptr;
    }

    const int source_frequency =
        std::max(1000, (int)std::lround(mixer_frequency * pitch_factor));

    SDL_AudioCVT cvt;
    if (SDL_BuildAudioCVT(&cvt, mixer_format, (Uint8)mixer_channels,
                          source_frequency, mixer_format,
                          (Uint8)mixer_channels, mixer_frequency) < 0) {
        return nullptr;
    }

    Uint8* converted_buffer =
        (Uint8*)SDL_malloc(source->alen * std::max(1, cvt.len_mult));
    if (converted_buffer == nullptr) {
        return nullptr;
    }

    SDL_memcpy(converted_buffer, source->abuf, source->alen);
    cvt.buf = converted_buffer;
    cvt.len = source->alen;

    if (SDL_ConvertAudio(&cvt) < 0) {
        SDL_free(converted_buffer);
        return nullptr;
    }

    Mix_Chunk* variant = (Mix_Chunk*)SDL_malloc(sizeof(Mix_Chunk));
    if (variant == nullptr) {
        SDL_free(converted_buffer);
        return nullptr;
    }

    variant->allocated = 1;
    variant->abuf = converted_buffer;
    variant->alen = cvt.len_cvt;
    variant->volume = source->volume;
    return variant;
}
}

void AudioSystem::loadSoundAtPath(const std::string& name, const std::string& full_path) {
    Mix_Chunk* chunk = Mix_LoadWAV(full_path.c_str());
    if (chunk == nullptr) {
        std::cerr << "Failed to load sound " << name << ": " << Mix_GetError() << std::endl;
        return;
    }

    auto variants_it = pitch_variants.find(name);
    if (variants_it != pitch_variants.end()) {
        for (Mix_Chunk* variant : variants_it->second) {
            Mix_FreeChunk(variant);
        }
        pitch_variants.erase(variants_it);
    }

    auto it = sounds.find(name);
    if (it != sounds.end()) {
        Mix_FreeChunk(it->second);
    }
    sounds[name] = chunk;

    PitchRange pitch_range;
    if (get_random_pitch_range(name, pitch_range)) {
        constexpr int pitch_variant_count = 7;
        std::vector<Mix_Chunk*> variants;
        variants.reserve(pitch_variant_count);
        for (int i = 0; i < pitch_variant_count; ++i) {
            const float t = pitch_variant_count == 1
                                ? 0.f
                                : (float)i / (float)(pitch_variant_count - 1);
            const float pitch_factor =
                pitch_range.min + (pitch_range.max - pitch_range.min) * t;
            Mix_Chunk* variant = create_pitch_variant(chunk, pitch_factor);
            if (variant != nullptr) {
                variants.push_back(variant);
            }
        }
        if (!variants.empty()) {
            pitch_variants[name] = std::move(variants);
        }
    }
}

void AudioSystem::loadSound(const std::string& name, const std::string& filename) {
    loadSoundAtPath(name, audio_path(filename));
}

void AudioSystem::playSound(const std::string& name) {
    auto it = sounds.find(name);
    if (it != sounds.end()) {
        Mix_Chunk* chunk = it->second;
        auto variants_it = pitch_variants.find(name);
        if (variants_it != pitch_variants.end() && !variants_it->second.empty()) {
            std::uniform_int_distribution<size_t> pick_variant(
                0, variants_it->second.size());
            const size_t choice = pick_variant(rng);
            if (choice > 0) {
                chunk = variants_it->second[choice - 1];
            }
        }
        Mix_PlayChannel(-1, chunk, 0);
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
        if (current_music == it->second && Mix_PlayingMusic() != 0) {
            return;
        }
        if (Mix_PlayMusic(it->second, loops) == -1) {
            std::cerr << "Failed to play music " << name << ": " << Mix_GetError() << std::endl;
        } else {
            current_music = it->second;
        }
    }
}

void AudioSystem::stopMusic() {
    Mix_HaltMusic();
    current_music = nullptr;
}

void AudioSystem::setMusicVolume(int volume) {
    Mix_VolumeMusic(volume);
}

void AudioSystem::cleanup() {
    for (auto& [name, variants] : pitch_variants) {
        for (Mix_Chunk* variant : variants) {
            Mix_FreeChunk(variant);
        }
    }
    pitch_variants.clear();

    for (auto& [name, chunk] : sounds) {
        Mix_FreeChunk(chunk);
    }
    sounds.clear();
    for (auto& [name, mus] : music) {
        Mix_FreeMusic(mus);
    }
    music.clear();
}
