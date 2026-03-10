#include "level_manager.hpp"

void LevelManager::init() {
    levels.clear();
    active_index = 0;

    LevelConfig crossroad;
    crossroad.id = "crossroad";
    crossroad.level_number = -1;
    crossroad.display_name = "Crossroad";
    crossroad.map_path = maps_path("cross_road.tmj");
    crossroad.is_crossroad = true;
    crossroad.completed = true;
    levels.push_back(crossroad);

    LevelConfig tutorial;
    tutorial.id = "tutorial";
    tutorial.level_number = 0;
    tutorial.display_name = "Tutorial";
    tutorial.map_path = maps_path("m1_sample.tmj");
    tutorial.is_tutorial = true;
    tutorial.crossroad_entrance_name = "area_1_entrance";
    tutorial.crossroad_fence_name = "area_1_fence";
    tutorial.enemy_spawns.push_back({EnemyType::BOAR, 1, ""});
    tutorial.completed = false;
    levels.push_back(tutorial);

    LevelConfig level1;
    level1.id = "level_1";
    level1.level_number = 1;
    level1.display_name = "Level 1";
    level1.map_path = maps_path("m1_sample.tmj");
    level1.crossroad_entrance_name = "area_2_entrance";
    level1.crossroad_fence_name = "area_2_fence";
    level1.enemy_spawns.push_back({EnemyType::BOAR, 3, ""});
    level1.enemy_spawns.push_back({EnemyType::HARE, 2, ""});
    level1.completed = false;
    levels.push_back(level1);

    LevelConfig level2;
    level2.id = "level_2";
    level2.level_number = 2;
    level2.display_name = "Level 2";
    level2.map_path = maps_path("map2.tmj");
    level2.crossroad_entrance_name = "area_3_entrance";
    level2.crossroad_fence_name = "area_3_fence";
    level2.enemy_spawns.push_back({EnemyType::BOAR, 4, ""});
    level2.enemy_spawns.push_back({EnemyType::HARE, 3, ""});
    level2.completed = false;
    levels.push_back(level2);

    LevelConfig level3;
    level3.id = "level_3";
    level3.level_number = 3;
	level3.display_name = "Level 3";
	level3.map_path = maps_path("map3_mama_boar.tmj");
    level3.crossroad_entrance_name = "area_4_entrance";
    level3.crossroad_fence_name = "area_4_fence";
    level3.enemy_spawns.push_back({EnemyType::BOAR, 1, "spawn_zone_1"});
    level3.enemy_spawns.push_back({EnemyType::BOAR, 1, "spawn_zone_2"});
    level3.enemy_spawns.push_back({EnemyType::BOAR, 1, "spawn_zone_3"});
    level3.enemy_spawns.push_back({EnemyType::BOAR, 1, "spawn_zone_4"});
    level3.enemy_spawns.push_back({EnemyType::BOAR, 1, "spawn_zone_5"});
    level3.enemy_spawns.push_back({EnemyType::BOAR, 1, "spawn_zone_6"});
    level3.enemy_spawns.push_back({EnemyType::BOAR, 1, "spawn_zone_7"});
    level3.enemy_spawns.push_back({EnemyType::BOAR, 2, "spawn_zone_8"});
    level3.enemy_spawns.push_back({EnemyType::BOAR, 2, "spawn_zone_9"});
	level3.enemy_spawns.push_back({EnemyType::MAMA_BOAR, 1, "mama_boar"});
	level3.enemy_spawns.push_back({EnemyType::HARE, 5, "spawn_zone_5"});
    level3.completed = false;
    levels.push_back(level3);
}

const LevelConfig& LevelManager::current_level() const {
    return levels[active_index];
}

bool LevelManager::has_next_level() const {
    return active_index + 1 < (int)levels.size();
}

void LevelManager::advance_level() {
    if (has_next_level()) {
        ++active_index;
    }
}

void LevelManager::set_level(int index) {
    if (index >= 0 && index < (int)levels.size()) {
        active_index = index;
    }
}

int LevelManager::current_index() const {
    return active_index;
}

int LevelManager::total_levels() const {
    return (int)levels.size();
}

const std::vector<LevelConfig>& LevelManager::all_levels() const {
    return levels;
}

void LevelManager::mark_level_completed(int index) {
    if (index >= 0 && index < (int)levels.size()) {
        levels[index].completed = true;
    }
}

void LevelManager::set_level_completed(int index, bool completed) {
    if (index >= 0 && index < (int)levels.size()) {
        levels[index].completed = completed;
    }
}

bool LevelManager::is_level_unlocked(int index) const {
    if (index <= 1) return true;
    return levels[index - 1].completed;
}

int LevelManager::crossroad_index() const {
    return 0;
}

int LevelManager::area_index_for_entrance(const std::string& entrance_name) const {
    for (int i = 0; i < (int)levels.size(); ++i) {
        if (levels[i].crossroad_entrance_name == entrance_name) {
            return i;
        }
    }
    return -1;
}
