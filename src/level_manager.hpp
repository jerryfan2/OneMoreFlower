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
    std::string id;
    int level_number;
    std::string display_name;
    std::string map_path;
    std::vector<EnemySpawnConfig> enemy_spawns;
    bool is_tutorial = false;
    bool is_crossroad = false;
    std::string crossroad_entrance_name;
    std::string crossroad_fence_name;
    std::string revisit_spawn_name = "portal";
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
    void set_level_completed(int index, bool completed);
    bool is_level_unlocked(int index) const;
    int crossroad_index() const;
    int area_index_for_entrance(const std::string& entrance_name) const;

private:
    std::vector<LevelConfig> levels;
    int active_index = 0;
};
