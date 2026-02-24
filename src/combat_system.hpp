#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"

class CombatSystem {
public:
    void step(float elapsed_ms);
    void on_attack(Entity player_entity, vec2 aim_dir);
    void handle_enemy_player_collisions(Entity player_entity);
};
