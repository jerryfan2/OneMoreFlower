#include "particle_system.hpp"
#include <random>
#include <cmath>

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
            
            float decay_factor = std::exp(-4.0f * (elapsed_ms / 1000.f));
            motion.velocity *= decay_factor;
            
            float life_ratio = particle.life_ms / particle.max_life_ms;
            motion.scale = particle.initial_scale * life_ratio;
        }
    }
}

void ParticleSystem::createParticle(vec2 pos, vec2 velocity, vec2 scale, vec3 color, float life_ms, int blob_index) {
    Entity entity = Entity();
    
    Motion& motion = registry.motions.emplace(entity);
    motion.position = pos;
    motion.velocity = velocity;
    motion.scale = scale;

    Particle& particle = registry.particles.emplace(entity);
    particle.life_ms = life_ms;
    particle.max_life_ms = life_ms;
    particle.color = color;
    particle.initial_scale = scale;
    particle.blob_texture_index = blob_index;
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

void ParticleSystem::createDirectionalHitParticles(vec2 position, vec2 knockback_dir) {
    
    float base_angle = 0.f;
    if (glm::length(knockback_dir) > 0.01f) {
        vec2 dir = glm::normalize(knockback_dir);
        base_angle = std::atan2(dir.y, dir.x);
    }
    
    constexpr float CONE_HALF_ANGLE = 0.7f;
    constexpr int PARTICLE_COUNT = 14;
    
    std::uniform_real_distribution<float> angle_offset_dist(-CONE_HALF_ANGLE, CONE_HALF_ANGLE);
    std::uniform_real_distribution<float> speed_dist(80.f, 200.f);
    std::uniform_real_distribution<float> life_dist(200.f, 400.f);
    std::uniform_real_distribution<float> scale_dist(12.f, 20.f); // Even larger particles
    std::uniform_int_distribution<int> blob_dist(0, 3);

    const TEXTURE_ASSET_ID blob_textures[4] = {
        TEXTURE_ASSET_ID::BLOB1,
        TEXTURE_ASSET_ID::BLOB2,
        TEXTURE_ASSET_ID::BLOB3,
        TEXTURE_ASSET_ID::BLOB4
    };

    for (int i = 0; i < PARTICLE_COUNT; ++i) {
        float angle = base_angle + angle_offset_dist(rng);
        float speed = speed_dist(rng);
        vec2 velocity = { std::cos(angle) * speed, std::sin(angle) * speed };
        float life = life_dist(rng);
        float s = scale_dist(rng);
        int blob_index = blob_dist(rng);
        
        Entity entity = Entity();
        
        Motion& motion = registry.motions.emplace(entity);
        motion.position = position;
        motion.velocity = velocity;
        motion.scale = {s, s};

        Particle& particle = registry.particles.emplace(entity);
        particle.life_ms = life;
        particle.max_life_ms = life;
        particle.color = {1.f, 1.f, 1.f}; // White particles
        particle.initial_scale = {s, s};
        particle.blob_texture_index = blob_index;
        
        // Add render request for textured blob particle
        RenderRequest& rr = registry.renderRequests.emplace(entity);
        rr.used_texture = blob_textures[blob_index];
        rr.used_effect = EFFECT_ASSET_ID::TEXTURED;
        rr.used_geometry = GEOMETRY_BUFFER_ID::SPRITE;
        
        // Add color for tinting
        registry.colors.emplace(entity) = particle.color;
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
    std::uniform_real_distribution<float> vel_dist(-30.f, -10.f);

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
    std::uniform_real_distribution<float> vel_dist(-30.f, -10.f);

    vec2 pos = position + vec2{ offset_dist(rng), offset_dist(rng) };
    float life = life_dist(rng);
    float s = scale_dist(rng);
    float vy = vel_dist(rng);
    createParticle(pos, {0.f, vy}, {s, s}, {0.0f, 1.0f, 0.0f}, life);
}

void ParticleSystem::createBossHealParticle(vec2 position) {
    std::uniform_real_distribution<float> angle_dist(0.f, 2.f * M_PI);
    std::uniform_real_distribution<float> speed_dist(90.f, 180.f);
    std::uniform_real_distribution<float> life_dist(320.f, 620.f);
    std::uniform_real_distribution<float> scale_dist(4.f, 8.f);
    std::uniform_real_distribution<float> offset_dist(-16.f, 16.f);

    float angle = angle_dist(rng);
    float speed = speed_dist(rng);
    vec2 velocity = {std::cos(angle) * speed, std::sin(angle) * speed};
    vec2 pos = position + vec2{offset_dist(rng), offset_dist(rng)};
    float life = life_dist(rng);
    float s = scale_dist(rng);
    createParticle(pos, velocity, {s, s}, {1.0f, 0.38f, 0.02f}, life);
}

void ParticleSystem::createMamaBoarChargeParticle(vec2 position, bool charging) {
    std::uniform_real_distribution<float> angle_dist(0.f, 2.f * M_PI);
    std::uniform_real_distribution<float> speed_dist(25.f, 50.f);
    std::uniform_real_distribution<float> life_dist(320.f, 620.f);
    std::uniform_real_distribution<float> scale_dist(2.f, 3.f);
    std::uniform_real_distribution<float> offset_dist(-16.f, 16.f);

    float angle = angle_dist(rng);
    float speed = speed_dist(rng);
    vec2 velocity = { std::cos(angle) * speed, std::sin(angle) * speed };
    vec2 pos = position + vec2{ offset_dist(rng), offset_dist(rng) };
    float life = life_dist(rng);
    float s = scale_dist(rng);
    vec3 color = charging ? vec3(0.39f, 0.26f, 0.13f) : vec3(0.41f, 0.41f, 0.41f);
    if (charging) {
        speed += 25.f;
        s += 2.f;
    }
    createParticle(pos, velocity, { s, s }, color, life);
}