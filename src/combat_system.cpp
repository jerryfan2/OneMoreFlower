#include "combat_system.hpp"
#include "ai_system.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include "audio_system.hpp"
#include "particle_system.hpp"
#include "progression_system.hpp"
#include "world_init.hpp"
#include "world_system.hpp"
#include "render_system.hpp"
#include "tilemap_system.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
constexpr vec2 PROJECTILE_SHADOW_OFFSET = {0.f, 4.f};
constexpr float BOOMERANG_CATCH_RADIUS = 14.f;
constexpr float SHIELD_BLOCK_RADIUS = 13.f;
constexpr float SHIELD_BLOCK_FRONT_DOT = 0.05f;
constexpr float SHIELD_BLOCK_FORWARD_REACH = 20.f;
constexpr float SHIELD_BLOCK_HALF_WIDTH = 12.f;
constexpr float SHIELD_BLOCK_CLOSE_RADIUS = 16.f;
constexpr float SHIELD_BLOCK_REAR_GRACE = 4.f;
constexpr float SHIELD_BLOCK_PROJECTILE_RADIUS = 5.f;
constexpr float SHIELD_BLOCK_LUNGE_KNOCKBACK = 220.f;
constexpr float SHIELD_BLOCK_LUNGE_KNOCKBACK_DURATION_MS = 240.f;
constexpr float SHIELD_BLOCK_LUNGE_STUN_MS = 2000.f;

bool uses_phased_melee_attack(EnemyType etype) {
    return etype == EnemyType::BOAR || etype == EnemyType::MAMA_BOAR ||
           etype == EnemyType::PLANT1 || etype == EnemyType::PLANT2 ||
           etype == EnemyType::PLANT3 || etype == EnemyType::ORC1 ||
           etype == EnemyType::ORC2 || etype == EnemyType::ORC3 ||
           etype == EnemyType::TREEENT1 || etype == EnemyType::TREEENT2 ||
           etype == EnemyType::TREEENT3 ||
           etype == EnemyType::DEMON1 || etype == EnemyType::DEMON2 ||
           etype == EnemyType::DEMON3 || etype == EnemyType::DEMON_BOSS ||
           etype == EnemyType::GHOST1 || etype == EnemyType::GHOST2 ||
           etype == EnemyType::GHOST3 ||
           etype == EnemyType::GOLEM1 || etype == EnemyType::GOLEM2 ||
           etype == EnemyType::GOLEM3 || etype == EnemyType::SNOW_GOLEM ||
           etype == EnemyType::BEHOLDER1 || etype == EnemyType::BEHOLDER2 ||
           etype == EnemyType::BEHOLDER3 ||
           etype == EnemyType::SLIME1 || etype == EnemyType::SLIME2 ||
           etype == EnemyType::SLIME3;
}

bool uses_pig_death_sound(EnemyType etype) {
    return etype == EnemyType::BOAR || etype == EnemyType::MAMA_BOAR;
}

bool uses_charge_through_attack(EnemyType etype) {
    return etype == EnemyType::BOAR || etype == EnemyType::MAMA_BOAR;
}

bool enemy_has_boar_attack_armor(Entity enemy_entity) {
    if (!registry.enemies.has(enemy_entity) ||
        !uses_charge_through_attack(registry.enemies.get(enemy_entity).etype)) {
        return false;
    }

    if (registry.closeRangeAttacks.has(enemy_entity)) {
        const CloseRangeAttack& attack = registry.closeRangeAttacks.get(enemy_entity);
        if (attack.phase != CloseRangeAttackPhase::NONE) {
            return true;
        }
    }

    if (registry.specialAbilities.has(enemy_entity) &&
        registry.chargeAbilities.has(enemy_entity)) {
        const SpecialAbility& ability = registry.specialAbilities.get(enemy_entity);
        if (ability.current_type == AbilityType::CHARGE &&
            ability.current_phase != AbilityPhase::READY) {
            return true;
        }
    }

    return false;
}

const std::vector<WeaponEnchantmentType>& equipped_melee_enchantments(
    const Player& player) {
    for (const OwnedMeleeWeapon& owned : player.owned_melee_weapons) {
        if (owned.type == player.melee) {
            return owned.enchantments;
        }
    }

    static const std::vector<WeaponEnchantmentType> empty;
    return empty;
}

const std::vector<WeaponEnchantmentType>& equipped_projectile_enchantments(
    const Player& player) {
    for (const OwnedProjectileWeapon& owned : player.owned_projectile_weapons) {
        if (owned.type == player.projectile) {
            return owned.enchantments;
        }
    }

    static const std::vector<WeaponEnchantmentType> empty;
    return empty;
}

std::vector<WeaponEnchantmentType> effective_enchantments(
    const std::vector<WeaponEnchantmentType>& enchantments,
    WeaponEnchantmentType fallback) {
    if (!enchantments.empty()) {
        return enchantments;
    }
    if (fallback != WeaponEnchantmentType::NONE) {
        return {fallback};
    }
    return {};
}

WeaponEnchantmentStats combine_enchantment_stats(
    const std::vector<WeaponEnchantmentType>& enchantments) {
    WeaponEnchantmentStats combined;
    combined.slow_speed_multiplier = 1.f;
    combined.knockback_multiplier = 1.f;

    for (WeaponEnchantmentType enchantment : enchantments) {
        const WeaponEnchantmentStats stats =
            get_weapon_enchantment_stats(enchantment);
        combined.dot_total_damage_ratio += stats.dot_total_damage_ratio;
        combined.effect_duration_ms =
            std::max(combined.effect_duration_ms, stats.effect_duration_ms);
        combined.tick_count = std::max(combined.tick_count, stats.tick_count);
        combined.slow_speed_multiplier =
            std::min(combined.slow_speed_multiplier, stats.slow_speed_multiplier);
        combined.knockback_multiplier *= stats.knockback_multiplier;
        combined.lifesteal_ratio += stats.lifesteal_ratio;
    }

    return combined;
}

bool enemy_is_in_stun_window(Entity enemy_entity) {
    if (!registry.knockbacks.has(enemy_entity)) {
        return false;
    }

    const Knockback& kb = registry.knockbacks.get(enemy_entity);
    return kb.duration_ms <= 0.f && kb.stun_duration_ms > 0.f;
}

bool projectile_already_hit_enemy(const Projectile& projectile, Entity enemy_entity) {
    const std::vector<unsigned int>& hit_list =
        projectile.is_returning ? projectile.enemies_hit_return
                                : projectile.enemies_hit_outbound;
    const unsigned int enemy_id = enemy_entity.id();
    return std::find(hit_list.begin(), hit_list.end(), enemy_id) != hit_list.end();
}

void mark_projectile_hit_enemy(Projectile& projectile, Entity enemy_entity) {
    std::vector<unsigned int>& hit_list =
        projectile.is_returning ? projectile.enemies_hit_return
                                : projectile.enemies_hit_outbound;
    hit_list.push_back(enemy_entity.id());
}

void remove_active_boomerang(Player& player, Entity projectile_entity) {
    player.active_boomerangs.erase(
        std::remove(player.active_boomerangs.begin(),
                    player.active_boomerangs.end(),
                    projectile_entity),
        player.active_boomerangs.end());
}

void apply_enemy_animation(Entity entity, EnemyAnimationState state, int row) {
    if (!registry.enemies.has(entity) || !registry.spriteSheets.has(entity) ||
        !registry.renderRequests.has(entity)) {
        return;
    }

    EnemyAnimationConfig cfg =
        get_enemy_animation_config(registry.enemies.get(entity).etype, state);
    if (!cfg.available) return;

    SpriteSheet& ss = registry.spriteSheets.get(entity);
    registry.renderRequests.get(entity).used_texture = cfg.texture;
    ss.total_rows = cfg.total_rows;
    ss.total_cols = cfg.total_cols;
    ss.frame_count = cfg.frame_count;
    ss.frame_time_ms = cfg.frame_time_ms;
    ss.loop = cfg.loop;
    ss.is_finished = false;
    ss.col = cfg.start_col;
    ss.elapsed_time_ms = 0.f;
    ss.row = row;
}

int consume_dot_tick_damage(int damage_per_tick, int& ticks_remaining) {
    if (ticks_remaining <= 0 || damage_per_tick <= 0) {
        return 0;
    }

    ticks_remaining -= 1;
    return damage_per_tick;
}

void apply_burn_to_enemy(Entity enemy_entity, int hit_damage) {
    const WeaponEnchantmentStats enchantment_stats =
        get_weapon_enchantment_stats(WeaponEnchantmentType::FLAME);
    const int damage_per_tick = std::max(
        1, (int)std::round(hit_damage * enchantment_stats.dot_total_damage_ratio));
    const int tick_count = std::max(1, enchantment_stats.tick_count);
    if (!registry.burns.has(enemy_entity)) {
        Burn& burn = registry.burns.emplace(enemy_entity);
        burn.total_duration_ms = enchantment_stats.effect_duration_ms;
        burn.remaining_duration_ms = enchantment_stats.effect_duration_ms;
        burn.damage_interval_ms = enchantment_stats.effect_duration_ms / tick_count;
        burn.next_damage_timer_ms = burn.damage_interval_ms;
        burn.damage_per_tick = damage_per_tick;
        burn.total_damage_remaining = damage_per_tick * tick_count;
        burn.ticks_remaining = tick_count;
        return;
    }

    Burn& burn = registry.burns.get(enemy_entity);
    burn.total_duration_ms = enchantment_stats.effect_duration_ms;
    burn.remaining_duration_ms = enchantment_stats.effect_duration_ms;
    burn.damage_interval_ms = enchantment_stats.effect_duration_ms / tick_count;
    burn.next_damage_timer_ms = burn.damage_interval_ms;
    burn.damage_per_tick = damage_per_tick;
    burn.total_damage_remaining = damage_per_tick * tick_count;
    burn.ticks_remaining = tick_count;
}

void apply_burn_to_player(Entity player_entity, int hit_damage) {
    const WeaponEnchantmentStats enchantment_stats =
        get_weapon_enchantment_stats(WeaponEnchantmentType::FLAME);
    const int damage_per_tick = std::max(
        1, (int)std::round(hit_damage * enchantment_stats.dot_total_damage_ratio));
    const int tick_count = std::max(1, enchantment_stats.tick_count);
    if (!registry.burns.has(player_entity)) {
        Burn& burn = registry.burns.emplace(player_entity);
        burn.total_duration_ms = enchantment_stats.effect_duration_ms;
        burn.remaining_duration_ms = enchantment_stats.effect_duration_ms;
        burn.damage_interval_ms = enchantment_stats.effect_duration_ms / tick_count;
        burn.next_damage_timer_ms = burn.damage_interval_ms;
        burn.damage_per_tick = damage_per_tick;
        burn.total_damage_remaining = damage_per_tick * tick_count;
        burn.ticks_remaining = tick_count;
        return;
    }

    Burn& burn = registry.burns.get(player_entity);
    burn.total_duration_ms = enchantment_stats.effect_duration_ms;
    burn.remaining_duration_ms = enchantment_stats.effect_duration_ms;
    burn.damage_interval_ms = enchantment_stats.effect_duration_ms / tick_count;
    burn.next_damage_timer_ms = burn.damage_interval_ms;
    burn.damage_per_tick = damage_per_tick;
    burn.total_damage_remaining = damage_per_tick * tick_count;
    burn.ticks_remaining = tick_count;
}

void apply_poison_to_enemy(Entity enemy_entity, int hit_damage) {
    const WeaponEnchantmentStats enchantment_stats =
        get_weapon_enchantment_stats(WeaponEnchantmentType::POISON);
    const int damage_per_tick = std::max(
        1, (int)std::round(hit_damage * enchantment_stats.dot_total_damage_ratio));
    const int tick_count = std::max(1, enchantment_stats.tick_count);
    if (!registry.poisons.has(enemy_entity)) {
        Poison& poison = registry.poisons.emplace(enemy_entity);
        poison.total_duration_ms = enchantment_stats.effect_duration_ms;
        poison.remaining_duration_ms = enchantment_stats.effect_duration_ms;
        poison.damage_interval_ms = enchantment_stats.effect_duration_ms / tick_count;
        poison.next_damage_timer_ms = poison.damage_interval_ms;
        poison.damage_per_tick = damage_per_tick;
        poison.total_damage_remaining = damage_per_tick * tick_count;
        poison.ticks_remaining = tick_count;
        poison.stack_count = 1;
        return;
    }

    Poison& poison = registry.poisons.get(enemy_entity);
    poison.total_duration_ms = enchantment_stats.effect_duration_ms;
    poison.remaining_duration_ms = enchantment_stats.effect_duration_ms;
    poison.damage_interval_ms = enchantment_stats.effect_duration_ms / tick_count;
    poison.next_damage_timer_ms = poison.damage_interval_ms;
    if (poison.stack_count < poison.max_stacks) {
        poison.stack_count += 1;
    }
    poison.damage_per_tick = damage_per_tick * poison.stack_count;
    poison.total_damage_remaining = poison.damage_per_tick * tick_count;
    poison.ticks_remaining = tick_count;
}

void apply_poison_to_player(Entity player_entity, int hit_damage) {
    const float duration_ms = 4000.f;
    const int tick_count = 4;
    const int damage_per_tick = std::max(1, (int)std::round(hit_damage * 0.18f));
    if (!registry.burns.has(player_entity)) {
        Burn& burn = registry.burns.emplace(player_entity);
        burn.total_duration_ms = duration_ms;
        burn.remaining_duration_ms = duration_ms;
        burn.damage_interval_ms = duration_ms / tick_count;
        burn.next_damage_timer_ms = burn.damage_interval_ms;
        burn.damage_per_tick = damage_per_tick;
        burn.total_damage_remaining = damage_per_tick * tick_count;
        burn.ticks_remaining = tick_count;
        return;
    }
    Burn& burn = registry.burns.get(player_entity);
    burn.total_duration_ms = duration_ms;
    burn.remaining_duration_ms = duration_ms;
    burn.damage_interval_ms = duration_ms / tick_count;
    burn.next_damage_timer_ms = burn.damage_interval_ms;
    burn.damage_per_tick = damage_per_tick;
    burn.total_damage_remaining = damage_per_tick * tick_count;
    burn.ticks_remaining = tick_count;
}

void apply_frost_to_enemy(Entity enemy_entity) {
    constexpr vec3 FROST_TINT = {0.25f, 0.55f, 1.f};
    const WeaponEnchantmentStats enchantment_stats =
        get_weapon_enchantment_stats(WeaponEnchantmentType::FROST);
    if (!registry.frostSlows.has(enemy_entity)) {
        FrostSlow& slow = registry.frostSlows.emplace(enemy_entity);
        slow.remaining_ms = enchantment_stats.effect_duration_ms;
        slow.speed_multiplier = enchantment_stats.slow_speed_multiplier;
        if (registry.enemies.has(enemy_entity)) {
            slow.normal_color = registry.enemies.get(enemy_entity).color;
            registry.enemies.get(enemy_entity).color = FROST_TINT;
        }
    } else {
        FrostSlow& slow = registry.frostSlows.get(enemy_entity);
        slow.remaining_ms = enchantment_stats.effect_duration_ms;
        slow.speed_multiplier = enchantment_stats.slow_speed_multiplier;
        if (registry.enemies.has(enemy_entity)) {
            registry.enemies.get(enemy_entity).color = FROST_TINT;
        }
    }

    if (registry.colors.has(enemy_entity)) {
        registry.colors.get(enemy_entity) = FROST_TINT;
    }
}

void apply_enchantments_to_enemy(
    Entity enemy_entity,
    const std::vector<WeaponEnchantmentType>& enchantments,
    int applied_damage) {
    for (WeaponEnchantmentType enchantment : enchantments) {
        switch (enchantment) {
        case WeaponEnchantmentType::FLAME:
            apply_burn_to_enemy(enemy_entity, applied_damage);
            break;
        case WeaponEnchantmentType::FROST:
            apply_frost_to_enemy(enemy_entity);
            break;
        case WeaponEnchantmentType::POISON:
            apply_poison_to_enemy(enemy_entity, applied_damage);
            break;
        default:
            break;
        }
    }
}

void apply_lifesteal_to_player(Entity player_entity, int applied_damage) {
    if (!registry.players.has(player_entity)) {
        return;
    }

    const ProgressionSystem progression_system;
    Player& player = registry.players.get(player_entity);
    const int max_hp = progression_system.get_max_hp(player_entity);
    const WeaponEnchantmentStats enchantment_stats =
        get_weapon_enchantment_stats(WeaponEnchantmentType::BLOOD);
    const int heal_amount = std::max(
        1, (int)std::floor(applied_damage * enchantment_stats.lifesteal_ratio));
    player.hp = std::min(max_hp, player.hp + heal_amount);
}

void apply_vampirism_ring_to_player(Entity player_entity, int applied_damage) {
    if (!registry.players.has(player_entity)) {
        return;
    }

    const Player& player = registry.players.get(player_entity);
    const int vampirism_count = (int)std::count(
        player.rings.begin(), player.rings.end(), ShopItemType::VAMPIRISM_RING);
    if (vampirism_count <= 0) {
        return;
    }

    const ProgressionSystem progression_system;
    const int max_hp = progression_system.get_max_hp(player_entity);
    const int heal_amount = std::max(
        1, (int)std::floor(applied_damage * 0.08f * vampirism_count));
    registry.players.get(player_entity).hp = std::min(
        max_hp, registry.players.get(player_entity).hp + heal_amount);
}

void apply_damage_over_time_tint(Entity enemy_entity, vec3 tint_color) {
    if (!registry.enemies.has(enemy_entity) || !registry.colors.has(enemy_entity)) {
        return;
    }

    registry.colors.get(enemy_entity) = tint_color;
    if (!registry.hitFlashes.has(enemy_entity)) {
        registry.hitFlashes.emplace(enemy_entity).duration_ms = 120.f;
        return;
    }

    registry.hitFlashes.get(enemy_entity).duration_ms =
        std::max(registry.hitFlashes.get(enemy_entity).duration_ms, 120.f);
}

void handle_enemy_defeat(Entity enemy_entity, Entity player_entity, bool from_bow,
                         float kill_distance_px, const vec2& death_velocity,
                         WorldSystem* world_system) {
    if (!registry.enemies.has(enemy_entity) || !registry.motions.has(enemy_entity)) {
        return;
    }

    Enemy& edata = registry.enemies.get(enemy_entity);
    edata.current_hp = 0;

    if (edata.etype == EnemyType::HEALING_BEACON) {
        if (registry.enemySpawnOrigins.has(enemy_entity)) {
            const std::string& beacon_name =
                registry.enemySpawnOrigins.get(enemy_entity).source_name;
            TileMap& map = tilemap_system.mutable_map();
            map.collisions.erase(
                std::remove_if(map.collisions.begin(), map.collisions.end(),
                               [&](const CollisionShape& shape) {
                                   return shape.name == beacon_name;
                               }),
                map.collisions.end());
        }
        if (registry.colors.has(enemy_entity)) {
            registry.colors.get(enemy_entity) = {1.f, 1.f, 1.f};
        }
        if (!registry.hitFlashes.has(enemy_entity)) {
            registry.hitFlashes.emplace(enemy_entity).duration_ms = 180.f;
        } else {
            registry.hitFlashes.get(enemy_entity).duration_ms = 180.f;
        }
        if (registry.aiStates.has(enemy_entity)) {
            registry.aiStates.remove(enemy_entity);
        }
        if (registry.knockbacks.has(enemy_entity)) {
            registry.knockbacks.remove(enemy_entity);
        }
        registry.motions.get(enemy_entity).velocity = {0.f, 0.f};
        return;
    }

    const bool uses_custom_boss_death =
        edata.is_boss && world_system != nullptr &&
        world_system->should_use_custom_boss_death(edata.etype);

    if (uses_pig_death_sound(edata.etype) &&
        !(edata.etype == EnemyType::MAMA_BOAR && uses_custom_boss_death)) {
        audioSystem.playSound("pigdeath");
    }

    if (world_system) {
        world_system->on_enemy_killed(edata.etype, from_bow, kill_distance_px,
                                      edata.is_boss);
    }

    if (uses_custom_boss_death) {
        if (registry.colors.has(enemy_entity)) {
            registry.colors.get(enemy_entity) = {1.f, 0.2f, 0.2f};
        }
        if (registry.aiStates.has(enemy_entity)) {
            registry.aiStates.remove(enemy_entity);
        }
        registry.motions.get(enemy_entity).velocity = {0.f, 0.f};
        if (registry.deathTimers.has(enemy_entity)) {
            registry.deathTimers.get(enemy_entity).counter_ms = 7000.f;
        } else {
            registry.deathTimers.emplace(enemy_entity).counter_ms = 7000.f;
        }
        return;
    }

    if (registry.colors.has(enemy_entity)) {
        registry.colors.get(enemy_entity) = {1.f, 0.2f, 0.2f};
    }
    if (registry.spriteSheets.has(enemy_entity)) {
        apply_enemy_animation(enemy_entity, EnemyAnimationState::DEATH,
                              edata.facing_row);
    }

    registry.motions.get(enemy_entity).velocity = death_velocity;
    if (registry.aiStates.has(enemy_entity)) {
        registry.aiStates.remove(enemy_entity);
    }
    if (registry.deathTimers.has(enemy_entity)) {
        registry.deathTimers.get(enemy_entity).counter_ms = 800.f;
    } else {
        registry.deathTimers.emplace(enemy_entity).counter_ms = 800.f;
    }
}
}

void CombatSystem::init(WorldSystem* world, RenderSystem* render) {
    world_system = world;
    render_system = render;
}

namespace {
bool entities_collided_this_frame(Entity a, Entity b) {
    for (uint i = 0; i < registry.collisions.components.size(); ++i) {
        Entity lhs = registry.collisions.entities[i];
        Entity rhs = registry.collisions.components[i].other;
        if ((lhs == a && rhs == b) || (lhs == b && rhs == a)) {
            return true;
        }
    }
    return false;
}

void create_damage_indicator(vec2 position, int amount, vec3 color) {
    Entity indicator = Entity();
    Motion &motion = registry.motions.emplace(indicator);
    motion.position = position;
    motion.velocity = {0.f, 0.f};
    motion.scale = {1.f, 1.f};

    DamageIndicator &di = registry.damageIndicators.emplace(indicator);
    di.amount = amount;
    di.life_ms = 700.f;
    di.max_life_ms = 700.f;
    di.color = color;
}

void apply_thorn_reflection(Entity player_entity, Entity attacker_entity, int damage_taken, WorldSystem* world_system) {
    if (!registry.players.has(player_entity) || !registry.enemies.has(attacker_entity)) return;
    Player& player = registry.players.get(player_entity);
    
    int thorn_count = 0;
    for (auto ring : player.rings) {
        if (ring == ShopItemType::THORN_RING) thorn_count++;
    }
    
    if (thorn_count > 0) {
        int reflected_damage = (int)(damage_taken * 0.12f * thorn_count);
        if (reflected_damage > 0) {
            Enemy& edata = registry.enemies.get(attacker_entity);
            Motion& enemy_motion = registry.motions.get(attacker_entity);
            
            edata.current_hp -= reflected_damage;
            edata.hp_bar_visible_ms = 1500.f;
            create_damage_indicator(enemy_motion.position + vec2{0.f, -10.f},
                                    reflected_damage, {0.8f, 0.1f, 0.8f});
            
            if (edata.current_hp <= 0) {
                handle_enemy_defeat(attacker_entity, player_entity, false, 0.f, {0.f, 0.f}, world_system);
            }
        }
    }
}

vec2 normalized_or(vec2 value, vec2 fallback) {
    float len = glm::length(value);
    if (len > 0.01f) {
        return value / len;
    }
    return fallback;
}

int scaled_player_damage_taken(Entity player_entity, int raw_damage) {
    const ProgressionSystem progression_system;
    const float defense_multiplier =
        std::max(0.1f, progression_system.get_defense_multiplier(player_entity));
    return std::max(1, (int)std::round(raw_damage / defense_multiplier));
}

bool player_has_active_shield(const Player& player) {
    return player.projectile == ProjectileWeaponType::SHIELD &&
           player.shield_raised && player.shield_charge_ms > 0.f &&
           player.shield_exhausted_ms <= 0.f;
}

bool shield_blocks_source(const Motion& player_motion, const Player& player,
                          vec2 source_position, float source_radius,
                          vec2* out_block_dir = nullptr) {
    if (!player_has_active_shield(player)) {
        return false;
    }

    const vec2 shield_dir = normalized_or(player.attack_aim_dir, {1.f, 0.f});
    const vec2 to_source = source_position - player_motion.position;
    const vec2 to_source_dir = normalized_or(to_source, shield_dir);
    if (glm::dot(shield_dir, to_source_dir) < SHIELD_BLOCK_FRONT_DOT) {
        return false;
    }

    const vec2 shield_center =
        player_motion.position + shield_dir * BowAttack::BOW_FORWARD_OFFSET;
    const vec2 shield_perp = {-shield_dir.y, shield_dir.x};
    const vec2 relative_to_player = source_position - player_motion.position;
    const float forward_from_player = glm::dot(relative_to_player, shield_dir);
    const float side_from_player = std::abs(glm::dot(relative_to_player, shield_perp));
    const bool inside_front_guard =
        forward_from_player >= -SHIELD_BLOCK_REAR_GRACE - source_radius &&
        forward_from_player <= SHIELD_BLOCK_FORWARD_REACH + source_radius &&
        side_from_player <= SHIELD_BLOCK_HALF_WIDTH + source_radius;
    const bool close_front_overlap =
        glm::length(relative_to_player) <= SHIELD_BLOCK_CLOSE_RADIUS + source_radius &&
        glm::dot(shield_dir, to_source_dir) >= -0.1f;
    const bool near_shield_face =
        glm::length(source_position - shield_center) <=
        SHIELD_BLOCK_RADIUS + source_radius;

    if (!inside_front_guard && !close_front_overlap && !near_shield_face) {
        return false;
    }

    if (out_block_dir != nullptr) {
        *out_block_dir = shield_dir;
    }
    return true;
}

void stagger_enemy_from_shield_block(Entity enemy_entity, vec2 away_from_player,
                                     RenderSystem* render_system) {
    if (!registry.motions.has(enemy_entity)) {
        return;
    }

    const vec2 knockback_dir = normalized_or(away_from_player, {1.f, 0.f});
    Motion& motion = registry.motions.get(enemy_entity);

    if (!registry.knockbacks.has(enemy_entity)) {
        Knockback& kb = registry.knockbacks.emplace(enemy_entity);
        kb.duration_ms = SHIELD_BLOCK_LUNGE_KNOCKBACK_DURATION_MS;
        kb.total_duration_ms = SHIELD_BLOCK_LUNGE_KNOCKBACK_DURATION_MS;
        kb.stun_duration_ms = SHIELD_BLOCK_LUNGE_STUN_MS;
        kb.initial_velocity = knockback_dir * SHIELD_BLOCK_LUNGE_KNOCKBACK;
        kb.velocity = kb.initial_velocity;
        kb.use_eased_motion = true;
        kb.trigger_stun_effects = true;
        kb.stun_effects_started = false;
        kb.stun_effect_emit_ms = 0.f;
        kb.hurt_anim_delay_ms = 0.f;
        kb.hurt_anim_played = true;
    } else {
        Knockback& kb = registry.knockbacks.get(enemy_entity);
        kb.duration_ms = SHIELD_BLOCK_LUNGE_KNOCKBACK_DURATION_MS;
        kb.total_duration_ms = SHIELD_BLOCK_LUNGE_KNOCKBACK_DURATION_MS;
        kb.stun_duration_ms = std::max(kb.stun_duration_ms,
                                       SHIELD_BLOCK_LUNGE_STUN_MS);
        kb.initial_velocity = knockback_dir * SHIELD_BLOCK_LUNGE_KNOCKBACK;
        kb.velocity = kb.initial_velocity;
        kb.use_eased_motion = true;
        kb.trigger_stun_effects = true;
        kb.stun_effects_started = false;
        kb.stun_effect_emit_ms = 0.f;
        kb.hurt_anim_delay_ms = 0.f;
        kb.hurt_anim_played = true;
    }
    motion.velocity = registry.knockbacks.get(enemy_entity).velocity;
    if (render_system) {
        render_system->startScreenShake(95.f, 1.1f, 26.f);
    }
    audioSystem.playSound("block");

    if (registry.aiStates.has(enemy_entity)) {
        registry.aiStates.get(enemy_entity).target_velocity =
            registry.knockbacks.get(enemy_entity).velocity;
    }

    if (registry.closeRangeAttacks.has(enemy_entity)) {
        CloseRangeAttack& attack = registry.closeRangeAttacks.get(enemy_entity);
        attack.has_hit_player = true;
        attack.phase = CloseRangeAttackPhase::RECOVERY;
        attack.phase_timer_ms = 1.f;
        attack.current_cooldown_ms = attack.cooldown_ms;
    }

    if (registry.specialAbilities.has(enemy_entity) &&
        registry.chargeAbilities.has(enemy_entity)) {
        SpecialAbility& ability = registry.specialAbilities.get(enemy_entity);
        if (ability.current_type == AbilityType::CHARGE &&
            ability.current_phase == AbilityPhase::ACTIVE) {
            ability.current_phase = AbilityPhase::RECOVERY;
            ability.curr_phase_timer_ms = 1.f;
            registry.chargeAbilities.get(enemy_entity).has_hit_player = true;
        }
    }

    if (registry.enemies.has(enemy_entity)) {
        Enemy& edata = registry.enemies.get(enemy_entity);
        apply_enemy_animation(enemy_entity, EnemyAnimationState::HURT,
                              edata.facing_row);
    }
}

void remove_projectile_with_shadow(Entity projectile_entity) {
    Entity shadow_entity = Entity::invalid();
    if (registry.projectiles.has(projectile_entity)) {
        Projectile& projectile = registry.projectiles.get(projectile_entity);
        shadow_entity = projectile.shadow_entity;
        if (projectile.is_boomerang &&
            projectile.owner_entity.is_valid() &&
            registry.players.has(projectile.owner_entity)) {
            Player& player = registry.players.get(projectile.owner_entity);
            remove_active_boomerang(player, projectile_entity);
        }
    }
    registry.remove_all_components_of(projectile_entity);
    if (shadow_entity.is_valid()) {
        registry.remove_all_components_of(shadow_entity);
    }
}

void update_boomerang_projectile(Entity projectile_entity, float elapsed_ms) {
    if (!registry.projectiles.has(projectile_entity) ||
        !registry.motions.has(projectile_entity)) {
        return;
    }

    Projectile& projectile = registry.projectiles.get(projectile_entity);
    if (!projectile.is_boomerang) {
        return;
    }

    Motion& motion = registry.motions.get(projectile_entity);
    if (!projectile.owner_entity.is_valid() ||
        !registry.motions.has(projectile.owner_entity)) {
        if (!registry.deathTimers.has(projectile_entity)) {
            registry.deathTimers.emplace(projectile_entity, DeathTimer{0.f});
        } else {
            registry.deathTimers.get(projectile_entity).counter_ms = 0.f;
        }
        return;
    }

    Motion& owner_motion = registry.motions.get(projectile.owner_entity);
    Player* owner_player = registry.players.has(projectile.owner_entity)
                               ? &registry.players.get(projectile.owner_entity)
                               : nullptr;

    const float step_seconds = std::max(0.f, elapsed_ms) / 1000.f;
    const float distance_from_launch =
        glm::length(motion.position - projectile.launch_position);
    const vec2 to_owner = owner_motion.position - motion.position;
    const float distance_to_owner = glm::length(to_owner);

    if (projectile.is_returning && distance_to_owner <= BOOMERANG_CATCH_RADIUS) {
        if (owner_player != nullptr) {
            remove_active_boomerang(*owner_player, projectile_entity);
        }
        if (!registry.deathTimers.has(projectile_entity)) {
            registry.deathTimers.emplace(projectile_entity, DeathTimer{0.f});
        } else {
            registry.deathTimers.get(projectile_entity).counter_ms = 0.f;
        }
        return;
    }

    if (step_seconds > 0.f) {
        const vec2 accel_dir =
            normalized_or(to_owner, -projectile.launch_direction);
        motion.velocity +=
            accel_dir * projectile.return_acceleration * step_seconds;

        if (projectile.is_returning) {
            const vec2 desired_dir =
                normalized_or(to_owner, -projectile.launch_direction);
            const float radial_speed =
                std::max(0.f, glm::dot(motion.velocity, desired_dir));
            vec2 tangential_velocity =
                motion.velocity - desired_dir * glm::dot(motion.velocity, desired_dir);
            const float tangential_keep =
                std::max(0.f, 1.f - 8.f * step_seconds);
            tangential_velocity *= tangential_keep;
            motion.velocity = desired_dir * radial_speed + tangential_velocity;

            if (distance_to_owner <= BOOMERANG_CATCH_RADIUS * 4.f &&
                glm::dot(motion.velocity, desired_dir) <= 0.f) {
                const float rescue_speed =
                    std::max(glm::length(motion.velocity),
                             projectile.max_return_speed * 0.65f);
                motion.velocity = desired_dir * rescue_speed;
            }
        }
    }

    const float speed = glm::length(motion.velocity);
    if (!projectile.is_returning &&
        (distance_from_launch >= projectile.max_distance ||
         glm::dot(motion.velocity, projectile.launch_direction) <= 0.f)) {
        projectile.is_returning = true;
    }

    if (speed > 0.01f) {
        const float speed_cap =
            projectile.is_returning ? projectile.max_return_speed
                                    : projectile.travel_speed;
        if (speed > speed_cap) {
            motion.velocity = (motion.velocity / speed) * speed_cap;
        }
    }

    projectile.spin_speed_deg_per_s =
        projectile.is_returning ? projectile.return_spin_speed_deg_per_s
                                : projectile.outbound_spin_speed_deg_per_s;

    if (!projectile.is_returning && distance_from_launch >= projectile.max_distance) {
        projectile.is_returning = true;
    }
}
}

void apply_player_hit_to_enemy(Entity player_entity, Entity enemy_entity, int damage,
                               vec2 hit_dir, float knockback_force,
                               bool apply_player_recoil,
                               float player_recoil_speed,
                               bool from_bow,
                               float kill_distance_px,
                               const std::vector<WeaponEnchantmentType>& enchantments,
                               RenderSystem* render_system,
                               WorldSystem* world_system) {
    if (!registry.enemies.has(enemy_entity) || !registry.motions.has(enemy_entity)) {
        return;
    }
    if (world_system && !world_system->can_player_damage_enemy(enemy_entity)) {
        return;
    }

    Enemy& edata = registry.enemies.get(enemy_entity);
    Motion& enemy_motion = registry.motions.get(enemy_entity);
    const vec2 kb_dir = normalized_or(hit_dir, {1.f, 0.f});
    const bool ignore_knockback = enemy_has_boar_attack_armor(enemy_entity);

    const WeaponEnchantmentStats enchantment_stats =
        combine_enchantment_stats(enchantments);
    knockback_force *= enchantment_stats.knockback_multiplier;

    const bool boss_is_healing =
        registry.demonBossStates.has(enemy_entity) &&
        registry.demonBossStates.get(enemy_entity).phase == DemonBossPhase::HEALING;
    const bool stunned_crit = !from_bow && enemy_is_in_stun_window(enemy_entity);
    const ProgressionSystem progression_system;

    if (stunned_crit && registry.knockbacks.has(enemy_entity)) {
        registry.knockbacks.remove(enemy_entity);
        if (registry.motions.has(enemy_entity)) {
            registry.motions.get(enemy_entity).velocity = {0.f, 0.f};
        }
        if (registry.aiStates.has(enemy_entity)) {
            registry.aiStates.get(enemy_entity).target_velocity = {0.f, 0.f};
        }
        if (registry.colors.has(enemy_entity) && registry.enemies.has(enemy_entity)) {
            registry.colors.get(enemy_entity) = registry.enemies.get(enemy_entity).color;
        }
    }

    const int scaled_damage = std::max(
        1, (int)std::round(damage *
                           progression_system.get_damage_multiplier(player_entity)));
    const int applied_damage = stunned_crit ? (scaled_damage * 2) : scaled_damage;
    edata.current_hp -= applied_damage;
    edata.hp_bar_visible_ms = 1500.f;
    create_damage_indicator(enemy_motion.position + vec2{0.f, -10.f},
                            applied_damage, {1.f, 0.95f, 0.8f});
    apply_vampirism_ring_to_player(player_entity, applied_damage);
    apply_enchantments_to_enemy(enemy_entity, enchantments, applied_damage);
    if (enchantment_stats.lifesteal_ratio > 0.f && !from_bow) {
        apply_lifesteal_to_player(player_entity, applied_damage);
    }

    if (uses_phased_melee_attack(edata.etype) &&
        registry.closeRangeAttacks.has(enemy_entity)) {
        CloseRangeAttack& attack = registry.closeRangeAttacks.get(enemy_entity);
        if (!ignore_knockback && attack.phase != CloseRangeAttackPhase::NONE) {
            attack.phase = CloseRangeAttackPhase::NONE;
            attack.current_cooldown_ms = attack.cooldown_ms * 0.5f;
        }
    }

    particle_system.createDirectionalHitParticles(enemy_motion.position + kb_dir * 12.f,
                                                  kb_dir);

    if (render_system) {
        render_system->startScreenShake(stunned_crit ? 165.f : 100.f,
                                        stunned_crit ? 1.6f : 1.f, 50.f);
    }
    if (world_system) {
        world_system->triggerHitstop(stunned_crit ? 220.f : 50.f);
    }
    if (stunned_crit) {
        audioSystem.playSound("crit_strike");
    }

    if (apply_player_recoil && registry.motions.has(player_entity)) {
        if (registry.knockbacks.has(player_entity)) {
            registry.knockbacks.remove(player_entity);
        }

        Knockback& kb = registry.knockbacks.emplace(player_entity);
        kb.duration_ms = 150.f;
        kb.velocity = -kb_dir * player_recoil_speed;
        registry.motions.get(player_entity).velocity = kb.velocity;
    }

    if (!edata.is_passive && registry.aiStates.has(enemy_entity)) {
        AIState& ai = registry.aiStates.get(enemy_entity);
        if (ai.state != MobState::CHASE) {
            if (edata.etype == EnemyType::MAMA_BOAR) {
                AISystem::trigger_all_boars_chase(enemy_entity);
            } else {
                ai.state = MobState::CHASE;
                if (!registry.players.entities.empty()) {
                    ai.target_entity = registry.players.entities[0];
                }
            }
        }
    }

    const bool had_enemy_knockback = registry.knockbacks.has(enemy_entity);
    Knockback* enemy_knockback = nullptr;
    if (!ignore_knockback) {
        if (had_enemy_knockback) {
            enemy_knockback = &registry.knockbacks.get(enemy_entity);
        } else {
            enemy_knockback = &registry.knockbacks.emplace(enemy_entity);
        }

        float min_knockback_duration = 100.f;
        float max_knockback_duration = 300.f;
        // knockback duration subject to balancing
        enemy_knockback->duration_ms = boss_is_healing ? 0.f : min(max_knockback_duration, glm::mix(min_knockback_duration, max_knockback_duration, knockback_force / 80.f));
        enemy_knockback->velocity = boss_is_healing
            ? vec2{0.f, 0.f}
            : kb_dir * (knockback_force * edata.knockback_multiplier);
    }

    audioSystem.playSound("hit");

    if (edata.current_hp <= 0) {
        handle_enemy_defeat(
            enemy_entity, player_entity, from_bow, kill_distance_px,
            (enemy_knockback != nullptr) ? enemy_knockback->velocity : vec2{0.f, 0.f},
            world_system);
        return;
    }

    const vec3 hit_flash_color =
        edata.etype == EnemyType::HEALING_BEACON ? vec3{1.f, 1.f, 1.f}
                                                 : vec3{1.f, 0.2f, 0.2f};
    if (registry.colors.has(enemy_entity)) {
        registry.colors.get(enemy_entity) = hit_flash_color;
    }
    if (!registry.hitFlashes.has(enemy_entity)) {
        registry.hitFlashes.emplace(enemy_entity);
    } else {
        registry.hitFlashes.get(enemy_entity).duration_ms = 150.f;
    }

    if (!ignore_knockback && enemy_knockback != nullptr) {
        enemy_knockback->stun_duration_ms = boss_is_healing ? 0.f : (had_enemy_knockback ? 200.f : 150.f);
        enemy_knockback->hurt_anim_delay_ms = boss_is_healing ? 0.f : 50.f;
        enemy_knockback->hurt_anim_played = boss_is_healing;
        registry.motions.get(enemy_entity).velocity = enemy_knockback->velocity;
    }
}

void update_enemy_facing_towards_player(Entity enemy_entity, const vec2& to_player) {
    if (!registry.enemies.has(enemy_entity) || !registry.spriteSheets.has(enemy_entity) ||
        glm::length(to_player) <= 0.01f) {
        return;
    }

    Enemy& enemy = registry.enemies.get(enemy_entity);
    SpriteSheet& ss = registry.spriteSheets.get(enemy_entity);

    if (enemy.etype == EnemyType::BAT) {
        enemy.facing_row = 0;
        ss.row = 0;
        if (std::abs(to_player.x) > 0.01f) {
            ss.flip_x = to_player.x < 0.f;
        }
        return;
    }

    int row = 0;
    if (std::abs(to_player.x) >= std::abs(to_player.y)) {
        row = to_player.x > 0.f ? 3 : 2;
    } else {
        row = to_player.y > 0.f ? 0 : 1;
    }

    enemy.facing_row = row;
    ss.row = row;
    ss.flip_x = false;
}

void start_enemy_attack(Entity enemy_entity, Enemy& enemy, const vec2& to_player) {
    enemy.current_attack_cooldown_ms = enemy.attack_cooldown_ms;
    enemy.attack_animation_timer_ms = std::max(enemy.attack_duration_ms, enemy.attack_windup_ms);
    enemy.attack_damage_applied = false;

    if (!registry.motions.has(enemy_entity)) return;

    registry.motions.get(enemy_entity).velocity = {0.f, 0.f};
    update_enemy_facing_towards_player(enemy_entity, to_player);

    if (!enemy.has_attack_animation) return;
    apply_enemy_animation(enemy_entity, EnemyAnimationState::ATTACK,
                          enemy.facing_row);
}

void apply_player_damage_reaction(Entity player_entity, Player& player, vec2 kb_dir, float kb_force, float kb_duration_ms = 200.f) {
    if (player.hp <= 0) {
        player.is_dying = true;
        if (registry.colors.has(player_entity))
            registry.colors.get(player_entity) = { 1.f, 0.2f, 0.2f };
        if (registry.hitFlashes.has(player_entity))
            registry.hitFlashes.remove(player_entity);
        if (registry.knockbacks.has(player_entity))
            registry.knockbacks.remove(player_entity);
        if (registry.motions.has(player_entity))
            registry.motions.get(player_entity).velocity = { 0.f, 0.f };

        if (registry.spriteSheets.has(player_entity)) {
            SpriteSheet& ss = registry.spriteSheets.get(player_entity);
            ss.total_rows = 4;
            ss.total_cols = 7;
            ss.frame_count = 7;
            ss.frame_time_ms = 110.f;
            ss.loop = false;
            ss.is_finished = false;
            ss.col = 0;
            ss.row = player.facing_row;
            registry.renderRequests.get(player_entity).used_texture =
                TEXTURE_ASSET_ID::PLAYER_DEATH;
        }
    }
    else {
        if (registry.colors.has(player_entity))
            registry.colors.get(player_entity) = PLAYER_COLOR;
        if (!registry.hitFlashes.has(player_entity))
            registry.hitFlashes.emplace(player_entity).duration_ms = 200.f;
        else
            registry.hitFlashes.get(player_entity).duration_ms = 200.f;

        if (!registry.knockbacks.has(player_entity)) {
            Knockback& kb = registry.knockbacks.emplace(player_entity);
            kb.duration_ms = kb_duration_ms;
            kb.velocity = kb_dir * kb_force;
        }
        else {
            Knockback& kb = registry.knockbacks.get(player_entity);
            kb.duration_ms = kb_duration_ms;
            kb.velocity = kb_dir * kb_force;
        }
        registry.motions.get(player_entity).velocity =
            registry.knockbacks.get(player_entity).velocity;
    }
}

void apply_enemy_contact_damage(Entity player_entity, const Motion& player_motion,
                                Entity enemy_entity, Enemy& enemy, const Motion& enemy_motion,
                                RenderSystem* render_system,
                                WorldSystem* world_system) {
    if (!registry.players.has(player_entity)) return;
    Player& player = registry.players.get(player_entity);
    if (player.is_dying) return;
    if (registry.hitInvincibilities.has(player_entity)) return;
    if (registry.dodgeRolls.has(player_entity)) return;

    if (shield_blocks_source(player_motion, player, enemy_motion.position, 10.f)) {
        return;
    }

    if (enemy.can_damage_player) {
        const int damage_taken = scaled_player_damage_taken(player_entity, enemy.damage);
        player.hp = std::max(0, player.hp - damage_taken);
        player.time_since_damage_ms = 0.f;
        player.passive_regen_tick_ms = 0.f;
        create_damage_indicator(player_motion.position + vec2{0.f, -18.f}, damage_taken,
                                PLAYER_DAMAGE_COLOR);
        audioSystem.playSound("playerdamage");
        if (world_system) {
            world_system->on_player_hit_by_enemy(enemy.etype);
        }

        if (render_system) {
            render_system->startScreenShake(100.f, 2.f, 33.f);
        }

        apply_thorn_reflection(player_entity, enemy_entity, damage_taken, world_system);
    }

    registry.hitInvincibilities.emplace(player_entity).duration_ms = PLAYER_HIT_INVINCIBILITY_TIME;

    vec2 to_player = player_motion.position - enemy_motion.position;
    float dist = glm::length(to_player);
    vec2 kb_dir = (dist > 0.01f) ? to_player / dist : vec2{1.f, 0.f};

    apply_player_damage_reaction(player_entity, player, kb_dir, 70.f, 150.f);

    if (world_system) {
        world_system->triggerHitstop(40.f);
    }
}

void CombatSystem::on_attack(Entity player_entity, vec2 aim_dir) {
    if (!registry.motions.has(player_entity) || !registry.weapons.has(player_entity))
        return;

    const Motion& pm = registry.motions.get(player_entity);
    Weapon& wep = registry.weapons.get(player_entity);
    if (registry.players.has(player_entity)) {
        const Player& player = registry.players.get(player_entity);
        const MeleeWeaponStats melee_stats =
            get_melee_weapon_stats(player.melee);
        wep.damage = melee_stats.damage;
        wep.reach = melee_stats.reach;
        wep.knockback_force = melee_stats.knockback_force;
        wep.enchantment = player.melee_enchantment;
        wep.enchantments = effective_enchantments(
            equipped_melee_enchantments(player), player.melee_enchantment);
    }

    const float origin_offset = PLAYER_SWORD_SWING_ORIGIN_OFFSET;
    const vec2 shifted_origin = pm.position - aim_dir * origin_offset;
    const float effective_reach = wep.reach + origin_offset;

    const int damage = std::max(1, wep.damage);
    const float cos_half = std::cos(ATTACK_CONE_HALF_ANGLE_RAD);

    if (registry.players.has(player_entity))
        registry.players.get(player_entity).attack_aim_dir = aim_dir;

    for (uint i = 0; i < registry.enemies.components.size(); ++i) {
        Entity enemy = registry.enemies.entities[i];
        if (registry.deathTimers.has(enemy)) continue;
        if (registry.hitInvincibilities.has(enemy)) continue;
        if (!registry.motions.has(enemy)) continue;
        if (registry.enemies.get(enemy).current_hp <= 0) continue;

        const Motion& em = registry.motions.get(enemy);
        vec2 to_enemy_center = em.position - shifted_origin;
        float dist_to_center = glm::length(to_enemy_center);
        
        vec2 half_size = em.scale * em.hitbox_scale * 0.5f;
        float dx = std::max(0.f, std::abs(to_enemy_center.x) - half_size.x);
        float dy = std::max(0.f, std::abs(to_enemy_center.y) - half_size.y);
        float dist = std::sqrt(dx * dx + dy * dy);
        const bool overlapping = dist <= 0.001f;

        if (!overlapping && dist > effective_reach) continue;

        if (!overlapping &&
            dist_to_center > 0.01f &&
            glm::dot(aim_dir, to_enemy_center / dist_to_center) < cos_half) continue;

        vec2 kb_dir = (dist_to_center > 0.01f) ? to_enemy_center / dist_to_center : aim_dir;
        apply_player_hit_to_enemy(player_entity, enemy, damage, kb_dir,
                                  wep.knockback_force, true, 80.f,
                                  false, 0.f, wep.enchantments,
                                  render_system, world_system);
    }
}

void CombatSystem::fire_bow(Entity player_entity, vec2 aim_dir) {
    if (!registry.motions.has(player_entity) || !registry.bowAttacks.has(player_entity)) {
        return;
    }

    const BowAttack& bow_attack = registry.bowAttacks.get(player_entity);
    const vec2 normalized_aim = normalized_or(aim_dir, {1.f, 0.f});
    WeaponEnchantmentType fallback_enchantment = WeaponEnchantmentType::NONE;
    std::vector<WeaponEnchantmentType> enchantments;
    if (registry.players.has(player_entity)) {
        const Player& player = registry.players.get(player_entity);
        fallback_enchantment = player.projectile_enchantment;
        enchantments = effective_enchantments(
            equipped_projectile_enchantments(player), player.projectile_enchantment);
    }
    const WeaponEnchantmentStats enchantment_stats =
        combine_enchantment_stats(enchantments);

    float interpolated_damage = glm::mix((float)bow_attack.min_damage, (float)bow_attack.max_damage, bow_attack.charge_level);
    float interpolated_arrow_speed = glm::mix(bow_attack.min_arrow_speed, bow_attack.max_arrow_speed, bow_attack.charge_level);
    float interpolated_knockback_force = glm::mix(bow_attack.min_knockback_force, bow_attack.max_knockback_force, bow_attack.charge_level);
    const float interpolated_player_recoil_speed = glm::mix(bow_attack.min_recoil_speed, bow_attack.max_recoil_speed, bow_attack.charge_level);
    const float interpolated_player_recoil_duration = glm::mix(bow_attack.min_recoil_duration_ms, bow_attack.max_recoil_duration_ms, bow_attack.charge_level);

    interpolated_knockback_force *= enchantment_stats.knockback_multiplier;

    const int damage = std::max(1, (int)std::round(interpolated_damage));

    if (registry.players.has(player_entity)) {
        registry.players.get(player_entity).attack_aim_dir = normalized_aim;
    }

    const vec2 player_position = registry.motions.get(player_entity).position;
    const vec2 spawn_position =
        player_position + normalized_aim * BowAttack::PROJECTILE_SPAWN_OFFSET;
    const Entity arrow = createArrowProjectile(
        spawn_position, normalized_aim * interpolated_arrow_speed,
        damage, interpolated_knockback_force);
    if (registry.projectiles.has(arrow)) {
        registry.projectiles.get(arrow).enchantment = fallback_enchantment;
        registry.projectiles.get(arrow).enchantments = std::move(enchantments);
    }
    audioSystem.playSound("arrow");

    if (registry.knockbacks.has(player_entity)) {
        registry.knockbacks.remove(player_entity);
    }

    Knockback& kb = registry.knockbacks.emplace(player_entity);
    kb.duration_ms = interpolated_player_recoil_duration;
    kb.velocity = -normalized_aim * interpolated_player_recoil_speed;
    registry.motions.get(player_entity).velocity = kb.velocity;
}

void CombatSystem::handle_enemy_attacks(Entity player_entity, float elapsed_ms) {
    if (!registry.players.has(player_entity)) return;
    Player& player = registry.players.get(player_entity);
    if (player.is_dying) return;
    if (!registry.motions.has(player_entity)) return;

    const Motion& pm = registry.motions.get(player_entity);
    for (uint i = 0; i < registry.enemies.components.size(); ++i) {
        Entity enemy = registry.enemies.entities[i];
        if (registry.deathTimers.has(enemy)) continue;
        if (!registry.motions.has(enemy)) continue;

        Enemy& edata = registry.enemies.get(enemy);
        if (edata.is_passive) continue;
        if (registry.demonBossStates.has(enemy) &&
            registry.demonBossStates.get(enemy).phase == DemonBossPhase::HEALING) {
            continue;
        }
        if (registry.hitInvincibilities.has(player_entity)) continue;
        if (registry.dodgeRolls.has(player_entity)) continue;

        const Motion& em = registry.motions.get(enemy);
        vec2 to_player = pm.position - em.position;
        float dist = glm::length(to_player);

        if (uses_phased_melee_attack(edata.etype) && registry.closeRangeAttacks.has(enemy)) {
            CloseRangeAttack& attack = registry.closeRangeAttacks.get(enemy);
            
            if (attack.phase == CloseRangeAttackPhase::STRIKE && !attack.has_hit_player) {
                bool in_attack_range = false;
                vec2 hitbox_center = em.position;

                if (uses_charge_through_attack(edata.etype)) {
                    float strike_progress = 1.f;
                    if (attack.strike_start_timer_ms > 0.f) {
                        strike_progress =
                            1.f - (attack.phase_timer_ms / attack.strike_start_timer_ms);
                    }

                    const vec2 player_half = get_collision_box(pm) * 0.5f;
                    const vec2 enemy_half = get_collision_box(em) * 0.5f;
                    const vec2 delta = glm::abs(pm.position - em.position);
                    const bool overlapping =
                        delta.x < (player_half.x + enemy_half.x) &&
                        delta.y < (player_half.y + enemy_half.y);

                    in_attack_range =
                        strike_progress >= 0.18f &&
                        (entities_collided_this_frame(player_entity, enemy) || overlapping);
                } else {
                    hitbox_center = em.position +
                                    attack.attack_direction *
                                        (attack.attack_hitbox_depth * 0.5f + 3.f);

                    vec2 perp_dir =
                        vec2{-attack.attack_direction.y, attack.attack_direction.x};

                    vec2 player_rel = pm.position - hitbox_center;
                    float forward_dist = glm::dot(player_rel, attack.attack_direction);
                    float side_dist = std::abs(glm::dot(player_rel, perp_dir));

                    const vec2 player_half = get_collision_box(pm) * 0.5f;
                    const vec2 enemy_half = get_collision_box(em) * 0.5f;
                    const vec2 delta = glm::abs(pm.position - em.position);
                    const bool overlapping =
                        delta.x < (player_half.x + enemy_half.x) &&
                        delta.y < (player_half.y + enemy_half.y);

                    in_attack_range =
                        ((std::abs(forward_dist) <= attack.attack_hitbox_depth * 0.5f + 6.f) &&
                        (side_dist <= attack.attack_hitbox_width * 0.5f + 6.f)) ||
                        overlapping;
                }

                if (in_attack_range) {
                    if (shield_blocks_source(pm, player, hitbox_center,
                                             attack.attack_hitbox_width * 0.5f)) {
                        attack.has_hit_player = true;
                        edata.current_attack_cooldown_ms = edata.attack_cooldown_ms;
                        stagger_enemy_from_shield_block(enemy, em.position - pm.position,
                                                        render_system);
                        continue;
                    }

                    attack.has_hit_player = true;
                    edata.current_attack_cooldown_ms = edata.attack_cooldown_ms;
                    
                    const int damage_taken =
                        scaled_player_damage_taken(player_entity, edata.damage);
                    player.hp = std::max(0, player.hp - damage_taken);
                    player.time_since_damage_ms = 0.f;
                    player.passive_regen_tick_ms = 0.f;
                    create_damage_indicator(pm.position + vec2{0.f, -18.f}, damage_taken,
                                            PLAYER_DAMAGE_COLOR);
                    audioSystem.playSound("playerdamage");
                    
                    apply_thorn_reflection(player_entity, enemy, damage_taken, world_system);

                    if (world_system) {
                        world_system->on_player_hit_by_enemy(edata.etype);
                    }
                    
                    if (render_system) {
                        render_system->startScreenShake(150.f, 3.f, 40.f);
                    }
                    
                    registry.hitInvincibilities.emplace(player_entity).duration_ms = 1500.f;
                    
                    vec2 kb_dir = attack.attack_direction;
                    
                    apply_player_damage_reaction(player_entity, player, kb_dir, 100.f);
                }
            }

            if (attack.phase != CloseRangeAttackPhase::NONE) {
                continue;
            }
        }

        if (edata.etype == EnemyType::MAMA_BOAR && registry.specialAbilities.has(enemy) && registry.chargeAbilities.has(enemy)) {
            SpecialAbility& ability = registry.specialAbilities.get(enemy);
            ChargeAbility& charge = registry.chargeAbilities.get(enemy);
            
            if (ability.current_phase == AbilityPhase::ACTIVE && 
                ability.current_type == AbilityType::CHARGE) {
                
                if (!charge.has_hit_player && entities_collided_this_frame(player_entity, enemy)) {
                    if (shield_blocks_source(pm, player, em.position, 14.f)) {
                        charge.has_hit_player = true;
                        edata.current_attack_cooldown_ms = edata.attack_cooldown_ms;
                        stagger_enemy_from_shield_block(enemy, em.position - pm.position,
                                                        render_system);
                        continue;
                    }

                    charge.has_hit_player = true;
                    edata.current_attack_cooldown_ms = edata.attack_cooldown_ms;
                    
                    const int damage_taken = scaled_player_damage_taken(
                        player_entity, edata.damage + charge.damage_bonus);
                    player.hp = std::max(0, player.hp - damage_taken);
                    player.time_since_damage_ms = 0.f;
                    player.passive_regen_tick_ms = 0.f;
                    create_damage_indicator(pm.position + vec2{0.f, -18.f}, damage_taken,
                                            PLAYER_DAMAGE_COLOR);
                    audioSystem.playSound("playerdamage");
                    
                    apply_thorn_reflection(player_entity, enemy, damage_taken, world_system);

                    if (world_system) {
                        world_system->on_player_hit_by_enemy(edata.etype);
                    }
                    
                    if (render_system) {
                        render_system->startScreenShake(200.f, 4.f, 50.f);
                    }
                    
                    registry.hitInvincibilities.emplace(player_entity).duration_ms = 1500.f;
                    
                    vec2 kb_dir = charge.direction;
                    
                    apply_player_damage_reaction(player_entity, player, kb_dir, 150.f, 250.f);
                }
            }
            continue;
        }

        if (uses_charge_through_attack(edata.etype)) {
            continue;
        }

        if (edata.attack_animation_timer_ms > 0.f) {
            edata.attack_animation_timer_ms =
                std::max(0.f, edata.attack_animation_timer_ms - elapsed_ms);

            if (!edata.attack_damage_applied &&
                edata.attack_animation_timer_ms <= 0.f) {
                edata.attack_damage_applied = true;
                if (dist <= edata.attack_range) {
                    apply_enemy_contact_damage(player_entity, pm, enemy, edata, em,
                                               render_system, world_system);
                }
            }
            continue;
        }

        if (edata.current_attack_cooldown_ms > 0.f) continue;
        if (dist > edata.attack_range) continue;
        if (edata.requires_contact_to_attack &&
            !entities_collided_this_frame(player_entity, enemy)) {
            continue;
        }

        if (edata.attack_duration_ms <= 0.f) {
            edata.current_attack_cooldown_ms = edata.attack_cooldown_ms;
            apply_enemy_contact_damage(player_entity, pm, enemy, edata, em,
                                       render_system, world_system);
            continue;
        }

        start_enemy_attack(enemy, edata, to_player);
    }
}

void CombatSystem::step(float elapsed_ms) {
    std::vector<Entity> drops_to_remove;
    for (Entity entity : registry.lavaDrops.entities) {
        LavaDrop& drop = registry.lavaDrops.get(entity);
        Motion& motion = registry.motions.get(entity);

        if (drop.telegraph_timer_ms > 0.f) {
            drop.telegraph_timer_ms -= elapsed_ms;

            if (drop.telegraph_timer_ms <= 0.f) {
                motion.velocity.y = drop.fall_speed;
            }
            continue;
        }

        if (motion.position.y >= drop.target_pos.y) {
            motion.position.y = drop.target_pos.y;

            if (!registry.players.entities.empty()) {
                Entity player_entity = registry.players.entities[0];
                Motion& pm = registry.motions.get(player_entity);
                Player& player = registry.players.get(player_entity);

                float dist = glm::distance(motion.position, pm.position);
                if (dist <= drop.blast_radius && !registry.hitInvincibilities.has(player_entity) && !registry.dodgeRolls.has(player_entity)) {
                    const int damage_taken =
                        scaled_player_damage_taken(player_entity, drop.damage);
                    player.hp = std::max(0, player.hp - damage_taken);
                    player.time_since_damage_ms = 0.f;
                    player.passive_regen_tick_ms = 0.f;
                    create_damage_indicator(pm.position + vec2{ 0.f, -18.f }, damage_taken,
                        PLAYER_DAMAGE_COLOR);
                    audioSystem.playSound("playerdamage");

                    if (render_system) {
                        render_system->startScreenShake(150.f, 3.f, 40.f);
                    }

                    vec2 kb_dir = pm.position - motion.position;
                    if (glm::length(kb_dir) > 0.001f) kb_dir = glm::normalize(kb_dir);
                    else kb_dir = { 0.f, -1.f };

                    apply_player_damage_reaction(player_entity, player, kb_dir, 100.f);

                    registry.hitInvincibilities.emplace(player_entity).duration_ms = PLAYER_HIT_INVINCIBILITY_TIME;
                }
            }
            drops_to_remove.push_back(entity);
            if (drop.shadow_entity.is_valid()) {
                if (!registry.deathTimers.has(drop.shadow_entity)) {
                    registry.deathTimers.emplace(drop.shadow_entity, DeathTimer{ 2000.f });
                }
                if (registry.colors.has(drop.shadow_entity)) {
                    registry.colors.get(drop.shadow_entity) = vec3(1.0f, 0.f, 0.f);
                }
            }
        }
    }

    for (Entity entity : registry.snowballDrops.entities) {
        SnowballDrop& drop = registry.snowballDrops.get(entity);
        Motion& motion = registry.motions.get(entity);

        if (drop.telegraph_timer_ms > 0.f) {
            drop.telegraph_timer_ms -= elapsed_ms;
            if (drop.telegraph_timer_ms <= 0.f) {
                motion.velocity.y = drop.fall_speed;
            }
            continue;
        }

        if (motion.position.y >= drop.target_pos.y + drop.visual_y_offset) {
            motion.position.y = drop.target_pos.y + drop.visual_y_offset;

            if (!registry.players.entities.empty()) {
                Entity player_entity = registry.players.entities[0];
                Motion& pm = registry.motions.get(player_entity);
                Player& player = registry.players.get(player_entity);

                bool player_in_shadow = false;
                if (drop.shadow_entity.is_valid() && registry.motions.has(drop.shadow_entity)) {
                    const Motion& shadow_motion = registry.motions.get(drop.shadow_entity);
                    const vec2 half = get_collision_box(shadow_motion) * 0.5f;
                    const vec2 delta = pm.position - shadow_motion.position;
                    const float nx = half.x > 0.001f ? delta.x / half.x : 999.f;
                    const float ny = half.y > 0.001f ? delta.y / half.y : 999.f;
                    player_in_shadow = nx * nx + ny * ny <= 1.f;
                }

                if (player_in_shadow && !registry.hitInvincibilities.has(player_entity) &&
                    !registry.dodgeRolls.has(player_entity)) {
                    const int damage_taken =
                        scaled_player_damage_taken(player_entity, drop.damage);
                    player.hp = std::max(0, player.hp - damage_taken);
                    player.time_since_damage_ms = 0.f;
                    player.passive_regen_tick_ms = 0.f;
                    create_damage_indicator(pm.position + vec2{0.f, -18.f}, damage_taken,
                                            PLAYER_DAMAGE_COLOR);
                    audioSystem.playSound("playerdamage");

                    if (render_system) {
                        render_system->startScreenShake(220.f, 5.f, 55.f);
                    }

                    vec2 kb_dir = pm.position - motion.position;
                    if (glm::length(kb_dir) > 0.001f) kb_dir = glm::normalize(kb_dir);
                    else kb_dir = {0.f, -1.f};
                    apply_player_damage_reaction(player_entity, player, kb_dir, 140.f);

                    registry.hitInvincibilities.emplace(player_entity).duration_ms =
                        PLAYER_HIT_INVINCIBILITY_TIME;
                }
            }

            if (render_system) {
                render_system->startScreenShake(260.f, 6.f, 60.f);
            }

            drops_to_remove.push_back(entity);
            if (drop.shadow_entity.is_valid()) {
                if (!registry.deathTimers.has(drop.shadow_entity)) {
                    registry.deathTimers.emplace(drop.shadow_entity, DeathTimer{250.f});
                }
                if (registry.colors.has(drop.shadow_entity)) {
                    registry.colors.get(drop.shadow_entity) = vec3(0.85f, 0.95f, 1.f);
                }
            }
        }
    }

    std::vector<Entity> spikes_to_remove;
    for (Entity entity : registry.iceSpikeHazards.entities) {
        IceSpikeHazard& spike = registry.iceSpikeHazards.get(entity);
        Motion& motion = registry.motions.get(entity);

        if (spike.telegraph_timer_ms > 0.f) {
            spike.telegraph_timer_ms -= elapsed_ms;
            if (spike.telegraph_timer_ms <= 0.f) {
                motion.scale = {28.f, 36.f};
                if (spike.shadow_entity.is_valid() && registry.colors.has(spike.shadow_entity)) {
                    registry.colors.get(spike.shadow_entity) = vec3{0.8f, 0.95f, 1.f};
                }
                if (render_system) {
                    render_system->startScreenShake(120.f, 1.8f, 28.f);
                }
            }
            continue;
        }

        if (!spike.damage_applied) {
            spike.damage_applied = true;
            if (!registry.players.entities.empty()) {
                Entity player_entity = registry.players.entities[0];
                Motion& pm = registry.motions.get(player_entity);
                Player& player = registry.players.get(player_entity);

                float dist = glm::distance(motion.position, pm.position);
                if (dist <= spike.damage_radius && !registry.dodgeRolls.has(player_entity)) {
                    const int damage_taken =
                        scaled_player_damage_taken(player_entity, spike.damage);
                    player.hp = std::max(0, player.hp - damage_taken);
                    player.time_since_damage_ms = 0.f;
                    player.passive_regen_tick_ms = 0.f;
                    create_damage_indicator(pm.position + vec2{0.f, -18.f}, damage_taken,
                                            PLAYER_DAMAGE_COLOR);
                    audioSystem.playSound("playerdamage");

                    vec2 kb_dir = pm.position - motion.position;
                    if (glm::length(kb_dir) > 0.001f) kb_dir = glm::normalize(kb_dir);
                    else kb_dir = {0.f, -1.f};
                    apply_player_damage_reaction(player_entity, player, kb_dir, 110.f);
                }
            }
        }

        spike.active_timer_ms -= elapsed_ms;
        if (spike.active_timer_ms <= 0.f) {
            spikes_to_remove.push_back(entity);
            if (spike.shadow_entity.is_valid()) {
                registry.remove_all_components_of(spike.shadow_entity);
            }
        }
    }

    for (Entity entity : drops_to_remove) {
        registry.remove_all_components_of(entity);
    }
    for (Entity entity : spikes_to_remove) {
        registry.remove_all_components_of(entity);
    }

    std::vector<Entity> vines_to_remove;
    for (Entity entity : registry.vineHazards.entities) {
        if (!registry.vineHazards.has(entity) || !registry.motions.has(entity)) {
            vines_to_remove.push_back(entity);
            continue;
        }
        VineHazard& vine = registry.vineHazards.get(entity);
        Motion& motion = registry.motions.get(entity);

        if (vine.telegraph_timer_ms > 0.f) {
            vine.telegraph_timer_ms -= elapsed_ms;
            float pulse = 0.5f + 0.5f * std::sin(vine.telegraph_timer_ms * 0.02f);
            motion.scale = vec2{6.f, 3.f} * (0.8f + 0.4f * pulse);
            if (vine.telegraph_timer_ms <= 0.f) {
                motion.scale = {24.f, 24.f};
                if (registry.colors.has(entity)) {
                    registry.colors.get(entity) = vec3{0.15f, 0.65f, 0.05f};
                }
                if (vine.shadow_entity.is_valid() && registry.colors.has(vine.shadow_entity)) {
                    registry.colors.get(vine.shadow_entity) = vec3{0.1f, 0.5f, 0.02f};
                }
                if (render_system) {
                    render_system->startScreenShake(100.f, 1.4f, 18.f);
                }
                particle_system.createVineParticle(motion.position);
                particle_system.createVineParticle(motion.position);
                particle_system.createVineParticle(motion.position);
            }
            continue;
        }

        if (!vine.bind_applied && !registry.players.entities.empty()) {
            Entity player_entity = registry.players.entities[0];
            if (registry.motions.has(player_entity) && registry.players.has(player_entity)) {
                Motion& pm = registry.motions.get(player_entity);
                Player& player = registry.players.get(player_entity);
                float dist = glm::distance(motion.position, pm.position);
                if (dist <= vine.bind_radius && !registry.dodgeRolls.has(player_entity)) {
                    const int damage_taken =
                        scaled_player_damage_taken(player_entity, vine.damage);
                    player.hp = std::max(0, player.hp - damage_taken);
                    player.time_since_damage_ms = 0.f;
                    player.passive_regen_tick_ms = 0.f;
                    create_damage_indicator(pm.position + vec2{0.f, -18.f}, damage_taken,
                                            {0.2f, 0.8f, 0.1f});
                    audioSystem.playSound("playerdamage");

                    VineBind& bind = registry.vineBinds.emplace_with_duplicates(player_entity);
                    bind.remaining_ms = vine.bind_duration_ms;
                    bind.particle_timer_ms = 0.f;
                    pm.velocity = {0.f, 0.f};
                }
            }
            vine.bind_applied = true;
        }

        vine.active_timer_ms -= elapsed_ms;
        if (vine.active_timer_ms <= 0.f) {
            vines_to_remove.push_back(entity);
            if (vine.shadow_entity.is_valid()) {
                registry.remove_all_components_of(vine.shadow_entity);
            }
        }
    }
    for (Entity entity : vines_to_remove) {
        registry.remove_all_components_of(entity);
    }

    std::vector<Entity> pounce_waves_to_remove;
    for (Entity entity : registry.pounceWaves.entities) {
        if (!registry.pounceWaves.has(entity) || !registry.motions.has(entity)) {
            pounce_waves_to_remove.push_back(entity);
            continue;
        }

        PounceWave& wave = registry.pounceWaves.get(entity);
        Motion& motion = registry.motions.get(entity);
        wave.lifetime_ms -= elapsed_ms;
        wave.ripple_timer_ms -= elapsed_ms;

        while (wave.ripple_timer_ms <= 0.f) {
            particle_system.createWindRippleParticle(motion.position, wave.direction);
            particle_system.createWindRippleParticle(motion.position, wave.direction);
            wave.ripple_timer_ms += 45.f;
        }

        if (!wave.hit_player && !registry.players.entities.empty()) {
            Entity player_entity = registry.players.entities[0];
            Motion& pm = registry.motions.get(player_entity);
            Player& player = registry.players.get(player_entity);
            const float dist = glm::distance(motion.position, pm.position);
            if (dist <= wave.hit_radius && !registry.dodgeRolls.has(player_entity)) {
                vec2 kb_dir = pm.position - motion.position;
                if (glm::length(kb_dir) > 0.001f) {
                    kb_dir = glm::normalize(kb_dir);
                } else {
                    kb_dir = wave.direction;
                }
                apply_player_damage_reaction(player_entity, player, kb_dir,
                                             wave.knockback_force,
                                             wave.knockback_duration_ms);
                if (registry.colors.has(player_entity)) {
                    registry.colors.get(player_entity) = vec3{0.4f, 0.7f, 1.f};
                }
                wave.hit_player = true;
            }
        }

        if (wave.lifetime_ms <= 0.f) {
            pounce_waves_to_remove.push_back(entity);
        }
    }
    for (Entity entity : pounce_waves_to_remove) {
        registry.remove_all_components_of(entity);
    }

    for (Entity projectile_entity : registry.projectiles.entities) {
        if (!registry.motions.has(projectile_entity)) {
            continue;
        }

        Projectile& projectile = registry.projectiles.get(projectile_entity);
        if (projectile.is_boomerang) {
            update_boomerang_projectile(projectile_entity, elapsed_ms);
            if (!registry.projectiles.has(projectile_entity) ||
                !registry.motions.has(projectile_entity)) {
                continue;
            }
        }
        Motion& projectile_motion = registry.motions.get(projectile_entity);

        if (projectile.shadow_entity.is_valid() &&
            registry.motions.has(projectile.shadow_entity)) {
            Motion& shadow_motion = registry.motions.get(projectile.shadow_entity);
            shadow_motion.position = projectile_motion.position + PROJECTILE_SHADOW_OFFSET;
            shadow_motion.angle = projectile_motion.angle;
        }
    }

    std::vector<Entity> flash_done;
    for (uint i = 0; i < registry.hitFlashes.components.size(); ++i) {
        registry.hitFlashes.components[i].duration_ms -= elapsed_ms;
        if (registry.hitFlashes.components[i].duration_ms <= 0.f)
            flash_done.push_back(registry.hitFlashes.entities[i]);
    }
    for (Entity e : flash_done) {
        if (registry.colors.has(e)) {
            vec3 reset_color = {1.f, 1.f, 1.f};
            if (registry.enemies.has(e)) {
                reset_color = registry.enemies.get(e).color;
            }
            registry.colors.get(e) = reset_color;
        }
        registry.hitFlashes.remove(e);
    }

    std::vector<Entity> knockback_done;
    for (uint i = 0; i < registry.knockbacks.components.size(); ++i) {
        Knockback& kb = registry.knockbacks.components[i];
        Entity e = registry.knockbacks.entities[i];
        
        // Handle hurt animation delay
        if (!kb.hurt_anim_played && kb.hurt_anim_delay_ms > 0.f) {
            kb.hurt_anim_delay_ms -= elapsed_ms;
            if (kb.hurt_anim_delay_ms <= 0.f) {
                kb.hurt_anim_played = true;
                // Play hurt animation for boars
                if (registry.enemies.has(e)) {
                    Enemy& edata = registry.enemies.get(e);
                    apply_enemy_animation(e, EnemyAnimationState::HURT,
                                          edata.facing_row);
                }
            }
        }
        
        if (kb.use_eased_motion && registry.motions.has(e)) {
            const float total = std::max(1.f, kb.total_duration_ms);
            const float progress =
                std::clamp(1.f - (kb.duration_ms / total), 0.f, 1.f);
            const float eased_progress =
                progress * progress * progress *
                (progress * (progress * 6.f - 15.f) + 10.f);
            const float speed_factor = 0.82f * (1.f - eased_progress);
            kb.velocity = kb.initial_velocity * speed_factor;
            registry.motions.get(e).velocity = kb.velocity;
            if (registry.aiStates.has(e)) {
                registry.aiStates.get(e).target_velocity = kb.velocity;
            }
        }

        kb.duration_ms -= elapsed_ms;
        
        if (kb.duration_ms <= 0.f) {
            if (kb.stun_duration_ms > 0.f) {
                if (kb.trigger_stun_effects && !kb.stun_effects_started &&
                    registry.motions.has(e)) {
                    Motion& motion = registry.motions.get(e);
                    particle_system.createShieldStunStars(motion.position);
                    particle_system.createShieldStunStatic(motion.position);
                    kb.stun_effects_started = true;
                    kb.stun_effect_emit_ms = 120.f;
                    if (registry.colors.has(e)) {
                        registry.colors.get(e) = {1.f, 1.f, 1.f};
                    }
                }

                kb.stun_duration_ms -= elapsed_ms;
                if (registry.motions.has(e)) {
                    registry.motions.get(e).velocity = {0.f, 0.f};
                }
                if (kb.trigger_stun_effects && kb.stun_effects_started &&
                    registry.motions.has(e)) {
                    kb.stun_effect_emit_ms -= elapsed_ms;
                    while (kb.stun_effect_emit_ms <= 0.f) {
                        particle_system.createShieldStunStatic(
                            registry.motions.get(e).position);
                        kb.stun_effect_emit_ms += 95.f;
                    }
                }
                if (kb.stun_duration_ms <= 0.f) {
                    knockback_done.push_back(e);
                }
            } else {
                knockback_done.push_back(e);
            }
        }
    }
    for (Entity e : knockback_done) {
        if (registry.motions.has(e)) {
            registry.motions.get(e).velocity = {0.f, 0.f};
            if (registry.aiStates.has(e)) {
                registry.aiStates.get(e).target_velocity = {0.f, 0.f};
            }
        }
        if (registry.colors.has(e) && registry.enemies.has(e)) {
            registry.colors.get(e) = registry.enemies.get(e).color;
        }
        registry.knockbacks.remove(e);
    }

    std::vector<Entity> inv_done;
    for (uint i = 0; i < registry.hitInvincibilities.components.size(); ++i) {
        HitInvincibility& inv = registry.hitInvincibilities.components[i];
        inv.duration_ms -= elapsed_ms;
        
        inv.flicker_timer_ms += elapsed_ms;
        if (inv.flicker_timer_ms >= 50.f) {
            inv.flicker_timer_ms -= 50.f;
            inv.flicker_visible = !inv.flicker_visible;
        }
        
        if (inv.duration_ms <= 0.f)
            inv_done.push_back(registry.hitInvincibilities.entities[i]);
    }
    for (Entity e : inv_done)
        registry.hitInvincibilities.remove(e);

    std::vector<Entity> indicator_done;
    for (uint i = 0; i < registry.damageIndicators.components.size(); ++i) {
        DamageIndicator &di = registry.damageIndicators.components[i];
        di.life_ms -= elapsed_ms;
        Entity e = registry.damageIndicators.entities[i];
        if (registry.motions.has(e)) {
            registry.motions.get(e).position.y -= elapsed_ms * 0.03f;
        }
        if (di.life_ms <= 0.f) {
            indicator_done.push_back(e);
        }
    }
    for (Entity e : indicator_done) {
        registry.remove_all_components_of(e);
    }

    std::vector<Entity> dead_entities;
    for (uint i = 0; i < registry.deathTimers.components.size(); ++i) {
        registry.deathTimers.components[i].counter_ms -= elapsed_ms;
        if (registry.deathTimers.components[i].counter_ms <= 0.f)
            dead_entities.push_back(registry.deathTimers.entities[i]);
    }
    for (Entity e : dead_entities) {
        if (registry.projectiles.has(e)) {
            remove_projectile_with_shadow(e);
        } else {
            registry.remove_all_components_of(e);
        }
    }

    for (uint i = 0; i < registry.enemies.components.size(); ++i) {
        Enemy& e = registry.enemies.components[i];
        if (e.is_passive) continue;
        if (e.current_attack_cooldown_ms > 0.f)
            e.current_attack_cooldown_ms = std::max(0.f, e.current_attack_cooldown_ms - elapsed_ms);
        if (e.hp_bar_visible_ms > 0.f)
            e.hp_bar_visible_ms = std::max(0.f, e.hp_bar_visible_ms - elapsed_ms);
    }

    std::vector<Entity> burns_done;
    for (uint i = 0; i < registry.burns.components.size(); ++i) {
        Burn& burn = registry.burns.components[i];
        Entity e = registry.burns.entities[i];
        
        burn.remaining_duration_ms -= elapsed_ms;
        burn.next_damage_timer_ms -= elapsed_ms;

        if (burn.next_damage_timer_ms <= 0.f) {
            burn.next_damage_timer_ms = burn.damage_interval_ms;
            const int tick_damage =
                consume_dot_tick_damage(burn.damage_per_tick, burn.ticks_remaining);
            if (tick_damage <= 0) {
                burns_done.push_back(e);
                continue;
            }
            burn.total_damage_remaining =
                std::max(0, burn.total_damage_remaining - tick_damage);
            
            if (registry.players.has(e)) {
                Player& player = registry.players.get(e);
                if (!player.is_dying) {
                    const int damage_taken =
                        scaled_player_damage_taken(e, tick_damage);
                    player.hp = std::max(0, player.hp - damage_taken);
                    player.time_since_damage_ms = 0.f;
                    player.passive_regen_tick_ms = 0.f;
                    
                    if (registry.motions.has(e)) {
                        create_damage_indicator(registry.motions.get(e).position + vec2{0.f, -18.f}, 
                                                damage_taken, {1.0f, 0.3f, 0.0f});
                    }

                    apply_player_damage_reaction(e, player, {0.f, 0.f}, 0.f);
                }
            } else if (registry.enemies.has(e) && !registry.deathTimers.has(e)) {
                Enemy& enemy = registry.enemies.get(e);
                enemy.current_hp -= tick_damage;
                enemy.hp_bar_visible_ms = 1500.f;

                if (registry.motions.has(e)) {
                    create_damage_indicator(
                        registry.motions.get(e).position + vec2{0.f, -10.f},
                        tick_damage, {1.0f, 0.4f, 0.1f});
                }
                apply_damage_over_time_tint(e, {1.f, 0.35f, 0.35f});

                if (enemy.current_hp <= 0) {
                    handle_enemy_defeat(e, Entity::invalid(), false, 0.f,
                                        {0.f, 0.f}, world_system);
                    burns_done.push_back(e);
                    continue;
                }
            }
        }

        if (burn.remaining_duration_ms <= 0.f) {
            burns_done.push_back(e);
        }
    }
    for (Entity e : burns_done) {
        registry.burns.remove(e);
    }

    std::vector<Entity> poisons_done;
    for (uint i = 0; i < registry.poisons.components.size(); ++i) {
        Poison& poison = registry.poisons.components[i];
        Entity e = registry.poisons.entities[i];

        poison.remaining_duration_ms -= elapsed_ms;
        poison.next_damage_timer_ms -= elapsed_ms;

        if (poison.next_damage_timer_ms <= 0.f) {
            poison.next_damage_timer_ms = poison.damage_interval_ms;
            const int tick_damage = consume_dot_tick_damage(
                poison.damage_per_tick, poison.ticks_remaining);
            if (tick_damage <= 0) {
                poisons_done.push_back(e);
                continue;
            }
            poison.total_damage_remaining =
                std::max(0, poison.total_damage_remaining - tick_damage);
            if (registry.enemies.has(e) && !registry.deathTimers.has(e)) {
                Enemy& enemy = registry.enemies.get(e);
                enemy.current_hp -= tick_damage;
                enemy.hp_bar_visible_ms = 1500.f;

                if (registry.motions.has(e)) {
                    create_damage_indicator(
                        registry.motions.get(e).position + vec2{0.f, -10.f},
                        tick_damage, {0.45f, 0.9f, 0.35f});
                }
                apply_damage_over_time_tint(e, {0.45f, 0.95f, 0.45f});

                if (enemy.current_hp <= 0) {
                    handle_enemy_defeat(e, Entity::invalid(), false, 0.f,
                                        {0.f, 0.f}, world_system);
                    poisons_done.push_back(e);
                    continue;
                }
            }
        }

        if (poison.remaining_duration_ms <= 0.f) {
            poisons_done.push_back(e);
        }
    }
    for (Entity e : poisons_done) {
        registry.poisons.remove(e);
    }

    std::vector<Entity> frost_done;
    for (uint i = 0; i < registry.frostSlows.components.size(); ++i) {
        FrostSlow& slow = registry.frostSlows.components[i];
        slow.remaining_ms -= elapsed_ms;
        if (slow.remaining_ms <= 0.f) {
            frost_done.push_back(registry.frostSlows.entities[i]);
        }
    }
    for (Entity e : frost_done) {
        const vec3 normal_color = registry.frostSlows.get(e).normal_color;
        if (registry.enemies.has(e)) {
            registry.enemies.get(e).color = normal_color;
        }
        registry.frostSlows.remove(e);
        if (registry.colors.has(e)) {
            registry.colors.get(e) = normal_color;
        }
    }
}

void CombatSystem::handle_projectile_collisions(Entity player_entity) {
    if (registry.players.entities.empty()) return;
    Player& player = registry.players.get(player_entity);
    Motion& pm = registry.motions.get(player_entity);

    std::vector<Entity> to_remove;
    for (Entity projectile_entity : registry.projectiles.entities) {
        Projectile& projectile = registry.projectiles.get(projectile_entity);
        Motion& projectile_motion = registry.motions.get(projectile_entity);

        if (projectile.from_player) {
            if (projectile.is_boomerang && projectile.is_returning &&
                entities_collided_this_frame(player_entity, projectile_entity)) {
                to_remove.push_back(projectile_entity);
                continue;
            }

            const vec2 hit_dir = normalized_or(projectile_motion.velocity,
                                               player.attack_aim_dir);
            for (uint i = 0; i < registry.enemies.components.size(); ++i) {
                Entity enemy = registry.enemies.entities[i];
                if (registry.deathTimers.has(enemy)) continue;
                if (registry.hitInvincibilities.has(enemy)) continue;
                if (!registry.motions.has(enemy)) continue;
                if (registry.enemies.get(enemy).current_hp <= 0) continue;

                if (!entities_collided_this_frame(projectile_entity, enemy)) {
                    continue;
                }

                if (projectile.is_boomerang &&
                    projectile_already_hit_enemy(projectile, enemy)) {
                    continue;
                }

                apply_player_hit_to_enemy(player_entity, enemy, projectile.damage,
                                          hit_dir, projectile.knockback_force,
                                          false, 0.f, true,
                                          glm::length(registry.motions.get(enemy).position -
                                                      pm.position),
                                          projectile.enchantments,
                                          render_system, world_system);
                if (projectile.is_boomerang) {
                    mark_projectile_hit_enemy(projectile, enemy);
                }
                if (!projectile.is_boomerang) {
                    to_remove.push_back(projectile_entity);
                }
                break;
            }
        } else {
            if (!registry.hitInvincibilities.has(player_entity) && entities_collided_this_frame(player_entity, projectile_entity)) {
                if (shield_blocks_source(pm, player, projectile_motion.position,
                                         SHIELD_BLOCK_PROJECTILE_RADIUS)) {
                    to_remove.push_back(projectile_entity);
                    continue;
                }

                const int damage_taken =
                    scaled_player_damage_taken(player_entity, projectile.damage);
                player.hp = std::max(0, player.hp - damage_taken);
                player.time_since_damage_ms = 0.f;
                player.passive_regen_tick_ms = 0.f;
                create_damage_indicator(pm.position + vec2{0.f, -18.f}, damage_taken,
                                        PLAYER_DAMAGE_COLOR);
                audioSystem.playSound("playerdamage");

                apply_thorn_reflection(player_entity, projectile.owner_entity, damage_taken, world_system);

                if (render_system) {                    render_system->startScreenShake(100.f, 2.f, 30.f);
                }
                
                registry.hitInvincibilities.emplace(player_entity).duration_ms = 1000.f;

                if (projectile.is_fireball) {
                    apply_burn_to_player(player_entity, projectile.damage);
                }
                if (projectile.is_poison_projectile) {
                    apply_poison_to_player(player_entity, projectile.damage);
                }

                vec2 kb_dir = normalized_or(pm.position - projectile_motion.position,
                                            {1.f, 0.f});
                
                apply_player_damage_reaction(player_entity, player, kb_dir, projectile.knockback_force);

                to_remove.push_back(projectile_entity);
            }
        }
    }
    for (Entity e : to_remove) {
        if (registry.projectiles.has(e)) {
            remove_projectile_with_shadow(e);
        }
    }
}
