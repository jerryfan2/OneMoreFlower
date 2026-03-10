#pragma once

#include "common.hpp"
#include "level_manager.hpp"

#include <random>
#include <string>
#include <vector>

class SpawnerSystem {
public:
  SpawnerSystem();

  void clear();
  void initialize_for_map(const std::vector<EnemySpawnConfig>& spawn_configs,
                          bool is_tutorial,
                          vec2 map_center,
                          const std::string& map_display_name);
  void step(float elapsed_ms, const std::string& map_display_name);

private:
  struct SpawnRegionEnemyConfig {
    EnemyType type;
    int min_count = 0;
    int max_count = 0;
  };

  struct SpawnRegionRuntime {
    std::string source_name;
    SpawnRegionEnemyConfig enemy_config;
    float respawn_timer_ms = -1.f;
  };

  int random_spawn_count(int min_count, int max_count);
  void register_spawn_region_enemy(const std::string& source_name,
                                   const EnemySpawnConfig& spawn_cfg);
  void spawn_region_enemy(const std::string& source_name,
                          const SpawnRegionEnemyConfig& enemy_cfg,
                          const std::string& map_display_name);

  std::vector<SpawnRegionRuntime> spawn_region_runtimes;
  std::default_random_engine rng;
  std::uniform_real_distribution<float> uniform_dist;
};

extern SpawnerSystem spawner_system;
