// internal
#include "physics_system.hpp"
#include "tinyECS/registry.hpp"
#include "world_system.hpp"

// Returns the local bounding coordinates scaled by the current size of the
// entity
vec3 get_bounding_box(const Motion &motion) {
  // abs is to avoid negative scale due to the facing direction.
  return {abs(motion.scale.x), abs(motion.scale.y), abs(motion.scale.z)};
}

// 3D AABB collision detection
bool collides_aabb(const vec3& pos1, const vec3& half_extents1,
                   const vec3& pos2, const vec3& half_extents2) {
  return (abs(pos1.x - pos2.x) < (half_extents1.x + half_extents2.x)) &&
         (abs(pos1.y - pos2.y) < (half_extents1.y + half_extents2.y)) &&
         (abs(pos1.z - pos2.z) < (half_extents1.z + half_extents2.z));
}

// Simple circle-based collision detection
bool collides(const Motion &motion1, const Motion &motion2) {
  vec3 dp = motion1.position - motion2.position;
  float dist_squared = dot(dp, dp);
  const vec3 other_bonding_box = get_bounding_box(motion1) / 2.f;
  const float other_r_squared = dot(other_bonding_box, other_bonding_box);
  const vec3 my_bonding_box = get_bounding_box(motion2) / 2.f;
  const float my_r_squared = dot(my_bonding_box, my_bonding_box);
  const float r_squared = std::max(other_r_squared, my_r_squared);
  if (dist_squared < r_squared)
    return true;
  return false;
}

void PhysicsSystem::step(float elapsed_ms) {
  float step_seconds = elapsed_ms / 1000.f;
  
  // Apply physics to all entities with motion
  auto &motion_registry = registry.motions;
  for (uint i = 0; i < motion_registry.size(); i++) {
    Motion &motion = motion_registry.components[i];
    Entity entity = motion_registry.entities[i];
    
    if (registry.gravityObjects.has(entity)) {
      Gravity &gravity = registry.gravityObjects.get(entity);
      
      // Apply gravity
      motion.velocity.y += GRAVITY * step_seconds;
      
      // Store old position for collision resolution
      vec3 old_position = motion.position;
      
      // Update position
      motion.position.x += motion.velocity.x * step_seconds;
      motion.position.y += motion.velocity.y * step_seconds;
      motion.position.z += motion.velocity.z * step_seconds;
      
      // Ground collision (y = 0)
      if (motion.position.y <= 0.f) {
        motion.position.y = 0.f;
        motion.velocity.y = 0.f;
        gravity.is_grounded = true;
      }
      
      // Check collision with obstacles (only for players)
      if (registry.players.has(entity)) {
        vec3 player_half_extents = vec3(0.3f, 1.f, 0.3f);
        
        for (Entity obstacle_entity : registry.obstacles.entities) {
          if (!registry.motions.has(obstacle_entity)) continue;
          
          Motion &obstacle_motion = registry.motions.get(obstacle_entity);
          Obstacle &obstacle = registry.obstacles.get(obstacle_entity);
          
          // Check AABB collision
          if (collides_aabb(motion.position + vec3(0, player_half_extents.y, 0),
                            player_half_extents,
                            obstacle_motion.position + vec3(0, obstacle.aabb_half_extents.y, 0),
                            obstacle.aabb_half_extents)) {
            // Simple collision resolution: push player back
            vec3 diff = motion.position - old_position;
            
            // Try to resolve by moving back on each axis separately
            motion.position.x = old_position.x;
            if (!collides_aabb(motion.position + vec3(0, player_half_extents.y, 0),
                               player_half_extents,
                               obstacle_motion.position + vec3(0, obstacle.aabb_half_extents.y, 0),
                               obstacle.aabb_half_extents)) {
              continue;
            }
            motion.position.x = old_position.x + diff.x;
            
            motion.position.z = old_position.z;
            if (!collides_aabb(motion.position + vec3(0, player_half_extents.y, 0),
                               player_half_extents,
                               obstacle_motion.position + vec3(0, obstacle.aabb_half_extents.y, 0),
                               obstacle.aabb_half_extents)) {
              continue;  // Z collision resolved
            }
            
            // Both axes collide, push back completely
            motion.position = old_position;
          }
        }
      }
    } else {
      // Non-gravity entities: simple position update
      motion.position.x += motion.velocity.x * step_seconds;
      motion.position.y += motion.velocity.y * step_seconds;
      motion.position.z += motion.velocity.z * step_seconds;
    }
  }

  // Check for collisions between all moving entities (legacy)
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

