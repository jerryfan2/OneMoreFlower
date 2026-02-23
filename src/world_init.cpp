#include "world_init.hpp"
#include "common.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include <iostream>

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
  Entity entity = createColoredRect(position, size, color);
  registry.enemies.emplace(entity, enemy_data);
  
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
