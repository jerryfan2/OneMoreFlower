// internal
#include "physics_system.hpp"
#include "tinyECS/registry.hpp"

void PhysicsSystem::step(float elapsed_ms) {
  float dt = elapsed_ms / 1000.f;
  for (uint i = 0; i < registry.motions.size(); i++) {
    Motion& motion = registry.motions.components[i];
    motion.position += motion.velocity * dt;
  }
}

