#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "render_system.hpp"

// Create the player entity in 3D
Entity createPlayer(RenderSystem *renderer, vec3 position);

// Create the ground plane
Entity createGroundPlane(RenderSystem *renderer);

// Create a tree at the given position
Entity createTree(RenderSystem *renderer, vec3 position, GEOMETRY_BUFFER_ID tree_type);

// Create a bush at the given position
Entity createBush(RenderSystem *renderer, vec3 position, GEOMETRY_BUFFER_ID bush_type);

// Create a hatchet at the given position
Entity createHatchet(RenderSystem *renderer, vec3 position);

// Create the full forest scene (ground, trees, bushes)
void createForestScene(RenderSystem *renderer);

// debugging red lines
Entity createLine(vec2 position, vec2 size);
