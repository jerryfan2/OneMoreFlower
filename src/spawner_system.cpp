#include "spawner_system.hpp"

#include "tilemap_system.hpp"
#include "tinyECS/registry.hpp"
#include "world_init.hpp"

namespace {
constexpr float ENEMY_RESPAWN_DELAY_MS = 7500.f;

vec2 enemy_spawn_size(EnemyType type) {
  switch (type) {
  case EnemyType::MAMA_BOAR:
    return MAMA_BOAR_SIZE;
  case EnemyType::ORC1:
  case EnemyType::ORC2:
  case EnemyType::ORC3:
    return {48.f, 48.f};
  case EnemyType::DEMON1:
  case EnemyType::DEMON2:
  case EnemyType::DEMON3:
    return {85.f, 85.f};
  case EnemyType::DEMON_BOSS:
    return { 120.f, 120.f };
  case EnemyType::TREEENT1:
  case EnemyType::TREEENT2:
  case EnemyType::TREEENT3:
    return {80.f, 80.f};
  case EnemyType::GOLEM1:
  case EnemyType::GOLEM2:
  case EnemyType::GOLEM3:
  case EnemyType::SNOW_GOLEM:
    return {100.f, 100.f};
  case EnemyType::BEHOLDER1:
  case EnemyType::BEHOLDER2:
  case EnemyType::BEHOLDER3:
    return {36.f, 36.f};
  case EnemyType::BAT:
    return {28.f, 28.f};
  default:
    return ENEMY_SIZE;
  }
}

vec2 spawn_in_zone(const SpawnZone& zone, vec2 entity_size,
                   std::default_random_engine& rng,
                   std::uniform_real_distribution<float>& dist) {
  const float half_w = entity_size.x * 0.5f;
  const float half_h = entity_size.y * 0.5f;

  float min_x = zone.top_left.x + half_w;
  float max_x = zone.top_left.x + zone.size.x - half_w;
  float min_y = zone.top_left.y + half_h;
  float max_y = zone.top_left.y + zone.size.y - half_h;

  if (max_x <= min_x || max_y <= min_y) {
    return {zone.top_left.x + zone.size.x * 0.5f,
            zone.top_left.y + zone.size.y * 0.5f};
  }

  return {min_x + (max_x - min_x) * dist(rng),
          min_y + (max_y - min_y) * dist(rng)};
}

const SpawnZone* find_spawn_zone_by_name(const std::string& source_name) {
  for (size_t i = 0; i < registry.spawnZones.entities.size(); ++i) {
    const SpawnZone& zone = registry.spawnZones.components[i];
    if (zone.name == source_name) {
      return &zone;
    }
  }
  return nullptr;
}

void create_enemy_for_type(EnemyType type, vec2 position, vec2 size,
                           const Enemy& enemy_data,
                           const std::string& source_name = std::string()) {
  if (type == EnemyType::MAMA_BOAR) {
    createMamaBoar(position, size, BOSS_COLOR, enemy_data, source_name);
  }
  else if (type == EnemyType::DEMON_BOSS) {
    createDemonBoss(position, size, BOSS_COLOR, enemy_data, source_name);
  }
  else if (type == EnemyType::SNOW_GOLEM) {
    createSnowGolemBoss(position, size, BOSS_COLOR, enemy_data, source_name);
  }
  else if (type == EnemyType::TREEENT3) {
    createTreeEntBoss(position, size, BOSS_COLOR, enemy_data, source_name);
  }
  else {
    createEnemy(position, size, ENEMY_COLOR, enemy_data, source_name);
  }
}
} // namespace

SpawnerSystem spawner_system;

SpawnerSystem::SpawnerSystem()
    : rng(std::random_device()()), uniform_dist(0.f, 1.f) {}

void SpawnerSystem::clear() {
  spawn_region_runtimes.clear();
}

int SpawnerSystem::random_spawn_count(int min_count, int max_count) {
  if (max_count < min_count) {
    std::swap(min_count, max_count);
  }
  std::uniform_int_distribution<int> dist(min_count, max_count);
  return dist(rng);
}

void SpawnerSystem::register_spawn_region_enemy(const std::string& source_name,
                                                const EnemySpawnConfig& spawn_cfg) {
  if (source_name.empty()) {
    return;
  }

  for (SpawnRegionRuntime& region : spawn_region_runtimes) {
    if (region.source_name == source_name &&
        region.enemy_config.type == spawn_cfg.type) {
      return;
    }
  }

  SpawnRegionRuntime region;
  region.source_name = source_name;
  region.enemy_config = {spawn_cfg.type, spawn_cfg.min_count, spawn_cfg.max_count};
  spawn_region_runtimes.push_back(std::move(region));
}

void SpawnerSystem::spawn_region_enemy(const std::string& source_name,
                                       const SpawnRegionEnemyConfig& enemy_cfg,
                                       const std::string& map_display_name) {
  const int spawn_count = random_spawn_count(enemy_cfg.min_count, enemy_cfg.max_count);
  if (spawn_count <= 0) {
    return;
  }

  Enemy enemy_data = get_mob_default_stats(enemy_cfg.type);
  enemy_data.tag = map_display_name;
  vec2 size = enemy_spawn_size(enemy_cfg.type);

  if (const SpawnZone* zone = find_spawn_zone_by_name(source_name)) {
    for (int i = 0; i < spawn_count; ++i) {
      vec2 enemy_pos = spawn_in_zone(*zone, size, rng, uniform_dist);
      create_enemy_for_type(enemy_cfg.type, enemy_pos, size, enemy_data,
                            source_name);
    }
    return;
  }

  vec2 spawn_pos = tilemap_system.get_spawn_position(source_name);
  if (spawn_pos.x == 0.f && spawn_pos.y == 0.f) {
    spawn_pos = {140.f, 140.f};
  }

  for (int i = 0; i < spawn_count; ++i) {
    create_enemy_for_type(enemy_cfg.type, spawn_pos, size, enemy_data,
                          source_name);
  }
}

void SpawnerSystem::initialize_for_map(const std::vector<EnemySpawnConfig>& spawn_configs,
                                       bool is_tutorial,
                                       vec2 map_center,
                                       const std::string& map_display_name) {
  clear();

  int spawn_counter = 0;
  for (const auto& spawn_cfg : spawn_configs) {
    if (is_tutorial) {
      Enemy enemy_data = get_mob_default_stats(spawn_cfg.type);
      enemy_data.tag = map_display_name;
      vec2 size = enemy_spawn_size(spawn_cfg.type);
      const int spawn_count = random_spawn_count(spawn_cfg.min_count, spawn_cfg.max_count);
      const std::vector<SpawnPoint> matching_spawns =
          spawn_cfg.spawn_zone_tag.empty()
              ? std::vector<SpawnPoint>()
              : tilemap_system.get_spawns_by_name(spawn_cfg.spawn_zone_tag);
      if (!matching_spawns.empty()) {
        for (const SpawnPoint& spawn : matching_spawns) {
          for (int i = 0; i < spawn_count; ++i) {
            create_enemy_for_type(spawn_cfg.type, spawn.position, size,
                                  enemy_data, spawn_cfg.spawn_zone_tag);
          }
        }
        continue;
      }

      for (int i = 0; i < spawn_count; ++i) {
        create_enemy_for_type(spawn_cfg.type, map_center, size, enemy_data);
      }
      continue;
    }

    std::vector<const SpawnZone*> eligible_zones;
    if (!registry.spawnZones.entities.empty()) {
      for (size_t zone_i = 0; zone_i < registry.spawnZones.entities.size(); ++zone_i) {
        const SpawnZone& zone = registry.spawnZones.components[zone_i];
        if (spawn_cfg.spawn_zone_tag.empty() || zone.name == spawn_cfg.spawn_zone_tag) {
          eligible_zones.push_back(&zone);
        }
      }
      if (eligible_zones.empty() && spawn_cfg.spawn_zone_tag.empty()) {
        for (size_t zone_i = 0; zone_i < registry.spawnZones.entities.size(); ++zone_i) {
          eligible_zones.push_back(&registry.spawnZones.components[zone_i]);
        }
      }
    }

    if (!eligible_zones.empty()) {
      for (const SpawnZone* zone : eligible_zones) {
        register_spawn_region_enemy(zone->name, spawn_cfg);
        spawn_region_enemy(zone->name,
                           {spawn_cfg.type, spawn_cfg.min_count, spawn_cfg.max_count},
                           map_display_name);
      }
      continue;
    }

    if (!spawn_cfg.spawn_zone_tag.empty()) {
      register_spawn_region_enemy(spawn_cfg.spawn_zone_tag, spawn_cfg);
      spawn_region_enemy(spawn_cfg.spawn_zone_tag,
                         {spawn_cfg.type, spawn_cfg.min_count, spawn_cfg.max_count},
                         map_display_name);
      continue;
    }

    Enemy enemy_data = get_mob_default_stats(spawn_cfg.type);
    enemy_data.tag = map_display_name;
    vec2 size = enemy_spawn_size(spawn_cfg.type);
    const int spawn_count = random_spawn_count(spawn_cfg.min_count, spawn_cfg.max_count);
    for (int i = 0; i < spawn_count; ++i) {
      vec2 fallback_pos = {140.f + spawn_counter * 30.f, 140.f};
      create_enemy_for_type(spawn_cfg.type, fallback_pos, size, enemy_data);
      ++spawn_counter;
    }
  }
}

void SpawnerSystem::step(float elapsed_ms, const std::string& map_display_name) {
  if (spawn_region_runtimes.empty()) {
    return;
  }

  for (SpawnRegionRuntime& region : spawn_region_runtimes) {
    bool has_alive_enemy = false;
    for (size_t i = 0; i < registry.enemies.entities.size(); ++i) {
      Entity enemy_entity = registry.enemies.entities[i];
      if (!registry.enemySpawnOrigins.has(enemy_entity)) {
        continue;
      }
      const EnemySpawnOrigin& origin = registry.enemySpawnOrigins.get(enemy_entity);
      if (origin.source_name == region.source_name &&
          origin.enemy_type == region.enemy_config.type) {
        has_alive_enemy = true;
        break;
      }
    }

    if (has_alive_enemy) {
      region.respawn_timer_ms = -1.f;
      continue;
    }

    if (region.respawn_timer_ms < 0.f) {
      region.respawn_timer_ms = ENEMY_RESPAWN_DELAY_MS;
      continue;
    }

    region.respawn_timer_ms -= elapsed_ms;
    if (region.respawn_timer_ms > 0.f) {
      continue;
    }

    spawn_region_enemy(region.source_name, region.enemy_config, map_display_name);
    region.respawn_timer_ms = -1.f;
  }
}
