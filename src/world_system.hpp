#pragma once

// internal
#include "common.hpp"

// stlib
#include <array>
#include <random>
#include <vector>

#include "combat_system.hpp"
#include "challenge_system.hpp"
#include "level_manager.hpp"
#include "progression_system.hpp"
#include "render_system.hpp"
#include "spawner_system.hpp"
#include <string>
#include <unordered_map>

enum class GameState {
  START_SCREEN,
  LOGIN_SCREEN,
  PLAYING,
  END_SCREEN,
  CONTROLS,
  PAUSED
};

class RenderSystem;

// Container for all our entities and game logic.
// Individual rendering / updates are deferred to the update() methods.
class WorldSystem {
public:
  enum class EndScreenMode { LOSS, WIN };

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
  void handle_collisions(float elapsed_ms);
  void on_enemy_killed(EnemyType enemy_type, bool is_boss = false,
                       bool from_bow = false, float kill_distance_px = 0.f);

  // should the game be over ?
  bool is_over() const;

  bool is_paused() const { return game_state == GameState::PAUSED; }
  bool should_process_player_input() const;
  bool should_run_enemy_ai() const;
  bool has_camera_override() const;
  vec2 camera_override_target() const;
  bool can_player_damage_enemy(Entity enemy_entity) const;
  bool should_render_enemy_hp_bar(Entity enemy_entity) const;
  BiomePostProcessStyle current_biome_postprocess_style() const {
    if (game_state != GameState::PLAYING && game_state != GameState::PAUSED) {
      return BiomePostProcessStyle::NONE;
    }
    return level_manager.current_biome().post_process_style;
  }

  // Hitstop functions for hit impact feel
  void triggerHitstop(float duration_ms);
  bool isHitstopActive() const { return hitstop_timer_ms > 0.f; }
  int get_enemy_exp_reward(const Enemy& enemy, int player_level) const;

private:
  struct AreaRuntimeState {
    bool completed = false;
    bool boss_intro_seen = false;
  };

  struct BossIntroState {
    enum class Phase {
      NONE,
      PAN_TO_BOSS,
      HOLD_ON_BOSS,
      PAN_BACK_TO_PLAYER,
      PLAYER_GRACE
    };

    Phase phase = Phase::NONE;
    Entity boss_entity = Entity::invalid();
    vec2 override_camera = {0.f, 0.f};
    vec2 player_camera_target = {0.f, 0.f};
    vec2 boss_camera_target = {0.f, 0.f};
    float phase_elapsed_ms = 0.f;
    bool active = false;
    bool boss_revealed = false;
    bool encounter_live = true;
  };

  struct ChallengeButtonHitbox {
    enum class Action { ACCEPT, COMPLETE, CANCEL, ROLL };

    Action action = Action::ACCEPT;
    std::string challenge_id;
    vec2 top_left = {0.f, 0.f};
    vec2 size = {0.f, 0.f};
  };

  float mouse_pos_x = 0.0f;
  float mouse_pos_y = 0.0f;

  std::array<bool, 4> movement_keys = {false, false, false, false};

  // input callback functions
  void on_key(int key, int, int action, int mod);
  void on_mouse_move(vec2 pos);
  void on_mouse_button_pressed(int button, int action, int mods);

  void start_game();
  void show_start_screen();
  void show_login_screen();
  void show_end_screen(EndScreenMode mode = EndScreenMode::LOSS);
  void show_controls_page();
  void clear_world_entities();
  void update_player_movement(float elapsed_ms = 16.67f);
  void update_player_state(float elapsed_ms);
  void update_hud_text() const;
  void draw_challenge_log_ui() const;
  void draw_challenge_board_ui() const;
  void draw_controls_menu_ui() const;
  void handle_challenge_ui_click(vec2 point);
  void try_upgrade_stat(ProgressionSystem::PlayerStat stat);
  void init_sounds();
  void reset_player_progression();
  void apply_saved_progress_to_player();
  void save_player_progression();
  void save_resume_state_from_current_run();
  void load_game_progress();
  bool load_player_profile(const std::string& player_id);
  void persist_game_progress() const;
  void refresh_login_screen();
  void try_login_with_player_id();
  bool is_point_in_start_button(vec2 point) const;
  void load_current_map();
  void set_custom_cursor();
  void update_exit_compass();
  void try_start_boss_intro();
  void update_boss_intro(float elapsed_ms);
  Entity find_boss_intro_target() const;
  bool tutorial_basics_complete() const;
  bool tutorial_is_complete() const;
  void try_complete_tutorial();
  bool all_required_bosses_defeated() const;
  void begin_level_transition(int target_level_index,
                              const std::string& target_map_id = std::string(),
                              const std::string& spawn_name = std::string());
  std::string current_save_path() const;

  vec2 mouse_to_world();

  // OpenGL window handle
  GLFWwindow *window = nullptr;
  GLFWcursor *custom_cursor = nullptr;

  // Game state
  RenderSystem *renderer = nullptr;
  GameState game_state = GameState::START_SCREEN;
  GameState pre_controls_state = GameState::START_SCREEN;
  GameState pre_pause_state = GameState::PLAYING;

  // gameplay entities
  Entity player_entity = Entity::invalid();
  Entity compass_arrow_entity = Entity::invalid();
  Entity button_entity = Entity::invalid();
  std::string current_map_path;
  int current_level_number = 1;
  float play_time_ms = 0.f;
  bool show_fps = false;
  bool show_upgrade_menu = false;
  bool show_challenge_log = false;
  bool show_challenge_board = false;
  bool show_controls_menu = false;
  float challenge_board_scroll = 0.f;
  float challenge_log_scroll = 0.f;
  float fps_display = 0.f;
  float fps_accum_ms = 0.f;
  int fps_frame_count = 0;
  bool exit_transition_active = false;
  float exit_transition_ms = 0.f;
  int exit_transition_target_level = -1;
  std::string exit_transition_target_map_id;
  std::string next_player_spawn_name;
  EndScreenMode pending_end_screen_mode = EndScreenMode::LOSS;
  vec2 start_button_center = {VIRTUAL_W * 0.5f, VIRTUAL_H * 0.6f};
  vec2 start_button_size = {260.f, 90.f};
  vec2 login_button_center = {VIRTUAL_W * 0.5f, VIRTUAL_H * 0.72f};
  vec2 login_button_size = {320.f, 80.f};
  LevelManager level_manager;
  CombatSystem combat_system;
  ChallengeSystem challenge_system;
  ProgressionSystem progression_system;
  mutable std::vector<ChallengeButtonHitbox> challenge_ui_buttons;

  // Hitstop (global freeze) for hit impact feel
  float hitstop_timer_ms = 0.f;

  bool tutorial_has_moved = false;
  bool tutorial_has_used_sword = false;
  bool tutorial_has_used_bow = false;
  bool tutorial_has_rolled = false;
  bool tutorial_boar_killed = false;
  float tutorial_welcome_ms = 2500.f;
  float level_up_banner_ms = 0.f;
  float level_up_particles_ms = 0.f;
  float level_up_particle_emit_cooldown_ms = 0.f;
  std::string upgrade_feedback;
  float upgrade_feedback_ms = 0.f;
  Player saved_progression;
  bool has_saved_progression = false;
  bool has_saved_resume_state = false;
  bool should_resume_saved_run = false;
  std::string saved_resume_map_id;
  vec2 saved_resume_position = {0.f, 0.f};
  std::string current_player_id;
  std::string pending_player_id;
  std::string login_status_message;
  std::vector<std::string> known_player_ids;
  std::unordered_map<std::string, AreaRuntimeState> area_runtime_state;
  std::string last_crossroad_spawn_entrance_name;
  BossIntroState boss_intro;

  std::default_random_engine rng;
  std::uniform_real_distribution<float> uniform_dist;
};
