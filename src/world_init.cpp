#include "world_init.hpp"
#include "common.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include <iostream>
#include <string>
#include <utility>

Entity createPlayer(RenderSystem *renderer, vec2 position) {
  (void)position;
  auto entity = Entity();

  registry.players.emplace(entity);
  Motion& motion = registry.motions.emplace(entity);
  motion.position = renderer->getInitialPlayerPosition();
  motion.speed = PLAYER_SPEED;

  Collidable& collidable_component = registry.collidables.emplace(entity);
  std::pair<vec3, vec3> bounding_boxes = renderer->getPlayerBoundingBoxes();
  collidable_component.bounding_box_min = bounding_boxes.first;
  collidable_component.bounding_box_max = bounding_boxes.second;

  return entity;
}

void initializeCollidables(RenderSystem* renderer) {
	// Add collidable components to all scene nodes except the player and axe
	for (const std::string collidable: COLLIDABLES) {
		int node_index = renderer->findNodeIndexByName(collidable);
		if (node_index >= 0) {
			if (!renderer->nodeHasMesh(node_index)) {
				std::cout << "Collidable: " << collidable << " does not have mesh" << std::endl;
				continue;
			}
			Entity entity = Entity();
			vec3 pos = renderer->getNodePosition(node_index);

			Motion& motion = registry.motions.emplace(entity);
			motion.position = pos;


			Collidable& collidable_component = registry.collidables.emplace(entity);
			std::pair<vec3, vec3> bounding_boxes = renderer->getNodeBoundingBoxes(node_index);
			collidable_component.bounding_box_min = bounding_boxes.first;
			collidable_component.bounding_box_max = bounding_boxes.second;

			std::cout << "Initialized collidable with id: " << entity << ", " << collidable << " at position (" << pos.x << ", " << pos.y << ", " << pos.z << ")" << std::endl;
			std::cout << "  Bounding box min: (" << collidable_component.bounding_box_min.x << ", " << collidable_component.bounding_box_min.y << ", " << collidable_component.bounding_box_min.z << ")" << std::endl;
			std::cout << "  Bounding box max: (" << collidable_component.bounding_box_max.x << ", " << collidable_component.bounding_box_max.y << ", " << collidable_component.bounding_box_max.z << ")" << std::endl;
		}
		else {
			std::cout << "Could not find collidable: " << collidable << " in scene" << std::endl;
		}

	}
}
