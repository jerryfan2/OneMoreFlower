#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "tinyECS/components.hpp"
#include "render_system.hpp"

// Find the axe node index in the scene
int findAxeNodeIndex(RenderSystem* renderer);

// Get axe position from ECS
vec3 getAxePosition();

// Get initial axe position from scene
vec3 getAxeInitialPosition(RenderSystem* renderer);

// Create an axe entity linked to a specific scene node
Entity createAxe(RenderSystem* renderer, int node_index);

// Initialize the axe entity from the loaded scene
// Call this after the scene is loaded
void initializeAxe(RenderSystem* renderer);
