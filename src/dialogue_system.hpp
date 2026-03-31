#pragma once

#include "common.hpp"

#include <string>
#include <unordered_map>
#include <vector>

enum class DialogueActor {
  NONE,
  PLAYER,
  BLACKSMITH,
  GIRL,
  BOATMAN,
};

struct DialogueChoice {
  std::string id;
  std::string text;
  std::string next_node_id;
  std::string locked_next_node_id;
  std::string travel_biome_id;
};

struct DialogueNode {
  std::string id;
  DialogueActor speaker_actor = DialogueActor::NONE;
  std::string speaker_name;
  std::string text;
  std::vector<DialogueChoice> choices;
  std::string next_node_id;
  float chars_per_second = 38.f;
  float start_delay_ms = 0.f;
  float bubble_open_duration_ms = 0.f;
  float choice_appear_delay_ms = 0.f;
  bool reveal_skippable = false;
  bool wait_for_input = true;
  float auto_advance_ms = 0.f;
  vec3 text_color = {0.93f, 0.93f, 0.93f};
};

struct DialogueSceneDefinition {
  std::string id;
  std::string map_id;
  std::string entry_node_id;
  std::unordered_map<std::string, DialogueNode> nodes;
};

class DialogueSystem {
public:
  bool load_scenes(const std::string& file_path);
  const DialogueSceneDefinition* find_scene(const std::string& scene_id) const;
  const DialogueNode* find_node(const std::string& scene_id,
                                const std::string& node_id) const;

private:
  std::unordered_map<std::string, DialogueSceneDefinition> scenes;
};
