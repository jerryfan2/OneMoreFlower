
#include <SDL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <glm/trigonometric.hpp>
#include <iostream>
#include <limits>

// internal
#include "render_system.hpp"
#include "tilemap_system.hpp"
#include "tinyECS/registry.hpp"

namespace {
constexpr vec2 PLAYER_BOW_SCALE = {6.f, 13.f};
constexpr vec2 PLAYER_SHIELD_SCALE = {6.f, 13.f};
constexpr vec2 PLAYER_ARROW_SCALE = {13.f, 5.f};
constexpr float BOW_ANGLE_OFFSET_DEG = 0.f;

float ease_out_cubic(float t) {
  t = std::clamp(t, 0.f, 1.f);
  const float inv = 1.f - t;
  return 1.f - inv * inv * inv;
}

bool sat_mesh_aabb(const std::vector<vec2> &poly, vec2 box_center,
                   vec2 box_half) {
  int n = (int)poly.size();
  for (int i = 0; i < n; ++i) {
    vec2 edge = poly[(i + 1) % n] - poly[i];
    vec2 axis = {-edge.y, edge.x};
    float len = glm::length(axis);
    if (len < 0.0001f)
      continue;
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

  for (int a = 0; a < 2; ++a) {
    vec2 axis = (a == 0) ? vec2{1.f, 0.f} : vec2{0.f, 1.f};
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

bool rect_ellipse_collision(vec2 rect_center, vec2 rect_half, vec2 ellipse_center,
                            float half_w, float half_h) {
  vec2 rel_rect_center = rect_center - ellipse_center;
  float low_x = (rel_rect_center.x - rect_half.x) / half_w;
  float high_x = (rel_rect_center.x + rect_half.x) / half_w;
  float low_y = (rel_rect_center.y - rect_half.y) / half_h;
  float high_y = (rel_rect_center.y + rect_half.y) / half_h;
  float closest_x = std::clamp(0.0f, low_x, high_x);
  float closest_y = std::clamp(0.0f, low_y, high_y);
  return (closest_x * closest_x + closest_y * closest_y) <= 1.0f;
}

bool rect_polygon_collision(vec2 rect_center, vec2 rect_half,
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

bool rect_rect_collision(vec2 a_center, vec2 a_half, vec2 b_center,
                         vec2 b_half) {
  const vec2 delta = abs(a_center - b_center);
  return delta.x < (a_half.x + b_half.x) && delta.y < (a_half.y + b_half.y);
}

// if the player top 3/4 overlaps with an obstacle, we assume it's below it, so render player last. otherwise, the player is behind it
bool player_top_three_quarters_overlaps_obstacle(const Motion &motion,
                                                 const TileMap &map) {
  const vec2 collision_box = {std::abs(motion.scale.x) * motion.hitbox_scale.x,
                              std::abs(motion.scale.y) * motion.hitbox_scale.y};
  const vec2 top_region_half = {collision_box.x * 0.5f, collision_box.y * 0.375f};
  const vec2 top_region_center = motion.position - vec2{0.f, collision_box.y * 0.125f};

  for (const auto &shape : map.collisions) {
    if (shape.type == CollisionShape::Type::RECT) {
      const vec2 shape_center = {shape.x + shape.width * 0.5f,
                                 shape.y + shape.height * 0.5f};
      const vec2 shape_half = {shape.width * 0.5f, shape.height * 0.5f};
      if (rect_rect_collision(top_region_center, top_region_half, shape_center,
                              shape_half)) {
        return true;
      }
    } else if (shape.type == CollisionShape::Type::ELLIPSE) {
      const vec2 ellipse_center = {shape.x + shape.width * 0.5f,
                                   shape.y + shape.height * 0.5f};
      const float half_w = shape.width * 0.5f;
      const float half_h = shape.height * 0.5f;
      if (half_w > 0.f && half_h > 0.f &&
          rect_ellipse_collision(top_region_center, top_region_half, ellipse_center,
                                 half_w, half_h)) {
        return true;
      }
    } else if (shape.type == CollisionShape::Type::POLYGON) {
      if (rect_polygon_collision(top_region_center, top_region_half, shape)) {
        return true;
      }
    }
  }

  return false;
}

vec2 world_to_screen(const mat3 &projection, vec2 world_pos) {
  vec3 clip = projection * vec3(world_pos, 1.f);
  const float screen_x = (clip.x * 0.5f + 0.5f) * VIRTUAL_W;
  const float screen_y = (0.5f - clip.y * 0.5f) * VIRTUAL_H;
  return {screen_x, screen_y};
}

RenderLayer entity_render_layer(Entity entity) {
  if (registry.renderLayers.has(entity)) {
    return registry.renderLayers.get(entity);
  }
  if (registry.renderRequests.has(entity)) {
    const auto &rr = registry.renderRequests.get(entity);
    if (rr.used_texture == TEXTURE_ASSET_ID::COMPASS_ARROW ||
        rr.used_texture == TEXTURE_ASSET_ID::SNOWBALL) {
      return RenderLayer::TOPMOST;
    }
    if (rr.used_effect == EFFECT_ASSET_ID::EGG &&
        rr.used_texture == TEXTURE_ASSET_ID::TEXTURE_COUNT) {
      return RenderLayer::TOPMOST;
    }
  }
  return RenderLayer::DEFAULT;
}

std::string beacon_name_from_layer(const std::string& layer_name) {
  if (layer_name == "beacon1" || layer_name == "beacon2" ||
      layer_name == "beacon3" || layer_name == "beacon4") {
    return layer_name;
  }

  if (layer_name.rfind("objects_beacon", 0) == 0) {
    return layer_name.substr(std::string("objects_").size());
  }

  return "";
}

bool is_beacon_layer_name(const std::string& layer_name) {
  return !beacon_name_from_layer(layer_name).empty();
}

bool try_get_beacon_layer_tint(const std::string& layer_name, vec3& out_tint,
                               bool& out_visible, float& out_whiteout) {
  const std::string beacon_name = beacon_name_from_layer(layer_name);
  if (beacon_name.empty()) {
    out_visible = true;
    out_whiteout = 0.f;
    return false;
  }

  for (Entity entity : registry.enemies.entities) {
    if (!registry.enemies.has(entity) || !registry.enemySpawnOrigins.has(entity)) {
      continue;
    }
    const Enemy& enemy = registry.enemies.get(entity);
    if (enemy.etype != EnemyType::HEALING_BEACON) {
      continue;
    }
    const EnemySpawnOrigin& origin = registry.enemySpawnOrigins.get(entity);
    if (origin.source_name != beacon_name) {
      continue;
    }

    out_visible = enemy.current_hp > 0 || registry.hitFlashes.has(entity);
    out_whiteout = registry.hitFlashes.has(entity) ? 1.f : 0.f;
    if (registry.colors.has(entity)) {
      out_tint = registry.colors.get(entity);
    } else {
      out_tint = enemy.color;
    }
    return true;
  }

  out_visible = true;
  out_whiteout = 0.f;
  return false;
}

}

void RenderSystem::drawTriggerRadius(Entity entity, const mat3 &projection) {
  if (!registry.motions.has(entity) || !registry.enemies.has(entity) || !registry.aiStates.has(entity))
    return;

  const Enemy &enemy = registry.enemies.get(entity);
  if (enemy.etype != EnemyType::BOAR && enemy.etype != EnemyType::MAMA_BOAR &&
      enemy.etype != EnemyType::FOX && enemy.etype != EnemyType::DEMON_BOSS)
    return;

  if (registry.aiStates.get(entity).state != MobState::IDLE)
    return;

  const Motion &motion = registry.motions.get(entity);

  Transform transform;
  transform.translate(motion.position);

  transform.scale({enemy.detection_radius * 2.f, enemy.detection_radius * 2.f});

  const GLuint program = (GLuint)effects[(GLuint)EFFECT_ASSET_ID::EGG];
  glUseProgram(program);
  gl_has_errors();

  const GLuint vbo = vertex_buffers[(GLuint)GEOMETRY_BUFFER_ID::EGG];
  const GLuint ibo = index_buffers[(GLuint)GEOMETRY_BUFFER_ID::EGG];
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
  gl_has_errors();

  GLint in_position_loc = glGetAttribLocation(program, "in_position");
  GLint in_color_loc = glGetAttribLocation(program, "in_color");
  glEnableVertexAttribArray(in_position_loc);
  glVertexAttribPointer(in_position_loc, 3, GL_FLOAT, GL_FALSE,
                        sizeof(ColoredVertex), (void *)0);
  glEnableVertexAttribArray(in_color_loc);
  glVertexAttribPointer(in_color_loc, 3, GL_FLOAT, GL_FALSE,
                        sizeof(ColoredVertex), (void *)sizeof(vec3));
  gl_has_errors();

  vec3 color = {0.2f, 0.2f, 0.8f};
  GLint color_uloc = glGetUniformLocation(program, "fcolor");
  glUniform3fv(color_uloc, 1, (float *)&color);

  GLint opacity_uloc = glGetUniformLocation(program, "opacity");
  if (opacity_uloc >= 0) {
      float opacity = 0.2f;
      glUniform1f(opacity_uloc, opacity);
  }

  GLuint transform_loc = glGetUniformLocation(program, "transform");
  glUniformMatrix3fv(transform_loc, 1, GL_FALSE, (float *)&transform.mat);
  GLuint projection_loc = glGetUniformLocation(program, "projection");
  glUniformMatrix3fv(projection_loc, 1, GL_FALSE, (float *)&projection);
  gl_has_errors();

  Mesh &mesh = meshes[(int)GEOMETRY_BUFFER_ID::EGG];
  glDrawElements(GL_TRIANGLES, (GLsizei)mesh.vertex_indices.size(),
                 GL_UNSIGNED_SHORT, nullptr);
  gl_has_errors();
}

void RenderSystem::drawPlayerShadow(Entity player_entity, const mat3 &projection) {
  if (!registry.motions.has(player_entity)) {
    return;
  }

  Motion &motion = registry.motions.get(player_entity);
  vec2 shadow_pos = motion.position;
  shadow_pos.y += abs(motion.scale.y) * 0.12f;
  drawWorldSprite(shadow_pos, {10.f, 3.f}, 0.f, TEXTURE_ASSET_ID::PLAYER_SHADOW,
                  projection);
}

void RenderSystem::drawWorldSprite(vec2 position, vec2 scale, float angle_deg,
                                   TEXTURE_ASSET_ID texture,
                                   const mat3 &projection, vec3 tint,
                                   float opacity) {
  drawWorldSpriteRegion(position, scale, angle_deg, texture, projection,
                        {0.f, 0.f}, {1.f, 1.f}, tint, opacity);
}

void RenderSystem::drawWorldSpriteRegion(vec2 position, vec2 scale,
                                         float angle_deg,
                                         TEXTURE_ASSET_ID texture,
                                         const mat3 &projection,
                                         vec2 uv_offset, vec2 uv_scale,
                                         vec3 tint, float opacity) {
  Transform transform;
  transform.translate(position);
  transform.rotate(radians(angle_deg));
  transform.scale(scale);

  const GLuint program = (GLuint)effects[(GLuint)EFFECT_ASSET_ID::TEXTURED];
  glUseProgram(program);
  gl_has_errors();

  const GLuint vbo = vertex_buffers[(GLuint)GEOMETRY_BUFFER_ID::SPRITE];
  const GLuint ibo = index_buffers[(GLuint)GEOMETRY_BUFFER_ID::SPRITE];
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
  gl_has_errors();

  GLint in_position_loc = glGetAttribLocation(program, "in_position");
  GLint in_texcoord_loc = glGetAttribLocation(program, "in_texcoord");
  glEnableVertexAttribArray(in_position_loc);
  glVertexAttribPointer(in_position_loc, 3, GL_FLOAT, GL_FALSE,
                        sizeof(TexturedVertex), (void *)0);
  glEnableVertexAttribArray(in_texcoord_loc);
  glVertexAttribPointer(in_texcoord_loc, 2, GL_FLOAT, GL_FALSE,
                        sizeof(TexturedVertex), (void *)sizeof(vec3));

  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, texture_gl_handles[(GLuint)texture]);
  gl_has_errors();

  GLint uv_offset_loc = glGetUniformLocation(program, "uv_offset");
  GLint uv_scale_loc = glGetUniformLocation(program, "uv_scale");
  if (uv_offset_loc >= 0)
    glUniform2fv(uv_offset_loc, 1, (float *)&uv_offset);
  if (uv_scale_loc >= 0)
    glUniform2fv(uv_scale_loc, 1, (float *)&uv_scale);

  GLint color_uloc = glGetUniformLocation(program, "fcolor");
  glUniform3fv(color_uloc, 1, (float *)&tint);

  GLint whiteout_uloc = glGetUniformLocation(program, "u_whiteout");
  if (whiteout_uloc >= 0) {
    glUniform1f(whiteout_uloc, 0.f);
  }

  GLint alpha_uloc = glGetUniformLocation(program, "u_alpha");
  if (alpha_uloc >= 0) {
    glUniform1f(alpha_uloc, 1.f);
  }
  GLint opacity_uloc = glGetUniformLocation(program, "opacity");
  if (opacity_uloc >= 0) {
    glUniform1f(opacity_uloc, opacity);
  }

  GLint transform_uloc = glGetUniformLocation(program, "transform");
  GLint projection_uloc = glGetUniformLocation(program, "projection");
  glUniformMatrix3fv(transform_uloc, 1, GL_FALSE, (float *)&transform.mat);
  glUniformMatrix3fv(projection_uloc, 1, GL_FALSE, (float *)&projection);

  GLint size = 0;
  glGetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &size);
  GLsizei num_indices = size / sizeof(uint16_t);
  glDrawElements(GL_TRIANGLES, num_indices, GL_UNSIGNED_SHORT, nullptr);
  gl_has_errors();
}

void RenderSystem::drawPlayerHeldProjectileVisuals(Entity player_entity,
                                                   const mat3 &projection,
                                                   bool front_pass) {
  if (!registry.motions.has(player_entity) || !registry.players.has(player_entity)) {
    return;
  }

  const Motion &player_motion = registry.motions.get(player_entity);
  const Player& player = registry.players.get(player_entity);
  constexpr float SHIELD_MAX_CHARGE_MS = 6000.f;

  if (world != nullptr && world->should_render_player_bouquet()) {
    vec2 aim_dir = player.attack_aim_dir;
    if (glm::length(aim_dir) < 0.001f) {
      aim_dir = {0.f, -1.f};
    } else {
      aim_dir = glm::normalize(aim_dir);
    }

    vec2 bouquet_pos = player_motion.position + vec2{6.f, -1.f};
    float bouquet_angle_deg = -18.f;
    bool bouquet_front_pass = false;

    if (std::abs(aim_dir.y) >= std::abs(aim_dir.x)) {
      if (aim_dir.y >= 0.f) {
        bouquet_pos = player_motion.position + vec2{6.f, 4.f};
        bouquet_angle_deg = 18.f;
        bouquet_front_pass = true;
      }
    } else if (aim_dir.x > 0.f) {
      bouquet_pos = player_motion.position + vec2{8.f, 0.f};
      bouquet_angle_deg = 72.f;
      bouquet_front_pass = true;
    } else {
      bouquet_pos = player_motion.position + vec2{-8.f, 0.f};
      bouquet_angle_deg = -72.f;
      bouquet_front_pass = false;
    }

    if (bouquet_front_pass == front_pass) {
      drawWorldSprite(bouquet_pos, {12.f, 12.f}, bouquet_angle_deg,
                      TEXTURE_ASSET_ID::FLOWER_BOUQUET, projection);
    }
  }

  if (player.projectile == ProjectileWeaponType::SHIELD && player.shield_raised) {
    vec2 aim_dir = player.attack_aim_dir;
    if (glm::length(aim_dir) < 0.001f) {
      aim_dir = {1.f, 0.f};
    } else {
      aim_dir = glm::normalize(aim_dir);
    }
    const float aim_angle_deg =
        std::atan2(aim_dir.y, aim_dir.x) * 180.f / (float)M_PI;
    const bool should_draw_front = aim_dir.y >= 0.f;
    if (should_draw_front == front_pass) {
      const vec2 shield_pos =
          player_motion.position + aim_dir * BowAttack::BOW_FORWARD_OFFSET;
      const float shield_charge_ratio =
          std::clamp(player.shield_charge_ms / SHIELD_MAX_CHARGE_MS, 0.f, 1.f);
      float shield_opacity = ease_out_cubic(shield_charge_ratio);
      if (shield_charge_ratio <= 0.4f) {
        const float t = (float)glfwGetTime();
        const float flicker =
            0.25f + 0.75f * (0.5f + 0.5f * std::sin(t * 11.f));
        shield_opacity *= flicker;
      }
      drawWorldSprite(shield_pos, PLAYER_SHIELD_SCALE,
                      aim_angle_deg + BOW_ANGLE_OFFSET_DEG,
                      TEXTURE_ASSET_ID::SHIELD, projection,
                      {1.f, 1.f, 1.f}, shield_opacity);
    }
    return;
  }

  if (player.projectile == ProjectileWeaponType::SHIELD) {
    return;
  }

  if (!registry.bowAttacks.has(player_entity)) {
    return;
  }

  const BowAttack &bow = registry.bowAttacks.get(player_entity);
  const float aim_angle_deg =
      std::atan2(bow.aim_dir.y, bow.aim_dir.x) * 180.f / (float)M_PI;
  const bool should_draw_front = bow.aim_dir.y >= 0.f;
  if (should_draw_front == front_pass) {
    const vec2 bow_pos =
        player_motion.position + bow.aim_dir * BowAttack::BOW_FORWARD_OFFSET;
    const auto bow_textures = [&](ProjectileWeaponType type) {
      switch (type) {
      case ProjectileWeaponType::WOOD_BOW:
        return std::pair{TEXTURE_ASSET_ID::BOW1, TEXTURE_ASSET_ID::BOW2};
      case ProjectileWeaponType::HUNTERS_BOW:
        return std::pair{TEXTURE_ASSET_ID::BOW3, TEXTURE_ASSET_ID::BOW4};
      case ProjectileWeaponType::LONGBOW:
        return std::pair{TEXTURE_ASSET_ID::BOW5, TEXTURE_ASSET_ID::BOW6};
      case ProjectileWeaponType::WAR_BOW:
        return std::pair{TEXTURE_ASSET_ID::BOW7, TEXTURE_ASSET_ID::BOW8};
      case ProjectileWeaponType::SWIFT_BOW:
        return std::pair{TEXTURE_ASSET_ID::BOW9, TEXTURE_ASSET_ID::BOW10};
      case ProjectileWeaponType::HEAVY_CROSSBOW:
        return std::pair{TEXTURE_ASSET_ID::BOW5, TEXTURE_ASSET_ID::BOW6};
      default:
        return std::pair{TEXTURE_ASSET_ID::BOW1, TEXTURE_ASSET_ID::BOW2};
      }
    };
    const auto [ready_texture, recovery_texture] = bow_textures(player.projectile);
    const TEXTURE_ASSET_ID bow_texture =
        bow.phase == BowAttackPhase::RECOVERY ? recovery_texture
                                              : ready_texture;
    drawWorldSprite(bow_pos, PLAYER_BOW_SCALE,
                    aim_angle_deg + BOW_ANGLE_OFFSET_DEG, bow_texture,
                    projection);
  }

  if (bow.phase != BowAttackPhase::AIMING) {
    return;
  }

  if (front_pass) {
    if (should_draw_front) {
      const float draw_progress = ease_out_cubic(bow.charge_level);
      const float arrow_forward_offset =
          BowAttack::NOCKED_ARROW_FORWARD_OFFSET -
          BowAttack::MAX_ARROW_DRAWBACK_DISTANCE * draw_progress;
      const vec2 arrow_pos =
          player_motion.position + bow.aim_dir * arrow_forward_offset;
      constexpr float ARROW_TIP_UV_WIDTH = 0.3f;
      const float tip_scale_x = PLAYER_ARROW_SCALE.x * ARROW_TIP_UV_WIDTH;
      const float tip_shift =
          0.5f * (PLAYER_ARROW_SCALE.x - tip_scale_x);
      const vec2 tip_pos = arrow_pos + bow.aim_dir * tip_shift;
      drawWorldSpriteRegion(tip_pos, {tip_scale_x, PLAYER_ARROW_SCALE.y},
                            aim_angle_deg, TEXTURE_ASSET_ID::ARROW, projection,
                            {1.f - ARROW_TIP_UV_WIDTH, 0.f},
                            {ARROW_TIP_UV_WIDTH, 1.f});
    }
    return;
  }

  const float draw_progress = ease_out_cubic(bow.charge_level);
  const float arrow_forward_offset =
      BowAttack::NOCKED_ARROW_FORWARD_OFFSET -
      BowAttack::MAX_ARROW_DRAWBACK_DISTANCE * draw_progress;
  const vec2 arrow_pos =
      player_motion.position + bow.aim_dir * arrow_forward_offset;
  drawWorldSprite(arrow_pos, PLAYER_ARROW_SCALE, aim_angle_deg,
                  TEXTURE_ASSET_ID::ARROW, projection);
}

void RenderSystem::drawTexturedMesh(Entity entity, const mat3 &projection) {
  Motion &motion = registry.motions.get(entity);
  vec2 draw_position = motion.position;

  if (registry.lootDrops.has(entity)) {
    const float t = (float)glfwGetTime();
    const float phase = (float)((unsigned int)entity % 17) * 0.35f;
    const float bob_amplitude_px = 2.5f;
    const float bob_speed = 3.2f;
    draw_position.y += std::sin(t * bob_speed + phase) * bob_amplitude_px;
  }

  // Transformation code, see Rendering and Transformation in the template
  // specification for more info Incrementally updates transformation matrix,
  // thus ORDER IS IMPORTANT
  // Order: translate -> rotate -> scale (to prevent skewing on rotated sprites)
  Transform transform;
  transform.translate(draw_position);
  transform.rotate(radians(motion.angle));
  transform.scale(motion.scale);

  assert(registry.renderRequests.has(entity));
  const RenderRequest &render_request = registry.renderRequests.get(entity);

  const GLuint used_effect_enum = (GLuint)render_request.used_effect;
  assert(used_effect_enum != (GLuint)EFFECT_ASSET_ID::EFFECT_COUNT);
  const GLuint program = (GLuint)effects[used_effect_enum];

  // Setting shaders
  glUseProgram(program);
  gl_has_errors();

  assert(render_request.used_geometry != GEOMETRY_BUFFER_ID::GEOMETRY_COUNT);
  const GLuint vbo = vertex_buffers[(GLuint)render_request.used_geometry];
  const GLuint ibo = index_buffers[(GLuint)render_request.used_geometry];

  // Setting vertex and index buffers
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
  gl_has_errors();

  // texture-mapped entities - use data location as in the vertex buffer
  if (render_request.used_effect == EFFECT_ASSET_ID::TEXTURED) {
    GLint in_position_loc = glGetAttribLocation(program, "in_position");
    GLint in_texcoord_loc = glGetAttribLocation(program, "in_texcoord");
    gl_has_errors();
    assert(in_texcoord_loc >= 0);

    glEnableVertexAttribArray(in_position_loc);
    glVertexAttribPointer(in_position_loc, 3, GL_FLOAT, GL_FALSE,
                          sizeof(TexturedVertex), (void *)0);
    gl_has_errors();

    glEnableVertexAttribArray(in_texcoord_loc);
    glVertexAttribPointer(
        in_texcoord_loc, 2, GL_FLOAT, GL_FALSE, sizeof(TexturedVertex),
        (void *)sizeof(
            vec3)); // note the stride to skip the preceeding vertex position

    // Enabling and binding texture to slot 0
    glActiveTexture(GL_TEXTURE0);
    gl_has_errors();

    assert(registry.renderRequests.has(entity));
    GLuint texture_id =
        texture_gl_handles[(GLuint)registry.renderRequests.get(entity)
                               .used_texture];

    glBindTexture(GL_TEXTURE_2D, texture_id);
    gl_has_errors();

    vec2 uv_offset = {0.f, 0.f};
    vec2 uv_scale = {1.f, 1.f};
    if (registry.spriteSheets.has(entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(entity);
      float cell_w = 1.f / (float)ss.total_cols;
      float cell_h = 1.f / (float)ss.total_rows;

      // Base UV scale and offset
      uv_scale = {cell_w, cell_h};
      uv_offset = {(float)ss.col / (float)ss.total_cols,
                   (float)ss.row / (float)ss.total_rows};

      // Apply horizontal flip if needed
      if (ss.flip_x) {
        uv_scale.x = -cell_w;
        uv_offset.x = (float)(ss.col + 1) / (float)ss.total_cols;
      }

      // Apply vertical flip if needed (for slice arc direction)
      if (ss.flip_y) {
        uv_scale.y = -cell_h;
        uv_offset.y = (float)(ss.row + 1) / (float)ss.total_rows;
      }
    }

    GLint uv_offset_loc = glGetUniformLocation(program, "uv_offset");
    GLint uv_scale_loc = glGetUniformLocation(program, "uv_scale");
    if (uv_offset_loc >= 0)
      glUniform2fv(uv_offset_loc, 1, (float *)&uv_offset);
    if (uv_scale_loc >= 0)
      glUniform2fv(uv_scale_loc, 1, (float *)&uv_scale);
  }
  // .obj entities
  else if (render_request.used_effect == EFFECT_ASSET_ID::EGG) {
    GLint in_position_loc = glGetAttribLocation(program, "in_position");
    GLint in_color_loc = glGetAttribLocation(program, "in_color");
    gl_has_errors();

    glEnableVertexAttribArray(in_position_loc);
    glVertexAttribPointer(in_position_loc, 3, GL_FLOAT, GL_FALSE,
                          sizeof(ColoredVertex), (void *)0);
    gl_has_errors();

    glEnableVertexAttribArray(in_color_loc);
    glVertexAttribPointer(in_color_loc, 3, GL_FLOAT, GL_FALSE,
                          sizeof(ColoredVertex), (void *)sizeof(vec3));
    gl_has_errors();
  } else {
    assert(false && "Type of render request not supported");
  }

  // Getting uniform locations for glUniform* calls
  GLint color_uloc = glGetUniformLocation(program, "fcolor");
  const vec3 color =
      registry.colors.has(entity) ? registry.colors.get(entity) : vec3(1);
  glUniform3fv(color_uloc, 1, (float *)&color);

  GLint whiteout_uloc = glGetUniformLocation(program, "u_whiteout");
  if (whiteout_uloc >= 0) {
    float whiteout = registry.hitFlashes.has(entity) ? 1.0f : 0.0f;
    glUniform1f(whiteout_uloc, whiteout);
  }

  GLint alpha_uloc = glGetUniformLocation(program, "u_alpha");
  if (alpha_uloc >= 0) {
    glUniform1f(alpha_uloc, 1.0f);
  }

  GLint opacity_uloc = glGetUniformLocation(program, "opacity");
  if (opacity_uloc >= 0) {
    glUniform1f(opacity_uloc, 1.0f);
  }
  gl_has_errors();

  // Get number of indices from index buffer, which has elements uint16_t
  GLint size = 0;
  glGetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &size);
  gl_has_errors();

  GLsizei num_indices = size / sizeof(uint16_t);
  // GLsizei num_triangles = num_indices / 3;

  GLint currProgram;
  glGetIntegerv(GL_CURRENT_PROGRAM, &currProgram);
  // Setting uniform values to the currently bound program
  GLuint transform_loc = glGetUniformLocation(currProgram, "transform");
  glUniformMatrix3fv(transform_loc, 1, GL_FALSE, (float *)&transform.mat);
  gl_has_errors();

  GLuint projection_loc = glGetUniformLocation(currProgram, "projection");
  glUniformMatrix3fv(projection_loc, 1, GL_FALSE, (float *)&projection);
  gl_has_errors();

  // Drawing of num_indices/3 triangles specified in the index buffer
  glDrawElements(GL_TRIANGLES, num_indices, GL_UNSIGNED_SHORT, nullptr);
  gl_has_errors();
}


void RenderSystem::drawHitboxOverlay(Entity entity, const mat3 &projection) {
  if (!registry.motions.has(entity))
    return;

  const Motion &motion = registry.motions.get(entity);
  vec2 hitbox_size = {abs(motion.scale.x), abs(motion.scale.y)};
  if (registry.players.has(entity))
    hitbox_size *= PLAYER_HITBOX_SCALE;
  else if (registry.enemies.has(entity))
    hitbox_size *= registry.enemies.get(entity).hitbox_scale;
  else
    return;

  Transform transform;
  transform.translate(motion.position);
  transform.scale(hitbox_size);
  transform.rotate(radians(motion.angle));

  const GLuint program = (GLuint)effects[(GLuint)EFFECT_ASSET_ID::EGG];
  glUseProgram(program);
  gl_has_errors();

  const GLuint vbo = vertex_buffers[(GLuint)GEOMETRY_BUFFER_ID::DEBUG_LINE];
  const GLuint ibo = index_buffers[(GLuint)GEOMETRY_BUFFER_ID::DEBUG_LINE];
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
  gl_has_errors();

  GLint in_position_loc = glGetAttribLocation(program, "in_position");
  GLint in_color_loc = glGetAttribLocation(program, "in_color");
  glEnableVertexAttribArray(in_position_loc);
  glVertexAttribPointer(in_position_loc, 3, GL_FLOAT, GL_FALSE,
                        sizeof(ColoredVertex), (void *)0);
  glEnableVertexAttribArray(in_color_loc);
  glVertexAttribPointer(in_color_loc, 3, GL_FLOAT, GL_FALSE,
                        sizeof(ColoredVertex), (void *)sizeof(vec3));
  gl_has_errors();

  GLint color_uloc = glGetUniformLocation(program, "fcolor");
  glUniform3fv(color_uloc, 1, (float *)&HITBOX_DEBUG_COLOR);

  GLint opacity_uloc = glGetUniformLocation(program, "opacity");
  if (opacity_uloc >= 0) {
    glUniform1f(opacity_uloc, 1.0f);
  }

  GLuint transform_loc = glGetUniformLocation(program, "transform");
  glUniformMatrix3fv(transform_loc, 1, GL_FALSE, (float *)&transform.mat);
  GLuint projection_loc = glGetUniformLocation(program, "projection");
  glUniformMatrix3fv(projection_loc, 1, GL_FALSE, (float *)&projection);
  gl_has_errors();

  glLineWidth(1.0f);
  if (registry.collisionMeshes.has(entity)) {
    const CollisionMesh &cmesh = registry.collisionMeshes.get(entity);
    vec2 box = {abs(motion.scale.x) * PLAYER_HITBOX_SCALE.x,
                abs(motion.scale.y) * PLAYER_HITBOX_SCALE.y};
    int n = (int)cmesh.vertices.size();
    for (int i = 0; i < n; i++) {
      const vec2 &a = cmesh.vertices[i];
      const vec2 &b = cmesh.vertices[(i + 1) % n];
      vec2 wa = motion.position + vec2{a.x * box.x, a.y * box.y};
      vec2 wb = motion.position + vec2{b.x * box.x, b.y * box.y};
      drawDebugLine(wa, wb, HITBOX_DEBUG_COLOR, projection);
    }
  } else {
    glDrawArrays(GL_LINE_LOOP, 0, 4);
  }
  gl_has_errors();
}

void RenderSystem::drawMapCollisionOverlay(const mat3 &projection) {
  const TileMap &map = tilemap_system.get_map();
  const vec3 obstacle_debug_color = {1.f, 0.65f, 0.1f};
  const int ellipse_segments = 24;

  for (const CollisionShape &shape : map.collisions) {
    if (shape.type == CollisionShape::Type::RECT) {
      const vec2 top_left = {shape.x, shape.y};
      const vec2 top_right = {shape.x + shape.width, shape.y};
      const vec2 bottom_right = {shape.x + shape.width, shape.y + shape.height};
      const vec2 bottom_left = {shape.x, shape.y + shape.height};
      drawDebugLine(top_left, top_right, obstacle_debug_color, projection);
      drawDebugLine(top_right, bottom_right, obstacle_debug_color, projection);
      drawDebugLine(bottom_right, bottom_left, obstacle_debug_color, projection);
      drawDebugLine(bottom_left, top_left, obstacle_debug_color, projection);
    } else if (shape.type == CollisionShape::Type::ELLIPSE) {
      const vec2 center = {shape.x + shape.width * 0.5f,
                           shape.y + shape.height * 0.5f};
      const float radius_x = shape.width * 0.5f;
      const float radius_y = shape.height * 0.5f;

      if (radius_x <= 0.f || radius_y <= 0.f)
        continue;

      for (int i = 0; i < ellipse_segments; ++i) {
        const float a0 = (2.f * M_PI * i) / ellipse_segments;
        const float a1 = (2.f * M_PI * (i + 1)) / ellipse_segments;
        const vec2 p0 = {center.x + radius_x * std::cos(a0),
                         center.y + radius_y * std::sin(a0)};
        const vec2 p1 = {center.x + radius_x * std::cos(a1),
                         center.y + radius_y * std::sin(a1)};
        drawDebugLine(p0, p1, obstacle_debug_color, projection);
      }
    } else if (shape.type == CollisionShape::Type::POLYGON &&
               !shape.polygon_points.empty()) {
      const int n = (int)shape.polygon_points.size();
      for (int i = 0; i < n; ++i) {
        const vec2 p0 = {shape.x + shape.polygon_points[i].x,
                         shape.y + shape.polygon_points[i].y};
        const vec2 p1 = {shape.x + shape.polygon_points[(i + 1) % n].x,
                         shape.y + shape.polygon_points[(i + 1) % n].y};
        drawDebugLine(p0, p1, obstacle_debug_color, projection);
      }
    }
  }
}

void RenderSystem::drawDebugLine(vec2 from, vec2 to, vec3 color, const mat3 &projection) {
  vec2 mid = (from + to) * 0.5f;
  float len = glm::length(to - from);
  if (len < 0.01f) return;
  vec2 dir = (to - from) / len;
  float angle_rad = std::atan2(dir.y, dir.x);

  Transform transform;
  transform.translate(mid);
  transform.rotate(angle_rad);
  transform.scale({len, 1.f});

  const GLuint program = (GLuint)effects[(GLuint)EFFECT_ASSET_ID::EGG];
  glUseProgram(program);
  const GLuint vbo = vertex_buffers[(GLuint)GEOMETRY_BUFFER_ID::LINE];
  const GLuint ibo = index_buffers[(GLuint)GEOMETRY_BUFFER_ID::LINE];
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
  GLint in_position_loc = glGetAttribLocation(program, "in_position");
  GLint in_color_loc    = glGetAttribLocation(program, "in_color");
  glEnableVertexAttribArray(in_position_loc);
  glVertexAttribPointer(in_position_loc, 3, GL_FLOAT, GL_FALSE, sizeof(ColoredVertex), (void*)0);
  glEnableVertexAttribArray(in_color_loc);
  glVertexAttribPointer(in_color_loc, 3, GL_FLOAT, GL_FALSE, sizeof(ColoredVertex), (void*)sizeof(vec3));
  GLint color_uloc = glGetUniformLocation(program, "fcolor");
  glUniform3fv(color_uloc, 1, (float*)&color);

  GLint opacity_uloc = glGetUniformLocation(program, "opacity");
  if (opacity_uloc >= 0) {
    glUniform1f(opacity_uloc, 1.0f);
  }

  GLuint transform_loc = glGetUniformLocation(program, "transform");
  glUniformMatrix3fv(transform_loc, 1, GL_FALSE, (float*)&transform.mat);
  GLuint projection_loc = glGetUniformLocation(program, "projection");
  glUniformMatrix3fv(projection_loc, 1, GL_FALSE, (float*)&projection);
  glLineWidth(1.0f);
  glDrawArrays(GL_LINES, 0, 2);
  gl_has_errors();
}

// first draw to an intermediate texture,
// apply the "vignette" texture, when requested
// then draw the intermediate texture
void RenderSystem::drawToScreen() {
  // Setting shaders
  // get the vignette texture, sprite mesh, and program
  glUseProgram(effects[(GLuint)EFFECT_ASSET_ID::VIGNETTE]);
  gl_has_errors();

  // Clearing backbuffer
  int w, h;
  glfwGetFramebufferSize(window, &w,
                         &h); // Note, this will be 2x the resolution given to
                              // glfwCreateWindow on retina displays
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, w, h);
  glDepthRange(0, 10);
  glClearColor(1.f, 0, 0, 1.0);
  glClearDepth(1.f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  gl_has_errors();
  // Enabling alpha channel for textures
  glDisable(GL_BLEND);
  // glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDisable(GL_DEPTH_TEST);

  // Draw the screen texture on the quad geometry
  glBindBuffer(GL_ARRAY_BUFFER,
               vertex_buffers[(GLuint)GEOMETRY_BUFFER_ID::SCREEN_TRIANGLE]);
  glBindBuffer(
      GL_ELEMENT_ARRAY_BUFFER,
      index_buffers[(GLuint)GEOMETRY_BUFFER_ID::
                        SCREEN_TRIANGLE]); // Note, GL_ELEMENT_ARRAY_BUFFER
                                           // associates indices to the bound
                                           // GL_ARRAY_BUFFER
  gl_has_errors();

  // add the "vignette" effect
  const GLuint vignette_program = effects[(GLuint)EFFECT_ASSET_ID::VIGNETTE];

  // set clock
  GLuint time_uloc = glGetUniformLocation(vignette_program, "time");
  GLuint dead_timer_uloc =
      glGetUniformLocation(vignette_program, "darken_screen_factor");
  GLuint vignette_trigger_uloc =
      glGetUniformLocation(vignette_program, "vignette_trigger_time");
  GLuint biome_postprocess_uloc =
      glGetUniformLocation(vignette_program, "biome_postprocess_mode");
  GLuint player_vision_enabled_uloc =
      glGetUniformLocation(vignette_program, "player_vision_enabled");
  GLuint player_vision_center_uloc =
      glGetUniformLocation(vignette_program, "player_vision_center");
  GLuint player_vision_radius_uloc =
      glGetUniformLocation(vignette_program, "player_vision_radius");
  GLuint player_vision_softness_uloc =
      glGetUniformLocation(vignette_program, "player_vision_softness");
  GLuint player_vision_strength_uloc =
      glGetUniformLocation(vignette_program, "player_vision_strength");
  GLuint player_vision_glow_uloc =
      glGetUniformLocation(vignette_program, "player_vision_glow_strength");

  glUniform1f(time_uloc, (float)(glfwGetTime()));

  ScreenState &screen = registry.screenStates.get(screen_state_entity);
  // std::cout << "screen.darken_screen_factor: " << screen.darken_screen_factor
  // << " entity id: " << screen_state_entity << std::endl;

  glUniform1f(dead_timer_uloc, screen.darken_screen_factor);
  glUniform1f(vignette_trigger_uloc, vignette_trigger_time);
  if (biome_postprocess_uloc >= 0) {
    const int biome_postprocess_mode =
        world != nullptr
            ? static_cast<int>(world->current_biome_postprocess_style())
            : static_cast<int>(BiomePostProcessStyle::NONE);
    glUniform1i(biome_postprocess_uloc, biome_postprocess_mode);
  }

  const bool cave_vision_active =
      world != nullptr &&
      world->current_biome_postprocess_style() == BiomePostProcessStyle::CAVE;
  bool enable_player_vision = false;
  vec2 player_vision_center = {0.5f, 0.5f};
  if (cave_vision_active && !registry.players.entities.empty()) {
    const Entity player_entity = registry.players.entities.front();
    if (world != nullptr && world->has_camera_override()) {
      enable_player_vision = true;
      player_vision_center = {0.5f, 0.5f};
    } else if (registry.motions.has(player_entity)) {
      const vec2 player_focus =
          registry.motions.get(player_entity).position + vec2{0.f, -10.f};
      const vec2 screen_pos = worldToScreen(player_focus);
      player_vision_center = {
          glm::clamp(screen_pos.x / static_cast<float>(VIRTUAL_W), 0.f, 1.f),
          glm::clamp(1.f - screen_pos.y / static_cast<float>(VIRTUAL_H), 0.f,
                     1.f)};
      enable_player_vision = true;
    }
  }

  if (player_vision_enabled_uloc >= 0) {
    glUniform1i(player_vision_enabled_uloc, enable_player_vision ? 1 : 0);
  }
  if (player_vision_center_uloc >= 0) {
    glUniform2f(player_vision_center_uloc, player_vision_center.x,
                player_vision_center.y);
  }
  if (player_vision_radius_uloc >= 0) {
    glUniform1f(player_vision_radius_uloc, 0.24f);
  }
  if (player_vision_softness_uloc >= 0) {
    glUniform1f(player_vision_softness_uloc, 0.2f);
  }
  if (player_vision_strength_uloc >= 0) {
    glUniform1f(player_vision_strength_uloc, 0.72f);
  }
  if (player_vision_glow_uloc >= 0) {
    glUniform1f(player_vision_glow_uloc, 0.18f);
  }
  gl_has_errors();

  // Set the vertex position and vertex texture coordinates (both stored in the
  // same VBO)
  GLint in_position_loc = glGetAttribLocation(vignette_program, "in_position");
  glEnableVertexAttribArray(in_position_loc);
  glVertexAttribPointer(in_position_loc, 3, GL_FLOAT, GL_FALSE, sizeof(vec3),
                        (void *)0);
  gl_has_errors();

  // Bind our texture in Texture Unit 0
  glActiveTexture(GL_TEXTURE0);

  glBindTexture(GL_TEXTURE_2D, off_screen_render_buffer_color);
  gl_has_errors();

  // Draw
  glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT,
                 nullptr); // one triangle = 3 vertices; nullptr indicates that
                           // there is no offset from the bound index buffer
  gl_has_errors();
}

// Render our game world
// http://www.opengl-tutorial.org/intermediate-tutorials/tutorial-14-render-to-texture/
void RenderSystem::draw() {
  // Getting size of window
  int w, h;
  glfwGetFramebufferSize(window, &w,
                         &h); // Note, this will be 2x the resolution given to
                              // glfwCreateWindow on retina displays

  if (w <= 0 || h <= 0)
    return;

  // Resize off-screen render target if the window was resized
  if (w != fb_width || h != fb_height) {
    fb_width = w;
    fb_height = h;
    glBindTexture(GL_TEXTURE_2D, off_screen_render_buffer_color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, off_screen_render_buffer_depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT, w, h);
    gl_has_errors();
  }

  // First render to the custom framebuffer
  glBindFramebuffer(GL_FRAMEBUFFER, frame_buffer);
  gl_has_errors();

  // clear backbuffer
  glViewport(0, 0, w, h);
  glDepthRange(0.00001, 10);

  // white background
  glClearColor(1.0f, 1.0f, 1.0f, 1.0f);

  glClearDepth(10.f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDisable(GL_DEPTH_TEST); // native OpenGL does not work with a depth buffer
                            // and alpha blending, one would have to sort
                            // sprites back to front
  gl_has_errors();

  vec2 camera_center(VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f);
  float world_zoom = 1.f;
  mat3 projection_2D;
  CameraView world_view = getCameraView(camera_center, 1.f, false);
  if (!registry.players.entities.empty()) {
    Entity player_entity = registry.players.entities.front();
    if (registry.motions.has(player_entity)) {
      world_zoom = CAMERA_ZOOM;
      if (world && world->has_camera_override()) {
        camera_position = world->camera_override_target();
        world_zoom = world->camera_override_zoom();
        camera_initialized = true;
      } else {
        vec2 player_pos = registry.motions.get(player_entity).position;
        updateCamera(player_pos, world_zoom);
      }
      camera_center = camera_position;

      vec2 shake_offset = getShakeOffset();
      camera_center += shake_offset;
    }
    world_view = getCameraView(camera_center, world_zoom, true);
    projection_2D = createProjectionMatrix(camera_center, world_zoom, true);
  }
  else {
    camera_initialized = false;
	projection_2D = createProjectionMatrix();
  }

  const TileMap &map = tilemap_system.get_map();
  auto is_obstacle_layer = [](const TileLayer &layer) {
    std::string lower_name = layer.name;
    std::transform(lower_name.begin(), lower_name.end(), lower_name.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return lower_name.find("object") != std::string::npos;
  };

  Entity *player_entity_ptr = registry.players.entities.empty()
                                  ? nullptr
                                  : &registry.players.entities.front();
  const bool has_player_entity = player_entity_ptr != nullptr &&
                                 registry.motions.has(*player_entity_ptr) &&
                                 registry.renderRequests.has(*player_entity_ptr);
  const RenderLayer player_render_layer =
      has_player_entity ? entity_render_layer(*player_entity_ptr)
                        : RenderLayer::DEFAULT;
  const bool draw_world_layers = has_player_entity;

  if (draw_world_layers) {
    for (const auto &layer : map.layers) {
      if (!layer.visible || is_obstacle_layer(layer))
        continue;
      drawTileLayer(layer, projection_2D, world_view);
    }
  }

  const bool draw_obstacles_before_player =
      draw_world_layers &&
      player_top_three_quarters_overlaps_obstacle(
          registry.motions.get(*player_entity_ptr), map);
  std::vector<Entity> render_before_obstacles;
  std::vector<Entity> render_after_obstacles;
  std::vector<Entity> render_shadows;
  std::vector<Entity> render_front_of_player;
  std::vector<Entity> render_topmost;

  for (Entity entity : registry.renderRequests.entities) {
    const RenderLayer layer = entity_render_layer(entity);
    if (layer == RenderLayer::TOPMOST) {
      render_topmost.push_back(entity);
      continue;
    }

    if (!registry.motions.has(entity)) {
      render_topmost.push_back(entity);
      continue;
    }

    if (has_player_entity && entity == *player_entity_ptr)
      continue;

    if (layer == RenderLayer::SHADOW) {
      render_shadows.push_back(entity);
      continue;
    }
    if (layer == RenderLayer::FRONT_OF_PLAYER) {
      render_front_of_player.push_back(entity);
      continue;
    }
    if (layer == RenderLayer::ABOVE_OBSTACLES_SORTED) {
      render_after_obstacles.push_back(entity);
      continue;
    }

    if (registry.enemies.has(entity) &&
        player_top_three_quarters_overlaps_obstacle(registry.motions.get(entity),
                                                    map)) {
      render_after_obstacles.push_back(entity);
      continue;
    }

    render_before_obstacles.push_back(entity);
  }

  if (has_player_entity) {
    if (player_render_layer == RenderLayer::TOPMOST) {
      render_topmost.push_back(*player_entity_ptr);
    } else if (player_render_layer == RenderLayer::FRONT_OF_PLAYER) {
      render_front_of_player.push_back(*player_entity_ptr);
    } else if (player_render_layer == RenderLayer::ABOVE_OBSTACLES_SORTED) {
      render_after_obstacles.push_back(*player_entity_ptr);
    } else if (draw_obstacles_before_player) {
      render_after_obstacles.push_back(*player_entity_ptr);
    } else {
      render_before_obstacles.push_back(*player_entity_ptr);
    }
  }

  auto y_sort = [&](Entity a, Entity b) {
    const Motion &ma = registry.motions.get(a);
    const Motion &mb = registry.motions.get(b);
    // Physically higher characters (smaller Y) should be drawn first (behind).
    float y_a =
        ma.position.y + 0.5f * std::abs(ma.scale.y) + ma.render_sort_offset_y;
    float y_b =
        mb.position.y + 0.5f * std::abs(mb.scale.y) + mb.render_sort_offset_y;
    return y_a < y_b;
  };

  std::sort(render_before_obstacles.begin(), render_before_obstacles.end(), y_sort);
  std::sort(render_after_obstacles.begin(), render_after_obstacles.end(), y_sort);
  std::sort(render_front_of_player.begin(), render_front_of_player.end(), y_sort);

  for (Entity entity : render_shadows) {
    if (!registry.motions.has(entity) || !registry.renderRequests.has(entity))
      continue;
    drawTexturedMesh(entity, projection_2D);
  }

  auto draw_player_with_bow = [&](Entity entity) {
    Entity active_sword_entity = Entity::invalid();
    if (registry.swordAttacks.has(entity)) {
      const SwordAttack& sword_attack = registry.swordAttacks.get(entity);
      active_sword_entity = sword_attack.sword_entity;
    }
    drawPlayerShadow(entity, projection_2D);
    drawPlayerHeldProjectileVisuals(entity, projection_2D, false);
    if (active_sword_entity.is_valid() &&
        registry.motions.has(active_sword_entity) &&
        registry.renderRequests.has(active_sword_entity)) {
      drawTexturedMesh(active_sword_entity, projection_2D);
    }
    drawTexturedMesh(entity, projection_2D);
    drawPlayerHeldProjectileVisuals(entity, projection_2D, true);
  };

  for (Entity entity : render_before_obstacles) {
    if (!registry.motions.has(entity) || !registry.renderRequests.has(entity))
      continue;
    if (registry.players.entities.size() > 0 &&
        registry.swordAttacks.has(registry.players.entities.front()) &&
        registry.swordAttacks.get(registry.players.entities.front()).sword_entity ==
            entity) {
      continue;
    }
    if (has_player_entity && entity == *player_entity_ptr) {
      draw_player_with_bow(entity);
    } else {
      drawTexturedMesh(entity, projection_2D);
    }
  }

  if (draw_world_layers) {
    for (const auto &layer : map.layers) {
      if (!layer.visible || !is_obstacle_layer(layer))
        continue;
      drawTileLayer(layer, projection_2D, world_view);
    }
  }

  for (Entity entity : render_after_obstacles) {
    if (!registry.motions.has(entity) || !registry.renderRequests.has(entity))
      continue;
    if (registry.players.entities.size() > 0 &&
        registry.swordAttacks.has(registry.players.entities.front()) &&
        registry.swordAttacks.get(registry.players.entities.front()).sword_entity ==
            entity) {
      continue;
    }
    if (has_player_entity && entity == *player_entity_ptr) {
      draw_player_with_bow(entity);
    } else {
      drawTexturedMesh(entity, projection_2D);
    }
  }

  if (draw_world_layers) {
    drawParticles(projection_2D);
  }

  for (Entity entity : render_front_of_player) {
    if (!registry.motions.has(entity) || !registry.renderRequests.has(entity))
      continue;
    if (registry.players.entities.size() > 0 &&
        registry.swordAttacks.has(registry.players.entities.front()) &&
        registry.swordAttacks.get(registry.players.entities.front()).sword_entity ==
            entity) {
      continue;
    }
    drawTexturedMesh(entity, projection_2D);
  }

  drawEnemyHealthBars(projection_2D);

  for (Entity entity : render_topmost) {
    if (!registry.motions.has(entity) || !registry.renderRequests.has(entity))
      continue;
    drawTexturedMesh(entity, projection_2D);
  }

  if (debugging.in_debug_mode && !registry.players.entities.empty()) {
      for (Entity entity : registry.motions.entities) {
          drawHitboxOverlay(entity, projection_2D);
      }
      drawMapCollisionOverlay(projection_2D);
      for (Entity entity : registry.enemies.entities) {
          drawTriggerRadius(entity, projection_2D);
      }

      if (!registry.players.entities.empty()) {
          Entity player = registry.players.entities.front();
          const Player& p = registry.players.get(player);
          if (p.is_attacking && registry.motions.has(player) && registry.weapons.has(player)) {
              vec2 aim = p.attack_aim_dir;
              const vec2 origin = registry.motions.get(player).position - aim * PLAYER_SWORD_SWING_ORIGIN_OFFSET;
              const float reach = registry.weapons.get(player).reach + PLAYER_SWORD_SWING_ORIGIN_OFFSET;
              const float half = ATTACK_CONE_HALF_ANGLE_RAD;
              const float s = std::sin(half);
              const float c = std::cos(half);
              vec2 left = { aim.x * c - aim.y * s,  aim.x * s + aim.y * c };
              vec2 right = { aim.x * c + aim.y * s, -aim.x * s + aim.y * c };
              vec2 left_end = origin + left * reach;
              vec2 right_end = origin + right * reach;
              vec3 cone_color = { 0.05f, 1.f, 0.2f };
              drawDebugLine(origin, left_end, cone_color, projection_2D);
              drawDebugLine(origin, right_end, cone_color, projection_2D);
              const int ARC_SEGS = 20;
              float base_angle = std::atan2(aim.y, aim.x);
              for (int i = 0; i < ARC_SEGS; ++i) {
                  float a0 = base_angle + half - (2.f * half / ARC_SEGS) * i;
                  float a1 = base_angle + half - (2.f * half / ARC_SEGS) * (i + 1);
                  vec2 p0 = origin + vec2{ std::cos(a0), std::sin(a0) } * reach;
                  vec2 p1 = origin + vec2{ std::cos(a1), std::sin(a1) } * reach;
                  drawDebugLine(p0, p1, cone_color, projection_2D);
              }
          }
      }
  }

  // draw framebuffer to screen
  // adding "vignette" effect when applied
  drawToScreen();

  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDisable(GL_DEPTH_TEST);
  gl_has_errors();

  if (!hp_bar_draw_calls.empty() || !ui_rect_draw_calls.empty() ||
      !ui_triangle_draw_calls.empty()) {
    mat3 screen_proj = createProjectionMatrix(
        vec2(VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f), 1.f, false);
    for (const auto &rect : ui_rect_draw_calls) {
      drawFilledRect(rect.x, rect.y, rect.w, rect.h, rect.color, rect.opacity,
                     screen_proj);
    }
    for (const auto& triangle : ui_triangle_draw_calls) {
      drawFilledTriangle(triangle.p0, triangle.p1, triangle.p2, triangle.color,
                         triangle.opacity, screen_proj);
    }
    for (const auto &bar : hp_bar_draw_calls) {
      const float b = 2.f;
      drawFilledRect(bar.x - b, bar.y - b, bar.w + b * 2.f, bar.h + b * 2.f,
                     {1.f, 1.f, 0.85f}, 1.f, screen_proj);
      drawFilledRect(bar.x, bar.y, bar.w, bar.h, {0.9f, 0.2f, 0.1f}, 1.f,
                     screen_proj);
      float fill = (bar.max_hp > 0) ? (float)bar.hp / (float)bar.max_hp : 0.f;
      fill = std::max(0.f, std::min(1.f, fill));
      if (fill > 0.f) {
        drawFilledRect(bar.x, bar.y, bar.w * fill, bar.h,
                       {0.15f, 0.8f, 0.2f}, 1.f, screen_proj);
      }
    }
  }

  if (!ui_sprite_draw_calls.empty()) {
    mat3 screen_proj = createProjectionMatrix(
        vec2(VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f), 1.f, false);
    for (const auto &sprite : ui_sprite_draw_calls) {
      drawUISprite(sprite.x, sprite.y, sprite.w, sprite.h, sprite.texture,
                   sprite.tint, screen_proj, sprite.uv_offset,
                   sprite.uv_scale);
    }
  }

  {
    mat3 screen_proj = createProjectionMatrix(
        vec2(VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f), 1.f, false);
    drawMinimap(screen_proj);
  }

  for (const auto &td : text_draw_calls) {
    renderText(td.text, td.x, td.y, td.scale, td.color, td.opacity);
  }

  // flicker-free display with a double buffer
  glfwSwapBuffers(window);
  gl_has_errors();
}

CameraView RenderSystem::getCameraView(vec2 camera_center, float zoom, bool clamp_to_map) {
    float view_w = (float)VIRTUAL_W / zoom;
    float view_h = (float)VIRTUAL_H / zoom;
    if (clamp_to_map) {
        const TileMap& map = tilemap_system.get_map();
        float map_w = (float)(map.width * map.tile_width);
        float map_h = (float)(map.height * map.tile_height);
        float min_x = view_w * 0.5f;
        float max_x = map_w - view_w * 0.5f;
        float min_y = view_h * 0.5f;
        float max_y = map_h - view_h * 0.5f;
        if (map_w > 0 && map_h > 0) {
            camera_center.x = (max_x < min_x) ? map_w * 0.5f : std::clamp(camera_center.x, min_x, max_x);
            camera_center.y = (max_y < min_y) ? map_h * 0.5f : std::clamp(camera_center.y, min_y, max_y);
        }
    }
    return {
        camera_center,
        camera_center.x - view_w * 0.5f,
        camera_center.y - view_h * 0.5f,
        camera_center.x + view_w * 0.5f,
        camera_center.y + view_h * 0.5f
    };
}

mat3 RenderSystem::createProjectionMatrix() {
  return createProjectionMatrix(
      vec2(VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f), 1.f, false);
}

mat3 RenderSystem::createProjectionMatrix(vec2 camera_center) {
  return createProjectionMatrix(camera_center, CAMERA_ZOOM, false);
}

mat3 RenderSystem::createProjectionMatrix(vec2 camera_center, float zoom, bool clamp_to_map) {
	CameraView view = getCameraView(camera_center, zoom, clamp_to_map);

	float sx = 2.f / (view.right - view.left);
	float sy = 2.f / (view.top - view.bottom);
	float tx = -(view.right + view.left) / (view.right - view.left);
	float ty = -(view.top + view.bottom) / (view.top - view.bottom);

	return {
		{ sx, 0.f, 0.f},
		{0.f,  sy, 0.f},
		{ tx,  ty, 1.f}
	};
}

vec2 RenderSystem::worldToScreen(vec2 world_pos) {
  if (registry.players.entities.empty()) {
    return world_to_screen(
        createProjectionMatrix(vec2(VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f), 1.f,
                               false),
        world_pos);
  }

  vec2 camera_center = camera_position;
  float zoom = CAMERA_ZOOM;
  if (world && world->has_camera_override()) {
    camera_center = world->camera_override_target();
    zoom = world->camera_override_zoom();
  } else if (!camera_initialized &&
             registry.motions.has(registry.players.entities.front())) {
    camera_center = registry.motions.get(registry.players.entities.front()).position;
  }

  return world_to_screen(createProjectionMatrix(camera_center, zoom, true),
                         world_pos);
}

void RenderSystem::updateCamera(vec2 target, float zoom) {
  double current_time = glfwGetTime();
  float dt = last_frame_time > 0.0 ? (float)(current_time - last_frame_time) : 0.016f;
  last_frame_time = current_time;

  CameraView view = getCameraView(target, zoom, true);
  vec2 clamped_target = view.center;

  if (!camera_initialized) {
    camera_position = clamped_target;
    camera_initialized = true;
    return;
  }

  vec2 delta = clamped_target - camera_position;
  camera_position += delta * dt * CAMERA_STIFFNESS;
}

void RenderSystem::triggerVignette() {
  vignette_trigger_time = (float)glfwGetTime();
}

void RenderSystem::startScreenShake(float duration_ms, float intensity,
                                    float frequency, float vertical_scale) {
  // continue screenshake for lava rain
  if (shake_duration_ms > duration_ms) return;
  shake_duration_ms = duration_ms;
  shake_intensity = intensity;
  shake_frequency = frequency;
  shake_vertical_scale = vertical_scale;
  shake_timer_ms = 0.f;
}

void RenderSystem::stopScreenShake() {
  shake_duration_ms = 0.f;
}

vec2 RenderSystem::getShakeOffset() const {
  if (shake_duration_ms <= 0.f) return {0.f, 0.f};

  // Sine oscillation for screen shake
  float t = shake_timer_ms / 1000.f; // Convert to seconds
  float shake_x = std::sin(t * shake_frequency * 2.f * (float)M_PI) * shake_intensity;
  float shake_y = std::cos(t * shake_frequency * 2.f * (float)M_PI * 1.3f) *
                  shake_intensity * shake_vertical_scale;

  return {shake_x, shake_y};
}

void RenderSystem::drawFilledRect(float x, float y, float w, float h, vec3 color,
                                  float opacity, const mat3 &proj) {
  const GLuint program = (GLuint)effects[(GLuint)EFFECT_ASSET_ID::EGG];
  glUseProgram(program);

  const GLuint vbo = vertex_buffers[(GLuint)GEOMETRY_BUFFER_ID::DEBUG_LINE];
  const GLuint ibo = index_buffers[(GLuint)GEOMETRY_BUFFER_ID::DEBUG_LINE];
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);

  GLint in_position_loc = glGetAttribLocation(program, "in_position");
  GLint in_color_loc = glGetAttribLocation(program, "in_color");
  glEnableVertexAttribArray(in_position_loc);
  glVertexAttribPointer(in_position_loc, 3, GL_FLOAT, GL_FALSE, sizeof(ColoredVertex), (void *)0);
  glEnableVertexAttribArray(in_color_loc);
  glVertexAttribPointer(in_color_loc, 3, GL_FLOAT, GL_FALSE, sizeof(ColoredVertex), (void *)sizeof(vec3));

  glUniform3fv(glGetUniformLocation(program, "fcolor"), 1, (float *)&color);

  GLint opacity_uloc = glGetUniformLocation(program, "opacity");
  if (opacity_uloc >= 0) {
    glUniform1f(opacity_uloc, opacity);
  }

  Transform transform;
  transform.translate({x + w * 0.5f, y + h * 0.5f});
  transform.scale({w, h});

  glUniformMatrix3fv(glGetUniformLocation(program, "transform"), 1, GL_FALSE, (float *)&transform.mat);
  glUniformMatrix3fv(glGetUniformLocation(program, "projection"), 1, GL_FALSE, (float *)&proj);

  glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, nullptr);
  gl_has_errors();
}

void RenderSystem::drawFilledTriangle(vec2 p0, vec2 p1, vec2 p2, vec3 color,
                                      float opacity, const mat3& proj) {
  const GLuint program = (GLuint)effects[(GLuint)EFFECT_ASSET_ID::EGG];
  glUseProgram(program);

  const ColoredVertex vertices[3] = {
      {{p0.x, p0.y, 0.5f}, color},
      {{p1.x, p1.y, 0.5f}, color},
      {{p2.x, p2.y, 0.5f}, color},
  };
  const uint16_t indices[3] = {0, 1, 2};

  glBindBuffer(GL_ARRAY_BUFFER, ui_triangle_vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_DYNAMIC_DRAW);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ui_triangle_ibo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_DYNAMIC_DRAW);

  GLint in_position_loc = glGetAttribLocation(program, "in_position");
  GLint in_color_loc = glGetAttribLocation(program, "in_color");
  glEnableVertexAttribArray(in_position_loc);
  glVertexAttribPointer(in_position_loc, 3, GL_FLOAT, GL_FALSE,
                        sizeof(ColoredVertex), (void*)0);
  glEnableVertexAttribArray(in_color_loc);
  glVertexAttribPointer(in_color_loc, 3, GL_FLOAT, GL_FALSE,
                        sizeof(ColoredVertex), (void*)sizeof(vec3));

  glUniform3fv(glGetUniformLocation(program, "fcolor"), 1, (float*)&color);
  GLint opacity_uloc = glGetUniformLocation(program, "opacity");
  if (opacity_uloc >= 0) {
    glUniform1f(opacity_uloc, opacity);
  }

  const mat3 identity(1.f);
  glUniformMatrix3fv(glGetUniformLocation(program, "transform"), 1, GL_FALSE,
                     (float*)&identity);
  glUniformMatrix3fv(glGetUniformLocation(program, "projection"), 1, GL_FALSE,
                     (float*)&proj);

  glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, nullptr);
  gl_has_errors();
}

void RenderSystem::drawUISprite(float x, float y, float w, float h,
                                TEXTURE_ASSET_ID texture, vec3 tint,
                                const mat3& proj, vec2 uv_offset,
                                vec2 uv_scale) {
  const GLuint program = (GLuint)effects[(GLuint)EFFECT_ASSET_ID::TEXTURED];
  glUseProgram(program);
  gl_has_errors();

  const GLuint vbo = vertex_buffers[(GLuint)GEOMETRY_BUFFER_ID::SPRITE];
  const GLuint ibo = index_buffers[(GLuint)GEOMETRY_BUFFER_ID::SPRITE];
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
  gl_has_errors();

  GLint in_position_loc = glGetAttribLocation(program, "in_position");
  GLint in_texcoord_loc = glGetAttribLocation(program, "in_texcoord");
  glEnableVertexAttribArray(in_position_loc);
  glVertexAttribPointer(in_position_loc, 3, GL_FLOAT, GL_FALSE,
                        sizeof(TexturedVertex), (void*)0);
  glEnableVertexAttribArray(in_texcoord_loc);
  glVertexAttribPointer(in_texcoord_loc, 2, GL_FLOAT, GL_FALSE,
                        sizeof(TexturedVertex), (void*)sizeof(vec3));

  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, texture_gl_handles[(GLuint)texture]);
  gl_has_errors();

  GLint uv_offset_loc = glGetUniformLocation(program, "uv_offset");
  GLint uv_scale_loc = glGetUniformLocation(program, "uv_scale");
  if (uv_offset_loc >= 0)
    glUniform2fv(uv_offset_loc, 1, (float*)&uv_offset);
  if (uv_scale_loc >= 0)
    glUniform2fv(uv_scale_loc, 1, (float*)&uv_scale);

  Transform transform;
  transform.translate({x + w * 0.5f, y + h * 0.5f});
  transform.scale({w, h});

  GLint color_uloc = glGetUniformLocation(program, "fcolor");
  glUniform3fv(color_uloc, 1, (float*)&tint);

  GLint whiteout_uloc = glGetUniformLocation(program, "u_whiteout");
  if (whiteout_uloc >= 0) {
    glUniform1f(whiteout_uloc, 0.f);
  }

  GLint transform_uloc = glGetUniformLocation(program, "transform");
  GLint projection_uloc = glGetUniformLocation(program, "projection");
  glUniformMatrix3fv(transform_uloc, 1, GL_FALSE, (float*)&transform.mat);
  glUniformMatrix3fv(projection_uloc, 1, GL_FALSE, (float*)&proj);
  gl_has_errors();

  GLint size = 0;
  glGetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &size);
  GLsizei num_indices = size / (GLsizei)sizeof(uint16_t);
  glDrawElements(GL_TRIANGLES, num_indices, GL_UNSIGNED_SHORT, nullptr);
  gl_has_errors();
}

void RenderSystem::drawMinimapTile(int gid, float x, float y, float w, float h,
                                   const mat3 &proj) {
  const TilesetInfo *ts = tilemap_system.get_tileset_for_gid(gid);
  if (!ts || ts->texture_id == 0)
    return;

  const vec4 uv = tilemap_system.get_tile_uv(gid);
  const GLuint program = effects[(GLuint)EFFECT_ASSET_ID::TEXTURED];
  glUseProgram(program);
  gl_has_errors();

  GLint uv_offset_loc = glGetUniformLocation(program, "uv_offset");
  GLint uv_scale_loc = glGetUniformLocation(program, "uv_scale");
  if (uv_offset_loc >= 0)
    glUniform2f(uv_offset_loc, 0.f, 0.f);
  if (uv_scale_loc >= 0)
    glUniform2f(uv_scale_loc, 1.f, 1.f);

  glBindVertexArray(tile_vao);
  glBindBuffer(GL_ARRAY_BUFFER, tile_vbo);

  float vertices[] = {
      -0.5f, 0.5f,  0.f, uv.x, uv.w, 0.5f,  0.5f,  0.f, uv.z, uv.w,
      0.5f,  -0.5f, 0.f, uv.z, uv.y, -0.5f, 0.5f,  0.f, uv.x, uv.w,
      0.5f,  -0.5f, 0.f, uv.z, uv.y, -0.5f, -0.5f, 0.f, uv.x, uv.y,
  };

  glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_DYNAMIC_DRAW);

  GLint pos_loc = glGetAttribLocation(program, "in_position");
  GLint tex_loc = glGetAttribLocation(program, "in_texcoord");
  glEnableVertexAttribArray(pos_loc);
  glVertexAttribPointer(pos_loc, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
                        (void *)0);
  glEnableVertexAttribArray(tex_loc);
  glVertexAttribPointer(tex_loc, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
                        (void *)(3 * sizeof(float)));

  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, ts->texture_id);

  const vec3 tint = {1.f, 1.f, 1.f};
  GLint color_loc = glGetUniformLocation(program, "fcolor");
  glUniform3fv(color_loc, 1, (float *)&tint);

  GLint whiteout_uloc = glGetUniformLocation(program, "u_whiteout");
  if (whiteout_uloc >= 0) {
    glUniform1f(whiteout_uloc, 0.f);
  }

  Transform transform;
  transform.translate({x, y});
  transform.scale({w, h});

  GLuint transform_loc = glGetUniformLocation(program, "transform");
  glUniformMatrix3fv(transform_loc, 1, GL_FALSE, (float *)&transform.mat);

  GLuint projection_loc = glGetUniformLocation(program, "projection");
  glUniformMatrix3fv(projection_loc, 1, GL_FALSE, (float *)&proj);

  glDrawArrays(GL_TRIANGLES, 0, 6);

  glBindVertexArray(global_vao);
  gl_has_errors();
}

void RenderSystem::drawMinimap(const mat3 &proj) {
  if (world == nullptr || registry.players.entities.empty())
    return;
  if (!world->should_render_minimap())
    return;

  Entity player = registry.players.entities.front();
  if (!registry.motions.has(player))
    return;

  const TileMap &map = tilemap_system.get_map();
  if (map.width <= 0 || map.height <= 0 || map.tile_width <= 0 ||
      map.tile_height <= 0) {
    return;
  }

  const bool expanded = world->is_minimap_expanded();
  const bool winter_text =
      world->current_biome_postprocess_style() == BiomePostProcessStyle::WINTER;
  const vec3 minimap_text_color =
      winter_text ? vec3{0.05f, 0.05f, 0.05f} : vec3{0.98f, 0.98f, 0.95f};
  const float margin = 12.f;
  const float panel_w = expanded ? 520.f : 156.f;
  const float panel_h = expanded ? 320.f : 104.f;
  const float panel_x = expanded ? (VIRTUAL_W - panel_w) * 0.5f
                                 : (VIRTUAL_W - margin - panel_w);
  const float panel_y = expanded ? (VIRTUAL_H - panel_h) * 0.5f : 10.f;
  const float padding = expanded ? 15.f : 10.f;
  const float inner_x = panel_x + padding;
  const float inner_y = panel_y + padding;
  const float inner_w = panel_w - padding * 2.f;
  const float inner_h = panel_h - padding * 2.f;
  const vec3 panel_shadow = {0.02f, 0.025f, 0.03f};
  const vec3 panel_outer = {0.07f, 0.09f, 0.11f};
  const vec3 panel_inner = {0.15f, 0.18f, 0.21f};
  const vec3 map_shadow = {0.03f, 0.04f, 0.05f};
  const vec3 map_frame = {0.22f, 0.25f, 0.19f};
  const vec3 accent = winter_text ? vec3{0.25f, 0.28f, 0.32f}
                                  : vec3{0.78f, 0.7f, 0.38f};

  drawFilledRect(panel_x + 3.f, panel_y + 3.f, panel_w, panel_h, panel_shadow,
                 0.5f, proj);
  drawFilledRect(panel_x + 1.f, panel_y + 1.f, panel_w, panel_h, panel_shadow,
                 0.3f, proj);
  drawFilledRect(panel_x, panel_y, panel_w, panel_h, panel_outer, 0.92f, proj);
  drawFilledRect(panel_x + 2.f, panel_y + 2.f, panel_w - 4.f, panel_h - 4.f,
                 panel_inner, 0.97f, proj);
  drawFilledRect(panel_x + 4.f, panel_y + 4.f, panel_w - 8.f,
                 expanded ? 24.f : 18.f, accent, 0.2f, proj);
  drawFilledRect(panel_x + 2.f, panel_y + 2.f, panel_w - 4.f, 1.f, accent,
                 0.55f, proj);
  drawFilledRect(panel_x + 2.f, panel_y + panel_h - 3.f, panel_w - 4.f, 1.f,
                 {0.f, 0.f, 0.f}, 0.35f, proj);

  const float map_px_w = (float)(map.width * map.tile_width);
  const float map_px_h = (float)(map.height * map.tile_height);
  const float scale = std::min(inner_w / map_px_w, inner_h / map_px_h);
  const float scaled_w = map_px_w * scale;
  const float scaled_h = map_px_h * scale;
  const float map_x = inner_x + (inner_w - scaled_w) * 0.5f;
  const float map_y = inner_y + (inner_h - scaled_h) * 0.5f;
  const float tile_w = map.tile_width * scale;
  const float tile_h = map.tile_height * scale;
  const vec2 map_center = {map_x + scaled_w * 0.5f, map_y + scaled_h * 0.5f};

  auto is_obstacle_layer = [](const TileLayer &layer) {
    std::string lower_name = layer.name;
    std::transform(lower_name.begin(), lower_name.end(), lower_name.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return lower_name.find("object") != std::string::npos;
  };

  drawFilledRect(map_x + 2.f, map_y + 2.f, scaled_w, scaled_h, map_shadow,
                 0.42f, proj);
  drawFilledRect(map_x - 1.f, map_y - 1.f, scaled_w + 2.f, scaled_h + 2.f,
                 map_frame, 0.5f, proj);
  drawFilledRect(map_x, map_y, scaled_w, scaled_h, {0.1f, 0.14f, 0.1f}, 1.f,
                 proj);

  auto draw_layer_tiles = [&](const TileLayer& layer) {
    for (int row = 0; row < layer.height; ++row) {
      for (int col = 0; col < layer.width; ++col) {
        const int idx = row * layer.width + col;
        if (idx < 0 || idx >= (int)layer.data.size())
          continue;

        const int gid = layer.data[idx];
        if (gid == 0)
          continue;

        const float x = map_x + col * tile_w + tile_w * 0.5f;
        const float y = map_y + row * tile_h + tile_h * 0.5f;
        drawMinimapTile(gid, x, y, tile_w, tile_h, proj);
      }
    }
  };

  for (const auto& layer : map.layers) {
    if (!layer.visible || is_obstacle_layer(layer))
      continue;
    draw_layer_tiles(layer);
  }

  for (const auto& layer : map.layers) {
    if (!layer.visible || !is_obstacle_layer(layer))
      continue;
    draw_layer_tiles(layer);
  }

  const float transition_marker_size = expanded ? 14.f : 10.f;
  const float transition_label_scale = expanded ? 0.22f : 0.14f;
  for (const auto& transition : map.transitions) {
    const float center_x = transition.shape.x + transition.shape.width * 0.5f;
    const float center_y = transition.shape.y + transition.shape.height * 0.5f;
    const float tx = map_x + center_x * scale;
    const float ty = map_y + center_y * scale;
    vec2 dir = {tx - map_center.x, ty - map_center.y};
    const float dir_len = glm::length(dir);
    if (dir_len > 0.001f) {
      dir /= dir_len;
    } else {
      dir = {1.f, 0.f};
    }
    const float angle_deg =
        std::atan2(dir.y, dir.x) * 180.f / (float)M_PI + 90.f;
    const std::string label =
        "To: " + world->map_display_name_for_id(transition.to_map_id);
    const vec2 arrow_pos = {tx, ty};
    const vec2 label_offset = {transition_marker_size * 0.8f,
                               -transition_marker_size * 0.45f};
    const float label_x_unclamped = arrow_pos.x + label_offset.x;
    const float label_y_unclamped = arrow_pos.y + label_offset.y;
    const float label_w = getTextWidth(label, transition_label_scale);

    const float min_x = map_x + 2.f;
    const float max_x = std::max(min_x, map_x + scaled_w - label_w - 2.f);
    const float min_y = map_y + 2.f;
    const float max_y = std::max(min_y, map_y + scaled_h - transition_marker_size - 2.f);

    const float label_x = std::clamp(label_x_unclamped, min_x, max_x);
    const float label_y = std::clamp(label_y_unclamped, min_y, max_y);
    drawWorldSprite(arrow_pos, {transition_marker_size, transition_marker_size},
                    angle_deg, TEXTURE_ASSET_ID::COMPASS_ARROW, proj);
    renderText(label, label_x, label_y,
               transition_label_scale, minimap_text_color);
  }

  const vec2 player_pos = registry.motions.get(player).position;
  const float marker_x = map_x + player_pos.x * scale;
  const float marker_y = map_y + player_pos.y * scale;
  const float marker_size = expanded ? 6.f : 4.f;
  drawFilledRect(marker_x - marker_size * 0.5f + 1.f,
                 marker_y - marker_size * 0.5f + 1.f, marker_size, marker_size,
                 {0.f, 0.f, 0.f}, 0.45f, proj);
  drawFilledRect(marker_x - marker_size * 0.5f, marker_y - marker_size * 0.5f,
                 marker_size, marker_size, {1.f, 0.2f, 0.2f}, 1.f, proj);

  CameraView camera_view =
      getCameraView(camera_position, world->has_camera_override()
                                         ? world->camera_override_zoom()
                                         : CAMERA_ZOOM,
                    true);
  const float view_x = map_x + camera_view.left * scale;
  const float view_y = map_y + camera_view.top * scale;
  const float view_w = (camera_view.right - camera_view.left) * scale;
  const float view_h = (camera_view.bottom - camera_view.top) * scale;
  drawFilledRect(view_x, view_y, view_w, 1.f, {1.f, 1.f, 1.f}, 0.85f, proj);
  drawFilledRect(view_x, view_y + view_h - 1.f, view_w, 1.f, {1.f, 1.f, 1.f},
                 0.85f, proj);
  drawFilledRect(view_x, view_y, 1.f, view_h, {1.f, 1.f, 1.f}, 0.85f, proj);
  drawFilledRect(view_x + view_w - 1.f, view_y, 1.f, view_h, {1.f, 1.f, 1.f},
                 0.85f, proj);

  const float hint_y = panel_y + panel_h - (expanded ? 20.f : 14.f);
  const float hint_scale = expanded ? 0.18f : 0.1f;
  const float key_scale = expanded ? 0.16f : 0.095f;
  const vec3 hint_color =
      winter_text ? vec3{0.05f, 0.05f, 0.05f} : vec3{0.95f, 0.95f, 0.9f};
  auto draw_key_prompt = [&](float x, const std::string& key,
                             const std::string& label) {
    const float key_w = std::max(expanded ? 22.f : 14.f,
                                 getTextWidth(key, key_scale) + 8.f);
    const float key_h = expanded ? 16.f : 11.f;
    drawFilledRect(x + 1.f, hint_y + 1.f, key_w, key_h, {0.f, 0.f, 0.f}, 0.35f,
                   proj);
    drawFilledRect(x, hint_y, key_w, key_h, accent, 0.85f, proj);
    drawFilledRect(x + 1.f, hint_y + 1.f, key_w - 2.f, key_h - 2.f, panel_outer,
                   0.8f, proj);
    const float key_text_x = x + (key_w - getTextWidth(key, key_scale)) * 0.5f;
    const float key_text_y = hint_y + (expanded ? 2.f : 1.f);
    renderText(key, key_text_x, key_text_y, key_scale, hint_color);
    const float label_x = x + key_w + (expanded ? 6.f : 4.f);
    renderText(label, label_x, hint_y + (expanded ? 1.f : 0.f), hint_scale,
               hint_color);
    return label_x + getTextWidth(label, hint_scale);
  };

  float hint_x = panel_x + 10.f;
  hint_x = draw_key_prompt(hint_x, "M", expanded ? "Close" : "Expand") +
           (expanded ? 16.f : 10.f);
  draw_key_prompt(hint_x, "N", "Hide");
}

void RenderSystem::drawEnemyHealthBars(const mat3 &projection) {
  const bool has_player = !registry.players.entities.empty() &&
                          registry.motions.has(registry.players.entities.front());
  vec2 player_pos = {0.f, 0.f};
  if (has_player) {
    player_pos = registry.motions.get(registry.players.entities.front()).position;
  }
  constexpr float ENEMY_HP_BAR_RADIUS = 110.f;

  for (Entity enemy_entity : registry.enemies.entities) {
    if (!registry.motions.has(enemy_entity) || !registry.enemies.has(enemy_entity))
      continue;
    if (registry.deathTimers.has(enemy_entity))
      continue;

    const Enemy &enemy = registry.enemies.get(enemy_entity);
    if (enemy.max_hp <= 0 || enemy.current_hp <= 0)
      continue;
    if (world && !world->should_render_enemy_hp_bar(enemy_entity))
      continue;

    const Motion &motion = registry.motions.get(enemy_entity);
    const bool always_show_hp_bar = enemy.etype == EnemyType::HEALING_BEACON;
    const bool near_player =
        has_player && glm::length(motion.position - player_pos) <= ENEMY_HP_BAR_RADIUS;
    const bool recently_hit = enemy.hp_bar_visible_ms > 0.f;
    if (!always_show_hp_bar && (!near_player || !recently_hit)) {
      continue;
    }

    const float hitbox_height = std::abs(motion.scale.y) * motion.hitbox_scale.y;
    const float width = 18.f;
    const float height = 2.f;
    const float x = motion.position.x - width * 0.5f;
    const float y = motion.position.y - hitbox_height * 0.5f - 15.f;

    float ratio = (float)enemy.current_hp / (float)enemy.max_hp;
    ratio = std::max(0.f, std::min(1.f, ratio));
    vec3 fill_color = {0.2f, 0.85f, 0.2f};
    if (ratio < 0.25f) {
      fill_color = {0.9f, 0.2f, 0.2f};
    } else if (ratio < 0.75f) {
      fill_color = {0.95f, 0.85f, 0.2f};
    }

    drawFilledRect(x - 0.6f, y - 0.6f, width + 1.2f, height + 1.2f, {0.f, 0.f, 0.f},
                   1.f, projection);
    drawFilledRect(x, y, width, height, {0.25f, 0.2f, 0.2f}, 1.f, projection);
    if (ratio > 0.f) {
      drawFilledRect(x, y, width * ratio, height, fill_color, 1.f, projection);
    }

  }
}

void RenderSystem::renderText(const std::string &text, float x, float y,
                              float scale, vec3 color, float opacity) {
  if (text.empty()) return;

  glUseProgram(text_shader);
  static GLuint cached_text_program = 0;
  static GLint text_color_loc = -1;
  static GLint text_opacity_loc = -1;
  static GLint text_projection_loc = -1;
  if (cached_text_program != text_shader) {
    cached_text_program = text_shader;
    text_color_loc = glGetUniformLocation(text_shader, "textColor");
    text_opacity_loc = glGetUniformLocation(text_shader, "textOpacity");
    text_projection_loc = glGetUniformLocation(text_shader, "projection");
  }

  if (text_color_loc >= 0) {
    glUniform3f(text_color_loc, color.x, color.y, color.z);
  }
  const GLint opacity_loc = text_opacity_loc;
  if (opacity_loc >= 0) {
    glUniform1f(opacity_loc, std::clamp(opacity, 0.f, 1.f));
  }

  mat3 projection = createProjectionMatrix(
      vec2(VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f), 1.f, false);
  if (text_projection_loc >= 0) {
    glUniformMatrix3fv(text_projection_loc, 1, GL_FALSE, (float *)&projection);
  }

  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, font_atlas_texture);
  glBindVertexArray(text_VAO);

  std::vector<float> verts;
  verts.reserve(text.size() * 24);

  float cursor = x;
  const float baseline = y + font_ascent_px * scale;
  unsigned char prev = 0;
  bool has_prev = false;
  for (char c : text) {
    auto it = Characters.find(c);
    if (it == Characters.end()) continue;
    const Character &ch = it->second;

    if (has_prev) {
      const uint32_t key =
          (static_cast<uint32_t>(prev) << 8) |
          static_cast<uint32_t>(static_cast<unsigned char>(c));
      auto kern_it = text_kerning.find(key);
      if (kern_it != text_kerning.end()) {
        cursor += (kern_it->second >> 6) * scale;
      }
    }

    float xpos = cursor + ch.bearing.x * scale;
    float ypos = baseline - ch.bearing.y * scale;
    float w = ch.size.x * scale;
    float h = ch.size.y * scale;

    float v[] = {
        xpos,     ypos + h, ch.uv_x0, ch.uv_y1,
        xpos,     ypos,     ch.uv_x0, ch.uv_y0,
        xpos + w, ypos,     ch.uv_x1, ch.uv_y0,
        xpos,     ypos + h, ch.uv_x0, ch.uv_y1,
        xpos + w, ypos,     ch.uv_x1, ch.uv_y0,
        xpos + w, ypos + h, ch.uv_x1, ch.uv_y1,
    };
    verts.insert(verts.end(), v, v + 24);

    cursor += (ch.advance >> 6) * scale;
    prev = static_cast<unsigned char>(c);
    has_prev = true;
  }

  if (!verts.empty()) {
    glBindBuffer(GL_ARRAY_BUFFER, text_VBO);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts.size() * sizeof(float)),
                 verts.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(verts.size() / 4));
  }

  glBindVertexArray(global_vao);
  glBindTexture(GL_TEXTURE_2D, 0);
}

float RenderSystem::getTextWidth(const std::string &text, float scale) {
  size_t h = std::hash<std::string>{}(text);
  h ^= std::hash<float>{}(scale) + 0x9e3779b9 + (h << 6) + (h >> 2);
  auto cached = text_width_cache.find(h);
  if (cached != text_width_cache.end()) return cached->second;

  float width = 0.f;
  unsigned char prev = 0;
  bool has_prev = false;
  for (char c : text) {
    auto it = Characters.find(c);
    if (it != Characters.end()) {
      if (has_prev) {
        const uint32_t key =
            (static_cast<uint32_t>(prev) << 8) |
            static_cast<uint32_t>(static_cast<unsigned char>(c));
        auto kern_it = text_kerning.find(key);
        if (kern_it != text_kerning.end()) {
          width += (kern_it->second >> 6) * scale;
        }
      }
      width += (it->second.advance >> 6) * scale;
      prev = static_cast<unsigned char>(c);
      has_prev = true;
    }
  }
  if (text_width_cache.size() >= 1024) text_width_cache.clear();
  text_width_cache[h] = width;
  return width;
}

void RenderSystem::drawTileLayer(const TileLayer &layer,
                                 const mat3 &projection,
                                 const CameraView &view) {
  const TileMap &map = tilemap_system.get_map();
  int tile_w = map.tile_width;
  int tile_h = map.tile_height;
  if (tile_w <= 0 || tile_h <= 0 || layer.width <= 0 || layer.height <= 0 ||
      layer.data.empty()) {
    return;
  }

  vec3 beacon_layer_tint = {1.f, 1.f, 1.f};
  bool beacon_layer_visible = true;
  float beacon_layer_whiteout = 0.f;
  const bool is_beacon_layer = is_beacon_layer_name(layer.name);
  if (is_beacon_layer &&
      try_get_beacon_layer_tint(layer.name, beacon_layer_tint,
                                beacon_layer_visible,
                                beacon_layer_whiteout) &&
      !beacon_layer_visible) {
    return;
  }

  const int pad = 1;
  const int start_col = std::max(0, (int)std::floor(view.left / tile_w) - pad);
  const int end_col = std::min(layer.width - 1,
                               (int)std::ceil(view.right / tile_w) + pad);
  const int start_row = std::max(0, (int)std::floor(view.top / tile_h) - pad);
  const int end_row = std::min(layer.height - 1,
                               (int)std::ceil(view.bottom / tile_h) + pad);

  for (int row = start_row; row <= end_row; row++) {
    for (int col = start_col; col <= end_col; col++) {
      int idx = row * layer.width + col;
      if (idx < 0 || idx >= (int)layer.data.size()) {
        continue;
      }
      int gid = layer.data[idx];
      if (gid == 0)
        continue;

      float x = col * tile_w + tile_w * 0.5f;
      float y = row * tile_h + tile_h * 0.5f;

      vec3 tint = {1.f, 1.f, 1.f};
      float whiteout = 0.f;
      if (is_beacon_layer) {
        tint = beacon_layer_tint;
        whiteout = beacon_layer_whiteout;
      }

      const auto static_gid_it = layer.static_gids.find(idx);
      if (static_gid_it != layer.static_gids.end()) {
        drawTile(static_gid_it->second, x, y, projection, tint, false,
                 whiteout);
      } else {
        drawTile(gid, x, y, projection, tint, true, whiteout);
      }
    }
  }
}

void RenderSystem::drawTile(int gid, float x, float y, const mat3 &projection,
                            vec3 tint, bool animate, float whiteout) {
  const TilesetInfo *ts = tilemap_system.get_tileset_for_gid(gid);
  if (!ts || ts->texture_id == 0)
    return;

  const TileMap &map = tilemap_system.get_map();
  float tile_w = (float)map.tile_width;
  float tile_h = (float)map.tile_height;

  vec4 uv = tilemap_system.get_tile_uv(gid, animate);

  Transform transform;
  transform.translate({x, y});
  transform.scale({tile_w, tile_h});

  GLuint program = effects[(GLuint)EFFECT_ASSET_ID::TEXTURED];
  glUseProgram(program);
  gl_has_errors();

  static GLuint cached_program = 0;
  static GLint uv_offset_loc = -1;
  static GLint uv_scale_loc = -1;
  static GLint pos_loc = -1;
  static GLint tex_loc = -1;
  static GLint color_loc = -1;
  static GLint whiteout_uloc = -1;
  static GLint alpha_uloc = -1;
  static GLint opacity_uloc = -1;
  static GLint transform_loc = -1;
  static GLint projection_loc = -1;
  if (cached_program != program) {
    cached_program = program;
    uv_offset_loc = glGetUniformLocation(program, "uv_offset");
    uv_scale_loc = glGetUniformLocation(program, "uv_scale");
    pos_loc = glGetAttribLocation(program, "in_position");
    tex_loc = glGetAttribLocation(program, "in_texcoord");
    color_loc = glGetUniformLocation(program, "fcolor");
    whiteout_uloc = glGetUniformLocation(program, "u_whiteout");
    alpha_uloc = glGetUniformLocation(program, "u_alpha");
    opacity_uloc = glGetUniformLocation(program, "opacity");
    transform_loc = glGetUniformLocation(program, "transform");
    projection_loc = glGetUniformLocation(program, "projection");
  }

  if (uv_offset_loc >= 0)
    glUniform2f(uv_offset_loc, 0.f, 0.f);
  if (uv_scale_loc >= 0)
    glUniform2f(uv_scale_loc, 1.f, 1.f);

  glBindVertexArray(tile_vao);
  glBindBuffer(GL_ARRAY_BUFFER, tile_vbo);

  float vertices[] = {
      -0.5f, 0.5f,  0.f, uv.x, uv.w, 0.5f,  0.5f,  0.f, uv.z, uv.w,
      0.5f,  -0.5f, 0.f, uv.z, uv.y, -0.5f, 0.5f,  0.f, uv.x, uv.w,
      0.5f,  -0.5f, 0.f, uv.z, uv.y, -0.5f, -0.5f, 0.f, uv.x, uv.y,
  };

  glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_DYNAMIC_DRAW);

  if (pos_loc >= 0) {
    glEnableVertexAttribArray(pos_loc);
    glVertexAttribPointer(pos_loc, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
                          (void *)0);
  }

  if (tex_loc >= 0) {
    glEnableVertexAttribArray(tex_loc);
    glVertexAttribPointer(tex_loc, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
                          (void *)(3 * sizeof(float)));
  }

  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, ts->texture_id);

  if (color_loc >= 0) {
    glUniform3fv(color_loc, 1, (float *)&tint);
  }

  if (whiteout_uloc >= 0) {
    glUniform1f(whiteout_uloc, whiteout);
  }

  if (alpha_uloc >= 0) {
    glUniform1f(alpha_uloc, 1.f);
  }

  if (opacity_uloc >= 0) {
    glUniform1f(opacity_uloc, 1.f);
  }

  if (transform_loc >= 0) {
    glUniformMatrix3fv(transform_loc, 1, GL_FALSE, (float *)&transform.mat);
  }

  if (projection_loc >= 0) {
    glUniformMatrix3fv(projection_loc, 1, GL_FALSE, (float *)&projection);
  }

  glDrawArrays(GL_TRIANGLES, 0, 6);

  glBindVertexArray(global_vao);
  gl_has_errors();
}

void RenderSystem::drawParticles(const mat3 &projection) {
  if (registry.particles.entities.empty())
    return;

  GLuint program = effects[(GLuint)EFFECT_ASSET_ID::PARTICLE];
  glUseProgram(program);

  std::vector<ParticleInstance> instances;
  for (Entity entity : registry.particles.entities) {
    if (!registry.motions.has(entity))
      continue;
    const Particle &particle = registry.particles.get(entity);

    if (particle.blob_texture_index >= 0)
      continue;

    const Motion &motion = registry.motions.get(entity);
    instances.push_back({motion.position, motion.scale, particle.color,
                         particle.life_ms / particle.max_life_ms});
  }

  if (instances.empty())
    return;

  glBindBuffer(GL_ARRAY_BUFFER, particle_vbo);
  glBufferData(GL_ARRAY_BUFFER, instances.size() * sizeof(ParticleInstance),
               instances.data(), GL_DYNAMIC_DRAW);

  const GLuint vbo = vertex_buffers[(GLuint)GEOMETRY_BUFFER_ID::SPRITE];
  const GLuint ibo = index_buffers[(GLuint)GEOMETRY_BUFFER_ID::SPRITE];
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);

  GLint pos_loc = glGetAttribLocation(program, "in_position");
  glEnableVertexAttribArray(pos_loc);
  glVertexAttribPointer(pos_loc, 3, GL_FLOAT, GL_FALSE, sizeof(TexturedVertex),
                        (void *)0);

  glBindBuffer(GL_ARRAY_BUFFER, particle_vbo);

  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(ParticleInstance),
                        (void *)offsetof(ParticleInstance, pos));
  glVertexAttribDivisor(1, 1);

  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(ParticleInstance),
                        (void *)offsetof(ParticleInstance, scale));
  glVertexAttribDivisor(2, 1);

  glEnableVertexAttribArray(3);
  glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(ParticleInstance),
                        (void *)offsetof(ParticleInstance, color));
  glVertexAttribDivisor(3, 1);

  glEnableVertexAttribArray(4);
  glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, sizeof(ParticleInstance),
                        (void *)offsetof(ParticleInstance, life));
  glVertexAttribDivisor(4, 1);

  GLuint projection_loc = glGetUniformLocation(program, "projection");
  glUniformMatrix3fv(projection_loc, 1, GL_FALSE, (float *)&projection);

  glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, nullptr,
                          (GLsizei)instances.size());

  glVertexAttribDivisor(1, 0);
  glVertexAttribDivisor(2, 0);
  glVertexAttribDivisor(3, 0);
  glVertexAttribDivisor(4, 0);

  glBindVertexArray(global_vao);
  gl_has_errors();
}
