#include "world_init.hpp"
#include "common.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include <iostream>

struct EnemySpriteConfig {
    TEXTURE_ASSET_ID texture;
    int total_rows;
    int total_cols;
    int frame_count;
    float frame_time_ms;
};

static EnemySpriteConfig get_enemy_sprite_config(EnemyType etype) {
    switch (etype) {
        case EnemyType::BOAR:
            return { TEXTURE_ASSET_ID::BOAR_WALK, 4, 6, 6, 120.f };
        default:
            return { TEXTURE_ASSET_ID::BOAR_WALK, 4, 6, 6, 120.f };
    }
}

static Entity createColoredRect(vec2 position, vec2 scale, vec3 color) {
  Entity entity = Entity();

  registry.renderRequests.insert(
      entity, {TEXTURE_ASSET_ID::TEXTURE_COUNT, EFFECT_ASSET_ID::EGG,
               GEOMETRY_BUFFER_ID::DEBUG_LINE});

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0, 0};
  motion.position = position;
  motion.scale = scale;

  registry.colors.emplace(entity, color);

  return entity;
}

Entity createMap(vec2 position, vec2 size, vec3 color) {
  return createColoredRect(position, size, color);
}

Entity createPlayer(vec2 position, vec2 size) {
  Entity entity = Entity();

  registry.renderRequests.insert(
      entity, {TEXTURE_ASSET_ID::PLAYER_WALK, EFFECT_ASSET_ID::TEXTURED,
               GEOMETRY_BUFFER_ID::SPRITE});

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0, 0};
  motion.position = position;
  motion.scale = size;

  registry.colors.emplace(entity, PLAYER_COLOR);

  registry.players.emplace(entity);

  SpriteSheet &ss = registry.spriteSheets.emplace(entity);
  ss.total_rows = 4;
  ss.total_cols = 6;
  ss.row = 0;
  ss.col = 0;
  ss.frame_count = 6;
  ss.frame_time_ms = 100.f;

  return entity;
}

Entity createEnemy(vec2 position, vec2 size, vec3 color,
                   const Enemy &enemy_data) {
  Entity entity = Entity();

  EnemySpriteConfig cfg = get_enemy_sprite_config(enemy_data.etype);

  registry.renderRequests.insert(
      entity, {cfg.texture, EFFECT_ASSET_ID::TEXTURED,
               GEOMETRY_BUFFER_ID::SPRITE});

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0, 0};
  motion.position = position;
  motion.scale = size;

  registry.colors.emplace(entity, vec3(1.f, 1.f, 1.f));

  registry.enemies.emplace(entity, enemy_data);

  SpriteSheet &ss = registry.spriteSheets.emplace(entity);
  ss.total_rows = cfg.total_rows;
  ss.total_cols = cfg.total_cols;
  ss.row = 0;
  ss.col = 0;
  ss.frame_count = cfg.frame_count;
  ss.frame_time_ms = cfg.frame_time_ms;
  ss.loop = true;

  return entity;
}

Entity createSpawnZone(const std::string& name, vec2 top_left, vec2 size) {
  Entity entity = Entity();
  registry.spawnZones.emplace(entity, SpawnZone{name, top_left, size});
  return entity;
}

Entity createFlower(vec2 position, vec2 size, vec3 color) {
  Entity entity = createColoredRect(position, size, color);
  registry.flowers.emplace(entity);
  return entity;
}

Entity createButton(vec2 position, vec2 size, vec3 color) {
  return createColoredRect(position, size, color);
}
