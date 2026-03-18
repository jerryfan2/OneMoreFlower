// internal
#include "physics_system.hpp"
#include "tilemap_system.hpp"
#include "tinyECS/registry.hpp"

#include "common.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

static bool ignores_physical_collisions(Entity entity) {
  return registry.enemies.has(entity) &&
         registry.enemies.get(entity).etype == EnemyType::BAT;
}

static void get_static_collision_rect(Entity entity, const Motion &motion,
                                      vec2 &out_center, vec2 &out_half) {
  out_half = get_collision_box(motion) * 0.5f;
  out_center = motion.position;
  if (registry.players.has(entity)) {
    const float full_h = out_half.y * 2.f;
    out_half.y = full_h * 0.125f;    // bottom quarter height / 2
    out_center.y += full_h * 0.375f; // center of bottom quarter
  }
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

static bool sat_mesh_aabb(const std::vector<vec2> &poly, vec2 box_center,
                          vec2 box_half);

static bool rect_polygon_collision(vec2 rect_center, vec2 rect_half,
                                   const CollisionShape &shape) {
  if (shape.polygon_points.empty())
    return false;

  std::vector<vec2> poly;
  poly.reserve(shape.polygon_points.size());
  for (const auto &pt : shape.polygon_points) {
    poly.push_back({shape.x + pt.x, shape.y + pt.y});
  }
  return sat_mesh_aabb(poly, rect_center, rect_half);
}

static float point_segment_distance_sq(vec2 p, vec2 a, vec2 b) {
  vec2 ab = b - a;
  float ab_len_sq = glm::dot(ab, ab);
  float t = glm::dot(p - a, ab) / ab_len_sq;
  t = std::clamp(t, 0.f, 1.f);
  vec2 closest = a + ab * t;
  vec2 d = p - closest;
  return glm::dot(d, d);
}

static bool get_static_slide_tangent(vec2 rect_center, vec2 rect_half,
                                     vec2 move_dir, vec2 &out_tangent) {
  const TileMap &map = tilemap_system.get_map();
  float best_dist_sq = std::numeric_limits<float>::max();
  bool found = false;

  auto try_tangent = [&](vec2 tangent, float d_sq) {
    if (d_sq >= best_dist_sq)
      return;
    best_dist_sq = d_sq;
    if (glm::dot(tangent, move_dir) < 0.f)
      tangent = -tangent;
    out_tangent = tangent;
    found = true;
  };

  for (const auto &shape : map.collisions) {
    if (shape.type == CollisionShape::Type::POLYGON &&
        !shape.polygon_points.empty()) {
      if (!rect_polygon_collision(rect_center, rect_half, shape))
        continue;

      const int n = (int)shape.polygon_points.size();
      for (int i = 0; i < n; ++i) {
        vec2 a = {shape.x + shape.polygon_points[i].x,
                  shape.y + shape.polygon_points[i].y};
        vec2 b = {shape.x + shape.polygon_points[(i + 1) % n].x,
                  shape.y + shape.polygon_points[(i + 1) % n].y};
        vec2 edge = b - a;
        float len = glm::length(edge);
        try_tangent(edge / len, point_segment_distance_sq(rect_center, a, b));
      }

    } else if (shape.type == CollisionShape::Type::ELLIPSE) {
      vec2 ellipse_center = {shape.x + shape.width * 0.5f,
                             shape.y + shape.height * 0.5f};
      float half_w = shape.width * 0.5f, half_h = shape.height * 0.5f;
      if (!rect_ellipse_collision(rect_center, rect_half, ellipse_center,
                                  half_w, half_h))
        continue;

      vec2 rel = rect_center - ellipse_center;
      vec2 normal = {rel.x / (half_w * half_w), rel.y / (half_h * half_h)};
      float nlen = glm::length(normal);

      vec2 tangent = {-normal.y / nlen, normal.x / nlen};
      try_tangent(tangent, glm::dot(rel, rel));
    }
  }

  return found;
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
    if (poly_max < c - r || c + r < poly_min)
      return false;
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
    if (poly_max < c - r || c + r < poly_min)
      return false;
  }
  return true;
}

static bool check_static_collision(Entity entity, const Motion &motion) {
  if (ignores_physical_collisions(entity)) {
    return false;
  }

  vec2 collision_center, collision_half;
  get_static_collision_rect(entity, motion, collision_center, collision_half);

  const TileMap &map = tilemap_system.get_map();

  for (const auto &shape : map.collisions) {
    if (shape.type == CollisionShape::Type::ELLIPSE) {
      vec2 ellipse_center = {shape.x + shape.width * 0.5f,
                             shape.y + shape.height * 0.5f};
      float half_w = shape.width * 0.5f;
      float half_h = shape.height * 0.5f;

      if (rect_ellipse_collision(collision_center, collision_half,
                                 ellipse_center, half_w, half_h)) {
        return true;
      }
    } else if (shape.type == CollisionShape::Type::POLYGON) {
      if (rect_polygon_collision(collision_center, collision_half, shape)) {
        return true;
      }
    }
  }

  return false;
}

void PhysicsSystem::step(float elapsed_ms) {
  // Move each entity that has motion based on velocity
  auto &motion_registry = registry.motions;
  std::vector<Entity> blocked_projectiles;

  const TileMap& map = tilemap_system.get_map();
  float map_w = (float)(map.width * map.tile_width);
  float map_h = (float)(map.height * map.tile_height);

  for (uint i = 0; i < motion_registry.size(); i++) {
    Motion &motion = motion_registry.components[i];
    Entity entity = motion_registry.entities[i];
    float step_seconds = elapsed_ms / 1000.f;

    if (!motion.is_receiving_input && motion.linear_damping > 0.f) {
      float damping_factor = std::clamp(1.f - step_seconds * motion.linear_damping, 0.f, 1.f);
      motion.velocity *= damping_factor;
      
      if (glm::length(motion.velocity) < 1.f) {
        motion.velocity = {0.f, 0.f};
      }
    }

    vec2 new_pos = motion.position;
    new_pos.x += motion.velocity.x * step_seconds;
    new_pos.y += motion.velocity.y * step_seconds;

    if (registry.projectiles.has(entity)) {
      Motion test_motion = motion;
      test_motion.position = new_pos;
      if (check_static_collision(entity, test_motion)) {
        blocked_projectiles.push_back(entity);
        continue;
      }
    } else if (registry.players.has(entity) || registry.enemies.has(entity)) {
      Motion test_motion = motion;
      test_motion.position = new_pos;

      if (check_static_collision(entity, test_motion)) {
        bool blocked_x = false;
        bool blocked_y = false;

        test_motion.position = {motion.position.x +
                                    motion.velocity.x * step_seconds,
                                motion.position.y};
        if (check_static_collision(entity, test_motion)) {
          test_motion.position.x = motion.position.x;
          blocked_x = true;
        }

        test_motion.position.y =
            motion.position.y + motion.velocity.y * step_seconds;
        if (check_static_collision(entity, test_motion)) {
          test_motion.position.y = motion.position.y;
          blocked_y = true;
        }

        // When pushing into polygon edges, keep moving by sliding along
        // the nearest polygon edge tangent.
        if (blocked_x || blocked_y) {
          float speed = glm::length(motion.velocity);
          Motion probe_motion = motion;
          probe_motion.position = new_pos; // attempted position that collided
          vec2 rect_center, rect_half;
          get_static_collision_rect(entity, probe_motion, rect_center,
                                    rect_half);
          vec2 tangent = {0.f, 0.f};
          if (get_static_slide_tangent(rect_center, rect_half,
                                       motion.velocity / speed, tangent)) {
            Motion slide_motion = motion;
            slide_motion.position =
                motion.position + tangent * speed * step_seconds;
            if (!check_static_collision(entity, slide_motion)) {
              test_motion.position = slide_motion.position;
            }
          }
        }

        new_pos = test_motion.position;
      }
    }

    motion.position = new_pos;

    vec2 sprite_half = get_collision_box(motion) * 0.5f;

    if (map_w >= 2.f * sprite_half.x && map_h >= 2.f * sprite_half.y) {
        const vec2 unclamped_position = motion.position;
        motion.position.x =
            std::clamp(motion.position.x, sprite_half.x, map_w - sprite_half.x);
        motion.position.y =
            std::clamp(motion.position.y, sprite_half.y, map_h - sprite_half.y);
        if (registry.projectiles.has(entity) &&
            (motion.position.x != unclamped_position.x ||
             motion.position.y != unclamped_position.y)) {
          blocked_projectiles.push_back(entity);
          continue;
        }
    }

    if (registry.projectiles.has(entity)) {
      Projectile &projectile = registry.projectiles.get(entity);
      if (projectile.align_to_velocity &&
          glm::length(motion.velocity) > 0.01f) {
        motion.angle = std::atan2(motion.velocity.y, motion.velocity.x) *
                       180.f / (float)M_PI;
      } else {
        motion.angle += projectile.spin_speed_deg_per_s * step_seconds;
      }

      if (projectile.shadow_entity.is_valid() &&
          registry.motions.has(projectile.shadow_entity)) {
        Motion &shadow_motion = registry.motions.get(projectile.shadow_entity);
        shadow_motion.position = motion.position + vec2{0.f, 4.f};
        shadow_motion.angle = motion.angle;
      }
    }
  }

  for (Entity projectile_entity : blocked_projectiles) {
    if (!registry.projectiles.has(projectile_entity)) {
      continue;
    }
    const Entity shadow_entity = registry.projectiles.get(projectile_entity).shadow_entity;
    registry.remove_all_components_of(projectile_entity);
    if (shadow_entity.is_valid()) {
      registry.remove_all_components_of(shadow_entity);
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
        if (ignores_physical_collisions(entity_i) ||
            ignores_physical_collisions(entity_j)) {
          continue;
        }
        if (collides(motion_i, motion_j)) {
          const vec2 half_i = get_collision_box(motion_i) * 0.5f;
          const vec2 half_j = get_collision_box(motion_j) * 0.5f;
          vec2 delta = motion_i.position - motion_j.position;
          float len = glm::length(delta);
          vec2 push = (len > 0.01f) ? delta / len : vec2{1.f, 0.f};
          float overlap_x = (half_i.x + half_j.x) - std::abs(delta.x);
          float overlap_y = (half_i.y + half_j.y) - std::abs(delta.y);
          float sep = std::min(overlap_x, overlap_y) * 0.5f;
          
          vec2 new_pos_i = motion_i.position + push * sep;
          Motion test_i = motion_i;
          test_i.position = new_pos_i;
          if (!check_static_collision(entity_i, test_i)) {
            motion_i.position = new_pos_i;
          }

          vec2 new_pos_j = motion_j.position - push * sep;
          Motion test_j = motion_j;
          test_j.position = new_pos_j;
          if (!check_static_collision(entity_j, test_j)) {
            motion_j.position = new_pos_j;
          }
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
