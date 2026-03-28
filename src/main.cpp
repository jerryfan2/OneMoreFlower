#define GL3W_IMPLEMENTATION
#include <gl3w.h>

// stdlib
#include <chrono>
#include <iostream>

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_mixer.h>

// internal
#include "ai_system.hpp"
#include "animation_system.hpp"
#include "physics_system.hpp"
#include "render_system.hpp"
#include "world_system.hpp"

using Clock = std::chrono::high_resolution_clock;

// Entry point
int main() {
  SDL_SetMainReady();
  if (SDL_Init(SDL_INIT_AUDIO) < 0) {
    fprintf(stderr, "Failed to initialize SDL audio");
    return EXIT_FAILURE;
  }
  if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 512) < 0) {
    fprintf(stderr, "Failed to initialize SDL_mixer: %s", Mix_GetError());
    return EXIT_FAILURE;
  }

  // global systems
  AISystem ai_system;
  WorldSystem world_system;
  RenderSystem renderer_system;
  PhysicsSystem physics_system;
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

  // initialize the main systems
  renderer_system.init(window, &world_system);
  world_system.init(&renderer_system);
  physics_system.init(&renderer_system);

  ai_system.renderer_system = &renderer_system;

  // variable timestep loop
  auto t = Clock::now();
  while (!world_system.is_over()) {

    // processes system messages, if this wasn't present the window would become
    // unresponsive
    glfwPollEvents();

    int w, h;
    glfwGetFramebufferSize(window, &w, &h);
    if (w <= 0 || h <= 0) {
      SDL_Delay(10);
      continue;
    }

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
    
    if (!world_system.is_paused() && !world_system.isHitstopActive()) {
      if (world_system.should_run_enemy_ai()) {
        ai_system.step(elapsed_ms);
      }
      physics_system.step(elapsed_ms);
    }

    world_system.handle_collisions(elapsed_ms);
    if (!world_system.isHitstopActive()) {
      animation_system.step(elapsed_ms);
    }

    renderer_system.draw();
  }

  Mix_CloseAudio();
  SDL_Quit();

  return EXIT_SUCCESS;
}
