// internal
#include "physics_system.hpp"
#include "render_system.hpp"
#include "tilemap_system.hpp"
#include "tinyECS/registry.hpp"

#include "common.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {
constexpr float ROLL_WALL_BOUNCE_SPEED = 60.f;
constexpr float ROLL_WALL_BOUNCE_DURATION_MS = 175.f;
constexpr float ROLL_WALL_BOUNCE_DAMPING = 3.5f;
constexpr float ROLL_WALL_SHAKE_DURATION_MS = 110.f;
constexpr float ROLL_WALL_SHAKE_INTENSITY = 1.4f;
constexpr float ROLL_WALL_SHAKE_FREQUENCY = 36.f;
constexpr float ROLL_WALL_SHAKE_VERTICAL_SCALE = 0.1f;
}

void PhysicsSystem::init(RenderSystem *renderer) { render_system = renderer; }

static bool ignores_physical_collisions(Entity entity) {
  if (!registry.enemies.has(entity)) return false;
  const Enemy& e = registry.enemies.get(entity);
  return e.etype == EnemyType::BAT || e.is_passive;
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

static bool rect_rect_collision(vec2 a_center, vec2 a_half, vec2 b_center,
                                vec2 b_half) {
  const vec2 delta = abs(a_center - b_center);
  return delta.x < (a_half.x + b_half.x) && delta.y < (a_half.y + b_half.y);
}

static bool point_in_polygon(vec2 p, const std::vector<vec2> &poly) {
  bool inside = false;
  const int n = (int)poly.size();
  for (int i = 0, j = n - 1; i < n; j = i++) {
    const vec2 &a = poly[i];
    const vec2 &b = poly[j];
    const bool crosses =
        ((a.y > p.y) != (b.y > p.y)) &&
        (p.x < (b.x - a.x) * (p.y - a.y) / ((b.y - a.y) + 1e-6f) + a.x);
    if (crosses)
      inside = !inside;
  }
  return inside;
}

static float cross2(vec2 a, vec2 b) { return a.x * b.y - a.y * b.x; }

static bool segments_intersect(vec2 p1, vec2 p2, vec2 q1, vec2 q2) {
  const vec2 r = p2 - p1;
  const vec2 s = q2 - q1;
  const float denom = cross2(r, s);
  const float numer_u = cross2(q1 - p1, r);
  const float numer_t = cross2(q1 - p1, s);
  constexpr float eps = 1e-5f;

  if (std::abs(denom) < eps) {
    if (std::abs(numer_u) >= eps || std::abs(numer_t) >= eps)
      return false;

    const float rr = glm::dot(r, r);
    if (rr < eps)
      return glm::dot(q1 - p1, q1 - p1) < eps ||
             glm::dot(q2 - p1, q2 - p1) < eps;

    float t0 = glm::dot(q1 - p1, r) / rr;
    float t1 = glm::dot(q2 - p1, r) / rr;
    if (t0 > t1)
      std::swap(t0, t1);
    return t0 <= 1.f + eps && t1 >= -eps;
  }

  const float t = numer_t / denom;
  const float u = numer_u / denom;
  return t >= -eps && t <= 1.f + eps && u >= -eps && u <= 1.f + eps;
}

static bool polygon_polygon_collision(const std::vector<vec2> &a,
                                      const std::vector<vec2> &b) {
  if (a.empty() || b.empty())
    return false;

  for (int i = 0; i < (int)a.size(); ++i) {
    const vec2 a0 = a[i];
    const vec2 a1 = a[(i + 1) % a.size()];
    for (int j = 0; j < (int)b.size(); ++j) {
      const vec2 b0 = b[j];
      const vec2 b1 = b[(j + 1) % b.size()];
      if (segments_intersect(a0, a1, b0, b1))
        return true;
    }
  }

  return point_in_polygon(a[0], b) || point_in_polygon(b[0], a);
}

static bool point_in_ellipse(vec2 p, vec2 center, float half_w, float half_h) {
  const vec2 rel = p - center;
  const float x = rel.x / half_w;
  const float y = rel.y / half_h;
  return x * x + y * y <= 1.f;
}

static bool segment_ellipse_intersection(vec2 a, vec2 b, vec2 center,
                                         float half_w, float half_h) {
  const vec2 p0 = {(a.x - center.x) / half_w, (a.y - center.y) / half_h};
  const vec2 p1 = {(b.x - center.x) / half_w, (b.y - center.y) / half_h};
  const vec2 d = p1 - p0;

  const float qa = glm::dot(d, d);
  const float qb = 2.f * glm::dot(p0, d);
  const float qc = glm::dot(p0, p0) - 1.f;

  if (qa <= 1e-6f)
    return qc <= 0.f;

  const float disc = qb * qb - 4.f * qa * qc;
  if (disc < 0.f)
    return false;

  const float sqrt_disc = std::sqrt(disc);
  const float inv = 0.5f / qa;
  const float t0 = (-qb - sqrt_disc) * inv;
  const float t1 = (-qb + sqrt_disc) * inv;
  return (t0 >= 0.f && t0 <= 1.f) || (t1 >= 0.f && t1 <= 1.f);
}

static bool polygon_ellipse_collision(const std::vector<vec2> &poly,
                                      vec2 ellipse_center, float half_w,
                                      float half_h) {
  if (poly.empty())
    return false;

  for (const vec2 &v : poly) {
    if (point_in_ellipse(v, ellipse_center, half_w, half_h))
      return true;
  }

  for (int i = 0; i < (int)poly.size(); ++i) {
    if (segment_ellipse_intersection(poly[i], poly[(i + 1) % poly.size()],
                                     ellipse_center, half_w, half_h)) {
      return true;
    }
  }

  return point_in_polygon(ellipse_center, poly);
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

static vec2 closest_point_on_segment(vec2 p, vec2 a, vec2 b,
                                     float *out_t = nullptr) {
  vec2 ab = b - a;
  const float ab_len_sq = glm::dot(ab, ab);
  if (ab_len_sq <= 1e-6f) {
    if (out_t)
      *out_t = 0.f;
    return a;
  }
  float t = glm::dot(p - a, ab) / ab_len_sq;
  t = std::clamp(t, 0.f, 1.f);
  if (out_t)
    *out_t = t;
  return a + ab * t;
}

static vec2 closest_point_on_polygon_to_ellipse(
    const std::vector<vec2> &poly, vec2 ellipse_center, float half_w,
    float half_h) {
  vec2 best_point = ellipse_center;
  float best_dist_sq = std::numeric_limits<float>::max();

  for (int i = 0; i < (int)poly.size(); ++i) {
    const vec2 a = poly[i];
    const vec2 b = poly[(i + 1) % poly.size()];
    const vec2 a_norm = {(a.x - ellipse_center.x) / half_w,
                         (a.y - ellipse_center.y) / half_h};
    const vec2 b_norm = {(b.x - ellipse_center.x) / half_w,
                         (b.y - ellipse_center.y) / half_h};
    float t = 0.f;
    const vec2 closest_norm =
        closest_point_on_segment({0.f, 0.f}, a_norm, b_norm, &t);
    const float dist_sq = glm::dot(closest_norm, closest_norm);
    if (dist_sq < best_dist_sq) {
      best_dist_sq = dist_sq;
      best_point = a + (b - a) * t;
    }
  }

  return best_point;
}

struct SlideContact {
  vec2 tangent = {0.f, 0.f};
  vec2 normal = {0.f, 0.f};
  bool allow_opposite_tangent = false;
};

static bool get_static_slide_contact(vec2 rect_center, vec2 rect_half,
                                     vec2 move_dir, SlideContact &out_contact) {
  const TileMap &map = tilemap_system.get_map();
  float best_dist_sq = std::numeric_limits<float>::max();
  bool found = false;

  auto try_contact = [&](vec2 tangent, vec2 normal, float d_sq,
                         bool allow_opposite_tangent) {
    if (d_sq >= best_dist_sq)
      return;
    best_dist_sq = d_sq;
    if (glm::dot(tangent, move_dir) < 0.f)
      tangent = -tangent;
    if (glm::length(normal) > 1e-6f)
      normal = glm::normalize(normal);
    else
      normal = {-tangent.y, tangent.x};
    if (glm::dot(normal, move_dir) > 0.f)
      normal = -normal;
    out_contact.tangent = tangent;
    out_contact.normal = normal;
    out_contact.allow_opposite_tangent = allow_opposite_tangent;
    found = true;
  };

  for (const auto &shape : map.collisions) {
    if (shape.type == CollisionShape::Type::RECT) {
      continue;
    } else if (shape.type == CollisionShape::Type::POLYGON &&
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
        if (len <= 1e-6f)
          continue;
        vec2 closest = closest_point_on_segment(rect_center, a, b);
        vec2 normal = rect_center - closest;
        try_contact(edge / len, normal,
                    point_segment_distance_sq(rect_center, a, b), false);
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
      if (nlen <= 1e-6f)
        continue;
      vec2 tangent = {-normal.y / nlen, normal.x / nlen};
      try_contact(tangent, normal, glm::dot(rel, rel), true);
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

static std::vector<vec2> clip_polygon_bottom(const std::vector<vec2> &poly,
                                             float min_y) {
  std::vector<vec2> clipped;
  if (poly.empty())
    return clipped;

  auto inside = [min_y](const vec2 &v) { return v.y >= min_y; };
  auto intersect = [min_y](const vec2 &a, const vec2 &b) {
    const float dy = b.y - a.y;
    const float t = (std::abs(dy) > 1e-6f) ? (min_y - a.y) / dy : 0.f;
    return vec2{a.x + (b.x - a.x) * t, min_y};
  };

  for (int i = 0; i < (int)poly.size(); ++i) {
    const vec2 &curr = poly[i];
    const vec2 &next = poly[(i + 1) % poly.size()];
    const bool curr_inside = inside(curr);
    const bool next_inside = inside(next);

    if (curr_inside && next_inside) {
      clipped.push_back(next);
    } else if (curr_inside && !next_inside) {
      clipped.push_back(intersect(curr, next));
    } else if (!curr_inside && next_inside) {
      clipped.push_back(intersect(curr, next));
      clipped.push_back(next);
    }
  }

  return clipped;
}

static std::vector<vec2> get_static_collision_mesh(Entity entity,
                                                   const Motion &motion) {
  std::vector<vec2> local_verts = registry.collisionMeshes.get(entity).vertices;
  local_verts = clip_polygon_bottom(local_verts, 0.25f);
  return get_world_mesh(motion, local_verts);
}

static bool shape_collision_with_mesh(const CollisionShape &shape,
                                      const std::vector<vec2> &mesh) {
  if (shape.type == CollisionShape::Type::RECT) {
    const vec2 rect_center = {shape.x + shape.width * 0.5f,
                              shape.y + shape.height * 0.5f};
    const vec2 rect_half = {shape.width * 0.5f, shape.height * 0.5f};
    return sat_mesh_aabb(mesh, rect_center, rect_half);
  }

  if (shape.type == CollisionShape::Type::ELLIPSE) {
    const vec2 ellipse_center = {shape.x + shape.width * 0.5f,
                                 shape.y + shape.height * 0.5f};
    return polygon_ellipse_collision(mesh, ellipse_center, shape.width * 0.5f,
                                     shape.height * 0.5f);
  }

  if (shape.type == CollisionShape::Type::POLYGON &&
      !shape.polygon_points.empty()) {
    std::vector<vec2> poly;
    poly.reserve(shape.polygon_points.size());
    for (const auto &pt : shape.polygon_points) {
      poly.push_back({shape.x + pt.x, shape.y + pt.y});
    }
    return polygon_polygon_collision(mesh, poly);
  }

  return false;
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
  const bool use_player_mesh =
      registry.players.has(entity) && registry.collisionMeshes.has(entity);
  std::vector<vec2> world_mesh;
  if (use_player_mesh) {
    world_mesh = get_static_collision_mesh(entity, motion);
  }
  get_static_collision_rect(entity, motion, collision_center, collision_half);

  const TileMap &map = tilemap_system.get_map();

  for (const auto &shape : map.collisions) {
    if (use_player_mesh) {
      if (shape_collision_with_mesh(shape, world_mesh)) {
        return true;
      }
      continue;
    }

    if (shape.type == CollisionShape::Type::RECT) {
      vec2 shape_center = {shape.x + shape.width * 0.5f,
                           shape.y + shape.height * 0.5f};
      vec2 shape_half = {shape.width * 0.5f, shape.height * 0.5f};
      if (rect_rect_collision(collision_center, collision_half, shape_center,
                              shape_half)) {
        return true;
      }
    } else if (shape.type == CollisionShape::Type::ELLIPSE) {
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

static bool get_static_slide_contact(Entity entity, const Motion &motion,
                                     vec2 move_dir, SlideContact &out_contact) {
  if (!(registry.players.has(entity) && registry.collisionMeshes.has(entity))) {
    vec2 rect_center, rect_half;
    get_static_collision_rect(entity, motion, rect_center, rect_half);
    return get_static_slide_contact(rect_center, rect_half, move_dir,
                                    out_contact);
  }

  const TileMap &map = tilemap_system.get_map();
  const auto world_mesh = get_static_collision_mesh(entity, motion);
  float best_dist_sq = std::numeric_limits<float>::max();
  bool found = false;

  auto try_contact = [&](vec2 tangent, vec2 normal, float d_sq,
                         bool allow_opposite_tangent) {
    if (d_sq >= best_dist_sq)
      return;
    best_dist_sq = d_sq;
    if (glm::dot(tangent, move_dir) < 0.f)
      tangent = -tangent;
    if (glm::length(normal) > 1e-6f)
      normal = glm::normalize(normal);
    else
      normal = {-tangent.y, tangent.x};
    if (glm::dot(normal, move_dir) > 0.f)
      normal = -normal;
    out_contact.tangent = tangent;
    out_contact.normal = normal;
    out_contact.allow_opposite_tangent = allow_opposite_tangent;
    found = true;
  };

  for (const auto &shape : map.collisions) {
    if (!shape_collision_with_mesh(shape, world_mesh))
      continue;

    if (shape.type == CollisionShape::Type::RECT) {
      continue;
    } else if (shape.type == CollisionShape::Type::POLYGON &&
               !shape.polygon_points.empty()) {
      const int n = (int)shape.polygon_points.size();
      for (int i = 0; i < n; ++i) {
        vec2 a = {shape.x + shape.polygon_points[i].x,
                  shape.y + shape.polygon_points[i].y};
        vec2 b = {shape.x + shape.polygon_points[(i + 1) % n].x,
                  shape.y + shape.polygon_points[(i + 1) % n].y};
        vec2 edge = b - a;
        const float len = glm::length(edge);
        if (len > 1e-6f) {
          vec2 closest = closest_point_on_segment(motion.position, a, b);
          vec2 normal = motion.position - closest;
          try_contact(edge / len, normal,
                      point_segment_distance_sq(motion.position, a, b), false);
        }
      }
    } else if (shape.type == CollisionShape::Type::ELLIPSE) {
      const vec2 ellipse_center = {shape.x + shape.width * 0.5f,
                                   shape.y + shape.height * 0.5f};
      const float half_w = std::max(shape.width * 0.5f, 1e-6f);
      const float half_h = std::max(shape.height * 0.5f, 1e-6f);
      const vec2 contact_point = closest_point_on_polygon_to_ellipse(
          world_mesh, ellipse_center, half_w, half_h);
      const vec2 rel = contact_point - ellipse_center;
      vec2 normal = {rel.x / (half_w * half_w), rel.y / (half_h * half_h)};
      const float nlen = glm::length(normal);
      if (nlen > 1e-6f) {
        vec2 tangent = {-normal.y / nlen, normal.x / nlen};
        try_contact(tangent, normal, glm::dot(rel, rel), true);
      }
    }
  }

  return found;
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

        bool bounced_off_roll_collision = false;
        if (registry.players.has(entity) && registry.dodgeRolls.has(entity) &&
            (blocked_x || blocked_y)) {
          vec2 bounce_dir = {0.f, 0.f};
          if (glm::length(motion.velocity) > 1e-4f) {
            bounce_dir = -glm::normalize(motion.velocity);
          } else {
            bounce_dir = -registry.dodgeRolls.get(entity).direction;
          }

          registry.dodgeRolls.remove(entity);

          if (!registry.dodgeRollCooldowns.has(entity)) {
            registry.dodgeRollCooldowns.emplace(entity).timer_ms = 200.f;
          }

          if (registry.colors.has(entity)) {
            registry.colors.get(entity) = PLAYER_COLOR;
          }

          if (registry.spriteSheets.has(entity)) {
            SpriteSheet &ss = registry.spriteSheets.get(entity);
            Player &player = registry.players.get(entity);
            ss.row = player.facing_row;
            ss.flip_x = player.facing_left;
            ss.total_rows = 4;
            ss.total_cols = 4;
            ss.col = 0;
            ss.frame_count = 1;
            ss.frame_time_ms = 140.f;
            ss.elapsed_time_ms = 0.f;
            ss.loop = true;
            ss.is_finished = false;
          }

          if (registry.knockbacks.has(entity)) {
            registry.knockbacks.remove(entity);
          }

          Knockback &kb = registry.knockbacks.emplace(entity);
          kb.duration_ms = ROLL_WALL_BOUNCE_DURATION_MS;
          kb.velocity = bounce_dir * ROLL_WALL_BOUNCE_SPEED;
          motion.velocity = kb.velocity;
          motion.linear_damping = ROLL_WALL_BOUNCE_DAMPING;
          motion.is_receiving_input = false;
          test_motion.position = motion.position;
          new_pos = motion.position;
          bounced_off_roll_collision = true;

          if (render_system) {
            render_system->startScreenShake(ROLL_WALL_SHAKE_DURATION_MS,
                                           ROLL_WALL_SHAKE_INTENSITY,
                                           ROLL_WALL_SHAKE_FREQUENCY,
                                           ROLL_WALL_SHAKE_VERTICAL_SCALE);
          }
        }

        // When pushing into polygon edges, keep moving by sliding along
        // the nearest polygon edge tangent.
        if (!bounced_off_roll_collision && (blocked_x || blocked_y)) {
          const vec2 desired_delta = new_pos - motion.position;
          Motion probe_motion = motion;
          probe_motion.position = new_pos;
          const float delta_len = glm::length(desired_delta);
          SlideContact contact;
          if (delta_len > 1e-6f &&
              get_static_slide_contact(entity, probe_motion,
                                       desired_delta / delta_len, contact)) {
            float tangent_amount = glm::dot(desired_delta, contact.tangent);
            if (contact.allow_opposite_tangent) {
              tangent_amount = delta_len;
            }

            const float pushout_amount =
                contact.allow_opposite_tangent ? 0.18f
                : (blocked_x && blocked_y)   ? 0.08f
                                             : 0.04f;
            const vec2 pushout = contact.normal * pushout_amount;

            if (std::abs(tangent_amount) > 1e-4f) {
              const float try_scales[] = {1.f, 0.75f, 0.5f, 0.25f};
              for (float scale : try_scales) {
                Motion slide_motion = motion;
                slide_motion.position =
                    motion.position + pushout +
                    contact.tangent * (tangent_amount * scale);
                if (!check_static_collision(entity, slide_motion)) {
                  test_motion.position = slide_motion.position;
                  break;
                }
              }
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
    Projectile &projectile = registry.projectiles.get(projectile_entity);
    if (projectile.is_boomerang) {
      projectile.is_returning = true;
      if (registry.motions.has(projectile_entity)) {
        registry.motions.get(projectile_entity).velocity = {0.f, 0.f};
      }
      continue;
    }
    const Entity shadow_entity = projectile.shadow_entity;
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
          float overlap = std::min(overlap_x, overlap_y);

          auto is_charging_mama_boar = [](Entity e) {
            if (!registry.enemies.has(e) || !registry.specialAbilities.has(e)) return false;
            const Enemy& enemy = registry.enemies.get(e);
            const SpecialAbility& ability = registry.specialAbilities.get(e);
            return enemy.etype == EnemyType::MAMA_BOAR && 
                   ability.current_type == AbilityType::CHARGE && 
                   ability.current_phase == AbilityPhase::ACTIVE;
          };

          bool i_is_charging = is_charging_mama_boar(entity_i);
          bool j_is_charging = is_charging_mama_boar(entity_j);

          float sep_i, sep_j;
          if (i_is_charging && !j_is_charging) {
            sep_i = 0.f;
            sep_j = overlap;
          } else if (!i_is_charging && j_is_charging) {
            sep_i = overlap;
            sep_j = 0.f;
          } else {
            sep_i = overlap * 0.5f;
            sep_j = overlap * 0.5f;
          }
          
          if (sep_i > 0.f) {
            vec2 new_pos_i = motion_i.position + push * sep_i;
            Motion test_i = motion_i;
            test_i.position = new_pos_i;
            if (!check_static_collision(entity_i, test_i)) {
              motion_i.position = new_pos_i;
            }
          }

          if (sep_j > 0.f) {
            vec2 new_pos_j = motion_j.position - push * sep_j;
            Motion test_j = motion_j;
            test_j.position = new_pos_j;
            if (!check_static_collision(entity_j, test_j)) {
              motion_j.position = new_pos_j;
            }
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
