#include "pickup_system.hpp"
#include "tinyECS/registry.hpp"
#include <iostream>

void PickupSystem::step() {
    if (registry.players.entities.empty()) {
        return;
    }
    Entity player = registry.players.entities[0];
    
    for (Entity item : registry.pickupables.entities) {
        if (canPickup(player, item)) {
            if (registry.axes.has(item)) {
                std::cout << "Player is in range to pick up the axe!" << std::endl;
            }
        }
    }
}

bool PickupSystem::canPickup(Entity player, Entity item) const {
    if (!registry.motions.has(player) || !registry.motions.has(item)) {
        return false;
    }
    
    const Motion& player_motion = registry.motions.get(player);
    const Motion& item_motion = registry.motions.get(item);
    const Pickupable& pickupable = registry.pickupables.get(item);
    
    // Calculate squared distance
    vec3 diff = player_motion.position - item_motion.position;
    float dist_squared = glm::dot(diff, diff);
    float radius_squared = pickupable.radius * pickupable.radius;
    
    return dist_squared <= radius_squared;
}
