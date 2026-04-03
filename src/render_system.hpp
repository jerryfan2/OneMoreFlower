#pragma once

#include <array>
#include <map>
#include <unordered_map>
#include <utility>

#include "common.hpp"
#include "tilemap_system.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "world_system.hpp"

struct Character {
  ivec2 size;
  ivec2 bearing;
  unsigned int advance;
  float uv_x0, uv_y0, uv_x1, uv_y1;
};

struct CameraView {
    vec2 center;
    float left, top, right, bottom;
};

class WorldSystem;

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
      // specify meshes of other assets here
  };

  std::array<GLuint, effect_count> effects;
  // Make sure these paths remain in sync with the associated enumerators.
  const std::array<std::string, effect_count> effect_paths = {
      shader_path("coloured"), shader_path("egg"),
      shader_path("textured"), shader_path("vignette"), shader_path("particle")};

  std::array<GLuint, geometry_count> vertex_buffers;
  std::array<GLuint, geometry_count> index_buffers;
  std::array<Mesh, geometry_count> meshes;

  std::map<char, Character> Characters;
  GLuint font_atlas_texture = 0;
  GLuint text_VAO = 0;
  GLuint text_VBO = 0;
  GLuint text_shader = 0;
  std::unordered_map<size_t, float> text_width_cache;
  std::unordered_map<uint32_t, int> text_kerning;
  float font_ascent_px = 0.f;
  float font_line_height_px = 0.f;

public:
  float vignette_trigger_time = -1.0f;
  vec2 camera_position = {0.f, 0.f};
  bool camera_initialized = false;
  double last_frame_time = 0.0;

  // Screen shake state
  float shake_duration_ms = 0.f;
  float shake_intensity = 0.f;
  float shake_frequency = 50.f;
  float shake_timer_ms = 0.f;
  float shake_vertical_scale = 0.7f;

  void startScreenShake(float duration_ms, float intensity, float frequency,
                        float vertical_scale = 0.7f);
  void stopScreenShake();
  vec2 getShakeOffset() const;

  // Initialize the window
  bool init(GLFWwindow *window, WorldSystem* world);
  void updateCamera(vec2 target, float zoom);

  template <class T>
  void bindVBOandIBO(GEOMETRY_BUFFER_ID gid, std::vector<T> vertices,
                     std::vector<uint16_t> indices);

  void triggerVignette();

  void initializeGlTextures();

  void initializeGlEffects();

  void initializeGlMeshes();

  Mesh &getMesh(GEOMETRY_BUFFER_ID id) { return meshes[(int)id]; };

  void initializeGlGeometryBuffers();

  // Initialize the screen texture used as intermediate render target
  // The draw loop first renders to this texture, then it is used for the
  // vignette shader
  bool initScreenTexture();

  // Destroy resources associated to one or all entities created by the system
  ~RenderSystem();

  // Draw all entities
  void draw();

  CameraView getCameraView(vec2 camera_center, float zoom, bool clamp_to_map);
  // Create projection matrix. With no args, uses full window (for
  // HUD/screen-space). With camera_center, the view is centered on that world
  // position (for following the player).
  mat3 createProjectionMatrix();
  mat3 createProjectionMatrix(vec2 camera_center);
  mat3 createProjectionMatrix(vec2 camera_center, float zoom, bool clamp_to_map);
  vec2 worldToScreen(vec2 world_pos);

  Entity get_screen_state_entity() { return screen_state_entity; }

  struct TextDrawCall {
    std::string text;
    float x, y, scale;
    vec3 color;
    float opacity = 1.f;
  };
  std::vector<TextDrawCall> text_draw_calls;

  struct HPBarDrawCall {
    float x, y, w, h;
    int hp, max_hp;
  };
  std::vector<HPBarDrawCall> hp_bar_draw_calls;
  struct UIRectDrawCall {
    float x, y, w, h;
    vec3 color;
    float opacity = 1.f;
  };
  std::vector<UIRectDrawCall> ui_rect_draw_calls;
  struct UITriangleDrawCall {
    vec2 p0, p1, p2;
    vec3 color;
    float opacity = 1.f;
  };
  std::vector<UITriangleDrawCall> ui_triangle_draw_calls;
  struct UISpriteDrawCall {
    float x, y, w, h;
    TEXTURE_ASSET_ID texture = TEXTURE_ASSET_ID::TEXTURE_COUNT;
    vec3 tint = {1.f, 1.f, 1.f};
    vec2 uv_offset = {0.f, 0.f};
    vec2 uv_scale = {1.f, 1.f};
  };
  std::vector<UISpriteDrawCall> ui_sprite_draw_calls;

  void initFreeType(const std::string &font_file, unsigned int font_size);
  void renderText(const std::string &text, float x, float y, float scale,
                  vec3 color, float opacity = 1.f);
  float getTextWidth(const std::string &text, float scale);

  void loadTilesetTextures();
  void loadPlayerTexture();
  void loadEnemyTextures();
  void loadPortalTexture();
  void loadLootTextures();
  void loadItemTextures();
  void loadPlayerShadowTexture();
  void loadSwordTextures();
  void loadNpcTextures();
  void loadAmbientCritterTextures();
  GLuint loadTextureFromFile(const std::string &path);

private:
  // Internal drawing functions for each entity type
  void drawTexturedMesh(Entity entity, const mat3 &projection);
  void drawWorldSprite(vec2 position, vec2 scale, float angle_deg,
                       TEXTURE_ASSET_ID texture, const mat3 &projection,
                       vec3 tint = {1.f, 1.f, 1.f}, float opacity = 1.f);
  void drawWorldSpriteRegion(vec2 position, vec2 scale, float angle_deg,
                             TEXTURE_ASSET_ID texture,
                             const mat3 &projection, vec2 uv_offset,
                             vec2 uv_scale,
                             vec3 tint = {1.f, 1.f, 1.f},
                             float opacity = 1.f);
  void drawPlayerHeldProjectileVisuals(Entity player_entity,
                                       const mat3 &projection,
                                       bool front_pass);
  void drawPlayerShadow(Entity player_entity, const mat3 &projection);
  void drawHitboxOverlay(Entity entity, const mat3 &projection);
  void drawTriggerRadius(Entity entity, const mat3 &projection);
  void drawMapCollisionOverlay(const mat3 &projection);
  void drawDebugLine(vec2 from, vec2 to, vec3 color, const mat3 &projection);
  void drawEnemyHealthBars(const mat3 &projection);
  void drawFilledRect(float x, float y, float w, float h, vec3 color,
                      float opacity, const mat3 &proj);
  void drawFilledTriangle(vec2 p0, vec2 p1, vec2 p2, vec3 color,
                          float opacity, const mat3 &proj);
  void drawUISprite(float x, float y, float w, float h,
                    TEXTURE_ASSET_ID texture, vec3 tint, const mat3 &proj,
                    vec2 uv_offset = {0.f, 0.f}, vec2 uv_scale = {1.f, 1.f});
  void drawMinimap(const mat3 &proj);
  void drawMinimapTile(int gid, float x, float y, float w, float h,
                       const mat3 &proj);
  void drawToScreen();
  void drawTileLayer(const TileLayer &layer, const mat3 &projection,
                     const CameraView &view);
  void drawTile(int gid, float x, float y, const mat3 &projection, vec3 tint,
                bool animate = true, float whiteout = 0.f);
  void drawParticles(const mat3 &projection);

  struct ParticleInstance {
      vec2 pos;
      vec2 scale;
      vec3 color;
      float life;
  };

  // Window handle
  GLFWwindow *window;

  WorldSystem* world = nullptr;

  // Screen texture handles
  GLuint frame_buffer;
  GLuint off_screen_render_buffer_color;
  GLuint off_screen_render_buffer_depth;
  int fb_width = 0, fb_height = 0;

  Entity screen_state_entity = Entity::invalid();

  GLuint global_vao = 0;
  GLuint tile_vao = 0;
  GLuint tile_vbo = 0;
  GLuint particle_vbo = 0;
  GLuint ui_triangle_vbo = 0;
  GLuint ui_triangle_ibo = 0;
};

bool loadEffectFromFile(const std::string &vs_path, const std::string &fs_path,
                        GLuint &out_program);
