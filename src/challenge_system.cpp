#include "challenge_system.hpp"
#include "world_init.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
constexpr float CHALLENGE_PIXELS_PER_METER = 20.f;
constexpr int ANY_PLAYER_LEVEL = 999;

int enemy_type_min_level(EnemyType type) {
  return std::max(1, get_mob_default_stats(type).level);
}

std::string enemy_type_name(EnemyType type) {
  switch (type) {
  case EnemyType::BOAR:
    return "Boars";
  case EnemyType::MAMA_BOAR:
    return "Mama Boars";
  case EnemyType::HARE:
    return "Hares";
  case EnemyType::FOX:
    return "Foxes";
  case EnemyType::DEMON1:
  case EnemyType::DEMON2:
  case EnemyType::DEMON3:
    return "Demons";
  case EnemyType::DEMON_BOSS:
    return "Demon Bosses";
  case EnemyType::GHOST1:
  case EnemyType::GHOST2:
  case EnemyType::GHOST3:
    return "Ghosts";
  case EnemyType::GOLEM1:
  case EnemyType::GOLEM2:
  case EnemyType::GOLEM3:
  case EnemyType::SNOW_GOLEM:
    return "Golems";
  case EnemyType::BEHOLDER1:
  case EnemyType::BEHOLDER2:
  case EnemyType::BEHOLDER3:
    return "Beholders";
  case EnemyType::BAT:
    return "Bats";
  case EnemyType::SLIME1:
  case EnemyType::SLIME2:
  case EnemyType::SLIME3:
    return "Slimes";
  default:
    return "Enemies";
  }
}

std::string distance_meters_text(float distance_px) {
  const int meters =
      std::max(1, (int)std::round(distance_px / CHALLENGE_PIXELS_PER_METER));
  return std::to_string(meters) + "m";
}
} // namespace

ChallengeSystem::ChallengeSystem() : rng(std::random_device()()) {
  load_default_definitions();
}

void ChallengeSystem::load_default_definitions() {
  definitions.clear();
  runtime_states.clear();
  board_challenge_ids.clear();
  board_roll_cooldown_remaining_ms_value = 0.f;

  definitions.push_back({"boar_cleanup",
                         "Boar Cleanup",
                         "Cull 10 boars.",
                         {120},
                         enemy_type_min_level(EnemyType::BOAR),
                         "",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::BOAR, 10, 0.f}});

  definitions.push_back({"boar_rush",
                         "Boar Rush",
                         "Kill 10 boars within 45 seconds.",
                         {180},
                         enemy_type_min_level(EnemyType::BOAR),
                         "",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::BOAR, 10, 45000.f}});

  definitions.push_back({"hare_hunt",
                         "Hare Hunt",
                         "Catch 6 hares.",
                         {90},
                         enemy_type_min_level(EnemyType::HARE),
                         "",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::HARE, 6, 0.f}});

  definitions.push_back({"hare_hunt_2",
                         "Hare Hunt II",
                         "Catch 12 hares.",
                         {150},
                         enemy_type_min_level(EnemyType::HARE),
                         "hare_hunt",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::HARE, 12, 0.f}});

  definitions.push_back({"fox_pressure",
                         "Fox Pressure",
                         "Kill 4 foxes within 30 seconds.",
                         {150},
                         enemy_type_min_level(EnemyType::FOX),
                         "",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::FOX, 4, 30000.f},
                         {}});

  definitions.push_back({"fox_pressure_2",
                         "Fox Pressure II",
                         "Kill 8 foxes within 45 seconds.",
                         {230},
                         enemy_type_min_level(EnemyType::FOX),
                         "fox_pressure",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::FOX, 8, 45000.f},
                         {}});

  definitions.push_back({"sharpshooter",
                         "Sharpshooter",
                         "Kill 5 enemies with the bow from 3m away.",
                         {170},
                         1,
                         "",
                         ChallengeRequirementType::KILL_ENEMIES_FROM_DISTANCE,
                         {},
                         {5, 60.f, 0.f}});

  definitions.push_back({"boar_cleanup_2",
                         "Boar Cleanup II",
                         "Cull 25 boars.",
                         {260},
                         enemy_type_min_level(EnemyType::BOAR),
                         "boar_cleanup",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::BOAR, 25, 0.f},
                         {}});

  definitions.push_back({"boar_rush_2",
                         "Boar Rush II",
                         "Kill 20 boars within 60 seconds.",
                         {320},
                         enemy_type_min_level(EnemyType::BOAR),
                         "boar_rush",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::BOAR, 20, 60000.f},
                         {}});

  definitions.push_back({"bat_swarm",
                         "Bat Swarm",
                         "Cull 15 bats.",
                         {120},
                         enemy_type_min_level(EnemyType::BAT),
                         "",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::BAT, 15, 0.f},
                         {}});

  definitions.push_back({"bat_swarm_2",
                         "Bat Swarm II",
                         "Cull 25 bats.",
                         {200},
                         enemy_type_min_level(EnemyType::BAT),
                         "bat_swarm",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::BAT, 25, 0.f},
                         {}});

  definitions.push_back({"demon_sweep",
                         "Demon Sweep",
                         "Slay 15 demons.",
                         {220},
                         enemy_type_min_level(EnemyType::DEMON1),
                         "",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::DEMON1, 15, 0.f},
                         {}});

  definitions.push_back({"demon_sweep_2",
                         "Demon Sweep II",
                         "Slay 20 demons.",
                         {300},
                         enemy_type_min_level(EnemyType::DEMON1),
                         "demon_sweep",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::DEMON1, 20, 0.f},
                         {}});

  definitions.push_back({"beholder_break",
                         "Beholder Break",
                         "Destroy 15 beholders.",
                         {240},
                         enemy_type_min_level(EnemyType::BEHOLDER1),
                         "",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::BEHOLDER1, 15, 0.f},
                         {}});

  definitions.push_back({"beholder_break_2",
                         "Beholder Break II",
                         "Destroy 20 beholders.",
                         {320},
                         enemy_type_min_level(EnemyType::BEHOLDER1),
                         "beholder_break",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::BEHOLDER1, 20, 0.f},
                         {}});

  definitions.push_back({"slime_cull",
                         "Slime Cull",
                         "Slay 12 slimes.",
                         {140},
                         enemy_type_min_level(EnemyType::SLIME3),
                         "",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::SLIME3, 12, 0.f},
                         {}});

  definitions.push_back({"slime_rush",
                         "Slime Rush",
                         "Slay 10 slimes within 45 seconds.",
                         {210},
                         enemy_type_min_level(EnemyType::SLIME3),
                         "",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::SLIME3, 10, 45000.f},
                         {}});

  definitions.push_back({"snow_golem_hunt",
                         "Snow Golem Hunt",
                         "Defeat 2 snow golems.",
                         {300},
                         enemy_type_min_level(EnemyType::SNOW_GOLEM),
                         "",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::SNOW_GOLEM, 2, 0.f},
                         {}});

  definitions.push_back({"winter_fox_hunter",
                         "Winter Fox Hunter",
                         "Kill 6 foxes in the winter map.",
                         {200},
                         enemy_type_min_level(EnemyType::FOX),
                         "",
                         ChallengeRequirementType::KILL_ENEMY_COUNT,
                         {EnemyType::FOX, 6, 0.f},
                         {}});

  for (const ChallengeDefinition& definition : definitions) {
    runtime_states.emplace(
        definition.id,
        ChallengeRuntimeState{definition.id, 0, false, 0.f,
                              ChallengeRuntimeStatus::AVAILABLE});
  }

  std::string error;
  roll_board(1, error, false);
}

void ChallengeSystem::reset() {
  board_challenge_ids.clear();
  board_roll_cooldown_remaining_ms_value = 0.f;
  for (const ChallengeDefinition& definition : definitions) {
    ChallengeRuntimeState& state = runtime_states[definition.id];
    state.challenge_id = definition.id;
    reset_active_progress(state, definition);
    state.status = ChallengeRuntimeStatus::AVAILABLE;
  }

  std::string error;
  roll_board(1, error, false);
}

void ChallengeSystem::reset_active_progress(ChallengeRuntimeState& state,
                                            const ChallengeDefinition& definition) {
  state.progress = 0;
  state.timer_started = false;
  state.timer_remaining_ms = time_limit_ms(definition);
}

int ChallengeSystem::required_progress(const ChallengeDefinition& definition) const {
  switch (definition.requirement_type) {
  case ChallengeRequirementType::KILL_ENEMY_COUNT:
    return definition.kill_requirement.required_kills;
  case ChallengeRequirementType::KILL_ENEMIES_FROM_DISTANCE:
    return definition.distance_kill_requirement.required_kills;
  default:
    return 1;
  }
}

float ChallengeSystem::time_limit_ms(const ChallengeDefinition& definition) const {
  switch (definition.requirement_type) {
  case ChallengeRequirementType::KILL_ENEMY_COUNT:
    return definition.kill_requirement.time_limit_ms;
  case ChallengeRequirementType::KILL_ENEMIES_FROM_DISTANCE:
    return definition.distance_kill_requirement.time_limit_ms;
  default:
    return 0.f;
  }
}

bool ChallengeSystem::can_accept_more() const {
  int active_count = 0;
  for (const auto& [_, state] : runtime_states) {
    if (state.status == ChallengeRuntimeStatus::ACTIVE ||
        state.status == ChallengeRuntimeStatus::READY_TO_TURN_IN) {
      ++active_count;
    }
  }
  return active_count < MAX_ACTIVE_CHALLENGES;
}

bool ChallengeSystem::accept_challenge(const std::string& challenge_id,
                                       std::string& out_error) {
  const ChallengeDefinition* definition = find_definition(challenge_id);
  if (!definition) {
    out_error = "Unknown challenge";
    return false;
  }

  ChallengeRuntimeState& state = runtime_states[challenge_id];
  if (state.status == ChallengeRuntimeStatus::COMPLETED) {
    out_error = "Challenge already completed";
    return false;
  }
  if (state.status == ChallengeRuntimeStatus::ACTIVE ||
      state.status == ChallengeRuntimeStatus::READY_TO_TURN_IN) {
    out_error = "Challenge already accepted";
    return false;
  }
  if (!can_accept_more()) {
    out_error = "Challenge limit reached";
    return false;
  }

  reset_active_progress(state, *definition);
  state.status = ChallengeRuntimeStatus::ACTIVE;
  remove_from_board(challenge_id);
  out_error.clear();
  return true;
}

bool ChallengeSystem::cancel_challenge(const std::string& challenge_id,
                                       std::string& out_error) {
  const ChallengeDefinition* definition = find_definition(challenge_id);
  if (!definition) {
    out_error = "Unknown challenge";
    return false;
  }

  ChallengeRuntimeState& state = runtime_states[challenge_id];
  if (state.status != ChallengeRuntimeStatus::ACTIVE &&
      state.status != ChallengeRuntimeStatus::READY_TO_TURN_IN) {
    out_error = "Challenge is not active";
    return false;
  }

  reset_active_progress(state, *definition);
  state.status = ChallengeRuntimeStatus::AVAILABLE;
  out_error.clear();
  return true;
}

bool ChallengeSystem::complete_challenge(const std::string& challenge_id,
                                         int& out_exp_reward,
                                         std::string& out_error) {
  const ChallengeDefinition* definition = find_definition(challenge_id);
  if (!definition) {
    out_error = "Unknown challenge";
    return false;
  }

  ChallengeRuntimeState& state = runtime_states[challenge_id];
  if (state.status != ChallengeRuntimeStatus::READY_TO_TURN_IN) {
    out_error = "Challenge is not ready";
    return false;
  }

  state.status = ChallengeRuntimeStatus::COMPLETED;
  out_exp_reward = definition->reward.exp;
  out_error.clear();
  return true;
}

bool ChallengeSystem::can_roll_board() const {
  return board_roll_cooldown_remaining_ms_value <= 0.f;
}

bool ChallengeSystem::roll_board(int player_level, std::string& out_error,
                                 bool consume_cooldown) {
  if (consume_cooldown && !can_roll_board()) {
    out_error = "Board roll is on cooldown";
    return false;
  }

  std::vector<const ChallengeDefinition*> eligible_definitions;
  for (const ChallengeDefinition& definition : definitions) {
    if (is_available_for_board(definition, player_level)) {
      eligible_definitions.push_back(&definition);
    }
  }

  std::shuffle(eligible_definitions.begin(), eligible_definitions.end(), rng);
  std::stable_sort(
      eligible_definitions.begin(), eligible_definitions.end(),
      [player_level](const ChallengeDefinition* lhs,
                     const ChallengeDefinition* rhs) {
        const int lhs_diff = std::abs(lhs->min_player_level - player_level);
        const int rhs_diff = std::abs(rhs->min_player_level - player_level);
        if (lhs_diff != rhs_diff) {
          return lhs_diff < rhs_diff;
        }
        return lhs->min_player_level < rhs->min_player_level;
      });
  board_challenge_ids.clear();
  for (const ChallengeDefinition* definition : eligible_definitions) {
    if ((int)board_challenge_ids.size() >= MAX_BOARD_CHALLENGES) {
      break;
    }
    board_challenge_ids.push_back(definition->id);
  }

  if (consume_cooldown) {
    board_roll_cooldown_remaining_ms_value = BOARD_ROLL_COOLDOWN_MS;
  }
  out_error.clear();
  return true;
}

const ChallengeDefinition* ChallengeSystem::find_definition(
    const std::string& challenge_id) const {
  for (const ChallengeDefinition& definition : definitions) {
    if (definition.id == challenge_id) {
      return &definition;
    }
  }
  return nullptr;
}

const ChallengeRuntimeState* ChallengeSystem::find_runtime(
    const std::string& challenge_id) const {
  auto it = runtime_states.find(challenge_id);
  return it == runtime_states.end() ? nullptr : &it->second;
}

std::vector<const ChallengeDefinition*> ChallengeSystem::available_challenges() const {
  std::vector<const ChallengeDefinition*> result;
  for (const ChallengeDefinition& definition : definitions) {
    if (is_available_for_board(definition, ANY_PLAYER_LEVEL)) {
      result.push_back(&definition);
    }
  }
  return result;
}

std::vector<const ChallengeRuntimeState*> ChallengeSystem::active_challenges() const {
  std::vector<const ChallengeRuntimeState*> result;
  for (const ChallengeDefinition& definition : definitions) {
    auto it = runtime_states.find(definition.id);
    if (it != runtime_states.end() &&
        (it->second.status == ChallengeRuntimeStatus::ACTIVE ||
         it->second.status == ChallengeRuntimeStatus::READY_TO_TURN_IN)) {
      result.push_back(&it->second);
    }
  }
  return result;
}

std::vector<const ChallengeDefinition*> ChallengeSystem::board_challenges() const {
  std::vector<const ChallengeDefinition*> result;
  result.reserve(board_challenge_ids.size());
  for (const std::string& challenge_id : board_challenge_ids) {
    if (const ChallengeDefinition* definition = find_definition(challenge_id)) {
      if (is_available_for_board(*definition, ANY_PLAYER_LEVEL)) {
        result.push_back(definition);
      }
    }
  }
  return result;
}

std::vector<ChallengeRuntimeState> ChallengeSystem::runtime_states_snapshot() const {
  std::vector<ChallengeRuntimeState> result;
  result.reserve(definitions.size());
  for (const ChallengeDefinition& definition : definitions) {
    auto it = runtime_states.find(definition.id);
    if (it != runtime_states.end()) {
      result.push_back(it->second);
    }
  }
  return result;
}

bool ChallengeSystem::restore_runtime_state(const ChallengeRuntimeState& state) {
  if (!find_definition(state.challenge_id)) {
    return false;
  }

  auto it = runtime_states.find(state.challenge_id);
  if (it == runtime_states.end()) {
    return false;
  }

  it->second = state;
  return true;
}

void ChallengeSystem::restore_board_state(const std::vector<std::string>& board_ids,
                                          float cooldown_remaining_ms) {
  board_challenge_ids.clear();
  for (const std::string& challenge_id : board_ids) {
    const ChallengeDefinition* definition = find_definition(challenge_id);
    if (!definition || !is_available_for_board(*definition, ANY_PLAYER_LEVEL)) {
      continue;
    }
    if ((int)board_challenge_ids.size() >= MAX_BOARD_CHALLENGES) {
      break;
    }
    if (std::find(board_challenge_ids.begin(), board_challenge_ids.end(),
                  challenge_id) == board_challenge_ids.end()) {
      board_challenge_ids.push_back(challenge_id);
    }
  }
  board_roll_cooldown_remaining_ms_value =
      std::max(0.f, cooldown_remaining_ms);
  if (board_challenge_ids.empty()) {
    std::string error;
    roll_board(ANY_PLAYER_LEVEL, error, false);
  }
}

std::vector<std::string> ChallengeSystem::board_ids_snapshot() const {
  return board_challenge_ids;
}

bool ChallengeSystem::prerequisites_met(
    const ChallengeDefinition& definition) const {
  if (definition.prerequisite_challenge_id.empty()) {
    return true;
  }

  auto it = runtime_states.find(definition.prerequisite_challenge_id);
  if (it == runtime_states.end()) {
    return false;
  }
  return it->second.status == ChallengeRuntimeStatus::COMPLETED;
}

bool ChallengeSystem::is_available_for_board(
    const ChallengeDefinition& definition, int player_level) const {
  auto it = runtime_states.find(definition.id);
  if (it == runtime_states.end()) {
    return false;
  }
  return it->second.status == ChallengeRuntimeStatus::AVAILABLE &&
         player_level >= definition.min_player_level &&
         prerequisites_met(definition);
}

void ChallengeSystem::remove_from_board(const std::string& challenge_id) {
  board_challenge_ids.erase(
      std::remove(board_challenge_ids.begin(), board_challenge_ids.end(),
                  challenge_id),
      board_challenge_ids.end());
}

void ChallengeSystem::update_timed_challenge(ChallengeRuntimeState& state,
                                             float elapsed_ms) {
  const ChallengeDefinition* definition = find_definition(state.challenge_id);
  if (!definition) {
    return;
  }

  const float definition_time_limit_ms = time_limit_ms(*definition);
  if (definition_time_limit_ms <= 0.f || !state.timer_started ||
      state.status != ChallengeRuntimeStatus::ACTIVE) {
    return;
  }

  state.timer_remaining_ms = std::max(0.f, state.timer_remaining_ms - elapsed_ms);
  if (state.timer_remaining_ms <= 0.f) {
    reset_active_progress(state, *definition);
  }
}

void ChallengeSystem::step(float elapsed_ms) {
  board_roll_cooldown_remaining_ms_value =
      std::max(0.f, board_roll_cooldown_remaining_ms_value - elapsed_ms);
  for (const ChallengeDefinition& definition : definitions) {
    ChallengeRuntimeState& state = runtime_states[definition.id];
    update_timed_challenge(state, elapsed_ms);
  }
}

void ChallengeSystem::on_enemy_killed(EnemyType enemy_type, bool from_bow,
                                      float kill_distance_px) {
  for (const ChallengeDefinition& definition : definitions) {
    ChallengeRuntimeState& state = runtime_states[definition.id];
    if (state.status != ChallengeRuntimeStatus::ACTIVE) {
      continue;
    }

    bool qualifies = false;
    switch (definition.requirement_type) {
    case ChallengeRequirementType::KILL_ENEMY_COUNT: {
      const KillEnemyChallengeRequirement& requirement =
          definition.kill_requirement;
      qualifies = requirement.enemy_type == enemy_type;
      break;
    }
    case ChallengeRequirementType::KILL_ENEMIES_FROM_DISTANCE: {
      const KillFromDistanceChallengeRequirement& requirement =
          definition.distance_kill_requirement;
      qualifies = from_bow &&
                  kill_distance_px >= requirement.minimum_distance_px;
      break;
    }
    default:
      break;
    }

    if (!qualifies) {
      continue;
    }

    const int required = std::max(1, required_progress(definition));
    const float challenge_time_limit_ms = time_limit_ms(definition);
    if (challenge_time_limit_ms > 0.f && !state.timer_started) {
      state.timer_started = true;
      state.timer_remaining_ms = challenge_time_limit_ms;
    }

    state.progress = std::min(required, state.progress + 1);
    if (state.progress >= required) {
      state.status = ChallengeRuntimeStatus::READY_TO_TURN_IN;
    }
  }
}

std::string ChallengeSystem::progress_text(const ChallengeRuntimeState& state) const {
  const ChallengeDefinition* definition = find_definition(state.challenge_id);
  if (!definition) {
    return "Unknown challenge";
  }

  std::string text;
  float challenge_time_limit_ms = 0.f;
  if (definition->requirement_type == ChallengeRequirementType::KILL_ENEMY_COUNT) {
    const KillEnemyChallengeRequirement& requirement = definition->kill_requirement;
    text = std::to_string(state.progress) + "/" +
           std::to_string(requirement.required_kills) + " " +
           enemy_type_name(requirement.enemy_type);
    challenge_time_limit_ms = requirement.time_limit_ms;
  } else {
    const KillFromDistanceChallengeRequirement& requirement =
        definition->distance_kill_requirement;
    text = std::to_string(state.progress) + "/" +
           std::to_string(requirement.required_kills) +
           " bow kills from " + distance_meters_text(requirement.minimum_distance_px);
    challenge_time_limit_ms = requirement.time_limit_ms;
  }

  if (state.status == ChallengeRuntimeStatus::READY_TO_TURN_IN) {
    text += " | Ready to complete";
  } else if (challenge_time_limit_ms > 0.f) {
    if (state.timer_started) {
      char timer_buf[32];
      std::snprintf(timer_buf, sizeof(timer_buf), " | %.1fs left",
                    state.timer_remaining_ms / 1000.f);
      text += timer_buf;
    } else {
      char timer_buf[32];
      std::snprintf(timer_buf, sizeof(timer_buf), " | %.0fs timer",
                    challenge_time_limit_ms / 1000.f);
      text += timer_buf;
    }
  }

  return text;
}

std::string ChallengeSystem::reward_text(
    const ChallengeDefinition& definition) const {
  return "Reward: " + std::to_string(definition.reward.exp) + " EXP";
}
