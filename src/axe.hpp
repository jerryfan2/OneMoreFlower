#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "tinyECS/components.hpp"
#include "render_system.hpp"

int findAxeNodeIndex(RenderSystem* renderer);

vec3 getAxePosition();

vec3 getAxeInitialPosition(RenderSystem* renderer);

Entity createAxe(RenderSystem* renderer, int node_index);

void initializeAxe(RenderSystem* renderer);
