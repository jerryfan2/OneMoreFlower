#include "pickup_system.hpp"
#include "tinyECS/registry.hpp"
#include <iostream>
#include <limits>

void PickupSystem::step() {
    if (registry.players.entities.empty()) {
        return;
    }
    Entity player = registry.players.entities[0];
    
    if (!registry.motions.has(player)) {
        return;
    }
    const Motion& player_motion = registry.motions.get(player);
    
    // Update positions of held items to follow the player
    for (Entity item : registry.held.entities) {
        if (!registry.motions.has(item)) continue;
        
        const Held& held = registry.held.get(item);
        Motion& item_motion = registry.motions.get(item);
        
        item_motion.position = player_motion.position + held.offset;
    }
}

float PickupSystem::getDistanceSquared(Entity a, Entity b) const {
    if (!registry.motions.has(a) || !registry.motions.has(b)) {
        return -1.0f;
    }
    
    const Motion& motion_a = registry.motions.get(a);
    const Motion& motion_b = registry.motions.get(b);
    vec3 diff = motion_a.position - motion_b.position;
    return glm::dot(diff, diff);
}

bool PickupSystem::canPickup(Entity player, Entity item) const {
    if (!registry.pickupables.has(item)) {
        return false;
    }
    
    float dist_squared = getDistanceSquared(player, item);
    if (dist_squared < 0) {
        return false;
    }
    
    const Pickupable& pickupable = registry.pickupables.get(item);
    float radius_squared = pickupable.radius * pickupable.radius;
    
    return dist_squared <= radius_squared;
}

void PickupSystem::tryPickupItem() {
    if (registry.players.entities.empty()) {
        return;
    }
    Entity player = registry.players.entities[0];
    
    // Find the closest pickupable item in range
    Entity closest_item;
    float closest_dist_squared = std::numeric_limits<float>::max();
    bool found = false;
    
    for (Entity item : registry.pickupables.entities) {
        if (!canPickup(player, item)) continue;
        
        float dist_squared = getDistanceSquared(player, item);
        if (dist_squared >= 0 && dist_squared < closest_dist_squared) {
            closest_item = item;
            closest_dist_squared = dist_squared;
            found = true;
        }
    }
    
    if (found) {
        // Get node_index before removing Pickupable
        int node_index = registry.pickupables.get(closest_item).node_index;
        
        registry.pickupables.remove(closest_item);
        
        Held& held = registry.held.emplace(closest_item);
        held.offset = vec3(0.5f, 0.5f, 0.0f);
        held.node_index = node_index;
    }
}

