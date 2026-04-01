#include "progression_system.hpp"

#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"

#include <algorithm>

namespace {
constexpr float STRENGTH_BONUS_PER_POINT = 0.20f;
constexpr float DEFENSE_BONUS_PER_POINT = 0.15f;
constexpr float SPEED_BONUS_PER_POINT = 0.08f;
constexpr int MAX_HP_BONUS_PER_POINT = 20;

constexpr float SCROLL_STRENGTH_BONUS = 0.08f;
constexpr float SCROLL_SPEED_BONUS = 0.06f;
constexpr float SCROLL_DEFENSE_BONUS = 0.15f;
constexpr float SCROLL_MAX_HP_BONUS = 0.25f;

bool has_equipped_accessory(const Player& player, ShopItemType item_type) {
  return std::find(player.rings.begin(), player.rings.end(), item_type) !=
         player.rings.end();
}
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
  if (!registry.players.has(player_entity)) return 1.f;
  const Player& player = registry.players.get(player_entity);
  float multiplier = 1.f + get_stat_bonus(player_entity, PlayerStat::SPEED) *
                    SPEED_BONUS_PER_POINT + get_scroll_bonus(player_entity, PlayerStat::SPEED);

  if (has_equipped_accessory(player, ShopItemType::VITALITY_AMULET)) {
    multiplier -= 0.10f;
  }
  if (has_equipped_accessory(player, ShopItemType::COLOSSUS_AMULET)) {
    multiplier += 0.20f;
  }

  return std::max(0.1f, multiplier);
}

float ProgressionSystem::get_damage_multiplier(Entity player_entity) const {
  if (!registry.players.has(player_entity)) return 1.f;
  const Player& player = registry.players.get(player_entity);
  float multiplier = 1.f + get_stat_bonus(player_entity, PlayerStat::STRENGTH) *
                    STRENGTH_BONUS_PER_POINT + get_scroll_bonus(player_entity, PlayerStat::STRENGTH);

  if (has_equipped_accessory(player, ShopItemType::AGGRESSION_AMULET)) {
    multiplier += 0.25f;
  }
  if (has_equipped_accessory(player, ShopItemType::COLOSSUS_AMULET)) {
    multiplier += 0.20f;
  }

  return multiplier;
}

float ProgressionSystem::get_defense_multiplier(Entity player_entity) const {
  if (!registry.players.has(player_entity)) return 1.f;
  const Player& player = registry.players.get(player_entity);
  float multiplier =
      1.f + get_stat_bonus(player_entity, PlayerStat::DEFENSE) *
                DEFENSE_BONUS_PER_POINT +
      get_scroll_bonus(player_entity, PlayerStat::DEFENSE);

  if (has_equipped_accessory(player, ShopItemType::SOLIDITY_AMULET)) {
    multiplier += 0.30f;
  }
  if (has_equipped_accessory(player, ShopItemType::COLOSSUS_AMULET)) {
    multiplier += 0.20f;
  }

  return multiplier;
}

int ProgressionSystem::get_max_hp(Entity player_entity) const {
  if (!registry.players.has(player_entity)) return BASE_MAX_HP;
  const Player& player = registry.players.get(player_entity);
  int base_with_points = BASE_MAX_HP +
         get_stat_bonus(player_entity, PlayerStat::MAX_HP) *
             MAX_HP_BONUS_PER_POINT;
  float multiplier = 1.f + get_scroll_bonus(player_entity, PlayerStat::MAX_HP);

  if (has_equipped_accessory(player, ShopItemType::GIANT_RING)) {
    multiplier += 0.35f;
  }
  if (has_equipped_accessory(player, ShopItemType::VITALITY_AMULET)) {
    multiplier += 0.50f;
  }
  if (has_equipped_accessory(player, ShopItemType::COLOSSUS_AMULET)) {
    multiplier += 0.20f;
  }

  return (int)(base_with_points * multiplier);
}

float ProgressionSystem::get_scroll_bonus(Entity player_entity, PlayerStat stat) const {
  if (!registry.players.has(player_entity)) {
    return 0.f;
  }

  const Player& player = registry.players.get(player_entity);
  switch (stat) {
  case PlayerStat::STRENGTH:
    return (float)player.scroll_strength_count * SCROLL_STRENGTH_BONUS;
  case PlayerStat::DEFENSE:
    return (float)player.scroll_defense_count * SCROLL_DEFENSE_BONUS;
  case PlayerStat::SPEED:
    return (float)player.scroll_speed_count * SCROLL_SPEED_BONUS;
  case PlayerStat::MAX_HP:
    return (float)player.scroll_max_hp_count * SCROLL_MAX_HP_BONUS;
  }

  return 0.f;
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
