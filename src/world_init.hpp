#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "tinyECS/components.hpp"
#include "render_system.hpp"

Entity createMap(vec2 position, vec2 size, vec3 color);

Entity createPlayer(vec2 position, vec2 size);

Entity createEnemy(vec2 position, vec2 size, vec3 color,
                   const Enemy &enemy_data);

Entity createFlower(vec2 position, vec2 size, vec3 color);

Entity createButton(vec2 position, vec2 size, vec3 color);
