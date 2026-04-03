#pragma once
#include <vector>

#include "components.hpp"
#include "tiny_ecs.hpp"

class ECSRegistry {
  // callbacks to remove a particular or all entities in the system
  std::vector<ContainerInterface *> registry_list;

public:
  // Manually created list of all components this game has
  ComponentContainer<DeathTimer> deathTimers;
  ComponentContainer<Motion> motions;
  ComponentContainer<Collision> collisions;
  ComponentContainer<Player> players;
  ComponentContainer<Enemy> enemies;
  ComponentContainer<EnemySpawnOrigin> enemySpawnOrigins;
  ComponentContainer<SpawnZone> spawnZones;
  ComponentContainer<LootDrop> lootDrops;
  ComponentContainer<Mesh *> meshPtrs;
  ComponentContainer<RenderRequest> renderRequests;
  ComponentContainer<ScreenState> screenStates;
  ComponentContainer<DebugComponent> debugComponents;
  ComponentContainer<vec3> colors;
  ComponentContainer<Flower> flowers;
  ComponentContainer<Animation> animations;
  ComponentContainer<SpriteSheet> spriteSheets;
  ComponentContainer<AmbientCritter> ambientCritters;
  ComponentContainer<AIState> aiStates;
  ComponentContainer<Knockback> knockbacks;
  ComponentContainer<HitInvincibility> hitInvincibilities;
  ComponentContainer<HitFlash> hitFlashes;
  ComponentContainer<WeaponHitbox> weaponHitboxes;
  ComponentContainer<Weapon> weapons;
  ComponentContainer<CollisionMesh> collisionMeshes;
  ComponentContainer<Particle> particles;
  ComponentContainer<Healer> healers;
  ComponentContainer<SpecialAbility> specialAbilities;
  ComponentContainer<CloseRangeAttack> closeRangeAttacks;
  ComponentContainer<ChargeAbility> chargeAbilities;
  ComponentContainer<StompAbility> stompAbilities;
  ComponentContainer<LavaRainAbility> lavaRainAbilities;
  ComponentContainer<LavaDrop> lavaDrops;
  ComponentContainer<ShootFireAbility> shootFireAbilities;
  ComponentContainer<DemonBossState> demonBossStates;
  ComponentContainer<SnowballDrop> snowballDrops;
  ComponentContainer<SnowballDropAbility> snowballDropAbilities;
  ComponentContainer<BlizzardAbility> blizzardAbilities;
  ComponentContainer<IceSpikeAbility> iceSpikeAbilities;
  ComponentContainer<PounceAbility> pounceAbilities;
  ComponentContainer<PounceWave> pounceWaves;
  ComponentContainer<IceSpikeHazard> iceSpikeHazards;
  ComponentContainer<SnowGolemBossState> snowGolemBossStates;
  ComponentContainer<BlizzardSlow> blizzardSlows;
  ComponentContainer<FrostSlow> frostSlows;
  ComponentContainer<HealingBeaconState> healingBeaconStates;
  ComponentContainer<SnowGolemBosslingState> snowGolemBosslingStates;
  ComponentContainer<SwordAttack> swordAttacks;
  ComponentContainer<BowAttack> bowAttacks;
  ComponentContainer<SliceEffect> sliceEffects;
  ComponentContainer<DodgeRoll> dodgeRolls;
  ComponentContainer<DodgeRollCooldown> dodgeRollCooldowns;
  ComponentContainer<DamageIndicator> damageIndicators;
  ComponentContainer<Projectile> projectiles;
  ComponentContainer<RenderLayer> renderLayers;
  ComponentContainer<Burn> burns;
  ComponentContainer<Poison> poisons;
  ComponentContainer<TreeEntBossState> treeEntBossStates;
  ComponentContainer<VineBindAbility> vineBindAbilities;
  ComponentContainer<ShootPoisonAbility> shootPoisonAbilities;
  ComponentContainer<VineHazard> vineHazards;
  ComponentContainer<VineBind> vineBinds;

  // constructor that adds all containers for looping over them
  ECSRegistry() {
    registry_list.push_back(&deathTimers);
    registry_list.push_back(&motions);
    registry_list.push_back(&collisions);
    registry_list.push_back(&players);
    registry_list.push_back(&enemies);
    registry_list.push_back(&enemySpawnOrigins);
    registry_list.push_back(&spawnZones);
    registry_list.push_back(&lootDrops);
    registry_list.push_back(&meshPtrs);
    registry_list.push_back(&renderRequests);
    registry_list.push_back(&screenStates);
    registry_list.push_back(&debugComponents);
    registry_list.push_back(&colors);
    registry_list.push_back(&flowers);
    registry_list.push_back(&animations);
    registry_list.push_back(&spriteSheets);
    registry_list.push_back(&ambientCritters);
    registry_list.push_back(&aiStates);
    registry_list.push_back(&knockbacks);
    registry_list.push_back(&hitInvincibilities);
    registry_list.push_back(&hitFlashes);
    registry_list.push_back(&weaponHitboxes);
    registry_list.push_back(&weapons);
    registry_list.push_back(&collisionMeshes);
    registry_list.push_back(&particles);
    registry_list.push_back(&healers);
    registry_list.push_back(&specialAbilities);
    registry_list.push_back(&closeRangeAttacks);
    registry_list.push_back(&chargeAbilities);
    registry_list.push_back(&stompAbilities);
    registry_list.push_back(&lavaRainAbilities);
    registry_list.push_back(&lavaDrops);
    registry_list.push_back(&shootFireAbilities);
    registry_list.push_back(&demonBossStates);
    registry_list.push_back(&snowballDrops);
    registry_list.push_back(&snowballDropAbilities);
    registry_list.push_back(&blizzardAbilities);
    registry_list.push_back(&iceSpikeAbilities);
    registry_list.push_back(&pounceAbilities);
    registry_list.push_back(&pounceWaves);
    registry_list.push_back(&iceSpikeHazards);
    registry_list.push_back(&snowGolemBossStates);
    registry_list.push_back(&blizzardSlows);
    registry_list.push_back(&frostSlows);
    registry_list.push_back(&healingBeaconStates);
    registry_list.push_back(&snowGolemBosslingStates);
    registry_list.push_back(&swordAttacks);
    registry_list.push_back(&bowAttacks);
    registry_list.push_back(&sliceEffects);
    registry_list.push_back(&dodgeRolls);
    registry_list.push_back(&dodgeRollCooldowns);
    registry_list.push_back(&damageIndicators);
    registry_list.push_back(&projectiles);
    registry_list.push_back(&renderLayers);
    registry_list.push_back(&burns);
    registry_list.push_back(&poisons);
    registry_list.push_back(&treeEntBossStates);
    registry_list.push_back(&vineBindAbilities);
    registry_list.push_back(&shootPoisonAbilities);
    registry_list.push_back(&vineHazards);
    registry_list.push_back(&vineBinds);
  }

  void clear_all_components() {
    for (ContainerInterface *reg : registry_list)
      reg->clear();
  }

  void release_unused_component_memory() {
    for (ContainerInterface *reg : registry_list)
      reg->release_unused_memory();
  }

  void list_all_components() {
    printf("Debug info on all registry entries:\n");
    for (ContainerInterface *reg : registry_list)
      if (reg->size() > 0)
        printf("%4d components of type %s\n", (int)reg->size(),
               typeid(*reg).name());
  }

  void list_all_components_of(Entity e) {
    printf("Debug info on components of entity %u:\n", (unsigned int)e);
    for (ContainerInterface *reg : registry_list)
      if (reg->has(e))
        printf("type %s\n", typeid(*reg).name());
  }

  void remove_all_components_of(Entity e) {
    for (ContainerInterface *reg : registry_list)
      reg->remove(e);
  }
};

extern ECSRegistry registry;
