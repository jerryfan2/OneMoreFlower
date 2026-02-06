#pragma once

// internal
#include "common.hpp"

// stlib
#include <random>
#include <vector>

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_mixer.h>

#include "render_system.hpp"

// Physics constant
const float GRAVITY = -20.0f;
const float JUMP_VELOCITY = 8.0f; 

// Container for all our entities and game logic.
// Individual rendering / updates are deferred to the update() methods.
class WorldSystem {
public:
  WorldSystem();

  // creates main window
  GLFWwindow *create_window();

  // starts and loads music and sound effects
  bool start_and_load_sounds();

  // call to close the window
  void close_window();

  // starts the game
  void init(RenderSystem *renderer);

  // releases all associated resources
  ~WorldSystem();

  // steps the game ahead by ms milliseconds
  bool step(float elapsed_ms);

  // handle collisions (simplified - for future use)
  void handle_collisions();

  // should the game be over ?
  bool is_over() const;

private:
  float mouse_pos_x = 0.0f;
  float mouse_pos_y = 0.0f;

  // input callback functions
  void on_key(int key, int, int action, int mod);
  void on_mouse_move(vec2 pos);
  void on_mouse_button_pressed(int button, int action, int mods);
  
  // Try to pick up an object the player clicked on
  void tryPickupObject();

  // restart level
  void restart_game();
  
  // Update camera to follow player
  void updateCameraPosition();
  
  // Update held items to follow their holders
  void updateHeldItems();

  // OpenGL window handle
  GLFWwindow *window;

  // Game state
  RenderSystem *renderer;

  // Player entity reference
  Entity player_entity;

  // music references
  Mix_Music *background_music;
  Mix_Chunk *jump_sound;  // keeping for future jumping feature

  // C++ random number generator
  std::default_random_engine rng;
  std::uniform_real_distribution<float> uniform_dist; // number between 0..1
};
