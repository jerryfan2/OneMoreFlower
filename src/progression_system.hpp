#pragma once

#include "common.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/tiny_ecs.hpp"

class ProgressionSystem {
public:
  enum class PlayerStat { STRENGTH, DEFENSE, SPEED, MAX_HP };

  void step(Entity player_entity, float elapsed_ms);
  float get_speed_multiplier(Entity player_entity) const;
  float get_damage_multiplier(Entity player_entity) const;
  float get_defense_multiplier(Entity player_entity) const;
  int get_max_hp(Entity player_entity) const;
  static int get_exp_required_for_next_level(int level);
  static int get_enemy_exp_reward(const Enemy &enemy, int player_level);
  static int get_stat_upgrade_cost(int current_points);
  static int get_max_stat_level();
  static void grant_exp(Entity player_entity, int exp_gained);
  bool try_upgrade_stat(Entity player_entity, PlayerStat stat,
                        std::string &out_error_message);

  static const char *stat_name(PlayerStat stat);
};
