#include "progression_system.hpp"

#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"

#include <algorithm>

namespace {
constexpr float STRENGTH_BONUS_PER_POINT = 0.20f;
constexpr float DEFENSE_BONUS_PER_POINT = 0.15f;
constexpr float SPEED_BONUS_PER_POINT = 0.08f;
constexpr int MAX_HP_BONUS_PER_POINT = 20;
}

void ProgressionSystem::step(Entity player_entity, float elapsed_ms) {
  if (!registry.players.has(player_entity)) {
    return;
  }

  Player& player = registry.players.get(player_entity);
  for (auto it = player.active_effects.begin(); it != player.active_effects.end();) {
    it->remaining_ms = std::max(0.f, it->remaining_ms - elapsed_ms);
    if (it->remaining_ms <= 0.f) {
      it = player.active_effects.erase(it);
    } else {
      ++it;
    }
  }

  player.hp = std::min(player.hp, get_max_hp(player_entity));
}

float ProgressionSystem::get_speed_multiplier(Entity player_entity) const {
  return 1.f + get_stat_bonus(player_entity, PlayerStat::SPEED) *
                    SPEED_BONUS_PER_POINT;
}

float ProgressionSystem::get_damage_multiplier(Entity player_entity) const {
  return 1.f + get_stat_bonus(player_entity, PlayerStat::STRENGTH) *
                    STRENGTH_BONUS_PER_POINT;
}

float ProgressionSystem::get_defense_multiplier(Entity player_entity) const {
  return 1.f + get_stat_bonus(player_entity, PlayerStat::DEFENSE) *
                    DEFENSE_BONUS_PER_POINT;
}

int ProgressionSystem::get_max_hp(Entity player_entity) const {
  return BASE_MAX_HP +
         get_stat_bonus(player_entity, PlayerStat::MAX_HP) *
             MAX_HP_BONUS_PER_POINT;
}

int ProgressionSystem::get_stat_bonus(Entity player_entity,
                                      PlayerStat stat) const {
  if (!registry.players.has(player_entity)) {
    return 0;
  }

  const Player& player = registry.players.get(player_entity);
  switch (stat) {
  case PlayerStat::STRENGTH:
    return player.strength_bonus;
  case PlayerStat::DEFENSE:
    return player.defense_bonus;
  case PlayerStat::SPEED:
    return player.speed_bonus;
  case PlayerStat::MAX_HP:
    return player.max_hp_bonus;
  }

  return 0;
}
