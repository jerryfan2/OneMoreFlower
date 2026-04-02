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

void ParticleSystem::createBeaconHealParticle(vec2 position) {
    std::uniform_real_distribution<float> angle_dist(0.f, 2.f * M_PI);
    std::uniform_real_distribution<float> speed_dist(70.f, 140.f);
    std::uniform_real_distribution<float> life_dist(260.f, 520.f);
    std::uniform_real_distribution<float> scale_dist(3.f, 6.f);
    std::uniform_real_distribution<float> offset_dist(-12.f, 12.f);

    float angle = angle_dist(rng);
    float speed = speed_dist(rng);
    vec2 velocity = {std::cos(angle) * speed, std::sin(angle) * speed};
    vec2 pos = position + vec2{offset_dist(rng), offset_dist(rng)};
    float life = life_dist(rng);
    float s = scale_dist(rng);
    createParticle(pos, velocity, {s, s}, {0.28f, 1.0f, 0.42f}, life);
}

void ParticleSystem::createBlizzardParticle(vec2 center, vec2 area) {
    std::uniform_real_distribution<float> x_dist(-area.x * 0.5f, area.x * 0.5f);
    std::uniform_real_distribution<float> y_dist(-area.y * 0.5f, area.y * 0.5f);
    std::uniform_real_distribution<float> vx_dist(-25.f, 25.f);
    std::uniform_real_distribution<float> vy_dist(80.f, 150.f);
    std::uniform_real_distribution<float> life_dist(450.f, 800.f);
    std::uniform_real_distribution<float> scale_dist(2.f, 5.f);

    vec2 pos = center + vec2{x_dist(rng), y_dist(rng)};
    vec2 velocity = {vx_dist(rng), vy_dist(rng)};
    float life = life_dist(rng);
    float s = scale_dist(rng);
    createParticle(pos, velocity, {s, s}, {0.88f, 0.94f, 1.0f}, life);
}

void ParticleSystem::createWindRippleParticle(vec2 position, vec2 direction) {
    vec2 dir = glm::length(direction) > 0.001f ? glm::normalize(direction) : vec2{1.f, 0.f};
    vec2 tangent = {-dir.y, dir.x};
    std::uniform_real_distribution<float> tangent_dist(-10.f, 10.f);
    std::uniform_real_distribution<float> speed_dist(20.f, 55.f);
    std::uniform_real_distribution<float> life_dist(180.f, 320.f);
    std::uniform_real_distribution<float> scale_dist(5.f, 9.f);

    vec2 pos = position + tangent * tangent_dist(rng);
    vec2 velocity = tangent * speed_dist(rng) + dir * 20.f;
    float life = life_dist(rng);
    float s = scale_dist(rng);
    createParticle(pos, velocity, {s * 1.7f, s * 0.45f}, {0.82f, 0.92f, 1.f}, life);
}

void ParticleSystem::createBeaconTetherParticle(vec2 position, vec2 direction,
                                                float pulse_strength) {
    vec2 dir = glm::length(direction) > 0.001f ? glm::normalize(direction) : vec2{1.f, 0.f};
    std::uniform_real_distribution<float> life_dist(120.f, 180.f);
    std::uniform_real_distribution<float> scale_dist(1.6f, 2.4f);

    float life = life_dist(rng);
    float s = scale_dist(rng) * glm::mix(1.f, 1.6f, pulse_strength);
    vec3 color = glm::mix(vec3{0.12f, 0.22f, 0.7f}, vec3{0.55f, 0.8f, 1.f},
                          pulse_strength);
    createParticle(position, dir * glm::mix(3.f, 12.f, pulse_strength), {s, s},
                   color, life);
}

void ParticleSystem::createRepairParticle(vec2 position) {
    std::uniform_real_distribution<float> offset_dist(-10.f, 10.f);
    std::uniform_real_distribution<float> speed_dist(15.f, 45.f);
    std::uniform_real_distribution<float> life_dist(350.f, 650.f);
    std::uniform_real_distribution<float> scale_dist(3.f, 6.f);

    vec2 pos = position + vec2{offset_dist(rng), offset_dist(rng)};
    float vy = -speed_dist(rng); // drift upward
    float life = life_dist(rng);
    float s = scale_dist(rng);
    // earthy brown
    createParticle(pos, {0.f, vy}, {s, s}, {0.52f, 0.27f, 0.07f}, life);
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

void ParticleSystem::createFlowerSparkleParticle(vec2 position) {
    std::uniform_real_distribution<float> offset_x(-8.f, 8.f);
    std::uniform_real_distribution<float> offset_y(-10.f, 4.f);
    std::uniform_real_distribution<float> vel_x(-8.f, 8.f);
    std::uniform_real_distribution<float> vel_y(-26.f, -10.f);
    std::uniform_real_distribution<float> scale_dist(3.4f, 6.2f);
    std::uniform_real_distribution<float> life_dist(280.f, 520.f);
    std::uniform_real_distribution<float> color_mix(0.f, 1.f);

    for (int i = 0; i < 3; ++i) {
        vec2 pos = position + vec2{offset_x(rng), offset_y(rng)};
        vec2 velocity = {vel_x(rng), vel_y(rng)};
        float s = scale_dist(rng);
        float life = life_dist(rng);
        float t = color_mix(rng);
        vec3 color = glm::mix(vec3{1.f, 0.88f, 0.35f}, vec3{1.f, 1.f, 1.f}, t);
        createParticle(pos, velocity, {s, s}, color, life);
    }
}

void ParticleSystem::createShieldStunStars(vec2 position) {
    constexpr int STAR_COUNT = 5;
    constexpr float RING_RADIUS_X = 10.f;
    constexpr float RING_RADIUS_Y = 5.f;
    constexpr float HEAD_OFFSET_Y = -20.f;
    constexpr float ORBIT_SPEED = 16.f;

    for (int i = 0; i < STAR_COUNT; ++i) {
        const float angle = (2.f * M_PI * i) / STAR_COUNT;
        const vec2 offset = {std::cos(angle) * RING_RADIUS_X,
                             std::sin(angle) * RING_RADIUS_Y + HEAD_OFFSET_Y};
        const vec2 tangent = {-std::sin(angle), std::cos(angle)};
        createParticle(position + offset, tangent * ORBIT_SPEED, {3.5f, 3.5f},
                       {1.f, 0.93f, 0.35f}, 900.f);
    }
}

void ParticleSystem::createVineParticle(vec2 position) {
    std::uniform_real_distribution<float> angle_dist(0.f, 2.f * M_PI);
    std::uniform_real_distribution<float> speed_dist(20.f, 60.f);
    std::uniform_real_distribution<float> life_dist(350.f, 650.f);
    std::uniform_real_distribution<float> scale_dist(2.5f, 5.f);
    std::uniform_real_distribution<float> offset_dist(-12.f, 12.f);

    float angle = angle_dist(rng);
    float speed = speed_dist(rng);
    vec2 velocity = {std::cos(angle) * speed * 0.3f, -std::abs(std::sin(angle)) * speed};
    vec2 pos = position + vec2{offset_dist(rng), offset_dist(rng)};
    float life = life_dist(rng);
    float s = scale_dist(rng);
    createParticle(pos, velocity, {s, s}, {0.18f, 0.72f, 0.12f}, life);
}

void ParticleSystem::createShieldStunStatic(vec2 position) {
    std::uniform_real_distribution<float> offset_x(-10.f, 10.f);
    std::uniform_real_distribution<float> offset_y(-16.f, 10.f);
    std::uniform_real_distribution<float> vel_x(-8.f, 8.f);
    std::uniform_real_distribution<float> vel_y(-12.f, 6.f);
    std::uniform_real_distribution<float> scale_dist(1.8f, 3.2f);
    std::uniform_real_distribution<float> life_dist(90.f, 160.f);

    for (int i = 0; i < 7; ++i) {
        vec2 pos = position + vec2{offset_x(rng), offset_y(rng)};
        vec2 velocity = {vel_x(rng), vel_y(rng)};
        float s = scale_dist(rng);
        float life = life_dist(rng);
        createParticle(pos, velocity, {s, s}, {1.f, 1.f, 1.f}, life);
    }
}

void ParticleSystem::createTameAttemptParticles(vec2 position, bool success) {
    std::uniform_real_distribution<float> angle_dist(0.f, 2.f * M_PI);
    std::uniform_real_distribution<float> speed_dist(30.f, 90.f);
    std::uniform_real_distribution<float> life_dist(240.f, 460.f);
    std::uniform_real_distribution<float> scale_dist(2.f, 4.f);
    std::uniform_real_distribution<float> offset_dist(-8.f, 8.f);

    const vec3 color = success ? vec3{0.2f, 0.95f, 0.25f}
                               : vec3{0.06f, 0.06f, 0.06f};

    for (int i = 0; i < 12; ++i) {
        const float angle = angle_dist(rng);
        const float speed = speed_dist(rng);
        const vec2 velocity = {std::cos(angle) * speed, std::sin(angle) * speed};
        const vec2 pos = position + vec2{offset_dist(rng), offset_dist(rng)};
        const float life = life_dist(rng);
        const float s = scale_dist(rng);
        createParticle(pos, velocity, {s, s}, color, life);
    }
}
