#pragma once

// internal
#include "common.hpp"

// stlib
#include <array>
#include <random>
#include <vector>

#include "level_system.hpp"
#include "render_system.hpp"

enum class GameState {
  START_SCREEN,
  PLAYING,
  END_SCREEN
};

// Container for all our entities and game logic.
// Individual rendering / updates are deferred to the update() methods.
class WorldSystem {
public:
  WorldSystem();

  // creates main window
  GLFWwindow *create_window();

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

  bool find_path(std::vector<ivec2>& path, ivec2 start, ivec2 end) const;

  bool is_walkable(ivec2 tile) const;

private:
  float mouse_pos_x = 0.0f;
  float mouse_pos_y = 0.0f;

  std::array<bool, 4> movement_keys = {false, false, false, false};

  // input callback functions
  void on_key(int key, int, int action, int mod);
  void on_mouse_move(vec2 pos);
  void on_mouse_button_pressed(int button, int action, int mods);

  void start_game();
  void show_start_screen();
  void show_end_screen();
  void clear_world_entities();
  void update_player_movement();
  void update_hud_text() const;
  void spawn_enemy_from_request(const EnemySpawnRequest &request);
  void try_pickup_flower();
  void load_next_level();
  bool is_point_in_start_button(vec2 point) const;

  // OpenGL window handle
  GLFWwindow *window = nullptr;

  // Game state
  RenderSystem *renderer = nullptr;
  GameState game_state = GameState::START_SCREEN;

  // gameplay entities
  Entity map_entity;
  Entity player_entity;
  Entity flower_entity;
  Entity button_entity;
  int current_level_number = 1;
  LevelDefinition active_level;
  LevelManager level_manager;
  std::string active_level_path;
  float play_time_ms = 0.f;
  vec2 start_button_center = {WINDOW_WIDTH_PX * 0.5f, WINDOW_HEIGHT_PX * 0.6f};
  vec2 start_button_size = {260.f, 90.f};

  // C++ random number generator
  std::default_random_engine rng;
  std::uniform_real_distribution<float> uniform_dist; // number between 0..1

  std::vector<ivec2> get_neighbours(ivec2 pos_tile) const;
};
