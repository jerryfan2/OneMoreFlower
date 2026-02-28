#pragma once

#include "common.hpp"
#include "tinyECS/components.hpp"
#include <string>
#include <vector>

struct EnemySpawnConfig {
    EnemyType type;
    int count;
    std::string spawn_zone_tag;
};

struct LevelConfig {
    int level_number;
    std::string display_name;
    std::string map_path;
    std::vector<EnemySpawnConfig> enemy_spawns;
    bool is_tutorial = false;
    bool completed = false;
};

class LevelManager {
public:
    void init();
    const LevelConfig& current_level() const;
    bool has_next_level() const;
    void advance_level();
    void set_level(int index);
    int current_index() const;
    int total_levels() const;
    const std::vector<LevelConfig>& all_levels() const;
    void mark_level_completed(int index);
    bool is_level_unlocked(int index) const;

private:
    std::vector<LevelConfig> levels;
    int active_index = 0;
};
