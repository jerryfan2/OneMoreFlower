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

static bool is_fox_enemy(Entity entity) {
    return registry.enemies.has(entity) &&
           registry.enemies.get(entity).etype == EnemyType::FOX;
}

static int movement_row_for_enemy(Entity entity, vec2 vel) {
    int row = direction_row(vel);
    if (is_fox_enemy(entity) && std::abs(vel.x) >= std::abs(vel.y)) {
        return vel.x > 0.f ? 2 : 3;
    }
    return row;
}

static void set_boar_idle_anim(Entity entity) {
    if (!registry.spriteSheets.has(entity)) return;
    SpriteSheet& ss = registry.spriteSheets.get(entity);
    // Don't override if non-looping animation is still playing
    if (!ss.loop && !ss.is_finished) return;
    // Reset if previous animation was non-looping and finished
    if (!ss.loop && ss.is_finished) {
        ss.is_finished = false;
        ss.col = 0;
    }
    registry.renderRequests.get(entity).used_texture =
        is_fox_enemy(entity) ? TEXTURE_ASSET_ID::FOX_IDLE
                             : TEXTURE_ASSET_ID::BOAR_IDLE;
    ss.total_rows = 4;
    ss.total_cols = 4;
    ss.frame_count = 4;
    ss.frame_time_ms = 150.f;
    ss.loop = true;
}

static void set_boar_run_anim(Entity entity, vec2 vel) {
    if (!registry.spriteSheets.has(entity)) return;
    SpriteSheet& ss = registry.spriteSheets.get(entity);
    if (!ss.loop && !ss.is_finished) return;
    if (!ss.loop && !ss.is_finished) return;
    // Reset if previous animation was non-looping and finished
    if (!ss.loop && ss.is_finished) {
        ss.is_finished = false;
        ss.col = 0;
    }
    registry.renderRequests.get(entity).used_texture =
        is_fox_enemy(entity) ? TEXTURE_ASSET_ID::FOX_RUN
                             : TEXTURE_ASSET_ID::BOAR_RUN;
    ss.total_rows = 4;
    ss.total_cols = is_fox_enemy(entity) ? 6 : 5;
    ss.frame_count = is_fox_enemy(entity) ? 6 : 5;
    ss.frame_time_ms = 80.f;
    ss.loop = true;
    int row = movement_row_for_enemy(entity, vel);
    ss.row = row;
    if (registry.enemies.has(entity)) {
        registry.enemies.get(entity).facing_row = row;
    }
}

static void set_boar_hurt_anim(Entity entity) {
    if (!registry.spriteSheets.has(entity)) return;
    SpriteSheet& ss = registry.spriteSheets.get(entity);
    registry.renderRequests.get(entity).used_texture =
        is_fox_enemy(entity) ? TEXTURE_ASSET_ID::FOX_HURT
                             : TEXTURE_ASSET_ID::BOAR_HURT;
    ss.total_rows = 4;
    ss.total_cols = 4;
    ss.frame_count = 4;
    ss.frame_time_ms = 100.f;
    ss.loop = false;
    // Keep the current facing direction
    if (registry.enemies.has(entity)) {
        ss.row = registry.enemies.get(entity).facing_row;
    }
}

static void set_boar_walk_anim(Entity entity, vec2 vel) {
    if (!registry.spriteSheets.has(entity)) return;
    SpriteSheet& ss = registry.spriteSheets.get(entity);
    if (!ss.loop && ss.is_finished) {
        ss.is_finished = false;
        ss.col = 0;
    }
    registry.renderRequests.get(entity).used_texture =
        is_fox_enemy(entity) ? TEXTURE_ASSET_ID::FOX_WALK
                             : TEXTURE_ASSET_ID::BOAR_WALK;
    ss.total_rows = 4;
    ss.total_cols = 6;
    ss.frame_count = 6;
    ss.frame_time_ms = 120.f;
    ss.loop = true;
    int row = movement_row_for_enemy(entity, vel);
    ss.row = row;
    if (registry.enemies.has(entity)) {
        registry.enemies.get(entity).facing_row = row;
    }
}

static void set_boar_wander_anim(Entity entity) {
    if (!registry.aiStates.has(entity)) return;
    AIState& ai = registry.aiStates.get(entity);
    Motion& motion = registry.motions.get(entity);
    if (glm::length(ai.target_velocity) > 0.5f) {
        set_boar_walk_anim(entity, motion.velocity);
    }
    else {
        ai.target_velocity = { 0.f, 0.f };
        set_boar_idle_anim(entity);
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
    if (registry.enemies.has(entity)) {
        registry.enemies.get(entity).facing_row = row;
    }
}

static void set_beeline(Entity entity, vec2 target_pos) {
    if (!registry.motions.has(entity) || !registry.enemies.has(entity) || !registry.aiStates.has(entity)) return;
	Enemy& enemy = registry.enemies.get(entity);
	Motion& motion = registry.motions.get(entity);
	AIState& ai = registry.aiStates.get(entity);
	vec2 to_target = target_pos - motion.position;
	float dist = glm::length(to_target);
	if (dist > 0.f) {
        ai.target_velocity = (to_target / dist) * enemy.move_speed;
    } else {
        ai.target_velocity = {0.f, 0.f};
    }
}

static void follow_tile_path(Entity entity) {
	if (!registry.motions.has(entity) || !registry.aiStates.has(entity) || !registry.enemies.has(entity)) return;
    Motion& motion = registry.motions.get(entity);
    AIState& ai = registry.aiStates.get(entity);
    Enemy& enemy = registry.enemies.get(entity);

    if (ai.path_tiles.empty()) {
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
        ai.target_velocity = (to_waypoint / d_way) * enemy.move_speed;
    }
    else {
        ai.target_velocity = {0.f, 0.f};
    }
}

static void enemy_wander(Entity entity, float elapsed_ms) {
	if (!registry.aiStates.has(entity) || !registry.motions.has(entity) || !registry.enemies.has(entity)) return;
    AIState& ai = registry.aiStates.get(entity);
    Motion& motion = registry.motions.get(entity);
    Enemy& enemy = registry.enemies.get(entity);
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
        }
        else {
            ai.wander_target = { 0.f, 0.f };
            ai.wander_timer_ms = 1000.f + (float)(std::rand() % 1000);
        }
    }
    ai.target_velocity = ai.wander_target;
}

static bool in_range(Motion& m1, Motion& m2, float range) {
    return glm::length(m2.position - m1.position) <= range;
}

namespace {
    // C++ random number generator
    std::default_random_engine rng = std::default_random_engine(std::random_device()());
    std::uniform_real_distribution<float> uniform_dist; // number between 0..1

    std::shared_ptr<DT::Node> get_shared_pathfinding_logic() {
        static std::shared_ptr<DT::Node> shared_pathfinding_root = nullptr;

        if (shared_pathfinding_root == nullptr) {
            // Actions
            auto beeline_to_player = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
                AIState& ai = registry.aiStates.get(entity);
                Entity target = ai.target_entity;
                if (!registry.motions.has(target)) return;
                const Motion& target_motion = registry.motions.get(target);

                ai.last_seen_position = target_motion.position;
                ai.has_last_seen_position = true;

                set_beeline(entity, target_motion.position);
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
                const Motion& target_motion = registry.motions.get(target);

                ivec2 enemy_tile = tilemap_system.world_to_tile(motion.position.x, motion.position.y);
                ivec2 target_tile = tilemap_system.world_to_tile(target_motion.position.x, target_motion.position.y);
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
                const Motion& target_motion = registry.motions.get(target);
                ivec2 target_tile = tilemap_system.world_to_tile(target_motion.position.x, target_motion.position.y);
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
                const Motion& target_motion = registry.motions.get(target);
                float thickness = get_collision_box(motion).x * 0.5f;
                return tilemap_system.has_line_of_sight(motion.position, target_motion.position, thickness);
                }, beeline_to_player, last_seen_logic);
        }
        return shared_pathfinding_root;
    }

    std::shared_ptr<DT::Node> initialize_boar_dt() {
        // Actions
        auto set_chase_state = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
			AIState& ai = registry.aiStates.get(entity);
			ai.state = MobState::CHASE;
			ai.target_entity = registry.players.entities[0];
        });

        auto set_run_anim = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            Motion& motion = registry.motions.get(entity);
            if (glm::length(motion.velocity) > 0.f) {
                set_boar_run_anim(entity, motion.velocity);
            }
            else {
                set_boar_idle_anim(entity);
            }
        });

        auto wander = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            enemy_wander(entity, elapsed_ms);
        });

        auto set_wander_anim = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            set_boar_wander_anim(entity);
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
			set_boar_idle_anim(entity);
			});

        // Decisions
        auto pathfinding_logic = get_shared_pathfinding_logic();

        auto chase_sequence = std::make_shared<DT::Sequence>();
        chase_sequence->add_node(set_chase_state);
        chase_sequence->add_node(pathfinding_logic);
        chase_sequence->add_node(set_run_anim);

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
            chase_sequence,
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
        }, chase_sequence, idle_sequence);

        auto retreat_to_mama_decision = std::make_shared<DT::Decision>([](Entity entity) {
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
            set_boar_wander_anim(entity);
			});

        auto set_run_anim = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            Motion& motion = registry.motions.get(entity);
            if (glm::length(motion.velocity) > 0.f) {
                set_boar_run_anim(entity, motion.velocity);
            }
            else {
                set_boar_idle_anim(entity);
            }
			});

        // maybe can add a howl sound and animation to call boars (extra)
        auto set_chase_state = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            AIState& ai = registry.aiStates.get(entity);
            if (ai.state == MobState::CHASE) return;
            ai.state = MobState::CHASE;
			ai.target_entity = registry.players.entities[0];
            for (Entity other : registry.enemies.entities) {
                if (other == entity) continue;
                Enemy& enemy = registry.enemies.get(other);
                if (enemy.etype != EnemyType::BOAR || !registry.aiStates.has(other)) continue;
                AIState& other_ai = registry.aiStates.get(other);
                other_ai.state = MobState::CHASE;
                other_ai.target_entity = registry.players.entities[0];
            }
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
                set_boar_idle_anim(entity);
				// TODO: add windup telegraph, maybe separate animation for both stomp and charge
			}
            else if (ability.current_phase == AbilityPhase::ACTIVE) {
                if (ability.current_type == AbilityType::STOMP) {
				}
                else if (ability.current_type == AbilityType::CHARGE && registry.chargeAbilities.has(entity)) {
                    ChargeAbility& charge = registry.chargeAbilities.get(entity);
                    Entity player = registry.players.entities[0];
                    const Motion& player_motion = registry.motions.get(player);
                    vec2 charge_vel = charge.direction * charge.speed;
                    motion.velocity = charge_vel;
                    if (registry.aiStates.has(entity)) {
                        registry.aiStates.get(entity).target_velocity = charge_vel;
                    }
                    set_boar_run_anim(entity, motion.velocity);
                }
			}
            else if (ability.current_phase == AbilityPhase::RECOVERY) {
				motion.velocity = { 0.f, 0.f };
                if (registry.aiStates.has(entity)) {
                    registry.aiStates.get(entity).target_velocity = { 0.f, 0.f };
                }
                set_boar_idle_anim(entity);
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
            });

        auto pathfinding_logic = get_shared_pathfinding_logic();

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

        auto boar_nearby_decision = std::make_shared<DT::Decision>([](Entity entity) {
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
            SpecialAbility& ability = registry.specialAbilities.get(entity);
            return ability.current_phase != AbilityPhase::READY;
            },
            special_ability_sequence,
            can_perform_special_decision);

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
            }, chase_sequence, boar_nearby_decision);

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

            ai.hare_timer_ms -= elapsed_ms;
            if (ai.hare_timer_ms <= 0.f) {
                float angle = ((float)std::rand() / (float)RAND_MAX) * 2.f * M_PI;
                vec2 dir = { std::cos(angle), std::sin(angle) };
                motion.velocity = dir * enemy.move_speed;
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
}

AISystem::AISystem() {

    std::shared_ptr<DT::Node> boar_dt_root = initialize_boar_dt();
    std::shared_ptr<DT::Node> mama_boar_dt_root = initialize_mama_boar_dt();

	decision_trees[(int)EnemyType::BOAR] = boar_dt_root;
    decision_trees[(int)EnemyType::FOX] = boar_dt_root;

    decision_trees[(int)EnemyType::HARE] = initialize_hare_dt();
	decision_trees[(int)EnemyType::MAMA_BOAR] = mama_boar_dt_root;
}

void AISystem::step(float elapsed_ms) {
    for (Entity entity : registry.enemies.entities) {
        if (registry.knockbacks.has(entity) || registry.deathTimers.has(entity)) {
            continue;
        }
        const Enemy& enemy = registry.enemies.get(entity);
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

		auto it = decision_trees.find((int)enemy.etype);
		if (it != decision_trees.end()) {
            it->second->process(entity, elapsed_ms);
        }
        
        if (registry.aiStates.has(entity)) {
            AIState& ai = registry.aiStates.get(entity);
            if (ai.path_recalc_timer_ms > 0.f) {
                ai.path_recalc_timer_ms -= elapsed_ms;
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

        if (registry.aiStates.has(entity) && registry.motions.has(entity)) {
            AIState& ai = registry.aiStates.get(entity);
            Motion& motion = registry.motions.get(entity);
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
    }
}
