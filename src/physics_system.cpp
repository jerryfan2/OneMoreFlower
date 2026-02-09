// internal
#include "physics_system.hpp"
#include "tinyECS/registry.hpp"

#include <glm/glm.hpp>

void PhysicsSystem::step(float elapsed_ms) {
  float dt = elapsed_ms / 1000.f;
  for (uint i = 0; i < registry.motions.size(); i++) {
    Motion& motion = registry.motions.components[i];
    Entity entity = registry.motions.entities[i];

    if (registry.players.has(entity)) {
      float vel_magnitude = glm::length(motion.velocity);
      if (vel_magnitude > 0.f) {
        motion.velocity = glm::normalize(motion.velocity) * motion.speed;
      }
    }

    motion.position += motion.velocity * dt;

    // Clamp player position to map boundaries (x and z in [-30, 30])
    if (registry.players.has(entity)) {
      motion.position.x = glm::clamp(motion.position.x, -30.0f, 30.0f);
      motion.position.z = glm::clamp(motion.position.z, -30.0f, 30.0f);
    }
  }
}

