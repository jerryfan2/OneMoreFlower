#include "dialogue_runner.hpp"

#include <algorithm>

const DialogueRunnerState& DialogueRunner::state() const { return runtime; }

DialogueRunnerState& DialogueRunner::state() { return runtime; }

void DialogueRunner::reset() { runtime = DialogueRunnerState{}; }

const DialogueNode* DialogueRunner::current_node(
    const DialogueSystem& dialogue_system) const {
  if (runtime.active_dialogue_scene_id.empty() ||
      runtime.active_dialogue_node_id.empty()) {
    return nullptr;
  }

  return dialogue_system.find_node(runtime.active_dialogue_scene_id,
                                   runtime.active_dialogue_node_id);
}

bool DialogueRunner::begin_scene(const DialogueSystem& dialogue_system,
                                 const std::string& scene_id,
                                 float default_bubble_open_duration_ms,
                                 float npc_choice_appear_delay_ms) {
  const DialogueSceneDefinition* scene = dialogue_system.find_scene(scene_id);
  if (scene == nullptr || scene->entry_node_id.empty()) {
    return false;
  }

  runtime.active_dialogue_scene_id = scene_id;
  runtime.active_dialogue_node_id.clear();
  runtime.selected_choice_index = 0;
  runtime.choice_hover_index = -1;
  return enter_node(dialogue_system, scene->entry_node_id,
                    default_bubble_open_duration_ms,
                    npc_choice_appear_delay_ms);
}

bool DialogueRunner::enter_node(const DialogueSystem& dialogue_system,
                                const std::string& node_id,
                                float default_bubble_open_duration_ms,
                                float npc_choice_appear_delay_ms) {
  const DialogueNode* node =
      dialogue_system.find_node(runtime.active_dialogue_scene_id, node_id);
  if (node == nullptr) {
    return false;
  }

  runtime.active_dialogue_node_id = node->id;
  runtime.dialogue_text = node->text;
  runtime.dialogue_visible_chars = 0;
  runtime.dialogue_char_progress = 0.f;
  runtime.dialogue_auto_advance_elapsed_ms = 0.f;
  runtime.dialogue_blip_cooldown_ms = 0.f;
  runtime.dialogue_start_delay_remaining_ms = node->start_delay_ms;
  runtime.dialogue_reveal_pause_remaining_ms = 0.f;
  runtime.dialogue_bubble_open_duration_ms =
      node->bubble_open_duration_ms > 0.f ? node->bubble_open_duration_ms
                                          : default_bubble_open_duration_ms;
  runtime.dialogue_bubble_open_elapsed_ms = 0.f;
  runtime.dialogue_pending_emphasis_index = -1;
  runtime.bubble_anchor_actor = node->speaker_actor;
  runtime.selected_choice_index = 0;
  runtime.choice_hover_index = -1;
  runtime.choice_appear_delay_remaining_ms =
      (!node->choices.empty() && node->speaker_actor != DialogueActor::PLAYER)
          ? (node->choice_appear_delay_ms > 0.f ? node->choice_appear_delay_ms
                                                : npc_choice_appear_delay_ms)
          : 0.f;
  runtime.choice_reveal_elapsed_ms = 0.f;
  runtime.pending_choice_next_node_id.clear();
  runtime.choice_post_confirm_pause_remaining_ms = 0.f;
  runtime.choice_confirm_index = -1;
  runtime.choice_confirm_elapsed_ms = 0.f;
  return true;
}

bool DialogueRunner::move_choice(const DialogueSystem& dialogue_system,
                                 int delta) {
  const DialogueNode* node = current_node(dialogue_system);
  if (node == nullptr || node->choices.empty() ||
      runtime.choice_confirm_index >= 0) {
    return false;
  }

  const int count = static_cast<int>(node->choices.size());
  if (count <= 0) {
    return false;
  }

  int next = runtime.selected_choice_index + delta;
  while (next < 0) {
    next += count;
  }
  next %= count;

  if (next == runtime.selected_choice_index && runtime.choice_hover_index == next) {
    return false;
  }

  runtime.selected_choice_index = next;
  runtime.choice_hover_index = next;
  return true;
}

bool DialogueRunner::update_choice_hover(
    vec2 point, const std::vector<DialogueChoiceHitbox>& hitboxes) {
  if (runtime.choice_confirm_index >= 0) {
    return false;
  }

  int hovered_index = -1;
  for (const DialogueChoiceHitbox& hitbox : hitboxes) {
    if (point.x >= hitbox.top_left.x &&
        point.x <= hitbox.top_left.x + hitbox.size.x &&
        point.y >= hitbox.top_left.y &&
        point.y <= hitbox.top_left.y + hitbox.size.y) {
      hovered_index = hitbox.choice_index;
      break;
    }
  }

  if (hovered_index == runtime.choice_hover_index) {
    return false;
  }

  runtime.choice_hover_index = hovered_index;
  if (hovered_index >= 0) {
    runtime.selected_choice_index = hovered_index;
  }
  return true;
}
