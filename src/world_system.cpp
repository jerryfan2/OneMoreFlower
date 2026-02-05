// Header
#include "world_system.hpp"
#include "GLFW/glfw3.h"
#include "common.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include "world_init.hpp"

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

  background_music = Mix_LoadMUS(audio_path("music.wav").c_str());
  jump_sound = Mix_LoadWAV(audio_path("invader_hit.wav").c_str());  // reusing as jump sound

  if (background_music == nullptr) {
    fprintf(stderr, "Failed to load background music: %s\n",
            audio_path("music.wav").c_str());
    return false;
  }

  return true;
}

void WorldSystem::init(RenderSystem *renderer_arg) {

  this->renderer = renderer_arg;

  // start playing background music indefinitely
  std::cout << "Starting music..." << std::endl;
  Mix_PlayMusic(background_music, -1);

  // Set all states to default
  restart_game();
}

// Update our game world
bool WorldSystem::step(float elapsed_ms_since_last_update) {

  // Update window title
  glfwSetWindowTitle(window, "One More Flower");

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

  screen.darken_screen_factor = 1 - min_counter_ms / 3000;

  // Update camera to follow player
  updateCameraPosition();

  return true;
}

// Reset the world state to its initial state
void WorldSystem::restart_game() {

  std::cout << "Restarting..." << std::endl;

  // Debugging for memory/component leaks
  registry.list_all_components();

  // Remove all entities that we created
  while (registry.motions.entities.size() > 0)
    registry.remove_all_components_of(registry.motions.entities.back());

  while (registry.deathTimers.entities.size() > 0)
    registry.remove_all_components_of(registry.deathTimers.entities.back());

  // debugging for memory/component leaks
  registry.list_all_components();

  // Create the 3D forest scene
  createForestScene(renderer);

  // Create the player at the center of the scene
  player_entity = createPlayer(renderer, vec3(0.f, 0.f, 0.f));
  
  // Initialize camera position relative to player
  updateCameraPosition();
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

// on key callback - WASD movement
void WorldSystem::on_key(int key, int, int action, int mod) {

  // Get player motion if player exists
  if (!registry.players.entities.empty()) {
    Entity player = registry.players.entities[0];
    if (registry.motions.has(player)) {
      Motion &motion = registry.motions.get(player);
      Player &player_comp = registry.players.get(player);

      // WASD movement on XZ plane (3D ground plane)
      if (key == GLFW_KEY_W) {
        if (action == GLFW_PRESS) {
          motion.velocity.z = -PLAYER_SPEED;  // Forward (negative Z)
        } else if (action == GLFW_RELEASE) {
          if (motion.velocity.z < 0) motion.velocity.z = 0;
        }
      }
      if (key == GLFW_KEY_S) {
        if (action == GLFW_PRESS) {
          motion.velocity.z = PLAYER_SPEED;   // Backward (positive Z)
        } else if (action == GLFW_RELEASE) {
          if (motion.velocity.z > 0) motion.velocity.z = 0;
        }
      }
      if (key == GLFW_KEY_A) {
        if (action == GLFW_PRESS) {
          motion.velocity.x = -PLAYER_SPEED;  // Left (negative X)
        } else if (action == GLFW_RELEASE) {
          if (motion.velocity.x < 0) motion.velocity.x = 0;
        }
      }
      if (key == GLFW_KEY_D) {
        if (action == GLFW_PRESS) {
          motion.velocity.x = PLAYER_SPEED;   // Right (positive X)
        } else if (action == GLFW_RELEASE) {
          if (motion.velocity.x > 0) motion.velocity.x = 0;
        }
      }

      // Space for jump
      if (key == GLFW_KEY_SPACE && action == GLFW_PRESS) {
        if (player_comp.is_grounded) {
          motion.velocity.y = JUMP_VELOCITY;
          player_comp.is_grounded = false;
          if (jump_sound != nullptr) {
            Mix_PlayChannel(-1, jump_sound, 0);
          }
        }
      }
    }
  }

  // exit game w/ ESC
  if (action == GLFW_RELEASE && key == GLFW_KEY_ESCAPE) {
    close_window();
  }

  // Resetting game
  if (action == GLFW_RELEASE && key == GLFW_KEY_R) {
    restart_game();
  }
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
      std::cout << "Mouse click at (" << mouse_pos_x << ", " << mouse_pos_y << ")" << std::endl;
    } else if (button == GLFW_MOUSE_BUTTON_RIGHT) {
      std::cout << "Right mouse click at (" << mouse_pos_x << ", " << mouse_pos_y << ")" << std::endl;
    }
  }
}

void WorldSystem::updateCameraPosition() {
  if (!registry.players.entities.empty()) {
    Entity player = registry.players.entities[0];
    if (registry.motions.has(player)) {
      Motion &motion = registry.motions.get(player);
      
      // Offset to the right (positive X) and behind (positive Z), closer to player
      vec3 camera_offset = vec3(8.f, 8.f, 8.f); 
      
      renderer->camera.target = motion.position + vec3(0.f, 0.5f, 0.f);  // Look at player's center
      renderer->camera.position = motion.position + camera_offset;
    }
  }
}
