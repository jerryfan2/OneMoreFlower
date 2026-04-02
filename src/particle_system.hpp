#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"

class ParticleSystem {
public:
    void step(float elapsed_ms);
    
    void createHitParticles(vec2 position);
    
    void createDirectionalHitParticles(vec2 position, vec2 knockback_dir);
    
    void createTrailParticle(vec2 position, vec2 velocity);
    void createStrengthParticle(vec2 position);
    void createRegenParticle(vec2 position);
    void createBossHealParticle(vec2 position);
    void createBeaconHealParticle(vec2 position);
    void createBlizzardParticle(vec2 center, vec2 area);
    void createWindRippleParticle(vec2 position, vec2 direction);
    void createBeaconTetherParticle(vec2 position, vec2 direction,
                                    float ppulse_strength = 0.f);
    void createRepairParticle(vec2 position);
    void createMamaBoarChargeParticle(vec2 position, bool charging);
    void createFlowerSparkleParticle(vec2 position);
    void createShieldStunStars(vec2 position);
    void createShieldStunStatic(vec2 position);
    void createVineParticle(vec2 position);
    void createTameAttemptParticles(vec2 position, bool success);

private:
    void createParticle(vec2 pos, vec2 velocity, vec2 scale, vec3 color, float life_ms, int blob_index = -1);
};

extern ParticleSystem particle_system;
