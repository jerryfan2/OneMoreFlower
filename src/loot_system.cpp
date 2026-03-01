#include "loot_system.hpp"

#include "audio_system.hpp"
#include "tinyECS/registry.hpp"

#include <algorithm>
#include <cmath>
#include <random>

namespace {
struct LootEffectConfig {
  Player::ActiveEffect::Type effect_type;
  float duration_ms;
};

constexpr LootEffectConfig STRENGTH_EFFECT_CONFIG = {
    Player::ActiveEffect::Type::STRENGTH, 3000.f};
constexpr LootEffectConfig SPEED_EFFECT_CONFIG = {
    Player::ActiveEffect::Type::SPEED, 4000.f};
constexpr LootEffectConfig HP_REGEN_EFFECT_CONFIG = {
    Player::ActiveEffect::Type::HP_REGEN, 5000.f};

constexpr float SPEED_MULTIPLIER = 1.5f;
constexpr int PLAYER_MAX_HP = 10;
constexpr float LOOT_PICKUP_RADIUS = 14.f;

const LootEffectConfig &get_effect_config(LootType loot_type) {
  switch (loot_type) {
  case LootType::STRENGTH:
    return STRENGTH_EFFECT_CONFIG;
  case LootType::SPEED:
    return SPEED_EFFECT_CONFIG;
  case LootType::HP_REGEN:
    return HP_REGEN_EFFECT_CONFIG;
  default:
    return STRENGTH_EFFECT_CONFIG;
  }
}
} // namespace

void LootSystem::step(Entity player_entity, float elapsed_ms) {
  if (!registry.players.has(player_entity)) {
    return;
  }

  Player &player = registry.players.get(player_entity);
  if (player.active_effects.empty()) {
    return;
  }

  for (auto &effect : player.active_effects) {
    effect.remaining_ms -= elapsed_ms;
    if (effect.type == Player::ActiveEffect::Type::HP_REGEN) {
      effect.tick_ms += elapsed_ms;
      while (effect.tick_ms >= 1000.f) {
        effect.tick_ms -= 1000.f;
        if (player.hp > 0 && player.hp < PLAYER_MAX_HP) {
          player.hp += 1;
        }
      }
    }
  }

  player.active_effects.erase(
      std::remove_if(player.active_effects.begin(), player.active_effects.end(),
                     [](const Player::ActiveEffect &effect) {
                       return effect.remaining_ms <= 0.f;
                     }),
      player.active_effects.end());
}

void LootSystem::collect_nearby_loot(Entity player_entity) {
  if (!registry.players.has(player_entity) || !registry.motions.has(player_entity)) {
    return;
  }

  const vec2 player_pos = registry.motions.get(player_entity).position;
  std::vector<Entity> to_collect;
  to_collect.reserve(registry.lootDrops.entities.size());

  for (Entity loot_entity : registry.lootDrops.entities) {
    if (!registry.motions.has(loot_entity)) {
      continue;
    }
    const vec2 loot_pos = registry.motions.get(loot_entity).position;
    const vec2 d = player_pos - loot_pos;
    if (glm::length(d) <= LOOT_PICKUP_RADIUS) {
      to_collect.push_back(loot_entity);
    }
  }

  for (Entity loot_entity : to_collect) {
    if (!registry.lootDrops.has(loot_entity)) {
      continue;
    }
    apply_loot_effect(player_entity, registry.lootDrops.get(loot_entity).type);
    audioSystem.playSound("pickingup");
    registry.remove_all_components_of(loot_entity);
  }
}

float LootSystem::get_speed_multiplier(Entity player_entity) const {
  if (!registry.players.has(player_entity)) {
    return 1.f;
  }

  const Player &player = registry.players.get(player_entity);
  for (const auto &effect : player.active_effects) {
    if (effect.type == Player::ActiveEffect::Type::SPEED &&
        effect.remaining_ms > 0.f) {
      return SPEED_MULTIPLIER;
    }
  }
  return 1.f;
}

bool LootSystem::has_effect(Entity player_entity, Player::ActiveEffect::Type type) const {
  if (!registry.players.has(player_entity)) {
    return false;
  }

  const Player &player = registry.players.get(player_entity);
  for (const auto &effect : player.active_effects) {
    if (effect.type == type && effect.remaining_ms > 0.f) {
      return true;
    }
  }
  return false;
}

bool LootSystem::roll_drop_type(const Enemy &enemy, LootType &out_type) {
  if (enemy.drop_table.empty()) {
    return false;
  }

  static std::default_random_engine rng(std::random_device{}());
  static std::uniform_real_distribution<float> chance_dist(0.f, 1.f);

  std::vector<LootType> passed_rolls;
  passed_rolls.reserve(enemy.drop_table.size());
  for (const EnemyDropEntry &entry : enemy.drop_table) {
    if (chance_dist(rng) <= entry.chance) {
      passed_rolls.push_back(entry.type);
    }
  }

  if (passed_rolls.empty()) {
    return false;
  }

  std::uniform_int_distribution<size_t> pick(0, passed_rolls.size() - 1);
  out_type = passed_rolls[pick(rng)];
  return true;
}

const char *LootSystem::effect_name(Player::ActiveEffect::Type type) {
  switch (type) {
  case Player::ActiveEffect::Type::STRENGTH:
    return "Strength";
  case Player::ActiveEffect::Type::SPEED:
    return "Speed";
  case Player::ActiveEffect::Type::HP_REGEN:
    return "HP Regen";
  default:
    return "Effect";
  }
}

void LootSystem::apply_loot_effect(Entity player_entity, LootType loot_type) {
  if (!registry.players.has(player_entity)) {
    return;
  }

  Player &player = registry.players.get(player_entity);
  const LootEffectConfig &effect_config = get_effect_config(loot_type);

  for (auto &effect : player.active_effects) {
    if (effect.type == effect_config.effect_type) {
      effect.remaining_ms =
          std::max(effect.remaining_ms, effect_config.duration_ms);
      effect.tick_ms = 0.f;
      return;
    }
  }

  player.active_effects.push_back(
      {effect_config.effect_type, effect_config.duration_ms, 0.f});
}
