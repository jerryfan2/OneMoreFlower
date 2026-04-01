#include "shop_system.hpp"
#include "tinyECS/registry.hpp"
#include "tinyECS/components.hpp"
#include "progression_system.hpp"
#include <iostream>
#include <algorithm>

ShopSystem::ShopSystem() {
}

void ShopSystem::init() {
    items.clear();
    
    items.push_back({ShopItemType::STRENGTH_SCROLL, "Strength Scroll", 120, 0.08f});
    items.push_back({ShopItemType::SPEED_SCROLL, "Speed Scroll", 110, 0.06f});
    items.push_back({ShopItemType::DEFENSE_SCROLL, "Defense Scroll", 130, 0.15f});
    items.push_back({ShopItemType::MAX_HP_SCROLL, "Max HP Scroll", 140, 0.25f});
    items.push_back({ShopItemType::THORN_RING, "Thorn Ring", 250, 0.10f});
    items.push_back({ShopItemType::FURY_RING, "Fury Ring", 280, 0.25f});
    items.push_back({ShopItemType::GIANT_RING, "Giant Ring", 280, 0.35f});
}

const std::vector<ShopItem>& ShopSystem::get_items() const {
    return items;
}

bool ShopSystem::buy_ring(Entity player_entity, ShopItemType item_type) {
    if (!registry.players.has(player_entity)) {
        return false;
    }

    auto it = std::find_if(items.begin(), items.end(), [item_type](const ShopItem& item) {
        return item.type == item_type;
    });

    if (it == items.end()) {
        return false;
    }

    Player& player = registry.players.get(player_entity);
    const ShopItem& item = *it;

    if (player.gold < item.cost) {
        std::cout << "Not enough gold!" << std::endl;
        return false;
    }

    if (player.rings.size() >= 4) {
        std::cout << "You can only have a maximum of 4 rings!" << std::endl;
        return false;
    }

    player.gold -= item.cost;
    player.rings.push_back(item_type);

    std::cout << "Bought " << item.name << "!" << std::endl;
    return true;
}

bool ShopSystem::buy_item(Entity player_entity, ShopItemType item_type) {
    if (item_type == ShopItemType::THORN_RING || 
        item_type == ShopItemType::FURY_RING ||
        item_type == ShopItemType::GIANT_RING ||
        item_type == ShopItemType::FORTUNE_RING ||
        item_type == ShopItemType::VAMPIRISM_RING) {
        return buy_ring(player_entity, item_type);
    }

    if (!registry.players.has(player_entity)) {
        return false;
    }

    auto it = std::find_if(items.begin(), items.end(), [item_type](const ShopItem& item) {
        return item.type == item_type;
    });

    if (it == items.end()) {
        return false;
    }

    Player& player = registry.players.get(player_entity);
    const ShopItem& item = *it;

    if (player.gold < item.cost) {
        std::cout << "Not enough gold!" << std::endl;
        return false;
    }

    player.gold -= item.cost;

    switch (item.type) {
    case ShopItemType::STRENGTH_SCROLL:
        player.scroll_strength_count++;
        break;
    case ShopItemType::SPEED_SCROLL:
        player.scroll_speed_count++;
        break;
    case ShopItemType::DEFENSE_SCROLL:
        player.scroll_defense_count++;
        break;
    case ShopItemType::MAX_HP_SCROLL: {
        player.scroll_max_hp_count++;
        break;
    }
    }

    std::cout << "Bought " << item.name << "!" << std::endl;
    return true;
}
