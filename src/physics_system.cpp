// internal
#include "physics_system.hpp"
#include "tinyECS/registry.hpp"

#include "common.hpp"

#include <algorithm>

// Returns the local bounding coordinates scaled by the current size of the
// entity
vec2 get_bounding_box(const Motion &motion) {
  // abs is to avoid negative scale due to the facing direction.
  return {abs(motion.scale.x), abs(motion.scale.y)};
}

// Simple circle-based collision detection
bool collides(const Motion &motion1, const Motion &motion2) {
  vec2 dp = motion1.position - motion2.position;
  float dist_squared = dot(dp, dp);
  const vec2 other_bonding_box = get_bounding_box(motion1) / 2.f;
  const float other_r_squared = dot(other_bonding_box, other_bonding_box);
  const vec2 my_bonding_box = get_bounding_box(motion2) / 2.f;
  const float my_r_squared = dot(my_bonding_box, my_bonding_box);
  const float r_squared = max(other_r_squared, my_r_squared);
  if (dist_squared < r_squared)
    return true;
  return false;
}

void PhysicsSystem::step(float elapsed_ms) {
  // Move each entity that has motion based on velocity
  auto &motion_registry = registry.motions;
  for (uint i = 0; i < motion_registry.size(); i++) {
    Motion &motion = motion_registry.components[i];
    float step_seconds = elapsed_ms / 1000.f;
    motion.position.x += motion.velocity.x * step_seconds;
    motion.position.y += motion.velocity.y * step_seconds;
  }

  if (!registry.players.entities.empty()) {
	  Entity player_entity = registry.players.entities.front();
      Motion& motion = registry.motions.get(player_entity);
      const float half_w = motion.scale.x * 0.5f;
      const float half_h = motion.scale.y * 0.5f;
      motion.position.x =
          std::clamp(motion.position.x, MAP_MARGIN + half_w,
              WINDOW_WIDTH_PX - MAP_MARGIN - half_w);
      motion.position.y =
          std::clamp(motion.position.y, MAP_MARGIN + half_h,
              WINDOW_HEIGHT_PX - MAP_MARGIN - half_h);
  }

  // Check for collisions between all moving entities
  ComponentContainer<Motion> &motion_container = registry.motions;
  for (uint i = 0; i < motion_container.components.size(); i++) {
    Motion &motion_i = motion_container.components[i];
    Entity entity_i = motion_container.entities[i];

    for (uint j = i + 1; j < motion_container.components.size(); j++) {
      Motion &motion_j = motion_container.components[j];
      if (collides(motion_i, motion_j)) {
        Entity entity_j = motion_container.entities[j];
        registry.collisions.emplace_with_duplicates(entity_i, entity_j);
        registry.collisions.emplace_with_duplicates(entity_j, entity_i);
      }
    }
  }
}

