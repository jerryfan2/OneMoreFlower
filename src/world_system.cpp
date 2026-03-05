#include "world_system.hpp"

#include "GLFW/glfw3.h"
#include "audio_system.hpp"
#include "tilemap_system.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include "world_init.hpp"
#include "particle_system.hpp"

#include <cassert>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>

WorldSystem::WorldSystem() {
  rng = std::default_random_engine(std::random_device()());
}

WorldSystem::~WorldSystem() {
  registry.clear_all_components();
  if (window != nullptr) {
    glfwDestroyWindow(window);
  }
  audioSystem.cleanup();
}

namespace {
void glfw_err_cb(int error, const char *desc) {
  std::cerr << error << ": " << desc << std::endl;
}

bool is_zero_vec2(const vec2 &v) { return v.x == 0.f && v.y == 0.f; }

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

} // namespace

void WorldSystem::close_window() {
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
  glfwWindowHint(GLFW_RESIZABLE, GL_FALSE);
  glfwWindowHint(GLFW_SCALE_TO_MONITOR, GL_FALSE);

  window = glfwCreateWindow(WINDOW_WIDTH_PX, WINDOW_HEIGHT_PX,
                            "One More Flower", nullptr, nullptr);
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

  return window;
}

void WorldSystem::init(RenderSystem *renderer_arg) {
  renderer = renderer_arg;
  debugging.in_debug_mode = false;

  level_manager.init();
  init_sounds();

  show_start_screen();
}

void WorldSystem::init_sounds() {
  audioSystem.loadMusic("background_music", "Debussy. Preludios. Libro I. Preludio nº 12 Minstrels [HX065QRAtPM].wav");
  audioSystem.playMusic("background_music", -1);

  audioSystem.loadSound("swordslash", "swordslash.wav");
  audioSystem.loadSound("pigsqueal", "pigsqueal.wav");
  audioSystem.loadSound("playerdamage", "playerdamage.wav");
  audioSystem.loadSound("pickingup", "pickingup.wav");
  audioSystem.loadSound("enteringportal", "enteringportal.wav");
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
                     "Playing: WASD move, mouse aims, survive for 30 seconds");

  play_time_ms += elapsed_ms_since_last_update;

  if (level_manager.current_level().is_tutorial && tutorial_welcome_ms > 0.f) {
    tutorial_welcome_ms -= elapsed_ms_since_last_update;
    if (tutorial_welcome_ms < 0.f) tutorial_welcome_ms = 0.f;
  }

  if (level_manager.current_level().is_tutorial && tutorial_welcome_ms <= 0.f) {
    bool enemies_alive = !registry.enemies.entities.empty();
    bool loot_on_ground = !registry.lootDrops.entities.empty();
    int natural_step;
    if (!tutorial_has_moved) natural_step = 0;
    else if (!tutorial_has_attacked) natural_step = 1;
    else if (enemies_alive) natural_step = 2;
    else if (loot_on_ground) natural_step = 3;
    else if (!is_flower_picked_up) natural_step = 4;
    else natural_step = 5;

    if (natural_step > tutorial_display_step) {
      const float min_hold = (tutorial_display_step == 1) ? 3500.f : 2500.f;
      if (tutorial_step_shown_ms >= min_hold) {
        tutorial_display_step++;
        tutorial_step_shown_ms = 0.f;
      } else {
        tutorial_step_shown_ms += elapsed_ms_since_last_update;
      }
    } else {
      tutorial_step_shown_ms += elapsed_ms_since_last_update;
    }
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
  loot_system.step(player_entity, elapsed_ms_since_last_update);
  update_player_movement();
  loot_system.collect_nearby_loot(player_entity);

  combat_system.step(elapsed_ms_since_last_update);
  particle_system.step(elapsed_ms_since_last_update);

  if (registry.motions.has(player_entity)) {
      const Motion& m = registry.motions.get(player_entity);
      float speed_mult = loot_system.get_speed_multiplier(player_entity);
      if (speed_mult > 1.0f && glm::length(m.velocity) > 0.1f) {
          particle_system.createTrailParticle(m.position, m.velocity);
      }

      if (loot_system.has_effect(player_entity, Player::ActiveEffect::Type::STRENGTH)) {
          particle_system.createStrengthParticle(m.position);
      }

      if (loot_system.has_effect(player_entity, Player::ActiveEffect::Type::HP_REGEN)) {
          particle_system.createRegenParticle(m.position);
      }
  }

  update_hud_text();
  return true;
}

void WorldSystem::update_player_state(float elapsed_ms) {
  (void)elapsed_ms;
  if (registry.players.has(player_entity)) {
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

    if (player.is_attacking && registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      if (ss.is_finished) {
        player.is_attacking = false;
        ss.loop = true;
        ss.is_finished = false;
        ss.total_rows = 4;
        ss.total_cols = 6;
        ss.frame_count = 6;
        ss.col = 0;
        registry.renderRequests.get(player_entity).used_texture =
            TEXTURE_ASSET_ID::PLAYER_WALK;
        update_player_movement();
      }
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

  createMap({WINDOW_WIDTH_PX * 0.5f, WINDOW_HEIGHT_PX * 0.5f},
            {(float)WINDOW_WIDTH_PX, (float)WINDOW_HEIGHT_PX}, START_BG_COLOR);
  button_entity =
      createButton(start_button_center, start_button_size, BUTTON_COLOR);

  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();

  float title_scale = 1.2f;
  float title_w = renderer->getTextWidth("One More Flower", title_scale);
  float title_x = (WINDOW_WIDTH_PX - title_w) / 2.f;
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
  game_state = GameState::CONTROLS;
  movement_keys = {false, false, false, false};

  float title_scale = 0.9f;
  float title_w = renderer->getTextWidth("Controls", title_scale);
  float title_x = (WINDOW_WIDTH_PX - title_w) / 2.f;
  renderer->text_draw_calls.push_back({"Controls", title_x, 80.f, title_scale, {1.f, 1.f, 1.f}});

  const float key_x = WINDOW_WIDTH_PX * 0.5f - 220.f;
  const float val_x = WINDOW_WIDTH_PX * 0.5f + 20.f;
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
  row("SPACE",       "Quick start next level");
  row("R  or  M",    "Level select");
  row("F",           "Toggle FPS display");
  row("C",           "Controls this page");
  row("ESC",         "Quit");

  float close_scale = 0.42f;
  float close_w = renderer->getTextWidth("Press C to close", close_scale);
  float close_x = (WINDOW_WIDTH_PX - close_w) / 2.f;
  renderer->text_draw_calls.push_back({"Press C to close", close_x, y + 18.f, close_scale, {0.55f, 0.55f, 0.55f}});
}

void WorldSystem::show_end_screen() {
  clear_world_entities();
  renderer->hp_bar_draw_calls.clear();
  renderer->text_draw_calls.clear();
  game_state = GameState::END_SCREEN;
  movement_keys = {false, false, false, false};

  createMap({WINDOW_WIDTH_PX * 0.5f, WINDOW_HEIGHT_PX * 0.5f},
            {(float)WINDOW_WIDTH_PX, (float)WINDOW_HEIGHT_PX}, END_BG_COLOR);
  renderer->text_draw_calls.push_back({"Game Over",
                                       WINDOW_WIDTH_PX * 0.5f,
                                       WINDOW_HEIGHT_PX * 0.5f,
                                       0.7f,
                                       {0.7f, 0.7f, 0.7f}});
}

void WorldSystem::show_level_select() {
  clear_world_entities();
  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  game_state = GameState::LEVEL_SELECT;
  movement_keys = {false, false, false, false};

  createMap({WINDOW_WIDTH_PX * 0.5f, WINDOW_HEIGHT_PX * 0.5f},
            {(float)WINDOW_WIDTH_PX, (float)WINDOW_HEIGHT_PX}, START_BG_COLOR);

  float title_scale = 0.9f;
  float title_w = renderer->getTextWidth("Select Level", title_scale);
  float title_x = (WINDOW_WIDTH_PX - title_w) / 2.f;
  renderer->text_draw_calls.push_back({"Select Level", title_x, 120.f, title_scale, {1.f, 1.f, 1.f}});

  level_button_centers.clear();
  const auto& all_lvls = level_manager.all_levels();

  const int cols = 5;
  const float col_spacing = 150.f;
  const float row_spacing = 160.f;
  const float grid_w = (cols - 1) * col_spacing;
  const float grid_start_x = WINDOW_WIDTH_PX * 0.5f - grid_w * 0.5f;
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
  bool tut_done = all_lvls[0].completed;
  std::string hint_text;
  if (!tut_done) {
    hint_text = "Press SPACE to start Tutorial";
  } else {
    int next_idx = ((int)all_lvls.size() > 1) ? 1 : 0;
    for (int i = 1; i < (int)all_lvls.size(); ++i) {
      if (level_manager.is_level_unlocked(i)) {
        next_idx = i;
        if (!all_lvls[i].completed) break;
      }
    }
    hint_text = "Press SPACE to start " + all_lvls[next_idx].display_name;
  }
  float hint_w = renderer->getTextWidth(hint_text, hint_scale);
  float hint_x = (WINDOW_WIDTH_PX - hint_w) / 2.f;
  renderer->text_draw_calls.push_back({hint_text, hint_x, grid_start_y + 2 * row_spacing, hint_scale, {0.7f, 0.7f, 0.7f}});

  float c_scale = 0.38f;
  float c_w = renderer->getTextWidth("Press C for controls", c_scale);
  float c_x = (WINDOW_WIDTH_PX - c_w) / 2.f;
  renderer->text_draw_calls.push_back({"Press C for controls", c_x, WINDOW_HEIGHT_PX - 22.f, c_scale, {0.5f, 0.5f, 0.5f}});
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
  game_state = GameState::PLAYING;
  play_time_ms = 0.f;
  movement_keys = {false, false, false, false};

  tutorial_has_moved = false;
  tutorial_has_attacked = false;
  tutorial_welcome_ms = 4000.f;
  tutorial_display_step = 0;
  tutorial_step_shown_ms = 0.f;

  const LevelConfig& cfg = level_manager.current_level();
  current_level_number = cfg.level_number;

  load_current_map();

  vec2 spawn_pos = tilemap_system.get_spawn_position("player");
  if (spawn_pos.x == 0 && spawn_pos.y == 0) {
    spawn_pos = {100.f, 100.f};
  }

  player_entity = createPlayer(spawn_pos, PLAYER_SIZE);
  is_portal_spawned = false;
  is_flower_picked_up = pickup_system.is_flower_picked_up();
  if (is_flower_picked_up) {
    spawn_portal();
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
  renderer->loadPortalTexture();
  renderer->loadLootTextures();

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

  if (registry.knockbacks.has(player_entity)) {
    return;
  }

  float x_dir = (movement_keys[3] ? 1.f : 0.f) - (movement_keys[2] ? 1.f : 0.f);
  float y_dir = (movement_keys[1] ? 1.f : 0.f) - (movement_keys[0] ? 1.f : 0.f);

  vec2 dir_vec = {x_dir, y_dir};

  // Set damping for player
  motion.linear_damping = PLAYER_LINEAR_DAMPING;

  if (glm::length(dir_vec) > 0.f) {
    dir_vec = glm::normalize(dir_vec);
    motion.is_receiving_input = true;

    if (!player.is_attacking && registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      if (abs(x_dir) > abs(y_dir)) {
        if (x_dir > 0)
          ss.row = 2;
        else
          ss.row = 1;
      } else {
        if (y_dir > 0)
          ss.row = 0;
        else
          ss.row = 3;
      }      player.facing_row = ss.row;      ss.frame_count = 6;
    }

    // Instant acceleration: set velocity directly to target speed
    float speed_mult = loot_system.get_speed_multiplier(player_entity);
    motion.velocity = dir_vec * (PLAYER_SPEED * speed_mult);
  } else {
    motion.is_receiving_input = false;

    if (!player.is_attacking && registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      ss.col = 0;
      ss.frame_count = 1;
    }
    // Don't set velocity to zero - let damping handle deceleration
  }
}

void WorldSystem::handle_collisions() {
  if (game_state != GameState::PLAYING ||
      !registry.players.has(player_entity)) {
    registry.collisions.clear();
    return;
  }

  for (uint i = 0; i < registry.collisions.components.size(); ++i) {
    Entity entity_a = registry.collisions.entities[i];
    Entity entity_b = registry.collisions.components[i].other;
    if ((unsigned int)entity_a == (unsigned int)player_entity &&
        is_flower_picked_up && is_portal_spawned &&
        (unsigned int)entity_b == (unsigned int)portal_entity) {
      audioSystem.playSound("enteringportal");
      level_manager.mark_level_completed(level_manager.current_index());
      if (level_manager.has_next_level()) {
        show_level_select();
      } else {
        show_end_screen();
      }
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

void WorldSystem::on_key(int key, int, int action, int mod) {
  (void)mod;

  if (action == GLFW_RELEASE && key == GLFW_KEY_ESCAPE) {
    close_window();
    return;
  }

  if (key == GLFW_KEY_SPACE && action == GLFW_PRESS) {
    if (game_state == GameState::START_SCREEN ||
        game_state == GameState::END_SCREEN) {
      show_level_select();
    } else if (game_state == GameState::LEVEL_SELECT) {
      const auto& lvls = level_manager.all_levels();
      if (!lvls[0].completed) {
        level_manager.set_level(0);
      } else {
        int next_idx = ((int)lvls.size() > 1) ? 1 : 0;
        for (int i = 1; i < (int)lvls.size(); ++i) {
          if (level_manager.is_level_unlocked(i)) {
            next_idx = i;
            if (!lvls[i].completed) break;
          }
        }
        level_manager.set_level(next_idx);
      }
      start_game();
    }
    return;
  }

  if (key == GLFW_KEY_R && action == GLFW_PRESS) {
    show_level_select();
    return;
  }

  if (key == GLFW_KEY_M && action == GLFW_PRESS) {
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

  if (key == GLFW_KEY_E && action == GLFW_PRESS) {
    if (!is_flower_picked_up) {
      try_pickup_flower();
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
  mouse_pos_x = mouse_position.x;
  mouse_pos_y = mouse_position.y;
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
    Motion& player_motion = registry.motions.get(player_entity);
    CameraView camera_view = renderer->getCameraView(player_motion.position, CAMERA_ZOOM, true);

    return {
        camera_view.left + (mouse_pos_x / (float)WINDOW_WIDTH_PX) * (camera_view.right - camera_view.left), // camera_left + screen percentage * camera width
        camera_view.top + (mouse_pos_y / (float)WINDOW_HEIGHT_PX) * (camera_view.bottom - camera_view.top)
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
      show_level_select();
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
    if (!player.is_attacking && registry.spriteSheets.has(player_entity)) {
      player.is_attacking = true;
      if (level_manager.current_level().is_tutorial)
        tutorial_has_attacked = true;
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      ss.total_rows = 4;
      ss.total_cols = 8;
      ss.frame_count = 8;
      ss.col = 0;
      ss.loop = false;
      ss.is_finished = false;
      ss.frame_time_ms = 60.f;
      registry.renderRequests.get(player_entity).used_texture =
          TEXTURE_ASSET_ID::PLAYER_ATTACK;

	  Motion& player_motion = registry.motions.get(player_entity);

      vec2 mouse_world = mouse_to_world();
      vec2 aim = mouse_world - player_motion.position;
      float len = glm::length(aim);
      if (len > 0.01f) aim /= len;

      if (std::abs(aim.x) > std::abs(aim.y))
        ss.row = aim.x > 0.f ? 2 : 1;
      else
        ss.row = aim.y > 0.f ? 0 : 3;
      player.facing_row = ss.row;

      combat_system.on_attack(player_entity, aim);
      audioSystem.playSound("swordslash");
    }
  }
}

void WorldSystem::update_hud_text() const {
  if (game_state != GameState::PLAYING ||
      !registry.players.has(player_entity)) {
    return;
  }

  const Player &player = registry.players.get(player_entity);
  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->hp_bar_draw_calls.push_back({HUD_TEXT_X, HUD_TEXT_Y - 7.f, 100.f, 14.f, player.hp, 10});

  {
    int total_s = (int)(play_time_ms / 1000.f);
    int mm = total_s / 60;
    int ss = total_s % 60;
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", mm, ss);
    float clock_w = renderer->getTextWidth(buf, 0.55f);
    float clock_x = (WINDOW_WIDTH_PX - clock_w) * 0.5f;
    renderer->text_draw_calls.push_back({buf, clock_x, HUD_TEXT_Y, 0.55f, HUD_TEXT_COLOR});
  }

  {
    std::string lvl_str = level_manager.current_level().is_tutorial ? "TUTORIAL" : "Level: " + std::to_string(current_level_number);
    float lvl_w = renderer->getTextWidth(lvl_str, 0.45f);
    float lvl_x = WINDOW_WIDTH_PX - lvl_w - HUD_TEXT_X;
    renderer->text_draw_calls.push_back({lvl_str, lvl_x, HUD_TEXT_Y, 0.45f, HUD_TEXT_COLOR});
  }

  float status_y = HUD_TEXT_Y + 24.f;
  if (!player.active_effects.empty()) {
    renderer->text_draw_calls.push_back(
        {"Effects:", HUD_TEXT_X, status_y, 0.45f, {0.1f, 0.25f, 0.1f}});
    status_y += 20.f;
    for (const auto &effect : player.active_effects) {
      const int sec_left = (int)std::ceil(effect.remaining_ms / 1000.f);
      renderer->text_draw_calls.push_back(
          {std::string("- ") + LootSystem::effect_name(effect.type) + ": " +
               std::to_string(std::max(0, sec_left)) + "s",
           HUD_TEXT_X, status_y, 0.42f, {0.18f, 0.32f, 0.18f}});
      status_y += 18.f;
    }
  }

  if (!is_flower_picked_up && pickup_system.can_pickup(player_entity)) {
    renderer->text_draw_calls.push_back({"Press E to pick flower",
                                         HUD_TEXT_X,
                                         status_y,
                                         0.45f,
                                         {0.95f, 0.9f, 0.2f}});
    status_y += 20.f;
  }

  if (level_manager.current_level().is_tutorial) {
    const float tx = WINDOW_WIDTH_PX * 0.5f;
    const float ty_base = WINDOW_HEIGHT_PX - 80.f;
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
        hint = "Step 3 of 5 - Defeat all enemies!";
      } else if (tutorial_display_step == 3) {
        hint = "Step 4 of 5 - Walk over the meat to collect it!";
        float hw4 = renderer->getTextWidth(hint, t_scale);
        renderer->text_draw_calls.push_back({hint, tx - hw4 * 0.5f, ty_base - 18.f, t_scale, hint_col});
        std::string sub4 = "loot gives buffs like strength, speed, or health regen";
        float sw4 = renderer->getTextWidth(sub4, 0.42f);
        renderer->text_draw_calls.push_back({sub4, tx - sw4 * 0.5f, ty_base + 8.f, 0.42f, t_color_dim});
        hint = "";
      } else if (tutorial_display_step == 4) {
        hint = "Step 5 of 5 - Walk to the flower and press E";
        hint_col = {0.4f, 1.f, 0.4f};
      } else {
        hint = "Step through the portal to complete the tutorial!";
        hint_col = {0.4f, 0.8f, 1.f};
      }

      if (!hint.empty()) {
        float hw = renderer->getTextWidth(hint, t_scale);
        renderer->text_draw_calls.push_back({hint, tx - hw * 0.5f, ty_base, t_scale, hint_col});
      }
    }
  }

  if (level_manager.current_level().is_tutorial) {
    float hint_scale = 0.38f;
    float hint_w = renderer->getTextWidth("Press C for controls", hint_scale);
    float hint_x = (WINDOW_WIDTH_PX - hint_w) / 2.f;
    renderer->text_draw_calls.push_back({"Press C for controls", hint_x, WINDOW_HEIGHT_PX - 22.f, hint_scale, {0.5f, 0.5f, 0.5f}});
  }

  if (show_fps) {
    std::string fps_str = "FPS: " + std::to_string((int)fps_display);
    float fps_w = renderer->getTextWidth(fps_str, 0.45f);
    float fps_x = WINDOW_WIDTH_PX - fps_w - HUD_TEXT_X;
    renderer->text_draw_calls.push_back(
        {fps_str, fps_x, HUD_TEXT_Y + 20.f, 0.45f, {1.f, 1.f, 0.f}});
  }
}

void WorldSystem::spawn_portal() {
  if (is_portal_spawned) {
    return;
  }

  vec2 portal_pos = tilemap_system.get_spawn_position("portal");
  if (is_zero_vec2(portal_pos)) {
    return;
  }

  portal_entity = createPortal(portal_pos, PORTAL_SIZE);
  is_portal_spawned = true;
}

void WorldSystem::try_pickup_flower() {
  if (is_flower_picked_up) {
    return;
  }

  if (pickup_system.try_pickup(player_entity)) {
    is_flower_picked_up = true;
    audioSystem.playSound("pickingup");
    spawn_portal();
  }
}
