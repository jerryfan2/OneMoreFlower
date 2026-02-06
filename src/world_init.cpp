#include "world_init.hpp"
#include "common.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include <iostream>
#include <random>

// Create the player entity in 3D
Entity createPlayer(RenderSystem *renderer, vec3 position) {
  auto entity = Entity();

  // Mark as player
  registry.players.emplace(entity);

  // Add gravity component for physics
  Gravity& gravity = registry.gravityObjects.emplace(entity);
  gravity.is_grounded = true;

  auto &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0.0f, 0.0f, 0.0f};
  motion.position = position;
  motion.scale = vec3(1.f, 1.f, 1.f); 

  // Set up render request for 3D mesh
  registry.renderRequests.insert(entity, {
    TEXTURE_ASSET_ID::TEXTURE_COUNT,  // No texture
    EFFECT_ASSET_ID::MESH3D,
    GEOMETRY_BUFFER_ID::CHARACTER
  });

  return entity;
}

// Create the ground plane
Entity createGroundPlane(RenderSystem *renderer) {
  auto entity = Entity();

  auto &motion = registry.motions.emplace(entity);
  motion.position = vec3(0.f, 0.f, 0.f);
  motion.scale = vec3(1.f, 1.f, 1.f);
  motion.angle = 0.f;
  motion.velocity = vec3(0.f);

  registry.renderRequests.insert(entity, {
    TEXTURE_ASSET_ID::TEXTURE_COUNT,
    EFFECT_ASSET_ID::MESH3D,
    GEOMETRY_BUFFER_ID::GROUND_PLANE
  });

  return entity;
}

// Create a tree at the given position
Entity createTree(RenderSystem *renderer, vec3 position, GEOMETRY_BUFFER_ID tree_type) {
  auto entity = Entity();

  // Get the mesh size for collision
  Mesh3D& mesh = renderer->getMesh3D(tree_type);
  vec3 mesh_size = mesh.original_size;

  auto &motion = registry.motions.emplace(entity);
  motion.position = position;
  motion.scale = vec3(1.f, 1.f, 1.f);
  motion.angle = 0.f;
  motion.velocity = vec3(0.f);

  // Add obstacle component for collision - use mesh bounds but narrower for trunk
  Obstacle& obstacle = registry.obstacles.emplace(entity);
  // Use a narrower collision for the trunk (about 20% of mesh width)
  obstacle.aabb_half_extents = vec3(mesh_size.x * 0.15f, mesh_size.y * 0.5f, mesh_size.z * 0.15f);

  registry.renderRequests.insert(entity, {
    TEXTURE_ASSET_ID::TEXTURE_COUNT,
    EFFECT_ASSET_ID::MESH3D,
    tree_type
  });

  return entity;
}

// Create a bush at the given position
Entity createBush(RenderSystem *renderer, vec3 position, GEOMETRY_BUFFER_ID bush_type) {
  auto entity = Entity();

  // Get the mesh size for collision
  Mesh3D& mesh = renderer->getMesh3D(bush_type);
  vec3 mesh_size = mesh.original_size;

  auto &motion = registry.motions.emplace(entity);
  motion.position = position;
  motion.scale = vec3(1.f, 1.f, 1.f);
  motion.angle = 0.f;
  motion.velocity = vec3(0.f);

  // Bushes use their full mesh bounds for collision
  Obstacle& obstacle = registry.obstacles.emplace(entity);
  obstacle.aabb_half_extents = mesh_size * 0.4f;  // 80% of mesh size

  registry.renderRequests.insert(entity, {
    TEXTURE_ASSET_ID::TEXTURE_COUNT,
    EFFECT_ASSET_ID::MESH3D,
    bush_type
  });

  return entity;
}

// Create a hatchet at the given position
Entity createHatchet(RenderSystem *renderer, vec3 position) {
  auto entity = Entity();

  auto &motion = registry.motions.emplace(entity);
  motion.position = position;
  motion.scale = vec3(0.25f);  // 4x smaller
  motion.angle = 0.f;
  motion.velocity = vec3(0.f);

  // Add gravity so it falls and lands on ground
  registry.gravityObjects.emplace(entity);

  // Make it pickupable
  Pickupable& pickupable = registry.pickupables.emplace(entity);
  pickupable.pickup_radius = 4.0f;  // Player must be within 4 units to pick up

  registry.renderRequests.insert(entity, {
    TEXTURE_ASSET_ID::TEXTURE_COUNT,
    EFFECT_ASSET_ID::MESH3D,
    GEOMETRY_BUFFER_ID::HATCHET
  });

  return entity;
}


void createForestScene(RenderSystem *renderer) {
  std::random_device rd;
  std::mt19937 gen(rd());
  std::uniform_real_distribution<float> pos_dist(-40.f, 40.f);
  std::uniform_real_distribution<float> angle_dist(0.f, 360.f);
  std::uniform_int_distribution<int> tree_type_dist(0, 2);
  std::uniform_int_distribution<int> bush_type_dist(0, 1);

  // Create ground
  createGroundPlane(renderer);

  // Create a hatchet near the player spawn (right in front)
  createHatchet(renderer, vec3(0.f, 1.f, 2.f));

  // Create trees scattered around
  std::vector<GEOMETRY_BUFFER_ID> tree_types = {
    GEOMETRY_BUFFER_ID::TREE_001,
    GEOMETRY_BUFFER_ID::TREE_002,
    GEOMETRY_BUFFER_ID::TREE_003
  };
  
  std::vector<GEOMETRY_BUFFER_ID> bush_types = {
    GEOMETRY_BUFFER_ID::BUSH_001,
    GEOMETRY_BUFFER_ID::BUSH_002
  };

  // Place 20 trees
  for (int i = 0; i < 20; i++) {
    float x = pos_dist(gen);
    float z = pos_dist(gen);
    
    // Avoid placing trees too close to the center (player spawn)
    if (abs(x) < 5.f && abs(z) < 5.f) {
      x += (x >= 0 ? 5.f : -5.f);
    }
    
    GEOMETRY_BUFFER_ID tree_type = tree_types[tree_type_dist(gen)];
    createTree(renderer, vec3(x, 0.f, z), tree_type);
  }

  // Place 15 bushes
  for (int i = 0; i < 15; i++) {
    float x = pos_dist(gen);
    float z = pos_dist(gen);
    
    // Avoid center
    if (abs(x) < 3.f && abs(z) < 3.f) {
      x += (x >= 0 ? 3.f : -3.f);
    }
    
    GEOMETRY_BUFFER_ID bush_type = bush_types[bush_type_dist(gen)];
    createBush(renderer, vec3(x, 0.f, z), bush_type);
  }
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
  motion.velocity = vec3(0, 0, 0);
  motion.position = vec3(position.x, 0.f, position.y);
  motion.scale = vec3(scale.x, 1.f, scale.y);

  registry.debugComponents.emplace(entity);
  return entity;
}
