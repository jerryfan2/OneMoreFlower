#pragma once

#include "common.hpp"
#include "tinyECS/tiny_ecs.hpp"
#include <vector>
#include <string>

enum class ShopItemType {
    STRENGTH_SCROLL,
    SPEED_SCROLL,
    DEFENSE_SCROLL,
    MAX_HP_SCROLL
};

struct ShopItem {
    ShopItemType type;
    std::string name;
    int cost;
    float bonus_value;
};

class ShopSystem {
public:
    ShopSystem();
    
    void init();

    const std::vector<ShopItem>& get_items() const;

    bool buy_item(Entity player_entity, ShopItemType item_type);

private:
    std::vector<ShopItem> items;
};
