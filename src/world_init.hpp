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

Entity createSpawnZone(const std::string& name, vec2 top_left, vec2 size);

Entity createFlower(vec2 position, vec2 size, vec3 color);
Entity createPortal(vec2 position, vec2 size);
Entity createLootDrop(vec2 position, ItemType loot_type);

Enemy get_mob_default_stats(EnemyType etype);

Entity createButton(vec2 position, vec2 size, vec3 color);

Entity createWeaponHitbox(vec2 position, vec2 size, Entity owner);

Entity createDebugRect(vec2 position, vec2 size, vec3 color);
