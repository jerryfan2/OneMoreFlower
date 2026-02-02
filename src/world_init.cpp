#include "world_init.hpp"
#include "common.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include <iostream>

// Create the player entity with animation
Entity createPlayer(RenderSystem *renderer, vec2 position) {
  auto entity = Entity();

  // Mark as player
  registry.players.emplace(entity);

  // Set up animation with blue invader frames
  Animation &animation = registry.animations.emplace(entity);
  animation.frames = {TEXTURE_ASSET_ID::PLAYER_1,
                      TEXTURE_ASSET_ID::PLAYER_2,
                      TEXTURE_ASSET_ID::PLAYER_3};
  animation.loop = true;
  animation.frame_time_ms = 200.f;

  // Store a reference to the mesh
  Mesh &mesh = renderer->getMesh(GEOMETRY_BUFFER_ID::SPRITE);
  registry.meshPtrs.emplace(entity, &mesh);

  // Initialize the motion
  auto &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0.0f, 0.0f};
  motion.position = position;
  motion.scale = vec2({PLAYER_BB_WIDTH, PLAYER_BB_HEIGHT});

  // Set up render request
  registry.renderRequests.insert(entity, {TEXTURE_ASSET_ID::PLAYER_1,
                                          EFFECT_ASSET_ID::TEXTURED,
                                          GEOMETRY_BUFFER_ID::SPRITE});

  // Default color (white = no tint)
  registry.colors.emplace(entity, vec3(1.0f, 1.0f, 1.0f));

  return entity;
}

Entity createLine(vec2 position, vec2 scale) {
  Entity entity = Entity();

  // Store a reference to the potentially re-used mesh object (the value is
  // stored in the resource cache)
  registry.renderRequests.insert(
      entity, {// usage TEXTURE_COUNT when no texture is needed, i.e., an .obj
               // or other vertices are used instead
               TEXTURE_ASSET_ID::TEXTURE_COUNT, EFFECT_ASSET_ID::EGG,
               GEOMETRY_BUFFER_ID::DEBUG_LINE});

  // Create motion
  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0, 0};
  motion.position = position;
  motion.scale = scale;

  registry.debugComponents.emplace(entity);
  return entity;
}

// LEGACY - for creating a chicken from geometry (i.e., not an image-based
// sprite)
Entity createChicken(RenderSystem *renderer, vec2 pos) {
  auto entity = Entity();

  // Store a reference to the potentially re-used mesh object
  Mesh &mesh = renderer->getMesh(GEOMETRY_BUFFER_ID::CHICKEN);
  registry.meshPtrs.emplace(entity, &mesh);

  // Setting initial motion values
  Motion &motion = registry.motions.emplace(entity);
  motion.position = pos;
  motion.angle = 0.f;
  motion.velocity = {0.f, 0.f};
  motion.scale = mesh.original_size * 300.f;
  motion.scale.y *= -1; // point front to the right

  // create an (empty) Player component
  registry.players.emplace(entity);
  registry.renderRequests.insert(
      entity, {// usage TEXTURE_COUNT when no texture is needed, i.e., an .obj
               // or other vertices are used instead
               TEXTURE_ASSET_ID::TEXTURE_COUNT, EFFECT_ASSET_ID::CHICKEN,
               GEOMETRY_BUFFER_ID::CHICKEN});

  return entity;
}
