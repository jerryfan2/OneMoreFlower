#include "world_init.hpp"
#include "common.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include "tilemap_system.hpp"
#include <iostream>

struct EnemySpriteConfig {
  TEXTURE_ASSET_ID texture;
  int total_rows;
  int total_cols;
  int frame_count;
  float frame_time_ms;
};

namespace {
struct EnemyStateSpec {
  TEXTURE_ASSET_ID texture = TEXTURE_ASSET_ID::TEXTURE_COUNT;
  int total_rows = 1;
  int total_cols = 1;
  int frame_count = 1;
  float frame_time_ms = 100.f;
  bool loop = true;
  int start_col = 0;
  const char* path = nullptr;
};

EnemyAnimationConfig to_animation_config(const EnemyStateSpec& spec) {
  if (!spec.path) {
    return {};
  }
  return {spec.texture, spec.total_rows, spec.total_cols, spec.frame_count,
          spec.frame_time_ms, spec.loop, spec.start_col, true};
}

TEXTURE_ASSET_ID texture_offset(TEXTURE_ASSET_ID base, int offset) {
  return static_cast<TEXTURE_ASSET_ID>(static_cast<int>(base) + offset);
}

EnemyStateSpec get_custom_enemy_state_spec(EnemyType etype,
                                           EnemyAnimationState state) {
  switch (etype) {
  case EnemyType::DEMON1:
  case EnemyType::DEMON2:
  case EnemyType::DEMON3:
  case EnemyType::DEMON_BOSS: {
    const int variant = (etype == DEMON_BOSS) ? 3 : (int)etype - (int)EnemyType::DEMON1 + 1;
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {texture_offset(TEXTURE_ASSET_ID::DEMON1_IDLE, (variant - 1) * 6), 4, 4, 4, 110.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/demons/Tiled_files/Demon1_Idle_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/demons/Tiled_files/Demon2_Idle_with_shadow.png" :
                             "textures/sprites/enemies/demons/Tiled_files/Demon3_Idle_with_shadow.png"};
    case EnemyAnimationState::WALK:
      return {texture_offset(TEXTURE_ASSET_ID::DEMON1_WALK, (variant - 1) * 6), 4, 6, 6, 100.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/demons/Tiled_files/Demon1_Walk_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/demons/Tiled_files/Demon2_Walk_with_shadow.png" :
                             "textures/sprites/enemies/demons/Tiled_files/Demon3_Walk_with_shadow.png"};
    case EnemyAnimationState::RUN:
      return {texture_offset(TEXTURE_ASSET_ID::DEMON1_RUN, (variant - 1) * 6), 4, 8, 8, 85.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/demons/Tiled_files/Demon1_Run_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/demons/Tiled_files/Demon2_Run_with_shadow.png" :
                             "textures/sprites/enemies/demons/Tiled_files/Demon3_Run_with_shadow.png"};
    case EnemyAnimationState::HURT:
      return {texture_offset(TEXTURE_ASSET_ID::DEMON1_HURT, (variant - 1) * 6), 4, 4, 4, 90.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/demons/Tiled_files/Demon1_Hurt_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/demons/Tiled_files/Demon2_Hurt_with_shadow.png" :
                             "textures/sprites/enemies/demons/Tiled_files/Demon3_Hurt_with_shadow.png"};
    case EnemyAnimationState::DEATH:
      return {texture_offset(TEXTURE_ASSET_ID::DEMON1_DEATH, (variant - 1) * 6), 4, 13, 13, 120.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/demons/Tiled_files/Demon1_Death_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/demons/Tiled_files/Demon2_Death_with_shadow.png" :
                             "textures/sprites/enemies/demons/Tiled_files/Demon3_Death_with_shadow.png"};
    case EnemyAnimationState::ATTACK:
      return {texture_offset(TEXTURE_ASSET_ID::DEMON1_ATTACK, (variant - 1) * 6), 4, 10, 10, 95.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/demons/Tiled_files/Demon1_Attack_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/demons/Tiled_files/Demon2_Attack_with_shadow.png" :
                             "textures/sprites/enemies/demons/Tiled_files/Demon3_Attack_with_shadow.png"};
    }
    break;
  }
  case EnemyType::GHOST1:
  case EnemyType::GHOST2:
  case EnemyType::GHOST3: {
    const int variant = (int)etype - (int)EnemyType::GHOST1 + 1;
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {texture_offset(TEXTURE_ASSET_ID::GHOST1_IDLE, (variant - 1) * 6), 4, 4, 4, 110.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/ghosts/Tiled_files/Ghost1_Idle_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/ghosts/Tiled_files/Ghost2_Idle_with_shadow.png" :
                             "textures/sprites/enemies/ghosts/Tiled_files/Ghost3_Idle_with_shadow.png"};
    case EnemyAnimationState::WALK:
      return {texture_offset(TEXTURE_ASSET_ID::GHOST1_WALK, (variant - 1) * 6), 4, 6, 6, 100.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/ghosts/Tiled_files/Ghost1_Walk_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/ghosts/Tiled_files/Ghost2_Walk_with_shadow.png" :
                             "textures/sprites/enemies/ghosts/Tiled_files/Ghost3_Walk_with_shadow.png"};
    case EnemyAnimationState::RUN:
      return {texture_offset(TEXTURE_ASSET_ID::GHOST1_RUN, (variant - 1) * 6), 4, 6, 6, 80.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/ghosts/Tiled_files/Ghost1_Run_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/ghosts/Tiled_files/Ghost2_Run_with_shadow.png" :
                             "textures/sprites/enemies/ghosts/Tiled_files/Ghost3_Run_with_shadow.png"};
    case EnemyAnimationState::HURT:
      return {texture_offset(TEXTURE_ASSET_ID::GHOST1_HURT, (variant - 1) * 6), 4, 4, 4, 90.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/ghosts/Tiled_files/Ghost1_Hurt_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/ghosts/Tiled_files/Ghost2_Hurt_with_shadow.png" :
                             "textures/sprites/enemies/ghosts/Tiled_files/Ghost3_Hurt_with_shadow.png"};
    case EnemyAnimationState::DEATH:
      return {texture_offset(TEXTURE_ASSET_ID::GHOST1_DEATH, (variant - 1) * 6), 4, 9, 9, 110.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/ghosts/Tiled_files/Ghost1_Death_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/ghosts/Tiled_files/Ghost2_Death_with_shadow.png" :
                             "textures/sprites/enemies/ghosts/Tiled_files/Ghost3_Death_with_shadow.png"};
    case EnemyAnimationState::ATTACK:
      return {texture_offset(TEXTURE_ASSET_ID::GHOST1_ATTACK, (variant - 1) * 6), 4, 12, 12, 90.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/ghosts/Tiled_files/Ghost1_Attack_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/ghosts/Tiled_files/Ghost2_Attack_with_shadow.png" :
                             "textures/sprites/enemies/ghosts/Tiled_files/Ghost3_Attack_with_shadow.png"};
    }
    break;
  }
  case EnemyType::GOLEM1:
  case EnemyType::GOLEM2:
  case EnemyType::GOLEM3:
  case EnemyType::SNOW_GOLEM:
  case EnemyType::SNOW_GOLEM_BOSSLING: {
    const int variant =
        (etype == EnemyType::SNOW_GOLEM ||
         etype == EnemyType::SNOW_GOLEM_BOSSLING)
            ? 2
            : ((int)etype - (int)EnemyType::GOLEM1 + 1);
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {texture_offset(TEXTURE_ASSET_ID::GOLEM1_IDLE, (variant - 1) * 6), 4, 4, 4, 135.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/golems/Tiled_files/Golem1_Idle_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/golems/Tiled_files/Golem2_Idle_with_shadow.png" :
                             "textures/sprites/enemies/golems/Tiled_files/Golem3_Idle_with_shadow.png"};
    case EnemyAnimationState::WALK:
      return {texture_offset(TEXTURE_ASSET_ID::GOLEM1_WALK, (variant - 1) * 6), 4, 8, 8, 120.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/golems/Tiled_files/Golem1_Walk_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/golems/Tiled_files/Golem2_Walk_with_shadow.png" :
                             "textures/sprites/enemies/golems/Tiled_files/Golem3_Walk_with_shadow.png"};
    case EnemyAnimationState::RUN:
      return {texture_offset(TEXTURE_ASSET_ID::GOLEM1_RUN, (variant - 1) * 6), 4, 8, 8, 100.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/golems/Tiled_files/Golem1_Run_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/golems/Tiled_files/Golem2_Run_with_shadow.png" :
                             "textures/sprites/enemies/golems/Tiled_files/Golem3_Run_with_shadow.png"};
    case EnemyAnimationState::HURT:
      return {texture_offset(TEXTURE_ASSET_ID::GOLEM1_HURT, (variant - 1) * 6), 4, 4, 4, 95.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/golems/Tiled_files/Golem1_Hurt_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/golems/Tiled_files/Golem2_Hurt_with_shadow.png" :
                             "textures/sprites/enemies/golems/Tiled_files/Golem3_Hurt_with_shadow.png"};
    case EnemyAnimationState::DEATH:
      return {texture_offset(TEXTURE_ASSET_ID::GOLEM1_DEATH, (variant - 1) * 6), 4, 8, 8, 125.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/golems/Tiled_files/Golem1_Death_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/golems/Tiled_files/Golem2_Death_with_shadow.png" :
                             "textures/sprites/enemies/golems/Tiled_files/Golem3_Death_with_shadow.png"};
    case EnemyAnimationState::ATTACK:
      return {texture_offset(TEXTURE_ASSET_ID::GOLEM1_ATTACK, (variant - 1) * 6), 4, 9, 9, 105.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/golems/Tiled_files/Golem1_Attack_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/golems/Tiled_files/Golem2_Attack_with_shadow.png" :
                             "textures/sprites/enemies/golems/Tiled_files/Golem3_Attack_with_shadow.png"};
    }
    break;
  }
  case EnemyType::BEHOLDER1:
  case EnemyType::BEHOLDER2:
  case EnemyType::BEHOLDER3: {
    const int variant = (int)etype - (int)EnemyType::BEHOLDER1 + 1;
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {texture_offset(TEXTURE_ASSET_ID::BEHOLDER1_IDLE, (variant - 1) * 6), 4, 12, 12, 110.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/monsters/Tiled_files/Beholder1_Idle_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/monsters/Tiled_files/Beholder2_Idle_with_shadow.png" :
                             "textures/sprites/enemies/monsters/Tiled_files/Beholder3_Idle_with_shadow.png"};
    case EnemyAnimationState::WALK:
      return {texture_offset(TEXTURE_ASSET_ID::BEHOLDER1_WALK, (variant - 1) * 6), 4, 8, 8, 100.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/monsters/Tiled_files/Beholder1_Walk_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/monsters/Tiled_files/Beholder2_Walk_with_shadow.png" :
                             "textures/sprites/enemies/monsters/Tiled_files/Beholder3_Walk_with_shadow.png"};
    case EnemyAnimationState::RUN:
      return {texture_offset(TEXTURE_ASSET_ID::BEHOLDER1_RUN, (variant - 1) * 6), 4, 8, 8, 80.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/monsters/Tiled_files/Beholder1_Run_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/monsters/Tiled_files/Beholder2_Run_with_shadow.png" :
                             "textures/sprites/enemies/monsters/Tiled_files/Beholder3_Run_with_shadow.png"};
    case EnemyAnimationState::HURT:
      return {texture_offset(TEXTURE_ASSET_ID::BEHOLDER1_HURT, (variant - 1) * 6), 4, 6, 6, 90.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/monsters/Tiled_files/Beholder1_Hurt_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/monsters/Tiled_files/Beholder2_Hurt_with_shadow.png" :
                             "textures/sprites/enemies/monsters/Tiled_files/Beholder3_Hurt_with_shadow.png"};
    case EnemyAnimationState::DEATH:
      return {texture_offset(TEXTURE_ASSET_ID::BEHOLDER1_DEATH, (variant - 1) * 6), 4, 9, 9, 110.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/monsters/Tiled_files/Beholder1_Death_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/monsters/Tiled_files/Beholder2_Death_with_shadow.png" :
                             "textures/sprites/enemies/monsters/Tiled_files/Beholder3_Death_with_shadow.png"};
    case EnemyAnimationState::ATTACK:
      return {texture_offset(TEXTURE_ASSET_ID::BEHOLDER1_ATTACK, (variant - 1) * 6), 4, 12, 12, 90.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/monsters/Tiled_files/Beholder1_Attack_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/monsters/Tiled_files/Beholder2_Attack_with_shadow.png" :
                             "textures/sprites/enemies/monsters/Tiled_files/Beholder3_Attack_with_shadow.png"};
    }
    break;
  }
  case EnemyType::PLANT1:
  case EnemyType::PLANT2:
  case EnemyType::PLANT3: {
    const int variant = (int)etype - (int)EnemyType::PLANT1 + 1;
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {texture_offset(TEXTURE_ASSET_ID::PLANT1_IDLE, (variant - 1) * 6), 4, 4, 4, 150.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/plants/Tiled_files/Plant1_Idle_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/plants/Tiled_files/Plant2_Idle_with_shadow.png" :
                             "textures/sprites/enemies/plants/Tiled_files/Plant3_Idle_with_shadow.png"};
    case EnemyAnimationState::WALK:
      return {texture_offset(TEXTURE_ASSET_ID::PLANT1_WALK, (variant - 1) * 6), 4, 6, 6, 120.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/plants/Tiled_files/Plant1_Walk_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/plants/Tiled_files/Plant2_Walk_with_shadow.png" :
                             "textures/sprites/enemies/plants/Tiled_files/Plant3_Walk_with_shadow.png"};
    case EnemyAnimationState::RUN:
      return {texture_offset(TEXTURE_ASSET_ID::PLANT1_RUN, (variant - 1) * 6), 4, 8, 8, 95.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/plants/Tiled_files/Plant1_Run_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/plants/Tiled_files/Plant2_Run_with_shadow.png" :
                             "textures/sprites/enemies/plants/Tiled_files/Plant3_Run_with_shadow.png"};
    case EnemyAnimationState::HURT:
      return {texture_offset(TEXTURE_ASSET_ID::PLANT1_HURT, (variant - 1) * 6), 4, 5, 5, 90.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/plants/Tiled_files/Plant1_Hurt_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/plants/Tiled_files/Plant2_Hurt_with_shadow.png" :
                             "textures/sprites/enemies/plants/Tiled_files/Plant3_Hurt_with_shadow.png"};
    case EnemyAnimationState::DEATH:
      return {texture_offset(TEXTURE_ASSET_ID::PLANT1_DEATH, (variant - 1) * 6), 4, 10, 10, 110.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/plants/Tiled_files/Plant1_Death_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/plants/Tiled_files/Plant2_Death_with_shadow.png" :
                             "textures/sprites/enemies/plants/Tiled_files/Plant3_Death_with_shadow.png"};
    case EnemyAnimationState::ATTACK:
      return {texture_offset(TEXTURE_ASSET_ID::PLANT1_ATTACK, (variant - 1) * 6), 4, 7, 7, 105.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/plants/Tiled_files/Plant1_Attack_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/plants/Tiled_files/Plant2_Attack_with_shadow.png" :
                             "textures/sprites/enemies/plants/Tiled_files/Plant3_Attack_with_shadow.png"};
    }
    break;
  }
  case EnemyType::ORC1:
  case EnemyType::ORC2:
  case EnemyType::ORC3: {
    const int variant = (int)etype - (int)EnemyType::ORC1 + 1;
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {texture_offset(TEXTURE_ASSET_ID::ORC1_IDLE, (variant - 1) * 6), 4, 4, 4, 150.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/orcs/Tiled_files/orc1_idle_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/orcs/Tiled_files/orc2_idle_with_shadow.png" :
                             "textures/sprites/enemies/orcs/Tiled_files/orc3_idle_with_shadow.png"};
    case EnemyAnimationState::WALK:
      return {texture_offset(TEXTURE_ASSET_ID::ORC1_WALK, (variant - 1) * 6), 4, 6, 6, 120.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/orcs/Tiled_files/orc1_walk_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/orcs/Tiled_files/orc2_walk_with_shadow.png" :
                             "textures/sprites/enemies/orcs/Tiled_files/orc3_walk_with_shadow.png"};
    case EnemyAnimationState::RUN:
      return {texture_offset(TEXTURE_ASSET_ID::ORC1_RUN, (variant - 1) * 6), 4, 8, 8, 95.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/orcs/Tiled_files/orc1_run_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/orcs/Tiled_files/orc2_run_with_shadow.png" :
                             "textures/sprites/enemies/orcs/Tiled_files/orc3_run_with_shadow.png"};
    case EnemyAnimationState::HURT:
      return {texture_offset(TEXTURE_ASSET_ID::ORC1_HURT, (variant - 1) * 6), 4, 6, 6, 90.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/orcs/Tiled_files/orc1_hurt_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/orcs/Tiled_files/orc2_hurt_with_shadow.png" :
                             "textures/sprites/enemies/orcs/Tiled_files/orc3_hurt_with_shadow.png"};
    case EnemyAnimationState::DEATH:
      return {texture_offset(TEXTURE_ASSET_ID::ORC1_DEATH, (variant - 1) * 6), 4, 8, 8, 110.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/orcs/Tiled_files/orc1_death_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/orcs/Tiled_files/orc2_death_with_shadow.png" :
                             "textures/sprites/enemies/orcs/Tiled_files/orc3_death_with_shadow.png"};
    case EnemyAnimationState::ATTACK:
      return {texture_offset(TEXTURE_ASSET_ID::ORC1_ATTACK, (variant - 1) * 6), 4, 8, 8, 95.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/orcs/Tiled_files/orc1_attack_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/orcs/Tiled_files/orc2_attack_with_shadow.png" :
                             "textures/sprites/enemies/orcs/Tiled_files/orc3_attack_with_shadow.png"};
    }
    break;
  }
  case EnemyType::TREEENT1:
  case EnemyType::TREEENT2:
  case EnemyType::TREEENT3: {
    const int variant = (int)etype - (int)EnemyType::TREEENT1 + 1;
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {texture_offset(TEXTURE_ASSET_ID::TREEENT1_IDLE, (variant - 1) * 6), 4, 4, 4, 150.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/trees/Tiled_files/Ent1_Idle_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/trees/Tiled_files/Ent2_Idle_with_shadow.png" :
                             "textures/sprites/enemies/trees/Tiled_files/Ent3_Idle_with_shadow.png"};
    case EnemyAnimationState::WALK:
      return {texture_offset(TEXTURE_ASSET_ID::TREEENT1_WALK, (variant - 1) * 6), 4, 6, 6, 120.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/trees/Tiled_files/Ent1_Walk_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/trees/Tiled_files/Ent2_Walk_with_shadow.png" :
                             "textures/sprites/enemies/trees/Tiled_files/Ent3_Walk_with_shadow.png"};
    case EnemyAnimationState::RUN:
      return {texture_offset(TEXTURE_ASSET_ID::TREEENT1_RUN, (variant - 1) * 6), 4, 8, 8, 100.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/trees/Tiled_files/Ent1_Run_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/trees/Tiled_files/Ent2_Run_with_shadow.png" :
                             "textures/sprites/enemies/trees/Tiled_files/Ent3_Run_with_shadow.png"};
    case EnemyAnimationState::HURT:
      return {texture_offset(TEXTURE_ASSET_ID::TREEENT1_HURT, (variant - 1) * 6), 4, 4, 4, 90.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/trees/Tiled_files/Ent1_Hurt_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/trees/Tiled_files/Ent2_Hurt_with_shadow.png" :
                             "textures/sprites/enemies/trees/Tiled_files/Ent3_Hurt_with_shadow.png"};
    case EnemyAnimationState::DEATH:
      return {texture_offset(TEXTURE_ASSET_ID::TREEENT1_DEATH, (variant - 1) * 6), 4, 12, 12, 115.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/trees/Tiled_files/Ent1_Death_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/trees/Tiled_files/Ent2_Death_with_shadow.png" :
                             "textures/sprites/enemies/trees/Tiled_files/Ent3_Death_with_shadow.png"};
    case EnemyAnimationState::ATTACK:
      return {texture_offset(TEXTURE_ASSET_ID::TREEENT1_ATTACK, (variant - 1) * 6), 4, 7, 7, 105.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/trees/Tiled_files/Ent1_Attack_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/trees/Tiled_files/Ent2_Attack_with_shadow.png" :
                             "textures/sprites/enemies/trees/Tiled_files/Ent3_Attack_with_shadow.png"};
    }
    break;
  }
  case EnemyType::SLIME1:
  case EnemyType::SLIME2:
  case EnemyType::SLIME3: {
    const int variant = (int)etype - (int)EnemyType::SLIME1 + 1;
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {texture_offset(TEXTURE_ASSET_ID::SLIME1_IDLE, (variant - 1) * 6), 4, 6, 6, 115.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/slimes/Tiled_files/Slime1_Idle_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/slimes/Tiled_files/Slime2_Idle_with_shadow.png" :
                             "textures/sprites/enemies/slimes/Tiled_files/Slime3_Idle_with_shadow.png"};
    case EnemyAnimationState::WALK:
      return {texture_offset(TEXTURE_ASSET_ID::SLIME1_WALK, (variant - 1) * 6), 4, 8, 8, 105.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/slimes/Tiled_files/Slime1_Walk_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/slimes/Tiled_files/Slime2_Walk_with_shadow.png" :
                             "textures/sprites/enemies/slimes/Tiled_files/Slime3_Walk_with_shadow.png"};
    case EnemyAnimationState::RUN:
      return {texture_offset(TEXTURE_ASSET_ID::SLIME1_RUN, (variant - 1) * 6), 4, 8, 8, 85.f, true, 0,
              variant == 1 ? "textures/sprites/enemies/slimes/Tiled_files/Slime1_Run_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/slimes/Tiled_files/Slime2_Run_with_shadow.png" :
                             "textures/sprites/enemies/slimes/Tiled_files/Slime3_Run_with_shadow.png"};
    case EnemyAnimationState::HURT:
      return {texture_offset(TEXTURE_ASSET_ID::SLIME1_HURT, (variant - 1) * 6), 4, 5, 5, 90.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/slimes/Tiled_files/Slime1_Hurt_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/slimes/Tiled_files/Slime2_Hurt_with_shadow.png" :
                             "textures/sprites/enemies/slimes/Tiled_files/Slime3_Hurt_with_shadow.png"};
    case EnemyAnimationState::DEATH:
      return {texture_offset(TEXTURE_ASSET_ID::SLIME1_DEATH, (variant - 1) * 6),
              4, variant == 1 ? 8 : 10, variant == 1 ? 8 : 10, 110.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/slimes/Tiled_files/Slime1_Death_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/slimes/Tiled_files/Slime2_Death_with_shadow.png" :
                             "textures/sprites/enemies/slimes/Tiled_files/Slime3_Death_with_shadow.png"};
    case EnemyAnimationState::ATTACK:
      return {texture_offset(TEXTURE_ASSET_ID::SLIME1_ATTACK, (variant - 1) * 6),
              4, variant == 3 ? 9 : 10, variant == 3 ? 9 : 10, 90.f, false, 0,
              variant == 1 ? "textures/sprites/enemies/slimes/Tiled_files/Slime1_Attack_with_shadow.png" :
              variant == 2 ? "textures/sprites/enemies/slimes/Tiled_files/Slime2_Attack_with_shadow.png" :
                             "textures/sprites/enemies/slimes/Tiled_files/Slime3_Attack_with_shadow.png"};
    }
    break;
  }
  default:
    break;
  }

  return {};
}
} // namespace

EnemyAnimationConfig get_enemy_animation_config(EnemyType etype,
                                                EnemyAnimationState state) {
  EnemyStateSpec custom_spec = get_custom_enemy_state_spec(etype, state);
  if (custom_spec.path) {
    return to_animation_config(custom_spec);
  }

  switch (etype) {
  case EnemyType::BOAR:
  case EnemyType::MAMA_BOAR:
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {TEXTURE_ASSET_ID::BOAR_IDLE, 4, 4, 4, 150.f, true, 0, true};
    case EnemyAnimationState::WALK:
      return {TEXTURE_ASSET_ID::BOAR_WALK, 4, 6, 6, 120.f, true, 0, true};
    case EnemyAnimationState::RUN:
      return {TEXTURE_ASSET_ID::BOAR_RUN, 4, 5, 5, 80.f, true, 0, true};
    case EnemyAnimationState::HURT:
      return {TEXTURE_ASSET_ID::BOAR_HURT, 4, 4, 4, 75.f, false, 0, true};
    case EnemyAnimationState::DEATH:
      return {TEXTURE_ASSET_ID::BOAR_DEATH_SHADOW, 4, 6, 5, 100.f, false, 2,
              true};
    case EnemyAnimationState::ATTACK:
      return {TEXTURE_ASSET_ID::BOAR_ATTACK, 4, 5, 5, 80.f, false, 0, true};
    }
    break;
  case EnemyType::FOX:
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {TEXTURE_ASSET_ID::FOX_IDLE, 4, 4, 4, 150.f, true, 0, true};
    case EnemyAnimationState::WALK:
      return {TEXTURE_ASSET_ID::FOX_WALK, 4, 6, 6, 120.f, true, 0, true};
    case EnemyAnimationState::RUN:
      return {TEXTURE_ASSET_ID::FOX_RUN, 4, 6, 6, 80.f, true, 0, true};
    case EnemyAnimationState::HURT:
      return {TEXTURE_ASSET_ID::FOX_HURT, 4, 4, 4, 75.f, false, 0, true};
    case EnemyAnimationState::DEATH:
      return {TEXTURE_ASSET_ID::FOX_DEATH, 4, 6, 6, 100.f, false, 0, true};
    default:
      return {};
    }
  case EnemyType::HARE:
    switch (state) {
    case EnemyAnimationState::RUN:
      return {TEXTURE_ASSET_ID::HARE_RUN, 4, 6, 6, 100.f, true, 0, true};
    case EnemyAnimationState::DEATH:
      return {TEXTURE_ASSET_ID::HARE_DEATH, 4, 6, 6, 100.f, false, 0, true};
    default:
      return {};
    }
  case EnemyType::FARM_RABBIT:
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {TEXTURE_ASSET_ID::FARM_RABBIT_SHEET, 8, 6, 4, 190.f, true, 0,
              true};
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return {TEXTURE_ASSET_ID::FARM_RABBIT_SHEET, 8, 6, 6, 160.f, true, 0,
              true};
    default:
      return {};
    }
  case EnemyType::FARM_RABBIT_CUB:
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {TEXTURE_ASSET_ID::FARM_RABBIT_CUB_SHEET, 8, 6, 4, 210.f, true,
              0, true};
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return {TEXTURE_ASSET_ID::FARM_RABBIT_CUB_SHEET, 8, 6, 6, 175.f, true,
              0, true};
    default:
      return {};
    }
  case EnemyType::FARM_GOAT:
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {TEXTURE_ASSET_ID::FARM_GOAT_SHEET, 8, 6, 4, 205.f, true, 0,
              true};
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return {TEXTURE_ASSET_ID::FARM_GOAT_SHEET, 8, 6, 6, 170.f, true, 0,
              true};
    default:
      return {};
    }
  case EnemyType::FARM_GOATLING:
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {TEXTURE_ASSET_ID::FARM_GOATLING_SHEET, 8, 6, 4, 210.f, true, 0,
              true};
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return {TEXTURE_ASSET_ID::FARM_GOATLING_SHEET, 8, 6, 6, 175.f, true, 0,
              true};
    default:
      return {};
    }
  case EnemyType::FARM_GOOSE:
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {TEXTURE_ASSET_ID::FARM_GOOSE_SHEET, 8, 6, 4, 180.f, true, 0,
              true};
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return {TEXTURE_ASSET_ID::FARM_GOOSE_SHEET, 8, 6, 6, 150.f, true, 0,
              true};
    default:
      return {};
    }
  case EnemyType::FARM_GOSLING:
    switch (state) {
    case EnemyAnimationState::IDLE:
      return {TEXTURE_ASSET_ID::FARM_GOSLING_SHEET, 8, 6, 4, 200.f, true, 0,
              true};
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return {TEXTURE_ASSET_ID::FARM_GOSLING_SHEET, 8, 6, 6, 165.f, true, 0,
              true};
    default:
      return {};
    }
  case EnemyType::BAT:
    switch (state) {
    case EnemyAnimationState::IDLE:
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return {TEXTURE_ASSET_ID::BAT_IDLE, 1, 4, 4, 80.f, true, 0, true};
    case EnemyAnimationState::HURT:
      return {TEXTURE_ASSET_ID::BAT_HURT, 1, 4, 4, 70.f, false, 0, true};
    case EnemyAnimationState::DEATH:
      return {TEXTURE_ASSET_ID::BAT_DEATH, 1, 5, 5, 95.f, false, 0, true};
    case EnemyAnimationState::ATTACK:
      return {TEXTURE_ASSET_ID::BAT_ATTACK, 1, 8, 8, 65.f, false, 0, true};
    }
    break;
  default:
    return {};
  }

  return {};
}

std::string get_enemy_texture_asset_path(EnemyType etype,
                                         EnemyAnimationState state) {
  EnemyStateSpec custom_spec = get_custom_enemy_state_spec(etype, state);
  if (custom_spec.path) {
    return custom_spec.path;
  }

  switch (etype) {
  case EnemyType::BOAR:
  case EnemyType::MAMA_BOAR:
    switch (state) {
    case EnemyAnimationState::IDLE:
      return "textures/sprites/animals/PNG/With_Shadow/Boar/Boar_Idle_with_shadow.png";
    case EnemyAnimationState::WALK:
      return "textures/sprites/animals/PNG/With_Shadow/Boar/Boar_Walk_with_shadow.png";
    case EnemyAnimationState::RUN:
      return "textures/sprites/animals/PNG/With_Shadow/Boar/Boar_Run_with_shadow.png";
    case EnemyAnimationState::HURT:
      return "textures/sprites/animals/PNG/With_Shadow/Boar/Boar_Hurt_with_shadow.png";
    case EnemyAnimationState::DEATH:
      return "textures/sprites/animals/PNG/With_Shadow/Boar/Boar_Death_with_shadow.png";
    case EnemyAnimationState::ATTACK:
      return "textures/sprites/animals/PNG/With_Shadow/Boar/Boar_Attack_with_shadow.png";
    }
    break;
  case EnemyType::FOX:
    switch (state) {
    case EnemyAnimationState::IDLE:
      return "textures/sprites/animals/PNG/With_Shadow/Fox/Fox_Idle_with_shadow.png";
    case EnemyAnimationState::WALK:
      return "textures/sprites/animals/PNG/With_Shadow/Fox/Fox_walk_with_shadow.png";
    case EnemyAnimationState::RUN:
      return "textures/sprites/animals/PNG/With_Shadow/Fox/Fox_Run_with_shadow.png";
    case EnemyAnimationState::HURT:
      return "textures/sprites/animals/PNG/With_Shadow/Fox/Fox_Hurt_with_shadow.png";
    case EnemyAnimationState::DEATH:
      return "textures/sprites/animals/PNG/With_Shadow/Fox/Fox_Death_with_shadow.png";
    default:
      return "";
    }
  case EnemyType::HARE:
    switch (state) {
    case EnemyAnimationState::RUN:
      return "textures/sprites/animals/PNG/With_Shadow/Hare/Hare_Run_with_shadow.png";
    case EnemyAnimationState::DEATH:
      return "textures/sprites/animals/PNG/With_Shadow/Hare/Hare_Death_with_shadow.png";
    default:
      return "";
    }
  case EnemyType::FARM_RABBIT:
    switch (state) {
    case EnemyAnimationState::IDLE:
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return "textures/sprites/farm_animals/PNG/With_shadow/Rabbit_with_shadow.png";
    default:
      return "";
    }
  case EnemyType::FARM_RABBIT_CUB:
    switch (state) {
    case EnemyAnimationState::IDLE:
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return "textures/sprites/farm_animals/PNG/With_shadow/Rabbit_cub_with_shadow.png";
    default:
      return "";
    }
  case EnemyType::FARM_GOAT:
    switch (state) {
    case EnemyAnimationState::IDLE:
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return "textures/sprites/farm_animals/PNG/With_shadow/Goat_with_shadow.png";
    default:
      return "";
    }
  case EnemyType::FARM_GOATLING:
    switch (state) {
    case EnemyAnimationState::IDLE:
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return "textures/sprites/farm_animals/PNG/With_shadow/Goatling_with_shadow.png";
    default:
      return "";
    }
  case EnemyType::FARM_GOOSE:
    switch (state) {
    case EnemyAnimationState::IDLE:
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return "textures/sprites/farm_animals/PNG/With_shadow/Goose_with_shadow.png";
    default:
      return "";
    }
  case EnemyType::FARM_GOSLING:
    switch (state) {
    case EnemyAnimationState::IDLE:
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return "textures/sprites/farm_animals/PNG/With_shadow/Gosling_with_shadow.png";
    default:
      return "";
    }
  case EnemyType::BAT:
    switch (state) {
    case EnemyAnimationState::IDLE:
    case EnemyAnimationState::WALK:
    case EnemyAnimationState::RUN:
      return "textures/sprites/enemies/Bat/Idle/SimpleEnemies Bat_Idle Spritesheet.png";
    case EnemyAnimationState::HURT:
      return "textures/sprites/enemies/Bat/Hit/SimpleEnemies Bat_Hit Spritesheet.png";
    case EnemyAnimationState::DEATH:
      return "textures/sprites/enemies/Bat/Death/SimpleEnemies Bat_Death Spritesheet.png";
    case EnemyAnimationState::ATTACK:
      return "textures/sprites/enemies/Bat/Attack/SimpleEnemies Bat_Attack Spritesheet.png";
    }
    break;
  default:
    return "";
  }

  return "";
}

static EnemySpriteConfig get_enemy_sprite_config(EnemyType etype) {
  EnemyAnimationConfig idle_cfg =
      get_enemy_animation_config(etype, EnemyAnimationState::IDLE);
  EnemyAnimationConfig run_cfg =
      get_enemy_animation_config(etype, EnemyAnimationState::RUN);
  EnemyAnimationConfig cfg = idle_cfg.available ? idle_cfg : run_cfg;
  return {cfg.texture, cfg.total_rows, cfg.total_cols, cfg.frame_count,
          cfg.frame_time_ms};
}

Enemy get_mob_default_stats(EnemyType etype) {
  auto make_enemy = [&](EnemyType type, int max_hp, int damage, float move_speed,
                        vec2 hitbox_scale, float attack_range,
                        float attack_cooldown_ms, float detection_radius,
                        float acceleration, int level, int base_exp, bool is_boss,
                        float attack_windup_ms, float attack_duration_ms,
                        bool has_attack_animation,
                        bool requires_contact_to_attack,
                        bool can_damage_player, bool is_passive,
                        float knockback_multiplier) {
    (void)level;
    (void)base_exp;
    Enemy enemy{};
    enemy.etype = type;
    enemy.max_hp = max_hp;
    enemy.current_hp = max_hp;
    enemy.damage = damage;
    enemy.move_speed = move_speed;
    enemy.hitbox_scale = hitbox_scale;
    enemy.attack_range = attack_range;
    enemy.attack_cooldown_ms = attack_cooldown_ms;
    enemy.current_attack_cooldown_ms = 0.f;
    enemy.detection_radius = detection_radius;
    enemy.acceleration = acceleration;
    enemy.hp_bar_visible_ms = 0.f;
    enemy.is_boss = is_boss;
    enemy.color = (type == EnemyType::SNOW_GOLEM) ? vec3(1.0f, 1.0f, 1.0f) : vec3(1.0f, 1.0f, 1.0f);
    enemy.attack_windup_ms = attack_windup_ms;
    enemy.attack_duration_ms = attack_duration_ms;
    enemy.attack_animation_timer_ms = 0.f;
    enemy.attack_damage_applied = false;
    enemy.has_attack_animation = has_attack_animation;
    enemy.requires_contact_to_attack = requires_contact_to_attack;
    enemy.can_damage_player = can_damage_player;
    enemy.is_passive = is_passive;
    enemy.knockback_multiplier = knockback_multiplier;
    return enemy;
  };

  switch (etype) {
  case EnemyType::BOAR:
    return make_enemy(EnemyType::BOAR, 55, 9, 45.f, BOAR_HITBOX_SCALE, 18.f,
                      900.f, BOAR_AGGRO_RADIUS, 400.f, 2, 12, false, 180.f,
                      400.f, true, false, true, false, 1.f);
  case EnemyType::MAMA_BOAR:
    return make_enemy(EnemyType::MAMA_BOAR, 260, 13, 30.f,
                      MAMA_BOAR_HITBOX_SCALE, 30.f, 1500.f,
                      BOSS_AGGRO_RADIUS, 400.f, 6, 40, true, 220.f,
                      420.f, true, false, true, false, 0.25f);
  case EnemyType::FOX:
    return make_enemy(EnemyType::FOX, 70, 12, 70.f, {0.55f, 0.55f}, 24.f,
                      700.f, BOAR_AGGRO_RADIUS, 400.f, 4, 24, false, 170.f,
                      320.f, false, false, true, false, 1.f);
  case EnemyType::HARE:
    return make_enemy(EnemyType::HARE, 10, 10, 250.f, {0.25f, 0.25f}, 30.f,
                      2000.f, 0.f, 400.f, 1, 6, false, 0.f, 0.f, false, true,
                      false, true, 1.f);
  case EnemyType::FARM_RABBIT:
    return make_enemy(etype, 18, 0, 28.f, {0.45f, 0.35f}, 0.f, 5000.f, 0.f,
                      150.f, 1, 0, false, 0.f, 0.f, false, true, false, true,
                      1.f);
  case EnemyType::FARM_RABBIT_CUB:
    return make_enemy(etype, 14, 0, 26.f, {0.4f, 0.32f}, 0.f, 5000.f, 0.f,
                      145.f, 1, 0, false, 0.f, 0.f, false, true, false, true,
                      1.f);
  case EnemyType::FARM_GOAT:
    return make_enemy(etype, 26, 0, 20.f, {0.5f, 0.4f}, 0.f, 5000.f, 0.f,
                      120.f, 1, 0, false, 0.f, 0.f, false, true, false, true,
                      1.f);
  case EnemyType::FARM_GOATLING:
    return make_enemy(etype, 18, 0, 22.f, {0.45f, 0.36f}, 0.f, 5000.f, 0.f,
                      130.f, 1, 0, false, 0.f, 0.f, false, true, false, true,
                      1.f);
  case EnemyType::FARM_GOOSE:
    return make_enemy(etype, 20, 0, 24.f, {0.48f, 0.38f}, 0.f, 5000.f, 0.f,
                      135.f, 1, 0, false, 0.f, 0.f, false, true, false, true,
                      1.f);
  case EnemyType::FARM_GOSLING:
    return make_enemy(etype, 14, 0, 23.f, {0.42f, 0.34f}, 0.f, 5000.f, 0.f,
                      135.f, 1, 0, false, 0.f, 0.f, false, true, false, true,
                      1.f);
  case EnemyType::PLANT1:
  case EnemyType::PLANT2:
  case EnemyType::PLANT3:
    if (etype == EnemyType::PLANT1)
      return make_enemy(etype, 60, 10, 48.f, {0.3f, 0.4f}, 20.f, 950.f,
                        BOAR_AGGRO_RADIUS, 400.f, 4, 26, false, 170.f, 340.f,
                        true, true, true, false, 0.9f);
    if (etype == EnemyType::PLANT2)
      return make_enemy(etype, 70, 12, 50.f, {0.3f, 0.4f}, 21.f, 950.f,
                        BOAR_AGGRO_RADIUS, 400.f, 5, 32, false, 170.f, 340.f,
                        true, true, true, false, 0.9f);
    return make_enemy(etype, 80, 14, 52.f, {0.3f, 0.4f}, 22.f, 950.f,
                      BOAR_AGGRO_RADIUS, 400.f, 6, 40, false, 180.f, 360.f,
                      true, true, true, false, 0.85f);
  case EnemyType::ORC1:
  case EnemyType::ORC2:
  case EnemyType::ORC3:
    if (etype == EnemyType::ORC1)
      return make_enemy(etype, 95, 14, 58.f, {0.3f, 0.4f}, 22.f, 900.f,
                        BOAR_AGGRO_RADIUS, 420.f, 5, 34, false, 170.f, 340.f,
                        true, true, true, false, 0.8f);
    if (etype == EnemyType::ORC2)
      return make_enemy(etype, 100, 17, 60.f, {0.3f, 0.4f}, 23.f, 900.f,
                        BOAR_AGGRO_RADIUS, 420.f, 6, 44, false, 180.f, 350.f,
                        true, true, true, false, 0.75f);
    return make_enemy(etype, 105, 20, 62.f, {0.3f, 0.4f}, 24.f, 900.f,
                      BOAR_AGGRO_RADIUS, 420.f, 7, 56, false, 180.f, 360.f,
                      true, true, true, false, 0.7f);
  case EnemyType::TREEENT1:
  case EnemyType::TREEENT2:
  case EnemyType::TREEENT3:
    if (etype == EnemyType::TREEENT1)
      return make_enemy(etype, 130, 13, 34.f, {0.25f, 0.25f}, 28.f, 1200.f,
                        BOAR_AGGRO_RADIUS, 360.f, 6, 46, false, 220.f, 420.f,
                        true, true, true, false, 0.55f);
    if (etype == EnemyType::TREEENT2)
      return make_enemy(etype, 145, 16, 34.f, {0.25f, 0.25f}, 30.f, 1200.f,
                        BOAR_AGGRO_RADIUS, 360.f, 7, 58, false, 230.f, 430.f,
                        true, true, true, false, 0.5f);
    return make_enemy(etype, 430, 16, 30.f, {0.25f, 0.25f}, 32.f, 1200.f,
                      BOSS_AGGRO_RADIUS, 360.f, 7, 70, true, 240.f, 440.f,
                      true, true, true, false, 0.45f);
  case EnemyType::DEMON1:
  case EnemyType::DEMON2:
  case EnemyType::DEMON3:
    if (etype == EnemyType::DEMON1)
      return make_enemy(etype, 170, 24, 65.f, {0.2f, 0.2f}, 20.f, 1000.f,
                        BOAR_AGGRO_RADIUS, 400.f, 7, 45, false, 180.f, 420.f,
                        true, true, true, false, 0.35f);
    if (etype == EnemyType::DEMON2)
      return make_enemy(etype, 215, 28, 65.f, {0.2f, 0.2f}, 22.f, 1000.f,
                        BOAR_AGGRO_RADIUS, 400.f, 8, 55, false, 180.f, 420.f,
                        true, true, true, false, 0.35f);
    return make_enemy(etype, 270, 32, 65.f, {0.2f, 0.2f}, 22.f, 1000.f,
                      BOAR_AGGRO_RADIUS, 400.f, 9, 65, false, 180.f, 420.f,
                      true, true, true, false, 0.35f);
  case EnemyType::DEMON_BOSS:
      return make_enemy(etype, 1320, 24, 45.f, { 0.2f, 0.2f }, 35.f, 1500.f,
                        BOSS_AGGRO_RADIUS, 400.f, 12, 90, true, 250.f, 450.f,
                        true, true, true, false, 0.4f);
  case EnemyType::GHOST1:
  case EnemyType::GHOST2:
  case EnemyType::GHOST3:
    if (etype == EnemyType::GHOST1)
      return make_enemy(etype, 200, 28, 55.f, {0.25f, 0.35f}, 22.f, 850.f,
                        BOAR_AGGRO_RADIUS, 400.f, 10, 62, false, 160.f, 320.f,
                        true, true, true, false, 1.f);
    if (etype == EnemyType::GHOST2)
      return make_enemy(etype, 290, 38, 55.f, {0.25f, 0.35f}, 22.f, 850.f,
                        BOAR_AGGRO_RADIUS, 400.f, 12, 82, false, 160.f, 320.f,
                        true, true, true, false, 1.f);
    return make_enemy(etype, 380, 46, 55.f, {0.25f, 0.35f}, 22.f, 850.f,
                      BOAR_AGGRO_RADIUS, 400.f, 13, 98, false, 160.f, 320.f,
                      true, true, true, false, 1.f);
  case EnemyType::GOLEM1:
  case EnemyType::GOLEM2:
  case EnemyType::GOLEM3:
    if (etype == EnemyType::GOLEM1)
      return make_enemy(etype, 420, 30, 20.f, {0.2f, 0.3f}, 40.f, 2000.f,
                        BOAR_AGGRO_RADIUS, 350.f, 12, 70, false, 220.f, 460.f,
                        true, true, true, false, 0.2f);
    if (etype == EnemyType::GOLEM2)
      return make_enemy(etype, 600, 38, 20.f, {0.2f, 0.3f}, 40.f, 2000.f,
                        BOAR_AGGRO_RADIUS, 350.f, 14, 90, false, 220.f, 460.f,
                        true, true, true, false, 0.2f);
    return make_enemy(etype, 760, 46, 20.f, {0.2f, 0.3f}, 40.f, 2000.f,
                      BOAR_AGGRO_RADIUS, 350.f, 14, 110, false, 220.f, 460.f,
                      true, true, true, false, 0.2f);
  case EnemyType::SNOW_GOLEM:
    return make_enemy(etype, 1280, 32, 22.f, {0.2f, 0.3f}, 42.f, 1800.f,
                      BOSS_AGGRO_RADIUS, 350.f, 15, 145, true, 220.f, 460.f,
                      true, true, true, false, 0.2f);
  case EnemyType::SNOW_GOLEM_BOSSLING:
    return make_enemy(etype, 180, 20, 30.f, {0.25f, 0.32f}, 28.f, 1200.f,
                      0.f, 420.f, 9, 75, false, 180.f, 340.f, true, true,
                      true, false, 0.65f);
  case EnemyType::BEHOLDER1:
  case EnemyType::BEHOLDER2:
  case EnemyType::BEHOLDER3:
    if (etype == EnemyType::BEHOLDER1)
      return make_enemy(etype, 180, 22, 70.f, {0.4f, 0.4f}, 20.f, 900.f,
                        BOAR_AGGRO_RADIUS, 400.f, 8, 52, false, 170.f, 340.f,
                        true, true, true, false, 0.35f);
    if (etype == EnemyType::BEHOLDER2)
      return make_enemy(etype, 255, 28, 70.f, {0.4f, 0.4f}, 22.f, 900.f,
                        BOAR_AGGRO_RADIUS, 400.f, 10, 68, false, 170.f, 340.f,
                        true, true, true, false, 0.35f);
    return make_enemy(etype, 320, 34, 70.f, {0.4f, 0.4f}, 22.f, 900.f,
                      BOAR_AGGRO_RADIUS, 400.f, 11, 82, false, 170.f, 340.f,
                      true, true, true, false, 0.35f);
  case EnemyType::SLIME1:
  case EnemyType::SLIME2:
  case EnemyType::SLIME3:
    if (etype == EnemyType::SLIME1)
      return make_enemy(etype, 230, 24, 55.f, {0.2f, 0.2f}, 20.f, 950.f,
                        BOAR_AGGRO_RADIUS, 400.f, 9, 58, false, 150.f, 300.f,
                        true, true, true, false, 1.f);
    if (etype == EnemyType::SLIME2)
      return make_enemy(etype, 320, 30, 55.f, {0.2f, 0.2f}, 20.f, 950.f,
                        BOAR_AGGRO_RADIUS, 400.f, 11, 76, false, 150.f, 300.f,
                        true, true, true, false, 1.f);
    return make_enemy(etype, 410, 36, 55.f, {0.2f, 0.2f}, 20.f, 950.f,
                      BOAR_AGGRO_RADIUS, 400.f, 12, 92, false, 150.f, 300.f,
                      true, true, true, false, 1.f);
  case EnemyType::BAT:
    return make_enemy(etype, 45, 16, 135.f, {0.3f, 0.3f}, 16.f, 850.f,
                      210.f, 620.f, 7, 30, false, 120.f, 260.f, true, false,
                      true, false, 1.f);
  case EnemyType::HEALING_BEACON:
    return make_enemy(etype, 320, 0, 0.f, {1.f, 1.f}, 0.f, 0.f,
                      0.f, 0.f, 10, 0, false, 0.f, 0.f, false, false,
                      false, true, 0.f);
  default:
    return make_enemy(EnemyType::BOAR, 40, 6, 45.f, BOAR_HITBOX_SCALE, 18.f,
                      900.f, BOAR_AGGRO_RADIUS, 400.f, 2, 12, false, 180.f,
                      400.f, true, false, true, false, 1.f);
  }
}

static Entity createColoredRect(vec2 position, vec2 scale, vec3 color) {
  Entity entity = Entity();

  registry.renderRequests.insert(entity, {TEXTURE_ASSET_ID::TEXTURE_COUNT,
                                          EFFECT_ASSET_ID::EGG,
                                          GEOMETRY_BUFFER_ID::DEBUG_LINE});

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0, 0};
  motion.position = position;
  motion.scale = scale;

  registry.colors.emplace(entity, color);

  return entity;
}

Entity createFireProjectile(vec2 position, vec2 velocity, int damage) {
    Entity entity = Entity();

    registry.renderRequests.insert(
        entity,
        { TEXTURE_ASSET_ID::SHOOT_FIRE, EFFECT_ASSET_ID::TEXTURED, GEOMETRY_BUFFER_ID::SPRITE });
    registry.renderLayers.emplace(entity, RenderLayer::TOPMOST);

    Motion& motion = registry.motions.emplace(entity);
    motion.position = position;
    motion.velocity = velocity;
    motion.scale = { 12.f, 12.f };
    motion.hitbox_scale = { 0.7f, 0.7f };
    motion.angle = std::atan2(velocity.y, velocity.x) * 180.f / (float)M_PI;

    Projectile& projectile = registry.projectiles.emplace(entity);
    projectile.damage = damage;
    projectile.knockback_force = 110.f;
    projectile.from_player = false;
    projectile.align_to_velocity = true;
    projectile.spin_speed_deg_per_s = 0.f;
    projectile.is_fireball = true;

    registry.deathTimers.emplace(entity, DeathTimer{ 3000.f });

    return entity;
}

Entity createPoisonProjectile(vec2 position, vec2 velocity, int damage) {
    Entity entity = Entity();

    registry.renderRequests.insert(
        entity,
        { TEXTURE_ASSET_ID::POISON_PROJECTILE, EFFECT_ASSET_ID::TEXTURED, GEOMETRY_BUFFER_ID::SPRITE });
    registry.renderLayers.emplace(entity, RenderLayer::TOPMOST);

    Motion& motion = registry.motions.emplace(entity);
    motion.position = position;
    motion.velocity = velocity;
    motion.scale = { 12.f, 12.f };
    motion.hitbox_scale = { 0.7f, 0.7f };
    motion.angle = std::atan2(velocity.y, velocity.x) * 180.f / (float)M_PI;

    Projectile& projectile = registry.projectiles.emplace(entity);
    projectile.damage = damage;
    projectile.knockback_force = 80.f;
    projectile.from_player = false;
    projectile.align_to_velocity = true;
    projectile.spin_speed_deg_per_s = 0.f;
    projectile.is_poison_projectile = true;

    registry.colors.emplace(entity, vec3(0.3f, 0.9f, 0.2f));
    registry.deathTimers.emplace(entity, DeathTimer{ 4000.f });

    return entity;
}

Entity createVineHazard(vec2 target_pos, float telegraph_ms, float active_ms,
                        float bind_radius, float bind_duration_ms, int damage) {
    Entity entity = Entity();

    registry.renderRequests.insert(
        entity,
        { TEXTURE_ASSET_ID::PLAYER_SHADOW, EFFECT_ASSET_ID::TEXTURED, GEOMETRY_BUFFER_ID::SPRITE });
    registry.renderLayers.emplace(entity, RenderLayer::SHADOW);
    registry.colors.emplace(entity, vec3(0.2f, 0.7f, 0.1f));

    VineHazard& hazard = registry.vineHazards.emplace(entity);
    hazard.telegraph_timer_ms = telegraph_ms;
    hazard.active_timer_ms = active_ms;
    hazard.bind_radius = bind_radius;
    hazard.bind_duration_ms = bind_duration_ms;
    hazard.damage = damage;
    hazard.bind_applied = false;

    Motion& motion = registry.motions.emplace(entity);
    motion.position = target_pos;
    motion.velocity = { 0.f, 0.f };
    motion.scale = { 6.f, 3.f };

    Entity shadow = Entity();
    registry.renderRequests.insert(
        shadow,
        { TEXTURE_ASSET_ID::PLAYER_SHADOW, EFFECT_ASSET_ID::TEXTURED, GEOMETRY_BUFFER_ID::SPRITE });
    registry.renderLayers.emplace(shadow, RenderLayer::SHADOW);
    registry.colors.emplace(shadow, vec3(0.15f, 0.55f, 0.05f));
    hazard.shadow_entity = shadow;

    Motion& shadow_motion = registry.motions.emplace(shadow);
    shadow_motion.position = target_pos;
    shadow_motion.velocity = { 0.f, 0.f };
    shadow_motion.scale = { 18.f, 6.f };

    return entity;
}

Entity createTreeEntBoss(vec2 position, vec2 size, vec3 color,
    const Enemy& enemy_data,
    const std::string& spawn_source_name) {
    Entity entity = createEnemy(position, size, color, enemy_data, spawn_source_name);
    SpecialAbility& specialAbility = registry.specialAbilities.emplace(entity);
    specialAbility.windup_duration_ms = 600.f;
    specialAbility.active_duration_ms = 1200.f;
    specialAbility.recovery_duration_ms = 600.f;
    specialAbility.ability_cooldown_low_ms = 3000.f;
    specialAbility.ability_cooldown_high_ms = 5500.f;
    registry.vineBindAbilities.emplace(entity);
    registry.shootPoisonAbilities.emplace(entity);
    registry.treeEntBossStates.emplace(entity);
    return entity;
}

Entity createDebugRect(vec2 position, vec2 size, vec3 color) {
	Entity entity = createColoredRect(position, size, color);
    registry.debugComponents.emplace(entity);
    return entity;
}

Entity createMap(vec2 position, vec2 size, vec3 color) {
  return createColoredRect(position, size, color);
}

Entity createPlayer(vec2 position, vec2 size) {
  Entity entity = Entity();

  registry.renderRequests.insert(entity, {TEXTURE_ASSET_ID::PLAYER_WALK,
                                          EFFECT_ASSET_ID::TEXTURED,
                                          GEOMETRY_BUFFER_ID::SPRITE});

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0, 0};
  motion.position = position;
  motion.scale = size;
  motion.hitbox_scale = PLAYER_HITBOX_SCALE;

  registry.colors.emplace(entity, PLAYER_COLOR);

  Player& player = registry.players.emplace(entity);
  player.melee = MeleeWeaponType::WOOD_SWORD;
  player.projectile = ProjectileWeaponType::NONE;

  Weapon& weapon = registry.weapons.emplace(entity);
  const MeleeWeaponStats melee_stats = get_melee_weapon_stats(player.melee);
  weapon.damage = melee_stats.damage;
  weapon.reach = melee_stats.reach;
  weapon.knockback_force = melee_stats.knockback_force;

  CollisionMesh &cmesh = registry.collisionMeshes.emplace(entity);
  cmesh.vertices = {
    {-0.15f, -0.5f},  { 0.15f, -0.5f},
    { 0.4f,  -0.3f},  { 0.5f,   0.0f},
    { 0.35f,  0.35f}, { 0.15f,  0.5f},
    {-0.15f,  0.5f},  {-0.35f,  0.35f},
    {-0.5f,   0.0f},  {-0.4f,  -0.3f}
  };

  SpriteSheet &ss = registry.spriteSheets.emplace(entity);
  ss.total_rows = 4;
  ss.total_cols = 4;
  ss.row = 0;
  ss.col = 0;
  ss.frame_count = 3;
  ss.frame_time_ms = 140.f;
  ss.flip_x = false;

  return entity;
}

Entity createBlacksmith(vec2 position, vec2 size) {
  Entity entity = Entity();

  registry.renderRequests.insert(entity, {TEXTURE_ASSET_ID::BLACKSMITH_IDLE,
                                          EFFECT_ASSET_ID::TEXTURED,
                                          GEOMETRY_BUFFER_ID::SPRITE});

  Motion& motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0.f, 0.f};
  motion.position = position;
  motion.scale = size;
  motion.hitbox_scale = {0.f, 0.f};
  motion.render_sort_offset_y = 10.f;

  registry.colors.emplace(entity, vec3{1.f, 1.f, 1.f});

  SpriteSheet& ss = registry.spriteSheets.emplace(entity);
  ss.total_rows = 4;
  ss.total_cols = 6;
  ss.row = 0;
  ss.col = 0;
  ss.frame_count = 6;
  ss.frame_time_ms = 180.f;
  ss.loop = true;
  ss.flip_x = false;

  return entity;
}

Entity createHouseGirl(vec2 position, vec2 size) {
  Entity entity = Entity();

  registry.renderRequests.insert(entity, {TEXTURE_ASSET_ID::CITIZEN1_IDLE,
                                          EFFECT_ASSET_ID::TEXTURED,
                                          GEOMETRY_BUFFER_ID::SPRITE});
  registry.renderLayers.emplace(entity, RenderLayer::ABOVE_OBSTACLES_SORTED);

  Motion& motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0.f, 0.f};
  motion.position = position;
  motion.scale = size;
  motion.hitbox_scale = {0.f, 0.f};

  registry.colors.emplace(entity, vec3{1.f, 1.f, 1.f});

  SpriteSheet& ss = registry.spriteSheets.emplace(entity);
  ss.total_rows = 4;
  ss.total_cols = 12;
  ss.row = 0;
  ss.col = 0;
  ss.frame_count = 12;
  ss.frame_time_ms = 180.f;
  ss.loop = true;
  ss.flip_x = false;

  return entity;
}

Entity createOtherBoy(vec2 position, vec2 size) {
  Entity entity = Entity();

  registry.renderRequests.insert(entity, {TEXTURE_ASSET_ID::CITIZEN4_IDLE,
                                          EFFECT_ASSET_ID::TEXTURED,
                                          GEOMETRY_BUFFER_ID::SPRITE});
  registry.renderLayers.emplace(entity, RenderLayer::ABOVE_OBSTACLES_SORTED);

  Motion& motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0.f, 0.f};
  motion.position = position;
  motion.scale = size;
  motion.hitbox_scale = {0.f, 0.f};

  registry.colors.emplace(entity, vec3{1.f, 1.f, 1.f});

  SpriteSheet& ss = registry.spriteSheets.emplace(entity);
  ss.total_rows = 4;
  ss.total_cols = 12;
  ss.row = 0;
  ss.col = 0;
  ss.frame_count = 12;
  ss.frame_time_ms = 180.f;
  ss.loop = true;
  ss.flip_x = false;

  return entity;
}

Entity createOtherBoyHead(vec2 position, vec2 size) {
  Entity entity = Entity();

  registry.renderRequests.insert(entity, {TEXTURE_ASSET_ID::CITIZEN4_HEAD,
                                          EFFECT_ASSET_ID::TEXTURED,
                                          GEOMETRY_BUFFER_ID::SPRITE});
  registry.renderLayers.emplace(entity, RenderLayer::TOPMOST);

  Motion& motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0.f, 0.f};
  motion.position = position;
  motion.scale = size;
  motion.hitbox_scale = {0.f, 0.f};

  registry.colors.emplace(entity, vec3{1.f, 1.f, 1.f});
  return entity;
}

Entity createEnemy(vec2 position, vec2 size, vec3 color,
                   const Enemy &enemy_data,
                   const std::string& spawn_source_name) {
  Entity entity = Entity();

  EnemySpriteConfig cfg = get_enemy_sprite_config(enemy_data.etype);

  registry.renderRequests.insert(
      entity,
      {cfg.texture, EFFECT_ASSET_ID::TEXTURED, GEOMETRY_BUFFER_ID::SPRITE});

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0, 0};
  motion.position = position;
  motion.scale = size;
  motion.hitbox_scale = enemy_data.hitbox_scale;

  registry.colors.emplace(entity, enemy_data.color);

  registry.enemies.emplace(entity, enemy_data);
  registry.enemySpawnOrigins.emplace(entity, EnemySpawnOrigin{spawn_source_name, enemy_data.etype});

  registry.aiStates.emplace(entity);


  SpriteSheet &ss = registry.spriteSheets.emplace(entity);
  ss.total_rows = cfg.total_rows;
  ss.total_cols = cfg.total_cols;
  ss.row = 0;
  ss.col = 0;
  ss.frame_count = cfg.frame_count;
  ss.frame_time_ms = cfg.frame_time_ms;
  ss.loop = true;

  return entity;
}

Entity createMamaBoar(vec2 position, vec2 size, vec3 color,
    const Enemy& enemy_data,
    const std::string& spawn_source_name) {
    Entity entity = createEnemy(position, size, color, enemy_data, spawn_source_name);
	registry.healers.emplace(entity);
	registry.specialAbilities.emplace(entity);
    registry.chargeAbilities.emplace(entity);
    registry.stompAbilities.emplace(entity);
    return entity;
}

Entity createDemonBoss(vec2 position, vec2 size, vec3 color,
    const Enemy& enemy_data,
    const std::string& spawn_source_name) {
    Entity entity = createEnemy(position, size, color, enemy_data, spawn_source_name);
    SpecialAbility& specialAbility = registry.specialAbilities.emplace(entity);
    specialAbility.windup_duration_ms = 200.f;
    specialAbility.active_duration_ms = 1200.f;
    specialAbility.recovery_duration_ms = 500.f;
    specialAbility.ability_cooldown_low_ms = 3000.f;
    specialAbility.ability_cooldown_high_ms = 5000.f;
    registry.lavaRainAbilities.emplace(entity);
    ShootFireAbility& shootFire = registry.shootFireAbilities.emplace(entity);
    shootFire.fire_interval_ms = 330.f;
    shootFire.next_fire_timer_ms = 0.f;
    registry.demonBossStates.emplace(entity);
    return entity;
}

Entity createSnowGolemBoss(vec2 position, vec2 size, vec3 color,
    const Enemy& enemy_data,
    const std::string& spawn_source_name) {
    Entity entity = createEnemy(position, size, color, enemy_data, spawn_source_name);
    SpecialAbility& specialAbility = registry.specialAbilities.emplace(entity);
    specialAbility.windup_duration_ms = 700.f;
    specialAbility.active_duration_ms = 1800.f;
    specialAbility.recovery_duration_ms = 700.f;
    specialAbility.ability_cooldown_low_ms = 2400.f;
    specialAbility.ability_cooldown_high_ms = 4000.f;
    registry.snowballDropAbilities.emplace(entity);
    registry.blizzardAbilities.emplace(entity);
    registry.iceSpikeAbilities.emplace(entity);
    registry.pounceAbilities.emplace(entity);
    registry.snowGolemBossStates.emplace(entity);
    return entity;
}

Entity createSnowGolemBossling(vec2 position, vec2 size, vec3 color,
    const Enemy& enemy_data, Entity beacon_entity,
    const std::string& beacon_name, vec2 guard_anchor,
    int squad_slot) {
    Entity entity = createEnemy(position, size, color, enemy_data, beacon_name);
    SnowGolemBosslingState& state = registry.snowGolemBosslingStates.emplace(entity);
    state.beacon_entity = beacon_entity;
    state.beacon_name = beacon_name;
    state.guard_anchor = guard_anchor;
    state.squad_slot = squad_slot;
    return entity;
}

Entity createHealingBeacon(vec2 position, vec2 size, vec3 color,
    const Enemy& enemy_data,
    const std::string& layer_name) {
    Entity entity = Entity();

    Motion& motion = registry.motions.emplace(entity);
    motion.angle = 0.f;
    motion.velocity = {0.f, 0.f};
    motion.position = position;
    motion.scale = size;
    motion.hitbox_scale = {1.f, 1.f};

    registry.colors.emplace(entity, color);
    registry.enemies.emplace(entity, enemy_data);
    registry.enemySpawnOrigins.emplace(entity,
        EnemySpawnOrigin{layer_name, enemy_data.etype});
    registry.healingBeaconStates.emplace(entity);

    return entity;
}

Entity createSpawnZone(const std::string &name, vec2 top_left, vec2 size) {
  Entity entity = Entity();
  registry.spawnZones.emplace(entity, SpawnZone{name, top_left, size});
  return entity;
}

Entity createFlower(vec2 position, vec2 size, TEXTURE_ASSET_ID texture_id) {
  Entity entity = Entity();

  registry.renderRequests.insert(entity, {texture_id, EFFECT_ASSET_ID::TEXTURED,
                                          GEOMETRY_BUFFER_ID::SPRITE});
  registry.renderLayers.insert(entity, RenderLayer::TOPMOST);

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0.f, 0.f};
  motion.position = position;
  motion.scale = size;
  motion.hitbox_scale = {0.8f, 0.8f};

  registry.colors.emplace(entity, vec3(1.f, 1.f, 1.f));
  registry.flowers.emplace(entity);
  return entity;
}

Entity createPortal(vec2 position, vec2 size) {
  Entity entity = Entity();

  registry.renderRequests.insert(entity, {TEXTURE_ASSET_ID::PORTAL,
                                          EFFECT_ASSET_ID::TEXTURED,
                                          GEOMETRY_BUFFER_ID::SPRITE});

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0, 0};
  motion.position = position;
  motion.scale = size;
  motion.hitbox_scale = PORTAL_HITBOX_SCALE;

  registry.colors.emplace(entity, vec3(1.f, 1.f, 1.f));

  SpriteSheet &ss = registry.spriteSheets.emplace(entity);
  ss.total_rows = 1;
  ss.total_cols = 8;
  ss.row = 0;
  ss.col = 0;
  ss.frame_count = 8;
  ss.frame_time_ms = 90.f;
  ss.loop = true;
  ss.is_finished = false;

  return entity;
}

Entity createLootDrop(vec2 position, ItemType loot_type) {
  Entity entity = Entity();

  TEXTURE_ASSET_ID texture_id = TEXTURE_ASSET_ID::LOOT_BOAR;
  switch (loot_type) {
  case ItemType::BOAR_DROP:
    texture_id = TEXTURE_ASSET_ID::LOOT_BOAR;
    break;
  case ItemType::HARE_DROP:
    texture_id = TEXTURE_ASSET_ID::LOOT_HARE;
    break;
  case ItemType::MAMA_BOAR_DROP:
    texture_id = TEXTURE_ASSET_ID::LOOT_MAMA_BOAR;
    break;
  }

  registry.renderRequests.insert(entity, {texture_id, EFFECT_ASSET_ID::TEXTURED,
                                          GEOMETRY_BUFFER_ID::SPRITE});

  Motion &motion = registry.motions.emplace(entity);
  motion.angle = 0.f;
  motion.velocity = {0.f, 0.f};
  motion.position = position;
  motion.scale = {7.f, 7.f};
  motion.hitbox_scale = {0.75f, 0.75f};

  registry.colors.emplace(entity, vec3(1.f, 1.f, 1.f));
  registry.lootDrops.emplace(entity, LootDrop{loot_type});

  return entity;
}

Entity createButton(vec2 position, vec2 size, vec3 color) {
  return createColoredRect(position, size, color);
}

Entity createWeaponHitbox(vec2 position, vec2 size, Entity owner) {
  Entity entity = Entity();

  Motion &motion = registry.motions.emplace(entity);
  motion.position = position;
  motion.velocity = {0.f, 0.f};
  motion.scale = size;

  WeaponHitbox &hitbox = registry.weaponHitboxes.emplace(entity);
  hitbox.owner = owner;

  return entity;
}

Entity createSnowball(vec2 position, vec2 velocity, bool from_player) {
  Entity entity = Entity();

  registry.renderRequests.insert(
      entity,
      {TEXTURE_ASSET_ID::SNOWBALL, EFFECT_ASSET_ID::TEXTURED, GEOMETRY_BUFFER_ID::SPRITE});
  registry.renderLayers.emplace(entity, RenderLayer::TOPMOST);

  Motion &motion = registry.motions.emplace(entity);
  motion.position = position;
  motion.velocity = velocity;
  motion.scale = {12.f, 12.f};
  motion.hitbox_scale = {0.8f, 0.8f};

  Projectile &projectile = registry.projectiles.emplace(entity);
  projectile.damage = 10;
  projectile.knockback_force = 100.f;
  projectile.from_player = from_player;
  projectile.align_to_velocity = false;
  projectile.spin_speed_deg_per_s = 360.f;
  registry.deathTimers.emplace(entity, DeathTimer{3000.f});

  return entity;
}

Entity createArrowProjectile(vec2 position, vec2 velocity, int damage, float knockback_force) {
  Entity entity = Entity();

  registry.renderRequests.insert(
      entity,
      {TEXTURE_ASSET_ID::ARROW, EFFECT_ASSET_ID::TEXTURED,
       GEOMETRY_BUFFER_ID::SPRITE});
  registry.renderLayers.emplace(
      entity, velocity.y < 0.f ? RenderLayer::DEFAULT
                               : RenderLayer::FRONT_OF_PLAYER);

  const float projectile_angle =
      std::atan2(velocity.y, velocity.x) * 180.f / (float)M_PI;

  Motion &motion = registry.motions.emplace(entity);
  motion.position = position;
  motion.velocity = velocity;
  motion.scale = {13.f, 5.f};
  motion.hitbox_scale = {0.8f, 0.8f};
  motion.angle = projectile_angle;

  Entity shadow = Entity();
  registry.renderRequests.insert(
      shadow,
      {TEXTURE_ASSET_ID::ARROW_SHADOW, EFFECT_ASSET_ID::TEXTURED,
       GEOMETRY_BUFFER_ID::SPRITE});
  registry.renderLayers.emplace(shadow, RenderLayer::SHADOW);
  Motion &shadow_motion = registry.motions.emplace(shadow);
  shadow_motion.position = position + vec2{0.f, 4.f};
  shadow_motion.velocity = {0.f, 0.f};
  shadow_motion.scale = {13.f, 5.f};
  shadow_motion.hitbox_scale = {0.f, 0.f};
  shadow_motion.angle = projectile_angle;
  registry.colors.emplace(shadow, vec3{1.f, 1.f, 1.f});

  Projectile &projectile = registry.projectiles.emplace(entity);
  projectile.damage = damage;
  projectile.knockback_force = knockback_force;
  projectile.from_player = true;
  projectile.align_to_velocity = true;
  projectile.spin_speed_deg_per_s = 0.f;
  projectile.shadow_entity = shadow;
  registry.deathTimers.emplace(entity, DeathTimer{BowAttack::ARROW_LIFETIME_MS});

  return entity;
}

Entity createBoomerangProjectile(vec2 position, vec2 direction, Entity owner_entity,
                                 const BoomerangWeaponStats& stats) {
  Entity entity = Entity();

  const float direction_length = glm::length(direction);
  const vec2 aim =
      direction_length > 0.01f ? direction / direction_length : vec2{1.f, 0.f};
  const vec2 velocity = aim * stats.travel_speed;

  registry.renderRequests.insert(
      entity,
      {TEXTURE_ASSET_ID::BOOMERANG, EFFECT_ASSET_ID::TEXTURED,
       GEOMETRY_BUFFER_ID::SPRITE});
  registry.renderLayers.emplace(entity, RenderLayer::FRONT_OF_PLAYER);

  Motion &motion = registry.motions.emplace(entity);
  motion.position = position;
  motion.velocity = velocity;
  motion.scale = {14.f, 14.f};
  motion.hitbox_scale = {0.8f, 0.8f};
  motion.angle = std::atan2(velocity.y, velocity.x) * 180.f / (float)M_PI;

  Projectile &projectile = registry.projectiles.emplace(entity);
  projectile.damage = stats.damage;
  projectile.knockback_force = stats.knockback_force;
  projectile.from_player = true;
  projectile.align_to_velocity = false;
  projectile.spin_speed_deg_per_s = stats.outbound_spin_speed_deg_per_s;
  projectile.is_boomerang = true;
  projectile.launch_position = position;
  projectile.launch_direction = aim;
  projectile.owner_entity = owner_entity;
  projectile.max_distance = stats.max_distance;
  projectile.travel_speed = stats.travel_speed;
  projectile.return_acceleration = stats.return_acceleration;
  projectile.max_return_speed = stats.max_return_speed;
  projectile.outbound_spin_speed_deg_per_s = stats.outbound_spin_speed_deg_per_s;
  projectile.return_spin_speed_deg_per_s = stats.return_spin_speed_deg_per_s;

  return entity;
}

Entity createLavaDrop(vec2 target_pos, float blast_radius, int damage) {
    Entity entity = Entity();

    const TileMap& map = tilemap_system.get_map();
    float map_w = (float)(map.width * map.tile_width);
    float map_h = (float)(map.height * map.tile_height);

    vec2 scale = { 20.f, 20.f };
    vec2 sprite_half = scale * 0.5f;

    target_pos.x = std::clamp(target_pos.x, sprite_half.x, map_w - sprite_half.x);
    target_pos.y = std::clamp(target_pos.y, sprite_half.y, map_h - sprite_half.y);

    registry.renderRequests.insert(
        entity,
        {TEXTURE_ASSET_ID::LAVA_RAIN, EFFECT_ASSET_ID::TEXTURED, GEOMETRY_BUFFER_ID::SPRITE});
    registry.renderLayers.emplace(entity, RenderLayer::TOPMOST);

    LavaDrop& drop = registry.lavaDrops.emplace(entity);
    drop.target_pos = target_pos;
    drop.blast_radius = blast_radius;
    drop.damage = damage;
    drop.fall_speed = 400.f;
    drop.telegraph_timer_ms = 250.f;

    registry.colors.emplace(entity, vec3{ 1.f, 1.f, 1.f });

    Motion& motion = registry.motions.emplace(entity);
    motion.position = { target_pos.x, -100.f };
    motion.velocity = { 0.f, 0.f };
    motion.scale = scale;

    Entity shadow = Entity();
    registry.renderRequests.insert(
        shadow,
        { TEXTURE_ASSET_ID::PLAYER_SHADOW, EFFECT_ASSET_ID::TEXTURED,
         GEOMETRY_BUFFER_ID::SPRITE });
    registry.renderLayers.emplace(shadow, RenderLayer::SHADOW);
    registry.colors.emplace(shadow, vec3{ 1.f, 1.f, 1.f });
    drop.shadow_entity = shadow;

    Motion& shadow_motion = registry.motions.emplace(shadow);
    shadow_motion.position = target_pos;
    shadow_motion.velocity = { 0.f, 0.f };
    shadow_motion.scale = { 15.f, 4.5f };


    return entity;
}

Entity createSnowballDrop(vec2 target_pos, float blast_radius, int damage) {
    Entity entity = Entity();

    const TileMap& map = tilemap_system.get_map();
    float map_w = (float)(map.width * map.tile_width);
    float map_h = (float)(map.height * map.tile_height);

    vec2 scale = {48.f, 48.f};
    vec2 sprite_half = scale * 0.5f;

    target_pos.x = std::clamp(target_pos.x, sprite_half.x, map_w - sprite_half.x);
    target_pos.y = std::clamp(target_pos.y, sprite_half.y, map_h - sprite_half.y);

    registry.renderRequests.insert(
        entity,
        {TEXTURE_ASSET_ID::SNOWBALL, EFFECT_ASSET_ID::TEXTURED, GEOMETRY_BUFFER_ID::SPRITE});
    registry.renderLayers.emplace(entity, RenderLayer::TOPMOST);
    registry.colors.emplace(entity, vec3{1.f, 1.f, 1.f});

    SnowballDrop& drop = registry.snowballDrops.emplace(entity);
    drop.target_pos = target_pos;
    drop.visual_y_offset = -10.f;
    drop.blast_radius = blast_radius;
    drop.damage = damage;
    drop.fall_speed = 520.f;
    drop.telegraph_timer_ms = 700.f;

    Motion& motion = registry.motions.emplace(entity);
    motion.position = {target_pos.x, -150.f + drop.visual_y_offset};
    motion.velocity = {0.f, 0.f};
    motion.scale = scale;
    motion.hitbox_scale = {0.9f, 0.9f};

    Entity shadow = Entity();
    registry.renderRequests.insert(
        shadow,
        {TEXTURE_ASSET_ID::PLAYER_SHADOW, EFFECT_ASSET_ID::TEXTURED,
         GEOMETRY_BUFFER_ID::SPRITE});
    registry.renderLayers.emplace(shadow, RenderLayer::SHADOW);
    registry.colors.emplace(shadow, vec3{0.55f, 0.7f, 1.f});
    Motion& shadow_motion = registry.motions.emplace(shadow);
    shadow_motion.position = target_pos;
    shadow_motion.velocity = {0.f, 0.f};
    shadow_motion.scale = {54.f, 18.f};
    drop.shadow_entity = shadow;

    return entity;
}

Entity createIceSpikeHazard(vec2 target_pos, float telegraph_timer_ms,
                            float active_duration_ms, float damage_radius,
                            int damage) {
    Entity entity = Entity();

    registry.renderRequests.insert(
        entity,
        {TEXTURE_ASSET_ID::ICE_SPIKE, EFFECT_ASSET_ID::TEXTURED, GEOMETRY_BUFFER_ID::SPRITE});
    registry.renderLayers.emplace(entity, RenderLayer::TOPMOST);
    registry.colors.emplace(entity, vec3{1.f, 1.f, 1.f});

    IceSpikeHazard& spike = registry.iceSpikeHazards.emplace(entity);
    spike.telegraph_timer_ms = telegraph_timer_ms;
    spike.active_timer_ms = active_duration_ms;
    spike.damage_radius = damage_radius;
    spike.damage = damage;

    Motion& motion = registry.motions.emplace(entity);
    motion.position = target_pos;
    motion.velocity = {0.f, 0.f};
    motion.scale = {0.f, 0.f};
    motion.hitbox_scale = {0.75f, 0.75f};

    Entity shadow = Entity();
    registry.renderRequests.insert(
        shadow,
        {TEXTURE_ASSET_ID::PLAYER_SHADOW, EFFECT_ASSET_ID::TEXTURED,
         GEOMETRY_BUFFER_ID::SPRITE});
    registry.renderLayers.emplace(shadow, RenderLayer::SHADOW);
    registry.colors.emplace(shadow, vec3{0.5f, 0.8f, 1.f});
    Motion& shadow_motion = registry.motions.emplace(shadow);
    shadow_motion.position = target_pos;
    shadow_motion.velocity = {0.f, 0.f};
    shadow_motion.scale = {18.f, 6.f};
    spike.shadow_entity = shadow;

    return entity;
}
