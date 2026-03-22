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
#include <cctype>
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
  tilemap_system.clear();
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
constexpr float PASSIVE_REGEN_DELAY_MS = 5000.f;
constexpr float PASSIVE_REGEN_TICK_MS = 1000.f;
constexpr int PASSIVE_REGEN_AMOUNT = 5;
constexpr float PLAYER_FULL_SPEED_FRAME_TIME_MS = 140.f;
constexpr float PLAYER_MIN_FRAME_TIME_MS = 90.f;
constexpr float PLAYER_MAX_FRAME_TIME_MS = 260.f;
constexpr float PLAYER_MIN_ANIM_SPEED = 4.f;
constexpr vec2 CHALLENGE_ICON_SIZE = {54.f, 54.f};
constexpr float CHALLENGE_ICON_MARGIN_RIGHT = 24.f;
constexpr float CHALLENGE_ICON_Y = 74.f;
constexpr float CHALLENGE_PANEL_WIDTH = 620.f;
constexpr float CHALLENGE_PANEL_HEIGHT = 500.f;
constexpr float CHALLENGE_LOG_PANEL_HEIGHT = 320.f;
constexpr float CHALLENGE_BUTTON_WIDTH = 110.f;
constexpr float CHALLENGE_BUTTON_HEIGHT = 28.f;
constexpr float CHALLENGE_CARD_GAP = 12.f;
constexpr float CHALLENGE_BOARD_CARD_HEIGHT = 58.f;
constexpr float CHALLENGE_LOG_CARD_HEIGHT = 64.f;
void glfw_err_cb(int error, const char *desc) {
  std::cerr << error << ": " << desc << std::endl;
}

bool point_in_rect(vec2 point, vec2 top_left, vec2 size) {
  return point.x >= top_left.x && point.x <= top_left.x + size.x &&
         point.y >= top_left.y && point.y <= top_left.y + size.y;
}

vec2 normalized_or(vec2 value, vec2 fallback = {1.f, 0.f}) {
  const float len = glm::length(value);
  if (len > 0.01f) {
    return value / len;
  }
  return fallback;
}

void apply_player_aim_pose(Player& player, SpriteSheet& ss, vec2 aim) {
  ss.row = (aim.y >= 0.f) ? 0 : 1;
  ss.flip_x = (aim.x < 0.f);
  player.facing_row = ss.row;
  player.facing_left = ss.flip_x;
  player.attack_aim_dir = aim;
}

int player_movement_frame_count_for_row(int row) {
  return row == 1 ? 2 : 3;
}

void apply_player_movement_animation(SpriteSheet& ss, float speed,
                                     float full_run_speed) {
  if (speed <= PLAYER_MIN_ANIM_SPEED || full_run_speed <= 0.01f) {
    ss.col = 0;
    ss.frame_count = 1;
    return;
  }

  ss.frame_count = player_movement_frame_count_for_row(ss.row);
  if (ss.col >= ss.frame_count) {
    ss.col = 0;
  }

  const float speed_ratio =
      std::clamp(speed / full_run_speed, 0.15f, 1.6f);
  ss.frame_time_ms =
      std::clamp(PLAYER_FULL_SPEED_FRAME_TIME_MS / speed_ratio,
                 PLAYER_MIN_FRAME_TIME_MS, PLAYER_MAX_FRAME_TIME_MS);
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

  const vec2 player_half = PLAYER_SIZE * 0.5f;
  const float spawn_padding = 4.f;

  if (shape.width >= shape.height) {
    const float dir_y = (spawn.y <= map_center.y) ? 1.f : -1.f;
    spawn.y += dir_y * (shape.height * 0.5f + player_half.y + spawn_padding);
  } else {
    const float dir_x = (spawn.x <= map_center.x) ? 1.f : -1.f;
    spawn.x += dir_x * (shape.width * 0.5f + player_half.x + spawn_padding);
  }

  const float map_w = (float)(map.width * map.tile_width);
  const float map_h = (float)(map.height * map.tile_height);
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

bool is_crossroad_map_id(const std::string& map_id) {
  return map_id == "cross_road";
}

bool is_boss_map_id(const std::string& map_id) {
  return map_id.find("boss") != std::string::npos;
}

float ease_in_out_cubic(float t) {
  t = std::clamp(t, 0.f, 1.f);
  if (t < 0.5f) {
    return 4.f * t * t * t;
  }
  const float inv = -2.f * t + 2.f;
  return 1.f - 0.5f * inv * inv * inv;
}

vec2 eased_lerp(vec2 from, vec2 to, float t) {
  return from + (to - from) * ease_in_out_cubic(t);
}

vec2 challenge_icon_top_left() {
  return {VIRTUAL_W - CHALLENGE_ICON_MARGIN_RIGHT - CHALLENGE_ICON_SIZE.x,
          CHALLENGE_ICON_Y};
}

bool is_valid_player_id_char(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_';
}

std::string normalize_player_id(std::string value) {
  std::string normalized;
  normalized.reserve(value.size());
  for (char c : value) {
    const char lowered =
        static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (is_valid_player_id_char(lowered)) {
      normalized.push_back(lowered);
    }
  }
  return normalized;
}

char player_id_char_for_key(int key, int mods) {
  if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) {
    return static_cast<char>('a' + (key - GLFW_KEY_A));
  }
  if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9) {
    return static_cast<char>('0' + (key - GLFW_KEY_0));
  }
  if (key == GLFW_KEY_MINUS) {
    return (mods & GLFW_MOD_SHIFT) ? '_' : '-';
  }
  return '\0';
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
  glfwWindowHint(GLFW_AUTO_ICONIFY, GL_FALSE);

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
  constexpr int CURSOR_SCALE = 3;
  int width = 0;
  int height = 0;
  int channels = 0;
  unsigned char *data =
      stbi_load(cursor_path.c_str(), &width, &height, &channels, 4);
  if (!data) {
    std::cerr << "failed to load cursor image: " << cursor_path << std::endl;
    return;
  }

  std::vector<unsigned char> scaled_pixels(width * height * 4 * CURSOR_SCALE *
                                           CURSOR_SCALE);
  const int scaled_width = width * CURSOR_SCALE;
  const int scaled_height = height * CURSOR_SCALE;
  for (int y = 0; y < scaled_height; ++y) {
    for (int x = 0; x < scaled_width; ++x) {
      const int src_x = x / CURSOR_SCALE;
      const int src_y = y / CURSOR_SCALE;
      const int src_index = (src_y * width + src_x) * 4;
      const int dst_index = (y * scaled_width + x) * 4;
      for (int c = 0; c < 4; ++c) {
        scaled_pixels[dst_index + c] = data[src_index + c];
      }
    }
  }

  GLFWimage image;
  image.width = scaled_width;
  image.height = scaled_height;
  image.pixels = scaled_pixels.data();

  custom_cursor = glfwCreateCursor(&image, scaled_width / 2, scaled_height / 2);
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

  const bool should_show = !exit_transition_active &&
                           registry.motions.has(player_entity) &&
                           !level_manager.current_biome().is_tutorial &&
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
    if (!registry.renderLayers.has(compass_arrow_entity)) {
      registry.renderLayers.emplace(compass_arrow_entity, RenderLayer::TOPMOST);
    }
  } else if (registry.renderLayers.has(compass_arrow_entity)) {
    registry.renderLayers.get(compass_arrow_entity) = RenderLayer::TOPMOST;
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
  // No background music asset is currently present in data/audio.
  // Re-enable this once a track is added to the project.

  audioSystem.loadSound("hit", "hit.wav");
  audioSystem.loadSound("arrow", "arrow.wav");
  audioSystem.loadSound("pigdeath", "pigDeath.wav");
  audioSystem.loadSound("playerdamage", "playerdamage.wav");
  audioSystem.loadSound("levelup", "levelUp.wav");
  audioSystem.loadSound("roll", "roll.wav");
  audioSystem.loadSound("whoosh", "whoosh.wav");
  audioSystem.loadSound("pickup", "pickingup.wav");
}

void WorldSystem::reset_player_progression() {
  challenge_system.reset();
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
  has_saved_resume_state = false;
  should_resume_saved_run = false;
  saved_resume_map_id.clear();
  saved_resume_position = {0.f, 0.f};
  area_runtime_state.clear();
  last_crossroad_spawn_entrance_name.clear();
  const int crossroad_index = level_manager.crossroad_biome_index();
  for (int i = 0; i < level_manager.total_biomes(); ++i) {
    level_manager.set_biome_completed(i, i == crossroad_index);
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
  player.hp = std::min(saved_progression.hp,
                       progression_system.get_max_hp(player_entity));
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

void WorldSystem::save_resume_state_from_current_run() {
  if ((game_state != GameState::PLAYING && game_state != GameState::PAUSED) ||
      !registry.players.has(player_entity) || !registry.motions.has(player_entity)) {
    return;
  }

  saved_resume_map_id = level_manager.current_map_id();
  saved_resume_position = registry.motions.get(player_entity).position;
  has_saved_resume_state = true;
  should_resume_saved_run = true;
}

std::string WorldSystem::current_save_path() const {
  return std::string(PROJECT_SOURCE_DIR) + "savegame.json";
}

void WorldSystem::load_game_progress() {
  known_player_ids.clear();
  pending_player_id.clear();
  login_status_message.clear();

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

  if (root.contains("players") && root["players"].is_object()) {
    for (auto it = root["players"].begin(); it != root["players"].end(); ++it) {
      known_player_ids.push_back(it.key());
    }
    std::sort(known_player_ids.begin(), known_player_ids.end());
    pending_player_id = normalize_player_id(
        root.value("active_player_id", std::string()));
  }

  if (pending_player_id.empty() && !known_player_ids.empty()) {
    pending_player_id = known_player_ids.front();
  }
}

bool WorldSystem::load_player_profile(const std::string& player_id) {
  const std::string normalized_id = normalize_player_id(player_id);
  if (normalized_id.empty()) {
    return false;
  }

  reset_player_progression();

  std::ifstream file(current_save_path());
  if (!file.is_open()) {
    current_player_id = normalized_id;
    return false;
  }

  json root;
  try {
    file >> root;
  } catch (const std::exception& e) {
    std::cerr << "failed to parse save file: " << e.what() << std::endl;
    current_player_id = normalized_id;
    return false;
  }

  json profile;
  if (root.contains("players") && root["players"].is_object()) {
    const auto it = root["players"].find(normalized_id);
    if (it == root["players"].end() || !it->is_object()) {
      current_player_id = normalized_id;
      return false;
    }
    profile = *it;
  } else {
    current_player_id = normalized_id;
    return false;
  }

  if (profile.contains("player") && profile["player"].is_object()) {
    const json& player = profile["player"];
    saved_progression.level = player.value("level", saved_progression.level);
    saved_progression.exp = player.value("exp", saved_progression.exp);
    saved_progression.unspent_points =
        player.value("unspent_points", saved_progression.unspent_points);
    saved_progression.strength_points =
        player.value("strength_points", saved_progression.strength_points);
    saved_progression.defense_points =
        player.value("defense_points", saved_progression.defense_points);
    saved_progression.speed_points =
        player.value("speed_points", saved_progression.speed_points);
    saved_progression.max_hp_points =
        player.value("max_hp_points", saved_progression.max_hp_points);
    saved_progression.hp = player.value("hp", saved_progression.hp);
    has_saved_progression = true;
  }

  bool found_tutorial_entry = false;
  if (profile.contains("levels") && profile["levels"].is_array()) {
    for (const auto& level_entry : profile["levels"]) {
      const std::string id = level_entry.value("id", "");
      const bool completed = level_entry.value("completed", false);
      area_runtime_state[id].completed = completed;
      area_runtime_state[id].boss_intro_seen =
          level_entry.value("boss_intro_seen", false);
      found_tutorial_entry = found_tutorial_entry || id == "tutorial";

      const auto& biomes = level_manager.all_biomes();
      for (int i = 0; i < (int)biomes.size(); ++i) {
        if (biomes[i].id == id) {
          level_manager.set_biome_completed(
              i, completed || biomes[i].is_crossroad);
          break;
        }
      }
    }
  }

  const int tutorial_index = level_manager.tutorial_biome_index();
  if (tutorial_index >= 0 && !found_tutorial_entry) {
    area_runtime_state["tutorial"].completed = true;
    level_manager.set_biome_completed(tutorial_index, true);
  }

  last_crossroad_spawn_entrance_name =
      profile.value("last_crossroad_spawn_entrance", std::string());

  if (profile.contains("resume") && profile["resume"].is_object()) {
    const json& resume = profile["resume"];
    saved_resume_map_id = resume.value("map_id", std::string());
    saved_resume_position = {
        resume.value("x", 0.f),
        resume.value("y", 0.f),
    };
    has_saved_resume_state = !saved_resume_map_id.empty();
    should_resume_saved_run = has_saved_resume_state;
  }

  if (profile.contains("challenges") && profile["challenges"].is_array()) {
    for (const auto& challenge_entry : profile["challenges"]) {
      ChallengeRuntimeState state;
      state.challenge_id = challenge_entry.value("id", std::string());
      state.progress = challenge_entry.value("progress", 0);
      state.timer_started = challenge_entry.value("timer_started", false);
      state.timer_remaining_ms =
          challenge_entry.value("timer_remaining_ms", 0.f);
      state.status = static_cast<ChallengeRuntimeStatus>(
          challenge_entry.value(
              "status", (int)ChallengeRuntimeStatus::AVAILABLE));
      challenge_system.restore_runtime_state(state);
    }
  }

  if (profile.contains("challenge_board") &&
      profile["challenge_board"].is_object()) {
    std::vector<std::string> board_ids;
    if (profile["challenge_board"].contains("ids") &&
        profile["challenge_board"]["ids"].is_array()) {
      for (const auto& id : profile["challenge_board"]["ids"]) {
        board_ids.push_back(id.get<std::string>());
      }
    }
    const float cooldown_remaining_ms =
        profile["challenge_board"].value("cooldown_remaining_ms", 0.f);
    challenge_system.restore_board_state(board_ids, cooldown_remaining_ms);
  }

  current_player_id = normalized_id;
  return true;
}

void WorldSystem::persist_game_progress() const {
  if (current_player_id.empty()) {
    return;
  }

  json root = json::object();
  std::ifstream in(current_save_path());
  if (in.is_open()) {
    try {
      in >> root;
    } catch (const std::exception& e) {
      std::cerr << "failed to parse save file: " << e.what() << std::endl;
      root = json::object();
    }
  }

  if (!root.contains("players") || !root["players"].is_object()) {
    root = json::object();
    root["players"] = json::object();
  }

  json profile;
  if (has_saved_progression) {
    profile["player"] = {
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

  profile["levels"] = json::array();
  for (const auto& biome : level_manager.all_biomes()) {
    const auto area_it = area_runtime_state.find(biome.id);
    profile["levels"].push_back({
        {"id", biome.id},
        {"completed", biome.completed},
        {"boss_intro_seen",
         area_it != area_runtime_state.end() &&
             area_it->second.boss_intro_seen},
    });
  }

  profile["challenges"] = json::array();
  for (const ChallengeRuntimeState& state :
       challenge_system.runtime_states_snapshot()) {
    profile["challenges"].push_back({
        {"id", state.challenge_id},
        {"progress", state.progress},
        {"timer_started", state.timer_started},
        {"timer_remaining_ms", state.timer_remaining_ms},
        {"status", (int)state.status},
    });
  }

  profile["challenge_board"] = {
      {"ids", challenge_system.board_ids_snapshot()},
      {"cooldown_remaining_ms",
       challenge_system.board_roll_cooldown_remaining_ms()},
  };
  profile["last_crossroad_spawn_entrance"] = last_crossroad_spawn_entrance_name;

  if (has_saved_resume_state) {
    profile["resume"] = {
        {"map_id", saved_resume_map_id},
        {"x", saved_resume_position.x},
        {"y", saved_resume_position.y},
    };
  }

  root["players"][current_player_id] = std::move(profile);
  root["active_player_id"] = current_player_id;

  std::ofstream out(current_save_path());
  if (!out.is_open()) {
    std::cerr << "failed to write save file: " << current_save_path() << std::endl;
    return;
  }
  out << root.dump(2);
}

int WorldSystem::get_enemy_exp_reward(const Enemy& enemy, int player_level) const {
  return ProgressionSystem::get_enemy_exp_reward(enemy, player_level);
}

void WorldSystem::on_enemy_killed(EnemyType enemy_type, bool is_boss,
                                  bool from_bow, float kill_distance_px) {
  challenge_system.on_enemy_killed(enemy_type, from_bow, kill_distance_px);

  if (level_manager.current_biome().is_tutorial && enemy_type == EnemyType::BOAR) {
    tutorial_boar_killed = true;
    try_complete_tutorial();
  }

  if (!is_boss) {
    return;
  }

  const BiomeConfig& biome = level_manager.current_biome();
  if (biome.is_tutorial || biome.is_crossroad) {
    return;
  }

  area_runtime_state[biome.id].completed = true;
  level_manager.set_biome_completed(level_manager.current_biome_index(), true);
  save_player_progression();
  persist_game_progress();

  if (all_required_bosses_defeated()) {
    pending_end_screen_mode = EndScreenMode::WIN;
    begin_level_transition(-1);
  } else {
    update_hud_text();
  }
}

bool WorldSystem::tutorial_basics_complete() const {
  return tutorial_has_moved && tutorial_has_used_sword &&
         tutorial_has_used_bow && tutorial_has_rolled;
}

bool WorldSystem::tutorial_is_complete() const {
  return tutorial_basics_complete() && tutorial_boar_killed;
}

void WorldSystem::try_complete_tutorial() {
  if (!level_manager.current_biome().is_tutorial || !tutorial_is_complete() ||
      exit_transition_active) {
    return;
  }

  const int tutorial_index = level_manager.tutorial_biome_index();
  if (tutorial_index >= 0) {
    level_manager.set_biome_completed(tutorial_index, true);
  }
  area_runtime_state["tutorial"].completed = true;
  last_crossroad_spawn_entrance_name.clear();
  save_player_progression();
  persist_game_progress();
  pending_end_screen_mode = EndScreenMode::LOSS;
  begin_level_transition(level_manager.crossroad_biome_index());
}

bool WorldSystem::all_required_bosses_defeated() const {
  for (const BiomeConfig& biome : level_manager.all_biomes()) {
    if (biome.is_crossroad || biome.is_tutorial) {
      continue;
    }
    if (!biome.completed) {
      return false;
    }
  }
  return true;
}

void WorldSystem::begin_level_transition(int target_level_index,
                                         const std::string& target_map_id,
                                         const std::string& spawn_name) {
  exit_transition_target_level = target_level_index;
  exit_transition_target_map_id = target_map_id;
  next_player_spawn_name = spawn_name;
  exit_transition_active = true;
  exit_transition_ms = 0.f;
  renderer->ui_sprite_draw_calls.clear();
}

bool WorldSystem::should_process_player_input() const {
  return game_state == GameState::PLAYING && !boss_intro.active;
}

bool WorldSystem::should_run_enemy_ai() const {
  return game_state == GameState::PLAYING && !boss_intro.active;
}

bool WorldSystem::has_camera_override() const {
  return boss_intro.active;
}

vec2 WorldSystem::camera_override_target() const {
  return boss_intro.override_camera;
}

bool WorldSystem::can_player_damage_enemy(Entity enemy_entity) const {
  return boss_intro.encounter_live || enemy_entity != boss_intro.boss_entity;
}

bool WorldSystem::should_render_enemy_hp_bar(Entity enemy_entity) const {
  return enemy_entity != boss_intro.boss_entity || boss_intro.boss_revealed;
}

Entity WorldSystem::find_boss_intro_target() const {
  for (Entity enemy_entity : registry.enemies.entities) {
    if (!registry.enemies.has(enemy_entity) || !registry.motions.has(enemy_entity) ||
        registry.deathTimers.has(enemy_entity)) {
      continue;
    }

    const Enemy& enemy = registry.enemies.get(enemy_entity);
    if (enemy.is_boss) {
      return enemy_entity;
    }
  }

  return Entity::invalid();
}

void WorldSystem::try_start_boss_intro() {
  boss_intro = BossIntroState{};
  boss_intro.encounter_live = true;

  const std::string& map_id = level_manager.current_map_id();
  const std::string& biome_id = level_manager.current_biome().id;
  if (!is_boss_map_id(map_id) || !registry.motions.has(player_entity)) {
    return;
  }

  const Entity boss_entity = find_boss_intro_target();
  if (!boss_entity.is_valid() || !registry.motions.has(boss_entity)) {
    return;
  }

  constexpr vec3 BOSS_PINK_TINT = {1.f, 0.55f, 0.78f};
  if (registry.colors.has(boss_entity)) {
    registry.colors.get(boss_entity) = BOSS_PINK_TINT;
  }
  if (registry.enemies.has(boss_entity)) {
    Enemy& boss = registry.enemies.get(boss_entity);
    boss.color = BOSS_PINK_TINT;
    boss.can_damage_player = false;
    boss.hp_bar_visible_ms = 0.f;
  }

  const bool intro_already_seen =
      area_runtime_state[map_id].boss_intro_seen ||
      area_runtime_state[biome_id].boss_intro_seen;
  if (intro_already_seen) {
    if (registry.enemies.has(boss_entity)) {
      registry.enemies.get(boss_entity).can_damage_player = true;
    }
    return;
  }

  boss_intro.active = true;
  boss_intro.encounter_live = false;
  boss_intro.boss_entity = boss_entity;
  boss_intro.phase = BossIntroState::Phase::PAN_TO_BOSS;
  boss_intro.override_camera = registry.motions.get(player_entity).position;
  boss_intro.player_camera_target = registry.motions.get(player_entity).position;
  boss_intro.boss_camera_target = registry.motions.get(boss_entity).position;
  movement_keys.fill(false);
  update_player_movement();
}

void WorldSystem::update_boss_intro(float elapsed_ms) {
  if (!boss_intro.active) {
    return;
  }

  if (!registry.motions.has(player_entity) || !registry.motions.has(boss_intro.boss_entity)) {
    boss_intro = BossIntroState{};
    boss_intro.encounter_live = true;
    return;
  }

  constexpr float PAN_TO_BOSS_DURATION_MS = 1200.f;
  constexpr float HOLD_DURATION_MS = 900.f;
  constexpr float PAN_BACK_DURATION_MS = 1650.f;
  constexpr float PLAYER_GRACE_MS = 700.f;

  boss_intro.player_camera_target = registry.motions.get(player_entity).position;
  boss_intro.boss_camera_target = registry.motions.get(boss_intro.boss_entity).position;
  boss_intro.phase_elapsed_ms += elapsed_ms;

  switch (boss_intro.phase) {
  case BossIntroState::Phase::PAN_TO_BOSS: {
    const float t =
        std::min(1.f, boss_intro.phase_elapsed_ms / PAN_TO_BOSS_DURATION_MS);
    boss_intro.override_camera =
        eased_lerp(boss_intro.player_camera_target, boss_intro.boss_camera_target, t);
    if (t >= 1.f) {
      boss_intro.phase = BossIntroState::Phase::HOLD_ON_BOSS;
      boss_intro.phase_elapsed_ms = 0.f;
      boss_intro.override_camera = boss_intro.boss_camera_target;
    }
    break;
  }
  case BossIntroState::Phase::HOLD_ON_BOSS:
    boss_intro.override_camera = boss_intro.boss_camera_target;
    if (!boss_intro.boss_revealed && boss_intro.phase_elapsed_ms >= HOLD_DURATION_MS) {
      boss_intro.boss_revealed = true;
      renderer->startScreenShake(240.f, 4.f, 24.f);
      boss_intro.phase = BossIntroState::Phase::PAN_BACK_TO_PLAYER;
      boss_intro.phase_elapsed_ms = 0.f;
    }
    break;
  case BossIntroState::Phase::PAN_BACK_TO_PLAYER: {
    const float t = std::min(1.f, boss_intro.phase_elapsed_ms / PAN_BACK_DURATION_MS);
    boss_intro.override_camera =
        eased_lerp(boss_intro.boss_camera_target, boss_intro.player_camera_target, t);
    if (t >= 1.f) {
      boss_intro.phase = BossIntroState::Phase::PLAYER_GRACE;
      boss_intro.phase_elapsed_ms = 0.f;
      boss_intro.override_camera = boss_intro.player_camera_target;
    }
    break;
  }
  case BossIntroState::Phase::PLAYER_GRACE:
    boss_intro.override_camera = boss_intro.player_camera_target;
    if (boss_intro.phase_elapsed_ms >= PLAYER_GRACE_MS) {
      if (registry.enemies.has(boss_intro.boss_entity)) {
        registry.enemies.get(boss_intro.boss_entity).can_damage_player = true;
      }
      renderer->camera_position =
          renderer->getCameraView(boss_intro.player_camera_target, CAMERA_ZOOM, true).center;
      renderer->camera_initialized = true;
      area_runtime_state[level_manager.current_map_id()].boss_intro_seen = true;
      area_runtime_state[level_manager.current_biome().id].boss_intro_seen = true;
      boss_intro.active = false;
      boss_intro.encounter_live = true;
      boss_intro.phase = BossIntroState::Phase::NONE;
    }
    break;
  case BossIntroState::Phase::NONE:
    break;
  }
}

bool WorldSystem::step(float elapsed_ms_since_last_update) {
  while (!registry.debugComponents.entities.empty())
    registry.remove_all_components_of(registry.debugComponents.entities.back());

  assert(registry.screenStates.components.size() <= 1);

  if (game_state == GameState::START_SCREEN) {
    glfwSetWindowTitle(window, "Start Screen: Click button or press ENTER");
    return true;
  }

  if (game_state == GameState::LOGIN_SCREEN) {
    glfwSetWindowTitle(window, "Player Login: Type an ID and press ENTER");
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

  if (game_state == GameState::PAUSED) {
    glfwSetWindowTitle(window, "Paused - press P to resume, ESC to exit");
    return true;
  }

  glfwSetWindowTitle(window,
                     "Playing: WASD move, mouse aims, LMB sword, RMB bow, Q quests, C controls, U upgrades");
  if (!level_manager.current_biome().is_crossroad) {
    show_challenge_board = false;
    challenge_board_scroll = 0.f;
  }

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
        level_manager.set_biome(target_level);
        if (!exit_transition_target_map_id.empty()) {
          level_manager.set_current_biome_level(exit_transition_target_map_id);
        }
        start_game();
      } else {
        show_end_screen(pending_end_screen_mode);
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

  if (level_manager.current_biome().is_tutorial && tutorial_welcome_ms > 0.f) {
    tutorial_welcome_ms -= elapsed_ms_since_last_update;
    if (tutorial_welcome_ms < 0.f) tutorial_welcome_ms = 0.f;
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
  update_boss_intro(elapsed_ms_since_last_update);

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
  update_player_movement(elapsed_ms_since_last_update);

  challenge_system.step(elapsed_ms_since_last_update);
  combat_system.step(elapsed_ms_since_last_update);
  particle_system.step(elapsed_ms_since_last_update);
  spawner_system.step(elapsed_ms_since_last_update,
                      level_manager.current_map_display_name());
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
  const int max_hp = progression_system.get_max_hp(player_entity);

  if (player.is_dying) {
    if (registry.bowAttacks.has(player_entity)) {
      registry.bowAttacks.remove(player_entity);
    }
    if (registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      if (ss.is_finished && !exit_transition_active) {
        player.exp = 0;
        player.hp = max_hp;
        player.is_dying = false;
        saved_progression.exp = 0;
        save_player_progression();
        persist_game_progress();
        last_crossroad_spawn_entrance_name.clear();
        if (level_manager.current_biome().is_tutorial) {
          begin_level_transition(level_manager.tutorial_biome_index(),
                                 std::string(),
                                 "player_spawn_entrance");
        } else {
          begin_level_transition(level_manager.crossroad_biome_index());
        }
      }
    }
    return;
  }

  if (player.hp < max_hp) {
    player.time_since_damage_ms += elapsed_ms;
    if (player.time_since_damage_ms >= PASSIVE_REGEN_DELAY_MS) {
      player.passive_regen_tick_ms += elapsed_ms;
      while (player.passive_regen_tick_ms >= PASSIVE_REGEN_TICK_MS &&
             player.hp < max_hp) {
        player.passive_regen_tick_ms -= PASSIVE_REGEN_TICK_MS;
        player.hp = std::min(max_hp, player.hp + PASSIVE_REGEN_AMOUNT);
        if (registry.motions.has(player_entity)) {
          particle_system.createRegenParticle(
              registry.motions.get(player_entity).position);
        }
      }
    }
  } else {
    player.time_since_damage_ms = PASSIVE_REGEN_DELAY_MS;
    player.passive_regen_tick_ms = 0.f;
  }

  if (registry.bowAttacks.has(player_entity)) {
    BowAttack &bow = registry.bowAttacks.get(player_entity);
    bow.timer_ms += elapsed_ms;

    if (bow.phase == BowAttackPhase::AIMING &&
        registry.motions.has(player_entity)) {
      const Motion &player_motion = registry.motions.get(player_entity);
      const vec2 mouse_world = mouse_to_world();
      bow.aim_dir = normalized_or(mouse_world - player_motion.position,
                                  player.attack_aim_dir);
    }

    if (registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      ss.total_rows = 4;
      ss.total_cols = 4;
      ss.loop = true;
      ss.is_finished = false;
      apply_player_aim_pose(player, ss, bow.aim_dir);

      if (bow.phase == BowAttackPhase::AIMING) {
        player.is_attacking = false;
      } else {
        ss.col = 1;
        ss.frame_count = 3;
        ss.frame_time_ms = 140.f;
        ss.elapsed_time_ms = 0.f;
        player.is_attacking = true;
      }
    }

    if (bow.phase == BowAttackPhase::RECOVERY) {
      if (registry.motions.has(player_entity) &&
          !registry.knockbacks.has(player_entity)) {
        registry.motions.get(player_entity).velocity = {0.f, 0.f};
      }

      if (bow.timer_ms >= BowAttack::RECOVERY_DURATION_MS) {
        registry.bowAttacks.remove(player_entity);
        player.is_attacking = false;

        if (registry.spriteSheets.has(player_entity)) {
          SpriteSheet &ss = registry.spriteSheets.get(player_entity);
          ss.total_rows = 4;
          ss.total_cols = 4;
          ss.frame_count = 3;
          ss.frame_time_ms = 140.f;
          ss.col = 0;
          ss.loop = true;
          ss.is_finished = false;
        }
        update_player_movement();
      }
    }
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
            const vec2 player_pos = registry.motions.get(player_entity).position;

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

            vec2 sword_pos = player_pos + perp * 8.5f;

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
            vec2 slice_pos = player_pos + attack.aim_dir * 3.f;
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
        if (attack.sword_entity.is_valid() && registry.motions.has(attack.sword_entity) &&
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
        if (attack.slice_entity.is_valid() && registry.motions.has(attack.slice_entity) &&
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
        if (attack.sword_entity.is_valid()) {
          registry.remove_all_components_of(attack.sword_entity);
          attack.sword_entity = Entity::invalid();
        }
        if (attack.slice_entity.is_valid()) {
          registry.remove_all_components_of(attack.slice_entity);
          attack.slice_entity = Entity::invalid();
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
  spawner_system.clear();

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
  show_challenge_log = false;
  show_challenge_board = false;
  show_controls_menu = false;
  challenge_board_scroll = 0.f;
  challenge_log_scroll = 0.f;
  upgrade_feedback.clear();
  upgrade_feedback_ms = 0.f;

  createMap({VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f},
            {(float)VIRTUAL_W, (float)VIRTUAL_H}, START_BG_COLOR);
  button_entity =
      createButton(start_button_center, start_button_size, BUTTON_COLOR);

  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  renderer->ui_sprite_draw_calls.clear();
  challenge_ui_buttons.clear();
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
  float btn_w = renderer->getTextWidth("Continue", btn_scale);
  float btn_x = start_button_center.x - btn_w / 2.f;
  float btn_y = start_button_center.y - 10.f;
  renderer->text_draw_calls.push_back(
      {"Continue", btn_x, btn_y, btn_scale, {0.1f, 0.1f, 0.1f}});

  float hint_scale = 0.45f;
  float hint_w = renderer->getTextWidth("Press ENTER to choose player", hint_scale);
  float hint_x = start_button_center.x - hint_w / 2.f;
  float hint_y = start_button_center.y + start_button_size.y / 2.f + 30.f;
  renderer->text_draw_calls.push_back(
      {"Press ENTER to choose player", hint_x, hint_y, hint_scale, {0.7f, 0.7f, 0.7f}});
}

void WorldSystem::refresh_login_screen() {
  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  renderer->ui_sprite_draw_calls.clear();
  challenge_ui_buttons.clear();

  float title_scale = 0.95f;
  float title_w = renderer->getTextWidth("Player Login", title_scale);
  renderer->text_draw_calls.push_back(
      {"Player Login", (VIRTUAL_W - title_w) * 0.5f, 120.f, title_scale,
       {1.f, 1.f, 1.f}});

  const std::string prompt = "Enter player ID";
  renderer->text_draw_calls.push_back(
      {prompt, VIRTUAL_W * 0.5f - 180.f, 220.f, 0.48f, {0.85f, 0.85f, 0.85f}});

  const std::string displayed_id =
      pending_player_id.empty() ? "_" : pending_player_id + "_";
  renderer->text_draw_calls.push_back(
      {displayed_id, VIRTUAL_W * 0.5f - 180.f, 270.f, 0.72f,
       {1.f, 0.95f, 0.55f}});

  const std::string submit_label = "Enter: Resume or Create";
  float submit_w = renderer->getTextWidth(submit_label, 0.52f);
  renderer->text_draw_calls.push_back(
      {submit_label, login_button_center.x - submit_w * 0.5f,
       login_button_center.y - 10.f, 0.52f, {0.12f, 0.12f, 0.12f}});

  if (!login_status_message.empty()) {
    float status_w = renderer->getTextWidth(login_status_message, 0.4f);
    renderer->text_draw_calls.push_back(
        {login_status_message, (VIRTUAL_W - status_w) * 0.5f, 350.f, 0.4f,
         {0.95f, 0.7f, 0.55f}});
  }

  renderer->text_draw_calls.push_back(
      {"ESC: back to title", login_button_center.x - 90.f,
       login_button_center.y + login_button_size.y * 0.5f + 28.f, 0.34f,
       {0.1f, 0.1f, 0.1f}});
}

void WorldSystem::show_login_screen() {
  clear_world_entities();
  game_state = GameState::LOGIN_SCREEN;
  movement_keys = {false, false, false, false};
  show_upgrade_menu = false;
  show_challenge_log = false;
  show_challenge_board = false;
  show_controls_menu = false;
  challenge_board_scroll = 0.f;
  challenge_log_scroll = 0.f;
  upgrade_feedback.clear();
  upgrade_feedback_ms = 0.f;

  createMap({VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f},
            {(float)VIRTUAL_W, (float)VIRTUAL_H}, START_BG_COLOR);
  button_entity =
      createButton(login_button_center, login_button_size, BUTTON_COLOR);

  Entity screen_state = renderer->get_screen_state_entity();
  if (registry.screenStates.has(screen_state)) {
    registry.screenStates.get(screen_state).darken_screen_factor = 0.f;
  }

  refresh_login_screen();
}

void WorldSystem::try_login_with_player_id() {
  pending_player_id = normalize_player_id(pending_player_id);
  if (pending_player_id.empty()) {
    login_status_message = "Player ID cannot be empty";
    refresh_login_screen();
    return;
  }

  const bool existing =
      std::find(known_player_ids.begin(), known_player_ids.end(),
                pending_player_id) != known_player_ids.end();
  load_player_profile(pending_player_id);

  if (!existing) {
    current_player_id = pending_player_id;
    if (std::find(known_player_ids.begin(), known_player_ids.end(),
                  current_player_id) == known_player_ids.end()) {
      known_player_ids.push_back(current_player_id);
      std::sort(known_player_ids.begin(), known_player_ids.end());
    }
    login_status_message = "Created new world for " + current_player_id;
  } else {
    login_status_message = "Loaded " + current_player_id;
  }

  const int tutorial_index = level_manager.tutorial_biome_index();
  const bool tutorial_incomplete =
      tutorial_index >= 0 && !level_manager.all_biomes()[tutorial_index].completed;
  if (tutorial_incomplete && !should_resume_saved_run) {
    level_manager.set_biome(tutorial_index);
  } else {
    level_manager.set_biome(level_manager.crossroad_biome_index());
  }
  start_game();
}

void WorldSystem::show_controls_page() {
  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  renderer->ui_sprite_draw_calls.clear();
  game_state = GameState::CONTROLS;
  movement_keys = {false, false, false, false};
  show_challenge_log = false;
  show_challenge_board = false;
  challenge_board_scroll = 0.f;
  challenge_log_scroll = 0.f;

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
  row("Right click", "Hold to aim bow, release to fire");
  row("SPACE",       "Roll while moving");
  row("U",           "Toggle upgrades panel");
  row("1..4",        "Upgrade STR/DEF/SPD/HP");
  row("F",           "Toggle FPS display");
  row("Q",           "Quest log in gameplay");
  row("C",           "Controls menu in gameplay");
  row("ESC",         "Quit");

  float close_scale = 0.42f;
  float close_w = renderer->getTextWidth("Press C to close", close_scale);
  float close_x = (VIRTUAL_W - close_w) / 2.f;
  renderer->text_draw_calls.push_back({"Press C to close", close_x, y + 18.f, close_scale, {0.55f, 0.55f, 0.55f}});
}

void WorldSystem::show_end_screen(WorldSystem::EndScreenMode mode) {
  clear_world_entities();
  renderer->hp_bar_draw_calls.clear();
  renderer->text_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  renderer->ui_sprite_draw_calls.clear();
  Entity screen_state = renderer->get_screen_state_entity();
  if (registry.screenStates.has(screen_state)) {
    registry.screenStates.get(screen_state).darken_screen_factor = 0.f;
  }
  game_state = GameState::END_SCREEN;
  movement_keys = {false, false, false, false};
  show_challenge_log = false;
  show_challenge_board = false;
  challenge_board_scroll = 0.f;
  challenge_log_scroll = 0.f;

  createMap({VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f},
            {(float)VIRTUAL_W, (float)VIRTUAL_H}, END_BG_COLOR);
  const std::string title = mode == EndScreenMode::WIN ? "You Win" : "Game Over";
  const float scale = 0.7f;
  const float title_w = renderer->getTextWidth(title, scale);
  renderer->text_draw_calls.push_back(
      {title, (VIRTUAL_W - title_w) * 0.5f, VIRTUAL_H * 0.45f, scale,
       {0.7f, 0.7f, 0.7f}});
}

void WorldSystem::start_game() {
  const GameState previous_state = game_state;
  clear_world_entities();
  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  renderer->ui_sprite_draw_calls.clear();
  renderer->stopScreenShake();
  game_state = GameState::PLAYING;
  play_time_ms = 0.f;
  movement_keys = {false, false, false, false};

  tutorial_has_moved = false;
  tutorial_has_used_sword = false;
  tutorial_has_used_bow = false;
  tutorial_has_rolled = false;
  tutorial_boar_killed = false;
  tutorial_welcome_ms = 2500.f;
  level_up_banner_ms = 0.f;
  level_up_particles_ms = 0.f;
  level_up_particle_emit_cooldown_ms = 0.f;
  exit_transition_active = false;
  exit_transition_ms = 0.f;
  exit_transition_target_level = -1;
  exit_transition_target_map_id.clear();
  pending_end_screen_mode = EndScreenMode::LOSS;
  show_challenge_log = false;
  show_challenge_board = false;
  challenge_board_scroll = 0.f;
  challenge_log_scroll = 0.f;
  challenge_ui_buttons.clear();

  vec2 resume_spawn_pos = {0.f, 0.f};
  if ((previous_state == GameState::START_SCREEN ||
       previous_state == GameState::LOGIN_SCREEN) &&
      should_resume_saved_run &&
      has_saved_resume_state && level_manager.set_current_map_id(saved_resume_map_id)) {
    resume_spawn_pos = saved_resume_position;
    next_player_spawn_name.clear();
    should_resume_saved_run = false;
  }

  const BiomeConfig& cfg = level_manager.current_biome();
  current_level_number = cfg.level_number;

  load_current_map();

  vec2 spawn_pos = {0.f, 0.f};
  const TileMap& active_map = tilemap_system.get_map();
  if (resume_spawn_pos.x != 0.f || resume_spawn_pos.y != 0.f) {
    spawn_pos = resume_spawn_pos;
  }
  if (!next_player_spawn_name.empty()) {
    spawn_pos = tilemap_system.get_spawn_position(next_player_spawn_name);
    next_player_spawn_name.clear();
  }
  if (spawn_pos.x == 0 && spawn_pos.y == 0 && cfg.is_tutorial) {
    spawn_pos = tilemap_system.get_spawn_position("player_spawn_entrance");
  }
  if (spawn_pos.x == 0 && spawn_pos.y == 0 &&
      cfg.is_crossroad && !last_crossroad_spawn_entrance_name.empty()) {
    spawn_pos = get_entrance_spawn_by_name(active_map, last_crossroad_spawn_entrance_name);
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
  registry.renderLayers.emplace(compass_arrow_entity, RenderLayer::TOPMOST);

  if (is_boss_map_id(level_manager.current_map_id())) {
    renderer->camera_position = spawn_pos;
    renderer->camera_initialized = true;
  }

  apply_saved_progress_to_player();
  Entity screen_state = renderer->get_screen_state_entity();
  if (registry.screenStates.has(screen_state)) {
    registry.screenStates.get(screen_state).darken_screen_factor = 0.f;
  }

  const TileMap& tmap = tilemap_system.get_map();
  const vec2 map_center = {
      (tmap.width * tmap.tile_width) * 0.5f,
      (tmap.height * tmap.tile_height) * 0.5f
  };

  spawner_system.initialize_for_map(level_manager.current_enemy_spawns(),
                                    cfg.is_tutorial,
                                    map_center,
                                    level_manager.current_map_display_name());
  try_start_boss_intro();

  update_hud_text();
}

void WorldSystem::load_current_map() {
  current_map_path = level_manager.current_map_path();

  if (!tilemap_system.load_map(current_map_path)) {
    std::cerr << "failed to load map: " << current_map_path << std::endl;
    return;
  }

  renderer->loadTilesetTextures();
  renderer->loadPlayerTexture();
  renderer->loadEnemyTextures();
  renderer->loadLootTextures();
  renderer->loadItemTextures();
  renderer->loadPlayerShadowTexture();
  renderer->loadSwordTextures();

  const auto &spawn_zones = tilemap_system.get_map().spawn_zones;
  for (const auto &zone : spawn_zones) {
    createSpawnZone(zone.name, zone.position, zone.size);
  }
}

void WorldSystem::update_player_movement(float elapsed_ms) {
  if (game_state != GameState::PLAYING ||
      !registry.motions.has(player_entity)) {
    return;
  }

  Player &player = registry.players.get(player_entity);
  Motion &motion = registry.motions.get(player_entity);
  const bool bow_aiming =
      registry.bowAttacks.has(player_entity) &&
      registry.bowAttacks.get(player_entity).phase == BowAttackPhase::AIMING;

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
  bool is_on_ice = tilemap_system.is_on_layer(motion.position, "ice");
  motion.linear_damping = is_on_ice ? ICE_LINEAR_DAMPING : PLAYER_LINEAR_DAMPING;
  const float speed_mult = progression_system.get_speed_multiplier(player_entity);
  const float full_run_speed = PLAYER_SPEED * speed_mult;
  const float surface_speed_scale =
      is_on_ice ? ICE_SPEED_MULTIPLIER : GROUND_SPEED_MULTIPLIER;
  const float speed_scale =
      bow_aiming ? BowAttack::MOVE_SPEED_MULTIPLIER : 1.f;

  if (glm::length(dir_vec) > 0.f) {
    dir_vec = glm::normalize(dir_vec);
    motion.is_receiving_input = true;

    if (!bow_aiming && !player.is_attacking && registry.spriteSheets.has(player_entity)) {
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

    const float target_speed = full_run_speed * surface_speed_scale * speed_scale;
    
    if (is_on_ice) {
      vec2 target_velocity = dir_vec * target_speed;
      motion.velocity = motion.velocity * (1.f - ICE_ACCEL_FACTOR) + target_velocity * ICE_ACCEL_FACTOR;
    } else {
      motion.velocity = dir_vec * target_speed;
    }

    if (!player.is_attacking && registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      apply_player_movement_animation(ss, glm::length(motion.velocity),
                                      full_run_speed);
    }
  } else {
    motion.is_receiving_input = false;

    if (!is_on_ice) {
      motion.velocity = {0.f, 0.f};
    }

    if (!player.is_attacking && registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      ss.col = 0;
      ss.frame_count = 1;
    }
  }
}

void WorldSystem::handle_collisions(float elapsed_ms) {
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

    const BiomeConfig& cfg = level_manager.current_biome();
    if (cfg.is_tutorial) {
      // Tutorial completion drives the transition instead of map exits.
    } else if (cfg.is_crossroad) {
      const CollisionShape* entrance =
          tilemap_system.get_overlapping_entrance(player_motion.position, player_half);
      if (entrance) {
        const int target_biome = level_manager.biome_index_for_entrance(entrance->name);
        if (target_biome >= 0 && level_manager.is_biome_unlocked(target_biome)) {
          save_player_progression();
          persist_game_progress();
          const BiomeConfig& target_cfg = level_manager.all_biomes()[target_biome];
          const std::string spawn_name =
              target_cfg.uses_biome_levels() ? "player_spawn_entrance" : std::string();
          begin_level_transition(target_biome, std::string(), spawn_name);
          registry.collisions.clear();
          return;
        }
      }
    } else {
      const MapTransition* transition =
          tilemap_system.get_overlapping_transition(player_motion.position, player_half);
      if (transition) {
        if (is_crossroad_map_id(transition->to_map_id)) {
          save_player_progression();
          last_crossroad_spawn_entrance_name = cfg.crossroad_entrance_name;
          persist_game_progress();
          begin_level_transition(level_manager.crossroad_biome_index());
          registry.collisions.clear();
          return;
        } else {
          const std::string spawn_name =
              (transition->name == "prev") ? "player_spawn_exit" : "player_spawn_entrance";
          if (level_manager.has_biome_level(transition->to_map_id)) {
            save_player_progression();
            persist_game_progress();
            begin_level_transition(level_manager.current_biome_index(),
                                   transition->to_map_id,
                                   spawn_name);
            registry.collisions.clear();
            return;
          }
        }
      } else if (tilemap_system.is_exit_overlap(player_motion.position, player_half)) {
        save_player_progression();
        last_crossroad_spawn_entrance_name = cfg.crossroad_entrance_name;
        persist_game_progress();
        begin_level_transition(level_manager.crossroad_biome_index());
        registry.collisions.clear();
        return;
      }
    }
  }

  combat_system.handle_enemy_attacks(player_entity, elapsed_ms);
  combat_system.handle_projectile_collisions(player_entity);

  registry.collisions.clear();
}

bool WorldSystem::is_over() const {
  return bool(glfwWindowShouldClose(window));
}

void WorldSystem::triggerHitstop(float duration_ms) {
  hitstop_timer_ms = std::max(hitstop_timer_ms, duration_ms);
}

void WorldSystem::on_key(int key, int, int action, int mod) {
  if (action == GLFW_RELEASE && key == GLFW_KEY_P) {
    if (game_state == GameState::PAUSED) {
      game_state = pre_pause_state;
      movement_keys.fill(false);
      update_player_movement();
      update_hud_text();
    }
  }

  if (action == GLFW_RELEASE && key == GLFW_KEY_ESCAPE) {
    if (game_state == GameState::PLAYING) {
      const bool had_overlay =
          show_upgrade_menu || show_challenge_log || show_challenge_board || show_controls_menu;
      if (had_overlay) {
        show_upgrade_menu = false;
        show_challenge_log = false;
        show_challenge_board = false;
        show_controls_menu = false;
        challenge_ui_buttons.clear();
        challenge_board_scroll = 0.f;
        challenge_log_scroll = 0.f;
        update_hud_text();
      } else {
        pre_pause_state = GameState::PLAYING;
        game_state = GameState::PAUSED;
        movement_keys.fill(false);
        update_player_movement();
        update_hud_text();
      }
    } else if (game_state == GameState::PAUSED) {
      save_player_progression();
      save_resume_state_from_current_run();
      persist_game_progress();
      close_window();
    } else if (game_state == GameState::CONTROLS) {
      if (pre_controls_state == GameState::PLAYING) {
        game_state = GameState::PLAYING;
        update_hud_text();
      } else if (pre_controls_state == GameState::LOGIN_SCREEN) {
        show_login_screen();
      } else if (pre_controls_state == GameState::END_SCREEN) {
        show_end_screen();
      } else {
        show_start_screen();
      }
    } else if (game_state == GameState::LOGIN_SCREEN) {
      show_start_screen();
    } else if (game_state == GameState::START_SCREEN) {
      close_window();
    }
    return;
  }

  if ((key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) &&
      action == GLFW_PRESS) {
    if (game_state == GameState::START_SCREEN) {
      show_login_screen();
      return;
    } else if (game_state == GameState::END_SCREEN) {
      show_start_screen();
      return;
    }
  }

  if (game_state == GameState::LOGIN_SCREEN) {
      if (action == GLFW_PRESS || action == GLFW_REPEAT) {
          if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) {
              try_login_with_player_id();
              return;
          }
          if (key == GLFW_KEY_BACKSPACE) {
              if (!pending_player_id.empty()) {
                  pending_player_id.pop_back();
                  login_status_message.clear();
                  refresh_login_screen();
              }
              return;
          }

          const char typed = player_id_char_for_key(key, mod);
          if (typed != '\0' && pending_player_id.size() < 24) {
              pending_player_id.push_back(typed);
              pending_player_id = normalize_player_id(pending_player_id);
              login_status_message.clear();
              refresh_login_screen();
          }
      }
      return;
  }

  if (key == GLFW_KEY_C && action == GLFW_PRESS) {
    if (game_state == GameState::PLAYING) {
      show_controls_menu = !show_controls_menu;
      if (show_controls_menu) {
        show_challenge_board = false;
        show_challenge_log = false;
        show_upgrade_menu = false;
      }
      update_hud_text();
    }
    else if (game_state == GameState::CONTROLS) {
        if (pre_controls_state == GameState::PLAYING) {
            game_state = GameState::PLAYING;
            update_hud_text();
        }
        else if (pre_controls_state == GameState::LOGIN_SCREEN) {
            show_login_screen();
        }
        else if (pre_controls_state == GameState::START_SCREEN) {
            show_start_screen();
        }
        else {
            show_end_screen();
        }
    }
    else {
        pre_controls_state = game_state;
        show_controls_page();
    }
    return;
  }

  if (key == GLFW_KEY_F && action == GLFW_PRESS) {
    show_fps = !show_fps;
    return;
  }

  if (key == GLFW_KEY_Q && action == GLFW_PRESS) {
    if (game_state == GameState::PLAYING) {
      show_challenge_log = !show_challenge_log;
      if (show_challenge_log) {
        show_challenge_board = false;
        show_upgrade_menu = false;
        challenge_log_scroll = 0.f;
      }
      update_hud_text();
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

  if (!should_process_player_input()) {
    return;
  }

  if (registry.knockbacks.has(player_entity)) {
    const bool pressed = action != GLFW_RELEASE;
    if (key == GLFW_KEY_W)
      movement_keys[0] = pressed;
    else if (key == GLFW_KEY_S)
      movement_keys[1] = pressed;
    else if (key == GLFW_KEY_A)
      movement_keys[2] = pressed;
    else if (key == GLFW_KEY_D)
      movement_keys[3] = pressed;
    return;
  }

    if (key == GLFW_KEY_U && action == GLFW_PRESS) {
      show_upgrade_menu = !show_upgrade_menu;
      if (show_upgrade_menu) {
        show_challenge_log = false;
        show_challenge_board = false;
        show_controls_menu = false;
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

    // SPACE to trigger dodge roll
    if (key == GLFW_KEY_SPACE && action == GLFW_PRESS) {
      if (registry.players.has(player_entity)) {
        Player &player = registry.players.get(player_entity);
        // Can't roll if: dying, attacking, already rolling, or on cooldown
        if (!player.is_dying && !player.is_attacking &&
            !registry.bowAttacks.has(player_entity) &&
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

            audioSystem.playSound("roll");
            if (level_manager.current_biome().is_tutorial) {
              tutorial_has_rolled = true;
              try_complete_tutorial();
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

  if (pressed && level_manager.current_biome().is_tutorial &&
      (key == GLFW_KEY_W || key == GLFW_KEY_A ||
       key == GLFW_KEY_S || key == GLFW_KEY_D)) {
    tutorial_has_moved = true;
    try_complete_tutorial();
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
  const vec2 screen_point = {mouse_pos_x, mouse_pos_y};

  if (game_state == GameState::START_SCREEN ||
      game_state == GameState::END_SCREEN) {
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS &&
        is_point_in_start_button(screen_point)) {
      if (game_state == GameState::START_SCREEN) {
        show_login_screen();
      } else {
        show_start_screen();
      }
    }
    return;
  }

  if (game_state == GameState::LOGIN_SCREEN) {
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
      const vec2 min = login_button_center - login_button_size * 0.5f;
      const vec2 max = login_button_center + login_button_size * 0.5f;
      if (screen_point.x >= min.x && screen_point.x <= max.x &&
          screen_point.y >= min.y && screen_point.y <= max.y) {
        try_login_with_player_id();
      }
    }
    return;
  }

  if (game_state == GameState::PLAYING && registry.players.has(player_entity)) {
    if (!should_process_player_input()) {
      return;
    }

    if (show_challenge_log || show_challenge_board) {
      if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
        handle_challenge_ui_click(screen_point);
        update_hud_text();
      }
      return;
    }

    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS &&
        level_manager.current_biome().is_crossroad &&
        point_in_rect(screen_point, challenge_icon_top_left(),
                      CHALLENGE_ICON_SIZE)) {
      show_challenge_board = true;
      show_challenge_log = false;
      show_upgrade_menu = false;
      challenge_board_scroll = 0.f;
      update_hud_text();
      return;
    }

    Player &player = registry.players.get(player_entity);
    if (player.is_dying) return;
    if (!registry.spriteSheets.has(player_entity) ||
        !registry.motions.has(player_entity)) {
      return;
    }

    if (registry.knockbacks.has(player_entity) && action == GLFW_PRESS) {
      return;
    }

    Motion& player_motion = registry.motions.get(player_entity);
    SpriteSheet &ss = registry.spriteSheets.get(player_entity);
    vec2 aim = normalized_or(mouse_to_world() - player_motion.position,
                             player.attack_aim_dir);

    if (button == GLFW_MOUSE_BUTTON_RIGHT) {
      if (action == GLFW_PRESS) {
        if (registry.dodgeRolls.has(player_entity) || player.is_attacking ||
            registry.swordAttacks.has(player_entity) ||
            registry.bowAttacks.has(player_entity)) {
          return;
        }

        BowAttack& bow = registry.bowAttacks.emplace(player_entity);
        bow.phase = BowAttackPhase::AIMING;
        bow.timer_ms = 0.f;
        bow.aim_dir = aim;

        ss.total_rows = 4;
        ss.total_cols = 4;
        ss.loop = true;
        ss.is_finished = false;
        ss.col = 0;
        ss.frame_time_ms = 140.f;
        ss.frame_count = 1;
        apply_player_aim_pose(player, ss, aim);
        player.is_attacking = false;
        update_player_movement();
        return;
      }

      if (action == GLFW_RELEASE && registry.bowAttacks.has(player_entity)) {
        BowAttack& bow = registry.bowAttacks.get(player_entity);
        if (bow.phase != BowAttackPhase::AIMING) {
          return;
        }

        bow.aim_dir = aim;
        bow.phase = BowAttackPhase::RECOVERY;
        bow.timer_ms = 0.f;
        apply_player_aim_pose(player, ss, aim);
        ss.col = 1;
        ss.elapsed_time_ms = 0.f;
        player.is_attacking = true;
        combat_system.fire_bow(player_entity, bow.aim_dir);
        if (level_manager.current_biome().is_tutorial) {
          tutorial_has_used_bow = true;
          try_complete_tutorial();
        }
        return;
      }

      return;
    }

    if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) {
      return;
    }

    // Can't attack while rolling or bow aiming/recovering
    if (registry.dodgeRolls.has(player_entity) ||
        registry.bowAttacks.has(player_entity)) {
      return;
    }
    if (!player.is_attacking) {
      player.is_attacking = true;
      if (level_manager.current_biome().is_tutorial) {
        tutorial_has_used_sword = true;
        try_complete_tutorial();
      }
      ss.total_rows = 4;
      ss.total_cols = 4;
      ss.frame_count = 3;
      ss.col = 0;
      ss.loop = false;
      ss.is_finished = false;
      ss.frame_time_ms = 60.f;
      // Stay on walk sheet - no texture swap

      // Determine facing direction based on attack quadrant
      // Row 0 = down-facing, Row 1 = up-facing
      // flip_x = true when attacking left
      apply_player_aim_pose(player, ss, aim);

      // Create sword attack component for animation phases
      SwordAttack& attack = registry.swordAttacks.emplace(player_entity);
      attack.phase = AttackPhase::WINDUP;
      attack.phase_timer_ms = 0.f;
      attack.aim_dir = aim;
      attack.hit_triggered = false;

      audioSystem.playSound("whoosh");
    }
  }
}

void WorldSystem::handle_challenge_ui_click(vec2 point) {
  for (const ChallengeButtonHitbox& button : challenge_ui_buttons) {
    if (!point_in_rect(point, button.top_left, button.size)) {
      continue;
    }

    std::string error;
    if (button.action == ChallengeButtonHitbox::Action::ROLL) {
      const int player_level =
          registry.players.has(player_entity)
              ? registry.players.get(player_entity).level
              : 1;
      if (challenge_system.roll_board(player_level, error)) {
        upgrade_feedback = "Quest board rerolled";
        upgrade_feedback_ms = 1400.f;
        challenge_ui_buttons.clear();
        update_hud_text();
      } else {
        upgrade_feedback = error;
        upgrade_feedback_ms = 1400.f;
      }
      return;
    }

    if (button.action == ChallengeButtonHitbox::Action::ACCEPT) {
      if (challenge_system.accept_challenge(button.challenge_id, error)) {
        upgrade_feedback = "Quest accepted";
        upgrade_feedback_ms = 1400.f;
        challenge_ui_buttons.clear();
        update_hud_text();
      } else {
        upgrade_feedback = error;
        upgrade_feedback_ms = 1400.f;
      }
      return;
    }

    if (button.action == ChallengeButtonHitbox::Action::CANCEL) {
      if (challenge_system.cancel_challenge(button.challenge_id, error)) {
        upgrade_feedback = "Quest canceled";
        upgrade_feedback_ms = 1400.f;
        challenge_ui_buttons.clear();
        update_hud_text();
      } else {
        upgrade_feedback = error;
        upgrade_feedback_ms = 1400.f;
      }
      return;
    }

    int exp_reward = 0;
    if (challenge_system.complete_challenge(button.challenge_id, exp_reward, error)) {
      ProgressionSystem::grant_exp(player_entity, exp_reward);
      upgrade_feedback = "Quest complete: +" + std::to_string(exp_reward) + " EXP";
      upgrade_feedback_ms = 1800.f;
      challenge_ui_buttons.clear();
      update_hud_text();
    } else {
      upgrade_feedback = error;
      upgrade_feedback_ms = 1400.f;
    }
    return;
  }

  if (show_challenge_board || show_challenge_log) {
    const vec2 panel_size = {CHALLENGE_PANEL_WIDTH,
                             show_challenge_board ? CHALLENGE_PANEL_HEIGHT
                                                  : CHALLENGE_LOG_PANEL_HEIGHT};
    const vec2 panel_pos = {(VIRTUAL_W - panel_size.x) * 0.5f,
                            (VIRTUAL_H - panel_size.y) * 0.5f};
    if (!point_in_rect(point, panel_pos, panel_size)) {
      show_challenge_board = false;
      show_challenge_log = false;
    }
  }
}

void WorldSystem::draw_challenge_board_ui() const {
  const float panel_w = CHALLENGE_PANEL_WIDTH;
  const float panel_h = CHALLENGE_PANEL_HEIGHT;
  const float panel_x = (VIRTUAL_W - panel_w) * 0.5f;
  const float panel_y = (VIRTUAL_H - panel_h) * 0.5f;
  const float pad = 18.f;
  const float viewport_x = panel_x + pad;
  const float viewport_y = panel_y + 104.f;
  const float viewport_w = panel_w - pad * 2.f;
  const float viewport_h = 168.f;

  renderer->ui_rect_draw_calls.push_back(
      {panel_x - 3.f, panel_y - 3.f, panel_w + 6.f, panel_h + 6.f,
       {0.08f, 0.08f, 0.08f}});
  renderer->ui_rect_draw_calls.push_back(
      {panel_x, panel_y, panel_w, panel_h, {0.97f, 0.95f, 0.82f}});
  renderer->text_draw_calls.push_back(
      {"AVAILABLE QUESTS", panel_x + pad, panel_y + 18.f, 0.5f,
       {0.18f, 0.14f, 0.06f}});
  renderer->text_draw_calls.push_back(
      {"Click a quest to accept it. Max 3 active.", panel_x + pad,
       panel_y + 46.f, 0.34f, {0.35f, 0.28f, 0.12f}});
  const bool can_roll = challenge_system.can_roll_board();
  const vec2 roll_button_pos = {panel_x + panel_w - pad - 86.f, panel_y + 16.f};
  renderer->ui_rect_draw_calls.push_back(
      {roll_button_pos.x, roll_button_pos.y, 86.f, 28.f,
       can_roll ? vec3(0.32f, 0.48f, 0.8f) : vec3(0.4f, 0.4f, 0.48f)});
  renderer->text_draw_calls.push_back(
      {"Roll", roll_button_pos.x + 22.f, roll_button_pos.y + 6.f, 0.34f,
       {0.96f, 0.97f, 1.f}});
  if (can_roll) {
    challenge_ui_buttons.push_back({ChallengeButtonHitbox::Action::ROLL, "",
                                    roll_button_pos, {86.f, 28.f}});
  }
  char cooldown_buf[48];
  std::snprintf(cooldown_buf, sizeof(cooldown_buf), "Next roll: %.0fs",
                challenge_system.board_roll_cooldown_remaining_ms() / 1000.f);
  renderer->text_draw_calls.push_back(
      {can_roll ? "Ready" : std::string(cooldown_buf),
       roll_button_pos.x - (can_roll ? 44.f : 92.f), roll_button_pos.y + 6.f,
       0.3f, {0.35f, 0.28f, 0.12f}});

  const auto available = challenge_system.board_challenges();

  renderer->ui_rect_draw_calls.push_back(
      {viewport_x, viewport_y, viewport_w, viewport_h, {0.88f, 0.85f, 0.72f}});

  if (!challenge_system.can_accept_more()) {
    renderer->text_draw_calls.push_back(
        {"Quest limit reached. Finish one from the Q menu first.",
         panel_x + pad, panel_y + 74.f, 0.34f, {0.6f, 0.18f, 0.12f}});
  }

  float card_y = viewport_y;
  if (available.empty()) {
    renderer->text_draw_calls.push_back(
        {"No new quests are available here right now.", panel_x + pad, viewport_y + 12.f,
         0.4f, {0.25f, 0.22f, 0.18f}});
  }

  for (const ChallengeDefinition* challenge : available) {
    const float card_h = CHALLENGE_BOARD_CARD_HEIGHT;
    renderer->ui_rect_draw_calls.push_back(
        {viewport_x, card_y, viewport_w, card_h,
         {0.9f, 0.87f, 0.72f}});
    renderer->text_draw_calls.push_back(
        {challenge->title, viewport_x + 10.f, card_y + 8.f, 0.4f,
         {0.12f, 0.1f, 0.08f}});
    renderer->text_draw_calls.push_back(
        {challenge->description, viewport_x + 10.f, card_y + 28.f, 0.31f,
         {0.24f, 0.2f, 0.14f}});
    renderer->text_draw_calls.push_back(
        {challenge_system.reward_text(*challenge), viewport_x + 10.f,
         card_y + 44.f, 0.3f, {0.15f, 0.4f, 0.12f}});

    const bool can_accept = challenge_system.can_accept_more();
    const vec2 button_pos = {viewport_x + viewport_w - CHALLENGE_BUTTON_WIDTH,
                             card_y + 15.f};
    renderer->ui_rect_draw_calls.push_back(
        {button_pos.x, button_pos.y, CHALLENGE_BUTTON_WIDTH, CHALLENGE_BUTTON_HEIGHT,
         can_accept ? vec3(0.2f, 0.55f, 0.2f) : vec3(0.45f, 0.35f, 0.35f)});
    const std::string label = can_accept ? "Accept" : "At Limit";
    renderer->text_draw_calls.push_back(
        {label, button_pos.x + 22.f, button_pos.y + 6.f, 0.34f,
         {0.98f, 0.98f, 0.94f}});
    if (can_accept) {
      challenge_ui_buttons.push_back({ChallengeButtonHitbox::Action::ACCEPT,
                                      challenge->id, button_pos,
                                      {CHALLENGE_BUTTON_WIDTH,
                                       CHALLENGE_BUTTON_HEIGHT}});
    }

    card_y += card_h + CHALLENGE_CARD_GAP;
  }
}

void WorldSystem::draw_challenge_log_ui() const {
  const float panel_w = CHALLENGE_PANEL_WIDTH;
  const float panel_h = CHALLENGE_LOG_PANEL_HEIGHT;
  const float panel_x = (VIRTUAL_W - panel_w) * 0.5f;
  const float panel_y = (VIRTUAL_H - panel_h) * 0.5f;
  const float pad = 18.f;
  const float viewport_x = panel_x + pad;
  const float viewport_y = panel_y + 82.f;
  const float viewport_w = panel_w - pad * 2.f;
  const float viewport_h = 166.f;

  renderer->ui_rect_draw_calls.push_back(
      {panel_x - 3.f, panel_y - 3.f, panel_w + 6.f, panel_h + 6.f,
       {0.06f, 0.08f, 0.1f}});
  renderer->ui_rect_draw_calls.push_back(
      {panel_x, panel_y, panel_w, panel_h, {0.84f, 0.9f, 0.95f}});
  renderer->text_draw_calls.push_back(
      {"QUEST LOG", panel_x + pad, panel_y + 18.f, 0.5f,
       {0.09f, 0.14f, 0.18f}});
  renderer->text_draw_calls.push_back(
      {"Press Q or ESC to close. Completed entries stay here until you turn them in.",
       panel_x + pad, panel_y + 46.f, 0.31f, {0.24f, 0.3f, 0.35f}});

  const auto active = challenge_system.active_challenges();

  renderer->ui_rect_draw_calls.push_back(
      {viewport_x, viewport_y, viewport_w, viewport_h, {0.72f, 0.81f, 0.87f}});

  float card_y = viewport_y;
  if (active.empty()) {
    renderer->text_draw_calls.push_back(
        {"No accepted quests yet. Visit the crossroad lightbulb to pick some up.",
         panel_x + pad, viewport_y + 12.f, 0.36f, {0.2f, 0.24f, 0.28f}});
  }

  for (const ChallengeRuntimeState* state : active) {
    const ChallengeDefinition* definition =
        challenge_system.find_definition(state->challenge_id);
    if (!definition) {
      continue;
    }

    const float card_h = CHALLENGE_LOG_CARD_HEIGHT;
    renderer->ui_rect_draw_calls.push_back(
        {viewport_x, card_y, viewport_w, card_h,
         state->status == ChallengeRuntimeStatus::READY_TO_TURN_IN
             ? vec3(0.8f, 0.92f, 0.8f)
             : vec3(0.75f, 0.84f, 0.9f)});
    renderer->text_draw_calls.push_back(
        {definition->title, viewport_x + 10.f, card_y + 8.f, 0.39f,
         {0.08f, 0.12f, 0.16f}});
    renderer->text_draw_calls.push_back(
        {challenge_system.progress_text(*state), viewport_x + 10.f,
         card_y + 28.f, 0.31f, {0.16f, 0.21f, 0.25f}});
    renderer->text_draw_calls.push_back(
        {challenge_system.reward_text(*definition), viewport_x + 10.f,
         card_y + 46.f, 0.3f, {0.12f, 0.4f, 0.16f}});

    const vec2 cancel_button_pos = {viewport_x + viewport_w - 92.f, card_y + 18.f};
    renderer->ui_rect_draw_calls.push_back(
        {cancel_button_pos.x, cancel_button_pos.y, 82.f, CHALLENGE_BUTTON_HEIGHT,
         {0.65f, 0.24f, 0.22f}});
    renderer->text_draw_calls.push_back(
        {"Cancel", cancel_button_pos.x + 13.f, cancel_button_pos.y + 6.f, 0.32f,
         {0.98f, 0.97f, 0.95f}});
    challenge_ui_buttons.push_back({ChallengeButtonHitbox::Action::CANCEL,
                                    definition->id, cancel_button_pos,
                                    {82.f, CHALLENGE_BUTTON_HEIGHT}});

    if (state->status == ChallengeRuntimeStatus::READY_TO_TURN_IN) {
      const vec2 button_pos = {viewport_x + viewport_w - 182.f, card_y + 18.f};
      renderer->ui_rect_draw_calls.push_back(
          {button_pos.x, button_pos.y, 82.f,
           CHALLENGE_BUTTON_HEIGHT, {0.18f, 0.56f, 0.2f}});
      renderer->text_draw_calls.push_back(
          {"Complete", button_pos.x + 7.f, button_pos.y + 6.f, 0.3f,
           {0.98f, 0.98f, 0.94f}});
      challenge_ui_buttons.push_back({ChallengeButtonHitbox::Action::COMPLETE,
                                      definition->id, button_pos,
                                      {82.f,
                                       CHALLENGE_BUTTON_HEIGHT}});
    }

    card_y += card_h + CHALLENGE_CARD_GAP;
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
  if ((game_state != GameState::PLAYING && game_state != GameState::PAUSED) ||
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
    std::string lvl_str = "Level: " + level_manager.current_map_display_name();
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

  if (level_manager.current_biome().is_crossroad) {
    const std::string hint = "Pick up quests here to get stronger.";
    const float scale = 0.46f;
    const float width = renderer->getTextWidth(hint, scale);
    renderer->text_draw_calls.push_back(
        {hint, VIRTUAL_W * 0.5f - width * 0.5f, VIRTUAL_H - 92.f, scale,
         {1.f, 0.95f, 0.3f}});
    const std::string sub = "Each area has a boss. Beat every boss to win.";
    const float sub_scale = 0.42f;
    const float sub_width = renderer->getTextWidth(sub, sub_scale);
    renderer->text_draw_calls.push_back(
        {sub, VIRTUAL_W * 0.5f - sub_width * 0.5f, VIRTUAL_H - 66.f, sub_scale,
         {0.92f, 0.92f, 0.92f}});
    const std::string routes = "Top: Forest (recommended first)   Left: Winter   Right: Cave";
    const float routes_scale = 0.34f;
    const float routes_width = renderer->getTextWidth(routes, routes_scale);
    renderer->text_draw_calls.push_back(
        {routes, VIRTUAL_W * 0.5f - routes_width * 0.5f, VIRTUAL_H - 44.f,
         routes_scale, {0.8f, 0.9f, 0.95f}});

    const vec2 icon_pos = challenge_icon_top_left();
    renderer->ui_sprite_draw_calls.push_back({icon_pos.x, icon_pos.y,
                                              CHALLENGE_ICON_SIZE.x,
                                              CHALLENGE_ICON_SIZE.y,
                                              TEXTURE_ASSET_ID::LIGHTBULB,
                                              {1.f, 1.f, 1.f}});
    renderer->text_draw_calls.push_back(
        {"Quests", icon_pos.x + 4.f, icon_pos.y + CHALLENGE_ICON_SIZE.y + 4.f, 0.28f,
         {1.f, 0.95f, 0.5f}});
  } else if (level_manager.current_biome().is_tutorial) {
    const float tx = VIRTUAL_W * 0.5f;
    const float ty_base = VIRTUAL_H - 80.f;
    const float t_scale = 0.52f;
    const vec3 t_color_hi = {1.f, 0.95f, 0.3f};
    const vec3 t_color_dim = {0.85f, 0.85f, 0.85f};

    std::string hint;
    std::string sub;
    vec3 hint_col = t_color_hi;
    if (tutorial_welcome_ms > 0.f) {
      hint = "Welcome to the tutorial!";
      sub = "Learn the basics, then defeat the boar.";
    } else if (!tutorial_has_moved) {
      hint = "Step 1 of 5 - Move with WASD";
      sub = "Walk around a little to continue.";
    } else if (!tutorial_has_used_sword) {
      hint = "Step 2 of 5 - Left click to swing your sword";
      sub = "Your sword swings toward the cursor.";
    } else if (!tutorial_has_used_bow) {
      hint = "Step 3 of 5 - Hold right click to aim, release to fire";
      sub = "Aim with the mouse, then let the arrow fly.";
    } else if (!tutorial_has_rolled) {
      hint = "Step 4 of 5 - Press SPACE while moving to roll";
      sub = "Rolling helps you dodge danger.";
    } else if (!tutorial_boar_killed) {
      hint = "Step 5 of 5 - Defeat the boar to finish the tutorial";
      sub = "Quests at the crossroads help you get stronger.";
    } else {
      hint = "Tutorial complete - heading to the crossroads...";
      sub = "Get stronger with quests, then defeat every area boss.";
      hint_col = {0.4f, 1.f, 0.4f};
    }

    const float hint_w = renderer->getTextWidth(hint, t_scale);
    renderer->text_draw_calls.push_back(
        {hint, tx - hint_w * 0.5f, ty_base - 18.f, t_scale, hint_col});
    const float sub_w = renderer->getTextWidth(sub, 0.42f);
    renderer->text_draw_calls.push_back(
        {sub, tx - sub_w * 0.5f, ty_base + 8.f, 0.42f, t_color_dim});
  }

  if (!level_manager.current_biome().is_tutorial) {
    float tracker_y = std::max(status_y, HUD_TEXT_Y + 52.f);
    renderer->text_draw_calls.push_back(
        {"Bosses:", HUD_TEXT_X, tracker_y, 0.34f, {0.95f, 0.9f, 0.75f}});
    tracker_y += 18.f;
    for (const BiomeConfig& biome : level_manager.all_biomes()) {
      if (biome.is_crossroad || biome.is_tutorial) {
        continue;
      }
      const std::string line =
          std::string(biome.completed ? "[x] " : "[ ] ") + biome.display_name;
      renderer->text_draw_calls.push_back(
          {line, HUD_TEXT_X, tracker_y, 0.3f,
           biome.completed ? vec3(0.72f, 1.f, 0.72f)
                           : vec3(0.86f, 0.86f, 0.86f)});
      tracker_y += 16.f;
    }
  }

  if (level_up_banner_ms > 0.f && registry.players.has(player_entity)) {
    const std::string level_up_text = "Level up!";
    const float scale = 0.85f;
    const float text_w = renderer->getTextWidth(level_up_text, scale);
    renderer->text_draw_calls.push_back(
        {level_up_text, (VIRTUAL_W - text_w) * 0.5f, 64.f, scale, {0.2f, 1.f, 0.2f}});
  }

  if (show_fps) {
    std::string fps_str = "FPS: " + std::to_string((int)fps_display);
    float fps_w = renderer->getTextWidth(fps_str, 0.45f);
    float fps_x = VIRTUAL_W - fps_w - HUD_TEXT_X;
    renderer->text_draw_calls.push_back(
        {fps_str, fps_x, HUD_TEXT_Y + 20.f, 0.45f, {1.f, 1.f, 0.f}});
  }

  if (game_state == GameState::PAUSED) {
    const std::string paused_text = "Paused";
    const float paused_scale = 0.9f;
    const float paused_w = renderer->getTextWidth(paused_text, paused_scale);
    renderer->text_draw_calls.push_back(
        {paused_text, (VIRTUAL_W - paused_w) * 0.5f, VIRTUAL_H * 0.38f,
         paused_scale, {0.1f, 0.1f, 0.1f}});

    const std::string resume_text = "Press P to resume";
    const float resume_scale = 0.45f;
    const float resume_w = renderer->getTextWidth(resume_text, resume_scale);
    renderer->text_draw_calls.push_back(
        {resume_text, (VIRTUAL_W - resume_w) * 0.5f, VIRTUAL_H * 0.48f,
         resume_scale, {0.1f, 0.1f, 0.1f}});

    const std::string exit_text = "Press ESC to exit the game";
    const float exit_scale = 0.45f;
    const float exit_w = renderer->getTextWidth(exit_text, exit_scale);
    renderer->text_draw_calls.push_back(
        {exit_text, (VIRTUAL_W - exit_w) * 0.5f, VIRTUAL_H * 0.54f,
         exit_scale, {0.1f, 0.1f, 0.1f}});
  }

  {
    const auto active = challenge_system.active_challenges();
    if (!active.empty() && !level_manager.current_biome().is_crossroad &&
        !show_challenge_board && !show_challenge_log) {
      const float row_h = 18.f;
      const float right_margin = 35.f;
      const float header_scale = 0.31f;
      const float line_scale = 0.27f;
      const float panel_y = show_fps ? (HUD_TEXT_Y + 56.f) : (HUD_TEXT_Y + 32.f);
      const std::string header = "Quests:";
      float block_left = VIRTUAL_W - right_margin -
                         renderer->getTextWidth(header, header_scale);

      for (const ChallengeRuntimeState* state : active) {
        const ChallengeDefinition* definition =
            challenge_system.find_definition(state->challenge_id);
        if (!definition) {
          continue;
        }

        std::string line = challenge_system.progress_text(*state);
        if (line.size() > 30) {
          line = line.substr(0, 29) + ".";
        }
        block_left = std::min(
            block_left,
            VIRTUAL_W - right_margin - renderer->getTextWidth(line, line_scale));
      }
      renderer->text_draw_calls.push_back(
          {header, block_left, panel_y, header_scale, {0.92f, 0.92f, 0.92f}});

      float row_y = panel_y + 18.f;
      for (const ChallengeRuntimeState* state : active) {
        const ChallengeDefinition* definition =
            challenge_system.find_definition(state->challenge_id);
        if (!definition) {
          continue;
        }

        std::string line = challenge_system.progress_text(*state);
        if (line.size() > 30) {
          line = line.substr(0, 29) + ".";
        }
        renderer->text_draw_calls.push_back(
            {line, block_left, row_y, line_scale,
             state->status != ChallengeRuntimeStatus::ACTIVE
                 ? vec3(0.72f, 1.f, 0.72f)
                 : vec3(0.76f, 0.76f, 0.76f)});

        row_y += row_h;
      }
    }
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
    const float def_now = std::min(45.f, player.defense_points * 4.f);
    const float def_next =
        std::min(45.f, std::min(player.defense_points + 1, max_stat_level) * 4.f);
    const float spd_now = player.speed_points * 2.5f;
    const float spd_next =
        std::min(player.speed_points + 1, max_stat_level) * 2.5f;
    const float hp_now = player.max_hp_points * 8.f;
    const float hp_next = std::min(player.max_hp_points + 1, max_stat_level) * 8.f;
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
                             ? "EXP MAX"
                             : "EXP " + std::to_string(player.exp) + "/" +
                                   std::to_string(exp_required);
  float exp_text_w = renderer->getTextWidth(exp_text, 0.36f);
  renderer->text_draw_calls.push_back(
      {exp_text, exp_bar_x + (exp_bar_w - exp_text_w) * 0.5f, exp_bar_y + 1.f, 0.36f,
       {0.95f, 1.f, 0.95f}});
  const std::string level_text = "Lv " + std::to_string(player.level);
  renderer->text_draw_calls.push_back(
      {level_text, exp_bar_x + exp_bar_w + 10.f, exp_bar_y + 1.f, 0.36f,
       {0.95f, 1.f, 0.95f}});

  if (show_challenge_board) {
    draw_challenge_board_ui();
  } else if (show_challenge_log) {
    draw_challenge_log_ui();
  } else if (show_controls_menu) {
    draw_controls_menu_ui();
  }
}

void WorldSystem::draw_controls_menu_ui() const {
  const float panel_w = 500.f;
  const float panel_h = 440.f;
  const float panel_x = (VIRTUAL_W - panel_w) * 0.5f;
  const float panel_y = (VIRTUAL_H - panel_h) * 0.5f;
  const float pad = 24.f;

  renderer->ui_rect_draw_calls.push_back(
      {panel_x - 3.f, panel_y - 3.f, panel_w + 6.f, panel_h + 6.f,
       {0.06f, 0.08f, 0.1f}});
  renderer->ui_rect_draw_calls.push_back(
      {panel_x, panel_y, panel_w, panel_h, {0.84f, 0.9f, 0.95f}});
  renderer->text_draw_calls.push_back(
      {"CONTROLS", panel_x + pad, panel_y + 24.f, 0.6f, {0.09f, 0.14f, 0.18f}});

  const float key_x = panel_x + pad;
  const float val_x = panel_x + panel_w * 0.45f;
  const float row_h = 32.f;
  float y = panel_y + 70.f;
  const float s = 0.42f;
  const vec3 key_col = {0.15f, 0.35f, 0.55f};
  const vec3 val_col = {0.1f, 0.15f, 0.2f};

  auto row = [&](const std::string &k, const std::string &v) {
    renderer->text_draw_calls.push_back({k, key_x, y, s, key_col});
    renderer->text_draw_calls.push_back({v, val_x, y, s, val_col});
    y += row_h;
  };

  row("WASD", "Move");
  row("L-Click", "Sword Attack");
  row("R-Click", "Bow (Hold to Aim)");
  row("SPACE", "Roll / Dodge");
  row("U", "Upgrade Menu");
  row("1-4", "Quick Upgrade");
  row("Q", "Quest Log");
  row("C", "Toggle Controls");
  row("F", "Toggle FPS");
  row("P / ESC", "Pause / Back");

  renderer->text_draw_calls.push_back(
      {"Press C or ESC to close", panel_x + pad, panel_y + panel_h - 34.f, 0.35f,
       {0.4f, 0.45f, 0.5f}});
}
