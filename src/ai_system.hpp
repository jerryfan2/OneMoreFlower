#pragma once

#include "common.hpp"
#include "tinyECS/components.hpp"
#include <functional>
#include <unordered_map>

using MobBehaviorFn = std::function<void(Entity, float)>;

class AISystem
{
public:
	AISystem();
	void step(float elapsed_ms);
	void register_behavior(EnemyType etype, MobBehaviorFn fn);
private:
	std::unordered_map<int, MobBehaviorFn> behaviors;
};
