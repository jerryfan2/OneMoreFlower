#pragma once
#include "../ext/stb_image/stb_image.h"
#include "common.hpp"
#include <unordered_map>
#include <vector>

// Player component - marks an entity as the player
struct Player {
    int flowers_collected = 0;
};

// Axe component
struct Axe {
    int node_index = -1;
};

// Flower component
struct Flower {
    int node_index = -1;
};

// Breakable component - marks an entity as breakable by the player with an axe
struct Breakable {
    int node_index = -1;
    float radius = 1.5f; // how close the player must be
};

// Pickupable component - marks an entity as pickupable by the player
struct Pickupable {
    float radius = 1.0f;
    int node_index = -1;  // Index into Scene3D.nodes for 3D rendering
};

// Held component - marks an entity as being held by the player
struct Held {
    vec3 offset = {0.5f, 0.5f, 0.0f};  // Position offset from player
    int node_index = -1;  // Index into Scene3D.nodes for 3D rendering
};

// All data relevant to the motion of entities
struct Motion {
  vec3 position = {0, 0, 0};
  vec3 velocity = {0, 0, 0};
  float speed = 0.0f;
};

// Data structure for storing collidable entities and bounding box
struct Collidable {
  vec3 bounding_box_min = {0, 0, 0}; // in world coordinates (except for player)
  vec3 bounding_box_max = {0, 0, 0};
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

// Single Vertex Buffer element for 3D meshes
struct Vertex3D {
  vec3 position;
  vec3 normal;
  vec3 color;
  vec2 texcoord;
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

// 3D Mesh 
struct Mesh3D {
  std::string name;
  std::vector<Vertex3D> vertices;
  std::vector<uint32_t> indices;
  vec3 bounding_box_min = {0, 0, 0};
  vec3 bounding_box_max = {0, 0, 0};
  int texture_index = -1;
};

// 3D scene node (preserves hierarchy and local transformations) 
struct SceneNode {
  std::string name;
  mat4 local_transform = mat4(1.0f);  // Local transformation matrix
  mat4 world_transform = mat4(1.0f);  // Computed world transformation
  int mesh_index = -1;                 // Index into meshes array, -1 if no mesh
  std::vector<int> children;           // Indices of child nodes
  int parent = -1;                     // Index of parent node, -1 if root
};

struct Texture3D {
  int width = 0;
  int height = 0;
  int channels = 0;
  std::vector<unsigned char> data;
};

// Container for a loaded 3D scene
struct Scene3D {
  std::vector<Mesh3D> meshes;
  std::vector<SceneNode> nodes;
  std::vector<int> root_nodes;
  std::vector<Texture3D> textures;
  
  // Maps glTF mesh index -> vector of Mesh3D indices
  std::vector<std::vector<int>> gltf_mesh_to_mesh3d;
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
  MESH3D = VIGNETTE + 1,
  EFFECT_COUNT = MESH3D + 1
};
const int effect_count = (int)EFFECT_ASSET_ID::EFFECT_COUNT;

enum class GEOMETRY_BUFFER_ID {
  CHICKEN = 0,
  SPRITE = CHICKEN + 1,
  EGG = SPRITE + 1,
  DEBUG_LINE = EGG + 1,
  SCREEN_TRIANGLE = DEBUG_LINE + 1,
  GEOMETRY_COUNT = SCREEN_TRIANGLE + 1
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
