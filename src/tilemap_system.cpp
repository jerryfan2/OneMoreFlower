#include "tilemap_system.hpp"
#include "../ext/nlohmann/json.hpp"
#include "tinyECS/registry.hpp"
#include <fstream>
#include <iostream>
#include <filesystem>
#include <algorithm>

using json = nlohmann::json;

TileMapSystem tilemap_system;

namespace {
constexpr int TILED_FLIP_MASK = 0x1FFFFFFF;

bool has_true_bool_property(const json& obj, const std::string& property_name) {
    if (!obj.contains("properties")) {
        return false;
    }

    for (const auto& prop : obj["properties"]) {
        if (prop.value("name", "") == property_name &&
            prop.value("type", "") == "bool" &&
            prop.value("value", false)) {
            return true;
        }
    }

    return false;
}

std::string get_string_property(const json& obj, const std::string& property_name) {
    if (!obj.contains("properties")) {
        return "";
    }

    for (const auto& prop : obj["properties"]) {
        if (prop.value("name", "") == property_name &&
            prop.value("type", "") == "string") {
            return prop.value("value", "");
        }
    }

    return "";
}

bool has_suffix(const std::string& value, const std::string& suffix) {
    return value.size() >= suffix.size() &&
           value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool has_prefix(const std::string& value, const std::string& prefix) {
    return value.size() >= prefix.size() &&
           value.compare(0, prefix.size(), prefix) == 0;
}

vec2 shape_min(const CollisionShape& shape) {
    if (shape.type == CollisionShape::Type::POLYGON && !shape.polygon_points.empty()) {
        vec2 min_b = {shape.x + shape.polygon_points[0].x,
                      shape.y + shape.polygon_points[0].y};
        for (const vec2& pt : shape.polygon_points) {
            vec2 wp = {shape.x + pt.x, shape.y + pt.y};
            min_b.x = std::min(min_b.x, wp.x);
            min_b.y = std::min(min_b.y, wp.y);
        }
        return min_b;
    }
    return {shape.x, shape.y};
}

vec2 shape_max(const CollisionShape& shape) {
    if (shape.type == CollisionShape::Type::POLYGON && !shape.polygon_points.empty()) {
        vec2 max_b = {shape.x + shape.polygon_points[0].x,
                      shape.y + shape.polygon_points[0].y};
        for (const vec2& pt : shape.polygon_points) {
            vec2 wp = {shape.x + pt.x, shape.y + pt.y};
            max_b.x = std::max(max_b.x, wp.x);
            max_b.y = std::max(max_b.y, wp.y);
        }
        return max_b;
    }
    return {shape.x + shape.width, shape.y + shape.height};
}

bool overlaps_shape(vec2 center, vec2 half_extents, const CollisionShape& shape) {
    const vec2 min_a = center - half_extents;
    const vec2 max_a = center + half_extents;
    const vec2 min_b = shape_min(shape);
    const vec2 max_b = shape_max(shape);
    return max_a.x >= min_b.x && max_b.x >= min_a.x &&
           max_a.y >= min_b.y && max_b.y >= min_a.y;
}

bool is_dead_beacon_collision(const CollisionShape& shape) {
    if (shape.name != "beacon1" && shape.name != "beacon2" &&
        shape.name != "beacon3" && shape.name != "beacon4") {
        return false;
    }

    for (Entity entity : registry.enemies.entities) {
        if (!registry.enemies.has(entity) || !registry.enemySpawnOrigins.has(entity)) {
            continue;
        }
        const Enemy& enemy = registry.enemies.get(entity);
        if (enemy.etype != EnemyType::HEALING_BEACON) {
            continue;
        }
        const EnemySpawnOrigin& origin = registry.enemySpawnOrigins.get(entity);
        if (origin.source_name == shape.name) {
            return enemy.current_hp <= 0;
        }
    }

    return false;
}

int normalize_gid(int gid) {
    return gid & TILED_FLIP_MASK;
}

bool load_tileset_info_from_json(const json& ts_json, int firstgid,
                                 const std::filesystem::path& base_dir,
                                 TileMap& map) {
    TilesetInfo info;
    info.name = ts_json.value("name", "");
    info.firstgid = firstgid;
    info.tile_width = ts_json.value("tilewidth", 16);
    info.tile_height = ts_json.value("tileheight", 16);
    info.columns = ts_json.value("columns", 1);
    info.tile_count = ts_json.value("tilecount", 0);
    info.image_width = ts_json.value("imagewidth", 0);
    info.image_height = ts_json.value("imageheight", 0);

    const std::string image_rel = ts_json.value("image", "");
    if (image_rel.empty()) {
        return false;
    }

    const std::filesystem::path image_path =
        std::filesystem::weakly_canonical(base_dir / image_rel);
    info.image_path = image_path.string();

    if (ts_json.contains("tiles")) {
        for (const auto& tile : ts_json["tiles"]) {
            if (!tile.contains("animation")) {
                continue;
            }

            TilesetInfo::TileAnimation animation;
            for (const auto& frame : tile["animation"]) {
                TilesetInfo::AnimationFrame anim_frame;
                anim_frame.tile_id = frame.value("tileid", 0);
                anim_frame.duration_ms = frame.value("duration", 0);
                animation.total_duration_ms += anim_frame.duration_ms;
                animation.frames.push_back(anim_frame);
            }

            if (!animation.frames.empty() && animation.total_duration_ms > 0) {
                info.animations.emplace(tile.value("id", 0), std::move(animation));
            }
        }
    }

    map.tilesets.push_back(std::move(info));
    return true;
}
}

void TileMapSystem::clear() {
    for (auto& ts : current_map.tilesets) {
        if (ts.texture_id != 0) {
            glDeleteTextures(1, &ts.texture_id);
        }
    }
    current_map = TileMap();
}

bool TileMapSystem::load_map(const std::string& tmj_path) {
    clear();
    
    std::filesystem::path map_path(tmj_path);
    base_path = map_path.parent_path().string();
    if (!base_path.empty() && base_path.back() != '/') {
        base_path += '/';
    }
    
    std::ifstream file(tmj_path);
    if (!file.is_open()) {
        std::cerr << "failed to open map file: " << tmj_path << std::endl;
        return false;
    }
    
    json map_json;
    try {
        file >> map_json;
    } catch (const std::exception& e) {
        std::cerr << "failed to parse map json: " << e.what() << std::endl;
        return false;
    }
    
    current_map.width = map_json.value("width", 0);
    current_map.height = map_json.value("height", 0);
    current_map.tile_width = map_json.value("tilewidth", 16);
    current_map.tile_height = map_json.value("tileheight", 16);
    
    if (map_json.contains("tilesets")) {
        for (const auto& ts : map_json["tilesets"]) {
            int firstgid = ts.value("firstgid", 1);
            const std::string source = ts.value("source", "");

            if (!source.empty()) {
                const std::string tsj_path = base_path + source;
                const std::filesystem::path normalized =
                    std::filesystem::weakly_canonical(tsj_path);

                if (!load_tileset(normalized.string(), firstgid)) {
                    std::cerr << "failed to load tileset: " << source << std::endl;
                }
            } else if (!load_tileset_info_from_json(ts, firstgid,
                                                    std::filesystem::path(base_path),
                                                    current_map)) {
                std::cerr << "failed to load inline tileset with firstgid "
                          << firstgid << std::endl;
            }
        }
    }
    
    if (map_json.contains("layers")) {
        for (const auto& layer : map_json["layers"]) {
            std::string type = layer.value("type", "");
            std::string name = layer.value("name", "");
            
            if (type == "tilelayer") {
                TileLayer tile_layer;
                tile_layer.name = name;
                tile_layer.width = layer.value("width", 0);
                tile_layer.height = layer.value("height", 0);
                tile_layer.visible = layer.value("visible", true);
                
                if (layer.contains("data")) {
                    for (const auto& tile : layer["data"]) {
                        tile_layer.data.push_back(tile.get<int>());
                    }
                }
                
                current_map.layers.push_back(std::move(tile_layer));
            }
            else if (type == "objectgroup") {
                if (layer.contains("objects")) {
                    for (const auto& obj : layer["objects"]) {
                        if (!obj.value("point", false)) {
                            continue;
                        }

                        const std::string object_name = obj.value("name", "");
                        if (object_name.empty()) {
                            continue;
                        }

                        const bool already_registered =
                            std::any_of(current_map.spawns.begin(),
                                        current_map.spawns.end(),
                                        [&](const SpawnPoint& spawn) {
                                            return spawn.name == object_name &&
                                                   spawn.position.x == obj.value("x", 0.f) &&
                                                   spawn.position.y == obj.value("y", 0.f);
                                        });
                        if (already_registered) {
                            continue;
                        }

                        SpawnPoint spawn;
                        spawn.name = object_name;
                        spawn.position = {
                            obj.value("x", 0.f),
                            obj.value("y", 0.f)
                        };
                        if (obj.contains("properties")) {
                            for (const auto& prop : obj["properties"]) {
                                const std::string prop_name =
                                    prop.value("name", "");
                                const std::string prop_type =
                                    prop.value("type", "");
                                if (prop_name.empty()) {
                                    continue;
                                }
                                if (prop_type == "string") {
                                    spawn.string_properties[prop_name] =
                                        prop.value("value", std::string());
                                } else if (prop_type == "int" ||
                                           prop_type == "float") {
                                    spawn.number_properties[prop_name] =
                                        prop.value("value", 0.f);
                                }
                            }
                        }
                        current_map.spawns.push_back(spawn);
                    }
                }

                const bool is_dialogue_layer = name == "interact";
                if (name == "collisions" || is_dialogue_layer) {
                    if (layer.contains("objects")) {
                        for (const auto& obj : layer["objects"]) {
                            if (obj.value("point", false)) {
                                continue;
                            }

                            CollisionShape shape;
                            shape.name = obj.value("name", "");
                            shape.x = obj.value("x", 0.f);
                            shape.y = obj.value("y", 0.f);
                            shape.width = obj.value("width", 0.f);
                            shape.height = obj.value("height", 0.f);

                            if (obj.contains("ellipse") && obj["ellipse"].get<bool>()) {
                                shape.type = CollisionShape::Type::ELLIPSE;
                            }
                            else if (obj.contains("polygon")) {
                                shape.type = CollisionShape::Type::POLYGON;
                                for (const auto& pt : obj["polygon"]) {
                                    shape.polygon_points.push_back({
                                        pt.value("x", 0.f),
                                        pt.value("y", 0.f)
                                    });
                                }
                            }
                            else {
                                shape.type = CollisionShape::Type::RECT;
                            }

                            if (is_dialogue_layer) {
                                current_map.dialogue_zones.push_back(shape);
                                continue;
                            }

                            if (has_true_bool_property(obj, "isExit")) {
                                current_map.exits.push_back(shape);
                                continue;
                            }

                            const std::string transition_to = get_string_property(obj, "to");
                            if ((shape.name == "prev" || shape.name == "next") && !transition_to.empty()) {
                                current_map.transitions.push_back({shape.name, transition_to, shape});
                                continue;
                            }

                            if (has_suffix(shape.name, "_entrance")) {
                                current_map.entrances.push_back(shape);
                                continue;
                            }

                            current_map.collisions.push_back(shape);
                        }
                    }
                }
                else if (name == "spawns" || name == "spawn") {
                    if (layer.contains("objects")) {
                        for (const auto& obj : layer["objects"]) {
                            const bool is_point = obj.value("point", false);
                            const std::string object_name = obj.value("name", "");
                            const float width = obj.value("width", 0.f);
                            const float height = obj.value("height", 0.f);
                            const bool is_spawn_zone =
                                !is_point && width > 0.f && height > 0.f;

                            if (is_spawn_zone) {
                                SpawnZoneArea zone;
                                zone.name = object_name;
                                zone.position = {
                                    obj.value("x", 0.f),
                                    obj.value("y", 0.f)
                                };
                                zone.size = {width, height};
                                current_map.spawn_zones.push_back(zone);
                            } else if (is_point) {
                                SpawnPoint spawn;
                                spawn.name = object_name;
                                spawn.position = {
                                    obj.value("x", 0.f),
                                    obj.value("y", 0.f)
                                };
                                if (obj.contains("properties")) {
                                    for (const auto& prop : obj["properties"]) {
                                        const std::string prop_name =
                                            prop.value("name", "");
                                        const std::string prop_type =
                                            prop.value("type", "");
                                        if (prop_name.empty()) {
                                            continue;
                                        }
                                        if (prop_type == "string") {
                                            spawn.string_properties[prop_name] =
                                                prop.value("value", std::string());
                                        } else if (prop_type == "int" ||
                                                   prop_type == "float") {
                                            spawn.number_properties[prop_name] =
                                                prop.value("value", 0.f);
                                        }
                                    }
                                }
                                current_map.spawns.push_back(spawn);
                            }
                        }
                    }
                }
                else if (name == "beacon_hitboxes") {
                    if (layer.contains("objects")) {
                        for (const auto& obj : layer["objects"]) {
                            if (obj.value("point", false)) {
                                continue;
                            }

                            CollisionShape shape;
                            shape.name = obj.value("name", "");
                            shape.x = obj.value("x", 0.f);
                            shape.y = obj.value("y", 0.f);
                            shape.width = obj.value("width", 0.f);
                            shape.height = obj.value("height", 0.f);
                            shape.type = CollisionShape::Type::RECT;
                            current_map.beacon_hitboxes.push_back(shape);
                        }
                    }
                }
            }
        }
    }
    
    std::cout << "loaded map: " << current_map.width << "x" << current_map.height 
              << " tiles (" << current_map.tile_width << "x" << current_map.tile_height << "px each), "
              << current_map.layers.size() << " layers, "
              << current_map.tilesets.size() << " tilesets, "
              << current_map.spawn_zones.size() << " spawn zones, "
              << current_map.transitions.size() << " transitions, "
              << current_map.exits.size() << " exits, "
              << current_map.entrances.size() << " entrances" << std::endl;
    
    return true;
}

bool TileMapSystem::load_tileset(const std::string& tsj_path, int firstgid) {
    std::ifstream file(tsj_path);
    if (!file.is_open()) {
        std::cerr << "failed to open tileset file: " << tsj_path << std::endl;
        return false;
    }
    
    json ts_json;
    try {
        file >> ts_json;
    } catch (const std::exception& e) {
        std::cerr << "failed to parse tileset json: " << e.what() << std::endl;
        return false;
    }
    
    return load_tileset_info_from_json(ts_json, firstgid,
                                       std::filesystem::path(tsj_path).parent_path(),
                                       current_map);
}

vec2 TileMapSystem::get_spawn_position(const std::string& name) const {
    for (const auto& spawn : current_map.spawns) {
        if (spawn.name == name) {
            return spawn.position;
        }
    }
    return {0, 0};
}

std::vector<SpawnPoint> TileMapSystem::get_spawns_by_name(const std::string& name) const {
    std::vector<SpawnPoint> result;
    for (const auto& spawn : current_map.spawns) {
        if (spawn.name == name) {
            result.push_back(spawn);
        }
    }
    return result;
}

const TilesetInfo* TileMapSystem::get_tileset_for_gid(int gid) const {
    gid = normalize_gid(gid);
    if (gid == 0) return nullptr;
    
    const TilesetInfo* result = nullptr;
    for (const auto& ts : current_map.tilesets) {
        if (gid >= ts.firstgid) {
            if (!result || ts.firstgid > result->firstgid) {
                result = &ts;
            }
        }
    }
    return result;
}

vec4 TileMapSystem::get_tile_uv(int gid, bool animate) const {
    gid = normalize_gid(gid);
    const TilesetInfo* ts = get_tileset_for_gid(gid);
    if (!ts || ts->columns == 0) {
        return {0, 0, 1, 1};
    }

    int local_id = gid - ts->firstgid;
    auto animation_it = ts->animations.find(local_id);
    if (animate && animation_it != ts->animations.end()) {
        const TilesetInfo::TileAnimation& animation = animation_it->second;
        const int elapsed_ms = (int)(glfwGetTime() * 1000.0);
        int frame_time_ms = elapsed_ms % animation.total_duration_ms;
        for (const TilesetInfo::AnimationFrame& frame : animation.frames) {
            if (frame_time_ms < frame.duration_ms) {
                local_id = frame.tile_id;
                break;
            }
            frame_time_ms -= frame.duration_ms;
        }
    }

    int col = local_id % ts->columns;
    int row = local_id / ts->columns;
    
    float u0 = (float)(col * ts->tile_width) / (float)ts->image_width;
    float v0 = (float)(row * ts->tile_height) / (float)ts->image_height;
    float u1 = (float)((col + 1) * ts->tile_width) / (float)ts->image_width;
    float v1 = (float)((row + 1) * ts->tile_height) / (float)ts->image_height;
    
    return {u0, v0, u1, v1};
}

ivec2 TileMapSystem::world_to_tile(float world_x, float world_y) const {
    int tile_x = (int)(world_x / current_map.tile_width);
    int tile_y = (int)(world_y / current_map.tile_height);
    return {tile_x, tile_y};
}

vec2 TileMapSystem::tile_to_world(int tile_x, int tile_y) const {
    float world_x = tile_x * current_map.tile_width + current_map.tile_width * 0.5f;
    float world_y = tile_y * current_map.tile_height + current_map.tile_height * 0.5f;
    return {world_x, world_y};
}

bool TileMapSystem::in_bounds(int tile_x, int tile_y) const {
    return tile_x >= 0 && tile_x < current_map.width &&
           tile_y >= 0 && tile_y < current_map.height;
}

namespace {
bool point_in_ellipse(float px, float py, float cx, float cy, float half_w, float half_h) {
    if (half_w <= 0.f || half_h <= 0.f) return false;
    float dx = (px - cx) / half_w;
    float dy = (py - cy) / half_h;
    return (dx * dx + dy * dy) <= 1.f;
}

bool point_in_polygon_shape(float px, float py, const CollisionShape& shape) {
    const auto& pts = shape.polygon_points;
    int n = (int)pts.size();
    if (n < 3) return false;
    bool inside = false;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        float xi = shape.x + pts[i].x, yi = shape.y + pts[i].y;
        float xj = shape.x + pts[j].x, yj = shape.y + pts[j].y;
        if (((yi > py) != (yj > py)) && (px < (xj - xi) * (py - yi) / (yj - yi) + xi))
            inside = !inside;
    }
    return inside;
}

bool point_in_collision(const TileMap& map, float world_x, float world_y) {
    for (const auto& shape : map.collisions) {
        if (shape.type == CollisionShape::Type::RECT) {
            if (world_x >= shape.x && world_x <= shape.x + shape.width &&
                world_y >= shape.y && world_y <= shape.y + shape.height) {
                return true;
            }
        } else if (shape.type == CollisionShape::Type::ELLIPSE) {
            float cx = shape.x + shape.width * 0.5f;
            float cy = shape.y + shape.height * 0.5f;
            float hw = shape.width * 0.5f;
            float hh = shape.height * 0.5f;
            if (point_in_ellipse(world_x, world_y, cx, cy, hw, hh))
                return true;
        } else if (shape.type == CollisionShape::Type::POLYGON) {
            if (point_in_polygon_shape(world_x, world_y, shape))
                return true;
        }
    }
    return false;
}
}

bool TileMapSystem::is_tile_walkable(int tile_x, int tile_y) const {
    if (!in_bounds(tile_x, tile_y)) return false;
    vec2 center = tile_to_world(tile_x, tile_y);
    return !point_in_collision(current_map, center.x, center.y);
}

bool TileMapSystem::is_tile_walkable(int tile_x, int tile_y, vec2 half_extents) const {
    if (!in_bounds(tile_x, tile_y)) return false;
    vec2 center = tile_to_world(tile_x, tile_y);
    return !is_collision_overlap(center, half_extents);
}

bool TileMapSystem::is_collision_overlap(vec2 center, vec2 half_extents) const {
    for (const auto& shape : current_map.collisions) {
        if (is_dead_beacon_collision(shape)) {
            continue;
        }
        if (overlaps_shape(center, half_extents, shape)) {
            return true;
        }
    }
    return false;
}

bool TileMapSystem::is_exit_overlap(vec2 center, vec2 half_extents) const {
    for (const auto& exit_shape : current_map.exits) {
        if (overlaps_shape(center, half_extents, exit_shape)) {
            return true;
        }
    }
    return false;
}

bool TileMapSystem::is_on_layer(vec2 world_pos, const std::string& layer_name) const {
    ivec2 tile_pos = world_to_tile(world_pos.x, world_pos.y);
    if (!in_bounds(tile_pos.x, tile_pos.y)) return false;

    for (const auto& layer : current_map.layers) {
        if (layer.name == layer_name) {
            int idx = tile_pos.y * current_map.width + tile_pos.x;
            if (idx >= 0 && idx < (int)layer.data.size()) {
                return layer.data[idx] != 0;
            }
        }
    }
    return false;
}

const CollisionShape* TileMapSystem::get_overlapping_entrance(vec2 center, vec2 half_extents) const {
    for (const auto& entrance_shape : current_map.entrances) {
        if (overlaps_shape(center, half_extents, entrance_shape)) {
            return &entrance_shape;
        }
    }

    return nullptr;
}

const MapTransition* TileMapSystem::get_overlapping_transition(vec2 center, vec2 half_extents) const {
    for (const auto& transition : current_map.transitions) {
        if (overlaps_shape(center, half_extents, transition.shape)) {
            return &transition;
        }
    }

    return nullptr;
}

bool TileMapSystem::has_line_of_sight(vec2 world_from, vec2 world_to, float thickness) const {
    float dist = glm::distance(world_from, world_to);
    if (dist < 0.1f) return true;

    vec2 dir = (world_to - world_from) / dist;
    vec2 perp = { -dir.y, dir.x };
    const float step_size = 8.f;

    vec2 current_pos = world_from;
    float traveled = 0.f;

    while (traveled < dist) {
        // center and sides to avoid corners
        if (point_in_collision(current_map, current_pos.x, current_pos.y) ||
            point_in_collision(current_map, current_pos.x + perp.x * thickness, current_pos.y + perp.y * thickness) ||
            point_in_collision(current_map, current_pos.x - perp.x * thickness, current_pos.y - perp.y * thickness)) {
            return false;
        }
        current_pos += dir * step_size;
        traveled += step_size;
    }
    return !point_in_collision(current_map, world_to.x, world_to.y);
}
