#include "level_system.hpp"

#include "nlohmann/json.hpp"

namespace {
using json = nlohmann::json;

EnemyType enemy_type_from_string(const std::string &value) {
  if (value == "mama_wolf")
    return EnemyType::MAMA_WOLF;
  return EnemyType::WOLF;
}

WaveTriggerType wave_trigger_from_string(const std::string &value) {
  if (value == "start")
    return WaveTriggerType::START;
  if (value == "time")
    return WaveTriggerType::TIME;
  if (value == "on_enemy_death")
    return WaveTriggerType::ON_ENEMY_DEATH;
  return WaveTriggerType::CUSTOM;
}
} // namespace

LevelManager::LevelManager() {
  rng = std::default_random_engine(std::random_device()());
}

void LevelManager::start_level(const LevelDefinition &definition) {
  current_level = definition;
  elapsed_level_ms = 0.f;
  fired_wave_ids.clear();
  custom_triggers.clear();
  scheduled_spawns.clear();
  ready_spawns.clear();
}

void LevelManager::update(float elapsed_ms) {
  elapsed_level_ms += elapsed_ms;

  for (size_t i = 0; i < current_level.waves.size(); ++i) {
    const WaveDefinition &wave = current_level.waves[i];

    const std::string wave_id =
        wave.id.empty() ? ("wave_" + std::to_string(i)) : wave.id;
    if (fired_wave_ids.count(wave_id) > 0)
      continue;

    trigger_wave(wave);
    fired_wave_ids.insert(wave_id);
  }

  auto scheduled_it =
      std::remove_if(scheduled_spawns.begin(), scheduled_spawns.end(),
                     [this](const ScheduledSpawn &spawn) {
                       if (spawn.ready_time_ms <= elapsed_level_ms) {
                         ready_spawns.push_back(spawn.request);
                         return true;
                       }
                       return false;
                     });
  scheduled_spawns.erase(scheduled_it, scheduled_spawns.end());
}

// here was can use these events to trigger other events
void LevelManager::notify_enemy_killed(const EnemyType &type) {
  // do something
  return;
}

// here was can use these events to trigger other events
void LevelManager::notify_custom_trigger(const std::string &trigger_name) {
  if (!trigger_name.empty())
    custom_triggers.insert(trigger_name);
}

bool LevelManager::pop_ready_spawn(EnemySpawnRequest &out) {
  if (ready_spawns.empty())
    return false;

  out = ready_spawns.front();
  ready_spawns.pop_front();
  return true;
}

std::string LevelManager::level_name() const {
  return "Level " + std::to_string(current_level.level_id);
}

// here we would take the diff types of waves and then add them to some place
// for example, on_enemy_death we can add to a list of "trigger_spawns" where if this enemy type
// is killed, then we spawn the boss or something
void LevelManager::trigger_wave(const WaveDefinition &wave) {
  if (wave.trigger == WaveTriggerType::START) {
    for (const WaveEnemyGroup &group : wave.enemies) {
      const int count = std::max(group.count, 0);
      for (int i = 0; i < count; ++i) {
        ScheduledSpawn scheduled;
        scheduled.ready_time_ms =
            elapsed_level_ms + (group.interval_ms * static_cast<float>(i));
        scheduled.request.etype = group.etype;
        scheduled.request.position = random_point_for_zone(group.zone);
        scheduled_spawns.push_back(scheduled);
      }
    }
  }
}

vec2 LevelManager::random_point_for_zone(const std::string &zone_name) {
  if (zone_name.empty())
    return random_point_on_map_edge();

  const SpawnZone *zone = find_zone(zone_name);
  if (!zone)
    return random_point_on_map_edge();

  if (zone->edge_only)
    return random_point_on_map_edge();

  return random_point_in_rect(zone->rect);
}

vec2 LevelManager::random_point_in_rect(const SpawnRect &rect) {
  const float x_min = rect.x;
  const float x_max = rect.x + rect.w;
  const float y_min = rect.y;
  const float y_max = rect.y + rect.h;

  std::uniform_real_distribution<float> dist_x(std::min(x_min, x_max),
                                               std::max(x_min, x_max));
  std::uniform_real_distribution<float> dist_y(std::min(y_min, y_max),
                                               std::max(y_min, y_max));
  return {dist_x(rng), dist_y(rng)};
}

vec2 LevelManager::random_point_on_map_edge() {
  std::uniform_int_distribution<int> edge_dist(0, 3);
  std::uniform_real_distribution<float> x_dist(0.f, (float)WINDOW_WIDTH_PX);
  std::uniform_real_distribution<float> y_dist(0.f, (float)WINDOW_HEIGHT_PX);

  const int edge = edge_dist(rng);
  if (edge == 0)
    return {x_dist(rng), 0.f};
  if (edge == 1)
    return {x_dist(rng), (float)WINDOW_HEIGHT_PX};
  if (edge == 2)
    return {0.f, y_dist(rng)};
  return {(float)WINDOW_WIDTH_PX, y_dist(rng)};
}

const SpawnZone *LevelManager::find_zone(const std::string &zone_name) const {
  for (const SpawnZone &zone : current_level.spawn_zones) {
    if (zone.name == zone_name)
      return &zone;
  }
  return nullptr;
}

bool loadLevelFromFile(const std::string &path, LevelDefinition &out_level) {
  std::ifstream level_file(path);
  if (!level_file.is_open())
    return false;

  json root;
  try {
    level_file >> root;
  } catch (...) {
    return false;
  }

  LevelDefinition level;
  level.level_id = root.value("level_id", 1);
  level.map_template = root.value("map_template", std::string());

  if (root.contains("points_of_interest") &&
      root["points_of_interest"].is_object()) {
    for (auto it = root["points_of_interest"].begin();
         it != root["points_of_interest"].end(); ++it) {
      if (!it.value().is_object())
        continue;

      vec2 point = {
          it.value().value("x", 0.f),
          it.value().value("y", 0.f),
      };
      level.points_of_interest[it.key()] = point;
    }
  }

  if (root.contains("spawn_zones") && root["spawn_zones"].is_array()) {
    for (const auto &zone_json : root["spawn_zones"]) {
      if (!zone_json.is_object())
        continue;

      SpawnZone zone;
      zone.name = zone_json.value("name", std::string());
      zone.edge_only = zone_json.value("type", std::string()) == "edge_only";

      if (zone_json.contains("rect") && zone_json["rect"].is_object()) {
        const auto &rect = zone_json["rect"];
        zone.rect.x = rect.value("x", 0.f);
        zone.rect.y = rect.value("y", 0.f);
        zone.rect.w = rect.value("w", 0.f);
        zone.rect.h = rect.value("h", 0.f);
      }

      if (!zone.name.empty())
        level.spawn_zones.push_back(zone);
    }
  }

  if (root.contains("waves") && root["waves"].is_array()) {
    for (size_t i = 0; i < root["waves"].size(); ++i) {
      const auto &wave_json = root["waves"][i];
      if (!wave_json.is_object())
        continue;

      WaveDefinition wave;
      wave.id = wave_json.value("id", "wave_" + std::to_string(i));
      const std::string trigger_raw =
          wave_json.value("trigger", std::string("start"));
      wave.trigger = wave_trigger_from_string(trigger_raw);

      if (wave_json.contains("enemies") && wave_json["enemies"].is_array()) {
        for (const auto &enemy_json : wave_json["enemies"]) {
          if (!enemy_json.is_object())
            continue;

          WaveEnemyGroup group;
          group.etype = enemy_type_from_string(
              enemy_json.value("type", std::string("wolf")));
          group.count = enemy_json.value("count", 1);
          group.zone = enemy_json.value("zone", std::string());
          group.interval_ms = enemy_json.value("interval_ms", 0.f);
          wave.enemies.push_back(group);
        }
      }

      level.waves.push_back(wave);
    }
  }

  out_level = level;
  return true;
}
