#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "tinyECS/components.hpp"
#include "render_system.hpp"

// Initialize all flower entities from the loaded scene
void initializeFlowers(RenderSystem* renderer);
