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
    return {TEXTURE_ASSET_ID::BOAR_IDLE, 4, 4, 4, 150.f};
  case EnemyType::MAMA_BOAR:
      return { TEXTURE_ASSET_ID::BOAR_IDLE, 4, 4, 4, 150.f };
  case EnemyType::WOLF:
    return {TEXTURE_ASSET_ID::BOAR_IDLE, 4, 4, 4, 150.f};
  case EnemyType::MAMA_WOLF:
    return {TEXTURE_ASSET_ID::BOAR_IDLE, 4, 4, 4, 150.f};
  case EnemyType::FOX:
    return {TEXTURE_ASSET_ID::FOX_IDLE, 4, 4, 4, 150.f};
  case EnemyType::HARE:
    return {TEXTURE_ASSET_ID::HARE_RUN, 4, 6, 6, 100.f};
  default:
    return {TEXTURE_ASSET_ID::BOAR_IDLE, 4, 4, 4, 150.f};
  }
}

// Enemy initializer field order:
// { etype, max_hp, current_hp, damage, move_speed, hitbox_scale, tag,
//   facing_row, attack_range, attack_cooldown_ms, current_attack_cooldown_ms,
//   detection_radius, drop_table, acceleration, hp_bar_visible_ms, level,
//   base_exp, is_boss }
Enemy get_mob_default_stats(EnemyType etype) {
  switch (etype) {
  case EnemyType::BOAR:
    return {EnemyType::BOAR, 40, 40, 6, 45.f, BOAR_HITBOX_SCALE, "", 0, 18.f, 900.f, 0.f, BOAR_AGGRO_RADIUS,
            {}, 400.f, 0.f, 2, 12, false};
  case EnemyType::MAMA_BOAR:
    return {EnemyType::MAMA_BOAR, 200, 200, 20, 30.f, MAMA_BOAR_HITBOX_SCALE, "", 0, 30.f, 1500.f, 0.f, MAMA_BOAR_AGGRO_RADIUS,
            {}, 400.f, 0.f, 6, 28, true};
  case EnemyType::WOLF:
    return {EnemyType::WOLF, 150, 150, 80, 120.f, {0.80f, 0.80f}, "", 0, 40.f, 1000.f, 0.f, BOAR_AGGRO_RADIUS,
            {}, 400.f, 0.f, 3, 15, false};
  case EnemyType::MAMA_WOLF:
    return {EnemyType::MAMA_WOLF, 400, 400, 150, 90.f, {0.90f, 0.90f}, "", 0, 45.f, 900.f, 0.f, BOAR_AGGRO_RADIUS,
            {}, 400.f, 0.f, 5, 34, false};
  case EnemyType::FOX:
    return {EnemyType::FOX, 70, 70, 12, 70.f, {0.55f, 0.55f}, "", 0, 24.f, 700.f, 0.f, BOAR_AGGRO_RADIUS,
            {}, 400.f, 0.f, 4, 24, false};
  case EnemyType::HARE:
    return {EnemyType::HARE, 10, 10, 10, 250.f, {0.25f, 0.25f}, "", 0, 30.f, 2000.f, 0.f, 0.f,
            {}, 400.f, 0.f, 1, 6, false};
  default:
    return {EnemyType::BOAR, 40, 40, 6, 45.f, BOAR_HITBOX_SCALE, "", 0, 18.f, 900.f, 0.f, BOAR_AGGRO_RADIUS,
            {}, 400.f, 0.f, 2, 12, false};
  }
}

static Entity createColoredRect(vec2 position, vec2 scale, vec3 color) {
  Entity entity = Entity();

  registry.renderRequests.insert(entity, {TEXTURE_ASSET_ID::TEXTURE_COUNT,
                                          EFFECT_ASSET_ID::EGG,
                                          GEOMETRY_BUFFER_ID::DEBUG_LINE});

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0, 0};
  motion.position = position;
  motion.scale = scale;

  registry.colors.emplace(entity, color);

  return entity;
}

Entity createDebugRect(vec2 position, vec2 size, vec3 color) {
	Entity entity = createColoredRect(position, size, color);
    registry.debugComponents.emplace(entity);
    return entity;
}

Entity createMap(vec2 position, vec2 size, vec3 color) {
  return createColoredRect(position, size, color);
}

Entity createPlayer(vec2 position, vec2 size) {
  Entity entity = Entity();

  registry.renderRequests.insert(entity, {TEXTURE_ASSET_ID::PLAYER_WALK,
                                          EFFECT_ASSET_ID::TEXTURED,
                                          GEOMETRY_BUFFER_ID::SPRITE});

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0, 0};
  motion.position = position;
  motion.scale = size;
  motion.hitbox_scale = PLAYER_HITBOX_SCALE;

  registry.colors.emplace(entity, PLAYER_COLOR);

  registry.players.emplace(entity);

  registry.weapons.emplace(entity);

  CollisionMesh &cmesh = registry.collisionMeshes.emplace(entity);
  cmesh.vertices = {
    {-0.15f, -0.5f},  { 0.15f, -0.5f},
    { 0.4f,  -0.3f},  { 0.5f,   0.0f},
    { 0.35f,  0.35f}, { 0.15f,  0.5f},
    {-0.15f,  0.5f},  {-0.35f,  0.35f},
    {-0.5f,   0.0f},  {-0.4f,  -0.3f}
  };

  SpriteSheet &ss = registry.spriteSheets.emplace(entity);
  ss.total_rows = 4;
  ss.total_cols = 4;
  ss.row = 0;
  ss.col = 0;
  ss.frame_count = 3;
  ss.frame_time_ms = 140.f;
  ss.flip_x = false;

  return entity;
}

Entity createEnemy(vec2 position, vec2 size, vec3 color,
                   const Enemy &enemy_data,
                   const std::string& spawn_source_name) {
  Entity entity = Entity();

  EnemySpriteConfig cfg = get_enemy_sprite_config(enemy_data.etype);

  registry.renderRequests.insert(
      entity,
      {cfg.texture, EFFECT_ASSET_ID::TEXTURED, GEOMETRY_BUFFER_ID::SPRITE});

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0, 0};
  motion.position = position;
  motion.scale = size;
  motion.hitbox_scale = enemy_data.hitbox_scale;

  registry.colors.emplace(entity, vec3(1.f, 1.f, 1.f));

  registry.enemies.emplace(entity, enemy_data);
  registry.enemySpawnOrigins.emplace(entity, EnemySpawnOrigin{spawn_source_name, enemy_data.etype});

  registry.aiStates.emplace(entity);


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

Entity createMamaBoar(vec2 position, vec2 size, vec3 color,
    const Enemy& enemy_data,
    const std::string& spawn_source_name) {
    Entity entity = createEnemy(position, size, color, enemy_data, spawn_source_name);
	registry.healers.emplace(entity);
	registry.specialAbilities.emplace(entity);
    return entity;
}

Entity createSpawnZone(const std::string &name, vec2 top_left, vec2 size) {
  Entity entity = Entity();
  registry.spawnZones.emplace(entity, SpawnZone{name, top_left, size});
  return entity;
}

Entity createFlower(vec2 position, vec2 size, vec3 color) {
  Entity entity = createColoredRect(position, size, color);
  registry.flowers.emplace(entity);
  return entity;
}

Entity createPortal(vec2 position, vec2 size) {
  Entity entity = Entity();

  registry.renderRequests.insert(entity, {TEXTURE_ASSET_ID::PORTAL,
                                          EFFECT_ASSET_ID::TEXTURED,
                                          GEOMETRY_BUFFER_ID::SPRITE});

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0, 0};
  motion.position = position;
  motion.scale = size;
  motion.hitbox_scale = PORTAL_HITBOX_SCALE;

  registry.colors.emplace(entity, vec3(1.f, 1.f, 1.f));

  SpriteSheet &ss = registry.spriteSheets.emplace(entity);
  ss.total_rows = 1;
  ss.total_cols = 8;
  ss.row = 0;
  ss.col = 0;
  ss.frame_count = 8;
  ss.frame_time_ms = 90.f;
  ss.loop = true;
  ss.is_finished = false;

  return entity;
}

Entity createLootDrop(vec2 position, ItemType loot_type) {
  Entity entity = Entity();

  TEXTURE_ASSET_ID texture_id = TEXTURE_ASSET_ID::LOOT_BOAR;
  switch (loot_type) {
  case ItemType::BOAR_DROP:
    texture_id = TEXTURE_ASSET_ID::LOOT_BOAR;
    break;
  case ItemType::HARE_DROP:
    texture_id = TEXTURE_ASSET_ID::LOOT_HARE;
    break;
  case ItemType::MAMA_BOAR_DROP:
    texture_id = TEXTURE_ASSET_ID::LOOT_MAMA_BOAR;
    break;
  }

  registry.renderRequests.insert(entity, {texture_id, EFFECT_ASSET_ID::TEXTURED,
                                          GEOMETRY_BUFFER_ID::SPRITE});

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0.f, 0.f};
  motion.position = position;
  motion.scale = {7.f, 7.f};
  motion.hitbox_scale = {0.75f, 0.75f};

  registry.colors.emplace(entity, vec3(1.f, 1.f, 1.f));
  registry.lootDrops.emplace(entity, LootDrop{loot_type});

  return entity;
}

Entity createButton(vec2 position, vec2 size, vec3 color) {
  return createColoredRect(position, size, color);
}

Entity createWeaponHitbox(vec2 position, vec2 size, Entity owner) {
  Entity entity = Entity();

  Motion &motion = registry.motions.emplace(entity);
  motion.position = position;
  motion.velocity = {0.f, 0.f};
  motion.scale = size;

  WeaponHitbox &hitbox = registry.weaponHitboxes.emplace(entity);
  hitbox.owner = owner;

  return entity;
}
