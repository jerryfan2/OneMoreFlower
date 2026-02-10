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
        std::cout << "DEBUG: canPickup - item not in pickupables" << std::endl;
        return false;
    }

    float dist_squared = getDistanceSquared(player, item);
    if (dist_squared < 0) {
        std::cout << "DEBUG: canPickup - getDistanceSquared returned negative" << std::endl;
        return false;
    }

    const Pickupable& pickupable = registry.pickupables.get(item);
    float radius_squared = pickupable.radius * pickupable.radius;

    std::cout << "DEBUG: canPickup - dist_squared=" << dist_squared << ", radius_squared=" << radius_squared << std::endl;
    return dist_squared <= radius_squared;
}

void PickupSystem::tryPickupItem(vec3 click_world_pos) {
    std::cout << "DEBUG: tryPickupItem called" << std::endl;
    
    if (registry.players.entities.empty()) {
        std::cout << "DEBUG: No players found, exiting" << std::endl;
        return;
    }
    Entity player = registry.players.entities[0];
    std::cout << "DEBUG: Player found" << std::endl;

    Entity closest_item;
    float closest_dist_squared = std::numeric_limits<float>::max();
    bool found = false;

    for (Entity item : registry.pickupables.entities) {
        std::cout << "DEBUG: Checking item" << std::endl;
        
        if (!canPickup(player, item)) {
            std::cout << "DEBUG: Cannot pickup item" << std::endl;
            continue;
        }
        if (!registry.motions.has(item)) {
            std::cout << "DEBUG: Item has no motion" << std::endl;
            continue;
        }

        const Motion& item_motion = registry.motions.get(item);
        vec3 diff = item_motion.position - click_world_pos;
        float click_dist_sq = glm::dot(diff, diff);

        // Update the item if we found something closer than the closest so far
        if (click_dist_sq < closest_dist_squared) {
            closest_item = item;
            closest_dist_squared = click_dist_sq;
            found = true;
            std::cout << "DEBUG: New closest item found" << std::endl;
        }
    }

    std::cout << "DEBUG: Item found = " << found << std::endl;
    if (found) {
        if (registry.flowers.has(closest_item)) {
            std::cout << "Picked up a flower!" << std::endl;
            Flower& flower = registry.flowers.get(closest_item);
            if (flower.node_index >= 0) {
                renderer->hideNode(flower.node_index);

                // TODO: REMOVE THIS HARDCODE HACK
                std::vector<int> mesh_nodes = renderer->findAllNodeIndicesByName("floawer_Custom_0");
                for (int idx : mesh_nodes) {
                    renderer->hideNode(idx);
                }
            }
            registry.players.get(player).flowers_collected++;
            registry.remove_all_components_of(closest_item);
        } else {
            std::cout << "Picked up a non-flower item!" << std::endl;
            int node_index = registry.pickupables.get(closest_item).node_index;
            registry.pickupables.remove(closest_item);

            Held& held = registry.held.emplace(closest_item);
            held.offset = vec3(0.5f, 0.5f, 0.0f);
            held.node_index = node_index;
        }
    }
    std::cout << "DEBUG: tryPickupItem finished" << std::endl;
}

void PickupSystem::tryBreakItem(vec3 click_world_pos) {
    if (registry.players.entities.empty()) return;
    Entity player = registry.players.entities[0];
    if (!registry.motions.has(player)) return;

    // Check if the player is holding an axe
    bool holding_axe = false;
    for (Entity held_entity : registry.held.entities) {
        if (registry.axes.has(held_entity)) {
            holding_axe = true;
            break;
        }
    }
    if (!holding_axe) return;

    const Motion& player_motion = registry.motions.get(player);

    // Find the closest breakable entity near the click that is within range of the player
    Entity closest_breakable;
    float closest_click_dist_sq = std::numeric_limits<float>::max();
    bool found = false;

    for (Entity entity : registry.breakables.entities) {
        if (!registry.motions.has(entity)) continue;

        const Breakable& breakable = registry.breakables.get(entity);
        const Motion& entity_motion = registry.motions.get(entity);

        // Check if player is close enough to the breakable
        vec3 player_diff = player_motion.position - entity_motion.position;
        float player_dist_sq = glm::dot(player_diff, player_diff);
        float radius_sq = breakable.radius * breakable.radius;
        if (player_dist_sq > radius_sq) continue;

        // Check how close the click is to this breakable
        vec3 click_diff = entity_motion.position - click_world_pos;
        float click_dist_sq = glm::dot(click_diff, click_diff);

        if (click_dist_sq < closest_click_dist_sq) {
            closest_breakable = entity;
            closest_click_dist_sq = click_dist_sq;
            found = true;
        }
    }

    if (found) {
        Breakable& breakable = registry.breakables.get(closest_breakable);
        if (breakable.node_index >= 0) {
            renderer->hideNode(breakable.node_index);
        }
        registry.remove_all_components_of(closest_breakable);
        std::cout << "Broke a fence!" << std::endl;
    }
}
