#pragma once

#include <array>
#include <utility>

#include "common.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/tiny_ecs.hpp"

struct Camera3D {
  // Camera distance and height behind the player
  float follow_distance = 10.0f;  // Distance behind the player
  float follow_height = 8.0f;     // Height above the player
  
  // Current and target positions for smooth interpolation
  vec3 current_offset = {0.0f, 8.0f, 10.0f};  // Current camera offset (smoothly interpolated)
  vec3 target_offset = {0.0f, 8.0f, 10.0f};   // Target offset based on player direction
  vec3 target = {0.0f, 0.0f, 0.0f};
  vec3 current_target = {0.0f, 0.0f, 0.0f};   // Smoothly interpolated target position
  vec3 up = {0.0f, 1.0f, 0.0f};
  
  // Player facing direction (angle in radians, 0 = positive Z)
  float player_facing_angle = 0.0f;
  
  // Smoothing factors (lower = smoother/slower)
  float position_smoothing = 4.0f;  // How fast the camera follows position
  float rotation_smoothing = 3.0f;  // How fast the camera rotates behind player
  
  // Orthographic size
  float ortho_size = 4.0f;
  float aspect_ratio = 4.0f / 3.0f;
  float near_plane = 0.1f;
  float far_plane = 100.0f;
  
  vec3 getPosition() const {
    return current_target + current_offset;
  }
  
  mat4 getViewMatrix() const {
    return glm::lookAt(getPosition(), current_target, up);
  }
  
  mat4 getProjectionMatrix() const {
    float halfWidth = ortho_size * aspect_ratio;
    float halfHeight = ortho_size;
    return glm::ortho(-halfWidth, halfWidth, -halfHeight, halfHeight, near_plane, far_plane);
  }
  
  mat4 getViewProjectionMatrix() const {
    return getProjectionMatrix() * getViewMatrix();
  }
  
  // Update the target offset based on player facing direction
  void updateTargetOffset() {
    // Position camera behind the player (opposite to facing direction)
    float camera_angle = player_facing_angle + glm::pi<float>();  // Opposite direction
    target_offset.x = follow_distance * sin(camera_angle);
    target_offset.y = follow_height;
    target_offset.z = follow_distance * cos(camera_angle);
  }
  
  // Set player facing direction from velocity
  void setPlayerDirection(vec3 velocity) {
    // Only update direction if player is moving
    float xz_speed = glm::length(vec2(velocity.x, velocity.z));
    if (xz_speed > 0.1f) {
      player_facing_angle = atan2(velocity.x, velocity.z);
      updateTargetOffset();
    }
  }
  
  // Set target position to follow
  void setTarget(vec3 new_target) {
    target = new_target;
  }
  
  // Update smooth interpolation (call every frame with delta time)
  void update(float dt) {
    // Smoothly interpolate camera position
    float pos_factor = 1.0f - exp(-position_smoothing * dt);
    current_target = glm::mix(current_target, target, pos_factor);
    
    // Smoothly interpolate camera rotation/offset
    float rot_factor = 1.0f - exp(-rotation_smoothing * dt);
    current_offset = glm::mix(current_offset, target_offset, rot_factor);
  }
};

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

  Scene3D loaded_scene;
  std::vector<GLuint> scene_vbos;
  std::vector<GLuint> scene_ibos;
  std::vector<GLuint> scene_vaos;
  std::vector<GLuint> scene_textures;
  bool scene_loaded = false;
  int player_node_index = -1;
  
  Camera3D camera;

public:
  float vignette_trigger_time = -1.0f;

  // Initialize the window
  bool init(GLFWwindow *window);

  template <class T>
  void bindVBOandIBO(GEOMETRY_BUFFER_ID gid, std::vector<T> vertices,
                     std::vector<uint16_t> indices);

  void triggerVignette();

  void initializeGlTextures();

  void initializeGlEffects();

  void initializeGlMeshes();

  Mesh &getMesh(GEOMETRY_BUFFER_ID id) { return meshes[(int)id]; };

  void initializeGlGeometryBuffers();
  
  bool loadScene3D(const std::string& filepath);
  void initializeScene3DBuffers();
  void draw3DScene(const mat4& viewProjection);
  
  void updateCamera(float elapsed_ms);  // Update camera with smooth following
  void updateCameraTarget();
  int findPlayerNodeIndex() const;
  vec3 getInitialPlayerPosition() const;
  
  vec3 getPlayerPosition() const;
  void updatePlayerNodeTransform();
  
  int findNodeIndexByName(const std::string& search_name) const;
  std::vector<int> findAllNodeIndicesByName(const std::string& search_name) const;
  void hideNode(int node_index);
  vec3 getNodePosition(int node_index) const;
  void setNodePosition(int node_index, const vec3& position);

  // Initialize the screen texture used as intermediate render target
  // The draw loop first renders to this texture, then it is used for the
  // vignette shader
  bool initScreenTexture();

  // Destroy resources associated to one or all entities created by the system
  ~RenderSystem();

  // Draw all entities
  void draw();

  mat3 createProjectionMatrix();

  Entity get_screen_state_entity() { return screen_state_entity; }

  mat4 getNodeWorldTransform(int node_index) const;

  mat4 getPlayerWorldTransform() const;

  vec3 getNodeBoundingBoxMin(int node_index) const;
  vec3 getNodeBoundingBoxMax(int node_index) const;

  vec3 getPlayerBoundingBoxMin() const;
  vec3 getPlayerBoundingBoxMax() const;

  bool nodeHasMesh(int node_index) const;

  std::pair<vec3, vec3> getNodeBoundingBoxes(int node_index);
  std::pair<vec3, vec3> getPlayerBoundingBoxes();

  size_t getNodeCount() const;
  std::string getNodeName(int node_index) const;
  int getPlayerNodeIndex() const { return player_node_index; }

  vec3 screenToWorldXZ(float screen_x, float screen_y) const;

private:
  void drawToScreen();

  // Window handle
  GLFWwindow *window;

  // Screen texture handles
  GLuint frame_buffer;
  GLuint off_screen_render_buffer_color;
  GLuint off_screen_render_buffer_depth;

  Entity screen_state_entity;
  
  GLuint default_vao;
};

bool loadEffectFromFile(const std::string &vs_path, const std::string &fs_path,
                        GLuint &out_program);
