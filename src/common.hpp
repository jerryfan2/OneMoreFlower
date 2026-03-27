#pragma once

// stlib
#include <fstream> // stdout, stderr..
#include <string>
#include <tuple>
#include <vector>

// glfw (OpenGL)
#define NOMINMAX
#include <gl3w.h>
#include <GLFW/glfw3.h>

// The glm library provides vector and matrix operations as in GLSL
#include <glm/ext/vector_int2.hpp> // ivec2
#include <glm/mat3x3.hpp>          // mat3
#include <glm/vec2.hpp>            // vec2
#include <glm/vec3.hpp>            // vec3
using namespace glm;

#include "tinyECS/tiny_ecs.hpp"

// Simple utility functions to avoid mistyping directory name
// audio_path("audio.ogg") -> data/audio/audio.ogg
// Get defintion of PROJECT_SOURCE_DIR from:
#include "../ext/project_path.hpp"
inline std::string data_path() {
  return std::string(PROJECT_SOURCE_DIR) + "data";
};
inline std::string shader_path(const std::string &name) {
  return std::string(PROJECT_SOURCE_DIR) + "/shaders/" + name;
};
inline std::string textures_path(const std::string &name) {
  return data_path() + "/textures/" + std::string(name);
};
inline std::string audio_path(const std::string &name) {
  return data_path() + "/audio/" + std::string(name);
};
inline std::string mesh_path(const std::string &name) {
  return data_path() + "/meshes/" + std::string(name);
};
inline std::string font_path(const std::string &name) {
  return std::string(PROJECT_SOURCE_DIR) + "assets/fonts/" + std::string(name);
};
inline std::string assets_path(const std::string &name) {
  return std::string(PROJECT_SOURCE_DIR) + "assets/" + std::string(name);
};
inline std::string maps_path(const std::string &name) {
  return std::string(PROJECT_SOURCE_DIR) + "assets/maps/" + std::string(name);
};

//
// game constants
//
const int VIRTUAL_W = 840;
const int VIRTUAL_H = 600;

constexpr vec3 MAP_COLOR = { 0.2f, 0.75f, 0.25f };
constexpr vec3 PLAYER_COLOR = { 1.0f, 1.0f, 1.0f };
constexpr vec3 ENEMY_COLOR = { 1.0f, 1.0f, 1.0f };
constexpr vec3 BOSS_COLOR = { 1.0f, 0.7f, 0.8f };
constexpr vec3 START_BG_COLOR = { 0.08f, 0.08f, 0.1f };
constexpr vec3 END_BG_COLOR = { 0.1f, 0.05f, 0.05f };
constexpr vec3 BUTTON_COLOR = { 0.95f, 0.95f, 0.95f };
constexpr vec2 PLAYER_SIZE = { 48.f, 48.f };
constexpr vec2 PLAYER_RENDER_SIZE = { 60.f, 60.f };
constexpr vec2 BLACKSMITH_SIZE = { 40.f, 40.f };
constexpr vec2 CITIZEN1_SIZE = { 24.f, 24.f };
constexpr vec2 ENEMY_SIZE = { 32.f, 32.f };
constexpr vec2 MAMA_BOAR_SIZE = { 64.f, 64.f };
constexpr vec2 PLAYER_HITBOX_SCALE = { 0.20f, 0.304f };
constexpr vec2 BOAR_HITBOX_SCALE = { 0.35f, 0.35f };
constexpr vec2 MAMA_BOAR_HITBOX_SCALE = { 0.6f, 0.6f };
constexpr vec2 ENEMY_HITBOX_SCALE = { 0.85f, 0.85f };
constexpr vec2 PORTAL_HITBOX_SCALE = { 0.2f, 0.25f };
constexpr vec3 HITBOX_DEBUG_COLOR = { 0.05f, 1.0f, 0.2f };
constexpr float CAMERA_ZOOM = 4.0f;
constexpr float CAMERA_STIFFNESS = 8.0f;

constexpr float FLOWER_PICKUP_RADIUS = 14.f;
constexpr vec2 PORTAL_SIZE = {48.f, 48.f};
constexpr float HUD_TEXT_X = 20.f;
constexpr float HUD_TEXT_Y = 36.f;
constexpr float HUD_TEXT_SCALE = 0.6f;
constexpr vec3 HUD_TEXT_COLOR = { 1.f, 1.f, 0.85f };

const int MAP_WIDTH_TILES = 25;
const int MAP_HEIGHT_TILES = 20;

const int GRID_CELL_SIZE = (int)PLAYER_SIZE.x; // player x and y size are the same and fit in a grid cell

const int MAP_WIDTH_PX = MAP_WIDTH_TILES * GRID_CELL_SIZE;
const int MAP_HEIGHT_PX = MAP_HEIGHT_TILES * GRID_CELL_SIZE;

const vec2 PLAYER_SPAWN_POSITION = { MAP_WIDTH_PX * 0.5f, MAP_HEIGHT_PX * 0.5f };

const float BOAR_AGGRO_RADIUS = 60.f;
const float BOSS_AGGRO_RADIUS = 100.f;
const float MAMA_BOAR_HEAL_RADIUS = (MAMA_BOAR_SIZE.x / 2) * MAMA_BOAR_HITBOX_SCALE.x + (float)(GRID_CELL_SIZE) / 2;
const float MAMA_BOAR_HEAL_AMOUNT = 1.f;
const float MAMA_BOAR_STOMP_RADIUS = 50.f;


// player constants
const float PLAYER_SPEED = 50.0f;
const float GROUND_SPEED_MULTIPLIER = 1.0f;
const float ICE_SPEED_MULTIPLIER = 0.7f;
const float PLAYER_LINEAR_DAMPING = 11.0f;
const float ICE_LINEAR_DAMPING = 0.75f;
const float ICE_ACCEL_FACTOR = 0.025f;

const float PLAYER_SWORD_SWING_ORIGIN_OFFSET = 10.f;

const float PLAYER_HIT_INVINCIBILITY_TIME = 200.f;

const vec3 PLAYER_DAMAGE_COLOR = { 1.f, 0.55f, 0.55f };

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

// The 'Transform' component handles transformations passed to the Vertex shader
// (similar to the gl Immediate mode equivalent, e.g., glTranslate()...)
// We recommend making all components non-copyable by derving from
// ComponentNonCopyable
struct Transform {
  mat3 mat = {{1.f, 0.f, 0.f},
              {0.f, 1.f, 0.f},
              {0.f, 0.f, 1.f}}; // start with the identity
  void scale(vec2 scale);
  void rotate(float radians);
  void translate(vec2 offset);
};

bool gl_has_errors();

constexpr float ATTACK_CONE_HALF_ANGLE_RAD = 0.8f;

inline ivec2 get_grid_position_from_world(vec2 world_position) {
    return { (int)(world_position.x / GRID_CELL_SIZE),
            (int)(world_position.y / GRID_CELL_SIZE) };
}

// returns centre of grid cell
inline vec2 get_world_position_from_grid(ivec2 grid_position) {
    return { grid_position.x * GRID_CELL_SIZE + GRID_CELL_SIZE * 0.5f,
            grid_position.y * GRID_CELL_SIZE + GRID_CELL_SIZE * 0.5f };
}
