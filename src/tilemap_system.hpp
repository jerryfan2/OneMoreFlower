#pragma once

#include "common.hpp"
#include <string>
#include <vector>
#include <unordered_map>

struct TilesetInfo {
    struct AnimationFrame {
        int tile_id = 0;
        int duration_ms = 0;
    };

    struct TileAnimation {
        std::vector<AnimationFrame> frames;
        int total_duration_ms = 0;
    };

    std::string name;
    std::string image_path;
    int firstgid = 0;
    int tile_width = 16;
    int tile_height = 16;
    int columns = 0;
    int tile_count = 0;
    int image_width = 0;
    int image_height = 0;
    GLuint texture_id = 0;
    std::unordered_map<int, TileAnimation> animations;
};

struct TileLayer {
    std::string name;
    int width = 0;
    int height = 0;
    std::vector<int> data;
    std::unordered_map<int, int> static_gids;
    bool visible = true;
};

struct CollisionShape {
    enum class Type { RECT, ELLIPSE, POLYGON };
    std::string name;
    Type type = Type::RECT;
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;
    std::vector<vec2> polygon_points;
};

struct MapTransition {
    std::string name;
    std::string to_map_id;
    CollisionShape shape;
};

struct SpawnPoint {
    std::string name;
    vec2 position;
    std::unordered_map<std::string, std::string> string_properties;
    std::unordered_map<std::string, float> number_properties;

    std::string string_property(const std::string& key,
                                const std::string& fallback = "") const {
        const auto it = string_properties.find(key);
        return it != string_properties.end() ? it->second : fallback;
    }

    float number_property(const std::string& key, float fallback = 0.f) const {
        const auto it = number_properties.find(key);
        return it != number_properties.end() ? it->second : fallback;
    }
};

struct SpawnZoneArea {
    std::string name;
    vec2 position;
    vec2 size;
};

struct TileMap {
    int width = 0;   // grid width in tiles
    int height = 0;  // grid height in tiles
    int tile_width = 16;
    int tile_height = 16;
    std::vector<TilesetInfo> tilesets;
    std::vector<TileLayer> layers;
    std::vector<CollisionShape> collisions;
    std::vector<CollisionShape> exits;
    std::vector<CollisionShape> entrances;
    std::vector<CollisionShape> dialogue_zones;
    std::vector<MapTransition> transitions;
    std::vector<SpawnPoint> spawns;
    std::vector<SpawnZoneArea> spawn_zones;
    std::vector<CollisionShape> beacon_hitboxes;
};

class TileMapSystem {
public:
    bool load_map(const std::string& tmj_path);
    const TileMap& get_map() const { return current_map; }
    
    vec2 get_spawn_position(const std::string& name) const;
    std::vector<SpawnPoint> get_spawns_by_name(const std::string& name) const;
    const std::vector<SpawnZoneArea>& get_spawn_zones() const { return current_map.spawn_zones; }
    const std::vector<CollisionShape>& get_beacon_hitboxes() const {
        return current_map.beacon_hitboxes;
    }
    
    const TilesetInfo* get_tileset_for_gid(int gid) const;
    vec4 get_tile_uv(int gid, bool animate = true) const;
    
    ivec2 world_to_tile(float world_x, float world_y) const;
    vec2 tile_to_world(int tile_x, int tile_y) const;
    bool in_bounds(int tile_x, int tile_y) const;
    
    bool is_tile_walkable(int tile_x, int tile_y) const;
    bool is_tile_walkable(int tile_x, int tile_y, vec2 half_extents) const;
    bool is_collision_overlap(vec2 center, vec2 half_extents) const;
    bool is_exit_overlap(vec2 center, vec2 half_extents) const;
    bool is_on_layer(vec2 world_pos, const std::string& layer_name) const;
    const CollisionShape* get_overlapping_entrance(vec2 center, vec2 half_extents) const;
    const MapTransition* get_overlapping_transition(vec2 center, vec2 half_extents) const;
    bool has_line_of_sight(vec2 world_from, vec2 world_to, float thickness = 4.f) const;
    
    void clear();
    TileMap& mutable_map() { return current_map; }
    
private:
    TileMap current_map;
    std::string base_path;
    
    bool load_tileset(const std::string& tsj_path, int firstgid);
};

extern TileMapSystem tilemap_system;
