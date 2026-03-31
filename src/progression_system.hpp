#pragma once

#include "tinyECS/tiny_ecs.hpp"

class ProgressionSystem {
public:
  enum class PlayerStat { STRENGTH, DEFENSE, SPEED, MAX_HP };

  static constexpr int BASE_MAX_HP = 100;

  void step(Entity player_entity, float elapsed_ms);
  float get_speed_multiplier(Entity player_entity) const;
  float get_damage_multiplier(Entity player_entity) const;
  float get_defense_multiplier(Entity player_entity) const;
  int get_max_hp(Entity player_entity) const;
  float get_scroll_bonus(Entity player_entity, PlayerStat stat) const;

private:
  int get_stat_bonus(Entity player_entity, PlayerStat stat) const;
};
