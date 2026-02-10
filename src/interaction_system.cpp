#include "interaction_system.hpp"
#include "audio_system.hpp"
#include "tinyECS/registry.hpp"
#include <iostream>
#include <limits>

void InteractionSystem::step() {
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

bool InteractionSystem::findClosestInRange(const std::vector<Entity>& entities,
                                            vec3 click_world_pos, float max_click_dist_sq,
                                            Entity& result) const {
    if (registry.players.entities.empty()) return false;
    Entity player = registry.players.entities[0];
    if (!registry.motions.has(player)) return false;
    const Motion& player_motion = registry.motions.get(player);

    float closest_dist_sq = max_click_dist_sq;
    bool found = false;

    for (Entity entity : entities) {
        if (!registry.motions.has(entity)) continue;
        const Motion& entity_motion = registry.motions.get(entity);

        float radius = 0.f;
        if (registry.pickupables.has(entity))
            radius = registry.pickupables.get(entity).radius;
        else if (registry.breakables.has(entity))
            radius = registry.breakables.get(entity).radius;
        else
            continue;

        // Check if player is within range of item
        vec3 player_diff = player_motion.position - entity_motion.position;
        float player_dist_sq = glm::dot(player_diff, player_diff);
        if (player_dist_sq > radius * radius) continue;

        // Check if click is within range of item
        vec2 click_diff = vec2(entity_motion.position) - vec2(click_world_pos);
        float click_dist_sq = glm::dot(click_diff, click_diff);

        if (click_dist_sq < closest_dist_sq) {
            result = entity;
            closest_dist_sq = click_dist_sq;
            found = true;
        }
    }
    return found;
}

void InteractionSystem::tryPickupItem(vec3 click_world_pos) {
    Entity closest_item;
    float max_dist_sq = MAX_INTERACTION_DISTANCE_SMALL * MAX_INTERACTION_DISTANCE_SMALL;

    if (!findClosestInRange(registry.pickupables.entities, click_world_pos, max_dist_sq, closest_item)) {
        return;
    }

    Entity player = registry.players.entities[0];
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
        audioSystem.playSound("pickup");
    } else {
        std::cout << "Picked up a non-flower item!" << std::endl;
        int node_index = registry.pickupables.get(closest_item).node_index;
        registry.pickupables.remove(closest_item);

        Held& held = registry.held.emplace(closest_item);
        held.offset = vec3(0.5f, 0.5f, 0.0f);
        held.node_index = node_index;
    }
}

void InteractionSystem::tryBreakItem(vec3 click_world_pos) {
    // Check if the player is holding an axe
    bool holding_axe = false;
    for (Entity held_entity : registry.held.entities) {
        if (registry.axes.has(held_entity)) {
            holding_axe = true;
            break;
        }
    }
    if (!holding_axe) {
        return;
    }

    Entity closest_breakable;
    float max_dist_sq = MAX_INTERACTION_DISTANCE_MED * MAX_INTERACTION_DISTANCE_MED;

    if (findClosestInRange(registry.breakables.entities, click_world_pos, max_dist_sq, closest_breakable)) {
        Breakable& breakable = registry.breakables.get(closest_breakable);
        if (breakable.node_index >= 0) {
            renderer->hideNode(breakable.node_index);
        }
        registry.remove_all_components_of(closest_breakable);
        audioSystem.playSound("wood_smash");
        std::cout << "Broke a fence!" << std::endl;
    } else {
        std::cout << "DEBUG: tryBreakItem - No breakable found in range" << std::endl;
    }
}
