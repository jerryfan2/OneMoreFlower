#include "ai_system.hpp"
#include "tinyECS/registry.hpp"
#include <cmath>
#include <cstdlib>

static const float BOAR_AGGRO_RADIUS   = 180.f;

static int direction_row(vec2 vel) {
    if (std::abs(vel.x) >= std::abs(vel.y)) {
        return vel.x > 0.f ? 3 : 2;
    }
    return vel.y > 0.f ? 0 : 1;
}

static void set_boar_idle(Entity entity) {
    if (!registry.spriteSheets.has(entity)) return;
    SpriteSheet& ss = registry.spriteSheets.get(entity);
    registry.renderRequests.get(entity).used_texture = TEXTURE_ASSET_ID::BOAR_IDLE;
    ss.total_rows = 4;
    ss.total_cols = 4;
    ss.frame_count = 4;
    ss.frame_time_ms = 150.f;
}

static void set_boar_run(Entity entity, vec2 vel) {
    if (!registry.spriteSheets.has(entity)) return;
    SpriteSheet& ss = registry.spriteSheets.get(entity);
    registry.renderRequests.get(entity).used_texture = TEXTURE_ASSET_ID::BOAR_RUN;
    ss.total_rows = 4;
    ss.total_cols = 5;
    ss.frame_count = 5;
    ss.frame_time_ms = 80.f;
    int row = direction_row(vel);
    ss.row = row;
    if (registry.enemies.has(entity)) {
        registry.enemies.get(entity).facing_row = row;
    }
}

static void boar_behavior(Entity entity, float elapsed_ms) {
    if (!registry.motions.has(entity) || !registry.aiStates.has(entity)) return;
    if (registry.players.entities.empty()) return;

    Entity player = registry.players.entities[0];
    if (!registry.motions.has(player)) return;

    Motion& motion = registry.motions.get(entity);
    const Motion& player_motion = registry.motions.get(player);
    const Enemy& enemy = registry.enemies.get(entity);
    AIState& ai = registry.aiStates.get(entity);

    vec2 to_player = player_motion.position - motion.position;
    float dist = glm::length(to_player);

    if (dist <= BOAR_AGGRO_RADIUS) {
        if (ai.state != MobState::CHASE) {
            ai.wander_timer_ms = 0.f;
        }
        ai.state = MobState::CHASE;
        vec2 dir = to_player / dist;
        motion.velocity = dir * enemy.move_speed;
        set_boar_run(entity, motion.velocity);
    } else {
        if (ai.state == MobState::CHASE) {
            motion.velocity = {0.f, 0.f};
            ai.wander_target = {0.f, 0.f};
            ai.wander_timer_ms = 800.f + (float)(std::rand() % 800);
        }
        ai.state = MobState::IDLE;
        ai.wander_timer_ms -= elapsed_ms;
        if (ai.wander_timer_ms <= 0.f) {
            bool move = (std::rand() % 3) != 0;
            if (move) {
                float x = ((float)(std::rand() % 201) - 100) / 100.f;
                float y = ((float)(std::rand() % 201) - 100) / 100.f;
                vec2 dir = { x, y };
                if (glm::length(dir) > 0.01f) dir = glm::normalize(dir);
                ai.wander_target = dir * (enemy.move_speed * 0.35f);
                ai.wander_timer_ms = 1500.f + (float)(std::rand() % 1000);
            } else {
                ai.wander_target = {0.f, 0.f};
                ai.wander_timer_ms = 1000.f + (float)(std::rand() % 1000);
            }
        }
        motion.velocity = ai.wander_target;
        if (glm::length(motion.velocity) > 0.5f) {
            set_boar_run(entity, motion.velocity);
            SpriteSheet& ss = registry.spriteSheets.get(entity);
            ss.frame_time_ms = 140.f;
        } else {
            motion.velocity = {0.f, 0.f};
            set_boar_idle(entity);
        }
    }
}

static void wolf_behavior(Entity entity, float elapsed_ms) {
    (void)entity; (void)elapsed_ms;
}

static void mama_wolf_behavior(Entity entity, float elapsed_ms) {
    (void)entity; (void)elapsed_ms;
}

AISystem::AISystem() {
    register_behavior(EnemyType::BOAR, boar_behavior);
    register_behavior(EnemyType::WOLF, wolf_behavior);
    register_behavior(EnemyType::MAMA_WOLF, mama_wolf_behavior);
}

void AISystem::register_behavior(EnemyType etype, MobBehaviorFn fn) {
    behaviors[(int)etype] = fn;
}

void AISystem::step(float elapsed_ms) {
    for (Entity entity : registry.enemies.entities) {
        if (registry.knockbacks.has(entity) || registry.deathTimers.has(entity)) {
            continue;
        }
        const Enemy& enemy = registry.enemies.get(entity);
        auto it = behaviors.find((int)enemy.etype);
        if (it != behaviors.end()) {
            it->second(entity, elapsed_ms);
        }
    }
}
