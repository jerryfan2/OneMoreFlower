#include "particle_system.hpp"
#include <random>

ParticleSystem particle_system;
static std::default_random_engine rng(std::random_device{}());


void ParticleSystem::step(float elapsed_ms) {
    auto& particles_container = registry.particles;
    for (int i = (int)particles_container.entities.size() - 1; i >= 0; --i) {
        Entity entity = particles_container.entities[i];
        Particle& particle = particles_container.get(entity);
        
        particle.life_ms -= elapsed_ms;
        if (particle.life_ms <= 0.f) {
            registry.remove_all_components_of(entity);
            continue;
        }

        if (registry.motions.has(entity)) {
            Motion& motion = registry.motions.get(entity);
            motion.position += motion.velocity * (elapsed_ms / 1000.f);
        }
    }
}

void ParticleSystem::createParticle(vec2 pos, vec2 velocity, vec2 scale, vec3 color, float life_ms) {
    Entity entity = Entity();
    
    Motion& motion = registry.motions.emplace(entity);
    motion.position = pos;
    motion.velocity = velocity;
    motion.scale = scale;

    Particle& particle = registry.particles.emplace(entity);
    particle.life_ms = life_ms;
    particle.max_life_ms = life_ms;
    particle.color = color;
}

void ParticleSystem::createHitParticles(vec2 position) {
    std::uniform_real_distribution<float> angle_dist(0.f, 2.f * M_PI);
    std::uniform_real_distribution<float> speed_dist(50.f, 150.f);
    std::uniform_real_distribution<float> life_dist(300.f, 600.f);
    std::uniform_real_distribution<float> scale_dist(3.f, 6.f);

    for (int i = 0; i < 10; ++i) {
        float angle = angle_dist(rng);
        float speed = speed_dist(rng);
        vec2 velocity = { cos(angle) * speed, sin(angle) * speed };
        float life = life_dist(rng);
        float s = scale_dist(rng);
        createParticle(position, velocity, {s, s}, {1.f, 0.2f, 0.2f}, life);
    }
}

void ParticleSystem::createTrailParticle(vec2 position, vec2 velocity) {
    std::uniform_real_distribution<float> offset_dist(-5.f, 5.f);
    std::uniform_real_distribution<float> life_dist(200.f, 400.f);
    std::uniform_real_distribution<float> scale_dist(2.f, 4.f);

    vec2 back_offset = {0.f, 0.f};
    if (glm::length(velocity) > 0.1f) {
        back_offset = -glm::normalize(velocity) * 15.f;
    }

    vec2 pos = position + back_offset + vec2{ offset_dist(rng), offset_dist(rng) };
    float life = life_dist(rng);
    float s = scale_dist(rng);
    createParticle(pos, {0.f, 0.f}, {s, s}, {0.8f, 0.8f, 0.8f}, life);
}

void ParticleSystem::createStrengthParticle(vec2 position) {
    std::uniform_real_distribution<float> offset_dist(-15.f, 15.f);
    std::uniform_real_distribution<float> life_dist(400.f, 800.f);
    std::uniform_real_distribution<float> scale_dist(2.f, 4.f);
    std::uniform_real_distribution<float> vel_dist(-10.f, -30.f);

    vec2 pos = position + vec2{ offset_dist(rng), offset_dist(rng) };
    float life = life_dist(rng);
    float s = scale_dist(rng);
    float vy = vel_dist(rng);
    createParticle(pos, {0.f, vy}, {s, s}, {1.0f, 0.0f, 0.0f}, life);
}

void ParticleSystem::createRegenParticle(vec2 position) {
    std::uniform_real_distribution<float> offset_dist(-15.f, 15.f);
    std::uniform_real_distribution<float> life_dist(400.f, 800.f);
    std::uniform_real_distribution<float> scale_dist(2.f, 4.f);
    std::uniform_real_distribution<float> vel_dist(-10.f, -30.f);

    vec2 pos = position + vec2{ offset_dist(rng), offset_dist(rng) };
    float life = life_dist(rng);
    float s = scale_dist(rng);
    float vy = vel_dist(rng);
    createParticle(pos, {0.f, vy}, {s, s}, {0.0f, 1.0f, 0.0f}, life);
}
