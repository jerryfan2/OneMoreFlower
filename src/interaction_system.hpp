#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "tinyECS/components.hpp"
#include "render_system.hpp"

class InteractionSystem {
public:
    InteractionSystem(RenderSystem* renderer) : renderer(renderer) {}

    void step();

    void tryPickupItem(vec3 click_world_pos); // ax

    void tryBreakItem(vec3 click_world_pos); // fence

private:
    RenderSystem* renderer;

    // Find the closest entity to the clicked position on the screen that is close enough to player
    bool findClosestInRange(const std::vector<Entity>& entities,
                            vec3 click_world_pos, float max_click_dist_sq,
                            Entity& result) const;
};
