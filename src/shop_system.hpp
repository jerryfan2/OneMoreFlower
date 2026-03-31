#pragma once

#include "common.hpp"
#include "tinyECS/components.hpp"
#include <vector>
#include <string>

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
    bool buy_ring(Entity player_entity, ShopItemType item_type);

private:
    std::vector<ShopItem> items;
};
