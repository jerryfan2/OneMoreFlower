#include "axe.hpp"
#include "tinyECS/registry.hpp"
#include <iostream>

int findAxeNodeIndex(RenderSystem* renderer) {
    return renderer->findNodeIndexByName("ax");
}

vec3 getAxePosition() {
    if (!registry.axes.entities.empty()) {
        Entity axe = registry.axes.entities[0];
        if (registry.motions.has(axe)) {
            return registry.motions.get(axe).position;
        }
    }
    return vec3(0.0f);
}

vec3 getAxeInitialPosition(RenderSystem* renderer) {
    int axe_index = findAxeNodeIndex(renderer);
    if (axe_index >= 0) {
        return renderer->getNodePosition(axe_index);
    }
    return vec3(0.0f);
}

Entity createAxe(RenderSystem* renderer, int node_index) {
    auto entity = Entity();
    
    Axe& axe = registry.axes.emplace(entity);
    axe.node_index = node_index;
    
    Motion& motion = registry.motions.emplace(entity);
    motion.position = getAxeInitialPosition(renderer);
    motion.velocity = vec3(0.0f);
    motion.speed = 0.0f;
    
    Pickupable& pickupable = registry.pickupables.emplace(entity);
    pickupable.radius = 1.0f;
    pickupable.node_index = node_index;
    
    std::cout << "Created axe entity at position (" 
              << motion.position.x << ", " 
              << motion.position.y << ", " 
              << motion.position.z << ")" << std::endl;
    
    return entity;
}

void initializeAxe(RenderSystem* renderer) {
    int axe_index = findAxeNodeIndex(renderer);
    
    if (axe_index >= 0) {
        std::cout << "Found axe in scene" << std::endl;
        createAxe(renderer, axe_index);
    } else {
        std::cout << "No axe found in scene" << std::endl;
    }
}
