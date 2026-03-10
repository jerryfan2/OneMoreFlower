#include "world_system.hpp"

#include "GLFW/glfw3.h"
#include "audio_system.hpp"
#include "tilemap_system.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include "world_init.hpp"
#include "particle_system.hpp"
#include "../ext/stb_image/stb_image.h"
#include "../ext/nlohmann/json.hpp"

#include <cassert>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <limits>

using json = nlohmann::json;

WorldSystem::WorldSystem() {
  rng = std::default_random_engine(std::random_device()());
  reset_player_progression();
}

WorldSystem::~WorldSystem() {
  if (game_state == GameState::PLAYING) {
    save_player_progression();
  }
  persist_game_progress();
  registry.clear_all_components();
  if (custom_cursor != nullptr) {
    glfwDestroyCursor(custom_cursor);
    custom_cursor = nullptr;
  }
  if (window != nullptr) {
    glfwDestroyWindow(window);
  }
  audioSystem.cleanup();
}

namespace {
constexpr float REPLAY_EXP_MULTIPLIER = 0.65f;

void glfw_err_cb(int error, const char *desc) {
  std::cerr << error << ": " << desc << std::endl;
}

vec2 spawn_in_zone(const SpawnZone &zone, vec2 entity_size,
                   std::default_random_engine &rng,
                   std::uniform_real_distribution<float> &dist) {
  const float half_w = entity_size.x * 0.5f;
  const float half_h = entity_size.y * 0.5f;

  float min_x = zone.top_left.x + half_w;
  float max_x = zone.top_left.x + zone.size.x - half_w;
  float min_y = zone.top_left.y + half_h;
  float max_y = zone.top_left.y + zone.size.y - half_h;

  if (max_x <= min_x || max_y <= min_y) {
    return {zone.top_left.x + zone.size.x * 0.5f,
            zone.top_left.y + zone.size.y * 0.5f};
  }

  return {min_x + (max_x - min_x) * dist(rng),
          min_y + (max_y - min_y) * dist(rng)};
}

vec2 get_nearest_exit_center(const TileMap &map, vec2 from) {
  vec2 nearest = from;
  float best_dist_sq = std::numeric_limits<float>::max();
  for (const CollisionShape &exit_shape : map.exits) {
    vec2 min_b = {exit_shape.x, exit_shape.y};
    vec2 max_b = {exit_shape.x + exit_shape.width, exit_shape.y + exit_shape.height};
    if (exit_shape.type == CollisionShape::Type::POLYGON &&
        !exit_shape.polygon_points.empty()) {
      min_b = {exit_shape.x + exit_shape.polygon_points[0].x,
               exit_shape.y + exit_shape.polygon_points[0].y};
      max_b = min_b;
      for (const vec2 &pt : exit_shape.polygon_points) {
        vec2 wp = {exit_shape.x + pt.x, exit_shape.y + pt.y};
        min_b.x = std::min(min_b.x, wp.x);
        min_b.y = std::min(min_b.y, wp.y);
        max_b.x = std::max(max_b.x, wp.x);
        max_b.y = std::max(max_b.y, wp.y);
      }
    }
    vec2 c = (min_b + max_b) * 0.5f;
    float d2 = glm::dot(c - from, c - from);
    if (d2 < best_dist_sq) {
      best_dist_sq = d2;
      nearest = c;
    }
  }
  return nearest;
}

vec2 get_shape_center(const CollisionShape& shape) {
  vec2 min_b = {shape.x, shape.y};
  vec2 max_b = {shape.x + shape.width, shape.y + shape.height};
  if (shape.type == CollisionShape::Type::POLYGON && !shape.polygon_points.empty()) {
    min_b = {shape.x + shape.polygon_points[0].x, shape.y + shape.polygon_points[0].y};
    max_b = min_b;
    for (const vec2& pt : shape.polygon_points) {
      vec2 wp = {shape.x + pt.x, shape.y + pt.y};
      min_b.x = std::min(min_b.x, wp.x);
      min_b.y = std::min(min_b.y, wp.y);
      max_b.x = std::max(max_b.x, wp.x);
      max_b.y = std::max(max_b.y, wp.y);
    }
  }
  return (min_b + max_b) * 0.5f;
}

vec2 get_safe_spawn_from_shape(const TileMap& map, const CollisionShape& shape) {
  vec2 spawn = get_shape_center(shape);
  vec2 map_center = {
      (map.width * map.tile_width) * 0.5f,
      (map.height * map.tile_height) * 0.5f
  };

  vec2 dir = map_center - spawn;
  if (glm::length(dir) < 0.001f) {
    dir = {0.f, 1.f};
  } else {
    dir = glm::normalize(dir);
  }

  const float trigger_radius = std::max(shape.width, shape.height) * 0.5f;
  const float spawn_padding = std::max(PLAYER_SIZE.x, PLAYER_SIZE.y) * 0.75f;
  spawn += dir * (trigger_radius + spawn_padding);

  const float map_w = (float)(map.width * map.tile_width);
  const float map_h = (float)(map.height * map.tile_height);
  const vec2 player_half = PLAYER_SIZE * 0.5f;
  spawn.x = std::clamp(spawn.x, player_half.x, map_w - player_half.x);
  spawn.y = std::clamp(spawn.y, player_half.y, map_h - player_half.y);
  return spawn;
}

vec2 get_entrance_spawn_by_name(const TileMap& map, const std::string& entrance_name) {
  for (const auto& entrance : map.entrances) {
    if (entrance.name == entrance_name) {
      return get_safe_spawn_from_shape(map, entrance);
    }
  }
  return {0.f, 0.f};
}

vec2 get_first_exit_spawn(const TileMap& map) {
  if (map.exits.empty()) {
    return {0.f, 0.f};
  }
  return get_safe_spawn_from_shape(map, map.exits.front());
}

void remove_flower_tile(TileMap& map) {
  for (auto& layer : map.layers) {
    if (layer.name != "flower") {
      continue;
    }
    for (int& tile : layer.data) {
      tile = 0;
    }
  }
}

} // namespace

void WorldSystem::close_window() {
  if (game_state == GameState::PLAYING) {
    save_player_progression();
  }
  persist_game_progress();
  glfwSetWindowShouldClose(window, GLFW_TRUE);
}

GLFWwindow *WorldSystem::create_window() {
  glfwSetErrorCallback(glfw_err_cb);
  if (!glfwInit()) {
    std::cerr << "ERROR: Failed to initialize GLFW in world_system.cpp"
              << std::endl;
    return nullptr;
  }

  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GL_TRUE);
#if __APPLE__
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
  glfwWindowHint(GLFW_RESIZABLE, GL_TRUE);
  glfwWindowHint(GLFW_SCALE_TO_MONITOR, GL_FALSE);

  GLFWmonitor *monitor = glfwGetPrimaryMonitor();
  const GLFWvidmode *mode = glfwGetVideoMode(monitor);
  window = glfwCreateWindow(mode->width, mode->height,
                            "One More Flower", monitor, nullptr);
  if (window == nullptr) {
    std::cerr << "ERROR: Failed to glfwCreateWindow in world_system.cpp"
              << std::endl;
    return nullptr;
  }

  glfwSetWindowUserPointer(window, this);
  auto key_redirect = [](GLFWwindow *wnd, int _0, int _1, int _2, int _3) {
    ((WorldSystem *)glfwGetWindowUserPointer(wnd))->on_key(_0, _1, _2, _3);
  };
  auto cursor_pos_redirect = [](GLFWwindow *wnd, double _0, double _1) {
    ((WorldSystem *)glfwGetWindowUserPointer(wnd))->on_mouse_move({_0, _1});
  };
  auto mouse_button_pressed_redirect = [](GLFWwindow *wnd, int _button,
                                          int _action, int _mods) {
    ((WorldSystem *)glfwGetWindowUserPointer(wnd))
        ->on_mouse_button_pressed(_button, _action, _mods);
  };

  glfwSetKeyCallback(window, key_redirect);
  glfwSetCursorPosCallback(window, cursor_pos_redirect);
  glfwSetMouseButtonCallback(window, mouse_button_pressed_redirect);
  set_custom_cursor();

  return window;
}

void WorldSystem::set_custom_cursor() {
  const std::string cursor_path = assets_path("cursors/black/1.png");
  int width = 0;
  int height = 0;
  int channels = 0;
  unsigned char *data =
      stbi_load(cursor_path.c_str(), &width, &height, &channels, 4);
  if (!data) {
    std::cerr << "failed to load cursor image: " << cursor_path << std::endl;
    return;
  }

  GLFWimage image;
  image.width = width;
  image.height = height;
  image.pixels = data;

  custom_cursor = glfwCreateCursor(&image, 1, 1);
  stbi_image_free(data);

  if (custom_cursor != nullptr) {
    glfwSetCursor(window, custom_cursor);
  } else {
    std::cerr << "failed to create custom cursor" << std::endl;
  }
}

void WorldSystem::update_exit_compass() {
  if (!registry.motions.has(compass_arrow_entity)) {
    return;
  }

  const bool should_show = is_flower_picked_up && !exit_transition_active &&
                           registry.motions.has(player_entity) &&
                           !tilemap_system.get_map().exits.empty();
  if (!should_show) {
    if (registry.renderRequests.has(compass_arrow_entity)) {
      registry.renderRequests.remove(compass_arrow_entity);
    }
    return;
  }

  if (!registry.renderRequests.has(compass_arrow_entity)) {
    registry.renderRequests.insert(
        compass_arrow_entity,
        {TEXTURE_ASSET_ID::COMPASS_ARROW, EFFECT_ASSET_ID::TEXTURED,
         GEOMETRY_BUFFER_ID::SPRITE});
  }

  Motion &arrow_motion = registry.motions.get(compass_arrow_entity);
  const Motion &player_motion = registry.motions.get(player_entity);
  arrow_motion.position = player_motion.position + vec2{0.f, -10.f};

  const vec2 exit_center =
      get_nearest_exit_center(tilemap_system.get_map(), player_motion.position);
  vec2 dir = exit_center - player_motion.position;
  if (glm::length(dir) < 0.001f) {
    dir = {0.f, -1.f};
  }
  arrow_motion.angle = std::atan2(dir.y, dir.x) * 180.f / (float)M_PI + 90.f;
}

void WorldSystem::init(RenderSystem *renderer_arg) {
  renderer = renderer_arg;
  debugging.in_debug_mode = false;

  // Initialize combat system with references to world and render systems
  combat_system.init(this, renderer);

  level_manager.init();
  load_game_progress();
  init_sounds();

  show_start_screen();
}

void WorldSystem::init_sounds() {
  audioSystem.loadMusic("background_music", "Debussy. Preludios. Libro I. Preludio nº 12 Minstrels [HX065QRAtPM].wav");
  // audioSystem.playMusic("background_music", -1); // Disabled for now

  audioSystem.loadSound("swordslash", "swordslash.wav");
  audioSystem.loadSound("pigsqueal", "pigsqueal.wav");
  audioSystem.loadSound("playerdamage", "playerdamage.wav");
  audioSystem.loadSound("pickingup", "pickingup.wav");
  audioSystem.loadSound("enteringportal", "enteringportal.wav");
}

void WorldSystem::reset_player_progression() {
  saved_progression = Player();
  saved_progression.level = 1;
  saved_progression.exp = 0;
  saved_progression.unspent_points = 0;
  saved_progression.strength_points = 0;
  saved_progression.defense_points = 0;
  saved_progression.speed_points = 0;
  saved_progression.max_hp_points = 0;
  saved_progression.hp = 10;
  has_saved_progression = false;
  area_runtime_state.clear();
  last_crossroad_spawn_entrance_name.clear();
  for (int i = 0; i < level_manager.total_levels(); ++i) {
    level_manager.set_level_completed(i, i == level_manager.crossroad_index());
  }
}

void WorldSystem::apply_saved_progress_to_player() {
  if (!has_saved_progression || !registry.players.has(player_entity)) {
    return;
  }

  Player &player = registry.players.get(player_entity);
  player.level = saved_progression.level;
  player.exp = saved_progression.exp;
  player.unspent_points = saved_progression.unspent_points;
  player.strength_points = saved_progression.strength_points;
  player.defense_points = saved_progression.defense_points;
  player.speed_points = saved_progression.speed_points;
  player.max_hp_points = saved_progression.max_hp_points;
  player.hp = progression_system.get_max_hp(player_entity);
}

void WorldSystem::save_player_progression() {
  if (!registry.players.has(player_entity)) {
    return;
  }

  const Player &player = registry.players.get(player_entity);
  saved_progression.level = player.level;
  saved_progression.exp = player.exp;
  saved_progression.unspent_points = player.unspent_points;
  saved_progression.strength_points = player.strength_points;
  saved_progression.defense_points = player.defense_points;
  saved_progression.speed_points = player.speed_points;
  saved_progression.max_hp_points = player.max_hp_points;
  saved_progression.hp = player.hp;
  has_saved_progression = true;
}

std::string WorldSystem::current_save_path() const {
  return std::string(PROJECT_SOURCE_DIR) + "savegame.json";
}

void WorldSystem::load_game_progress() {
  std::ifstream file(current_save_path());
  if (!file.is_open()) {
    return;
  }

  json root;
  try {
    file >> root;
  } catch (const std::exception& e) {
    std::cerr << "failed to parse save file: " << e.what() << std::endl;
    return;
  }

  if (root.contains("player") && root["player"].is_object()) {
    const json& player = root["player"];
    saved_progression.level = player.value("level", saved_progression.level);
    saved_progression.exp = player.value("exp", saved_progression.exp);
    saved_progression.unspent_points = player.value("unspent_points", saved_progression.unspent_points);
    saved_progression.strength_points = player.value("strength_points", saved_progression.strength_points);
    saved_progression.defense_points = player.value("defense_points", saved_progression.defense_points);
    saved_progression.speed_points = player.value("speed_points", saved_progression.speed_points);
    saved_progression.max_hp_points = player.value("max_hp_points", saved_progression.max_hp_points);
    saved_progression.hp = player.value("hp", saved_progression.hp);
    has_saved_progression = true;
  }

  if (root.contains("levels") && root["levels"].is_array()) {
    for (const auto& level_entry : root["levels"]) {
      const std::string id = level_entry.value("id", "");
      const bool completed = level_entry.value("completed", false);
      area_runtime_state[id].completed = completed;

      const auto& levels = level_manager.all_levels();
      for (int i = 0; i < (int)levels.size(); ++i) {
        if (levels[i].id == id) {
          level_manager.set_level_completed(i, completed || levels[i].is_crossroad);
          break;
        }
      }
    }
  }

  last_crossroad_spawn_entrance_name =
      root.value("last_crossroad_spawn_entrance", std::string());
}

void WorldSystem::persist_game_progress() const {
  json root;
  if (has_saved_progression) {
    root["player"] = {
        {"level", saved_progression.level},
        {"exp", saved_progression.exp},
        {"unspent_points", saved_progression.unspent_points},
        {"strength_points", saved_progression.strength_points},
        {"defense_points", saved_progression.defense_points},
        {"speed_points", saved_progression.speed_points},
        {"max_hp_points", saved_progression.max_hp_points},
        {"hp", saved_progression.hp},
    };
  }

  root["levels"] = json::array();
  for (const auto& level : level_manager.all_levels()) {
    root["levels"].push_back({
        {"id", level.id},
        {"completed", level.completed},
    });
  }
  root["last_crossroad_spawn_entrance"] = last_crossroad_spawn_entrance_name;

  std::ofstream out(current_save_path());
  if (!out.is_open()) {
    std::cerr << "failed to write save file: " << current_save_path() << std::endl;
    return;
  }
  out << root.dump(2);
}

int WorldSystem::get_enemy_exp_reward(const Enemy& enemy) const {
  int reward = ProgressionSystem::get_enemy_exp_reward(enemy);
  const LevelConfig& cfg = level_manager.current_level();
  if (!cfg.is_tutorial && !cfg.is_crossroad && cfg.completed) {
    reward = std::max(1, (int)std::round(reward * REPLAY_EXP_MULTIPLIER));
  }
  return reward;
}

void WorldSystem::begin_level_transition(int target_level_index) {
  exit_transition_target_level = target_level_index;
  exit_transition_active = true;
  exit_transition_ms = 0.f;
}

bool WorldSystem::step(float elapsed_ms_since_last_update) {
  while (!registry.debugComponents.entities.empty())
    registry.remove_all_components_of(registry.debugComponents.entities.back());

  assert(registry.screenStates.components.size() <= 1);

  if (game_state == GameState::START_SCREEN) {
    glfwSetWindowTitle(window, "Start Screen: Click button or press SPACE");
    return true;
  }

  if (game_state == GameState::LEVEL_SELECT) {
    glfwSetWindowTitle(window, "Level Select: Click a level or SPACE for Tutorial");
    return true;
  }

  if (game_state == GameState::END_SCREEN) {
    glfwSetWindowTitle(window, "End Screen: Click button or press SPACE");
    return true;
  }

  if (game_state == GameState::CONTROLS) {
    glfwSetWindowTitle(window, "Controls - press C to close");
    return true;
  }

  glfwSetWindowTitle(window,
                     "Playing: WASD move, mouse aims, U upgrades");

  if (exit_transition_active) {
    exit_transition_ms += elapsed_ms_since_last_update;
    const float fade_duration_ms = 650.f;
    const float fade_factor = std::min(1.f, exit_transition_ms / fade_duration_ms);
    Entity screen_state = renderer->get_screen_state_entity();
    if (registry.screenStates.has(screen_state)) {
      registry.screenStates.get(screen_state).darken_screen_factor = fade_factor;
    }

    if (fade_factor >= 1.f) {
      const int target_level = exit_transition_target_level;
      exit_transition_active = false;
      exit_transition_ms = 0.f;
      exit_transition_target_level = -1;

      if (target_level >= 0) {
        level_manager.set_level(target_level);
        start_game();
      } else {
        show_end_screen();
      }
    }
    return true;
  }

  // Update hitstop timer (counts down even during hitstop)
  if (hitstop_timer_ms > 0.f) {
    hitstop_timer_ms -= elapsed_ms_since_last_update;
    if (hitstop_timer_ms < 0.f) hitstop_timer_ms = 0.f;
  }

  // Update screen shake timer in renderer
  if (renderer->shake_duration_ms > 0.f) {
    renderer->shake_timer_ms += elapsed_ms_since_last_update;
    renderer->shake_duration_ms -= elapsed_ms_since_last_update;
    if (renderer->shake_duration_ms < 0.f) {
      renderer->shake_duration_ms = 0.f;
      renderer->shake_timer_ms = 0.f;
    }
  }

  play_time_ms += elapsed_ms_since_last_update;

  if (level_manager.current_level().is_tutorial && tutorial_welcome_ms > 0.f) {
    tutorial_welcome_ms -= elapsed_ms_since_last_update;
    if (tutorial_welcome_ms < 0.f) tutorial_welcome_ms = 0.f;
  }

  if (level_manager.current_level().is_tutorial && tutorial_welcome_ms <= 0.f) {
    int natural_step;
    if (!tutorial_has_moved) natural_step = 0;
    else if (!tutorial_has_attacked) natural_step = 1;
    else if (!tutorial_has_leveled_up) natural_step = 2;
    else if (!tutorial_has_opened_skill_ui) natural_step = 3;
    else if (!is_flower_picked_up) natural_step = 4;
    else natural_step = 5;
    tutorial_display_step = natural_step;
  }

  if (elapsed_ms_since_last_update > 0.f) {
    fps_accum_ms += elapsed_ms_since_last_update;
    fps_frame_count++;
    if (fps_accum_ms >= 500.f) {
      fps_display = fps_frame_count * 1000.f / fps_accum_ms;
      fps_accum_ms = 0.f;
      fps_frame_count = 0;
    }
  }

  update_player_state(elapsed_ms_since_last_update);
  progression_system.step(player_entity, elapsed_ms_since_last_update);

  if (registry.players.has(player_entity)) {
    const int current_level = registry.players.get(player_entity).level;
    if (current_level > tutorial_last_player_level) {
      tutorial_last_player_level = current_level;
      tutorial_has_leveled_up = true;
      level_up_banner_ms = 1800.f;
      level_up_particles_ms = 1500.f;
      level_up_particle_emit_cooldown_ms = 0.f;
    } else if (current_level < tutorial_last_player_level) {
      tutorial_last_player_level = current_level;
    }
  }

  if (level_up_banner_ms > 0.f) {
    level_up_banner_ms =
        std::max(0.f, level_up_banner_ms - elapsed_ms_since_last_update);
  }

  if (level_up_particles_ms > 0.f && registry.motions.has(player_entity)) {
    level_up_particles_ms =
        std::max(0.f, level_up_particles_ms - elapsed_ms_since_last_update);
    level_up_particle_emit_cooldown_ms -= elapsed_ms_since_last_update;
    while (level_up_particle_emit_cooldown_ms <= 0.f) {
      particle_system.createRegenParticle(registry.motions.get(player_entity).position);
      level_up_particle_emit_cooldown_ms += 40.f;
    }
  }

  update_exit_compass();
  update_player_movement();

  combat_system.step(elapsed_ms_since_last_update);
  particle_system.step(elapsed_ms_since_last_update);
  if (upgrade_feedback_ms > 0.f) {
    upgrade_feedback_ms =
        std::max(0.f, upgrade_feedback_ms - elapsed_ms_since_last_update);
  }

  update_hud_text();
  return true;
}

void WorldSystem::update_player_state(float elapsed_ms) {
  if (!registry.players.has(player_entity)) return;
  
  Player &player = registry.players.get(player_entity);

  if (player.is_dying) {
    if (registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      if (ss.is_finished) {
        show_end_screen();
      }
    }
    return;
  }

  // Handle sword attack animation phases
  if (registry.swordAttacks.has(player_entity)) {
    SwordAttack &attack = registry.swordAttacks.get(player_entity);
    attack.phase_timer_ms += elapsed_ms;

    switch (attack.phase) {
      case AttackPhase::WINDUP: {
        // During windup, freeze the player animation (don't advance frames)
        if (registry.spriteSheets.has(player_entity)) {
          SpriteSheet &ss = registry.spriteSheets.get(player_entity);
          ss.elapsed_time_ms = 0.f;
        }
        
        // Lunge toward mouse at 90 px/s
        if (registry.motions.has(player_entity)) {
          Motion &pm = registry.motions.get(player_entity);
          pm.velocity = attack.aim_dir * 90.f;
        }
        
        if (attack.phase_timer_ms >= SwordAttack::WINDUP_DURATION_MS) {
          // === HIT MOMENT ===
          attack.phase = AttackPhase::HOLD;
          attack.phase_timer_ms = 0.f;
          
          // Stop movement
          if (registry.motions.has(player_entity)) {
            registry.motions.get(player_entity).velocity = {0.f, 0.f};
          }
          
          // Lock player to frame 2 (col 1 in 0-indexed)
          if (registry.spriteSheets.has(player_entity)) {
            SpriteSheet &ss = registry.spriteSheets.get(player_entity);
            ss.col = 1;
            ss.elapsed_time_ms = 0.f;
          }
          
          // Trigger damage
          combat_system.on_attack(player_entity, attack.aim_dir);
          
          // Spawn sword and slice
          if (registry.motions.has(player_entity)) {
            Motion &pm = registry.motions.get(player_entity);
            
            // === SWORD ===
            // Perpendicular direction: +90 or -90 degrees based on combo
            // comboCount % 2 == 0 -> rotate attack direction by +90 degrees
            // comboCount % 2 == 1 -> rotate attack direction by -90 degrees
            vec2 perp;
            if (player.combo_count % 2 == 0) {
              perp = {-attack.aim_dir.y, attack.aim_dir.x};   // +90 degrees
            } else {
              perp = {attack.aim_dir.y, -attack.aim_dir.x};   // -90 degrees
            }
            
            vec2 sword_pos = pm.position + perp * 8.5f;
            
            // Sword rotation: blade points along perpendicular (spec: atan2(perp.y, perp.x))
            float sword_angle_deg = std::atan2(perp.y, perp.x) * 180.f / (float)M_PI;
            
            Entity sword = Entity();
            registry.motions.emplace(sword);
            Motion &sm = registry.motions.get(sword);
            sm.position = sword_pos;
            sm.angle = sword_angle_deg;
            sm.scale = {15.f, 6.f};  // sword.png is 15x6 (horizontal blade)
            
            registry.renderRequests.emplace(sword);
            RenderRequest &srr = registry.renderRequests.get(sword);
            srr.used_texture = TEXTURE_ASSET_ID::SWORD;
            srr.used_effect = EFFECT_ASSET_ID::TEXTURED;
            srr.used_geometry = GEOMETRY_BUFFER_ID::SPRITE;
            
            attack.sword_entity = sword;
            
            // === SLICE ===
            vec2 slice_pos = pm.position + attack.aim_dir * 3.f;
            float slice_angle_deg = std::atan2(attack.aim_dir.y, attack.aim_dir.x) * 180.f / (float)M_PI;
            
            Entity slice = Entity();
            registry.motions.emplace(slice);
            Motion &slm = registry.motions.get(slice);
            slm.position = slice_pos;
            slm.angle = slice_angle_deg;
            slm.scale = {18.f, 30.f};
            
            registry.renderRequests.emplace(slice);
            RenderRequest &slrr = registry.renderRequests.get(slice);
            slrr.used_texture = TEXTURE_ASSET_ID::SLICE_ANIM;
            slrr.used_effect = EFFECT_ASSET_ID::TEXTURED;
            slrr.used_geometry = GEOMETRY_BUFFER_ID::SPRITE;
            
            // 2-frame animation at 0.06s per frame
            registry.spriteSheets.emplace(slice);
            SpriteSheet &slss = registry.spriteSheets.get(slice);
            slss.total_rows = 1;
            slss.total_cols = 2;
            slss.row = 0;
            slss.col = 0;
            slss.frame_count = 2;
            slss.frame_time_ms = 60.f;
            slss.loop = false;
            slss.is_finished = false;
            // Alternate arc direction via UV flip (clockwise <-> counter-clockwise)
            slss.flip_y = (player.combo_count % 2 == 0);
            
            SliceEffect &se = registry.sliceEffects.emplace(slice);
            se.timer_ms = 0.f;
            se.total_duration_ms = 120.f;
            
            attack.slice_entity = slice;
          }
        }
        break;
      }
      
      case AttackPhase::HOLD: {
        // Keep player frozen on frame 2, velocity = 0 (unless in knockback/recoil)
        if (registry.spriteSheets.has(player_entity)) {
          SpriteSheet &ss = registry.spriteSheets.get(player_entity);
          ss.col = 1;
          ss.elapsed_time_ms = 0.f;
        }
        // Only zero velocity if NOT in knockback (recoil should continue)
        if (registry.motions.has(player_entity) && !registry.knockbacks.has(player_entity)) {
          registry.motions.get(player_entity).velocity = {0.f, 0.f};
        }
        
        // Update sword position to follow player (in case of knockback, etc.)
        if (attack.sword_entity != Entity() && registry.motions.has(attack.sword_entity) && 
            registry.motions.has(player_entity)) {
          Motion &pm = registry.motions.get(player_entity);
          Motion &sm = registry.motions.get(attack.sword_entity);
          vec2 perp;
          if (player.combo_count % 2 == 0) {
            perp = {-attack.aim_dir.y, attack.aim_dir.x};
          } else {
            perp = {attack.aim_dir.y, -attack.aim_dir.x};
          }
          sm.position = pm.position + perp * 10.f;
        }
        
        // Update slice position to follow player
        if (attack.slice_entity != Entity() && registry.motions.has(attack.slice_entity) &&
            registry.motions.has(player_entity)) {
          Motion &pm = registry.motions.get(player_entity);
          Motion &slm = registry.motions.get(attack.slice_entity);
          slm.position = pm.position + attack.aim_dir * 8.5f;
        }
        
        if (attack.phase_timer_ms >= SwordAttack::HOLD_DURATION_MS) {
          attack.phase = AttackPhase::DONE;
        }
        break;
      }
      
      case AttackPhase::DONE: {
        // Cleanup sword and slice entities
        if (attack.sword_entity != Entity()) {
          registry.remove_all_components_of(attack.sword_entity);
        }
        if (attack.slice_entity != Entity()) {
          registry.remove_all_components_of(attack.slice_entity);
        }
        
        // Remove attack component and reset player state
        registry.swordAttacks.remove(player_entity);
        player.is_attacking = false;
        player.combo_count++;
        
        if (registry.spriteSheets.has(player_entity)) {
          SpriteSheet &ss = registry.spriteSheets.get(player_entity);
          ss.loop = true;
          ss.is_finished = false;
          ss.total_rows = 4;
          ss.total_cols = 4;
          ss.frame_count = 3;
          ss.frame_time_ms = 140.f;
          ss.col = 0;
        }
        update_player_movement();
        return;
      }
      
      case AttackPhase::HIT: {
        // Unused - we go directly from WINDUP to HOLD
        attack.phase = AttackPhase::HOLD;
        break;
      }
    }
  }
  // Legacy fallback: check if attacking without SwordAttack component
  else if (player.is_attacking && registry.spriteSheets.has(player_entity)) {
    SpriteSheet &ss = registry.spriteSheets.get(player_entity);
    if (ss.is_finished) {
      player.is_attacking = false;
      ss.loop = true;
      ss.is_finished = false;
      ss.total_rows = 4;
      ss.total_cols = 4;
      ss.frame_count = 3;
      ss.frame_time_ms = 140.f;
      ss.col = 0;
      update_player_movement();
    }
  }
  
  // Update slice effects (remove when finished)
  std::vector<Entity> slices_to_remove;
  for (Entity e : registry.sliceEffects.entities) {
    SliceEffect &se = registry.sliceEffects.get(e);
    se.timer_ms += elapsed_ms;
    if (se.timer_ms >= se.total_duration_ms) {
      slices_to_remove.push_back(e);
    }
  }
  for (Entity e : slices_to_remove) {
    registry.remove_all_components_of(e);
  }
  
  // Update dodge roll state
  if (registry.dodgeRolls.has(player_entity)) {
    DodgeRoll &roll = registry.dodgeRolls.get(player_entity);
    roll.timer_ms += elapsed_ms;
    
    // Update flicker effect for invincibility visualization
    roll.flicker_timer_ms += elapsed_ms;
    if (roll.flicker_timer_ms >= roll.flicker_interval_ms) {
      roll.flicker_timer_ms -= roll.flicker_interval_ms;
      roll.flicker_visible = !roll.flicker_visible;
    }
    
    // Apply flicker visibility to player color
    if (registry.colors.has(player_entity)) {
      if (roll.flicker_visible) {
        registry.colors.get(player_entity) = PLAYER_COLOR;
      } else {
        registry.colors.get(player_entity) = vec3(0.6f, 0.8f, 1.0f);  // Faded blue tint
      }
    }
    
    // Check if roll is finished
    if (roll.timer_ms >= roll.total_duration_ms) {
      registry.dodgeRolls.remove(player_entity);
      
      // Add cooldown before next roll
      registry.dodgeRollCooldowns.emplace(player_entity).timer_ms = 200.f;
      
      // Restore normal player color
      if (registry.colors.has(player_entity)) {
        registry.colors.get(player_entity) = PLAYER_COLOR;
      }
      
      // Restore normal damping
      if (registry.motions.has(player_entity)) {
        registry.motions.get(player_entity).linear_damping = 12.f;
      }
      
      // Reset sprite sheet for walking
      if (registry.spriteSheets.has(player_entity)) {
        SpriteSheet &ss = registry.spriteSheets.get(player_entity);
        ss.total_rows = 4;
        ss.total_cols = 4;
        ss.row = player.facing_row;  // Back to facing row (0 or 1)
        ss.col = 0;
        ss.frame_count = 3;
        ss.frame_time_ms = 140.f;
        ss.loop = true;
        ss.is_finished = false;
      }
      
      update_player_movement();
    }
  }
  
  // Update dodge roll cooldown
  if (registry.dodgeRollCooldowns.has(player_entity)) {
    DodgeRollCooldown &cd = registry.dodgeRollCooldowns.get(player_entity);
    cd.timer_ms -= elapsed_ms;
    if (cd.timer_ms <= 0.f) {
      registry.dodgeRollCooldowns.remove(player_entity);
    }
  }
}

void WorldSystem::clear_world_entities() {
  while (!registry.motions.entities.empty())
    registry.remove_all_components_of(registry.motions.entities.back());

  while (!registry.deathTimers.entities.empty())
    registry.remove_all_components_of(registry.deathTimers.entities.back());

  while (!registry.spawnZones.entities.empty())
    registry.remove_all_components_of(registry.spawnZones.entities.back());
}

void WorldSystem::show_start_screen() {
  clear_world_entities();
  game_state = GameState::START_SCREEN;
  play_time_ms = 0.f;
  movement_keys = {false, false, false, false};
  show_upgrade_menu = false;
  upgrade_feedback.clear();
  upgrade_feedback_ms = 0.f;

  createMap({VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f},
            {(float)VIRTUAL_W, (float)VIRTUAL_H}, START_BG_COLOR);
  button_entity =
      createButton(start_button_center, start_button_size, BUTTON_COLOR);

  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  Entity screen_state = renderer->get_screen_state_entity();
  if (registry.screenStates.has(screen_state)) {
    registry.screenStates.get(screen_state).darken_screen_factor = 0.f;
  }

  float title_scale = 1.2f;
  float title_w = renderer->getTextWidth("One More Flower", title_scale);
  float title_x = (VIRTUAL_W - title_w) / 2.f;
  renderer->text_draw_calls.push_back(
      {"One More Flower", title_x, 180.f, title_scale, {1.f, 1.f, 1.f}});

  float btn_scale = 0.7f;
  float btn_w = renderer->getTextWidth("Start", btn_scale);
  float btn_x = start_button_center.x - btn_w / 2.f;
  float btn_y = start_button_center.y - 10.f;
  renderer->text_draw_calls.push_back(
      {"Start", btn_x, btn_y, btn_scale, {0.1f, 0.1f, 0.1f}});

  float hint_scale = 0.45f;
  float hint_w = renderer->getTextWidth("Press SPACE to start", hint_scale);
  float hint_x = start_button_center.x - hint_w / 2.f;
  float hint_y = start_button_center.y + start_button_size.y / 2.f + 30.f;
  renderer->text_draw_calls.push_back(
      {"Press SPACE to start", hint_x, hint_y, hint_scale, {0.7f, 0.7f, 0.7f}});
}

void WorldSystem::show_controls_page() {
  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  game_state = GameState::CONTROLS;
  movement_keys = {false, false, false, false};

  float title_scale = 0.9f;
  float title_w = renderer->getTextWidth("Controls", title_scale);
  float title_x = (VIRTUAL_W - title_w) / 2.f;
  renderer->text_draw_calls.push_back({"Controls", title_x, 80.f, title_scale, {1.f, 1.f, 1.f}});

  const float key_x = VIRTUAL_W * 0.5f - 220.f;
  const float val_x = VIRTUAL_W * 0.5f + 20.f;
  const float row_h = 38.f;
  float y = 160.f;
  const float s = 0.48f;
  const vec3 key_col = {1.f, 0.95f, 0.3f};
  const vec3 val_col = {0.88f, 0.88f, 0.88f};

  auto row = [&](const std::string& k, const std::string& v) {
    renderer->text_draw_calls.push_back({k, key_x, y, s, key_col});
    renderer->text_draw_calls.push_back({v, val_x, y, s, val_col});
    y += row_h;
  };

  row("WASD",        "Move");
  row("Left click",  "Swing sword toward cursor");
  row("E",           "Pick up flower");
  row("U",           "Toggle upgrades panel");
  row("1..4",        "Upgrade STR/DEF/SPD/HP");
  row("SPACE",       "Quick start next level");
  row("R  or  M",    "Level select");
  row("F",           "Toggle FPS display");
  row("C",           "Controls this page");
  row("ESC",         "Quit");

  float close_scale = 0.42f;
  float close_w = renderer->getTextWidth("Press C to close", close_scale);
  float close_x = (VIRTUAL_W - close_w) / 2.f;
  renderer->text_draw_calls.push_back({"Press C to close", close_x, y + 18.f, close_scale, {0.55f, 0.55f, 0.55f}});
}

void WorldSystem::show_end_screen() {
  clear_world_entities();
  renderer->hp_bar_draw_calls.clear();
  renderer->text_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  Entity screen_state = renderer->get_screen_state_entity();
  if (registry.screenStates.has(screen_state)) {
    registry.screenStates.get(screen_state).darken_screen_factor = 0.f;
  }
  game_state = GameState::END_SCREEN;
  movement_keys = {false, false, false, false};

  createMap({VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f},
            {(float)VIRTUAL_W, (float)VIRTUAL_H}, END_BG_COLOR);
  renderer->text_draw_calls.push_back({"Game Over",
                                       VIRTUAL_W * 0.5f,
                                       VIRTUAL_H * 0.5f,
                                       0.7f,
                                       {0.7f, 0.7f, 0.7f}});
}

void WorldSystem::show_level_select() {
  clear_world_entities();
  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  Entity screen_state = renderer->get_screen_state_entity();
  if (registry.screenStates.has(screen_state)) {
    registry.screenStates.get(screen_state).darken_screen_factor = 0.f;
  }
  game_state = GameState::LEVEL_SELECT;
  movement_keys = {false, false, false, false};

  createMap({VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f},
            {(float)VIRTUAL_W, (float)VIRTUAL_H}, START_BG_COLOR);

  float title_scale = 0.9f;
  float title_w = renderer->getTextWidth("Select Level", title_scale);
  float title_x = (VIRTUAL_W - title_w) / 2.f;
  renderer->text_draw_calls.push_back({"Select Level", title_x, 120.f, title_scale, {1.f, 1.f, 1.f}});

  level_button_centers.clear();
  const auto& all_lvls = level_manager.all_levels();

  const int cols = 5;
  const float col_spacing = 150.f;
  const float row_spacing = 160.f;
  const float grid_w = (cols - 1) * col_spacing;
  const float grid_start_x = VIRTUAL_W * 0.5f - grid_w * 0.5f;
  const float grid_start_y = 220.f;

  for (int i = 0; i < (int)all_lvls.size(); ++i) {
    int col = i % cols;
    int row = i / cols;
    vec2 btn_center = {grid_start_x + col * col_spacing, grid_start_y + row * row_spacing};
    level_button_centers.push_back(btn_center);
    bool unlocked = level_manager.is_level_unlocked(i);
    vec3 btn_color = !unlocked ? vec3(0.4f, 0.4f, 0.4f) : (all_lvls[i].completed ? vec3(0.2f, 0.8f, 0.3f) : BUTTON_COLOR);
    createButton(btn_center, level_button_size, btn_color);

    float label_scale = 0.5f;
    std::string label = unlocked ? all_lvls[i].display_name : "Locked";
    float label_w = renderer->getTextWidth(label, label_scale);
    float label_x = btn_center.x - label_w / 2.f;
    float label_y = btn_center.y - 8.f;
    vec3 label_color = unlocked ? vec3(0.1f, 0.1f, 0.1f) : vec3(0.7f, 0.7f, 0.7f);
    renderer->text_draw_calls.push_back({label, label_x, label_y, label_scale, label_color});


  }

  float hint_scale = 0.45f;
  bool tut_done = (all_lvls.size() > 1) ? all_lvls[1].completed : false;
  std::string hint_text;
  if (!tut_done) {
    hint_text = "Press SPACE to start at Crossroad";
  } else {
    hint_text = "Press SPACE to return to Crossroad";
  }
  float hint_w = renderer->getTextWidth(hint_text, hint_scale);
  float hint_x = (VIRTUAL_W - hint_w) / 2.f;
  renderer->text_draw_calls.push_back({hint_text, hint_x, grid_start_y + 2 * row_spacing, hint_scale, {0.7f, 0.7f, 0.7f}});

  float c_scale = 0.38f;
  float c_w = renderer->getTextWidth("Press C for controls", c_scale);
  float c_x = (VIRTUAL_W - c_w) / 2.f;
  renderer->text_draw_calls.push_back({"Press C for controls", c_x, VIRTUAL_H - 22.f, c_scale, {0.5f, 0.5f, 0.5f}});
}

int WorldSystem::level_button_index_at(vec2 point) const {
  const vec2 half = level_button_size * 0.5f;
  for (int i = 0; i < (int)level_button_centers.size(); ++i) {
    const vec2 min = level_button_centers[i] - half;
    const vec2 max = level_button_centers[i] + half;
    if (point.x >= min.x && point.x <= max.x &&
        point.y >= min.y && point.y <= max.y) {
      return i;
    }
  }
  return -1;
}

void WorldSystem::start_game() {
  clear_world_entities();
  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  game_state = GameState::PLAYING;
  play_time_ms = 0.f;
  movement_keys = {false, false, false, false};

  tutorial_has_moved = false;
  tutorial_has_attacked = false;
  tutorial_has_leveled_up = false;
  tutorial_has_opened_skill_ui = false;
  tutorial_welcome_ms = 4000.f;
  tutorial_display_step = 0;
  tutorial_step_shown_ms = 0.f;
  level_up_banner_ms = 0.f;
  level_up_particles_ms = 0.f;
  level_up_particle_emit_cooldown_ms = 0.f;
  exit_transition_active = false;
  exit_transition_ms = 0.f;
  exit_transition_target_level = -1;

  const LevelConfig& cfg = level_manager.current_level();
  current_level_number = cfg.level_number;

  load_current_map();

  vec2 spawn_pos = {0.f, 0.f};
  const TileMap& active_map = tilemap_system.get_map();
  if (cfg.is_crossroad && !last_crossroad_spawn_entrance_name.empty()) {
    spawn_pos = get_entrance_spawn_by_name(active_map, last_crossroad_spawn_entrance_name);
  } else if (!cfg.is_tutorial && !cfg.is_crossroad && cfg.completed) {
    spawn_pos = tilemap_system.get_spawn_position(cfg.revisit_spawn_name);
    if (spawn_pos.x == 0 && spawn_pos.y == 0) {
      spawn_pos = get_first_exit_spawn(active_map);
    }
  }
  if (spawn_pos.x == 0 && spawn_pos.y == 0) {
    spawn_pos = tilemap_system.get_spawn_position("player");
  }
  if (spawn_pos.x == 0 && spawn_pos.y == 0) {
    spawn_pos = {100.f, 100.f};
  }

  player_entity = createPlayer(spawn_pos, PLAYER_SIZE);
  compass_arrow_entity = Entity();
  Motion &arrow_motion = registry.motions.emplace(compass_arrow_entity);
  arrow_motion.position = spawn_pos + vec2{0.f, -24.f};
  arrow_motion.scale = {4.f, 4.f};
  arrow_motion.velocity = {0.f, 0.f};
  arrow_motion.angle = 0.f;
  registry.colors.emplace(compass_arrow_entity, vec3(1.f, 1.f, 1.f));
  apply_saved_progress_to_player();
  if (registry.players.has(player_entity)) {
    tutorial_last_player_level = registry.players.get(player_entity).level;
  } else {
    tutorial_last_player_level = 1;
  }
  is_flower_picked_up = cfg.completed && !cfg.is_crossroad;
  if (!is_flower_picked_up) {
    is_flower_picked_up = pickup_system.is_flower_picked_up();
  }
  Entity screen_state = renderer->get_screen_state_entity();
  if (registry.screenStates.has(screen_state)) {
    registry.screenStates.get(screen_state).darken_screen_factor = 0.f;
  }

  const TileMap& tmap = tilemap_system.get_map();
  const vec2 map_center = {
      (tmap.width * tmap.tile_width) * 0.5f,
      (tmap.height * tmap.tile_height) * 0.5f
  };

  int spawn_counter = 0;
  for (const auto& spawn_cfg : cfg.enemy_spawns) {
    Enemy enemy_data = get_mob_default_stats(spawn_cfg.type);
    enemy_data.tag = cfg.display_name;
    vec2 size = (spawn_cfg.type == EnemyType::MAMA_BOAR) ? MAMA_BOAR_SIZE : ENEMY_SIZE;

    std::vector<const SpawnZone*> eligible_zones;
    if (!registry.spawnZones.entities.empty()) {
      for (size_t zone_i = 0; zone_i < registry.spawnZones.entities.size(); ++zone_i) {
        const SpawnZone& zone = registry.spawnZones.components[zone_i];
        if (spawn_cfg.spawn_zone_tag.empty() || zone.name == spawn_cfg.spawn_zone_tag) {
          eligible_zones.push_back(&zone);
        }
      }
      if (eligible_zones.empty() && spawn_cfg.spawn_zone_tag.empty()) {
        for (size_t zone_i = 0; zone_i < registry.spawnZones.entities.size(); ++zone_i) {
          eligible_zones.push_back(&registry.spawnZones.components[zone_i]);
        }
      }
    }

    for (int i = 0; i < spawn_cfg.count; ++i) {
      if (cfg.is_tutorial) {
        createEnemy(map_center, ENEMY_SIZE, ENEMY_COLOR, enemy_data);
      } else if (!eligible_zones.empty()) {
        const int zone_i = i % (int)eligible_zones.size();
        const SpawnZone& zone = *eligible_zones[zone_i];
        vec2 enemy_pos = spawn_in_zone(zone, size, rng, uniform_dist);
        if (spawn_cfg.type == EnemyType::MAMA_BOAR) {
          createMamaBoar(enemy_pos, size, ENEMY_COLOR, enemy_data);
        } else {
          createEnemy(enemy_pos, size, ENEMY_COLOR, enemy_data);
        }
      } else if (spawn_cfg.type == EnemyType::MAMA_BOAR) {
        vec2 mama_boar_spawn_pos = tilemap_system.get_spawn_position(spawn_cfg.spawn_zone_tag);
        createMamaBoar(mama_boar_spawn_pos, size, ENEMY_COLOR, enemy_data);
      } else if (!spawn_cfg.spawn_zone_tag.empty()) {
        vec2 spawn_pos = tilemap_system.get_spawn_position(spawn_cfg.spawn_zone_tag);
        createEnemy(spawn_pos, size, ENEMY_COLOR, enemy_data);
      } else {
        createEnemy({140.f + spawn_counter * 30.f, 140.f}, size, ENEMY_COLOR, enemy_data);
      }
      ++spawn_counter;
    }
  }

  update_hud_text();
}

void WorldSystem::load_current_map() {
  current_map_path = level_manager.current_level().map_path;

  if (!tilemap_system.load_map(current_map_path)) {
    std::cerr << "failed to load map: " << current_map_path << std::endl;
    return;
  }

  renderer->loadTilesetTextures();
  renderer->loadPlayerTexture();
  renderer->loadEnemyTextures();
  renderer->loadLootTextures();
  renderer->loadPlayerShadowTexture();
  renderer->loadSwordTextures();

  TileMap& map = tilemap_system.mutable_map();
  const LevelConfig& cfg = level_manager.current_level();
  if (cfg.is_crossroad) {
    for (int i = 1; i < level_manager.total_levels(); ++i) {
      const LevelConfig& area = level_manager.all_levels()[i];
      const bool unlocked = level_manager.is_level_unlocked(i);
      for (auto& layer : map.layers) {
        if (layer.name == area.crossroad_fence_name) {
          layer.visible = !unlocked;
        }
      }

      if (!unlocked) {
        for (const auto& fence : map.fences) {
          if (fence.name == area.crossroad_fence_name) {
            map.collisions.push_back(fence);
          }
        }
      }
    }
  } else if (cfg.completed) {
    remove_flower_tile(map);
  }

  const auto &spawn_zones = tilemap_system.get_map().spawn_zones;
  for (const auto &zone : spawn_zones) {
    createSpawnZone(zone.name, zone.position, zone.size);
  }
}

void WorldSystem::update_player_movement() {
  if (game_state != GameState::PLAYING ||
      !registry.motions.has(player_entity)) {
    return;
  }

  Player &player = registry.players.get(player_entity);
  Motion &motion = registry.motions.get(player_entity);

  if (player.is_dying) {
    motion.velocity = {0.f, 0.f};
    return;
  }

  if (player.is_attacking) {
    return;
  }

  if (registry.knockbacks.has(player_entity)) {
    return;
  }

  // Don't override movement during dodge roll
  if (registry.dodgeRolls.has(player_entity)) {
    return;
  }

  float x_dir = (movement_keys[3] ? 1.f : 0.f) - (movement_keys[2] ? 1.f : 0.f);
  float y_dir = (movement_keys[1] ? 1.f : 0.f) - (movement_keys[0] ? 1.f : 0.f);

  vec2 dir_vec = {x_dir, y_dir};

  motion.linear_damping = PLAYER_LINEAR_DAMPING;

  if (glm::length(dir_vec) > 0.f) {
    dir_vec = glm::normalize(dir_vec);
    motion.is_receiving_input = true;

    if (!player.is_attacking && registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      
      if (abs(x_dir) > 0.01f) {
        player.facing_left = (x_dir < 0);
      }
      
      if (y_dir < 0) {
        ss.row = 1;
        ss.frame_count = 2;
      } else {
        ss.row = 0;
        ss.frame_count = 3;
      }
      
      ss.flip_x = player.facing_left;
      player.facing_row = ss.row;
    }

    float speed_mult = progression_system.get_speed_multiplier(player_entity);
    motion.velocity = dir_vec * (PLAYER_SPEED * speed_mult);
  } else {
    motion.is_receiving_input = false;

    if (!player.is_attacking && registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      ss.col = 0;
      ss.frame_count = 1;
    }
  }
}

void WorldSystem::handle_collisions() {
  if (game_state != GameState::PLAYING ||
      !registry.players.has(player_entity)) {
    registry.collisions.clear();
    return;
  }

  if (exit_transition_active) {
    registry.collisions.clear();
    return;
  }

  if (registry.motions.has(player_entity)) {
    const Motion &player_motion = registry.motions.get(player_entity);
    const vec2 player_half =
        abs(player_motion.scale * player_motion.hitbox_scale) * 0.5f;

    const LevelConfig& cfg = level_manager.current_level();
    if (cfg.is_crossroad) {
      const CollisionShape* entrance =
          tilemap_system.get_overlapping_entrance(player_motion.position, player_half);
      if (entrance) {
        const int target_level = level_manager.area_index_for_entrance(entrance->name);
        if (target_level >= 0 && level_manager.is_level_unlocked(target_level)) {
          audioSystem.playSound("enteringportal");
          save_player_progression();
          persist_game_progress();
          begin_level_transition(target_level);
          registry.collisions.clear();
          return;
        }
      }
    } else if (is_flower_picked_up &&
               tilemap_system.is_exit_overlap(player_motion.position, player_half)) {
      audioSystem.playSound("enteringportal");
      save_player_progression();
      const int current_index = level_manager.current_index();
      level_manager.mark_level_completed(current_index);
      area_runtime_state[cfg.id].completed = true;
      last_crossroad_spawn_entrance_name = cfg.crossroad_entrance_name;
      persist_game_progress();
      begin_level_transition(level_manager.crossroad_index());
      registry.collisions.clear();
      return;
    }
  }

  combat_system.handle_enemy_attacks(player_entity);

  registry.collisions.clear();
}

bool WorldSystem::is_over() const {
  return bool(glfwWindowShouldClose(window));
}

void WorldSystem::triggerHitstop(float duration_ms) {
  hitstop_timer_ms = std::max(hitstop_timer_ms, duration_ms);
}

void WorldSystem::on_key(int key, int, int action, int mod) {
  (void)mod;

  if (action == GLFW_RELEASE && key == GLFW_KEY_ESCAPE) {
    close_window();
    return;
  }

  if (key == GLFW_KEY_SPACE && action == GLFW_PRESS) {
    if (game_state == GameState::START_SCREEN) {
      level_manager.set_level(level_manager.crossroad_index());
      start_game();
    } else if (game_state == GameState::END_SCREEN) {
      show_start_screen();
    } else if (game_state == GameState::LEVEL_SELECT) {
      const auto& lvls = level_manager.all_levels();
      if (!lvls[1].completed) {
        level_manager.set_level(level_manager.crossroad_index());
      } else {
        for (int i = 1; i < (int)lvls.size(); ++i) {
          if (level_manager.is_level_unlocked(i)) {
            if (!lvls[i].completed) break;
          }
        }
        level_manager.set_level(level_manager.crossroad_index());
      }
      start_game();
      return;
    }
    // Don't return here - let SPACE fall through for roll handling during PLAYING state
  }

  if (key == GLFW_KEY_R && action == GLFW_PRESS) {
    if (game_state == GameState::PLAYING) {
      save_player_progression();
      persist_game_progress();
    }
    show_level_select();
    return;
  }

  if (key == GLFW_KEY_M && action == GLFW_PRESS) {
    if (game_state == GameState::PLAYING) {
      save_player_progression();
      persist_game_progress();
    }
    show_level_select();
    return;
  }

  if (key == GLFW_KEY_F && action == GLFW_PRESS) {
    show_fps = !show_fps;
    return;
  }

  if (key == GLFW_KEY_C && action == GLFW_PRESS) {
    if (game_state == GameState::CONTROLS) {
      if (pre_controls_state == GameState::PLAYING) {
        game_state = GameState::PLAYING;
        update_hud_text();
      } else if (pre_controls_state == GameState::LEVEL_SELECT) {
        show_level_select();
      } else if (pre_controls_state == GameState::START_SCREEN) {
        show_start_screen();
      } else {
        show_end_screen();
      }
    } else {
      pre_controls_state = game_state;
      show_controls_page();
    }
    return;
  }

  if (key == GLFW_KEY_MINUS && action == GLFW_PRESS) {
    debugging.in_debug_mode = !debugging.in_debug_mode;
    return;
  }

  if (game_state != GameState::PLAYING) {
    return;
  }

  if (key == GLFW_KEY_U && action == GLFW_PRESS) {
    show_upgrade_menu = !show_upgrade_menu;
    if (level_manager.current_level().is_tutorial && show_upgrade_menu) {
      tutorial_has_opened_skill_ui = true;
    }
    return;
  }

  if (show_upgrade_menu && key == GLFW_KEY_1 && action == GLFW_PRESS) {
    try_upgrade_stat(ProgressionSystem::PlayerStat::STRENGTH);
    return;
  }

  if (show_upgrade_menu && key == GLFW_KEY_2 && action == GLFW_PRESS) {
    try_upgrade_stat(ProgressionSystem::PlayerStat::DEFENSE);
    return;
  }

  if (show_upgrade_menu && key == GLFW_KEY_3 && action == GLFW_PRESS) {
    try_upgrade_stat(ProgressionSystem::PlayerStat::SPEED);
    return;
  }

  if (show_upgrade_menu && key == GLFW_KEY_4 && action == GLFW_PRESS) {
    try_upgrade_stat(ProgressionSystem::PlayerStat::MAX_HP);
    return;
  }

  if (key == GLFW_KEY_E && action == GLFW_PRESS) {
    if (!is_flower_picked_up) {
      try_pickup_flower();
    }
    return;
  }

  // SPACE to trigger dodge roll
  if (key == GLFW_KEY_SPACE && action == GLFW_PRESS) {
    if (registry.players.has(player_entity)) {
      Player &player = registry.players.get(player_entity);
      // Can't roll if: dying, attacking, already rolling, or on cooldown
      if (!player.is_dying && !player.is_attacking && 
          !registry.dodgeRolls.has(player_entity) &&
          !registry.dodgeRollCooldowns.has(player_entity)) {
        // Need at least one movement key held
        vec2 move_dir = {0.f, 0.f};
        if (movement_keys[0]) move_dir.y -= 1.f;  // W
        if (movement_keys[1]) move_dir.y += 1.f;  // S
        if (movement_keys[2]) move_dir.x -= 1.f;  // A
        if (movement_keys[3]) move_dir.x += 1.f;  // D
        
        float len = glm::length(move_dir);
        if (len > 0.01f) {
          move_dir /= len;
          
          DodgeRoll &roll = registry.dodgeRolls.emplace(player_entity);
          roll.direction = move_dir;
          roll.timer_ms = 0.f;
          roll.flicker_timer_ms = 0.f;
          roll.flicker_visible = true;
          
          // Set roll animation: row 2 for down/horizontal, row 3 for up
          if (registry.spriteSheets.has(player_entity)) {
            SpriteSheet &ss = registry.spriteSheets.get(player_entity);
            ss.row = (move_dir.y < 0.f) ? 3 : 2;  // Roll up or roll down
            ss.col = 0;
            ss.frame_count = (ss.row == 2) ? 4 : 3;  // Roll down has 4 frames, roll up has 3
            ss.frame_time_ms = 110.f;  // 0.11s per frame
            ss.loop = false;
            ss.is_finished = false;
            ss.flip_x = (move_dir.x < 0.f);  // Flip horizontally if rolling left
            player.facing_row = (ss.row == 3) ? 1 : 0;
            player.facing_left = ss.flip_x;
          }
          
          // Apply roll velocity (160 px/s as per spec)
          if (registry.motions.has(player_entity)) {
            Motion &pm = registry.motions.get(player_entity);
            pm.velocity = move_dir * 120.f;
            pm.linear_damping = 1.75f;  // Reduced damping for slide effect
          }
        }
      }
    }
    return;
  }

  const bool pressed = action != GLFW_RELEASE;
  if (key == GLFW_KEY_W)
    movement_keys[0] = pressed;
  else if (key == GLFW_KEY_S)
    movement_keys[1] = pressed;
  else if (key == GLFW_KEY_A)
    movement_keys[2] = pressed;
  else if (key == GLFW_KEY_D)
    movement_keys[3] = pressed;

  if (pressed && level_manager.current_level().is_tutorial &&
      (key == GLFW_KEY_W || key == GLFW_KEY_A ||
       key == GLFW_KEY_S || key == GLFW_KEY_D)) {
    tutorial_has_moved = true;
  }

  update_player_movement();
}

void WorldSystem::on_mouse_move(vec2 mouse_position) {
  int win_w, win_h;
  glfwGetWindowSize(window, &win_w, &win_h);
  mouse_pos_x = mouse_position.x * (float)VIRTUAL_W / (float)win_w;
  mouse_pos_y = mouse_position.y * (float)VIRTUAL_H / (float)win_h;
}

bool WorldSystem::is_point_in_start_button(vec2 point) const {
  const vec2 min = start_button_center - start_button_size * 0.5f;
  const vec2 max = start_button_center + start_button_size * 0.5f;
  return point.x >= min.x && point.x <= max.x && point.y >= min.y &&
         point.y <= max.y;
}

vec2 WorldSystem::mouse_to_world() {
    if (game_state != GameState::PLAYING ||
        !registry.players.has(player_entity)) {
        return {0.f, 0.f};
	}

    CameraView camera_view = renderer->getCameraView(renderer->camera_position, CAMERA_ZOOM, true);

    return {
        camera_view.left + (mouse_pos_x / (float)VIRTUAL_W) * (camera_view.right - camera_view.left),
        camera_view.top  + (mouse_pos_y / (float)VIRTUAL_H) * (camera_view.bottom - camera_view.top)
    };
}

void WorldSystem::on_mouse_button_pressed(int button, int action, int mods) {
  (void)mods;
  if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) {
    return;
  }

  if (game_state == GameState::START_SCREEN ||
      game_state == GameState::END_SCREEN) {
    if (is_point_in_start_button({mouse_pos_x, mouse_pos_y})) {
      if (game_state == GameState::START_SCREEN) {
        level_manager.set_level(level_manager.crossroad_index());
        start_game();
      } else {
        show_start_screen();
      }
    }
    return;
  }

  if (game_state == GameState::LEVEL_SELECT) {
    int idx = level_button_index_at({mouse_pos_x, mouse_pos_y});
    if (idx >= 0 && level_manager.is_level_unlocked(idx)) {
      level_manager.set_level(idx);
      start_game();
    }
    return;
  }

  if (game_state == GameState::PLAYING && registry.players.has(player_entity)) {
    Player &player = registry.players.get(player_entity);
    if (player.is_dying) return;
    // Can't attack while rolling
    if (registry.dodgeRolls.has(player_entity)) return;
    if (!player.is_attacking && registry.spriteSheets.has(player_entity)) {
      player.is_attacking = true;
      if (level_manager.current_level().is_tutorial)
        tutorial_has_attacked = true;
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      ss.total_rows = 4;
      ss.total_cols = 4;
      ss.frame_count = 3;
      ss.col = 0;
      ss.loop = false;
      ss.is_finished = false;
      ss.frame_time_ms = 60.f;
      // Stay on walk sheet - no texture swap

	  Motion& player_motion = registry.motions.get(player_entity);

      vec2 mouse_world = mouse_to_world();
      vec2 aim = mouse_world - player_motion.position;
      float len = glm::length(aim);
      if (len > 0.01f) aim /= len;

      // Determine facing direction based on attack quadrant
      // Row 0 = down-facing, Row 1 = up-facing
      // flip_x = true when attacking left
      if (aim.y >= 0) {
        ss.row = 0;  // down-facing (attacking downward)
      } else {
        ss.row = 1;
      }
      ss.flip_x = (aim.x < 0.f);
      player.facing_row = ss.row;
      player.facing_left = ss.flip_x;
      player.attack_aim_dir = aim;

      // Create sword attack component for animation phases
      SwordAttack& attack = registry.swordAttacks.emplace(player_entity);
      attack.phase = AttackPhase::WINDUP;
      attack.phase_timer_ms = 0.f;
      attack.aim_dir = aim;
      attack.hit_triggered = false;

      audioSystem.playSound("swordslash");
    }
  }
}

void WorldSystem::try_upgrade_stat(ProgressionSystem::PlayerStat stat) {
  if (game_state != GameState::PLAYING) {
    return;
  }

  std::string error;
  if (progression_system.try_upgrade_stat(player_entity, stat, error)) {
    upgrade_feedback = std::string(ProgressionSystem::stat_name(stat)) + " upgraded";
  } else {
    upgrade_feedback =
        "Cannot upgrade " + std::string(ProgressionSystem::stat_name(stat));
  }
  upgrade_feedback_ms = 1400.f;
  update_player_movement();
}

void WorldSystem::update_hud_text() const {
  if (game_state != GameState::PLAYING ||
      !registry.players.has(player_entity)) {
    return;
  }

  const Player &player = registry.players.get(player_entity);
  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  const int max_hp = progression_system.get_max_hp(player_entity);
  const float hp_bar_x = HUD_TEXT_X;
  const float hp_bar_y = HUD_TEXT_Y - 7.f;
  const float hp_bar_w = 100.f;
  const float hp_bar_h = 14.f;
  renderer->hp_bar_draw_calls.push_back(
      {hp_bar_x, hp_bar_y, hp_bar_w, hp_bar_h, player.hp, max_hp});
  const std::string hp_text =
      "HP " + std::to_string(player.hp) + "/" + std::to_string(max_hp);
  const float hp_text_scale = 0.28f;
  const float hp_text_w = renderer->getTextWidth(hp_text, hp_text_scale);
  renderer->text_draw_calls.push_back(
      {hp_text, hp_bar_x + (hp_bar_w - hp_text_w) * 0.5f, hp_bar_y + 1.5f,
       hp_text_scale, {1.f, 1.f, 0.95f}});
  renderer->text_draw_calls.push_back(
      {"Stat Points: " + std::to_string(player.unspent_points),
       hp_bar_x + hp_bar_w + 16.f, hp_bar_y + 0.5f, 0.34f, {0.85f, 1.f, 0.85f}});

  {
    std::string lvl_str = "Level: " + level_manager.current_level().display_name;
    float lvl_w = renderer->getTextWidth(lvl_str, 0.45f);
    float lvl_x = VIRTUAL_W - lvl_w - HUD_TEXT_X;
    renderer->text_draw_calls.push_back({lvl_str, lvl_x, HUD_TEXT_Y, 0.45f, HUD_TEXT_COLOR});
  }

  float status_y = HUD_TEXT_Y + 24.f;

  if (upgrade_feedback_ms > 0.f && !upgrade_feedback.empty()) {
    renderer->text_draw_calls.push_back(
        {upgrade_feedback, HUD_TEXT_X, status_y, 0.42f, {0.95f, 0.95f, 0.2f}});
    status_y += 20.f;
  }

  if (!is_flower_picked_up && pickup_system.can_pickup(player_entity)) {
    renderer->text_draw_calls.push_back({"Press E to pick flower",
                                         HUD_TEXT_X,
                                         status_y,
                                         0.45f,
                                         {0.95f, 0.9f, 0.2f}});
    status_y += 20.f;
  }

  if (level_manager.current_level().is_crossroad) {
    const std::string hint = level_manager.all_levels()[1].completed
                                 ? "Use WASD to head to any unlocked road"
                                 : "Use WASD to head west into the tutorial area";
    const float scale = 0.5f;
    const float width = renderer->getTextWidth(hint, scale);
    renderer->text_draw_calls.push_back(
        {hint, VIRTUAL_W * 0.5f - width * 0.5f, VIRTUAL_H - 76.f, scale, {1.f, 0.95f, 0.3f}});
  } else if (level_manager.current_level().is_tutorial) {
    const float tx = VIRTUAL_W * 0.5f;
    const float ty_base = VIRTUAL_H - 80.f;
    const float t_scale = 0.52f;
    const vec3 t_color_hi = {1.f, 0.95f, 0.3f};
    const vec3 t_color_dim = {0.85f, 0.85f, 0.85f};

    std::string hint;
    vec3 hint_col = t_color_hi;

    if (tutorial_welcome_ms > 0.f) {
      hint = "Welcome! Find the flower and escape!";
      float w = renderer->getTextWidth(hint, t_scale);
      renderer->text_draw_calls.push_back({hint, tx - w * 0.5f, ty_base - 20.f, t_scale, hint_col});
      std::string sub = "hints will appear here - keep playing!";
      float sw = renderer->getTextWidth(sub, 0.42f);
      renderer->text_draw_calls.push_back({sub, tx - sw * 0.5f, ty_base + 10.f, 0.42f, t_color_dim});
    } else {
      if (tutorial_display_step == 0) {
        hint = "Step 1 of 5 - Move: use WASD to walk";
      } else if (tutorial_display_step == 1) {
        hint = "Step 2 of 5 - Attack: left-click to swing your sword";
        float hw2 = renderer->getTextWidth(hint, t_scale);
        renderer->text_draw_calls.push_back({hint, tx - hw2 * 0.5f, ty_base - 18.f, t_scale, hint_col});
        std::string sub2 = "the sword swings toward wherever you click!";
        float sw2 = renderer->getTextWidth(sub2, 0.42f);
        renderer->text_draw_calls.push_back({sub2, tx - sw2 * 0.5f, ty_base + 8.f, 0.42f, t_color_dim});
        hint = "";
      } else if (tutorial_display_step == 2) {
        hint = "Step 3 of 5 - Defeat the boar to level up!";
        float hw3 = renderer->getTextWidth(hint, t_scale);
        renderer->text_draw_calls.push_back({hint, tx - hw3 * 0.5f, ty_base - 18.f, t_scale, hint_col});
        std::string sub3 = "Enemies give EXP; each new level grants stat points.";
        float sw3 = renderer->getTextWidth(sub3, 0.42f);
        renderer->text_draw_calls.push_back({sub3, tx - sw3 * 0.5f, ty_base + 8.f, 0.42f, t_color_dim});
        hint = "";
      } else if (tutorial_display_step == 3) {
        hint = "Step 4 of 5 - Press U to open the skill menu";
        float hw4 = renderer->getTextWidth(hint, t_scale);
        renderer->text_draw_calls.push_back({hint, tx - hw4 * 0.5f, ty_base - 18.f, t_scale, hint_col});
        std::string sub4 = "Spend your new stat points with keys 1-4.";
        float sw4 = renderer->getTextWidth(sub4, 0.42f);
        renderer->text_draw_calls.push_back({sub4, tx - sw4 * 0.5f, ty_base + 8.f, 0.42f, t_color_dim});
        hint = "";
      } else if (tutorial_display_step == 4) {
        hint = "Step 5 of 5 - Walk to the flower and press E";
        hint_col = {0.4f, 1.f, 0.4f};
      } else {
        hint = "Follow the arrow to find the exit!";
        hint_col = {0.4f, 0.8f, 1.f};
      }

      if (!hint.empty()) {
        float hw = renderer->getTextWidth(hint, t_scale);
        renderer->text_draw_calls.push_back({hint, tx - hw * 0.5f, ty_base, t_scale, hint_col});
      }
    }
  }

  if (level_up_banner_ms > 0.f && registry.players.has(player_entity)) {
    const std::string level_up_text = "Level up!";
    const float scale = 0.85f;
    const float text_w = renderer->getTextWidth(level_up_text, scale);
    renderer->text_draw_calls.push_back(
        {level_up_text, (VIRTUAL_W - text_w) * 0.5f, 64.f, scale, {0.2f, 1.f, 0.2f}});
  }

  if (level_manager.current_level().is_tutorial) {
    float hint_scale = 0.38f;
    float hint_w = renderer->getTextWidth("Press C for controls", hint_scale);
    float hint_x = (VIRTUAL_W - hint_w) / 2.f;
    renderer->text_draw_calls.push_back({"Press C for controls", hint_x, VIRTUAL_H - 48.f, hint_scale, {0.5f, 0.5f, 0.5f}});
  }

  if (show_fps) {
    std::string fps_str = "FPS: " + std::to_string((int)fps_display);
    float fps_w = renderer->getTextWidth(fps_str, 0.45f);
    float fps_x = VIRTUAL_W - fps_w - HUD_TEXT_X;
    renderer->text_draw_calls.push_back(
        {fps_str, fps_x, HUD_TEXT_Y + 20.f, 0.45f, {1.f, 1.f, 0.f}});
  }

  {
    CameraView view =
        renderer->getCameraView(renderer->camera_position, CAMERA_ZOOM, true);
    const float world_w = view.right - view.left;
    const float world_h = view.bottom - view.top;
    if (world_w > 0.001f && world_h > 0.001f) {
      for (Entity e : registry.damageIndicators.entities) {
        if (!registry.damageIndicators.has(e) || !registry.motions.has(e))
          continue;
        const DamageIndicator &di = registry.damageIndicators.get(e);
        const vec2 pos = registry.motions.get(e).position;

        const float sx = (pos.x - view.left) / world_w * VIRTUAL_W;
        const float sy = (pos.y - view.top) / world_h * VIRTUAL_H;
        if (sx < -40.f || sx > VIRTUAL_W + 40.f || sy < -20.f ||
            sy > VIRTUAL_H + 20.f) {
          continue;
        }

        const float life_ratio =
            (di.max_life_ms > 0.f) ? std::max(0.f, di.life_ms / di.max_life_ms)
                                   : 0.f;
        const vec3 c = di.color * (0.4f + 0.6f * life_ratio);
        std::string txt = std::to_string(di.amount);
        const float scale = 0.34f;
        float tw = renderer->getTextWidth(txt, scale);
        renderer->text_draw_calls.push_back({txt, sx - tw * 0.5f, sy, scale, c});
      }
    }
  }

  if (show_upgrade_menu) {
    const float panel_w = 620.f;
    const float panel_h = 300.f;
    const float panel_x = (VIRTUAL_W - panel_w) * 0.5f;
    const float panel_y = (VIRTUAL_H - panel_h) * 0.5f;
    renderer->ui_rect_draw_calls.push_back(
        {panel_x - 2.f, panel_y - 2.f, panel_w + 4.f, panel_h + 4.f, {0.1f, 0.1f, 0.1f}});
    renderer->ui_rect_draw_calls.push_back(
        {panel_x, panel_y, panel_w, panel_h, {1.f, 1.f, 1.f}});

    float ux = panel_x + 16.f;
    float uy = panel_y + 20.f;
    renderer->text_draw_calls.push_back(
        {"UPGRADES (Press number to upgrade that stat)", ux, uy, 0.42f,
         {0.08f, 0.08f, 0.08f}});
    uy += 34.f;

    const int max_stat_level = ProgressionSystem::get_max_stat_level();
    const int str_cost = ProgressionSystem::get_stat_upgrade_cost(player.strength_points);
    const int def_cost = ProgressionSystem::get_stat_upgrade_cost(player.defense_points);
    const int spd_cost = ProgressionSystem::get_stat_upgrade_cost(player.speed_points);
    const int hp_cost = ProgressionSystem::get_stat_upgrade_cost(player.max_hp_points);
    const auto fmt_pct = [](float value) {
      char buf[32];
      if (std::abs(value - std::round(value)) < 0.05f) {
        std::snprintf(buf, sizeof(buf), "%.0f%%", value);
      } else {
        std::snprintf(buf, sizeof(buf), "%.1f%%", value);
      }
      return std::string(buf);
    };
    const float str_now = player.strength_points * 5.f;
    const float str_next =
        std::min(player.strength_points + 1, max_stat_level) * 5.f;
    const float def_now = std::min(45.f, player.defense_points * 3.f);
    const float def_next =
        std::min(45.f, std::min(player.defense_points + 1, max_stat_level) * 3.f);
    const float spd_now = player.speed_points * 2.5f;
    const float spd_next =
        std::min(player.speed_points + 1, max_stat_level) * 2.5f;
    const float hp_now = player.max_hp_points * 6.f;
    const float hp_next = std::min(player.max_hp_points + 1, max_stat_level) * 6.f;
    const bool can_strength =
        player.strength_points < max_stat_level && player.unspent_points >= str_cost;
    const bool can_defense =
        player.defense_points < max_stat_level && player.unspent_points >= def_cost;
    const bool can_speed =
        player.speed_points < max_stat_level && player.unspent_points >= spd_cost;
    const bool can_hp =
        player.max_hp_points < max_stat_level && player.unspent_points >= hp_cost;
    renderer->text_draw_calls.push_back(
        {"[1] STRENGTH Lvl " + std::to_string(player.strength_points) + " -> " +
             std::to_string(std::min(player.strength_points + 1, max_stat_level)) +
             " (" + fmt_pct(str_now) + " -> " + fmt_pct(str_next) +
             " boost, Cost " + std::to_string(str_cost) + ")",
         ux, uy, 0.4f, can_strength ? vec3(0.1f, 0.45f, 0.1f)
                                   : vec3(0.65f, 0.1f, 0.1f)});
    uy += 28.f;
    renderer->text_draw_calls.push_back(
        {"[2] DEFENSE Lvl " + std::to_string(player.defense_points) + " -> " +
             std::to_string(std::min(player.defense_points + 1, max_stat_level)) +
             " (" + fmt_pct(def_now) + " -> " + fmt_pct(def_next) +
             " boost, Cost " + std::to_string(def_cost) + ")",
         ux, uy, 0.4f, can_defense ? vec3(0.1f, 0.45f, 0.1f)
                                   : vec3(0.65f, 0.1f, 0.1f)});
    uy += 28.f;
    renderer->text_draw_calls.push_back(
        {"[3] SPEED Lvl " + std::to_string(player.speed_points) + " -> " +
             std::to_string(std::min(player.speed_points + 1, max_stat_level)) +
             " (" + fmt_pct(spd_now) + " -> " + fmt_pct(spd_next) +
             " boost, Cost " + std::to_string(spd_cost) + ")",
         ux, uy, 0.4f, can_speed ? vec3(0.1f, 0.45f, 0.1f)
                                   : vec3(0.65f, 0.1f, 0.1f)});
    uy += 30.f;
    renderer->text_draw_calls.push_back(
        {"[4] MAX HP Lvl " + std::to_string(player.max_hp_points) + " -> " +
             std::to_string(std::min(player.max_hp_points + 1, max_stat_level)) +
             " (" + fmt_pct(hp_now) + " -> " + fmt_pct(hp_next) +
             " boost, Cost " + std::to_string(hp_cost) + ")",
         ux, uy, 0.4f, can_hp ? vec3(0.1f, 0.45f, 0.1f)
                                   : vec3(0.65f, 0.1f, 0.1f)});
    uy += 32.f;
    renderer->text_draw_calls.push_back(
        {"Available points: " + std::to_string(player.unspent_points), ux, uy,
         0.4f, {0.08f, 0.08f, 0.08f}});
    uy += 26.f;
    renderer->text_draw_calls.push_back(
        {"Press U to close", ux, uy, 0.38f, {0.2f, 0.2f, 0.2f}});
  }

  const int exp_required = ProgressionSystem::get_exp_required_for_next_level(player.level);
  const bool at_max_level = exp_required <= 0;
  const float exp_ratio = at_max_level
                              ? 1.f
                              : std::min(1.f, (float)player.exp / (float)exp_required);
  const float exp_bar_w = VIRTUAL_W - 120.f;
  const float exp_bar_h = 16.f;
  const float exp_bar_x = (VIRTUAL_W - exp_bar_w) * 0.5f;
  const float exp_bar_y = VIRTUAL_H - 28.f;
  renderer->ui_rect_draw_calls.push_back(
      {exp_bar_x - 2.f, exp_bar_y - 2.f, exp_bar_w + 4.f, exp_bar_h + 4.f, {0.12f, 0.12f, 0.12f}});
  renderer->ui_rect_draw_calls.push_back(
      {exp_bar_x, exp_bar_y, exp_bar_w, exp_bar_h, {0.15f, 0.25f, 0.15f}});
  renderer->ui_rect_draw_calls.push_back(
      {exp_bar_x, exp_bar_y, exp_bar_w * exp_ratio, exp_bar_h, {0.2f, 0.8f, 0.25f}});
  std::string exp_text = at_max_level
                             ? "EXP MAX (Lv " + std::to_string(player.level) + ")"
                             : "EXP " + std::to_string(player.exp) + "/" +
                                   std::to_string(exp_required);
  float exp_text_w = renderer->getTextWidth(exp_text, 0.36f);
  renderer->text_draw_calls.push_back(
      {exp_text, exp_bar_x + (exp_bar_w - exp_text_w) * 0.5f, exp_bar_y + 1.f, 0.36f,
       {0.95f, 1.f, 0.95f}});
}

void WorldSystem::try_pickup_flower() {
  if (is_flower_picked_up) {
    return;
  }

  if (pickup_system.try_pickup(player_entity)) {
    is_flower_picked_up = true;
    audioSystem.playSound("pickingup");
  }
}
