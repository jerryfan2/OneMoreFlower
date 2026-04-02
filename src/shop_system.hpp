#pragma once

#include "common.hpp"
#include "tinyECS/components.hpp"
#include <array>
#include <vector>
#include <string>

enum class ShopKind {
    NONE,
    BLACKSMITH,
    MERCHANT,
    FRUIT_STAND,
};

enum class ShopWeaponKind {
    NONE,
    SWORD,
    PROJECTILE,
};

enum class ShopTabType {
    SWORDS,
    BOOMERANGS,
    BOWS,
    SHIELDS,
    ENCHANTMENTS,
    SCROLLS,
    PRODUCE,
    RINGS,
    NECKLACES,
};

struct ShopButtonHitbox {
    bool active = false;
    vec2 position = {0.f, 0.f};
    vec2 size = {0.f, 0.f};
    int item_index = -1;
};

struct ShopTabDefinition {
    ShopTabType type = ShopTabType::SWORDS;
    const char* label = "";
};

struct ShopItem {
    ShopItemType type;
    std::string name;
    std::string effect;
    int cost;
    float bonus_value;
};

struct BlacksmithShopState {
    ShopWeaponKind enchant_target_kind = ShopWeaponKind::SWORD;
    int enchant_target_index = 0;
    std::array<bool, 7> bought_swords = {false, false, false, false, false, false, false};
    std::array<bool, 7> bought_projectiles = {false, false, false, false, false, false, false};
    std::array<bool, 1> bought_shields = {};
    std::array<std::array<bool, 5>, 7> sword_enchantments = {};
    std::array<std::array<bool, 7>, 7> projectile_enchantments = {};
};

struct ShopState {
    bool open = false;
    ShopKind kind = ShopKind::NONE;
    ShopTabType active_tab = ShopTabType::SWORDS;
    std::array<bool, 5> bought_rings = {};
    std::array<bool, 5> equipped_rings = {};
    std::array<bool, 5> bought_necklaces = {};
    std::array<bool, 5> equipped_necklaces = {};
    BlacksmithShopState blacksmith;
    // Accessory swap mode: when player equips a 5th accessory
    bool accessory_swap_mode = false;
    int pending_swap_item_idx = -1;
    ShopTabType pending_swap_tab = ShopTabType::RINGS;
};

class ShopSystem {
public:
    ShopSystem();
    
    void init();

    const std::vector<ShopItem>& get_items() const;
    const std::vector<ShopItem>& get_scroll_items() const;
    const std::vector<ShopItem>& get_fruit_items() const;
    const std::vector<ShopItem>& get_ring_items() const;
    const std::vector<ShopItem>& get_necklace_items() const;
    const std::vector<ShopTabDefinition>& get_tabs(ShopKind kind) const;
    ShopTabType default_tab(ShopKind kind) const;

    static int get_scroll_cost(int base_cost, int current_count);
    bool buy_item(Entity player_entity, ShopItemType item_type);
    bool buy_ring(Entity player_entity, ShopItemType item_type);
    bool buy_necklace(Entity player_entity, ShopItemType item_type);
    bool owns_item(Entity player_entity, ShopItemType item_type) const;
    bool is_equipped(Entity player_entity, ShopItemType item_type) const;
    bool equip_accessory(Entity player_entity, ShopItemType item_type);
    bool unequip_accessory(Entity player_entity, ShopItemType item_type);
    int equipped_accessory_count(Entity player_entity) const;

private:
    const ShopItem* find_item(ShopItemType item_type) const;
    static bool is_ring(ShopItemType item_type);
    static bool is_necklace(ShopItemType item_type);
    static RingType to_ring_type(ShopItemType item_type);
    static NecklaceType to_necklace_type(ShopItemType item_type);

    std::vector<ShopItem> items;
    std::vector<ShopItem> scroll_items;
    std::vector<ShopItem> fruit_items;
    std::vector<ShopItem> ring_items;
    std::vector<ShopItem> necklace_items;
    std::vector<ShopTabDefinition> blacksmith_tabs;
    std::vector<ShopTabDefinition> merchant_tabs;
    std::vector<ShopTabDefinition> fruit_stand_tabs;
};
