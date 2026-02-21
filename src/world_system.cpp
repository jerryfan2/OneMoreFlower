#include "world_system.hpp"

#include "GLFW/glfw3.h"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include "world_init.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

namespace {
constexpr float MAP_MARGIN = 20.f;
constexpr vec3 MAP_COLOR = {0.2f, 0.75f, 0.25f};
constexpr vec3 PLAYER_COLOR = {0.1f, 0.25f, 0.9f};
constexpr vec3 ENEMY_COLOR = {0.88f, 0.15f, 0.15f};
constexpr vec3 START_BG_COLOR = {0.08f, 0.08f, 0.1f};
constexpr vec3 END_BG_COLOR = {0.1f, 0.05f, 0.05f};
constexpr vec3 BUTTON_COLOR = {0.95f, 0.95f, 0.95f};
constexpr vec2 PLAYER_SIZE = {40.f, 40.f};
constexpr vec2 ENEMY_SIZE = {34.f, 34.f};
constexpr vec3 FLOWER_COLOR = {1.0f, 0.85f, 0.0f};
constexpr vec2 FLOWER_SIZE = {30.f, 30.f};
constexpr float FLOWER_PICKUP_RADIUS = 60.f;
constexpr float HUD_TEXT_X = 20.f;
constexpr float HUD_TEXT_Y = 40.f;
constexpr float HUD_TEXT_SCALE = 0.5f;
constexpr vec3 HUD_TEXT_COLOR = {1.f, 1.f, 1.f};

Enemy make_enemy_from_type(EnemyType etype) {
  Enemy enemy;
  enemy.etype = etype;

  if (etype == EnemyType::WOLF) {
    enemy.max_hp = 8;
    enemy.current_hp = 8;
    enemy.move_speed = 120.f;
    enemy.damage = 5;
    return enemy;
  }
  if (etype == EnemyType::MAMA_WOLF) {
    enemy.max_hp = 40;
    enemy.current_hp = 40;
    enemy.move_speed = 80.f;
    enemy.damage = 12;
    return enemy;
  }
  return enemy;
}
}

WorldSystem::WorldSystem() {
  rng = std::default_random_engine(std::random_device()());
  active_level_path = data_path() + "/levels/level1.json";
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
} // namespace

void WorldSystem::close_window() { glfwSetWindowShouldClose(window, GLFW_TRUE); }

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

  window = glfwCreateWindow(WINDOW_WIDTH_PX, WINDOW_HEIGHT_PX, "One More Flower",
                            nullptr, nullptr);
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
  level_manager.update(elapsed_ms_since_last_update);

  EnemySpawnRequest spawn_request;
  while (level_manager.pop_ready_spawn(spawn_request)) {
    spawn_enemy_from_request(spawn_request);
  }

  if (!registry.players.entities.empty() && registry.motions.has(player_entity)) {
    Motion &motion = registry.motions.get(player_entity);
    const float half_w = motion.scale.x * 0.5f;
    const float half_h = motion.scale.y * 0.5f;
    motion.position.x =
        std::clamp(motion.position.x, MAP_MARGIN + half_w,
                   WINDOW_WIDTH_PX - MAP_MARGIN - half_w);
    motion.position.y =
        std::clamp(motion.position.y, MAP_MARGIN + half_h,
                   WINDOW_HEIGHT_PX - MAP_MARGIN - half_h);
  }

  update_hud_text();
  return true;
}

void WorldSystem::clear_world_entities() {
  while (!registry.motions.entities.empty())
    registry.remove_all_components_of(registry.motions.entities.back());

  while (!registry.deathTimers.entities.empty())
    registry.remove_all_components_of(registry.deathTimers.entities.back());
}

void WorldSystem::show_start_screen() {
  clear_world_entities();
  game_state = GameState::START_SCREEN;
  play_time_ms = 0.f;
  movement_keys = {false, false, false, false};

  createMap({WINDOW_WIDTH_PX * 0.5f, WINDOW_HEIGHT_PX * 0.5f},
            {(float)WINDOW_WIDTH_PX, (float)WINDOW_HEIGHT_PX}, START_BG_COLOR);
  button_entity = createButton(start_button_center, start_button_size, BUTTON_COLOR);

  renderer->text_draw_calls.clear();

  float title_scale = 1.2f;
  float title_w = renderer->getTextWidth("One More Flower", title_scale);
  float title_x = (WINDOW_WIDTH_PX - title_w) / 2.f;
  renderer->text_draw_calls.push_back({"One More Flower", title_x, 180.f, title_scale, {1.f, 1.f, 1.f}});

  float btn_scale = 0.7f;
  float btn_w = renderer->getTextWidth("Start", btn_scale);
  float btn_x = start_button_center.x - btn_w / 2.f;
  float btn_y = start_button_center.y - 10.f;
  renderer->text_draw_calls.push_back({"Start", btn_x, btn_y, btn_scale, {0.1f, 0.1f, 0.1f}});

  float hint_scale = 0.45f;
  float hint_w = renderer->getTextWidth("Press SPACE to start", hint_scale);
  float hint_x = start_button_center.x - hint_w / 2.f;
  float hint_y = start_button_center.y + start_button_size.y / 2.f + 30.f;
  renderer->text_draw_calls.push_back({"Press SPACE to start", hint_x, hint_y, hint_scale, {0.7f, 0.7f, 0.7f}});
}

void WorldSystem::show_end_screen() {
  clear_world_entities();
  game_state = GameState::END_SCREEN;
  movement_keys = {false, false, false, false};

  createMap({WINDOW_WIDTH_PX * 0.5f, WINDOW_HEIGHT_PX * 0.5f},
            {(float)WINDOW_WIDTH_PX, (float)WINDOW_HEIGHT_PX}, END_BG_COLOR);
  renderer->text_draw_calls.push_back({"Game Over", WINDOW_WIDTH_PX * 0.5f, WINDOW_HEIGHT_PX * 0.5f, 0.7f, {0.7f, 0.7f, 0.7f}});

}

void WorldSystem::start_game() {
  clear_world_entities();
  renderer->text_draw_calls.clear();
  game_state = GameState::PLAYING;
  play_time_ms = 0.f;
  movement_keys = {false, false, false, false};

  map_entity = createMap(
      {WINDOW_WIDTH_PX * 0.5f, WINDOW_HEIGHT_PX * 0.5f},
      {(float)WINDOW_WIDTH_PX - (2.f * MAP_MARGIN),
       (float)WINDOW_HEIGHT_PX - (2.f * MAP_MARGIN)},
      MAP_COLOR);

  player_entity = createPlayer({WINDOW_WIDTH_PX * 0.5f, WINDOW_HEIGHT_PX * 0.5f},
                               PLAYER_SIZE, PLAYER_COLOR);

  if (!loadLevelFromFile(active_level_path, active_level)) {
    std::cout << "Failed to load level from file: " << active_level_path << std::endl;
    return;
  }

  level_manager.start_level(active_level);

  // spawn flower at the level's flower_spawn point of interest
  auto flower_it = active_level.points_of_interest.find("flower_spawn");
  if (flower_it != active_level.points_of_interest.end()) {
    flower_entity = createFlower(flower_it->second, FLOWER_SIZE, FLOWER_COLOR);
  }

  update_hud_text();
}

void WorldSystem::update_player_movement() {
  if (game_state != GameState::PLAYING || !registry.motions.has(player_entity)) {
    return;
  }

  Motion &motion = registry.motions.get(player_entity);
  float x_dir = (movement_keys[3] ? 1.f : 0.f) - (movement_keys[2] ? 1.f : 0.f);
  float y_dir = (movement_keys[1] ? 1.f : 0.f) - (movement_keys[0] ? 1.f : 0.f);

  vec2 dir_vec = { x_dir, y_dir };

  if (glm::length(dir_vec) > 0.f) {
	  dir_vec = glm::normalize(dir_vec);
  }

  motion.velocity = dir_vec * PLAYER_SPEED;
}

void WorldSystem::handle_collisions() {
  if (game_state != GameState::PLAYING || !registry.players.has(player_entity)) {
    registry.collisions.clear();
    return;
  }

  std::vector<Entity> enemies_to_remove;
  Player &player = registry.players.get(player_entity);

  for (uint i = 0; i < registry.collisions.components.size(); ++i) {
    Entity entity_a = registry.collisions.entities[i];
    Entity entity_b = registry.collisions.components[i].other;
    if ((unsigned int)entity_a != (unsigned int)player_entity ||
        !registry.enemies.has(entity_b)) {
      continue;
    }

    const Enemy &enemy = registry.enemies.get(entity_b);
    player.hp = std::max(0, player.hp - enemy.damage);
    enemies_to_remove.push_back(entity_b);
  }

  // just remove for now
  for (const Entity &enemy_entity : enemies_to_remove) {
    if (!registry.enemies.has(enemy_entity)) {
      continue;
    }

    const Enemy enemy_data = registry.enemies.get(enemy_entity);
    level_manager.notify_enemy_killed(enemy_data.etype);
    registry.remove_all_components_of(enemy_entity);
  }

  if (player.hp <= 0) {
    show_end_screen();
  }

  registry.collisions.clear();
}

bool WorldSystem::is_over() const { return bool(glfwWindowShouldClose(window)); }

void WorldSystem::on_key(int key, int, int action, int mod) {
  (void)mod;

  if (action == GLFW_RELEASE && key == GLFW_KEY_ESCAPE) {
    close_window();
    return;
  }

  if (key == GLFW_KEY_SPACE && action == GLFW_PRESS) {
    if (game_state == GameState::START_SCREEN || game_state == GameState::END_SCREEN) {
      current_level_number = 1;
      active_level_path = data_path() + "/levels/level1.json";
      start_game();
    }
    return;
  }

  if (game_state != GameState::PLAYING) {
    return;
  }

  if (key == GLFW_KEY_E && action == GLFW_PRESS) {
    try_pickup_flower();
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

  if (game_state != GameState::PLAYING || !registry.motions.has(player_entity)) {
    return;
  }

  Motion &motion = registry.motions.get(player_entity);
  const float dx = mouse_pos_x - motion.position.x;
  const float dy = mouse_pos_y - motion.position.y;
  motion.angle = atan2(dy, dx) * 180.f / (float)M_PI;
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

  if (game_state == GameState::START_SCREEN || game_state == GameState::END_SCREEN) {
    if (is_point_in_start_button({mouse_pos_x, mouse_pos_y})) {
      current_level_number = 1;
      active_level_path = data_path() + "/levels/level1.json";
      start_game();
    }
  }
}

void WorldSystem::update_hud_text() const {
  if (game_state != GameState::PLAYING || !registry.players.has(player_entity)) {
    return;
  }

  const Player &player = registry.players.get(player_entity);
  renderer->text_draw_calls.clear();
  renderer->text_draw_calls.push_back(
      {"HP: " + std::to_string(player.hp), HUD_TEXT_X, HUD_TEXT_Y, HUD_TEXT_SCALE,
       HUD_TEXT_COLOR});
  renderer->text_draw_calls.push_back({"Enemies: " +
                                           std::to_string(registry.enemies.size()),
                                       HUD_TEXT_X, HUD_TEXT_Y + 24.f, 0.45f,
                                       HUD_TEXT_COLOR});
  renderer->text_draw_calls.push_back(
      {"Level: " + level_manager.level_name(), HUD_TEXT_X, HUD_TEXT_Y + 48.f,
       0.45f, HUD_TEXT_COLOR});
  renderer->text_draw_calls.push_back(
      {"t=" + std::to_string((int)(level_manager.elapsed_level_time_ms() / 1000.f)) +
           "s",
       HUD_TEXT_X, HUD_TEXT_Y + 72.f, 0.45f, HUD_TEXT_COLOR});
}

void WorldSystem::try_pickup_flower() {
  if (!registry.flowers.has(flower_entity) || !registry.motions.has(flower_entity) ||
      !registry.motions.has(player_entity)) {
    return;
  }

  const vec2 player_pos = registry.motions.get(player_entity).position;
  const vec2 flower_pos = registry.motions.get(flower_entity).position;
  const vec2 diff = player_pos - flower_pos;
  const float dist = sqrt(dot(diff, diff));

  if (dist > FLOWER_PICKUP_RADIUS) {
    return;
  }

  registry.remove_all_components_of(flower_entity);
  load_next_level();
}

void WorldSystem::load_next_level() {
  int next_level = current_level_number + 1;
  std::string next_path = data_path() + "/levels/level" + std::to_string(next_level) + ".json";

  LevelDefinition next_def;
  if (!loadLevelFromFile(next_path, next_def)) {
    show_end_screen();
    return;
  }

  current_level_number = next_level;
  active_level_path = next_path;
  start_game();
}

void WorldSystem::spawn_enemy_from_request(const EnemySpawnRequest &request) {
  Enemy enemy = make_enemy_from_type(request.etype);

  Entity enemy_entity = createEnemy(request.position, ENEMY_SIZE, ENEMY_COLOR, enemy);

  // basic velocity towrads player
  if (registry.motions.has(enemy_entity) && registry.motions.has(player_entity)) {
    Motion &enemy_motion = registry.motions.get(enemy_entity);
    const Motion &player_motion = registry.motions.get(player_entity);
    vec2 direction = player_motion.position - enemy_motion.position;
    const float length = sqrt(dot(direction, direction));
    direction /= length;
    enemy_motion.velocity = direction * enemy.move_speed;
  }
}
