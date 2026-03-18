#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"

class WorldSystem;
class RenderSystem;

class CombatSystem {
public:
    void init(WorldSystem* world, RenderSystem* render);
    void step(float elapsed_ms);
    void on_attack(Entity player_entity, vec2 aim_dir);
    void fire_bow(Entity player_entity, vec2 aim_dir);
    void handle_enemy_attacks(Entity player_entity, float elapsed_ms);
    void handle_projectile_collisions(Entity player_entity);
    
private:
    WorldSystem* world_system = nullptr;
    RenderSystem* render_system = nullptr;
};
