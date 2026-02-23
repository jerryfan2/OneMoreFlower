// internal
#include "physics_system.hpp"
#include "tinyECS/registry.hpp"
#include "tilemap_system.hpp"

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

static bool point_in_ellipse(vec2 point, vec2 center, float half_w, float half_h) {
  if (half_w <= 0 || half_h <= 0) return false;
  float dx = point.x - center.x;
  float dy = point.y - center.y;
  return (dx * dx) / (half_w * half_w) + (dy * dy) / (half_h * half_h) <= 1.f;
}

static bool rect_ellipse_collision(vec2 rect_center, vec2 rect_half, vec2 ellipse_center, float half_w, float half_h) {
  vec2 corners[4] = {
    {rect_center.x - rect_half.x, rect_center.y - rect_half.y},
    {rect_center.x + rect_half.x, rect_center.y - rect_half.y},
    {rect_center.x - rect_half.x, rect_center.y + rect_half.y},
    {rect_center.x + rect_half.x, rect_center.y + rect_half.y}
  };
  
  for (int i = 0; i < 4; i++) {
    if (point_in_ellipse(corners[i], ellipse_center, half_w, half_h)) {
      return true;
    }
  }
  
  if (point_in_ellipse(rect_center, ellipse_center, half_w, half_h)) {
    return true;
  }
  
  return false;
}

static bool check_static_collision(const Motion& motion, vec2 feet_offset, vec2 feet_size) {
  vec2 feet_center = motion.position + feet_offset;
  vec2 feet_half = feet_size * 0.5f;
  
  const TileMap& map = tilemap_system.get_map();
  
  for (const auto& shape : map.collisions) {
    if (shape.type == CollisionShape::Type::ELLIPSE) {
      vec2 ellipse_center = {shape.x + shape.width * 0.5f, shape.y + shape.height * 0.5f};
      float half_w = shape.width * 0.5f;
      float half_h = shape.height * 0.5f;
      
      if (rect_ellipse_collision(feet_center, feet_half, ellipse_center, half_w, half_h)) {
        return true;
      }
    }
  }
  
  return false;
}

void PhysicsSystem::step(float elapsed_ms) {
  // Move each entity that has motion based on velocity
  auto &motion_registry = registry.motions;
  
  for (uint i = 0; i < motion_registry.size(); i++) {
    Motion &motion = motion_registry.components[i];
    Entity entity = motion_registry.entities[i];
    float step_seconds = elapsed_ms / 1000.f;
    
    vec2 new_pos = motion.position;
    new_pos.x += motion.velocity.x * step_seconds;
    new_pos.y += motion.velocity.y * step_seconds;
    
    if (registry.players.has(entity)) {
      vec2 feet_offset = {0.f, motion.scale.y * 0.4f};
      vec2 feet_size = {motion.scale.x * 0.4f, 4.f};
      
      Motion test_motion = motion;
      test_motion.position = new_pos;
      
      if (check_static_collision(test_motion, feet_offset, feet_size)) {
        test_motion.position = {motion.position.x + motion.velocity.x * step_seconds, motion.position.y};
        if (check_static_collision(test_motion, feet_offset, feet_size)) {
          test_motion.position.x = motion.position.x;
        }
        
        test_motion.position.y = motion.position.y + motion.velocity.y * step_seconds;
        if (check_static_collision(test_motion, feet_offset, feet_size)) {
          test_motion.position.y = motion.position.y;
        }
        
        new_pos = test_motion.position;
      }
    }
    
    motion.position = new_pos;
  }

  const TileMap& map = tilemap_system.get_map();
  float map_w = (float)(map.width * map.tile_width);
  float map_h = (float)(map.height * map.tile_height);

  if (!registry.players.entities.empty()) {
    Entity player_entity = registry.players.entities.front();
    Motion& motion = registry.motions.get(player_entity);
    const float half_w = motion.scale.x * 0.5f;
    const float half_h = motion.scale.y * 0.5f;
    
    if (map_w > 0 && map_h > 0) {
      motion.position.x = std::clamp(motion.position.x, half_w, map_w - half_w);
      motion.position.y = std::clamp(motion.position.y, half_h, map_h - half_h);
    }
  }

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

