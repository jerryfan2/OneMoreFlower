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
  motion.ground_y = motion.position.y;
  motion.speed = PLAYER_SPEED;

  Collidable& collidable_component = registry.collidables.emplace(entity);
  std::pair<vec3, vec3> bounding_boxes = renderer->getPlayerBoundingBoxes();
  collidable_component.bounding_box_min = bounding_boxes.first;
  collidable_component.bounding_box_max = bounding_boxes.second;

  return entity;
}

void initializeCollidables(RenderSystem* renderer) {
	int player_node = renderer->getPlayerNodeIndex();
	int axe_node = renderer->findNodeIndexByName("ax");

	for (size_t i = 0; i < renderer->getNodeCount(); i++) {
		int node_index = static_cast<int>(i);

		if (node_index == player_node || node_index == axe_node) continue;
		if (!renderer->nodeHasMesh(node_index)) continue;

		std::string name = renderer->getNodeName(node_index);
		std::string name_lower = name;
		for (char& c : name_lower) c = tolower(c);
		if (name_lower.find("floor") != std::string::npos ||
		    name_lower.find("ground") != std::string::npos ||
		    name_lower.find("plane") != std::string::npos) continue;

		Entity entity = Entity();
		vec3 pos = renderer->getNodePosition(node_index);

		Motion& motion = registry.motions.emplace(entity);
		motion.position = pos;

		Collidable& collidable_component = registry.collidables.emplace(entity);
		std::pair<vec3, vec3> bounding_boxes = renderer->getNodeBoundingBoxes(node_index);
		collidable_component.bounding_box_min = bounding_boxes.first;
		collidable_component.bounding_box_max = bounding_boxes.second;

	}
}

void initializeBreakables(RenderSystem* renderer) {
	for (size_t i = 0; i < renderer->getNodeCount(); i++) {
		int node_index = static_cast<int>(i);
		if (!renderer->nodeHasMesh(node_index)) continue;

		std::string name = renderer->getNodeName(node_index);
		std::string name_lower = name;
		for (char& c : name_lower) c = tolower(c);

		if (name_lower.find("gate") == std::string::npos) continue;

		// Find the collidable entity that already exists for this node position
		vec3 pos = renderer->getNodePosition(node_index);
		for (Entity entity : registry.collidables.entities) {
			if (!registry.motions.has(entity)) continue;
			if (registry.breakables.has(entity)) continue;
			const Motion& motion = registry.motions.get(entity);
			if (glm::distance(motion.position, pos) < 0.01f) {
				std::cout << "Tagging entity at node " << node_index << " as breakable." << std::endl;
				Breakable& breakable = registry.breakables.emplace(entity);
				breakable.node_index = node_index;
				breakable.radius = 3.0f;
				break;
			}
		}
	}
}
