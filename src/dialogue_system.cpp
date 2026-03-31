#include "dialogue_system.hpp"

#include "../ext/nlohmann/json.hpp"

#include <fstream>
#include <functional>
#include <iostream>

using json = nlohmann::json;

bool DialogueSystem::load_scenes(const std::string& file_path) {
  scenes.clear();

  std::ifstream file(file_path);
  if (!file.is_open()) {
    std::cerr << "warning: dialogue scenes file not found" << std::endl;
    return false;
  }

  json root;
  try {
    file >> root;
  } catch (const std::exception& e) {
    std::cerr << "failed to parse dialogue scenes: " << e.what() << std::endl;
    return false;
  }

  const json* scenes_json = nullptr;
  if (root.is_array()) {
    scenes_json = &root;
  } else if (root.contains("scenes") && root["scenes"].is_array()) {
    scenes_json = &root["scenes"];
  }
  if (scenes_json == nullptr) {
    std::cerr << "failed to load dialogue scenes: invalid root format"
              << std::endl;
    return false;
  }

  auto parse_actor = [](const std::string& actor_name) {
    if (actor_name == "player") {
      return DialogueActor::PLAYER;
    }
    if (actor_name == "blacksmith") {
      return DialogueActor::BLACKSMITH;
    }
    if (actor_name == "girl") {
      return DialogueActor::GIRL;
    }
    if (actor_name == "boatman") {
      return DialogueActor::BOATMAN;
    }
    return DialogueActor::NONE;
  };

  auto parse_text_color = [](const json& value, vec3 fallback) {
    if (!value.is_array() || value.size() != 3) {
      return fallback;
    }
    return vec3{
        value[0].get<float>(),
        value[1].get<float>(),
        value[2].get<float>(),
    };
  };

  for (const json& scene_json : *scenes_json) {
    if (!scene_json.is_object()) {
      continue;
    }

    DialogueSceneDefinition scene;
    scene.id = scene_json.value("scene_id", std::string());
    scene.map_id = scene_json.value("map_id", std::string());
    scene.entry_node_id = scene_json.value("entry_node_id", std::string());
    if (scene.id.empty()) {
      continue;
    }

    if (!scene_json.contains("nodes") || !scene_json["nodes"].is_array()) {
      continue;
    }

    int generated_node_counter = 0;
    auto make_generated_id = [&](const std::string& prefix) {
      return prefix + "_generated_" + std::to_string(generated_node_counter++);
    };

    std::function<std::string(const json&, const std::string&)> parse_node_json;
    parse_node_json = [&](const json& node_json,
                          const std::string& fallback_id) -> std::string {
      if (!node_json.is_object()) {
        return std::string();
      }

      DialogueNode node;
      node.id = node_json.value("id", fallback_id);
      if (node.id.empty()) {
        node.id = make_generated_id(scene.id + "_node");
      }

      node.speaker_actor =
          parse_actor(node_json.value("speaker_actor", std::string("none")));
      node.speaker_name = node_json.value("speaker_name", std::string());
      node.text = node_json.value("text", std::string());
      node.next_node_id = node_json.value("next_node_id", std::string());
      node.chars_per_second = node_json.value("chars_per_second", 38.f);
      node.start_delay_ms = node_json.value("start_delay_ms", 0.f);
      node.bubble_open_duration_ms =
          node_json.value("bubble_open_duration_ms", 0.f);
      node.choice_appear_delay_ms =
          node_json.value("choice_appear_delay_ms", 0.f);
      node.reveal_skippable =
          node_json.value("reveal_skippable", scene.map_id != "house");
      node.wait_for_input = node_json.value("wait_for_input", true);
      node.auto_advance_ms = node_json.value("auto_advance_ms", 0.f);
      if (node_json.contains("text_color")) {
        node.text_color = parse_text_color(node_json["text_color"], node.text_color);
      }

      if (node_json.contains("choices") && node_json["choices"].is_array()) {
        int choice_index = 0;
        for (const json& choice_json : node_json["choices"]) {
          if (!choice_json.is_object()) {
            ++choice_index;
            continue;
          }

          DialogueChoice choice;
          choice.id = choice_json.value(
              "id", node.id + "_choice_" + std::to_string(choice_index));
          choice.text = choice_json.value("text", std::string());
          choice.next_node_id =
              choice_json.value("next_node_id", std::string());
          choice.locked_next_node_id =
              choice_json.value("locked_next_node_id", std::string());
          choice.travel_biome_id =
              choice_json.value("travel_biome_id", std::string());

          auto parse_reply_chain = [&](const json& reply_nodes_json) {
            if (!reply_nodes_json.is_array()) {
              return;
            }

            std::string first_reply_id;
            std::string previous_reply_id;
            int reply_index = 0;
            for (const json& reply_node_json : reply_nodes_json) {
              const std::string generated_reply_id =
                  node.id + "_choice_" + std::to_string(choice_index) +
                  "_reply_" + std::to_string(reply_index++);
              const std::string reply_id =
                  parse_node_json(reply_node_json, generated_reply_id);
              if (reply_id.empty()) {
                continue;
              }
              if (first_reply_id.empty()) {
                first_reply_id = reply_id;
              }
              if (!previous_reply_id.empty()) {
                auto previous_it = scene.nodes.find(previous_reply_id);
                if (previous_it != scene.nodes.end() &&
                    previous_it->second.next_node_id.empty()) {
                  previous_it->second.next_node_id = reply_id;
                }
              }
              previous_reply_id = reply_id;
            }

            if (!first_reply_id.empty()) {
              choice.next_node_id = first_reply_id;
            }
          };

          if (choice.next_node_id.empty()) {
            if (choice_json.contains("reply_nodes")) {
              parse_reply_chain(choice_json["reply_nodes"]);
            } else if (choice_json.contains("reply")) {
              if (choice_json["reply"].is_array()) {
                parse_reply_chain(choice_json["reply"]);
              } else if (choice_json["reply"].is_object()) {
                json single_reply = json::array();
                single_reply.push_back(choice_json["reply"]);
                parse_reply_chain(single_reply);
              }
            }
          }

          if (!choice.text.empty()) {
            node.choices.push_back(std::move(choice));
          }
          ++choice_index;
        }
      }

      scene.nodes[node.id] = node;
      return node.id;
    };

    for (const json& node_json : scene_json["nodes"]) {
      const std::string parsed_node_id = parse_node_json(node_json, std::string());
      if (scene.entry_node_id.empty() && !parsed_node_id.empty()) {
        scene.entry_node_id = parsed_node_id;
      }
    }

    if (!scene.entry_node_id.empty() && !scene.nodes.empty()) {
      scenes.emplace(scene.id, std::move(scene));
    }
  }

  return !scenes.empty();
}

const DialogueSceneDefinition* DialogueSystem::find_scene(
    const std::string& scene_id) const {
  const auto it = scenes.find(scene_id);
  if (it == scenes.end()) {
    return nullptr;
  }
  return &it->second;
}

const DialogueNode* DialogueSystem::find_node(const std::string& scene_id,
                                              const std::string& node_id) const {
  const DialogueSceneDefinition* scene = find_scene(scene_id);
  if (scene == nullptr) {
    return nullptr;
  }

  const auto node_it = scene->nodes.find(node_id);
  if (node_it == scene->nodes.end()) {
    return nullptr;
  }
  return &node_it->second;
}
