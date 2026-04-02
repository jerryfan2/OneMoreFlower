// stdlib
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

// internal
#include "../ext/stb_image/stb_image.h"
#include "render_system.hpp"
#include "tinyECS/registry.hpp"
#include "tilemap_system.hpp"
#include "world_init.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_SYNTHESIS_H
#include <unordered_set>

// Render initialization
bool RenderSystem::init(GLFWwindow *window_arg, WorldSystem* world) {
  this->window = window_arg;
  this->world = world;

  glfwMakeContextCurrent(window);
  glfwSwapInterval(1); // vsync

  // Load OpenGL function pointers
  const int is_fine = gl3w_init();
  assert(is_fine == 0);

  // Create a frame buffer
  frame_buffer = 0;
  glGenFramebuffers(1, &frame_buffer);
  glBindFramebuffer(GL_FRAMEBUFFER, frame_buffer);
  gl_has_errors();

  // For some high DPI displays (ex. Retina Display on Macbooks)
  // https://stackoverflow.com/questions/36672935/why-retina-screen-coordinate-value-is-twice-the-value-of-pixel-value
  int frame_buffer_width_px, frame_buffer_height_px;
  glfwGetFramebufferSize(
      window, &frame_buffer_width_px,
      &frame_buffer_height_px); // Note, this will be 2x the resolution given to
                                // glfwCreateWindow on retina displays
  if (frame_buffer_width_px != VIRTUAL_W) {
    printf("WARNING: retina display! "
           "https://stackoverflow.com/questions/36672935/"
           "why-retina-screen-coordinate-value-is-twice-the-value-of-pixel-"
           "value\n");
    printf("glfwGetFramebufferSize = %d,%d\n", frame_buffer_width_px,
           frame_buffer_height_px);
    printf("requested window width,height = %d,%d\n", VIRTUAL_W,
           VIRTUAL_H);
  }

  // Hint: Ask your TA for how to setup pretty OpenGL error callbacks.
  // This can not be done in mac os, so do not enable
  // it unless you are on Linux or Windows. You will need to change the window
  // creation code to use OpenGL 4.3 (not suported on mac) and add additional .h
  // and .cpp glDebugMessageCallback((GLDEBUGPROC)errorCallback, nullptr);

  // We are not really using VAO's but without at least one bound we will crash
  // in some systems.
  glGenVertexArrays(1, &global_vao);
  glBindVertexArray(global_vao);
  gl_has_errors();

  initScreenTexture();
  initializeGlTextures();
  initializeGlEffects();
  initializeGlGeometryBuffers();
  initFreeType(font_path("textbox.ttf"), 72);

  glGenVertexArrays(1, &tile_vao);
  glGenBuffers(1, &tile_vbo);
  glGenBuffers(1, &particle_vbo);
  glGenBuffers(1, &ui_triangle_vbo);
  glGenBuffers(1, &ui_triangle_ibo);
  
  glBindVertexArray(global_vao);

  return true;
}

void RenderSystem::initializeGlTextures() {
  glGenTextures((GLsizei)texture_gl_handles.size(), texture_gl_handles.data());
  gl_has_errors();
}

void RenderSystem::initFreeType(const std::string &font_file,
                                unsigned int font_size) {
  Characters.clear();
  text_width_cache.clear();
  text_kerning.clear();

  FT_Library ft;
  if (FT_Init_FreeType(&ft)) {
    fprintf(stderr, "ERROR: Could not init FreeType\n");
    assert(false);
  }

  FT_Face face;
  if (FT_New_Face(ft, font_file.c_str(), 0, &face)) {
    fprintf(stderr, "ERROR: Failed to load font %s\n", font_file.c_str());
    assert(false);
  }

  FT_Set_Pixel_Sizes(face, 0, font_size);
  font_ascent_px = (float)(face->size->metrics.ascender >> 6);
  font_line_height_px = (float)(face->size->metrics.height >> 6);
  if (font_ascent_px <= 0.f) {
    font_ascent_px = (float)font_size;
  }
  if (font_line_height_px <= 0.f) {
    font_line_height_px = (float)font_size;
  }

  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

  struct GlyphData {
    int width, height, bearing_x, bearing_y;
    unsigned int advance;
    std::vector<unsigned char> buffer;
  };
  std::map<unsigned char, GlyphData> glyph_data;
  int atlas_width = 0;
  int atlas_height = 0;

  for (unsigned char c = 0; c < 128; c++) {
    if (FT_Load_Char(face, c, FT_LOAD_DEFAULT)) {
      fprintf(stderr, "WARNING: Failed to load glyph '%c'\n", c);
      continue;
    }

    if (FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL)) {
      fprintf(stderr, "WARNING: Failed to rasterize glyph '%c'\n", c);
      continue;
    }

    GlyphData gd;
    gd.width = (int)face->glyph->bitmap.width;
    gd.height = (int)face->glyph->bitmap.rows;
    gd.bearing_x = face->glyph->bitmap_left;
    gd.bearing_y = face->glyph->bitmap_top;
    gd.advance = (unsigned int)face->glyph->advance.x;
    int buf_size = gd.width * gd.height;
    gd.buffer.resize(buf_size);
    if (buf_size > 0)
      std::memcpy(gd.buffer.data(), face->glyph->bitmap.buffer, buf_size);

    atlas_width += gd.width + 1;
    atlas_height = std::max(atlas_height, gd.height);
    glyph_data[c] = std::move(gd);
  }

  if (atlas_width == 0) atlas_width = 1;
  if (atlas_height == 0) atlas_height = 1;

  glGenTextures(1, &font_atlas_texture);
  glBindTexture(GL_TEXTURE_2D, font_atlas_texture);
  std::vector<unsigned char> zeroes(atlas_width * atlas_height, 0);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, atlas_width, atlas_height, 0,
               GL_RED, GL_UNSIGNED_BYTE, zeroes.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

  int x_offset = 0;
  float inv_w = 1.f / (float)atlas_width;
  float inv_h = 1.f / (float)atlas_height;
  for (unsigned char c = 0; c < 128; c++) {
    auto it = glyph_data.find(c);
    if (it == glyph_data.end()) continue;
    const GlyphData &gd = it->second;

    if (gd.width > 0 && gd.height > 0) {
      glTexSubImage2D(GL_TEXTURE_2D, 0, x_offset, 0, gd.width, gd.height,
                      GL_RED, GL_UNSIGNED_BYTE, gd.buffer.data());
    }

    Character ch;
    ch.size = {gd.width, gd.height};
    ch.bearing = {gd.bearing_x, gd.bearing_y};
    ch.advance = gd.advance;
    ch.uv_x0 = (float)x_offset * inv_w;
    ch.uv_y0 = 0.f;
    ch.uv_x1 = (float)(x_offset + gd.width) * inv_w;
    ch.uv_y1 = (float)gd.height * inv_h;
    Characters[c] = ch;

    x_offset += gd.width + 1;
  }

  if (FT_HAS_KERNING(face)) {
    for (unsigned char left = 0; left < 128; ++left) {
      const FT_UInt left_index = FT_Get_Char_Index(face, left);
      if (left_index == 0) {
        continue;
      }

      for (unsigned char right = 0; right < 128; ++right) {
        const FT_UInt right_index = FT_Get_Char_Index(face, right);
        if (right_index == 0) {
          continue;
        }

        FT_Vector kerning = {0, 0};
        if (FT_Get_Kerning(face, left_index, right_index,
                           FT_KERNING_DEFAULT, &kerning) == 0 &&
            kerning.x != 0) {
          const uint32_t key =
              (static_cast<uint32_t>(left) << 8) | static_cast<uint32_t>(right);
          text_kerning[key] = static_cast<int>(kerning.x);
        }
      }
    }
  }

  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

  FT_Done_Face(face);
  FT_Done_FreeType(ft);

  bool is_valid =
      loadEffectFromFile(shader_path("text") + ".vs.glsl",
                         shader_path("text") + ".fs.glsl", text_shader);
  assert(is_valid && text_shader != 0);

  glGenVertexArrays(1, &text_VAO);
  glGenBuffers(1, &text_VBO);
  glBindVertexArray(text_VAO);
  glBindBuffer(GL_ARRAY_BUFFER, text_VBO);
  glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 6 * 4 * 512, NULL,
               GL_DYNAMIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(float), 0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindVertexArray(0);
}

void RenderSystem::initializeGlEffects() {
  for (uint i = 0; i < effect_paths.size(); i++) {
    const std::string vertex_shader_name = effect_paths[i] + ".vs.glsl";
    const std::string fragment_shader_name = effect_paths[i] + ".fs.glsl";

    bool is_valid = loadEffectFromFile(vertex_shader_name, fragment_shader_name,
                                       effects[i]);
    assert(is_valid && (GLuint)effects[i] != 0);
  }
}

// One could merge the following two functions as a template function...
template <class T>
void RenderSystem::bindVBOandIBO(GEOMETRY_BUFFER_ID gid,
                                 std::vector<T> vertices,
                                 std::vector<uint16_t> indices) {
  glBindBuffer(GL_ARRAY_BUFFER, vertex_buffers[(uint)gid]);
  glBufferData(GL_ARRAY_BUFFER, sizeof(vertices[0]) * vertices.size(),
               vertices.data(), GL_STATIC_DRAW);
  gl_has_errors();

  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffers[(uint)gid]);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices[0]) * indices.size(),
               indices.data(), GL_STATIC_DRAW);
  gl_has_errors();
}

void RenderSystem::initializeGlMeshes() {
  for (uint i = 0; i < mesh_paths.size(); i++) {
    // Initialize meshes
    GEOMETRY_BUFFER_ID geom_index = mesh_paths[i].first;
    std::string name = mesh_paths[i].second;
    Mesh::loadFromOBJFile(name, meshes[(int)geom_index].vertices,
                          meshes[(int)geom_index].vertex_indices,
                          meshes[(int)geom_index].original_size);

    bindVBOandIBO(geom_index, meshes[(int)geom_index].vertices,
                  meshes[(int)geom_index].vertex_indices);
  }
}

void RenderSystem::initializeGlGeometryBuffers() {
  // Vertex Buffer creation.
  glGenBuffers((GLsizei)vertex_buffers.size(), vertex_buffers.data());
  // Index Buffer creation.
  glGenBuffers((GLsizei)index_buffers.size(), index_buffers.data());

  // Index and Vertex buffer data initialization.
  initializeGlMeshes();

  //////////////////////////
  // Initialize sprite
  // The position corresponds to the center of the texture.
  std::vector<TexturedVertex> textured_vertices(4);
  textured_vertices[0].position = {-1.f / 2, +1.f / 2, 0.f};
  textured_vertices[1].position = {+1.f / 2, +1.f / 2, 0.f};
  textured_vertices[2].position = {+1.f / 2, -1.f / 2, 0.f};
  textured_vertices[3].position = {-1.f / 2, -1.f / 2, 0.f};
  textured_vertices[0].texcoord = {0.f, 1.f};
  textured_vertices[1].texcoord = {1.f, 1.f};
  textured_vertices[2].texcoord = {1.f, 0.f};
  textured_vertices[3].texcoord = {0.f, 0.f};

  // Counterclockwise as it's the default OpenGL front winding direction.
  const std::vector<uint16_t> textured_indices = {0, 3, 1, 1, 3, 2};
  bindVBOandIBO(GEOMETRY_BUFFER_ID::SPRITE, textured_vertices,
                textured_indices);

  /* LEGACY - not used, but code below still relies on it...*/
  ////////////////////////
  // Initialize egg
  std::vector<ColoredVertex> egg_vertices;
  std::vector<uint16_t> egg_indices;
  constexpr float z = -0.1f;
  constexpr int NUM_TRIANGLES = 62;

  for (int i = 0; i < NUM_TRIANGLES; i++) {
    const float t = float(i) * M_PI * 2.f / float(NUM_TRIANGLES - 1);
    egg_vertices.push_back({});
    egg_vertices.back().position = {0.5 * cos(t), 0.5 * sin(t), z};
    egg_vertices.back().color = {0.8, 0.8, 0.8};
  }
  egg_vertices.push_back({});
  egg_vertices.back().position = {0, 0, 0};
  egg_vertices.back().color = {1, 1, 1};
  for (int i = 0; i < NUM_TRIANGLES; i++) {
    egg_indices.push_back((uint16_t)i);
    egg_indices.push_back((uint16_t)((i + 1) % NUM_TRIANGLES));
    egg_indices.push_back((uint16_t)NUM_TRIANGLES);
  }
  int geom_index = (int)GEOMETRY_BUFFER_ID::EGG;
  meshes[geom_index].vertices = egg_vertices;
  meshes[geom_index].vertex_indices = egg_indices;
  bindVBOandIBO(GEOMETRY_BUFFER_ID::EGG, meshes[geom_index].vertices,
                meshes[geom_index].vertex_indices);

  //////////////////////////////////
  // Initialize debug line
  std::vector<ColoredVertex> line_vertices;
  std::vector<uint16_t> line_indices;

  constexpr float depth = 0.5f;
  // constexpr vec3 red = { 0.8, 0.1, 0.1 };
  constexpr vec3 red = {1.0, 1.0, 1.0};

  // Corner points
  line_vertices = {
      {{-0.5, -0.5, depth}, red},
      {{-0.5, 0.5, depth}, red},
      {{0.5, 0.5, depth}, red},
      {{0.5, -0.5, depth}, red},
  };

  // Two triangles
  line_indices = {0, 1, 3, 1, 2, 3};

  geom_index = (int)GEOMETRY_BUFFER_ID::DEBUG_LINE;
  meshes[geom_index].vertices = line_vertices;
  meshes[geom_index].vertex_indices = line_indices;
  bindVBOandIBO(GEOMETRY_BUFFER_ID::DEBUG_LINE, line_vertices, line_indices);

  std::vector<ColoredVertex> seg_vertices = {
      {{-0.5f, 0.f, depth}, {1.f, 1.f, 1.f}},
      {{ 0.5f, 0.f, depth}, {1.f, 1.f, 1.f}},
  };
  std::vector<uint16_t> seg_indices = {0, 1};
  bindVBOandIBO(GEOMETRY_BUFFER_ID::LINE, seg_vertices, seg_indices);

  ///////////////////////////////////////////////////////
  // Initialize screen triangle (yes, triangle, not quad; its more efficient).
  std::vector<vec3> screen_vertices(3);
  screen_vertices[0] = {-1, -6, 0.f};
  screen_vertices[1] = {6, -1, 0.f};
  screen_vertices[2] = {-1, 6, 0.f};

  // Counterclockwise as it's the default opengl front winding direction.
  const std::vector<uint16_t> screen_indices = {0, 1, 2};
  bindVBOandIBO(GEOMETRY_BUFFER_ID::SCREEN_TRIANGLE, screen_vertices,
                screen_indices);
}

RenderSystem::~RenderSystem() {
  // Don't need to free gl resources since they last for as long as the program,
  // but it's polite to clean after yourself.
  glDeleteBuffers((GLsizei)vertex_buffers.size(), vertex_buffers.data());
  glDeleteBuffers((GLsizei)index_buffers.size(), index_buffers.data());
  glDeleteTextures((GLsizei)texture_gl_handles.size(),
                   texture_gl_handles.data());
  glDeleteTextures(1, &off_screen_render_buffer_color);
  glDeleteRenderbuffers(1, &off_screen_render_buffer_depth);

  // Clean up text rendering resources
  if (font_atlas_texture)
    glDeleteTextures(1, &font_atlas_texture);
  if (text_VBO)
    glDeleteBuffers(1, &text_VBO);
  if (text_VAO)
    glDeleteVertexArrays(1, &text_VAO);
  if (text_shader)
    glDeleteProgram(text_shader);
  if (ui_triangle_vbo)
    glDeleteBuffers(1, &ui_triangle_vbo);
  if (ui_triangle_ibo)
    glDeleteBuffers(1, &ui_triangle_ibo);

  gl_has_errors();

  for (uint i = 0; i < effect_count; i++) {
    glDeleteProgram(effects[i]);
  }
  // delete allocated resources
  glDeleteFramebuffers(1, &frame_buffer);
  gl_has_errors();

  // remove all entities created by the render system
  while (registry.renderRequests.entities.size() > 0)
    registry.remove_all_components_of(registry.renderRequests.entities.back());
}

// Initialize the screen texture from a standard sprite
bool RenderSystem::initScreenTexture() {
  // create a single entry
  registry.screenStates.emplace(screen_state_entity);

  int framebuffer_width, framebuffer_height;
  glfwGetFramebufferSize(
      const_cast<GLFWwindow *>(window), &framebuffer_width,
      &framebuffer_height); // Note, this will be 2x the resolution given to
                            // glfwCreateWindow on retina displays

  glGenTextures(1, &off_screen_render_buffer_color);
  glBindTexture(GL_TEXTURE_2D, off_screen_render_buffer_color);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, framebuffer_width, framebuffer_height,
               0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  gl_has_errors();

  fb_width = framebuffer_width;
  fb_height = framebuffer_height;

  glGenRenderbuffers(1, &off_screen_render_buffer_depth);
  glBindRenderbuffer(GL_RENDERBUFFER, off_screen_render_buffer_depth);
  glFramebufferTexture(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                       off_screen_render_buffer_color, 0);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT, framebuffer_width,
                        framebuffer_height);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                            GL_RENDERBUFFER, off_screen_render_buffer_depth);
  gl_has_errors();

  assert(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);

  return true;
}

bool gl_compile_shader(GLuint shader) {
  glCompileShader(shader);
  gl_has_errors();
  GLint success = 0;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
  if (success == GL_FALSE) {
    GLint log_len;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &log_len);
    std::vector<char> log(log_len);
    glGetShaderInfoLog(shader, log_len, &log_len, log.data());
    glDeleteShader(shader);

    gl_has_errors();

    fprintf(stderr, "GLSL: %s", log.data());
    return false;
  }

  return true;
}

bool loadEffectFromFile(const std::string &vs_path, const std::string &fs_path,
                        GLuint &out_program) {
  // Opening files
  std::ifstream vs_is(vs_path);
  std::ifstream fs_is(fs_path);
  if (!vs_is.good() || !fs_is.good()) {
    fprintf(stderr, "Failed to load shader files %s, %s", vs_path.c_str(),
            fs_path.c_str());
    assert(false);
    return false;
  }

  // Reading sources
  std::stringstream vs_ss, fs_ss;
  vs_ss << vs_is.rdbuf();
  fs_ss << fs_is.rdbuf();
  std::string vs_str = vs_ss.str();
  std::string fs_str = fs_ss.str();
  const char *vs_src = vs_str.c_str();
  const char *fs_src = fs_str.c_str();
  GLsizei vs_len = (GLsizei)vs_str.size();
  GLsizei fs_len = (GLsizei)fs_str.size();

  GLuint vertex = glCreateShader(GL_VERTEX_SHADER);
  glShaderSource(vertex, 1, &vs_src, &vs_len);
  GLuint fragment = glCreateShader(GL_FRAGMENT_SHADER);
  glShaderSource(fragment, 1, &fs_src, &fs_len);
  gl_has_errors();

  // Compiling
  if (!gl_compile_shader(vertex)) {
    fprintf(stderr, "Vertex compilation failed");
    glDeleteShader(fragment);
    assert(false);
    return false;
  }
  if (!gl_compile_shader(fragment)) {
    fprintf(stderr, "Fragment compilation failed");
    glDeleteShader(vertex);
    assert(false);
    return false;
  }

  // Linking
  out_program = glCreateProgram();
  glAttachShader(out_program, vertex);
  glAttachShader(out_program, fragment);
  glLinkProgram(out_program);
  gl_has_errors();

  {
    GLint is_linked = GL_FALSE;
    glGetProgramiv(out_program, GL_LINK_STATUS, &is_linked);
    if (is_linked == GL_FALSE) {
      GLint log_len;
      glGetProgramiv(out_program, GL_INFO_LOG_LENGTH, &log_len);
      std::vector<char> log(log_len);
      glGetProgramInfoLog(out_program, log_len, &log_len, log.data());
      gl_has_errors();

      fprintf(stderr, "Link error: %s", log.data());
      glDetachShader(out_program, vertex);
      glDetachShader(out_program, fragment);
      glDeleteShader(vertex);
      glDeleteShader(fragment);
      glDeleteProgram(out_program);
      assert(false);
      return false;
    }
  }

  // No need to carry this around. Keeping these objects is only useful if we
  // recycle the same shaders over and over, which we don't, so no need and this
  // is simpler.
  glDetachShader(out_program, vertex);
  glDetachShader(out_program, fragment);
  glDeleteShader(vertex);
  glDeleteShader(fragment);
  gl_has_errors();

  return true;
}

GLuint RenderSystem::loadTextureFromFile(const std::string& path) {
  stbi_set_flip_vertically_on_load(false);
  
  int width, height, channels;
  unsigned char* data = stbi_load(path.c_str(), &width, &height, &channels, 4);
  if (!data) {
    std::cerr << "failed to load texture: " << path << std::endl;
    return 0;
  }
  
  GLuint texture_id;
  glGenTextures(1, &texture_id);
  glBindTexture(GL_TEXTURE_2D, texture_id);
  
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
  
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  
  stbi_image_free(data);
  gl_has_errors();
  
  return texture_id;
}

void RenderSystem::loadTilesetTextures() {
  TileMap& map = const_cast<TileMap&>(tilemap_system.get_map());
  
  for (auto& ts : map.tilesets) {
    if (ts.texture_id != 0) {
      continue;
    }
    
    ts.texture_id = loadTextureFromFile(ts.image_path);
    if (ts.texture_id != 0) {
      std::cout << "loaded tileset texture: " << ts.name << " from " << ts.image_path << std::endl;
    }
  }
}

void RenderSystem::loadPlayerTexture() {
  std::string player_idle_path = assets_path("textures/sprites/player/PNG/Unarmed/Without_shadow/Unarmed_Idle_without_shadow.png");
  std::string player_walk_path = assets_path("textures/sprites/player/player.png");
  std::string player_attack_path = assets_path("textures/sprites/player/PNG/Sword/With_shadow/Sword_attack_with_shadow.png");
  std::string player_death_path = assets_path("textures/sprites/player/PNG/Unarmed/Without_shadow/Unarmed_Death_without_shadow.png");
  
  stbi_set_flip_vertically_on_load(false);
  
  auto load_to_id = [&](const std::string& path, TEXTURE_ASSET_ID id) {
    int width, height, channels;
    unsigned char* data = stbi_load(path.c_str(), &width, &height, &channels, 4);
    if (!data) {
      std::cerr << "failed to load player texture: " << path << std::endl;
      return;
    }
    
    GLuint& tex_id = texture_gl_handles[(int)id];
    glBindTexture(GL_TEXTURE_2D, tex_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    
    texture_dimensions[(int)id] = {width, height};
    
    stbi_image_free(data);
    gl_has_errors();
    std::cout << "loaded player texture: " << path << " (" << width << "x" << height << ")" << std::endl;
  };

  load_to_id(player_idle_path, TEXTURE_ASSET_ID::PLAYER_IDLE);
  load_to_id(player_walk_path, TEXTURE_ASSET_ID::PLAYER_WALK);
  load_to_id(player_attack_path, TEXTURE_ASSET_ID::PLAYER_ATTACK);
  load_to_id(player_death_path, TEXTURE_ASSET_ID::PLAYER_DEATH);
}

void RenderSystem::loadEnemyTextures() {
  stbi_set_flip_vertically_on_load(false);

  auto load_to_id = [&](const std::string& path, TEXTURE_ASSET_ID id) {
    int width, height, channels;
    unsigned char* data = stbi_load(path.c_str(), &width, &height, &channels, 4);
    if (!data) {
      std::cerr << "failed to load enemy texture: " << path << std::endl;
      return;
    }

    GLuint& tex_id = texture_gl_handles[(int)id];
    glBindTexture(GL_TEXTURE_2D, tex_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    texture_dimensions[(int)id] = {width, height};

    stbi_image_free(data);
    gl_has_errors();
    std::cout << "loaded enemy texture: " << path << " (" << width << "x" << height << ")" << std::endl;
  };

  const std::array<EnemyAnimationState, 6> animation_states = {
      EnemyAnimationState::IDLE, EnemyAnimationState::WALK,
      EnemyAnimationState::RUN, EnemyAnimationState::HURT,
      EnemyAnimationState::DEATH, EnemyAnimationState::ATTACK};
  std::unordered_set<int> loaded_textures;

  load_to_id(assets_path("textures/sprites/animals/PNG/Without_shadow/Boar/Boar_Death.png"),
             TEXTURE_ASSET_ID::BOAR_DEATH);
  load_to_id(assets_path("textures/sprites/animals/PNG/Without_shadow/Boar/Boar_shadow.png"),
             TEXTURE_ASSET_ID::BOAR_SHADOW);
  loaded_textures.insert((int)TEXTURE_ASSET_ID::BOAR_DEATH);
  loaded_textures.insert((int)TEXTURE_ASSET_ID::BOAR_SHADOW);

  for (int enemy_index = (int)EnemyType::BOAR;
       enemy_index <= (int)EnemyType::HEALING_BEACON; ++enemy_index) {
    EnemyType enemy_type = static_cast<EnemyType>(enemy_index);
    for (EnemyAnimationState state : animation_states) {
      EnemyAnimationConfig cfg = get_enemy_animation_config(enemy_type, state);
      if (!cfg.available || cfg.texture == TEXTURE_ASSET_ID::TEXTURE_COUNT) {
        continue;
      }

      const int texture_id = (int)cfg.texture;
      if (!loaded_textures.insert(texture_id).second) {
        continue;
      }

      const std::string relative_path =
          get_enemy_texture_asset_path(enemy_type, state);
      if (relative_path.empty()) {
        continue;
      }

      load_to_id(assets_path(relative_path), cfg.texture);
    }
  }
}

void RenderSystem::loadPortalTexture() {
  std::string portal_path = assets_path("textures/sprites/portal/portal.png");

  stbi_set_flip_vertically_on_load(false);

  int width, height, channels;
  unsigned char *data =
      stbi_load(portal_path.c_str(), &width, &height, &channels, 4);
  if (!data) {
    std::cerr << "failed to load portal texture: " << portal_path << std::endl;
    return;
  }

  GLuint &tex_id = texture_gl_handles[(int)TEXTURE_ASSET_ID::PORTAL];
  glBindTexture(GL_TEXTURE_2D, tex_id);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, data);

  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  texture_dimensions[(int)TEXTURE_ASSET_ID::PORTAL] = {width, height};

  stbi_image_free(data);
  gl_has_errors();
  std::cout << "loaded portal texture: " << portal_path << " (" << width << "x"
            << height << ")" << std::endl;
}

void RenderSystem::loadLootTextures() {
  std::string strength_path =
      assets_path("textures/sprites/loot/1 Icons/Icons_19.png");
  std::string speed_path =
      assets_path("textures/sprites/loot/1 Icons/Icons_11.png");
  std::string hp_regen_path =
      assets_path("textures/sprites/loot/1 Icons/Icons_22.png");

  stbi_set_flip_vertically_on_load(false);

  auto load_to_id = [&](const std::string &path, TEXTURE_ASSET_ID id) {
    int width, height, channels;
    unsigned char *data = stbi_load(path.c_str(), &width, &height, &channels, 4);
    if (!data) {
      std::cerr << "failed to load loot texture: " << path << std::endl;
      return;
    }

    GLuint &tex_id = texture_gl_handles[(int)id];
    glBindTexture(GL_TEXTURE_2D, tex_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, data);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    texture_dimensions[(int)id] = {width, height};
    stbi_image_free(data);
    gl_has_errors();
    std::cout << "loaded loot texture: " << path << " (" << width << "x"
              << height << ")" << std::endl;
  };

  load_to_id(strength_path, TEXTURE_ASSET_ID::LOOT_BOAR);
  load_to_id(speed_path, TEXTURE_ASSET_ID::LOOT_HARE);
  load_to_id(hp_regen_path, TEXTURE_ASSET_ID::LOOT_MAMA_BOAR);
}

void RenderSystem::loadItemTextures() {
  stbi_set_flip_vertically_on_load(false);

  auto load_to_id = [&](const std::string &path, TEXTURE_ASSET_ID id) {
    int width, height, channels;
    unsigned char *data = stbi_load(path.c_str(), &width, &height, &channels, 4);
    if (!data) {
      std::cerr << "failed to load item texture: " << path << std::endl;
      return;
    }

    GLuint &tex_id = texture_gl_handles[(int)id];
    glBindTexture(GL_TEXTURE_2D, tex_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, data);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    texture_dimensions[(int)id] = {width, height};

    stbi_image_free(data);
    gl_has_errors();
    std::cout << "loaded item texture: " << path << " (" << width << "x"
              << height << ")" << std::endl;
  };

  load_to_id(assets_path("textures/sprites/items/snowball.png"), TEXTURE_ASSET_ID::SNOWBALL);
  load_to_id(assets_path("textures/sprites/items/lavarain.png"), TEXTURE_ASSET_ID::LAVA_RAIN);
  load_to_id(assets_path("textures/sprites/items/shootingfire.png"), TEXTURE_ASSET_ID::SHOOT_FIRE);
  load_to_id(assets_path("textures/sources/winter2/PNG/Objects_separately/64/Crystal_sharp_snow_shadow2.png"),
             TEXTURE_ASSET_ID::ICE_SPIKE);
  load_to_id(assets_path("textures/sprites/items/shootingfire.png"), TEXTURE_ASSET_ID::POISON_PROJECTILE);
}

void RenderSystem::loadNpcTextures() {
  stbi_set_flip_vertically_on_load(false);

  const auto load_to_id = [&](const std::string& path, TEXTURE_ASSET_ID id) {
    int width, height, channels;
    unsigned char* data = stbi_load(path.c_str(), &width, &height, &channels, 4);
    if (!data) {
      std::cerr << "failed to load npc texture: " << path << std::endl;
      return;
    }

    GLuint& tex_id = texture_gl_handles[(int)id];
    glBindTexture(GL_TEXTURE_2D, tex_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, data);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    texture_dimensions[(int)id] = {width, height};

    stbi_image_free(data);
    gl_has_errors();
    std::cout << "loaded npc texture: " << path << " (" << width << "x"
              << height << ")" << std::endl;
  };

  const auto load_cropped_to_id = [&](const std::string& path,
                                      TEXTURE_ASSET_ID id, int crop_x,
                                      int crop_y, int crop_w, int crop_h) {
    int width, height, channels;
    unsigned char* data = stbi_load(path.c_str(), &width, &height, &channels, 4);
    if (!data) {
      std::cerr << "failed to load cropped npc texture: " << path << std::endl;
      return;
    }

    if (crop_x < 0 || crop_y < 0 || crop_x + crop_w > width ||
        crop_y + crop_h > height) {
      std::cerr << "invalid npc crop rect for texture: " << path << std::endl;
      stbi_image_free(data);
      return;
    }

    std::vector<unsigned char> cropped(crop_w * crop_h * 4);
    for (int row = 0; row < crop_h; ++row) {
      const unsigned char* src =
          data + ((crop_y + row) * width + crop_x) * 4;
      unsigned char* dst = cropped.data() + row * crop_w * 4;
      std::memcpy(dst, src, static_cast<size_t>(crop_w) * 4);
    }

    GLuint& tex_id = texture_gl_handles[(int)id];
    glBindTexture(GL_TEXTURE_2D, tex_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, crop_w, crop_h, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, cropped.data());

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    texture_dimensions[(int)id] = {crop_w, crop_h};
    stbi_image_free(data);
    gl_has_errors();
  };

  load_to_id(
      assets_path("textures/sources/blacksmith/Tiled_files/Smith_idle_with_shadow.png"),
      TEXTURE_ASSET_ID::BLACKSMITH_IDLE);
  load_to_id(
      assets_path("textures/sources/blacksmith/Tiled_files/Smith_walk_with_shadow.png"),
      TEXTURE_ASSET_ID::BLACKSMITH_WALK);
  load_to_id(assets_path("textures/sources/town_hall/PNG/Citizen1_Idle.png"),
             TEXTURE_ASSET_ID::CITIZEN1_IDLE);
  load_to_id(assets_path("textures/sources/town_hall/PNG/Citizen1_Walk.png"),
             TEXTURE_ASSET_ID::CITIZEN1_WALK);
  load_to_id(
      assets_path("textures/sources/town2/PNG/Characters/Character_citizens_animation/Citizen4_Idle_with_shadow.png"),
      TEXTURE_ASSET_ID::CITIZEN4_IDLE);
  load_to_id(assets_path("textures/sprites/other_boy/Citizen4_Walk_with_shadow.png"),
             TEXTURE_ASSET_ID::CITIZEN4_WALK);
  load_cropped_to_id(
      assets_path("textures/sources/town2/PNG/Characters/Character_citizens_animation/Citizen4_Idle_with_shadow.png"),
      TEXTURE_ASSET_ID::CITIZEN4_HEAD, 14, 5, 18, 16);

  // Shop item icons
  const std::string trinkets = "textures/sources/trinkets/PNG/Separately/";
  load_to_id(assets_path(trinkets + "Ring1_2-1.png"), TEXTURE_ASSET_ID::SHOP_RING_1);
  load_to_id(assets_path(trinkets + "Ring2_1.png"),   TEXTURE_ASSET_ID::SHOP_RING_2);
  load_to_id(assets_path(trinkets + "Ring4_1.png"),   TEXTURE_ASSET_ID::SHOP_RING_4);
  load_to_id(assets_path(trinkets + "Ring5_1.png"),   TEXTURE_ASSET_ID::SHOP_RING_5);
  load_to_id(assets_path(trinkets + "Trinker1_1.png"), TEXTURE_ASSET_ID::SHOP_NECKLACE_1);
  load_to_id(assets_path(trinkets + "Trinker2_1.png"), TEXTURE_ASSET_ID::SHOP_NECKLACE_2);
  load_to_id(assets_path(trinkets + "Trinker3_1.png"), TEXTURE_ASSET_ID::SHOP_NECKLACE_3);
  load_to_id(assets_path(trinkets + "Trinker4_1.png"), TEXTURE_ASSET_ID::SHOP_NECKLACE_4);
  load_to_id(assets_path(trinkets + "Trinker5_1.png"), TEXTURE_ASSET_ID::SHOP_NECKLACE_5);
  load_to_id(assets_path(trinkets + "Sewing6_1.png"), TEXTURE_ASSET_ID::SHOP_SCROLL_1);
  load_to_id(assets_path(trinkets + "Sewing7_1.png"), TEXTURE_ASSET_ID::SHOP_SCROLL_2);
  load_to_id(assets_path(trinkets + "Sewing8_1.png"), TEXTURE_ASSET_ID::SHOP_SCROLL_3);
  load_to_id(assets_path(trinkets + "Sewing9_1.png"), TEXTURE_ASSET_ID::SHOP_SCROLL_4);
  load_to_id(assets_path("textures/sprites/items/apple.png"),
             TEXTURE_ASSET_ID::SHOP_PRODUCE_APPLE);
  load_to_id(assets_path("textures/sprites/items/carrot.png"),
             TEXTURE_ASSET_ID::SHOP_PRODUCE_CARROT);
  load_to_id(assets_path("textures/sprites/items/corn.png"),
             TEXTURE_ASSET_ID::SHOP_PRODUCE_CORN);
  load_to_id(assets_path("textures/sprites/items/strawberry.png"),
             TEXTURE_ASSET_ID::SHOP_PRODUCE_STRAWBERRY);
}

void RenderSystem::loadAmbientCritterTextures() {
  stbi_set_flip_vertically_on_load(false);

  auto load_to_id = [&](const std::string& path, TEXTURE_ASSET_ID id) {
    int width, height, channels;
    unsigned char* data = stbi_load(path.c_str(), &width, &height, &channels, 4);
    if (!data) {
      std::cerr << "failed to load ambient critter texture: " << path << std::endl;
      return;
    }

    GLuint& tex_id = texture_gl_handles[(int)id];
    glBindTexture(GL_TEXTURE_2D, tex_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, data);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    texture_dimensions[(int)id] = {width, height};

    stbi_image_free(data);
    gl_has_errors();
  };

  load_to_id(assets_path("textures/sprites/farm_animals/PNG/With_shadow/Rabbit_with_shadow.png"),
             TEXTURE_ASSET_ID::FARM_RABBIT_SHEET);
  load_to_id(assets_path("textures/sprites/farm_animals/PNG/With_shadow/Rabbit_cub_with_shadow.png"),
             TEXTURE_ASSET_ID::FARM_RABBIT_CUB_SHEET);
  load_to_id(assets_path("textures/sprites/farm_animals/PNG/With_shadow/Goat_with_shadow.png"),
             TEXTURE_ASSET_ID::FARM_GOAT_SHEET);
  load_to_id(assets_path("textures/sprites/farm_animals/PNG/With_shadow/Goatling_with_shadow.png"),
             TEXTURE_ASSET_ID::FARM_GOATLING_SHEET);
  load_to_id(assets_path("textures/sprites/farm_animals/PNG/With_shadow/Goose_with_shadow.png"),
             TEXTURE_ASSET_ID::FARM_GOOSE_SHEET);
  load_to_id(assets_path("textures/sprites/farm_animals/PNG/With_shadow/Gosling_with_shadow.png"),
             TEXTURE_ASSET_ID::FARM_GOSLING_SHEET);
}

void RenderSystem::loadPlayerShadowTexture() {
  std::string shadow_path = assets_path("textures/sprites/misc/playerShadow.png");
  
  stbi_set_flip_vertically_on_load(false);
  
  int width, height, channels;
  unsigned char *data = stbi_load(shadow_path.c_str(), &width, &height, &channels, 4);
  if (!data) {
    std::cerr << "failed to load player shadow texture: " << shadow_path << std::endl;
    return;
  }
  
  GLuint &tex_id = texture_gl_handles[(int)TEXTURE_ASSET_ID::PLAYER_SHADOW];
  glBindTexture(GL_TEXTURE_2D, tex_id);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
  
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  
  texture_dimensions[(int)TEXTURE_ASSET_ID::PLAYER_SHADOW] = {width, height};
  stbi_image_free(data);
  gl_has_errors();
  std::cout << "loaded player shadow texture: " << shadow_path << " (" << width << "x" << height << ")" << std::endl;
}

void RenderSystem::loadSwordTextures() {
  stbi_set_flip_vertically_on_load(false);

  auto load_to_id = [&](const std::string &path, TEXTURE_ASSET_ID id) {
    int width, height, channels;
    unsigned char *data = stbi_load(path.c_str(), &width, &height, &channels, 4);
    if (!data) {
      std::cerr << "failed to load misc texture: " << path << std::endl;
      return;
    }

    GLuint &tex_id = texture_gl_handles[(int)id];
    glBindTexture(GL_TEXTURE_2D, tex_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, data);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    texture_dimensions[(int)id] = {width, height};
    stbi_image_free(data);
    gl_has_errors();
    std::cout << "loaded misc texture: " << path << " (" << width << "x"
              << height << ")" << std::endl;
  };

  auto load_cropped_to_id = [&](const std::string& path, TEXTURE_ASSET_ID id,
                                int crop_x, int crop_y, int crop_w,
                                int crop_h) {
    int width, height, channels;
    unsigned char* data = stbi_load(path.c_str(), &width, &height, &channels, 4);
    if (!data) {
      std::cerr << "failed to load cropped misc texture: " << path << std::endl;
      return;
    }

    if (crop_x < 0 || crop_y < 0 || crop_w <= 0 || crop_h <= 0 ||
        crop_x + crop_w > width || crop_y + crop_h > height) {
      std::cerr << "invalid crop for texture: " << path << std::endl;
      stbi_image_free(data);
      return;
    }

    std::vector<unsigned char> cropped((size_t)crop_w * (size_t)crop_h * 4);
    for (int row = 0; row < crop_h; ++row) {
      const unsigned char* src =
          data + (((crop_y + row) * width) + crop_x) * 4;
      unsigned char* dst = cropped.data() + ((size_t)row * (size_t)crop_w * 4);
      std::memcpy(dst, src, (size_t)crop_w * 4);
    }

    GLuint& tex_id = texture_gl_handles[(int)id];
    glBindTexture(GL_TEXTURE_2D, tex_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, crop_w, crop_h, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, cropped.data());

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    texture_dimensions[(int)id] = {crop_w, crop_h};
    stbi_image_free(data);
    gl_has_errors();
    std::cout << "loaded cropped misc texture: " << path << " (" << crop_w
              << "x" << crop_h << ")" << std::endl;
  };

  load_to_id(assets_path("textures/sprites/misc/sword.png"),      TEXTURE_ASSET_ID::SWORD);
  load_to_id(assets_path("textures/sprites/misc/wood_sword.png"), TEXTURE_ASSET_ID::WOOD_SWORD);
  load_to_id(assets_path("textures/sprites/misc/sword2.png"),     TEXTURE_ASSET_ID::SWORD2);
  load_to_id(assets_path("textures/sprites/misc/sword3.png"),     TEXTURE_ASSET_ID::SWORD3);
  load_to_id(assets_path("textures/sprites/misc/sword4.png"),     TEXTURE_ASSET_ID::SWORD4);
  load_to_id(assets_path("textures/sprites/misc/sword5.png"),     TEXTURE_ASSET_ID::SWORD5);
  load_to_id(assets_path("textures/sprites/misc/sword6.png"),     TEXTURE_ASSET_ID::SWORD6);
  load_to_id(assets_path("textures/sprites/misc/ironbat.png"),    TEXTURE_ASSET_ID::IRONBAT);
  load_to_id(assets_path("textures/sprites/misc/sliceAnim.png"),  TEXTURE_ASSET_ID::SLICE_ANIM);
  load_to_id(assets_path("textures/sprites/misc/bow1.png"), TEXTURE_ASSET_ID::BOW1);
  load_to_id(assets_path("textures/sprites/misc/bow2.png"), TEXTURE_ASSET_ID::BOW2);
  load_to_id(assets_path("textures/sprites/misc/bow3.png"), TEXTURE_ASSET_ID::BOW3);
  load_to_id(assets_path("textures/sprites/misc/bow4.png"), TEXTURE_ASSET_ID::BOW4);
  load_to_id(assets_path("textures/sprites/misc/bow5.png"), TEXTURE_ASSET_ID::BOW5);
  load_to_id(assets_path("textures/sprites/misc/bow6.png"), TEXTURE_ASSET_ID::BOW6);
  load_to_id(assets_path("textures/sprites/misc/bow7.png"), TEXTURE_ASSET_ID::BOW7);
  load_to_id(assets_path("textures/sprites/misc/bow8.png"), TEXTURE_ASSET_ID::BOW8);
  load_to_id(assets_path("textures/sprites/misc/bow9.png"), TEXTURE_ASSET_ID::BOW9);
  load_to_id(assets_path("textures/sprites/misc/bow10.png"), TEXTURE_ASSET_ID::BOW10);
  load_to_id(assets_path("textures/sprites/misc/arrow.png"), TEXTURE_ASSET_ID::ARROW);
  load_to_id(assets_path("textures/sprites/misc/arrowShadow.png"), TEXTURE_ASSET_ID::ARROW_SHADOW);
  load_to_id(assets_path("textures/sprites/player/boomerang.png"), TEXTURE_ASSET_ID::BOOMERANG);
  load_to_id(assets_path("textures/sprites/misc/shield.png"), TEXTURE_ASSET_ID::SHIELD);
  load_to_id(assets_path("textures/sprites/misc/coinIcon.png"), TEXTURE_ASSET_ID::COIN_ICON);
  load_to_id(assets_path("textures/sprites/misc/silver.png"), TEXTURE_ASSET_ID::SILVER_ICON);
  load_to_id(assets_path("textures/sprites/Flowers/Flowers_Separated/Flowers_With_Ouline/DaffodilOUTLINED.png"),
             TEXTURE_ASSET_ID::FLOWER_REWARD);
  load_to_id(assets_path("textures/sprites/Flowers/Flowers_Separated/Flowers_With_Ouline/PansyOUTLINED.png"),
             TEXTURE_ASSET_ID::FLOWER_REWARD_PANSY);
  load_to_id(assets_path("textures/sprites/Flowers/Flowers_Separated/Flowers_With_Ouline/LilyOUTLINED.png"),
             TEXTURE_ASSET_ID::FLOWER_REWARD_LILY);
  load_to_id(assets_path("textures/sprites/Flowers/Flowers_Separated/Flowers_With_Ouline/RoseOUTLINED.png"),
             TEXTURE_ASSET_ID::FLOWER_REWARD_ROSE);
  load_to_id(assets_path("textures/sprites/misc/flower_bouquet.png"),
             TEXTURE_ASSET_ID::FLOWER_BOUQUET);
  load_to_id(assets_path("textures/sprites/enemies/trees/PNG/Ent3/Without_shadow/Ent3_Death_without_shadow.png"),
             TEXTURE_ASSET_ID::TREEENT3_DEATH_NO_SHADOW);
  load_cropped_to_id(assets_path("textures/sprites/enemies/trees/PNG/Ent3/Without_shadow/shadow.png"),
                     TEXTURE_ASSET_ID::TREEENT3_SHADOW, 0, 0, 48, 32);
  load_to_id(assets_path("textures/sprites/enemies/golems/PNG/Golem2/Without_shadow/Golem2_Death_without_shadow.png"),
             TEXTURE_ASSET_ID::SNOW_GOLEM_DEATH_NO_SHADOW);
  load_to_id(assets_path("textures/sprites/enemies/golems/PNG/Golem2/Without_shadow/shadow.png"),
             TEXTURE_ASSET_ID::SNOW_GOLEM_SHADOW);
  load_to_id(assets_path("textures/sprites/enemies/demons/PNG/Demon3/Without_shadow/Demon3_Death_without_shadow.png"),
             TEXTURE_ASSET_ID::DEMON_BOSS_DEATH_NO_SHADOW);
  load_to_id(assets_path("textures/sprites/enemies/demons/PNG/Demon3/Without_shadow/Shadow.png"),
             TEXTURE_ASSET_ID::DEMON_BOSS_SHADOW);

  // Load blob textures for hit particles
  load_to_id(assets_path("textures/sprites/misc/blob1.png"), TEXTURE_ASSET_ID::BLOB1);
  load_to_id(assets_path("textures/sprites/misc/blob2.png"), TEXTURE_ASSET_ID::BLOB2);
  load_to_id(assets_path("textures/sprites/misc/blob3.png"), TEXTURE_ASSET_ID::BLOB3);
  load_to_id(assets_path("textures/sprites/misc/blob4.png"), TEXTURE_ASSET_ID::BLOB4);
  load_to_id(assets_path("compass_arrow.png"), TEXTURE_ASSET_ID::COMPASS_ARROW);
  load_to_id(assets_path("lightbulb.png"), TEXTURE_ASSET_ID::LIGHTBULB);
}
