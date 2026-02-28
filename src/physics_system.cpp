// internal
#include "physics_system.hpp"
#include "tilemap_system.hpp"
#include "tinyECS/registry.hpp"

#include "common.hpp"

#include <algorithm>
#include <limits>

// Returns the local bounding coordinates scaled by the current size of the
// entity
vec2 get_bounding_box(const Motion &motion) {
  // abs is to avoid negative scale due to the facing direction.
  return {abs(motion.scale.x), abs(motion.scale.y)};
}

static vec2 get_collision_box(const Motion &motion) {
  vec2 box = get_bounding_box(motion);
  box *= motion.hitbox_scale;
  return box;
}

bool collides(const Motion &motion1, const Motion &motion2) {
  const vec2 half1 = get_collision_box(motion1) * 0.5f;
  const vec2 half2 = get_collision_box(motion2) * 0.5f;
  const vec2 delta = abs(motion1.position - motion2.position);
  return delta.x < (half1.x + half2.x) && delta.y < (half1.y + half2.y);
}

static bool rect_ellipse_collision(vec2 rect_center, vec2 rect_half,
                                   vec2 ellipse_center, float half_w,
                                   float half_h) {
  vec2 rel_rect_center = rect_center - ellipse_center;

  float low_x = (rel_rect_center.x - rect_half.x) / half_w;
  float high_x = (rel_rect_center.x + rect_half.x) / half_w;
  float low_y = (rel_rect_center.y - rect_half.y) / half_h;
  float high_y = (rel_rect_center.y + rect_half.y) / half_h;

  float closest_x = std::clamp(0.0f, low_x, high_x);
  float closest_y = std::clamp(0.0f, low_y, high_y);

  return (closest_x * closest_x + closest_y * closest_y) <= 1.0f;
}

static bool rect_polygon_collision(vec2 rect_center, vec2 rect_half,
                                    const CollisionShape &shape) {
  if (shape.polygon_points.empty()) return false;
  float min_x = shape.x + shape.polygon_points[0].x;
  float max_x = min_x;
  float min_y = shape.y + shape.polygon_points[0].y;
  float max_y = min_y;
  for (const auto &pt : shape.polygon_points) {
    min_x = std::min(min_x, shape.x + pt.x);
    max_x = std::max(max_x, shape.x + pt.x);
    min_y = std::min(min_y, shape.y + pt.y);
    max_y = std::max(max_y, shape.y + pt.y);
  }
  return rect_center.x + rect_half.x > min_x && rect_center.x - rect_half.x < max_x &&
         rect_center.y + rect_half.y > min_y && rect_center.y - rect_half.y < max_y;
}

static std::vector<vec2> get_world_mesh(const Motion &motion,
                                        const std::vector<vec2> &local_verts) {
  vec2 box = get_collision_box(motion);
  std::vector<vec2> world;
  world.reserve(local_verts.size());
  for (const auto &v : local_verts)
    world.push_back(motion.position + vec2{v.x * box.x, v.y * box.y});
  return world;
}

static bool sat_mesh_aabb(const std::vector<vec2> &poly, vec2 box_center,
                          vec2 box_half) {
  int n = (int)poly.size();
  for (int i = 0; i < n; i++) {
    vec2 edge = poly[(i + 1) % n] - poly[i];
    vec2 axis = {-edge.y, edge.x};
    float len = glm::length(axis);
    if (len < 0.0001f) continue;
    axis /= len;
    float poly_min = std::numeric_limits<float>::max();
    float poly_max = -poly_min;
    for (const auto &v : poly) {
      float p = glm::dot(axis, v);
      poly_min = std::min(poly_min, p);
      poly_max = std::max(poly_max, p);
    }
    float c = glm::dot(axis, box_center);
    float r = box_half.x * std::abs(axis.x) + box_half.y * std::abs(axis.y);
    if (poly_max < c - r || c + r < poly_min) return false;
  }
  for (int a = 0; a < 2; a++) {
    vec2 axis = (a == 0) ? vec2{1, 0} : vec2{0, 1};
    float poly_min = std::numeric_limits<float>::max();
    float poly_max = -poly_min;
    for (const auto &v : poly) {
      float p = glm::dot(axis, v);
      poly_min = std::min(poly_min, p);
      poly_max = std::max(poly_max, p);
    }
    float c = glm::dot(axis, box_center);
    float r = (a == 0) ? box_half.x : box_half.y;
    if (poly_max < c - r || c + r < poly_min) return false;
  }
  return true;
}

static bool check_static_collision(const Motion &motion, vec2 feet_offset,
                                   vec2 feet_size) {
  vec2 feet_center = motion.position + feet_offset;
  vec2 feet_half = feet_size * 0.5f;

  const TileMap &map = tilemap_system.get_map();

  for (const auto &shape : map.collisions) {
    if (shape.type == CollisionShape::Type::ELLIPSE) {
      vec2 ellipse_center = {shape.x + shape.width * 0.5f,
                             shape.y + shape.height * 0.5f};
      float half_w = shape.width * 0.5f;
      float half_h = shape.height * 0.5f;

      if (rect_ellipse_collision(feet_center, feet_half, ellipse_center, half_w,
                                 half_h)) {
        return true;
      }
    } else if (shape.type == CollisionShape::Type::POLYGON) {
      if (rect_polygon_collision(feet_center, feet_half, shape)) {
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

    if (registry.players.has(entity) || registry.enemies.has(entity)) {
      vec2 feet_offset = {0.f, motion.scale.y * 0.25f};
      vec2 feet_size = {motion.scale.x * 0.6f, motion.scale.y * 0.5f};

      Motion test_motion = motion;
      test_motion.position = new_pos;

      if (check_static_collision(test_motion, feet_offset, feet_size)) {
        test_motion.position = {motion.position.x +
                                    motion.velocity.x * step_seconds,
                                motion.position.y};
        if (check_static_collision(test_motion, feet_offset, feet_size)) {
          test_motion.position.x = motion.position.x;
        }

        test_motion.position.y =
            motion.position.y + motion.velocity.y * step_seconds;
        if (check_static_collision(test_motion, feet_offset, feet_size)) {
          test_motion.position.y = motion.position.y;
        }

        new_pos = test_motion.position;
      }
    }

    motion.position = new_pos;
  }

  const TileMap &map = tilemap_system.get_map();
  float map_w = (float)(map.width * map.tile_width);
  float map_h = (float)(map.height * map.tile_height);

  if (!registry.players.entities.empty()) {
    Entity player_entity = registry.players.entities.front();
    Motion &motion = registry.motions.get(player_entity);
    vec2 sprite_half = get_collision_box(motion) * 0.5f;

    if (map_w >= 2.f * sprite_half.x && map_h >= 2.f * sprite_half.y) {
      motion.position.x =
          std::clamp(motion.position.x, sprite_half.x, map_w - sprite_half.x);
      motion.position.y =
          std::clamp(motion.position.y, sprite_half.y, map_h - sprite_half.y);
    }
  }

  ComponentContainer<Motion> &motion_container = registry.motions;
  for (uint i = 0; i < motion_container.components.size(); i++) {
    Motion &motion_i = motion_container.components[i];
    Entity entity_i = motion_container.entities[i];

    for (uint j = i + 1; j < motion_container.components.size(); j++) {
      Motion &motion_j = motion_container.components[j];
      Entity entity_j = motion_container.entities[j];
      if (registry.enemies.has(entity_i) && registry.enemies.has(entity_j)) {
        if (collides(motion_i, motion_j)) {
          const vec2 half_i = get_collision_box(motion_i) * 0.5f;
          const vec2 half_j = get_collision_box(motion_j) * 0.5f;
          vec2 delta = motion_i.position - motion_j.position;
          float len = glm::length(delta);
          vec2 push = (len > 0.01f) ? delta / len : vec2{1.f, 0.f};
          float overlap_x = (half_i.x + half_j.x) - std::abs(delta.x);
          float overlap_y = (half_i.y + half_j.y) - std::abs(delta.y);
          float sep = std::min(overlap_x, overlap_y) * 0.5f;
          motion_i.position += push * sep;
          motion_j.position -= push * sep;
        }
      } else {
        bool did_collide = false;
        if (registry.collisionMeshes.has(entity_i)) {
          auto world_verts = get_world_mesh(
              motion_i, registry.collisionMeshes.get(entity_i).vertices);
          did_collide = sat_mesh_aabb(world_verts, motion_j.position,
                                      get_collision_box(motion_j) * 0.5f);
        } else if (registry.collisionMeshes.has(entity_j)) {
          auto world_verts = get_world_mesh(
              motion_j, registry.collisionMeshes.get(entity_j).vertices);
          did_collide = sat_mesh_aabb(world_verts, motion_i.position,
                                      get_collision_box(motion_i) * 0.5f);
        } else {
          did_collide = collides(motion_i, motion_j);
        }
        if (did_collide) {
          registry.collisions.emplace_with_duplicates(entity_i, entity_j);
          registry.collisions.emplace_with_duplicates(entity_j, entity_i);
        }
      }
    }
  }
}
