#include "ai_system.hpp"
#include "tilemap_system.hpp"
#include "world_init.hpp"
#include "tinyECS/registry.hpp"
#include "particle_system.hpp"
#include <cmath>
#include <cstdlib>
#include <queue>
#include <unordered_set>
#include <vector>

static const float PATH_WAYPOINT_RADIUS = 12.f;
static const float BAT_SWARM_NEIGHBOR_RADIUS = 90.f;
static const float BAT_SWARM_SEPARATION_RADIUS = 24.f;
static const float BAT_SWARM_ATTACK_RADIUS = 50.f;
static const float BAT_SWARM_ORBIT_RADIUS = 58.f;
static const float BAT_SWARM_ATTACK_COMMIT_MS = 420.f;
static const float BAT_SWARM_ATTACK_RECOVERY_MS = 2600.f;
static const float BAT_SWARM_RETREAT_MIN_MS = 1500.f;
static const float BAT_SWARM_RETREAT_MAX_MS = 2200.f;
static const float BAT_SWARM_RETREAT_DISTANCE = 560.f;
static const float DEMON_BOSS_HEAL_TRIGGER_PCT = 10.f;
static const float DEMON_BOSS_HEAL_TARGET_PCT = 75.f;
static const float DEMON_BOSS_HEAL_PER_TICK_PCT = 5.f;
static const int DEMON_BOSS_HEAL_MAX_TICKS = 15;
static const float DEMON_BOSS_HEAL_TICK_INTERVAL_MS = 1000.f;
static const vec3 DEMON_BOSS_ENRAGED_TINT = {0.72f, 0.12f, 0.12f};
static const vec3 SNOW_GOLEM_ENRAGED_TINT = {0.55f, 0.18f, 0.18f};
static const float BOSSLING_GUARD_SETTLE_RADIUS = 10.f;

static int octile_dist(int ax, int ay, int bx, int by) {
    int dx = std::abs(ax - bx);
    int dy = std::abs(ay - by);
    return 10 * (dx + dy) + (14 - 2 * 10) * std::min(dx, dy);
}

// returns path from goal_tile to start_tile (excluding start, including goal)
static std::vector<ivec2> astar_path(ivec2 start_tile, ivec2 goal_tile, vec2 half_extents) {
    const TileMap& map = tilemap_system.get_map();
    if (!tilemap_system.in_bounds(start_tile.x, start_tile.y) || !tilemap_system.in_bounds(goal_tile.x, goal_tile.y))
        return {};

    if (start_tile.x == goal_tile.x && start_tile.y == goal_tile.y)
        return {};

    struct Node {
        int x, y, g, f, p;
        bool operator>(const Node& o) const { return f > o.f; }
    };
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
    std::unordered_set<int> closed;
    auto key = [&map](int x, int y) { return y * (map.width + 1) + x; };

    open.push({start_tile.x, start_tile.y, 0, octile_dist(start_tile.x, start_tile.y, goal_tile.x, goal_tile.y), -1});
    std::vector<int> parent_map((map.width + 1)* (map.height + 1), -1);  // key -> parent key

    static const int dx[] = {1, -1, 0, 0, 1, -1, 1, -1};
    static const int dy[] = {0, 0, 1, -1, 1, -1, -1, 1};

    while (!open.empty()) {
        Node cur = open.top();
        open.pop();
        int ck = key(cur.x, cur.y);
        if (closed.count(ck)) continue;
        closed.insert(ck);
		parent_map[ck] = cur.p;
        if (cur.x == goal_tile.x && cur.y == goal_tile.y) {
            std::vector<ivec2> path;
            int current = ck;

            while (current != -1) {
                int px = current % (map.width + 1);
                int py = current / (map.width + 1);
                path.push_back({px, py});

                current = parent_map[current];
            }
            if (!path.empty() && path.back().x == start_tile.x && path.back().y == start_tile.y)
                path.pop_back();
            return path;
        }
        for (int i = 0; i < 8; ++i) {
            int nx = cur.x + dx[i], ny = cur.y + dy[i];
			bool is_goal = (nx == goal_tile.x && ny == goal_tile.y);
            if (!tilemap_system.in_bounds(nx, ny) || (!tilemap_system.is_tile_walkable(nx, ny, half_extents) && !is_goal))
                continue;
            if (i >= 4 && (!tilemap_system.is_tile_walkable(nx, cur.y, half_extents) || !tilemap_system.is_tile_walkable(cur.x, ny, half_extents)))
                continue;
            int nk = key(nx, ny);
            if (closed.count(nk)) continue;
            int ng = (i < 4) ? cur.g + 10 : cur.g + 14;
            int nf = ng + octile_dist(nx, ny, goal_tile.x, goal_tile.y);
            open.push({nx, ny, ng, nf, ck});
        }
    }
    return {};
}

static int direction_row(vec2 vel) {
    if (std::abs(vel.x) >= std::abs(vel.y)) {
        return vel.x > 0.f ? 3 : 2;
    }
    return vel.y > 0.f ? 0 : 1;
}

static bool is_boar_enemy(EnemyType etype) {
    return etype == EnemyType::BOAR || etype == EnemyType::MAMA_BOAR;
}

static bool enemy_uses_charge_through_attack(Entity entity) {
    return registry.enemies.has(entity) &&
           is_boar_enemy(registry.enemies.get(entity).etype);
}

static float get_charge_through_speed_factor(float progress) {
    constexpr float min_speed_factor = 0.32f;
    progress = std::clamp(progress, 0.f, 1.f);
    const float remaining = 1.f - progress;
    return min_speed_factor + (1.f - min_speed_factor) * remaining * remaining;
}

static float current_enemy_move_speed(Entity entity, const Enemy& enemy) {
    float move_speed = enemy.move_speed;
    if (registry.frostSlows.has(entity)) {
        const FrostSlow& slow = registry.frostSlows.get(entity);
        if (slow.remaining_ms > 0.f) {
            move_speed *= slow.speed_multiplier;
        }
    }
    return move_speed;
}

static float get_charge_through_min_end_distance(Entity entity) {
    if (!registry.enemies.has(entity)) {
        return 18.f;
    }

    return registry.enemies.get(entity).etype == EnemyType::MAMA_BOAR ? 28.f : 20.f;
}

static float get_charge_through_min_pass_distance(Entity entity) {
    if (!registry.enemies.has(entity)) {
        return 40.f;
    }

    return registry.enemies.get(entity).etype == EnemyType::MAMA_BOAR ? 64.f : 42.f;
}

static bool is_fox_enemy(Entity entity) {
    return registry.enemies.has(entity) &&
           registry.enemies.get(entity).etype == EnemyType::FOX;
}

static bool is_slime_enemy_type(EnemyType etype) {
    return etype == EnemyType::SLIME1 || etype == EnemyType::SLIME2 ||
           etype == EnemyType::SLIME3;
}

static bool is_plant_enemy_type(EnemyType etype) {
    return etype == EnemyType::PLANT1 || etype == EnemyType::PLANT2 ||
           etype == EnemyType::PLANT3;
}

static bool is_orc_enemy_type(EnemyType etype) {
    return etype == EnemyType::ORC1 || etype == EnemyType::ORC2 ||
           etype == EnemyType::ORC3;
}

static bool is_treeent_enemy_type(EnemyType etype) {
    return etype == EnemyType::TREEENT1 || etype == EnemyType::TREEENT2 ||
           etype == EnemyType::TREEENT3;
}

static bool is_ghost_enemy_type(EnemyType etype) {
    return etype == EnemyType::GHOST1 || etype == EnemyType::GHOST2 ||
           etype == EnemyType::GHOST3;
}

static bool is_demon_enemy_type(EnemyType etype) {
    return etype == EnemyType::DEMON1 || etype == EnemyType::DEMON2 ||
           etype == EnemyType::DEMON3 || etype == EnemyType::DEMON_BOSS;
}

static bool is_golem_enemy_type(EnemyType etype) {
    return etype == EnemyType::GOLEM1 || etype == EnemyType::GOLEM2 ||
           etype == EnemyType::GOLEM3 || etype == EnemyType::SNOW_GOLEM ||
           etype == EnemyType::SNOW_GOLEM_BOSSLING;
}

static bool is_beholder_enemy_type(EnemyType etype) {
    return etype == EnemyType::BEHOLDER1 || etype == EnemyType::BEHOLDER2 ||
           etype == EnemyType::BEHOLDER3;
}

static bool is_bat_enemy_type(EnemyType etype) {
    return etype == EnemyType::BAT;
}

static bool is_farm_animal_enemy_type(EnemyType etype) {
    return etype == EnemyType::FARM_RABBIT ||
           etype == EnemyType::FARM_RABBIT_CUB ||
           etype == EnemyType::FARM_GOAT ||
           etype == EnemyType::FARM_GOATLING ||
           etype == EnemyType::FARM_GOOSE ||
           etype == EnemyType::FARM_GOSLING;
}

static bool uses_close_range_attack(EnemyType etype) {
    return is_boar_enemy(etype)|| is_slime_enemy_type(etype) ||
           is_plant_enemy_type(etype) || is_orc_enemy_type(etype) ||
           is_treeent_enemy_type(etype) ||
           is_ghost_enemy_type(etype) || is_demon_enemy_type(etype) ||
           is_golem_enemy_type(etype) || is_beholder_enemy_type(etype);
}

static int movement_row_for_enemy(Entity entity, vec2 vel, EnemyAnimationState enemyAnimationState = EnemyAnimationState::IDLE) {
    if (registry.enemies.has(entity) &&
        is_bat_enemy_type(registry.enemies.get(entity).etype)) {
        return 0;
    }

    if (registry.enemies.has(entity) &&
        is_farm_animal_enemy_type(registry.enemies.get(entity).etype) &&
        std::abs(vel.x) >= std::abs(vel.y)) {
        return vel.x > 0.f ? 2 : 3;
    }

    if (is_fox_enemy(entity) && enemyAnimationState == EnemyAnimationState::RUN && std::abs(vel.x) >= std::abs(vel.y)) {
        return vel.x > 0.f ? 2 : 3;
    }
    return direction_row(vel);
}

// bats only have single direction sprite
static void update_enemy_sprite_flip(Entity entity, vec2 dir) {
    if (!registry.spriteSheets.has(entity) || !registry.enemies.has(entity)) {
        return;
    }

    SpriteSheet& ss = registry.spriteSheets.get(entity);
    if (is_bat_enemy_type(registry.enemies.get(entity).etype)) {
        ss.flip_x = dir.x < 0.f;
        return;
    }

    ss.flip_x = false;
}

static void set_enemy_facing_row(Entity entity, int row, EnemyAnimationState enemyAnimationState) {
    if (registry.enemies.has(entity)) {
        // fox uses row idx 2 for left, 3 for right, except running
        if (is_fox_enemy(entity) &&
            enemyAnimationState == EnemyAnimationState::RUN &&
            (row == 2 || row == 3)) {
            registry.enemies.get(entity).facing_row = row == 2 ? 3 : 2;
        }
        else {
            registry.enemies.get(entity).facing_row = row;
        }
    }
}

static void update_enemy_facing(Entity entity, vec2 dir, EnemyAnimationState enemyAnimationState) {
    if (!registry.enemies.has(entity) || !registry.spriteSheets.has(entity)) {
        return;
    }

    int row = movement_row_for_enemy(entity, dir, enemyAnimationState);
    registry.spriteSheets.get(entity).row = row;
    set_enemy_facing_row(entity, row, enemyAnimationState);
    update_enemy_sprite_flip(entity, dir);
}

static void set_mama_boar_charge_windup_anim(Entity entity, vec2 dir) {
    if (!registry.spriteSheets.has(entity)) return;
    SpriteSheet& ss = registry.spriteSheets.get(entity);
    // Don't override if non-looping animation is still playing
    if (!ss.loop && !ss.is_finished) return;
    // Reset if previous animation was non-looping and finished
    if (!ss.loop && ss.is_finished) {
        ss.is_finished = false;
        ss.col = 0;
    }
    EnemyAnimationConfig cfg =
        get_enemy_animation_config(registry.enemies.get(entity).etype,
            EnemyAnimationState::ATTACK);
    if (!cfg.available) return;
    registry.renderRequests.get(entity).used_texture = cfg.texture;
    ss.total_rows = cfg.total_rows;
    ss.total_cols = cfg.total_cols;

    ss.col = 0;
    ss.frame_count = 2; // don't pass this position
    ss.loop = false;
    ss.row = movement_row_for_enemy(entity, dir, EnemyAnimationState::ATTACK);
    set_enemy_facing_row(entity, ss.row, EnemyAnimationState::ATTACK);
}

static void set_mama_boar_charge_active_anim(Entity entity, vec2 dir) {
    if (!registry.spriteSheets.has(entity)) return;
    SpriteSheet& ss = registry.spriteSheets.get(entity);
    // Don't override if non-looping animation is still playing
    if (!ss.loop && !ss.is_finished) return;
    // Reset if previous animation was non-looping and finished
    if (!ss.loop && ss.is_finished) {
        ss.is_finished = false;
        ss.col = 0;
    }
    EnemyAnimationConfig cfg =
        get_enemy_animation_config(registry.enemies.get(entity).etype,
            EnemyAnimationState::ATTACK);
    if (!cfg.available) return;
    registry.renderRequests.get(entity).used_texture = cfg.texture;
    ss.total_rows = cfg.total_rows;
    ss.total_cols = cfg.total_cols;

    ss.col = 2;
    ss.frame_count = 3; // don't pass this position
    ss.loop = false;
    ss.row = movement_row_for_enemy(entity, dir, EnemyAnimationState::ATTACK);
    set_enemy_facing_row(entity, ss.row, EnemyAnimationState::ATTACK);
}

static void set_demon_boss_summon_lava_rain_anim(Entity entity) {
    if (!registry.spriteSheets.has(entity)) return;
    SpriteSheet& ss = registry.spriteSheets.get(entity);
    // Don't override if non-looping animation is still playing
    if (!ss.loop && !ss.is_finished) return;
    // Reset if previous animation was non-looping and finished
    if (!ss.loop && ss.is_finished) {
        ss.is_finished = false;
        ss.col = 0;
    }
    EnemyAnimationConfig cfg =
        get_enemy_animation_config(registry.enemies.get(entity).etype,
            EnemyAnimationState::ATTACK);
    if (!cfg.available) return;
    registry.renderRequests.get(entity).used_texture = cfg.texture;
    ss.total_rows = cfg.total_rows;
    ss.total_cols = cfg.total_cols;
    ss.col = cfg.start_col;
    ss.frame_count = cfg.frame_count;
    ss.loop = false;
    ss.row = 1; // facing up
    set_enemy_facing_row(entity, ss.row, EnemyAnimationState::ATTACK);
}

static void set_enemy_idle_anim(Entity entity) {
    if (!registry.spriteSheets.has(entity)) return;
    SpriteSheet& ss = registry.spriteSheets.get(entity);
    // Don't override if non-looping animation is still playing
    if (!ss.loop && !ss.is_finished) return;
    // Reset if previous animation was non-looping and finished
    if (!ss.loop && ss.is_finished) {
        ss.is_finished = false;
        ss.col = 0;
    }
    EnemyAnimationConfig cfg =
        get_enemy_animation_config(registry.enemies.get(entity).etype,
                                   EnemyAnimationState::IDLE);
    if (!cfg.available) return;
    registry.renderRequests.get(entity).used_texture = cfg.texture;
    ss.total_rows = cfg.total_rows;
    ss.total_cols = cfg.total_cols;
    ss.frame_count = cfg.frame_count;
    ss.frame_time_ms = cfg.frame_time_ms;
    ss.loop = cfg.loop;

    if (registry.enemies.has(entity) &&
        is_farm_animal_enemy_type(registry.enemies.get(entity).etype)) {
        int idle_row = registry.enemies.get(entity).facing_row + 4;
        idle_row = std::clamp(idle_row, 0, ss.total_rows - 1);
        ss.row = idle_row;
    }

    if (ss.col >= ss.frame_count) {
        ss.col = 0;
    }
}

static void set_enemy_run_anim(Entity entity, vec2 vel) {
    if (!registry.spriteSheets.has(entity)) return;
    SpriteSheet& ss = registry.spriteSheets.get(entity);
    if (!ss.loop && !ss.is_finished) return;
    // Reset if previous animation was non-looping and finished
    if (!ss.loop && ss.is_finished) {
        ss.is_finished = false;
        ss.col = 0;
    }
    EnemyAnimationConfig cfg =
        get_enemy_animation_config(registry.enemies.get(entity).etype,
                                   EnemyAnimationState::RUN);
    if (!cfg.available) return;
    registry.renderRequests.get(entity).used_texture = cfg.texture;
    ss.total_rows = cfg.total_rows;
    ss.total_cols = cfg.total_cols;
    ss.frame_count = cfg.frame_count;
    ss.frame_time_ms = cfg.frame_time_ms;
    ss.loop = cfg.loop;
    int row = movement_row_for_enemy(entity, vel, EnemyAnimationState::RUN);
    ss.row = row;
    set_enemy_facing_row(entity, row, EnemyAnimationState::RUN);
}

static void set_phased_attack_anim(Entity entity, vec2 direction) {
    if (!registry.spriteSheets.has(entity)) return;
    if (is_fox_enemy(entity)) return;
    if (!registry.enemies.has(entity) || !registry.renderRequests.has(entity)) return;

    SpriteSheet& ss = registry.spriteSheets.get(entity);
    EnemyAnimationConfig cfg =
        get_enemy_animation_config(registry.enemies.get(entity).etype,
                                   EnemyAnimationState::ATTACK);
    if (!cfg.available) return;

    registry.renderRequests.get(entity).used_texture = cfg.texture;
    ss.total_rows = cfg.total_rows;
    ss.total_cols = cfg.total_cols;
    ss.frame_count = std::min(3, cfg.frame_count);
    ss.frame_time_ms = cfg.frame_time_ms;
    ss.loop = false;
    ss.is_finished = false;
    ss.col = 0;
    ss.elapsed_time_ms = 0.f;

    // Set row based on direction
    int row = movement_row_for_enemy(entity, direction, EnemyAnimationState::ATTACK);
    ss.row = row;
    set_enemy_facing_row(entity, row, EnemyAnimationState::ATTACK);
}

static void set_phased_strike_anim(Entity entity, vec2 direction) {
    if (!registry.spriteSheets.has(entity)) return;
    if (is_fox_enemy(entity)) return;
    if (!registry.enemies.has(entity) || !registry.renderRequests.has(entity)) return;

    SpriteSheet& ss = registry.spriteSheets.get(entity);
    EnemyAnimationConfig cfg =
        get_enemy_animation_config(registry.enemies.get(entity).etype,
                                   EnemyAnimationState::ATTACK);
    if (!cfg.available) return;

    registry.renderRequests.get(entity).used_texture = cfg.texture;
    ss.total_rows = cfg.total_rows;
    ss.total_cols = cfg.total_cols;
    ss.frame_count = cfg.frame_count;
    ss.col = std::min(3, std::max(0, cfg.frame_count - 1));
    ss.frame_time_ms = std::max(75.f, cfg.frame_time_ms * 0.9f);
    ss.loop = false;
    ss.is_finished = false;
    ss.elapsed_time_ms = 0.f;

    int row = movement_row_for_enemy(entity, direction, EnemyAnimationState::ATTACK);
    ss.row = row;
    set_enemy_facing_row(entity, row, EnemyAnimationState::ATTACK);
}

static void configure_phased_attack(Entity entity, CloseRangeAttack& attack) {
    if (!registry.enemies.has(entity)) {
        return;
    }

    EnemyType etype = registry.enemies.get(entity).etype;
    attack = CloseRangeAttack{};

    if (is_boar_enemy(etype)) {
        attack.windup_duration_ms = 280.f;
        attack.strike_duration_ms = 420.f;
        attack.recovery_duration_ms = 180.f;
        attack.attack_range = 26.f;
        attack.charge_speed = 210.f;
        attack.attack_hitbox_width = 14.f;
        attack.attack_hitbox_depth = 20.f;
        attack.cooldown_ms = 650.f;
    } else if (is_slime_enemy_type(etype)) {
        attack.windup_duration_ms = 260.f;
        attack.strike_duration_ms = 220.f;
        attack.recovery_duration_ms = 280.f;
        attack.attack_range = 22.f;
        attack.charge_speed = 110.f;
        attack.attack_hitbox_width = 8.f;
        attack.attack_hitbox_depth = 8.f;
        attack.cooldown_ms = 1100.f;
        attack.melee_range = 16.f;
    } else if (is_plant_enemy_type(etype)) {
        attack.windup_duration_ms = 240.f;
        attack.strike_duration_ms = 220.f;
        attack.recovery_duration_ms = 260.f;
        attack.attack_range = 22.f;
        attack.charge_speed = 120.f;
        attack.attack_hitbox_width = 12.f;
        attack.attack_hitbox_depth = 12.f;
        attack.cooldown_ms = 1100.f;
        attack.melee_range = 18.f;
    } else if (is_orc_enemy_type(etype)) {
        attack.windup_duration_ms = 220.f;
        attack.strike_duration_ms = 220.f;
        attack.recovery_duration_ms = 240.f;
        attack.attack_range = 28.f;
        attack.charge_speed = 145.f;
        attack.attack_hitbox_width = 18.f;
        attack.attack_hitbox_depth = 22.f;
        attack.cooldown_ms = 950.f;
        attack.melee_range = 24.f;
    } else if (is_treeent_enemy_type(etype)) {
        attack.windup_duration_ms = 280.f;
        attack.strike_duration_ms = 240.f;
        attack.recovery_duration_ms = 320.f;
        attack.attack_range = 30.f;
        attack.charge_speed = 90.f;
        attack.attack_hitbox_width = 22.f;
        attack.attack_hitbox_depth = 24.f;
        attack.cooldown_ms = 1400.f;
        attack.melee_range = 24.f;
    } else if (is_ghost_enemy_type(etype)) {
        attack.windup_duration_ms = 220.f;
        attack.strike_duration_ms = 180.f;
        attack.recovery_duration_ms = 240.f;
        attack.attack_range = 20.f;
        attack.charge_speed = 130.f;
        attack.attack_hitbox_width = 10.f;
        attack.attack_hitbox_depth = 10.f;
        attack.cooldown_ms = 1200.f;
        attack.melee_range = 18.f;
    } else if (is_golem_enemy_type(etype)) {
        attack.windup_duration_ms = 280.f;
        attack.strike_duration_ms = 220.f;
        attack.recovery_duration_ms = 320.f;
        attack.attack_range = 28.f;
        attack.charge_speed = 85.f;
        attack.attack_hitbox_width = 25.f;
        attack.attack_hitbox_depth = 34.f;
        attack.cooldown_ms = 1600.f;
        attack.melee_range = 18.f;
    }
}

static void prepare_charge_through_attack(Entity entity, CloseRangeAttack& attack,
                                          float distance_to_player) {
    if (!enemy_uses_charge_through_attack(entity)) {
        return;
    }

    constexpr float min_speed_factor = 0.32f;
    const float average_speed_factor = min_speed_factor + (1.f - min_speed_factor) / 3.f;
    const float end_distance =
        std::max(get_charge_through_min_end_distance(entity), distance_to_player * 0.85f);
    const float travel_distance =
        std::max(distance_to_player + end_distance,
                 get_charge_through_min_pass_distance(entity));
    attack.strike_duration_ms =
        std::clamp((travel_distance /
                    std::max(1.f, attack.charge_speed * average_speed_factor)) * 1000.f,
                   180.f, 760.f);
    attack.is_stationary_attack = false;
}

static float get_close_range_attack_start_range(Entity entity) {
    if (!registry.enemies.has(entity)) {
        return 35.f;
    }

    switch (registry.enemies.get(entity).etype) {
    case EnemyType::SLIME1:
    case EnemyType::PLANT1:
    case EnemyType::PLANT2:
    case EnemyType::PLANT3:
        return 20.f;
    case EnemyType::TREEENT1:
    case EnemyType::TREEENT2:
    case EnemyType::TREEENT3:
        return 30.f;
    case EnemyType::GOLEM1:
    case EnemyType::GOLEM2:
    case EnemyType::GOLEM3:
    case EnemyType::SNOW_GOLEM:
        return 28.f;
    default:
        return 35.f;
    }
}

static void set_enemy_attack_anim(Entity entity, vec2 dir) {
    if (!registry.spriteSheets.has(entity) || !registry.enemies.has(entity)) return;
    Enemy& enemy = registry.enemies.get(entity);
    if (!enemy.has_attack_animation) return;
    update_enemy_facing(entity, dir, EnemyAnimationState::ATTACK);

    SpriteSheet& ss = registry.spriteSheets.get(entity);
    TEXTURE_ASSET_ID previous_texture = registry.renderRequests.get(entity).used_texture;
    EnemyAnimationConfig cfg =
        get_enemy_animation_config(enemy.etype, EnemyAnimationState::ATTACK);
    if (!cfg.available) return;
    registry.renderRequests.get(entity).used_texture = cfg.texture;
    ss.total_rows = cfg.total_rows;
    ss.total_cols = cfg.total_cols;
    ss.frame_count = cfg.frame_count;
    ss.frame_time_ms = cfg.frame_time_ms;
    ss.loop = cfg.loop;

    if (ss.is_finished || ss.col >= ss.frame_count || previous_texture != cfg.texture) {
        ss.is_finished = false;
        ss.col = cfg.start_col;
        ss.elapsed_time_ms = 0.f;
    }
    ss.row = enemy.facing_row;
}

static void set_enemy_walk_anim(Entity entity, vec2 vel) {
    if (!registry.spriteSheets.has(entity)) return;
    SpriteSheet& ss = registry.spriteSheets.get(entity);
    if (!ss.loop && ss.is_finished) {
        ss.is_finished = false;
        ss.col = 0;
    }
    EnemyAnimationConfig cfg =
        get_enemy_animation_config(registry.enemies.get(entity).etype,
                                   EnemyAnimationState::WALK);
    if (!cfg.available) return;
    registry.renderRequests.get(entity).used_texture = cfg.texture;
    ss.total_rows = cfg.total_rows;
    ss.total_cols = cfg.total_cols;
    ss.frame_count = cfg.frame_count;
    ss.frame_time_ms = cfg.frame_time_ms;
    ss.loop = cfg.loop;
    int row = movement_row_for_enemy(entity, vel, EnemyAnimationState::WALK);
    ss.row = row;
    set_enemy_facing_row(entity, row, EnemyAnimationState::WALK);
}

static void trigger_enemy_self_destruct(Entity entity) {
    if (!registry.enemies.has(entity) || !registry.motions.has(entity)) {
        return;
    }

    Enemy& enemy = registry.enemies.get(entity);
    enemy.current_hp = 0;
    enemy.can_damage_player = false;
    enemy.hp_bar_visible_ms = 0.f;

    registry.motions.get(entity).velocity = {0.f, 0.f};
    if (registry.aiStates.has(entity)) {
        registry.aiStates.remove(entity);
    }

    if (registry.closeRangeAttacks.has(entity)) {
        CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
        attack.phase = CloseRangeAttackPhase::NONE;
        attack.phase_timer_ms = 0.f;
    }

    if (!registry.deathTimers.has(entity)) {
        registry.deathTimers.emplace(entity).counter_ms = 0.f;
    }
}

static void set_enemy_wander_anim(Entity entity) {
    if (!registry.aiStates.has(entity)) return;
    AIState& ai = registry.aiStates.get(entity);
    Motion& motion = registry.motions.get(entity);
    if (glm::length(ai.target_velocity) > 0.5f) {
        set_enemy_walk_anim(entity, motion.velocity);
    }
    else {
        ai.target_velocity = { 0.f, 0.f };
        set_enemy_idle_anim(entity);
    }
}

static void set_hare_run(Entity entity, vec2 vel) {
    if (!registry.spriteSheets.has(entity)) return;
    SpriteSheet& ss = registry.spriteSheets.get(entity);
    registry.renderRequests.get(entity).used_texture = TEXTURE_ASSET_ID::HARE_RUN;
    ss.total_rows = 4;
    ss.total_cols = 6;
    ss.frame_count = 6;
    ss.frame_time_ms = 60.f;
    int row = direction_row(vel);
    ss.row = row;
    set_enemy_facing_row(entity, row, EnemyAnimationState::RUN);
}

static void set_beeline(Entity entity, vec2 target_pos) {
    if (!registry.motions.has(entity) || !registry.enemies.has(entity) || !registry.aiStates.has(entity)) return;
	Enemy& enemy = registry.enemies.get(entity);
	Motion& motion = registry.motions.get(entity);
	AIState& ai = registry.aiStates.get(entity);
	vec2 to_target = target_pos - motion.position;
	float dist = glm::length(to_target);

    if (enemy.tag == "pet_farm_animal") {
        constexpr float PET_IDLE_DEADZONE = 8.f;
        if (dist <= PET_IDLE_DEADZONE) {
            ai.target_velocity = {0.f, 0.f};
            return;
        }
    }

    const float move_speed = current_enemy_move_speed(entity, enemy);
	if (dist > 0.f) {
        ai.target_velocity = (to_target / dist) * move_speed;
    } else {
        ai.target_velocity = {0.f, 0.f};
    }
}

static vec2 get_shared_pathfinding_target_position(Entity entity,
                                                   Entity target_entity) {
    if (!registry.motions.has(target_entity)) {
        return {0.f, 0.f};
    }

    vec2 target_pos = registry.motions.get(target_entity).position;
    if (!registry.enemies.has(entity) ||
        registry.enemies.get(entity).tag != "pet_farm_animal" ||
        !registry.ambientCritters.has(entity)) {
        return target_pos;
    }

    const AmbientCritter& critter = registry.ambientCritters.get(entity);
    const int slot = std::max(0, critter.tamed_follow_slot);
    constexpr int slots_per_ring = 6;
    constexpr float base_radius = 28.f;
    constexpr float radius_step = 4.f;
    const int ring_idx = slot / slots_per_ring;
    const int slot_in_ring = slot % slots_per_ring;
    const float desired_radius = base_radius + ring_idx * radius_step;
    const float angle = (2.f * M_PI * slot_in_ring) /
                        static_cast<float>(slots_per_ring);

    return target_pos + vec2{std::cos(angle), std::sin(angle)} * desired_radius;
}

static void follow_tile_path(Entity entity) {
	if (!registry.motions.has(entity) || !registry.aiStates.has(entity) || !registry.enemies.has(entity)) return;
    Motion& motion = registry.motions.get(entity);
    AIState& ai = registry.aiStates.get(entity);
    Enemy& enemy = registry.enemies.get(entity);
    const float move_speed = current_enemy_move_speed(entity, enemy);

    if (ai.path_tiles.empty()) {
        Entity target = ai.target_entity;
        if (registry.motions.has(target)) {
            const vec2 target_pos =
                get_shared_pathfinding_target_position(entity, target);
            float thickness = get_collision_box(motion).x * 0.5f;
            if (tilemap_system.has_line_of_sight(motion.position, target_pos, thickness)) {
                ai.force_pathfinding = false;
                set_beeline(entity, target_pos);
                return;
            }
        }
        ai.target_velocity = { 0.f, 0.f };
        return;
    }

    vec2 waypoint = tilemap_system.tile_to_world(ai.path_tiles.back().x, ai.path_tiles.back().y);
    vec2 to_waypoint = waypoint - motion.position;
    float d_way = glm::length(to_waypoint);
    if (d_way <= PATH_WAYPOINT_RADIUS) {
        ai.path_tiles.pop_back();
        if (!ai.path_tiles.empty()) {
            waypoint = tilemap_system.tile_to_world(ai.path_tiles.back().x, ai.path_tiles.back().y);
            to_waypoint = waypoint - motion.position;
            d_way = glm::length(to_waypoint);
        }
    }
    if (d_way > 0.f) {
        ai.target_velocity = (to_waypoint / d_way) * move_speed;
    }
    else {
        ai.target_velocity = {0.f, 0.f};
    }
}


static void apply_demon_boss_enraged_tint(Entity entity) {
    if (registry.enemies.has(entity)) {
        registry.enemies.get(entity).color = DEMON_BOSS_ENRAGED_TINT;
    }
    if (registry.colors.has(entity)) {
        registry.colors.get(entity) = DEMON_BOSS_ENRAGED_TINT;
    }
}

static void spawn_demon_boss_reinforcements(Entity entity) {
    if (!registry.motions.has(entity) || !registry.enemies.has(entity)) return;

    const Motion& motion = registry.motions.get(entity);
    const Enemy& boss = registry.enemies.get(entity);
    Enemy demon_data = get_mob_default_stats(EnemyType::DEMON2);
    demon_data.tag = boss.tag;

    std::string spawn_source_name;
    if (registry.enemySpawnOrigins.has(entity)) {
        spawn_source_name = registry.enemySpawnOrigins.get(entity).source_name;
    }

    const vec2 offsets[] = {
        {7.f, 0.f},
        {0.f, 7.f},
        {-7.f, 0.f},
        {0.f, -7.f}
    };

    for (const vec2& offset : offsets) {
        Entity new_demon_entity = createEnemy(motion.position + offset, {85.f, 85.f}, ENEMY_COLOR,
                    demon_data, spawn_source_name);
        if (registry.aiStates.has(new_demon_entity)) {
            AIState& new_demon_ai_state = registry.aiStates.get(new_demon_entity);
            new_demon_ai_state.state = MobState::CHASE;
        }
    }
}

static void apply_snow_golem_enraged_tint(Entity entity) {
    if (registry.enemies.has(entity)) {
        registry.enemies.get(entity).color = SNOW_GOLEM_ENRAGED_TINT;
    }
    if (registry.colors.has(entity)) {
        registry.colors.get(entity) = SNOW_GOLEM_ENRAGED_TINT;
    }
}

static void restore_snow_golem_normal_tint(Entity entity, vec3 normal_color) {
    if (registry.enemies.has(entity)) {
        registry.enemies.get(entity).color = normal_color;
    }
    if (registry.colors.has(entity)) {
        registry.colors.get(entity) = normal_color;
    }
}

static Entity find_active_snow_golem_boss() {
    for (Entity entity : registry.enemies.entities) {
        if (!registry.enemies.has(entity) || !registry.motions.has(entity) ||
            registry.deathTimers.has(entity)) {
            continue;
        }
        const Enemy& enemy = registry.enemies.get(entity);
        if (enemy.etype == EnemyType::SNOW_GOLEM && enemy.current_hp > 0) {
            return entity;
        }
    }
    return Entity::invalid();
}

static void enemy_wander(Entity entity, float elapsed_ms) {
	if (!registry.aiStates.has(entity) || !registry.motions.has(entity) || !registry.enemies.has(entity)) return;
    AIState& ai = registry.aiStates.get(entity);
    Enemy& enemy = registry.enemies.get(entity);
    const float move_speed = current_enemy_move_speed(entity, enemy);
    ai.wander_timer_ms -= elapsed_ms;
    if (ai.wander_timer_ms <= 0.f) {
        bool move = (std::rand() % 3) != 0;
        if (move) {
            float x = ((float)(std::rand() % 201) - 100) / 100.f;
            float y = ((float)(std::rand() % 201) - 100) / 100.f;
            vec2 dir = { x, y };
            if (glm::length(dir) > 0.01f) dir = glm::normalize(dir);
            ai.wander_target = dir * (move_speed * 0.35f);
            ai.wander_timer_ms = 1500.f + (float)(std::rand() % 1000);
        }
        else {
            ai.wander_target = { 0.f, 0.f };
            ai.wander_timer_ms = 1000.f + (float)(std::rand() % 1000);
        }
    }
    ai.target_velocity = ai.wander_target;
}

static bool in_range(const Motion& m1, const Motion& m2, float range) {
    return glm::length(m2.position - m1.position) <= range;
}

static vec2 bat_swarm_velocity(Entity entity, const Motion& motion,
                               const Enemy& enemy, AIState& ai,
                               const Motion& player_motion) {
    // separation keeps bats from stacking,
    // cohesion pulls them toward the local flock center,
    // alignment nudges them toward the local flock heading.
    vec2 separation = {0.f, 0.f};
    vec2 cohesion_center = {0.f, 0.f};
    vec2 alignment = {0.f, 0.f};
    vec2 pressure = {0.f, 0.f};
    int neighbors = 0;

    for (Entity other : registry.enemies.entities) {
        if (other == entity || !registry.enemies.has(other) || !registry.motions.has(other)) {
            continue;
        }

        const Enemy& other_enemy = registry.enemies.get(other);
        if (!is_bat_enemy_type(other_enemy.etype)) {
            continue;
        }

        const Motion& other_motion = registry.motions.get(other);
        vec2 offset = other_motion.position - motion.position;
        float dist = glm::length(offset);
        if (dist > BAT_SWARM_NEIGHBOR_RADIUS) {
            continue;
        }

        ++neighbors;
        cohesion_center += other_motion.position;
        alignment += other_motion.velocity;
        if (dist < BAT_SWARM_SEPARATION_RADIUS) {
            float repel = 1.f - dist / BAT_SWARM_SEPARATION_RADIUS;
            separation -= (offset / dist) * repel;
        }
    }

    vec2 to_player = player_motion.position - motion.position;
    float player_dist = glm::length(to_player);
    vec2 player_dir = player_dist > 0.001f ? to_player / player_dist : vec2{1.f, 0.f};

    if (neighbors > 0) {
        cohesion_center /= static_cast<float>(neighbors);
        vec2 to_center = cohesion_center - motion.position;
        float center_len = glm::length(to_center);
        pressure += (to_center / center_len) * 0.7f;

        float align_len = glm::length(alignment);
        if (align_len > 0.001f) {
            pressure += (alignment / align_len) * 0.22f;
        }
    }

    pressure += separation * 0.65f;

    if (ai.swarm_retreating) {
        vec2 to_anchor = ai.swarm_anchor_position - motion.position;
        float anchor_dist = glm::length(to_anchor);
        if (anchor_dist > 0.001f) {
            pressure += (to_anchor / anchor_dist) * 2.6f;
        }
        pressure -= player_dir * 0.7f;
    } else if (ai.swarm_phase_timer_ms > 0.f) {
        pressure += player_dir * 2.2f;
        vec2 tangent = {-player_dir.y, player_dir.x};
        pressure += tangent * 0.12f * std::sin(ai.swarm_orbit_angle);
    } else if (ai.swarm_attack_cooldown_ms > 600.f) {
        vec2 to_anchor = ai.swarm_anchor_position - motion.position;
        float anchor_dist = glm::length(to_anchor);
        if (anchor_dist > 0.001f) {
            pressure += (to_anchor / anchor_dist) * 2.1f;
        }
        pressure -= player_dir * 0.8f;
    } else {
        pressure += player_dir * 0.35f;

        vec2 tangent = {-player_dir.y, player_dir.x};
        float desired_orbit = BAT_SWARM_ORBIT_RADIUS + 3.f * std::sin(ai.swarm_orbit_angle);
        if (player_dist > desired_orbit + 6.f) {
            pressure += player_dir * 1.25f;
        } else if (player_dist < desired_orbit - 6.f) {
            pressure -= player_dir * 1.45f;
        } else {
            pressure += tangent * 1.55f;
        }
    }

    float pressure_len = glm::length(pressure);
    if (pressure_len <= 0.001f) {
        return {0.f, 0.f};
    }

    float speed_scale = 1.f;
    if (ai.swarm_retreating) {
        speed_scale = 1.2f;
    } else if (ai.swarm_phase_timer_ms > 0.f) {
        speed_scale = 1.25f;
    } else if (ai.swarm_attack_cooldown_ms > 600.f) {
        speed_scale = 1.05f;
    } else if (player_dist < BAT_SWARM_ATTACK_RADIUS) {
        speed_scale = 0.95f;
    } else if (player_dist > enemy.detection_radius * 0.75f) {
        speed_scale = 0.8f;
    }

    return (pressure / pressure_len) *
           current_enemy_move_speed(entity, enemy) * speed_scale;
}

namespace {
    // C++ random number generator
    std::default_random_engine rng = std::default_random_engine(std::random_device()());
    std::uniform_real_distribution<float> uniform_dist; // number between 0..1

    void move_toward_position(Entity entity, vec2 target_pos) {
        if (!registry.motions.has(entity) || !registry.aiStates.has(entity) ||
            !registry.enemies.has(entity)) {
            return;
        }

        Motion& motion = registry.motions.get(entity);
        AIState& ai = registry.aiStates.get(entity);
        const vec2 half_extents = get_collision_box(motion) * 0.5f;
        const float thickness = std::max(2.f, half_extents.x);

        if (tilemap_system.has_line_of_sight(motion.position, target_pos, thickness)) {
            ai.path_tiles.clear();
            ai.force_pathfinding = false;
            set_beeline(entity, target_pos);
            return;
        }

        const ivec2 current_target_tile =
            tilemap_system.world_to_tile(target_pos.x, target_pos.y);
        if (ai.path_recalc_timer_ms <= 0.f || ai.force_pathfinding ||
            current_target_tile != ai.target_tile || ai.path_tiles.empty()) {
            const ivec2 enemy_tile =
                tilemap_system.world_to_tile(motion.position.x, motion.position.y);
            ai.path_tiles = astar_path(enemy_tile, current_target_tile, half_extents);
            ai.target_tile = current_target_tile;
            ai.path_recalc_timer_ms = 350.f + (uniform_dist(rng) * 250.f);
        }

        follow_tile_path(entity);
    }

    std::shared_ptr<DT::Node> get_shared_pathfinding_logic() {
        static std::shared_ptr<DT::Node> shared_pathfinding_root = nullptr;

        if (shared_pathfinding_root == nullptr) {
            // Actions
            auto beeline_to_player = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
                AIState& ai = registry.aiStates.get(entity);
                Entity target = ai.target_entity;
                if (!registry.motions.has(target)) return;
                const vec2 target_pos =
                    get_shared_pathfinding_target_position(entity, target);

                ai.last_seen_position = target_pos;
                ai.has_last_seen_position = true;

                set_beeline(entity, target_pos);
                ai.path_tiles.clear();
                });

            auto beeline_to_last_seen = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
                AIState& ai = registry.aiStates.get(entity);
                set_beeline(entity, ai.last_seen_position);
                ai.path_tiles.clear();
                });

            auto calculate_astar = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
                Motion& motion = registry.motions.get(entity);
                AIState& ai = registry.aiStates.get(entity);
                Entity target = ai.target_entity;
                if (!registry.motions.has(target)) return;
                const vec2 target_pos =
                    get_shared_pathfinding_target_position(entity, target);

                ivec2 enemy_tile = tilemap_system.world_to_tile(motion.position.x, motion.position.y);
                ivec2 target_tile = tilemap_system.world_to_tile(target_pos.x, target_pos.y);
                vec2 half_extents = get_collision_box(motion) * 0.5f;
                std::vector<ivec2> calculated_path = astar_path(enemy_tile, target_tile, half_extents);
                if (!calculated_path.empty()) {
                    ai.path_tiles = calculated_path;
                }
                ai.target_tile = target_tile;

                ai.path_recalc_timer_ms = 500.f + (uniform_dist(rng) * 500.f);
                });

            auto follow_path = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
                follow_tile_path(entity);
                });

            // Decisions
            auto path_needs_recalc = std::make_shared<DT::Decision>([](Entity entity) {
                AIState& ai = registry.aiStates.get(entity);
                if (registry.players.entities.empty()) return false;
                if (ai.path_recalc_timer_ms > 0.f) return false;

                Entity target = ai.target_entity;
                if (!registry.motions.has(target)) return false;
                const vec2 target_pos =
                    get_shared_pathfinding_target_position(entity, target);
                ivec2 target_tile = tilemap_system.world_to_tile(target_pos.x, target_pos.y);
                return ai.target_tile.x != target_tile.x || ai.target_tile.y != target_tile.y;
                }, calculate_astar, nullptr);

            auto pathfinding_sequence = std::make_shared<DT::Sequence>();
            pathfinding_sequence->add_node(path_needs_recalc);
            pathfinding_sequence->add_node(follow_path);

            auto last_seen_logic = std::make_shared<DT::Decision>([](Entity entity) {
                AIState& ai = registry.aiStates.get(entity);
                if (ai.force_pathfinding || !ai.has_last_seen_position) return false;

                Motion& motion = registry.motions.get(entity);
                float dist = glm::length(ai.last_seen_position - motion.position);
                if (dist < PATH_WAYPOINT_RADIUS) {
                    ai.has_last_seen_position = false;
                    return false;
                }
                return true;
                }, beeline_to_last_seen, pathfinding_sequence);

            shared_pathfinding_root = std::make_shared<DT::Decision>([](Entity entity) {
                AIState& ai = registry.aiStates.get(entity);
                if (ai.force_pathfinding) return false;
                Motion& motion = registry.motions.get(entity);
                if (registry.players.entities.empty()) return false;
                Entity target = ai.target_entity;
                if (!registry.motions.has(target)) return false;
                const vec2 target_pos =
                    get_shared_pathfinding_target_position(entity, target);
                float thickness = get_collision_box(motion).x * 0.5f;
                return tilemap_system.has_line_of_sight(motion.position, target_pos, thickness);
                }, beeline_to_player, last_seen_logic);
        }
        return shared_pathfinding_root;
    }

    std::shared_ptr<DT::Node> initialize_close_range_dt() {
        // Actions
        auto set_chase_state = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
			AIState& ai = registry.aiStates.get(entity);
			ai.state = MobState::CHASE;
			ai.target_entity = registry.players.entities[0];
        });

        auto set_run_anim = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            Motion& motion = registry.motions.get(entity);
            if (glm::length(motion.velocity) > 0.f) {
                set_enemy_run_anim(entity, motion.velocity);
            }
            else {
                set_enemy_idle_anim(entity);
            }
        });

        auto wander = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            enemy_wander(entity, elapsed_ms);
        });

        auto set_wander_anim = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            set_enemy_wander_anim(entity);
        });

        auto retreat = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
			AIState& ai = registry.aiStates.get(entity);
            ai.state = MobState::RETREATING;
			ai.target_entity = registry.specialAbilities.entities[0]; // mama boar; might need to change this if we add more mobs w/ special abilities
            });

        auto set_stay_still = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (registry.aiStates.has(entity)) {
                registry.aiStates.get(entity).target_velocity = { 0.f, 0.f };
            }
			set_enemy_idle_anim(entity);
			});

        auto start_close_range_attack = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.closeRangeAttacks.has(entity)) {
                CloseRangeAttack& new_attack = registry.closeRangeAttacks.emplace(entity);
                configure_phased_attack(entity, new_attack);
            }
            CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
            Motion& motion = registry.motions.get(entity);

            Entity player = registry.players.entities[0];
            Motion& player_motion = registry.motions.get(player);
            vec2 to_player = player_motion.position - motion.position;
            float dist = glm::length(to_player);

            attack.phase = CloseRangeAttackPhase::WINDUP;
            attack.phase_timer_ms = attack.windup_duration_ms;
            attack.attack_direction = (dist > 0.01f) ? to_player / dist : vec2{1.f, 0.f};
            attack.has_hit_player = false;
            attack.is_stationary_attack =
                enemy_uses_charge_through_attack(entity) ? false : (dist <= attack.melee_range);
            prepare_charge_through_attack(entity, attack, dist);

            // Stop moving and start attack animation
            motion.velocity = {0.f, 0.f};
            if (registry.aiStates.has(entity)) {
                registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
            }
            set_phased_attack_anim(entity, attack.attack_direction);
        });

        auto execute_close_range_attack = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.closeRangeAttacks.has(entity)) return;
            CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
            Motion& motion = registry.motions.get(entity);

            attack.phase_timer_ms -= elapsed_ms;

            if (attack.phase == CloseRangeAttackPhase::WINDUP) {
                // Stop and telegraph attack; direction is locked at attack start.
                motion.velocity = {0.f, 0.f};
                if (registry.aiStates.has(entity)) {
                    registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                }

                // Hold on frame 2 (third frame) once animation reaches it
                if (registry.spriteSheets.has(entity)) {
                    SpriteSheet& ss = registry.spriteSheets.get(entity);
                    if (ss.col >= 2) {
                        ss.col = 2;  // Hold on frame 3 (0-indexed = 2)
                        ss.elapsed_time_ms = 0.f;
                    }
                }

                if (attack.phase_timer_ms <= 0.f) {
                    // Transition to strike - DO NOT re-aim, keep locked direction
                    attack.phase = CloseRangeAttackPhase::STRIKE;
                    attack.phase_timer_ms = attack.strike_duration_ms;
                    attack.strike_start_timer_ms = attack.strike_duration_ms;

                    // Play strike animation (frames 4-5) with locked direction
                    set_phased_strike_anim(entity, attack.attack_direction);
                }
            }
            else if (attack.phase == CloseRangeAttackPhase::STRIKE) {
                if (enemy_uses_charge_through_attack(entity)) {
                    float progress = 1.f;
                    if (attack.strike_start_timer_ms > 0.f) {
                        progress = 1.f - (attack.phase_timer_ms / attack.strike_start_timer_ms);
                    }
                    float speed_factor = get_charge_through_speed_factor(progress);
                    vec2 charge_vel =
                        attack.attack_direction * (attack.charge_speed * speed_factor);
                    motion.velocity = charge_vel;
                    if (registry.aiStates.has(entity)) {
                        registry.aiStates.get(entity).target_velocity = charge_vel;
                    }
                } else {
                    bool should_hold_position = attack.is_stationary_attack;
                    if (!should_hold_position && !registry.players.entities.empty()) {
                        Entity player = registry.players.entities[0];
                        if (registry.motions.has(player)) {
                            const Motion& player_motion = registry.motions.get(player);
                            float dist_to_player = glm::length(player_motion.position - motion.position);
                            should_hold_position = (dist_to_player <= attack.melee_range);
                        }
                    }

                    if (!should_hold_position) {
                    // Calculate eased speed - ease out (fast start, slow end)
                    float t = 1.0f - (attack.phase_timer_ms / attack.strike_start_timer_ms);
                    // Ease out quad: 1 - (1-t)^2
                    float ease_factor = 1.0f - (1.0f - t) * (1.0f - t);
                    // Invert for deceleration: start fast, end slow
                    float speed_factor = 1.0f - (ease_factor * 0.7f); // Keep some speed at end

                    // Charge forward in LOCKED attack direction with eased speed
                    vec2 charge_vel = attack.attack_direction * (attack.charge_speed * speed_factor);
                    motion.velocity = charge_vel;
                    if (registry.aiStates.has(entity)) {
                        registry.aiStates.get(entity).target_velocity = charge_vel;
                    }
                } else {
                    // Stationary attack - stay still
                    motion.velocity = {0.f, 0.f};
                    if (registry.aiStates.has(entity)) {
                        registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                    }
                }
                }

                if (attack.phase_timer_ms <= 0.f) {
                    // Transition to recovery
                    attack.phase = CloseRangeAttackPhase::RECOVERY;
                    attack.phase_timer_ms = attack.recovery_duration_ms;
                    motion.velocity = {0.f, 0.f};
                    if (registry.aiStates.has(entity)) {
                        registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                    }
                }
            }
            else if (attack.phase == CloseRangeAttackPhase::RECOVERY) {
                // Stop and recover
                motion.velocity = {0.f, 0.f};
                if (registry.aiStates.has(entity)) {
                    registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                }
                set_enemy_idle_anim(entity);

                if (attack.phase_timer_ms <= 0.f) {
                    // Attack finished - set cooldown
                    attack.phase = CloseRangeAttackPhase::NONE;

                    if (registry.enemies.has(entity) &&
                        registry.enemies.get(entity).etype == EnemyType::SLIME1) {
                        trigger_enemy_self_destruct(entity);
                        return;
                    }

                    float cooldown_mult = 1.0f;
                    if (!enemy_uses_charge_through_attack(entity) &&
                        attack.is_stationary_attack && !registry.players.entities.empty()) {
                        Entity player = registry.players.entities[0];
                        if (registry.motions.has(player)) {
                            Motion& player_motion = registry.motions.get(player);
                            float dist_to_player = glm::length(player_motion.position - motion.position);
                            if (dist_to_player <= attack.melee_range * 1.5f) {
                                cooldown_mult = 0.5f;  // Half cooldown if player still close
                            }
                        }
                    }
                    attack.current_cooldown_ms = attack.cooldown_ms * cooldown_mult;
                }
            }
        });

        // Decisions
        auto pathfinding_logic = get_shared_pathfinding_logic();

        auto chase_sequence = std::make_shared<DT::Sequence>();
        chase_sequence->add_node(set_chase_state);
        chase_sequence->add_node(pathfinding_logic);
        chase_sequence->add_node(set_run_anim);

        // Attack sequence
        auto attack_sequence = std::make_shared<DT::Sequence>();
        attack_sequence->add_node(execute_close_range_attack);

        // Decision: is the enemy currently in a close-range attack sequence?
        auto is_attacking_decision = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.closeRangeAttacks.has(entity)) return false;
            return registry.closeRangeAttacks.get(entity).phase != CloseRangeAttackPhase::NONE;
        }, attack_sequence, nullptr);

        // Decision: should the enemy start a close-range attack?
        auto can_attack_decision = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.enemies.has(entity)) return false;
            EnemyType etype = registry.enemies.get(entity).etype;
            if (!uses_close_range_attack(etype)) return false;

            // Check close-range attack cooldown
            if (registry.closeRangeAttacks.has(entity)) {
                CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
                if (attack.current_cooldown_ms > 0.f) return false;
            }

            Motion& motion = registry.motions.get(entity);
            Entity player = registry.players.entities[0];
            Motion& player_motion = registry.motions.get(player);

            float dist = glm::length(player_motion.position - motion.position);
            float attack_range = get_close_range_attack_start_range(entity);

            return dist <= attack_range && tilemap_system.has_line_of_sight(motion.position, player_motion.position);
        }, start_close_range_attack, chase_sequence);

        // Combined attack logic
        auto attack_or_chase = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.closeRangeAttacks.has(entity)) return false;
            return registry.closeRangeAttacks.get(entity).phase != CloseRangeAttackPhase::NONE;
        }, attack_sequence, can_attack_decision);

        auto idle_sequence = std::make_shared<DT::Sequence>();
        idle_sequence->add_node(wander);
        idle_sequence->add_node(set_wander_anim);

		auto retreat_sequence = std::make_shared<DT::Sequence>();
		retreat_sequence->add_node(retreat);
		retreat_sequence->add_node(pathfinding_logic);
		retreat_sequence->add_node(set_wander_anim);

        auto close_to_mama_decision = std::make_shared<DT::Decision>([](Entity entity) {
            AIState& ai = registry.aiStates.get(entity);
            Entity mama = ai.target_entity;

            if (!registry.motions.has(mama) || !registry.healers.has(mama)) return false;

            Motion& motion = registry.motions.get(entity);
            Motion& mama_motion = registry.motions.get(mama);
            float heal_radius = registry.healers.get(mama).heal_radius;

            return in_range(motion, mama_motion, heal_radius);
            },
            set_stay_still,
            retreat_sequence);

        auto return_to_chase_decision = std::make_shared<DT::Decision>([](Entity entity) {
            return registry.enemies.get(entity).current_hp == registry.enemies.get(entity).max_hp;
            },
            attack_or_chase,
            close_to_mama_decision);

        auto detected_decision = std::make_shared<DT::Decision>([](Entity entity) {
            AIState& ai = registry.aiStates.get(entity);
            if (ai.state == MobState::CHASE) return true;
			Enemy& enemy = registry.enemies.get(entity);

            Motion& motion = registry.motions.get(entity);
            Entity player = registry.players.entities[0];
            Motion& player_motion = registry.motions.get(player);
			bool in_aggro_range = in_range(motion, player_motion, enemy.detection_radius);
            return in_aggro_range && tilemap_system.has_line_of_sight(motion.position, player_motion.position);
        }, attack_or_chase, idle_sequence);

        auto retreat_to_mama_decision = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.enemies.has(entity)) return false;
            EnemyType etype = registry.enemies.get(entity).etype;
            if (etype != EnemyType::BOAR && etype != EnemyType::FOX) return false;
            if (registry.specialAbilities.entities.empty()) return false; // for now, mama boar is only one with special ability
            Entity mama = registry.specialAbilities.entities[0];
            if (!registry.aiStates.has(mama)) return false;
            AIState& mama_ai = registry.aiStates.get(mama);
            AIState& ai = registry.aiStates.get(entity);
            Enemy& enemy = registry.enemies.get(entity);
            return mama_ai.state == MobState::IDLE && (ai.state == MobState::RETREATING || enemy.current_hp * 10 <= enemy.max_hp * 5); // current hp <= 50% max hp
            },
            return_to_chase_decision,
            detected_decision);

		std::shared_ptr<DT::Node> root = std::make_shared<DT::Decision>([](Entity entity) {
			return registry.motions.has(entity) && registry.enemies.has(entity) && registry.aiStates.has(entity) && !registry.players.entities.empty();
        }, retreat_to_mama_decision, nullptr);

        return root;
    }

    std::shared_ptr<DT::Node> initialize_mama_boar_dt() {
        // Actions
        auto heal_boars = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            Motion& motion = registry.motions.get(entity);
			Healer& mama_boar = registry.healers.get(entity);
            if (mama_boar.current_heal_cooldown_ms > 0.f) return;
            mama_boar.current_heal_cooldown_ms = mama_boar.heal_cooldown_ms;
            for (Entity other : registry.enemies.entities) {
                if (other == entity) continue;
                Enemy& enemy = registry.enemies.get(other);
                if (enemy.etype != EnemyType::BOAR) continue;
                Motion& other_motion = registry.motions.get(other);
                if (in_range(other_motion, motion, mama_boar.heal_radius) && enemy.current_hp < enemy.max_hp) {
                    enemy.current_hp = std::min(enemy.current_hp + (int)MAMA_BOAR_HEAL_AMOUNT, enemy.max_hp);
					particle_system.createRegenParticle(other_motion.position);
                }
            }
			});

        auto set_stay_still = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (registry.aiStates.has(entity)) {
                registry.aiStates.get(entity).target_velocity = { 0.f, 0.f };
            }
			});

        auto wander = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            enemy_wander(entity, elapsed_ms);
            });

        auto set_wander_anim = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            set_enemy_wander_anim(entity);
			});

        auto set_run_anim = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            Motion& motion = registry.motions.get(entity);
            if (glm::length(motion.velocity) > 0.f) {
                set_enemy_run_anim(entity, motion.velocity);
            }
            else {
                set_enemy_idle_anim(entity);
            }
			});

        // maybe can add a howl sound and animation to call allies (extra)
        auto set_chase_state = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            AIState& ai = registry.aiStates.get(entity);
            if (ai.state == MobState::CHASE) return;
            AISystem::trigger_all_boars_chase(entity);
            });

        auto transition_special_ability = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.specialAbilities.has(entity)) return;
			SpecialAbility& ability = registry.specialAbilities.get(entity);
			ability.curr_phase_timer_ms -= elapsed_ms;

            if (ability.curr_phase_timer_ms <= 0.f) {
                if (ability.current_phase == AbilityPhase::ACTIVE) {
                    ability.current_phase = AbilityPhase::RECOVERY;
                    ability.curr_phase_timer_ms = ability.recovery_duration_ms;
                }
                else if (ability.current_phase == AbilityPhase::WINDUP) {
                    ability.current_phase = AbilityPhase::ACTIVE;
                    ability.curr_phase_timer_ms = ability.active_duration_ms;

					if (ability.current_type == AbilityType::CHARGE && registry.chargeAbilities.has(entity)) {
                        Entity player = registry.players.entities[0];
                        const Motion& player_motion = registry.motions.get(player);
                        Motion& motion = registry.motions.get(entity);
                        vec2 to_player = player_motion.position - motion.position;

                        ChargeAbility& charge = registry.chargeAbilities.get(entity);
                        charge.direction = glm::normalize(to_player);
                        charge.has_hit_player = false;
                        set_mama_boar_charge_active_anim(entity, charge.direction);
                    }

                }
                else if (ability.current_phase == AbilityPhase::RECOVERY) {
                    ability.current_phase = AbilityPhase::READY;
                    ability.current_type = AbilityType::NONE;
                    ability.curr_phase_timer_ms = 0.f;
					ability.current_cooldown_timer = ability.ability_cooldown_low_ms + (uniform_dist(rng) * (ability.ability_cooldown_high_ms - ability.ability_cooldown_low_ms));
                }
            }
		});

        auto execute_special_ability = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.specialAbilities.has(entity)) return;
			SpecialAbility& ability = registry.specialAbilities.get(entity);
			Motion& motion = registry.motions.get(entity);

            if (ability.current_phase == AbilityPhase::WINDUP) {
				motion.velocity = { 0.f, 0.f };
                if (registry.aiStates.has(entity)) {
                    registry.aiStates.get(entity).target_velocity = { 0.f, 0.f };
                }
                if (ability.current_type == AbilityType::CHARGE) {
                    particle_system.createMamaBoarChargeParticle(motion.position, false);
                }
			}
            else if (ability.current_phase == AbilityPhase::ACTIVE) {
                if (ability.current_type == AbilityType::STOMP) {
				}
                else if (ability.current_type == AbilityType::CHARGE && registry.chargeAbilities.has(entity)) {
                    ChargeAbility& charge = registry.chargeAbilities.get(entity);
                    vec2 charge_vel = charge.direction * charge.speed;
                    motion.velocity = charge_vel;
                    if (registry.aiStates.has(entity)) {
                        registry.aiStates.get(entity).target_velocity = charge_vel;
                    }
                    particle_system.createMamaBoarChargeParticle(motion.position, true);
                }
			}
            else if (ability.current_phase == AbilityPhase::RECOVERY) {
				motion.velocity = { 0.f, 0.f };
                if (registry.aiStates.has(entity)) {
                    registry.aiStates.get(entity).target_velocity = { 0.f, 0.f };
                }
                set_enemy_idle_anim(entity);
            }
            });

        auto set_stomp = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.specialAbilities.has(entity)) return;
			SpecialAbility& ability = registry.specialAbilities.get(entity);
			ability.current_type = AbilityType::STOMP;
			ability.current_phase = AbilityPhase::WINDUP;
            ability.curr_phase_timer_ms = ability.windup_duration_ms;
            });

        auto set_charge = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.specialAbilities.has(entity)) return;
			SpecialAbility& ability = registry.specialAbilities.get(entity);
			ability.current_type = AbilityType::CHARGE;
			ability.current_phase = AbilityPhase::WINDUP;
			ability.curr_phase_timer_ms = ability.windup_duration_ms;

            Entity player = registry.players.entities[0];
            const Motion& player_motion = registry.motions.get(player);
            Motion& motion = registry.motions.get(entity);
            vec2 to_player = player_motion.position - motion.position;
            set_mama_boar_charge_windup_anim(entity, to_player);
            });

        auto pathfinding_logic = get_shared_pathfinding_logic();

        // Mama boar close-range attack actions
        auto start_mama_boar_attack = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.closeRangeAttacks.has(entity)) {
                CloseRangeAttack& new_attack = registry.closeRangeAttacks.emplace(entity);
                new_attack.cooldown_ms = 900.f;  // Faster repeat charge cadence
                new_attack.attack_hitbox_width = 40.f;  // Much bigger hitbox
                new_attack.attack_hitbox_depth = 35.f;
                new_attack.melee_range = 32.f;  // Bigger melee range
                new_attack.charge_speed = 140.f;  // Slower charge
                new_attack.strike_duration_ms = 600.f;  // Much longer charge
                new_attack.recovery_duration_ms = 220.f;
            }
            CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
            Motion& motion = registry.motions.get(entity);

            // Get direction to player
            Entity player = registry.players.entities[0];
            Motion& player_motion = registry.motions.get(player);
            vec2 to_player = player_motion.position - motion.position;
            float dist = glm::length(to_player);

            attack.phase = CloseRangeAttackPhase::WINDUP;
            attack.phase_timer_ms = attack.windup_duration_ms;
            attack.attack_direction = (dist > 0.01f) ? to_player / dist : vec2{1.f, 0.f};
            attack.has_hit_player = false;
            attack.is_stationary_attack =
                enemy_uses_charge_through_attack(entity) ? false : (dist <= attack.melee_range);
            prepare_charge_through_attack(entity, attack, dist);

            // Stop moving and start attack animation
            motion.velocity = {0.f, 0.f};
            if (registry.aiStates.has(entity)) {
                registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
            }
            set_phased_attack_anim(entity, attack.attack_direction);
        });

        auto execute_mama_boar_attack = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.closeRangeAttacks.has(entity)) return;
            CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
            Motion& motion = registry.motions.get(entity);

            attack.phase_timer_ms -= elapsed_ms;

            if (attack.phase == CloseRangeAttackPhase::WINDUP) {
                motion.velocity = {0.f, 0.f};
                if (registry.aiStates.has(entity)) {
                    registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                }

                if (registry.spriteSheets.has(entity)) {
                    SpriteSheet& ss = registry.spriteSheets.get(entity);
                    if (ss.col >= 2) {
                        ss.col = 2;
                        ss.elapsed_time_ms = 0.f;
                    }
                }

                if (attack.phase_timer_ms <= 0.f) {
                    attack.phase = CloseRangeAttackPhase::STRIKE;
                    attack.phase_timer_ms = attack.strike_duration_ms;
                    attack.strike_start_timer_ms = attack.strike_duration_ms;
                    set_phased_strike_anim(entity, attack.attack_direction);
                }
            }
            else if (attack.phase == CloseRangeAttackPhase::STRIKE) {
                if (enemy_uses_charge_through_attack(entity)) {
                    float progress = 1.f;
                    if (attack.strike_start_timer_ms > 0.f) {
                        progress = 1.f - (attack.phase_timer_ms / attack.strike_start_timer_ms);
                    }
                    float speed_factor = get_charge_through_speed_factor(progress);
                    vec2 charge_vel =
                        attack.attack_direction * (attack.charge_speed * speed_factor);
                    motion.velocity = charge_vel;
                    if (registry.aiStates.has(entity)) {
                        registry.aiStates.get(entity).target_velocity = charge_vel;
                    }
                } else {
                    bool should_hold_position = attack.is_stationary_attack;
                    if (!should_hold_position && !registry.players.entities.empty()) {
                        Entity player = registry.players.entities[0];
                        if (registry.motions.has(player)) {
                            const Motion& player_motion = registry.motions.get(player);
                            float dist_to_player = glm::length(player_motion.position - motion.position);
                            should_hold_position = (dist_to_player <= attack.melee_range);
                        }
                    }

                    if (!should_hold_position) {
                        float t = 1.0f - (attack.phase_timer_ms / attack.strike_start_timer_ms);
                        float ease_factor = 1.0f - (1.0f - t) * (1.0f - t);
                        float speed_factor = 1.0f - (ease_factor * 0.7f);

                        vec2 charge_vel = attack.attack_direction * (attack.charge_speed * speed_factor);
                        motion.velocity = charge_vel;
                        if (registry.aiStates.has(entity)) {
                            registry.aiStates.get(entity).target_velocity = charge_vel;
                        }
                    } else {
                        motion.velocity = {0.f, 0.f};
                        if (registry.aiStates.has(entity)) {
                            registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                        }
                    }
                }

                if (attack.phase_timer_ms <= 0.f) {
                    attack.phase = CloseRangeAttackPhase::RECOVERY;
                    attack.phase_timer_ms = attack.recovery_duration_ms;
                    motion.velocity = {0.f, 0.f};
                    if (registry.aiStates.has(entity)) {
                        registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                    }
                }
            }
            else if (attack.phase == CloseRangeAttackPhase::RECOVERY) {
                motion.velocity = {0.f, 0.f};
                if (registry.aiStates.has(entity)) {
                    registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                }
                set_enemy_idle_anim(entity);

                if (attack.phase_timer_ms <= 0.f) {
                    attack.phase = CloseRangeAttackPhase::NONE;

                    float cooldown_mult = 1.0f;
                    if (!enemy_uses_charge_through_attack(entity) &&
                        attack.is_stationary_attack && !registry.players.entities.empty()) {
                        Entity player = registry.players.entities[0];
                        if (registry.motions.has(player)) {
                            Motion& player_motion = registry.motions.get(player);
                            float dist_to_player = glm::length(player_motion.position - motion.position);
                            if (dist_to_player <= attack.melee_range * 1.5f) {
                                cooldown_mult = 0.5f;
                            }
                        }
                    }
                    attack.current_cooldown_ms = attack.cooldown_ms * cooldown_mult;
                }
            }
        });

        // Mama boar close-range attack decision tree nodes
        auto mama_attack_sequence = std::make_shared<DT::Sequence>();
        mama_attack_sequence->add_node(execute_mama_boar_attack);

        auto can_mama_attack_decision = std::make_shared<DT::Decision>([](Entity entity) {
            if (registry.closeRangeAttacks.has(entity)) {
                CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
                if (attack.current_cooldown_ms > 0.f) return false;
            }

            Motion& motion = registry.motions.get(entity);
            Entity player = registry.players.entities[0];
            Motion& player_motion = registry.motions.get(player);

            float dist = glm::length(player_motion.position - motion.position);
            float attack_range = 40.f;  // Slightly larger attack range for mama boar

            return dist <= attack_range && tilemap_system.has_line_of_sight(motion.position, player_motion.position);
        }, start_mama_boar_attack, nullptr);

        auto mama_attack_or_chase = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.closeRangeAttacks.has(entity)) return false;
            return registry.closeRangeAttacks.get(entity).phase != CloseRangeAttackPhase::NONE;
        }, mama_attack_sequence, can_mama_attack_decision);

        // Decisions
        auto idle_sequence = std::make_shared<DT::Sequence>();
        idle_sequence->add_node(wander);
        idle_sequence->add_node(set_wander_anim);

        auto heal_boars_sequence = std::make_shared<DT::Sequence>();
        heal_boars_sequence->add_node(set_stay_still);
		heal_boars_sequence->add_node(heal_boars);
		heal_boars_sequence->add_node(set_wander_anim);

        auto special_ability_sequence = std::make_shared<DT::Sequence>();
        special_ability_sequence->add_node(transition_special_ability);
        special_ability_sequence->add_node(execute_special_ability);

		auto pathfinding_sequence = std::make_shared<DT::Sequence>();
        pathfinding_sequence->add_node(pathfinding_logic);
        pathfinding_sequence->add_node(set_run_anim);

        auto wounded_ally_nearby_decision = std::make_shared<DT::Decision>([](Entity entity) {
            Motion& motion = registry.motions.get(entity);
			Healer& mama_boar = registry.healers.get(entity);
            for (Entity other : registry.enemies.entities) {
                if (other == entity) continue;
                Enemy& enemy = registry.enemies.get(other);
                if (enemy.etype != EnemyType::BOAR) continue;
                Motion& other_motion = registry.motions.get(other);
                if (in_range(other_motion, motion, mama_boar.heal_radius) && enemy.current_hp < enemy.max_hp) {
                    return true;
                }
            }
            return false;
			},
            heal_boars_sequence,
            idle_sequence);

        auto stomp_or_charge_decision = std::make_shared<DT::Decision>([](Entity entity) {
            return uniform_dist(rng) < 0.f; // stomp turned off for now; not implemented
            },
            set_stomp,
            set_charge);

        auto close_enough_to_stomp_decision = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.stompAbilities.has(entity)) return false;
            Motion& motion = registry.motions.get(entity);
            Motion& player_motion = registry.motions.get(registry.players.entities[0]);
            return in_range(motion, player_motion, registry.stompAbilities.get(entity).radius);
            },
            stomp_or_charge_decision,
            set_charge);

        auto can_perform_special_decision = std::make_shared<DT::Decision>([](Entity entity) {
			if (!registry.specialAbilities.has(entity) || !registry.chargeAbilities.has(entity)) return false;
			SpecialAbility& ability = registry.specialAbilities.get(entity);
            if (ability.current_cooldown_timer > 0.f) return false;

			Motion& motion = registry.motions.get(entity);
			Motion& player_motion = registry.motions.get(registry.players.entities[0]);
            return in_range(player_motion, motion, registry.chargeAbilities.get(entity).range) && tilemap_system.has_line_of_sight(motion.position, player_motion.position);
            },
            close_enough_to_stomp_decision,
            pathfinding_sequence);

        auto chase_logic_gate = std::make_shared<DT::Decision>([](Entity entity) {
            // First check if currently doing a close-range attack
            if (registry.closeRangeAttacks.has(entity) &&
                registry.closeRangeAttacks.get(entity).phase != CloseRangeAttackPhase::NONE) {
                return true;  // Will go to mama_attack_or_chase which handles attack execution
            }
            // Then check special ability
            SpecialAbility& ability = registry.specialAbilities.get(entity);
            return ability.current_phase != AbilityPhase::READY;
            },
            std::make_shared<DT::Decision>([](Entity entity) {
                // If already in a close-range attack, execute it
                if (registry.closeRangeAttacks.has(entity) &&
                    registry.closeRangeAttacks.get(entity).phase != CloseRangeAttackPhase::NONE) {
                    return true;
                }
                return false;
            }, mama_attack_sequence, special_ability_sequence),
            std::make_shared<DT::Decision>([](Entity entity) {
                // Check if a close-range attack is available first
                if (registry.closeRangeAttacks.has(entity)) {
                    CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
                    if (attack.current_cooldown_ms > 0.f) return false;
                }

                Motion& motion = registry.motions.get(entity);
                Entity player = registry.players.entities[0];
                Motion& player_motion = registry.motions.get(player);

                float dist = glm::length(player_motion.position - motion.position);
                return dist <= 40.f && tilemap_system.has_line_of_sight(motion.position, player_motion.position);
            }, start_mama_boar_attack, can_perform_special_decision));

        auto chase_sequence = std::make_shared<DT::Sequence>();
        chase_sequence->add_node(set_chase_state);
        chase_sequence->add_node(chase_logic_gate);

        auto detected_decision = std::make_shared<DT::Decision>([](Entity entity) {
            AIState& ai = registry.aiStates.get(entity);
            if (ai.state == MobState::CHASE) return true;
			Enemy& enemy = registry.enemies.get(entity);

            Motion& motion = registry.motions.get(entity);
            Entity player = registry.players.entities[0];
            Motion& player_motion = registry.motions.get(player);
            bool in_aggro_range = in_range(motion, player_motion, enemy.detection_radius);
            return in_aggro_range && tilemap_system.has_line_of_sight(motion.position, player_motion.position);
            }, chase_sequence, wounded_ally_nearby_decision);

        std::shared_ptr<DT::Node> root = std::make_shared<DT::Decision>([](Entity entity) {
            return registry.motions.has(entity) &&
                registry.enemies.has(entity) &&
                registry.aiStates.has(entity) &&
                registry.healers.has(entity) &&
                registry.specialAbilities.has(entity) &&
                !registry.players.entities.empty();
            }, detected_decision, nullptr);

        return root;
    }

    std::shared_ptr<DT::Node> initialize_hare_dt() {
        auto hare_dash = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.aiStates.has(entity) || !registry.motions.has(entity) || !registry.enemies.has(entity)) return;
            AIState& ai = registry.aiStates.get(entity);
            Motion& motion = registry.motions.get(entity);
            Enemy& enemy = registry.enemies.get(entity);
            const float move_speed = current_enemy_move_speed(entity, enemy);

            ai.hare_timer_ms -= elapsed_ms;
            if (ai.hare_timer_ms <= 0.f) {
                float angle = ((float)std::rand() / (float)RAND_MAX) * 2.f * M_PI;
                vec2 dir = { std::cos(angle), std::sin(angle) };
                motion.velocity = dir * move_speed;
                ai.hare_timer_ms = 2000.f;

                set_hare_run(entity, motion.velocity);
            } else if (ai.hare_timer_ms < 1500.f) {
                motion.velocity = {0.f, 0.f};
                if (registry.spriteSheets.has(entity)) {
                    registry.spriteSheets.get(entity).frame_count = 1;
                }
            }
        });

        auto root = std::make_shared<DT::Decision>([](Entity entity) {
            return registry.motions.has(entity) && registry.aiStates.has(entity);
        }, hare_dash, nullptr);

        return root;
    }

    std::shared_ptr<DT::Node> initialize_farm_animal_dt() {
        auto wander = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            enemy_wander(entity, elapsed_ms);
        });

        auto set_wander_anim = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            set_enemy_wander_anim(entity);
        });

        auto idle_sequence = std::make_shared<DT::Sequence>();
        idle_sequence->add_node(wander);
        idle_sequence->add_node(set_wander_anim);

        auto root = std::make_shared<DT::Decision>([](Entity entity) {
            return registry.motions.has(entity) && registry.aiStates.has(entity) &&
                   registry.enemies.has(entity) &&
                   is_farm_animal_enemy_type(registry.enemies.get(entity).etype);
        }, idle_sequence, nullptr);

        return root;
    }

    std::shared_ptr<DT::Node> initialize_bat_dt() {
        auto pursue_swarm = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.aiStates.has(entity) || !registry.motions.has(entity) ||
                !registry.enemies.has(entity) || registry.players.entities.empty()) {
                return;
            }

            AIState& ai = registry.aiStates.get(entity);
            Motion& motion = registry.motions.get(entity);
            Enemy& enemy = registry.enemies.get(entity);
            Entity player = registry.players.entities[0];
            if (!registry.motions.has(player)) {
                return;
            }

            const Motion& player_motion = registry.motions.get(player);
            ai.state = MobState::CHASE;
            ai.target_entity = player;
            ai.last_seen_position = player_motion.position;
            ai.has_last_seen_position = true;
            ai.swarm_orbit_angle += elapsed_ms * 0.0045f;

            vec2 to_player = player_motion.position - motion.position;
            float dist = glm::length(to_player);
            const float close_no_loiter_radius =
                std::max(enemy.attack_range * 2.f, 24.f);
            if (ai.swarm_anchor_position == vec2{0.f, 0.f}) {
                vec2 away = glm::length(to_player) > 0.001f ? -glm::normalize(to_player) : vec2{-1.f, 0.f};
                ai.swarm_anchor_position =
                    player_motion.position + away * BAT_SWARM_RETREAT_DISTANCE;
            }

            if (ai.swarm_retreating) {
                vec2 to_anchor = ai.swarm_anchor_position - motion.position;
                float anchor_dist = glm::length(to_anchor);
                if (ai.swarm_phase_timer_ms <= 0.f ||
                    (anchor_dist < 18.f && dist > BAT_SWARM_ATTACK_RADIUS * 1.35f)) {
                    ai.swarm_retreating = false;
                    ai.swarm_phase_timer_ms = 0.f;
                }
            } else if (ai.swarm_phase_timer_ms <= 0.f &&
                       ai.swarm_attack_cooldown_ms <= 0.f &&
                       dist < BAT_SWARM_ATTACK_RADIUS * 1.05f) {
                ai.swarm_phase_timer_ms = BAT_SWARM_ATTACK_COMMIT_MS;
                ai.swarm_attack_cooldown_ms = BAT_SWARM_ATTACK_RECOVERY_MS +
                    uniform_dist(rng) * 700.f;
            } else if (ai.swarm_phase_timer_ms <= 0.f &&
                       dist < close_no_loiter_radius &&
                       (ai.swarm_attack_cooldown_ms > 0.f ||
                        enemy.current_attack_cooldown_ms > 0.f)) {
                ai.swarm_retreating = true;
                ai.swarm_phase_timer_ms =
                    BAT_SWARM_RETREAT_MIN_MS +
                    uniform_dist(rng) * (BAT_SWARM_RETREAT_MAX_MS - BAT_SWARM_RETREAT_MIN_MS);

                vec2 retreat_dir = glm::length(to_player) > 0.001f
                    ? -glm::normalize(to_player)
                    : vec2{-1.f, 0.f};
                vec2 tangent = {-retreat_dir.y, retreat_dir.x};
                float tangent_sign = uniform_dist(rng) < 0.5f ? -1.f : 1.f;
                ai.swarm_anchor_position =
                    player_motion.position +
                    retreat_dir * BAT_SWARM_RETREAT_DISTANCE +
                    tangent * tangent_sign * (BAT_SWARM_RETREAT_DISTANCE * 0.45f);
            } else if (ai.swarm_phase_timer_ms > 0.f && dist < 18.f) {
                ai.swarm_retreating = true;
                ai.swarm_phase_timer_ms =
                    BAT_SWARM_RETREAT_MIN_MS +
                    uniform_dist(rng) * (BAT_SWARM_RETREAT_MAX_MS - BAT_SWARM_RETREAT_MIN_MS);

                vec2 attack_dir = glm::length(to_player) > 0.001f ? to_player / dist : vec2{1.f, 0.f};
                vec2 retreat_dir = -attack_dir;
                vec2 tangent = {-attack_dir.y, attack_dir.x};
                float tangent_sign = uniform_dist(rng) < 0.5f ? -1.f : 1.f;
                ai.swarm_anchor_position =
                    player_motion.position +
                    retreat_dir * BAT_SWARM_RETREAT_DISTANCE +
                    tangent * tangent_sign * (BAT_SWARM_RETREAT_DISTANCE * 0.45f);
            }

            ai.target_velocity = bat_swarm_velocity(entity, motion, enemy, ai, player_motion);
            if (glm::length(ai.target_velocity) > 0.01f) {
                set_enemy_run_anim(entity, ai.target_velocity);
            } else {
                set_enemy_idle_anim(entity);
            }
        });

        auto wander = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            enemy_wander(entity, elapsed_ms);
        });

        auto set_wander_anim = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            set_enemy_wander_anim(entity);
        });

        auto idle_sequence = std::make_shared<DT::Sequence>();
        idle_sequence->add_node(wander);
        idle_sequence->add_node(set_wander_anim);

        auto root = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.motions.has(entity) || !registry.enemies.has(entity) ||
                !registry.aiStates.has(entity) || registry.players.entities.empty()) {
                return false;
            }

            AIState& ai = registry.aiStates.get(entity);
            Enemy& enemy = registry.enemies.get(entity);
            Motion& motion = registry.motions.get(entity);
            Entity player = registry.players.entities[0];
            if (!registry.motions.has(player)) {
                return false;
            }

            const Motion& player_motion = registry.motions.get(player);
            if (ai.state == MobState::CHASE) {
                return glm::length(player_motion.position - motion.position) <=
                    enemy.detection_radius * 1.3f;
            }

            return in_range(motion, player_motion, enemy.detection_radius);
        }, pursue_swarm, idle_sequence);

        return root;
    }

    std::shared_ptr<DT::Node> initialize_demon_boss_dt(std::shared_ptr<DT::Node> basic_attack_dt, AISystem* ai_system) {
        auto set_idle = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (registry.aiStates.has(entity)) {
                registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
            }
            if (registry.motions.has(entity)) {
                registry.motions.get(entity).velocity = {0.f, 0.f};
            }
            set_enemy_idle_anim(entity);
        });

        auto start_panic_heal = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.demonBossStates.has(entity) || !registry.enemies.has(entity) ||
                !registry.motions.has(entity) || registry.players.entities.empty()) {
                return;
            }

            DemonBossState& boss_state = registry.demonBossStates.get(entity);
            Enemy& enemy = registry.enemies.get(entity);
            Motion& motion = registry.motions.get(entity);
            Entity player = registry.players.entities[0];
            if (!registry.motions.has(player)) {
                return;
            }

            if (boss_state.phase != DemonBossPhase::NORMAL || boss_state.heal_used ||
                enemy.current_hp * 100 > enemy.max_hp * (int)DEMON_BOSS_HEAL_TRIGGER_PCT) {
                return;
            }

            boss_state.heal_used = true;
            boss_state.enraged = true;
            boss_state.phase = DemonBossPhase::HEALING;
            boss_state.heal_particle_timer_ms = 0.f;
            boss_state.heal_tick_timer_ms = DEMON_BOSS_HEAL_TICK_INTERVAL_MS;
            boss_state.heal_ticks_applied = 0;
            enemy.can_damage_player = false;

            enemy.move_speed *= 1.2f;
            apply_demon_boss_enraged_tint(entity);
            spawn_demon_boss_reinforcements(entity);

            if (registry.aiStates.has(entity)) {
                AIState& ai = registry.aiStates.get(entity);
                ai.state = MobState::IDLE;
                ai.target_entity = player;
                ai.target_velocity = {0.f, 0.f};
                ai.path_tiles.clear();
                ai.has_last_seen_position = false;
                ai.force_pathfinding = false;
            }

            if (registry.closeRangeAttacks.has(entity)) {
                CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
                attack.phase = CloseRangeAttackPhase::NONE;
                attack.phase_timer_ms = 0.f;
                attack.current_cooldown_ms = boss_state.aggressive_special_cooldown_ms;
            }

            if (registry.specialAbilities.has(entity)) {
                SpecialAbility& ability = registry.specialAbilities.get(entity);
                ability.current_phase = AbilityPhase::READY;
                ability.current_type = AbilityType::NONE;
                ability.curr_phase_timer_ms = 0.f;
                ability.current_cooldown_timer = boss_state.aggressive_special_cooldown_ms;
            }

            motion.velocity = {0.f, 0.f};
        });

        auto execute_panic_heal = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.demonBossStates.has(entity) || !registry.enemies.has(entity) ||
                !registry.motions.has(entity) || !registry.aiStates.has(entity) ||
                registry.players.entities.empty()) {
                return;
            }

            DemonBossState& boss_state = registry.demonBossStates.get(entity);
            Enemy& enemy = registry.enemies.get(entity);
            Motion& motion = registry.motions.get(entity);
            AIState& ai = registry.aiStates.get(entity);
            Entity player = registry.players.entities[0];
            if (!registry.motions.has(player)) {
                return;
            }

            ai.target_entity = player;

            if (registry.specialAbilities.has(entity)) {
                registry.specialAbilities.get(entity).current_cooldown_timer =
                    boss_state.aggressive_special_cooldown_ms;
            }

            if (boss_state.phase == DemonBossPhase::HEALING) {
                enemy.can_damage_player = false;
                ai.state = MobState::IDLE;
                ai.target_velocity = {0.f, 0.f};
                ai.path_tiles.clear();
                motion.velocity = {0.f, 0.f};
                set_enemy_idle_anim(entity);

                const vec2 boss_position = motion.position;
                boss_state.heal_particle_timer_ms -= elapsed_ms;
                while (boss_state.heal_particle_timer_ms <= 0.f) {
                    particle_system.createBossHealParticle(boss_position);
                    particle_system.createBossHealParticle(boss_position);
                    boss_state.heal_particle_timer_ms += 24.f;
                }

                const int target_hp = (enemy.max_hp * (int)DEMON_BOSS_HEAL_TARGET_PCT + 99) / 100;
                const int heal_amount_per_tick = std::max(
                    1, (int)std::ceil(enemy.max_hp * (DEMON_BOSS_HEAL_PER_TICK_PCT / 100.f)));
                boss_state.heal_tick_timer_ms -= elapsed_ms;
                while (boss_state.heal_tick_timer_ms <= 0.f &&
                       boss_state.heal_ticks_applied < DEMON_BOSS_HEAL_MAX_TICKS) {
                    enemy.current_hp = std::min(target_hp, enemy.current_hp + heal_amount_per_tick);
                    boss_state.heal_ticks_applied += 1;
                    boss_state.heal_tick_timer_ms += DEMON_BOSS_HEAL_TICK_INTERVAL_MS;
                }

                if (boss_state.heal_ticks_applied >= DEMON_BOSS_HEAL_MAX_TICKS) {
                    enemy.can_damage_player = true;
                    boss_state.phase = DemonBossPhase::NORMAL;
                    ai.state = MobState::CHASE;
                    ai.target_entity = player;
                    boss_state.heal_tick_timer_ms = 0.f;
                    boss_state.heal_ticks_applied = 0;
                    if (registry.specialAbilities.has(entity)) {
                        registry.specialAbilities.get(entity).current_cooldown_timer =
                            boss_state.aggressive_special_cooldown_ms;
                    }
                }
            }
        });

        auto transition_special_ability = std::make_shared<DT::Action>([ai_system](Entity entity, float elapsed_ms) {
            if (!registry.specialAbilities.has(entity)) return;
            SpecialAbility& ability = registry.specialAbilities.get(entity);
            ability.curr_phase_timer_ms -= elapsed_ms;

            if (ability.curr_phase_timer_ms <= 0.f) {
                if (ability.current_phase == AbilityPhase::ACTIVE) {
                    ability.current_phase = AbilityPhase::RECOVERY;
                    ability.curr_phase_timer_ms = ability.recovery_duration_ms;
                } else if (ability.current_phase == AbilityPhase::WINDUP) {
                    ability.current_phase = AbilityPhase::ACTIVE;
                    ability.curr_phase_timer_ms = ability.active_duration_ms;
                    if (ability.current_type == AbilityType::LAVA_RAIN) {
                        set_demon_boss_summon_lava_rain_anim(entity);
                        if (ai_system->renderer_system != nullptr) {
                            ai_system->renderer_system->startScreenShake(ability.active_duration_ms * 1.8f, 2.f, 50.f);
                        }
                    }
                }
                else if (ability.current_phase == AbilityPhase::RECOVERY) {
                    ability.current_phase = AbilityPhase::READY;
                    ability.current_type = AbilityType::NONE;
                    ability.curr_phase_timer_ms = 0.f;

                    float aggressive_cooldown_ms = -1.f;
                    if (registry.demonBossStates.has(entity) &&
                        registry.demonBossStates.get(entity).enraged) {
                        aggressive_cooldown_ms =
                            registry.demonBossStates.get(entity).aggressive_special_cooldown_ms;
                    }

                    if (aggressive_cooldown_ms > 0.f) {
                        ability.current_cooldown_timer = aggressive_cooldown_ms;
                    } else if (registry.enemies.has(entity) &&
                               registry.enemies.get(entity).current_hp * 100 <=
                                   registry.enemies.get(entity).max_hp * 25) {
                        ability.current_cooldown_timer = 750.f;
                    } else {
                        ability.current_cooldown_timer =
                            ability.ability_cooldown_low_ms +
                            (uniform_dist(rng) *
                             (ability.ability_cooldown_high_ms -
                              ability.ability_cooldown_low_ms));
                    }
                }
            }
        });

        auto execute_special_ability = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.specialAbilities.has(entity)) return;
            SpecialAbility& ability = registry.specialAbilities.get(entity);
            Motion& motion = registry.motions.get(entity);
            const vec2 boss_position = motion.position;

            motion.velocity = {0.f, 0.f};
            if (registry.aiStates.has(entity)) {
                registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
            }

            if (ability.current_phase == AbilityPhase::WINDUP) {
                set_enemy_idle_anim(entity);
            } else if (ability.current_phase == AbilityPhase::ACTIVE) {
                if (ability.current_type == AbilityType::LAVA_RAIN &&
                    registry.lavaRainAbilities.has(entity)) {
                    LavaRainAbility& lava = registry.lavaRainAbilities.get(entity);
                    if (lava.next_drop_timer_ms <= 0.f) {
                        lava.next_drop_timer_ms = lava.drop_interval_ms;
                        if (!registry.players.entities.empty()) {
                            Entity player = registry.players.entities[0];
                            const vec2 player_position = registry.motions.get(player).position;
                            vec2 target = player_position + vec2{
                                (uniform_dist(rng) - 0.5f) * lava.drop_radius,
                                (uniform_dist(rng) - 0.5f) * lava.drop_radius};
                            createLavaDrop(target, lava.blast_radius, lava.damage);
                        }
                    }
                } else if (ability.current_type == AbilityType::SHOOT_FIRE &&
                           registry.shootFireAbilities.has(entity)) {
                    ShootFireAbility& fire = registry.shootFireAbilities.get(entity);
                    if (fire.next_fire_timer_ms <= 0.f && !registry.players.entities.empty()) {
                        fire.next_fire_timer_ms = fire.fire_interval_ms;
                        Entity player = registry.players.entities[0];
                        const vec2 player_position = registry.motions.get(player).position;
                        vec2 to_player = player_position - boss_position;
                        float dist = glm::length(to_player);
                        if (dist > 0.001f) {
                            vec2 dir = to_player / dist;
                            update_enemy_facing(entity, dir, EnemyAnimationState::ATTACK);

                            float angles[] = {0.f, 30.f * (float)M_PI / 180.f,
                                              -30.f * (float)M_PI / 180.f};
                            for (float angle_offset : angles) {
                                float base_angle = std::atan2(dir.y, dir.x);
                                float final_angle = base_angle + angle_offset;
                                vec2 final_dir = {std::cos(final_angle),
                                                  std::sin(final_angle)};
                                vec2 spawn_pos = boss_position + final_dir * 25.f;
                                createFireProjectile(spawn_pos,
                                                     final_dir * fire.fire_speed,
                                                     fire.damage);
                            }
                        }
                    }
                }
            } else if (ability.current_phase == AbilityPhase::RECOVERY) {
                set_enemy_idle_anim(entity);
            }
        });

        auto start_special_ability = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.specialAbilities.has(entity)) return;
            SpecialAbility& ability = registry.specialAbilities.get(entity);

            ability.current_phase = AbilityPhase::WINDUP;
            ability.curr_phase_timer_ms = ability.windup_duration_ms;

            if (uniform_dist(rng) < 0.5f) {
                ability.current_type = AbilityType::LAVA_RAIN;
                if (registry.lavaRainAbilities.has(entity)) {
                    registry.lavaRainAbilities.get(entity).next_drop_timer_ms = 0.f;
                }
            } else {
                ability.current_type = AbilityType::SHOOT_FIRE;
                if (registry.shootFireAbilities.has(entity)) {
                    registry.shootFireAbilities.get(entity).next_fire_timer_ms = 0.f;
                }
            }
        });

        auto special_ability_sequence = std::make_shared<DT::Sequence>();
        special_ability_sequence->add_node(transition_special_ability);
        special_ability_sequence->add_node(execute_special_ability);

        auto special_ability_decision = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.specialAbilities.has(entity)) return false;
            return registry.specialAbilities.get(entity).current_phase != AbilityPhase::READY;
        }, special_ability_sequence, start_special_ability);

        auto can_use_special_decision = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.specialAbilities.has(entity) || registry.players.entities.empty()) return false;
            SpecialAbility& ability = registry.specialAbilities.get(entity);

            if (ability.current_phase != AbilityPhase::READY) return true;

            if (registry.aiStates.has(entity) &&
                registry.aiStates.get(entity).state == MobState::IDLE) {
                return false;
            }

            if (registry.closeRangeAttacks.has(entity) &&
                registry.closeRangeAttacks.get(entity).phase != CloseRangeAttackPhase::NONE) {
                return false;
            }

            Motion& motion = registry.motions.get(entity);
            Motion& player_motion = registry.motions.get(registry.players.entities[0]);
            float dist = glm::length(player_motion.position - motion.position);

            return dist <= 150.f && ability.current_cooldown_timer <= 0.f;
        }, special_ability_decision, basic_attack_dt);

        auto panic_heal_sequence = std::make_shared<DT::Sequence>();
        panic_heal_sequence->add_node(start_panic_heal);
        panic_heal_sequence->add_node(execute_panic_heal);

        auto panic_heal_decision = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.demonBossStates.has(entity) || !registry.enemies.has(entity)) {
                return false;
            }

            const DemonBossState& boss_state = registry.demonBossStates.get(entity);
            if (boss_state.phase != DemonBossPhase::NORMAL) {
                return true;
            }

            if (boss_state.heal_used) {
                return false;
            }

            const Enemy& enemy = registry.enemies.get(entity);
            return enemy.current_hp * 100 <=
                   enemy.max_hp * (int)DEMON_BOSS_HEAL_TRIGGER_PCT;
        }, panic_heal_sequence, can_use_special_decision);

        auto root = std::make_shared<DT::Decision>([](Entity entity) {
            return registry.motions.has(entity) &&
                   registry.enemies.has(entity) &&
                   registry.aiStates.has(entity) &&
                   registry.specialAbilities.has(entity) &&
                   registry.lavaRainAbilities.has(entity) &&
                   registry.shootFireAbilities.has(entity) &&
                   registry.demonBossStates.has(entity);
        }, panic_heal_decision, set_idle);

        return root;
    }

    std::shared_ptr<DT::Node> initialize_snow_golem_dt(std::shared_ptr<DT::Node> basic_attack_dt, AISystem* ai_system) {
        auto set_idle = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            (void)elapsed_ms;
            if (registry.aiStates.has(entity)) {
                registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
            }
            if (registry.motions.has(entity)) {
                registry.motions.get(entity).velocity = {0.f, 0.f};
            }
            set_enemy_idle_anim(entity);
        });

        auto apply_enrage = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            (void)elapsed_ms;
            if (!registry.snowGolemBossStates.has(entity) || !registry.enemies.has(entity)) {
                return;
            }

            SnowGolemBossState& boss_state = registry.snowGolemBossStates.get(entity);
            Enemy& enemy = registry.enemies.get(entity);
            if (boss_state.normal_move_speed <= 0.f) {
                boss_state.normal_move_speed = enemy.move_speed;
            }
            if (!boss_state.enraged) {
                boss_state.normal_color = enemy.color;
            }

            const bool should_be_enraged =
                enemy.current_hp * 100 <= enemy.max_hp * 25;
            if (should_be_enraged == boss_state.enraged) {
                return;
            }

            boss_state.enraged = should_be_enraged;
            if (should_be_enraged) {
                enemy.move_speed = boss_state.normal_move_speed * 1.15f;
                apply_snow_golem_enraged_tint(entity);

                if (registry.specialAbilities.has(entity)) {
                    registry.specialAbilities.get(entity).current_cooldown_timer =
                        boss_state.aggressive_special_cooldown_ms;
                }
                if (registry.closeRangeAttacks.has(entity)) {
                    CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
                    if (attack.current_cooldown_ms <= 0.f ||
                        attack.current_cooldown_ms > boss_state.aggressive_special_cooldown_ms) {
                        attack.current_cooldown_ms = boss_state.aggressive_special_cooldown_ms;
                    }
                }
                return;
            }

            enemy.move_speed = boss_state.normal_move_speed;
            restore_snow_golem_normal_tint(entity, boss_state.normal_color);
        });

        auto transition_special_ability = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.specialAbilities.has(entity)) return;
            SpecialAbility& ability = registry.specialAbilities.get(entity);
            ability.curr_phase_timer_ms -= elapsed_ms;

            if (ability.curr_phase_timer_ms > 0.f) {
                return;
            }

            if (ability.current_phase == AbilityPhase::WINDUP) {
                ability.current_phase = AbilityPhase::ACTIVE;
                ability.curr_phase_timer_ms = ability.active_duration_ms;
            } else if (ability.current_phase == AbilityPhase::ACTIVE) {
                ability.current_phase = AbilityPhase::RECOVERY;
                ability.curr_phase_timer_ms = ability.recovery_duration_ms;

                if (ability.current_type == AbilityType::BLIZZARD &&
                    !registry.players.entities.empty()) {
                    Entity player = registry.players.entities[0];
                    if (registry.blizzardAbilities.has(entity) &&
                        registry.players.has(player)) {
                        const BlizzardAbility& blizzard =
                            registry.blizzardAbilities.get(entity);
                        BlizzardSlow& slow = registry.blizzardSlows.emplace_with_duplicates(player);
                        slow.remaining_ms = std::max(
                            slow.remaining_ms, blizzard.linger_duration_ms);
                        slow.speed_multiplier = blizzard.player_slow_multiplier;
                    }

                    if (registry.snowGolemBossStates.has(entity) &&
                        registry.blizzardSlows.has(player) &&
                        registry.blizzardSlows.get(player).remaining_ms > 0.f) {
                        SnowGolemBossState& boss_state =
                            registry.snowGolemBossStates.get(entity);
                        const float followup_chance = boss_state.enraged ? 0.7f : 0.4f;
                        if (uniform_dist(rng) < followup_chance) {
                            boss_state.queued_followup_type =
                                uniform_dist(rng) < 0.6f
                                    ? AbilityType::SNOWBALL_DROP
                                    : AbilityType::ICE_SPIKES;
                        } else {
                            boss_state.queued_followup_type = AbilityType::NONE;
                        }
                    }
                }
            } else if (ability.current_phase == AbilityPhase::RECOVERY) {
                ability.current_phase = AbilityPhase::READY;
                ability.current_type = AbilityType::NONE;
                ability.curr_phase_timer_ms = 0.f;

                float cooldown_low = ability.ability_cooldown_low_ms;
                float cooldown_high = ability.ability_cooldown_high_ms;
                if (registry.snowGolemBossStates.has(entity)) {
                    SnowGolemBossState& boss_state =
                        registry.snowGolemBossStates.get(entity);
                    if (boss_state.queued_followup_type != AbilityType::NONE) {
                        ability.current_cooldown_timer = 180.f;
                    } else if (boss_state.enraged) {
                        ability.current_cooldown_timer =
                            boss_state.aggressive_special_cooldown_ms;
                    } else {
                        ability.current_cooldown_timer =
                            cooldown_low + uniform_dist(rng) * (cooldown_high - cooldown_low);
                    }
                } else {
                    ability.current_cooldown_timer =
                        cooldown_low + uniform_dist(rng) * (cooldown_high - cooldown_low);
                }
            }
        });

        auto execute_special_ability = std::make_shared<DT::Action>([ai_system](Entity entity, float elapsed_ms) {
            if (!registry.specialAbilities.has(entity) || !registry.motions.has(entity)) return;
            SpecialAbility& ability = registry.specialAbilities.get(entity);
            Motion& motion = registry.motions.get(entity);
            motion.velocity = {0.f, 0.f};
            if (registry.aiStates.has(entity)) {
                registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
            }

            if (ability.current_phase == AbilityPhase::WINDUP) {
                set_enemy_idle_anim(entity);
                return;
            }

            if (ability.current_phase == AbilityPhase::ACTIVE) {
                set_enemy_attack_anim(entity, {0.f, 1.f});

                if (ability.current_type == AbilityType::SNOWBALL_DROP &&
                    registry.snowballDropAbilities.has(entity) &&
                    !registry.players.entities.empty()) {
                    SnowballDropAbility& snowball = registry.snowballDropAbilities.get(entity);
                    if (!snowball.spawned_drop) {
                        Entity player = registry.players.entities[0];
                        const vec2 target = registry.motions.get(player).position;
                        createSnowballDrop(target, snowball.blast_radius, snowball.damage);
                        if (ai_system->renderer_system != nullptr) {
                            ai_system->renderer_system->startScreenShake(180.f, 1.5f, 20.f);
                        }
                        snowball.spawned_drop = true;
                    }
                } else if (ability.current_type == AbilityType::BLIZZARD &&
                           registry.blizzardAbilities.has(entity) &&
                           !registry.players.entities.empty()) {
                    BlizzardAbility& blizzard = registry.blizzardAbilities.get(entity);
                    Entity player = registry.players.entities[0];
                    const vec2 player_pos = registry.motions.get(player).position;

                    BlizzardSlow& slow = registry.blizzardSlows.emplace_with_duplicates(player);
                    slow.remaining_ms = std::max(slow.remaining_ms, elapsed_ms + 100.f);
                    slow.speed_multiplier = blizzard.player_slow_multiplier;

                    blizzard.particle_timer_ms -= elapsed_ms;
                    while (blizzard.particle_timer_ms <= 0.f) {
                        particle_system.createBlizzardParticle(player_pos, {260.f, 180.f});
                        particle_system.createBlizzardParticle(player_pos, {260.f, 180.f});
                        particle_system.createBlizzardParticle(player_pos, {260.f, 180.f});
                        particle_system.createBlizzardParticle(player_pos, {260.f, 180.f});
                        blizzard.particle_timer_ms += blizzard.particle_interval_ms;
                    }
                } else if (ability.current_type == AbilityType::ICE_SPIKES &&
                           registry.iceSpikeAbilities.has(entity) &&
                           !registry.players.entities.empty()) {
                    IceSpikeAbility& spike = registry.iceSpikeAbilities.get(entity);
                    if (!spike.spawned_wave) {
                        Entity player = registry.players.entities[0];
                        const vec2 player_pos = registry.motions.get(player).position;
                        vec2 to_player = player_pos - motion.position;
                        float distance = glm::length(to_player);
                        vec2 dir = distance > 0.001f ? to_player / distance : vec2{1.f, 0.f};
                        vec2 perpendicular = {-dir.y, dir.x};
                        const float extended_distance = distance + spike.spike_spacing * 2.f;
                        const float row_offset = 10.f;
                        int count = std::max(4, (int)std::ceil(extended_distance / spike.spike_spacing));

                        for (int i = 1; i <= count; ++i) {
                            float t = (float)i / (float)count;
                            vec2 center = motion.position + dir * (extended_distance * t);
                            float delay = spike.first_rise_delay_ms +
                                          (float)(i - 1) * spike.rise_step_delay_ms;
                            createIceSpikeHazard(center + perpendicular * row_offset, delay,
                                                 spike.active_duration_ms,
                                                 spike.damage_radius, spike.damage);
                            createIceSpikeHazard(center - perpendicular * row_offset, delay,
                                                 spike.active_duration_ms,
                                                 spike.damage_radius, spike.damage);
                        }
                        spike.spawned_wave = true;
                    }
                } else if (ability.current_type == AbilityType::POUNCE &&
                           registry.pounceAbilities.has(entity)) {
                    PounceAbility& pounce = registry.pounceAbilities.get(entity);
                    if (!pounce.spawned_waves) {
                        static constexpr int WAVE_COUNT = 12;
                        for (int i = 0; i < WAVE_COUNT; ++i) {
                            const float angle =
                                (2.f * (float)M_PI * (float)i) / (float)WAVE_COUNT;
                            const vec2 dir = {std::cos(angle), std::sin(angle)};
                            Entity wave = Entity();
                            Motion& wave_motion = registry.motions.emplace(wave);
                            wave_motion.position = motion.position;
                            wave_motion.velocity = dir * pounce.wave_speed;
                            wave_motion.scale = {1.f, 1.f};

                            PounceWave& wave_data = registry.pounceWaves.emplace(wave);
                            wave_data.direction = dir;
                            wave_data.speed = pounce.wave_speed;
                            wave_data.lifetime_ms = 1300.f;
                            wave_data.hit_radius = pounce.wave_radius;
                            wave_data.freeze_duration_ms = pounce.freeze_duration_ms;
                            wave_data.freeze_speed_multiplier =
                                pounce.freeze_speed_multiplier;
                            wave_data.knockback_force = pounce.knockback_force;
                            wave_data.knockback_duration_ms =
                                pounce.knockback_duration_ms;
                            wave_data.ripple_timer_ms = 0.f;
                        }
                        if (ai_system->renderer_system != nullptr) {
                            ai_system->renderer_system->startScreenShake(180.f, 2.4f, 36.f);
                        }
                        pounce.spawned_waves = true;
                    }
                }
                return;
            }

            set_enemy_idle_anim(entity);
        });

        auto start_special_ability = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            (void)elapsed_ms;
            if (!registry.specialAbilities.has(entity)) return;
            SpecialAbility& ability = registry.specialAbilities.get(entity);
            ability.current_phase = AbilityPhase::WINDUP;
            AbilityType next_type = AbilityType::NONE;
            if (registry.snowGolemBossStates.has(entity)) {
                SnowGolemBossState& boss_state = registry.snowGolemBossStates.get(entity);
                next_type = boss_state.queued_followup_type;
                boss_state.queued_followup_type = AbilityType::NONE;
            }

            if (next_type == AbilityType::NONE) {
                const float roll = uniform_dist(rng);
                const bool enraged = registry.snowGolemBossStates.has(entity) &&
                                     registry.snowGolemBossStates.get(entity).enraged;
                if (enraged) {
                    if (roll < 0.25f) {
                        next_type = AbilityType::SNOWBALL_DROP;
                    } else if (roll < 0.45f) {
                        next_type = AbilityType::BLIZZARD;
                    } else if (roll < 0.65f) {
                        next_type = AbilityType::ICE_SPIKES;
                    } else {
                        next_type = AbilityType::POUNCE;
                    }
                } else if (roll < 0.42f) {
                    next_type = AbilityType::SNOWBALL_DROP;
                } else if (roll < 0.71f) {
                    next_type = AbilityType::BLIZZARD;
                } else {
                    next_type = AbilityType::ICE_SPIKES;
                }
            }

            ability.current_type = next_type;
            if (ability.current_type == AbilityType::SNOWBALL_DROP) {
                if (registry.snowballDropAbilities.has(entity)) {
                    registry.snowballDropAbilities.get(entity).spawned_drop = false;
                }
                ability.active_duration_ms = 500.f;
                ability.windup_duration_ms = 650.f;
            } else if (ability.current_type == AbilityType::BLIZZARD) {
                if (registry.blizzardAbilities.has(entity)) {
                    registry.blizzardAbilities.get(entity).particle_timer_ms = 0.f;
                }
                ability.active_duration_ms = 2600.f;
                ability.windup_duration_ms = 700.f;
            } else if (ability.current_type == AbilityType::ICE_SPIKES) {
                if (registry.iceSpikeAbilities.has(entity)) {
                    registry.iceSpikeAbilities.get(entity).spawned_wave = false;
                }
                ability.active_duration_ms = 1200.f;
                ability.windup_duration_ms = 650.f;
            } else {
                if (registry.pounceAbilities.has(entity)) {
                    registry.pounceAbilities.get(entity).spawned_waves = false;
                }
                ability.active_duration_ms = 900.f;
                ability.windup_duration_ms = 550.f;
            }

            ability.curr_phase_timer_ms = ability.windup_duration_ms;
        });

        auto special_ability_sequence = std::make_shared<DT::Sequence>();
        special_ability_sequence->add_node(transition_special_ability);
        special_ability_sequence->add_node(execute_special_ability);

        auto special_ability_decision = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.specialAbilities.has(entity)) return false;
            return registry.specialAbilities.get(entity).current_phase != AbilityPhase::READY;
        }, special_ability_sequence, start_special_ability);

        auto can_use_special_decision = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.specialAbilities.has(entity) || registry.players.entities.empty() ||
                !registry.motions.has(entity)) {
                return false;
            }

            SpecialAbility& ability = registry.specialAbilities.get(entity);
            if (ability.current_phase != AbilityPhase::READY) return true;

            if (registry.closeRangeAttacks.has(entity) &&
                registry.closeRangeAttacks.get(entity).phase != CloseRangeAttackPhase::NONE) {
                return false;
            }

            const Motion& motion = registry.motions.get(entity);
            const Motion& player_motion = registry.motions.get(registry.players.entities[0]);
            const float dist = glm::length(player_motion.position - motion.position);
            return dist <= 180.f && ability.current_cooldown_timer <= 0.f;
        }, special_ability_decision, basic_attack_dt);

        auto root_sequence = std::make_shared<DT::Sequence>();
        root_sequence->add_node(apply_enrage);
        root_sequence->add_node(can_use_special_decision);

        auto root = std::make_shared<DT::Decision>([](Entity entity) {
            return registry.motions.has(entity) &&
                   registry.enemies.has(entity) &&
                   registry.aiStates.has(entity) &&
                   registry.specialAbilities.has(entity) &&
                   registry.snowballDropAbilities.has(entity) &&
                   registry.blizzardAbilities.has(entity) &&
                   registry.iceSpikeAbilities.has(entity) &&
                   registry.pounceAbilities.has(entity) &&
                   registry.snowGolemBossStates.has(entity);
        }, root_sequence, set_idle);

        return root;
    }

    std::shared_ptr<DT::Node> initialize_treeent3_boss_dt(std::shared_ptr<DT::Node> basic_attack_dt, AISystem* ai_system) {
        auto set_idle = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            (void)elapsed_ms;
            if (registry.aiStates.has(entity)) {
                registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
            }
            if (registry.motions.has(entity)) {
                registry.motions.get(entity).velocity = {0.f, 0.f};
            }
            set_enemy_idle_anim(entity);
        });

        auto apply_enrage = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            (void)elapsed_ms;
            if (!registry.treeEntBossStates.has(entity) || !registry.enemies.has(entity))
                return;

            TreeEntBossState& boss_state = registry.treeEntBossStates.get(entity);
            Enemy& enemy = registry.enemies.get(entity);
            if (boss_state.normal_move_speed <= 0.f) {
                boss_state.normal_move_speed = enemy.move_speed;
            }
            if (!boss_state.enraged) {
                boss_state.normal_color = enemy.color;
            }

            const bool should_be_enraged =
                enemy.current_hp * 100 <= enemy.max_hp * 40;
            if (should_be_enraged == boss_state.enraged)
                return;

            boss_state.enraged = should_be_enraged;
            if (should_be_enraged) {
                enemy.move_speed = boss_state.normal_move_speed * 1.1f;
                enemy.color = vec3{0.35f, 0.15f, 0.08f};
                if (registry.colors.has(entity))
                    registry.colors.get(entity) = enemy.color;

                if (registry.specialAbilities.has(entity)) {
                    registry.specialAbilities.get(entity).current_cooldown_timer = 600.f;
                }
                if (registry.closeRangeAttacks.has(entity)) {
                    CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
                    if (attack.current_cooldown_ms > 600.f) {
                        attack.current_cooldown_ms = 600.f;
                    }
                }
            } else {
                enemy.move_speed = boss_state.normal_move_speed;
                enemy.color = boss_state.normal_color;
                if (registry.colors.has(entity))
                    registry.colors.get(entity) = boss_state.normal_color;
            }
        });

        auto transition_special_ability = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.specialAbilities.has(entity)) return;
            SpecialAbility& ability = registry.specialAbilities.get(entity);
            ability.curr_phase_timer_ms -= elapsed_ms;

            if (ability.curr_phase_timer_ms > 0.f)
                return;

            if (ability.current_phase == AbilityPhase::WINDUP) {
                ability.current_phase = AbilityPhase::ACTIVE;
                ability.curr_phase_timer_ms = ability.active_duration_ms;
            } else if (ability.current_phase == AbilityPhase::ACTIVE) {
                ability.current_phase = AbilityPhase::RECOVERY;
                ability.curr_phase_timer_ms = ability.recovery_duration_ms;
            } else if (ability.current_phase == AbilityPhase::RECOVERY) {
                ability.current_phase = AbilityPhase::READY;
                ability.current_type = AbilityType::NONE;
                ability.curr_phase_timer_ms = 0.f;

                float cooldown_low = ability.ability_cooldown_low_ms;
                float cooldown_high = ability.ability_cooldown_high_ms;
                if (registry.treeEntBossStates.has(entity) &&
                    registry.treeEntBossStates.get(entity).enraged) {
                    ability.current_cooldown_timer = cooldown_low * 0.6f;
                } else {
                    ability.current_cooldown_timer =
                        cooldown_low + uniform_dist(rng) * (cooldown_high - cooldown_low);
                }
            }
        });

        auto execute_special_ability = std::make_shared<DT::Action>([ai_system](Entity entity, float elapsed_ms) {
            if (!registry.specialAbilities.has(entity) || !registry.motions.has(entity)) return;
            SpecialAbility& ability = registry.specialAbilities.get(entity);
            Motion& motion = registry.motions.get(entity);
            motion.velocity = {0.f, 0.f};
            if (registry.aiStates.has(entity)) {
                registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
            }

            if (ability.current_phase == AbilityPhase::WINDUP) {
                set_enemy_idle_anim(entity);
                return;
            }

            if (ability.current_phase == AbilityPhase::ACTIVE) {
                set_enemy_attack_anim(entity, {0.f, 1.f});

                if (ability.current_type == AbilityType::VINE_BIND &&
                    registry.vineBindAbilities.has(entity) &&
                    !registry.players.entities.empty()) {
                    VineBindAbility& vine = registry.vineBindAbilities.get(entity);
                    if (!vine.spawned_hazard) {
                        Entity player = registry.players.entities[0];
                        const vec2 target = registry.motions.get(player).position;
                        createVineHazard(target, 450.f, 600.f,
                                         vine.bind_radius, vine.bind_duration_ms,
                                         vine.damage);
                        if (ai_system->renderer_system != nullptr) {
                            ai_system->renderer_system->startScreenShake(120.f, 1.2f, 15.f);
                        }
                        vine.spawned_hazard = true;
                    }
                } else if (ability.current_type == AbilityType::SHOOT_POISON &&
                           registry.shootPoisonAbilities.has(entity) &&
                           !registry.players.entities.empty()) {
                    ShootPoisonAbility& poison = registry.shootPoisonAbilities.get(entity);
                    poison.next_fire_timer_ms -= elapsed_ms;
                    if (poison.next_fire_timer_ms <= 0.f) {
                        poison.next_fire_timer_ms = poison.fire_interval_ms;
                        Entity player = registry.players.entities[0];
                        const vec2 player_pos = registry.motions.get(player).position;
                        vec2 to_player = player_pos - motion.position;
                        float dist = glm::length(to_player);
                        if (dist > 0.001f) {
                            vec2 dir = to_player / dist;
                            update_enemy_facing(entity, dir, EnemyAnimationState::ATTACK);

                            float spread = 15.f * (float)M_PI / 180.f;
                            float base_angle = std::atan2(dir.y, dir.x);
                            float offsets[] = {0.f, spread, -spread};
                            for (float offset : offsets) {
                                float final_angle = base_angle + offset;
                                vec2 final_dir = {std::cos(final_angle), std::sin(final_angle)};
                                vec2 spawn_pos = motion.position + final_dir * 25.f;
                                createPoisonProjectile(spawn_pos,
                                                       final_dir * poison.poison_speed,
                                                       poison.damage);
                            }
                        }
                    }
                }
                return;
            }

            set_enemy_idle_anim(entity);
        });

        auto start_special_ability = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            (void)elapsed_ms;
            if (!registry.specialAbilities.has(entity)) return;
            SpecialAbility& ability = registry.specialAbilities.get(entity);
            ability.current_phase = AbilityPhase::WINDUP;

            const bool enraged = registry.treeEntBossStates.has(entity) &&
                                 registry.treeEntBossStates.get(entity).enraged;
            const float roll = uniform_dist(rng);
            AbilityType next_type;
            if (enraged) {
                next_type = roll < 0.55f ? AbilityType::VINE_BIND : AbilityType::SHOOT_POISON;
            } else {
                next_type = roll < 0.45f ? AbilityType::VINE_BIND : AbilityType::SHOOT_POISON;
            }

            ability.current_type = next_type;
            if (next_type == AbilityType::VINE_BIND) {
                if (registry.vineBindAbilities.has(entity)) {
                    registry.vineBindAbilities.get(entity).spawned_hazard = false;
                }
                ability.active_duration_ms = 800.f;
                ability.windup_duration_ms = 500.f;
            } else {
                if (registry.shootPoisonAbilities.has(entity)) {
                    registry.shootPoisonAbilities.get(entity).next_fire_timer_ms = 0.f;
                }
                ability.active_duration_ms = 1400.f;
                ability.windup_duration_ms = 450.f;
            }
            ability.curr_phase_timer_ms = ability.windup_duration_ms;
        });

        auto special_ability_sequence = std::make_shared<DT::Sequence>();
        special_ability_sequence->add_node(transition_special_ability);
        special_ability_sequence->add_node(execute_special_ability);

        auto special_ability_decision = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.specialAbilities.has(entity)) return false;
            return registry.specialAbilities.get(entity).current_phase != AbilityPhase::READY;
        }, special_ability_sequence, start_special_ability);

        auto can_use_special_decision = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.specialAbilities.has(entity) || registry.players.entities.empty() ||
                !registry.motions.has(entity)) {
                return false;
            }

            SpecialAbility& ability = registry.specialAbilities.get(entity);
            if (ability.current_phase != AbilityPhase::READY) return true;

            if (registry.closeRangeAttacks.has(entity) &&
                registry.closeRangeAttacks.get(entity).phase != CloseRangeAttackPhase::NONE) {
                return false;
            }

            const Motion& motion = registry.motions.get(entity);
            const Motion& player_motion = registry.motions.get(registry.players.entities[0]);
            const float dist = glm::length(player_motion.position - motion.position);
            return dist <= 160.f && ability.current_cooldown_timer <= 0.f;
        }, special_ability_decision, basic_attack_dt);

        auto root_sequence = std::make_shared<DT::Sequence>();
        root_sequence->add_node(apply_enrage);
        root_sequence->add_node(can_use_special_decision);

        auto root = std::make_shared<DT::Decision>([](Entity entity) {
            return registry.motions.has(entity) &&
                   registry.enemies.has(entity) &&
                   registry.aiStates.has(entity) &&
                   registry.specialAbilities.has(entity) &&
                   registry.vineBindAbilities.has(entity) &&
                   registry.shootPoisonAbilities.has(entity) &&
                   registry.treeEntBossStates.has(entity);
        }, root_sequence, set_idle);

        return root;
    }

    std::shared_ptr<DT::Node> initialize_snow_golem_bossling_dt() {

        auto update_role = std::make_shared<DT::Action>([](Entity entity, float /*elapsed_ms*/) {
            if (!registry.snowGolemBosslingStates.has(entity) || !registry.enemies.has(entity))
                return;
            SnowGolemBosslingState& state = registry.snowGolemBosslingStates.get(entity);

            Entity beacon = state.beacon_entity;
            bool beacon_valid = registry.enemies.has(beacon) && registry.motions.has(beacon) &&
                                registry.enemies.get(beacon).current_hp > 0;

            float beacon_hp_pct = 1.f;
            vec2 beacon_pos = state.guard_anchor;
            if (beacon_valid) {
                const Enemy& be = registry.enemies.get(beacon);
                beacon_hp_pct = (float)be.current_hp / (float)be.max_hp;
                beacon_pos = registry.motions.get(beacon).position;
            }

            bool player_in_radius = false;
            if (!registry.players.entities.empty()) {
                Entity player = registry.players.entities[0];
                if (registry.motions.has(player)) {
                    float d = glm::length(registry.motions.get(player).position - beacon_pos);
                    player_in_radius = d < state.protect_radius;
                }
            }

            bool boss_nearby = false;
            Entity boss = find_active_snow_golem_boss();
            if (boss.is_valid() && registry.motions.has(boss) && registry.motions.has(entity)) {
                float d = glm::length(registry.motions.get(boss).position -
                                      registry.motions.get(entity).position);
                boss_nearby = d < state.boss_engage_radius;
            }
            const bool boss_enraged =
                boss.is_valid() &&
                registry.snowGolemBossStates.has(boss) &&
                registry.snowGolemBossStates.get(boss).enraged;

            const bool boss_is_dead = !boss.is_valid();

            BosslingRole new_role;
            if (boss_enraged || boss_is_dead) {
                new_role = BosslingRole::ATTACK;
            } else if (boss_nearby && !player_in_radius) {
                new_role = (beacon_hp_pct < 1.f) ? BosslingRole::REPAIR : BosslingRole::GUARD;
            } else if (player_in_radius) {
                if (beacon_hp_pct < 0.25f) {
                    // top pri if beacon is super low hp
                    new_role = BosslingRole::REPAIR;
                } else if (beacon_hp_pct < 0.60f) {
                    // dispatch two repair golems
                    new_role = (state.squad_slot <= 1) ? BosslingRole::REPAIR : BosslingRole::ATTACK;
                } else if (beacon_hp_pct < .80f) {
                    // dispatch one repair golem, others attack
                    new_role = (state.squad_slot <= 2) ? BosslingRole::REPAIR : BosslingRole::ATTACK;
                } else {
                    // all can attack
                    new_role = BosslingRole::ATTACK;
                }
            } else {
                new_role = (beacon_hp_pct < 1.f) ? BosslingRole::REPAIR : BosslingRole::GUARD;
            }

            if (state.role == BosslingRole::ATTACK && new_role != BosslingRole::ATTACK) {
                if (registry.closeRangeAttacks.has(entity)) {
                    CloseRangeAttack& atk = registry.closeRangeAttacks.get(entity);
                    atk.phase = CloseRangeAttackPhase::NONE;
                    atk.current_cooldown_ms = atk.cooldown_ms;
                }
            }
            state.role = new_role;
        });

        auto do_guard = std::make_shared<DT::Action>([](Entity entity, float /*elapsed_ms*/) {
            if (!registry.snowGolemBosslingStates.has(entity) || !registry.motions.has(entity))
                return;
            const SnowGolemBosslingState& state = registry.snowGolemBosslingStates.get(entity);
            Motion& motion = registry.motions.get(entity);
            const vec2 to_anchor = state.guard_anchor - motion.position;
            float dist = glm::length(to_anchor);
            if (dist > BOSSLING_GUARD_SETTLE_RADIUS) {
                move_toward_position(entity, state.guard_anchor);
                set_enemy_walk_anim(entity, to_anchor);
            } else {
                motion.velocity = {0.f, 0.f};
                if (registry.aiStates.has(entity))
                    registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                set_enemy_idle_anim(entity);
            }
        });

        auto do_repair = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.snowGolemBosslingStates.has(entity) || !registry.motions.has(entity))
                return;
            SnowGolemBosslingState& state = registry.snowGolemBosslingStates.get(entity);
            Entity beacon = state.beacon_entity;
            Motion& motion = registry.motions.get(entity);
            // if no beacon
            if (!registry.enemies.has(beacon) || !registry.motions.has(beacon)) {
                move_toward_position(entity, state.guard_anchor);
                set_enemy_walk_anim(entity, state.guard_anchor - motion.position);
                return;
            }
            const vec2 beacon_pos = registry.motions.get(beacon).position;
            float dist = glm::length(beacon_pos - motion.position);

            if (dist > state.repair_radius) {
                move_toward_position(entity, beacon_pos);
                set_enemy_walk_anim(entity, beacon_pos - motion.position);
            } else {
                motion.velocity = {0.f, 0.f};
                if (registry.aiStates.has(entity))
                    registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                set_enemy_idle_anim(entity);

                state.repair_timer_ms -= elapsed_ms;
                while (state.repair_timer_ms <= 0.f) {
                    Enemy& beacon_enemy = registry.enemies.get(beacon);
                    if (beacon_enemy.current_hp < beacon_enemy.max_hp) {
                        const int heal = std::max(1,
                            (int)std::ceil(beacon_enemy.max_hp * 0.03f));
                        beacon_enemy.current_hp =
                            std::min(beacon_enemy.max_hp, beacon_enemy.current_hp + heal);
                        particle_system.createRepairParticle(beacon_pos);
                        particle_system.createRepairParticle(beacon_pos + vec2{6.f, -5.f});
                        particle_system.createRepairParticle(beacon_pos + vec2{-6.f, 4.f});
                    }
                    state.repair_timer_ms += state.repair_interval_ms;
                }
            }
        });

        auto bossling_start_attack = std::make_shared<DT::Action>([](Entity entity, float /*elapsed_ms*/) {
            if (registry.players.entities.empty()) return;
            if (!registry.closeRangeAttacks.has(entity)) {
                CloseRangeAttack& new_attack = registry.closeRangeAttacks.emplace(entity);
                configure_phased_attack(entity, new_attack);
            }
            CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
            Motion& motion = registry.motions.get(entity);
            Entity player = registry.players.entities[0];
            if (!registry.motions.has(player)) return;
            Motion& player_motion = registry.motions.get(player);
            vec2 to_player = player_motion.position - motion.position;
            float dist = glm::length(to_player);
            attack.phase = CloseRangeAttackPhase::WINDUP;
            attack.phase_timer_ms = attack.windup_duration_ms;
            attack.attack_direction = (dist > 0.01f) ? to_player / dist : vec2{1.f, 0.f};
            attack.has_hit_player = false;
            attack.is_stationary_attack = (dist <= attack.melee_range);
            motion.velocity = {0.f, 0.f};
            if (registry.aiStates.has(entity))
                registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
            set_phased_attack_anim(entity, attack.attack_direction);
        });

        auto bossling_execute_attack = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (!registry.closeRangeAttacks.has(entity)) return;
            CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
            Motion& motion = registry.motions.get(entity);
            attack.phase_timer_ms -= elapsed_ms;

            if (attack.phase == CloseRangeAttackPhase::WINDUP) {
                motion.velocity = {0.f, 0.f};
                if (registry.aiStates.has(entity))
                    registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                if (registry.spriteSheets.has(entity)) {
                    SpriteSheet& ss = registry.spriteSheets.get(entity);
                    if (ss.col >= 2) { ss.col = 2; ss.elapsed_time_ms = 0.f; }
                }
                if (attack.phase_timer_ms <= 0.f) {
                    attack.phase = CloseRangeAttackPhase::STRIKE;
                    attack.phase_timer_ms = attack.strike_duration_ms;
                    attack.strike_start_timer_ms = attack.strike_duration_ms;
                    set_phased_strike_anim(entity, attack.attack_direction);
                }
            } else if (attack.phase == CloseRangeAttackPhase::STRIKE) {
                bool hold = attack.is_stationary_attack;
                if (!hold && !registry.players.entities.empty()) {
                    Entity player = registry.players.entities[0];
                    if (registry.motions.has(player)) {
                        float d = glm::length(registry.motions.get(player).position - motion.position);
                        hold = (d <= attack.melee_range);
                    }
                }
                if (!hold) {
                    float t = 1.f - (attack.phase_timer_ms / attack.strike_start_timer_ms);
                    float ease = 1.f - (1.f - t) * (1.f - t);
                    float spd = 1.f - (ease * 0.7f);
                    vec2 vel = attack.attack_direction * (attack.charge_speed * spd);
                    motion.velocity = vel;
                    if (registry.aiStates.has(entity))
                        registry.aiStates.get(entity).target_velocity = vel;
                } else {
                    motion.velocity = {0.f, 0.f};
                    if (registry.aiStates.has(entity))
                        registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                }
                if (attack.phase_timer_ms <= 0.f) {
                    attack.phase = CloseRangeAttackPhase::RECOVERY;
                    attack.phase_timer_ms = attack.recovery_duration_ms;
                    motion.velocity = {0.f, 0.f};
                    if (registry.aiStates.has(entity))
                        registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                }
            } else if (attack.phase == CloseRangeAttackPhase::RECOVERY) {
                motion.velocity = {0.f, 0.f};
                if (registry.aiStates.has(entity))
                    registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
                set_enemy_idle_anim(entity);
                if (attack.phase_timer_ms <= 0.f) {
                    float cooldown_mult = 1.f;
                    if (attack.is_stationary_attack && !registry.players.entities.empty()) {
                        Entity player = registry.players.entities[0];
                        if (registry.motions.has(player)) {
                            float d = glm::length(registry.motions.get(player).position - motion.position);
                            if (d <= attack.melee_range * 1.5f) cooldown_mult = 0.5f;
                        }
                    }
                    attack.phase = CloseRangeAttackPhase::NONE;
                    attack.current_cooldown_ms = attack.cooldown_ms * cooldown_mult;
                }
            }
        });

        auto bossling_chase = std::make_shared<DT::Action>([](Entity entity, float /*elapsed_ms*/) {
            if (registry.players.entities.empty()) return;
            Entity player = registry.players.entities[0];
            if (!registry.motions.has(player) || !registry.aiStates.has(entity)) return;
            if (registry.aiStates.has(entity))
                registry.aiStates.get(entity).state = MobState::CHASE;
            move_toward_position(entity, registry.motions.get(player).position);
            if (registry.motions.has(entity))
                set_enemy_run_anim(entity, registry.motions.get(entity).velocity);
        });

        auto can_start_attack = std::make_shared<DT::Decision>([](Entity entity) {
            if (registry.players.entities.empty()) return false;
            if (registry.closeRangeAttacks.has(entity) &&
                registry.closeRangeAttacks.get(entity).current_cooldown_ms > 0.f)
                return false;
            if (!registry.motions.has(entity)) return false;
            Entity player = registry.players.entities[0];
            if (!registry.motions.has(player)) return false;
            float dist = glm::length(registry.motions.get(player).position -
                                     registry.motions.get(entity).position);
            return dist <= 28.f &&
                   tilemap_system.has_line_of_sight(registry.motions.get(entity).position,
                                                    registry.motions.get(player).position);
        }, bossling_start_attack, bossling_chase);

        auto is_executing_attack = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.closeRangeAttacks.has(entity)) return false;
            return registry.closeRangeAttacks.get(entity).phase != CloseRangeAttackPhase::NONE;
        }, bossling_execute_attack, can_start_attack);

        auto repair_or_guard = std::make_shared<DT::Decision>([](Entity entity) {
            return registry.snowGolemBosslingStates.has(entity) &&
                   registry.snowGolemBosslingStates.get(entity).role == BosslingRole::REPAIR;
        }, do_repair, do_guard);

        auto role_dispatch = std::make_shared<DT::Decision>([](Entity entity) {
            if (!registry.snowGolemBosslingStates.has(entity)) return false;
            return registry.snowGolemBosslingStates.get(entity).role == BosslingRole::ATTACK &&
                   !registry.players.entities.empty();
        }, is_executing_attack, repair_or_guard);

        auto main_sequence = std::make_shared<DT::Sequence>();
        main_sequence->add_node(update_role);
        main_sequence->add_node(role_dispatch);

        auto root = std::make_shared<DT::Decision>([](Entity entity) {
            return registry.motions.has(entity) && registry.enemies.has(entity) &&
                   registry.aiStates.has(entity) &&
                   registry.snowGolemBosslingStates.has(entity) &&
                   !registry.players.entities.empty();
        }, main_sequence, nullptr);

        return root;
    }
}

AISystem::AISystem() {

    std::shared_ptr<DT::Node> close_range_dt_root = initialize_close_range_dt();
    std::shared_ptr<DT::Node> mama_boar_dt_root = initialize_mama_boar_dt();
    std::shared_ptr<DT::Node> bat_dt_root = initialize_bat_dt();
    std::shared_ptr<DT::Node> shared_pathfinding_node = get_shared_pathfinding_logic();
    std::shared_ptr<DT::Node> demon_boss_dt_root = initialize_demon_boss_dt(close_range_dt_root, this);
    std::shared_ptr<DT::Node> snow_golem_dt_root = initialize_snow_golem_dt(close_range_dt_root, this);
    std::shared_ptr<DT::Node> snow_golem_bossling_dt_root = initialize_snow_golem_bossling_dt();
    std::shared_ptr<DT::Node> treeent3_boss_dt_root = initialize_treeent3_boss_dt(close_range_dt_root, this);

	decision_trees[(int)EnemyType::BOAR] = close_range_dt_root;
    decision_trees[(int)EnemyType::FOX] = close_range_dt_root;
    decision_trees[(int)EnemyType::PLANT1] = close_range_dt_root;
    decision_trees[(int)EnemyType::PLANT2] = close_range_dt_root;
    decision_trees[(int)EnemyType::PLANT3] = close_range_dt_root;
    decision_trees[(int)EnemyType::ORC1] = close_range_dt_root;
    decision_trees[(int)EnemyType::ORC2] = close_range_dt_root;
    decision_trees[(int)EnemyType::ORC3] = close_range_dt_root;
    decision_trees[(int)EnemyType::TREEENT1] = close_range_dt_root;
    decision_trees[(int)EnemyType::TREEENT2] = close_range_dt_root;
    decision_trees[(int)EnemyType::TREEENT3] = treeent3_boss_dt_root;

    decision_trees[(int)EnemyType::HARE] = initialize_hare_dt();
    decision_trees[(int)EnemyType::FARM_RABBIT] = shared_pathfinding_node;
    decision_trees[(int)EnemyType::FARM_RABBIT_CUB] = shared_pathfinding_node;
    decision_trees[(int)EnemyType::FARM_GOAT] = shared_pathfinding_node;
    decision_trees[(int)EnemyType::FARM_GOATLING] = shared_pathfinding_node;
    decision_trees[(int)EnemyType::FARM_GOOSE] = shared_pathfinding_node;
    decision_trees[(int)EnemyType::FARM_GOSLING] = shared_pathfinding_node;
	decision_trees[(int)EnemyType::MAMA_BOAR] = mama_boar_dt_root;
    decision_trees[(int)EnemyType::DEMON1] = close_range_dt_root;
    decision_trees[(int)EnemyType::DEMON2] = close_range_dt_root;
    decision_trees[(int)EnemyType::DEMON3] = close_range_dt_root;
    decision_trees[(int)EnemyType::DEMON_BOSS] = demon_boss_dt_root;

    decision_trees[(int)EnemyType::GHOST1] = close_range_dt_root;
    decision_trees[(int)EnemyType::GHOST2] = close_range_dt_root;
    decision_trees[(int)EnemyType::GHOST3] = close_range_dt_root;

    decision_trees[(int)EnemyType::GOLEM1] = close_range_dt_root;
    decision_trees[(int)EnemyType::GOLEM2] = close_range_dt_root;
    decision_trees[(int)EnemyType::GOLEM3] = close_range_dt_root;

    decision_trees[(int)EnemyType::SNOW_GOLEM] = snow_golem_dt_root;
    decision_trees[(int)EnemyType::SNOW_GOLEM_BOSSLING] = snow_golem_bossling_dt_root;

    decision_trees[(int)EnemyType::BEHOLDER1] = close_range_dt_root;
    decision_trees[(int)EnemyType::BEHOLDER2] = close_range_dt_root;
    decision_trees[(int)EnemyType::BEHOLDER3] = close_range_dt_root;

    decision_trees[(int)EnemyType::SLIME1] = close_range_dt_root;
    decision_trees[(int)EnemyType::SLIME2] = close_range_dt_root;
    decision_trees[(int)EnemyType::SLIME3] = close_range_dt_root;

    decision_trees[(int)EnemyType::BAT] = bat_dt_root;
}

void AISystem::step(float elapsed_ms) {
    const std::vector<Entity> enemy_snapshot = registry.enemies.entities;
    for (Entity entity : enemy_snapshot) {
        if (!registry.enemies.has(entity)) {
            continue;
        }
        const Enemy& enemy = registry.enemies.get(entity);
        const bool can_act_through_knockback =
            (enemy.etype == EnemyType::TREEENT3 ||
                enemy.etype == EnemyType::SNOW_GOLEM ||
             enemy.etype == EnemyType::DEMON_BOSS) &&
            registry.specialAbilities.has(entity);
        if (((registry.knockbacks.has(entity) &&
              !can_act_through_knockback) ||
             registry.deathTimers.has(entity))) {
            continue;
        }

        if (enemy.etype == EnemyType::HEALING_BEACON) {
            if (!registry.healingBeaconStates.has(entity) || !registry.motions.has(entity) ||
                enemy.current_hp <= 0) {
                continue;
            }

            const Entity boss_entity = find_active_snow_golem_boss();
            if (!boss_entity.is_valid() || !registry.motions.has(boss_entity) ||
                !registry.enemies.has(boss_entity)) {
                continue;
            }

            HealingBeaconState& beacon_state = registry.healingBeaconStates.get(entity);
            const vec2 beacon_pos = registry.motions.get(entity).position;
            const vec2 boss_pos = registry.motions.get(boss_entity).position;
            vec2 to_boss = boss_pos - beacon_pos;
            const float dist = glm::length(to_boss);
            const vec2 dir = dist > 0.001f ? to_boss / dist : vec2{1.f, 0.f};

            beacon_state.tether_particle_timer_ms -= elapsed_ms;
            while (beacon_state.tether_particle_timer_ms <= 0.f) {
                const int segment_count =
                    std::max(6, (int)std::floor(dist / 12.f));
                const float pulse_center =
                    1.f - std::clamp(beacon_state.heal_timer_ms /
                                         beacon_state.heal_interval_ms,
                                     0.f, 1.f);
                for (int i = 1; i < segment_count; ++i) {
                    const float t = (float)i / (float)segment_count;
                    const float pulse_strength =
                        std::max(0.f, 1.f - std::abs(t - pulse_center) / 0.18f);
                    particle_system.createBeaconTetherParticle(
                        beacon_pos + dir * (dist * t), dir, pulse_strength);
                }
                beacon_state.tether_particle_timer_ms +=
                    beacon_state.tether_particle_interval_ms;
            }

            beacon_state.heal_timer_ms -= elapsed_ms;
            while (beacon_state.heal_timer_ms <= 0.f) {
                Enemy& boss_enemy = registry.enemies.get(boss_entity);
                if (boss_enemy.current_hp > 0) {
                    const int heal_amount = std::max(
                        1, (int)std::ceil(boss_enemy.max_hp *
                                          (beacon_state.heal_percent_per_tick / 100.f)));
                    boss_enemy.current_hp =
                        std::min(boss_enemy.max_hp, boss_enemy.current_hp + heal_amount);
                    particle_system.createBeaconHealParticle(boss_pos);
                    particle_system.createBeaconHealParticle(
                        boss_pos + vec2{8.f, -6.f});
                }
                beacon_state.heal_timer_ms += beacon_state.heal_interval_ms;
            }
            continue;
        }

        if (enemy.attack_animation_timer_ms > 0.f) {
            if (registry.aiStates.has(entity)) {
                registry.aiStates.get(entity).target_velocity = {0.f, 0.f};
            }
            if (registry.motions.has(entity)) {
                Motion& motion = registry.motions.get(entity);
                motion.velocity = {0.f, 0.f};
                if (!registry.players.entities.empty()) {
                    Entity player = registry.players.entities[0];
                    vec2 attack_dir = registry.motions.get(player).position - motion.position;
                    set_enemy_attack_anim(entity, attack_dir);
                } else {
                    set_enemy_attack_anim(entity, {0.f, 0.f});
                }
            }
            continue;
        }

        if (registry.healers.has(entity)) {
            Healer& mama_boar = registry.healers.get(entity);
            if (mama_boar.current_heal_cooldown_ms > 0.f) {
                mama_boar.current_heal_cooldown_ms -= elapsed_ms;
            }
		}

        if (registry.specialAbilities.has(entity)) {
			SpecialAbility& ability = registry.specialAbilities.get(entity);
			ability.current_cooldown_timer -= elapsed_ms;
        }

        if (registry.lavaRainAbilities.has(entity)) {
            LavaRainAbility& lava = registry.lavaRainAbilities.get(entity);
            if (lava.next_drop_timer_ms > 0.f) lava.next_drop_timer_ms -= elapsed_ms;
        }

        if (registry.shootFireAbilities.has(entity)) {
            ShootFireAbility& fire = registry.shootFireAbilities.get(entity);
            if (fire.next_fire_timer_ms > 0.f) fire.next_fire_timer_ms -= elapsed_ms;
        }

        // Update close-range attack cooldown
        if (registry.closeRangeAttacks.has(entity)) {
            CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
            if (attack.current_cooldown_ms > 0.f) {
                attack.current_cooldown_ms -= elapsed_ms;
            }
        }

		auto it = decision_trees.find((int)enemy.etype);
        if (enemy.tag == "pet_farm_animal" &&
            registry.aiStates.has(entity) &&
            !registry.players.entities.empty()) {
            AIState& ai = registry.aiStates.get(entity);
            ai.state = MobState::CHASE;
            ai.target_entity = registry.players.entities[0];
        }
		if (it != decision_trees.end()) {
            it->second->process(entity, elapsed_ms);
        }

        if (registry.aiStates.has(entity)) {
            AIState& ai = registry.aiStates.get(entity);
            if (ai.path_recalc_timer_ms > 0.f) {
                ai.path_recalc_timer_ms -= elapsed_ms;
            }
            if (ai.swarm_phase_timer_ms > 0.f) {
                ai.swarm_phase_timer_ms = std::max(0.f, ai.swarm_phase_timer_ms - elapsed_ms);
            }
            if (ai.swarm_attack_cooldown_ms > 0.f) {
                ai.swarm_attack_cooldown_ms =
                    std::max(0.f, ai.swarm_attack_cooldown_ms - elapsed_ms);
            }

        }

        // Accelerate towards target velocity
        if (registry.aiStates.has(entity) && registry.motions.has(entity)) {
            AIState& ai = registry.aiStates.get(entity);
            Motion& motion = registry.motions.get(entity);

            vec2 velocity_diff = ai.target_velocity - motion.velocity;
            float diff_len = glm::length(velocity_diff);

            if (diff_len > 0.01f) {
                float max_delta = enemy.acceleration * (elapsed_ms / 1000.f);
                if (diff_len <= max_delta) {
                    motion.velocity = ai.target_velocity;
                } else {
                    // Accelerate toward target
                    motion.velocity += (velocity_diff / diff_len) * max_delta;
                }
            }
        }

        if (enemy.tag == "pet_farm_animal" && registry.motions.has(entity)) {
            const vec2 vel = registry.motions.get(entity).velocity;
            if (glm::length(vel) > 0.75f) {
                set_enemy_walk_anim(entity, vel);
            } else {
                set_enemy_idle_anim(entity);
            }
        }

        if (registry.aiStates.has(entity) && registry.motions.has(entity)) {
            AIState& ai = registry.aiStates.get(entity);
            Motion& motion = registry.motions.get(entity);
            if (is_bat_enemy_type(enemy.etype)) {
                ai.last_position = motion.position;
                continue;
            }
            if (glm::length(motion.velocity) > 10.f) {
                ai.stuck_check_timer_ms -= elapsed_ms;
                if (ai.stuck_check_timer_ms <= 0.f) {
                    float moved = glm::length(motion.position - ai.last_position);
                    if (moved < 8.f) {
                        ai.path_tiles.clear();
                        ai.force_pathfinding = true;
                    } else {
                        ai.force_pathfinding = false;
                    }
                    ai.last_position = motion.position;
                    ai.stuck_check_timer_ms = 350.f;
                }
            } else {
                ai.last_position = motion.position;
            }
        }
    }

    if (debugging.in_debug_mode) {
        const TileMap& map = tilemap_system.get_map();
        vec2 tile_size = { (float)map.tile_width, (float)map.tile_height };
        for (Entity entity : registry.aiStates.entities) {
            AIState& ai = registry.aiStates.get(entity);
            for (const auto& tile : ai.path_tiles) {
                vec2 world_pos = tilemap_system.tile_to_world(tile.x, tile.y);
                createDebugRect(world_pos, tile_size, { 0.f, 0.f, 1.f });
            }
        }

        // Debug visualization for close-range attack hitboxes
        for (Entity entity : registry.closeRangeAttacks.entities) {
            CloseRangeAttack& attack = registry.closeRangeAttacks.get(entity);
            if (attack.phase == CloseRangeAttackPhase::STRIKE && registry.motions.has(entity)) {
                Motion& motion = registry.motions.get(entity);

                // Calculate hitbox position and size
                vec2 hitbox_center = motion.position + attack.attack_direction * (attack.attack_hitbox_depth * 0.5f + 3.f);
                vec2 hitbox_size = {attack.attack_hitbox_width, attack.attack_hitbox_depth};

                // Rotate hitbox size based on attack direction
                if (std::abs(attack.attack_direction.x) > std::abs(attack.attack_direction.y)) {
                    // Horizontal attack - width is perpendicular (vertical), depth is horizontal
                    hitbox_size = {attack.attack_hitbox_depth, attack.attack_hitbox_width};
                }

                vec2 enemy_collision_box = get_collision_box(motion);
                createDebugRect(motion.position, enemy_collision_box * 0.5f, { 1.f, 0.5f, 0.f });
                createDebugRect(hitbox_center, hitbox_size, { 1.f, 0.5f, 0.f }); // Orange for attack hitbox
            }
        }
    }
}

void AISystem::trigger_all_boars_chase(Entity mama_boar_entity) {
    if (registry.players.entities.empty()) return;
    Entity player = registry.players.entities[0];

    AIState& ai = registry.aiStates.get(mama_boar_entity);
    ai.state = MobState::CHASE;
    ai.target_entity = player;

    for (Entity other : registry.enemies.entities) {
        if (other == mama_boar_entity) continue;
        Enemy& enemy = registry.enemies.get(other);
        if (enemy.etype != EnemyType::BOAR || !registry.aiStates.has(other)) continue;
        AIState& other_ai = registry.aiStates.get(other);
        other_ai.state = MobState::CHASE;
        other_ai.target_entity = player;
    }
}
