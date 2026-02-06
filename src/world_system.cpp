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

  // Update held items to follow their holders
  updateHeldItems();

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
        if (registry.gravityObjects.has(player) && registry.gravityObjects.get(player).is_grounded) {
          motion.velocity.y = JUMP_VELOCITY;
          registry.gravityObjects.get(player).is_grounded = false;
          if (jump_sound != nullptr) {
            Mix_PlayChannel(-1, jump_sound, 0);
          }
        }
      }
      
      // Q to drop held item
      if (key == GLFW_KEY_Q && action == GLFW_PRESS) {
        // Find any item held by this player and drop it
        for (Entity entity : registry.heldItems.entities) {
          HeldItem& held = registry.heldItems.get(entity);
          if (held.holder == player) {
            std::cout << "Dropped item with Q!" << std::endl;
            
            // Remove HeldItem component
            registry.heldItems.remove(entity);
            
            // Add back gravity so it falls
            registry.gravityObjects.emplace(entity);
            
            // Add back pickupable so it can be picked up again
            Pickupable& pickupable = registry.pickupables.emplace(entity);
            pickupable.pickup_radius = 4.0f;
            
            break;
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
      // Try to pick up a nearby pickupable object
      tryPickupObject();
    }
  }
}

void WorldSystem::tryPickupObject() {
  // Get player position
  if (registry.players.entities.empty()) return;
  Entity player = registry.players.entities[0];
  if (!registry.motions.has(player)) return;
  Motion& player_motion = registry.motions.get(player);
  
  // Convert mouse position to normalized device coordinates (-1 to 1)
  float ndc_x = (2.0f * mouse_pos_x) / WINDOW_WIDTH_PX - 1.0f;
  float ndc_y = 1.0f - (2.0f * mouse_pos_y) / WINDOW_HEIGHT_PX;
  
  // Create ray from camera through mouse position
  mat4 projection = renderer->createProjectionMatrix3D();
  mat4 view = renderer->createViewMatrix();
  mat4 inv_vp = glm::inverse(projection * view);
  
  // Near and far points in NDC
  vec4 ray_near_ndc = vec4(ndc_x, ndc_y, -1.0f, 1.0f);
  vec4 ray_far_ndc = vec4(ndc_x, ndc_y, 1.0f, 1.0f);
  
  // Transform to world space
  vec4 ray_near_world = inv_vp * ray_near_ndc;
  vec4 ray_far_world = inv_vp * ray_far_ndc;
  ray_near_world /= ray_near_world.w;
  ray_far_world /= ray_far_world.w;
  
  vec3 ray_origin = vec3(ray_near_world);
  vec3 ray_dir = glm::normalize(vec3(ray_far_world) - vec3(ray_near_world));
  
  // Check intersection with all pickupable objects
  Entity closest_entity;
  float closest_dist = 999999.f;
  bool found = false;
  
  for (Entity entity : registry.pickupables.entities) {
    if (!registry.motions.has(entity)) continue;
    Motion& obj_motion = registry.motions.get(entity);
    
    // Simple sphere intersection test - use larger radius for easier clicking
    vec3 obj_center = obj_motion.position;
    float obj_radius = 1.5f;  // Fixed radius for easier clicking
    
    // Ray-sphere intersection
    vec3 oc = ray_origin - obj_center;
    float a = glm::dot(ray_dir, ray_dir);
    float b = 2.0f * glm::dot(oc, ray_dir);
    float c = glm::dot(oc, oc) - obj_radius * obj_radius;
    float discriminant = b * b - 4 * a * c;
    
    if (discriminant >= 0) {
      float t = (-b - sqrt(discriminant)) / (2.0f * a);
      if (t > 0 && t < closest_dist) {
        closest_dist = t;
        closest_entity = entity;
        found = true;
      }
    }
  }
  
  if (found) {
    // Check if player is close enough
    Motion& obj_motion = registry.motions.get(closest_entity);
    Pickupable& pickupable = registry.pickupables.get(closest_entity);
    
    float distance = glm::length(player_motion.position - obj_motion.position);
    
    if (distance <= pickupable.pickup_radius) {
      std::cout << "Picked up object!" << std::endl;
      
      // Remove pickupable and gravity components (no longer on ground)
      registry.pickupables.remove(closest_entity);
      if (registry.gravityObjects.has(closest_entity)) {
        registry.gravityObjects.remove(closest_entity);
      }
      
      // Add HeldItem component to attach it to the player
      HeldItem& held = registry.heldItems.emplace(closest_entity);
      held.holder = player;
      held.offset = vec3(0.f, 0.f, -0.9f);  // Offset to the side and up from player
      held.rotation_offset = 90.f;   // Y-axis: rotate to face forward
      held.pitch_offset = -45.f;     // X-axis: tilt blade forward (like holding an axe)
      
      // Set velocity to zero
      obj_motion.velocity = vec3(0.f);
    } else {
      std::cout << "Too far to pick up! Distance: " << distance << ", need: " << pickupable.pickup_radius << std::endl;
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

void WorldSystem::updateHeldItems() {
  for (Entity entity : registry.heldItems.entities) {
    if (!registry.motions.has(entity)) continue;
    
    HeldItem& held = registry.heldItems.get(entity);
    
    // Check if holder still exists and has motion
    if (!registry.motions.has(held.holder)) continue;
    
    Motion& item_motion = registry.motions.get(entity);
    Motion& holder_motion = registry.motions.get(held.holder);
    
    // Calculate rotated offset based on holder's facing direction
    float angle = holder_motion.angle;
    vec3 rotated_offset;
    rotated_offset.x = held.offset.x * cos(angle) - held.offset.z * sin(angle);
    rotated_offset.y = held.offset.y;
    rotated_offset.z = held.offset.x * sin(angle) + held.offset.z * cos(angle);
    
    // Update item position to follow holder
    item_motion.position = holder_motion.position + rotated_offset;
    item_motion.angle = holder_motion.angle + held.rotation_offset;  // Add item's own rotation
  }
}
