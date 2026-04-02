#pragma once
#include "../ext/stb_image/stb_image.h"
#include "common.hpp"
#include <unordered_map>
#include <vector>

enum class ShopItemType {
    STRENGTH_SCROLL,
    SPEED_SCROLL,
    DEFENSE_SCROLL,
    MAX_HP_SCROLL,
    APPLE,
    CARROT,
    CORN,
    STRAWBERRY,
    THORN_RING,
    GIANT_RING,
    FORTUNE_RING,
    VAMPIRISM_RING,
    RENEWAL_AMULET,
    SOLIDITY_AMULET,
    VITALITY_AMULET,
    AGGRESSION_AMULET,
    COLOSSUS_AMULET,
};

enum class MeleeWeaponType {
  WOOD_SWORD,
  STEEL_SWORD,
  WINDPIERCER,
  STORMFORGED,
  IRON_BAT,
  NIGHTFALL,
  SKULLSPLITTER,
};

enum class ProjectileWeaponType {
  NONE,
  SHIELD,
  IRON_SHIELD,
  TOWER_SHIELD,
  WOOD_BOW,
  HUNTERS_BOW,
  LONGBOW,
  WAR_BOW,
  SWIFT_BOW,
  HEAVY_CROSSBOW,
  BOOMERANG,
};

enum class WeaponEnchantmentType {
  NONE,
  FLAME,
  FROST,
  POISON,
  KNOCKBACK,
  BLOOD,
  PIERCER,
  WIND,
  RETURN,
};

struct WeaponEnchantmentStats {
  float dot_total_damage_ratio = 0.f;
  float effect_duration_ms = 0.f;
  int tick_count = 0;
  float slow_speed_multiplier = 1.f;
  float knockback_multiplier = 1.f;
  float lifesteal_ratio = 0.f;
};

inline WeaponEnchantmentStats get_weapon_enchantment_stats(
    WeaponEnchantmentType type) {
  WeaponEnchantmentStats stats;
  switch (type) {
  case WeaponEnchantmentType::FLAME:
    stats.dot_total_damage_ratio = 0.20f;
    stats.effect_duration_ms = 3000.f;
    stats.tick_count = 3;
    break;
  case WeaponEnchantmentType::FROST:
    stats.effect_duration_ms = 2000.f;
    stats.slow_speed_multiplier = 0.10f;
    break;
  case WeaponEnchantmentType::POISON:
    stats.dot_total_damage_ratio = 0.15f;
    stats.effect_duration_ms = 5000.f;
    stats.tick_count = 5;
    break;
  case WeaponEnchantmentType::KNOCKBACK:
    stats.knockback_multiplier = 1.10f;
    break;
  case WeaponEnchantmentType::BLOOD:
    stats.lifesteal_ratio = 0.06f;
    break;
  case WeaponEnchantmentType::PIERCER:
  case WeaponEnchantmentType::WIND:
  case WeaponEnchantmentType::RETURN:
  case WeaponEnchantmentType::NONE:
    break;
  }

  return stats;
}

struct MeleeWeaponStats {
  const char* name = "Wood Sword";
  int damage = 20;
  float reach = 17.f;
  float knockback_force = 80.f;
  int gold_cost = 0;
};

struct BowWeaponStats {
  const char* name = "Wood Bow";
  int min_damage = 14;
  int max_damage = 14;
  float min_knockback_force = 40.f;
  float max_knockback_force = 40.f;
  float min_arrow_speed = 110.f;
  float max_arrow_speed = 220.f;
  float aim_time_ms = 1000.f;
  int gold_cost = 50;
};

struct BoomerangWeaponStats {
  const char* name = "Boomerang";
  int damage = 14;
  float knockback_force = 10.f;
  float max_distance = 80.f;
  float travel_speed = 260.f;
  float return_acceleration = 520.f;
  float max_return_speed = 320.f;
  float outbound_spin_speed_deg_per_s = 420.f;
  float return_spin_speed_deg_per_s = 900.f;
  float cooldown_ms = 650.f;
  float spawn_offset = 10.f;
  int gold_cost = 50;
  int max_owned = 1;
};

inline MeleeWeaponStats get_melee_weapon_stats(MeleeWeaponType type) {
  switch (type) {
  case MeleeWeaponType::WOOD_SWORD:
    return {"Wood", 20, 15.f, 55.f, 0};
  case MeleeWeaponType::STEEL_SWORD:
    return {"Steel", 34, 17.f, 88.f, 260};
  case MeleeWeaponType::WINDPIERCER:
    return {"Windpiercer", 46, 22.f, 72.f, 520};
  case MeleeWeaponType::STORMFORGED:
    return {"Stormforged", 72, 18.f, 95.f, 980};
  case MeleeWeaponType::IRON_BAT:
    return {"Iron Bat", 58, 14.f, 125.f, 680};
  case MeleeWeaponType::NIGHTFALL:
    return {"Nightfall", 96, 16.f, 105.f, 1480};
  case MeleeWeaponType::SKULLSPLITTER:
    return {"Skullsplitter", 128, 13.f, 90.f, 2400};
  }

  return {};
}

inline bool is_bow_weapon_type(ProjectileWeaponType type) {
  switch (type) {
  case ProjectileWeaponType::WOOD_BOW:
  case ProjectileWeaponType::HUNTERS_BOW:
  case ProjectileWeaponType::LONGBOW:
  case ProjectileWeaponType::WAR_BOW:
  case ProjectileWeaponType::SWIFT_BOW:
  case ProjectileWeaponType::HEAVY_CROSSBOW:
    return true;
  default:
    return false;
  }
}

inline BowWeaponStats get_bow_weapon_stats(ProjectileWeaponType type) {
  switch (type) {
  case ProjectileWeaponType::WOOD_BOW:
    return {"Wood Bow", 10, 18, 35.f, 45.f, 110.f, 220.f, 1000.f, 70};
  case ProjectileWeaponType::HUNTERS_BOW:
    return {"Hunter's Bow", 22, 34, 45.f, 58.f, 165.f, 290.f, 760.f, 260};
  case ProjectileWeaponType::LONGBOW:
    return {"Longbow", 52, 70, 58.f, 78.f, 300.f, 440.f, 1180.f, 980};
  case ProjectileWeaponType::WAR_BOW:
    return {"War Bow", 82, 104, 88.f, 110.f, 235.f, 355.f, 1420.f, 1780};
  case ProjectileWeaponType::SWIFT_BOW:
    return {"Swift Bow", 34, 50, 30.f, 44.f, 260.f, 390.f, 460.f, 620};
  case ProjectileWeaponType::HEAVY_CROSSBOW:
    return {"Heavy Crossbow", 124, 156, 105.f, 132.f, 195.f, 305.f, 1900.f, 2950};
  default:
    return {};
  }
}

inline BoomerangWeaponStats get_boomerang_weapon_stats() {
  return {"Boomerang", 14, 0.f, 92.f, 300.f, 640.f, 380.f, 460.f, 980.f,
          700.f, 12.f, 320, 1};
}

struct ShieldWeaponStats {
  const char* name = "Buckler";
  float hold_ms = 4000.f;
  float recharge_ms_per_sec = 1000.f;
  float exhausted_ms = 1500.f;
  int gold_cost = 0;
};

inline bool is_shield_weapon_type(ProjectileWeaponType type) {
  switch (type) {
  case ProjectileWeaponType::SHIELD:
  case ProjectileWeaponType::IRON_SHIELD:
  case ProjectileWeaponType::TOWER_SHIELD:
    return true;
  default:
    return false;
  }
}

inline ShieldWeaponStats get_shield_weapon_stats(ProjectileWeaponType type) {
  switch (type) {
  case ProjectileWeaponType::SHIELD:
    return {"Buckler", 4000.f, 1000.f, 1500.f, 0};
  case ProjectileWeaponType::IRON_SHIELD:
    return {"Iron Shield", 7000.f, 800.f, 2000.f, 420};
  case ProjectileWeaponType::TOWER_SHIELD:
    return {"Tower Shield", 11000.f, 600.f, 2500.f, 900};
  default:
    return {};
  }
}

struct OwnedMeleeWeapon {
  MeleeWeaponType type = MeleeWeaponType::WOOD_SWORD;
  std::vector<WeaponEnchantmentType> enchantments;
};

struct OwnedProjectileWeapon {
  ProjectileWeaponType type = ProjectileWeaponType::NONE;
  std::vector<WeaponEnchantmentType> enchantments;
};

enum class RingType {
    NONE,
    THORNS,
    GIANT,
    FORTUNE,
    VAMPIRISM
};

enum class NecklaceType {
    NONE,
    RENEWAL,
    SOLIDITY,
    VITALITY,
    AGGRESSION,
    COLUSSUS
};

struct Player {
  int hp = 225;
  int strength_bonus = 0;
  int defense_bonus = 0;
  int speed_bonus = 0;
  int max_hp_bonus = 0;
  int flat_damage_bonus = 0;
  int gold = 0;
  int silver = 0;
  bool health_buf_claimed = false;
  bool damage_buf_claimed = false;
  bool gold_buf_claimed = false;
  bool bow_charge_hint_seen = false;
  bool merchant_intro_seen = false;
  int scroll_strength_count = 0;
  int scroll_speed_count = 0;
  int scroll_defense_count = 0;
  int scroll_max_hp_count = 0;
  int apple_count = 0;
  int carrot_count = 0;
  int corn_count = 0;
  int strawberry_count = 0;
  int tamed_pet_count = 0;
  bool is_attacking = false;
  bool is_dying = false;
  int facing_row = 0;
  bool facing_left = false;
  vec2 attack_aim_dir = {1.f, 0.f};
  int combo_count = 0;
  struct ActiveEffect {
    enum class Type { STRENGTH, SPEED, HP_REGEN };
    Type type = Type::STRENGTH;
    float remaining_ms = 0.f;
    float tick_ms = 0.f;
  };
  std::vector<ActiveEffect> active_effects;
  float time_since_damage_ms = 0.f;
  float passive_regen_tick_ms = 0.f;
  MeleeWeaponType melee = MeleeWeaponType::WOOD_SWORD;
  WeaponEnchantmentType melee_enchantment = WeaponEnchantmentType::NONE;
  std::vector<OwnedMeleeWeapon> owned_melee_weapons;
  bool melee_unlocked = false;
  ProjectileWeaponType projectile = ProjectileWeaponType::NONE;
  ProjectileWeaponType equipped_shield = ProjectileWeaponType::NONE;
  ProjectileWeaponType equipped_bow = ProjectileWeaponType::NONE;
  ProjectileWeaponType equipped_boomerang = ProjectileWeaponType::NONE;
  WeaponEnchantmentType projectile_enchantment = WeaponEnchantmentType::NONE;
  std::vector<OwnedProjectileWeapon> owned_projectile_weapons;
  std::vector<RingType> owned_rings;
  std::vector<NecklaceType> owned_necklaces;
  bool shield_unlocked = false;
  bool bow_unlocked = false;
  bool boomerang_unlocked = false;
  int boomerang_owned = 1;
  bool shield_raised = false;
  float shield_charge_ms = 2200.f;
  float shield_exhausted_ms = 0.f;
  float boomerang_cooldown_ms = 0.f;
  std::vector<Entity> active_boomerangs;
  std::vector<ShopItemType> rings;
};

enum class AttackPhase { WINDUP, HIT, HOLD, DONE };

struct SwordAttack {
  AttackPhase phase = AttackPhase::WINDUP;
  float phase_timer_ms = 0.f;
  vec2 aim_dir = {1.f, 0.f};
  bool hit_triggered = false;
  Entity sword_entity = Entity::invalid();
  Entity slice_entity = Entity::invalid();

  static constexpr float WINDUP_DURATION_MS = 75.f;
  static constexpr float HOLD_DURATION_MS = 250.f;
  static constexpr float SLICE_DURATION_MS = 120.f;
  static constexpr float SWORD_OFFSET_PERPENDICULAR = 12.f;
  static constexpr float SLICE_OFFSET_FORWARD = 11.f;
};

enum class BowAttackPhase { AIMING, RECOVERY };

struct BowAttack {
  BowAttackPhase phase = BowAttackPhase::AIMING;
  float timer_ms = 0.f;
  vec2 aim_dir = {1.f, 0.f};

  float charge_level = 0.f;
  float charge_time_ms = 1500.f;
  int min_damage = 9;
  int max_damage = 20;
  float min_knockback_force = 20.f;
  float max_knockback_force = 80.f;
  float min_arrow_speed = 110.f;
  float max_arrow_speed = 220.f;
  float min_recoil_speed = 30.f;
  float max_recoil_speed = 60.f;
  float min_recoil_duration_ms = 75.f;
  float max_recoil_duration_ms = 150.f;
  static constexpr float MOVE_SPEED_MULTIPLIER = 0.12f;

  static constexpr float ARROW_LIFETIME_MS = 1500.f;
  static constexpr float RECOVERY_DURATION_MS = 400.f;
  static constexpr float BOW_FORWARD_OFFSET = 8.f;
  static constexpr float NOCKED_ARROW_FORWARD_OFFSET = 11.f;
  static constexpr float MAX_ARROW_DRAWBACK_DISTANCE = 5.f;
  static constexpr float PROJECTILE_SPAWN_OFFSET = 11.f;
};

struct SliceEffect {
  float timer_ms = 0.f;
  float total_duration_ms = 120.f;
  int frame_count = 2;
  bool flip_y = false; // alternates based on combo count
};

struct DodgeRoll {
  vec2 direction = {0.f, 0.f};
  float timer_ms = 0.f;
  float total_duration_ms = 250.f;  // 0.25 seconds
  float flicker_timer_ms = 0.f;
  float flicker_interval_ms = 40.f;
  bool flicker_visible = true;
};

struct DodgeRollCooldown {
  float timer_ms = 200.f;  // 0.2 seconds cooldown after roll
};

struct Weapon {
  int damage = 20;
  float reach = 20.f;
  float knockback_force = 80.f;
  WeaponEnchantmentType enchantment = WeaponEnchantmentType::NONE;
  std::vector<WeaponEnchantmentType> enchantments;
};

struct Flower {};

enum EnemyType {
  BOAR,
  MAMA_BOAR,
  HARE,
  FOX,
  FARM_RABBIT,
  FARM_RABBIT_CUB,
  FARM_GOAT,
  FARM_GOATLING,
  FARM_GOOSE,
  FARM_GOSLING,
  PLANT1,
  PLANT2,
  PLANT3,
  ORC1,
  ORC2,
  ORC3,
  TREEENT1,
  TREEENT2,
  TREEENT3,
  DEMON1,
  DEMON2,
  DEMON3,
  DEMON_BOSS,
  GHOST1,
  GHOST2,
  GHOST3,
  GOLEM1,
  GOLEM2,
  GOLEM3,
  SNOW_GOLEM,
  SNOW_GOLEM_BOSSLING,
  BEHOLDER1,
  BEHOLDER2,
  BEHOLDER3,
  SLIME1,
  SLIME2,
  SLIME3,
  BAT,
  HEALING_BEACON
};

enum class ItemType { BOAR_DROP, HARE_DROP, MAMA_BOAR_DROP };

struct EnemyDropEntry {
  ItemType type = ItemType::BOAR_DROP;
  float chance = 0.f;
};

struct Enemy {
  EnemyType etype;
  int max_hp = 100;
  int current_hp = 100;
  int damage = 50;
  float move_speed = 100.f;
  vec2 hitbox_scale = ENEMY_HITBOX_SCALE;
  std::string tag;
  int facing_row = 0;
  float attack_range = 40.f;
  float attack_cooldown_ms = 1000.f;
  float current_attack_cooldown_ms = 0.f;
  float detection_radius = BOAR_AGGRO_RADIUS;
  std::vector<EnemyDropEntry> drop_table;
  float acceleration = 400.f;
  float hp_bar_visible_ms = 0.f;
  bool is_boss = false;
  vec3 color = {1.f, 1.f, 1.f};
  float attack_windup_ms = 250.f;
  float attack_duration_ms = 400.f;
  float attack_animation_timer_ms = 0.f;
  bool attack_damage_applied = false;
  bool has_attack_animation = false;
  bool requires_contact_to_attack = false;
  bool can_damage_player = true;
  bool is_passive = false;
  float knockback_multiplier = 1.f;
};

struct Healer {
    float heal_cooldown_ms = 1000.f;
	float current_heal_cooldown_ms = 0.f;
    float heal_radius = MAMA_BOAR_HEAL_RADIUS;
	float heal_amount = MAMA_BOAR_HEAL_AMOUNT;
};

enum class AbilityType {
  NONE,
  STOMP,
  CHARGE,
  LAVA_RAIN,
  SHOOT_FIRE,
  SNOWBALL_DROP,
  BLIZZARD,
  ICE_SPIKES,
  POUNCE,
  VINE_BIND,
  SHOOT_POISON
};

enum class AbilityPhase { READY, WINDUP, ACTIVE, RECOVERY };

struct SpecialAbility {
    AbilityType current_type = AbilityType::NONE;
	AbilityPhase current_phase = AbilityPhase::READY;
    float curr_phase_timer_ms = 0.f;

	float windup_duration_ms = 1500.f;
	float active_duration_ms = 800.f;
	float recovery_duration_ms = 1000.f;

	// ability randomized between these 2 cooldown values after each use
    float ability_cooldown_low_ms = 3000.f;
    float ability_cooldown_high_ms = 7000.f;
    float current_cooldown_timer = 0.f; // should be a random value
};

struct ChargeAbility {
	float range = 100.f;
	vec2 direction = { 0.f, 0.f };
	float speed = 150.f;
    int damage_bonus = 10;
    bool has_hit_player = false;
};

// not used yet
struct StompAbility {
	float radius = 40.f;
	float knockback_force = 80.f;
};

struct LavaDrop {
    float fall_speed = 300.f;
    vec2 target_pos = { 0.f, 0.f };
    float blast_radius = 20.f;
    int damage = 30;
    float telegraph_timer_ms = 500.f;
    Entity shadow_entity = Entity::invalid();
};

struct LavaRainAbility {
    float next_drop_timer_ms = 0.f;
    float drop_interval_ms = 100.f;
    float drop_radius = 80.f;
    float blast_radius = 20.f;
    int damage = 15;
};

struct ShootFireAbility {
    float fire_speed = 250.f;
    int damage = 15;
    float next_fire_timer_ms = 0.f;
    float fire_interval_ms = 400.f;
};

struct SnowballDrop {
    float fall_speed = 520.f;
    vec2 target_pos = {0.f, 0.f};
    float visual_y_offset = -10.f;
    float blast_radius = 56.f;
    int damage = 24;
    float telegraph_timer_ms = 700.f;
    Entity shadow_entity = Entity::invalid();
};

struct SnowballDropAbility {
    bool spawned_drop = false;
    float blast_radius = 56.f;
    int damage = 24;
};

struct BlizzardAbility {
    float particle_timer_ms = 0.f;
    float particle_interval_ms = 40.f;
    float player_slow_multiplier = 0.45f;
    float linger_duration_ms = 2500.f;
};

struct IceSpikeAbility {
    bool spawned_wave = false;
    float spike_spacing = 28.f;
    float first_rise_delay_ms = 140.f;
    float rise_step_delay_ms = 110.f;
    float active_duration_ms = 500.f;
    float damage_radius = 20.f;
    int damage = 18;
};

struct PounceAbility {
    bool spawned_waves = false;
    float wave_speed = 180.f;
    float wave_radius = 26.f;
    float freeze_duration_ms = 3500.f;
    float freeze_speed_multiplier = 0.18f;
    float knockback_force = 340.f;
    float knockback_duration_ms = 380.f;
};

struct PounceWave {
    vec2 direction = {1.f, 0.f};
    float speed = 180.f;
    float lifetime_ms = 1200.f;
    float hit_radius = 26.f;
    float freeze_duration_ms = 3500.f;
    float freeze_speed_multiplier = 0.18f;
    float knockback_force = 340.f;
    float knockback_duration_ms = 380.f;
    float ripple_timer_ms = 0.f;
    bool hit_player = false;
};

struct IceSpikeHazard {
    float telegraph_timer_ms = 0.f;
    float active_timer_ms = 500.f;
    float damage_radius = 20.f;
    int damage = 18;
    bool damage_applied = false;
    Entity shadow_entity = Entity::invalid();
};

struct Burn {
    float total_duration_ms = 0.f;
    float remaining_duration_ms = 0.f;
    float damage_interval_ms = 0.f;
    float next_damage_timer_ms = 0.f;
    int damage_per_tick = 0;
    int total_damage_remaining = 0;
    int ticks_remaining = 0;
};

struct Poison {
    float total_duration_ms = 0.f;
    float remaining_duration_ms = 0.f;
    float damage_interval_ms = 0.f;
    float next_damage_timer_ms = 0.f;
    int damage_per_tick = 0;
    int total_damage_remaining = 0;
    int ticks_remaining = 0;
    int stack_count = 1;
    int max_stacks = 3;
};

struct FrostSlow {
    float remaining_ms = 0.f;
    float speed_multiplier = 1.f;
    vec3 normal_color = {1.f, 1.f, 1.f};
};

enum class DemonBossPhase { NORMAL, RETREATING, HEALING };

struct DemonBossState {
    DemonBossPhase phase = DemonBossPhase::NORMAL;
    bool heal_used = false;
    bool enraged = false;
    float retreat_repath_timer_ms = 0.f;
    float heal_particle_timer_ms = 0.f;
    float heal_tick_timer_ms = 0.f;
    int heal_ticks_applied = 0;
    float aggressive_special_cooldown_ms = 750.f;
};

struct SnowGolemBossState {
    bool enraged = false;
    float normal_move_speed = 0.f;
    vec3 normal_color = {1.f, 1.f, 1.f};
    float aggressive_special_cooldown_ms = 700.f;
    AbilityType queued_followup_type = AbilityType::NONE;
};

struct BlizzardSlow {
    float remaining_ms = 0.f;
    float speed_multiplier = 0.3f;
};

struct HealingBeaconState {
    float heal_interval_ms = 1000.f;
    float heal_timer_ms = 1000.f;
    int heal_percent_per_tick = 1;
    float tether_particle_interval_ms = 90.f;
    float tether_particle_timer_ms = 0.f;
};

enum class BosslingRole { GUARD, ATTACK, REPAIR };

struct SnowGolemBosslingState {
    Entity beacon_entity = Entity::invalid();
    std::string beacon_name;
    vec2 guard_anchor = {0.f, 0.f};
    float protect_radius = 80.f;
    float repair_radius = 10.f;
    float boss_engage_radius = 140.f;
    float repair_interval_ms = 900.f;
    float repair_timer_ms = 900.f;
    int repair_amount = 8;
    int squad_slot = 0;
    BosslingRole role = BosslingRole::GUARD;
};

struct TreeEntBossState {
    bool enraged = false;
    float normal_move_speed = 0.f;
    vec3 normal_color = {1.f, 1.f, 1.f};
};

struct VineBindAbility {
    bool spawned_hazard = false;
    float bind_radius = 22.f;
    float bind_duration_ms = 2000.f;
    int damage = 12;
};

struct ShootPoisonAbility {
    float poison_speed = 180.f;
    int damage = 14;
    float next_fire_timer_ms = 0.f;
    float fire_interval_ms = 500.f;
};

struct VineHazard {
    float telegraph_timer_ms = 0.f;
    float active_timer_ms = 600.f;
    float bind_radius = 22.f;
    float bind_duration_ms = 2000.f;
    int damage = 12;
    bool bind_applied = false;
    Entity shadow_entity = Entity::invalid();
};

struct VineBind {
    float remaining_ms = 0.f;
    float particle_timer_ms = 0.f;
};

enum class CloseRangeAttackPhase { NONE, APPROACHING, WINDUP, STRIKE, RECOVERY };

struct CloseRangeAttack {
    CloseRangeAttackPhase phase = CloseRangeAttackPhase::NONE;
    float phase_timer_ms = 0.f;
    float windup_duration_ms = 400.f;
    float strike_duration_ms = 300.f;
    float recovery_duration_ms = 400.f;
    float attack_range = 30.f;
    float charge_speed = 200.f;
    vec2 attack_direction = {0.f, 0.f};
    bool has_hit_player = false;
    float attack_hitbox_width = 20.f;
    float attack_hitbox_depth = 18.f;
    float cooldown_ms = 1200.f;
    float current_cooldown_ms = 0.f;
    float strike_start_timer_ms = 0.f;
    bool is_stationary_attack = false;
    float melee_range = 20.f;
};

struct LootDrop {
  ItemType type = ItemType::BOAR_DROP;
};

struct SpawnZone {
  std::string name;
  vec2 top_left = {0.f, 0.f};
  vec2 size = {0.f, 0.f};
};

struct EnemySpawnOrigin {
  std::string source_name;
  EnemyType enemy_type = EnemyType::BOAR;
};

// All data relevant to the shape and motion of entities
struct Motion {
  vec2 position = {0, 0};
  float angle = 0;
  vec2 velocity = {0, 0};
  vec2 scale = {10, 10};
  vec2 hitbox_scale = {1.f, 1.f};
  float render_sort_offset_y = 0.f;
  float linear_damping = 0.f;       // velocity decay rate (0 = no damping)
  bool is_receiving_input = false;  // true when actively receiving movement input
};

// Stucture to store collision information
struct Collision {
  // Note, the first object is stored in the ECS container.entities
  Entity other; // the second object involved in the collision
  Collision(Entity &other) { this->other = other; };
};

// Data structure for toggling debug mode
struct Debug {
  bool in_debug_mode = 0;
  bool in_freeze_mode = 0;
};
extern Debug debugging;

// Sets the brightness of the screen
struct ScreenState {
  float darken_screen_factor = -1;
};

// A struct to refer to debugging graphics in the ECS
struct DebugComponent {
  // Note, an empty struct has size 1
};

// A timer component (can be used for various timed events)
struct DeathTimer {
  float counter_ms = 3000;
};

// Single Vertex Buffer element for non-textured meshes (coloured.vs.glsl &
// chicken.vs.glsl)
struct ColoredVertex {
  vec3 position;
  vec3 color;
};

// Single Vertex Buffer element for textured sprites (textured.vs.glsl)
struct TexturedVertex {
  vec3 position;
  vec2 texcoord;
};

// Mesh datastructure for storing vertex and index buffers
struct Mesh {
  static bool loadFromOBJFile(std::string obj_path,
                              std::vector<ColoredVertex> &out_vertices,
                              std::vector<uint16_t> &out_vertex_indices,
                              vec2 &out_size);
  vec2 original_size = {1, 1};
  std::vector<ColoredVertex> vertices;
  std::vector<uint16_t> vertex_indices;
};

/**
 * The following enumerators represent global identifiers refering to graphic
 * assets. For example TEXTURE_ASSET_ID are the identifiers of each texture
 * currently supported by the system.
 *
 * So, instead of referring to a game asset directly, the game logic just
 * uses these enumerators and the RenderRequest struct to inform the renderer
 * how to structure the next draw command.
 *
 * There are 2 reasons for this:
 *
 * First, game assets such as textures and meshes are large and should not be
 * copied around as this wastes memory and runtime. Thus separating the data
 * from its representation makes the system faster.
 *
 * Second, it is good practice to decouple the game logic from the render logic.
 * Imagine, for example, changing from OpenGL to Vulkan, if the game logic
 * depends on OpenGL semantics it will be much harder to do the switch than if
 * the renderer encapsulates all asset data and the game logic is agnostic to
 * it.
 *
 * The final value in each enumeration is both a way to keep track of how many
 * enums there are, and as a default value to represent uninitialized fields.
 */

enum class TEXTURE_ASSET_ID {
  TILESET_FOREST = 0,
  TILESET_STAIRS_GRASS = TILESET_FOREST + 1,
  TILESET_OBJECTS = TILESET_STAIRS_GRASS + 1,
  PLAYER_IDLE = TILESET_OBJECTS + 1,
  PLAYER_WALK = PLAYER_IDLE + 1,
  PLAYER_ATTACK = PLAYER_WALK + 1,
  PLAYER_DEATH = PLAYER_ATTACK + 1,
  BOAR_WALK = PLAYER_DEATH + 1,
  BOAR_IDLE = BOAR_WALK + 1,
  BOAR_RUN = BOAR_IDLE + 1,
  BOAR_ATTACK = BOAR_RUN + 1,
  BOAR_HURT = BOAR_ATTACK + 1,
  BOAR_DEATH = BOAR_HURT + 1,
  BOAR_DEATH_SHADOW = BOAR_DEATH + 1,
  BOAR_SHADOW = BOAR_DEATH_SHADOW + 1,
  FOX_WALK = BOAR_SHADOW + 1,
  FOX_IDLE = FOX_WALK + 1,
  FOX_RUN = FOX_IDLE + 1,
  FOX_HURT = FOX_RUN + 1,
  FOX_DEATH = FOX_HURT + 1,
  HARE_RUN = FOX_DEATH + 1,
  HARE_DEATH = HARE_RUN + 1,
  PORTAL = HARE_DEATH + 1,
  LOOT_STRENGTH = PORTAL + 1,
  LOOT_SPEED = LOOT_STRENGTH + 1,
  LOOT_HP_REGEN = LOOT_SPEED + 1,
  LOOT_BOAR = LOOT_HP_REGEN + 1,
  LOOT_HARE = LOOT_BOAR + 1,
  LOOT_MAMA_BOAR = LOOT_HARE + 1,
  PLAYER_SHADOW = LOOT_MAMA_BOAR + 1,
  SWORD = PLAYER_SHADOW + 1,
  WOOD_SWORD = SWORD + 1,
  SWORD2 = WOOD_SWORD + 1,
  SWORD3 = SWORD2 + 1,
  SWORD4 = SWORD3 + 1,
  SWORD5 = SWORD4 + 1,
  SWORD6 = SWORD5 + 1,
  IRONBAT = SWORD6 + 1,
  SLICE_ANIM = IRONBAT + 1,
  BLOB1 = SLICE_ANIM + 1,
  BLOB2 = BLOB1 + 1,
  BLOB3 = BLOB2 + 1,
  BLOB4 = BLOB3 + 1,
  COMPASS_ARROW = BLOB4 + 1,
  LIGHTBULB = COMPASS_ARROW + 1,
  BOW1 = LIGHTBULB + 1,
  BOW2 = BOW1 + 1,
  BOW3 = BOW2 + 1,
  BOW4 = BOW3 + 1,
  BOW5 = BOW4 + 1,
  BOW6 = BOW5 + 1,
  BOW7 = BOW6 + 1,
  BOW8 = BOW7 + 1,
  BOW9 = BOW8 + 1,
  BOW10 = BOW9 + 1,
  ARROW = BOW10 + 1,
  ARROW_SHADOW = ARROW + 1,
  BOOMERANG = ARROW_SHADOW + 1,
  SHIELD = BOOMERANG + 1,
  COIN_ICON = SHIELD + 1,
  SILVER_ICON = COIN_ICON + 1,
  FLOWER_REWARD = SILVER_ICON + 1,
  FLOWER_REWARD_PANSY = FLOWER_REWARD + 1,
  FLOWER_REWARD_LILY = FLOWER_REWARD_PANSY + 1,
  FLOWER_REWARD_ROSE = FLOWER_REWARD_LILY + 1,
  FLOWER_BOUQUET = FLOWER_REWARD_ROSE + 1,
  TREEENT3_DEATH_NO_SHADOW = FLOWER_BOUQUET + 1,
  TREEENT3_SHADOW = TREEENT3_DEATH_NO_SHADOW + 1,
  SNOW_GOLEM_DEATH_NO_SHADOW = TREEENT3_SHADOW + 1,
  SNOW_GOLEM_SHADOW = SNOW_GOLEM_DEATH_NO_SHADOW + 1,
  DEMON_BOSS_DEATH_NO_SHADOW = SNOW_GOLEM_SHADOW + 1,
  DEMON_BOSS_SHADOW = DEMON_BOSS_DEATH_NO_SHADOW + 1,
  FARM_RABBIT_SHEET = DEMON_BOSS_SHADOW + 1,
  FARM_RABBIT_CUB_SHEET = FARM_RABBIT_SHEET + 1,
  FARM_GOAT_SHEET = FARM_RABBIT_CUB_SHEET + 1,
  FARM_GOATLING_SHEET = FARM_GOAT_SHEET + 1,
  FARM_GOOSE_SHEET = FARM_GOATLING_SHEET + 1,
  FARM_GOSLING_SHEET = FARM_GOOSE_SHEET + 1,
  CITIZEN4_IDLE = FARM_GOSLING_SHEET + 1,
  CITIZEN4_WALK = CITIZEN4_IDLE + 1,
  CITIZEN4_HEAD = CITIZEN4_WALK + 1,
  PLANT1_IDLE = CITIZEN4_HEAD + 1,
  PLANT1_WALK = PLANT1_IDLE + 1,
  PLANT1_RUN = PLANT1_WALK + 1,
  PLANT1_HURT = PLANT1_RUN + 1,
  PLANT1_DEATH = PLANT1_HURT + 1,
  PLANT1_ATTACK = PLANT1_DEATH + 1,
  PLANT2_IDLE = PLANT1_ATTACK + 1,
  PLANT2_WALK = PLANT2_IDLE + 1,
  PLANT2_RUN = PLANT2_WALK + 1,
  PLANT2_HURT = PLANT2_RUN + 1,
  PLANT2_DEATH = PLANT2_HURT + 1,
  PLANT2_ATTACK = PLANT2_DEATH + 1,
  PLANT3_IDLE = PLANT2_ATTACK + 1,
  PLANT3_WALK = PLANT3_IDLE + 1,
  PLANT3_RUN = PLANT3_WALK + 1,
  PLANT3_HURT = PLANT3_RUN + 1,
  PLANT3_DEATH = PLANT3_HURT + 1,
  PLANT3_ATTACK = PLANT3_DEATH + 1,
  ORC1_IDLE = PLANT3_ATTACK + 1,
  ORC1_WALK = ORC1_IDLE + 1,
  ORC1_RUN = ORC1_WALK + 1,
  ORC1_HURT = ORC1_RUN + 1,
  ORC1_DEATH = ORC1_HURT + 1,
  ORC1_ATTACK = ORC1_DEATH + 1,
  ORC2_IDLE = ORC1_ATTACK + 1,
  ORC2_WALK = ORC2_IDLE + 1,
  ORC2_RUN = ORC2_WALK + 1,
  ORC2_HURT = ORC2_RUN + 1,
  ORC2_DEATH = ORC2_HURT + 1,
  ORC2_ATTACK = ORC2_DEATH + 1,
  ORC3_IDLE = ORC2_ATTACK + 1,
  ORC3_WALK = ORC3_IDLE + 1,
  ORC3_RUN = ORC3_WALK + 1,
  ORC3_HURT = ORC3_RUN + 1,
  ORC3_DEATH = ORC3_HURT + 1,
  ORC3_ATTACK = ORC3_DEATH + 1,
  TREEENT1_IDLE = ORC3_ATTACK + 1,
  TREEENT1_WALK = TREEENT1_IDLE + 1,
  TREEENT1_RUN = TREEENT1_WALK + 1,
  TREEENT1_HURT = TREEENT1_RUN + 1,
  TREEENT1_DEATH = TREEENT1_HURT + 1,
  TREEENT1_ATTACK = TREEENT1_DEATH + 1,
  TREEENT2_IDLE = TREEENT1_ATTACK + 1,
  TREEENT2_WALK = TREEENT2_IDLE + 1,
  TREEENT2_RUN = TREEENT2_WALK + 1,
  TREEENT2_HURT = TREEENT2_RUN + 1,
  TREEENT2_DEATH = TREEENT2_HURT + 1,
  TREEENT2_ATTACK = TREEENT2_DEATH + 1,
  TREEENT3_IDLE = TREEENT2_ATTACK + 1,
  TREEENT3_WALK = TREEENT3_IDLE + 1,
  TREEENT3_RUN = TREEENT3_WALK + 1,
  TREEENT3_HURT = TREEENT3_RUN + 1,
  TREEENT3_DEATH = TREEENT3_HURT + 1,
  TREEENT3_ATTACK = TREEENT3_DEATH + 1,
  DEMON1_IDLE = TREEENT3_ATTACK + 1,
  DEMON1_WALK = DEMON1_IDLE + 1,
  DEMON1_RUN = DEMON1_WALK + 1,
  DEMON1_HURT = DEMON1_RUN + 1,
  DEMON1_DEATH = DEMON1_HURT + 1,
  DEMON1_ATTACK = DEMON1_DEATH + 1,
  DEMON2_IDLE = DEMON1_ATTACK + 1,
  DEMON2_WALK = DEMON2_IDLE + 1,
  DEMON2_RUN = DEMON2_WALK + 1,
  DEMON2_HURT = DEMON2_RUN + 1,
  DEMON2_DEATH = DEMON2_HURT + 1,
  DEMON2_ATTACK = DEMON2_DEATH + 1,
  DEMON3_IDLE = DEMON2_ATTACK + 1,
  DEMON3_WALK = DEMON3_IDLE + 1,
  DEMON3_RUN = DEMON3_WALK + 1,
  DEMON3_HURT = DEMON3_RUN + 1,
  DEMON3_DEATH = DEMON3_HURT + 1,
  DEMON3_ATTACK = DEMON3_DEATH + 1,
  GHOST1_IDLE = DEMON3_ATTACK + 1,
  GHOST1_WALK = GHOST1_IDLE + 1,
  GHOST1_RUN = GHOST1_WALK + 1,
  GHOST1_HURT = GHOST1_RUN + 1,
  GHOST1_DEATH = GHOST1_HURT + 1,
  GHOST1_ATTACK = GHOST1_DEATH + 1,
  GHOST2_IDLE = GHOST1_ATTACK + 1,
  GHOST2_WALK = GHOST2_IDLE + 1,
  GHOST2_RUN = GHOST2_WALK + 1,
  GHOST2_HURT = GHOST2_RUN + 1,
  GHOST2_DEATH = GHOST2_HURT + 1,
  GHOST2_ATTACK = GHOST2_DEATH + 1,
  GHOST3_IDLE = GHOST2_ATTACK + 1,
  GHOST3_WALK = GHOST3_IDLE + 1,
  GHOST3_RUN = GHOST3_WALK + 1,
  GHOST3_HURT = GHOST3_RUN + 1,
  GHOST3_DEATH = GHOST3_HURT + 1,
  GHOST3_ATTACK = GHOST3_DEATH + 1,
  GOLEM1_IDLE = GHOST3_ATTACK + 1,
  GOLEM1_WALK = GOLEM1_IDLE + 1,
  GOLEM1_RUN = GOLEM1_WALK + 1,
  GOLEM1_HURT = GOLEM1_RUN + 1,
  GOLEM1_DEATH = GOLEM1_HURT + 1,
  GOLEM1_ATTACK = GOLEM1_DEATH + 1,
  GOLEM2_IDLE = GOLEM1_ATTACK + 1,
  GOLEM2_WALK = GOLEM2_IDLE + 1,
  GOLEM2_RUN = GOLEM2_WALK + 1,
  GOLEM2_HURT = GOLEM2_RUN + 1,
  GOLEM2_DEATH = GOLEM2_HURT + 1,
  GOLEM2_ATTACK = GOLEM2_DEATH + 1,
  GOLEM3_IDLE = GOLEM2_ATTACK + 1,
  GOLEM3_WALK = GOLEM3_IDLE + 1,
  GOLEM3_RUN = GOLEM3_WALK + 1,
  GOLEM3_HURT = GOLEM3_RUN + 1,
  GOLEM3_DEATH = GOLEM3_HURT + 1,
  GOLEM3_ATTACK = GOLEM3_DEATH + 1,
  BEHOLDER1_IDLE = GOLEM3_ATTACK + 1,
  BEHOLDER1_WALK = BEHOLDER1_IDLE + 1,
  BEHOLDER1_RUN = BEHOLDER1_WALK + 1,
  BEHOLDER1_HURT = BEHOLDER1_RUN + 1,
  BEHOLDER1_DEATH = BEHOLDER1_HURT + 1,
  BEHOLDER1_ATTACK = BEHOLDER1_DEATH + 1,
  BEHOLDER2_IDLE = BEHOLDER1_ATTACK + 1,
  BEHOLDER2_WALK = BEHOLDER2_IDLE + 1,
  BEHOLDER2_RUN = BEHOLDER2_WALK + 1,
  BEHOLDER2_HURT = BEHOLDER2_RUN + 1,
  BEHOLDER2_DEATH = BEHOLDER2_HURT + 1,
  BEHOLDER2_ATTACK = BEHOLDER2_DEATH + 1,
  BEHOLDER3_IDLE = BEHOLDER2_ATTACK + 1,
  BEHOLDER3_WALK = BEHOLDER3_IDLE + 1,
  BEHOLDER3_RUN = BEHOLDER3_WALK + 1,
  BEHOLDER3_HURT = BEHOLDER3_RUN + 1,
  BEHOLDER3_DEATH = BEHOLDER3_HURT + 1,
  BEHOLDER3_ATTACK = BEHOLDER3_DEATH + 1,
  SLIME1_IDLE = BEHOLDER3_ATTACK + 1,
  SLIME1_WALK = SLIME1_IDLE + 1,
  SLIME1_RUN = SLIME1_WALK + 1,
  SLIME1_HURT = SLIME1_RUN + 1,
  SLIME1_DEATH = SLIME1_HURT + 1,
  SLIME1_ATTACK = SLIME1_DEATH + 1,
  SLIME2_IDLE = SLIME1_ATTACK + 1,
  SLIME2_WALK = SLIME2_IDLE + 1,
  SLIME2_RUN = SLIME2_WALK + 1,
  SLIME2_HURT = SLIME2_RUN + 1,
  SLIME2_DEATH = SLIME2_HURT + 1,
  SLIME2_ATTACK = SLIME2_DEATH + 1,
  SLIME3_IDLE = SLIME2_ATTACK + 1,
  SLIME3_WALK = SLIME3_IDLE + 1,
  SLIME3_RUN = SLIME3_WALK + 1,
  SLIME3_HURT = SLIME3_RUN + 1,
  SLIME3_DEATH = SLIME3_HURT + 1,
  SLIME3_ATTACK = SLIME3_DEATH + 1,
  BAT_IDLE = SLIME3_ATTACK + 1,
  BAT_ATTACK = BAT_IDLE + 1,
  BAT_HURT = BAT_ATTACK + 1,
  BAT_DEATH = BAT_HURT + 1,
  SNOWBALL = BAT_DEATH + 1,
  LAVA_RAIN = SNOWBALL + 1,
  SHOOT_FIRE = LAVA_RAIN + 1,
  ICE_SPIKE = SHOOT_FIRE + 1,
  POISON_PROJECTILE = ICE_SPIKE + 1,
  BLACKSMITH_IDLE = POISON_PROJECTILE + 1,
  BLACKSMITH_WALK = BLACKSMITH_IDLE + 1,
  CITIZEN1_IDLE = BLACKSMITH_WALK + 1,
  CITIZEN1_WALK = CITIZEN1_IDLE + 1,
  SHOP_RING_1 = CITIZEN1_WALK + 1,
  SHOP_RING_2 = SHOP_RING_1 + 1,
  SHOP_RING_4 = SHOP_RING_2 + 1,
  SHOP_RING_5 = SHOP_RING_4 + 1,
  SHOP_NECKLACE_1 = SHOP_RING_5 + 1,
  SHOP_NECKLACE_2 = SHOP_NECKLACE_1 + 1,
  SHOP_NECKLACE_3 = SHOP_NECKLACE_2 + 1,
  SHOP_NECKLACE_4 = SHOP_NECKLACE_3 + 1,
  SHOP_NECKLACE_5 = SHOP_NECKLACE_4 + 1,
  SHOP_SCROLL_1 = SHOP_NECKLACE_5 + 1,
  SHOP_SCROLL_2 = SHOP_SCROLL_1 + 1,
  SHOP_SCROLL_3 = SHOP_SCROLL_2 + 1,
  SHOP_SCROLL_4 = SHOP_SCROLL_3 + 1,
  SHOP_PRODUCE_APPLE = SHOP_SCROLL_4 + 1,
  SHOP_PRODUCE_CARROT = SHOP_PRODUCE_APPLE + 1,
  SHOP_PRODUCE_CORN = SHOP_PRODUCE_CARROT + 1,
  SHOP_PRODUCE_STRAWBERRY = SHOP_PRODUCE_CORN + 1,
  TEXTURE_COUNT = SHOP_PRODUCE_STRAWBERRY + 1
};
const int texture_count = (int)TEXTURE_ASSET_ID::TEXTURE_COUNT;

enum class EFFECT_ASSET_ID {
  COLOURED = 0,
  EGG = COLOURED + 1,
  TEXTURED = EGG + 1,
  VIGNETTE = TEXTURED + 1,
  PARTICLE = VIGNETTE + 1,
  EFFECT_COUNT = PARTICLE + 1
};
const int effect_count = (int)EFFECT_ASSET_ID::EFFECT_COUNT;

enum class GEOMETRY_BUFFER_ID {
  SPRITE = 0,
  EGG = SPRITE + 1,
  DEBUG_LINE = EGG + 1,
  LINE = DEBUG_LINE + 1,
  SCREEN_TRIANGLE = LINE + 1,
  GEOMETRY_COUNT = SCREEN_TRIANGLE + 1
};
const int geometry_count = (int)GEOMETRY_BUFFER_ID::GEOMETRY_COUNT;

enum class RenderLayer {
  DEFAULT = 0,
  SHADOW = 1,
  FRONT_OF_PLAYER = 2,
  ABOVE_OBSTACLES_SORTED = 3,
  TOPMOST = 4
};

struct RenderRequest {
  TEXTURE_ASSET_ID used_texture = TEXTURE_ASSET_ID::TEXTURE_COUNT;
  EFFECT_ASSET_ID used_effect = EFFECT_ASSET_ID::EFFECT_COUNT;
  GEOMETRY_BUFFER_ID used_geometry = GEOMETRY_BUFFER_ID::GEOMETRY_COUNT;
};

struct Projectile {
  int damage = 10;
  float knockback_force = 80.f;
  WeaponEnchantmentType enchantment = WeaponEnchantmentType::NONE;
  std::vector<WeaponEnchantmentType> enchantments;
  bool from_player = false;
  bool align_to_velocity = false;
  float spin_speed_deg_per_s = 360.f;
  Entity shadow_entity = Entity::invalid();
  bool is_fireball = false;
  bool is_poison_projectile = false;
  bool is_boomerang = false;
  bool is_returning = false;
  vec2 launch_position = {0.f, 0.f};
  vec2 launch_direction = {1.f, 0.f};
  Entity owner_entity = Entity::invalid();
  float max_distance = 120.f;
  float travel_speed = 180.f;
  float return_acceleration = 320.f;
  float max_return_speed = 220.f;
  float outbound_spin_speed_deg_per_s = 360.f;
  float return_spin_speed_deg_per_s = 720.f;
  std::vector<unsigned int> enemies_hit_outbound;
  std::vector<unsigned int> enemies_hit_return;
};

struct Animation {
  std::vector<TEXTURE_ASSET_ID> frames;
  int current_frame = 0;
  float frame_time_ms = 200.f;
  float elapsed_time_ms = 0.f;
  bool loop = false;
};

struct HitFlash {
  float duration_ms = 175.f;
};

struct Knockback {
  float duration_ms = 300.f;
  float total_duration_ms = 300.f;
  vec2 velocity = {0.f, 0.f};
  vec2 initial_velocity = {0.f, 0.f};
  float stun_duration_ms = 0.f;
  float stun_effect_emit_ms = 0.f;
  float hurt_anim_delay_ms = 0.f;
  bool hurt_anim_played = false;
  bool use_eased_motion = false;
  bool trigger_stun_effects = false;
  bool stun_effects_started = false;
};

struct HitInvincibility {
  float duration_ms = 500.f;
  float flicker_timer_ms = 0.f;
  bool flicker_visible = true;
};

struct WeaponHitbox {
  Entity owner = Entity::invalid();
  bool has_hit = false;
};

struct CollisionMesh {
  std::vector<vec2> vertices;
};

enum class MobState { IDLE, CHASE, RETREATING };

struct AIState {
  MobState state = MobState::IDLE;
  vec2 wander_target = {0.f, 0.f};
  float wander_timer_ms = 0.f;

  std::vector<ivec2> path_tiles;
  Entity target_entity = Entity::invalid();
  ivec2 target_tile = { -1, -1 };

  vec2 last_position = {0.f, 0.f};
  float stuck_check_timer_ms = 350.f;
  bool force_pathfinding = false;
  float hare_timer_ms = 0.f;

  vec2 target_velocity = {0.f, 0.f};

  vec2 last_seen_position = {0.f, 0.f};
  bool has_last_seen_position = false;

  float path_recalc_timer_ms = 0.f;
  float snowball_shoot_timer_ms = 0.f;
  float swarm_phase_timer_ms = 0.f;
  float swarm_orbit_angle = 0.f;
  float swarm_attack_cooldown_ms = 0.f;
  bool swarm_retreating = false;
  vec2 swarm_anchor_position = {0.f, 0.f};
};

struct SpriteSheet {
  int total_rows = 1;
  int total_cols = 1;
  int row = 0;
  int col = 0;
  int frame_count = 1;
  float frame_time_ms = 100.f;
  float elapsed_time_ms = 0.f;
  bool loop = true;
  bool is_finished = false;
  bool flip_x = false;
  bool flip_y = false;
};

struct AmbientCritter {
  TEXTURE_ASSET_ID texture = TEXTURE_ASSET_ID::TEXTURE_COUNT;
  vec2 home_center = {0.f, 0.f};
  vec2 roam_half_extents = {16.f, 12.f};
  vec2 move_goal = {0.f, 0.f};
  float move_speed = 18.f;
  float decision_timer_ms = 0.f;
  float animation_timer_ms = 0.f;
  int total_rows = 16;
  int total_cols = 12;
  int facing_row = 0;
  bool uses_interleaved_columns = true;
  bool use_alt_strip = false;
  bool moving = false;
  bool tamed = false;
  int tamed_follow_slot = -1;
  std::vector<ivec2> path_tiles;
  ivec2 path_target_tile = {-1, -1};
  float path_recalc_timer_ms = 0.f;
  bool force_pathfinding = false;
};

struct Particle {
  float life_ms = 0.f;
  float max_life_ms = 0.f;
  vec3 color = {1.f, 1.f, 1.f};
  vec2 initial_scale = {1.f, 1.f};
  int blob_texture_index = -1;
};

struct DamageIndicator {
  int amount = 0;
  float life_ms = 0.f;
  float max_life_ms = 0.f;
  vec3 color = {1.f, 1.f, 1.f};
};

// Utility functions for components

// Returns the local bounding coordinates scaled by the current size of the
// entity
inline vec2 get_bounding_box(const Motion& motion) {
    // abs is to avoid negative scale due to the facing direction.
    return { abs(motion.scale.x), abs(motion.scale.y) };
}

inline vec2 get_collision_box(const Motion& motion) {
    vec2 box = get_bounding_box(motion);
    box *= motion.hitbox_scale;
    return box;
}
