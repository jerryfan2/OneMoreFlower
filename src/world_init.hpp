#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "render_system.hpp"

// Create the player entity
Entity createPlayer(RenderSystem *renderer, vec2 position);

// debugging red lines
Entity createLine(vec2 position, vec2 size);

// LEGACY - for creating a chicken from geometry (i.e., not an image-based
// sprite)
Entity createChicken(RenderSystem *renderer, vec2 position);
