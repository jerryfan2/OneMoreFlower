#pragma once

#include "common.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/tiny_ecs.hpp"

class LootSystem {
public:
  void step(Entity player_entity, float elapsed_ms);
  void collect_nearby_loot(Entity player_entity);
  float get_speed_multiplier(Entity player_entity) const;
  bool has_effect(Entity player_entity, Player::ActiveEffect::Type type) const;
  static bool roll_drop_type(const Enemy &enemy, LootType &out_type);

  static const char *effect_name(Player::ActiveEffect::Type type);

private:
  void apply_loot_effect(Entity player_entity, LootType loot_type);
};
