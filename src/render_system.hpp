#pragma once

#include <array>
#include <tuple>
#include <utility>

#include "common.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "../ext/project_path.hpp"

// System responsible for setting up OpenGL and for rendering all the
// visual entities in the game
class RenderSystem {
  /**
   * The following arrays store the assets the game will use. They are loaded
   * at initialization and are assumed to not be modified by the render loop.
   *
   * Whenever possible, add to these lists instead of creating dynamic state
   * it is easier to debug and faster to execute for the computer.
   */
  std::array<GLuint, texture_count> texture_gl_handles;
  std::array<ivec2, texture_count> texture_dimensions;

  // Make sure these paths remain in sync with the associated enumerators.
  // Associated id with .obj path
  const std::vector<std::pair<GEOMETRY_BUFFER_ID, std::string>> mesh_paths = {
      std::pair<GEOMETRY_BUFFER_ID, std::string>(GEOMETRY_BUFFER_ID::CHICKEN,
                                                 mesh_path("chicken.obj"))
      // specify meshes of other assets here
  };

  // 3D mesh paths (OBJ + MTL pairs)
  const std::vector<std::tuple<GEOMETRY_BUFFER_ID, std::string, std::string>> mesh3d_paths = {
      {GEOMETRY_BUFFER_ID::TREE_001,
       std::string(PROJECT_SOURCE_DIR) + "Low_Poly_Foliage_Pack_001/OBJ Files/Low_Poly_Tree_001.obj",
       std::string(PROJECT_SOURCE_DIR) + "Low_Poly_Foliage_Pack_001/OBJ Files/Low_Poly_Tree_001.mtl"},
      {GEOMETRY_BUFFER_ID::TREE_002,
       std::string(PROJECT_SOURCE_DIR) + "Low_Poly_Foliage_Pack_001/OBJ Files/Low_Poly_Tree_002.obj",
       std::string(PROJECT_SOURCE_DIR) + "Low_Poly_Foliage_Pack_001/OBJ Files/Low_Poly_Tree_002.mtl"},
      {GEOMETRY_BUFFER_ID::TREE_003,
       std::string(PROJECT_SOURCE_DIR) + "Low_Poly_Foliage_Pack_001/OBJ Files/Low_Poly_Tree_003.obj",
       std::string(PROJECT_SOURCE_DIR) + "Low_Poly_Foliage_Pack_001/OBJ Files/Low_Poly_Tree_003.mtl"},
      {GEOMETRY_BUFFER_ID::BUSH_001,
       std::string(PROJECT_SOURCE_DIR) + "Low_Poly_Foliage_Pack_001/OBJ Files/Low_Poly_Bush_001.obj",
       std::string(PROJECT_SOURCE_DIR) + "Low_Poly_Foliage_Pack_001/OBJ Files/Low_Poly_Bush_001.mtl"},
      {GEOMETRY_BUFFER_ID::BUSH_002,
       std::string(PROJECT_SOURCE_DIR) + "Low_Poly_Foliage_Pack_001/OBJ Files/Low_Poly_Bush_002.obj",
       std::string(PROJECT_SOURCE_DIR) + "Low_Poly_Foliage_Pack_001/OBJ Files/Low_Poly_Bush_002.mtl"},
      {GEOMETRY_BUFFER_ID::HATCHET,
       std::string(PROJECT_SOURCE_DIR) + "assets2/Powerups and Pickups/glTF/Hatchet.glb",
       ""},  // GLB files don't need separate MTL
  };

  // Make sure these paths remain in sync with the associated enumerators (see
  // TEXTURE_ASSET_ID).
  const std::array<std::string, texture_count> texture_paths = {
      textures_path("invaders/blue_1.png"),
      textures_path("invaders/blue_2.png"),
      textures_path("invaders/blue_3.png")};


  std::array<GLuint, effect_count> effects;
  // Make sure these paths remain in sync with the associated enumerators.
  const std::array<std::string, effect_count> effect_paths = {
      shader_path("coloured"), shader_path("egg"), shader_path("chicken"),
      shader_path("textured"), shader_path("vignette"), shader_path("mesh3d")};

  std::array<GLuint, geometry_count> vertex_buffers;
  std::array<GLuint, geometry_count> index_buffers;
  std::array<Mesh, geometry_count> meshes;
  std::array<Mesh3D, geometry_count> meshes3d;  // 3D meshes with normals

public:
  float vignette_trigger_time = -1.0f;
  Camera camera;  // 3D camera for perspective rendering

  // Initialize the window
  bool init(GLFWwindow *window);

  template <class T>
  void bindVBOandIBO(GEOMETRY_BUFFER_ID gid, std::vector<T> vertices,
                     std::vector<uint16_t> indices);

  void triggerVignette();

  void initializeGlTextures();

  void initializeGlEffects();

  void initializeGlMeshes();
  void initializeGl3DMeshes();  // Load 3D meshes

  Mesh &getMesh(GEOMETRY_BUFFER_ID id) { return meshes[(int)id]; };
  Mesh3D &getMesh3D(GEOMETRY_BUFFER_ID id) { return meshes3d[(int)id]; };

  void initializeGlGeometryBuffers();

  // Initialize the screen texture used as intermediate render target
  // The draw loop first renders to this texture, then it is used for the
  // vignette shader
  bool initScreenTexture();

  // Destroy resources associated to one or all entities created by the system
  ~RenderSystem();

  // Draw all entities
  void draw();

  mat3 createProjectionMatrix();
  mat4 createProjectionMatrix3D();
  mat4 createViewMatrix();

  Entity get_screen_state_entity() { return screen_state_entity; }

private:
  // Internal drawing functions for each entity type
  void drawTexturedMesh(Entity entity, const mat3 &projection);
  void draw3DMesh(Entity entity, const mat4 &projection, const mat4 &view);
  void drawToScreen();

  // Window handle
  GLFWwindow *window;

  // Screen texture handles
  GLuint frame_buffer;
  GLuint off_screen_render_buffer_color;
  GLuint off_screen_render_buffer_depth;

  Entity screen_state_entity;
};

bool loadEffectFromFile(const std::string &vs_path, const std::string &fs_path,
                        GLuint &out_program);
