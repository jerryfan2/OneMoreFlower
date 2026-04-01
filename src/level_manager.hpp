#pragma once

#include "common.hpp"
#include "tinyECS/components.hpp"
#include <string>
#include <vector>

struct EnemySpawnConfig {
    EnemyType type;
    int min_count;
    int max_count;
    std::string spawn_zone_tag;
};

enum class BiomePostProcessStyle {
    NONE = 0,
    FOREST = 1,
    WINTER = 2,
    CAVE = 3,
};

struct BiomeLevelConfig {
    std::string id;
    std::string display_name;
    std::string map_path;
    std::vector<EnemySpawnConfig> enemy_spawns;
};

struct BiomeConfig {
    std::string id;
    int level_number;
    std::string display_name;
    std::string unlock_prerequisite_biome_id;
    std::string map_path;
    std::vector<EnemySpawnConfig> enemy_spawns;
    std::vector<BiomeLevelConfig> levels;
    bool is_tutorial = false;
    bool is_crossroad = false;
    std::string crossroad_entrance_name;
    bool completed = false;
    BiomePostProcessStyle post_process_style = BiomePostProcessStyle::NONE;

    bool uses_biome_levels() const { return !levels.empty(); }
};

class LevelManager {
public:
    void init();
    const BiomeConfig& current_biome() const;
    bool has_next_biome() const;
    void advance_biome();
    void set_biome(int index);
    int current_biome_index() const;
    int total_biomes() const;
    const std::vector<BiomeConfig>& all_biomes() const;
    void mark_biome_completed(int index);
    void set_biome_completed(int index, bool completed);
    bool is_biome_unlocked(int index) const;
    bool is_biome_unlocked(const std::string& biome_id) const;
    int crossroad_biome_index() const;
    int tutorial_biome_index() const;
    int biome_index_for_entrance(const std::string& entrance_name) const;
    const BiomeLevelConfig* current_biome_level() const;
    const std::string& current_map_id() const;
    const std::string& current_map_path() const;
    const std::string& current_map_display_name() const;
    const std::vector<EnemySpawnConfig>& current_enemy_spawns() const;
    bool has_biome_level(const std::string& biome_level_id) const;
    bool set_current_biome_level(const std::string& biome_level_id);
    bool set_current_map_id(const std::string& map_id);
    const BiomeConfig* find_biome(const std::string& biome_id) const;
    const BiomeConfig* biome_for_map_id(const std::string& map_id) const;
    std::string display_name_for_map_id(const std::string& map_id) const;

private:
    std::vector<BiomeConfig> biomes;
    int active_biome_index = 0;
    int active_level_index = -1;
};
