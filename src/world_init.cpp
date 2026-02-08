#include "world_init.hpp"
#include "common.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include <iostream>

Entity createPlayer(RenderSystem *renderer, vec2 position) {
  (void)position;
  auto entity = Entity();

  registry.players.emplace(entity);
  Motion& motion = registry.motions.emplace(entity);
  motion.position = renderer->getInitialPlayerPosition();

  return entity;
}
