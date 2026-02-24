#pragma once

#include "common.hpp"

class PickupSystem {
public:
  PickupSystem() = default;

  void clear() {}

  bool is_flower_picked_up() const;
  bool try_pickup(Entity player);
  bool can_pickup(Entity player) const;
};
