#pragma once
#include "../ext/stb_image/stb_image.h"
#include "common.hpp"
#include <unordered_map>
#include <vector>

// Player component - marks an entity as the player
struct Player {
  // Player-specific properties (is_grounded is handled by Gravity component)
};

// Gravity component - marks an entity as affected by gravity
struct Gravity {
  bool is_grounded = false;
};

// Pickupable component - marks an entity as pickupable by the player
struct Pickupable {
  float pickup_radius = 3.0f;  // How close the player needs to be to pick it up
};

// HeldItem component - marks an entity as being held by another entity
struct HeldItem {
  Entity holder;           // The entity holding this item
  vec3 offset = {0.5f, 0.5f, 0.f};  // Offset from holder's position
  float rotation_offset = 0.f;      // Additional Y-axis rotation (degrees)
  float pitch_offset = 0.f;         // X-axis tilt (degrees) - tilts blade forward/back
  float roll_offset = 0.f;          // Z-axis roll (degrees) - tilts blade left/right
};

// All data relevant to the shape and motion of entities (3D)
struct Motion {
  vec3 position = {0, 0, 0};  // 3D position (x, y=height, z)
  float angle = 0;            // Y-axis rotation (facing direction)
  vec3 velocity = {0, 0, 0};  // 3D velocity
  vec3 scale = {1, 1, 1};     // 3D scale
};

// Stucture to store collision information
struct Collision {
  // Note, the first object is stored in the ECS container.entities
  Entity other; // the second object involved in the collision
  Collision(Entity &other) { this->other = other; };
};

// Data structure for toggling debug mode
struct Debug {
  bool in_debug_mode = 0;
  bool in_freeze_mode = 0;
};
extern Debug debugging;

// Sets the brightness of the screen
struct ScreenState {
  float darken_screen_factor = -1;
};

// A struct to refer to debugging graphics in the ECS
struct DebugComponent {
  // Note, an empty struct has size 1
};

// A timer component (can be used for various timed events)
struct DeathTimer {
  float counter_ms = 3000;
};

// Single Vertex Buffer element for non-textured meshes (coloured.vs.glsl &
// chicken.vs.glsl)
struct ColoredVertex {
  vec3 position;
  vec3 color;
};

// Single Vertex Buffer element for textured sprites (textured.vs.glsl)
struct TexturedVertex {
  vec3 position;
  vec2 texcoord;
};

// Single Vertex Buffer element for 3D meshes with lighting (mesh3d.vs.glsl)
struct Vertex3D {
  vec3 position;
  vec3 normal;
  vec3 color;
};

// Mesh datastructure for storing vertex and index buffers
struct Mesh {
  static bool loadFromOBJFile(std::string obj_path,
                              std::vector<ColoredVertex> &out_vertices,
                              std::vector<uint16_t> &out_vertex_indices,
                              vec2 &out_size);
  vec2 original_size = {1, 1};
  std::vector<ColoredVertex> vertices;
  std::vector<uint16_t> vertex_indices;
};

// 3D Mesh datastructure for storing vertex and index buffers with normals
struct Mesh3D {
  static bool loadFromOBJFile(std::string obj_path, std::string mtl_path,
                              std::vector<Vertex3D> &out_vertices,
                              std::vector<uint16_t> &out_vertex_indices,
                              vec3 &out_size);
  vec3 original_size = {1, 1, 1};
  std::vector<Vertex3D> vertices;
  std::vector<uint16_t> vertex_indices;
};

// Component to mark an entity as a solid obstacle (for collision)
struct Obstacle {
  vec3 aabb_half_extents = {1, 1, 1};  // Half-size of axis-aligned bounding box
};

/**
 * The following enumerators represent global identifiers refering to graphic
 * assets. For example TEXTURE_ASSET_ID are the identifiers of each texture
 * currently supported by the system.
 *
 * So, instead of referring to a game asset directly, the game logic just
 * uses these enumerators and the RenderRequest struct to inform the renderer
 * how to structure the next draw command.
 *
 * There are 2 reasons for this:
 *
 * First, game assets such as textures and meshes are large and should not be
 * copied around as this wastes memory and runtime. Thus separating the data
 * from its representation makes the system faster.
 *
 * Second, it is good practice to decouple the game logic from the render logic.
 * Imagine, for example, changing from OpenGL to Vulkan, if the game logic
 * depends on OpenGL semantics it will be much harder to do the switch than if
 * the renderer encapsulates all asset data and the game logic is agnostic to
 * it.
 *
 * The final value in each enumeration is both a way to keep track of how many
 * enums there are, and as a default value to represent uninitialized fields.
 */

enum class TEXTURE_ASSET_ID {
  // Player animation frames (blue invader)
  PLAYER_1 = 0,
  PLAYER_2 = PLAYER_1 + 1,
  PLAYER_3 = PLAYER_2 + 1,
  TEXTURE_COUNT = PLAYER_3 + 1
};
const int texture_count = (int)TEXTURE_ASSET_ID::TEXTURE_COUNT;

enum class EFFECT_ASSET_ID {
  COLOURED = 0,
  EGG = COLOURED + 1,
  CHICKEN = EGG + 1,
  TEXTURED = CHICKEN + 1,
  VIGNETTE = TEXTURED + 1,
  MESH3D = VIGNETTE + 1,  // 3D mesh with lighting
  EFFECT_COUNT = MESH3D + 1
};
const int effect_count = (int)EFFECT_ASSET_ID::EFFECT_COUNT;

enum class GEOMETRY_BUFFER_ID {
  CHICKEN = 0,
  SPRITE = CHICKEN + 1,
  EGG = SPRITE + 1,
  DEBUG_LINE = EGG + 1,
  SCREEN_TRIANGLE = DEBUG_LINE + 1,
  GROUND_PLANE = SCREEN_TRIANGLE + 1,
  TREE_001 = GROUND_PLANE + 1,
  TREE_002 = TREE_001 + 1,
  TREE_003 = TREE_002 + 1,
  BUSH_001 = TREE_003 + 1,
  BUSH_002 = BUSH_001 + 1,
  CHARACTER = BUSH_002 + 1,
  HATCHET = CHARACTER + 1,
  GEOMETRY_COUNT = HATCHET + 1
};
const int geometry_count = (int)GEOMETRY_BUFFER_ID::GEOMETRY_COUNT;

struct RenderRequest {
  TEXTURE_ASSET_ID used_texture = TEXTURE_ASSET_ID::TEXTURE_COUNT;
  EFFECT_ASSET_ID used_effect = EFFECT_ASSET_ID::EFFECT_COUNT;
  GEOMETRY_BUFFER_ID used_geometry = GEOMETRY_BUFFER_ID::GEOMETRY_COUNT;
};

struct Animation {
  std::vector<TEXTURE_ASSET_ID> frames;
  int current_frame = 0;
  float frame_time_ms = 200.f;
  float elapsed_time_ms = 0.f;
  bool loop = false;
};
