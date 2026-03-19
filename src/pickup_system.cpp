#include "pickup_system.hpp"

#include "audio_system.hpp"
#include "tilemap_system.hpp"
#include "tinyECS/registry.hpp"

#include <cmath>

namespace {
bool find_flower_tile(const TileMap &map, int &out_layer_idx, int &out_tile_idx,
                      vec2 &out_world_pos) {
  for (int layer_i = 0; layer_i < (int)map.layers.size(); ++layer_i) {
    const TileLayer &layer = map.layers[layer_i];
    if (layer.name != "flower" || layer.data.empty()) {
      continue;
    }

    for (int i = 0; i < (int)layer.data.size(); ++i) {
      if (layer.data[i] == 0) {
        continue;
      }

      const int col = i % layer.width;
      const int row = i / layer.width;
      out_layer_idx = layer_i;
      out_tile_idx = i;
      out_world_pos = {(col + 0.5f) * map.tile_width,
                       (row + 0.5f) * map.tile_height};
      return true;
    }
  }

  out_layer_idx = -1;
  out_tile_idx = -1;
  out_world_pos = {0.f, 0.f};
  return false;
}
}

bool PickupSystem::can_pickup(Entity player) const {
  if (!registry.motions.has(player)) {
    return false;
  }

  vec2 flower_pos = {0.f, 0.f};
  int flower_layer_idx = -1;
  int flower_tile_idx = -1;
  const TileMap &map = tilemap_system.get_map();
  if (!find_flower_tile(map, flower_layer_idx, flower_tile_idx, flower_pos)) {
    return false;
  }

  const vec2 player_pos = registry.motions.get(player).position;
  const vec2 diff = player_pos - flower_pos;
  const float dist = sqrt(dot(diff, diff));
  return dist <= FLOWER_PICKUP_RADIUS;
}

bool PickupSystem::is_flower_picked_up() const {
  int flower_layer_idx = -1;
  int flower_tile_idx = -1;
  vec2 flower_pos = {0.f, 0.f};
  return !find_flower_tile(tilemap_system.get_map(), flower_layer_idx,
                           flower_tile_idx, flower_pos);
}

bool PickupSystem::try_pickup(Entity player) {
  if (!can_pickup(player)) {
    return false;
  }

  const TileMap &map = tilemap_system.get_map();
  int flower_layer_idx = -1;
  int flower_tile_idx = -1;
  vec2 flower_pos = {0.f, 0.f};
  bool has_flower_tile =
      find_flower_tile(map, flower_layer_idx, flower_tile_idx, flower_pos);

  if (has_flower_tile) {
    TileMap &mutable_map = const_cast<TileMap &>(map);
    mutable_map.layers[flower_layer_idx].data[flower_tile_idx] = 0;
  }

  audioSystem.playSound("pickup");
  return true;
}
