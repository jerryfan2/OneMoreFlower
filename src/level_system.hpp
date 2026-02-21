#pragma once

#include "common.hpp"
#include "tinyECS/components.hpp"

#include <deque>
#include <random>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

enum class WaveTriggerType {
  START,
  TIME,
  ON_ENEMY_DEATH,
  CUSTOM,
};

struct SpawnRect {
  float x = 0.f;
  float y = 0.f;
  float w = 0.f;
  float h = 0.f;
};

// if edge_only is true, spawn enemies from outside the map 
struct SpawnZone {
  std::string name;
  bool edge_only = false;
  SpawnRect rect;
};

struct WaveEnemyGroup {
  EnemyType etype = EnemyType::WOLF; 
  int count = 1;
  std::string zone;
  float interval_ms = 0.f;
};

struct WaveDefinition {
  std::string id;
  WaveTriggerType trigger = WaveTriggerType::START;
  float trigger_time_ms = 0.f;
  std::string custom_trigger;
  std::vector<WaveEnemyGroup> enemies;
};

struct LevelDefinition {
  int level_id = 0;
  std::string map_template;
  std::unordered_map<std::string, vec2> points_of_interest;
  std::vector<SpawnZone> spawn_zones;
  std::vector<WaveDefinition> waves;
};

struct EnemySpawnRequest {
  EnemyType etype = EnemyType::WOLF;
  vec2 position = {0.f, 0.f};
};

class LevelManager {
public:
  LevelManager();

  void start_level(const LevelDefinition &definition);
  void update(float elapsed_ms);
  void notify_enemy_killed(const EnemyType &type);
  void notify_custom_trigger(const std::string &trigger_name);

  bool pop_ready_spawn(EnemySpawnRequest &out_request);

  float elapsed_level_time_ms() const { return elapsed_level_ms; }
  std::string level_name() const;

private:
  struct ScheduledSpawn {
    float ready_time_ms = 0.f;
    EnemySpawnRequest request;
  };

  LevelDefinition current_level;
  float elapsed_level_ms = 0.f;
  std::unordered_set<std::string> fired_wave_ids;
  std::unordered_set<std::string> custom_triggers;
  std::vector<ScheduledSpawn> scheduled_spawns;
  std::deque<EnemySpawnRequest> ready_spawns;

  std::default_random_engine rng;

  bool is_wave_condition_met(const WaveDefinition &wave) const;
  void trigger_wave(const WaveDefinition &wave);
  vec2 random_point_for_zone(const std::string &zone_name);
  vec2 random_point_in_rect(const SpawnRect &rect);
  vec2 random_point_on_map_edge();
  const SpawnZone *find_zone(const std::string &zone_name) const;
};

bool loadLevelFromFile(const std::string &path, LevelDefinition &out_level);

