#include "animation_system.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include <vector>
void AnimationSystem::step(float elapsed_ms) {
  if (registry.deathTimers.entities.size() > 0)
    return;

  std::vector<Entity> entities_to_remove;
  // update each enitity
  for (Entity &e : registry.animations.entities) {
    Animation &entityAnimationComponent = registry.animations.get(e);
    entityAnimationComponent.elapsed_time_ms += elapsed_ms;

    if (entityAnimationComponent.elapsed_time_ms >=
        entityAnimationComponent.frame_time_ms) {
      entityAnimationComponent.elapsed_time_ms -=
          entityAnimationComponent.frame_time_ms;
      entityAnimationComponent.current_frame++;

      if (entityAnimationComponent.current_frame >=
          entityAnimationComponent.frames.size()) {

        if (entityAnimationComponent.loop) {
          entityAnimationComponent.current_frame = 0;
        } else {
          entityAnimationComponent.current_frame =
              entityAnimationComponent.frames.size() - 1;
          entities_to_remove.push_back(e);
        }
      }
      if (registry.renderRequests.has(e)) {
        RenderRequest &rr = registry.renderRequests.get(e);
        rr.used_texture = entityAnimationComponent
                              .frames[entityAnimationComponent.current_frame];
      }
    }
  };

  updateSpriteSheets(elapsed_ms);

  for (Entity e : entities_to_remove) {
    registry.remove_all_components_of(e);
  };
}

void AnimationSystem::updateSpriteSheets(float elapsed_ms) {
  for (Entity &e : registry.spriteSheets.entities) {
    SpriteSheet &ss = registry.spriteSheets.get(e);
    if (ss.is_finished) continue;

    ss.elapsed_time_ms += elapsed_ms;

    if (ss.elapsed_time_ms >= ss.frame_time_ms) {
      ss.elapsed_time_ms -= ss.frame_time_ms;
      
      if (ss.col + 1 >= ss.frame_count) {
        if (ss.loop) {
          ss.col = 0;
        } else {
          ss.is_finished = true;
        }
      } else {
        ss.col++;
      }
    }
  }
}
