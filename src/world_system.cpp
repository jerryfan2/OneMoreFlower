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
constexpr vec3 START_BG_COLOR = {0.08f, 0.08f, 0.1f};
constexpr vec3 END_BG_COLOR = {0.1f, 0.05f, 0.05f};
constexpr vec3 BUTTON_COLOR = {0.95f, 0.95f, 0.95f};
constexpr vec2 PLAYER_SIZE = {40.f, 40.f};
constexpr float HUD_TEXT_X = 20.f;
constexpr float HUD_TEXT_Y = 40.f;
constexpr float HUD_TEXT_SCALE = 0.5f;
constexpr vec3 HUD_TEXT_COLOR = {1.f, 1.f, 1.f};
constexpr float END_SCREEN_AFTER_MS = 10000.f;
}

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
  ScreenState &screen = registry.screenStates.components[0];
  screen.darken_screen_factor = 0.f;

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
  if (play_time_ms >= END_SCREEN_AFTER_MS) {
    show_end_screen();
    return true;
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

  if (registry.players.has(player_entity)) {
    const Player &player = registry.players.get(player_entity);
    renderer->text_draw_calls.push_back(
        {"HP: " + std::to_string(player.hp), HUD_TEXT_X, HUD_TEXT_Y,
         HUD_TEXT_SCALE, HUD_TEXT_COLOR});
  }
}

void WorldSystem::update_player_movement() {
  if (game_state != GameState::PLAYING || !registry.motions.has(player_entity)) {
    return;
  }

  Motion &motion = registry.motions.get(player_entity);
  const float x_dir = (movement_keys[3] ? 1.f : 0.f) - (movement_keys[2] ? 1.f : 0.f);
  const float y_dir = (movement_keys[1] ? 1.f : 0.f) - (movement_keys[0] ? 1.f : 0.f);
  motion.velocity = {x_dir * PLAYER_SPEED, y_dir * PLAYER_SPEED};
}

void WorldSystem::handle_collisions() { registry.collisions.clear(); }

bool WorldSystem::is_over() const { return bool(glfwWindowShouldClose(window)); }

void WorldSystem::on_key(int key, int, int action, int mod) {
  (void)mod;

  if (action == GLFW_RELEASE && key == GLFW_KEY_ESCAPE) {
    close_window();
    return;
  }

  if (key == GLFW_KEY_SPACE && action == GLFW_PRESS) {
    if (game_state == GameState::START_SCREEN || game_state == GameState::END_SCREEN)
      start_game();
    return;
  }

  if (game_state != GameState::PLAYING) {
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
      start_game();
    }
  }
}
