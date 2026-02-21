#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "tinyECS/components.hpp"
#include "render_system.hpp"

// Create the green gameplay map
Entity createMap(vec2 position, vec2 size, vec3 color);

// Create the player entity as a colored box
Entity createPlayer(vec2 position, vec2 size, vec3 color);

Entity createEnemy(vec2 position, vec2 size, vec3 color,
                   const Enemy &enemy_data);

// Create the flower pickup entity
Entity createFlower(vec2 position, vec2 size, vec3 color);

// Create UI button rectangle
Entity createButton(vec2 position, vec2 size, vec3 color);
