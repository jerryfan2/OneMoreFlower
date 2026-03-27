#pragma once

#include "common.hpp"
#include "dialogue_system.hpp"

#include <string>
#include <vector>

struct DialogueChoiceHitbox {
  int choice_index = -1;
  vec2 top_left = {0.f, 0.f};
  vec2 size = {0.f, 0.f};
};

struct DialogueRunnerState {
  std::string active_dialogue_scene_id;
  std::string active_dialogue_node_id;
  std::string dialogue_text;
  size_t dialogue_visible_chars = 0;
  float dialogue_char_progress = 0.f;
  float dialogue_auto_advance_elapsed_ms = 0.f;
  float dialogue_blip_cooldown_ms = 0.f;
  float dialogue_start_delay_remaining_ms = 0.f;
  float dialogue_reveal_pause_remaining_ms = 0.f;
  float dialogue_bubble_open_duration_ms = 0.f;
  float dialogue_bubble_open_elapsed_ms = 0.f;
  int dialogue_pending_emphasis_index = -1;
  DialogueActor bubble_anchor_actor = DialogueActor::NONE;
  int selected_choice_index = 0;
  int choice_hover_index = -1;
  float choice_appear_delay_remaining_ms = 0.f;
  float choice_reveal_elapsed_ms = 0.f;
  std::string pending_choice_next_node_id;
  float choice_post_confirm_pause_remaining_ms = 0.f;
  int choice_confirm_index = -1;
  float choice_confirm_elapsed_ms = 0.f;
};

class DialogueRunner {
public:
  const DialogueRunnerState& state() const;
  DialogueRunnerState& state();

  void reset();

  const DialogueNode* current_node(const DialogueSystem& dialogue_system) const;
  bool begin_scene(const DialogueSystem& dialogue_system,
                   const std::string& scene_id,
                   float default_bubble_open_duration_ms,
                   float npc_choice_appear_delay_ms);
  bool enter_node(const DialogueSystem& dialogue_system,
                  const std::string& node_id,
                  float default_bubble_open_duration_ms,
                  float npc_choice_appear_delay_ms);
  bool move_choice(const DialogueSystem& dialogue_system, int delta);
  bool update_choice_hover(
      vec2 point, const std::vector<DialogueChoiceHitbox>& hitboxes);

private:
  DialogueRunnerState runtime;
};
