#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"

#include "render_system.hpp"

// A simple physics system that moves rigid bodies and checks for collision
class PhysicsSystem
{
private:
	RenderSystem* renderer;

	void resolve_collision(Motion& m1, Motion& m2, float ox, float oy, float oz);
public:
	void init(RenderSystem* renderer_arg);

	void step(float elapsed_ms);

	PhysicsSystem()
	{
	}
};