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
#include <glm/mat4x4.hpp>          // mat4
#include <glm/vec2.hpp>            // vec2
#include <glm/vec3.hpp>            // vec3
#include <glm/vec4.hpp>            // vec4
#include <glm/gtc/matrix_transform.hpp>  // glm::perspective, glm::lookAt, glm::ortho
#include <glm/gtc/type_ptr.hpp>          // glm::value_ptr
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
inline std::string models_path(const std::string &name) {
  return std::string(PROJECT_SOURCE_DIR) + "/assets/models/" + std::string(name);
};

//
// game constants
//
const int WINDOW_WIDTH_PX = 840;
const int WINDOW_HEIGHT_PX = 600;

// Player constants
const float PLAYER_SPEED = 3.0f;

const float PLAYER_BB_WIDTH = 60.0f;
const float PLAYER_BB_HEIGHT = 60.0f;

// These constants represent the maximum distance the player can be from an item to interact with it (either pick up or break)
// The reason why we have small/med is because the radius of the item can vary, so we want to allow for a larger interaction distance for larger items
// TODO: SEE IF THERE'S A BETTER WAY TO DO THIS
const float MAX_INTERACTION_DISTANCE_SMALL = 1.0f; // for small objects
const float MAX_INTERACTION_DISTANCE_MED = 3.0f; // for larger objects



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
