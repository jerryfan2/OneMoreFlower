#include "world_system.hpp"

#include "GLFW/glfw3.h"
#include "tilemap_system.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include "world_init.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

WorldSystem::WorldSystem() {
  rng = std::default_random_engine(std::random_device()());
}

WorldSystem::~WorldSystem() {
  registry.clear_all_components();
  if (window != nullptr) {
    glfwDestroyWindow(window);
  }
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
  show_start_screen();
}

bool WorldSystem::step(float elapsed_ms_since_last_update) {
  while (!registry.debugComponents.entities.empty())
    registry.remove_all_components_of(registry.debugComponents.entities.back());

  assert(registry.screenStates.components.size() <= 1);

  if (game_state == GameState::START_SCREEN) {
    glfwSetWindowTitle(window, "Start Screen: Click button or press SPACE");
    return true;
  }

  if (game_state == GameState::END_SCREEN) {
    glfwSetWindowTitle(window, "End Screen: Click button or press SPACE");
    return true;
  }

  glfwSetWindowTitle(window,
                     "Playing: WASD move, mouse aims, survive for 30 seconds");

  play_time_ms += elapsed_ms_since_last_update;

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

  if (weapon_hitbox_active &&
      registry.weaponHitboxes.has(weapon_hitbox_entity) &&
      registry.motions.has(player_entity)) {
    const Motion &pm = registry.motions.get(player_entity);
    vec2 aim = {mouse_pos_x - WINDOW_WIDTH_PX * 0.5f,
                mouse_pos_y - WINDOW_HEIGHT_PX * 0.5f};
    float len = glm::length(aim);
    if (len > 0.01f)
      aim /= len;
    const float reach = registry.weapons.has(player_entity)
                            ? registry.weapons.get(player_entity).reach
                            : 30.f;
    registry.motions.get(weapon_hitbox_entity).position =
        pm.position + aim * reach;
  }

  update_combat_timers(elapsed_ms_since_last_update);

  update_hud_text();
  return true;
}

void WorldSystem::update_player_state(float elapsed_ms) {
  (void)elapsed_ms;
  if (registry.players.has(player_entity)) {
    Player &player = registry.players.get(player_entity);
    if (player.is_attacking && registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      if (ss.is_finished) {
        player.is_attacking = false;
        if (weapon_hitbox_active &&
            registry.weaponHitboxes.has(weapon_hitbox_entity)) {
          registry.remove_all_components_of(weapon_hitbox_entity);
          weapon_hitbox_active = false;
        }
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

void WorldSystem::show_end_screen() {
  clear_world_entities();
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

void WorldSystem::start_game() {
  clear_world_entities();
  weapon_hitbox_active = false;
  renderer->text_draw_calls.clear();
  game_state = GameState::PLAYING;
  play_time_ms = 0.f;
  movement_keys = {false, false, false, false};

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

  // TODO: THIS IS HARDCODED. we need to figure out a better way to define
  // // level specific spawning (maybe another json)
  if (current_level_number == 1) {
    Enemy enemy_data = get_mob_default_stats(EnemyType::BOAR);
    enemy_data.tag = "level1";

    const int enemy_count = 4;
    if (!registry.spawnZones.entities.empty()) {
      for (int i = 0; i < enemy_count; ++i) {
        const int zone_i = i % (int)registry.spawnZones.entities.size();
        const SpawnZone &zone = registry.spawnZones.components[zone_i];
        vec2 enemy_pos = spawn_in_zone(zone, ENEMY_SIZE, rng, uniform_dist);
        createEnemy(enemy_pos, ENEMY_SIZE, ENEMY_COLOR, enemy_data);
      }
    } else {
      // fallback
      createEnemy({140.f, 140.f}, ENEMY_SIZE, ENEMY_COLOR, enemy_data);
      createEnemy({220.f, 140.f}, ENEMY_SIZE, ENEMY_COLOR, enemy_data);
      createEnemy({140.f, 220.f}, ENEMY_SIZE, ENEMY_COLOR, enemy_data);
      createEnemy({220.f, 220.f}, ENEMY_SIZE, ENEMY_COLOR, enemy_data);
    }
  }

  update_hud_text();
}

void WorldSystem::load_current_map() {
  if (current_map_path.empty()) {
    current_map_path = maps_path("m1_sample.tmj");
  }

  if (!tilemap_system.load_map(current_map_path)) {
    std::cerr << "failed to load map: " << current_map_path << std::endl;
    return;
  }

  renderer->loadTilesetTextures();
  renderer->loadPlayerTexture();
  renderer->loadEnemyTextures();
  renderer->loadPortalTexture();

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
  float x_dir = (movement_keys[3] ? 1.f : 0.f) - (movement_keys[2] ? 1.f : 0.f);
  float y_dir = (movement_keys[1] ? 1.f : 0.f) - (movement_keys[0] ? 1.f : 0.f);

  vec2 dir_vec = {x_dir, y_dir};

  if (glm::length(dir_vec) > 0.f) {
    dir_vec = glm::normalize(dir_vec);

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
      }
      ss.frame_count = 6;
    }
  } else {
    if (!player.is_attacking && registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      ss.col = 0;
      ss.frame_count = 1;
    }
  }

  motion.velocity = dir_vec * PLAYER_SPEED;
}

void WorldSystem::handle_collisions() {
  if (game_state != GameState::PLAYING ||
      !registry.players.has(player_entity)) {
    registry.collisions.clear();
    return;
  }

  Player &player = registry.players.get(player_entity);
  bool reached_portal = false;

  for (uint i = 0; i < registry.collisions.components.size(); ++i) {
    Entity entity_a = registry.collisions.entities[i];
    Entity entity_b = registry.collisions.components[i].other;
    
    // --------FLOWER PICKUP && PORTAL ---------------
    if (is_flower_picked_up && is_portal_spawned &&
        (unsigned int)entity_b == (unsigned int)portal_entity) {
      reached_portal = true;
    }
    if (reached_portal) {
      show_end_screen();
      registry.collisions.clear();
      return;
    }

    // -------- COMBAT -------------
    if (registry.weaponHitboxes.has(entity_a) &&
        registry.enemies.has(entity_b)) {
      WeaponHitbox &weapon_hb = registry.weaponHitboxes.get(entity_a);
      if (!registry.hitInvincibilities.has(entity_b) &&
          !registry.deathTimers.has(entity_b) && !weapon_hb.has_hit) {
        if (registry.players.has(weapon_hb.owner) &&
            registry.weapons.has(weapon_hb.owner)) {
          const Weapon &wep = registry.weapons.get(weapon_hb.owner);
          Enemy &enemy = registry.enemies.get(entity_b);
          enemy.current_hp -= wep.damage;

          HitInvincibility &inv = registry.hitInvincibilities.emplace(entity_b);
          inv.duration_ms = 500.f;
          weapon_hb.has_hit = true;

          if (enemy.current_hp <= 0) {
            if (registry.colors.has(entity_b)) {
              registry.colors.get(entity_b) = {1.f, 0.2f, 0.2f};
            }
            if (registry.spriteSheets.has(entity_b)) {
              SpriteSheet &ss = registry.spriteSheets.get(entity_b);
              ss.total_rows = 4;
              ss.total_cols = 6;
              ss.frame_count = 5;
              ss.frame_time_ms = 100.f;
              ss.loop = false;
              ss.is_finished = false;
              ss.col = 2;
              ss.row = enemy.facing_row;
              registry.renderRequests.get(entity_b).used_texture =
                  TEXTURE_ASSET_ID::BOAR_DEATH_SHADOW;
            }
            if (registry.motions.has(entity_b) &&
                registry.motions.has(weapon_hb.owner)) {
              vec2 dir = registry.motions.get(entity_b).position -
                         registry.motions.get(weapon_hb.owner).position;
              float len = glm::length(dir);
              if (len > 0.01f)
                dir /= len;
              Knockback &kb = registry.knockbacks.emplace(entity_b);
              kb.duration_ms = 300.f;
              kb.velocity = dir * wep.knockback_force;
              registry.motions.get(entity_b).velocity = kb.velocity;
            }
            if (registry.aiStates.has(entity_b)) {
              registry.aiStates.remove(entity_b);
            }
            DeathTimer &dt = registry.deathTimers.emplace(entity_b);
            dt.counter_ms = 800.f;
          } else {

            if (registry.colors.has(entity_b)) {
              registry.colors.get(entity_b) = {1.f, 0.2f, 0.2f};
            }
            if (!registry.hitFlashes.has(entity_b)) {
              registry.hitFlashes.emplace(entity_b);
            } else {
              registry.hitFlashes.get(entity_b).duration_ms = 150.f;
            }
            if (registry.motions.has(entity_b) &&
                registry.motions.has(weapon_hb.owner)) {
              vec2 dir = registry.motions.get(entity_b).position -
                         registry.motions.get(weapon_hb.owner).position;
              float len = glm::length(dir);
              if (len > 0.01f)
                dir /= len;
              if (!registry.knockbacks.has(entity_b)) {
                Knockback &kb = registry.knockbacks.emplace(entity_b);
                kb.duration_ms = 300.f;
                kb.velocity = dir * wep.knockback_force;
              } else {
                Knockback &kb = registry.knockbacks.get(entity_b);
                kb.duration_ms = 300.f;
                kb.velocity = dir * wep.knockback_force;
              }
              registry.motions.get(entity_b).velocity =
                  registry.knockbacks.get(entity_b).velocity;
            }
          }
        }
      }
      continue;
    }

    if ((unsigned int)entity_a == (unsigned int)player_entity &&
        registry.enemies.has(entity_b) && !registry.deathTimers.has(entity_b)) {
      if (!registry.hitInvincibilities.has(player_entity)) {
        const Enemy &enemy = registry.enemies.get(entity_b);
        player.hp = std::max(0, player.hp - enemy.damage);
        HitInvincibility &inv =
            registry.hitInvincibilities.emplace(player_entity);
        inv.duration_ms = 1000.f;
      }
    }
  }

  if (player.hp <= 0) {
    show_end_screen();
  }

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
      current_level_number = 1;
      start_game();
    }
    return;
  }

  if (key == GLFW_KEY_R && action == GLFW_PRESS) {
    current_level_number = 1;
    start_game();
    return;
  }

  if (key == GLFW_KEY_F && action == GLFW_PRESS) {
    show_fps = !show_fps;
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

void WorldSystem::on_mouse_button_pressed(int button, int action, int mods) {
  (void)mods;
  if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) {
    return;
  }

  if (game_state == GameState::START_SCREEN ||
      game_state == GameState::END_SCREEN) {
    if (is_point_in_start_button({mouse_pos_x, mouse_pos_y})) {
      current_level_number = 1;
      start_game();
    }
    return;
  }

  if (game_state == GameState::PLAYING && registry.players.has(player_entity)) {
    Player &player = registry.players.get(player_entity);
    if (!player.is_attacking && registry.spriteSheets.has(player_entity)) {
      player.is_attacking = true;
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

      if (registry.motions.has(player_entity)) {
        const Motion &pm = registry.motions.get(player_entity);
        vec2 aim = {mouse_pos_x - WINDOW_WIDTH_PX * 0.5f,
                    mouse_pos_y - WINDOW_HEIGHT_PX * 0.5f};
        float len = glm::length(aim);
        if (len > 0.01f)
          aim /= len;
        const Weapon &wep = registry.weapons.has(player_entity)
                                ? registry.weapons.get(player_entity)
                                : Weapon{};
        weapon_hitbox_entity = createWeaponHitbox(
            pm.position + aim * wep.reach, wep.hitbox_size, player_entity);
        weapon_hitbox_active = true;
      }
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
  renderer->text_draw_calls.push_back({"HP: " + std::to_string(player.hp),
                                       HUD_TEXT_X, HUD_TEXT_Y, HUD_TEXT_SCALE,
                                       HUD_TEXT_COLOR});
  renderer->text_draw_calls.push_back(
      {"Level: " + std::to_string(current_level_number), HUD_TEXT_X,
       HUD_TEXT_Y + 24.f, 0.45f, HUD_TEXT_COLOR});
  renderer->text_draw_calls.push_back(
      {"t=" + std::to_string((int)(play_time_ms / 1000.f)) + "s", HUD_TEXT_X,
       HUD_TEXT_Y + 48.f, 0.45f, HUD_TEXT_COLOR});

  if (!is_flower_picked_up && pickup_system.can_pickup(player_entity)) {
    renderer->text_draw_calls.push_back({"Press E to pick flower",
                                         HUD_TEXT_X,
                                         HUD_TEXT_Y + 72.f,
                                         0.45f,
                                         {0.95f, 0.9f, 0.2f}});
  }

  if (show_fps) {
    std::string fps_str = "FPS: " + std::to_string((int)fps_display);
    renderer->text_draw_calls.push_back(
        {fps_str, WINDOW_WIDTH_PX - 120.f, HUD_TEXT_Y, 0.45f, {1.f, 1.f, 0.f}});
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
    spawn_portal();
  }
}

void WorldSystem::update_combat_timers(float elapsed_ms) {
  std::vector<Entity> flash_done;
  for (uint i = 0; i < registry.hitFlashes.components.size(); ++i) {
    HitFlash &hf = registry.hitFlashes.components[i];
    hf.duration_ms -= elapsed_ms;
    if (hf.duration_ms <= 0.f) {
      flash_done.push_back(registry.hitFlashes.entities[i]);
    }
  }
  for (Entity e : flash_done) {
    if (registry.colors.has(e)) {
      registry.colors.get(e) = {1.f, 1.f, 1.f};
    }
    registry.hitFlashes.remove(e);
  }
  std::vector<Entity> knockback_done;
  for (uint i = 0; i < registry.knockbacks.components.size(); ++i) {
    Knockback &kb = registry.knockbacks.components[i];
    kb.duration_ms -= elapsed_ms;
    if (kb.duration_ms <= 0.f) {
      knockback_done.push_back(registry.knockbacks.entities[i]);
    }
  }
  for (Entity e : knockback_done) {
    if (registry.motions.has(e)) {
      registry.motions.get(e).velocity = {0.f, 0.f};
    }
    registry.knockbacks.remove(e);
  }

  std::vector<Entity> inv_done;
  for (uint i = 0; i < registry.hitInvincibilities.components.size(); ++i) {
    HitInvincibility &inv = registry.hitInvincibilities.components[i];
    inv.duration_ms -= elapsed_ms;
    if (inv.duration_ms <= 0.f) {
      inv_done.push_back(registry.hitInvincibilities.entities[i]);
    }
  }
  for (Entity e : inv_done) {
    registry.hitInvincibilities.remove(e);
  }

  std::vector<Entity> dead_entities;
  for (uint i = 0; i < registry.deathTimers.components.size(); ++i) {
    DeathTimer &dt = registry.deathTimers.components[i];
    dt.counter_ms -= elapsed_ms;
    if (dt.counter_ms <= 0.f) {
      dead_entities.push_back(registry.deathTimers.entities[i]);
    }
  }
  for (Entity e : dead_entities) {
    registry.remove_all_components_of(e);
  }
}
