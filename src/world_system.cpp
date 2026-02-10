// Header
#include "world_system.hpp"
#include "GLFW/glfw3.h"
#include "common.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include "world_init.hpp"
#include "axe.hpp"
#include "flower.hpp"
#include "pickup_system.hpp"
#include "audio_system.hpp"

// stlib
#include <cassert>
#include <iostream>
#include <sstream>

// create the world
WorldSystem::WorldSystem() {
  // seeding rng with random device
  rng = std::default_random_engine(std::random_device()());
}

WorldSystem::~WorldSystem() {
  // Destroy music components
  if (background_music != nullptr)
    Mix_FreeMusic(background_music);
  if (jump_sound != nullptr)
    Mix_FreeChunk(jump_sound);
  audioSystem.cleanup();
  Mix_CloseAudio();

  // Destroy all created components
  registry.clear_all_components();

  // Close the window
  glfwDestroyWindow(window);
}

// Debugging
namespace {
void glfw_err_cb(int error, const char *desc) {
  std::cerr << error << ": " << desc << std::endl;
}
} // namespace

// call to close the window, wrapper around GLFW commands
void WorldSystem::close_window() {
  glfwSetWindowShouldClose(window, GLFW_TRUE);
}

// World initialization
GLFWwindow *WorldSystem::create_window() {

  ///////////////////////////////////////
  // Initialize GLFW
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

  // Create the main window
  window = glfwCreateWindow(WINDOW_WIDTH_PX, WINDOW_HEIGHT_PX,
                            "My Game", nullptr, nullptr);
  if (window == nullptr) {
    std::cerr << "ERROR: Failed to glfwCreateWindow in world_system.cpp"
              << std::endl;
    return nullptr;
  }

  // Setting callbacks to member functions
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

bool WorldSystem::start_and_load_sounds() {

  //////////////////////////////////////
  // Loading music and sounds with SDL
  if (SDL_Init(SDL_INIT_AUDIO) < 0) {
    fprintf(stderr, "Failed to initialize SDL Audio");
    return false;
  }

  if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) == -1) {
    fprintf(stderr, "Failed to open audio device");
    return false;
  }

  background_music = Mix_LoadMUS(audio_path("debussy.wav").c_str());
  jump_sound = Mix_LoadWAV(audio_path("invader_hit.wav").c_str());  // reusing as jump sound

  if (background_music == nullptr) {
    fprintf(stderr, "Failed to load background music: %s\n",
            audio_path("debussy.wav").c_str());
    return false;
  }

  audioSystem.loadSound("wood_smash", "wood_smash.mp3");

  return true;
}

void WorldSystem::init(RenderSystem *renderer_arg) {

  this->renderer = renderer_arg;

  // start playing background music indefinitely
  Mix_VolumeMusic(MIX_MAX_VOLUME / 5);
  Mix_PlayMusic(background_music, -1);

  // Set all states to default
  restart_game();
}

// Update our game world
bool WorldSystem::step(float elapsed_ms_since_last_update) {

  // Check if game should end (flower score == 1)
  if (!game_ended && !registry.players.entities.empty()) {
    Entity player = registry.players.entities[0];
    if (registry.players.has(player)) {
      if (registry.players.get(player).flowers_collected == 1) {
        game_ended = true;
        game_ended_time = 0.0f;
      }
    }
  }

  if (game_ended) {
    game_ended_time += elapsed_ms_since_last_update;
    
    // Stop moving
    if (!registry.players.entities.empty()) {
      Entity player = registry.players.entities[0];
      if (registry.motions.has(player)) {
        registry.motions.get(player).velocity = {0.0f, 0.0f, 0.0f};
      }
    }
    
    // 3 second fade out
    float fade_duration = 3000.0f; 
    float fade_factor = glm::min(1.0f, game_ended_time / fade_duration);
    
    ScreenState &screen = registry.screenStates.components[0];
    screen.darken_screen_factor = fade_factor;
    
    glfwSetWindowTitle(window, "Game End!");
  } else {
    int score = 0;
    if (!registry.players.entities.empty()) {
      Entity player = registry.players.entities[0];
      score = registry.players.get(player).flowers_collected;
    }
    glfwSetWindowTitle(window, ("One More Flower - Flowers: " + std::to_string(score)).c_str());
  }

  // Remove debug info from the last step
  while (registry.debugComponents.entities.size() > 0)
    registry.remove_all_components_of(registry.debugComponents.entities.back());

  // Handle screen state (for vignette effect)
  assert(registry.screenStates.components.size() <= 1);
  ScreenState &screen = registry.screenStates.components[0];

  float min_counter_ms = 3000.f;
  for (Entity entity : registry.deathTimers.entities) {
    DeathTimer &counter = registry.deathTimers.get(entity);
    counter.counter_ms -= elapsed_ms_since_last_update;
    if (counter.counter_ms < min_counter_ms) {
      min_counter_ms = counter.counter_ms;
    }
  }

  // Only darken for death timers if game hasn't ended
  if (!game_ended && min_counter_ms < 3000.f) {
    screen.darken_screen_factor = 1 - min_counter_ms / 3000;
  }

  return true;
}

// Reset the world state to its initial state
void WorldSystem::restart_game() {

  // Debugging for memory/component leaks
  registry.list_all_components();

  // Reset game ended state
  game_ended = false;
  game_ended_time = 0.0f;

  // Remove all entities that we created
  while (registry.motions.entities.size() > 0)
    registry.remove_all_components_of(registry.motions.entities.back());

  while (registry.deathTimers.entities.size() > 0)
    registry.remove_all_components_of(registry.deathTimers.entities.back());

  // debugging for memory/component leaks
  registry.list_all_components();

  // Create the player in the center of the screen
  player_entity = createPlayer(renderer, vec2(WINDOW_WIDTH_PX / 2.f, WINDOW_HEIGHT_PX / 2.f));
  
  // Initialize the axe from the scene
  initializeAxe(renderer);

  // Initialize flowers from the scene
  initializeFlowers(renderer);

  // Initialize plane, trees, fences, house to be collidable
  initializeCollidables(renderer);

  // Tag fences as breakable (must run after initializeCollidables)
  initializeBreakables(renderer);
}

// Handle collisions (simplified for now)
void WorldSystem::handle_collisions() {
  // Clear all collisions from this simulation step
  registry.collisions.clear();
}

// Should the game be over ?
bool WorldSystem::is_over() const {
  return bool(glfwWindowShouldClose(window));
}

void WorldSystem::on_key(int key, int, int action, int mod) {
  (void)mod;

  // Disable input if game has ended (except ESC to close)
  if (game_ended && key != GLFW_KEY_ESCAPE) {
    return;
  }

  if (!registry.players.entities.empty()) {
    Entity player = registry.players.entities[0];
    if (registry.motions.has(player)) {
      Motion& motion = registry.motions.get(player);
      float speed = motion.speed;

      if (key == GLFW_KEY_W) {
        if (action == GLFW_PRESS) motion.velocity.z = -speed;
        else if (action == GLFW_RELEASE && motion.velocity.z < 0) motion.velocity.z = 0;
      }
      if (key == GLFW_KEY_S) {
        if (action == GLFW_PRESS) motion.velocity.z = speed;
        else if (action == GLFW_RELEASE && motion.velocity.z > 0) motion.velocity.z = 0;
      }
      if (key == GLFW_KEY_A) {
        if (action == GLFW_PRESS) motion.velocity.x = -speed;
        else if (action == GLFW_RELEASE && motion.velocity.x < 0) motion.velocity.x = 0;
      }
      if (key == GLFW_KEY_D) {
        if (action == GLFW_PRESS) motion.velocity.x = speed;
        else if (action == GLFW_RELEASE && motion.velocity.x > 0) motion.velocity.x = 0;
      }

      if (key == GLFW_KEY_SPACE && action == GLFW_PRESS) {
        if (jump_sound != nullptr) Mix_PlayChannel(-1, jump_sound, 0);
      }
    }
  }

  if (action == GLFW_RELEASE && key == GLFW_KEY_ESCAPE) close_window();
  if (action == GLFW_RELEASE && key == GLFW_KEY_R) restart_game();
}

void WorldSystem::on_mouse_move(vec2 mouse_position) {
  // Record the current mouse position
  mouse_pos_x = mouse_position.x;
  mouse_pos_y = mouse_position.y;
}

void WorldSystem::on_mouse_button_pressed(int button, int action, int mods) {
  (void)mods; // unused for now
  
  if (action == GLFW_PRESS) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
      vec3 click_world_pos = renderer->screenToWorldXZ(mouse_pos_x, mouse_pos_y);
      PickupSystem pickup_system(renderer);
      pickup_system.tryPickupItem(click_world_pos);
      pickup_system.tryBreakItem(click_world_pos);
    }
  }
}
