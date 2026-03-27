#include "progression_system.hpp"

#include "tinyECS/registry.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr float DAMAGE_PER_STRENGTH_POINT = 0.05f;
constexpr float DAMAGE_PER_LEVEL = 0.05f;
constexpr float SPEED_PER_SPEED_POINT = 0.025f;
constexpr float DEFENSE_PER_POINT = 0.04f;
constexpr float MAX_HP_PER_POINT = 0.08f;
constexpr float MAX_HP_PER_LEVEL = 0.12f;
constexpr int BASE_PLAYER_MAX_HP = 100;
constexpr int MAX_PLAYER_LEVEL = 15;
constexpr int MAX_STAT_LEVEL = 15;
constexpr int POINTS_PER_LEVEL = 3;
constexpr int FIRST_LEVEL_EXP_REQUIREMENT = 13;

int &stat_points_ref(Player &player, ProgressionSystem::PlayerStat stat) {
  switch (stat) {
  case ProgressionSystem::PlayerStat::STRENGTH:
    return player.strength_points;
  case ProgressionSystem::PlayerStat::DEFENSE:
    return player.defense_points;
  case ProgressionSystem::PlayerStat::SPEED:
    return player.speed_points;
  case ProgressionSystem::PlayerStat::MAX_HP:
    return player.max_hp_points;
  default:
    return player.strength_points;
  }
}

int stat_upgrade_cost_for_target_level(int target_level) {
  if (target_level <= 3)
    return 1;
  if (target_level <= 6)
    return 2;
  if (target_level <= 9)
    return 3;
  if (target_level <= 12)
    return 4;
  if (target_level <= 14)
    return 5;
  return 6;
}

float enemy_level_difference_multiplier(int enemy_level, int player_level) {
  const int level_diff = enemy_level - player_level;
  if (level_diff >= 3)
    return 1.25f;
  if (level_diff >= 1)
    return 1.10f;
  if (level_diff == 0)
    return 1.00f;
  if (level_diff >= -2)
    return 0.85f;
  return 0.60f;
}
} // namespace

void ProgressionSystem::step(Entity player_entity, float elapsed_ms) {
  (void)elapsed_ms;
  if (!registry.players.has(player_entity)) {
    return;
  }

  Player &player = registry.players.get(player_entity);
  player.hp = std::min(player.hp, get_max_hp(player_entity));
}

float ProgressionSystem::get_speed_multiplier(Entity player_entity) const {
  if (!registry.players.has(player_entity)) {
    return 1.f;
  }

  const Player &player = registry.players.get(player_entity);
  float multiplier = 1.f + SPEED_PER_SPEED_POINT * player.speed_points;
  if (registry.blizzardSlows.has(player_entity)) {
    const BlizzardSlow& slow = registry.blizzardSlows.get(player_entity);
    if (slow.remaining_ms > 0.f) {
      multiplier *= slow.speed_multiplier;
    }
  }
  return multiplier;
}

float ProgressionSystem::get_damage_multiplier(Entity player_entity) const {
  if (!registry.players.has(player_entity)) {
    return 1.f;
  }

  const Player &player = registry.players.get(player_entity);
  const float level_bonus = std::max(0, player.level - 1) * DAMAGE_PER_LEVEL;
  return 1.f + level_bonus + DAMAGE_PER_STRENGTH_POINT * player.strength_points;
}

float ProgressionSystem::get_defense_multiplier(Entity player_entity) const {
  if (!registry.players.has(player_entity)) {
    return 1.f;
  }

  const Player &player = registry.players.get(player_entity);
  const float reduction = std::min(0.45f, DEFENSE_PER_POINT * player.defense_points);
  return 1.f - reduction;
}

int ProgressionSystem::get_max_hp(Entity player_entity) const {
  if (!registry.players.has(player_entity)) {
    return BASE_PLAYER_MAX_HP;
  }

  const Player &player = registry.players.get(player_entity);
  const float level_bonus = std::max(0, player.level - 1) * MAX_HP_PER_LEVEL;
  const float multiplier = 1.f + level_bonus + MAX_HP_PER_POINT * player.max_hp_points;
  return std::max(BASE_PLAYER_MAX_HP,
                  (int)std::round((float)BASE_PLAYER_MAX_HP * multiplier));
}

int ProgressionSystem::get_exp_required_for_next_level(int level) {
  static const int XP_TABLE[] = {
      0,   // unused for level 0
      FIRST_LEVEL_EXP_REQUIREMENT,  // 1->2
      70,  // 2->3
      115, // 3->4
      185, // 4->5
      295, // 5->6
      465, // 6->7
      550, // 7->8
      660, // 8->9
      720, // 9->10
      850, // 10->11
      1000, // 11->12
      5940, // 12->13
      8950, // 13->14
      13450 // 14->15
  };

  if (level >= MAX_PLAYER_LEVEL) {
    return 0;
  }
  if (level >= 1 && level < MAX_PLAYER_LEVEL) {
    return XP_TABLE[level];
  }

  return 50 + level * level * 3;
}

int ProgressionSystem::get_enemy_exp_reward(const Enemy &enemy, int player_level) {
  const float level_multiplier =
      enemy_level_difference_multiplier(enemy.level, std::max(1, player_level));
  const float boss_multiplier = enemy.is_boss ? 4.f : 1.f;
  const float multiplier = level_multiplier * boss_multiplier;
  return std::max(1, (int)std::round(enemy.base_exp * multiplier));
}

int ProgressionSystem::get_stat_upgrade_cost(int current_points) {
  return stat_upgrade_cost_for_target_level(current_points + 1);
}

int ProgressionSystem::get_max_stat_level() { return MAX_STAT_LEVEL; }

void ProgressionSystem::grant_exp(Entity player_entity, int exp_gained) {
  if (!registry.players.has(player_entity) || exp_gained <= 0) {
    return;
  }

  ProgressionSystem progression_system;
  Player &player = registry.players.get(player_entity);
  if (player.level >= MAX_PLAYER_LEVEL) {
    player.exp = 0;
    return;
  }

  player.exp += exp_gained;

  while (player.level < MAX_PLAYER_LEVEL &&
         player.exp >= get_exp_required_for_next_level(player.level)) {
    const int required = get_exp_required_for_next_level(player.level);
    player.exp -= required;
    const int next_level = player.level + 1;
    player.level = next_level;
    player.unspent_points += (next_level == 2) ? 1 : POINTS_PER_LEVEL;
    player.hp = progression_system.get_max_hp(player_entity);
  }

  if (player.level >= MAX_PLAYER_LEVEL) {
    player.level = MAX_PLAYER_LEVEL;
    player.exp = 0;
  }
}

bool ProgressionSystem::try_upgrade_stat(Entity player_entity, PlayerStat stat,
                                  std::string &out_error_message) {
  if (!registry.players.has(player_entity)) {
    out_error_message = "Player not found";
    return false;
  }

  Player &player = registry.players.get(player_entity);
  if (player.unspent_points <= 0) {
    out_error_message = "No stat points available";
    return false;
  }

  int &stat_points = stat_points_ref(player, stat);
  if (stat_points >= MAX_STAT_LEVEL) {
    out_error_message = "Stat already at max level";
    return false;
  }

  const int next_level = stat_points + 1;
  const int point_cost = stat_upgrade_cost_for_target_level(next_level);
  if (player.unspent_points < point_cost) {
    out_error_message = "Not enough points";
    return false;
  }

  player.unspent_points -= point_cost;
  int old_max_hp = get_max_hp(player_entity);
  stat_points += 1;

  if (stat == PlayerStat::MAX_HP) {
    int new_max_hp = get_max_hp(player_entity);
    if (new_max_hp > old_max_hp) {
      player.hp += (new_max_hp - old_max_hp);
      player.hp = std::min(player.hp, new_max_hp);
    }
  }

  out_error_message.clear();
  return true;
}

const char *ProgressionSystem::stat_name(PlayerStat stat) {
  switch (stat) {
  case PlayerStat::STRENGTH:
    return "Strength";
  case PlayerStat::DEFENSE:
    return "Defense";
  case PlayerStat::SPEED:
    return "Speed";
  case PlayerStat::MAX_HP:
    return "Max HP";
  default:
    return "Stat";
  }
}
