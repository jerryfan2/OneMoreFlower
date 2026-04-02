#include "world_system.hpp"

#include "GLFW/glfw3.h"
#include "audio_system.hpp"
#include "tilemap_system.hpp"
#include "tinyECS/components.hpp"
#include "tinyECS/registry.hpp"
#include "world_init.hpp"
#include "particle_system.hpp"
#include "../ext/stb_image/stb_image.h"
#include "../ext/nlohmann/json.hpp"

#include <cassert>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <limits>
#include <queue>
#include <sstream>
#include <unordered_set>

using json = nlohmann::json;

WorldSystem::WorldSystem() {
  rng = std::default_random_engine(std::random_device()());
  reset_player_progression();
}

WorldSystem::~WorldSystem() {
  if (game_state == GameState::PLAYING) {
    save_player_progression();
  }
  persist_game_progress();
  registry.clear_all_components();
  tilemap_system.clear();
  if (custom_cursor != nullptr) {
    glfwDestroyCursor(custom_cursor);
    custom_cursor = nullptr;
  }
  if (window != nullptr) {
    glfwDestroyWindow(window);
  }
  audioSystem.cleanup();
}

namespace {
constexpr float PASSIVE_REGEN_DELAY_MS = 5000.f;
constexpr float PASSIVE_REGEN_TICK_MS = 1000.f;
constexpr float PASSIVE_REGEN_AMOUNT_PERCENTAGE = 0.05f;
constexpr float MENU_SCREEN_FONT_SCALE = 40.f / 72.f;
constexpr float PLAYER_FULL_SPEED_FRAME_TIME_MS = 140.f;
constexpr float PLAYER_MIN_FRAME_TIME_MS = 90.f;
constexpr float PLAYER_MAX_FRAME_TIME_MS = 260.f;
constexpr float PLAYER_MIN_ANIM_SPEED = 4.f;
constexpr float SHIELD_MOVE_SPEED_MULTIPLIER = 0.52f;
constexpr float SHIELD_EXHAUSTED_MOVE_SPEED_MULTIPLIER = 0.62f;
// constexpr vec2 CHALLENGE_ICON_SIZE = {54.f, 54.f};
// constexpr float CHALLENGE_ICON_MARGIN_RIGHT = 24.f;
// constexpr float CHALLENGE_ICON_Y = 108.f;
constexpr std::string_view DIALOGUE_EMPHASIS_TOKEN = "****";
constexpr float DIALOGUE_EMPHASIS_PRE_PAUSE_MS = 320.f;
constexpr float DIALOGUE_EMPHASIS_POST_PAUSE_MS = 190.f;
constexpr size_t DIALOGUE_EMPHASIS_PRELUDE_WINDOW_CHARS = 10;
constexpr float DIALOGUE_EMPHASIS_PRELUDE_SPEED_MULT = 0.52f;
constexpr float DIALOGUE_BUBBLE_OPEN_DURATION_MS = 360.f;
constexpr float DIALOGUE_BUBBLE_MIN_OPEN_HEIGHT = 4.f;
constexpr float DIALOGUE_CHOICE_APPEAR_DELAY_MS = 640.f;
constexpr float DIALOGUE_CHOICE_ENTRY_DURATION_MS = 260.f;
constexpr float DIALOGUE_CHOICE_ENTRY_STAGGER_MS = 85.f;
constexpr float DIALOGUE_CHOICE_ENTRY_OFFSET_X = 28.f;
constexpr float DIALOGUE_CHOICE_CONFIRM_FLICKER_MS = 260.f;
constexpr float DIALOGUE_CHOICE_CONFIRM_FLICKER_INTERVAL_MS = 45.f;
constexpr float DIALOGUE_CHOICE_POST_CONFIRM_PAUSE_MS = 260.f;
constexpr float TUTORIAL_LESSON_INPUT_UNLOCK_MS = 850.f;
constexpr float TUTORIAL_SWING_LESSON_MIN_MS = 3000.f;
constexpr float TUTORIAL_ROLL_LESSON_MIN_MS = 3000.f;
constexpr int TUTORIAL_SWING_TARGET_COUNT = 1;
constexpr int TUTORIAL_ROLL_TARGET_COUNT = 1;
constexpr int TOWN_FARM_ANIMAL_CLUSTER_COUNT = 2;
constexpr int TOWN_FARM_ANIMAL_SCATTER_COUNT = 1;
constexpr float TOWN_FARM_ANIMAL_MIN_SPACING = 18.f;
constexpr float TOWN_FARM_ANIMAL_FEED_RADIUS = 26.f;
constexpr float AMBIENT_PATH_WAYPOINT_RADIUS = 12.f;
constexpr float MAMA_BOAR_BOSS_DEATH_PAN_MS = 800.f;
constexpr float MAMA_BOAR_BOSS_DEATH_RISE_MS = 2600.f;
constexpr float MAMA_BOAR_BOSS_DEATH_POP_HOLD_MS = 1200.f;
constexpr float MAMA_BOAR_BOSS_DEATH_PAN_BACK_MS = 800.f;
constexpr float MAMA_BOAR_BOSS_DEATH_RISE_PX = 20.f;
constexpr float MAMA_BOAR_BOSS_DEATH_TREMBLE_X = 1.8f;
constexpr float MAMA_BOAR_BOSS_DEATH_TREMBLE_Y = 1.1f;
constexpr float MAMA_BOAR_BOSS_DEATH_TREMBLE_FREQ = 0.035f;
constexpr vec2 MAMA_BOAR_BOSS_FLOWER_SIZE = {18.f, 18.f};
constexpr float MAMA_BOAR_BOSS_FLOWER_ARC_MS = 1100.f;
constexpr float MAMA_BOAR_BOSS_FLOWER_ARC_HEIGHT = 20.f;
constexpr float MAMA_BOAR_BOSS_FLOWER_PICKUP_RADIUS = 18.f;
constexpr float MAMA_BOAR_BOSS_FLOWER_HOVER_HEIGHT = 14.f;
constexpr float MAMA_BOAR_BOSS_FLOWER_BOB_AMPLITUDE = 1.1f;
constexpr float MAMA_BOAR_BOSS_FLOWER_BOB_FREQ = 0.0021f;
constexpr float MAMA_BOAR_BOSS_FLOWER_PULSE_FREQ = 0.0058f;
constexpr int GOD_MODE_STRENGTH_BONUS = 250;
constexpr int GOD_MODE_DEFENSE_BONUS = 50;
constexpr int GOD_MODE_SPEED_BONUS = 18;
constexpr int GOD_MODE_MAX_HP_BONUS = 500;
constexpr int GOD_MODE_GOLD = 9999;
constexpr float ENEMY_GOLD_REWARD_MULTIPLIER = 0.5f;
constexpr vec2 OTHER_BOY_HEAD_SIZE = {16.f, 14.f};
constexpr const char* FINAL_HOUSE_INTRO_CUTSCENE_ID = "final_house_intro";
constexpr const char* FINAL_HOUSE_KILL_CUTSCENE_ID = "final_house_kill";
constexpr const char* FINAL_HOUSE_LEAVE_CUTSCENE_ID = "final_house_leave";
constexpr const char* FINAL_HOUSE_CHOICE_SCENE_ID =
    "final_house_confrontation_dialogue";
constexpr const char* FINAL_ENDING_TEXT = "The End";

bool is_final_flower_map_id(const std::string& map_id) {
  return map_id == "winter_map_boss";
}

int octile_dist(int ax, int ay, int bx, int by) {
  int dx = std::abs(ax - bx);
  int dy = std::abs(ay - by);
  return 10 * (dx + dy) + (14 - 2 * 10) * std::min(dx, dy);
}

std::vector<ivec2> ambient_astar_path(ivec2 start_tile, ivec2 goal_tile,
                                      vec2 half_extents) {
  const TileMap& map = tilemap_system.get_map();
  if (!tilemap_system.in_bounds(start_tile.x, start_tile.y) ||
      !tilemap_system.in_bounds(goal_tile.x, goal_tile.y)) {
    return {};
  }

  if (start_tile.x == goal_tile.x && start_tile.y == goal_tile.y) {
    return {};
  }

  struct Node {
    int x, y, g, f, p;
    bool operator>(const Node& other) const { return f > other.f; }
  };

  auto key = [&map](int x, int y) { return y * (map.width + 1) + x; };
  std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
  std::unordered_set<int> closed;
  std::vector<int> parent_map((map.width + 1) * (map.height + 1), -1);

  open.push({start_tile.x, start_tile.y, 0,
             octile_dist(start_tile.x, start_tile.y, goal_tile.x, goal_tile.y),
             -1});

  static const int dx[] = {1, -1, 0, 0, 1, -1, 1, -1};
  static const int dy[] = {0, 0, 1, -1, 1, -1, -1, 1};

  while (!open.empty()) {
    Node cur = open.top();
    open.pop();

    const int ck = key(cur.x, cur.y);
    if (closed.count(ck)) {
      continue;
    }
    closed.insert(ck);
    parent_map[ck] = cur.p;

    if (cur.x == goal_tile.x && cur.y == goal_tile.y) {
      std::vector<ivec2> path;
      int current = ck;
      while (current != -1) {
        int px = current % (map.width + 1);
        int py = current / (map.width + 1);
        path.push_back({px, py});
        current = parent_map[current];
      }

      if (!path.empty() && path.back().x == start_tile.x &&
          path.back().y == start_tile.y) {
        path.pop_back();
      }
      return path;
    }

    for (int i = 0; i < 8; ++i) {
      int nx = cur.x + dx[i];
      int ny = cur.y + dy[i];
      bool is_goal = (nx == goal_tile.x && ny == goal_tile.y);

      if (!tilemap_system.in_bounds(nx, ny) ||
          (!tilemap_system.is_tile_walkable(nx, ny, half_extents) && !is_goal)) {
        continue;
      }

      if (i >= 4 &&
          (!tilemap_system.is_tile_walkable(nx, cur.y, half_extents) ||
           !tilemap_system.is_tile_walkable(cur.x, ny, half_extents))) {
        continue;
      }

      const int nk = key(nx, ny);
      if (closed.count(nk)) {
        continue;
      }

      const int ng = (i < 4) ? cur.g + 10 : cur.g + 14;
      const int nf = ng + octile_dist(nx, ny, goal_tile.x, goal_tile.y);
      open.push({nx, ny, ng, nf, ck});
    }
  }

  return {};
}
constexpr int HEALTH_BUF_HP_BONUS = 500;
constexpr int DAMAGE_BUF_BONUS = 75;
constexpr int GOLD_BUF_BONUS = 15000;

bool has_equipped_accessory(const Player& player, ShopItemType item_type) {
  return std::find(player.rings.begin(), player.rings.end(), item_type) !=
         player.rings.end();
}

float accessory_gold_multiplier(const Player& player) {
  float multiplier = 1.f;
  if (has_equipped_accessory(player, ShopItemType::FORTUNE_RING)) {
    multiplier += 0.35f;
  }
  return multiplier;
}

float accessory_regen_bonus(const Player& player) {
  float bonus = 0.f;
  if (has_equipped_accessory(player, ShopItemType::RENEWAL_AMULET)) {
    bonus += 0.15f;
  }
  return bonus;
}

struct FarmAnimalSpawnSpec {
  TEXTURE_ASSET_ID texture;
  vec2 size;
  float weight;
  float move_speed;
};

struct BossDeathVisualConfig {
  TEXTURE_ASSET_ID body_texture = TEXTURE_ASSET_ID::TEXTURE_COUNT;
  TEXTURE_ASSET_ID shadow_texture = TEXTURE_ASSET_ID::TEXTURE_COUNT;
  TEXTURE_ASSET_ID flower_texture = TEXTURE_ASSET_ID::FLOWER_REWARD;
  const char* flower_name = "flower";
  vec2 flower_size = MAMA_BOAR_BOSS_FLOWER_SIZE;
  bool shadow_uses_sheet = false;
  int shadow_sheet_rows = 1;
  int shadow_sheet_cols = 1;
  int shadow_sheet_row = 0;
  int shadow_sheet_col = 0;
  float shadow_x_offset = 0.f;
  float shadow_width_multiplier = 1.f;
  float shadow_height_to_width = 0.5f;
  float shadow_y_offset_multiplier = 0.18f;
  float shadow_min_scale_multiplier = 0.45f;
};

BossDeathVisualConfig get_boss_death_visual_config(EnemyType type) {
  switch (type) {
  case EnemyType::MAMA_BOAR:
    return {TEXTURE_ASSET_ID::BOAR_DEATH,
            TEXTURE_ASSET_ID::BOAR_SHADOW,
            TEXTURE_ASSET_ID::FLOWER_REWARD,
            "daffodil",
            MAMA_BOAR_BOSS_FLOWER_SIZE,
            true,
            3,
            3,
            1,
            1,
            0.f,
            0.98f,
            0.5f,
            0.18f,
            0.45f};
  case EnemyType::TREEENT3:
    return {TEXTURE_ASSET_ID::TREEENT3_DEATH_NO_SHADOW,
            TEXTURE_ASSET_ID::TREEENT3_SHADOW,
            TEXTURE_ASSET_ID::FLOWER_REWARD_PANSY,
            "pansy",
            {18.f, 18.f},
            false,
            1,
            1,
            0,
            0,
            4.f,
            0.52f,
            32.f / 48.f,
            0.2f,
            0.42f};
  case EnemyType::SNOW_GOLEM:
    return {TEXTURE_ASSET_ID::SNOW_GOLEM_DEATH_NO_SHADOW,
            TEXTURE_ASSET_ID::SNOW_GOLEM_SHADOW,
            TEXTURE_ASSET_ID::FLOWER_REWARD_LILY,
            "lily",
            {20.f, 20.f},
            false,
            1,
            1,
            0,
            0,
            0.f,
            0.55f,
            48.f / 64.f,
            0.2f,
            0.48f};
  case EnemyType::DEMON_BOSS:
    return {TEXTURE_ASSET_ID::DEMON_BOSS_DEATH_NO_SHADOW,
            TEXTURE_ASSET_ID::DEMON_BOSS_SHADOW,
            TEXTURE_ASSET_ID::FLOWER_REWARD_ROSE,
            "rose",
            {18.f, 18.f},
            false,
            1,
            1,
            0,
            0,
            0.f,
            0.34f,
            1.f,
            0.18f,
            0.46f};
  default:
    return {};
  }
}

const std::array<FarmAnimalSpawnSpec, 6> TOWN_FARM_ANIMAL_SPECS = {{
    {TEXTURE_ASSET_ID::FARM_RABBIT_SHEET, {24.f, 24.f}, 2.8f, 18.f},
    {TEXTURE_ASSET_ID::FARM_RABBIT_CUB_SHEET, {18.f, 18.f}, 1.7f, 17.f},
    {TEXTURE_ASSET_ID::FARM_GOAT_SHEET, {30.f, 30.f}, 1.6f, 14.f},
    {TEXTURE_ASSET_ID::FARM_GOATLING_SHEET, {24.f, 24.f}, 1.4f, 15.f},
    {TEXTURE_ASSET_ID::FARM_GOOSE_SHEET, {24.f, 24.f}, 1.5f, 16.f},
    {TEXTURE_ASSET_ID::FARM_GOSLING_SHEET, {18.f, 18.f}, 1.2f, 16.f},
}};

const std::array<vec2, 5> TOWN_FARM_ANIMAL_SCATTER_ANCHORS = {{
    {118.f, 206.f},
    {208.f, 246.f},
    {262.f, 216.f},
    {308.f, 280.f},
    {360.f, 220.f},
}};

const std::array<vec2, 3> TOWN_FARM_ANIMAL_FARM_ZONE_ANCHORS = {{
    {0.18f, 0.18f},
    {0.52f, 0.24f},
    {0.72f, 0.76f},
}};

void glfw_err_cb(int error, const char *desc) {
  std::cerr << error << ": " << desc << std::endl;
}

float menu_screen_scale(float scale) {
  return scale * MENU_SCREEN_FONT_SCALE;
}

float dialogue_pause_for_char(char ch) {
  switch (ch) {
  case ';':
    return 220.f;
  case ',':
    return 105.f;
  case ':':
    return 145.f;
  case '.':
    return 300.f;
  case '?':
  case '!':
    return 180.f;
  default:
    return 0.f;
  }
}

vec2 normalized_or(vec2 value, vec2 fallback = {1.f, 0.f}) {
  const float len = glm::length(value);
  if (len > 0.01f) {
    return value / len;
  }
  return fallback;
}

std::string melee_weapon_type_to_string(MeleeWeaponType type) {
  switch (type) {
  case MeleeWeaponType::WOOD_SWORD:
    return "wood_sword";
  case MeleeWeaponType::STEEL_SWORD:
    return "steel_sword";
  case MeleeWeaponType::WINDPIERCER:
    return "windpiercer";
  case MeleeWeaponType::STORMFORGED:
    return "stormforged";
  case MeleeWeaponType::IRON_BAT:
    return "iron_bat";
  case MeleeWeaponType::NIGHTFALL:
    return "nightfall";
  case MeleeWeaponType::SKULLSPLITTER:
    return "skullsplitter";
  }

  return "wood_sword";
}

MeleeWeaponType melee_weapon_type_from_string(const std::string& value,
                                              MeleeWeaponType fallback) {
  std::string normalized;
  normalized.reserve(value.size());
  for (const unsigned char ch : value) {
    normalized.push_back((char)std::tolower(ch));
  }

  if (normalized == "wood_sword") {
    return MeleeWeaponType::WOOD_SWORD;
  }
  if (normalized == "steel_sword" || normalized == "sword") {
    return MeleeWeaponType::STEEL_SWORD;
  }
  if (normalized == "windpiercer") {
    return MeleeWeaponType::WINDPIERCER;
  }
  if (normalized == "stormforged") {
    return MeleeWeaponType::STORMFORGED;
  }
  if (normalized == "iron_bat") {
    return MeleeWeaponType::IRON_BAT;
  }
  if (normalized == "nightfall") {
    return MeleeWeaponType::NIGHTFALL;
  }
  if (normalized == "skullsplitter") {
    return MeleeWeaponType::SKULLSPLITTER;
  }
  return fallback;
}

TEXTURE_ASSET_ID melee_weapon_texture(MeleeWeaponType type) {
  switch (type) {
  case MeleeWeaponType::WOOD_SWORD:    return TEXTURE_ASSET_ID::WOOD_SWORD;
  case MeleeWeaponType::STEEL_SWORD:   return TEXTURE_ASSET_ID::SWORD;
  case MeleeWeaponType::IRON_BAT:      return TEXTURE_ASSET_ID::IRONBAT;
  case MeleeWeaponType::WINDPIERCER:   return TEXTURE_ASSET_ID::SWORD2;
  case MeleeWeaponType::STORMFORGED:   return TEXTURE_ASSET_ID::SWORD4;
  case MeleeWeaponType::NIGHTFALL:     return TEXTURE_ASSET_ID::SWORD3;
  case MeleeWeaponType::SKULLSPLITTER: return TEXTURE_ASSET_ID::SWORD6;
  }

  return TEXTURE_ASSET_ID::WOOD_SWORD;
}

const OwnedProjectileWeapon* find_owned_projectile_weapon(
    const Player& player, ProjectileWeaponType type);

TEXTURE_ASSET_ID projectile_weapon_texture(ProjectileWeaponType type) {
  switch (type) {
  case ProjectileWeaponType::NONE:
    return TEXTURE_ASSET_ID::TEXTURE_COUNT;
  case ProjectileWeaponType::SHIELD:
  case ProjectileWeaponType::IRON_SHIELD:
  case ProjectileWeaponType::TOWER_SHIELD:
    return TEXTURE_ASSET_ID::SHIELD;
  case ProjectileWeaponType::WOOD_BOW:
    return TEXTURE_ASSET_ID::BOW1;
  case ProjectileWeaponType::HUNTERS_BOW:
    return TEXTURE_ASSET_ID::BOW3;
  case ProjectileWeaponType::LONGBOW:
    return TEXTURE_ASSET_ID::BOW5;
  case ProjectileWeaponType::WAR_BOW:
    return TEXTURE_ASSET_ID::BOW7;
  case ProjectileWeaponType::SWIFT_BOW:
    return TEXTURE_ASSET_ID::BOW9;
  case ProjectileWeaponType::HEAVY_CROSSBOW:
    return TEXTURE_ASSET_ID::BOW5;
  case ProjectileWeaponType::BOOMERANG:
    return TEXTURE_ASSET_ID::BOOMERANG;
  }

  return TEXTURE_ASSET_ID::TEXTURE_COUNT;
}

bool is_projectile_weapon_unlocked(const Player& player,
                                   ProjectileWeaponType type) {
  if (type == ProjectileWeaponType::NONE) {
    return true;
  }
  if (!player.owned_projectile_weapons.empty()) {
    return find_owned_projectile_weapon(player, type) != nullptr;
  }

  switch (type) {
  case ProjectileWeaponType::NONE:
    return true;
  case ProjectileWeaponType::SHIELD:
  case ProjectileWeaponType::IRON_SHIELD:
  case ProjectileWeaponType::TOWER_SHIELD:
    return player.shield_unlocked;
  case ProjectileWeaponType::WOOD_BOW:
  case ProjectileWeaponType::HUNTERS_BOW:
  case ProjectileWeaponType::LONGBOW:
  case ProjectileWeaponType::WAR_BOW:
  case ProjectileWeaponType::SWIFT_BOW:
  case ProjectileWeaponType::HEAVY_CROSSBOW:
    return player.bow_unlocked;
  case ProjectileWeaponType::BOOMERANG:
    return player.boomerang_unlocked;
  }

  return false;
}

ProjectileWeaponType first_unlocked_bow_weapon(const Player& player) {
  constexpr std::array<ProjectileWeaponType, 6> order = {
      ProjectileWeaponType::WOOD_BOW,      ProjectileWeaponType::HUNTERS_BOW,
      ProjectileWeaponType::LONGBOW,       ProjectileWeaponType::WAR_BOW,
      ProjectileWeaponType::SWIFT_BOW,     ProjectileWeaponType::HEAVY_CROSSBOW,
  };
  for (ProjectileWeaponType type : order) {
    if (is_projectile_weapon_unlocked(player, type)) {
      return type;
    }
  }
  return ProjectileWeaponType::NONE;
}

ProjectileWeaponType equipped_projectile_for_type(const Player& player,
                                                  ProjectileWeaponType type) {
  if (is_shield_weapon_type(type)) {
    if (is_projectile_weapon_unlocked(player, player.equipped_shield)) {
      return player.equipped_shield;
    }
    for (ProjectileWeaponType t : {ProjectileWeaponType::SHIELD,
                                   ProjectileWeaponType::IRON_SHIELD,
                                   ProjectileWeaponType::TOWER_SHIELD}) {
      if (is_projectile_weapon_unlocked(player, t)) {
        return t;
      }
    }
    return ProjectileWeaponType::NONE;
  }
  if (type == ProjectileWeaponType::BOOMERANG) {
    return is_projectile_weapon_unlocked(player, player.equipped_boomerang)
               ? player.equipped_boomerang
               : (is_projectile_weapon_unlocked(player, ProjectileWeaponType::BOOMERANG)
                      ? ProjectileWeaponType::BOOMERANG
                      : ProjectileWeaponType::NONE);
  }
  if (is_bow_weapon_type(type)) {
    if (is_projectile_weapon_unlocked(player, player.equipped_bow)) {
      return player.equipped_bow;
    }
    return first_unlocked_bow_weapon(player);
  }
  return is_projectile_weapon_unlocked(player, type) ? type
                                                     : ProjectileWeaponType::NONE;
}

ProjectileWeaponType first_unlocked_projectile_weapon(const Player& player) {
  constexpr std::array<ProjectileWeaponType, 3> order = {
      ProjectileWeaponType::SHIELD,
      ProjectileWeaponType::WOOD_BOW,
      ProjectileWeaponType::BOOMERANG,
  };
  for (ProjectileWeaponType type : order) {
    const ProjectileWeaponType equipped = equipped_projectile_for_type(player, type);
    if (equipped != ProjectileWeaponType::NONE) {
      return equipped;
    }
  }
  return ProjectileWeaponType::NONE;
}

ProjectileWeaponType cycle_unlocked_projectile_weapon(
    const Player& player, ProjectileWeaponType current) {
  std::vector<ProjectileWeaponType> unlocked;
  for (ProjectileWeaponType type : {ProjectileWeaponType::SHIELD,
                                    ProjectileWeaponType::WOOD_BOW,
                                    ProjectileWeaponType::BOOMERANG}) {
    const ProjectileWeaponType equipped = equipped_projectile_for_type(player, type);
    if (equipped != ProjectileWeaponType::NONE) {
      unlocked.push_back(equipped);
    }
  }

  if (unlocked.empty()) {
    return ProjectileWeaponType::NONE;
  }

  auto it = std::find(unlocked.begin(), unlocked.end(), current);
  if (it == unlocked.end()) {
    return unlocked.front();
  }

  ++it;
  if (it == unlocked.end()) {
    return unlocked.front();
  }
  return *it;
}

constexpr std::array<MeleeWeaponType, 7> SHOP_SWORD_TYPES = {
    MeleeWeaponType::WOOD_SWORD,   MeleeWeaponType::STEEL_SWORD,
    MeleeWeaponType::IRON_BAT,     MeleeWeaponType::WINDPIERCER,
    MeleeWeaponType::STORMFORGED,  MeleeWeaponType::NIGHTFALL,
    MeleeWeaponType::SKULLSPLITTER};

struct ShopProjectileEntry {
  ProjectileWeaponType type = ProjectileWeaponType::NONE;
  const char* name = "";
  const char* stats_text = "";
  const char* stats_text2 = "";
  int cost = 0;
  bool boomerang_only = false;
};

constexpr std::array<ShopProjectileEntry, 7> SHOP_PROJECTILE_ENTRIES = {{
    {ProjectileWeaponType::BOOMERANG, "Boomerang",
     "dmg 14, speed 26", "kb 90, return 32", 50, true},
    {ProjectileWeaponType::WOOD_BOW, "Wood Bow",
     "dmg 14, speed 20", "kb 40, charge 1.0s", 50, false},
    {ProjectileWeaponType::HUNTERS_BOW, "Hunter's Bow",
     "dmg 18, speed 24", "kb 45, charge 0.8s", 180, false},
    {ProjectileWeaponType::SWIFT_BOW, "Swift Bow",
     "dmg 16, speed 28", "kb 35, charge 0.6s", 240, false},
    {ProjectileWeaponType::LONGBOW, "Longbow",
     "dmg 22, speed 30", "kb 50, charge 1.2s", 260, false},
    {ProjectileWeaponType::WAR_BOW, "War Bow",
     "dmg 30, speed 22", "kb 70, charge 1.4s", 320, false},
    {ProjectileWeaponType::HEAVY_CROSSBOW, "Heavy Crossbow",
     "dmg 40, speed 18", "kb 80, charge 1.8s", 420, false},
}};

struct ShopEnchantmentEntry {
  const char* name = "";
  const char* description = "";
  int cost = 100;
  bool boomerang_only = false;
  WeaponEnchantmentType type = WeaponEnchantmentType::NONE;
};

constexpr std::array<ShopEnchantmentEntry, 5> SHOP_SWORD_ENCHANTMENTS = {{
    {"Frost Scroll", "Hits slow enemies by 25%", 200, false, WeaponEnchantmentType::FROST},
    {"Knockback Scroll", "+10% knockback", 200, false, WeaponEnchantmentType::KNOCKBACK},
    {"Flame Scroll", "Hits apply 7% burn damage bonus (3s)", 250, false, WeaponEnchantmentType::FLAME},
    {"Poison Scroll", "Hits apply 3% poison damage bonus (5s)", 250, false, WeaponEnchantmentType::POISON},
    {"Blood Scroll", "Heal +15% of damage dealt", 500, false, WeaponEnchantmentType::BLOOD},
}};

constexpr std::array<ShopProjectileEntry, 1> SHOP_SHIELD_ENTRIES = {{
    {ProjectileWeaponType::SHIELD, "Buckler", "hold 4s, rch 1.0s/s", "exh 1.5s", 0, false},
}};

constexpr std::array<ShopEnchantmentEntry, 4> SHOP_PROJECTILE_ENCHANTMENTS = {{
    {"Frost Scroll", "Hits slow enemies by 25%", 200, false, WeaponEnchantmentType::FROST},
    {"Knockback Scroll", "+10% knockback", 200, false, WeaponEnchantmentType::KNOCKBACK},
    {"Flame Scroll", "Hits apply 7% burn damage bonus (3s)", 250, false, WeaponEnchantmentType::FLAME},
    {"Poison Scroll", "Hits apply 3% poison damage bonus (5s)", 250, false, WeaponEnchantmentType::POISON},
}};

bool point_in_rect(vec2 point, vec2 position, vec2 size,
                   vec2 padding = {0.f, 0.f}) {
  const vec2 min = position - padding;
  const vec2 max = position + size + padding;
  return point.x >= min.x && point.x <= max.x && point.y >= min.y &&
         point.y <= max.y;
}

std::string projectile_weapon_type_to_string(ProjectileWeaponType type) {
  switch (type) {
  case ProjectileWeaponType::NONE:
    return "none";
  case ProjectileWeaponType::SHIELD:
    return "shield";
  case ProjectileWeaponType::IRON_SHIELD:
    return "iron_shield";
  case ProjectileWeaponType::TOWER_SHIELD:
    return "tower_shield";
  case ProjectileWeaponType::WOOD_BOW:
    return "wood_bow";
  case ProjectileWeaponType::HUNTERS_BOW:
    return "hunters_bow";
  case ProjectileWeaponType::LONGBOW:
    return "longbow";
  case ProjectileWeaponType::WAR_BOW:
    return "war_bow";
  case ProjectileWeaponType::SWIFT_BOW:
    return "swift_bow";
  case ProjectileWeaponType::HEAVY_CROSSBOW:
    return "heavy_crossbow";
  case ProjectileWeaponType::BOOMERANG:
    return "boomerang";
  }

  return "bow";
}

std::string weapon_enchantment_type_to_string(WeaponEnchantmentType type) {
  switch (type) {
  case WeaponEnchantmentType::NONE:
    return "none";
  case WeaponEnchantmentType::FLAME:
    return "flame";
  case WeaponEnchantmentType::FROST:
    return "frost";
  case WeaponEnchantmentType::POISON:
    return "poison";
  case WeaponEnchantmentType::KNOCKBACK:
    return "knockback";
  case WeaponEnchantmentType::BLOOD:
    return "blood";
  case WeaponEnchantmentType::PIERCER:
    return "piercer";
  case WeaponEnchantmentType::WIND:
    return "wind";
  case WeaponEnchantmentType::RETURN:
    return "return";
  }

  return "none";
}

WeaponEnchantmentType weapon_enchantment_type_from_string(
    const std::string& value, WeaponEnchantmentType fallback) {
  std::string normalized;
  normalized.reserve(value.size());
  for (const unsigned char ch : value) {
    normalized.push_back((char)std::tolower(ch));
  }

  if (normalized == "none") {
    return WeaponEnchantmentType::NONE;
  }
  if (normalized == "flame") {
    return WeaponEnchantmentType::FLAME;
  }
  if (normalized == "frost") {
    return WeaponEnchantmentType::FROST;
  }
  if (normalized == "poison") {
    return WeaponEnchantmentType::POISON;
  }
  if (normalized == "knockback") {
    return WeaponEnchantmentType::KNOCKBACK;
  }
  if (normalized == "blood") {
    return WeaponEnchantmentType::BLOOD;
  }
  if (normalized == "piercer") {
    return WeaponEnchantmentType::PIERCER;
  }
  if (normalized == "wind") {
    return WeaponEnchantmentType::WIND;
  }
  if (normalized == "return") {
    return WeaponEnchantmentType::RETURN;
  }
  return fallback;
}

ProjectileWeaponType projectile_weapon_type_from_string(
    const std::string& value, ProjectileWeaponType fallback) {
  std::string normalized;
  normalized.reserve(value.size());
  for (const unsigned char ch : value) {
    normalized.push_back((char)std::tolower(ch));
  }

  if (normalized == "none") {
    return ProjectileWeaponType::NONE;
  }
  if (normalized == "shield") {
    return ProjectileWeaponType::SHIELD;
  }
  if (normalized == "iron_shield") {
    return ProjectileWeaponType::IRON_SHIELD;
  }
  if (normalized == "tower_shield") {
    return ProjectileWeaponType::TOWER_SHIELD;
  }
  if (normalized == "bow" || normalized == "wood_bow") {
    return ProjectileWeaponType::WOOD_BOW;
  }
  if (normalized == "hunters_bow" || normalized == "hunter_bow") {
    return ProjectileWeaponType::HUNTERS_BOW;
  }
  if (normalized == "longbow") {
    return ProjectileWeaponType::LONGBOW;
  }
  if (normalized == "war_bow") {
    return ProjectileWeaponType::WAR_BOW;
  }
  if (normalized == "swift_bow") {
    return ProjectileWeaponType::SWIFT_BOW;
  }
  if (normalized == "heavy_crossbow") {
    return ProjectileWeaponType::HEAVY_CROSSBOW;
  }
  if (normalized == "boomerang") {
    return ProjectileWeaponType::BOOMERANG;
  }
  return fallback;
}

OwnedMeleeWeapon* find_owned_melee_weapon(Player& player, MeleeWeaponType type) {
  for (OwnedMeleeWeapon& owned : player.owned_melee_weapons) {
    if (owned.type == type) {
      return &owned;
    }
  }
  return nullptr;
}

const OwnedMeleeWeapon* find_owned_melee_weapon(const Player& player,
                                                MeleeWeaponType type) {
  for (const OwnedMeleeWeapon& owned : player.owned_melee_weapons) {
    if (owned.type == type) {
      return &owned;
    }
  }
  return nullptr;
}

OwnedProjectileWeapon* find_owned_projectile_weapon(Player& player,
                                                    ProjectileWeaponType type) {
  for (OwnedProjectileWeapon& owned : player.owned_projectile_weapons) {
    if (owned.type == type) {
      return &owned;
    }
  }
  return nullptr;
}

const OwnedProjectileWeapon* find_owned_projectile_weapon(
    const Player& player, ProjectileWeaponType type) {
  for (const OwnedProjectileWeapon& owned : player.owned_projectile_weapons) {
    if (owned.type == type) {
      return &owned;
    }
  }
  return nullptr;
}

bool owns_melee_weapon_enchantment(const Player& player, MeleeWeaponType type,
                                   WeaponEnchantmentType enchantment) {
  for (const OwnedMeleeWeapon& owned : player.owned_melee_weapons) {
    if (owned.type == type &&
        std::find(owned.enchantments.begin(), owned.enchantments.end(), enchantment) !=
            owned.enchantments.end()) {
      return true;
    }
  }
  return false;
}

bool owns_projectile_weapon_enchantment(const Player& player,
                                        ProjectileWeaponType type,
                                        WeaponEnchantmentType enchantment) {
  for (const OwnedProjectileWeapon& owned : player.owned_projectile_weapons) {
    if (owned.type == type &&
        std::find(owned.enchantments.begin(), owned.enchantments.end(), enchantment) !=
            owned.enchantments.end()) {
      return true;
    }
  }
  return false;
}

void upsert_owned_melee_weapon(Player& player, MeleeWeaponType type,
                               WeaponEnchantmentType enchantment) {
  if (OwnedMeleeWeapon* owned = find_owned_melee_weapon(player, type)) {
    if (enchantment == WeaponEnchantmentType::NONE) {
      return;
    }
    if (std::find(owned->enchantments.begin(), owned->enchantments.end(), enchantment) ==
        owned->enchantments.end()) {
      owned->enchantments.push_back(enchantment);
    }
    return;
  }

  OwnedMeleeWeapon owned;
  owned.type = type;
  if (enchantment != WeaponEnchantmentType::NONE) {
    owned.enchantments.push_back(enchantment);
  }
  player.owned_melee_weapons.push_back(std::move(owned));
}

void upsert_owned_projectile_weapon(Player& player, ProjectileWeaponType type,
                                    WeaponEnchantmentType enchantment) {
  if (type == ProjectileWeaponType::NONE) {
    return;
  }
  if (OwnedProjectileWeapon* owned = find_owned_projectile_weapon(player, type)) {
    if (enchantment == WeaponEnchantmentType::NONE) {
      return;
    }
    if (std::find(owned->enchantments.begin(), owned->enchantments.end(), enchantment) ==
        owned->enchantments.end()) {
      owned->enchantments.push_back(enchantment);
    }
    return;
  }

  OwnedProjectileWeapon owned;
  owned.type = type;
  if (enchantment != WeaponEnchantmentType::NONE) {
    owned.enchantments.push_back(enchantment);
  }
  player.owned_projectile_weapons.push_back(std::move(owned));
}

WeaponEnchantmentType owned_melee_enchantment_for(
    const Player& player, MeleeWeaponType type,
    WeaponEnchantmentType fallback = WeaponEnchantmentType::NONE) {
  if (fallback != WeaponEnchantmentType::NONE &&
      owns_melee_weapon_enchantment(player, type, fallback)) {
    return fallback;
  }
  for (const OwnedMeleeWeapon& owned : player.owned_melee_weapons) {
    if (owned.type == type && !owned.enchantments.empty()) {
      return owned.enchantments.front();
    }
  }
  return WeaponEnchantmentType::NONE;
}

WeaponEnchantmentType owned_projectile_enchantment_for(
    const Player& player, ProjectileWeaponType type,
    WeaponEnchantmentType fallback = WeaponEnchantmentType::NONE) {
  if (fallback != WeaponEnchantmentType::NONE &&
      owns_projectile_weapon_enchantment(player, type, fallback)) {
    return fallback;
  }
  for (const OwnedProjectileWeapon& owned : player.owned_projectile_weapons) {
    if (owned.type == type && !owned.enchantments.empty()) {
      return owned.enchantments.front();
    }
  }
  return WeaponEnchantmentType::NONE;
}

void refresh_weapon_unlock_flags(Player& player) {
  player.melee_unlocked = !player.owned_melee_weapons.empty();
  player.shield_unlocked =
      find_owned_projectile_weapon(player, ProjectileWeaponType::SHIELD) != nullptr;
  player.boomerang_unlocked =
      find_owned_projectile_weapon(player, ProjectileWeaponType::BOOMERANG) != nullptr;
  player.bow_unlocked = false;
  for (const OwnedProjectileWeapon& owned : player.owned_projectile_weapons) {
    if (is_bow_weapon_type(owned.type)) {
      player.bow_unlocked = true;
      break;
    }
  }

  if (player.shield_unlocked) {
    if (player.equipped_shield == ProjectileWeaponType::NONE ||
        !is_projectile_weapon_unlocked(player, player.equipped_shield)) {
      for (ProjectileWeaponType t : {ProjectileWeaponType::SHIELD,
                                     ProjectileWeaponType::IRON_SHIELD,
                                     ProjectileWeaponType::TOWER_SHIELD}) {
        if (is_projectile_weapon_unlocked(player, t)) {
          player.equipped_shield = t;
          break;
        }
      }
    }
  } else {
    player.equipped_shield = ProjectileWeaponType::NONE;
  }
  player.equipped_boomerang =
      player.boomerang_unlocked ? ProjectileWeaponType::BOOMERANG
                                : ProjectileWeaponType::NONE;
  player.equipped_bow = first_unlocked_bow_weapon(player);
}

void equip_owned_melee_weapon(Player& player, MeleeWeaponType type) {
  player.melee = type;
  player.melee_enchantment = owned_melee_enchantment_for(
      player, type, player.melee_enchantment);
}

void equip_owned_projectile_weapon(Player& player, ProjectileWeaponType type) {
  ProjectileWeaponType equipped_type = equipped_projectile_for_type(player, type);
  if (is_bow_weapon_type(type) && is_projectile_weapon_unlocked(player, type)) {
    equipped_type = type;
  } else if (equipped_type == ProjectileWeaponType::NONE &&
             is_projectile_weapon_unlocked(player, type)) {
    equipped_type = type;
  }

  if (is_shield_weapon_type(type) && is_projectile_weapon_unlocked(player, type)) {
    equipped_type = type;
  }

  if (is_shield_weapon_type(equipped_type)) {
    player.equipped_shield = equipped_type;
    const float new_max = get_shield_weapon_stats(equipped_type).hold_ms;
    player.shield_charge_ms = std::min(player.shield_charge_ms, new_max);
  } else if (equipped_type == ProjectileWeaponType::BOOMERANG) {
    player.equipped_boomerang = ProjectileWeaponType::BOOMERANG;
  } else if (is_bow_weapon_type(equipped_type)) {
    player.equipped_bow = equipped_type;
  }

  player.projectile = equipped_type;
  player.projectile_enchantment = owned_projectile_enchantment_for(
      player, equipped_type, WeaponEnchantmentType::NONE);
}

void prune_inactive_boomerangs(Player& player) {
  player.active_boomerangs.erase(
      std::remove_if(player.active_boomerangs.begin(),
                     player.active_boomerangs.end(),
                     [](Entity entity) { return !registry.projectiles.has(entity); }),
      player.active_boomerangs.end());
}

int enemy_gold_reward(EnemyType type) {
  switch (type) {
  case EnemyType::HARE:
  case EnemyType::BAT:
    return 18;
  case EnemyType::BOAR:
    return 20;
  case EnemyType::FOX:
    return 24;
  case EnemyType::PLANT1:
    return 30;
  case EnemyType::PLANT2:
    return 34;
  case EnemyType::ORC1:
    return 40;
  case EnemyType::PLANT3:
    return 46;
  default:
    break;
  }

  switch (type) {
  case EnemyType::ORC2:
    return 54;
  case EnemyType::DEMON1:
    return 72;
  case EnemyType::TREEENT1:
    return 60;
  case EnemyType::BEHOLDER1:
    return 82;
  case EnemyType::ORC3:
    return 64;
  case EnemyType::MAMA_BOAR:
    return 520;
  case EnemyType::DEMON2:
  case EnemyType::TREEENT2:
    return 96;
  case EnemyType::SLIME1:
    return 88;
  case EnemyType::GHOST1:
    return 94;
  case EnemyType::TREEENT3:
    return 1020;
  case EnemyType::DEMON3:
    return 118;
  case EnemyType::BEHOLDER2:
    return 132;
  case EnemyType::GOLEM1:
    return 156;
  case EnemyType::SNOW_GOLEM_BOSSLING:
  case EnemyType::SLIME2:
    return 110;
  case EnemyType::GHOST2:
    return 126;
  case EnemyType::BEHOLDER3:
    return 168;
  case EnemyType::SLIME3:
    return 138;
  case EnemyType::GHOST3:
    return 152;
  case EnemyType::GOLEM2:
    return 224;
  case EnemyType::GOLEM3:
    return 320;
  case EnemyType::DEMON_BOSS:
    return 1520;
  case EnemyType::SNOW_GOLEM:
    return 2520;
  case EnemyType::HEALING_BEACON:
    return 0;
  default:
    return 0;
  }
}
void apply_player_aim_pose(Player& player, SpriteSheet& ss, vec2 aim) {
  ss.row = (aim.y >= 0.f) ? 0 : 1;
  ss.flip_x = (aim.x < 0.f);
  player.facing_row = ss.row;
  player.facing_left = ss.flip_x;
  player.attack_aim_dir = aim;
}

int player_movement_frame_count_for_row(int row);
void apply_player_movement_animation(SpriteSheet& ss, float speed,
                                     float full_run_speed);

void apply_player_cutscene_idle_pose(Player& player, SpriteSheet& ss, vec2 aim) {
  apply_player_aim_pose(player, ss, aim);
  ss.col = 0;
  ss.frame_count = 1;
  ss.frame_time_ms = 180.f;
  ss.loop = true;
  ss.is_finished = false;
}

void apply_player_cutscene_walk_pose(Player& player, SpriteSheet& ss, vec2 dir,
                                     float speed) {
  apply_player_aim_pose(player, ss, normalized_or(dir, player.attack_aim_dir));
  apply_player_movement_animation(ss, speed, PLAYER_SPEED);
  ss.loop = true;
  ss.is_finished = false;
}

void apply_npc_facing_pose(SpriteSheet& ss, vec2 dir) {
  vec2 facing = normalized_or(dir, {1.f, 0.f});
  ss.flip_x = false;
  if (std::abs(facing.x) >= std::abs(facing.y)) {
    ss.row = (facing.x < 0.f) ? 1 : 2;
  } else {
    ss.row = (facing.y < 0.f) ? 3 : 0;
  }
}

vec2 direction_vector_from_name(const std::string& dir) {
  if (dir == "left") {
    return {-1.f, 0.f};
  }
  if (dir == "right") {
    return {1.f, 0.f};
  }
  if (dir == "up") {
    return {0.f, -1.f};
  }
  if (dir == "down") {
    return {0.f, 1.f};
  }
  return {0.f, 0.f};
}

bool has_suffix(const std::string& value, const std::string& suffix) {
  return value.size() >= suffix.size() &&
         value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

int player_movement_frame_count_for_row(int row) {
  return row == 1 ? 2 : 3;
}

void apply_player_movement_animation(SpriteSheet& ss, float speed,
                                     float full_run_speed) {
  if (speed <= PLAYER_MIN_ANIM_SPEED || full_run_speed <= 0.01f) {
    ss.col = 0;
    ss.frame_count = 1;
    return;
  }

  ss.frame_count = player_movement_frame_count_for_row(ss.row);
  if (ss.col >= ss.frame_count) {
    ss.col = 0;
  }

  const float speed_ratio =
      std::clamp(speed / full_run_speed, 0.15f, 1.6f);
  ss.frame_time_ms =
      std::clamp(PLAYER_FULL_SPEED_FRAME_TIME_MS / speed_ratio,
                 PLAYER_MIN_FRAME_TIME_MS, PLAYER_MAX_FRAME_TIME_MS);
}

vec2 get_nearest_exit_center(const TileMap &map, vec2 from) {
  vec2 nearest = from;
  float best_dist_sq = std::numeric_limits<float>::max();
  for (const CollisionShape &exit_shape : map.exits) {
    vec2 min_b = {exit_shape.x, exit_shape.y};
    vec2 max_b = {exit_shape.x + exit_shape.width, exit_shape.y + exit_shape.height};
    if (exit_shape.type == CollisionShape::Type::POLYGON &&
        !exit_shape.polygon_points.empty()) {
      min_b = {exit_shape.x + exit_shape.polygon_points[0].x,
               exit_shape.y + exit_shape.polygon_points[0].y};
      max_b = min_b;
      for (const vec2 &pt : exit_shape.polygon_points) {
        vec2 wp = {exit_shape.x + pt.x, exit_shape.y + pt.y};
        min_b.x = std::min(min_b.x, wp.x);
        min_b.y = std::min(min_b.y, wp.y);
        max_b.x = std::max(max_b.x, wp.x);
        max_b.y = std::max(max_b.y, wp.y);
      }
    }
    vec2 c = (min_b + max_b) * 0.5f;
    float d2 = glm::dot(c - from, c - from);
    if (d2 < best_dist_sq) {
      best_dist_sq = d2;
      nearest = c;
    }
  }
  return nearest;
}

vec2 get_shape_center(const CollisionShape& shape) {
  vec2 min_b = {shape.x, shape.y};
  vec2 max_b = {shape.x + shape.width, shape.y + shape.height};
  if (shape.type == CollisionShape::Type::POLYGON && !shape.polygon_points.empty()) {
    min_b = {shape.x + shape.polygon_points[0].x, shape.y + shape.polygon_points[0].y};
    max_b = min_b;
    for (const vec2& pt : shape.polygon_points) {
      vec2 wp = {shape.x + pt.x, shape.y + pt.y};
      min_b.x = std::min(min_b.x, wp.x);
      min_b.y = std::min(min_b.y, wp.y);
      max_b.x = std::max(max_b.x, wp.x);
      max_b.y = std::max(max_b.y, wp.y);
    }
  }
  return (min_b + max_b) * 0.5f;
}

vec2 get_shape_half_extents(const CollisionShape& shape) {
  vec2 min_b = {shape.x, shape.y};
  vec2 max_b = {shape.x + shape.width, shape.y + shape.height};
  if (shape.type == CollisionShape::Type::POLYGON &&
      !shape.polygon_points.empty()) {
    min_b = {shape.x + shape.polygon_points[0].x,
             shape.y + shape.polygon_points[0].y};
    max_b = min_b;
    for (const vec2& pt : shape.polygon_points) {
      vec2 wp = {shape.x + pt.x, shape.y + pt.y};
      min_b.x = std::min(min_b.x, wp.x);
      min_b.y = std::min(min_b.y, wp.y);
      max_b.x = std::max(max_b.x, wp.x);
      max_b.y = std::max(max_b.y, wp.y);
    }
  }
  return (max_b - min_b) * 0.5f;
}

bool aabb_overlaps_shape_bounds(vec2 center, vec2 half_extents,
                                const CollisionShape& shape) {
  const vec2 shape_center = get_shape_center(shape);
  const vec2 shape_half = get_shape_half_extents(shape);
  const vec2 delta = glm::abs(center - shape_center);
  return delta.x <= (half_extents.x + shape_half.x) &&
         delta.y <= (half_extents.y + shape_half.y);
}

const SpawnZoneArea* find_spawn_zone_by_name(const TileMap& map,
                                             const std::string& name) {
  for (const SpawnZoneArea& zone : map.spawn_zones) {
    if (zone.name == name) {
      return &zone;
    }
  }
  return nullptr;
}

bool point_in_spawn_zone(vec2 point, const SpawnZoneArea& zone) {
  const vec2 min = zone.position;
  const vec2 max = zone.position + zone.size;
  return point.x >= min.x && point.x <= max.x && point.y >= min.y &&
         point.y <= max.y;
}

int ambient_critter_row_for_dir(vec2 dir) {
  if (std::abs(dir.x) >= std::abs(dir.y)) {
    return dir.x >= 0.f ? 2 : 3;
  }
  return dir.y >= 0.f ? 0 : 1;
}

vec2 get_safe_spawn_from_shape(const TileMap& map, const CollisionShape& shape) {
  vec2 spawn = get_shape_center(shape);
  vec2 map_center = {
      (map.width * map.tile_width) * 0.5f,
      (map.height * map.tile_height) * 0.5f
  };

  const vec2 player_half = PLAYER_SIZE * 0.5f;
  const float spawn_padding = 4.f;

  if (shape.width >= shape.height) {
    const float dir_y = (spawn.y <= map_center.y) ? 1.f : -1.f;
    spawn.y += dir_y * (shape.height * 0.5f + player_half.y + spawn_padding);
  } else {
    const float dir_x = (spawn.x <= map_center.x) ? 1.f : -1.f;
    spawn.x += dir_x * (shape.width * 0.5f + player_half.x + spawn_padding);
  }

  const float map_w = (float)(map.width * map.tile_width);
  const float map_h = (float)(map.height * map.tile_height);
  spawn.x = std::clamp(spawn.x, player_half.x, map_w - player_half.x);
  spawn.y = std::clamp(spawn.y, player_half.y, map_h - player_half.y);
  return spawn;
}

vec2 get_entrance_spawn_by_name(const TileMap& map, const std::string& entrance_name) {
  for (const auto& entrance : map.entrances) {
    if (entrance.name == entrance_name) {
      return get_safe_spawn_from_shape(map, entrance);
    }
  }
  return {0.f, 0.f};
}

vec2 get_transition_spawn_by_name(const TileMap& map,
                                  const std::string& transition_name) {
  for (const auto& transition : map.transitions) {
    if (transition.name == transition_name) {
      return get_safe_spawn_from_shape(map, transition.shape);
    }
  }
  return {0.f, 0.f};
}

vec2 get_spawn_position_with_fallbacks(const TileMap& map,
                                       const std::string& spawn_name) {
  if (spawn_name.empty()) {
    return {0.f, 0.f};
  }

  vec2 spawn_pos = tilemap_system.get_spawn_position(spawn_name);
  if (spawn_pos.x != 0.f || spawn_pos.y != 0.f) {
    return spawn_pos;
  }

  if (spawn_name == "player_spawn_entrance") {
    spawn_pos = tilemap_system.get_spawn_position("player_spawn_entrace");
    if (spawn_pos.x != 0.f || spawn_pos.y != 0.f) {
      return spawn_pos;
    }
    return get_transition_spawn_by_name(map, "prev");
  }

  if (spawn_name == "player_spawn_entrance_2") {
    spawn_pos = tilemap_system.get_spawn_position("player_spawn_entrance");
    if (spawn_pos.x != 0.f || spawn_pos.y != 0.f) {
      return spawn_pos;
    }
    return get_transition_spawn_by_name(map, "prev");
  }

  if (spawn_name == "player_spawn_exit") {
    return get_transition_spawn_by_name(map, "next");
  }

  return {0.f, 0.f};
}

bool is_boss_map_id(const std::string& map_id) {
  return map_id.find("boss") != std::string::npos;
}

bool has_boss_intro_camera_pan(const std::string& map_id) {
  return is_boss_map_id(map_id) || map_id == "tutorialmap4";
}

float ease_in_out_cubic(float t) {
  t = std::clamp(t, 0.f, 1.f);
  if (t < 0.5f) {
    return 4.f * t * t * t;
  }
  const float inv = -2.f * t + 2.f;
  return 1.f - 0.5f * inv * inv * inv;
}

float ease_in_out_smoother(float t) {
  t = std::clamp(t, 0.f, 1.f);
  return t * t * t * (t * (t * 6.f - 15.f) + 10.f);
}

float ease_out_cubic(float t) {
  t = std::clamp(t, 0.f, 1.f);
  const float inv = 1.f - t;
  return 1.f - inv * inv * inv;
}

vec2 smoother_eased_lerp(vec2 from, vec2 to, float t) {
  return from + (to - from) * ease_in_out_smoother(t);
}

size_t adjust_visible_chars_for_emphasis_token(const std::string& text,
                                               size_t visible_chars) {
  size_t search_pos = 0;
  while (true) {
    const size_t emphasis_pos = text.find(DIALOGUE_EMPHASIS_TOKEN, search_pos);
    if (emphasis_pos == std::string::npos) {
      return visible_chars;
    }
    if (visible_chars > emphasis_pos &&
        visible_chars < emphasis_pos + DIALOGUE_EMPHASIS_TOKEN.size()) {
      return emphasis_pos;
    }
    search_pos = emphasis_pos + DIALOGUE_EMPHASIS_TOKEN.size();
  }
}

vec2 eased_lerp(vec2 from, vec2 to, float t) {
  return from + (to - from) * ease_in_out_cubic(t);
}

constexpr const char* BOSS_CLEAR_RETURN_CUTSCENE_ID = "boss_clear_return_town";
constexpr float BOSS_CLEAR_RETURN_CUTSCENE_MS = 1650.f;

// vec2 challenge_icon_top_left() {
//   return {VIRTUAL_W - CHALLENGE_ICON_MARGIN_RIGHT - CHALLENGE_ICON_SIZE.x,
//           CHALLENGE_ICON_Y};
// }

std::vector<std::string> wrap_text_lines(RenderSystem* renderer,
                                         const std::string& text,
                                         float scale,
                                         float max_width) {
  std::vector<std::string> lines;
  std::istringstream stream(text);
  std::string word;
  std::string current_line;

  while (stream >> word) {
    const std::string candidate =
        current_line.empty() ? word : current_line + " " + word;
    if (!current_line.empty() &&
        renderer->getTextWidth(candidate, scale) > max_width) {
      lines.push_back(current_line);
      current_line = word;
    } else {
      current_line = candidate;
    }
  }

  if (!current_line.empty()) {
    lines.push_back(current_line);
  }
  if (lines.empty()) {
    lines.push_back("");
  }
  return lines;
}

std::vector<std::string> wrap_visible_text_lines(RenderSystem* renderer,
                                                 const std::string& text,
                                                 float scale,
                                                 float max_width,
                                                 size_t visible_chars) {
  std::vector<std::string> lines;
  std::istringstream stream(text);
  std::string word;
  std::string current_line;
  std::string current_visible_line;
  size_t remaining_visible =
      adjust_visible_chars_for_emphasis_token(text, visible_chars);

  while (stream >> word) {
    const std::string candidate =
        current_line.empty() ? word : current_line + " " + word;
    if (!current_line.empty() &&
        renderer->getTextWidth(candidate, scale) > max_width) {
      lines.push_back(current_visible_line);
      current_line = word;
      current_visible_line.clear();
      if (remaining_visible > 0) {
        // Consume the inter-word space from the source text. Once the word
        // wraps to a new line, that separator no longer renders.
        remaining_visible--;
      }
      const size_t take = std::min(remaining_visible, word.size());
      current_visible_line = word.substr(0, take);
      remaining_visible -= take;
      continue;
    }

    if (!current_line.empty()) {
      current_line += " ";
      current_line += word;
      if (remaining_visible > 0) {
        current_visible_line += " ";
        remaining_visible--;
      }
    } else {
      current_line = word;
    }

    const size_t take = std::min(remaining_visible, word.size());
    current_visible_line += word.substr(0, take);
    remaining_visible -= take;
  }

  if (!current_line.empty()) {
    lines.push_back(current_visible_line);
  }
  if (lines.empty()) {
    lines.push_back("");
  }
  return lines;
}

void push_chamfered_rect_calls(RenderSystem* renderer, float x, float y, float w,
                               float h, float r, vec3 color,
                               float opacity = 1.f) {
  if (w <= 0.f || h <= 0.f) {
    return;
  }

  r = std::max(0.f, std::min(r, std::min(w, h) * 0.5f));
  if (r <= 0.f) {
    renderer->ui_rect_draw_calls.push_back({x, y, w, h, color, opacity});
    return;
  }

  renderer->ui_rect_draw_calls.push_back({x + r, y, w - 2.f * r, h, color,
                                          opacity});
  renderer->ui_rect_draw_calls.push_back({x, y + r, r, h - 2.f * r, color,
                                          opacity});
  renderer->ui_rect_draw_calls.push_back(
      {x + w - r, y + r, r, h - 2.f * r, color, opacity});
  renderer->ui_triangle_draw_calls.push_back(
      {{x + r, y}, {x, y + r}, {x + r, y + r}, color, opacity});
  renderer->ui_triangle_draw_calls.push_back(
      {{x + w - r, y}, {x + w - r, y + r}, {x + w, y + r}, color, opacity});
  renderer->ui_triangle_draw_calls.push_back(
      {{x, y + h - r}, {x + r, y + h - r}, {x + r, y + h}, color, opacity});
  renderer->ui_triangle_draw_calls.push_back(
      {{x + w - r, y + h - r}, {x + w, y + h - r}, {x + w - r, y + h}, color,
       opacity});
}

void append_shadowed_text(RenderSystem* renderer, const std::string& text,
                          float x, float y, float scale, vec3 text_color,
                          vec3 shadow_color,
                          vec2 shadow_offset = {2.f, 2.f},
                          float opacity = 1.f) {
  renderer->text_draw_calls.push_back(
      {text, x + shadow_offset.x, y + shadow_offset.y, scale, shadow_color,
       opacity});
  renderer->text_draw_calls.push_back({text, x, y, scale, text_color, opacity});
}

void append_shadowed_emphasis_text(RenderSystem* renderer, const std::string& text,
                                   float x, float y, float scale,
                                   vec3 text_color, vec3 shadow_color,
                                   float opacity = 1.f) {
  renderer->text_draw_calls.push_back(
      {text, x + 1.2f, y + 1.2f, scale, shadow_color, opacity});
  renderer->text_draw_calls.push_back({text, x, y, scale, text_color, opacity});
}

void append_shadowed_text_with_emphasis(RenderSystem* renderer,
                                        const std::string& text, float x,
                                        float y, float scale, vec3 text_color,
                                        vec3 shadow_color,
                                        float opacity = 1.f) {
  float cursor_x = x;
  size_t start = 0;

  while (start < text.size()) {
    const size_t emphasis_pos = text.find(DIALOGUE_EMPHASIS_TOKEN, start);
    const std::string normal_segment =
        emphasis_pos == std::string::npos
            ? text.substr(start)
            : text.substr(start, emphasis_pos - start);
    if (!normal_segment.empty()) {
      append_shadowed_text(renderer, normal_segment, cursor_x, y, scale,
                           text_color, shadow_color, {2.f, 2.f}, opacity);
      cursor_x += renderer->getTextWidth(normal_segment, scale);
    }

    if (emphasis_pos == std::string::npos) {
      break;
    }

    const std::string emphasis_text(DIALOGUE_EMPHASIS_TOKEN);
    append_shadowed_emphasis_text(renderer, emphasis_text, cursor_x, y, scale,
                                  text_color, shadow_color, opacity);
    cursor_x += renderer->getTextWidth(emphasis_text, scale);
    start = emphasis_pos + DIALOGUE_EMPHASIS_TOKEN.size();
  }
}

void draw_speech_bubble(RenderSystem* renderer, vec2 anchor_screen,
                        const std::vector<std::string>& layout_lines,
                        const std::vector<std::string>& visible_lines,
                        float text_scale, float min_width, float max_width,
                        float padding_x, float padding_y, float line_height,
                        float min_top_y, float corner, vec3 bubble_border,
                        vec3 bubble_fill, vec3 text_color, vec3 shadow_color,
                        float open_progress = 1.f) {
  if (layout_lines.empty()) {
    return;
  }

  constexpr float TAIL_H = 12.f;
  constexpr float BUBBLE_MARGIN = 8.f;
  constexpr float TAIL_INSET = 18.f;
  constexpr float TAIL_HALF_WIDTH = 10.f;

  float content_w = 0.f;
  for (const std::string& line : layout_lines) {
    content_w = std::max(content_w, renderer->getTextWidth(line, text_scale));
  }

  const float bubble_w =
      std::clamp(content_w + padding_x * 2.f, min_width, max_width);
  const float text_area_h = line_height * layout_lines.size();
  const float bubble_h = std::max(44.f, padding_y * 2.f + text_area_h);
  const float bubble_x = std::clamp(anchor_screen.x - bubble_w * 0.5f,
                                    BUBBLE_MARGIN,
                                    VIRTUAL_W - bubble_w - BUBBLE_MARGIN);
  const float bubble_y =
      std::max(min_top_y, anchor_screen.y - bubble_h - TAIL_H - 12.f);
  const float eased_open =
      ease_in_out_smoother(std::clamp(open_progress, 0.f, 1.f));
  const float animated_bubble_h = std::max(
      DIALOGUE_BUBBLE_MIN_OPEN_HEIGHT,
      bubble_h * eased_open);

  push_chamfered_rect_calls(renderer, bubble_x + 1.f, bubble_y + 2.f,
                            bubble_w + 2.f, animated_bubble_h + 2.f, corner + 1.f,
                            {0.f, 0.f, 0.f}, 0.22f);
  push_chamfered_rect_calls(renderer, bubble_x - 3.f, bubble_y - 3.f,
                            bubble_w + 6.f, animated_bubble_h + 6.f, corner + 1.f,
                            bubble_border);
  push_chamfered_rect_calls(renderer, bubble_x, bubble_y, bubble_w,
                            animated_bubble_h,
                            corner, bubble_fill);

  if (eased_open >= 0.55f) {
    const float tail_x = std::clamp(anchor_screen.x, bubble_x + TAIL_INSET,
                                    bubble_x + bubble_w - TAIL_INSET);
    const float tail_opacity = std::clamp((eased_open - 0.55f) / 0.45f, 0.f, 1.f);
    renderer->ui_triangle_draw_calls.push_back(
        {{tail_x - TAIL_HALF_WIDTH, bubble_y + animated_bubble_h + 2.f},
         {tail_x + TAIL_HALF_WIDTH, bubble_y + animated_bubble_h + 2.f},
         {anchor_screen.x + 1.f, anchor_screen.y + 2.f},
         {0.f, 0.f, 0.f},
         0.22f * tail_opacity});
    renderer->ui_triangle_draw_calls.push_back(
        {{tail_x - TAIL_HALF_WIDTH, bubble_y + animated_bubble_h},
         {tail_x + TAIL_HALF_WIDTH, bubble_y + animated_bubble_h},
         {anchor_screen.x, anchor_screen.y},
         bubble_fill,
         tail_opacity});
  }

  if (eased_open >= 0.92f) {
    const float text_block_h = line_height * visible_lines.size();
    const float text_region_h = bubble_h - padding_y * 2.f;
    float line_y = std::round(bubble_y + padding_y +
                              std::max(0.f, (text_region_h - text_block_h) * 0.5f));
    for (const std::string& line : visible_lines) {
      append_shadowed_text_with_emphasis(renderer, line, bubble_x + padding_x,
                                         line_y, text_scale, text_color,
                                         shadow_color);
      line_y += line_height;
    }
  }
}

bool is_valid_player_id_char(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_';
}

std::string normalize_player_id(std::string value) {
  std::string normalized;
  normalized.reserve(value.size());
  for (char c : value) {
    const char lowered =
        static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (is_valid_player_id_char(lowered)) {
      normalized.push_back(lowered);
    }
  }
  return normalized;
}

char player_id_char_for_key(int key, int mods) {
  if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) {
    return static_cast<char>('a' + (key - GLFW_KEY_A));
  }
  if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9) {
    return static_cast<char>('0' + (key - GLFW_KEY_0));
  }
  if (key == GLFW_KEY_MINUS) {
    return (mods & GLFW_MOD_SHIFT) ? '_' : '-';
  }
  return '\0';
}

} // namespace

void WorldSystem::close_window() {
  if (game_state == GameState::PLAYING) {
    save_player_progression();
  }
  persist_game_progress();
  glfwSetWindowShouldClose(window, GLFW_TRUE);
}

GLFWwindow *WorldSystem::create_window() {
  glfwSetErrorCallback(glfw_err_cb);
  if (!glfwInit()) {
    std::cerr << "ERROR: Failed to initialize GLFW in world_system.cpp"
              << std::endl;
    return nullptr;
  }

  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GL_TRUE);
#if __APPLE__
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
  glfwWindowHint(GLFW_RESIZABLE, GL_TRUE);
  glfwWindowHint(GLFW_SCALE_TO_MONITOR, GL_FALSE);
  glfwWindowHint(GLFW_AUTO_ICONIFY, GL_FALSE);

  GLFWmonitor *monitor = glfwGetPrimaryMonitor();
  const GLFWvidmode *mode = glfwGetVideoMode(monitor);
  int work_x = 0;
  int work_y = 0;
  int work_w = mode != nullptr ? mode->width : windowed_width;
  int work_h = mode != nullptr ? mode->height : windowed_height;
  if (monitor != nullptr) {
    glfwGetMonitorWorkarea(monitor, &work_x, &work_y, &work_w, &work_h);
  }
  windowed_width = std::min(windowed_width, work_w);
  windowed_height = std::min(windowed_height, work_h);
  windowed_x = work_x + std::max(0, (work_w - windowed_width) / 2);
  windowed_y = work_y + std::max(0, (work_h - windowed_height) / 2);
  fullscreen_enabled = true;
  window = glfwCreateWindow(mode->width, mode->height,
                            "One More Flower", monitor, nullptr);
  if (window == nullptr) {
    std::cerr << "ERROR: Failed to glfwCreateWindow in world_system.cpp"
              << std::endl;
    return nullptr;
  }

  glfwSetWindowUserPointer(window, this);
  auto key_redirect = [](GLFWwindow *wnd, int _0, int _1, int _2, int _3) {
    ((WorldSystem *)glfwGetWindowUserPointer(wnd))->on_key(_0, _1, _2, _3);
  };
  auto cursor_pos_redirect = [](GLFWwindow *wnd, double _0, double _1) {
    ((WorldSystem *)glfwGetWindowUserPointer(wnd))->on_mouse_move({_0, _1});
  };
  auto mouse_button_pressed_redirect = [](GLFWwindow *wnd, int _button,
                                          int _action, int _mods) {
    ((WorldSystem *)glfwGetWindowUserPointer(wnd))
        ->on_mouse_button_pressed(_button, _action, _mods);
  };
  glfwSetKeyCallback(window, key_redirect);
  glfwSetCursorPosCallback(window, cursor_pos_redirect);
  glfwSetMouseButtonCallback(window, mouse_button_pressed_redirect);
  set_custom_cursor();

  return window;
}

void WorldSystem::toggle_fullscreen() {
  if (window == nullptr) {
    return;
  }

  GLFWmonitor* monitor = glfwGetPrimaryMonitor();
  const GLFWvidmode* mode =
      monitor != nullptr ? glfwGetVideoMode(monitor) : nullptr;
  if (monitor == nullptr || mode == nullptr) {
    return;
  }

  if (glfwGetWindowMonitor(window) != nullptr) {
    int work_x = 0;
    int work_y = 0;
    int work_w = mode->width;
    int work_h = mode->height;
    glfwGetMonitorWorkarea(monitor, &work_x, &work_y, &work_w, &work_h);

    const int width = std::clamp(windowed_width, 640, work_w);
    const int height = std::clamp(windowed_height, 480, work_h);
    const int x = work_x + std::max(0, (work_w - width) / 2);
    const int y = work_y + std::max(0, (work_h - height) / 2);
    glfwSetWindowMonitor(window, nullptr, x, y, width, height, 0);
    fullscreen_enabled = false;
    return;
  }

  glfwGetWindowPos(window, &windowed_x, &windowed_y);
  glfwGetWindowSize(window, &windowed_width, &windowed_height);
  int monitor_x = 0;
  int monitor_y = 0;
  glfwGetMonitorPos(monitor, &monitor_x, &monitor_y);
  glfwSetWindowMonitor(window, monitor, monitor_x, monitor_y, mode->width,
                       mode->height, mode->refreshRate);
  fullscreen_enabled = true;
}

void WorldSystem::set_custom_cursor() {
  const std::string cursor_path = assets_path("cursors/pointer.png");
  constexpr int CURSOR_SCALE = 8;
  constexpr int CURSOR_HOTSPOT_X = CURSOR_SCALE;
  constexpr int CURSOR_HOTSPOT_Y = CURSOR_SCALE;
  int width = 0;
  int height = 0;
  int channels = 0;
  unsigned char *data =
      stbi_load(cursor_path.c_str(), &width, &height, &channels, 4);
  if (!data) {
    std::cerr << "failed to load cursor image: " << cursor_path << std::endl;
    return;
  }

  std::vector<unsigned char> scaled_pixels(width * height * 4 * CURSOR_SCALE *
                                           CURSOR_SCALE);
  const int scaled_width = width * CURSOR_SCALE;
  const int scaled_height = height * CURSOR_SCALE;
  for (int y = 0; y < scaled_height; ++y) {
    for (int x = 0; x < scaled_width; ++x) {
      const int src_x = x / CURSOR_SCALE;
      const int src_y = y / CURSOR_SCALE;
      const int src_index = (src_y * width + src_x) * 4;
      const int dst_index = (y * scaled_width + x) * 4;
      for (int c = 0; c < 4; ++c) {
        scaled_pixels[dst_index + c] = data[src_index + c];
      }
    }
  }

  GLFWimage image;
  image.width = scaled_width;
  image.height = scaled_height;
  image.pixels = scaled_pixels.data();

  custom_cursor =
      glfwCreateCursor(&image, CURSOR_HOTSPOT_X, CURSOR_HOTSPOT_Y);
  stbi_image_free(data);

  if (custom_cursor != nullptr) {
    glfwSetCursor(window, custom_cursor);
  } else {
    std::cerr << "failed to create custom cursor" << std::endl;
  }
}

void WorldSystem::update_exit_compass() {
  if (!registry.motions.has(compass_arrow_entity)) {
    return;
  }

  const bool tutorial_exit_ready =
      !level_manager.current_biome().is_tutorial || tutorial.lesson.exit_unlocked;
  const bool should_show = !exit_transition_active &&
                           registry.motions.has(player_entity) &&
                           !tilemap_system.get_map().exits.empty() &&
                           tutorial_exit_ready;
  if (!should_show) {
    if (registry.renderRequests.has(compass_arrow_entity)) {
      registry.renderRequests.remove(compass_arrow_entity);
    }
    return;
  }

  if (!registry.renderRequests.has(compass_arrow_entity)) {
    registry.renderRequests.insert(
        compass_arrow_entity,
        {TEXTURE_ASSET_ID::COMPASS_ARROW, EFFECT_ASSET_ID::TEXTURED,
         GEOMETRY_BUFFER_ID::SPRITE});
    if (!registry.renderLayers.has(compass_arrow_entity)) {
      registry.renderLayers.emplace(compass_arrow_entity, RenderLayer::TOPMOST);
    }
  } else if (registry.renderLayers.has(compass_arrow_entity)) {
    registry.renderLayers.get(compass_arrow_entity) = RenderLayer::TOPMOST;
  }

  Motion &arrow_motion = registry.motions.get(compass_arrow_entity);
  const Motion &player_motion = registry.motions.get(player_entity);
  arrow_motion.position = player_motion.position + vec2{0.f, -10.f};

  const vec2 exit_center =
      get_nearest_exit_center(tilemap_system.get_map(), player_motion.position);
  vec2 dir = exit_center - player_motion.position;
  if (glm::length(dir) < 0.001f) {
    dir = {0.f, -1.f};
  }
  arrow_motion.angle = std::atan2(dir.y, dir.x) * 180.f / (float)M_PI + 90.f;
}

void WorldSystem::on_player_hit_by_enemy(EnemyType enemy_type) {
  if (!level_manager.current_biome().is_tutorial ||
      tutorial.boar_dodge_hint_shown) {
    return;
  }

  if (enemy_type != EnemyType::BOAR &&
      enemy_type != EnemyType::MAMA_BOAR) {
    return;
  }

  tutorial.boar_dodge_hint_shown = true;
}

void WorldSystem::init(RenderSystem *renderer_arg) {
  renderer = renderer_arg;
  debugging.in_debug_mode = false;

  // Initialize combat system with references to world and render systems
  combat_system.init(this, renderer);

  level_manager.init();
  load_game_progress();
  load_dialogue_scenes();
  init_sounds();

  show_start_screen();
}

void WorldSystem::init_sounds() {
  audioSystem.loadMusic("town_background", "town_background.wav");
  audioSystem.loadMusic("forest_background", "forest_background.wav");
  audioSystem.loadMusic("cave_background", "cave_background.wav");
  audioSystem.loadMusic("winter_background", "winter_background.wav");
  audioSystem.loadMusic("tutorial_background", "tutorial_background.wav");
  audioSystem.setMusicVolume(9);

  audioSystem.loadSound("hit", "hit.wav");
  audioSystem.loadSound("arrow", "arrow.wav");
  audioSystem.loadSound("pigdeath", "pigDeath.wav");
  audioSystem.loadSound("playerdamage", "playerdamage.wav");
  audioSystem.loadSound("roll", "roll.wav");
  audioSystem.loadSound("whoosh", "whoosh.wav");
  audioSystem.loadSound("boomerang", "boomerang.wav");
  audioSystem.loadSound("pickup", "pickingup.wav");
  audioSystem.loadSound("knock", "knock.wav");
  audioSystem.loadSound("block", "block.wav");
  audioSystem.loadSound("crit_strike", "crit_strike.wav");
  audioSystem.loadSound("boss_die", "boss_die.wav");
  audioSystem.loadSound("doorslamshut", "doorslamshut.wav");
  audioSystem.loadSound("dialogue_blip", "dialogue_blip.wav");
  audioSystem.loadSound("dialogue_select", "prompt_select.wav");
  audioSystem.loadSound("dialogue_emphasis", "dialogue_emphasis.wav");
  audioSystem.loadSound("thunder", "thunder.wav");
}

void WorldSystem::reset_player_progression() {
  saved_progression = Player();
  saved_progression.hp = ProgressionSystem::BASE_MAX_HP;
  saved_progression.scroll_strength_count = 0;
  saved_progression.scroll_speed_count = 0;
  saved_progression.scroll_defense_count = 0;
  saved_progression.scroll_max_hp_count = 0;
  saved_progression.apple_count = 0;
  saved_progression.carrot_count = 0;
  saved_progression.corn_count = 0;
  saved_progression.strawberry_count = 0;
  saved_progression.tamed_pet_count = 0;
  refresh_weapon_unlock_flags(saved_progression);
  saved_progression.projectile = ProjectileWeaponType::NONE;
  saved_progression.rings.clear();
  displayed_gold = 0.f;
  displayed_silver = 0.f;
  has_saved_progression = false;
  has_saved_resume_state = false;
  should_resume_saved_run = false;
  saved_resume_map_id.clear();
  saved_resume_position = {0.f, 0.f};
  area_runtime_state.clear();
  last_crossroad_spawn_entrance_name.clear();
  for (int i = 0; i < level_manager.total_biomes(); ++i) {
    level_manager.set_biome_completed(i, i == level_manager.crossroad_biome_index());
  }
}

void WorldSystem::grant_health_buf() {
  if (saved_progression.health_buf_claimed) {
    return;
  }

  saved_progression.health_buf_claimed = true;
  saved_progression.max_hp_bonus += HEALTH_BUF_HP_BONUS / 20;
  saved_progression.hp += HEALTH_BUF_HP_BONUS;
  has_saved_progression = true;

  if (registry.players.has(player_entity)) {
    Player& player = registry.players.get(player_entity);
    player.health_buf_claimed = true;
    player.max_hp_bonus += HEALTH_BUF_HP_BONUS / 20;
    player.hp = std::min(player.hp + HEALTH_BUF_HP_BONUS,
                         progression_system.get_max_hp(player_entity));
    save_player_progression();
  }
}

void WorldSystem::grant_damage_buf() {
  if (saved_progression.damage_buf_claimed) {
    return;
  }

  saved_progression.damage_buf_claimed = true;
  saved_progression.flat_damage_bonus += DAMAGE_BUF_BONUS;
  has_saved_progression = true;

  if (registry.players.has(player_entity)) {
    Player& player = registry.players.get(player_entity);
    player.damage_buf_claimed = true;
    player.flat_damage_bonus += DAMAGE_BUF_BONUS;
    apply_melee_weapon_to_player(player.melee);
    save_player_progression();
  }
}

void WorldSystem::grant_gold_buf() {
  if (saved_progression.gold_buf_claimed) {
    return;
  }

  saved_progression.gold_buf_claimed = true;
  saved_progression.gold += GOLD_BUF_BONUS;
  has_saved_progression = true;

  if (registry.players.has(player_entity)) {
    Player& player = registry.players.get(player_entity);
    player.gold_buf_claimed = true;
    player.gold += GOLD_BUF_BONUS;
    displayed_gold = static_cast<float>(player.gold);
    save_player_progression();
  }
}

void WorldSystem::toggle_pending_health_buf() {
  pending_health_buf = !pending_health_buf;
  login_status_message = "Bufs enabled";
}

void WorldSystem::toggle_pending_damage_buf() {
  pending_damage_buf = !pending_damage_buf;
  login_status_message = "Bufs enabled";
}

void WorldSystem::toggle_pending_gold_buf() {
  pending_gold_buf = !pending_gold_buf;
  login_status_message = "Bufs enabled";
}

void WorldSystem::apply_saved_progress_to_player() {
  if (!has_saved_progression || !registry.players.has(player_entity)) {
    return;
  }

  Player &player = registry.players.get(player_entity);
  player.owned_melee_weapons = saved_progression.owned_melee_weapons;
  player.owned_projectile_weapons = saved_progression.owned_projectile_weapons;
  refresh_weapon_unlock_flags(player);
  player.gold = saved_progression.gold;
  player.silver = saved_progression.silver;
  displayed_gold = static_cast<float>(player.gold);
  displayed_silver = static_cast<float>(player.silver);
  player.strength_bonus = saved_progression.strength_bonus;
  player.defense_bonus = saved_progression.defense_bonus;
  player.speed_bonus = saved_progression.speed_bonus;
  player.max_hp_bonus = saved_progression.max_hp_bonus;
  player.flat_damage_bonus = saved_progression.flat_damage_bonus;
  player.health_buf_claimed = saved_progression.health_buf_claimed;
  player.damage_buf_claimed = saved_progression.damage_buf_claimed;
  player.gold_buf_claimed = saved_progression.gold_buf_claimed;
  player.bow_charge_hint_seen = saved_progression.bow_charge_hint_seen;
  player.merchant_intro_seen = saved_progression.merchant_intro_seen;
  player.scroll_strength_count = saved_progression.scroll_strength_count;
  player.scroll_speed_count = saved_progression.scroll_speed_count;
  player.scroll_defense_count = saved_progression.scroll_defense_count;
  player.scroll_max_hp_count = saved_progression.scroll_max_hp_count;
  player.apple_count = saved_progression.apple_count;
  player.carrot_count = saved_progression.carrot_count;
  player.corn_count = saved_progression.corn_count;
  player.strawberry_count = saved_progression.strawberry_count;
  player.tamed_pet_count = saved_progression.tamed_pet_count;
  player.rings = saved_progression.rings;
  player.owned_rings = saved_progression.owned_rings;
  player.owned_necklaces = saved_progression.owned_necklaces;
  player.hp = std::min(saved_progression.hp, progression_system.get_max_hp(player_entity));
  player.boomerang_owned = std::max(1, saved_progression.boomerang_owned);
  if (find_owned_melee_weapon(player, saved_progression.melee) == nullptr &&
      !player.owned_melee_weapons.empty()) {
    equip_owned_melee_weapon(player, player.owned_melee_weapons.front().type);
  } else {
    equip_owned_melee_weapon(player, saved_progression.melee);
  }
  apply_melee_weapon_to_player(player.melee);
  if (saved_progression.projectile != ProjectileWeaponType::NONE &&
      find_owned_projectile_weapon(player, saved_progression.projectile) != nullptr) {
    equip_owned_projectile_weapon(player, saved_progression.projectile);
  } else if (!is_projectile_weapon_unlocked(player, saved_progression.projectile)) {
    equip_owned_projectile_weapon(player, first_unlocked_projectile_weapon(player));
  } else {
    equip_owned_projectile_weapon(player, saved_progression.projectile);
  }
  player.shield_raised = false;
  player.shield_charge_ms = get_shield_weapon_stats(player.equipped_shield).hold_ms;
  player.shield_exhausted_ms = 0.f;
}

void WorldSystem::save_player_progression() {
  if (!registry.players.has(player_entity)) {
    return;
  }

  const Player &player = registry.players.get(player_entity);
  saved_progression.gold = player.gold;
  saved_progression.silver = player.silver;
  saved_progression.hp = player.hp;
  saved_progression.strength_bonus = player.strength_bonus;
  saved_progression.defense_bonus = player.defense_bonus;
  saved_progression.speed_bonus = player.speed_bonus;
  saved_progression.max_hp_bonus = player.max_hp_bonus;
  saved_progression.flat_damage_bonus = player.flat_damage_bonus;
  saved_progression.health_buf_claimed = player.health_buf_claimed;
  saved_progression.damage_buf_claimed = player.damage_buf_claimed;
  saved_progression.gold_buf_claimed = player.gold_buf_claimed;
  saved_progression.bow_charge_hint_seen = player.bow_charge_hint_seen;
  saved_progression.merchant_intro_seen = player.merchant_intro_seen;
  saved_progression.boomerang_owned = std::max(1, player.boomerang_owned);
  saved_progression.scroll_strength_count = player.scroll_strength_count;
  saved_progression.scroll_speed_count = player.scroll_speed_count;
  saved_progression.scroll_defense_count = player.scroll_defense_count;
  saved_progression.scroll_max_hp_count = player.scroll_max_hp_count;
  saved_progression.apple_count = player.apple_count;
  saved_progression.carrot_count = player.carrot_count;
  saved_progression.corn_count = player.corn_count;
  saved_progression.strawberry_count = player.strawberry_count;
  saved_progression.tamed_pet_count = player.tamed_pet_count;
  saved_progression.owned_melee_weapons = player.owned_melee_weapons;
  saved_progression.owned_projectile_weapons = player.owned_projectile_weapons;
  saved_progression.melee = player.melee;
  saved_progression.projectile = player.projectile;
  saved_progression.rings = player.rings;
  saved_progression.owned_rings = player.owned_rings;
  saved_progression.owned_necklaces = player.owned_necklaces;
  refresh_weapon_unlock_flags(saved_progression);
  has_saved_progression = true;
}

void WorldSystem::apply_melee_weapon_to_player(MeleeWeaponType type) {
  if (!registry.players.has(player_entity)) {
    return;
  }

  Player& player = registry.players.get(player_entity);
  equip_owned_melee_weapon(player, type);

  if (registry.weapons.has(player_entity)) {
    Weapon& weapon = registry.weapons.get(player_entity);
    const MeleeWeaponStats stats = get_melee_weapon_stats(type);
    weapon.damage = stats.damage + player.flat_damage_bonus;
    weapon.reach = stats.reach;
    weapon.knockback_force = stats.knockback_force;
    weapon.enchantment = player.melee_enchantment;
  }
}

void WorldSystem::grant_tutorial_steel_sword() {
  upsert_owned_melee_weapon(saved_progression, MeleeWeaponType::STEEL_SWORD,
                            WeaponEnchantmentType::NONE);
  refresh_weapon_unlock_flags(saved_progression);
  equip_owned_melee_weapon(saved_progression, MeleeWeaponType::STEEL_SWORD);
  has_saved_progression = true;
  apply_melee_weapon_to_player(MeleeWeaponType::STEEL_SWORD);
  if (registry.players.has(player_entity)) {
    Player& player = registry.players.get(player_entity);
    upsert_owned_melee_weapon(player, MeleeWeaponType::STEEL_SWORD,
                              WeaponEnchantmentType::NONE);
    refresh_weapon_unlock_flags(player);
    equip_owned_melee_weapon(player, MeleeWeaponType::STEEL_SWORD);
  }
}

void WorldSystem::start_dev_tutorial_skip() {
  reset_player_progression();
  current_player_id = "dev";
  pending_player_id = current_player_id;
  if (std::find(known_player_ids.begin(), known_player_ids.end(), current_player_id) ==
      known_player_ids.end()) {
    known_player_ids.push_back(current_player_id);
    std::sort(known_player_ids.begin(), known_player_ids.end());
  }

  saved_progression.projectile = ProjectileWeaponType::NONE;
  saved_progression.owned_projectile_weapons.clear();
  refresh_weapon_unlock_flags(saved_progression);

  const int tutorial_biome_index = level_manager.tutorial_biome_index();
  if (tutorial_biome_index >= 0) {
    level_manager.set_biome(tutorial_biome_index);
    level_manager.set_current_map_id("tutorialmap0");
  }

  area_runtime_state["tutorial"].house_intro_seen = true;
  area_runtime_state["tutorial"].tutorial_intro_seen = false;
  area_runtime_state["tutorialmap1"].tutorial_intro_seen = false;
  area_runtime_state["tutorialmap2"].tutorial_intro_seen = false;
  area_runtime_state["tutorialmap3"].tutorial_intro_seen = false;
  area_runtime_state["tutorialmap4"].tutorial_intro_seen = false;

  login_status_message = "Dev skip: starting at tutorialmap0";
  start_game();
}

void WorldSystem::start_dev_first_boss_skip() {
  start_dev_boss_skip("tutorialmap4", "Dev skip: starting at first boss");
}

void WorldSystem::start_dev_forest_boss_skip() {
  start_dev_boss_skip("forest_map_boss", "Dev skip: starting at forest boss");
}

void WorldSystem::start_dev_winter_boss_skip() {
  start_dev_boss_skip("winter_map_boss", "Dev skip: starting at winter boss");
}

void WorldSystem::start_dev_cave_boss_skip() {
  start_dev_boss_skip("cave_map_boss", "Dev skip: starting at cave boss");
}

void WorldSystem::start_dev_boss_skip(const std::string& map_id,
                                      const std::string& status_message) {
  reset_player_progression();
  current_player_id = "dev";
  pending_player_id = current_player_id;
  if (std::find(known_player_ids.begin(), known_player_ids.end(), current_player_id) ==
      known_player_ids.end()) {
    known_player_ids.push_back(current_player_id);
    std::sort(known_player_ids.begin(), known_player_ids.end());
  }

  const MeleeWeaponType dev_melee =
      map_id == "tutorialmap4" ? MeleeWeaponType::WOOD_SWORD : MeleeWeaponType::STEEL_SWORD;
  upsert_owned_melee_weapon(saved_progression, dev_melee,
                            WeaponEnchantmentType::NONE);
  equip_owned_melee_weapon(saved_progression, dev_melee);
  upsert_owned_projectile_weapon(saved_progression, ProjectileWeaponType::SHIELD,
                                 WeaponEnchantmentType::NONE);
  upsert_owned_projectile_weapon(saved_progression, ProjectileWeaponType::BOOMERANG,
                                 WeaponEnchantmentType::NONE);
  saved_progression.projectile = ProjectileWeaponType::SHIELD;
  refresh_weapon_unlock_flags(saved_progression);
  has_saved_progression = true;

  const BiomeConfig* biome = level_manager.biome_for_map_id(map_id);
  if (biome != nullptr) {
    const auto& biomes = level_manager.all_biomes();
    for (int i = 0; i < (int)biomes.size(); ++i) {
      if (biomes[i].id == biome->id) {
        level_manager.set_biome(i);
        break;
      }
    }
    level_manager.set_current_map_id(map_id);
  }

  area_runtime_state["tutorial"].house_intro_seen = true;
  area_runtime_state["tutorial"].tutorial_intro_seen = true;
  area_runtime_state["tutorialmap1"].tutorial_intro_seen = true;
  area_runtime_state["tutorialmap2"].tutorial_intro_seen = true;
  area_runtime_state["tutorialmap3"].tutorial_intro_seen = true;
  area_runtime_state["tutorialmap4"].tutorial_intro_seen = true;
  area_runtime_state[map_id].boss_intro_seen = false;

  login_status_message = status_message;
  start_game();
}

void WorldSystem::save_resume_state_from_current_run() {
  if ((game_state != GameState::PLAYING && game_state != GameState::PAUSED) ||
      !registry.players.has(player_entity) || !registry.motions.has(player_entity)) {
    return;
  }

  saved_resume_map_id = level_manager.current_map_id();
  saved_resume_position = registry.motions.get(player_entity).position;
  has_saved_resume_state = true;
  should_resume_saved_run = true;
}

std::string WorldSystem::current_save_path() const {
  return std::string(PROJECT_SOURCE_DIR) + "savegame.json";
}

void WorldSystem::load_game_progress() {
  known_player_ids.clear();
  pending_player_id.clear();
  login_status_message.clear();

  std::ifstream file(current_save_path());
  if (!file.is_open()) {
    return;
  }

  json root;
  try {
    file >> root;
  } catch (const std::exception& e) {
    std::cerr << "failed to parse save file: " << e.what() << std::endl;
    return;
  }

  if (root.contains("players") && root["players"].is_object()) {
    for (auto it = root["players"].begin(); it != root["players"].end(); ++it) {
      known_player_ids.push_back(it.key());
    }
    std::sort(known_player_ids.begin(), known_player_ids.end());
    pending_player_id = normalize_player_id(
        root.value("active_player_id", std::string()));
  }

  if (pending_player_id.empty() && !known_player_ids.empty()) {
    pending_player_id = known_player_ids.front();
  }
}

void WorldSystem::load_dialogue_scenes() {
  dialogue_system.load_scenes(assets_path("dialogue/scenes.json"));
}

const DialogueNode* WorldSystem::current_dialogue_node() const {
  return dialogue_runner.current_node(dialogue_system);
}

bool WorldSystem::should_show_dialogue_choice(
    const DialogueChoice& choice) const {
  return choice.travel_biome_id.empty() ||
         level_manager.is_biome_unlocked(choice.travel_biome_id);
}

std::vector<int> WorldSystem::visible_dialogue_choice_indices(
    const DialogueNode& node) const {
  std::vector<int> visible_indices;
  visible_indices.reserve(node.choices.size());
  for (int i = 0; i < static_cast<int>(node.choices.size()); ++i) {
    if (should_show_dialogue_choice(node.choices[i])) {
      visible_indices.push_back(i);
    }
  }
  return visible_indices;
}

void WorldSystem::normalize_dialogue_choice_selection(
    const DialogueNode& node) {
  DialogueRunnerState& dialogue = dialogue_runner.state();
  const std::vector<int> visible_indices =
      visible_dialogue_choice_indices(node);
  if (visible_indices.empty()) {
    dialogue.selected_choice_index = -1;
    dialogue.choice_hover_index = -1;
    return;
  }

  const auto is_visible_choice = [&](int choice_index) {
    return std::find(visible_indices.begin(), visible_indices.end(),
                     choice_index) != visible_indices.end();
  };

  if (!is_visible_choice(dialogue.selected_choice_index)) {
    dialogue.selected_choice_index = visible_indices.front();
  }
  if (dialogue.choice_hover_index >= 0 &&
      !is_visible_choice(dialogue.choice_hover_index)) {
    dialogue.choice_hover_index = dialogue.selected_choice_index;
  }
}

bool WorldSystem::begin_dialogue_scene(const std::string& scene_id) {
  dialogue_choice_hitboxes.clear();
  return dialogue_runner.begin_scene(dialogue_system, scene_id,
                                     DIALOGUE_BUBBLE_OPEN_DURATION_MS,
                                     DIALOGUE_CHOICE_APPEAR_DELAY_MS);
}

bool WorldSystem::enter_dialogue_node(const std::string& node_id) {
  if (!dialogue_runner.enter_node(dialogue_system, node_id,
                                  DIALOGUE_BUBBLE_OPEN_DURATION_MS,
                                  DIALOGUE_CHOICE_APPEAR_DELAY_MS)) {
    return false;
  }

  dialogue_choice_hitboxes.clear();

  const DialogueNode* node = current_dialogue_node();
  if (node == nullptr) {
    return false;
  }

  normalize_dialogue_choice_selection(*node);

  const Entity speaker_entity = resolve_cutscene_actor(node->speaker_actor);
  if (speaker_entity.is_valid() && registry.motions.has(speaker_entity)) {
    registry.motions.get(speaker_entity).velocity = {0.f, 0.f};
  }
  if (speaker_entity.is_valid() && registry.spriteSheets.has(speaker_entity)) {
    if (registry.players.has(speaker_entity)) {
      Player& player = registry.players.get(speaker_entity);
      SpriteSheet& ss = registry.spriteSheets.get(speaker_entity);
      apply_player_cutscene_idle_pose(player, ss, player.attack_aim_dir);
    } else if (node->speaker_actor == DialogueActor::BLACKSMITH) {
      set_blacksmith_animation(false);
    } else if (node->speaker_actor == DialogueActor::GIRL) {
      set_house_girl_animation(false);
    } else if (node->speaker_actor == DialogueActor::OTHER_BOY) {
      set_other_boy_animation(false);
    }
  }
  return true;
}

bool WorldSystem::move_dialogue_choice(int delta) {
  const DialogueNode* node = current_dialogue_node();
  if (node == nullptr || delta == 0) {
    return false;
  }

  DialogueRunnerState& dialogue = dialogue_runner.state();
  if (dialogue.choice_confirm_index >= 0) {
    return false;
  }

  const std::vector<int> visible_indices =
      visible_dialogue_choice_indices(*node);
  if (visible_indices.size() <= 1) {
    return false;
  }

  normalize_dialogue_choice_selection(*node);

  const int current_choice_index =
      dialogue.choice_hover_index >= 0 ? dialogue.choice_hover_index
                                       : dialogue.selected_choice_index;
  const auto current_it = std::find(visible_indices.begin(),
                                    visible_indices.end(),
                                    current_choice_index);
  const int current_visible_index =
      current_it != visible_indices.end()
          ? static_cast<int>(std::distance(visible_indices.begin(), current_it))
          : 0;
  const int visible_count = static_cast<int>(visible_indices.size());
  int next_visible_index = (current_visible_index + delta) % visible_count;
  if (next_visible_index < 0) {
    next_visible_index += visible_count;
  }

  const int next_choice_index = visible_indices[next_visible_index];
  if (next_choice_index == dialogue.selected_choice_index &&
      next_choice_index == dialogue.choice_hover_index) {
    return false;
  }

  dialogue.selected_choice_index = next_choice_index;
  dialogue.choice_hover_index = next_choice_index;
  return true;
}

bool WorldSystem::update_dialogue_choice_hover(vec2 point) {
  return dialogue_runner.update_choice_hover(point, dialogue_choice_hitboxes);
}

bool WorldSystem::load_player_profile(const std::string& player_id) {
  const std::string normalized_id = normalize_player_id(player_id);
  if (normalized_id.empty()) {
    return false;
  }

  reset_player_progression();

  std::ifstream file(current_save_path());
  if (!file.is_open()) {
    current_player_id = normalized_id;
    return false;
  }

  json root;
  try {
    file >> root;
  } catch (const std::exception& e) {
    std::cerr << "failed to parse save file: " << e.what() << std::endl;
    current_player_id = normalized_id;
    return false;
  }

  json profile;
  if (root.contains("players") && root["players"].is_object()) {
    const auto it = root["players"].find(normalized_id);
    if (it == root["players"].end() || !it->is_object()) {
      current_player_id = normalized_id;
      return false;
    }
    profile = *it;
  } else {
    current_player_id = normalized_id;
    return false;
  }

  if (profile.contains("player") && profile["player"].is_object()) {
    const json& player = profile["player"];
    saved_progression.gold = player.value("gold", saved_progression.gold);
    saved_progression.silver = player.value("silver", saved_progression.silver);
    saved_progression.hp = player.value("hp", saved_progression.hp);
    saved_progression.strength_bonus = player.value(
        "strength_bonus", player.value("strength_points", saved_progression.strength_bonus));
    saved_progression.defense_bonus = player.value(
        "defense_bonus", player.value("defense_points", saved_progression.defense_bonus));
    saved_progression.speed_bonus = player.value(
        "speed_bonus", player.value("speed_points", saved_progression.speed_bonus));
    saved_progression.max_hp_bonus = player.value(
        "max_hp_bonus", player.value("max_hp_points", saved_progression.max_hp_bonus));
    saved_progression.flat_damage_bonus =
        player.value("flat_damage_bonus", saved_progression.flat_damage_bonus);
    saved_progression.health_buf_claimed =
        player.value("health_buf_claimed", saved_progression.health_buf_claimed);
    saved_progression.damage_buf_claimed =
        player.value("damage_buf_claimed", saved_progression.damage_buf_claimed);
    saved_progression.gold_buf_claimed =
        player.value("gold_buf_claimed", saved_progression.gold_buf_claimed);
    saved_progression.bow_charge_hint_seen =
        player.value("bow_charge_hint_seen", saved_progression.bow_charge_hint_seen);
    saved_progression.merchant_intro_seen =
        player.value("merchant_intro_seen", saved_progression.merchant_intro_seen);
    saved_progression.boomerang_owned = std::max(
        1, player.value("boomerang_owned", saved_progression.boomerang_owned));
    saved_progression.scroll_strength_count = player.value(
        "scroll_strength_count", saved_progression.scroll_strength_count);
    saved_progression.scroll_speed_count = player.value(
        "scroll_speed_count", saved_progression.scroll_speed_count);
    saved_progression.scroll_defense_count = player.value(
        "scroll_defense_count", saved_progression.scroll_defense_count);
    saved_progression.scroll_max_hp_count = player.value(
        "scroll_max_hp_count", saved_progression.scroll_max_hp_count);
    saved_progression.apple_count = player.value(
      "apple_count", saved_progression.apple_count);
    saved_progression.carrot_count = player.value(
      "carrot_count", saved_progression.carrot_count);
    saved_progression.corn_count = player.value(
      "corn_count", saved_progression.corn_count);
    saved_progression.strawberry_count = player.value(
      "strawberry_count", saved_progression.strawberry_count);
    saved_progression.tamed_pet_count = player.value(
      "tamed_pet_count", saved_progression.tamed_pet_count);
    if (player.contains("equipped_weapon") && player["equipped_weapon"].is_string()) {
      saved_progression.melee = melee_weapon_type_from_string(
          player["equipped_weapon"].get<std::string>(), saved_progression.melee);
    } else if (player.contains("melee_weapon") && player["melee_weapon"].is_string()) {
      saved_progression.melee = melee_weapon_type_from_string(
          player["melee_weapon"].get<std::string>(), saved_progression.melee);
    }
    if (player.contains("equipped_projectile") &&
        player["equipped_projectile"].is_string()) {
      saved_progression.projectile = projectile_weapon_type_from_string(
          player["equipped_projectile"].get<std::string>(),
          saved_progression.projectile);
    } else if (player.contains("projectile_weapon") &&
               player["projectile_weapon"].is_string()) {
      saved_progression.projectile = projectile_weapon_type_from_string(
          player["projectile_weapon"].get<std::string>(),
          saved_progression.projectile);
    }
    if (player.contains("owned_melee_weapons") &&
        player["owned_melee_weapons"].is_array()) {
      for (const auto& owned : player["owned_melee_weapons"]) {
        const MeleeWeaponType type = melee_weapon_type_from_string(
            owned.value("weapon", std::string()), MeleeWeaponType::WOOD_SWORD);
        upsert_owned_melee_weapon(saved_progression, type, WeaponEnchantmentType::NONE);
        if (owned.contains("enchantments") && owned["enchantments"].is_array()) {
          for (const auto& enchantment_value : owned["enchantments"]) {
            if (!enchantment_value.is_string()) {
              continue;
            }
            upsert_owned_melee_weapon(
                saved_progression, type,
                weapon_enchantment_type_from_string(
                    enchantment_value.get<std::string>(),
                    WeaponEnchantmentType::NONE));
          }
        } else {
          upsert_owned_melee_weapon(
              saved_progression, type,
              weapon_enchantment_type_from_string(
                  owned.value("enchantment", std::string("none")),
                  WeaponEnchantmentType::NONE));
        }
      }
    }
    if (player.contains("owned_projectile_weapons") &&
        player["owned_projectile_weapons"].is_array()) {
      for (const auto& owned : player["owned_projectile_weapons"]) {
        const ProjectileWeaponType type = projectile_weapon_type_from_string(
            owned.value("weapon", std::string()), ProjectileWeaponType::NONE);
        upsert_owned_projectile_weapon(saved_progression, type, WeaponEnchantmentType::NONE);
        if (owned.contains("enchantments") && owned["enchantments"].is_array()) {
          for (const auto& enchantment_value : owned["enchantments"]) {
            if (!enchantment_value.is_string()) {
              continue;
            }
            upsert_owned_projectile_weapon(
                saved_progression, type,
                weapon_enchantment_type_from_string(
                    enchantment_value.get<std::string>(),
                    WeaponEnchantmentType::NONE));
          }
        } else {
          upsert_owned_projectile_weapon(
              saved_progression, type,
              weapon_enchantment_type_from_string(
                  owned.value("enchantment", std::string("none")),
                  WeaponEnchantmentType::NONE));
        }
      }
    }
    if (saved_progression.owned_melee_weapons.empty()) {
      upsert_owned_melee_weapon(saved_progression, saved_progression.melee,
                                WeaponEnchantmentType::NONE);
    }
    if (saved_progression.projectile != ProjectileWeaponType::NONE &&
        saved_progression.owned_projectile_weapons.empty()) {
      upsert_owned_projectile_weapon(saved_progression,
                                     saved_progression.projectile,
                                     WeaponEnchantmentType::NONE);
    }
    if (player.value("shield_unlocked", false)) {
      upsert_owned_projectile_weapon(saved_progression,
                                     ProjectileWeaponType::SHIELD,
                                     WeaponEnchantmentType::NONE);
    }
    if (player.value("boomerang_unlocked", false)) {
      upsert_owned_projectile_weapon(saved_progression,
                                     ProjectileWeaponType::BOOMERANG,
                                     WeaponEnchantmentType::NONE);
    }
    if (player.value("bow_unlocked", false) &&
        find_owned_projectile_weapon(saved_progression,
                                     ProjectileWeaponType::WOOD_BOW) == nullptr &&
        !is_bow_weapon_type(saved_progression.projectile)) {
      upsert_owned_projectile_weapon(saved_progression,
                                     ProjectileWeaponType::WOOD_BOW,
                                     WeaponEnchantmentType::NONE);
    }
    if (player.contains("rings") && player["rings"].is_array()) {
      for (const auto& ring_val : player["rings"]) {
        if (ring_val.is_string()) {
          const std::string ring_str = ring_val.get<std::string>();
          if (ring_str == "thorn_ring") {
            saved_progression.rings.push_back(ShopItemType::THORN_RING);
          } else if (ring_str == "giant_ring") {
            saved_progression.rings.push_back(ShopItemType::GIANT_RING);
          } else if (ring_str == "fortune_ring") {
            saved_progression.rings.push_back(ShopItemType::FORTUNE_RING);
          } else if (ring_str == "vampirism_ring") {
            saved_progression.rings.push_back(ShopItemType::VAMPIRISM_RING);
          } else if (ring_str == "renewal_amulet") {
            saved_progression.rings.push_back(ShopItemType::RENEWAL_AMULET);
          } else if (ring_str == "solidity_amulet") {
            saved_progression.rings.push_back(ShopItemType::SOLIDITY_AMULET);
          } else if (ring_str == "vitality_amulet") {
            saved_progression.rings.push_back(ShopItemType::VITALITY_AMULET);
          } else if (ring_str == "aggression_amulet") {
            saved_progression.rings.push_back(ShopItemType::AGGRESSION_AMULET);
          } else if (ring_str == "colossus_amulet") {
            saved_progression.rings.push_back(ShopItemType::COLOSSUS_AMULET);
          }
        }
      }
    }
    // Load owned rings (inventory); if missing, derive from equipped for backward compat
    saved_progression.owned_rings.clear();
    saved_progression.owned_necklaces.clear();
    if (player.contains("owned_rings") && player["owned_rings"].is_array()) {
      for (const auto& v : player["owned_rings"]) {
        if (!v.is_string()) continue;
        const std::string s = v.get<std::string>();
        if      (s == "thorns")    saved_progression.owned_rings.push_back(RingType::THORNS);
        else if (s == "giant")     saved_progression.owned_rings.push_back(RingType::GIANT);
        else if (s == "fortune")   saved_progression.owned_rings.push_back(RingType::FORTUNE);
        else if (s == "vampirism") saved_progression.owned_rings.push_back(RingType::VAMPIRISM);
      }
    } else {
      // Backward compat: anything equipped must have been owned
      for (const ShopItemType t : saved_progression.rings) {
        RingType rt = RingType::NONE;
        if      (t == ShopItemType::THORN_RING)    rt = RingType::THORNS;
        else if (t == ShopItemType::GIANT_RING)    rt = RingType::GIANT;
        else if (t == ShopItemType::FORTUNE_RING)  rt = RingType::FORTUNE;
        else if (t == ShopItemType::VAMPIRISM_RING) rt = RingType::VAMPIRISM;
        if (rt != RingType::NONE) saved_progression.owned_rings.push_back(rt);
      }
    }
    if (player.contains("owned_necklaces") && player["owned_necklaces"].is_array()) {
      for (const auto& v : player["owned_necklaces"]) {
        if (!v.is_string()) continue;
        const std::string s = v.get<std::string>();
        if      (s == "renewal")    saved_progression.owned_necklaces.push_back(NecklaceType::RENEWAL);
        else if (s == "solidity")   saved_progression.owned_necklaces.push_back(NecklaceType::SOLIDITY);
        else if (s == "vitality")   saved_progression.owned_necklaces.push_back(NecklaceType::VITALITY);
        else if (s == "aggression") saved_progression.owned_necklaces.push_back(NecklaceType::AGGRESSION);
        else if (s == "colussus")   saved_progression.owned_necklaces.push_back(NecklaceType::COLUSSUS);
      }
    }
    // Also read equipped necklaces from old "rings" list (if they were ever saved there)
    for (const ShopItemType t : saved_progression.rings) {
      NecklaceType nt = NecklaceType::NONE;
      if      (t == ShopItemType::RENEWAL_AMULET)    nt = NecklaceType::RENEWAL;
      else if (t == ShopItemType::SOLIDITY_AMULET)   nt = NecklaceType::SOLIDITY;
      else if (t == ShopItemType::VITALITY_AMULET)   nt = NecklaceType::VITALITY;
      else if (t == ShopItemType::AGGRESSION_AMULET) nt = NecklaceType::AGGRESSION;
      else if (t == ShopItemType::COLOSSUS_AMULET)   nt = NecklaceType::COLUSSUS;
      if (nt != NecklaceType::NONE) {
        if (std::find(saved_progression.owned_necklaces.begin(),
                      saved_progression.owned_necklaces.end(), nt) ==
            saved_progression.owned_necklaces.end()) {
          saved_progression.owned_necklaces.push_back(nt);
        }
      }
    }

    refresh_weapon_unlock_flags(saved_progression);
    has_saved_progression = true;
  }

  if (profile.contains("levels") && profile["levels"].is_array()) {
    for (const auto& level_entry : profile["levels"]) {
      const std::string id = level_entry.value("id", "");
      const bool completed = level_entry.value("completed", false);
      area_runtime_state[id].completed = completed;
      area_runtime_state[id].boss_intro_seen =
          level_entry.value("boss_intro_seen", false);
      area_runtime_state[id].tutorial_intro_seen =
          level_entry.value("tutorial_intro_seen", false);
      area_runtime_state[id].house_intro_seen =
          level_entry.value("house_intro_seen", false);

      const auto& biomes = level_manager.all_biomes();
      for (int i = 0; i < (int)biomes.size(); ++i) {
        if (biomes[i].id == id) {
          level_manager.set_biome_completed(
              i, completed || biomes[i].is_crossroad);
          break;
        }
      }
    }
  }

  last_crossroad_spawn_entrance_name =
      profile.value("last_crossroad_spawn_entrance", std::string());

  if (profile.contains("resume") && profile["resume"].is_object()) {
    const json& resume = profile["resume"];
    saved_resume_map_id = resume.value("map_id", std::string());
    saved_resume_position = {
        resume.value("x", 0.f),
        resume.value("y", 0.f),
    };
    has_saved_resume_state = !saved_resume_map_id.empty();
    should_resume_saved_run = has_saved_resume_state;
  }

  // Recover saves created while the house intro flag was being set too early.
  if (saved_resume_map_id == "house" &&
      area_runtime_state["tutorial"].house_intro_seen &&
      !area_runtime_state["tutorial"].tutorial_intro_seen) {
    area_runtime_state["tutorial"].house_intro_seen = false;
  }

  current_player_id = normalized_id;
  return true;
}

void WorldSystem::persist_game_progress() const {
  if (current_player_id.empty()) {
    return;
  }

  json root = json::object();
  std::ifstream in(current_save_path());
  if (in.is_open()) {
    try {
      in >> root;
    } catch (const std::exception& e) {
      std::cerr << "failed to parse save file: " << e.what() << std::endl;
      root = json::object();
    }
  }

  if (!root.contains("players") || !root["players"].is_object()) {
    root = json::object();
    root["players"] = json::object();
  }

  json profile;
  if (has_saved_progression) {
    profile["player"] = {
        {"gold", saved_progression.gold},
        {"silver", saved_progression.silver},
        {"hp", saved_progression.hp},
        {"strength_bonus", saved_progression.strength_bonus},
        {"defense_bonus", saved_progression.defense_bonus},
        {"speed_bonus", saved_progression.speed_bonus},
        {"max_hp_bonus", saved_progression.max_hp_bonus},
        {"flat_damage_bonus", saved_progression.flat_damage_bonus},
        {"health_buf_claimed", saved_progression.health_buf_claimed},
        {"damage_buf_claimed", saved_progression.damage_buf_claimed},
        {"gold_buf_claimed", saved_progression.gold_buf_claimed},
        {"bow_charge_hint_seen", saved_progression.bow_charge_hint_seen},
        {"merchant_intro_seen", saved_progression.merchant_intro_seen},
        {"boomerang_owned", saved_progression.boomerang_owned},
        {"scroll_strength_count", saved_progression.scroll_strength_count},
        {"scroll_speed_count", saved_progression.scroll_speed_count},
        {"scroll_defense_count", saved_progression.scroll_defense_count},
        {"scroll_max_hp_count", saved_progression.scroll_max_hp_count},
        {"apple_count", saved_progression.apple_count},
        {"carrot_count", saved_progression.carrot_count},
        {"corn_count", saved_progression.corn_count},
        {"strawberry_count", saved_progression.strawberry_count},
        {"tamed_pet_count", saved_progression.tamed_pet_count},
        {"equipped_weapon", melee_weapon_type_to_string(saved_progression.melee)},
        {"equipped_projectile",
         projectile_weapon_type_to_string(saved_progression.projectile)},
        {"shield_unlocked", saved_progression.shield_unlocked},
        {"bow_unlocked", saved_progression.bow_unlocked},
        {"boomerang_unlocked", saved_progression.boomerang_unlocked},
        {"owned_melee_weapons", json::array()},
        {"owned_projectile_weapons", json::array()},
        {"rings", json::array()},
        {"owned_rings", json::array()},
        {"owned_necklaces", json::array()},
    };
    auto shop_item_to_str = [](ShopItemType t) -> std::string {
      switch (t) {
      case ShopItemType::THORN_RING:      return "thorn_ring";
      case ShopItemType::GIANT_RING:      return "giant_ring";
      case ShopItemType::FORTUNE_RING:    return "fortune_ring";
      case ShopItemType::VAMPIRISM_RING:  return "vampirism_ring";
      case ShopItemType::RENEWAL_AMULET:  return "renewal_amulet";
      case ShopItemType::SOLIDITY_AMULET: return "solidity_amulet";
      case ShopItemType::VITALITY_AMULET: return "vitality_amulet";
      case ShopItemType::AGGRESSION_AMULET: return "aggression_amulet";
      case ShopItemType::COLOSSUS_AMULET: return "colossus_amulet";
      default: return "none";
      }
    };
    auto ring_type_to_str = [](RingType t) -> std::string {
      switch (t) {
      case RingType::THORNS:    return "thorns";
      case RingType::GIANT:     return "giant";
      case RingType::FORTUNE:   return "fortune";
      case RingType::VAMPIRISM: return "vampirism";
      default: return "none";
      }
    };
    auto necklace_type_to_str = [](NecklaceType t) -> std::string {
      switch (t) {
      case NecklaceType::RENEWAL:    return "renewal";
      case NecklaceType::SOLIDITY:   return "solidity";
      case NecklaceType::VITALITY:   return "vitality";
      case NecklaceType::AGGRESSION: return "aggression";
      case NecklaceType::COLUSSUS:   return "colussus";
      default: return "none";
      }
    };
    for (const auto& ring : saved_progression.rings) {
      profile["player"]["rings"].push_back(shop_item_to_str(ring));
    }
    for (const RingType rt : saved_progression.owned_rings) {
      const std::string s = ring_type_to_str(rt);
      if (s != "none") profile["player"]["owned_rings"].push_back(s);
    }
    for (const NecklaceType nt : saved_progression.owned_necklaces) {
      const std::string s = necklace_type_to_str(nt);
      if (s != "none") profile["player"]["owned_necklaces"].push_back(s);
    }
    for (const OwnedMeleeWeapon& owned : saved_progression.owned_melee_weapons) {
      profile["player"]["owned_melee_weapons"].push_back(
          {{"weapon", melee_weapon_type_to_string(owned.type)},
           {"enchantments", json::array()}});
      for (const WeaponEnchantmentType enchantment : owned.enchantments) {
        profile["player"]["owned_melee_weapons"].back()["enchantments"].push_back(
            weapon_enchantment_type_to_string(enchantment));
      }
    }
    for (const OwnedProjectileWeapon& owned :
         saved_progression.owned_projectile_weapons) {
      profile["player"]["owned_projectile_weapons"].push_back(
          {{"weapon", projectile_weapon_type_to_string(owned.type)},
           {"enchantments", json::array()}});
      for (const WeaponEnchantmentType enchantment : owned.enchantments) {
        profile["player"]["owned_projectile_weapons"].back()["enchantments"].push_back(
            weapon_enchantment_type_to_string(enchantment));
      }
    }
  }

  profile["levels"] = json::array();
  for (const auto& biome : level_manager.all_biomes()) {
    const auto area_it = area_runtime_state.find(biome.id);
    profile["levels"].push_back({
        {"id", biome.id},
        {"completed", biome.completed},
        {"boss_intro_seen",
         area_it != area_runtime_state.end() &&
             area_it->second.boss_intro_seen},
        {"tutorial_intro_seen",
         area_it != area_runtime_state.end() &&
             area_it->second.tutorial_intro_seen},
        {"house_intro_seen",
         area_it != area_runtime_state.end() &&
             area_it->second.house_intro_seen},
    });
  }

  profile["last_crossroad_spawn_entrance"] = last_crossroad_spawn_entrance_name;

  if (has_saved_resume_state) {
    profile["resume"] = {
        {"map_id", saved_resume_map_id},
        {"x", saved_resume_position.x},
        {"y", saved_resume_position.y},
    };
  }

  root["players"][current_player_id] = std::move(profile);
  root["active_player_id"] = current_player_id;

  std::ofstream out(current_save_path());
  if (!out.is_open()) {
    std::cerr << "failed to write save file: " << current_save_path() << std::endl;
    return;
  }
  out << root.dump(2);
}

std::string WorldSystem::map_display_name_for_id(const std::string& map_id) const {
  return level_manager.display_name_for_map_id(map_id);
}

void WorldSystem::on_enemy_killed(EnemyType enemy_type, bool from_bow,
                                  float kill_distance_px, bool was_boss) {
  (void)from_bow;
  (void)kill_distance_px;

  const int base_gold = enemy_gold_reward(enemy_type);
  if (base_gold > 0 && registry.players.has(player_entity)) {
    Player& player = registry.players.get(player_entity);
    const int adjusted_gold_reward =
        std::max(1, (int)std::round(base_gold * ENEMY_GOLD_REWARD_MULTIPLIER *
                                    accessory_gold_multiplier(player)));
    player.gold += adjusted_gold_reward;
    player.silver += adjusted_gold_reward;
    save_player_progression();
  }

  if (!was_boss || !should_use_custom_boss_death(enemy_type)) {
    return;
  }

  const int biome_index = level_manager.current_biome_index();
  const BiomeConfig& biome = level_manager.current_biome();
  level_manager.set_biome_completed(biome_index, true);
  area_runtime_state[biome.id].completed = true;
  save_player_progression();
  persist_game_progress();

  Entity boss_entity = Entity::invalid();
  for (Entity enemy_entity : registry.enemies.entities) {
    if (!registry.enemies.has(enemy_entity) || !registry.motions.has(enemy_entity)) {
      continue;
    }
    const Enemy& enemy = registry.enemies.get(enemy_entity);
    if (!enemy.is_boss || enemy.etype != enemy_type || enemy.current_hp > 0) {
      continue;
    }
    boss_entity = enemy_entity;
    break;
  }

  if (!boss_entity.is_valid() && boss_intro.boss_entity.is_valid() &&
      registry.enemies.has(boss_intro.boss_entity)) {
    const Enemy& intro_boss = registry.enemies.get(boss_intro.boss_entity);
    if (intro_boss.is_boss && intro_boss.etype == enemy_type) {
      boss_entity = boss_intro.boss_entity;
    }
  }

  if (boss_entity.is_valid()) {
    start_boss_death(boss_entity);
    return;
  }

  play_cutscene(BOSS_CLEAR_RETURN_CUTSCENE_ID);
}

void WorldSystem::begin_level_transition(int target_level_index,
                                         const std::string& target_map_id,
                                         const std::string& spawn_name) {
  exit_transition_target_level = target_level_index;
  exit_transition_target_map_id = target_map_id;
  next_player_spawn_name = spawn_name;
  exit_transition_active = true;
  exit_transition_ms = 0.f;
  renderer->ui_sprite_draw_calls.clear();
}

bool WorldSystem::should_process_player_input() const {
  return game_state == GameState::PLAYING && !boss_intro.active &&
         !boss_death.active &&
         !cutscene.active && !tutorial.intro_prelude.active &&
         !has_active_tutorial_hint_modal() && !reward_popup.active;
}

bool WorldSystem::should_run_enemy_ai() const {
  return game_state == GameState::PLAYING && !boss_intro.active &&
         !boss_death.active &&
         !cutscene.active && !tutorial.intro_prelude.active &&
         !has_active_tutorial_hint_modal() && !reward_popup.active;
}

bool WorldSystem::should_render_minimap() const {
  return game_state == GameState::PLAYING &&
         !cutscene.active &&
         !level_manager.current_biome().is_tutorial &&
         !hide_minimap;
}

bool WorldSystem::has_camera_override() const {
  return boss_intro.active || boss_death.active || cutscene.camera_override_active;
}

vec2 WorldSystem::camera_override_target() const {
  if (boss_intro.active) {
    return boss_intro.override_camera;
  }
  if (boss_death.active) {
    return boss_death.override_camera;
  }
  return cutscene.camera_override;
}

float WorldSystem::camera_override_zoom() const {
  if (boss_intro.active) {
    return boss_intro.override_zoom;
  }
  return CAMERA_ZOOM;
}

bool WorldSystem::has_active_tutorial_hint_modal() const {
  const bool lesson_lead_in_active =
      tutorial.lesson.hint_delay_ms > 0.f && !tutorial.lesson.speech_text.empty();
  return (game_state == GameState::PLAYING || game_state == GameState::PAUSED) &&
         (lesson_lead_in_active || !tutorial.context_hint_text.empty() ||
          !tutorial.lesson.hint_text.empty());
}

bool WorldSystem::is_tutorial_hint_continue_enabled() const {
  if (!has_active_tutorial_hint_modal()) {
    return false;
  }

  if (tutorial.context_hint_text.empty() && tutorial.lesson.hint_text.empty()) {
    return false;
  }

  if (!tutorial.context_hint_text.empty()) {
    return tutorial.context_hint_ms <= 0.f;
  }

  return tutorial.lesson.input_unlock_ms <= 0.f;
}

void WorldSystem::dismiss_active_tutorial_hint_modal() {
  if (!has_active_tutorial_hint_modal()) {
    return;
  }

  if (tutorial.context_hint_text.empty() && tutorial.lesson.hint_text.empty()) {
    return;
  }

  if (!tutorial.context_hint_text.empty()) {
    tutorial.context_hint_text.clear();
    tutorial.context_hint_title = "Hint";
    tutorial.context_hint_modal = false;
    tutorial.context_hint_ms = 0.f;
    std::fill(std::begin(movement_keys), std::end(movement_keys), false);
    update_player_movement();
    if (open_merchant_shop_after_hint) {
      open_merchant_shop_after_hint = false;
      open_shop(ShopKind::MERCHANT);
    }
    return;
  }

  tutorial.lesson.hint_text.clear();
  tutorial.lesson.hint_acknowledged = true;
  std::fill(std::begin(movement_keys), std::end(movement_keys), false);
  update_player_movement();
}

bool WorldSystem::can_player_damage_enemy(Entity enemy_entity) const {
  return boss_intro.encounter_live || enemy_entity != boss_intro.boss_entity;
}

bool WorldSystem::should_render_enemy_hp_bar(Entity enemy_entity) const {
  return enemy_entity != boss_intro.boss_entity || boss_intro.boss_revealed;
}

bool WorldSystem::should_use_custom_boss_death(EnemyType enemy_type) const {
  (void)enemy_type;

  const std::string current_map_id = level_manager.current_map_id();
  const bool supports_boss_death_sequence =
      is_boss_map_id(current_map_id) || current_map_id == "tutorialmap4";
  if (!supports_boss_death_sequence) {
    return false;
  }

  const int biome_index = level_manager.current_biome_index();
  if (biome_index < 0) {
    return false;
  }

  const BiomeConfig& biome = level_manager.current_biome();
  const auto area_it = area_runtime_state.find(biome.id);
  const bool area_completed =
      area_it != area_runtime_state.end() && area_it->second.completed;
  return !biome.completed && !area_completed;
}

Entity WorldSystem::find_boss_intro_target() const {
  for (Entity enemy_entity : registry.enemies.entities) {
    if (!registry.enemies.has(enemy_entity) || !registry.motions.has(enemy_entity) ||
        registry.deathTimers.has(enemy_entity)) {
      continue;
    }

    const Enemy& enemy = registry.enemies.get(enemy_entity);
    if (enemy.is_boss) {
      return enemy_entity;
    }
  }

  return Entity::invalid();
}

void WorldSystem::try_start_boss_intro() {
  boss_intro = BossIntroState{};
  boss_intro.encounter_live = true;

  const std::string& map_id = level_manager.current_map_id();
  const std::string& biome_id = level_manager.current_biome().id;
  if (!has_boss_intro_camera_pan(map_id) || !registry.motions.has(player_entity)) {
    return;
  }

  const Entity boss_entity = find_boss_intro_target();
  if (!boss_entity.is_valid() || !registry.motions.has(boss_entity)) {
    return;
  }

  constexpr vec3 BOSS_PINK_TINT = {1.f, 0.55f, 0.78f};
  if (registry.colors.has(boss_entity)) {
    registry.colors.get(boss_entity) = BOSS_PINK_TINT;
  }
  if (registry.enemies.has(boss_entity)) {
    Enemy& boss = registry.enemies.get(boss_entity);
    boss.color = BOSS_PINK_TINT;
    boss.can_damage_player = false;
    boss.hp_bar_visible_ms = 0.f;
  }

  const bool intro_already_seen =
      area_runtime_state[map_id].boss_intro_seen ||
      (is_boss_map_id(map_id) && area_runtime_state[biome_id].boss_intro_seen);
  if (intro_already_seen) {
    if (registry.enemies.has(boss_entity)) {
      registry.enemies.get(boss_entity).can_damage_player = true;
    }
    return;
  }

  boss_intro.active = true;
  boss_intro.encounter_live = false;
  boss_intro.boss_entity = boss_entity;
  boss_intro.phase = BossIntroState::Phase::PAN_TO_BOSS;
  boss_intro.override_zoom = CAMERA_ZOOM;
  const auto clamp_camera_target = [this](vec2 target, float zoom) {
    return renderer ? renderer->getCameraView(target, zoom, true).center : target;
  };
  boss_intro.override_camera =
      clamp_camera_target(registry.motions.get(player_entity).position, CAMERA_ZOOM);
  boss_intro.player_camera_target =
      clamp_camera_target(registry.motions.get(player_entity).position, CAMERA_ZOOM);
  boss_intro.boss_camera_target =
      clamp_camera_target(registry.motions.get(boss_entity).position, 4.8f);
  boss_intro.thunder_delay_remaining_ms = 1460.f;
  boss_intro.thunder_played = false;
  movement_keys.fill(false);
  update_player_movement();
}

void WorldSystem::update_boss_intro(float elapsed_ms) {
  if (!boss_intro.active) {
    return;
  }

  if (!registry.motions.has(player_entity) || !registry.motions.has(boss_intro.boss_entity)) {
    boss_intro = BossIntroState{};
    boss_intro.encounter_live = true;
    return;
  }

  constexpr float BOSS_IMPACT_ZOOM = 5.45f;
  constexpr float PAN_TO_BOSS_DURATION_MS = 1580.f;
  constexpr float PRE_IMPACT_PAUSE_MS = 600.f;
  constexpr float IMPACT_ZOOM_DURATION_MS = 170.f;
  constexpr float IMPACT_HOLD_DURATION_MS = 420.f;
  constexpr float PAN_BACK_DURATION_MS = 2150.f;
  constexpr float PLAYER_GRACE_MS = 700.f;

  const auto clamp_camera_target = [this](vec2 target, float zoom) {
    return renderer ? renderer->getCameraView(target, zoom, true).center : target;
  };
  const vec2 player_position = registry.motions.get(player_entity).position;
  const vec2 boss_position = registry.motions.get(boss_intro.boss_entity).position;
  const vec2 player_camera_target =
      clamp_camera_target(player_position, CAMERA_ZOOM);
  const vec2 boss_pan_camera_target =
      clamp_camera_target(boss_position, CAMERA_ZOOM);
  const vec2 boss_impact_camera_target =
      clamp_camera_target(boss_position, BOSS_IMPACT_ZOOM);
  boss_intro.player_camera_target = player_camera_target;
  boss_intro.phase_elapsed_ms += elapsed_ms;
  if (!boss_intro.thunder_played) {
    boss_intro.thunder_delay_remaining_ms -= elapsed_ms;
    if (boss_intro.thunder_delay_remaining_ms <= 0.f) {
      audioSystem.playSound("thunder");
      boss_intro.thunder_played = true;
    }
  }

  switch (boss_intro.phase) {
  case BossIntroState::Phase::PAN_TO_BOSS: {
    const float t =
        std::min(1.f, boss_intro.phase_elapsed_ms / PAN_TO_BOSS_DURATION_MS);
    boss_intro.override_camera =
        smoother_eased_lerp(player_camera_target, boss_pan_camera_target, t);
    boss_intro.override_zoom = CAMERA_ZOOM;
    if (t >= 1.f) {
      boss_intro.phase = BossIntroState::Phase::PRE_IMPACT_PAUSE;
      boss_intro.phase_elapsed_ms = 0.f;
      boss_intro.override_camera = boss_pan_camera_target;
      boss_intro.override_zoom = CAMERA_ZOOM;
    }
    break;
  }
  case BossIntroState::Phase::PRE_IMPACT_PAUSE:
    boss_intro.override_camera = boss_pan_camera_target;
    boss_intro.override_zoom = CAMERA_ZOOM;
    if (boss_intro.phase_elapsed_ms >= PRE_IMPACT_PAUSE_MS) {
      boss_intro.phase = BossIntroState::Phase::IMPACT_ZOOM;
      boss_intro.phase_elapsed_ms = 0.f;
    }
    break;
  case BossIntroState::Phase::IMPACT_ZOOM: {
    if (!boss_intro.boss_revealed) {
      boss_intro.boss_revealed = true;
      renderer->startScreenShake(260.f, 5.4f, 30.f, 0.6f);
    }
    const float t =
        std::min(1.f, boss_intro.phase_elapsed_ms / IMPACT_ZOOM_DURATION_MS);
    boss_intro.override_camera =
        smoother_eased_lerp(boss_pan_camera_target, boss_impact_camera_target, t);
    boss_intro.override_zoom =
        glm::mix(CAMERA_ZOOM, BOSS_IMPACT_ZOOM, ease_out_cubic(t));
    if (t >= 1.f) {
      boss_intro.phase = BossIntroState::Phase::IMPACT_HOLD;
      boss_intro.phase_elapsed_ms = 0.f;
      boss_intro.override_camera = boss_impact_camera_target;
      boss_intro.override_zoom = BOSS_IMPACT_ZOOM;
    }
    break;
  }
  case BossIntroState::Phase::IMPACT_HOLD:
    boss_intro.override_camera = boss_impact_camera_target;
    boss_intro.override_zoom = BOSS_IMPACT_ZOOM;
    if (boss_intro.phase_elapsed_ms >= IMPACT_HOLD_DURATION_MS) {
      boss_intro.phase = BossIntroState::Phase::PAN_BACK_TO_PLAYER;
      boss_intro.phase_elapsed_ms = 0.f;
    }
    break;
  case BossIntroState::Phase::PAN_BACK_TO_PLAYER: {
    const float t = std::min(1.f, boss_intro.phase_elapsed_ms / PAN_BACK_DURATION_MS);
    boss_intro.override_camera =
        smoother_eased_lerp(boss_impact_camera_target, player_camera_target, t);
    boss_intro.override_zoom =
        glm::mix(BOSS_IMPACT_ZOOM, CAMERA_ZOOM, ease_in_out_smoother(t));
    if (t >= 1.f) {
      boss_intro.phase = BossIntroState::Phase::PLAYER_GRACE;
      boss_intro.phase_elapsed_ms = 0.f;
      boss_intro.override_camera = player_camera_target;
      boss_intro.override_zoom = CAMERA_ZOOM;
    }
    break;
  }
  case BossIntroState::Phase::PLAYER_GRACE:
    boss_intro.override_camera = player_camera_target;
    boss_intro.override_zoom = CAMERA_ZOOM;
    if (boss_intro.phase_elapsed_ms >= PLAYER_GRACE_MS) {
      if (registry.enemies.has(boss_intro.boss_entity)) {
        registry.enemies.get(boss_intro.boss_entity).can_damage_player = true;
      }
      renderer->camera_position =
          renderer->getCameraView(player_camera_target, CAMERA_ZOOM, true).center;
      renderer->camera_initialized = true;
      const std::string current_map_id = level_manager.current_map_id();
      area_runtime_state[current_map_id].boss_intro_seen = true;
      if (is_boss_map_id(current_map_id)) {
        area_runtime_state[level_manager.current_biome().id].boss_intro_seen = true;
      }
      boss_intro.active = false;
      boss_intro.encounter_live = true;
      boss_intro.phase = BossIntroState::Phase::NONE;
      if (current_map_id == "tutorialmap4") {
        start_cutscene(
            "tutorial_mama_boar_intro",
            {{CutsceneStepType::DIALOGUE_SCENE,
              DialogueActor::NONE,
              {},
              0.f,
              0.f,
              4.f,
              "",
              "tutorial_mama_boar_intro_dialogue"},
             {CutsceneStepType::END}});
      }
    }
    break;
  case BossIntroState::Phase::NONE:
    break;
  }
}

void WorldSystem::start_boss_death(Entity boss_entity) {
  if (!boss_entity.is_valid() || !registry.motions.has(boss_entity)) {
    play_cutscene(BOSS_CLEAR_RETURN_CUTSCENE_ID);
    return;
  }

  boss_death = BossDeathState{};
  boss_death.active = true;
  boss_death.boss_entity = boss_entity;
  boss_death.phase = BossDeathState::Phase::PAN_TO_BOSS;
  boss_death.boss_type =
      registry.enemies.has(boss_entity) ? registry.enemies.get(boss_entity).etype
                                        : EnemyType::BOAR;
  const BossDeathVisualConfig visual_cfg =
      get_boss_death_visual_config(boss_death.boss_type);
  boss_death.body_texture = visual_cfg.body_texture;
  boss_death.shadow_texture = visual_cfg.shadow_texture;
  boss_death.flower_texture = visual_cfg.flower_texture;
  boss_death.flower_name = visual_cfg.flower_name;
  boss_death.flower_base_scale = visual_cfg.flower_size;
  boss_death.uses_detached_shadow =
      boss_death.shadow_texture != TEXTURE_ASSET_ID::TEXTURE_COUNT;
  boss_death.shadow_uses_sheet = visual_cfg.shadow_uses_sheet;
  boss_death.shadow_sheet_rows = visual_cfg.shadow_sheet_rows;
  boss_death.shadow_sheet_cols = visual_cfg.shadow_sheet_cols;
  boss_death.shadow_sheet_row = visual_cfg.shadow_sheet_row;
  boss_death.shadow_sheet_col = visual_cfg.shadow_sheet_col;
  boss_death.shadow_x_offset = visual_cfg.shadow_x_offset;
  boss_death.shadow_width_multiplier = visual_cfg.shadow_width_multiplier;
  boss_death.shadow_height_to_width = visual_cfg.shadow_height_to_width;
  boss_death.shadow_y_offset_multiplier = visual_cfg.shadow_y_offset_multiplier;
  boss_death.shadow_min_scale_multiplier = visual_cfg.shadow_min_scale_multiplier;
  boss_death.override_camera =
      registry.motions.has(player_entity) ? registry.motions.get(player_entity).position
                                          : registry.motions.get(boss_entity).position;
  boss_death.player_camera_target =
      registry.motions.has(player_entity) ? registry.motions.get(player_entity).position
                                          : registry.motions.get(boss_entity).position;
  const Motion& boss_motion = registry.motions.get(boss_entity);
  boss_death.boss_start_position = boss_motion.position;
  boss_death.boss_camera_target = boss_death.boss_start_position;
  boss_death.shadow_position =
      boss_death.boss_start_position +
      vec2{boss_death.shadow_x_offset,
           boss_motion.scale.y * boss_death.shadow_y_offset_multiplier};
  const float boss_width = std::abs(boss_motion.scale.x);
  const float shadow_width = boss_width * boss_death.shadow_width_multiplier;
  boss_death.shadow_base_scale = {shadow_width,
                                  shadow_width * boss_death.shadow_height_to_width};

  movement_keys.fill(false);
  if (registry.motions.has(player_entity)) {
    registry.motions.get(player_entity).velocity = {0.f, 0.f};
  }
  if (registry.players.has(player_entity) && registry.spriteSheets.has(player_entity)) {
    apply_player_cutscene_idle_pose(registry.players.get(player_entity),
                                    registry.spriteSheets.get(player_entity),
                                    registry.players.get(player_entity).attack_aim_dir);
  }

  if (registry.deathTimers.has(boss_entity)) {
    registry.deathTimers.get(boss_entity).counter_ms = 7000.f;
  }
  if (registry.motions.has(boss_entity)) {
    registry.motions.get(boss_entity).velocity = {0.f, 0.f};
  }
  EnemyAnimationConfig death_cfg =
      get_enemy_animation_config(boss_death.boss_type, EnemyAnimationState::DEATH);
  if (boss_death.body_texture == TEXTURE_ASSET_ID::TEXTURE_COUNT) {
    boss_death.body_texture = death_cfg.texture;
  }
  if (registry.renderRequests.has(boss_entity)) {
    registry.renderRequests.get(boss_entity).used_texture = boss_death.body_texture;
  }
  if (registry.spriteSheets.has(boss_entity) && registry.enemies.has(boss_entity) &&
      death_cfg.available) {
    SpriteSheet& ss = registry.spriteSheets.get(boss_entity);
    const int death_row = std::clamp(registry.enemies.get(boss_entity).facing_row, 0, 3);
    ss.total_rows = death_cfg.total_rows;
    ss.total_cols = death_cfg.total_cols;
    ss.row = death_row;
    ss.col = death_cfg.start_col;
    ss.frame_count = death_cfg.frame_count;
    ss.frame_time_ms = death_cfg.frame_time_ms;
    ss.loop = death_cfg.loop;
    ss.is_finished = false;
    ss.elapsed_time_ms = 0.f;
  }

  if (boss_death.uses_detached_shadow) {
    boss_death.shadow_entity = Entity();
    registry.renderRequests.insert(
        boss_death.shadow_entity,
        {boss_death.shadow_texture, EFFECT_ASSET_ID::TEXTURED,
         GEOMETRY_BUFFER_ID::SPRITE});
    registry.renderLayers.emplace(boss_death.shadow_entity, RenderLayer::SHADOW);
    registry.colors.emplace(boss_death.shadow_entity, vec3{0.24f, 0.18f, 0.14f});
    Motion& shadow_motion = registry.motions.emplace(boss_death.shadow_entity);
    shadow_motion.position = boss_death.shadow_position;
    shadow_motion.velocity = {0.f, 0.f};
    shadow_motion.scale = boss_death.shadow_base_scale;
    if (boss_death.shadow_uses_sheet) {
      SpriteSheet& shadow_sheet = registry.spriteSheets.emplace(boss_death.shadow_entity);
      shadow_sheet.total_rows = boss_death.shadow_sheet_rows;
      shadow_sheet.total_cols = boss_death.shadow_sheet_cols;
      shadow_sheet.row = boss_death.shadow_sheet_row;
      shadow_sheet.col = boss_death.shadow_sheet_col;
      shadow_sheet.frame_count = 1;
      shadow_sheet.frame_time_ms = 1000.f;
      shadow_sheet.loop = false;
    }
  }
}

void WorldSystem::trigger_boss_pop() {
  if (!boss_death.boss_entity.is_valid() ||
      !registry.motions.has(boss_death.boss_entity)) {
    return;
  }

  const vec2 boss_pos = registry.motions.get(boss_death.boss_entity).position;
  boss_death.pop_triggered = true;

  audioSystem.playSound("boss_die");
  audioSystem.playSound("boss_die");
  if (renderer != nullptr) {
    renderer->startScreenShake(300.f, 5.5f, 78.f, 0.55f);
  }

  const std::array<vec2, 12> burst_dirs = {{
      {1.f, 0.f},
      {-1.f, 0.f},
      {0.f, 1.f},
      {0.f, -1.f},
      {0.7f, -0.7f},
      {-0.7f, -0.7f},
      {0.7f, 0.7f},
      {-0.7f, 0.7f},
      {0.35f, -0.94f},
      {-0.35f, -0.94f},
      {0.94f, -0.35f},
      {-0.94f, -0.35f},
  }};
  for (const vec2& dir : burst_dirs) {
    particle_system.createDirectionalHitParticles(boss_pos, dir);
  }

  boss_death.flower_start_position = boss_pos + vec2{0.f, -10.f};
  boss_death.flower_ground_position = boss_pos + vec2{0.f, 10.f};
  boss_death.flower_end_position =
      boss_death.flower_ground_position + vec2{0.f, -MAMA_BOAR_BOSS_FLOWER_HOVER_HEIGHT};
  boss_death.flower_shadow_scale = {12.f, 6.f};
  boss_death.flower_hover_elapsed_ms = 0.f;
  boss_death.flower_sparkle_timer_ms = 0.f;
  boss_death.flower_entity = createFlower(boss_death.flower_start_position,
                                          boss_death.flower_base_scale,
                                          boss_death.flower_texture);
  boss_death.flower_shadow_entity = Entity();
  registry.renderRequests.insert(
      boss_death.flower_shadow_entity,
      {TEXTURE_ASSET_ID::PLAYER_SHADOW, EFFECT_ASSET_ID::TEXTURED,
       GEOMETRY_BUFFER_ID::SPRITE});
  registry.renderLayers.emplace(boss_death.flower_shadow_entity, RenderLayer::SHADOW);
  registry.colors.emplace(boss_death.flower_shadow_entity, vec3{0.52f, 0.46f, 0.38f});
  Motion& flower_shadow_motion = registry.motions.emplace(boss_death.flower_shadow_entity);
  flower_shadow_motion.position = boss_death.flower_ground_position;
  flower_shadow_motion.velocity = {0.f, 0.f};
  flower_shadow_motion.scale = {0.f, 0.f};

  if (boss_death.shadow_entity.is_valid()) {
    registry.remove_all_components_of(boss_death.shadow_entity);
    boss_death.shadow_entity = Entity::invalid();
  }
  registry.remove_all_components_of(boss_death.boss_entity);
  boss_death.boss_entity = Entity::invalid();
}

void WorldSystem::update_boss_death(float elapsed_ms) {
  if (!boss_death.active &&
      boss_death.phase != BossDeathState::Phase::WAITING_FOR_PICKUP) {
    return;
  }

  boss_death.flower_hover_elapsed_ms += elapsed_ms;
  boss_death.flower_sparkle_timer_ms += elapsed_ms;

  for (Entity enemy_entity : registry.enemies.entities) {
    if (enemy_entity == boss_death.boss_entity || !registry.motions.has(enemy_entity)) {
      continue;
    }
    registry.motions.get(enemy_entity).velocity = {0.f, 0.f};
  }

  if (registry.motions.has(player_entity)) {
    boss_death.player_camera_target = registry.motions.get(player_entity).position;
  }
  if (boss_death.boss_entity.is_valid() && registry.motions.has(boss_death.boss_entity)) {
    boss_death.boss_camera_target = registry.motions.get(boss_death.boss_entity).position;
  }

  boss_death.phase_elapsed_ms += elapsed_ms;

  switch (boss_death.phase) {
  case BossDeathState::Phase::PAN_TO_BOSS: {
    const float t =
        std::min(1.f, boss_death.phase_elapsed_ms / MAMA_BOAR_BOSS_DEATH_PAN_MS);
    boss_death.override_camera =
        eased_lerp(boss_death.player_camera_target, boss_death.boss_camera_target, t);
    if (t >= 1.f) {
      boss_death.phase = BossDeathState::Phase::RISE;
      boss_death.phase_elapsed_ms = 0.f;
      boss_death.override_camera = boss_death.boss_camera_target;
    }
    break;
  }
  case BossDeathState::Phase::RISE: {
    const float t =
        std::min(1.f, boss_death.phase_elapsed_ms / MAMA_BOAR_BOSS_DEATH_RISE_MS);
    const float rise = ease_in_out_cubic(t) * MAMA_BOAR_BOSS_DEATH_RISE_PX;
    if (boss_death.boss_entity.is_valid() &&
        registry.motions.has(boss_death.boss_entity)) {
      Motion& motion = registry.motions.get(boss_death.boss_entity);
      motion.position = boss_death.boss_start_position + vec2{0.f, -rise};
      motion.velocity = {0.f, 0.f};
      boss_death.boss_camera_target = motion.position;
      if (registry.renderRequests.has(boss_death.boss_entity)) {
        registry.renderRequests.get(boss_death.boss_entity).used_texture =
            boss_death.body_texture;
      }
      if (registry.deathTimers.has(boss_death.boss_entity)) {
        registry.deathTimers.get(boss_death.boss_entity).counter_ms = 7000.f;
      }
    }
    if (boss_death.shadow_entity.is_valid() &&
        registry.motions.has(boss_death.shadow_entity)) {
      Motion& shadow_motion = registry.motions.get(boss_death.shadow_entity);
      shadow_motion.position = boss_death.shadow_position;
      const float shrink =
          glm::mix(1.f, boss_death.shadow_min_scale_multiplier, ease_in_out_cubic(t));
      shadow_motion.scale = boss_death.shadow_base_scale * shrink;
    }
    const float tremble_t = boss_death.phase_elapsed_ms;
    const vec2 tremble = {
        std::sin(tremble_t * MAMA_BOAR_BOSS_DEATH_TREMBLE_FREQ) *
            MAMA_BOAR_BOSS_DEATH_TREMBLE_X,
        std::cos(tremble_t * (MAMA_BOAR_BOSS_DEATH_TREMBLE_FREQ * 1.35f)) *
            MAMA_BOAR_BOSS_DEATH_TREMBLE_Y};
    boss_death.override_camera = boss_death.boss_camera_target + tremble;
    if (t >= 1.f) {
      boss_death.phase = BossDeathState::Phase::POP;
      boss_death.phase_elapsed_ms = 0.f;
      boss_death.override_camera = boss_death.boss_camera_target;
    }
    break;
  }
  case BossDeathState::Phase::POP: {
    boss_death.override_camera = boss_death.boss_camera_target;
    if (boss_death.boss_entity.is_valid() &&
        registry.renderRequests.has(boss_death.boss_entity)) {
      registry.renderRequests.get(boss_death.boss_entity).used_texture =
          boss_death.body_texture;
    }
    if (!boss_death.pop_triggered) {
      trigger_boss_pop();
    }
    if (boss_death.flower_entity.is_valid() &&
        registry.motions.has(boss_death.flower_entity)) {
      const float t = std::min(1.f, boss_death.phase_elapsed_ms / MAMA_BOAR_BOSS_FLOWER_ARC_MS);
      Motion& flower_motion = registry.motions.get(boss_death.flower_entity);
      flower_motion.position =
          glm::mix(boss_death.flower_start_position, boss_death.flower_end_position, t);
      flower_motion.position.y -= std::sin(t * (float)M_PI) * MAMA_BOAR_BOSS_FLOWER_ARC_HEIGHT;
      const float pulse = 1.f + 0.06f * std::sin(boss_death.flower_hover_elapsed_ms *
                                                 MAMA_BOAR_BOSS_FLOWER_PULSE_FREQ);
      flower_motion.scale = boss_death.flower_base_scale * pulse;
      flower_motion.angle = 0.04f * std::sin(boss_death.flower_hover_elapsed_ms * 0.0035f);
      if (registry.colors.has(boss_death.flower_entity)) {
        const float glow_t = 0.5f + 0.5f * std::sin(boss_death.flower_hover_elapsed_ms * 0.0042f);
        registry.colors.get(boss_death.flower_entity) =
            vec3{1.f, glm::mix(0.9f, 1.f, glow_t), glm::mix(0.84f, 1.f, glow_t)};
      }
      if (boss_death.flower_sparkle_timer_ms >= 70.f) {
        boss_death.flower_sparkle_timer_ms = 0.f;
        particle_system.createFlowerSparkleParticle(flower_motion.position + vec2{0.f, -4.f});
      }
    }
    if (boss_death.flower_shadow_entity.is_valid() &&
        registry.motions.has(boss_death.flower_shadow_entity)) {
      const float t = std::min(1.f, boss_death.phase_elapsed_ms / MAMA_BOAR_BOSS_FLOWER_ARC_MS);
      Motion& shadow_motion = registry.motions.get(boss_death.flower_shadow_entity);
      shadow_motion.position = boss_death.flower_ground_position;
      if (t < 0.16f) {
        shadow_motion.scale = {0.f, 0.f};
      } else {
        const float shadow_t = (t - 0.16f) / 0.84f;
        const float shadow_grow = glm::mix(0.38f, 0.82f, shadow_t);
        shadow_motion.scale = boss_death.flower_shadow_scale * shadow_grow;
      }
    }
    if (boss_death.phase_elapsed_ms >= MAMA_BOAR_BOSS_DEATH_POP_HOLD_MS) {
      boss_death.phase = BossDeathState::Phase::PAN_BACK_TO_PLAYER;
      boss_death.phase_elapsed_ms = 0.f;
    }
    break;
  }
  case BossDeathState::Phase::PAN_BACK_TO_PLAYER: {
    const float t =
        std::min(1.f, boss_death.phase_elapsed_ms / MAMA_BOAR_BOSS_DEATH_PAN_BACK_MS);
    boss_death.override_camera =
        eased_lerp(boss_death.boss_camera_target, boss_death.player_camera_target, t);
    if (t >= 1.f) {
      boss_death.phase = BossDeathState::Phase::WAITING_FOR_PICKUP;
      boss_death.phase_elapsed_ms = 0.f;
      boss_death.override_camera = boss_death.player_camera_target;
      boss_death.active = false;
    }
    break;
  }
  case BossDeathState::Phase::WAITING_FOR_PICKUP:
    if (boss_death.flower_entity.is_valid() &&
        registry.motions.has(boss_death.flower_entity)) {
      Motion& flower_motion = registry.motions.get(boss_death.flower_entity);
      const float bob = std::sin(boss_death.flower_hover_elapsed_ms *
                                 MAMA_BOAR_BOSS_FLOWER_BOB_FREQ) *
                        MAMA_BOAR_BOSS_FLOWER_BOB_AMPLITUDE;
      const float pulse = 1.f + 0.05f * std::sin(boss_death.flower_hover_elapsed_ms *
                                                 MAMA_BOAR_BOSS_FLOWER_PULSE_FREQ);
      flower_motion.position = boss_death.flower_end_position + vec2{0.f, bob};
      flower_motion.scale = boss_death.flower_base_scale * pulse;
      flower_motion.angle = 0.05f * std::sin(boss_death.flower_hover_elapsed_ms * 0.0028f);
      if (registry.colors.has(boss_death.flower_entity)) {
        const float glow_t = 0.5f + 0.5f * std::sin(boss_death.flower_hover_elapsed_ms * 0.0042f);
        registry.colors.get(boss_death.flower_entity) =
            vec3{1.f, glm::mix(0.9f, 1.f, glow_t), glm::mix(0.84f, 1.f, glow_t)};
      }
      if (boss_death.flower_sparkle_timer_ms >= 90.f) {
        boss_death.flower_sparkle_timer_ms = 0.f;
        particle_system.createFlowerSparkleParticle(flower_motion.position + vec2{0.f, -5.f});
      }
    }
    if (boss_death.flower_shadow_entity.is_valid() &&
        registry.motions.has(boss_death.flower_shadow_entity)) {
      Motion& shadow_motion = registry.motions.get(boss_death.flower_shadow_entity);
      const float bob_phase =
          0.5f + 0.5f * std::sin(boss_death.flower_hover_elapsed_ms *
                                 MAMA_BOAR_BOSS_FLOWER_BOB_FREQ);
      const float bob_norm = glm::mix(0.42f, 0.9f, 1.f - bob_phase);
      shadow_motion.position = boss_death.flower_ground_position;
      shadow_motion.scale = boss_death.flower_shadow_scale * bob_norm;
    }
  case BossDeathState::Phase::NONE:
    break;
  }
}

bool WorldSystem::try_pickup_boss_reward_flower() {
  if (!boss_death.flower_entity.is_valid() || !registry.motions.has(player_entity) ||
      !registry.motions.has(boss_death.flower_entity)) {
    return false;
  }

  const vec2 player_pos = registry.motions.get(player_entity).position;
  const vec2 flower_pos = registry.motions.get(boss_death.flower_entity).position;
  if (glm::length(player_pos - flower_pos) > MAMA_BOAR_BOSS_FLOWER_PICKUP_RADIUS) {
    return false;
  }

  audioSystem.playSound("pickup");
  registry.remove_all_components_of(boss_death.flower_entity);
  boss_death.flower_entity = Entity::invalid();
  if (boss_death.flower_shadow_entity.is_valid()) {
    registry.remove_all_components_of(boss_death.flower_shadow_entity);
    boss_death.flower_shadow_entity = Entity::invalid();
  }
  reward_popup.active = true;
  reward_popup.title = "You Got the Flower!";
  reward_popup.text = "You got the " + boss_death.flower_name + ".";
  reward_popup.timer_ms = 2700.f;
  reward_popup.total_duration_ms = reward_popup.timer_ms;
  reward_popup.texture = boss_death.flower_texture;
  return true;
}

bool WorldSystem::should_render_player_bouquet() const {
  return final_ending.show_bouquet && player_entity.is_valid() &&
         registry.players.has(player_entity);
}

Entity WorldSystem::resolve_cutscene_actor(DialogueActor actor) const {
  switch (actor) {
  case DialogueActor::PLAYER:
    return player_entity;
  case DialogueActor::BLACKSMITH:
    return tutorial.blacksmith_entity;
  case DialogueActor::GIRL:
    return tutorial.house_girl_entity;
  case DialogueActor::BOATMAN:
    return tutorial.boatman_anchor_entity;
  case DialogueActor::OTHER_BOY:
    return tutorial.other_boy_entity;
  case DialogueActor::OTHER_BOY_HEAD:
    return tutorial.other_boy_head_entity;
  case DialogueActor::NONE:
  default:
    return Entity::invalid();
  }
}

vec2 WorldSystem::resolve_cutscene_target(const CutsceneTarget& target) const {
  switch (target.type) {
  case CutsceneTargetType::POSITION:
    return target.position + target.offset;
  case CutsceneTargetType::PLAYER:
    if (registry.motions.has(player_entity)) {
      return registry.motions.get(player_entity).position + target.offset;
    }
    break;
  case CutsceneTargetType::BLACKSMITH:
    if (tutorial.blacksmith_entity.is_valid() &&
        registry.motions.has(tutorial.blacksmith_entity)) {
      return registry.motions.get(tutorial.blacksmith_entity).position +
             target.offset;
    }
    break;
  case CutsceneTargetType::GIRL:
    if (tutorial.house_girl_entity.is_valid() &&
        registry.motions.has(tutorial.house_girl_entity)) {
      return registry.motions.get(tutorial.house_girl_entity).position +
             target.offset;
    }
    break;
  case CutsceneTargetType::OTHER_BOY:
    if (tutorial.other_boy_entity.is_valid() &&
        registry.motions.has(tutorial.other_boy_entity)) {
      return registry.motions.get(tutorial.other_boy_entity).position +
             target.offset;
    }
    break;
  case CutsceneTargetType::OTHER_BOY_HEAD:
    if (tutorial.other_boy_head_entity.is_valid() &&
        registry.motions.has(tutorial.other_boy_head_entity)) {
      return registry.motions.get(tutorial.other_boy_head_entity).position +
             target.offset;
    }
    break;
  case CutsceneTargetType::PLAYER_BLACKSMITH_MIDPOINT:
    if (registry.motions.has(player_entity) &&
        tutorial.blacksmith_entity.is_valid() &&
        registry.motions.has(tutorial.blacksmith_entity)) {
      return (registry.motions.get(player_entity).position +
              registry.motions.get(tutorial.blacksmith_entity).position) *
                 0.5f +
             target.offset;
    }
    break;
  case CutsceneTargetType::NONE:
  default:
    break;
  }

  if (registry.motions.has(player_entity)) {
    return registry.motions.get(player_entity).position;
  }
  return {0.f, 0.f};
}

const SpawnPoint* WorldSystem::find_spawn_point(const std::string& name) const {
  const TileMap& map = tilemap_system.get_map();
  for (const SpawnPoint& spawn : map.spawns) {
    if (spawn.name == name) {
      return &spawn;
    }
  }
  return nullptr;
}

bool WorldSystem::is_player_in_named_zone(const std::string& zone_name) const {
  if (!registry.motions.has(player_entity)) {
    return false;
  }

  const Motion& player_motion = registry.motions.get(player_entity);
  const vec2 player_half =
      glm::abs(player_motion.scale * player_motion.hitbox_scale) * 0.5f;
  const TileMap& map = tilemap_system.get_map();
  const auto overlaps_any = [&](const std::vector<CollisionShape>& shapes) {
    for (const CollisionShape& shape : shapes) {
      if (shape.name == zone_name &&
          aabb_overlaps_shape_bounds(player_motion.position, player_half, shape)) {
        return true;
      }
    }
    return false;
  };
  return overlaps_any(map.collisions) || overlaps_any(map.entrances) ||
         overlaps_any(map.exits) || overlaps_any(map.dialogue_zones);
}

bool WorldSystem::try_start_boat_dialogue() {
  if (game_state != GameState::PLAYING || cutscene.active ||
      boss_intro.active || tutorial.intro_prelude.active ||
      exit_transition_active || level_manager.current_map_id() != "town" ||
      !is_player_in_named_zone("boat_speak_zone")) {
    return false;
  }

  pending_biome_travel_id.clear();
  start_cutscene("boat_travel_dialogue",
                 {{CutsceneStepType::DIALOGUE_SCENE,
                   DialogueActor::NONE,
                   {},
                   0.f,
                   0.f,
                   4.f,
                   "",
                   "boat_travel_dialogue"},
                  {CutsceneStepType::END}});
  return true;
}

bool WorldSystem::is_player_in_blacksmith_shop_range() const {
  return level_manager.current_map_id() == "town" &&
         is_player_in_named_zone("blacksmith_interact_range");
}

bool WorldSystem::can_open_blacksmith_shop() const {
  return can_open_shop(ShopKind::BLACKSMITH);
}

bool WorldSystem::is_player_in_merchant_shop_range() const {
  return is_paused() || is_player_in_named_zone("merchant_interact_range");
}

bool WorldSystem::can_open_merchant_shop() const {
  return can_open_shop(ShopKind::MERCHANT);
}

bool WorldSystem::is_player_in_fruit_stand_shop_range() const {
  return level_manager.current_map_id() == "town" &&
         is_player_in_named_zone("fruit_stand_interact_range");
}

bool WorldSystem::can_open_fruit_stand_shop() const {
  return can_open_shop(ShopKind::FRUIT_STAND);
}

Entity WorldSystem::find_nearby_town_farm_animal(float radius) const {
  if (level_manager.current_map_id() != "town" ||
      !registry.motions.has(player_entity)) {
    return Entity::invalid();
  }

  const vec2 player_pos = registry.motions.get(player_entity).position;
  const float radius_sq = radius * radius;
  Entity nearest = Entity::invalid();
  float nearest_dist_sq = std::numeric_limits<float>::max();

  for (Entity entity : registry.ambientCritters.entities) {
    if (!registry.ambientCritters.has(entity) || !registry.motions.has(entity)) {
      continue;
    }

    const vec2 delta = registry.motions.get(entity).position - player_pos;
    const float dist_sq = glm::dot(delta, delta);
    if (dist_sq > radius_sq || dist_sq >= nearest_dist_sq) {
      continue;
    }

    nearest = entity;
    nearest_dist_sq = dist_sq;
  }

  return nearest;
}

bool WorldSystem::try_feed_nearby_town_farm_animal() {
  if (!registry.players.has(player_entity)) {
    return false;
  }

  Entity animal = find_nearby_town_farm_animal(TOWN_FARM_ANIMAL_FEED_RADIUS);
  if (!animal.is_valid()) {
    return false;
  }

  Player& player = registry.players.get(player_entity);
  if (player.apple_count <= 0 && player.carrot_count <= 0 &&
      player.corn_count <= 0 && player.strawberry_count <= 0) {
    return false;
  }

  float tame_chance = 0.25f;
  if (player.strawberry_count > 0) {
    player.strawberry_count--;
    tame_chance = 1.0f;
  } else if (player.corn_count > 0) {
    player.corn_count--;
    tame_chance = 0.75f;
  } else if (player.carrot_count > 0) {
    player.carrot_count--;
    tame_chance = 0.50f;
  } else {
    player.apple_count--;
    tame_chance = 0.25f;
  }

  bool tamed_success = false;
  if (registry.ambientCritters.has(animal)) {
    AmbientCritter& critter = registry.ambientCritters.get(animal);
    if (critter.tamed) {
      tamed_success = true;
    } else if (uniform_dist(rng) <= tame_chance) {
      critter.tamed = true;
      tamed_success = true;
      player.tamed_pet_count = std::max(0, player.tamed_pet_count) + 1;

      int next_slot = 0;
      for (Entity other : registry.ambientCritters.entities) {
        if (other == animal || !registry.ambientCritters.has(other)) {
          continue;
        }
        const AmbientCritter& other_critter = registry.ambientCritters.get(other);
        if (other_critter.tamed && other_critter.tamed_follow_slot >= next_slot) {
          next_slot = other_critter.tamed_follow_slot + 1;
        }
      }
      critter.tamed_follow_slot = next_slot;
    }
  }

  if (registry.motions.has(animal)) {
    particle_system.createTameAttemptParticles(
        registry.motions.get(animal).position + vec2{0.f, -8.f},
        tamed_success);
  }

  save_player_progression();
  update_hud_text();
  return true;
}

bool WorldSystem::can_open_shop(ShopKind kind) const {
  return game_state == GameState::PLAYING && !cutscene.active &&
         !boss_intro.active && !tutorial.intro_prelude.active &&
         !has_active_tutorial_hint_modal() && !exit_transition_active &&
         registry.players.has(player_entity) &&
         ((kind == ShopKind::BLACKSMITH && is_player_in_blacksmith_shop_range()) ||
          (kind == ShopKind::MERCHANT && is_player_in_merchant_shop_range()) ||
          (kind == ShopKind::FRUIT_STAND && is_player_in_fruit_stand_shop_range()));
}

void WorldSystem::sync_active_shop_state_from_player() const {
  if (!registry.players.has(player_entity)) {
    return;
  }

  Player& player = registry.players.get(player_entity);
  if (active_shop_state.kind == ShopKind::BLACKSMITH) {
    const ShopWeaponKind previous_target_kind =
        active_shop_state.blacksmith.enchant_target_kind;
    const int previous_target_index =
        active_shop_state.blacksmith.enchant_target_index;
    active_shop_state.blacksmith = BlacksmithShopState{};
    active_shop_state.blacksmith.enchant_target_kind = previous_target_kind;
    active_shop_state.blacksmith.enchant_target_index = previous_target_index;

    for (size_t i = 0; i < SHOP_SWORD_TYPES.size(); ++i) {
      active_shop_state.blacksmith.bought_swords[i] =
        find_owned_melee_weapon(player, SHOP_SWORD_TYPES[i]) != nullptr;
      for (size_t enchant_idx = 0; enchant_idx < SHOP_SWORD_ENCHANTMENTS.size();
           ++enchant_idx) {
        active_shop_state.blacksmith.sword_enchantments[i][enchant_idx] =
            owns_melee_weapon_enchantment(player, SHOP_SWORD_TYPES[i],
                                          SHOP_SWORD_ENCHANTMENTS[enchant_idx].type);
      }
    }

    for (size_t i = 0; i < SHOP_PROJECTILE_ENTRIES.size(); ++i) {
      const ProjectileWeaponType type = SHOP_PROJECTILE_ENTRIES[i].type;
      if (type == ProjectileWeaponType::BOOMERANG) {
        active_shop_state.blacksmith.bought_projectiles[i] =
            find_owned_projectile_weapon(player, ProjectileWeaponType::BOOMERANG) != nullptr;
        continue;
      }
      active_shop_state.blacksmith.bought_projectiles[i] =
          find_owned_projectile_weapon(player, type) != nullptr;
      for (size_t enchant_idx = 0;
           enchant_idx < SHOP_PROJECTILE_ENCHANTMENTS.size(); ++enchant_idx) {
        active_shop_state.blacksmith.projectile_enchantments[i][enchant_idx] =
            owns_projectile_weapon_enchantment(
                player, type, SHOP_PROJECTILE_ENCHANTMENTS[enchant_idx].type);
      }
    }

    for (size_t i = 0; i < SHOP_SHIELD_ENTRIES.size(); ++i) {
      active_shop_state.blacksmith.bought_shields[i] =
          find_owned_projectile_weapon(player, SHOP_SHIELD_ENTRIES[i].type) != nullptr;
    }
    return;
  }

  const auto& ring_items = shop_system.get_ring_items();
  const auto& necklace_items = shop_system.get_necklace_items();
  active_shop_state.bought_rings.fill(false);
  active_shop_state.equipped_rings.fill(false);
  active_shop_state.bought_necklaces.fill(false);
  active_shop_state.equipped_necklaces.fill(false);

  for (size_t i = 0; i < ring_items.size(); ++i) {
    active_shop_state.bought_rings[i] =
        shop_system.owns_item(player_entity, ring_items[i].type);
    active_shop_state.equipped_rings[i] =
        shop_system.is_equipped(player_entity, ring_items[i].type);
  }

  for (size_t i = 0; i < necklace_items.size(); ++i) {
    active_shop_state.bought_necklaces[i] =
        shop_system.owns_item(player_entity, necklace_items[i].type);
    active_shop_state.equipped_necklaces[i] =
        shop_system.is_equipped(player_entity, necklace_items[i].type);
  }
}

void WorldSystem::open_shop(ShopKind kind) {
  if (!can_open_shop(kind)) {
    return;
  }

  active_shop_state.open = true;
  active_shop_state.kind = kind;
  active_shop_state.active_tab = shop_system.default_tab(kind);
  active_shop_state.accessory_swap_mode = false;
  active_shop_state.blacksmith.enchant_target_kind = ShopWeaponKind::SWORD;
  active_shop_state.blacksmith.enchant_target_index = 0;
  sync_active_shop_state_from_player();
  pauseGameplay();
  update_hud_text();
}

void WorldSystem::close_active_shop() {
  if (!active_shop_state.open) {
    return;
  }
  const bool was_blacksmith_shop = active_shop_state.kind == ShopKind::BLACKSMITH;
  active_shop_state.open = false;
  active_shop_state.kind = ShopKind::NONE;
  if (game_state == GameState::PAUSED) {
    resumeGameplay();
  }
  const bool should_show_bow_hint =
      registry.players.has(player_entity) &&
      was_blacksmith_shop &&
      !registry.players.get(player_entity).bow_charge_hint_seen &&
      registry.players.get(player_entity).bow_unlocked;
  if (open_bow_hint_after_shop_close || should_show_bow_hint) {
    open_bow_hint_after_shop_close = false;
    if (registry.players.has(player_entity)) {
      registry.players.get(player_entity).bow_charge_hint_seen = true;
      save_player_progression();
    }
    tutorial.context_hint_title = "Bow";
    tutorial.context_hint_text =
        "Hold Right Click to charge your bow. The longer you charge, "
        "the more damage your shot does.";
    tutorial.context_hint_ms = 0.f;
    tutorial.context_hint_modal = true;
  }
  update_hud_text();
}

bool WorldSystem::handle_active_shop_click(vec2 screen_point) {
  if (!active_shop_state.open || !registry.players.has(player_entity)) {
    return false;
  }

  Player& player = registry.players.get(player_entity);

  if (shop_close_hitbox.active &&
      point_in_rect(screen_point, shop_close_hitbox.position,
                    shop_close_hitbox.size, {4.f, 4.f})) {
    close_active_shop();
    return true;
  }

  const auto& tabs = shop_system.get_tabs(active_shop_state.kind);
  for (size_t i = 0; i < tabs.size(); ++i) {
    if (shop_tab_hitboxes[i].active &&
        point_in_rect(screen_point, shop_tab_hitboxes[i].position,
                      shop_tab_hitboxes[i].size, {2.f, 2.f})) {
      active_shop_state.active_tab = tabs[i].type;
      update_hud_text();
      return true;
    }
  }

  if (active_shop_state.kind == ShopKind::BLACKSMITH) {
    for (const ShopButtonHitbox& hitbox : shop_secondary_action_hitboxes) {
      if (!point_in_rect(screen_point, hitbox.position, hitbox.size, {2.f, 2.f})) {
        continue;
      }
      const bool weapon_owned = hitbox.item_index >= 100
          ? active_shop_state.blacksmith.bought_projectiles[hitbox.item_index - 100]
          : active_shop_state.blacksmith.bought_swords[hitbox.item_index];
      if (!weapon_owned) {
        return true;
      }
      active_shop_state.active_tab = ShopTabType::ENCHANTMENTS;
      if (hitbox.item_index >= 100) {
        active_shop_state.blacksmith.enchant_target_kind = ShopWeaponKind::PROJECTILE;
        active_shop_state.blacksmith.enchant_target_index = hitbox.item_index - 100;
      } else {
        active_shop_state.blacksmith.enchant_target_kind = ShopWeaponKind::SWORD;
        active_shop_state.blacksmith.enchant_target_index = hitbox.item_index;
      }
      update_hud_text();
      return true;
    }

    for (const ShopButtonHitbox& hitbox : shop_primary_action_hitboxes) {
      if (!hitbox.active ||
          !point_in_rect(screen_point, hitbox.position, hitbox.size, {2.f, 2.f})) {
        continue;
      }

      if (active_shop_state.active_tab == ShopTabType::SWORDS) {
        if (hitbox.item_index < 0 || hitbox.item_index >= (int)SHOP_SWORD_TYPES.size()) {
          return true;
        }
        const MeleeWeaponType type = SHOP_SWORD_TYPES[hitbox.item_index];
        const MeleeWeaponStats stats = get_melee_weapon_stats(type);
        const bool newly_purchased =
            !active_shop_state.blacksmith.bought_swords[hitbox.item_index];
        if (newly_purchased) {
          if (player.gold < stats.gold_cost) {
            return true;
          }
          player.gold -= stats.gold_cost;
          upsert_owned_melee_weapon(player, type, WeaponEnchantmentType::NONE);
          refresh_weapon_unlock_flags(player);
        }
        equip_owned_melee_weapon(player, type);
        apply_melee_weapon_to_player(type);
        save_player_progression();
        sync_active_shop_state_from_player();
        if (newly_purchased) {
          active_shop_state.active_tab = ShopTabType::ENCHANTMENTS;
          active_shop_state.blacksmith.enchant_target_kind =
              ShopWeaponKind::SWORD;
          active_shop_state.blacksmith.enchant_target_index = hitbox.item_index;
        }
        update_hud_text();
        return true;
      }

      if (active_shop_state.active_tab == ShopTabType::BOOMERANGS ||
          active_shop_state.active_tab == ShopTabType::BOWS) {
        if (hitbox.item_index < 0 ||
            hitbox.item_index >= (int)SHOP_PROJECTILE_ENTRIES.size()) {
          return true;
        }
        const ShopProjectileEntry& entry = SHOP_PROJECTILE_ENTRIES[hitbox.item_index];
        const bool newly_purchased =
            !active_shop_state.blacksmith.bought_projectiles[hitbox.item_index];
        const bool show_bow_charge_hint =
            newly_purchased && is_bow_weapon_type(entry.type) &&
            !player.bow_charge_hint_seen;
        if (newly_purchased) {
          if (player.gold < entry.cost) {
            return true;
          }
          player.gold -= entry.cost;
          upsert_owned_projectile_weapon(player, entry.type,
                                         WeaponEnchantmentType::NONE);
          refresh_weapon_unlock_flags(player);
        }
        equip_owned_projectile_weapon(player, entry.type);
        if (show_bow_charge_hint) {
          open_bow_hint_after_shop_close = true;
        }
        save_player_progression();
        sync_active_shop_state_from_player();
        if (newly_purchased && entry.type != ProjectileWeaponType::BOOMERANG) {
          active_shop_state.active_tab = ShopTabType::ENCHANTMENTS;
          active_shop_state.blacksmith.enchant_target_kind =
              ShopWeaponKind::PROJECTILE;
          active_shop_state.blacksmith.enchant_target_index = hitbox.item_index;
        }
        update_hud_text();
        return true;
      }

      if (active_shop_state.active_tab == ShopTabType::SHIELDS) {
        if (hitbox.item_index < 0 ||
            hitbox.item_index >= (int)SHOP_SHIELD_ENTRIES.size()) {
          return true;
        }
        const ShopProjectileEntry& entry = SHOP_SHIELD_ENTRIES[hitbox.item_index];
        const bool newly_purchased =
            !active_shop_state.blacksmith.bought_shields[hitbox.item_index];
        if (newly_purchased) {
          if (entry.cost > 0 && player.gold < entry.cost) {
            return true;
          }
          player.gold -= entry.cost;
          upsert_owned_projectile_weapon(player, entry.type,
                                         WeaponEnchantmentType::NONE);
          refresh_weapon_unlock_flags(player);
        }
        equip_owned_projectile_weapon(player, entry.type);
        save_player_progression();
        sync_active_shop_state_from_player();
        update_hud_text();
        return true;
      }
    }

    for (const ShopButtonHitbox& hitbox : shop_tertiary_action_hitboxes) {
      if (!hitbox.active ||
          !point_in_rect(screen_point, hitbox.position, hitbox.size, {2.f, 2.f})) {
        continue;
      }
      if (active_shop_state.blacksmith.enchant_target_kind == ShopWeaponKind::SWORD) {
        if (active_shop_state.blacksmith.enchant_target_index >= 0 &&
            active_shop_state.blacksmith.enchant_target_index <
                (int)active_shop_state.blacksmith.sword_enchantments.size() &&
            hitbox.item_index >= 0 &&
            hitbox.item_index < (int)SHOP_SWORD_ENCHANTMENTS.size()) {
          if (!active_shop_state.blacksmith
                   .sword_enchantments[active_shop_state.blacksmith.enchant_target_index]
                                     [hitbox.item_index] &&
              player.gold >= SHOP_SWORD_ENCHANTMENTS[hitbox.item_index].cost) {
            player.gold -= SHOP_SWORD_ENCHANTMENTS[hitbox.item_index].cost;
            const MeleeWeaponType type =
                SHOP_SWORD_TYPES[active_shop_state.blacksmith.enchant_target_index];
            upsert_owned_melee_weapon(
                player, type, SHOP_SWORD_ENCHANTMENTS[hitbox.item_index].type);
            if (player.melee == type) {
              player.melee_enchantment =
                  SHOP_SWORD_ENCHANTMENTS[hitbox.item_index].type;
              if (registry.weapons.has(player_entity)) {
                registry.weapons.get(player_entity).enchantment =
                    player.melee_enchantment;
              }
            }
            save_player_progression();
            sync_active_shop_state_from_player();
          }
        }
        update_hud_text();
        return true;
      }
      if (active_shop_state.blacksmith.enchant_target_kind ==
          ShopWeaponKind::PROJECTILE) {
        if (active_shop_state.blacksmith.enchant_target_index >= 0 &&
            active_shop_state.blacksmith.enchant_target_index <
                (int)active_shop_state.blacksmith.projectile_enchantments.size() &&
            hitbox.item_index >= 0 &&
            hitbox.item_index < (int)SHOP_PROJECTILE_ENCHANTMENTS.size()) {
          const bool is_boomerang_target =
              active_shop_state.blacksmith.enchant_target_index == 0;
          const ShopEnchantmentEntry& entry =
              SHOP_PROJECTILE_ENCHANTMENTS[hitbox.item_index];
          if (!entry.boomerang_only || is_boomerang_target) {
            if (!active_shop_state.blacksmith
                     .projectile_enchantments[active_shop_state.blacksmith.enchant_target_index]
                                             [hitbox.item_index] &&
                player.gold >= entry.cost) {
              player.gold -= entry.cost;
              const ProjectileWeaponType type =
                  SHOP_PROJECTILE_ENTRIES[active_shop_state.blacksmith.enchant_target_index]
                      .type;
              upsert_owned_projectile_weapon(player, type, entry.type);
              if (player.projectile == type) {
                player.projectile_enchantment = entry.type;
              }
              save_player_progression();
              sync_active_shop_state_from_player();
            }
          }
        }
        update_hud_text();
        return true;
      }
    }

    return false;
  }

  // In swap mode, primary hitboxes are the "Replace" buttons for equipped accessories
  if (active_shop_state.accessory_swap_mode) {
    for (const ShopButtonHitbox& hitbox : shop_primary_action_hitboxes) {
      if (!hitbox.active ||
          !point_in_rect(screen_point, hitbox.position, hitbox.size, {2.f, 2.f})) {
        continue;
      }
      // hitbox.item_index encodes which equipped slot (index into player.rings) to replace
      Player& player = registry.players.get(player_entity);
      const int slot = hitbox.item_index;
      if (slot >= 0 && slot < (int)player.rings.size()) {
        const ShopItemType to_unequip = player.rings[slot];
        const std::vector<ShopItem>* pending_list =
            active_shop_state.pending_swap_tab == ShopTabType::RINGS
                ? &shop_system.get_ring_items()
                : &shop_system.get_necklace_items();
        const int pidx = active_shop_state.pending_swap_item_idx;
        if (pidx >= 0 && pidx < (int)pending_list->size()) {
          const ShopItemType to_equip = (*pending_list)[pidx].type;
          shop_system.unequip_accessory(player_entity, to_unequip);
          shop_system.equip_accessory(player_entity, to_equip);
        }
      }
      active_shop_state.accessory_swap_mode = false;
      active_shop_state.pending_swap_item_idx = -1;
      sync_active_shop_state_from_player();
      save_player_progression();
      update_hud_text();
      return true;
    }
    // Anything else cancels swap mode
    active_shop_state.accessory_swap_mode = false;
    active_shop_state.pending_swap_item_idx = -1;
    update_hud_text();
    return true;
  }

  for (const ShopButtonHitbox& hitbox : shop_primary_action_hitboxes) {
    if (!hitbox.active ||
        !point_in_rect(screen_point, hitbox.position, hitbox.size, {2.f, 2.f})) {
      continue;
    }
    const int idx = hitbox.item_index;
    const std::vector<ShopItem>* active_items = nullptr;
    if (active_shop_state.active_tab == ShopTabType::SCROLLS) {
      active_items = &shop_system.get_scroll_items();
    } else if (active_shop_state.active_tab == ShopTabType::PRODUCE) {
      active_items = &shop_system.get_fruit_items();
    } else if (active_shop_state.active_tab == ShopTabType::RINGS) {
      active_items = &shop_system.get_ring_items();
    } else if (active_shop_state.active_tab == ShopTabType::NECKLACES) {
      active_items = &shop_system.get_necklace_items();
    }

    if (active_items == nullptr || idx < 0 || idx >= (int)active_items->size()) {
      return true;
    }

    const ShopItemType item_type = (*active_items)[idx].type;

    if (active_shop_state.active_tab == ShopTabType::SCROLLS ||
        active_shop_state.active_tab == ShopTabType::PRODUCE) {
      if (shop_system.buy_item(player_entity, item_type)) {
        sync_active_shop_state_from_player();
        save_player_progression();
        update_hud_text();
      }
    } else {
      // Accessories: buy if not owned, equip if owned, swap if full
      if (!shop_system.owns_item(player_entity, item_type)) {
        if (shop_system.buy_item(player_entity, item_type)) {
          if (shop_system.equipped_accessory_count(player_entity) < 4) {
            shop_system.equip_accessory(player_entity, item_type);
          }
          sync_active_shop_state_from_player();
          save_player_progression();
          update_hud_text();
        }
      } else if (!shop_system.is_equipped(player_entity, item_type)) {
        if (shop_system.equipped_accessory_count(player_entity) < 4) {
          shop_system.equip_accessory(player_entity, item_type);
          sync_active_shop_state_from_player();
          save_player_progression();
          update_hud_text();
        } else {
          active_shop_state.accessory_swap_mode = true;
          active_shop_state.pending_swap_item_idx = idx;
          active_shop_state.pending_swap_tab = active_shop_state.active_tab;
          update_hud_text();
        }
      }
    }
    return true;
  }

  return false;
}


std::vector<WorldSystem::CutsceneStep>
WorldSystem::build_house_intro_cutscene_steps() const {
  const auto spawn_position = [&](const std::string& name, vec2 fallback) {
    const SpawnPoint* spawn = find_spawn_point(name);
    return spawn != nullptr ? spawn->position : fallback;
  };

  const vec2 player_door_target =
      spawn_position("player_move_1", {127.f, 139.5f});
  const vec2 player_step_back_target =
      spawn_position("house_intro_player_step_back", {128.f, 168.f});
  const vec2 girl_inside_target =
      spawn_position("house_intro_girl_inside", {128.f, 112.f});
  const vec2 girl_exit_target =
      spawn_position("house_intro_girl_exit", {128.f, 136.f});
  const vec2 girl_step_out_target =
      girl_inside_target + (girl_exit_target - girl_inside_target) * 0.45f;
  const vec2 girl_return_target =
      girl_exit_target + (girl_inside_target - girl_exit_target) * 0.5f;

  return {
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::POSITION, player_door_target, {0.f, 0.f}}},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "house_intro_player_prelude"},
      {CutsceneStepType::MOVE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::POSITION, player_door_target, {0.f, 0.f}},
       0.f,
       42.f,
       4.f},
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::POSITION, girl_inside_target, {0.f, 0.f}}},
      {CutsceneStepType::WAIT, DialogueActor::NONE, {}, 360.f},
      {CutsceneStepType::PLAY_SOUND,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "knock"},
      {CutsceneStepType::WAIT, DialogueActor::NONE, {}, 1150.f},
      {CutsceneStepType::PATCH_TILES,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "",
       {{"object_house", 7, 6, 1504}, {"object_house", 8, 6, 1505},
        {"object_house", 7, 7, 1521}, {"object_house", 8, 7, 1522}}},
      {CutsceneStepType::SPAWN_ACTOR,
       DialogueActor::GIRL,
       {CutsceneTargetType::POSITION, girl_inside_target, {0.f, 0.f}}},
      {CutsceneStepType::MOVE_ACTOR,
       DialogueActor::GIRL,
       {CutsceneTargetType::POSITION, girl_step_out_target, {0.f, 0.f}},
       0.f,
       38.f,
       4.f},
      {CutsceneStepType::MOVE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::POSITION, player_step_back_target, {0.f, 0.f}},
       0.f,
       36.f,
       4.f},
      {CutsceneStepType::MOVE_ACTOR,
       DialogueActor::GIRL,
       {CutsceneTargetType::POSITION, girl_exit_target, {0.f, 0.f}},
       0.f,
       38.f,
       4.f},
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::GIRL, {0.f, 0.f}, {0.f, 0.f}}},
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::GIRL,
       {CutsceneTargetType::PLAYER, {0.f, 0.f}, {0.f, 0.f}}},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "house_intro_dialogue"},
      {CutsceneStepType::MOVE_ACTOR,
       DialogueActor::GIRL,
       {CutsceneTargetType::POSITION, girl_return_target, {0.f, 0.f}},
       0.f,
       42.f,
       4.f},
      {CutsceneStepType::DESPAWN_ACTOR, DialogueActor::GIRL},
      {CutsceneStepType::PATCH_TILES,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "",
       {{"object_house", 7, 6, 1402}, {"object_house", 8, 6, 1403},
        {"object_house", 7, 7, 1419}, {"object_house", 8, 7, 1420}}},
      {CutsceneStepType::PLAY_SOUND,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "doorslamshut"},
      {CutsceneStepType::WAIT, DialogueActor::NONE, {}, 320.f},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "house_intro_after_slam"},
      {CutsceneStepType::END},
  };
}

std::vector<WorldSystem::CutsceneStep>
WorldSystem::build_final_house_intro_cutscene_steps() const {
  const auto spawn_position = [&](const std::string& name, vec2 fallback) {
    const SpawnPoint* spawn = find_spawn_point(name);
    return spawn != nullptr ? spawn->position : fallback;
  };

  const vec2 player_door_target =
      spawn_position("player_move_1", {127.f, 139.5f});
  const vec2 player_step_back_target =
      spawn_position("house_intro_player_step_back", {128.f, 168.f});
  const vec2 boy_inside_target =
      spawn_position("house_intro_girl_inside", {128.f, 112.f});
  const vec2 boy_exit_target =
      spawn_position("house_intro_girl_exit", {128.f, 136.f});
  const vec2 boy_step_out_target =
      boy_inside_target + (boy_exit_target - boy_inside_target) * 0.45f;

  return {
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::POSITION, player_door_target, {0.f, 0.f}}},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "final_house_player_prelude"},
      {CutsceneStepType::MOVE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::POSITION, player_door_target, {0.f, 0.f}},
       0.f,
       42.f,
       4.f},
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::POSITION, boy_inside_target, {0.f, 0.f}}},
      {CutsceneStepType::WAIT, DialogueActor::NONE, {}, 360.f},
      {CutsceneStepType::PLAY_SOUND,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "knock"},
      {CutsceneStepType::WAIT, DialogueActor::NONE, {}, 920.f},
      {CutsceneStepType::PATCH_TILES,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "",
       {{"object_house", 7, 6, 1504}, {"object_house", 8, 6, 1505},
        {"object_house", 7, 7, 1521}, {"object_house", 8, 7, 1522}}},
      {CutsceneStepType::SPAWN_ACTOR,
       DialogueActor::OTHER_BOY,
       {CutsceneTargetType::POSITION, boy_inside_target, {0.f, 0.f}}},
      {CutsceneStepType::MOVE_ACTOR,
       DialogueActor::OTHER_BOY,
       {CutsceneTargetType::POSITION, boy_step_out_target, {0.f, 0.f}},
       0.f,
       40.f,
       4.f},
      {CutsceneStepType::MOVE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::POSITION, player_step_back_target, {0.f, 0.f}},
       0.f,
       36.f,
       4.f},
      {CutsceneStepType::MOVE_ACTOR,
       DialogueActor::OTHER_BOY,
       {CutsceneTargetType::POSITION, boy_exit_target, {0.f, 0.f}},
       0.f,
       40.f,
       4.f},
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::OTHER_BOY, {0.f, 0.f}, {0.f, 0.f}}},
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::OTHER_BOY,
       {CutsceneTargetType::PLAYER, {0.f, 0.f}, {0.f, 0.f}}},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       FINAL_HOUSE_CHOICE_SCENE_ID},
      {CutsceneStepType::END},
  };
}

std::vector<WorldSystem::CutsceneStep>
WorldSystem::build_final_house_kill_cutscene_steps() const {
  vec2 impact_target = registry.motions.has(player_entity)
                           ? registry.motions.get(player_entity).position
                           : vec2{128.f, 160.f};
  vec2 head_target = {144.f, 114.f};
  if (tutorial.other_boy_entity.is_valid() &&
      registry.motions.has(tutorial.other_boy_entity)) {
    const vec2 boy_pos = registry.motions.get(tutorial.other_boy_entity).position;
    impact_target = boy_pos + vec2{-4.f, 8.f};
    head_target = boy_pos + vec2{16.f, -34.f};
  }

  return {
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::OTHER_BOY, {0.f, 0.f}, {0.f, 0.f}}},
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::OTHER_BOY,
       {CutsceneTargetType::PLAYER, {0.f, 0.f}, {0.f, 0.f}}},
      {CutsceneStepType::MOVE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::POSITION, impact_target, {0.f, 0.f}},
       0.f,
       52.f,
       4.f},
      {CutsceneStepType::FINAL_KILL_IMPACT},
      {CutsceneStepType::MOVE_ACTOR,
       DialogueActor::OTHER_BOY_HEAD,
       {CutsceneTargetType::POSITION, head_target, {0.f, 0.f}},
       0.f,
       58.f,
       2.f},
      {CutsceneStepType::WAIT, DialogueActor::NONE, {}, 620.f},
      {CutsceneStepType::END},
  };
}

std::vector<WorldSystem::CutsceneStep>
WorldSystem::build_final_house_leave_cutscene_steps() const {
  vec2 leave_target = registry.motions.has(player_entity)
                          ? registry.motions.get(player_entity).position +
                                vec2{0.f, 110.f}
                          : vec2{128.f, 252.f};

  return {
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::POSITION, leave_target, {0.f, 0.f}}},
      {CutsceneStepType::WAIT, DialogueActor::NONE, {}, 220.f},
      {CutsceneStepType::MOVE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::POSITION, leave_target, {0.f, 0.f}},
       0.f,
       44.f,
       4.f},
      {CutsceneStepType::END},
  };
}

bool WorldSystem::begin_tutorial_intro_prelude() {
  const SpawnPoint* current = find_spawn_point("blacksmith_spawn_entrance");
  if (current == nullptr) {
    return false;
  }

  TutorialIntroPreludeState prelude;
  prelude.active = true;
  prelude.actor = DialogueActor::BLACKSMITH;
  prelude.alert_remaining_ms = 650.f;

  for (int depth = 0; depth < 16; ++depth) {
    const std::string next_name = current->string_property("next");
    if (next_name.empty()) {
      break;
    }

    if (has_suffix(next_name, "_cutscene")) {
      const SpawnPoint* cutscene_spawn = find_spawn_point(next_name);
      if (cutscene_spawn == nullptr) {
        return false;
      }
      const size_t suffix_pos = next_name.find('_');
      prelude.cutscene_prefix =
          suffix_pos == std::string::npos ? next_name
                                          : next_name.substr(0, suffix_pos);
      tutorial.intro_prelude = std::move(prelude);
      return !tutorial.intro_prelude.cutscene_prefix.empty();
    }

    const SpawnPoint* next_spawn = find_spawn_point(next_name);
    if (next_spawn == nullptr) {
      return false;
    }

    prelude.moves.push_back(
        {next_spawn->position, current->string_property("dir")});
    current = next_spawn;
  }

  return false;
}

bool WorldSystem::begin_house_intro_prelude() {
  const SpawnPoint* current = find_spawn_point("player_spawn_entrance");
  if (current == nullptr) {
    return false;
  }

  TutorialIntroPreludeState prelude;
  prelude.active = true;
  prelude.actor = DialogueActor::PLAYER;
  prelude.alert_remaining_ms = 0.f;

  for (int depth = 0; depth < 16; ++depth) {
    const std::string next_name = current->string_property("next");
    if (next_name.empty()) {
      break;
    }

    if (has_suffix(next_name, "_cutscene")) {
      prelude.cutscene_prefix = "house_intro";
      tutorial.intro_prelude = std::move(prelude);
      return true;
    }

    const SpawnPoint* next_spawn = find_spawn_point(next_name);
    if (next_spawn == nullptr) {
      return false;
    }

    prelude.moves.push_back(
        {next_spawn->position, current->string_property("dir")});
    current = next_spawn;
  }

  return false;
}

std::vector<WorldSystem::CutsceneStep>
WorldSystem::build_tutorial_intro_cutscene_steps() const {
  return {
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::BLACKSMITH, {0.f, 0.f}, {0.f, 0.f}}},
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::BLACKSMITH,
       {CutsceneTargetType::PLAYER, {0.f, 0.f}, {0.f, 0.f}}},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "tutorial_blacksmith_intro_dialogue"},
      {CutsceneStepType::END},
  };
}

std::vector<WorldSystem::CutsceneStep>
WorldSystem::build_tutorial_map1_intro_steps(vec2 boar_focus) const {
  return {
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::BLACKSMITH,
       {CutsceneTargetType::PLAYER, {0.f, 0.f}, {0.f, 0.f}}},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "tutorial_map1_boar_warning_dialogue"},
      {CutsceneStepType::CAMERA_PAN,
       DialogueActor::NONE,
       {CutsceneTargetType::POSITION, boar_focus, {0.f, 0.f}},
       950.f},
      {CutsceneStepType::WAIT, DialogueActor::NONE, {}, 900.f},
      {CutsceneStepType::CAMERA_PAN,
       DialogueActor::NONE,
       {CutsceneTargetType::PLAYER, {0.f, 0.f}, {0.f, 0.f}},
       1100.f},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "tutorial_map1_boar_sendoff_dialogue"},
      {CutsceneStepType::END},
  };
}

std::vector<WorldSystem::CutsceneStep>
WorldSystem::build_tutorial_map2_intro_steps() const {
  return {
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::BLACKSMITH,
       {CutsceneTargetType::PLAYER, {0.f, 0.f}, {0.f, 0.f}}},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "tutorial_map2_shield_intro_dialogue"},
      {CutsceneStepType::END},
  };
}

std::vector<WorldSystem::CutsceneStep>
WorldSystem::build_tutorial_map3_intro_steps() const {
  return {
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::BLACKSMITH,
       {CutsceneTargetType::PLAYER, {0.f, 0.f}, {0.f, 0.f}}},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "tutorial_map3_boomerang_intro_dialogue"},
      {CutsceneStepType::END},
  };
}

std::vector<WorldSystem::CutsceneStep>
WorldSystem::build_tutorial_boss_return_cutscene_steps() const {
  vec2 dock_focus = registry.motions.has(player_entity)
                        ? registry.motions.get(player_entity).position
                        : vec2{0.f, 0.f};
  vec2 merchant_focus = dock_focus;
  if (tutorial.boatman_anchor_entity.is_valid() &&
      registry.motions.has(tutorial.boatman_anchor_entity)) {
    dock_focus = registry.motions.get(tutorial.boatman_anchor_entity).position +
                 vec2{0.f, -10.f};
  }
  if (tutorial.merchant_entity.is_valid() &&
      registry.motions.has(tutorial.merchant_entity)) {
    merchant_focus = registry.motions.get(tutorial.merchant_entity).position +
                     vec2{0.f, -16.f};
  }

  return {
      {CutsceneStepType::WAIT, DialogueActor::NONE, {}, 260.f},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "tutorial_boss_return_reward_dialogue"},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "tutorial_boss_return_forest_dialogue"},
      {CutsceneStepType::CAMERA_PAN,
       DialogueActor::NONE,
       {CutsceneTargetType::POSITION, dock_focus, {0.f, 0.f}},
       1200.f},
      {CutsceneStepType::WAIT, DialogueActor::NONE, {}, 850.f},
      {CutsceneStepType::CAMERA_PAN,
       DialogueActor::NONE,
       {CutsceneTargetType::PLAYER_BLACKSMITH_MIDPOINT, {0.f, 0.f}, {0.f, 0.f}},
       1200.f},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "tutorial_boss_return_shop_dialogue"},
      {CutsceneStepType::CAMERA_PAN,
       DialogueActor::NONE,
       {CutsceneTargetType::POSITION, merchant_focus, {0.f, 0.f}},
       1200.f},
      {CutsceneStepType::WAIT, DialogueActor::NONE, {}, 850.f},
      {CutsceneStepType::CAMERA_PAN,
       DialogueActor::NONE,
       {CutsceneTargetType::PLAYER_BLACKSMITH_MIDPOINT, {0.f, 0.f}, {0.f, 0.f}},
       1200.f},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       "tutorial_boss_return_enchant_dialogue"},
      {CutsceneStepType::END},
  };
}

std::vector<WorldSystem::CutsceneStep>
WorldSystem::build_followup_boss_return_cutscene_steps(
    const std::string& pointer_scene_id) const {
  vec2 dock_focus = registry.motions.has(player_entity)
                        ? registry.motions.get(player_entity).position
                        : vec2{0.f, 0.f};
  if (tutorial.boatman_anchor_entity.is_valid() &&
      registry.motions.has(tutorial.boatman_anchor_entity)) {
    dock_focus = registry.motions.get(tutorial.boatman_anchor_entity).position +
                 vec2{0.f, -10.f};
  }

  return {
      {CutsceneStepType::WAIT, DialogueActor::NONE, {}, 220.f},
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::PLAYER,
       {CutsceneTargetType::BLACKSMITH, {0.f, 0.f}, {0.f, 0.f}}},
      {CutsceneStepType::FACE_ACTOR,
       DialogueActor::BLACKSMITH,
       {CutsceneTargetType::PLAYER, {0.f, 0.f}, {0.f, 0.f}}},
      {CutsceneStepType::DIALOGUE_SCENE,
       DialogueActor::NONE,
       {},
       0.f,
       0.f,
       4.f,
       "",
       pointer_scene_id},
      {CutsceneStepType::CAMERA_PAN,
       DialogueActor::NONE,
       {CutsceneTargetType::POSITION, dock_focus, {0.f, 0.f}},
       1200.f},
      {CutsceneStepType::WAIT, DialogueActor::NONE, {}, 850.f},
      {CutsceneStepType::CAMERA_PAN,
       DialogueActor::NONE,
       {CutsceneTargetType::PLAYER_BLACKSMITH_MIDPOINT, {0.f, 0.f}, {0.f, 0.f}},
       1200.f},
      {CutsceneStepType::END},
  };
}

void WorldSystem::begin_tutorial_blacksmith_lesson() {
  tutorial.lesson = TutorialLessonState{};
  tutorial.lesson.stage = TutorialLessonStage::WAIT_SWING;
  tutorial.lesson.speech_text = "Try giving it a few swings.";
  tutorial.lesson.hint_delay_ms = 700.f;
  tutorial.lesson.input_unlock_ms = 0.f;
  tutorial.has_swung_sword = false;
  tutorial.has_rolled = false;
}

void WorldSystem::update_tutorial_blacksmith_lesson(float elapsed_ms) {
  if (!level_manager.current_biome().is_tutorial ||
      tutorial.lesson.stage == TutorialLessonStage::INACTIVE ||
      cutscene.active || tutorial.intro_prelude.active) {
    return;
  }

  if (tutorial.lesson.input_unlock_ms > 0.f) {
    tutorial.lesson.input_unlock_ms =
        std::max(0.f, tutorial.lesson.input_unlock_ms - elapsed_ms);
  }
  if (tutorial.lesson.hint_delay_ms > 0.f) {
    tutorial.lesson.hint_delay_ms =
        std::max(0.f, tutorial.lesson.hint_delay_ms - elapsed_ms);
  }

  if (!tutorial.lesson.hint_text.empty() || tutorial.lesson.hint_acknowledged) {
    tutorial.lesson.stage_elapsed_ms += elapsed_ms;
  }

  switch (tutorial.lesson.stage) {
  case TutorialLessonStage::WAIT_SWING:
    if (!tutorial.lesson.hint_acknowledged && tutorial.lesson.hint_text.empty() &&
        tutorial.lesson.hint_delay_ms <= 0.f) {
      tutorial.lesson.hint_text = "Aim and click with the mouse to swing.";
      tutorial.lesson.stage_elapsed_ms = 0.f;
      tutorial.lesson.input_unlock_ms = TUTORIAL_LESSON_INPUT_UNLOCK_MS;
    }
    if (tutorial.lesson.input_unlock_ms <= 0.f &&
        tutorial.lesson.swing_count >= TUTORIAL_SWING_TARGET_COUNT &&
        tutorial.lesson.stage_elapsed_ms >= TUTORIAL_SWING_LESSON_MIN_MS) {
      tutorial.lesson.stage = TutorialLessonStage::SWING_PRAISE;
      tutorial.lesson.stage_timer_ms = 1700.f;
      tutorial.lesson.stage_elapsed_ms = 0.f;
      tutorial.lesson.hint_text.clear();
      tutorial.lesson.hint_acknowledged = false;
      tutorial.lesson.speech_text =
          "Yeah, thats pretty good to me.";
      tutorial.lesson.input_unlock_ms = TUTORIAL_LESSON_INPUT_UNLOCK_MS;
    }
    break;
  case TutorialLessonStage::SWING_PRAISE:
    tutorial.lesson.stage_timer_ms =
        std::max(0.f, tutorial.lesson.stage_timer_ms - elapsed_ms);
    if (tutorial.lesson.stage_timer_ms <= 0.f &&
        tutorial.lesson.input_unlock_ms <= 0.f) {
      tutorial.lesson.stage = TutorialLessonStage::WAIT_ROLL;
      tutorial.lesson.hint_text.clear();
      tutorial.lesson.speech_text =
          "The boars will try to charge at you. Try rolling with the sword to avoid them.";
      tutorial.lesson.stage_elapsed_ms = 0.f;
      tutorial.lesson.hint_delay_ms = 900.f;
      tutorial.lesson.input_unlock_ms = 0.f;
      tutorial.lesson.hint_acknowledged = false;
      tutorial.lesson.roll_count = 0;
      tutorial.has_rolled = false;
    }
    break;
  case TutorialLessonStage::WAIT_ROLL:
    if (!tutorial.lesson.hint_acknowledged && tutorial.lesson.hint_text.empty() &&
        tutorial.lesson.hint_delay_ms <= 0.f) {
      tutorial.lesson.hint_text = "Hold a direction and press Space to roll.";
      tutorial.lesson.stage_elapsed_ms = 0.f;
      tutorial.lesson.input_unlock_ms = TUTORIAL_LESSON_INPUT_UNLOCK_MS;
    }
    if (tutorial.lesson.input_unlock_ms <= 0.f &&
        tutorial.lesson.roll_count >= TUTORIAL_ROLL_TARGET_COUNT &&
        tutorial.lesson.stage_elapsed_ms >= TUTORIAL_ROLL_LESSON_MIN_MS) {
      tutorial.lesson.stage = TutorialLessonStage::ROLL_PRAISE;
      tutorial.lesson.stage_timer_ms = 1800.f;
      tutorial.lesson.stage_elapsed_ms = 0.f;
      tutorial.lesson.hint_text.clear();
      tutorial.lesson.hint_acknowledged = false;
      tutorial.lesson.speech_text =
          "Nice, that's actually a great roll. You're a natural kid.";
      tutorial.lesson.input_unlock_ms = TUTORIAL_LESSON_INPUT_UNLOCK_MS;
    }
    break;
  case TutorialLessonStage::ROLL_PRAISE:
    tutorial.lesson.stage_timer_ms =
        std::max(0.f, tutorial.lesson.stage_timer_ms - elapsed_ms);
    if (tutorial.lesson.stage_timer_ms <= 0.f &&
        tutorial.lesson.input_unlock_ms <= 0.f) {
      tutorial.lesson.stage = TutorialLessonStage::COMPLETE;
      tutorial.lesson.exit_unlocked = true;
      tutorial.lesson.escort_active = true;
      tutorial.lesson.stage_timer_ms = 2600.f;
      tutorial.lesson.stage_elapsed_ms = 0.f;
      tutorial.lesson.speech_text =
          "That's enough. Head for the pass. I'll stay behind you, so keep the boars off me.";
      tutorial.lesson.input_unlock_ms = TUTORIAL_LESSON_INPUT_UNLOCK_MS;
    }
    break;
  case TutorialLessonStage::COMPLETE:
    if (tutorial.lesson.stage_timer_ms > 0.f) {
      tutorial.lesson.stage_timer_ms =
          std::max(0.f, tutorial.lesson.stage_timer_ms - elapsed_ms);
      if (tutorial.lesson.stage_timer_ms <= 0.f &&
          tutorial.lesson.input_unlock_ms <= 0.f) {
        tutorial.lesson.speech_text.clear();
      }
    }
    break;
  case TutorialLessonStage::INACTIVE:
    break;
  }
}

void WorldSystem::update_tutorial_blacksmith_follow(float elapsed_ms) {
  if (!tutorial.lesson.escort_active || !level_manager.current_biome().is_tutorial ||
      cutscene.active || tutorial.intro_prelude.active ||
      has_active_tutorial_hint_modal() ||
      !tutorial.blacksmith_entity.is_valid() ||
      !registry.motions.has(tutorial.blacksmith_entity) ||
      !registry.motions.has(player_entity)) {
    return;
  }

  Motion& blacksmith_motion = registry.motions.get(tutorial.blacksmith_entity);
  const Motion& player_motion = registry.motions.get(player_entity);
  const vec2 follow_target = player_motion.position + vec2{-56.f, 18.f};
  const vec2 delta = follow_target - blacksmith_motion.position;
  const float x_slack = 20.f;
  const float y_slack = 16.f;
  const float max_axis_delta = std::max(std::abs(delta.x), std::abs(delta.y));

  if (std::abs(delta.x) <= x_slack && std::abs(delta.y) <= y_slack) {
    blacksmith_motion.velocity = {0.f, 0.f};
    set_blacksmith_animation(false);
    if (registry.spriteSheets.has(tutorial.blacksmith_entity) &&
        glm::length(player_motion.velocity) > 8.f) {
      vec2 face_dir = normalized_or(player_motion.velocity, vec2{0.f, 0.f});
      apply_npc_facing_pose(
          registry.spriteSheets.get(tutorial.blacksmith_entity), face_dir);
    }
    return;
  }

  vec2 move_dir = {0.f, 0.f};
  if (std::abs(delta.x) - x_slack >= std::abs(delta.y) - y_slack &&
      std::abs(delta.x) > x_slack) {
    move_dir.x = delta.x > 0.f ? 1.f : -1.f;
  } else if (std::abs(delta.y) > y_slack) {
    move_dir.y = delta.y > 0.f ? 1.f : -1.f;
  }

  const float follow_speed =
      std::clamp((max_axis_delta - 12.f) * 0.55f, 20.f, 34.f);
  blacksmith_motion.velocity = move_dir * follow_speed;
  set_blacksmith_animation(true);
  if (registry.spriteSheets.has(tutorial.blacksmith_entity)) {
    apply_npc_facing_pose(
        registry.spriteSheets.get(tutorial.blacksmith_entity), move_dir);
  }
}

void WorldSystem::update_tutorial_intro_prelude(float elapsed_ms) {
  if (!tutorial.intro_prelude.active) {
    return;
  }

  const Entity actor_entity = resolve_cutscene_actor(tutorial.intro_prelude.actor);
  if (!actor_entity.is_valid() || !registry.motions.has(actor_entity)) {
    return;
  }

  tutorial.intro_prelude.alert_remaining_ms =
      std::max(0.f, tutorial.intro_prelude.alert_remaining_ms - elapsed_ms);

  Motion& actor_motion = registry.motions.get(actor_entity);
  const auto set_actor_idle = [&](vec2 dir) {
    if (tutorial.intro_prelude.actor == DialogueActor::BLACKSMITH) {
      actor_motion.velocity = {0.f, 0.f};
      set_blacksmith_animation(false);
      if (registry.spriteSheets.has(actor_entity)) {
        apply_npc_facing_pose(registry.spriteSheets.get(actor_entity), dir);
      }
      return;
    }

    if (tutorial.intro_prelude.actor == DialogueActor::PLAYER &&
        registry.players.has(actor_entity) && registry.spriteSheets.has(actor_entity)) {
      actor_motion.velocity = {0.f, 0.f};
      apply_player_cutscene_idle_pose(
          registry.players.get(actor_entity), registry.spriteSheets.get(actor_entity),
          normalized_or(dir, vec2{0.f, 1.f}));
    }
  };
  const auto set_actor_walking = [&](vec2 dir, float speed) {
    if (tutorial.intro_prelude.actor == DialogueActor::BLACKSMITH) {
      set_blacksmith_animation(true);
      if (registry.spriteSheets.has(actor_entity)) {
        apply_npc_facing_pose(registry.spriteSheets.get(actor_entity), dir);
      }
      return;
    }

    if (tutorial.intro_prelude.actor == DialogueActor::PLAYER &&
        registry.players.has(actor_entity) && registry.spriteSheets.has(actor_entity)) {
      Player& player = registry.players.get(actor_entity);
      SpriteSheet& ss = registry.spriteSheets.get(actor_entity);
      apply_player_aim_pose(player, ss, normalized_or(dir, vec2{0.f, 1.f}));
      apply_player_movement_animation(ss, speed, PLAYER_SPEED);
    }
  };

  if (tutorial.intro_prelude.alert_remaining_ms > 0.f) {
    if (!tutorial.intro_prelude.moves.empty()) {
      set_actor_idle(
          direction_vector_from_name(tutorial.intro_prelude.moves.front().dir));
    } else {
      set_actor_idle({0.f, 1.f});
    }
    return;
  }

  if (tutorial.intro_prelude.move_index >= tutorial.intro_prelude.moves.size()) {
    tutorial.intro_prelude.active = false;
    const auto steps = tutorial.intro_prelude.actor == DialogueActor::BLACKSMITH
                           ? build_tutorial_intro_cutscene_steps()
                           : build_house_intro_cutscene_steps();
    if (!steps.empty()) {
      start_cutscene(tutorial.intro_prelude.cutscene_prefix, steps);
    }
    return;
  }

  const TutorialPreludeMove& move =
      tutorial.intro_prelude.moves[tutorial.intro_prelude.move_index];
  vec2 delta = move.target - actor_motion.position;
  const float distance = glm::length(delta);
  tutorial.intro_prelude.active_dir = move.dir;

  set_actor_walking(direction_vector_from_name(move.dir), 42.f);

  if (distance <= 5.f) {
    actor_motion.position = move.target;
    actor_motion.velocity = {0.f, 0.f};
    tutorial.intro_prelude.move_index++;
    if (tutorial.intro_prelude.move_index >= tutorial.intro_prelude.moves.size()) {
      set_actor_idle(direction_vector_from_name(move.dir));
    }
    return;
  }

  const vec2 dir = normalized_or(delta, {0.f, 1.f});
  actor_motion.velocity = dir * 42.f;
  set_actor_walking(dir, glm::length(actor_motion.velocity));
}

void WorldSystem::set_blacksmith_animation(bool walking) {
  if (!tutorial.blacksmith_entity.is_valid() ||
      !registry.renderRequests.has(tutorial.blacksmith_entity) ||
      !registry.spriteSheets.has(tutorial.blacksmith_entity)) {
    return;
  }

  RenderRequest& rr = registry.renderRequests.get(tutorial.blacksmith_entity);
  SpriteSheet& ss = registry.spriteSheets.get(tutorial.blacksmith_entity);
  rr.used_texture = walking ? TEXTURE_ASSET_ID::BLACKSMITH_WALK
                            : TEXTURE_ASSET_ID::BLACKSMITH_IDLE;
  ss.total_rows = 4;
  ss.total_cols = 6;
  // Row 3 (UP) of idle has only 2 frames
  ss.frame_count = (!walking && ss.row == 3) ? 2 : 6;
  ss.frame_time_ms = walking ? 120.f : 180.f;
  ss.col %= ss.frame_count;
  ss.loop = true;
  ss.is_finished = false;
}

void WorldSystem::set_house_girl_animation(bool walking) {
  if (!tutorial.house_girl_entity.is_valid() ||
      !registry.renderRequests.has(tutorial.house_girl_entity) ||
      !registry.spriteSheets.has(tutorial.house_girl_entity)) {
    return;
  }

  RenderRequest& rr = registry.renderRequests.get(tutorial.house_girl_entity);
  SpriteSheet& ss = registry.spriteSheets.get(tutorial.house_girl_entity);
  rr.used_texture = walking ? TEXTURE_ASSET_ID::CITIZEN1_WALK
                            : TEXTURE_ASSET_ID::CITIZEN1_IDLE;
  ss.total_rows = 4;
  ss.total_cols = walking ? 6 : 12;
  ss.frame_count = walking ? 6 : 12;
  ss.frame_time_ms = walking ? 120.f : 180.f;
  ss.col %= ss.frame_count;
  ss.loop = true;
  ss.is_finished = false;
}

void WorldSystem::set_other_boy_animation(bool walking) {
  if (!tutorial.other_boy_entity.is_valid() ||
      !registry.renderRequests.has(tutorial.other_boy_entity) ||
      !registry.spriteSheets.has(tutorial.other_boy_entity)) {
    return;
  }

  RenderRequest& rr = registry.renderRequests.get(tutorial.other_boy_entity);
  SpriteSheet& ss = registry.spriteSheets.get(tutorial.other_boy_entity);
  rr.used_texture = walking ? TEXTURE_ASSET_ID::CITIZEN4_WALK
                            : TEXTURE_ASSET_ID::CITIZEN4_IDLE;
  ss.total_rows = 4;
  ss.total_cols = walking ? 6 : 12;
  ss.frame_count = walking ? 6 : 12;
  ss.frame_time_ms = walking ? 120.f : 180.f;
  ss.col %= ss.frame_count;
  ss.loop = true;
  ss.is_finished = false;
}

void WorldSystem::face_cutscene_actor_toward(DialogueActor actor,
                                             const CutsceneTarget& target) {
  const Entity entity = resolve_cutscene_actor(actor);
  if (!entity.is_valid() || !registry.motions.has(entity) ||
      !registry.spriteSheets.has(entity)) {
    return;
  }

  const vec2 actor_pos = registry.motions.get(entity).position;
  const vec2 target_pos = resolve_cutscene_target(target);
  vec2 dir = target_pos - actor_pos;
  if (glm::length(dir) <= 0.001f) {
    dir = {1.f, 0.f};
  }

  SpriteSheet& ss = registry.spriteSheets.get(entity);
  if (registry.players.has(entity)) {
    Player& player = registry.players.get(entity);
    apply_player_cutscene_idle_pose(player, ss,
                                    normalized_or(dir, player.attack_aim_dir));
    return;
  }

  apply_npc_facing_pose(ss, dir);
}

void WorldSystem::start_cutscene(const std::string& id,
                                 std::vector<CutsceneStep> steps) {
  cutscene = CutsceneState{};
  dialogue_runner.reset();
  cutscene.active = true;
  cutscene.id = id;
  cutscene.steps = std::move(steps);
  if ((id == "house_intro" || id == FINAL_HOUSE_INTRO_CUTSCENE_ID ||
       id == FINAL_HOUSE_KILL_CUTSCENE_ID ||
       id == FINAL_HOUSE_LEAVE_CUTSCENE_ID) &&
      player_entity.is_valid()) {
    if (!registry.renderLayers.has(player_entity)) {
      registry.renderLayers.emplace(player_entity,
                                    RenderLayer::ABOVE_OBSTACLES_SORTED);
    } else {
      registry.renderLayers.get(player_entity) =
          RenderLayer::ABOVE_OBSTACLES_SORTED;
    }
  }
  movement_keys.fill(false);
  update_player_movement();
  if (registry.motions.has(player_entity)) {
    registry.motions.get(player_entity).velocity = {0.f, 0.f};
  }
  if (registry.players.has(player_entity) && registry.spriteSheets.has(player_entity)) {
    apply_player_cutscene_idle_pose(registry.players.get(player_entity),
                                    registry.spriteSheets.get(player_entity),
                                    registry.players.get(player_entity).attack_aim_dir);
  }
  if (tutorial.blacksmith_entity.is_valid() &&
      registry.motions.has(tutorial.blacksmith_entity)) {
    registry.motions.get(tutorial.blacksmith_entity).velocity = {0.f, 0.f};
    set_blacksmith_animation(false);
  }
  if (tutorial.other_boy_entity.is_valid() &&
      registry.motions.has(tutorial.other_boy_entity)) {
    registry.motions.get(tutorial.other_boy_entity).velocity = {0.f, 0.f};
    set_other_boy_animation(false);
  }
}

void WorldSystem::play_cutscene(const std::string& id) {
  if (id == BOSS_CLEAR_RETURN_CUTSCENE_ID) {
    CutsceneStep wait_step;
    wait_step.type = CutsceneStepType::WAIT;
    wait_step.duration_ms = BOSS_CLEAR_RETURN_CUTSCENE_MS;
    start_cutscene(id, {wait_step});
    return;
  }

  start_cutscene(id, {});
}

bool WorldSystem::apply_cutscene_tile_patches(
    const std::vector<MapTilePatch>& patches) const {
  TileMap& map = tilemap_system.mutable_map();
  bool applied_any = false;

  for (const MapTilePatch& patch : patches) {
    for (TileLayer& layer : map.layers) {
      if (layer.name != patch.layer_name || layer.width <= 0 ||
          layer.height <= 0 || layer.data.empty()) {
        continue;
      }

      if (patch.tile_x < 0 || patch.tile_x >= layer.width || patch.tile_y < 0 ||
          patch.tile_y >= layer.height) {
        break;
      }

      const int idx = patch.tile_y * layer.width + patch.tile_x;
      if (idx < 0 || idx >= (int)layer.data.size()) {
        break;
      }

      layer.data[idx] = patch.gid;
      layer.static_gids[idx] = patch.gid;
      applied_any = true;
      break;
    }
  }

  return applied_any;
}

void WorldSystem::spawn_cutscene_actor(DialogueActor actor,
                                       const CutsceneTarget& target) {
  const vec2 spawn_pos = resolve_cutscene_target(target);
  switch (actor) {
  case DialogueActor::GIRL: {
    if (tutorial.house_girl_entity.is_valid()) {
      return;
    }
    Entity girl = createHouseGirl(spawn_pos, CITIZEN1_SIZE);
    tutorial.house_girl_entity = girl;
    if (registry.spriteSheets.has(girl)) {
      apply_npc_facing_pose(registry.spriteSheets.get(girl), vec2{0.f, 1.f});
    }
    set_house_girl_animation(false);
    break;
  }
  case DialogueActor::OTHER_BOY: {
    if (tutorial.other_boy_entity.is_valid()) {
      return;
    }
    Entity boy = createOtherBoy(spawn_pos, CITIZEN1_SIZE);
    tutorial.other_boy_entity = boy;
    if (registry.spriteSheets.has(boy)) {
      apply_npc_facing_pose(registry.spriteSheets.get(boy), vec2{0.f, 1.f});
    }
    set_other_boy_animation(false);
    break;
  }
  case DialogueActor::OTHER_BOY_HEAD: {
    if (tutorial.other_boy_head_entity.is_valid()) {
      return;
    }
    tutorial.other_boy_head_entity =
        createOtherBoyHead(spawn_pos, OTHER_BOY_HEAD_SIZE);
    break;
  }
  default:
    break;
  }
}

void WorldSystem::despawn_cutscene_actor(DialogueActor actor) {
  switch (actor) {
  case DialogueActor::GIRL:
    if (tutorial.house_girl_entity.is_valid()) {
      registry.remove_all_components_of(tutorial.house_girl_entity);
      tutorial.house_girl_entity = Entity::invalid();
    }
    break;
  case DialogueActor::OTHER_BOY:
    if (tutorial.other_boy_entity.is_valid()) {
      registry.remove_all_components_of(tutorial.other_boy_entity);
      tutorial.other_boy_entity = Entity::invalid();
    }
    break;
  case DialogueActor::OTHER_BOY_HEAD:
    if (tutorial.other_boy_head_entity.is_valid()) {
      registry.remove_all_components_of(tutorial.other_boy_head_entity);
      tutorial.other_boy_head_entity = Entity::invalid();
    }
    break;
  default:
    break;
  }
}

void WorldSystem::finish_cutscene() {
  if (!cutscene.active) {
    return;
  }

  const std::string finished_cutscene_id = cutscene.id;

  if (tutorial.blacksmith_entity.is_valid() &&
      registry.motions.has(tutorial.blacksmith_entity)) {
    registry.motions.get(tutorial.blacksmith_entity).velocity = {0.f, 0.f};
  }
  if (tutorial.house_girl_entity.is_valid() &&
      registry.motions.has(tutorial.house_girl_entity)) {
    registry.motions.get(tutorial.house_girl_entity).velocity = {0.f, 0.f};
  }
  if (tutorial.other_boy_entity.is_valid() &&
      registry.motions.has(tutorial.other_boy_entity)) {
    registry.motions.get(tutorial.other_boy_entity).velocity = {0.f, 0.f};
  }
  set_blacksmith_animation(false);
  set_house_girl_animation(false);
  set_other_boy_animation(false);
  dialogue_choice_hitboxes.clear();
  cutscene = CutsceneState{};
  dialogue_runner.reset();
  if (renderer != nullptr && registry.motions.has(player_entity)) {
    renderer->camera_position = registry.motions.get(player_entity).position;
    renderer->camera_initialized = true;
  }
  Entity screen_state = renderer->get_screen_state_entity();
  if (registry.screenStates.has(screen_state)) {
    registry.screenStates.get(screen_state).darken_screen_factor = 0.f;
  }
  if ((finished_cutscene_id == "house_intro" ||
       finished_cutscene_id == FINAL_HOUSE_INTRO_CUTSCENE_ID ||
       finished_cutscene_id == FINAL_HOUSE_KILL_CUTSCENE_ID ||
       finished_cutscene_id == FINAL_HOUSE_LEAVE_CUTSCENE_ID) &&
      registry.renderLayers.has(player_entity)) {
    registry.renderLayers.remove(player_entity);
  }
  if (finished_cutscene_id == "house_intro" &&
      level_manager.current_biome().id == "tutorial") {
    area_runtime_state[level_manager.current_biome().id].house_intro_seen = true;
  }
  if (finished_cutscene_id == BOSS_CLEAR_RETURN_CUTSCENE_ID) {
    const std::string cleared_map_id = level_manager.current_map_id();
    const bool tutorial_boss_return =
        cleared_map_id == "tutorialmap4";
    const bool final_flower_return = is_final_flower_map_id(cleared_map_id);
    level_manager.set_biome(final_flower_return
                                ? level_manager.tutorial_biome_index()
                                : level_manager.crossroad_biome_index());
    level_manager.set_current_map_id(final_flower_return ? "house" : "town");
    next_player_spawn_name =
        final_flower_return ? "player_spawn_entrance" : "player_spawn_after_flower";
    start_game();
    if (final_flower_return) {
      final_ending = FinalEndingState{};
      final_ending.active = true;
      final_ending.show_bouquet = true;
      if (tutorial.house_girl_entity.is_valid()) {
        registry.remove_all_components_of(tutorial.house_girl_entity);
        tutorial.house_girl_entity = Entity::invalid();
      }
      if (renderer != nullptr && registry.motions.has(player_entity)) {
        renderer->camera_position = registry.motions.get(player_entity).position;
        renderer->camera_initialized = true;
      }
      start_cutscene(FINAL_HOUSE_INTRO_CUTSCENE_ID,
                     build_final_house_intro_cutscene_steps());
      return;
    }
    if (tutorial_boss_return && registry.players.has(player_entity) &&
        registry.spriteSheets.has(player_entity)) {
      Player& player = registry.players.get(player_entity);
      SpriteSheet& ss = registry.spriteSheets.get(player_entity);
      apply_player_cutscene_idle_pose(player, ss, vec2{0.f, -1.f});
      grant_tutorial_steel_sword();
      save_player_progression();
      if (renderer != nullptr && registry.motions.has(player_entity)) {
        renderer->camera_position = registry.motions.get(player_entity).position;
        renderer->camera_initialized = true;
      }
      start_cutscene("tutorial_boss_return_town",
                     build_tutorial_boss_return_cutscene_steps());
    } else if (cleared_map_id == "forest_map_boss") {
      start_cutscene(
          "forest_boss_return_town",
          build_followup_boss_return_cutscene_steps(
              "forest_boss_return_pointer_dialogue"));
    } else if (cleared_map_id == "cave_map_boss") {
      start_cutscene(
          "cave_boss_return_town",
          build_followup_boss_return_cutscene_steps(
              "cave_boss_return_pointer_dialogue"));
    }
    return;
  }
  if (finished_cutscene_id == FINAL_HOUSE_INTRO_CUTSCENE_ID) {
    if (final_ending.selected_branch == FinalEndingBranch::KILL) {
      start_cutscene(FINAL_HOUSE_KILL_CUTSCENE_ID,
                     build_final_house_kill_cutscene_steps());
    } else if (final_ending.selected_branch == FinalEndingBranch::LEAVE) {
      start_cutscene(FINAL_HOUSE_LEAVE_CUTSCENE_ID,
                     build_final_house_leave_cutscene_steps());
    }
    return;
  }
  if (finished_cutscene_id == FINAL_HOUSE_KILL_CUTSCENE_ID ||
      finished_cutscene_id == FINAL_HOUSE_LEAVE_CUTSCENE_ID) {
    const std::string ending_name =
        final_ending.selected_branch == FinalEndingBranch::KILL
            ? "Vengeful Ending"
            : "Thorfinn Ending";
    final_ending.show_bouquet = false;
    final_ending.active = false;
    show_end_screen(FINAL_ENDING_TEXT, ending_name);
    return;
  }
  if (finished_cutscene_id == "tutorial_boss_return_town") {
    tutorial.context_hint_title = "Enchanting";
    tutorial.context_hint_text =
        "Pick a scroll on the right to enchant your Steel Sword. You can come "
        "back later to buy weapons from the smithy and boosts from the merchant.";
    tutorial.context_hint_ms = 0.f;
    tutorial.context_hint_modal = true;
    active_shop_state.open = true;
    active_shop_state.kind = ShopKind::BLACKSMITH;
    active_shop_state.active_tab = ShopTabType::ENCHANTMENTS;
    active_shop_state.accessory_swap_mode = false;
    active_shop_state.blacksmith.enchant_target_kind = ShopWeaponKind::SWORD;
    active_shop_state.blacksmith.enchant_target_index = 1;
    sync_active_shop_state_from_player();
    pauseGameplay();
    update_hud_text();
  }
  if (finished_cutscene_id == "tutorial" &&
      level_manager.current_map_id() == "tutorialmap0") {
    if (registry.players.has(player_entity)) {
      Player& player = registry.players.get(player_entity);
      upsert_owned_melee_weapon(player, MeleeWeaponType::WOOD_SWORD,
                                WeaponEnchantmentType::NONE);
      refresh_weapon_unlock_flags(player);
      equip_owned_melee_weapon(player, MeleeWeaponType::WOOD_SWORD);
      save_player_progression();
    }
    begin_tutorial_blacksmith_lesson();
  }
  if (finished_cutscene_id == "tutorial_map2_intro") {
    if (registry.players.has(player_entity)) {
      Player& player = registry.players.get(player_entity);
      upsert_owned_projectile_weapon(player, ProjectileWeaponType::SHIELD,
                                     WeaponEnchantmentType::NONE);
      refresh_weapon_unlock_flags(player);
      equip_owned_projectile_weapon(player, ProjectileWeaponType::SHIELD);
      player.shield_raised = false;
      player.shield_charge_ms = get_shield_weapon_stats(player.equipped_shield).hold_ms;
      player.shield_exhausted_ms = 0.f;
      save_player_progression();
    }
    tutorial.context_hint_title = "Shield";
    tutorial.context_hint_text =
        "Hold Right Click to raise your shield. "
        "If a boar charge hits your shield, it'll bounce back stunned so you can punish it. "
        "Just don't keep it up forever or you'll tire yourself out.";
    tutorial.context_hint_ms = 600.f;
    tutorial.context_hint_modal = true;
  }
  if (finished_cutscene_id == "tutorial_map3_intro") {
    if (registry.players.has(player_entity)) {
      Player& player = registry.players.get(player_entity);
      upsert_owned_projectile_weapon(player, ProjectileWeaponType::SHIELD,
                                     WeaponEnchantmentType::NONE);
      upsert_owned_projectile_weapon(player, ProjectileWeaponType::BOOMERANG,
                                     WeaponEnchantmentType::NONE);
      player.boomerang_owned = std::max(1, player.boomerang_owned);
      refresh_weapon_unlock_flags(player);
      if (!is_projectile_weapon_unlocked(player, player.projectile)) {
        equip_owned_projectile_weapon(player,
                                      first_unlocked_projectile_weapon(player));
      }
      save_player_progression();
    }
    tutorial.context_hint_title = "Boomerang";
    tutorial.context_hint_text =
        "Press Q to switch weapons. The boomerang is great when a bunch of enemies are packed together.";
    tutorial.context_hint_ms = 400.f;
    tutorial.context_hint_modal = true;
  }
  if (!pending_biome_travel_id.empty()) {
    const auto& biomes = level_manager.all_biomes();
    for (int i = 0; i < (int)biomes.size(); ++i) {
      if (biomes[i].id != pending_biome_travel_id) {
        continue;
      }
      if (!level_manager.is_biome_unlocked(i)) {
        pending_biome_travel_id.clear();
        break;
      }

      const std::string first_map_id =
          biomes[i].uses_biome_levels() && !biomes[i].levels.empty()
              ? biomes[i].levels.front().id
              : biomes[i].id;
      pending_biome_travel_id.clear();
      begin_level_transition(i, first_map_id, "player_spawn_entrance");
      update_hud_text();
      return;
    }
    pending_biome_travel_id.clear();
  }
  update_hud_text();
}

void WorldSystem::advance_cutscene() {
  if (!cutscene.active) {
    return;
  }
  cutscene.advance_requested = true;
}

void WorldSystem::update_cutscene(float elapsed_ms) {
  if (!cutscene.active) {
    return;
  }

  if (cutscene.id == BOSS_CLEAR_RETURN_CUTSCENE_ID) {
    Entity screen_state = renderer->get_screen_state_entity();
    if (registry.screenStates.has(screen_state) && !cutscene.steps.empty()) {
      const float duration_ms = std::max(1.f, cutscene.steps[0].duration_ms);
      registry.screenStates.get(screen_state).darken_screen_factor =
          std::min(1.f, cutscene.step_elapsed_ms / duration_ms);
    }
  }

  DialogueRunnerState& dialogue = dialogue_runner.state();

  if (dialogue.dialogue_blip_cooldown_ms > 0.f) {
    dialogue.dialogue_blip_cooldown_ms =
        std::max(0.f, dialogue.dialogue_blip_cooldown_ms - elapsed_ms);
  }
  if (dialogue.dialogue_reveal_pause_remaining_ms > 0.f) {
    dialogue.dialogue_reveal_pause_remaining_ms =
        std::max(0.f, dialogue.dialogue_reveal_pause_remaining_ms - elapsed_ms);
  }

  if (registry.motions.has(player_entity)) {
    registry.motions.get(player_entity).velocity = {0.f, 0.f};
  }

  if (cutscene.step_index >= cutscene.steps.size()) {
    finish_cutscene();
    return;
  }

  CutsceneStep& step = cutscene.steps[cutscene.step_index];
  if (!cutscene.step_initialized) {
    cutscene.step_initialized = true;
    cutscene.step_elapsed_ms = 0.f;

    switch (step.type) {
    case CutsceneStepType::CAMERA_PAN:
      cutscene.camera_pan_start =
          cutscene.camera_override_active
              ? cutscene.camera_override
              : (has_camera_override()
                     ? camera_override_target()
                     : (renderer != nullptr && renderer->camera_initialized)
                           ? renderer->camera_position
                           : registry.motions.has(player_entity)
                                 ? registry.motions.get(player_entity).position
                                 : resolve_cutscene_target(step.target));
      cutscene.camera_override_active = true;
      cutscene.camera_override = cutscene.camera_pan_start;
      break;
    case CutsceneStepType::MOVE_ACTOR: {
      const Entity entity = resolve_cutscene_actor(step.actor);
      const vec2 target_pos = resolve_cutscene_target(step.target);
      const vec2 actor_pos =
          entity.is_valid() && registry.motions.has(entity)
              ? registry.motions.get(entity).position
              : target_pos;
      const vec2 dir = normalized_or(target_pos - actor_pos, {0.f, 1.f});

      if (step.actor == DialogueActor::BLACKSMITH) {
        set_blacksmith_animation(true);
      } else if (step.actor == DialogueActor::GIRL) {
        if (entity.is_valid()) {
          if (!registry.renderLayers.has(entity)) {
            registry.renderLayers.emplace(entity,
                                          RenderLayer::ABOVE_OBSTACLES_SORTED);
          } else {
            registry.renderLayers.get(entity) =
                RenderLayer::ABOVE_OBSTACLES_SORTED;
          }
        }
        set_house_girl_animation(true);
      } else if (step.actor == DialogueActor::OTHER_BOY) {
        if (entity.is_valid()) {
          if (!registry.renderLayers.has(entity)) {
            registry.renderLayers.emplace(entity,
                                          RenderLayer::ABOVE_OBSTACLES_SORTED);
          } else {
            registry.renderLayers.get(entity) =
                RenderLayer::ABOVE_OBSTACLES_SORTED;
          }
        }
        set_other_boy_animation(true);
      } else if (step.actor == DialogueActor::PLAYER && entity.is_valid() &&
                 registry.players.has(entity) &&
                 registry.spriteSheets.has(entity)) {
        apply_player_cutscene_walk_pose(registry.players.get(entity),
                                        registry.spriteSheets.get(entity), dir,
                                        std::max(0.f, step.move_speed));
      }
      if (step.actor != DialogueActor::PLAYER) {
        face_cutscene_actor_toward(step.actor, step.target);
      }
      break;
    }
    case CutsceneStepType::FACE_ACTOR:
      face_cutscene_actor_toward(step.actor, step.target);
      break;
    case CutsceneStepType::PLAY_SOUND:
      if (!step.sound_effect_id.empty()) {
        audioSystem.playSound(step.sound_effect_id);
        if (step.sound_effect_id == "doorslamshut" && renderer != nullptr) {
          renderer->startScreenShake(240.f, 4.5f, 95.f, 0.55f);
        }
      }
      break;
    case CutsceneStepType::PATCH_TILES:
      apply_cutscene_tile_patches(step.tile_patches);
      break;
    case CutsceneStepType::SPAWN_ACTOR:
      spawn_cutscene_actor(step.actor, step.target);
      break;
    case CutsceneStepType::DESPAWN_ACTOR:
      despawn_cutscene_actor(step.actor);
      break;
    case CutsceneStepType::FINAL_KILL_IMPACT: {
      if (registry.motions.has(player_entity)) {
        const vec2 player_pos = registry.motions.get(player_entity).position;
        Entity slice = Entity();
        registry.motions.emplace(slice);
        Motion& slm = registry.motions.get(slice);
        slm.position = player_pos + vec2{10.f, -4.f};
        slm.angle = -18.f;
        slm.scale = {18.f, 30.f};

        registry.renderRequests.emplace(slice);
        RenderRequest& slrr = registry.renderRequests.get(slice);
        slrr.used_texture = TEXTURE_ASSET_ID::SLICE_ANIM;
        slrr.used_effect = EFFECT_ASSET_ID::TEXTURED;
        slrr.used_geometry = GEOMETRY_BUFFER_ID::SPRITE;

        registry.spriteSheets.emplace(slice);
        SpriteSheet& slss = registry.spriteSheets.get(slice);
        slss.total_rows = 1;
        slss.total_cols = 2;
        slss.row = 0;
        slss.col = 0;
        slss.frame_count = 2;
        slss.frame_time_ms = 60.f;
        slss.loop = false;
        slss.is_finished = false;

        SliceEffect& se = registry.sliceEffects.emplace(slice);
        se.timer_ms = 0.f;
        se.total_duration_ms = 120.f;
      }

      vec2 head_pos = {128.f, 136.f};
      if (tutorial.other_boy_entity.is_valid() &&
          registry.motions.has(tutorial.other_boy_entity)) {
        const Motion& boy_motion = registry.motions.get(tutorial.other_boy_entity);
        head_pos = boy_motion.position + vec2{0.f, -10.f};
      }

      spawn_cutscene_actor(
          DialogueActor::OTHER_BOY_HEAD,
          {CutsceneTargetType::POSITION, head_pos, {0.f, 0.f}});
      if (tutorial.other_boy_head_entity.is_valid() &&
          registry.motions.has(tutorial.other_boy_head_entity)) {
        Motion& head_motion = registry.motions.get(tutorial.other_boy_head_entity);
        head_motion.angle = -18.f;
      }

      despawn_cutscene_actor(DialogueActor::OTHER_BOY);
      audioSystem.playSound("whoosh");
      audioSystem.playSound("hit");
      if (renderer != nullptr) {
        renderer->startScreenShake(240.f, 4.8f, 110.f, 0.55f);
      }
      break;
    }
    case CutsceneStepType::DIALOGUE_SCENE:
      if (!begin_dialogue_scene(step.dialogue_scene_id)) {
        dialogue_runner.reset();
      }
      break;
    case CutsceneStepType::WAIT:
    case CutsceneStepType::END:
      break;
    }
  }

  cutscene.step_elapsed_ms += elapsed_ms;
  bool completed_step = false;

  switch (step.type) {
  case CutsceneStepType::WAIT:
    completed_step = cutscene.step_elapsed_ms >= step.duration_ms;
    break;
  case CutsceneStepType::CAMERA_PAN: {
    const float duration_ms = std::max(1.f, step.duration_ms);
    const float t = std::min(1.f, cutscene.step_elapsed_ms / duration_ms);
    cutscene.camera_override =
        eased_lerp(cutscene.camera_pan_start, resolve_cutscene_target(step.target), t);
    completed_step = t >= 1.f;
    break;
  }
  case CutsceneStepType::PLAY_SOUND:
    completed_step = true;
    break;
  case CutsceneStepType::PATCH_TILES:
    completed_step = true;
    break;
  case CutsceneStepType::SPAWN_ACTOR:
    completed_step = true;
    break;
  case CutsceneStepType::DESPAWN_ACTOR:
    completed_step = true;
    break;
  case CutsceneStepType::FINAL_KILL_IMPACT:
    completed_step = true;
    break;
  case CutsceneStepType::MOVE_ACTOR: {
    const Entity entity = resolve_cutscene_actor(step.actor);
    if (!entity.is_valid() || !registry.motions.has(entity)) {
      completed_step = true;
      break;
    }

    Motion& motion = registry.motions.get(entity);
    const vec2 target_pos = resolve_cutscene_target(step.target);
    const vec2 delta = target_pos - motion.position;
    const float distance = glm::length(delta);
    if (distance <= step.stop_distance) {
      motion.position = target_pos;
      motion.velocity = {0.f, 0.f};
      if (step.actor == DialogueActor::BLACKSMITH) {
        set_blacksmith_animation(false);
      } else if (step.actor == DialogueActor::GIRL) {
        set_house_girl_animation(false);
      } else if (step.actor == DialogueActor::OTHER_BOY) {
        set_other_boy_animation(false);
      }
      completed_step = true;
      break;
    }

    const vec2 dir = delta / distance;
    motion.velocity = dir * std::max(0.f, step.move_speed);
    if (step.actor == DialogueActor::PLAYER && registry.players.has(entity) &&
        registry.spriteSheets.has(entity)) {
      apply_player_cutscene_walk_pose(registry.players.get(entity),
                                      registry.spriteSheets.get(entity), dir,
                                      glm::length(motion.velocity));
    } else {
      face_cutscene_actor_toward(step.actor, step.target);
    }
    break;
  }
  case CutsceneStepType::FACE_ACTOR:
    completed_step = true;
    break;
  case CutsceneStepType::DIALOGUE_SCENE: {
    const DialogueNode* node = current_dialogue_node();
    if (node == nullptr) {
      completed_step = true;
      break;
    }

    const size_t full_length = dialogue.dialogue_text.size();
    if (!node->reveal_skippable && cutscene.advance_requested &&
        (dialogue.dialogue_start_delay_remaining_ms > 0.f ||
         dialogue.dialogue_bubble_open_elapsed_ms <
             dialogue.dialogue_bubble_open_duration_ms ||
         dialogue.dialogue_visible_chars < full_length)) {
      cutscene.advance_requested = false;
    }

    if (dialogue.dialogue_start_delay_remaining_ms > 0.f) {
      dialogue.dialogue_start_delay_remaining_ms =
          std::max(0.f, dialogue.dialogue_start_delay_remaining_ms - elapsed_ms);
      break;
    }

    if (dialogue.dialogue_bubble_open_elapsed_ms <
        dialogue.dialogue_bubble_open_duration_ms) {
      dialogue.dialogue_bubble_open_elapsed_ms = std::min(
          dialogue.dialogue_bubble_open_duration_ms,
          dialogue.dialogue_bubble_open_elapsed_ms + elapsed_ms);
      break;
    }

    if (node->reveal_skippable && cutscene.advance_requested &&
        dialogue.dialogue_visible_chars < full_length) {
      dialogue.dialogue_visible_chars = full_length;
      dialogue.dialogue_pending_emphasis_index = -1;
      dialogue.dialogue_start_delay_remaining_ms = 0.f;
      dialogue.dialogue_reveal_pause_remaining_ms = 0.f;
      cutscene.advance_requested = false;
    } else if (dialogue.dialogue_visible_chars < full_length &&
               node->chars_per_second > 0.f) {
      const size_t emphasis_start =
          dialogue.dialogue_pending_emphasis_index >= 0
              ? static_cast<size_t>(dialogue.dialogue_pending_emphasis_index)
              : std::string::npos;
      if (emphasis_start == dialogue.dialogue_visible_chars &&
          dialogue.dialogue_text.compare(dialogue.dialogue_visible_chars,
                                         DIALOGUE_EMPHASIS_TOKEN.size(),
                                         DIALOGUE_EMPHASIS_TOKEN) == 0) {
        if (dialogue.dialogue_reveal_pause_remaining_ms > 0.f) {
          break;
        }

        dialogue.dialogue_visible_chars += DIALOGUE_EMPHASIS_TOKEN.size();
        dialogue.dialogue_pending_emphasis_index = -1;
        dialogue.dialogue_char_progress = 0.f;
        dialogue.dialogue_reveal_pause_remaining_ms =
            DIALOGUE_EMPHASIS_POST_PAUSE_MS;
        audioSystem.playSound("dialogue_emphasis");
        if (renderer != nullptr) {
          renderer->startScreenShake(180.f, 3.2f, 90.f, 0.45f);
        }
        break;
      }

      if (dialogue.dialogue_reveal_pause_remaining_ms > 0.f) {
        break;
      }

      float reveal_chars_per_second = node->chars_per_second;
      const size_t next_emphasis_pos = dialogue.dialogue_text.find(
          DIALOGUE_EMPHASIS_TOKEN, dialogue.dialogue_visible_chars);
      if (next_emphasis_pos != std::string::npos &&
          next_emphasis_pos > dialogue.dialogue_visible_chars &&
          next_emphasis_pos - dialogue.dialogue_visible_chars <=
              DIALOGUE_EMPHASIS_PRELUDE_WINDOW_CHARS) {
        reveal_chars_per_second *= DIALOGUE_EMPHASIS_PRELUDE_SPEED_MULT;
      }

      dialogue.dialogue_char_progress +=
          reveal_chars_per_second * (elapsed_ms / 1000.f);
      while (dialogue.dialogue_visible_chars < full_length &&
             dialogue.dialogue_char_progress >= 1.f) {
        if (dialogue.dialogue_text.compare(dialogue.dialogue_visible_chars,
                                           DIALOGUE_EMPHASIS_TOKEN.size(),
                                           DIALOGUE_EMPHASIS_TOKEN) == 0) {
          dialogue.dialogue_pending_emphasis_index =
              static_cast<int>(dialogue.dialogue_visible_chars);
          dialogue.dialogue_reveal_pause_remaining_ms =
              DIALOGUE_EMPHASIS_PRE_PAUSE_MS;
          dialogue.dialogue_char_progress = 0.f;
          break;
        }

        dialogue.dialogue_char_progress -= 1.f;
        const char ch = dialogue.dialogue_text[dialogue.dialogue_visible_chars];
        dialogue.dialogue_visible_chars++;
        const float punctuation_pause_ms = dialogue_pause_for_char(ch);
        if (punctuation_pause_ms > 0.f) {
          dialogue.dialogue_reveal_pause_remaining_ms =
              punctuation_pause_ms;
        }
        if (!std::isspace(static_cast<unsigned char>(ch)) &&
            dialogue.dialogue_blip_cooldown_ms <= 0.f) {
          audioSystem.playSound("dialogue_blip");
          dialogue.dialogue_blip_cooldown_ms = 38.f;
        }
        if (dialogue.dialogue_reveal_pause_remaining_ms > 0.f) {
          break;
        }
      }
    } else {
      dialogue.dialogue_visible_chars = full_length;
    }

    const bool fully_revealed = dialogue.dialogue_visible_chars >= full_length;
    if (!fully_revealed) {
      break;
    }

    const std::vector<int> visible_choice_indices =
        visible_dialogue_choice_indices(*node);
    if (!visible_choice_indices.empty()) {
      if (dialogue.choice_post_confirm_pause_remaining_ms > 0.f) {
        dialogue.choice_post_confirm_pause_remaining_ms = std::max(
            0.f, dialogue.choice_post_confirm_pause_remaining_ms - elapsed_ms);
        if (dialogue.choice_post_confirm_pause_remaining_ms > 0.f) {
          break;
        }

        const std::string next_node_id = dialogue.pending_choice_next_node_id;
        dialogue.pending_choice_next_node_id.clear();
        if (next_node_id.empty() || !enter_dialogue_node(next_node_id)) {
          completed_step = true;
        }
        break;
      }

      if (dialogue.choice_appear_delay_remaining_ms > 0.f) {
        dialogue.choice_appear_delay_remaining_ms =
            std::max(0.f, dialogue.choice_appear_delay_remaining_ms - elapsed_ms);
        cutscene.advance_requested = false;
        break;
      }

      dialogue.choice_reveal_elapsed_ms += elapsed_ms;

      if (dialogue.choice_confirm_index >= 0) {
        dialogue.choice_confirm_elapsed_ms += elapsed_ms;
        if (dialogue.choice_confirm_elapsed_ms <
            DIALOGUE_CHOICE_CONFIRM_FLICKER_MS) {
          break;
        }

        dialogue.choice_confirm_elapsed_ms = 0.f;
        normalize_dialogue_choice_selection(*node);
        int choice_index = dialogue.choice_confirm_index;
        if (choice_index < 0 ||
            choice_index >= static_cast<int>(node->choices.size()) ||
            !should_show_dialogue_choice(node->choices[choice_index])) {
          choice_index = dialogue.selected_choice_index;
        }
        if (choice_index < 0 ||
            choice_index >= static_cast<int>(node->choices.size())) {
          completed_step = true;
          break;
        }

        const DialogueChoice& choice = node->choices[choice_index];
        dialogue.choice_confirm_index = -1;
        pending_biome_travel_id = choice.travel_biome_id;
        dialogue.pending_choice_next_node_id = choice.next_node_id;
        dialogue.choice_post_confirm_pause_remaining_ms =
            DIALOGUE_CHOICE_POST_CONFIRM_PAUSE_MS;
        if (dialogue.active_dialogue_scene_id == FINAL_HOUSE_CHOICE_SCENE_ID) {
          if (choice.id == "kill_him") {
            final_ending.selected_branch = FinalEndingBranch::KILL;
          } else if (choice.id == "leave") {
            final_ending.selected_branch = FinalEndingBranch::LEAVE;
          }
        }
        break;
      }

      if (!cutscene.advance_requested) {
        break;
      }

      cutscene.advance_requested = false;
      normalize_dialogue_choice_selection(*node);
      const int choice_index =
          dialogue.choice_hover_index >= 0 ? dialogue.choice_hover_index
                                           : dialogue.selected_choice_index;
      if (choice_index < 0 ||
          choice_index >= static_cast<int>(node->choices.size())) {
        completed_step = true;
        break;
      }
      dialogue.selected_choice_index = choice_index;
      dialogue.choice_hover_index = choice_index;
      dialogue.choice_confirm_index = choice_index;
      dialogue.choice_confirm_elapsed_ms = 0.f;
      audioSystem.playSound("dialogue_select");
      break;
    }

    if (node->wait_for_input) {
      if (!cutscene.advance_requested) {
        break;
      }
      cutscene.advance_requested = false;
      if (node->next_node_id.empty() || !enter_dialogue_node(node->next_node_id)) {
        completed_step = true;
      }
    } else {
      dialogue.dialogue_auto_advance_elapsed_ms += elapsed_ms;
      if (dialogue.dialogue_auto_advance_elapsed_ms >= node->auto_advance_ms) {
        if (node->next_node_id.empty() ||
            !enter_dialogue_node(node->next_node_id)) {
          completed_step = true;
        }
      }
    }
    break;
  }
  case CutsceneStepType::END:
    finish_cutscene();
    return;
  }

  if (!completed_step) {
    return;
  }

  if (step.type == CutsceneStepType::DIALOGUE_SCENE) {
    dialogue_runner.reset();
  }

  cutscene.advance_requested = false;
  cutscene.step_initialized = false;
  cutscene.step_elapsed_ms = 0.f;
  cutscene.step_index++;

  if (cutscene.step_index >= cutscene.steps.size()) {
    finish_cutscene();
  }
}

void WorldSystem::try_start_tutorial_intro_cutscene() {
  if (level_manager.current_map_id() != "tutorialmap0" ||
      area_runtime_state[level_manager.current_biome().id].tutorial_intro_seen ||
      !registry.motions.has(player_entity) ||
      !tutorial.blacksmith_entity.is_valid() ||
      !registry.motions.has(tutorial.blacksmith_entity)) {
    return;
  }

  if (begin_tutorial_intro_prelude()) {
    area_runtime_state[level_manager.current_biome().id].tutorial_intro_seen = true;
  }
}

void WorldSystem::try_start_tutorial_map_intro_cutscene() {
  if (!level_manager.current_biome().is_tutorial || cutscene.active ||
      tutorial.intro_prelude.active || !registry.motions.has(player_entity) ||
      !tutorial.blacksmith_entity.is_valid() ||
      !registry.motions.has(tutorial.blacksmith_entity)) {
    return;
  }

  const std::string& map_id = level_manager.current_map_id();
  if (map_id == "tutorialmap1") {
    if (area_runtime_state[map_id].tutorial_intro_seen) {
      return;
    }

    std::vector<vec2> boar_positions;
    for (Entity enemy_entity : registry.enemies.entities) {
      if (!registry.enemies.has(enemy_entity) || !registry.motions.has(enemy_entity) ||
          registry.deathTimers.has(enemy_entity)) {
        continue;
      }
      if (registry.enemies.get(enemy_entity).etype != EnemyType::BOAR) {
        continue;
      }
      boar_positions.push_back(registry.motions.get(enemy_entity).position);
      if (boar_positions.size() >= 2) {
        break;
      }
    }

    if (boar_positions.empty()) {
      return;
    }

    vec2 boar_focus = boar_positions.front();
    if (boar_positions.size() >= 2) {
      boar_focus = (boar_positions[0] + boar_positions[1]) * 0.5f;
    }

    start_cutscene("tutorial_map1_intro",
                   build_tutorial_map1_intro_steps(boar_focus));
    area_runtime_state[map_id].tutorial_intro_seen = true;
    return;
  }

  if (map_id == "tutorialmap2" && !area_runtime_state[map_id].tutorial_intro_seen) {
    start_cutscene("tutorial_map2_intro", build_tutorial_map2_intro_steps());
    area_runtime_state[map_id].tutorial_intro_seen = true;
    return;
  }

  if (map_id == "tutorialmap3" && !area_runtime_state[map_id].tutorial_intro_seen) {
    start_cutscene("tutorial_map3_intro", build_tutorial_map3_intro_steps());
    area_runtime_state[map_id].tutorial_intro_seen = true;
  }
}

void WorldSystem::try_start_house_intro_cutscene() {
  if (level_manager.current_map_id() != "house" ||
      area_runtime_state[level_manager.current_biome().id].house_intro_seen ||
      !registry.motions.has(player_entity)) {
    return;
  }

  const auto steps = build_house_intro_cutscene_steps();
  if (!steps.empty()) {
    start_cutscene("house_intro", steps);
  }
}

bool WorldSystem::step(float elapsed_ms_since_last_update) {
  while (!registry.debugComponents.entities.empty())
    registry.remove_all_components_of(registry.debugComponents.entities.back());

  assert(registry.screenStates.components.size() <= 1);

  if (game_state == GameState::START_SCREEN) {
    glfwSetWindowTitle(window, "Start Screen: Click button or press ENTER");
    return true;
  }

  if (game_state == GameState::LOGIN_SCREEN) {
    glfwSetWindowTitle(window, "Player Login: Type an ID and press ENTER");
    return true;
  }

  if (game_state == GameState::END_SCREEN) {
    glfwSetWindowTitle(window, "End Screen: Click button or press SPACE");
    return true;
  }

  if (game_state == GameState::CONTROLS) {
    glfwSetWindowTitle(window, "Controls - press C to close");
    return true;
  }

  if (game_state == GameState::PAUSED) {
    glfwSetWindowTitle(window, "Paused - press P to resume, ESC to exit");
    return true;
  }

  glfwSetWindowTitle(
      window,
      "Playing: WASD move, mouse aims, LMB sword, RMB offhand, Q swap offhand, C controls");

  if (reward_popup.active) {
    reward_popup.timer_ms = std::max(0.f, reward_popup.timer_ms - elapsed_ms_since_last_update);
    std::fill(std::begin(movement_keys), std::end(movement_keys), false);
    if (registry.motions.has(player_entity)) {
      registry.motions.get(player_entity).velocity = {0.f, 0.f};
    }
    if (reward_popup.timer_ms <= 0.f) {
      reward_popup.active = false;
      play_cutscene(BOSS_CLEAR_RETURN_CUTSCENE_ID);
    }
  }

  if (exit_transition_active) {
    exit_transition_ms += elapsed_ms_since_last_update;
    const float fade_duration_ms = 650.f;
    const float fade_factor = std::min(1.f, exit_transition_ms / fade_duration_ms);
    Entity screen_state = renderer->get_screen_state_entity();
    if (registry.screenStates.has(screen_state)) {
      registry.screenStates.get(screen_state).darken_screen_factor = fade_factor;
    }

    if (fade_factor >= 1.f) {
      const int target_level = exit_transition_target_level;
      const std::string target_map_id = exit_transition_target_map_id;
      exit_transition_active = false;
      exit_transition_ms = 0.f;
      exit_transition_target_level = -1;
      exit_transition_target_map_id.clear();

      if (target_level >= 0) {
        level_manager.set_biome(target_level);
      }
      if (!target_map_id.empty()) {
        level_manager.set_current_map_id(target_map_id);
        start_game();
      } else if (target_level >= 0) {
        start_game();
      } else {
        show_end_screen();
      }
    }
    return true;
  }

  // Update hitstop timer (counts down even during hitstop)
  if (hitstop_timer_ms > 0.f) {
    hitstop_timer_ms -= elapsed_ms_since_last_update;
    if (hitstop_timer_ms < 0.f) hitstop_timer_ms = 0.f;
  }

  // Update screen shake timer in renderer
  if (renderer->shake_duration_ms > 0.f) {
    renderer->shake_timer_ms += elapsed_ms_since_last_update;
    renderer->shake_duration_ms -= elapsed_ms_since_last_update;
    if (renderer->shake_duration_ms < 0.f) {
      renderer->shake_duration_ms = 0.f;
      renderer->shake_timer_ms = 0.f;
    }
  }

  play_time_ms += elapsed_ms_since_last_update;

  if (elapsed_ms_since_last_update > 0.f) {
    fps_accum_ms += elapsed_ms_since_last_update;
    fps_frame_count++;
    if (fps_accum_ms >= 500.f) {
      fps_display = fps_frame_count * 1000.f / fps_accum_ms;
      fps_accum_ms = 0.f;
      fps_frame_count = 0;
    }
  }

  if (hitstop_timer_ms > 0.f && game_state == GameState::PLAYING &&
      !cutscene.active && !tutorial.intro_prelude.active) {
    return true;
  }

  progression_system.step(player_entity, elapsed_ms_since_last_update);
  update_player_state(elapsed_ms_since_last_update);
  update_boss_intro(elapsed_ms_since_last_update);
  update_boss_death(elapsed_ms_since_last_update);
  update_tutorial_intro_prelude(elapsed_ms_since_last_update);
  update_cutscene(elapsed_ms_since_last_update);
  update_tutorial_blacksmith_lesson(elapsed_ms_since_last_update);
  if (tutorial.context_hint_ms > 0.f) {
    tutorial.context_hint_ms =
        std::max(0.f, tutorial.context_hint_ms - elapsed_ms_since_last_update);
  }

  update_exit_compass();
  update_player_movement(elapsed_ms_since_last_update);
  update_tutorial_blacksmith_follow(elapsed_ms_since_last_update);
  update_ambient_critters(elapsed_ms_since_last_update);
  if (!boss_death.active) {
    try_pickup_boss_reward_flower();
  }

  if (registry.players.has(player_entity)) {
    const float target_gold =
        static_cast<float>(registry.players.get(player_entity).gold);
    const float target_silver =
        static_cast<float>(registry.players.get(player_entity).silver);
    if (displayed_gold < target_gold) {
      const float dt_seconds = elapsed_ms_since_last_update / 1000.f;
      const float catch_up_rate = std::max(24.f, (target_gold - displayed_gold) * 8.f);
      displayed_gold = std::min(target_gold, displayed_gold + catch_up_rate * dt_seconds);
    } else if (displayed_gold > target_gold) {
      displayed_gold = target_gold;
    }
    if (displayed_silver < target_silver) {
      const float dt_seconds = elapsed_ms_since_last_update / 1000.f;
      const float catch_up_rate =
          std::max(24.f, (target_silver - displayed_silver) * 8.f);
      displayed_silver =
          std::min(target_silver, displayed_silver + catch_up_rate * dt_seconds);
    } else if (displayed_silver > target_silver) {
      displayed_silver = target_silver;
    }
  } else {
    displayed_gold = 0.f;
    displayed_silver = 0.f;
  }

  const bool tutorial_modal_active = has_active_tutorial_hint_modal();
  if (!cutscene.active && !boss_death.active && !tutorial.intro_prelude.active &&
      !tutorial_modal_active) {
    combat_system.step(elapsed_ms_since_last_update);
  }
  particle_system.step(elapsed_ms_since_last_update);
  if (!cutscene.active && !boss_death.active && !tutorial.intro_prelude.active &&
      !tutorial_modal_active) {
    spawner_system.step(elapsed_ms_since_last_update,
                        level_manager.current_map_display_name());
  }
  update_hud_text();
  return true;
}

void WorldSystem::update_player_state(float elapsed_ms) {
  if (!registry.players.has(player_entity)) return;

  Player &player = registry.players.get(player_entity);
  const int max_hp = progression_system.get_max_hp(player_entity);

  player.boomerang_cooldown_ms =
      std::max(0.f, player.boomerang_cooldown_ms - elapsed_ms);
  prune_inactive_boomerangs(player);

  if (player.is_dying) {
    player.shield_raised = false;
    player.shield_charge_ms = get_shield_weapon_stats(player.equipped_shield).hold_ms;
    player.shield_exhausted_ms = 0.f;
    if (registry.bowAttacks.has(player_entity)) {
      registry.bowAttacks.remove(player_entity);
    }
    for (Entity boomerang : player.active_boomerangs) {
      if (registry.projectiles.has(boomerang)) {
        registry.remove_all_components_of(boomerang);
      }
    }
    player.active_boomerangs.clear();
    if (registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      if (ss.is_finished && !exit_transition_active) {
        save_player_progression();
        saved_progression.hp = max_hp;
        has_saved_progression = true;
        persist_game_progress();
        last_crossroad_spawn_entrance_name.clear();
        if (level_manager.current_biome().is_tutorial) {
          begin_level_transition(level_manager.current_biome_index(),
                                 level_manager.current_map_id(),
                                 "player_spawn_entrance");
        } else {
          begin_level_transition(level_manager.crossroad_biome_index());
        }
      }
    }
    return;
  }

  player.shield_exhausted_ms =
      std::max(0.f, player.shield_exhausted_ms - elapsed_ms);

  if (is_shield_weapon_type(player.projectile) && player.shield_raised) {
    const ShieldWeaponStats shield_stats = get_shield_weapon_stats(player.equipped_shield);
    player.shield_charge_ms = std::max(0.f, player.shield_charge_ms - elapsed_ms);
    if (player.shield_charge_ms <= 0.f) {
      player.shield_charge_ms = shield_stats.hold_ms;
      player.shield_raised = false;
      player.shield_exhausted_ms = shield_stats.exhausted_ms;
      update_player_movement();
    }
  } else {
    const ShieldWeaponStats shield_stats = get_shield_weapon_stats(player.equipped_shield);
    player.shield_charge_ms = std::min(
        shield_stats.hold_ms,
        player.shield_charge_ms + shield_stats.recharge_ms_per_sec * (elapsed_ms / 1000.f));
  }

  if (player.hp < max_hp) {
    const float regen_amount_percentage =
        PASSIVE_REGEN_AMOUNT_PERCENTAGE + accessory_regen_bonus(player);
    player.time_since_damage_ms += elapsed_ms;
    if (player.time_since_damage_ms >= PASSIVE_REGEN_DELAY_MS) {
      player.passive_regen_tick_ms += elapsed_ms;
      while (player.passive_regen_tick_ms >= PASSIVE_REGEN_TICK_MS &&
             player.hp < max_hp) {
        player.passive_regen_tick_ms -= PASSIVE_REGEN_TICK_MS;
        player.hp = std::min(
            max_hp, player.hp + int(float(max_hp) * regen_amount_percentage));
        saved_progression.hp = player.hp;
        has_saved_progression = true;
        if (registry.motions.has(player_entity)) {
          particle_system.createRegenParticle(
              registry.motions.get(player_entity).position);
        }
      }
    }
  } else {
    player.time_since_damage_ms = PASSIVE_REGEN_DELAY_MS;
    player.passive_regen_tick_ms = 0.f;
  }

  if (registry.blizzardSlows.has(player_entity)) {
    BlizzardSlow& slow = registry.blizzardSlows.get(player_entity);
    slow.remaining_ms = std::max(0.f, slow.remaining_ms - elapsed_ms);
    if (registry.colors.has(player_entity) &&
        !registry.dodgeRolls.has(player_entity) &&
        !registry.hitInvincibilities.has(player_entity)) {
      registry.colors.get(player_entity) =
          slow.remaining_ms > 0.f ? vec3{0.4f, 0.7f, 1.f} : PLAYER_COLOR;
    }
    if (slow.remaining_ms <= 0.f) {
      registry.blizzardSlows.remove(player_entity);
    }
  }

  if (registry.vineBinds.has(player_entity)) {
    VineBind& bind = registry.vineBinds.get(player_entity);
    bind.remaining_ms = std::max(0.f, bind.remaining_ms - elapsed_ms);
    if (registry.motions.has(player_entity)) {
      registry.motions.get(player_entity).velocity = {0.f, 0.f};
    }
    if (registry.colors.has(player_entity) &&
        !registry.dodgeRolls.has(player_entity) &&
        !registry.hitInvincibilities.has(player_entity)) {
      registry.colors.get(player_entity) =
          bind.remaining_ms > 0.f ? vec3{0.3f, 0.75f, 0.2f} : PLAYER_COLOR;
    }
    bind.particle_timer_ms -= elapsed_ms;
    if (bind.remaining_ms > 0.f && bind.particle_timer_ms <= 0.f) {
      bind.particle_timer_ms = 80.f;
      if (registry.motions.has(player_entity)) {
        particle_system.createVineParticle(
            registry.motions.get(player_entity).position);
      }
    }
    if (bind.remaining_ms <= 0.f) {
      registry.vineBinds.remove(player_entity);
      if (registry.colors.has(player_entity)) {
        registry.colors.get(player_entity) = PLAYER_COLOR;
      }
    }
  }

  if (registry.bowAttacks.has(player_entity)) {
    BowAttack &bow = registry.bowAttacks.get(player_entity);
    bow.timer_ms += elapsed_ms;
    if (bow.charge_level < 1.0f) {
        bow.charge_level = std::min(1.0f, bow.timer_ms / bow.charge_time_ms);
    }

    if (bow.phase == BowAttackPhase::AIMING &&
        registry.motions.has(player_entity)) {
      const Motion &player_motion = registry.motions.get(player_entity);
      const vec2 mouse_world = mouse_to_world();
      bow.aim_dir = normalized_or(mouse_world - player_motion.position,
                                  player.attack_aim_dir);
    }

    if (registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      ss.total_rows = 4;
      ss.total_cols = 4;
      ss.loop = true;
      ss.is_finished = false;
      apply_player_aim_pose(player, ss, bow.aim_dir);

      if (bow.phase == BowAttackPhase::AIMING) {
        player.is_attacking = false;
      } else {
        ss.col = 1;
        ss.frame_count = 3;
        ss.frame_time_ms = 140.f;
        ss.elapsed_time_ms = 0.f;
        player.is_attacking = true;
      }
    }

    if (bow.phase == BowAttackPhase::RECOVERY) {
      if (registry.motions.has(player_entity) &&
          !registry.knockbacks.has(player_entity)) {
        registry.motions.get(player_entity).velocity = {0.f, 0.f};
      }

      if (bow.timer_ms >= BowAttack::RECOVERY_DURATION_MS) {
        registry.bowAttacks.remove(player_entity);
        player.is_attacking = false;

        if (registry.spriteSheets.has(player_entity)) {
          SpriteSheet &ss = registry.spriteSheets.get(player_entity);
          ss.total_rows = 4;
          ss.total_cols = 4;
          ss.frame_count = 3;
          ss.frame_time_ms = 140.f;
          ss.col = 0;
          ss.loop = true;
          ss.is_finished = false;
        }
        update_player_movement();
      }
    }
  }

  if (!registry.bowAttacks.has(player_entity) &&
      is_shield_weapon_type(player.projectile) &&
      player.shield_raised &&
      registry.motions.has(player_entity)) {
    const Motion& player_motion = registry.motions.get(player_entity);
    player.attack_aim_dir =
        normalized_or(mouse_to_world() - player_motion.position,
                      player.attack_aim_dir);
  }

  // Handle sword attack animation phases
  if (registry.swordAttacks.has(player_entity)) {
    SwordAttack &attack = registry.swordAttacks.get(player_entity);
    attack.phase_timer_ms += elapsed_ms;

    switch (attack.phase) {
      case AttackPhase::WINDUP: {
        // During windup, freeze the player animation (don't advance frames)
        if (registry.spriteSheets.has(player_entity)) {
          SpriteSheet &ss = registry.spriteSheets.get(player_entity);
          ss.elapsed_time_ms = 0.f;
        }

        // Lunge toward mouse at 90 px/s
        if (registry.motions.has(player_entity)) {
          Motion &pm = registry.motions.get(player_entity);
          pm.velocity = attack.aim_dir * 90.f;
        }

        if (attack.phase_timer_ms >= SwordAttack::WINDUP_DURATION_MS) {
          // === HIT MOMENT ===
          attack.phase = AttackPhase::HOLD;
          attack.phase_timer_ms = 0.f;

          // Stop movement
          if (registry.motions.has(player_entity)) {
            registry.motions.get(player_entity).velocity = {0.f, 0.f};
          }

          // Lock player to frame 2 (col 1 in 0-indexed)
          if (registry.spriteSheets.has(player_entity)) {
            SpriteSheet &ss = registry.spriteSheets.get(player_entity);
            ss.col = 1;
            ss.elapsed_time_ms = 0.f;
          }

          // Trigger damage
          combat_system.on_attack(player_entity, attack.aim_dir);

          // Spawn sword and slice
          if (registry.motions.has(player_entity)) {
            const vec2 player_pos = registry.motions.get(player_entity).position;

            // === SWORD ===
            // Perpendicular direction: +90 or -90 degrees based on combo
            // comboCount % 2 == 0 -> rotate attack direction by +90 degrees
            // comboCount % 2 == 1 -> rotate attack direction by -90 degrees
            vec2 perp;
            if (player.combo_count % 2 == 0) {
              perp = {-attack.aim_dir.y, attack.aim_dir.x};   // +90 degrees
            } else {
              perp = {attack.aim_dir.y, -attack.aim_dir.x};   // -90 degrees
            }

            vec2 sword_pos = player_pos + perp * 10.0f;

            // Sword rotation: blade points along perpendicular (spec: atan2(perp.y, perp.x))
            float sword_angle_deg = std::atan2(perp.y, perp.x) * 180.f / (float)M_PI;

            Entity sword = Entity();
            registry.motions.emplace(sword);
            Motion &sm = registry.motions.get(sword);
            sm.position = sword_pos;
            sm.angle = sword_angle_deg;
            sm.scale = {15.f, 6.f};  // sword.png is 15x6 (horizontal blade)

            registry.renderRequests.emplace(sword);
            RenderRequest &srr = registry.renderRequests.get(sword);
            srr.used_texture = melee_weapon_texture(player.melee);
            srr.used_effect = EFFECT_ASSET_ID::TEXTURED;
            srr.used_geometry = GEOMETRY_BUFFER_ID::SPRITE;

            attack.sword_entity = sword;

            // === SLICE ===
            vec2 slice_pos = player_pos + attack.aim_dir * 3.f;
            float slice_angle_deg = std::atan2(attack.aim_dir.y, attack.aim_dir.x) * 180.f / (float)M_PI;

            Entity slice = Entity();
            registry.motions.emplace(slice);
            Motion &slm = registry.motions.get(slice);
            slm.position = slice_pos;
            slm.angle = slice_angle_deg;
            slm.scale = {18.f, 30.f};

            registry.renderRequests.emplace(slice);
            RenderRequest &slrr = registry.renderRequests.get(slice);
            slrr.used_texture = TEXTURE_ASSET_ID::SLICE_ANIM;
            slrr.used_effect = EFFECT_ASSET_ID::TEXTURED;
            slrr.used_geometry = GEOMETRY_BUFFER_ID::SPRITE;

            // 2-frame animation at 0.06s per frame
            registry.spriteSheets.emplace(slice);
            SpriteSheet &slss = registry.spriteSheets.get(slice);
            slss.total_rows = 1;
            slss.total_cols = 2;
            slss.row = 0;
            slss.col = 0;
            slss.frame_count = 2;
            slss.frame_time_ms = 60.f;
            slss.loop = false;
            slss.is_finished = false;
            // Alternate arc direction via UV flip (clockwise <-> counter-clockwise)
            slss.flip_y = (player.combo_count % 2 == 0);

            SliceEffect &se = registry.sliceEffects.emplace(slice);
            se.timer_ms = 0.f;
            se.total_duration_ms = 120.f;

            attack.slice_entity = slice;
          }
        }
        break;
      }

      case AttackPhase::HOLD: {
        // Keep player frozen on frame 2, velocity = 0 (unless in knockback/recoil)
        if (registry.spriteSheets.has(player_entity)) {
          SpriteSheet &ss = registry.spriteSheets.get(player_entity);
          ss.col = 1;
          ss.elapsed_time_ms = 0.f;
        }
        // Only zero velocity if NOT in knockback (recoil should continue)
        if (registry.motions.has(player_entity) && !registry.knockbacks.has(player_entity)) {
          registry.motions.get(player_entity).velocity = {0.f, 0.f};
        }

        // Update sword position to follow player (in case of knockback, etc.)
        if (attack.sword_entity.is_valid() && registry.motions.has(attack.sword_entity) &&
            registry.motions.has(player_entity)) {
          Motion &pm = registry.motions.get(player_entity);
          Motion &sm = registry.motions.get(attack.sword_entity);
          vec2 perp;
          if (player.combo_count % 2 == 0) {
            perp = {-attack.aim_dir.y, attack.aim_dir.x};
          } else {
            perp = {attack.aim_dir.y, -attack.aim_dir.x};
          }
          sm.position = pm.position + perp * 11.5f;
        }

        // Update slice position to follow player
        if (attack.slice_entity.is_valid() && registry.motions.has(attack.slice_entity) &&
            registry.motions.has(player_entity)) {
          Motion &pm = registry.motions.get(player_entity);
          Motion &slm = registry.motions.get(attack.slice_entity);
          slm.position = pm.position + attack.aim_dir * 8.5f;
        }

        if (attack.phase_timer_ms >= SwordAttack::HOLD_DURATION_MS) {
          attack.phase = AttackPhase::DONE;
        }
        break;
      }

      case AttackPhase::DONE: {
        // Cleanup sword and slice entities
        if (attack.sword_entity.is_valid()) {
          registry.remove_all_components_of(attack.sword_entity);
          attack.sword_entity = Entity::invalid();
        }
        if (attack.slice_entity.is_valid()) {
          registry.remove_all_components_of(attack.slice_entity);
          attack.slice_entity = Entity::invalid();
        }

        // Remove attack component and reset player state
        registry.swordAttacks.remove(player_entity);
        player.is_attacking = false;
        player.combo_count++;

        if (registry.spriteSheets.has(player_entity)) {
          SpriteSheet &ss = registry.spriteSheets.get(player_entity);
          ss.loop = true;
          ss.is_finished = false;
          ss.total_rows = 4;
          ss.total_cols = 4;
          ss.frame_count = 3;
          ss.frame_time_ms = 140.f;
          ss.col = 0;
        }
        update_player_movement();
        return;
      }

      case AttackPhase::HIT: {
        // Unused - we go directly from WINDUP to HOLD
        attack.phase = AttackPhase::HOLD;
        break;
      }
    }
  }
  // Legacy fallback: check if attacking without SwordAttack component
  else if (player.is_attacking && registry.spriteSheets.has(player_entity)) {
    SpriteSheet &ss = registry.spriteSheets.get(player_entity);
    if (ss.is_finished) {
      player.is_attacking = false;
      ss.loop = true;
      ss.is_finished = false;
      ss.total_rows = 4;
      ss.total_cols = 4;
      ss.frame_count = 3;
      ss.frame_time_ms = 140.f;
      ss.col = 0;
      update_player_movement();
    }
  }

  // Update slice effects (remove when finished)
  std::vector<Entity> slices_to_remove;
  for (Entity e : registry.sliceEffects.entities) {
    SliceEffect &se = registry.sliceEffects.get(e);
    se.timer_ms += elapsed_ms;
    if (se.timer_ms >= se.total_duration_ms) {
      slices_to_remove.push_back(e);
    }
  }
  for (Entity e : slices_to_remove) {
    registry.remove_all_components_of(e);
  }

  // Update dodge roll state
  if (registry.dodgeRolls.has(player_entity)) {
    DodgeRoll &roll = registry.dodgeRolls.get(player_entity);
    roll.timer_ms += elapsed_ms;

    // Update flicker effect for invincibility visualization
    roll.flicker_timer_ms += elapsed_ms;
    if (roll.flicker_timer_ms >= roll.flicker_interval_ms) {
      roll.flicker_timer_ms -= roll.flicker_interval_ms;
      roll.flicker_visible = !roll.flicker_visible;
    }

    // Apply flicker visibility to player color
    if (registry.colors.has(player_entity)) {
      if (roll.flicker_visible) {
        registry.colors.get(player_entity) = PLAYER_COLOR;
      } else {
        registry.colors.get(player_entity) = vec3(0.4f, 0.7f, 1.0f);
      }
    }

    // Check if roll is finished
    if (roll.timer_ms >= roll.total_duration_ms) {
      registry.dodgeRolls.remove(player_entity);

      // Add cooldown before next roll
      registry.dodgeRollCooldowns.emplace(player_entity).timer_ms = 200.f;

      // Restore normal player color
      if (registry.colors.has(player_entity)) {
        registry.colors.get(player_entity) = PLAYER_COLOR;
      }

      // Restore normal damping
      if (registry.motions.has(player_entity)) {
        registry.motions.get(player_entity).linear_damping = 12.f;
      }

      // Reset sprite sheet for walking
      if (registry.spriteSheets.has(player_entity)) {
        SpriteSheet &ss = registry.spriteSheets.get(player_entity);
        ss.total_rows = 4;
        ss.total_cols = 4;
        ss.row = player.facing_row;  // Back to facing row (0 or 1)
        ss.col = 0;
        ss.frame_count = 3;
        ss.frame_time_ms = 140.f;
        ss.loop = true;
        ss.is_finished = false;
      }

      update_player_movement();
    }
  }

  // Update dodge roll cooldown
  if (registry.dodgeRollCooldowns.has(player_entity)) {
    DodgeRollCooldown &cd = registry.dodgeRollCooldowns.get(player_entity);
    cd.timer_ms -= elapsed_ms;
    if (cd.timer_ms <= 0.f) {
      registry.dodgeRollCooldowns.remove(player_entity);
    }
  }
}

void WorldSystem::clear_world_entities() {
  spawner_system.clear();

  while (!registry.motions.entities.empty())
    registry.remove_all_components_of(registry.motions.entities.back());

  while (!registry.deathTimers.entities.empty())
    registry.remove_all_components_of(registry.deathTimers.entities.back());

  while (!registry.spawnZones.entities.empty())
    registry.remove_all_components_of(registry.spawnZones.entities.back());
}

void WorldSystem::show_start_screen() {
  clear_world_entities();
  game_state = GameState::START_SCREEN;
  play_time_ms = 0.f;
  movement_keys = {false, false, false, false};
  show_controls_menu = false;

  createMap({VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f},
            {(float)VIRTUAL_W, (float)VIRTUAL_H}, START_BG_COLOR);
  button_entity =
      createButton(start_button_center, start_button_size, BUTTON_COLOR);

  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  renderer->ui_triangle_draw_calls.clear();
  renderer->ui_sprite_draw_calls.clear();
  Entity screen_state = renderer->get_screen_state_entity();
  if (registry.screenStates.has(screen_state)) {
    registry.screenStates.get(screen_state).darken_screen_factor = 0.f;
  }

  float title_scale = menu_screen_scale(1.2f);
  float title_w = renderer->getTextWidth("One More Flower", title_scale);
  float title_x = (VIRTUAL_W - title_w) / 2.f;
  renderer->text_draw_calls.push_back(
      {"One More Flower", title_x, 180.f, title_scale, {1.f, 1.f, 1.f}});

  float btn_scale = menu_screen_scale(0.7f);
  float btn_w = renderer->getTextWidth("Continue", btn_scale);
  float btn_x = start_button_center.x - btn_w / 2.f;
  float btn_y = start_button_center.y - 10.f;
  renderer->text_draw_calls.push_back(
      {"Continue", btn_x, btn_y, btn_scale, {0.1f, 0.1f, 0.1f}});

  float hint_scale = menu_screen_scale(0.45f);
  float hint_w = renderer->getTextWidth("Press ENTER to choose player", hint_scale);
  float hint_x = start_button_center.x - hint_w / 2.f;
  float hint_y = start_button_center.y + start_button_size.y / 2.f + 30.f;
  renderer->text_draw_calls.push_back(
      {"Press ENTER to choose player", hint_x, hint_y, hint_scale, {0.7f, 0.7f, 0.7f}});
  renderer->text_draw_calls.push_back(
      {"F8: dev skip to tutorial", hint_x - 16.f, hint_y + 30.f,
       menu_screen_scale(0.34f), {0.55f, 0.55f, 0.55f}});
  renderer->text_draw_calls.push_back(
      {"F9: dev skip to first boss", hint_x - 22.f, hint_y + 54.f,
       menu_screen_scale(0.34f), {0.55f, 0.55f, 0.55f}});
  renderer->text_draw_calls.push_back(
      {"F10: forest  F7: winter  F12: cave", hint_x - 60.f, hint_y + 78.f,
       menu_screen_scale(0.34f), {0.55f, 0.55f, 0.55f}});
  renderer->text_draw_calls.push_back(
      {std::string("Num7: Health Buf [") +
           (pending_health_buf ? "ON" : "OFF") + "]",
       hint_x - 18.f, hint_y + 102.f,
       menu_screen_scale(0.34f), {0.55f, 0.55f, 0.55f}});
  renderer->text_draw_calls.push_back(
      {std::string("Num8: Damage Buf [") +
           (pending_damage_buf ? "ON" : "OFF") + "]",
       hint_x - 20.f, hint_y + 126.f,
       menu_screen_scale(0.34f), {0.55f, 0.55f, 0.55f}});
  renderer->text_draw_calls.push_back(
      {std::string("Num9: Gold Buf [") +
           (pending_gold_buf ? "ON" : "OFF") + "]",
       hint_x - 10.f, hint_y + 150.f,
       menu_screen_scale(0.34f), {0.55f, 0.55f, 0.55f}});
}

void WorldSystem::refresh_login_screen() {
  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  renderer->ui_triangle_draw_calls.clear();
  renderer->ui_sprite_draw_calls.clear();

  float title_scale = menu_screen_scale(0.95f);
  float title_w = renderer->getTextWidth("Player Login", title_scale);
  renderer->text_draw_calls.push_back(
      {"Player Login", (VIRTUAL_W - title_w) * 0.5f, 120.f, title_scale,
       {1.f, 1.f, 1.f}});

  const std::string prompt = "Enter player ID";
  renderer->text_draw_calls.push_back(
      {prompt, VIRTUAL_W * 0.5f - 180.f, 220.f, menu_screen_scale(0.48f),
       {0.85f, 0.85f, 0.85f}});

  const std::string displayed_id =
      pending_player_id.empty() ? "_" : pending_player_id + "_";
  renderer->text_draw_calls.push_back(
      {displayed_id, VIRTUAL_W * 0.5f - 180.f, 270.f, menu_screen_scale(0.72f),
       {1.f, 0.95f, 0.55f}});

  const std::string submit_label = "Enter: Resume or Create";
  float submit_scale = menu_screen_scale(0.52f);
  float submit_w = renderer->getTextWidth(submit_label, submit_scale);
  renderer->text_draw_calls.push_back(
      {submit_label, login_button_center.x - submit_w * 0.5f,
       login_button_center.y - 10.f, submit_scale, {0.12f, 0.12f, 0.12f}});

  if (!login_status_message.empty()) {
    float status_scale = menu_screen_scale(0.4f);
    float status_w = renderer->getTextWidth(login_status_message, status_scale);
    renderer->text_draw_calls.push_back(
        {login_status_message, (VIRTUAL_W - status_w) * 0.5f, 350.f, status_scale,
         {0.95f, 0.7f, 0.55f}});
  }

  renderer->text_draw_calls.push_back(
      {"ESC: back to title", login_button_center.x - 90.f,
       login_button_center.y + login_button_size.y * 0.5f + 28.f,
       menu_screen_scale(0.34f),
       {0.1f, 0.1f, 0.1f}});
  renderer->text_draw_calls.push_back(
      {"F8: dev skip to tutorial", login_button_center.x - 98.f,
       login_button_center.y + login_button_size.y * 0.5f + 52.f,
       menu_screen_scale(0.32f), {0.1f, 0.1f, 0.1f}});
  renderer->text_draw_calls.push_back(
      {"F9: dev skip to first boss", login_button_center.x - 106.f,
       login_button_center.y + login_button_size.y * 0.5f + 74.f,
       menu_screen_scale(0.32f), {0.1f, 0.1f, 0.1f}});
  renderer->text_draw_calls.push_back(
      {"F10: forest  F7: winter  F12: cave", login_button_center.x - 150.f,
       login_button_center.y + login_button_size.y * 0.5f + 96.f,
       menu_screen_scale(0.31f), {0.1f, 0.1f, 0.1f}});
  renderer->text_draw_calls.push_back(
      {std::string("Num7: Health Buf [") +
           (pending_health_buf ? "ON" : "OFF") + "]",
       login_button_center.x - 92.f,
       login_button_center.y + login_button_size.y * 0.5f + 118.f,
       menu_screen_scale(0.31f), {0.1f, 0.1f, 0.1f}});
  renderer->text_draw_calls.push_back(
      {std::string("Num8: Damage Buf [") +
           (pending_damage_buf ? "ON" : "OFF") + "]",
       login_button_center.x - 100.f,
       login_button_center.y + login_button_size.y * 0.5f + 140.f,
       menu_screen_scale(0.31f), {0.1f, 0.1f, 0.1f}});
  renderer->text_draw_calls.push_back(
      {std::string("Num9: Gold Buf [") +
           (pending_gold_buf ? "ON" : "OFF") + "]",
       login_button_center.x - 78.f,
       login_button_center.y + login_button_size.y * 0.5f + 162.f,
       menu_screen_scale(0.31f), {0.1f, 0.1f, 0.1f}});
}

void WorldSystem::show_login_screen() {
  clear_world_entities();
  game_state = GameState::LOGIN_SCREEN;
  movement_keys = {false, false, false, false};
  show_controls_menu = false;

  createMap({VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f},
            {(float)VIRTUAL_W, (float)VIRTUAL_H}, START_BG_COLOR);
  button_entity =
      createButton(login_button_center, login_button_size, BUTTON_COLOR);

  Entity screen_state = renderer->get_screen_state_entity();
  if (registry.screenStates.has(screen_state)) {
    registry.screenStates.get(screen_state).darken_screen_factor = 0.f;
  }

  refresh_login_screen();
}

void WorldSystem::try_login_with_player_id() {
  pending_player_id = normalize_player_id(pending_player_id);
  if (pending_player_id.empty()) {
    login_status_message = "Player ID cannot be empty";
    refresh_login_screen();
    return;
  }

  const bool existing =
      std::find(known_player_ids.begin(), known_player_ids.end(),
                pending_player_id) != known_player_ids.end();
  load_player_profile(pending_player_id);

  if (!existing) {
    current_player_id = pending_player_id;
    if (std::find(known_player_ids.begin(), known_player_ids.end(),
                  current_player_id) == known_player_ids.end()) {
      known_player_ids.push_back(current_player_id);
      std::sort(known_player_ids.begin(), known_player_ids.end());
    }
    login_status_message = "Created new world for " + current_player_id;
  } else {
    login_status_message = "Loaded " + current_player_id;
  }

  std::vector<std::string> applied_bufs;
  std::vector<std::string> already_claimed_bufs;
  if (pending_health_buf) {
    if (saved_progression.health_buf_claimed) {
      already_claimed_bufs.push_back("Health Buf");
    } else {
      grant_health_buf();
      applied_bufs.push_back("Health Buf");
    }
  }
  if (pending_damage_buf) {
    if (saved_progression.damage_buf_claimed) {
      already_claimed_bufs.push_back("Damage Buf");
    } else {
      grant_damage_buf();
      applied_bufs.push_back("Damage Buf");
    }
  }
  if (pending_gold_buf) {
    if (saved_progression.gold_buf_claimed) {
      already_claimed_bufs.push_back("Gold Buf");
    } else {
      grant_gold_buf();
      applied_bufs.push_back("Gold Buf");
    }
  }

  if (!applied_bufs.empty() || !already_claimed_bufs.empty()) {
    auto join_names = [](const std::vector<std::string>& names) {
      std::string result;
      for (size_t i = 0; i < names.size(); ++i) {
        if (i > 0) {
          result += i + 1 == names.size() ? " and " : ", ";
        }
        result += names[i];
      }
      return result;
    };

    std::string suffix;
    if (!applied_bufs.empty()) {
      suffix = " | Granted " + join_names(applied_bufs);
    }
    if (!already_claimed_bufs.empty()) {
      suffix += " | Already claimed " + join_names(already_claimed_bufs);
    }
    login_status_message += suffix;
  }

  pending_health_buf = false;
  pending_damage_buf = false;
  pending_gold_buf = false;
  persist_game_progress();

  const int tutorial_biome_index = level_manager.tutorial_biome_index();
  if (!existing && tutorial_biome_index >= 0) {
    level_manager.set_biome(tutorial_biome_index);
  } else {
    level_manager.set_biome(level_manager.crossroad_biome_index());
  }
  start_game();
}

void WorldSystem::show_controls_page() {
  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  renderer->ui_triangle_draw_calls.clear();
  renderer->ui_sprite_draw_calls.clear();
  game_state = GameState::CONTROLS;
  movement_keys = {false, false, false, false};
  show_minimap_expanded = false;
  hide_minimap = false;

  float title_scale = menu_screen_scale(0.9f);
  float title_w = renderer->getTextWidth("Controls", title_scale);
  float title_x = (VIRTUAL_W - title_w) / 2.f;
  renderer->text_draw_calls.push_back({"Controls", title_x, 80.f, title_scale, {1.f, 1.f, 1.f}});

  const float key_x = VIRTUAL_W * 0.5f - 220.f;
  const float val_x = VIRTUAL_W * 0.5f + 20.f;
  const float row_h = 38.f;
  float y = 160.f;
  const float s = menu_screen_scale(0.48f);
  const vec3 key_col = {1.f, 0.95f, 0.3f};
  const vec3 val_col = {0.88f, 0.88f, 0.88f};

  auto row = [&](const std::string& k, const std::string& v) {
    renderer->text_draw_calls.push_back({k, key_x, y, s, key_col});
    renderer->text_draw_calls.push_back({v, val_x, y, s, val_col});
    y += row_h;
  };

  row("WASD",        "Move");
  row("Left click",   "Swing sword toward cursor");
  row("Right click",  "Use selected offhand weapon");
  row("Q",            "Cycle shield, bow, and boomerang");
  row("SPACE",       "Open player login");
  row("F",           "Toggle FPS display");
  row("C",           "Controls menu in gameplay");
  row("ESC",         "Quit");

  float close_scale = menu_screen_scale(0.42f);
  float close_w = renderer->getTextWidth("Press C to close", close_scale);
  float close_x = (VIRTUAL_W - close_w) / 2.f;
  renderer->text_draw_calls.push_back({"Press C to close", close_x, y + 18.f, close_scale, {0.55f, 0.55f, 0.55f}});
}

void WorldSystem::show_end_screen(const std::string& title,
                                  const std::string& subtitle) {
  clear_world_entities();
  renderer->hp_bar_draw_calls.clear();
  renderer->text_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  renderer->ui_triangle_draw_calls.clear();
  renderer->ui_sprite_draw_calls.clear();
  Entity screen_state = renderer->get_screen_state_entity();
  if (registry.screenStates.has(screen_state)) {
    registry.screenStates.get(screen_state).darken_screen_factor = 0.f;
  }
  game_state = GameState::END_SCREEN;
  end_screen_title = title;
  end_screen_subtitle = subtitle;
  movement_keys = {false, false, false, false};

  createMap({VIRTUAL_W * 0.5f, VIRTUAL_H * 0.5f},
            {(float)VIRTUAL_W, (float)VIRTUAL_H}, END_BG_COLOR);
  renderer->text_draw_calls.push_back({end_screen_title,
                                       VIRTUAL_W * 0.5f,
                                       VIRTUAL_H * 0.5f,
                                       menu_screen_scale(0.7f),
                                       {0.7f, 0.7f, 0.7f}});
  if (!end_screen_subtitle.empty()) {
    renderer->text_draw_calls.push_back({end_screen_subtitle,
                                         VIRTUAL_W * 0.5f,
                                         VIRTUAL_H * 0.5f + 48.f,
                                         menu_screen_scale(0.38f),
                                         {0.78f, 0.78f, 0.78f}});
  }
}

void WorldSystem::start_game() {
  const GameState previous_state = game_state;
  clear_world_entities();
  renderer->text_draw_calls.clear();
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  renderer->ui_triangle_draw_calls.clear();
  renderer->ui_sprite_draw_calls.clear();
  renderer->stopScreenShake();
  game_state = GameState::PLAYING;
  play_time_ms = 0.f;
  movement_keys = {false, false, false, false};
  const bool preserve_tutorial_escort =
      level_manager.current_biome().is_tutorial && tutorial.lesson.escort_active;
  const bool preserve_tutorial_boar_hint =
      level_manager.current_biome().is_tutorial && tutorial.boar_dodge_hint_shown;
  exit_transition_active = false;
  exit_transition_ms = 0.f;
  exit_transition_target_level = -1;
  exit_transition_target_map_id.clear();
  tutorial = TutorialState{};
  final_ending = FinalEndingState{};
  end_screen_title = "Game Over";
  end_screen_subtitle.clear();
  if (area_runtime_state["tutorial"].tutorial_intro_seen) {
      tutorial.lesson.escort_active = true;
  }
  if (preserve_tutorial_escort) {
    tutorial.lesson.stage = TutorialLessonStage::COMPLETE;
    tutorial.lesson.exit_unlocked = true;
    tutorial.lesson.escort_active = true;
  }
  if (preserve_tutorial_boar_hint) {
    tutorial.boar_dodge_hint_shown = true;
  }
  cutscene = CutsceneState{};
  boss_death = BossDeathState{};
  reward_popup = RewardPopupState{};
  dialogue_runner.reset();
  pending_biome_travel_id.clear();

  vec2 resume_spawn_pos = {0.f, 0.f};
  if ((previous_state == GameState::START_SCREEN ||
       previous_state == GameState::LOGIN_SCREEN) &&
      should_resume_saved_run &&
      has_saved_resume_state && level_manager.set_current_map_id(saved_resume_map_id)) {
    resume_spawn_pos = saved_resume_position;
    next_player_spawn_name.clear();
    should_resume_saved_run = false;
  }

  const BiomeConfig& cfg = level_manager.current_biome();
  current_level_number = cfg.level_number;

  load_current_map();

  if (level_manager.current_map_id() == "town") {
    const TileMap& active_map = tilemap_system.get_map();
    const auto create_boatman_anchor =
        [&](const std::vector<CollisionShape>& shapes) {
          for (const CollisionShape& shape : shapes) {
            if (shape.name != "boat_speak_zone") {
              continue;
            }

            tutorial.boatman_anchor_entity = Entity();
            Motion& anchor_motion =
                registry.motions.emplace(tutorial.boatman_anchor_entity);
            anchor_motion.position = get_shape_center(shape);
            anchor_motion.velocity = {0.f, 0.f};
            anchor_motion.scale = {0.f, 0.f};
            anchor_motion.hitbox_scale = {0.f, 0.f};
            return true;
          }
          return false;
        };
    create_boatman_anchor(active_map.collisions) ||
        create_boatman_anchor(active_map.dialogue_zones) ||
        create_boatman_anchor(active_map.entrances) ||
        create_boatman_anchor(active_map.exits);


    const auto create_blacksmith_anchor =
        [&](const std::vector<CollisionShape>& shapes) {
        if (tutorial.blacksmith_entity.is_valid() &&
            registry.renderRequests.has(tutorial.blacksmith_entity)) {
            return false;
        }
        for (const CollisionShape& shape : shapes) {
            if (shape.name != "blacksmith_interact_range") {
                continue;
            }

            tutorial.blacksmith_entity = Entity();
            Motion& anchor_motion =
                registry.motions.emplace(tutorial.blacksmith_entity);
            anchor_motion.position =
                get_shape_center(shape) + vec2{-24.f, -18.f};
            anchor_motion.velocity = { 0.f, 0.f };
            anchor_motion.scale = { 0.f, 0.f };
            anchor_motion.hitbox_scale = { 0.f, 0.f };
            return true;
        }
        return false;
        };
    create_blacksmith_anchor(active_map.collisions) ||
        create_blacksmith_anchor(active_map.dialogue_zones) ||
        create_blacksmith_anchor(active_map.entrances) ||
        create_blacksmith_anchor(active_map.exits);

    const auto create_merchant_anchor =
        [&](const std::vector<CollisionShape>& shapes) {
        for (const CollisionShape& shape : shapes) {
            if (shape.name != "merchant_interact_range") {
                continue;
            }

            tutorial.merchant_entity = Entity();
            Motion& anchor_motion =
                registry.motions.emplace(tutorial.merchant_entity);
            anchor_motion.position = get_shape_center(shape);
            anchor_motion.velocity = { 0.f, 0.f };
            anchor_motion.scale = { 0.f, 0.f };
            anchor_motion.hitbox_scale = { 0.f, 0.f };
            return true;
        }
        return false;
        };
    create_merchant_anchor(active_map.collisions) ||
        create_merchant_anchor(active_map.dialogue_zones) ||
        create_merchant_anchor(active_map.entrances) ||
        create_merchant_anchor(active_map.exits);

    const auto create_fruit_stand_anchor =
      [&](const std::vector<CollisionShape>& shapes) {
      for (const CollisionShape& shape : shapes) {
        if (shape.name != "fruit_stand_interact_range") {
          continue;
        }

        tutorial.fruit_stand_entity = Entity();
        Motion& anchor_motion =
          registry.motions.emplace(tutorial.fruit_stand_entity);
        anchor_motion.position = get_shape_center(shape);
        anchor_motion.velocity = { 0.f, 0.f };
        anchor_motion.scale = { 0.f, 0.f };
        anchor_motion.hitbox_scale = { 0.f, 0.f };
        return true;
      }
      return false;
      };
    create_fruit_stand_anchor(active_map.collisions) ||
      create_fruit_stand_anchor(active_map.dialogue_zones) ||
      create_fruit_stand_anchor(active_map.entrances) ||
      create_fruit_stand_anchor(active_map.exits);
  }

  vec2 spawn_pos = {0.f, 0.f};
  const TileMap& active_map = tilemap_system.get_map();
  if (resume_spawn_pos.x != 0.f || resume_spawn_pos.y != 0.f) {
    spawn_pos = resume_spawn_pos;
  }
  if (!next_player_spawn_name.empty()) {
    spawn_pos = get_spawn_position_with_fallbacks(active_map,
                                                  next_player_spawn_name);
    next_player_spawn_name.clear();
  }
  if (spawn_pos.x == 0 && spawn_pos.y == 0 &&
      cfg.is_crossroad && !last_crossroad_spawn_entrance_name.empty()) {
    spawn_pos = get_entrance_spawn_by_name(active_map, last_crossroad_spawn_entrance_name);
  }
  if (spawn_pos.x == 0 && spawn_pos.y == 0) {
    spawn_pos = tilemap_system.get_spawn_position("player");
  }
  if (spawn_pos.x == 0 && spawn_pos.y == 0) {
    spawn_pos = get_spawn_position_with_fallbacks(active_map,
                                                  "player_spawn_entrance");
  }
  if (spawn_pos.x == 0 && spawn_pos.y == 0) {
    spawn_pos = {100.f, 100.f};
  }

  player_entity = createPlayer(spawn_pos, PLAYER_RENDER_SIZE);
  if (level_manager.current_map_id() == "town") {
    spawn_town_farm_animals();
  }
  compass_arrow_entity = Entity();
  Motion &arrow_motion = registry.motions.emplace(compass_arrow_entity);
  arrow_motion.position = spawn_pos + vec2{0.f, -24.f};
  arrow_motion.scale = {4.f, 4.f};
  arrow_motion.velocity = {0.f, 0.f};
  arrow_motion.angle = 0.f;
  registry.colors.emplace(compass_arrow_entity, vec3(1.f, 1.f, 1.f));
  registry.renderLayers.emplace(compass_arrow_entity, RenderLayer::TOPMOST);

  if (has_boss_intro_camera_pan(level_manager.current_map_id())) {
    renderer->camera_position = spawn_pos;
    renderer->camera_initialized = true;
  }

  apply_saved_progress_to_player();
  spawn_persisted_companion_pets();
  if (registry.players.has(player_entity) && registry.spriteSheets.has(player_entity)) {
    Player& player = registry.players.get(player_entity);
    displayed_gold = static_cast<float>(player.gold);
    SpriteSheet& ss = registry.spriteSheets.get(player_entity);
    apply_player_cutscene_idle_pose(player, ss, player.attack_aim_dir);
  }
  Entity screen_state = renderer->get_screen_state_entity();
  if (registry.screenStates.has(screen_state)) {
    registry.screenStates.get(screen_state).darken_screen_factor = 0.f;
  }

  const TileMap& tmap = tilemap_system.get_map();
  const vec2 map_center = {
      (tmap.width * tmap.tile_width) * 0.5f,
      (tmap.height * tmap.tile_height) * 0.5f
  };

  spawner_system.initialize_for_map(level_manager.current_enemy_spawns(),
                                    cfg.is_tutorial,
                                    map_center,
                                    level_manager.current_map_display_name());
  try_start_boss_intro();
  try_start_house_intro_cutscene();
  try_start_tutorial_intro_cutscene();
  try_start_tutorial_map_intro_cutscene();

  update_hud_text();
}

void WorldSystem::spawn_town_farm_animals() {
  if (level_manager.current_map_id() != "town") {
    return;
  }

  const TileMap& map = tilemap_system.get_map();
  const SpawnZoneArea* farm_zone =
      find_spawn_zone_by_name(map, "farm_animal_spawn_zone");
  if (farm_zone == nullptr) {
    return;
  }

  const float map_width_px = static_cast<float>(map.width * map.tile_width);
  const float map_height_px = static_cast<float>(map.height * map.tile_height);
  std::vector<vec2> spawned_positions;
  spawned_positions.reserve(TOWN_FARM_ANIMAL_CLUSTER_COUNT +
                            TOWN_FARM_ANIMAL_SCATTER_COUNT);

  auto choose_animal_spec = [&]() -> const FarmAnimalSpawnSpec& {
    float total_weight = 0.f;
    for (const FarmAnimalSpawnSpec& spec : TOWN_FARM_ANIMAL_SPECS) {
      total_weight += spec.weight;
    }

    float pick = uniform_dist(rng) * total_weight;
    for (const FarmAnimalSpawnSpec& spec : TOWN_FARM_ANIMAL_SPECS) {
      if (pick <= spec.weight) {
        return spec;
      }
      pick -= spec.weight;
    }
    return TOWN_FARM_ANIMAL_SPECS.back();
  };

  auto sample_point_in_rect = [&](vec2 min_bound, vec2 max_bound) {
    return vec2{
        min_bound.x + uniform_dist(rng) * std::max(0.f, max_bound.x - min_bound.x),
        min_bound.y + uniform_dist(rng) * std::max(0.f, max_bound.y - min_bound.y),
    };
  };

  auto can_spawn_animal = [&](vec2 position, const FarmAnimalSpawnSpec& spec) {
    const vec2 half_extents = spec.size * 0.22f;
    if (position.x < half_extents.x || position.y < half_extents.y ||
        position.x > map_width_px - half_extents.x ||
        position.y > map_height_px - half_extents.y) {
      return false;
    }

    if (tilemap_system.is_collision_overlap(position, half_extents)) {
      return false;
    }

    for (vec2 other : spawned_positions) {
      if (glm::distance(other, position) < TOWN_FARM_ANIMAL_MIN_SPACING) {
        return false;
      }
    }

    if (registry.motions.has(player_entity)) {
      const vec2 player_pos = registry.motions.get(player_entity).position;
      if (glm::distance(player_pos, position) < 44.f) {
        return false;
      }
    }

    return true;
  };

  auto spawn_animal = [&](const FarmAnimalSpawnSpec& spec, vec2 position,
                          const std::string& source_name) {
    Entity entity = Entity();
    Motion& motion = registry.motions.emplace(entity);
    motion.angle = 0.f;
    motion.velocity = {0.f, 0.f};
    motion.position = position;
    motion.scale = spec.size;
    motion.hitbox_scale = {0.f, 0.f};

    registry.colors.emplace(entity, vec3{1.f, 1.f, 1.f});
    registry.renderRequests.insert(
        entity,
        {spec.texture, EFFECT_ASSET_ID::TEXTURED, GEOMETRY_BUFFER_ID::SPRITE});

    SpriteSheet& ss = registry.spriteSheets.emplace(entity);
    ss.total_rows = 8;
    ss.total_cols = 6;
    ss.row = 0;
    ss.col = 0;
    ss.frame_count = 1;
    ss.frame_time_ms = 1000.f;
    ss.loop = true;
    ss.is_finished = false;

    AmbientCritter& critter = registry.ambientCritters.emplace(entity);
    critter.texture = spec.texture;
    critter.home_center = position;
    critter.roam_half_extents =
        source_name == "farm_animal_spawn_zone" ? vec2{18.f, 14.f}
                                                 : vec2{14.f, 12.f};
    critter.move_goal = position;
    critter.move_speed = spec.move_speed;
    critter.decision_timer_ms = 140.f + uniform_dist(rng) * 900.f;
    critter.animation_timer_ms = uniform_dist(rng) * 600.f;
    critter.total_rows = 8;
    critter.total_cols = 6;
    critter.facing_row = (int)(uniform_dist(rng) * 4.f) % 4;
    critter.uses_interleaved_columns = false;
    critter.use_alt_strip = false;
    critter.moving = false;

    spawned_positions.push_back(position);
  };

  auto spawn_group = [&](int target_count, vec2 min_bound, vec2 max_bound,
                         const std::string& source_name,
                         bool reject_if_in_farm_zone) {
    int spawned = 0;
    int attempts = 0;
    const int max_attempts = target_count * 40;
    while (spawned < target_count && attempts < max_attempts) {
      ++attempts;
      const FarmAnimalSpawnSpec& spec = choose_animal_spec();
      vec2 position = sample_point_in_rect(min_bound, max_bound);
      if (reject_if_in_farm_zone && point_in_spawn_zone(position, *farm_zone)) {
        continue;
      }
      if (!can_spawn_animal(position, spec)) {
        continue;
      }
      spawn_animal(spec, position, source_name);
      ++spawned;
    }
  };

  auto try_spawn_at_position = [&](vec2 position,
                                   const std::string& source_name) {
    for (int attempt = 0; attempt < 16; ++attempt) {
      const FarmAnimalSpawnSpec& spec = choose_animal_spec();
      const vec2 jitter = {
          (uniform_dist(rng) * 2.f - 1.f) * 10.f,
          (uniform_dist(rng) * 2.f - 1.f) * 10.f,
      };
      const vec2 candidate = position + jitter;
      if (!can_spawn_animal(candidate, spec)) {
        continue;
      }
      spawn_animal(spec, candidate, source_name);
      return true;
    }
    return false;
  };

  auto try_spawn_specific_at_position = [&](const FarmAnimalSpawnSpec& spec,
                                            vec2 position,
                                            const std::string& source_name) {
    for (int attempt = 0; attempt < 18; ++attempt) {
      const vec2 jitter = {
          (uniform_dist(rng) * 2.f - 1.f) * 10.f,
          (uniform_dist(rng) * 2.f - 1.f) * 10.f,
      };
      const vec2 candidate = position + jitter;
      if (!can_spawn_animal(candidate, spec)) {
        continue;
      }
      spawn_animal(spec, candidate, source_name);
      return true;
    }
    return false;
  };

  const vec2 cluster_padding = {10.f, 10.f};
  const vec2 cluster_min = farm_zone->position + cluster_padding;
  const vec2 cluster_max = farm_zone->position + farm_zone->size - cluster_padding;

  for (const vec2 anchor : TOWN_FARM_ANIMAL_FARM_ZONE_ANCHORS) {
    const vec2 position =
        farm_zone->position +
        vec2{farm_zone->size.x * anchor.x, farm_zone->size.y * anchor.y};
    try_spawn_at_position(position, "farm_animal_spawn_zone");
  }

  try_spawn_specific_at_position(
      TOWN_FARM_ANIMAL_SPECS[4],
      vec2{188.f, 274.f},
      "town_farm_animals");
  try_spawn_specific_at_position(
      TOWN_FARM_ANIMAL_SPECS[5],
      vec2{340.f, 236.f},
      "town_farm_animals");

  spawn_group(TOWN_FARM_ANIMAL_CLUSTER_COUNT, cluster_min, cluster_max,
              "farm_animal_spawn_zone", false);

  for (const vec2 anchor : TOWN_FARM_ANIMAL_SCATTER_ANCHORS) {
    try_spawn_at_position(anchor, "town_farm_animals");
  }

  const vec2 scatter_padding = {16.f, 16.f};
  const vec2 scatter_min = scatter_padding;
  const vec2 scatter_max = vec2{map_width_px, map_height_px} - scatter_padding;
  spawn_group(TOWN_FARM_ANIMAL_SCATTER_COUNT, scatter_min, scatter_max,
              "town_farm_animals", true);
}

void WorldSystem::spawn_persisted_companion_pets() {
  if (!registry.players.has(player_entity) || !registry.motions.has(player_entity)) {
    return;
  }

  const Player& player = registry.players.get(player_entity);
  const int pet_count = std::clamp(player.tamed_pet_count, 0, 24);
  if (pet_count <= 0) {
    return;
  }

  const vec2 player_pos = registry.motions.get(player_entity).position;
  for (int i = 0; i < pet_count; ++i) {
    const FarmAnimalSpawnSpec& spec = TOWN_FARM_ANIMAL_SPECS[(size_t)i % TOWN_FARM_ANIMAL_SPECS.size()];

    Entity entity = Entity();
    Motion& motion = registry.motions.emplace(entity);
    motion.angle = 0.f;
    motion.velocity = {0.f, 0.f};
    motion.position = player_pos + vec2{6.f + i * 1.5f, 8.f};
    motion.scale = spec.size;
    motion.hitbox_scale = {0.f, 0.f};

    registry.colors.emplace(entity, vec3{1.f, 1.f, 1.f});
    registry.renderRequests.insert(
        entity,
        {spec.texture, EFFECT_ASSET_ID::TEXTURED, GEOMETRY_BUFFER_ID::SPRITE});

    SpriteSheet& ss = registry.spriteSheets.emplace(entity);
    ss.total_rows = 8;
    ss.total_cols = 6;
    ss.row = 0;
    ss.col = 0;
    ss.frame_count = 1;
    ss.frame_time_ms = 1000.f;
    ss.loop = true;
    ss.is_finished = false;

    AmbientCritter& critter = registry.ambientCritters.emplace(entity);
    critter.texture = spec.texture;
    critter.home_center = player_pos;
    critter.roam_half_extents = {0.f, 0.f};
    critter.move_goal = motion.position;
    critter.move_speed = spec.move_speed;
    critter.decision_timer_ms = 0.f;
    critter.animation_timer_ms = uniform_dist(rng) * 500.f;
    critter.total_rows = 8;
    critter.total_cols = 6;
    critter.facing_row = i % 4;
    critter.uses_interleaved_columns = false;
    critter.use_alt_strip = false;
    critter.moving = false;
    critter.tamed = true;
    critter.tamed_follow_slot = i;
  }
}

void WorldSystem::update_ambient_critters(float elapsed_ms) {
  const std::array<int, 4> idle_cols = {0, 1, 2, 3};
  const std::array<int, 6> walk_cols = {0, 1, 2, 3, 4, 5};
  constexpr float TAME_FOLLOW_BASE_RADIUS = 28.f;
  constexpr float TAME_FOLLOW_RADIUS_STEP = 4.f;
  constexpr float TAME_FOLLOW_HYSTERESIS = 6.f;
  constexpr float TAME_FOLLOW_OUTER_MARGIN = 10.f;
  constexpr int TAME_FOLLOW_SLOTS_PER_RING = 6;
  constexpr float TAME_FOLLOW_ANCHOR_DEADZONE = 5.f;
  constexpr int AMBIENT_MAX_PATH_RECALCS_PER_FRAME = 2;

  vec2 player_pos = {0.f, 0.f};
  float player_follow_speed = PLAYER_SPEED * 0.82f;
  if (registry.motions.has(player_entity)) {
    const Motion& player_motion = registry.motions.get(player_entity);
    player_pos = player_motion.position;
    player_follow_speed = std::max(PLAYER_SPEED * 0.82f,
                     glm::length(player_motion.velocity) * 0.82f);
  }

  int path_recalc_budget = AMBIENT_MAX_PATH_RECALCS_PER_FRAME;

  for (Entity entity : registry.ambientCritters.entities) {
    if (!registry.ambientCritters.has(entity) || !registry.motions.has(entity) ||
        !registry.spriteSheets.has(entity) || !registry.renderRequests.has(entity)) {
      continue;
    }

    AmbientCritter& critter = registry.ambientCritters.get(entity);
    Motion& motion = registry.motions.get(entity);
    SpriteSheet& ss = registry.spriteSheets.get(entity);

    vec2 move_dir = {0.f, 0.f};
    vec2 to_goal = critter.move_goal - motion.position;
    if (critter.tamed && registry.motions.has(player_entity)) {
      const vec2 to_player = player_pos - motion.position;
      const float dist_to_player = glm::length(to_player);

      const int slot = std::max(0, critter.tamed_follow_slot);
      const int ring_idx = slot / TAME_FOLLOW_SLOTS_PER_RING;
      const int slot_in_ring = slot % TAME_FOLLOW_SLOTS_PER_RING;
      const float desired_radius =
          TAME_FOLLOW_BASE_RADIUS + ring_idx * TAME_FOLLOW_RADIUS_STEP;
      const float inner_radius = desired_radius - TAME_FOLLOW_HYSTERESIS;
      const float outer_radius = desired_radius + TAME_FOLLOW_OUTER_MARGIN;
      const float angle = (2.f * M_PI * slot_in_ring) /
                          static_cast<float>(TAME_FOLLOW_SLOTS_PER_RING);
      const vec2 anchor = player_pos +
                          vec2{std::cos(angle), std::sin(angle)} * desired_radius;
      const vec2 to_anchor = anchor - motion.position;
      const float dist_to_anchor = glm::length(to_anchor);

      vec2 target_velocity = {0.f, 0.f};
      if (dist_to_player < inner_radius) {
        // Too close to player: hold still to prevent oscillation.
        critter.moving = false;
        critter.path_tiles.clear();
      } else if (dist_to_player > outer_radius ||
                 dist_to_anchor > TAME_FOLLOW_ANCHOR_DEADZONE) {
        move_dir = to_anchor / std::max(dist_to_anchor, 0.01f);
        const float speed_scale =
            dist_to_player > outer_radius ? 1.f : 0.68f;
        target_velocity = move_dir * (player_follow_speed * speed_scale);
        critter.moving = dist_to_anchor > TAME_FOLLOW_ANCHOR_DEADZONE;
      } else {
        critter.moving = false;
        critter.path_tiles.clear();
      }

      if (glm::length(target_velocity) > 0.01f) {
        const vec2 critter_half_extents = glm::abs(motion.scale) * 0.22f;
        const float los_thickness = std::max(2.f, critter_half_extents.x);
        if (tilemap_system.has_line_of_sight(motion.position, anchor,
                                             los_thickness)) {
          critter.path_tiles.clear();
          critter.force_pathfinding = false;
        } else {
          critter.path_recalc_timer_ms -= elapsed_ms;
          const ivec2 target_tile = tilemap_system.world_to_tile(anchor.x, anchor.y);
          if ((critter.path_recalc_timer_ms <= 0.f || critter.force_pathfinding ||
               critter.path_target_tile != target_tile ||
               critter.path_tiles.empty()) &&
              path_recalc_budget > 0) {
            const ivec2 critter_tile =
                tilemap_system.world_to_tile(motion.position.x, motion.position.y);
            critter.path_tiles =
                ambient_astar_path(critter_tile, target_tile, critter_half_extents);
            critter.path_target_tile = target_tile;
            if (critter.path_tiles.empty()) {
              critter.path_recalc_timer_ms = 900.f + (uniform_dist(rng) * 500.f);
            } else {
              critter.path_recalc_timer_ms = 350.f + (uniform_dist(rng) * 250.f);
            }
            critter.force_pathfinding = false;
            path_recalc_budget--;
          }

          if (!critter.path_tiles.empty()) {
            vec2 waypoint = tilemap_system.tile_to_world(
                critter.path_tiles.back().x, critter.path_tiles.back().y);
            vec2 to_waypoint = waypoint - motion.position;
            float d_way = glm::length(to_waypoint);
            if (d_way <= AMBIENT_PATH_WAYPOINT_RADIUS) {
              critter.path_tiles.pop_back();
              if (!critter.path_tiles.empty()) {
                waypoint = tilemap_system.tile_to_world(
                    critter.path_tiles.back().x, critter.path_tiles.back().y);
                to_waypoint = waypoint - motion.position;
                d_way = glm::length(to_waypoint);
              }
            }

            if (d_way > 0.f) {
              target_velocity =
                  (to_waypoint / d_way) * glm::length(target_velocity);
            } else {
              target_velocity = {0.f, 0.f};
            }
          }
        }
      }

      // Smooth velocity updates to avoid rapid direction flips near thresholds.
      motion.velocity = glm::mix(motion.velocity, target_velocity, 0.22f);
      if (glm::length(motion.velocity) < 1.f) {
        motion.velocity = {0.f, 0.f};
      }
      if (glm::length(motion.velocity) > 0.01f) {
        move_dir = glm::normalize(motion.velocity);
      }
    } else {
      critter.decision_timer_ms -= elapsed_ms;
      to_goal = critter.move_goal - motion.position;
      const float dist_to_goal = glm::length(to_goal);
      if (critter.decision_timer_ms <= 0.f ||
          (critter.moving && dist_to_goal <= 4.f)) {
        const bool should_move = uniform_dist(rng) > 0.35f;
        critter.moving = should_move;
        if (should_move) {
          const bool move_horizontally = uniform_dist(rng) > 0.5f;
          const float direction = uniform_dist(rng) > 0.5f ? 1.f : -1.f;
          const float travel =
              6.f + uniform_dist(rng) *
                        (move_horizontally ? critter.roam_half_extents.x
                                           : critter.roam_half_extents.y);
          vec2 candidate = motion.position;
          if (move_horizontally) {
            candidate.x += direction * travel;
            candidate.x =
                std::clamp(candidate.x,
                           critter.home_center.x - critter.roam_half_extents.x,
                           critter.home_center.x + critter.roam_half_extents.x);
          } else {
            candidate.y += direction * travel;
            candidate.y =
                std::clamp(candidate.y,
                           critter.home_center.y - critter.roam_half_extents.y,
                           critter.home_center.y + critter.roam_half_extents.y);
          }
          critter.move_goal = candidate;
          critter.decision_timer_ms = 900.f + uniform_dist(rng) * 1000.f;
        } else {
          critter.move_goal = motion.position;
          critter.decision_timer_ms = 700.f + uniform_dist(rng) * 900.f;
        }
      }

      if (critter.moving) {
        to_goal = critter.move_goal - motion.position;
        const float abs_x = std::abs(to_goal.x);
        const float abs_y = std::abs(to_goal.y);
        if (abs_x > 3.f || abs_y > 3.f) {
          if (abs_x >= abs_y) {
            move_dir.x = to_goal.x >= 0.f ? 1.f : -1.f;
          } else {
            move_dir.y = to_goal.y >= 0.f ? 1.f : -1.f;
          }
        }
      }
      motion.velocity = move_dir * critter.move_speed;
    }

    const vec2 critter_half_extents = glm::abs(motion.scale) * 0.22f;
    const auto collides_at = [&](vec2 position) {
      return tilemap_system.is_collision_overlap(position, critter_half_extents);
    };

    if (glm::length(motion.velocity) > 0.01f) {
      const float step_seconds = elapsed_ms / 1000.f;
      const vec2 proposed_pos = motion.position + motion.velocity * step_seconds;

      if (collides_at(proposed_pos)) {
        const vec2 x_only_pos =
            motion.position + vec2{motion.velocity.x * step_seconds, 0.f};
        const vec2 y_only_pos =
            motion.position + vec2{0.f, motion.velocity.y * step_seconds};

        const bool blocked_x = collides_at(x_only_pos);
        const bool blocked_y = collides_at(y_only_pos);

        if (blocked_x) {
          motion.velocity.x = 0.f;
        }
        if (blocked_y) {
          motion.velocity.y = 0.f;
        }
        if (blocked_x && blocked_y) {
          critter.moving = false;
        }
      }
    }

    if (glm::length(motion.velocity) > 0.01f) {
      critter.facing_row =
          ambient_critter_row_for_dir(glm::normalize(motion.velocity));
    }

    critter.animation_timer_ms += elapsed_ms;
    const bool moving = glm::length(motion.velocity) > 0.5f;
    if (!moving) {
      motion.velocity = {0.f, 0.f};
    }

    const float frame_time_ms = moving ? 150.f : 180.f;
    const int frame_index =
        static_cast<int>(critter.animation_timer_ms / frame_time_ms);

    ss.total_rows = critter.total_rows;
    ss.total_cols = critter.total_cols;
    ss.frame_count = 1;
    ss.frame_time_ms = 1000.f;
    ss.elapsed_time_ms = 0.f;
    ss.loop = true;
    ss.is_finished = false;
    ss.flip_x = false;
    ss.flip_y = false;

    ss.row = (moving ? 0 : 4) + critter.facing_row;
    if (moving) {
      ss.col = walk_cols[frame_index % walk_cols.size()];
    } else {
      ss.col = idle_cols[frame_index % idle_cols.size()];
    }
  }
}

void WorldSystem::load_current_map() {
  current_map_path = level_manager.current_map_path();

  if (!tilemap_system.load_map(current_map_path)) {
    std::cerr << "failed to load map: " << current_map_path << std::endl;
    return;
  }

  if (level_manager.current_map_id() == "town") {
    audioSystem.playMusic("town_background", -1);
  } else if (level_manager.current_biome().is_tutorial &&
             level_manager.current_map_id() != "house") {
    audioSystem.playMusic("tutorial_background", -1);
  } else if (level_manager.current_biome().id == "forest") {
    audioSystem.playMusic("forest_background", -1);
  } else if (level_manager.current_biome().id == "cave") {
    audioSystem.playMusic("cave_background", -1);
  } else if (level_manager.current_biome().id == "winter") {
    audioSystem.playMusic("winter_background", -1);
  } else {
    audioSystem.stopMusic();
  }

  renderer->loadTilesetTextures();
  renderer->loadPlayerTexture();
  renderer->loadEnemyTextures();
  renderer->loadLootTextures();
  renderer->loadItemTextures();
  renderer->loadNpcTextures();
  renderer->loadAmbientCritterTextures();
  renderer->loadPlayerShadowTexture();
  renderer->loadSwordTextures();

  const auto &spawn_zones = tilemap_system.get_map().spawn_zones;
  for (const auto &zone : spawn_zones) {
    createSpawnZone(zone.name, zone.position, zone.size);
  }

  const auto& beacon_hitboxes = tilemap_system.get_map().beacon_hitboxes;
  for (const CollisionShape& beacon_hitbox : beacon_hitboxes) {
    Enemy beacon_data = get_mob_default_stats(EnemyType::HEALING_BEACON);
    beacon_data.tag = level_manager.current_map_display_name();
    beacon_data.color = {0.75f, 0.9f, 1.f};
    const vec2 size = {beacon_hitbox.width, beacon_hitbox.height};
    const vec2 position = {beacon_hitbox.x + beacon_hitbox.width * 0.5f,
                           beacon_hitbox.y + beacon_hitbox.height * 0.5f};
    Entity beacon_entity = createHealingBeacon(position, size, beacon_data.color, beacon_data,
                        beacon_hitbox.name);

    // spawn 3 bosslings
    Enemy bossling_data = get_mob_default_stats(EnemyType::SNOW_GOLEM_BOSSLING);
    bossling_data.tag = level_manager.current_map_display_name();
    bossling_data.color = {0.85f, 0.95f, 1.f};
    const vec2 bossling_size = {56.f, 56.f};
    // 3 guard anchors at cardinal offsets around the beacon
    const vec2 guard_offsets[3] = {
        {-25.f, -25.f}, {25.f, -25.f}, {-25.f, 25.f}
    };
    for (int slot = 0; slot < 3; ++slot) {
      vec2 anchor = position + guard_offsets[slot];
      createSnowGolemBossling(anchor, bossling_size, bossling_data.color,
                              bossling_data, beacon_entity,
                              beacon_hitbox.name, anchor, slot);
    }
  }

  const auto blacksmith_spawns =
      tilemap_system.get_spawns_by_name("blacksmith_spawn_entrance");
  for (const SpawnPoint& spawn : blacksmith_spawns) {
    Entity blacksmith = createBlacksmith(
        {spawn.position.x, spawn.position.y - BLACKSMITH_SIZE.y * 0.5f},
        BLACKSMITH_SIZE);
    if (tutorial.blacksmith_entity.is_valid() &&
        !registry.renderRequests.has(tutorial.blacksmith_entity)) {
      registry.remove_all_components_of(tutorial.blacksmith_entity);
    }
    if (!tutorial.blacksmith_entity.is_valid() ||
        !registry.renderRequests.has(tutorial.blacksmith_entity)) {
      tutorial.blacksmith_entity = blacksmith;
    }
  }

  if (level_manager.current_map_id() == "house") {
    TileMap& map = tilemap_system.mutable_map();
    for (TileLayer& layer : map.layers) {
      if (layer.name != "object_house" || layer.width <= 0 || layer.height <= 0) {
        continue;
      }

      const std::array<std::pair<int, int>, 4> closed_door_tiles = {
          std::pair<int, int>{6 * layer.width + 7, 1402},
          std::pair<int, int>{6 * layer.width + 8, 1403},
          std::pair<int, int>{7 * layer.width + 7, 1419},
          std::pair<int, int>{7 * layer.width + 8, 1420},
      };
      for (const auto& [idx, gid] : closed_door_tiles) {
        if (idx >= 0 && idx < (int)layer.data.size()) {
          layer.data[idx] = gid;
          layer.static_gids[idx] = gid;
        }
      }
      break;
    }
  }

  if (level_manager.current_map_id() == "town") {
    TileMap& map = tilemap_system.mutable_map();
    for (TileLayer& layer : map.layers) {
      if (layer.name != "Objects1") {
        continue;
      }

      for (int idx = 0; idx < static_cast<int>(layer.data.size()); ++idx) {
        const int gid = layer.data[idx];
        if (gid >= 10523 && gid < 10667) {
          layer.static_gids[idx] = gid;
        }
      }
      break;
    }
  }

  if (level_manager.current_map_id() == "house" &&
      area_runtime_state[level_manager.current_biome().id].house_intro_seen) {
    const AreaRuntimeState& tutorial_state =
        area_runtime_state[level_manager.current_biome().id];
    const SpawnPoint* girl_spawn = find_spawn_point("house_intro_girl_talk");
    if (girl_spawn == nullptr) {
      girl_spawn = find_spawn_point("house_intro_girl_exit");
    }
    if (girl_spawn != nullptr) {
      Entity girl = createHouseGirl(girl_spawn->position, CITIZEN1_SIZE);
      tutorial.house_girl_entity = girl;
      if (registry.spriteSheets.has(girl)) {
        SpriteSheet& ss = registry.spriteSheets.get(girl);
        apply_npc_facing_pose(
            ss, tutorial_state.house_intro_seen ? vec2{-1.f, 0.f}
                                                : vec2{0.f, 1.f});
      }
      set_house_girl_animation(false);
    }
  }
}

void WorldSystem::update_player_movement(float elapsed_ms) {
  if (game_state != GameState::PLAYING ||
      !registry.motions.has(player_entity)) {
    return;
  }

  Player &player = registry.players.get(player_entity);
  Motion &motion = registry.motions.get(player_entity);
  const bool bow_aiming =
      registry.bowAttacks.has(player_entity) &&
      registry.bowAttacks.get(player_entity).phase == BowAttackPhase::AIMING;
  const bool shield_raised =
      is_shield_weapon_type(player.projectile) && player.shield_raised;

  if (player.is_dying) {
    motion.velocity = {0.f, 0.f};
    return;
  }

  if (player.is_attacking) {
    return;
  }

  if (registry.knockbacks.has(player_entity)) {
    return;
  }

  if (registry.vineBinds.has(player_entity) &&
      registry.vineBinds.get(player_entity).remaining_ms > 0.f) {
    motion.velocity = {0.f, 0.f};
    motion.is_receiving_input = false;
    return;
  }

  if (registry.dodgeRolls.has(player_entity)) {
    return;
  }

  if (!should_process_player_input()) {
    const bool player_is_scripted_prelude_actor =
        tutorial.intro_prelude.active &&
        tutorial.intro_prelude.actor == DialogueActor::PLAYER;
    if (!cutscene.active && !player_is_scripted_prelude_actor) {
      motion.velocity = {0.f, 0.f};
      motion.is_receiving_input = false;
      if (registry.spriteSheets.has(player_entity)) {
        SpriteSheet &ss = registry.spriteSheets.get(player_entity);
        apply_player_cutscene_idle_pose(player, ss, player.attack_aim_dir);
      }
    }
    return;
  }

  float x_dir = (movement_keys[3] ? 1.f : 0.f) - (movement_keys[2] ? 1.f : 0.f);
  float y_dir = (movement_keys[1] ? 1.f : 0.f) - (movement_keys[0] ? 1.f : 0.f);

  vec2 dir_vec = {x_dir, y_dir};
  bool is_on_ice = tilemap_system.is_on_layer(motion.position, "ice");
  motion.linear_damping = is_on_ice ? ICE_LINEAR_DAMPING : PLAYER_LINEAR_DAMPING;
  const float full_run_speed =
      PLAYER_SPEED * progression_system.get_speed_multiplier(player_entity);
  const float surface_speed_scale =
      is_on_ice ? ICE_SPEED_MULTIPLIER : GROUND_SPEED_MULTIPLIER;
  const float bow_charge_slowdown =
      bow_aiming
          ? ease_out_cubic(registry.bowAttacks.get(player_entity).charge_level)
          : 0.f;
  float speed_scale =
      bow_aiming
          ? glm::mix(1.0f, BowAttack::MOVE_SPEED_MULTIPLIER,
                     bow_charge_slowdown)
          : 1.f;
  if (shield_raised) {
    speed_scale *= SHIELD_MOVE_SPEED_MULTIPLIER;
  }
  if (player.shield_exhausted_ms > 0.f) {
    speed_scale *= SHIELD_EXHAUSTED_MOVE_SPEED_MULTIPLIER;
  }

  if (glm::length(dir_vec) > 0.f) {
    dir_vec = glm::normalize(dir_vec);
    motion.is_receiving_input = true;

    if (!bow_aiming && !player.is_attacking && registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);

      if (abs(x_dir) > 0.01f) {
        player.facing_left = (x_dir < 0);
      }

      if (y_dir < 0) {
        ss.row = 1;
        ss.frame_count = 2;
      } else {
        ss.row = 0;
        ss.frame_count = 3;
      }

      ss.flip_x = player.facing_left;
      player.facing_row = ss.row;
    }

    const float target_speed = full_run_speed * surface_speed_scale * speed_scale;
    vec2 target_velocity = dir_vec * target_speed;

    if (is_on_ice) {
      motion.velocity = motion.velocity * (1.f - ICE_ACCEL_FACTOR) + target_velocity * ICE_ACCEL_FACTOR;
    } else {
      motion.velocity = target_velocity;
    }

    if (!player.is_attacking && registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      apply_player_movement_animation(ss, glm::length(motion.velocity),
                                      full_run_speed);
    }
  } else {
    motion.is_receiving_input = false;

    if (!is_on_ice) {
      motion.velocity = {0.f, 0.f};
    }

    if (!player.is_attacking && registry.spriteSheets.has(player_entity)) {
      SpriteSheet &ss = registry.spriteSheets.get(player_entity);
      ss.col = 0;
      ss.frame_count = 1;
    }
  }
}

void WorldSystem::handle_collisions(float elapsed_ms) {
  if (game_state != GameState::PLAYING ||
      !registry.players.has(player_entity)) {
    registry.collisions.clear();
    return;
  }

  if (exit_transition_active) {
    registry.collisions.clear();
    return;
  }

  if (registry.motions.has(player_entity)) {
    const Motion &player_motion = registry.motions.get(player_entity);
    const vec2 player_half =
        abs(player_motion.scale * player_motion.hitbox_scale) * 0.5f;
    const bool tutorial_exit_locked =
        (level_manager.current_map_id() == "tutorialmap0" &&
         tutorial.lesson.stage != TutorialLessonStage::INACTIVE &&
         !tutorial.lesson.exit_unlocked);

    const BiomeConfig& cfg = level_manager.current_biome();
    const MapTransition* transition =
        tutorial_exit_locked
            ? nullptr
            : tilemap_system.get_overlapping_transition(player_motion.position,
                                                        player_half);
    if (transition) {
      const BiomeConfig* target_biome =
          level_manager.biome_for_map_id(transition->to_map_id);
      if (target_biome != nullptr) {
        if (cfg.is_tutorial && !target_biome->is_tutorial) {
          grant_tutorial_steel_sword();
        }
        save_player_progression();
        if (cfg.is_tutorial && !target_biome->is_tutorial) {
          level_manager.set_biome_completed(level_manager.current_biome_index(),
                                            true);
        }
        persist_game_progress();
        int target_biome_index = level_manager.current_biome_index();
        const auto& biomes = level_manager.all_biomes();
        for (int i = 0; i < (int)biomes.size(); ++i) {
          if (&biomes[i] == target_biome) {
            target_biome_index = i;
            break;
          }
        }
        const std::string spawn_name =
            target_biome->is_crossroad
                ? ((transition->name == "prev") ? "player_spawn_entrance_2"
                                                 : "player_spawn_entrance")
                : ((transition->name == "prev") ? "player_spawn_exit"
                                                 : "player_spawn_entrance");
        begin_level_transition(target_biome_index, transition->to_map_id,
                               spawn_name);
        registry.collisions.clear();
        return;
      }
    } else if (!tutorial_exit_locked &&
               tilemap_system.is_exit_overlap(player_motion.position,
                                             player_half)) {
      if (cfg.is_tutorial) {
        grant_tutorial_steel_sword();
      }
      save_player_progression();
      if (cfg.is_tutorial) {
        level_manager.set_biome_completed(level_manager.current_biome_index(),
                                          true);
      }
      last_crossroad_spawn_entrance_name = cfg.crossroad_entrance_name;
      persist_game_progress();
      begin_level_transition(level_manager.crossroad_biome_index());
      registry.collisions.clear();
      return;
    }
  }

  combat_system.handle_enemy_attacks(player_entity, elapsed_ms);
  combat_system.handle_projectile_collisions(player_entity);

  registry.collisions.clear();
}

bool WorldSystem::is_over() const {
  return bool(glfwWindowShouldClose(window));
}

void WorldSystem::triggerHitstop(float duration_ms) {
  hitstop_timer_ms = std::max(hitstop_timer_ms, duration_ms);
}

void WorldSystem::pauseGameplay() {
    pre_pause_state = GameState::PLAYING;
    game_state = GameState::PAUSED;
    movement_keys.fill(false);
    update_player_movement();
}

void WorldSystem::resumeGameplay() {
    game_state = pre_pause_state;
    movement_keys.fill(false);
    update_player_movement();
}

bool WorldSystem::has_overlay() const {
    return show_controls_menu || active_shop_state.open;
}

void WorldSystem::on_key(int key, int, int action, int mod) {
  if (action == GLFW_RELEASE && key == GLFW_KEY_P) {
    if (game_state == GameState::PAUSED && !has_overlay()) {
      resumeGameplay();
      update_hud_text();
    }
  }

  if (action == GLFW_RELEASE && key == GLFW_KEY_ESCAPE) {
    if (game_state == GameState::PLAYING) {
      if (show_minimap_expanded) {
        show_minimap_expanded = false;
        return;
      }
      const bool had_overlay = has_overlay();
      if (!had_overlay) {
        pauseGameplay();
        update_hud_text();
      }
    }
    else if (game_state == GameState::PAUSED && has_overlay()) {
      if (active_shop_state.open) {
        close_active_shop();
        return;
      }
      show_controls_menu = false;
      resumeGameplay();
      update_hud_text();
    }
    else if (game_state == GameState::PAUSED && !has_overlay()) {
      save_player_progression();
      save_resume_state_from_current_run();
      persist_game_progress();
      close_window();
    } else if (game_state == GameState::CONTROLS) {
      if (pre_controls_state == GameState::PLAYING) {
        game_state = GameState::PLAYING;
        update_hud_text();
      } else if (pre_controls_state == GameState::LOGIN_SCREEN) {
        show_login_screen();
      } else {
        show_start_screen();
      }
    } else if (game_state == GameState::LOGIN_SCREEN) {
      show_start_screen();
    } else if (game_state == GameState::START_SCREEN) {
      close_window();
    }
    return;
  }

  if ((key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) &&
      action == GLFW_PRESS) {
    if (game_state == GameState::START_SCREEN) {
      show_login_screen();
      return;
    } else if (game_state == GameState::END_SCREEN) {
      show_start_screen();
      return;
    }
  }

  if (action == GLFW_PRESS &&
      (key == GLFW_KEY_7 || key == GLFW_KEY_8 || key == GLFW_KEY_9 ||
       key == GLFW_KEY_KP_7 || key == GLFW_KEY_KP_8 || key == GLFW_KEY_KP_9) &&
      (game_state == GameState::START_SCREEN ||
       game_state == GameState::LOGIN_SCREEN)) {
    if (key == GLFW_KEY_7 || key == GLFW_KEY_KP_7) {
      toggle_pending_health_buf();
    } else if (key == GLFW_KEY_8 || key == GLFW_KEY_KP_8) {
      toggle_pending_damage_buf();
    } else {
      toggle_pending_gold_buf();
    }
    if (game_state == GameState::LOGIN_SCREEN) {
      refresh_login_screen();
    } else {
      show_start_screen();
    }
    return;
  }

  if ((game_state == GameState::START_SCREEN ||
       game_state == GameState::LOGIN_SCREEN) &&
      action == GLFW_PRESS && key == GLFW_KEY_F8) {
    start_dev_tutorial_skip();
    return;
  }

  if ((game_state == GameState::START_SCREEN ||
       game_state == GameState::LOGIN_SCREEN) &&
      action == GLFW_PRESS && key == GLFW_KEY_F9) {
    start_dev_first_boss_skip();
    return;
  }

  if ((game_state == GameState::START_SCREEN ||
       game_state == GameState::LOGIN_SCREEN) &&
      action == GLFW_PRESS && key == GLFW_KEY_F10) {
    start_dev_forest_boss_skip();
    return;
  }

  if ((game_state == GameState::START_SCREEN ||
       game_state == GameState::LOGIN_SCREEN) &&
      action == GLFW_PRESS && key == GLFW_KEY_F7) {
    start_dev_winter_boss_skip();
    return;
  }

  if ((game_state == GameState::START_SCREEN ||
       game_state == GameState::LOGIN_SCREEN) &&
      action == GLFW_PRESS && key == GLFW_KEY_F12) {
    start_dev_cave_boss_skip();
    return;
  }

  if (game_state == GameState::LOGIN_SCREEN) {
      if (action == GLFW_PRESS || action == GLFW_REPEAT) {
          if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) {
              try_login_with_player_id();
              return;
          }
          if (key == GLFW_KEY_BACKSPACE) {
              if (!pending_player_id.empty()) {
                  pending_player_id.pop_back();
                  login_status_message.clear();
                  refresh_login_screen();
              }
              return;
          }

          const char typed = player_id_char_for_key(key, mod);
          if (typed != '\0' && pending_player_id.size() < 24) {
              pending_player_id.push_back(typed);
              pending_player_id = normalize_player_id(pending_player_id);
              login_status_message.clear();
              refresh_login_screen();
          }
      }
      return;
  }

  if ((game_state == GameState::PLAYING || game_state == GameState::PAUSED) &&
      has_active_tutorial_hint_modal() &&
      action == GLFW_PRESS &&
      (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER ||
       key == GLFW_KEY_SPACE || key == GLFW_KEY_E)) {
    if (is_tutorial_hint_continue_enabled()) {
      dismiss_active_tutorial_hint_modal();
      update_hud_text();
    }
    return;
  }

  if ((game_state == GameState::PLAYING || game_state == GameState::PAUSED) &&
      has_active_tutorial_hint_modal() &&
      (key == GLFW_KEY_W || key == GLFW_KEY_A ||
       key == GLFW_KEY_S || key == GLFW_KEY_D)) {
    const bool pressed = action != GLFW_RELEASE;
    if (key == GLFW_KEY_W)
      movement_keys[0] = pressed;
    else if (key == GLFW_KEY_S)
      movement_keys[1] = pressed;
    else if (key == GLFW_KEY_A)
      movement_keys[2] = pressed;
    else if (key == GLFW_KEY_D)
      movement_keys[3] = pressed;
    update_player_movement();
    return;
  }

  if (key == GLFW_KEY_E && action == GLFW_PRESS && active_shop_state.open) {
    close_active_shop();
    return;
  }

  if (key == GLFW_KEY_E && action == GLFW_PRESS && can_open_blacksmith_shop()) {
    open_shop(ShopKind::BLACKSMITH);
    return;
  }

  if (key == GLFW_KEY_E && action == GLFW_PRESS && can_open_merchant_shop()) {
    if (registry.players.has(player_entity) &&
        !registry.players.get(player_entity).merchant_intro_seen) {
      Player& player = registry.players.get(player_entity);
      player.merchant_intro_seen = true;
      tutorial.context_hint_title = "Merchant";
      tutorial.context_hint_text =
          "Hi! Haven't seen you around. I sell scrolls that make you stronger "
          "and accessories that will grant you extra powers. You can only "
          "equip four accessories at a time though, but I'll keep them safe "
          "for you if you buy more than that.";
      tutorial.context_hint_ms = 600.f;
      tutorial.context_hint_modal = true;
      open_merchant_shop_after_hint = true;
      save_player_progression();
      update_hud_text();
    } else {
      open_shop(ShopKind::MERCHANT);
    }
    return;
  }

  if (key == GLFW_KEY_E && action == GLFW_PRESS && can_open_fruit_stand_shop()) {
    open_shop(ShopKind::FRUIT_STAND);
    return;
  }

  if (key == GLFW_KEY_E && action == GLFW_PRESS && try_start_boat_dialogue()) {
    update_hud_text();
    return;
  }

  const bool tutorial_locks_meta_controls =
      game_state == GameState::PLAYING && level_manager.current_biome().is_tutorial;

  if (key == GLFW_KEY_C && action == GLFW_PRESS) {
    if (tutorial_locks_meta_controls) {
      return;
    }
    if (game_state == GameState::PLAYING || game_state == GameState::PAUSED) {
      show_controls_menu = !show_controls_menu;
      if (show_controls_menu) {
        pauseGameplay();
      }
      else {
        resumeGameplay();
      }
      update_hud_text();
    }
    else if (game_state == GameState::CONTROLS) {
        if (pre_controls_state == GameState::PLAYING) {
            game_state = GameState::PLAYING;
            update_hud_text();
        }
        else if (pre_controls_state == GameState::LOGIN_SCREEN) {
            show_login_screen();
        }
        else if (pre_controls_state == GameState::START_SCREEN) {
            show_start_screen();
        }
        else {
            show_end_screen();
        }
    }
    else {
        pre_controls_state = game_state;
        show_controls_page();
    }
    return;
  }

  if (key == GLFW_KEY_F && action == GLFW_PRESS &&
      ((mod & GLFW_MOD_CONTROL) != 0 || (mod & GLFW_MOD_SUPER) != 0)) {
    toggle_fullscreen();
    return;
  }

  if (key == GLFW_KEY_F && action == GLFW_PRESS) {
    if (tutorial_locks_meta_controls) {
      return;
    }
    show_fps = !show_fps;
    return;
  }

  if (key == GLFW_KEY_G && action == GLFW_PRESS && game_state == GameState::PLAYING) {
    if (tutorial_locks_meta_controls) {
      return;
    }
    if (try_feed_nearby_town_farm_animal()) {
      audioSystem.playSound("pickup");
    }
    return;
  }

  if (key == GLFW_KEY_M && action == GLFW_PRESS && game_state == GameState::PLAYING) {
    if (tutorial_locks_meta_controls) {
      return;
    }
    hide_minimap = false;
    const bool will_expand = !show_minimap_expanded;
    show_minimap_expanded = will_expand;
    update_hud_text();
    return;
  }

  if (key == GLFW_KEY_N && action == GLFW_PRESS &&
      game_state == GameState::PLAYING) {
    if (tutorial_locks_meta_controls) {
      return;
    }
    hide_minimap = !hide_minimap;
    if (hide_minimap) {
      show_minimap_expanded = false;
    }
    update_hud_text();
    return;
  }

  if (cutscene.active && action == GLFW_PRESS &&
      (key == GLFW_KEY_W || key == GLFW_KEY_UP ||
       key == GLFW_KEY_S || key == GLFW_KEY_DOWN)) {
    const DialogueRunnerState& dialogue = dialogue_runner.state();
    const DialogueNode* node = current_dialogue_node();
    const bool fully_revealed =
        dialogue.dialogue_visible_chars >= dialogue.dialogue_text.size();
    if (node != nullptr && fully_revealed &&
        !visible_dialogue_choice_indices(*node).empty() &&
        dialogue.choice_appear_delay_remaining_ms <= 0.f &&
        dialogue.choice_post_confirm_pause_remaining_ms <= 0.f) {
      const int delta =
          (key == GLFW_KEY_W || key == GLFW_KEY_UP) ? -1 : 1;
      if (move_dialogue_choice(delta)) {
        update_hud_text();
      }
      return;
    }
  }

  if (cutscene.active && action == GLFW_PRESS &&
      (key == GLFW_KEY_SPACE || key == GLFW_KEY_ENTER ||
       key == GLFW_KEY_KP_ENTER || key == GLFW_KEY_E)) {
    advance_cutscene();
    return;
  }

  if (key == GLFW_KEY_Q && action == GLFW_PRESS && game_state == GameState::PLAYING &&
      registry.players.has(player_entity)) {
    Player& player = registry.players.get(player_entity);
    if (registry.bowAttacks.has(player_entity)) {
      registry.bowAttacks.remove(player_entity);
    }
    player.is_attacking = false;
    player.shield_raised = false;
    equip_owned_projectile_weapon(
        player, cycle_unlocked_projectile_weapon(player, player.projectile));
    if (registry.spriteSheets.has(player_entity) && registry.motions.has(player_entity)) {
      SpriteSheet& ss = registry.spriteSheets.get(player_entity);
      const vec2 aim = normalized_or(
          mouse_to_world() - registry.motions.get(player_entity).position,
          player.attack_aim_dir);
      apply_player_cutscene_idle_pose(player, ss, aim);
    }
    update_player_movement();
    return;
  }

  //if (key == GLFW_KEY_C && action == GLFW_PRESS) {
  //  if (tutorial_locks_meta_controls) {
  //    return;
  //  }
  //  if (game_state == GameState::CONTROLS) {
  //    if (pre_controls_state == GameState::PLAYING) {
  //      game_state = GameState::PLAYING;
  //      update_hud_text();
  //    } else if (pre_controls_state == GameState::LOGIN_SCREEN) {
  //      show_login_screen();
  //    } else {
  //      show_start_screen();
  //    }
  //  } else if (game_state == GameState::START_SCREEN ||
  //             game_state == GameState::LOGIN_SCREEN ||
  //             game_state == GameState::PLAYING) {
  //    pre_controls_state = game_state;
  //    show_controls_page();
  //  }
  //  return;
  //}

  if (key == GLFW_KEY_MINUS && action == GLFW_PRESS) {
    debugging.in_debug_mode = !debugging.in_debug_mode;
    return;
  }

  if (game_state != GameState::PLAYING) {
    return;
  }

  if (!should_process_player_input()) {
    return;
  }

    if (registry.knockbacks.has(player_entity)) {
    const bool pressed = action != GLFW_RELEASE;
    if (key == GLFW_KEY_W)
      movement_keys[0] = pressed;
    else if (key == GLFW_KEY_S)
      movement_keys[1] = pressed;
    else if (key == GLFW_KEY_A)
      movement_keys[2] = pressed;
    else if (key == GLFW_KEY_D)
      movement_keys[3] = pressed;
    return;
    }

    // SPACE to trigger dodge roll
    if (key == GLFW_KEY_SPACE && action == GLFW_PRESS) {
      if (registry.players.has(player_entity)) {
        Player &player = registry.players.get(player_entity);
        // Can't roll if: dying, attacking, already rolling, or on cooldown
        if (!player.is_dying && !player.is_attacking &&
            !registry.bowAttacks.has(player_entity) &&
            !registry.dodgeRolls.has(player_entity) &&
            !registry.dodgeRollCooldowns.has(player_entity) &&
            !(registry.blizzardSlows.has(player_entity) &&
              registry.blizzardSlows.get(player_entity).remaining_ms > 0.f) &&
            !(registry.vineBinds.has(player_entity) &&
              registry.vineBinds.get(player_entity).remaining_ms > 0.f)) {
          // Need at least one movement key held
          vec2 move_dir = {0.f, 0.f};
          if (movement_keys[0]) move_dir.y -= 1.f;  // W
          if (movement_keys[1]) move_dir.y += 1.f;  // S
          if (movement_keys[2]) move_dir.x -= 1.f;  // A
          if (movement_keys[3]) move_dir.x += 1.f;  // D

          float len = glm::length(move_dir);
          if (len > 0.01f) {
            move_dir /= len;

            DodgeRoll &roll = registry.dodgeRolls.emplace(player_entity);
            roll.direction = move_dir;
            roll.timer_ms = 0.f;
            roll.flicker_timer_ms = 0.f;
            roll.flicker_visible = true;

            // Set roll animation: row 2 for down/horizontal, row 3 for up
            if (registry.spriteSheets.has(player_entity)) {
              SpriteSheet &ss = registry.spriteSheets.get(player_entity);
              ss.row = (move_dir.y < 0.f) ? 3 : 2;  // Roll up or roll down
              ss.col = 0;
              ss.frame_count = (ss.row == 2) ? 4 : 3;  // Roll down has 4 frames, roll up has 3
              ss.frame_time_ms = 110.f;  // 0.11s per frame
              ss.loop = false;
              ss.is_finished = false;
              ss.flip_x = (move_dir.x < 0.f);  // Flip horizontally if rolling left
              player.facing_row = (ss.row == 3) ? 1 : 0;
              player.facing_left = ss.flip_x;
            }

            // Apply roll velocity (160 px/s as per spec)
            if (registry.motions.has(player_entity)) {
              Motion &pm = registry.motions.get(player_entity);
              pm.velocity = move_dir * 120.f;
              pm.linear_damping = 1.75f;  // Reduced damping for slide effect
            }

            audioSystem.playSound("roll");
            if (level_manager.current_biome().is_tutorial && tutorial.has_swung_sword) {
              tutorial.has_rolled = true;
              if (tutorial.lesson.stage == TutorialLessonStage::WAIT_ROLL) {
                tutorial.lesson.roll_count += 1;
              }
            }
          }
        }
      }
      return;
    }

  const bool pressed = action != GLFW_RELEASE;
  if (key == GLFW_KEY_W)
    movement_keys[0] = pressed;
  else if (key == GLFW_KEY_S)
    movement_keys[1] = pressed;
  else if (key == GLFW_KEY_A)
    movement_keys[2] = pressed;
  else if (key == GLFW_KEY_D)
    movement_keys[3] = pressed;

    update_player_movement();
  }

void WorldSystem::on_mouse_move(vec2 mouse_position) {
  int win_w, win_h;
  glfwGetWindowSize(window, &win_w, &win_h);
  mouse_pos_x = mouse_position.x * (float)VIRTUAL_W / (float)win_w;
  mouse_pos_y = mouse_position.y * (float)VIRTUAL_H / (float)win_h;
  if (cutscene.active &&
      update_dialogue_choice_hover({mouse_pos_x, mouse_pos_y})) {
    update_hud_text();
  }
}

bool WorldSystem::is_point_in_start_button(vec2 point) const {
  const vec2 min = start_button_center - start_button_size * 0.5f;
  const vec2 max = start_button_center + start_button_size * 0.5f;
  return point.x >= min.x && point.x <= max.x && point.y >= min.y &&
         point.y <= max.y;
}

vec2 WorldSystem::mouse_to_world() {
    if (game_state != GameState::PLAYING ||
        !registry.players.has(player_entity)) {
        return {0.f, 0.f};
	}

    CameraView camera_view = renderer->getCameraView(renderer->camera_position, CAMERA_ZOOM, true);

    return {
        camera_view.left + (mouse_pos_x / (float)VIRTUAL_W) * (camera_view.right - camera_view.left),
        camera_view.top  + (mouse_pos_y / (float)VIRTUAL_H) * (camera_view.bottom - camera_view.top)
    };
}

bool WorldSystem::try_start_melee_attack(Player& player, Motion& player_motion,
                                         SpriteSheet& ss, vec2 aim) {
  if (registry.dodgeRolls.has(player_entity) ||
      registry.bowAttacks.has(player_entity)) {
    return false;
  }

  if (player.shield_exhausted_ms > 0.f) {
    return false;
  }

  if (player.is_attacking) {
    return false;
  }

  if (registry.weapons.has(player_entity)) {
    Weapon& weapon = registry.weapons.get(player_entity);
    const MeleeWeaponStats stats = get_melee_weapon_stats(player.melee);
    weapon.damage = stats.damage;
    weapon.reach = stats.reach;
    weapon.knockback_force = stats.knockback_force;
    weapon.enchantment = player.melee_enchantment;
  }

  player.is_attacking = true;
  if (level_manager.current_biome().is_tutorial) {
    tutorial.has_swung_sword = true;
    if (tutorial.lesson.stage == TutorialLessonStage::WAIT_SWING) {
      tutorial.lesson.swing_count += 1;
    }
  }
  ss.total_rows = 4;
  ss.total_cols = 4;
  ss.frame_count = 3;
  ss.col = 0;
  ss.loop = false;
  ss.is_finished = false;
  ss.frame_time_ms = 60.f;
  apply_player_aim_pose(player, ss, aim);

  if (registry.swordAttacks.has(player_entity)) return false;
  SwordAttack& attack = registry.swordAttacks.emplace(player_entity);
  attack.phase = AttackPhase::WINDUP;
  attack.phase_timer_ms = 0.f;
  attack.aim_dir = aim;
  attack.hit_triggered = false;

  audioSystem.playSound("whoosh");
  return true;
}

bool WorldSystem::handle_projectile_weapon_press(Player& player,
                                                 Motion& player_motion,
                                                 SpriteSheet& ss, vec2 aim) {
  if (registry.dodgeRolls.has(player_entity) || player.is_attacking ||
      registry.swordAttacks.has(player_entity) ||
      registry.bowAttacks.has(player_entity)) {
    return false;
  }

  switch (player.projectile) {
  case ProjectileWeaponType::NONE:
    return false;
  case ProjectileWeaponType::SHIELD:
  case ProjectileWeaponType::IRON_SHIELD:
  case ProjectileWeaponType::TOWER_SHIELD:
    if (player.shield_exhausted_ms > 0.f || player.shield_charge_ms <= 0.f) {
      return false;
    }
    player.shield_raised = true;
    ss.total_rows = 4;
    ss.total_cols = 4;
    ss.loop = true;
    ss.is_finished = false;
    ss.col = 0;
    ss.frame_time_ms = 140.f;
    ss.frame_count = 1;
    apply_player_aim_pose(player, ss, aim);
    player.is_attacking = false;
    update_player_movement();
    return true;
  case ProjectileWeaponType::WOOD_BOW:
  case ProjectileWeaponType::HUNTERS_BOW:
  case ProjectileWeaponType::LONGBOW:
  case ProjectileWeaponType::WAR_BOW:
  case ProjectileWeaponType::SWIFT_BOW:
  case ProjectileWeaponType::HEAVY_CROSSBOW: {
    const BowWeaponStats bow_stats = get_bow_weapon_stats(player.projectile);
    BowAttack& bow = registry.bowAttacks.emplace(player_entity);
    bow.phase = BowAttackPhase::AIMING;
    bow.timer_ms = 0.f;
    bow.aim_dir = aim;
    bow.charge_time_ms = bow_stats.aim_time_ms;
    bow.min_damage = bow_stats.min_damage;
    bow.max_damage = bow_stats.max_damage;
    bow.min_knockback_force = bow_stats.min_knockback_force;
    bow.max_knockback_force = bow_stats.max_knockback_force;
    bow.min_arrow_speed = bow_stats.min_arrow_speed;
    bow.max_arrow_speed = bow_stats.max_arrow_speed;

    ss.total_rows = 4;
    ss.total_cols = 4;
    ss.loop = true;
    ss.is_finished = false;
    ss.col = 0;
    ss.frame_time_ms = 140.f;
    ss.frame_count = 1;
    apply_player_aim_pose(player, ss, aim);
    player.is_attacking = false;
    update_player_movement();
    return true;
  }
  case ProjectileWeaponType::BOOMERANG:
    {
    BoomerangWeaponStats boomerang_stats = get_boomerang_weapon_stats();
    std::vector<WeaponEnchantmentType> enchantments;
    if (const OwnedProjectileWeapon* owned =
            find_owned_projectile_weapon(player, ProjectileWeaponType::BOOMERANG)) {
      enchantments = owned->enchantments;
    }
    if (enchantments.empty() && player.projectile_enchantment != WeaponEnchantmentType::NONE) {
      enchantments.push_back(player.projectile_enchantment);
    }
    float knockback_mult = 1.f;
    for (WeaponEnchantmentType e : enchantments) {
      knockback_mult *= get_weapon_enchantment_stats(e).knockback_multiplier;
    }
    prune_inactive_boomerangs(player);
    if (player.boomerang_cooldown_ms > 0.f ||
        (int)player.active_boomerangs.size() >= player.boomerang_owned) {
      return false;
    }

    boomerang_stats.knockback_force *= knockback_mult;

    apply_player_aim_pose(player, ss, aim);
    const Entity boomerang = createBoomerangProjectile(
        player_motion.position + aim * boomerang_stats.spawn_offset, aim,
        player_entity, boomerang_stats);
    player.active_boomerangs.push_back(boomerang);
    if (registry.projectiles.has(boomerang)) {
      Projectile& proj = registry.projectiles.get(boomerang);
      proj.enchantment = enchantments.empty() ? WeaponEnchantmentType::NONE : enchantments.front();
      proj.enchantments = enchantments;
    }
    player.boomerang_cooldown_ms = boomerang_stats.cooldown_ms;
    audioSystem.playSound("boomerang");
    return true;
    }
  }

  return false;
}

bool WorldSystem::handle_projectile_weapon_release(Player& player,
                                                   Motion& player_motion,
                                                   SpriteSheet& ss, vec2 aim) {
  (void)player_motion;

  switch (player.projectile) {
  case ProjectileWeaponType::NONE:
  case ProjectileWeaponType::BOOMERANG:
    return false;
  case ProjectileWeaponType::SHIELD:
  case ProjectileWeaponType::IRON_SHIELD:
  case ProjectileWeaponType::TOWER_SHIELD:
    player.shield_raised = false;
    apply_player_aim_pose(player, ss, aim);
    update_player_movement();
    return true;
  case ProjectileWeaponType::WOOD_BOW:
  case ProjectileWeaponType::HUNTERS_BOW:
  case ProjectileWeaponType::LONGBOW:
  case ProjectileWeaponType::WAR_BOW:
  case ProjectileWeaponType::SWIFT_BOW:
  case ProjectileWeaponType::HEAVY_CROSSBOW:
    if (!registry.bowAttacks.has(player_entity)) {
      return false;
    }

    BowAttack& bow = registry.bowAttacks.get(player_entity);
    if (bow.phase != BowAttackPhase::AIMING) {
      return false;
    }

    bow.aim_dir = aim;
    bow.phase = BowAttackPhase::RECOVERY;
    bow.timer_ms = 0.f;
    apply_player_aim_pose(player, ss, aim);
    ss.col = 1;
    ss.elapsed_time_ms = 0.f;
    player.is_attacking = true;
    combat_system.fire_bow(player_entity, bow.aim_dir);
    return true;
  }
}

void WorldSystem::on_mouse_button_pressed(int button, int action, int mods) {
  (void)mods;
  const vec2 screen_point = {mouse_pos_x, mouse_pos_y};

  if (game_state == GameState::START_SCREEN ||
      game_state == GameState::END_SCREEN) {
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS &&
        is_point_in_start_button(screen_point)) {
      if (game_state == GameState::START_SCREEN) {
        show_login_screen();
      } else {
        show_start_screen();
      }
    }
    return;
  }

  if (game_state == GameState::LOGIN_SCREEN) {
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
      const vec2 min = login_button_center - login_button_size * 0.5f;
      const vec2 max = login_button_center + login_button_size * 0.5f;
      if (screen_point.x >= min.x && screen_point.x <= max.x &&
          screen_point.y >= min.y && screen_point.y <= max.y) {
        try_login_with_player_id();
      }
    }
    return;
  }

  if ((game_state == GameState::PLAYING || game_state == GameState::PAUSED) &&
      registry.players.has(player_entity)) {
    if (has_active_tutorial_hint_modal()) {
      if (button == GLFW_MOUSE_BUTTON_LEFT &&
          action == GLFW_PRESS &&
          tutorial_hint_button_hitbox.active &&
          is_tutorial_hint_continue_enabled()) {
        const vec2 min = tutorial_hint_button_hitbox.position - vec2{8.f, 6.f};
        const vec2 max = tutorial_hint_button_hitbox.position +
                         tutorial_hint_button_hitbox.size + vec2{8.f, 6.f};
        if (screen_point.x >= min.x && screen_point.x <= max.x &&
            screen_point.y >= min.y && screen_point.y <= max.y) {
          dismiss_active_tutorial_hint_modal();
          update_hud_text();
        }
      }
      return;
    }

    if (active_shop_state.open) {
      if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
        if (handle_active_shop_click(screen_point)) {
          return;
        }
      }
      return;
    }

    if (cutscene.active) {
      if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
        const DialogueRunnerState& dialogue = dialogue_runner.state();
        const DialogueNode* node = current_dialogue_node();
        const bool fully_revealed =
            dialogue.dialogue_visible_chars >= dialogue.dialogue_text.size();
        if (node != nullptr && fully_revealed &&
            !visible_dialogue_choice_indices(*node).empty() &&
            dialogue.choice_appear_delay_remaining_ms <= 0.f &&
            dialogue.choice_post_confirm_pause_remaining_ms <= 0.f) {
          update_dialogue_choice_hover(screen_point);
          if (dialogue.choice_hover_index >= 0) {
            advance_cutscene();
          }
        } else {
          advance_cutscene();
        }
      }
      return;
    }

    if (!should_process_player_input()) {
      return;
    }

    Player &player = registry.players.get(player_entity);
    if (player.is_dying) return;
    if (!registry.spriteSheets.has(player_entity) ||
        !registry.motions.has(player_entity)) {
      return;
    }

    if (registry.knockbacks.has(player_entity) && action == GLFW_PRESS) {
      return;
    }

    Motion& player_motion = registry.motions.get(player_entity);
    SpriteSheet &ss = registry.spriteSheets.get(player_entity);
    vec2 aim = normalized_or(mouse_to_world() - player_motion.position,
                             player.attack_aim_dir);

    if (button == GLFW_MOUSE_BUTTON_RIGHT) {
      if (action == GLFW_PRESS &&
          handle_projectile_weapon_press(player, player_motion, ss, aim)) {
        return;
      }
      if (action == GLFW_RELEASE &&
          handle_projectile_weapon_release(player, player_motion, ss, aim)) {
        return;
      }
      return;
    }

    if (button == GLFW_MOUSE_BUTTON_MIDDLE && action == GLFW_PRESS) {
      if (!player.boomerang_unlocked) {
        return;
      }
      const ProjectileWeaponType previous_projectile = player.projectile;
      const WeaponEnchantmentType previous_projectile_enchantment =
          player.projectile_enchantment;
      equip_owned_projectile_weapon(player, ProjectileWeaponType::BOOMERANG);
      const bool handled =
          handle_projectile_weapon_press(player, player_motion, ss, aim);
      player.projectile = previous_projectile;
      player.projectile_enchantment = previous_projectile_enchantment;
      if (handled) {
        return;
      }
    }

    if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) {
      return;
    }

    try_start_melee_attack(player, player_motion, ss, aim);
    try_start_melee_attack(player, player_motion, ss, aim);
  }
}

void WorldSystem::draw_blacksmith_shop_ui(const Player& player) const {
  const vec3 shadow_color = {0.f, 0.f, 0.f};
  const vec3 panel_border = {0.16f, 0.12f, 0.08f};
  const vec3 panel_fill = {0.09f, 0.07f, 0.05f};
  const vec3 row_border = {0.28f, 0.2f, 0.1f};
  const vec3 row_fill = {0.15f, 0.11f, 0.07f};
  const vec3 title_color = {0.99f, 0.88f, 0.52f};
  const vec3 text_color = {0.93f, 0.93f, 0.93f};
  const vec3 muted_text = {0.62f, 0.62f, 0.62f};
  const vec3 button_fill = {0.19f, 0.15f, 0.1f};
  const vec3 button_border = {0.88f, 0.72f, 0.36f};
  const vec3 button_text = {0.96f, 0.95f, 0.88f};
  const vec3 disabled_fill = {0.09f, 0.09f, 0.09f};
  const vec3 disabled_border = {0.35f, 0.35f, 0.35f};
  const vec3 disabled_text = {0.55f, 0.55f, 0.55f};

  renderer->ui_rect_draw_calls.push_back(
      {0.f, 0.f, (float)VIRTUAL_W, (float)VIRTUAL_H, {0.f, 0.f, 0.f}, 0.42f});

  const float panel_w = 760.f;
  const float panel_h = 520.f;
  const float panel_x = std::round((VIRTUAL_W - panel_w) * 0.5f);
  const float panel_y = std::round((VIRTUAL_H - panel_h) * 0.5f);
  const float pad = 18.f;
  push_chamfered_rect_calls(renderer, panel_x - 3.f, panel_y - 3.f, panel_w + 6.f,
                            panel_h + 6.f, 7.f, panel_border, 1.f);
  push_chamfered_rect_calls(renderer, panel_x, panel_y, panel_w, panel_h, 6.f,
                            panel_fill, 0.98f);

  append_shadowed_text(renderer, "WEAPONEER", panel_x + pad, panel_y + 12.f, 0.56f,
                       title_color, shadow_color);
  append_shadowed_text(renderer, "Primary: sword   Secondary: shield / bow / boomerang",
                       panel_x + pad, panel_y + 42.f, 0.28f, text_color,
                       shadow_color, {1.5f, 1.5f});

  const std::string gold_text = "Gold: " + std::to_string(player.gold);
  append_shadowed_text(renderer, gold_text, panel_x + panel_w - 136.f, panel_y + 14.f,
                       0.3f, title_color, shadow_color, {1.5f, 1.5f});

  const float close_w = 28.f;
  const float close_h = 22.f;
  const float close_x = panel_x + panel_w - close_w - 10.f;
  const float close_y = panel_y + 8.f;
  push_chamfered_rect_calls(renderer, close_x, close_y, close_w, close_h, 4.f,
                            {0.25f, 0.11f, 0.11f});
  append_shadowed_text(renderer, "X", close_x + 9.f, close_y + 3.f, 0.28f,
                       {1.f, 0.92f, 0.92f}, shadow_color, {1.f, 1.f});
  shop_close_hitbox = {true, {close_x, close_y}, {close_w, close_h}, -1};

  const float tab_y = panel_y + 72.f;
  const auto& tabs = shop_system.get_tabs(ShopKind::BLACKSMITH);
  const float tab_gap = 8.f;
  const float tab_w = (panel_w - 2.f * pad - (tabs.size() - 1) * tab_gap) / tabs.size();
  const float tab_h = 28.f;
  for (size_t i = 0; i < tabs.size(); ++i) {
    const float tab_x = panel_x + pad + i * (tab_w + tab_gap);
    const bool active = active_shop_state.active_tab == tabs[i].type;
    push_chamfered_rect_calls(renderer, tab_x - 1.f, tab_y - 1.f, tab_w + 2.f,
                              tab_h + 2.f, 4.f,
                              active ? button_border : vec3{0.35f, 0.31f, 0.22f});
    push_chamfered_rect_calls(renderer, tab_x, tab_y, tab_w, tab_h, 3.f,
                              active ? button_fill : vec3{0.11f, 0.1f, 0.08f});
    const float text_w = renderer->getTextWidth(tabs[i].label, 0.27f);
    append_shadowed_text(renderer, tabs[i].label,
                         tab_x + (tab_w - text_w) * 0.5f, tab_y + 4.f, 0.27f,
                         active ? button_text : vec3{0.78f, 0.75f, 0.69f},
                         shadow_color, {1.f, 1.f});
    shop_tab_hitboxes[i] = {true, {tab_x, tab_y}, {tab_w, tab_h}, (int)i};
  }

  append_shadowed_text(renderer, "Press E or ESC to close", panel_x + panel_w - 210.f,
                       panel_y + 42.f, 0.22f, muted_text, shadow_color, {1.f, 1.f});

  const float table_x = panel_x + pad;
  const float table_w = panel_w - pad * 2.f;
  const float header_y = panel_y + 112.f;
  const float row_h = 48.f;
  const float icon_size = 24.f;
  const float col_1_x = table_x + 8.f;
  const float col_2_x = table_x + 250.f;
  const float col_3_x = table_x + table_w - 230.f;
  const float col_4_x = table_x + table_w - 125.f;

  auto draw_button = [&](float x, float y, float w, float h, const std::string& label,
                         bool enabled, bool highlight = false) {
    const vec3 fill = enabled ? (highlight ? button_fill : vec3{0.14f, 0.12f, 0.09f})
                              : disabled_fill;
    const vec3 border = enabled ? (highlight ? button_border : vec3{0.58f, 0.49f, 0.31f})
                                : disabled_border;
    const vec3 text = enabled ? button_text : disabled_text;
    push_chamfered_rect_calls(renderer, x - 1.f, y - 1.f, w + 2.f, h + 2.f, 4.f, border);
    push_chamfered_rect_calls(renderer, x, y, w, h, 3.f, fill);
    const float text_w = renderer->getTextWidth(label, 0.24f);
    append_shadowed_text(renderer, label, x + (w - text_w) * 0.5f, y + 4.f, 0.24f,
                         text, shadow_color, {1.f, 1.f});
  };

  if (active_shop_state.active_tab == ShopTabType::SWORDS ||
      active_shop_state.active_tab == ShopTabType::BOOMERANGS ||
      active_shop_state.active_tab == ShopTabType::BOWS ||
      active_shop_state.active_tab == ShopTabType::SHIELDS) {
    append_shadowed_text(renderer, "Weapon", col_1_x, header_y - 8.f, 0.25f,
                         title_color, shadow_color, {1.f, 1.f});
    append_shadowed_text(renderer, "Stats", col_2_x, header_y - 8.f, 0.25f,
                         title_color, shadow_color, {1.f, 1.f});
    if (active_shop_state.active_tab != ShopTabType::BOOMERANGS) {
      append_shadowed_text(renderer, "Enchant", col_3_x, header_y - 8.f, 0.25f,
                           title_color, shadow_color, {1.f, 1.f});
    }
    append_shadowed_text(renderer, "Buy",
                         active_shop_state.active_tab == ShopTabType::BOOMERANGS
                             ? col_3_x
                             : col_4_x + 12.f,
                         header_y - 8.f, 0.25f,
                         title_color, shadow_color, {1.f, 1.f});
  }

  if (active_shop_state.active_tab == ShopTabType::SWORDS) {
    for (size_t i = 0; i < SHOP_SWORD_TYPES.size(); ++i) {
      const float row_y = header_y + 15.f + i * (row_h + 6.f) + 15.f;
      const MeleeWeaponStats stats = get_melee_weapon_stats(SHOP_SWORD_TYPES[i]);
      push_chamfered_rect_calls(renderer, table_x, row_y, table_w, row_h, 4.f, row_fill);
      push_chamfered_rect_calls(renderer, table_x - 1.f, row_y - 1.f, table_w + 2.f,
                                row_h + 2.f, 5.f, row_border, 0.75f);
      renderer->ui_sprite_draw_calls.push_back(
          {col_1_x, row_y + (row_h - icon_size) * 0.5f, icon_size, icon_size,
           melee_weapon_texture(SHOP_SWORD_TYPES[i]), vec3{1.f, 1.f, 1.f}});
      append_shadowed_text(renderer, stats.name, col_1_x + 30.f, row_y + 13.f, 0.27f,
                           text_color, shadow_color, {1.f, 1.f});
      const std::string stats_text = std::to_string(stats.damage) + " dmg, " +
                                     std::to_string((int)std::round(stats.reach)) +
                                     " reach, " +
                                     std::to_string((int)std::round(stats.knockback_force)) +
                                     " kb";
      append_shadowed_text(renderer, stats_text, col_2_x, row_y + 13.f, 0.25f,
                           text_color, shadow_color, {1.f, 1.f});

      const float enchant_w = 90.f;
      const float buy_w = 118.f;
      const float button_y = row_y + 10.f;
      const bool owned = active_shop_state.blacksmith.bought_swords[i];
      draw_button(col_3_x, button_y, enchant_w, 28.f, "Enchant", owned, false);
      shop_secondary_action_hitboxes.push_back(
          {owned, {col_3_x, button_y}, {enchant_w, 28.f}, (int)i});

      const bool equipped = player.melee == SHOP_SWORD_TYPES[i];
      const bool can_buy = !owned && player.gold >= stats.gold_cost;
      const std::string label =
          equipped ? "Equipped"
                   : (owned ? "Equip"
                            : ("Buy " + std::to_string(stats.gold_cost)));
      draw_button(col_4_x, button_y, buy_w, 28.f, label,
                  equipped || owned || can_buy, owned);
      shop_primary_action_hitboxes.push_back(
          {true, {col_4_x, button_y}, {buy_w, 28.f}, (int)i});
    }
    return;
  }

  if (active_shop_state.active_tab == ShopTabType::BOOMERANGS ||
      active_shop_state.active_tab == ShopTabType::BOWS) {
    const float proj_row_h = 52.f;
    for (size_t i = 0; i < SHOP_PROJECTILE_ENTRIES.size(); ++i) {
      const ShopProjectileEntry& entry = SHOP_PROJECTILE_ENTRIES[i];
      const bool show_entry =
          active_shop_state.active_tab == ShopTabType::BOOMERANGS
              ? entry.type == ProjectileWeaponType::BOOMERANG
              : is_bow_weapon_type(entry.type);
      if (!show_entry) {
        continue;
      }
      const int visible_index = active_shop_state.active_tab == ShopTabType::BOOMERANGS
                                    ? 0
                                    : (int)i - 1;
      const float adjusted_row_y =
          header_y + 10.f + visible_index * (proj_row_h + 4.f) + 15.f;
      push_chamfered_rect_calls(renderer, table_x, adjusted_row_y, table_w, proj_row_h, 4.f, row_fill);
      push_chamfered_rect_calls(renderer, table_x - 1.f, adjusted_row_y - 1.f, table_w + 2.f,
                                proj_row_h + 2.f, 5.f, row_border, 0.75f);
      renderer->ui_sprite_draw_calls.push_back(
          {col_1_x, adjusted_row_y + (proj_row_h - icon_size) * 0.5f, icon_size, icon_size,
           projectile_weapon_texture(entry.type), vec3{1.f, 1.f, 1.f}});
      append_shadowed_text(renderer, entry.name, col_1_x + 30.f, adjusted_row_y + 7.f, 0.27f,
                           text_color, shadow_color, {1.f, 1.f});
      append_shadowed_text(renderer, entry.stats_text, col_2_x, adjusted_row_y + 7.f, 0.25f,
                           text_color, shadow_color, {1.f, 1.f});
      append_shadowed_text(renderer, entry.stats_text2, col_2_x, adjusted_row_y + 24.f, 0.25f,
                           muted_text, shadow_color, {1.f, 1.f});

      const float enchant_w = 90.f;
      const float buy_w = 118.f;
      const float button_y = adjusted_row_y + (proj_row_h - 28.f) * 0.5f;
      const bool owned = active_shop_state.blacksmith.bought_projectiles[i];
      const bool allow_enchant = entry.type != ProjectileWeaponType::BOOMERANG;
      if (allow_enchant) {
        draw_button(col_3_x, button_y, enchant_w, 28.f, "Enchant", owned, false);
        shop_secondary_action_hitboxes.push_back(
            {owned, {col_3_x, button_y}, {enchant_w, 28.f}, (int)i + 100});
      }
      const bool equipped = equipped_projectile_for_type(player, entry.type) == entry.type;
      const bool can_buy = !owned && player.gold >= entry.cost;
      const std::string label =
          equipped ? "Equipped"
                   : (owned ? "Equip"
                            : ("Buy " + std::to_string(entry.cost)));
      const float buy_x = allow_enchant ? col_4_x : col_3_x;
      draw_button(buy_x, button_y, buy_w, 28.f, label,
                  equipped || owned || can_buy, owned);
      shop_primary_action_hitboxes.push_back(
          {true, {buy_x, button_y}, {buy_w, 28.f}, (int)i});
    }
    return;
  }

  if (active_shop_state.active_tab == ShopTabType::SHIELDS) {
    const float shield_row_h = 52.f;
    for (size_t i = 0; i < SHOP_SHIELD_ENTRIES.size(); ++i) {
      const ShopProjectileEntry& entry = SHOP_SHIELD_ENTRIES[i];
      const float row_y = header_y + 10.f + (int)i * (shield_row_h + 4.f) + 15.f;
      push_chamfered_rect_calls(renderer, table_x, row_y, table_w, shield_row_h, 4.f, row_fill);
      push_chamfered_rect_calls(renderer, table_x - 1.f, row_y - 1.f, table_w + 2.f,
                                shield_row_h + 2.f, 5.f, row_border, 0.75f);
      renderer->ui_sprite_draw_calls.push_back(
          {col_1_x, row_y + (shield_row_h - icon_size) * 0.5f, icon_size, icon_size,
           projectile_weapon_texture(entry.type), vec3{1.f, 1.f, 1.f}});
      append_shadowed_text(renderer, entry.name, col_1_x + 30.f, row_y + 7.f, 0.27f,
                           text_color, shadow_color, {1.f, 1.f});
      append_shadowed_text(renderer, entry.stats_text, col_2_x, row_y + 7.f, 0.25f,
                           text_color, shadow_color, {1.f, 1.f});
      append_shadowed_text(renderer, entry.stats_text2, col_2_x, row_y + 24.f, 0.25f,
                           muted_text, shadow_color, {1.f, 1.f});

      const float buy_w = 118.f;
      const float button_y = row_y + (shield_row_h - 28.f) * 0.5f;
      const bool owned = active_shop_state.blacksmith.bought_shields[i];
      const bool equipped = equipped_projectile_for_type(player, entry.type) == entry.type;
      const bool can_buy = !owned && (entry.cost == 0 || player.gold >= entry.cost);
      const std::string label =
          equipped ? "Equipped"
                   : (owned ? "Equip"
                            : (entry.cost == 0 ? "Free" : "Buy " + std::to_string(entry.cost)));
      draw_button(col_4_x, button_y, buy_w, 28.f, label,
                  equipped || owned || can_buy, owned);
      shop_primary_action_hitboxes.push_back(
          {true, {col_4_x, button_y}, {buy_w, 28.f}, (int)i});
    }
    return;
  }

  const float enchantments_header_y = header_y + 18.f;

  append_shadowed_text(renderer, "Enchantment", table_x + 8.f, enchantments_header_y - 18.f, 0.25f,
                       title_color, shadow_color, {1.f, 1.f});
  append_shadowed_text(renderer, "Effect", table_x + 270.f, enchantments_header_y - 18.f, 0.25f,
                       title_color, shadow_color, {1.f, 1.f});
  append_shadowed_text(renderer, "Buy", col_4_x + 12.f, enchantments_header_y - 18.f, 0.25f,
                       title_color, shadow_color, {1.f, 1.f});

  std::string target_label = "Weapon";
  if (active_shop_state.blacksmith.enchant_target_kind == ShopWeaponKind::SWORD) {
    const int idx = std::clamp(active_shop_state.blacksmith.enchant_target_index, 0,
                               (int)SHOP_SWORD_TYPES.size() - 1);
    target_label = std::string("Target: ") + get_melee_weapon_stats(SHOP_SWORD_TYPES[idx]).name;
  } else {
    const int idx = std::clamp(active_shop_state.blacksmith.enchant_target_index, 0,
                               (int)SHOP_PROJECTILE_ENTRIES.size() - 1);
    target_label = std::string("Target: ") + SHOP_PROJECTILE_ENTRIES[idx].name;
  }
  append_shadowed_text(renderer, target_label, table_x + 8.f, enchantments_header_y - 2 * 18.f, 0.26f,
                       title_color, shadow_color, {1.f, 1.f});

  if (active_shop_state.blacksmith.enchant_target_kind == ShopWeaponKind::SWORD) {
    const int target_idx = std::clamp(active_shop_state.blacksmith.enchant_target_index, 0,
                                      (int)active_shop_state.blacksmith.sword_enchantments.size() - 1);
    for (size_t i = 0; i < SHOP_SWORD_ENCHANTMENTS.size(); ++i) {
      const float row_y = enchantments_header_y + i * (row_h + 6.f) + 15.f;
      const ShopEnchantmentEntry& entry = SHOP_SWORD_ENCHANTMENTS[i];
      push_chamfered_rect_calls(renderer, table_x, row_y, table_w, row_h, 4.f, row_fill);
      push_chamfered_rect_calls(renderer, table_x - 1.f, row_y - 1.f, table_w + 2.f,
                                row_h + 2.f, 5.f, row_border, 0.75f);
      append_shadowed_text(renderer, entry.name, table_x + 8.f, row_y + 13.f, 0.26f,
                           text_color, shadow_color, {1.f, 1.f});
      append_shadowed_text(renderer, entry.description, table_x + 270.f, row_y + 13.f,
                           0.23f, text_color, shadow_color, {1.f, 1.f});
      const bool owned = active_shop_state.blacksmith.sword_enchantments[target_idx][i];
      const bool can_buy = !owned && player.gold >= entry.cost;
      const std::string label = owned ? "Owned" : ("Buy " + std::to_string(entry.cost));
      draw_button(col_4_x, row_y + 10.f, 92.f, 28.f, label, owned || can_buy, !owned);
      shop_tertiary_action_hitboxes.push_back(
          {true, {col_4_x, row_y + 10.f}, {92.f, 28.f}, (int)i});
    }
    return;
  }

  const int target_idx = std::clamp(active_shop_state.blacksmith.enchant_target_index, 0,
                                    (int)active_shop_state.blacksmith.projectile_enchantments.size() - 1);
  const bool boomerang_target = target_idx == 0;
  for (size_t i = 0; i < SHOP_PROJECTILE_ENCHANTMENTS.size(); ++i) {
    const ShopEnchantmentEntry& entry = SHOP_PROJECTILE_ENCHANTMENTS[i];
    if (entry.boomerang_only && !boomerang_target) continue;
    const float row_y = header_y + i * (row_h + 6.f) + 30.f;
    push_chamfered_rect_calls(renderer, table_x, row_y, table_w, row_h, 4.f, row_fill);
    push_chamfered_rect_calls(renderer, table_x - 1.f, row_y - 1.f, table_w + 2.f,
                              row_h + 2.f, 5.f, row_border, 0.75f);
    append_shadowed_text(renderer, entry.name, table_x + 8.f, row_y + 13.f, 0.26f,
                         text_color, shadow_color, {1.f, 1.f});
    append_shadowed_text(renderer, entry.description, table_x + 270.f, row_y + 13.f,
                         0.23f, text_color, shadow_color, {1.f, 1.f});
    const bool owned = active_shop_state.blacksmith.projectile_enchantments[target_idx][i];
    const bool can_buy = !owned && player.gold >= entry.cost;
    std::string label = owned ? "Owned" : ("Buy " + std::to_string(entry.cost));
    draw_button(col_4_x, row_y + 10.f, 92.f, 28.f, label, owned || can_buy, !owned);
    shop_tertiary_action_hitboxes.push_back(
        {true, {col_4_x, row_y + 10.f}, {92.f, 28.f}, (int)i});
  }
}

void WorldSystem::draw_merchant_shop_ui(const Player& player) const {
  const auto& scroll_items = shop_system.get_scroll_items();
  const auto& fruit_items = shop_system.get_fruit_items();
  const auto& ring_items = shop_system.get_ring_items();
  const auto& necklace_items = shop_system.get_necklace_items();
  const bool is_fruit_stand = active_shop_state.kind == ShopKind::FRUIT_STAND;
  const auto& tabs = shop_system.get_tabs(active_shop_state.kind);
  const vec3 shadow_color = {0.f, 0.f, 0.f};
  const vec3 panel_border = {0.16f, 0.12f, 0.08f};
  const vec3 panel_fill = {0.09f, 0.07f, 0.05f};
  const vec3 row_border = {0.28f, 0.2f, 0.1f};
  const vec3 row_fill = {0.15f, 0.11f, 0.07f};
  const vec3 title_color = {0.99f, 0.88f, 0.52f};
  const vec3 text_color = {0.93f, 0.93f, 0.93f};
  const vec3 muted_text = {0.62f, 0.62f, 0.62f};
  const vec3 button_fill = {0.19f, 0.15f, 0.1f};
  const vec3 button_border = {0.88f, 0.72f, 0.36f};
  const vec3 button_text = {0.96f, 0.95f, 0.88f};
  const vec3 disabled_fill = {0.09f, 0.09f, 0.09f};
  const vec3 disabled_border = {0.35f, 0.35f, 0.35f};
  const vec3 disabled_text = {0.55f, 0.55f, 0.55f};

  renderer->ui_rect_draw_calls.push_back(
      {0.f, 0.f, (float)VIRTUAL_W, (float)VIRTUAL_H, {0.f, 0.f, 0.f}, 0.42f});

  const float panel_w = 760.f;
  const float panel_h = 520.f;
  const float panel_x = std::round((VIRTUAL_W - panel_w) * 0.5f);
  const float panel_y = std::round((VIRTUAL_H - panel_h) * 0.5f);
  const float pad = 18.f;
  push_chamfered_rect_calls(renderer, panel_x - 3.f, panel_y - 3.f, panel_w + 6.f,
                             panel_h + 6.f, 7.f, panel_border, 1.f);
  push_chamfered_rect_calls(renderer, panel_x, panel_y, panel_w, panel_h, 6.f,
                             panel_fill, 0.98f);

  append_shadowed_text(renderer, is_fruit_stand ? "FRUIT STAND" : "MERCHANT",
                        panel_x + pad, panel_y + 12.f, 0.56f,
                        title_color, shadow_color);
  append_shadowed_text(renderer,
                        is_fruit_stand ? "Food for Town Animals" : "Items & Accessories",
                        panel_x + pad, panel_y + 42.f, 0.28f, text_color,
                        shadow_color, {1.5f, 1.5f});

  const std::string silver_text = "Silver: " + std::to_string(player.silver);
  append_shadowed_text(renderer, silver_text, panel_x + panel_w - 156.f, panel_y + 14.f,
                        0.3f, title_color, shadow_color, {1.5f, 1.5f});

  const float close_w = 28.f;
  const float close_h = 22.f;
  const float close_x = panel_x + panel_w - close_w - 10.f;
  const float close_y = panel_y + 8.f;
  push_chamfered_rect_calls(renderer, close_x, close_y, close_w, close_h, 4.f,
                             {0.25f, 0.11f, 0.11f});
  append_shadowed_text(renderer, "X", close_x + 9.f, close_y + 3.f, 0.28f,
                        {1.f, 0.92f, 0.92f}, shadow_color, {1.f, 1.f});
  shop_close_hitbox = {true, {close_x, close_y}, {close_w, close_h}, -1};

  const float tab_y = panel_y + 72.f;
  const float tab_w = 164.f;
  const float tab_h = 28.f;
  const float tab_gap = 10.f;
  for (size_t i = 0; i < tabs.size(); ++i) {
    const float tab_x = panel_x + pad + i * (tab_w + tab_gap);
    const bool active = active_shop_state.active_tab == tabs[i].type;
    push_chamfered_rect_calls(renderer, tab_x - 1.f, tab_y - 1.f, tab_w + 2.f,
                              tab_h + 2.f, 4.f,
                              active ? button_border : vec3{0.35f, 0.31f, 0.22f});
    push_chamfered_rect_calls(renderer, tab_x, tab_y, tab_w, tab_h, 3.f,
                              active ? button_fill : vec3{0.11f, 0.1f, 0.08f});
    const float text_w = renderer->getTextWidth(tabs[i].label, 0.27f);
    append_shadowed_text(renderer, tabs[i].label,
                         tab_x + (tab_w - text_w) * 0.5f, tab_y + 4.f, 0.27f,
                         active ? button_text : vec3{0.78f, 0.75f, 0.69f},
                         shadow_color, {1.f, 1.f});
    shop_tab_hitboxes[i] = {true, {tab_x, tab_y}, {tab_w, tab_h}, (int)i};
  }

  append_shadowed_text(renderer, "Press E or ESC to close", panel_x + panel_w - 220.f,
                       tab_y + 6.f, 0.22f, muted_text, shadow_color, {1.f, 1.f});

  const float table_x = panel_x + pad;
  const float table_w = panel_w - pad * 2.f;
  const float header_y = panel_y + 112.f;
  const float row_h = 48.f;
  const float icon_size = 24.f;
  const float col_1_x = table_x + 8.f;
  const float col_2_x = table_x + 250.f;
  const float col_3_x = table_x + table_w - 125.f;

  auto draw_button = [&](float x, float y, float w, float h, const std::string& label,
                         bool enabled, bool highlight = false) {
    const vec3 fill = enabled ? (highlight ? button_fill : vec3{0.14f, 0.12f, 0.09f})
                              : disabled_fill;
    const vec3 border = enabled ? (highlight ? button_border : vec3{0.58f, 0.49f, 0.31f})
                                : disabled_border;
    const vec3 text = enabled ? button_text : disabled_text;
    push_chamfered_rect_calls(renderer, x - 1.f, y - 1.f, w + 2.f, h + 2.f, 4.f, border);
    push_chamfered_rect_calls(renderer, x, y, w, h, 3.f, fill);
    const float text_w = renderer->getTextWidth(label, 0.24f);
    append_shadowed_text(renderer, label, x + (w - text_w) * 0.5f, y + 4.f, 0.24f,
                         text, shadow_color, {1.f, 1.f});
  };

  append_shadowed_text(renderer, "Item", col_1_x, header_y - 8.f, 0.25f,
                       title_color, shadow_color, {1.f, 1.f});
  append_shadowed_text(renderer,
                       is_fruit_stand ? "Use" : "Effect",
                       col_2_x, header_y - 8.f, 0.25f,
                       title_color, shadow_color, {1.f, 1.f});
  append_shadowed_text(renderer, "Cost (Silver)", col_3_x + 12.f, header_y - 8.f, 0.25f,
                       title_color, shadow_color, {1.f, 1.f});

  if (active_shop_state.active_tab == ShopTabType::RINGS ||
      active_shop_state.active_tab == ShopTabType::NECKLACES) {
    const int equipped_count = shop_system.equipped_accessory_count(player_entity);
    const std::string slot_text = "Equipped: " + std::to_string(equipped_count) + " / 4  —  max 4 accessories";
    append_shadowed_text(renderer, slot_text, col_1_x, panel_y + panel_h - 30.f, 0.4f,
                         muted_text, shadow_color, {1.f, 1.f});
  }

  shop_primary_action_hitboxes.clear();

  // Accessory swap mode: show a "choose which to replace" panel
  if (active_shop_state.accessory_swap_mode) {
    const std::vector<ShopItem>* pending_list =
        active_shop_state.pending_swap_tab == ShopTabType::RINGS
            ? &ring_items
            : &necklace_items;
    const int pidx = active_shop_state.pending_swap_item_idx;
    const std::string pending_name =
        (pidx >= 0 && pidx < (int)pending_list->size())
            ? (*pending_list)[pidx].name
            : "item";

    append_shadowed_text(renderer, "SELECT ACCESSORY TO REPLACE",
                         col_1_x, header_y + 10.f, 0.3f, title_color, shadow_color, {1.f, 1.f});
    append_shadowed_text(renderer, "Equipping: " + pending_name,
                         col_1_x, header_y + 36.f, 0.24f, muted_text, shadow_color, {1.f, 1.f});
    append_shadowed_text(renderer, "(Click an accessory to swap it out)",
                         col_1_x, header_y + 54.f, 0.22f, muted_text, shadow_color, {1.f, 1.f});

    const auto& equipped = player.rings;
    const auto& all_items = shop_system.get_items();
    for (size_t i = 0; i < equipped.size(); ++i) {
      const float row_y = header_y + 82.f + i * (row_h + 6.f);
      const ShopItemType slot_type = equipped[i];
      auto it = std::find_if(all_items.begin(), all_items.end(),
                             [slot_type](const ShopItem& s) { return s.type == slot_type; });
      const std::string slot_name = it != all_items.end() ? it->name : "Unknown";
      const std::string slot_effect = it != all_items.end() ? it->effect : "";

      push_chamfered_rect_calls(renderer, table_x, row_y, table_w, row_h, 4.f, row_fill);
      push_chamfered_rect_calls(renderer, table_x - 1.f, row_y - 1.f, table_w + 2.f,
                                row_h + 2.f, 5.f, row_border, 0.75f);
      append_shadowed_text(renderer, slot_name, col_1_x, row_y + 13.f, 0.27f,
                           text_color, shadow_color, {1.f, 1.f});
      append_shadowed_text(renderer, slot_effect, col_2_x, row_y + 13.f, 0.25f,
                           text_color, shadow_color, {1.f, 1.f});

      const float btn_w = 118.f;
      const float btn_y = row_y + 10.f;
      draw_button(col_3_x, btn_y, btn_w, 28.f, "Replace", true, true);
      shop_primary_action_hitboxes.push_back({true, {col_3_x, btn_y}, {btn_w, 28.f}, (int)i});
    }
    return;
  }

  if (active_shop_state.active_tab == ShopTabType::SCROLLS) {
    auto get_scroll_count = [&](ShopItemType t) {
      if (t == ShopItemType::STRENGTH_SCROLL) return player.scroll_strength_count;
      if (t == ShopItemType::SPEED_SCROLL)    return player.scroll_speed_count;
      if (t == ShopItemType::DEFENSE_SCROLL)  return player.scroll_defense_count;
      if (t == ShopItemType::MAX_HP_SCROLL)   return player.scroll_max_hp_count;
      return 0;
    };
    static constexpr TEXTURE_ASSET_ID SCROLL_TEXTURES[4] = {
        TEXTURE_ASSET_ID::SHOP_SCROLL_1, TEXTURE_ASSET_ID::SHOP_SCROLL_2,
        TEXTURE_ASSET_ID::SHOP_SCROLL_3, TEXTURE_ASSET_ID::SHOP_SCROLL_4};
    for (size_t i = 0; i < scroll_items.size(); ++i) {
      const float row_y = header_y + i * (row_h + 6.f) + 15.f;
      const auto& item = scroll_items[i];
      const int count = get_scroll_count(item.type);
      const int current_cost = ShopSystem::get_scroll_cost(item.cost, count);

      push_chamfered_rect_calls(renderer, table_x, row_y, table_w, row_h, 4.f, row_fill);
      push_chamfered_rect_calls(renderer, table_x - 1.f, row_y - 1.f, table_w + 2.f,
                                row_h + 2.f, 5.f, row_border, 0.75f);
      renderer->ui_sprite_draw_calls.push_back(
          {col_1_x, row_y + (row_h - icon_size) * 0.5f, icon_size, icon_size,
           SCROLL_TEXTURES[i], vec3{1.f, 1.f, 1.f}});
      const std::string name_with_count = item.name + " (" + std::to_string(count) + ")";
      append_shadowed_text(renderer, name_with_count, col_1_x + 30.f, row_y + 13.f, 0.27f,
                           text_color, shadow_color, {1.f, 1.f});
      append_shadowed_text(renderer, item.effect, col_2_x, row_y + 13.f, 0.25f,
                           text_color, shadow_color, {1.f, 1.f});

      const float buy_w = 118.f;
      const float button_y = row_y + 10.f;
      const bool can_buy = player.silver >= current_cost;
      draw_button(col_3_x, button_y, buy_w, 28.f, "Buy " + std::to_string(current_cost), can_buy, true);
      shop_primary_action_hitboxes.push_back({true, {col_3_x, button_y}, {buy_w, 28.f}, (int)i});
    }
  } else if (active_shop_state.active_tab == ShopTabType::PRODUCE) {
    auto texture_for_item = [&](ShopItemType t) {
      if (t == ShopItemType::APPLE) {
        return TEXTURE_ASSET_ID::SHOP_PRODUCE_APPLE;
      }
      if (t == ShopItemType::CARROT) {
        return TEXTURE_ASSET_ID::SHOP_PRODUCE_CARROT;
      }
      if (t == ShopItemType::CORN) {
        return TEXTURE_ASSET_ID::SHOP_PRODUCE_CORN;
      }
      if (t == ShopItemType::STRAWBERRY) {
        return TEXTURE_ASSET_ID::SHOP_PRODUCE_STRAWBERRY;
      }
      return TEXTURE_ASSET_ID::TEXTURE_COUNT;
    };

    auto owned_count = [&](ShopItemType t) {
      if (t == ShopItemType::APPLE) {
        return player.apple_count;
      }
      if (t == ShopItemType::CARROT) {
        return player.carrot_count;
      }
      if (t == ShopItemType::CORN) {
        return player.corn_count;
      }
      if (t == ShopItemType::STRAWBERRY) {
        return player.strawberry_count;
      }
      return 0;
    };

    for (size_t i = 0; i < fruit_items.size(); ++i) {
      const float row_y = header_y + i * (row_h + 6.f) + 15.f;
      const auto& item = fruit_items[i];

      push_chamfered_rect_calls(renderer, table_x, row_y, table_w, row_h, 4.f, row_fill);
      push_chamfered_rect_calls(renderer, table_x - 1.f, row_y - 1.f, table_w + 2.f,
                                row_h + 2.f, 5.f, row_border, 0.75f);
      renderer->ui_sprite_draw_calls.push_back(
          {col_1_x, row_y + (row_h - icon_size) * 0.5f, icon_size, icon_size,
           texture_for_item(item.type), vec3{1.f, 1.f, 1.f}});

      const std::string name_with_count =
          item.name + " (" + std::to_string(owned_count(item.type)) + ")";
      append_shadowed_text(renderer, name_with_count, col_1_x + 30.f, row_y + 13.f,
                           0.27f, text_color, shadow_color, {1.f, 1.f});
      append_shadowed_text(renderer, item.effect, col_2_x, row_y + 13.f, 0.25f,
                           text_color, shadow_color, {1.f, 1.f});

      const float buy_w = 118.f;
      const float button_y = row_y + 10.f;
      const bool can_buy = player.silver >= item.cost;
      draw_button(col_3_x, button_y, buy_w, 28.f,
                  "Buy " + std::to_string(item.cost), can_buy, true);
      shop_primary_action_hitboxes.push_back(
          {true, {col_3_x, button_y}, {buy_w, 28.f}, (int)i});
    }
  } else if (active_shop_state.active_tab == ShopTabType::RINGS) {
    static constexpr TEXTURE_ASSET_ID RING_TEXTURES[4] = {
        TEXTURE_ASSET_ID::SHOP_RING_1, TEXTURE_ASSET_ID::SHOP_RING_2,
        TEXTURE_ASSET_ID::SHOP_RING_4, TEXTURE_ASSET_ID::SHOP_RING_5};
    for (size_t i = 0; i < ring_items.size(); ++i) {
      const float row_y = header_y + i * (row_h + 6.f) + 15.f;
      const auto& item = ring_items[i];
      push_chamfered_rect_calls(renderer, table_x, row_y, table_w, row_h, 4.f, row_fill);
      push_chamfered_rect_calls(renderer, table_x - 1.f, row_y - 1.f, table_w + 2.f,
                                row_h + 2.f, 5.f, row_border, 0.75f);
      renderer->ui_sprite_draw_calls.push_back(
          {col_1_x, row_y + (row_h - icon_size) * 0.5f, icon_size, icon_size,
           RING_TEXTURES[i], vec3{1.f, 1.f, 1.f}});
      append_shadowed_text(renderer, item.name, col_1_x + 30.f, row_y + 13.f, 0.27f,
                           text_color, shadow_color, {1.f, 1.f});
      append_shadowed_text(renderer, item.effect, col_2_x, row_y + 13.f, 0.25f,
                           text_color, shadow_color, {1.f, 1.f});

      const float buy_w = 118.f;
      const float button_y = row_y + 10.f;
      const bool owned = active_shop_state.bought_rings[i];
      const bool equipped = active_shop_state.equipped_rings[i];
      std::string label;
      bool enabled, highlight;
      if (!owned) {
        label = "Buy " + std::to_string(item.cost);
        enabled = player.silver >= item.cost;
        highlight = true;
      } else if (equipped) {
        label = "Equipped";
        enabled = true;
        highlight = false;
      } else {
        label = "Equip";
        enabled = true;
        highlight = true;
      }
      draw_button(col_3_x, button_y, buy_w, 28.f, label, enabled, highlight);
      shop_primary_action_hitboxes.push_back({true, {col_3_x, button_y}, {buy_w, 28.f}, (int)i});
    }
  } else if (active_shop_state.active_tab == ShopTabType::NECKLACES) {
    static constexpr TEXTURE_ASSET_ID NECKLACE_TEXTURES[5] = {
        TEXTURE_ASSET_ID::SHOP_NECKLACE_1, TEXTURE_ASSET_ID::SHOP_NECKLACE_2,
        TEXTURE_ASSET_ID::SHOP_NECKLACE_3, TEXTURE_ASSET_ID::SHOP_NECKLACE_4,
        TEXTURE_ASSET_ID::SHOP_NECKLACE_5};
    for (size_t i = 0; i < necklace_items.size(); ++i) {
      const float row_y = header_y + i * (row_h + 6.f) + 15.f;
      const auto& item = necklace_items[i];
      push_chamfered_rect_calls(renderer, table_x, row_y, table_w, row_h, 4.f, row_fill);
      push_chamfered_rect_calls(renderer, table_x - 1.f, row_y - 1.f, table_w + 2.f,
                                row_h + 2.f, 5.f, row_border, 0.75f);
      renderer->ui_sprite_draw_calls.push_back(
          {col_1_x, row_y + (row_h - icon_size) * 0.5f, icon_size, icon_size,
           NECKLACE_TEXTURES[i], vec3{1.f, 1.f, 1.f}});
      append_shadowed_text(renderer, item.name, col_1_x + 30.f, row_y + 13.f, 0.27f,
                           text_color, shadow_color, {1.f, 1.f});
      append_shadowed_text(renderer, item.effect, col_2_x, row_y + 13.f, 0.25f,
                           text_color, shadow_color, {1.f, 1.f});

      const float buy_w = 118.f;
      const float button_y = row_y + 10.f;
      const bool owned = active_shop_state.bought_necklaces[i];
      const bool equipped = active_shop_state.equipped_necklaces[i];
      std::string label;
      bool enabled, highlight;
      if (!owned) {
        label = "Buy " + std::to_string(item.cost);
        enabled = player.silver >= item.cost;
        highlight = true;
      } else if (equipped) {
        label = "Equipped";
        enabled = true;
        highlight = false;
      } else {
        label = "Equip";
        enabled = true;
        highlight = true;
      }
      draw_button(col_3_x, button_y, buy_w, 28.f, label, enabled, highlight);
      shop_primary_action_hitboxes.push_back({true, {col_3_x, button_y}, {buy_w, 28.f}, (int)i});
    }
  }
}

void WorldSystem::draw_active_shop_ui(const Player& player) const {
  if (active_shop_state.kind == ShopKind::BLACKSMITH) {
    draw_blacksmith_shop_ui(player);
    return;
  }

  if (active_shop_state.kind == ShopKind::MERCHANT ||
      active_shop_state.kind == ShopKind::FRUIT_STAND) {
    draw_merchant_shop_ui(player);
  }
}

void WorldSystem::update_hud_text() const {
  if ((game_state != GameState::PLAYING && game_state != GameState::PAUSED) ||
      !registry.players.has(player_entity)) {
    return;
  }

  const Player &player = registry.players.get(player_entity);
  renderer->text_draw_calls.clear();
  tutorial_hint_button_hitbox = TutorialHintButtonHitbox{};
  renderer->hp_bar_draw_calls.clear();
  renderer->ui_rect_draw_calls.clear();
  renderer->ui_triangle_draw_calls.clear();
  renderer->ui_sprite_draw_calls.clear();
  dialogue_choice_hitboxes.clear();
  shop_primary_action_hitboxes.clear();
  shop_secondary_action_hitboxes.clear();
  shop_tertiary_action_hitboxes.clear();
  for (ShopButtonHitbox& tab_hitbox : shop_tab_hitboxes) {
    tab_hitbox = ShopButtonHitbox{};
  }
  shop_close_hitbox = ShopButtonHitbox{};

  if (cutscene.active) {
    const DialogueRunnerState& dialogue = dialogue_runner.state();
    if (dialogue.dialogue_text.empty()) {
      return;
    }

    const DialogueNode* dialogue_node = current_dialogue_node();
    const vec3 shadow_color = {0.f, 0.f, 0.f};
    const vec3 text_color =
        dialogue_node != nullptr ? dialogue_node->text_color : vec3{0.9f, 0.9f, 0.9f};
    const vec3 bubble_border = {0.1f, 0.1f, 0.1f};
    const vec3 bubble_fill = {0.02f, 0.02f, 0.02f};
    const vec3 response_outline = {1.f, 1.f, 1.f};
    const vec2 ui_shake = renderer->getShakeOffset();

    vec2 anchor_screen = {VIRTUAL_W * 0.5f, 120.f};
    const Entity speaker_entity = resolve_cutscene_actor(dialogue.bubble_anchor_actor);
    if (speaker_entity.is_valid() && registry.motions.has(speaker_entity)) {
      const Motion& motion = registry.motions.get(speaker_entity);
      const float actor_h = std::max(28.f, std::abs(motion.scale.y));
      const float anchor_factor =
          registry.players.has(speaker_entity) ? 0.34f : 0.46f;
      const vec2 world_anchor =
          motion.position + vec2{0.f, -actor_h * anchor_factor};
      anchor_screen = renderer->worldToScreen(world_anchor);
    }
    anchor_screen += ui_shake;

    const float bubble_text_scale = 0.34f;
    const float bubble_padding_x = 14.f;
    const float bubble_padding_y = 12.f;
    const float bubble_max_width = 420.f;
    const float bubble_line_height = 24.f;
    const auto full_bubble_lines =
        wrap_text_lines(renderer, dialogue.dialogue_text, bubble_text_scale,
                        bubble_max_width - bubble_padding_x * 2.f);
    const auto bubble_lines =
        wrap_visible_text_lines(renderer, dialogue.dialogue_text,
                                bubble_text_scale,
                                bubble_max_width - bubble_padding_x * 2.f,
                                adjust_visible_chars_for_emphasis_token(
                                    dialogue.dialogue_text,
                                    std::min(dialogue.dialogue_visible_chars,
                                             dialogue.dialogue_text.size())));
    const bool bubble_is_waiting_to_start =
        dialogue.dialogue_start_delay_remaining_ms > 0.f &&
        dialogue.dialogue_bubble_open_elapsed_ms <= 0.f;
    const float bubble_open_progress =
        dialogue.dialogue_bubble_open_duration_ms <= 0.f
            ? 1.f
            : std::clamp(dialogue.dialogue_bubble_open_elapsed_ms /
                             dialogue.dialogue_bubble_open_duration_ms,
                         0.f, 1.f);
    if (!bubble_is_waiting_to_start) {
      draw_speech_bubble(renderer, anchor_screen, full_bubble_lines, bubble_lines,
                         bubble_text_scale, 68.f, bubble_max_width,
                         bubble_padding_x, bubble_padding_y, bubble_line_height,
                         8.f, 5.f, bubble_border, bubble_fill, text_color,
                         shadow_color, bubble_open_progress);
    }

    const bool fully_revealed =
        dialogue.dialogue_visible_chars >= dialogue.dialogue_text.size();
    if (dialogue_node != nullptr && dialogue_node->reveal_skippable &&
        !fully_revealed && !bubble_is_waiting_to_start &&
        bubble_open_progress >= 1.f) {
      float content_w = 0.f;
      for (const std::string& line : full_bubble_lines) {
        content_w = std::max(
            content_w, renderer->getTextWidth(line, bubble_text_scale));
      }
      const float bubble_width =
          std::clamp(content_w + bubble_padding_x * 2.f, 68.f, bubble_max_width);
      const float bubble_height = std::max(
          68.f, bubble_padding_y * 2.f +
                    bubble_line_height *
                        static_cast<float>(full_bubble_lines.size()));
      const float bubble_x = std::clamp(anchor_screen.x - bubble_width * 0.5f,
                                        8.f,
                                        VIRTUAL_W - bubble_width - 8.f);
      const float bubble_y =
          std::max(8.f, anchor_screen.y - bubble_height - 12.f - 12.f);
      const std::string skip_text = "Enter";
      const float skip_scale = 0.18f;
      const float skip_w = renderer->getTextWidth(skip_text, skip_scale);
      const float skip_x = bubble_x + bubble_width - bubble_padding_x - skip_w - 2.f;
      const float skip_y = bubble_y + bubble_height - bubble_padding_y - 10.f;
      append_shadowed_text(renderer, skip_text, skip_x, skip_y, skip_scale,
                           {0.82f, 0.82f, 0.82f}, shadow_color);
    }
    const std::vector<int> visible_choice_indices =
        dialogue_node != nullptr
            ? visible_dialogue_choice_indices(*dialogue_node)
            : std::vector<int>{};
    if (dialogue_node != nullptr && fully_revealed &&
        dialogue.choice_appear_delay_remaining_ms <= 0.f &&
        dialogue.choice_post_confirm_pause_remaining_ms <= 0.f &&
        !visible_choice_indices.empty()) {
      struct ChoiceLayout {
        std::vector<std::string> lines;
        float height = 0.f;
      };

      const float response_outer_w = 620.f;
      const float response_inner_w = response_outer_w - 8.f;
      const float response_line_h = 24.f;
      const float response_gap = 12.f;
      const float response_padding_y = 10.f;
      const float response_x = (VIRTUAL_W - response_outer_w) * 0.5f + ui_shake.x;
      const int active_choice = dialogue.choice_hover_index >= 0
                                    ? dialogue.choice_hover_index
                                    : dialogue.selected_choice_index;
      std::vector<ChoiceLayout> choice_layouts;
      choice_layouts.reserve(visible_choice_indices.size());
      float total_choice_h = 0.f;

      for (const int choice_index : visible_choice_indices) {
        const DialogueChoice& choice = dialogue_node->choices[choice_index];
        ChoiceLayout layout;
        layout.lines = wrap_text_lines(renderer, choice.text, 0.36f,
                                       response_inner_w - 40.f);
        layout.height = std::max(
            44.f, response_padding_y * 2.f + response_line_h * layout.lines.size());
        total_choice_h += layout.height;
        choice_layouts.push_back(std::move(layout));
      }
      total_choice_h +=
          response_gap * std::max(0, (int)choice_layouts.size() - 1);

      float response_y =
          std::max(24.f, VIRTUAL_H - total_choice_h - 24.f) + ui_shake.y;
      for (size_t i = 0; i < visible_choice_indices.size(); ++i) {
        const int choice_index = visible_choice_indices[i];
        const float reveal_t =
            std::clamp((dialogue.choice_reveal_elapsed_ms -
                        DIALOGUE_CHOICE_ENTRY_STAGGER_MS * static_cast<float>(i)) /
                           DIALOGUE_CHOICE_ENTRY_DURATION_MS,
                       0.f, 1.f);
        if (reveal_t <= 0.f) {
          response_y += choice_layouts[i].height + response_gap;
          continue;
        }

        const float reveal_ease = ease_in_out_smoother(reveal_t);
        const float option_opacity = reveal_ease;
        const bool is_active = choice_index == active_choice;
        const bool is_confirming = choice_index == dialogue.choice_confirm_index;
        const float flicker_phase =
            is_confirming
                ? std::fmod(dialogue.choice_confirm_elapsed_ms,
                            DIALOGUE_CHOICE_CONFIRM_FLICKER_INTERVAL_MS) /
                      DIALOGUE_CHOICE_CONFIRM_FLICKER_INTERVAL_MS
                : 0.f;
        const bool flicker_dim = is_confirming && flicker_phase >= 0.5f;
        const float active_scale =
            is_confirming ? (flicker_dim ? 1.015f : 1.085f)
                          : (is_active ? 1.06f : 1.f);
        const float animated_scale =
            1.f + (active_scale - 1.f) * reveal_ease;
        const float outer_w = response_outer_w * animated_scale;
        const float outer_h = choice_layouts[i].height * animated_scale;
        const float outer_x =
            response_x - (outer_w - response_outer_w) * 0.5f +
            (1.f - reveal_ease) * -DIALOGUE_CHOICE_ENTRY_OFFSET_X;
        const float inner_margin = 4.f;
        const float inner_x = outer_x + inner_margin;
        const float inner_y = response_y + inner_margin;
        const float inner_w = outer_w - inner_margin * 2.f;
        const float inner_h = outer_h - inner_margin * 2.f;
        const float corner = is_active ? 6.f : 5.f;
        const vec3 outline_color =
            is_confirming
                ? (flicker_dim ? vec3{0.44f, 0.44f, 0.44f}
                               : vec3{1.f, 0.98f, 0.8f})
                : (is_active ? response_outline : vec3{0.09f, 0.09f, 0.09f});
        const vec3 inner_fill_color =
            is_confirming
                ? (flicker_dim ? vec3{0.05f, 0.05f, 0.05f}
                               : vec3{0.15f, 0.15f, 0.15f})
                : bubble_fill;
        const vec3 choice_text_color =
            is_confirming
                ? (flicker_dim ? vec3{0.82f, 0.82f, 0.82f}
                               : vec3{1.f, 0.98f, 0.88f})
                : vec3{0.95f, 0.95f, 0.95f};

        push_chamfered_rect_calls(
            renderer, outer_x, response_y, outer_w, outer_h, corner,
            outline_color, option_opacity);
        push_chamfered_rect_calls(renderer, inner_x, inner_y, inner_w, inner_h,
                                  std::max(0.f, corner - 2.f), inner_fill_color,
                                  option_opacity);
        dialogue_choice_hitboxes.push_back(
            {choice_index, {outer_x, response_y}, {outer_w, outer_h}});

        float choice_text_y = std::round(
            response_y + (outer_h - response_line_h * choice_layouts[i].lines.size()) *
                             0.5f -
            2.f);
        for (const std::string& line : choice_layouts[i].lines) {
          const float line_scale = 0.36f;
          const float line_w = renderer->getTextWidth(line, line_scale);
          const float line_x = outer_x + (outer_w - line_w) * 0.5f;
          append_shadowed_text(renderer, line, line_x, choice_text_y, line_scale,
                               choice_text_color, shadow_color,
                               {1.f, 1.f}, option_opacity);
          choice_text_y += response_line_h;
        }

        response_y += choice_layouts[i].height + response_gap;
      }
    }
    return;
  }

  const bool tutorial_hint_overlay_active =
      active_shop_state.open && has_active_tutorial_hint_modal();
  const bool shop_open = active_shop_state.open;
  if (shop_open && !tutorial_hint_overlay_active) {
    draw_active_shop_ui(player);
  }

  if (!shop_open && tutorial.intro_prelude.active && tutorial.intro_prelude.alert_remaining_ms > 0.f &&
      tutorial.blacksmith_entity.is_valid() &&
      registry.motions.has(tutorial.blacksmith_entity)) {
    const Motion& motion = registry.motions.get(tutorial.blacksmith_entity);
    const vec2 alert_anchor =
        renderer->worldToScreen(motion.position + vec2{0.f, -30.f});
    const float box_w = 18.f;
    const float box_h = 18.f;
    const float box_x = std::round(alert_anchor.x - box_w * 0.5f);
    const float box_y = std::round(alert_anchor.y - box_h);
    renderer->ui_rect_draw_calls.push_back(
        {box_x - 2.f, box_y - 2.f, box_w + 4.f, box_h + 4.f, {0.08f, 0.08f, 0.08f}});
    renderer->ui_rect_draw_calls.push_back(
        {box_x, box_y, box_w, box_h, {1.f, 1.f, 1.f}});
      renderer->text_draw_calls.push_back(
        {"!", box_x + 6.f, box_y + 2.f, 0.26f, {0.1f, 0.1f, 0.1f}});
  }

  if (!shop_open && !tutorial.lesson.speech_text.empty() && tutorial.blacksmith_entity.is_valid() &&
      registry.motions.has(tutorial.blacksmith_entity)) {
    const vec3 shadow_color = {0.f, 0.f, 0.f};
    const vec3 bubble_border = {0.1f, 0.1f, 0.1f};
    const vec3 bubble_fill = {0.02f, 0.02f, 0.02f};
    const vec3 text_color = {0.93f, 0.93f, 0.93f};
    const Motion& motion = registry.motions.get(tutorial.blacksmith_entity);
    const float actor_h = std::max(28.f, std::abs(motion.scale.y));
    const vec2 anchor_screen =
        renderer->worldToScreen(motion.position + vec2{0.f, -actor_h * 0.55f});
    const float text_scale = 0.32f;
    const float padding_x = 14.f;
    const float padding_y = 11.f;
    const float max_width = 420.f;
    const float line_height = 23.f;
    const auto bubble_lines = wrap_text_lines(
        renderer, tutorial.lesson.speech_text, text_scale,
        max_width - padding_x * 2.f);
    draw_speech_bubble(renderer, anchor_screen, bubble_lines, bubble_lines,
                       text_scale, 180.f, max_width, padding_x, padding_y,
                       line_height, 8.f, 5.f, bubble_border, bubble_fill,
                       text_color, shadow_color);
  }

  const std::string active_tutorial_hint =
      !tutorial.context_hint_text.empty() ? tutorial.context_hint_text
                                          : tutorial.lesson.hint_text;
  if (!active_tutorial_hint.empty()) {
    const vec3 shadow_color = {0.f, 0.f, 0.f};
    const vec3 panel_border = {0.1f, 0.1f, 0.1f};
    const vec3 panel_fill = {0.02f, 0.02f, 0.02f};
    const vec3 label_color = {1.f, 0.95f, 0.55f};
    const vec3 text_color = {0.92f, 0.92f, 0.92f};
    const float label_scale = 0.26f;
    const float text_scale = 0.28f;
    const float padding_x = 14.f;
    const float padding_y = 12.f;
    const float max_width =
        active_tutorial_hint.size() > 110 ? 420.f : 360.f;
    const float line_height = 20.f;
    const auto hint_lines = wrap_text_lines(
        renderer, active_tutorial_hint, text_scale,
        max_width - padding_x * 2.f);

    const std::string hint_title =
        !tutorial.context_hint_text.empty() ? tutorial.context_hint_title
                                            : "Hint";
    float content_w = renderer->getTextWidth(hint_title, label_scale);
    for (const std::string& line : hint_lines) {
      content_w = std::max(content_w, renderer->getTextWidth(line, text_scale));
    }

    const bool continue_enabled = is_tutorial_hint_continue_enabled();
    const float button_scale = 0.28f;
    const std::string button_label = continue_enabled ? "Continue" : "...";
    const float button_padding_x = 18.f;
    const float button_w =
        renderer->getTextWidth(button_label, button_scale) + button_padding_x * 2.f;
    const float button_h = 28.f;
    const float min_width = 320.f;
    const float panel_w =
        std::clamp(content_w + padding_x * 2.f, min_width, max_width);
    const float panel_h =
        padding_y * 2.f + 16.f + line_height * hint_lines.size() + 48.f;
    const float panel_x = std::round((VIRTUAL_W - panel_w) * 0.5f);
    const bool has_blacksmith_speech =
        !tutorial.lesson.speech_text.empty() &&
        tutorial.blacksmith_entity.is_valid() &&
        registry.motions.has(tutorial.blacksmith_entity);
    const float panel_y = has_blacksmith_speech
                              ? std::round((VIRTUAL_H - panel_h) * 0.58f)
                              : std::round((VIRTUAL_H - panel_h) * 0.32f);
    renderer->ui_rect_draw_calls.push_back(
        {0.f, 0.f, (float)VIRTUAL_W, (float)VIRTUAL_H, {0.f, 0.f, 0.f}, 0.18f});
    push_chamfered_rect_calls(renderer, panel_x + 1.f, panel_y + 2.f,
                              panel_w + 2.f, panel_h + 2.f, 6.f,
                              {0.f, 0.f, 0.f}, 0.18f);
    push_chamfered_rect_calls(renderer, panel_x - 3.f, panel_y - 3.f,
                              panel_w + 6.f, panel_h + 6.f, 5.f,
                              panel_border);
    push_chamfered_rect_calls(renderer, panel_x, panel_y, panel_w, panel_h,
                              4.f, panel_fill, 0.5f);
    append_shadowed_text(renderer, hint_title, panel_x + padding_x,
                         panel_y + padding_y, label_scale, label_color,
                         shadow_color);

    float line_y = panel_y + padding_y + 16.f;
    for (const std::string& line : hint_lines) {
      append_shadowed_text(renderer, line, panel_x + padding_x, line_y,
                           text_scale, text_color, shadow_color);
      line_y += line_height;
    }

    const float button_x = std::round(panel_x + (panel_w - button_w) * 0.5f);
    const float button_y = std::round(panel_y + panel_h - button_h - 12.f);
    const vec3 button_border = continue_enabled ? vec3{0.95f, 0.88f, 0.45f}
                                                : vec3{0.35f, 0.35f, 0.35f};
    const vec3 button_fill = continue_enabled ? vec3{0.16f, 0.16f, 0.16f}
                                              : vec3{0.08f, 0.08f, 0.08f};
    const vec3 button_text = continue_enabled ? vec3{0.96f, 0.96f, 0.9f}
                                              : vec3{0.55f, 0.55f, 0.55f};
    push_chamfered_rect_calls(renderer, button_x - 2.f, button_y - 2.f,
                              button_w + 4.f, button_h + 4.f, 5.f,
                              button_border, 1.f);
    push_chamfered_rect_calls(renderer, button_x, button_y, button_w, button_h,
                              4.f, button_fill, 1.f);
    const float button_text_w = renderer->getTextWidth(button_label, button_scale);
    append_shadowed_text(renderer, button_label,
                         button_x + (button_w - button_text_w) * 0.5f,
                         button_y + 5.f, button_scale, button_text,
                         shadow_color);
    tutorial_hint_button_hitbox = {true, {button_x, button_y}, {button_w, button_h}};
  }

  if (shop_open) {
    return;
  }

  if (reward_popup.active) {
    const vec3 shadow_color = {0.f, 0.f, 0.f};
    const vec3 panel_border = {0.16f, 0.14f, 0.08f};
    const vec3 panel_fill = {0.03f, 0.03f, 0.03f};
    const vec3 panel_inner_fill = {0.08f, 0.065f, 0.04f};
    const vec3 title_color = {1.f, 0.96f, 0.62f};
    const vec3 text_color = {0.95f, 0.93f, 0.88f};
    const vec3 accent_color = {0.9f, 0.74f, 0.28f};
    const float title_scale = 0.34f;
    const float text_scale = 0.28f;
    const float label_scale = 0.22f;
    const float padding_x = 22.f;
    const float padding_y = 18.f;
    const float panel_w = 388.f;
    const float line_height = 20.f;
    const float total_duration_ms =
        reward_popup.total_duration_ms > 0.f ? reward_popup.total_duration_ms
                                             : reward_popup.timer_ms;
    const float shown_ms = total_duration_ms - reward_popup.timer_ms;
    const float enter_t =
        std::clamp(shown_ms / 180.f, 0.f, 1.f);
    const float exit_t =
        std::clamp(reward_popup.timer_ms / 220.f, 0.f, 1.f);
    const float popup_opacity = std::min(ease_out_cubic(enter_t), exit_t);
    const float popup_scale = glm::mix(0.94f, 1.f, ease_out_cubic(enter_t));
    const auto text_lines =
        wrap_text_lines(renderer, reward_popup.text, text_scale, panel_w - padding_x * 2.f);
    const float icon_size = 44.f;
    const float panel_h =
        padding_y * 2.f + 26.f + icon_size + line_height * text_lines.size() + 26.f;
    const float panel_x =
        std::round((VIRTUAL_W - panel_w) * 0.5f - (panel_w * popup_scale - panel_w) * 0.5f);
    const float panel_y =
        std::round((VIRTUAL_H - panel_h) * 0.24f - (panel_h * popup_scale - panel_h) * 0.5f);
    const float scaled_panel_w = panel_w * popup_scale;
    const float scaled_panel_h = panel_h * popup_scale;
    const float icon_pulse =
        1.f + 0.06f * std::sin((total_duration_ms - reward_popup.timer_ms) * 0.012f);
    const float icon_draw_size = icon_size * popup_scale * icon_pulse;
    const float icon_x = std::round(panel_x + (scaled_panel_w - icon_draw_size) * 0.5f);
    const float icon_y = std::round(panel_y + padding_y * popup_scale + 18.f);

    renderer->ui_rect_draw_calls.push_back(
        {0.f, 0.f, (float)VIRTUAL_W, (float)VIRTUAL_H, {0.f, 0.f, 0.f},
         0.2f * popup_opacity});
    push_chamfered_rect_calls(renderer, panel_x + 2.f, panel_y + 3.f,
                              scaled_panel_w + 3.f, scaled_panel_h + 3.f, 7.f,
                              {0.f, 0.f, 0.f}, 0.22f * popup_opacity);
    push_chamfered_rect_calls(renderer, panel_x - 3.f, panel_y - 3.f,
                              scaled_panel_w + 6.f, scaled_panel_h + 6.f, 6.f,
                              panel_border, popup_opacity);
    push_chamfered_rect_calls(renderer, panel_x, panel_y, scaled_panel_w,
                              scaled_panel_h, 5.f, panel_fill,
                              0.92f * popup_opacity);
    push_chamfered_rect_calls(renderer, panel_x + 8.f, panel_y + 8.f,
                              scaled_panel_w - 16.f, scaled_panel_h - 16.f, 4.f,
                              panel_inner_fill, 0.78f * popup_opacity);
    push_chamfered_rect_calls(renderer, panel_x + 14.f, panel_y + 14.f,
                              112.f * popup_scale, 20.f * popup_scale, 4.f,
                              accent_color, 0.95f * popup_opacity);
    append_shadowed_text(renderer, "BOSS REWARD",
                         panel_x + 24.f * popup_scale,
                         panel_y + 16.f * popup_scale, label_scale * popup_scale,
                         {0.12f, 0.09f, 0.04f}, shadow_color,
                         {1.f, 1.f}, popup_opacity);
    if (reward_popup.texture != TEXTURE_ASSET_ID::TEXTURE_COUNT) {
      renderer->ui_sprite_draw_calls.push_back(
          {icon_x, icon_y, icon_draw_size, icon_draw_size, reward_popup.texture,
           vec3{1.f, 1.f, 1.f}});
    }
    const float title_w =
        renderer->getTextWidth(reward_popup.title, title_scale * popup_scale);
    append_shadowed_text(renderer, reward_popup.title,
                         panel_x + (scaled_panel_w - title_w) * 0.5f,
                         icon_y + icon_draw_size + 10.f, title_scale * popup_scale,
                         title_color, shadow_color, {1.f, 1.f}, popup_opacity);
    float line_y = icon_y + icon_draw_size + 36.f * popup_scale;
    for (const std::string& line : text_lines) {
      const float line_w = renderer->getTextWidth(line, text_scale * popup_scale);
      append_shadowed_text(renderer, line,
                           panel_x + (scaled_panel_w - line_w) * 0.5f, line_y,
                           text_scale * popup_scale, text_color, shadow_color,
                           {1.f, 1.f}, popup_opacity);
      line_y += line_height * popup_scale;
    }
  }

  const int max_hp = progression_system.get_max_hp(player_entity);
  const bool winter_ui_text =
      level_manager.current_biome().post_process_style ==
      BiomePostProcessStyle::WINTER;
  const vec3 primary_ui_text =
      winter_ui_text ? vec3{0.05f, 0.05f, 0.05f} : vec3{1.f, 1.f, 0.95f};
  const float hp_bar_x = HUD_TEXT_X;
  const float hp_bar_y = HUD_TEXT_Y - 7.f;
  const float hp_bar_w = 100.f;
  const float hp_bar_h = 14.f;
  renderer->ui_rect_draw_calls.push_back(
      {hp_bar_x - 1.f, hp_bar_y - 1.f, hp_bar_w + 4.f, hp_bar_h + 4.f,
       {0.f, 0.f, 0.f},
       0.55f});
  renderer->hp_bar_draw_calls.push_back(
      {hp_bar_x, hp_bar_y, hp_bar_w, hp_bar_h, player.hp, max_hp});
  const std::string hp_text =
      "HP " + std::to_string(player.hp) + "/" + std::to_string(max_hp);
  const float hp_text_scale = 0.28f;
  append_shadowed_text(renderer, hp_text,
                       hp_bar_x + (hp_bar_w - renderer->getTextWidth(hp_text, hp_text_scale)) * 0.5f,
                       hp_bar_y + hp_bar_h + 2.f, hp_text_scale,
                       primary_ui_text, {0.f, 0.f, 0.f}, {1.6f, 1.6f});

  const float gold_icon_size = 18.f;
  const float gold_x = hp_bar_x + hp_bar_w + 18.f;
  const float gold_y = hp_bar_y - 2.f;
  const vec3 gold_text_color =
      winter_ui_text ? vec3{0.96f, 0.86f, 0.34f} : vec3{1.f, 0.88f, 0.26f};
  const vec3 gold_shadow_color = winter_ui_text ? vec3{0.18f, 0.12f, 0.02f}
                                                : vec3{0.12f, 0.07f, 0.01f};
  renderer->ui_sprite_draw_calls.push_back(
      {gold_x + 1.5f, gold_y + 1.5f, gold_icon_size, gold_icon_size,
       TEXTURE_ASSET_ID::COIN_ICON, vec3{0.f, 0.f, 0.f}});
  renderer->ui_sprite_draw_calls.push_back(
      {gold_x, gold_y, gold_icon_size, gold_icon_size,
       TEXTURE_ASSET_ID::COIN_ICON, vec3{1.f, 1.f, 1.f}});
  const int shown_gold =
      std::max(0, static_cast<int>(std::round(displayed_gold)));
  const std::string gold_text = std::to_string(shown_gold);
  const float gold_text_w = renderer->getTextWidth(gold_text, 0.31f);
  append_shadowed_text(renderer, gold_text, gold_x + gold_icon_size + 6.f,
                       gold_y + 2.f, 0.31f, gold_text_color,
                       gold_shadow_color, {1.4f, 1.4f});

  const float silver_x = gold_x + gold_icon_size + 14.f + gold_text_w + 22.f;
  const float silver_y = gold_y;
  const vec3 silver_text_color =
      winter_ui_text ? vec3{0.88f, 0.92f, 0.98f} : vec3{0.84f, 0.88f, 0.94f};
  const vec3 silver_shadow_color =
      winter_ui_text ? vec3{0.08f, 0.12f, 0.16f} : vec3{0.10f, 0.12f, 0.15f};
  renderer->ui_sprite_draw_calls.push_back(
      {silver_x + 1.5f, silver_y + 1.5f, gold_icon_size, gold_icon_size,
       TEXTURE_ASSET_ID::SILVER_ICON, vec3{0.f, 0.f, 0.f}});
  renderer->ui_sprite_draw_calls.push_back(
      {silver_x, silver_y, gold_icon_size, gold_icon_size,
       TEXTURE_ASSET_ID::SILVER_ICON, vec3{1.f, 1.f, 1.f}});
  const int shown_silver =
      std::max(0, static_cast<int>(std::round(displayed_silver)));
  const std::string silver_text = std::to_string(shown_silver);
  const float silver_text_w = renderer->getTextWidth(silver_text, 0.31f);
  append_shadowed_text(renderer, silver_text, silver_x + gold_icon_size + 6.f,
                       silver_y + 2.f, 0.31f, silver_text_color,
                       silver_shadow_color, {1.4f, 1.4f});

  const float weapon_slot_size = 30.f;
  const float weapon_panel_x =
      silver_x + gold_icon_size + 14.f + silver_text_w + 22.f;
  const float weapon_panel_y = hp_bar_y - 4.f;
  const float weapon_slot_gap = 8.f;
  const vec3 slot_border = winter_ui_text ? vec3{0.18f, 0.22f, 0.28f}
                                          : vec3{0.30f, 0.24f, 0.16f};
  const vec3 slot_fill = winter_ui_text ? vec3{0.90f, 0.95f, 0.98f}
                                        : vec3{0.95f, 0.91f, 0.78f};
  const vec3 slot_inner_fill = winter_ui_text ? vec3{0.82f, 0.89f, 0.95f}
                                              : vec3{0.88f, 0.84f, 0.68f};
  const vec3 badge_fill = winter_ui_text ? vec3{0.18f, 0.22f, 0.28f}
                                         : vec3{0.24f, 0.18f, 0.12f};
  const vec3 badge_text = winter_ui_text ? vec3{0.95f, 0.96f, 0.98f}
                                         : vec3{0.98f, 0.95f, 0.86f};

  auto draw_weapon_slot = [&](float x, float y, TEXTURE_ASSET_ID texture,
                              bool show_swap_hint = false,
                              vec3 icon_tint = vec3{1.f, 1.f, 1.f}) {
    renderer->ui_rect_draw_calls.push_back(
        {x - 1.f, y - 1.f, weapon_slot_size + 4.f, weapon_slot_size + 4.f,
         {0.f, 0.f, 0.f}, 0.55f});
    renderer->ui_rect_draw_calls.push_back(
        {x - 2.f, y - 2.f, weapon_slot_size + 4.f, weapon_slot_size + 4.f,
         slot_border, 1.f});
    renderer->ui_rect_draw_calls.push_back(
        {x, y, weapon_slot_size, weapon_slot_size, slot_fill, 1.f});
    renderer->ui_rect_draw_calls.push_back(
        {x + 2.f, y + 2.f, weapon_slot_size - 4.f, weapon_slot_size - 4.f,
         slot_inner_fill, 1.f});
    if (texture != TEXTURE_ASSET_ID::TEXTURE_COUNT) {
      renderer->ui_sprite_draw_calls.push_back(
          {x + 5.f, y + 5.f, weapon_slot_size - 8.f, weapon_slot_size - 8.f,
           texture, vec3{0.f, 0.f, 0.f}});
      renderer->ui_sprite_draw_calls.push_back(
          {x + 4.f, y + 4.f, weapon_slot_size - 8.f, weapon_slot_size - 8.f,
           texture, icon_tint});
    }
    if (show_swap_hint) {
      const float key_box = 12.f;
      const float key_x = std::round(x + weapon_slot_size - key_box - 2.f);
      const float key_y = std::round(y - 4.f);
      renderer->ui_rect_draw_calls.push_back(
          {key_x - 1.f, key_y - 1.f, key_box + 2.f, key_box + 2.f,
           slot_border, 1.f});
      renderer->ui_rect_draw_calls.push_back(
          {key_x, key_y, key_box, key_box, badge_fill, 1.f});
      const float key_scale = 0.18f;
      const float key_text_w = renderer->getTextWidth("Q", key_scale);
      renderer->text_draw_calls.push_back(
          {"Q",
           key_x + (key_box - key_text_w) * 0.5f + 0.25f,
           key_y - 1.0f,
           key_scale,
           badge_text});
    }
  };

  float next_weapon_slot_y = weapon_panel_y;
  if (player.melee_unlocked) {
    draw_weapon_slot(weapon_panel_x, next_weapon_slot_y,
                     melee_weapon_texture(player.melee));
    next_weapon_slot_y += weapon_slot_size + weapon_slot_gap;
  }

  const int unlocked_offhand_count =
      (player.shield_unlocked ? 1 : 0) + (player.bow_unlocked ? 1 : 0) +
      (player.boomerang_unlocked ? 1 : 0);
  if (unlocked_offhand_count > 0) {
    TEXTURE_ASSET_ID projectile_texture =
        projectile_weapon_texture(player.projectile);
    if (projectile_texture == TEXTURE_ASSET_ID::TEXTURE_COUNT) {
      projectile_texture = projectile_weapon_texture(
          first_unlocked_projectile_weapon(player));
    }
    draw_weapon_slot(weapon_panel_x, next_weapon_slot_y, projectile_texture,
                     unlocked_offhand_count > 1);
  }

  auto accessory_texture = [](ShopItemType t) -> TEXTURE_ASSET_ID {
    switch (t) {
    case ShopItemType::FORTUNE_RING:     return TEXTURE_ASSET_ID::SHOP_RING_1;
    case ShopItemType::THORN_RING:       return TEXTURE_ASSET_ID::SHOP_RING_2;
    case ShopItemType::GIANT_RING:       return TEXTURE_ASSET_ID::SHOP_RING_4;
    case ShopItemType::VAMPIRISM_RING:   return TEXTURE_ASSET_ID::SHOP_RING_5;
    case ShopItemType::RENEWAL_AMULET:   return TEXTURE_ASSET_ID::SHOP_NECKLACE_1;
    case ShopItemType::SOLIDITY_AMULET:  return TEXTURE_ASSET_ID::SHOP_NECKLACE_2;
    case ShopItemType::VITALITY_AMULET:  return TEXTURE_ASSET_ID::SHOP_NECKLACE_3;
    case ShopItemType::AGGRESSION_AMULET:return TEXTURE_ASSET_ID::SHOP_NECKLACE_4;
    case ShopItemType::COLOSSUS_AMULET:  return TEXTURE_ASSET_ID::SHOP_NECKLACE_5;
    default:                             return TEXTURE_ASSET_ID::TEXTURE_COUNT;
    }
  };

  if (!player.rings.empty()) {
    const float acc_panel_x = weapon_panel_x + weapon_slot_size + 14.f;
    for (int slot = 0; slot < (int)player.rings.size(); ++slot) {
      const int col = slot % 2;
      const int row = slot / 2;
      const float x = acc_panel_x + col * (weapon_slot_size + weapon_slot_gap);
      const float y = weapon_panel_y + row * (weapon_slot_size + weapon_slot_gap);
      const TEXTURE_ASSET_ID tex = accessory_texture(player.rings[slot]);
      draw_weapon_slot(x, y, tex);
    }
  }

  const bool show_boat_talk_prompt =
      level_manager.current_map_id() == "town" &&
      is_player_in_named_zone("boat_speak_zone") &&
      tutorial.boatman_anchor_entity.is_valid() &&
      registry.motions.has(tutorial.boatman_anchor_entity);
  if (show_boat_talk_prompt) {
    const Motion& boatman_motion = registry.motions.get(tutorial.boatman_anchor_entity);
    const vec2 prompt_anchor =
        renderer->worldToScreen(boatman_motion.position + vec2{0.f, -20.f});
    const vec3 key_fill_color = {1.f, 0.95f, 0.55f};
    const vec3 key_text_color = {0.12f, 0.1f, 0.05f};
    const float key_box_w = 18.f;
    const float key_box_h = 18.f;
    const float key_text_scale = 0.22f;
    const float prompt_x = std::round(prompt_anchor.x - key_box_w * 0.5f);
    const float prompt_y = std::round(prompt_anchor.y - key_box_h * 0.5f);

    push_chamfered_rect_calls(renderer, prompt_x, prompt_y, key_box_w, key_box_h,
                              4.f, key_fill_color, 1.f);

    const float key_text_w = renderer->getTextWidth("E", key_text_scale);
    const float key_text_x =
        std::round(prompt_x + (key_box_w - key_text_w) * 0.5f + 1.0f);
    const float key_text_y = std::round(prompt_y - 0.5f);
    renderer->text_draw_calls.push_back(
        {"E",
         key_text_x,
         key_text_y,
         key_text_scale,
         key_text_color});
  }

  const bool hide_interaction_prompts = has_active_tutorial_hint_modal();

  const bool show_blacksmith_shop_prompt = !hide_interaction_prompts &&
      is_player_in_blacksmith_shop_range() &&
      tutorial.blacksmith_entity.is_valid() &&
      registry.motions.has(tutorial.blacksmith_entity);
  if (show_blacksmith_shop_prompt ) {
      const Motion& blacksmith_motion = registry.motions.get(tutorial.blacksmith_entity);
      const vec2 prompt_anchor =
          renderer->worldToScreen(blacksmith_motion.position + vec2{ 0.f, -15.f });
      const vec3 key_fill_color = { 1.f, 0.95f, 0.55f };
      const vec3 key_text_color = { 0.12f, 0.1f, 0.05f };
      const float key_box_w = 18.f;
      const float key_box_h = 18.f;
      const float key_text_scale = 0.22f;
      const float prompt_x = std::round(prompt_anchor.x - key_box_w * 0.5f);
      const float prompt_y = std::round(prompt_anchor.y - key_box_h * 0.5f);

      push_chamfered_rect_calls(renderer, prompt_x, prompt_y, key_box_w, key_box_h,
          4.f, key_fill_color, 1.f);

      const float key_text_w = renderer->getTextWidth("E", key_text_scale);
      const float key_text_x =
          std::round(prompt_x + (key_box_w - key_text_w) * 0.5f + 1.0f);
      const float key_text_y = std::round(prompt_y - 0.5f);
      renderer->text_draw_calls.push_back(
          { "E",
           key_text_x,
           key_text_y,
           key_text_scale,
           key_text_color });
  }

  const bool show_merchant_shop_prompt = !hide_interaction_prompts &&
      is_player_in_merchant_shop_range() &&
      tutorial.merchant_entity.is_valid() &&
      registry.motions.has(tutorial.merchant_entity);
  if (show_merchant_shop_prompt) {
      const Motion& merchant_motion = registry.motions.get(tutorial.merchant_entity);
      const vec2 prompt_anchor =
          renderer->worldToScreen(merchant_motion.position + vec2{ -10.f, -20.f });
      const vec3 key_fill_color = { 1.f, 0.95f, 0.55f };
      const vec3 key_text_color = { 0.12f, 0.1f, 0.05f };
      const float key_box_w = 18.f;
      const float key_box_h = 18.f;
      const float key_text_scale = 0.22f;
      const float prompt_x = std::round(prompt_anchor.x - key_box_w * 0.5f);
      const float prompt_y = std::round(prompt_anchor.y - key_box_h * 0.5f);

      push_chamfered_rect_calls(renderer, prompt_x, prompt_y, key_box_w, key_box_h,
          4.f, key_fill_color, 1.f);

      const float key_text_w = renderer->getTextWidth("E", key_text_scale);
      const float key_text_x =
          std::round(prompt_x + (key_box_w - key_text_w) * 0.5f + 1.0f);
      const float key_text_y = std::round(prompt_y - 0.5f);
      renderer->text_draw_calls.push_back(
          { "E",
           key_text_x,
           key_text_y,
           key_text_scale,
           key_text_color });
  }

      const bool show_fruit_shop_prompt = !hide_interaction_prompts &&
        is_player_in_fruit_stand_shop_range() &&
        tutorial.fruit_stand_entity.is_valid() &&
        registry.motions.has(tutorial.fruit_stand_entity);
      if (show_fruit_shop_prompt) {
        const Motion& fruit_motion = registry.motions.get(tutorial.fruit_stand_entity);
        const vec2 prompt_anchor =
          renderer->worldToScreen(fruit_motion.position + vec2{ 0.f, -18.f });
        const vec3 key_fill_color = { 1.f, 0.95f, 0.55f };
        const vec3 key_text_color = { 0.12f, 0.1f, 0.05f };
        const float key_box_w = 18.f;
        const float key_box_h = 18.f;
        const float key_text_scale = 0.22f;
        const float prompt_x = std::round(prompt_anchor.x - key_box_w * 0.5f);
        const float prompt_y = std::round(prompt_anchor.y - key_box_h * 0.5f);

        push_chamfered_rect_calls(renderer, prompt_x, prompt_y, key_box_w, key_box_h,
          4.f, key_fill_color, 1.f);

        const float key_text_w = renderer->getTextWidth("E", key_text_scale);
        const float key_text_x =
          std::round(prompt_x + (key_box_w - key_text_w) * 0.5f + 1.0f);
        const float key_text_y = std::round(prompt_y - 0.5f);
        renderer->text_draw_calls.push_back(
          { "E",
           key_text_x,
           key_text_y,
           key_text_scale,
           key_text_color });
      }

      const bool can_feed_town_animal =
        !hide_interaction_prompts &&
        level_manager.current_map_id() == "town" &&
        find_nearby_town_farm_animal(TOWN_FARM_ANIMAL_FEED_RADIUS).is_valid() &&
        (player.apple_count > 0 || player.carrot_count > 0 ||
         player.corn_count > 0 || player.strawberry_count > 0);

  if (level_manager.current_biome().is_crossroad) {
    const std::string hint =
        level_manager.current_map_id() == "town" &&
                is_player_in_named_zone("boat_speak_zone")
            ? "Press E to talk"
            : (show_blacksmith_shop_prompt ? "Press E to open weaponeer shop" :
            (show_merchant_shop_prompt ? "Press E to open merchant shop" :
             (show_fruit_shop_prompt ? "Press E to open fruit stand" :
            (can_feed_town_animal ? "Press G to feed an animal" : ""))));
    const float scale = 0.5f;
    const float width = renderer->getTextWidth(hint, scale);
    renderer->text_draw_calls.push_back(
        {hint, VIRTUAL_W * 0.5f - width * 0.5f, VIRTUAL_H - 76.f, scale, {1.f, 0.95f, 0.3f}});
  }

  if (show_fps) {
    std::string fps_str = "FPS: " + std::to_string((int)fps_display);
    float fps_w = renderer->getTextWidth(fps_str, 0.45f);
    float fps_x = VIRTUAL_W - fps_w - HUD_TEXT_X;
    float fps_y = 10.f + 88.f;
    renderer->text_draw_calls.push_back(
        {fps_str, fps_x, fps_y, 0.45f, {1.f, 1.f, 0.f}});
  }

  if (game_state == GameState::PAUSED && !has_overlay()) {
    const std::string paused_text = "Paused";
    const float paused_scale = menu_screen_scale(0.9f);
    const float paused_w = renderer->getTextWidth(paused_text, paused_scale);
    renderer->text_draw_calls.push_back(
        {paused_text, (VIRTUAL_W - paused_w) * 0.5f, VIRTUAL_H * 0.38f,
         paused_scale, {0.1f, 0.1f, 0.1f}});

    const std::string resume_text = "Press P to resume";
    const float resume_scale = menu_screen_scale(0.45f);
    const float resume_w = renderer->getTextWidth(resume_text, resume_scale);
    renderer->text_draw_calls.push_back(
        {resume_text, (VIRTUAL_W - resume_w) * 0.5f, VIRTUAL_H * 0.48f,
         resume_scale, {0.1f, 0.1f, 0.1f}});

    const std::string exit_text = "Press ESC to exit the game";
    const float exit_scale = menu_screen_scale(0.45f);
    const float exit_w = renderer->getTextWidth(exit_text, exit_scale);
    renderer->text_draw_calls.push_back(
        {exit_text, (VIRTUAL_W - exit_w) * 0.5f, VIRTUAL_H * 0.54f,
         exit_scale, {0.1f, 0.1f, 0.1f}});
  }

  // Challenge HUD summary intentionally hidden while challenge UI is disabled.

  {
    CameraView view =
        renderer->getCameraView(renderer->camera_position, CAMERA_ZOOM, true);
    const float world_w = view.right - view.left;
    const float world_h = view.bottom - view.top;
    if (world_w > 0.001f && world_h > 0.001f) {
      for (Entity e : registry.damageIndicators.entities) {
        if (!registry.damageIndicators.has(e) || !registry.motions.has(e))
          continue;
        const DamageIndicator &di = registry.damageIndicators.get(e);
        const vec2 pos = registry.motions.get(e).position;

        const float sx = (pos.x - view.left) / world_w * VIRTUAL_W;
        const float sy = (pos.y - view.top) / world_h * VIRTUAL_H;
        if (sx < -40.f || sx > VIRTUAL_W + 40.f || sy < -20.f ||
            sy > VIRTUAL_H + 20.f) {
          continue;
        }

        const float life_ratio =
            (di.max_life_ms > 0.f) ? std::max(0.f, di.life_ms / di.max_life_ms)
                                   : 0.f;
        const vec3 c = di.color * (0.4f + 0.6f * life_ratio);
        std::string txt = std::to_string(di.amount);
        const float scale = 0.34f;
        float tw = renderer->getTextWidth(txt, scale);
        renderer->text_draw_calls.push_back({txt, sx - tw * 0.5f, sy, scale, c});
      }
    }
  }

  {
    constexpr float IMPACT_ZOOM_DURATION_MS = 170.f;
    constexpr float IMPACT_HOLD_DURATION_MS = 420.f;
    float flash_opacity = 0.f;
    float streak_opacity = 0.f;

    if (boss_intro.active) {
      switch (boss_intro.phase) {
      case BossIntroState::Phase::IMPACT_ZOOM: {
        const float t = std::clamp(
            boss_intro.phase_elapsed_ms / IMPACT_ZOOM_DURATION_MS, 0.f, 1.f);
        flash_opacity = glm::mix(0.42f, 0.18f, t);
        streak_opacity = glm::mix(0.82f, 0.38f, t);
        break;
      }
      case BossIntroState::Phase::IMPACT_HOLD: {
        const float t = std::clamp(
            boss_intro.phase_elapsed_ms / IMPACT_HOLD_DURATION_MS, 0.f, 1.f);
        flash_opacity = glm::mix(0.18f, 0.f, t);
        streak_opacity = glm::mix(0.38f, 0.f, t);
        break;
      }
      default:
        break;
      }
    }

    if (flash_opacity > 0.001f) {
      renderer->ui_rect_draw_calls.push_back(
          {0.f, 0.f, (float)VIRTUAL_W, (float)VIRTUAL_H,
           {0.86f, 0.93f, 1.f}, flash_opacity});
      renderer->ui_rect_draw_calls.push_back(
          {0.f, 0.f, (float)VIRTUAL_W, (float)VIRTUAL_H,
           {0.45f, 0.62f, 1.f}, flash_opacity * 0.18f});
    }

    if (streak_opacity > 0.001f) {
      const float center_x = VIRTUAL_W * 0.55f;
      renderer->ui_rect_draw_calls.push_back(
          {center_x - 10.f, 0.f, 16.f, (float)VIRTUAL_H,
           {1.f, 1.f, 1.f}, streak_opacity * 0.55f});
      renderer->ui_rect_draw_calls.push_back(
          {center_x + 8.f, 0.f, 7.f, (float)VIRTUAL_H,
           {0.78f, 0.88f, 1.f}, streak_opacity * 0.7f});
      renderer->ui_rect_draw_calls.push_back(
          {center_x - 24.f, VIRTUAL_H * 0.18f, 52.f, 18.f,
           {1.f, 1.f, 1.f}, streak_opacity * 0.35f});
      renderer->ui_rect_draw_calls.push_back(
          {center_x - 40.f, VIRTUAL_H * 0.42f, 68.f, 14.f,
           {0.82f, 0.9f, 1.f}, streak_opacity * 0.28f});
    }
  }

  if (show_controls_menu) {
    draw_controls_menu_ui();
  }
}

void WorldSystem::draw_controls_menu_ui() const {
  const float panel_w = 500.f;
  const float panel_h = 400.f;
  const float panel_x = (VIRTUAL_W - panel_w) * 0.5f;
  const float panel_y = (VIRTUAL_H - panel_h) * 0.5f;
  const float pad = 24.f;

  renderer->ui_rect_draw_calls.push_back(
      {panel_x - 3.f, panel_y - 3.f, panel_w + 6.f, panel_h + 6.f,
       {0.06f, 0.08f, 0.1f}});
  renderer->ui_rect_draw_calls.push_back(
      {panel_x, panel_y, panel_w, panel_h, {0.84f, 0.9f, 0.95f}});
  renderer->text_draw_calls.push_back(
      {"CONTROLS", panel_x + pad, panel_y + 24.f, 0.6f, {0.09f, 0.14f, 0.18f}});

  const float key_x = panel_x + pad;
  const float val_x = panel_x + panel_w * 0.45f;
  const float row_h = 32.f;
  float y = panel_y + 70.f;
  const float s = 0.42f;
  const vec3 key_col = {0.15f, 0.35f, 0.55f};
  const vec3 val_col = {0.1f, 0.15f, 0.2f};

  auto row = [&](const std::string &k, const std::string &v) {
    renderer->text_draw_calls.push_back({k, key_x, y, s, key_col});
    renderer->text_draw_calls.push_back({v, val_x, y, s, val_col});
    y += row_h;
  };

  row("WASD", "Move");
  row("L-Click", "Sword Attack");
  row("R-Click", "Bow (Hold to Aim)");
  row("SPACE", "Roll / Dodge");
  row("Q", "Rotate Secondary");
  row("E", "Interact");
  row("C", "Toggle Controls");
  row("F", "Toggle FPS");
  row("P / ESC", "Pause / Back");

  renderer->text_draw_calls.push_back(
      {"Press C or ESC to close", panel_x + pad, panel_y + panel_h - 34.f, 0.35f,
       {0.4f, 0.45f, 0.5f}});
}
