#include "shop_system.hpp"
#include "tinyECS/registry.hpp"
#include "tinyECS/components.hpp"
#include "progression_system.hpp"
#include <iostream>
#include <algorithm>
#include <cmath>

ShopSystem::ShopSystem() {
    init();
}

void ShopSystem::init() {
    items.clear();
    scroll_items.clear();
    fruit_items.clear();
    ring_items.clear();
    necklace_items.clear();
    blacksmith_tabs.clear();
    merchant_tabs.clear();
    fruit_stand_tabs.clear();

    scroll_items.push_back({ShopItemType::SPEED_SCROLL, "Speed Scroll", "+6% movement speed", 110, 0.06f});
    scroll_items.push_back({ShopItemType::STRENGTH_SCROLL, "Strength Scroll", "+8% damage", 120, 0.08f});
    scroll_items.push_back({ShopItemType::DEFENSE_SCROLL, "Defense Scroll", "+15% defense", 130, 0.15f});
    scroll_items.push_back({ShopItemType::MAX_HP_SCROLL, "Max HP Scroll", "+25% max HP", 140, 0.25f});
    fruit_items.push_back({ShopItemType::APPLE, "Apple", "Feed to town animals, 25% tame chance", 30, 0.f});
    fruit_items.push_back({ShopItemType::CARROT, "Carrot", "Feed to town animals, 50% tame chance", 50, 0.f});
    fruit_items.push_back({ShopItemType::CORN, "Corn", "Feed to town animals, 75% tame chance", 70, 0.f});
    fruit_items.push_back({ShopItemType::STRAWBERRY, "Strawberry", "Feed to town animals, 100% tame chance", 90, 0.f});

    ring_items.push_back({ShopItemType::THORN_RING, "Ring of Thorns", "Reflect 40% damage taken", 280, 0.40f});
    ring_items.push_back({ShopItemType::FORTUNE_RING, "Ring of Fortune", "+35% gold per mob", 300, 0.35f});
    ring_items.push_back({ShopItemType::GIANT_RING, "Ring of the Giant", "+35% max HP", 450, 0.35f});
    ring_items.push_back({ShopItemType::VAMPIRISM_RING, "Ring of Vampirism", "Heal 8% damage dealt", 450, 0.08f});

    necklace_items.push_back({ShopItemType::RENEWAL_AMULET, "Amulet of Renewal", "Regenerate 15% HP per tick", 280, 0.15f});
    necklace_items.push_back({ShopItemType::SOLIDITY_AMULET, "Amulet of Solidity", "+30% defense", 350, 0.30f});
    necklace_items.push_back({ShopItemType::VITALITY_AMULET, "Amulet of Vitality", "+50% max HP, -10% speed", 400, 0.50f});
    necklace_items.push_back({ShopItemType::AGGRESSION_AMULET, "Amulet of Aggression", "+25% all damage", 500, 0.20f});
    necklace_items.push_back({ShopItemType::COLOSSUS_AMULET, "Amulet of Colossus", "+20% All Stats", 700, 0.40f});

    items.insert(items.end(), scroll_items.begin(), scroll_items.end());
    items.insert(items.end(), fruit_items.begin(), fruit_items.end());
    items.insert(items.end(), ring_items.begin(), ring_items.end());
    items.insert(items.end(), necklace_items.begin(), necklace_items.end());

    blacksmith_tabs.push_back({ShopTabType::SWORDS, "Swords"});
    blacksmith_tabs.push_back({ShopTabType::BOOMERANGS, "Boomerangs"});
    blacksmith_tabs.push_back({ShopTabType::BOWS, "Bows"});
    blacksmith_tabs.push_back({ShopTabType::SHIELDS, "Shields"});

    merchant_tabs.push_back({ShopTabType::SCROLLS, "Player Scrolls"});
    merchant_tabs.push_back({ShopTabType::RINGS, "Rings"});
    merchant_tabs.push_back({ShopTabType::NECKLACES, "Necklaces"});

    fruit_stand_tabs.push_back({ShopTabType::PRODUCE, "Fresh Produce"});
}

const std::vector<ShopItem>& ShopSystem::get_items() const {
    return items;
}

const std::vector<ShopItem>& ShopSystem::get_scroll_items() const {
    return scroll_items;
}

const std::vector<ShopItem>& ShopSystem::get_fruit_items() const {
    return fruit_items;
}

const std::vector<ShopItem>& ShopSystem::get_ring_items() const {
    return ring_items;
}

const std::vector<ShopItem>& ShopSystem::get_necklace_items() const {
    return necklace_items;
}

const std::vector<ShopTabDefinition>& ShopSystem::get_tabs(ShopKind kind) const {
    if (kind == ShopKind::BLACKSMITH) {
        return blacksmith_tabs;
    }
    if (kind == ShopKind::FRUIT_STAND) {
        return fruit_stand_tabs;
    }
    return merchant_tabs;
}

ShopTabType ShopSystem::default_tab(ShopKind kind) const {
    if (kind == ShopKind::BLACKSMITH) {
        return ShopTabType::SWORDS;
    }
    if (kind == ShopKind::FRUIT_STAND) {
        return ShopTabType::PRODUCE;
    }
    return ShopTabType::SCROLLS;
}

const ShopItem* ShopSystem::find_item(ShopItemType item_type) const {
    auto it = std::find_if(items.begin(), items.end(), [item_type](const ShopItem& item) {
        return item.type == item_type;
    });
    return it == items.end() ? nullptr : &(*it);
}

bool ShopSystem::is_ring(ShopItemType item_type) {
    return item_type == ShopItemType::THORN_RING ||
           item_type == ShopItemType::GIANT_RING ||
           item_type == ShopItemType::FORTUNE_RING ||
           item_type == ShopItemType::VAMPIRISM_RING;
}

bool ShopSystem::is_necklace(ShopItemType item_type) {
    return item_type == ShopItemType::RENEWAL_AMULET ||
           item_type == ShopItemType::SOLIDITY_AMULET ||
           item_type == ShopItemType::VITALITY_AMULET ||
           item_type == ShopItemType::AGGRESSION_AMULET ||
           item_type == ShopItemType::COLOSSUS_AMULET;
}

RingType ShopSystem::to_ring_type(ShopItemType item_type) {
    switch (item_type) {
    case ShopItemType::THORN_RING:
        return RingType::THORNS;
    case ShopItemType::GIANT_RING:
        return RingType::GIANT;
    case ShopItemType::FORTUNE_RING:
        return RingType::FORTUNE;
    case ShopItemType::VAMPIRISM_RING:
        return RingType::VAMPIRISM;
    default:
        return RingType::NONE;
    }
}

NecklaceType ShopSystem::to_necklace_type(ShopItemType item_type) {
    switch (item_type) {
    case ShopItemType::RENEWAL_AMULET:
        return NecklaceType::RENEWAL;
    case ShopItemType::SOLIDITY_AMULET:
        return NecklaceType::SOLIDITY;
    case ShopItemType::VITALITY_AMULET:
        return NecklaceType::VITALITY;
    case ShopItemType::AGGRESSION_AMULET:
        return NecklaceType::AGGRESSION;
    case ShopItemType::COLOSSUS_AMULET:
        return NecklaceType::COLUSSUS;
    default:
        return NecklaceType::NONE;
    }
}

int ShopSystem::get_scroll_cost(int base_cost, int current_count) {
    return (int)std::round(base_cost * std::pow(1.3f, (float)current_count));
}

bool ShopSystem::owns_item(Entity player_entity, ShopItemType item_type) const {
    if (!registry.players.has(player_entity)) {
        return false;
    }

    const Player& player = registry.players.get(player_entity);
    if (is_ring(item_type)) {
        const RingType ring_type = to_ring_type(item_type);
        return std::find(player.owned_rings.begin(), player.owned_rings.end(), ring_type) !=
               player.owned_rings.end();
    }

    if (is_necklace(item_type)) {
        const NecklaceType necklace_type = to_necklace_type(item_type);
        return std::find(player.owned_necklaces.begin(), player.owned_necklaces.end(),
                         necklace_type) != player.owned_necklaces.end();
    }

    return false;
}

bool ShopSystem::buy_ring(Entity player_entity, ShopItemType item_type) {
    if (!registry.players.has(player_entity)) {
        return false;
    }

    const ShopItem* item = find_item(item_type);
    if (item == nullptr) {
        return false;
    }

    Player& player = registry.players.get(player_entity);
    if (owns_item(player_entity, item_type)) {
        return false;
    }

    if (player.silver < item->cost) {
        std::cout << "Not enough silver!" << std::endl;
        return false;
    }

    player.silver -= item->cost;
    player.owned_rings.push_back(to_ring_type(item_type));

    std::cout << "Bought " << item->name << "!" << std::endl;
    return true;
}

bool ShopSystem::buy_necklace(Entity player_entity, ShopItemType item_type) {
    if (!registry.players.has(player_entity)) {
        return false;
    }

    const ShopItem* item = find_item(item_type);
    if (item == nullptr) {
        return false;
    }

    Player& player = registry.players.get(player_entity);
    if (owns_item(player_entity, item_type)) {
        return false;
    }

    if (player.silver < item->cost) {
        std::cout << "Not enough silver!" << std::endl;
        return false;
    }

    player.silver -= item->cost;
    player.owned_necklaces.push_back(to_necklace_type(item_type));

    std::cout << "Bought " << item->name << "!" << std::endl;
    return true;
}

bool ShopSystem::buy_item(Entity player_entity, ShopItemType item_type) {
    if (is_ring(item_type)) {
        return buy_ring(player_entity, item_type);
    }

    if (is_necklace(item_type)) {
        return buy_necklace(player_entity, item_type);
    }

    if (!registry.players.has(player_entity)) {
        return false;
    }

    const ShopItem* item = find_item(item_type);
    if (item == nullptr) {
        return false;
    }

    Player& player = registry.players.get(player_entity);

    int current_count = 0;
    bool fixed_cost = false;
    switch (item->type) {
    case ShopItemType::STRENGTH_SCROLL: current_count = player.scroll_strength_count; break;
    case ShopItemType::SPEED_SCROLL:    current_count = player.scroll_speed_count;    break;
    case ShopItemType::DEFENSE_SCROLL:  current_count = player.scroll_defense_count;  break;
    case ShopItemType::MAX_HP_SCROLL:   current_count = player.scroll_max_hp_count;   break;
    case ShopItemType::APPLE:           fixed_cost = true;                             break;
    case ShopItemType::CARROT:          fixed_cost = true;                             break;
    case ShopItemType::CORN:            fixed_cost = true;                             break;
    case ShopItemType::STRAWBERRY:      fixed_cost = true;                             break;
    default: return false;
    }

    const int actual_cost = fixed_cost ? item->cost : get_scroll_cost(item->cost, current_count);
    if (player.silver < actual_cost) {
        std::cout << "Not enough silver!" << std::endl;
        return false;
    }

    player.silver -= actual_cost;

    switch (item->type) {
    case ShopItemType::STRENGTH_SCROLL: player.scroll_strength_count++; break;
    case ShopItemType::SPEED_SCROLL:    player.scroll_speed_count++;    break;
    case ShopItemType::DEFENSE_SCROLL:  player.scroll_defense_count++;  break;
    case ShopItemType::MAX_HP_SCROLL:   player.scroll_max_hp_count++;   break;
    case ShopItemType::APPLE:           player.apple_count++;           break;
    case ShopItemType::CARROT:          player.carrot_count++;          break;
    case ShopItemType::CORN:            player.corn_count++;            break;
    case ShopItemType::STRAWBERRY:      player.strawberry_count++;      break;
    default: break;
    }

    std::cout << "Bought " << item->name << "!" << std::endl;
    return true;
}

bool ShopSystem::is_equipped(Entity player_entity, ShopItemType item_type) const {
    if (!registry.players.has(player_entity)) {
        return false;
    }
    const Player& player = registry.players.get(player_entity);
    return std::find(player.rings.begin(), player.rings.end(), item_type) != player.rings.end();
}

bool ShopSystem::equip_accessory(Entity player_entity, ShopItemType item_type) {
    if (!registry.players.has(player_entity)) {
        return false;
    }
    Player& player = registry.players.get(player_entity);
    if (is_equipped(player_entity, item_type)) {
        return false;
    }
    if ((int)player.rings.size() >= 4) {
        return false;
    }
    player.rings.push_back(item_type);
    return true;
}

bool ShopSystem::unequip_accessory(Entity player_entity, ShopItemType item_type) {
    if (!registry.players.has(player_entity)) {
        return false;
    }
    Player& player = registry.players.get(player_entity);
    auto it = std::find(player.rings.begin(), player.rings.end(), item_type);
    if (it == player.rings.end()) {
        return false;
    }
    player.rings.erase(it);
    return true;
}

int ShopSystem::equipped_accessory_count(Entity player_entity) const {
    if (!registry.players.has(player_entity)) {
        return 0;
    }
    return (int)registry.players.get(player_entity).rings.size();
}
