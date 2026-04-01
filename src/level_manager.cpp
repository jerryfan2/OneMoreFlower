#include "level_manager.hpp"

void LevelManager::init() {
    biomes.clear();
    active_biome_index = 0;
    active_level_index = -1;

    BiomeConfig crossroad;
    crossroad.id = "crossroad";
    crossroad.level_number = -1;
    crossroad.display_name = "Town";
    crossroad.is_crossroad = true;
    crossroad.completed = true;

    BiomeLevelConfig crossroad_town;
    crossroad_town.id = "town";
    crossroad_town.display_name = "Town";
    crossroad_town.map_path = maps_path("town.tmj");
    crossroad.levels.push_back(crossroad_town);

    BiomeLevelConfig crossroad_square;
    crossroad_square.id = "cross_road";
    crossroad_square.display_name = "Cross Road";
    crossroad_square.map_path = maps_path("cross_road.tmj");
    crossroad.levels.push_back(crossroad_square);

    biomes.push_back(crossroad);

    BiomeConfig tutorial;
    tutorial.id = "tutorial";
    tutorial.level_number = 0;
    tutorial.display_name = "Tutorial";
    tutorial.is_tutorial = true;
    tutorial.completed = false;

    BiomeLevelConfig tutorial_house;
    tutorial_house.id = "house";
    tutorial_house.display_name = "House";
    tutorial_house.map_path = maps_path("house.tmj");
    tutorial.levels.push_back(tutorial_house);

    BiomeLevelConfig tutorial_map_intro;
    tutorial_map_intro.id = "tutorialmap";
    tutorial_map_intro.display_name = "Tutorial";
    tutorial_map_intro.map_path = maps_path("tutorialmap.tmj");
    tutorial.levels.push_back(tutorial_map_intro);

    BiomeLevelConfig tutorial_map_0;
    tutorial_map_0.id = "tutorialmap0";
    tutorial_map_0.display_name = "Tutorial 0";
    tutorial_map_0.map_path = maps_path("tutorialmap0.tmj");
    tutorial.levels.push_back(tutorial_map_0);

    BiomeLevelConfig tutorial_map_1;
    tutorial_map_1.id = "tutorialmap1";
    tutorial_map_1.display_name = "Tutorial 1";
    tutorial_map_1.map_path = maps_path("tutorialmap1.tmj");
    tutorial_map_1.enemy_spawns.push_back({EnemyType::BOAR, 1, 1, "spawn_boar"});
    tutorial.levels.push_back(tutorial_map_1);

    BiomeLevelConfig tutorial_map_2;
    tutorial_map_2.id = "tutorialmap2";
    tutorial_map_2.display_name = "Tutorial 2";
    tutorial_map_2.map_path = maps_path("tutorialmap2.tmj");
    tutorial_map_2.enemy_spawns.push_back({EnemyType::BOAR, 1, 1, "spawn_boar"});
    tutorial.levels.push_back(tutorial_map_2);

    BiomeLevelConfig tutorial_map_3;
    tutorial_map_3.id = "tutorialmap3";
    tutorial_map_3.display_name = "Tutorial 3";
    tutorial_map_3.map_path = maps_path("tutorialmap3.tmj");
    tutorial_map_3.enemy_spawns.push_back({EnemyType::BOAR, 1, 1, "spawn_boar"});
    tutorial_map_3.enemy_spawns.push_back({EnemyType::FOX, 1, 1, "spawn_fox"});
    tutorial.levels.push_back(tutorial_map_3);

    BiomeLevelConfig tutorial_map_4;
    tutorial_map_4.id = "tutorialmap4";
    tutorial_map_4.display_name = "Tutorial 4";
    tutorial_map_4.map_path = maps_path("tutorialmap4.tmj");
    tutorial_map_4.enemy_spawns.push_back(
        {EnemyType::MAMA_BOAR, 1, 1, "spawn_mama_boar"});
    tutorial_map_4.enemy_spawns.push_back({EnemyType::BOAR, 1, 1, "spawn_boar"});
    tutorial_map_4.enemy_spawns.push_back({EnemyType::FOX, 1, 1, "spawn_fox"});
    tutorial.levels.push_back(tutorial_map_4);

    biomes.push_back(tutorial);

    BiomeConfig forest;
    forest.id = "forest";
    forest.level_number = 1;
    forest.display_name = "Forest";
    forest.unlock_prerequisite_biome_id.clear();
    forest.crossroad_entrance_name = "area_2_entrance";
    forest.completed = false;
    forest.post_process_style = BiomePostProcessStyle::FOREST;

    // removed
    // BiomeLevelConfig forest_map_1;
    // forest_map_1.id = "forest_map_1";
    // forest_map_1.display_name = "Forest 1";
    // forest_map_1.map_path = maps_path("forest_map_1.tmj");
    // forest_map_1.enemy_spawns.push_back({EnemyType::BOAR, 1, 1, "spawn_zone_1"});
    // forest_map_1.enemy_spawns.push_back({EnemyType::FOX, 2, 3, "spawn_zone_1"});
    // forest_map_1.enemy_spawns.push_back({EnemyType::PLANT1, 2, 4, "spawn_zone_2"});
    // forest_map_1.enemy_spawns.push_back({EnemyType::PLANT2, 2, 5, "spawn_zone_3"});
    // forest_map_1.enemy_spawns.push_back({EnemyType::PLANT2, 2, 3, "spawn_zone_4"});
    // forest_map_1.enemy_spawns.push_back({EnemyType::PLANT3, 2, 5, "spawn_zone_5"});
    // forest.levels.push_back(forest_map_1);

    BiomeLevelConfig forest_map_1;
    forest_map_1.id = "forest_map_1";
    forest_map_1.display_name = "Forest 1";
    forest_map_1.map_path = maps_path("forest_map_1.tmj");
    forest_map_1.enemy_spawns.push_back({EnemyType::PLANT1, 2, 3, "spawn_zone_1"});
    forest_map_1.enemy_spawns.push_back({EnemyType::PLANT2, 2, 3, "spawn_zone_2"});
    forest_map_1.enemy_spawns.push_back({EnemyType::PLANT3, 2, 3, "spawn_zone_3"});
    forest_map_1.enemy_spawns.push_back({EnemyType::ORC1, 2, 3, "spawn_zone_4"});
    forest_map_1.enemy_spawns.push_back({EnemyType::ORC3, 2, 3, "spawn_zone_5"});
    forest.levels.push_back(forest_map_1);

    BiomeLevelConfig forest_map_boss;
    forest_map_boss.id = "forest_map_boss";
    forest_map_boss.display_name = "Forest Boss";
    forest_map_boss.map_path = maps_path("forest_map_boss.tmj");
    forest_map_boss.enemy_spawns.push_back({EnemyType::PLANT3, 2, 4, "spawn_zone_1"});
    forest_map_boss.enemy_spawns.push_back({EnemyType::ORC2, 2, 4, "spawn_zone_2"});
    forest_map_boss.enemy_spawns.push_back({EnemyType::ORC3, 2, 4, "spawn_zone_3"});
    forest_map_boss.enemy_spawns.push_back({EnemyType::TREEENT3, 1, 1, "spawn_zone_4"});
    forest.levels.push_back(forest_map_boss);

    biomes.push_back(forest);

    BiomeConfig winter;
    winter.id = "winter";
    winter.level_number = 3;
    winter.display_name = "Winter";
    winter.unlock_prerequisite_biome_id = "cave";
    winter.crossroad_entrance_name = "area_1_entrance";
    winter.completed = false;
    winter.post_process_style = BiomePostProcessStyle::WINTER;

    BiomeLevelConfig winter_map_1;
    winter_map_1.id = "winter_map_1";
    winter_map_1.display_name = "Winter 1";
    winter_map_1.map_path = maps_path("winter_map_1.tmj");
    winter_map_1.enemy_spawns.push_back({EnemyType::SLIME1, 1, 2, "spawn_zone_1"});
    winter_map_1.enemy_spawns.push_back({EnemyType::SLIME2, 1, 2, "spawn_zone_1"});
    winter_map_1.enemy_spawns.push_back({EnemyType::SLIME3, 3, 4, "spawn_zone_2"});
    winter_map_1.enemy_spawns.push_back({EnemyType::GOLEM1, 1, 2, "spawn_zone_3"});
    winter_map_1.enemy_spawns.push_back({EnemyType::GOLEM1, 1, 1, "spawn_zone_4"});
    winter_map_1.enemy_spawns.push_back({EnemyType::SLIME3, 1, 1, "spawn_zone_4"});
    winter_map_1.enemy_spawns.push_back({EnemyType::GOLEM1, 1, 1, "spawn_zone_5"});
    winter_map_1.enemy_spawns.push_back({EnemyType::SLIME2, 1, 3, "spawn_zone_5"});
    winter_map_1.enemy_spawns.push_back({EnemyType::GOLEM1, 1, 2, "spawn_zone_6"});
    winter_map_1.enemy_spawns.push_back({EnemyType::SLIME2, 1, 3, "spawn_zone_6"});
    winter_map_1.enemy_spawns.push_back({EnemyType::SLIME3, 1, 3, "spawn_zone_6"});
    winter_map_1.enemy_spawns.push_back({EnemyType::GOLEM1, 1, 1, "spawn_zone_7"});
    winter.levels.push_back(winter_map_1);

    BiomeLevelConfig winter_map_2;
    winter_map_2.id = "winter_map_2";
    winter_map_2.display_name = "Winter 2";
    winter_map_2.map_path = maps_path("winter_map_2.tmj");
    winter_map_2.enemy_spawns.push_back({EnemyType::GOLEM2, 1, 2, "spawn_zone_1"});
    winter_map_2.enemy_spawns.push_back({EnemyType::SLIME3, 2, 4, "spawn_zone_1"});
    winter_map_2.enemy_spawns.push_back({EnemyType::GOLEM1, 1, 1, "spawn_zone_1"});

    winter_map_2.enemy_spawns.push_back({EnemyType::GOLEM2, 2, 2, "spawn_zone_2"});
    winter_map_2.enemy_spawns.push_back({EnemyType::GOLEM1, 1, 2, "spawn_zone_2"});

    winter_map_2.enemy_spawns.push_back({EnemyType::SLIME3, 3, 4, "spawn_zone_3"});
    winter_map_2.enemy_spawns.push_back({EnemyType::GOLEM1, 1, 1, "spawn_zone_3"});
    winter_map_2.enemy_spawns.push_back({EnemyType::SLIME2, 3, 3, "spawn_zone_3"});

    winter_map_2.enemy_spawns.push_back({EnemyType::GOLEM3, 1, 2, "spawn_zone_5"});
    winter_map_2.enemy_spawns.push_back({EnemyType::SLIME2, 1, 3, "spawn_zone_5"});

    winter_map_2.enemy_spawns.push_back({EnemyType::SLIME3, 2, 3, "spawn_zone_6"});
    winter_map_2.enemy_spawns.push_back({EnemyType::GOLEM3, 1, 1, "spawn_zone_7"});
    winter.levels.push_back(winter_map_2);

    BiomeLevelConfig winter_map_boss;
    winter_map_boss.id = "winter_map_boss";
    winter_map_boss.display_name = "Winter Boss";
    winter_map_boss.map_path = maps_path("wintermapboss.tmj");
    winter_map_boss.enemy_spawns.push_back({EnemyType::GOLEM3, 1, 2, "spawn_zone_2"});
    winter_map_boss.enemy_spawns.push_back({EnemyType::SLIME3, 3, 3, "spawn_zone_3"});
    winter_map_boss.enemy_spawns.push_back({EnemyType::GOLEM1, 1, 1, "spawn_zone_3"});
    winter_map_boss.enemy_spawns.push_back({EnemyType::SLIME2, 3, 3, "spawn_zone_4"});
    winter_map_boss.enemy_spawns.push_back({EnemyType::GOLEM1, 1, 1, "spawn_zone_4"});
    winter_map_boss.enemy_spawns.push_back({EnemyType::SNOW_GOLEM, 1, 1, "spawn_zone_1"});
    winter.levels.push_back(winter_map_boss);

    biomes.push_back(winter);

    BiomeConfig cave;
    cave.id = "cave";
    cave.level_number = 2;
    cave.display_name = "Cave";
    cave.unlock_prerequisite_biome_id = "forest";
    cave.crossroad_entrance_name = "area_3_entrance";
    cave.completed = false;
    cave.post_process_style = BiomePostProcessStyle::CAVE;

    BiomeLevelConfig cave_map_1;
    cave_map_1.id = "cave_map_1";
    cave_map_1.display_name = "Cave 1";
    cave_map_1.map_path = maps_path("cave_map_1.tmj");
    cave_map_1.enemy_spawns.push_back({EnemyType::DEMON1, 1, 1, "spawn_zone_1"});
    cave_map_1.enemy_spawns.push_back({EnemyType::BEHOLDER1, 1, 1, "spawn_zone_1"});
    cave_map_1.enemy_spawns.push_back({EnemyType::DEMON1, 1, 1, "spawn_zone_3"});
    cave_map_1.enemy_spawns.push_back({EnemyType::BEHOLDER1, 1, 2, "spawn_zone_3"});
    cave_map_1.enemy_spawns.push_back({EnemyType::BAT, 5, 8, "spawn_zone_3"});
    cave_map_1.enemy_spawns.push_back({EnemyType::DEMON1, 1, 2, "spawn_zone_4"});
    cave.levels.push_back(cave_map_1);

    BiomeLevelConfig cave_map_boss;
    cave_map_boss.id = "cave_map_boss";
    cave_map_boss.display_name = "Cave Boss";
    cave_map_boss.map_path = maps_path("cave_map_boss.tmj");
    cave_map_boss.enemy_spawns.push_back({EnemyType::DEMON1, 2, 3, "spawn_zone_2"});
    cave_map_boss.enemy_spawns.push_back({EnemyType::BAT, 5, 7, "spawn_zone_3"});
    cave_map_boss.enemy_spawns.push_back({EnemyType::BAT, 5, 7, "spawn_zone_2"});
    cave_map_boss.enemy_spawns.push_back({EnemyType::BEHOLDER1, 2, 3, "spawn_zone_3"});
    cave_map_boss.enemy_spawns.push_back({ EnemyType::DEMON_BOSS, 1, 1, "spawn_zone_1" });
    cave.levels.push_back(cave_map_boss);

    biomes.push_back(cave);
}

const BiomeConfig& LevelManager::current_biome() const {
    return biomes[active_biome_index];
}

bool LevelManager::has_next_biome() const {
    return active_biome_index + 1 < (int)biomes.size();
}

void LevelManager::advance_biome() {
    if (has_next_biome()) {
        ++active_biome_index;
    }
}

void LevelManager::set_biome(int index) {
    if (index >= 0 && index < (int)biomes.size()) {
        active_biome_index = index;
        active_level_index = biomes[index].uses_biome_levels() ? 0 : -1;
    }
}

int LevelManager::current_biome_index() const {
    return active_biome_index;
}

int LevelManager::total_biomes() const {
    return (int)biomes.size();
}

const std::vector<BiomeConfig>& LevelManager::all_biomes() const {
    return biomes;
}

void LevelManager::mark_biome_completed(int index) {
    if (index >= 0 && index < (int)biomes.size()) {
        biomes[index].completed = true;
    }
}

void LevelManager::set_biome_completed(int index, bool completed) {
    if (index >= 0 && index < (int)biomes.size()) {
        biomes[index].completed = completed;
    }
}

bool LevelManager::is_biome_unlocked(int index) const {
    if (index < 0 || index >= (int)biomes.size()) {
        return false;
    }

    const BiomeConfig& biome = biomes[index];
    if (biome.unlock_prerequisite_biome_id.empty()) {
        return true;
    }

    const BiomeConfig* prerequisite =
        find_biome(biome.unlock_prerequisite_biome_id);
    return prerequisite != nullptr && prerequisite->completed;
}

bool LevelManager::is_biome_unlocked(const std::string& biome_id) const {
    for (int i = 0; i < (int)biomes.size(); ++i) {
        if (biomes[i].id == biome_id) {
            return is_biome_unlocked(i);
        }
    }
    return false;
}

int LevelManager::crossroad_biome_index() const {
    return 0;
}

int LevelManager::tutorial_biome_index() const {
    for (int i = 0; i < (int)biomes.size(); ++i) {
        if (biomes[i].is_tutorial) {
            return i;
        }
    }
    return -1;
}

int LevelManager::biome_index_for_entrance(const std::string& entrance_name) const {
    for (int i = 0; i < (int)biomes.size(); ++i) {
        if (biomes[i].crossroad_entrance_name == entrance_name) {
            return i;
        }
    }
    return -1;
}

const BiomeConfig* LevelManager::find_biome(const std::string& biome_id) const {
    for (const BiomeConfig& biome : biomes) {
        if (biome.id == biome_id) {
            return &biome;
        }
    }
    return nullptr;
}

const BiomeLevelConfig* LevelManager::current_biome_level() const {
    const BiomeConfig& biome = current_biome();
    if (!biome.uses_biome_levels()) {
        return nullptr;
    }

    if (active_level_index < 0 ||
        active_level_index >= (int)biome.levels.size()) {
        return &biome.levels.front();
    }

    return &biome.levels[active_level_index];
}

const std::string& LevelManager::current_map_id() const {
    if (const BiomeLevelConfig* level = current_biome_level()) {
        return level->id;
    }
    return current_biome().id;
}

const std::string& LevelManager::current_map_path() const {
    if (const BiomeLevelConfig* level = current_biome_level()) {
        return level->map_path;
    }
    return current_biome().map_path;
}

const std::string& LevelManager::current_map_display_name() const {
    if (const BiomeLevelConfig* level = current_biome_level()) {
        return level->display_name;
    }
    return current_biome().display_name;
}

const std::vector<EnemySpawnConfig>& LevelManager::current_enemy_spawns() const {
    if (const BiomeLevelConfig* level = current_biome_level()) {
        return level->enemy_spawns;
    }
    return current_biome().enemy_spawns;
}

bool LevelManager::has_biome_level(const std::string& biome_level_id) const {
    const BiomeConfig& biome = current_biome();
    if (!biome.uses_biome_levels()) {
        return false;
    }

    for (const BiomeLevelConfig& level : biome.levels) {
        if (level.id == biome_level_id) {
            return true;
        }
    }

    return false;
}

bool LevelManager::set_current_biome_level(const std::string& biome_level_id) {
    const BiomeConfig& biome = current_biome();
    if (!biome.uses_biome_levels()) {
        return false;
    }

    for (int i = 0; i < (int)biome.levels.size(); ++i) {
        if (biome.levels[i].id == biome_level_id) {
            active_level_index = i;
            return true;
        }
    }

    return false;
}

bool LevelManager::set_current_map_id(const std::string& map_id) {
    if (const BiomeConfig* biome = biome_for_map_id(map_id)) {
        if (biome->id == map_id) {
            for (int biome_i = 0; biome_i < (int)biomes.size(); ++biome_i) {
                if (biomes[biome_i].id == map_id) {
                    active_biome_index = biome_i;
                    active_level_index = -1;
                    return true;
                }
            }
        }
    }

    for (int biome_i = 0; biome_i < (int)biomes.size(); ++biome_i) {
        if (biomes[biome_i].id == map_id) {
            active_biome_index = biome_i;
            active_level_index = -1;
            return true;
        }

        for (int level_i = 0; level_i < (int)biomes[biome_i].levels.size(); ++level_i) {
            if (biomes[biome_i].levels[level_i].id == map_id) {
                active_biome_index = biome_i;
                active_level_index = level_i;
                return true;
            }
        }
    }

    return false;
}

const BiomeConfig* LevelManager::biome_for_map_id(const std::string& map_id) const {
    for (const BiomeConfig& biome : biomes) {
        if (biome.id == map_id) {
            return &biome;
        }

        for (const BiomeLevelConfig& level : biome.levels) {
            if (level.id == map_id) {
                return &biome;
            }
        }
    }

    return nullptr;
}

std::string LevelManager::display_name_for_map_id(const std::string& map_id) const {
    for (const BiomeConfig& biome : biomes) {
        if (biome.id == map_id) {
            return biome.display_name;
        }

        for (const BiomeLevelConfig& level : biome.levels) {
            if (level.id == map_id) {
                return level.display_name;
            }
        }
    }

    return map_id;
}
