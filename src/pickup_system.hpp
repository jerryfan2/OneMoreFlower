#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "tinyECS/components.hpp"
#include "render_system.hpp"

// System that handles picking up items
class PickupSystem {
public:
    PickupSystem(RenderSystem* renderer) : renderer(renderer) {}

    // Check for and handle pickups each frame
    void step();

    // Check if player is within pickup range of an entity
    // Returns true if the entity can be picked up
    bool canPickup(Entity player, Entity item) const;

    // Try to pick up the item at the clicked world position
    void tryPickupItem(vec3 click_world_pos);

    // Try to break a breakable item (e.g. fence) at the clicked world position
    void tryBreakItem(vec3 click_world_pos);

private:
    RenderSystem* renderer;

    // Get squared distance between two entities with Motion components
    // Returns -1 if either entity doesn't have a Motion component
    float getDistanceSquared(Entity a, Entity b) const;
};
