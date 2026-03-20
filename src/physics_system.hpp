#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"

class RenderSystem;

// A simple physics system that moves rigid bodies and checks for collision
class PhysicsSystem
{
public:
	void init(RenderSystem* renderer);
	void step(float elapsed_ms);

	PhysicsSystem()
	{
	}

private:
	RenderSystem* render_system = nullptr;
};
