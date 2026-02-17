#define GL3W_IMPLEMENTATION
#include <gl3w.h>

// stdlib
#include <chrono>
#include <iostream>

// internal
#include "ai_system.hpp"
#include "animation_system.hpp"
#include "physics_system.hpp"
#include "interaction_system.hpp"
#include "render_system.hpp"
#include "world_system.hpp"
#include "gltf_loader.hpp"

using Clock = std::chrono::high_resolution_clock;

// Entry point
int main() {
  // global systems
  AISystem ai_system;
  WorldSystem world_system;
  RenderSystem renderer_system;
  PhysicsSystem physics_system;
  InteractionSystem interaction_system(&renderer_system);
  AnimationSystem animation_system;

  // initialize window
  GLFWwindow *window = world_system.create_window();
  if (!window) {
    // Time to read the error message
    std::cerr << "ERROR: Failed to create window.  Press any key to exit"
              << std::endl;
    getchar();
    return EXIT_FAILURE;
  }

  if (!world_system.start_and_load_sounds()) {
    std::cerr << "ERROR: Failed to start or load sounds." << std::endl;
  }

  // initialize the main systems
  renderer_system.init(window);
  
  // Load 3D scene
  if (!renderer_system.loadScene3D(models_path("scene.glb"))) {
    std::cerr << "WARNING: Could not load 3D scene" << std::endl;
  }
  
  world_system.init(&renderer_system);

  physics_system.init(&renderer_system);

  // variable timestep loop
  auto t = Clock::now();
  while (!world_system.is_over()) {

    // processes system messages, if this wasn't present the window would become
    // unresponsive
    glfwPollEvents();

    // calculate elapsed times in milliseconds from the previous iteration
    auto now = Clock::now();
    float elapsed_ms =
        (float)(std::chrono::duration_cast<std::chrono::microseconds>(now - t))
            .count() /
        1000;
    t = now;

    // CK: be mindful of the order of your systems and rearrange this list only
    // if necessary
    world_system.step(elapsed_ms);
    ai_system.step(elapsed_ms);
    physics_system.step(elapsed_ms);
    interaction_system.step();
    world_system.handle_collisions();
    animation_system.step(elapsed_ms);
    renderer_system.updateCamera(elapsed_ms);

    renderer_system.draw();
  }

  return EXIT_SUCCESS;
}
