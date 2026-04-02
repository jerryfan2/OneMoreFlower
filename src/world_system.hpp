#pragma once

// internal
#include "common.hpp"
#include "dialogue_runner.hpp"
#include "dialogue_system.hpp"

// stlib
#include <array>
#include <random>
#include <vector>

#include "combat_system.hpp"
#include "level_manager.hpp"
#include "progression_system.hpp"
#include "render_system.hpp"
#include "shop_system.hpp"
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
  void on_enemy_killed(EnemyType enemy_type, bool from_bow = false,
                       float kill_distance_px = 0.f, bool was_boss = false);

  // should the game be over ?
  bool is_over() const;

  bool is_paused() const { return game_state == GameState::PAUSED; }
  bool should_process_player_input() const;
  bool should_run_enemy_ai() const;
  bool has_camera_override() const;
  vec2 camera_override_target() const;
  float camera_override_zoom() const;
  bool can_player_damage_enemy(Entity enemy_entity) const;
  bool should_render_enemy_hp_bar(Entity enemy_entity) const;
  bool should_use_custom_boss_death(EnemyType enemy_type) const;
  bool should_render_minimap() const;
  bool is_minimap_expanded() const { return show_minimap_expanded; }
  bool should_render_player_bouquet() const;
  BiomePostProcessStyle current_biome_postprocess_style() const {
    if (game_state != GameState::PLAYING && game_state != GameState::PAUSED) {
      return BiomePostProcessStyle::NONE;
    }
    return level_manager.current_biome().post_process_style;
  }

  // Hitstop functions for hit impact feel
  void triggerHitstop(float duration_ms);
  bool isHitstopActive() const { return hitstop_timer_ms > 0.f; }
  void on_player_hit_by_enemy(EnemyType enemy_type);
  std::string map_display_name_for_id(const std::string& map_id) const;

private:
  struct AreaRuntimeState {
    bool completed = false;
    bool boss_intro_seen = false;
    bool tutorial_intro_seen = false;
    bool house_intro_seen = false;
  };

  enum class CutsceneTargetType {
    NONE,
    POSITION,
    PLAYER,
    BLACKSMITH,
    GIRL,
    OTHER_BOY,
    OTHER_BOY_HEAD,
    PLAYER_BLACKSMITH_MIDPOINT,
  };

  struct CutsceneTarget {
    CutsceneTargetType type = CutsceneTargetType::NONE;
    vec2 position = {0.f, 0.f};
    vec2 offset = {0.f, 0.f};
  };

  enum class CutsceneStepType {
    WAIT,
    CAMERA_PAN,
    MOVE_ACTOR,
    FACE_ACTOR,
    PLAY_SOUND,
    PATCH_TILES,
    SPAWN_ACTOR,
    DESPAWN_ACTOR,
    FINAL_KILL_IMPACT,
    DIALOGUE_SCENE,
    END,
  };

  struct MapTilePatch {
    std::string layer_name;
    int tile_x = 0;
    int tile_y = 0;
    int gid = 0;
  };

  struct CutsceneStep {
    CutsceneStepType type = CutsceneStepType::WAIT;
    DialogueActor actor = DialogueActor::NONE;
    CutsceneTarget target;
    float duration_ms = 0.f;
    float move_speed = 0.f;
    float stop_distance = 4.f;
    std::string sound_effect_id;
    std::string dialogue_scene_id;
    std::vector<MapTilePatch> tile_patches;
  };

  struct CutsceneState {
    bool active = false;
    std::string id;
    std::vector<CutsceneStep> steps;
    size_t step_index = 0;
    bool step_initialized = false;
    float step_elapsed_ms = 0.f;
    bool advance_requested = false;
    bool camera_override_active = false;
    vec2 camera_override = {0.f, 0.f};
    vec2 camera_pan_start = {0.f, 0.f};
  };

  struct BossIntroState {
    enum class Phase {
      NONE,
      PAN_TO_BOSS,
      PRE_IMPACT_PAUSE,
      IMPACT_ZOOM,
      IMPACT_HOLD,
      PAN_BACK_TO_PLAYER,
      PLAYER_GRACE
    };

    Phase phase = Phase::NONE;
    Entity boss_entity = Entity::invalid();
    vec2 override_camera = {0.f, 0.f};
    vec2 player_camera_target = {0.f, 0.f};
    vec2 boss_camera_target = {0.f, 0.f};
    float override_zoom = CAMERA_ZOOM;
    float phase_elapsed_ms = 0.f;
    float thunder_delay_remaining_ms = 0.f;
    bool active = false;
    bool boss_revealed = false;
    bool thunder_played = false;
    bool encounter_live = true;
  };

  struct BossDeathState {
    enum class Phase {
      NONE,
      PAN_TO_BOSS,
      RISE,
      POP,
      PAN_BACK_TO_PLAYER,
      WAITING_FOR_PICKUP
    };

    Phase phase = Phase::NONE;
    bool active = false;
    Entity boss_entity = Entity::invalid();
    Entity shadow_entity = Entity::invalid();
    Entity flower_entity = Entity::invalid();
    Entity flower_shadow_entity = Entity::invalid();
    EnemyType boss_type = EnemyType::BOAR;
    TEXTURE_ASSET_ID body_texture = TEXTURE_ASSET_ID::TEXTURE_COUNT;
    TEXTURE_ASSET_ID shadow_texture = TEXTURE_ASSET_ID::TEXTURE_COUNT;
    TEXTURE_ASSET_ID flower_texture = TEXTURE_ASSET_ID::FLOWER_REWARD;
    bool uses_detached_shadow = false;
    bool shadow_uses_sheet = false;
    int shadow_sheet_rows = 1;
    int shadow_sheet_cols = 1;
    int shadow_sheet_row = 0;
    int shadow_sheet_col = 0;
    vec2 override_camera = {0.f, 0.f};
    vec2 player_camera_target = {0.f, 0.f};
    vec2 boss_camera_target = {0.f, 0.f};
    vec2 boss_start_position = {0.f, 0.f};
    vec2 shadow_position = {0.f, 0.f};
    vec2 shadow_base_scale = {0.f, 0.f};
    vec2 flower_start_position = {0.f, 0.f};
    vec2 flower_end_position = {0.f, 0.f};
    vec2 flower_ground_position = {0.f, 0.f};
    vec2 flower_base_scale = {0.f, 0.f};
    vec2 flower_shadow_scale = {0.f, 0.f};
    float shadow_x_offset = 0.f;
    float shadow_width_multiplier = 1.f;
    float shadow_height_to_width = 0.5f;
    float shadow_y_offset_multiplier = 0.18f;
    float shadow_min_scale_multiplier = 0.45f;
    float phase_elapsed_ms = 0.f;
    float flower_hover_elapsed_ms = 0.f;
    float flower_sparkle_timer_ms = 0.f;
    bool pop_triggered = false;
    std::string flower_name = "flower";
  };

  struct TutorialPreludeMove {
    vec2 target = {0.f, 0.f};
    std::string dir;
  };

  struct TutorialIntroPreludeState {
    bool active = false;
    DialogueActor actor = DialogueActor::NONE;
    float alert_remaining_ms = 0.f;
    std::vector<TutorialPreludeMove> moves;
    size_t move_index = 0;
    std::string cutscene_prefix;
    std::string active_dir;
  };

  enum class TutorialLessonStage {
    INACTIVE,
    WAIT_SWING,
    SWING_PRAISE,
    WAIT_ROLL,
    ROLL_PRAISE,
    COMPLETE,
  };

  struct TutorialLessonState {
    TutorialLessonStage stage = TutorialLessonStage::INACTIVE;
    bool exit_unlocked = false;
    bool escort_active = false;
    bool skippable = false;
    bool hint_acknowledged = false;
    std::string hint_text;
    std::string speech_text;
    float stage_timer_ms = 0.f;
    float stage_elapsed_ms = 0.f;
    float hint_delay_ms = 0.f;
    float input_unlock_ms = 0.f;
    int swing_count = 0;
    int roll_count = 0;
  };

  struct TutorialState {
    bool has_swung_sword = false;
    bool has_rolled = false;
    bool boar_dodge_hint_shown = false;
    float context_hint_ms = 0.f;
    std::string context_hint_text;
    std::string context_hint_title = "Hint";
    bool context_hint_modal = false;
    Entity blacksmith_entity = Entity::invalid();
    Entity house_girl_entity = Entity::invalid();
    Entity other_boy_entity = Entity::invalid();
    Entity other_boy_head_entity = Entity::invalid();
    Entity boatman_anchor_entity = Entity::invalid();
    Entity merchant_entity = Entity::invalid();
    Entity fruit_stand_entity = Entity::invalid();
    TutorialIntroPreludeState intro_prelude;
    TutorialLessonState lesson;
  };

  enum class FinalEndingBranch {
    NONE,
    KILL,
    LEAVE,
  };

  struct FinalEndingState {
    bool active = false;
    bool show_bouquet = false;
    FinalEndingBranch selected_branch = FinalEndingBranch::NONE;
  };

  struct TutorialHintButtonHitbox {
    bool active = false;
    vec2 position = {0.f, 0.f};
    vec2 size = {0.f, 0.f};
  };

  struct RewardPopupState {
    bool active = false;
    std::string title;
    std::string text;
    float timer_ms = 0.f;
    float total_duration_ms = 0.f;
    TEXTURE_ASSET_ID texture = TEXTURE_ASSET_ID::TEXTURE_COUNT;
  };

  float mouse_pos_x = 0.0f;
  float mouse_pos_y = 0.0f;

  std::array<bool, 4> movement_keys = {false, false, false, false};

  // input callback functions
  void on_key(int key, int, int action, int mod);
  void on_mouse_move(vec2 pos);
  void on_mouse_button_pressed(int button, int action, int mods);
  void toggle_fullscreen();
  void play_cutscene(const std::string& id);

  bool has_overlay() const;

  void start_game();
  void show_start_screen();
  void show_login_screen();
  void show_end_screen(const std::string& title = "Game Over",
                       const std::string& subtitle = std::string());
  void show_controls_page();
  void pauseGameplay();
  void resumeGameplay();
  void clear_world_entities();
  void update_player_movement(float elapsed_ms = 16.67f);
  void update_player_state(float elapsed_ms);
  bool try_start_melee_attack(Player& player, Motion& player_motion,
                              SpriteSheet& ss, vec2 aim);
  bool handle_projectile_weapon_press(Player& player, Motion& player_motion,
                                      SpriteSheet& ss, vec2 aim);
  bool handle_projectile_weapon_release(Player& player, Motion& player_motion,
                                        SpriteSheet& ss, vec2 aim);
  bool has_active_tutorial_hint_modal() const;
  bool is_tutorial_hint_continue_enabled() const;
  void dismiss_active_tutorial_hint_modal();
  bool can_open_shop(ShopKind kind) const;
  void open_shop(ShopKind kind);
  void close_active_shop();
  void sync_active_shop_state_from_player() const;
  bool handle_active_shop_click(vec2 screen_point);
  void draw_active_shop_ui(const Player& player) const;
  bool is_player_in_blacksmith_shop_range() const;
  bool can_open_blacksmith_shop() const;
  bool is_player_in_merchant_shop_range() const;
  bool can_open_merchant_shop() const;
  bool is_player_in_fruit_stand_shop_range() const;
  bool can_open_fruit_stand_shop() const;
  Entity find_nearby_town_farm_animal(float radius) const;
  bool try_feed_nearby_town_farm_animal();
  void draw_blacksmith_shop_ui(const Player& player) const;
  void draw_merchant_shop_ui(const Player& player) const;

  void update_hud_text() const;
  void draw_controls_menu_ui() const;
  void init_sounds();
  void reset_player_progression();
  void apply_saved_progress_to_player();
  void save_player_progression();
  void apply_melee_weapon_to_player(MeleeWeaponType type);
  void start_dev_tutorial_skip();
  void start_dev_first_boss_skip();
  void start_dev_forest_boss_skip();
  void start_dev_winter_boss_skip();
  void start_dev_cave_boss_skip();
  void start_dev_boss_skip(const std::string& map_id,
                           const std::string& status_message);
  void grant_health_buf();
  void grant_damage_buf();
  void grant_gold_buf();
  void toggle_pending_health_buf();
  void toggle_pending_damage_buf();
  void toggle_pending_gold_buf();
  void grant_tutorial_steel_sword();
  void save_resume_state_from_current_run();
  void load_game_progress();
  bool load_player_profile(const std::string& player_id);
  void persist_game_progress() const;
  void refresh_login_screen();
  void try_login_with_player_id();
  void load_dialogue_scenes();
  bool is_point_in_start_button(vec2 point) const;
  void load_current_map();
  void spawn_town_farm_animals();
  void spawn_persisted_companion_pets();
  void promote_tamed_critter_to_pet_enemy(Entity entity);
  void update_ambient_critters(float elapsed_ms);
  void set_custom_cursor();
  void update_exit_compass();
  void try_start_boss_intro();
  void try_start_house_intro_cutscene();
  void try_start_tutorial_map_intro_cutscene();
  void update_boss_intro(float elapsed_ms);
  void start_boss_death(Entity boss_entity);
  void update_boss_death(float elapsed_ms);
  void trigger_boss_pop();
  bool try_pickup_boss_reward_flower();
  void try_start_tutorial_intro_cutscene();
  void update_tutorial_intro_prelude(float elapsed_ms);
  void start_cutscene(const std::string& id, std::vector<CutsceneStep> steps);
  void finish_cutscene();
  void advance_cutscene();
  void update_cutscene(float elapsed_ms);
  bool apply_cutscene_tile_patches(
      const std::vector<MapTilePatch>& patches) const;
  void spawn_cutscene_actor(DialogueActor actor, const CutsceneTarget& target);
  void despawn_cutscene_actor(DialogueActor actor);
  Entity resolve_cutscene_actor(DialogueActor actor) const;
  vec2 resolve_cutscene_target(const CutsceneTarget& target) const;
  const SpawnPoint* find_spawn_point(const std::string& name) const;
  std::vector<CutsceneStep> build_house_intro_cutscene_steps() const;
  std::vector<CutsceneStep> build_final_house_intro_cutscene_steps() const;
  std::vector<CutsceneStep> build_final_house_kill_cutscene_steps() const;
  std::vector<CutsceneStep> build_final_house_leave_cutscene_steps() const;
  std::vector<CutsceneStep> build_tutorial_map1_intro_steps(
      vec2 boar_focus) const;
  std::vector<CutsceneStep> build_tutorial_map2_intro_steps() const;
  std::vector<CutsceneStep> build_tutorial_map3_intro_steps() const;
  std::vector<CutsceneStep> build_tutorial_boss_return_cutscene_steps() const;
  std::vector<CutsceneStep> build_followup_boss_return_cutscene_steps(
      const std::string& pointer_scene_id) const;
  bool begin_house_intro_prelude();
  bool begin_tutorial_intro_prelude();
  bool is_player_in_named_zone(const std::string& zone_name) const;
  bool try_start_boat_dialogue();
  std::vector<CutsceneStep> build_tutorial_intro_cutscene_steps() const;
  void begin_tutorial_blacksmith_lesson();
  void update_tutorial_blacksmith_lesson(float elapsed_ms);
  void update_tutorial_blacksmith_follow(float elapsed_ms);
  const DialogueNode* current_dialogue_node() const;
  bool begin_dialogue_scene(const std::string& scene_id);
  bool enter_dialogue_node(const std::string& node_id);
  bool move_dialogue_choice(int delta);
  bool update_dialogue_choice_hover(vec2 point);
  bool should_show_dialogue_choice(const DialogueChoice& choice) const;
  std::vector<int> visible_dialogue_choice_indices(
      const DialogueNode& node) const;
  void normalize_dialogue_choice_selection(const DialogueNode& node);
  void face_cutscene_actor_toward(DialogueActor actor,
                                  const CutsceneTarget& target);
  void set_blacksmith_animation(bool walking);
  void set_house_girl_animation(bool walking);
  void set_other_boy_animation(bool walking);
  Entity find_boss_intro_target() const;
  void begin_level_transition(int target_level_index,
                              const std::string& target_map_id = std::string(),
                              const std::string& spawn_name = std::string());
  std::string current_save_path() const;

  vec2 mouse_to_world();

  // OpenGL window handle
  GLFWwindow *window = nullptr;
  GLFWcursor *custom_cursor = nullptr;
  bool fullscreen_enabled = true;
  int windowed_x = 100;
  int windowed_y = 100;
  int windowed_width = 1280;
  int windowed_height = 720;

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
  bool show_minimap_expanded = false;
  bool hide_minimap = false;
  bool show_controls_menu = false;
  float fps_display = 0.f;
  float fps_accum_ms = 0.f;
  int fps_frame_count = 0;
  bool exit_transition_active = false;
  float exit_transition_ms = 0.f;
  int exit_transition_target_level = -1;
  std::string exit_transition_target_map_id;
  std::string next_player_spawn_name;
  vec2 start_button_center = {VIRTUAL_W * 0.5f, VIRTUAL_H * 0.6f};
  vec2 start_button_size = {260.f, 90.f};
  vec2 login_button_center = {VIRTUAL_W * 0.5f, VIRTUAL_H * 0.72f};
  vec2 login_button_size = {320.f, 80.f};
  LevelManager level_manager;
  CombatSystem combat_system;
  ProgressionSystem progression_system;

  // Hitstop (global freeze) for hit impact feel
  float hitstop_timer_ms = 0.f;

  Player saved_progression;
  bool has_saved_progression = false;
  bool has_saved_resume_state = false;
  bool should_resume_saved_run = false;
  std::string saved_resume_map_id;
  vec2 saved_resume_position = {0.f, 0.f};
  std::string current_player_id;
  std::string pending_player_id;
  std::string login_status_message;
  bool pending_health_buf = false;
  bool pending_damage_buf = false;
  bool pending_gold_buf = false;
  bool open_merchant_shop_after_hint = false;
  bool open_bow_hint_after_shop_close = false;
  std::vector<std::string> known_player_ids;
  std::unordered_map<std::string, AreaRuntimeState> area_runtime_state;
  DialogueSystem dialogue_system;
  DialogueRunner dialogue_runner;
  std::string pending_biome_travel_id;
  std::string last_crossroad_spawn_entrance_name;
  BossIntroState boss_intro;
  BossDeathState boss_death;
  TutorialState tutorial;
  FinalEndingState final_ending;
  RewardPopupState reward_popup;
  CutsceneState cutscene;
  mutable std::vector<DialogueChoiceHitbox> dialogue_choice_hitboxes;
  mutable TutorialHintButtonHitbox tutorial_hint_button_hitbox;
  mutable std::array<ShopButtonHitbox, 8> shop_tab_hitboxes;
  mutable ShopButtonHitbox shop_close_hitbox;
  mutable std::vector<ShopButtonHitbox> shop_primary_action_hitboxes;
  mutable std::vector<ShopButtonHitbox> shop_secondary_action_hitboxes;
  mutable std::vector<ShopButtonHitbox> shop_tertiary_action_hitboxes;
  mutable ShopState active_shop_state;

  float displayed_gold = 0.f;
  float displayed_silver = 0.f;

  ShopSystem shop_system;
  std::string end_screen_title = "Game Over";
  std::string end_screen_subtitle;
  std::default_random_engine rng;
  std::uniform_real_distribution<float> uniform_dist;
};
