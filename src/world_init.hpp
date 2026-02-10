#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "render_system.hpp"

Entity createPlayer(RenderSystem *renderer, vec2 position);

void initializeCollidables(RenderSystem* renderer);

void initializeBreakables(RenderSystem* renderer);