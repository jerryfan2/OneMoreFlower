#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "tinyECS/components.hpp"
#include "render_system.hpp"
#include <string>

Entity createMap(vec2 position, vec2 size, vec3 color);

Entity createPlayer(vec2 position, vec2 size);

Entity createEnemy(vec2 position, vec2 size, vec3 color,
                   const Enemy &enemy_data,
                   const std::string& spawn_source_name = "");

Entity createMamaBoar(vec2 position, vec2 size, vec3 color,
	const Enemy& enemy_data,
    const std::string& spawn_source_name = "");

Entity createDemonBoss(vec2 position, vec2 size, vec3 color,
    const Enemy& enemy_data,
    const std::string& spawn_source_name = "");

Entity createSnowGolemBoss(vec2 position, vec2 size, vec3 color,
    const Enemy& enemy_data,
    const std::string& spawn_source_name = "");

Entity createSnowGolemBossling(vec2 position, vec2 size, vec3 color,
    const Enemy& enemy_data, Entity beacon_entity,
    const std::string& beacon_name, vec2 guard_anchor,
    int squad_slot);

Entity createHealingBeacon(vec2 position, vec2 size, vec3 color,
    const Enemy& enemy_data,
    const std::string& layer_name);

Entity createSpawnZone(const std::string& name, vec2 top_left, vec2 size);

Entity createFlower(vec2 position, vec2 size,
                    TEXTURE_ASSET_ID texture_id = TEXTURE_ASSET_ID::FLOWER_REWARD);
Entity createPortal(vec2 position, vec2 size);
Entity createLootDrop(vec2 position, ItemType loot_type);

Enemy get_mob_default_stats(EnemyType etype);

enum class EnemyAnimationState { IDLE, WALK, RUN, HURT, DEATH, ATTACK };

struct EnemyAnimationConfig {
  TEXTURE_ASSET_ID texture = TEXTURE_ASSET_ID::TEXTURE_COUNT;
  int total_rows = 1;
  int total_cols = 1;
  int frame_count = 1;
  float frame_time_ms = 100.f;
  bool loop = true;
  int start_col = 0;
  bool available = false;
};

EnemyAnimationConfig get_enemy_animation_config(EnemyType etype,
                                                EnemyAnimationState state);
std::string get_enemy_texture_asset_path(EnemyType etype,
                                         EnemyAnimationState state);

Entity createButton(vec2 position, vec2 size, vec3 color);

Entity createWeaponHitbox(vec2 position, vec2 size, Entity owner);

Entity createSnowball(vec2 position, vec2 velocity, bool from_player);
Entity createArrowProjectile(vec2 position, vec2 velocity, int damage, float knockback_force);
Entity createBoomerangProjectile(vec2 position, vec2 direction, Entity owner_entity,
                                 const BoomerangWeaponStats& stats);

Entity createLavaDrop(vec2 target_pos, float blast_radius, int damage);
Entity createSnowballDrop(vec2 target_pos, float blast_radius, int damage);
Entity createIceSpikeHazard(vec2 target_pos, float telegraph_timer_ms,
                            float active_duration_ms, float damage_radius,
                            int damage);

Entity createFireProjectile(vec2 position, vec2 velocity, int damage);
Entity createPoisonProjectile(vec2 position, vec2 velocity, int damage);
Entity createVineHazard(vec2 target_pos, float telegraph_ms, float active_ms,
                        float bind_radius, float bind_duration_ms, int damage);

Entity createTreeEntBoss(vec2 position, vec2 size, vec3 color,
    const Enemy& enemy_data,
    const std::string& spawn_source_name = "");

Entity createDebugRect(vec2 position, vec2 size, vec3 color);

Entity createBlacksmith(vec2 position, vec2 size);
Entity createHouseGirl(vec2 position, vec2 size);
Entity createOtherBoy(vec2 position, vec2 size);
Entity createOtherBoyHead(vec2 position, vec2 size);
