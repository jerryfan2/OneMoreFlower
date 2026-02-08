#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "tinyECS/components.hpp"

// System that handles picking up items
class PickupSystem {
public:
    PickupSystem() {}
    
    // Check for and handle pickups each frame
    void step();
    
    // Check if player is within pickup range of an entity
    // Returns true if the entity can be picked up
    bool canPickup(Entity player, Entity item) const;
};
