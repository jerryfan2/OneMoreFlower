#include "flower.hpp"
#include "tinyECS/registry.hpp"
#include <iostream>

void initializeFlowers(RenderSystem* renderer) {
    // Find all nodes whose name contains "flower"
    // TODO: FIX THIS HARDCODED HACK
    std::vector<int> flower_nodes = renderer->findAllNodeIndicesByName("floawer_Custom_0");

    for (int node_index : flower_nodes) {
        auto entity = Entity();

        Flower& flower = registry.flowers.emplace(entity);
        flower.node_index = node_index;

        Motion& motion = registry.motions.emplace(entity);
        motion.position = renderer->getNodePosition(node_index);
        motion.velocity = vec3(0.0f);
        motion.speed = 0.0f;

        Pickupable& pickupable = registry.pickupables.emplace(entity);
        pickupable.radius = 2.f;
        pickupable.node_index = node_index;
    }
}
