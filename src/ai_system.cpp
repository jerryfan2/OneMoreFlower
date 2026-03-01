#include "ai_system.hpp"
#include "tilemap_system.hpp"
#include "world_init.hpp"
#include "tinyECS/registry.hpp"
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
static std::vector<ivec2> astar_path(ivec2 start_tile, ivec2 goal_tile) {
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
            if (!tilemap_system.in_bounds(nx, ny) || (!tilemap_system.is_tile_walkable(nx, ny) && !is_goal))
                continue;
            if (i >= 4 && (!tilemap_system.is_tile_walkable(nx, cur.y) || !tilemap_system.is_tile_walkable(cur.x, ny)))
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
    if (!registry.motions.has(entity) || !registry.enemies.has(entity)) return;
	Enemy& enemy = registry.enemies.get(entity);
	Motion& motion = registry.motions.get(entity);
	vec2 to_target = target_pos - motion.position;
	float dist = glm::length(to_target);
	if (dist > 0.f) {
        motion.velocity = (to_target / dist) * enemy.move_speed;
    } else {
        motion.velocity = {0.f, 0.f};
    }
}

static void follow_tile_path(Entity entity) {
	if (!registry.motions.has(entity) || !registry.aiStates.has(entity) || !registry.enemies.has(entity)) return;
    Motion& motion = registry.motions.get(entity);
    AIState& ai = registry.aiStates.get(entity);
    Enemy& enemy = registry.enemies.get(entity);

    if (ai.path_tiles.empty()) {
        motion.velocity = { 0.f, 0.f };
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
        motion.velocity = (to_waypoint / d_way) * enemy.move_speed;
    }
    else {
        motion.velocity = { 0.f, 0.f };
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
    motion.velocity = ai.wander_target;
}

static bool in_range(Motion& m1, Motion& m2, float range) {
    return glm::length(m2.position - m1.position) <= range;
}

namespace {
    std::shared_ptr<DT::Decision> initialize_boar_dt() {
        // Actions
        auto set_chase_state = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            if (registry.aiStates.has(entity)) {
                registry.aiStates.get(entity).state = MobState::CHASE;
            }
        });

        auto set_run_anim = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            Motion& motion = registry.motions.get(entity);
            set_boar_run(entity, motion.velocity);
        });

        auto beeline = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            AIState& ai = registry.aiStates.get(entity);
            Entity player = registry.players.entities[0];
            const Motion& player_motion = registry.motions.get(player);
			set_beeline(entity, player_motion.position);

            ai.path_tiles.clear();
        });

        auto calculate_astar = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            Motion& motion = registry.motions.get(entity);
            AIState& ai = registry.aiStates.get(entity);
            Entity player = registry.players.entities[0];
            const Motion& player_motion = registry.motions.get(player);
            
            ivec2 enemy_tile = tilemap_system.world_to_tile(motion.position.x, motion.position.y);
            ivec2 player_tile = tilemap_system.world_to_tile(player_motion.position.x, player_motion.position.y);
            ai.path_tiles = astar_path(enemy_tile, player_tile);
        });

        auto follow_path = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            follow_tile_path(entity);
        });

        auto wander = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            enemy_wander(entity, elapsed_ms);
        });

        auto set_wander_anim = std::make_shared<DT::Action>([](Entity entity, float elapsed_ms) {
            Motion& motion = registry.motions.get(entity);
            if (glm::length(motion.velocity) > 0.5f) {
                set_boar_run(entity, motion.velocity);
                if (registry.spriteSheets.has(entity)) {
                    registry.spriteSheets.get(entity).frame_time_ms = 140.f;
                }
            } else {
                motion.velocity = {0.f, 0.f};
                set_boar_idle(entity);
            }
        });

        // Decisions
        auto path_needs_recalc = std::make_shared<DT::Decision>([](Entity entity) {
            AIState& ai = registry.aiStates.get(entity);
            if (registry.players.entities.empty()) return false;
            Entity player = registry.players.entities[0];
            const Motion& player_motion = registry.motions.get(player);
            ivec2 player_tile = tilemap_system.world_to_tile(player_motion.position.x, player_motion.position.y);
            return ai.path_tiles.empty() || ai.path_tiles.front().x != player_tile.x || ai.path_tiles.front().y != player_tile.y;
        }, calculate_astar, nullptr);

        auto pathfinding_sequence = std::make_shared<DT::Sequence>();
        pathfinding_sequence->add_node(path_needs_recalc);
        pathfinding_sequence->add_node(follow_path);

        auto los_decision = std::make_shared<DT::Decision>([](Entity entity) {
            AIState& ai = registry.aiStates.get(entity);
            if (ai.force_pathfinding) return false;
            Motion& motion = registry.motions.get(entity);
            if (registry.players.entities.empty()) return false;
            Entity player = registry.players.entities[0];
            const Motion& player_motion = registry.motions.get(player);
            return tilemap_system.has_line_of_sight(motion.position, player_motion.position);
        }, beeline, pathfinding_sequence);

        auto chase_sequence = std::make_shared<DT::Sequence>();
        chase_sequence->add_node(set_chase_state);
        chase_sequence->add_node(los_decision);
        chase_sequence->add_node(set_run_anim);

        auto idle_sequence = std::make_shared<DT::Sequence>();
        idle_sequence->add_node(wander);
        idle_sequence->add_node(set_wander_anim);

        auto detected_decision = std::make_shared<DT::Decision>([](Entity entity) {
            AIState& ai = registry.aiStates.get(entity);
            if (ai.state == MobState::CHASE) return true;

            Motion& motion = registry.motions.get(entity);
            Entity player = registry.players.entities[0];
            Motion& player_motion = registry.motions.get(player);
			bool in_aggro_range = in_range(motion, player_motion, BOAR_AGGRO_RADIUS);
            return in_aggro_range && tilemap_system.has_line_of_sight(motion.position, player_motion.position);
        }, chase_sequence, idle_sequence);

        auto root = std::make_shared<DT::Decision>([](Entity entity) { 
            return registry.motions.has(entity) && registry.aiStates.has(entity) && !registry.players.entities.empty();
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
    std::shared_ptr<DT::Decision> boar_dt_root = initialize_boar_dt();
	decision_trees[(int)EnemyType::BOAR] = boar_dt_root;
    decision_trees[(int)EnemyType::WOLF] = boar_dt_root;
    decision_trees[(int)EnemyType::MAMA_WOLF] = boar_dt_root;

    decision_trees[(int)EnemyType::HARE] = initialize_hare_dt();
}

void AISystem::step(float elapsed_ms) {
    for (Entity entity : registry.enemies.entities) {
        if (registry.knockbacks.has(entity) || registry.deathTimers.has(entity)) {
            continue;
        }
        const Enemy& enemy = registry.enemies.get(entity);
		auto it = decision_trees.find((int)enemy.etype);
		if (it != decision_trees.end()) {
            it->second->process(entity, elapsed_ms);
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
