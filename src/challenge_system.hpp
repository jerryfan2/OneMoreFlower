#pragma once

#include "tinyECS/components.hpp"

#include <random>
#include <string>
#include <unordered_map>
#include <vector>

struct ChallengeReward {
  int exp = 0;
};

enum class ChallengeRequirementType {
  KILL_ENEMY_COUNT,
  KILL_ENEMIES_FROM_DISTANCE
};

struct KillEnemyChallengeRequirement {
  EnemyType enemy_type = EnemyType::BOAR;
  int required_kills = 1;
  float time_limit_ms = 0.f;
};

struct KillFromDistanceChallengeRequirement {
  int required_kills = 1;
  float minimum_distance_px = 0.f;
  float time_limit_ms = 0.f;
};

struct ChallengeDefinition {
  std::string id;
  std::string title;
  std::string description;
  ChallengeReward reward;
  int min_player_level = 1;
  std::string prerequisite_challenge_id;
  ChallengeRequirementType requirement_type =
      ChallengeRequirementType::KILL_ENEMY_COUNT;
  KillEnemyChallengeRequirement kill_requirement;
  KillFromDistanceChallengeRequirement distance_kill_requirement;
};

enum class ChallengeRuntimeStatus {
  AVAILABLE,
  ACTIVE,
  READY_TO_TURN_IN,
  COMPLETED
};

struct ChallengeRuntimeState {
  std::string challenge_id;
  int progress = 0;
  bool timer_started = false;
  float timer_remaining_ms = 0.f;
  ChallengeRuntimeStatus status = ChallengeRuntimeStatus::AVAILABLE;
};

class ChallengeSystem {
public:
  static constexpr int MAX_ACTIVE_CHALLENGES = 3;
  static constexpr int MAX_BOARD_CHALLENGES = 5;

  ChallengeSystem();

  void reset();
  void step(float elapsed_ms);
  void on_enemy_killed(EnemyType enemy_type, bool from_bow = false,
                       float kill_distance_px = 0.f);

  bool can_accept_more() const;
  bool accept_challenge(const std::string& challenge_id, std::string& out_error);
  bool cancel_challenge(const std::string& challenge_id, std::string& out_error);
  bool complete_challenge(const std::string& challenge_id, int& out_exp_reward,
                          std::string& out_error);
  bool can_roll_board() const;
  bool roll_board(int player_level, std::string& out_error,
                  bool consume_cooldown = true);

  const ChallengeDefinition* find_definition(const std::string& challenge_id) const;
  const ChallengeRuntimeState* find_runtime(const std::string& challenge_id) const;

  std::vector<const ChallengeDefinition*> available_challenges() const;
  std::vector<const ChallengeRuntimeState*> active_challenges() const;
  std::vector<const ChallengeDefinition*> board_challenges() const;
  std::vector<ChallengeRuntimeState> runtime_states_snapshot() const;
  bool restore_runtime_state(const ChallengeRuntimeState& state);
  void restore_board_state(const std::vector<std::string>& board_ids,
                           float cooldown_remaining_ms);
  std::vector<std::string> board_ids_snapshot() const;
  float board_roll_cooldown_remaining_ms() const {
    return board_roll_cooldown_remaining_ms_value;
  }

  std::string progress_text(const ChallengeRuntimeState& state) const;
  std::string reward_text(const ChallengeDefinition& definition) const;

private:
  void load_default_definitions();
  void update_timed_challenge(ChallengeRuntimeState& state, float elapsed_ms);
  void reset_active_progress(ChallengeRuntimeState& state,
                             const ChallengeDefinition& definition);
  int required_progress(const ChallengeDefinition& definition) const;
  float time_limit_ms(const ChallengeDefinition& definition) const;
  bool is_available_for_board(const ChallengeDefinition& definition,
                              int player_level) const;
  bool prerequisites_met(const ChallengeDefinition& definition) const;
  void remove_from_board(const std::string& challenge_id);
  static constexpr float BOARD_ROLL_COOLDOWN_MS = 60000.f;

  std::vector<ChallengeDefinition> definitions;
  std::unordered_map<std::string, ChallengeRuntimeState> runtime_states;
  std::vector<std::string> board_challenge_ids;
  float board_roll_cooldown_remaining_ms_value = 0.f;
  std::default_random_engine rng;
};
