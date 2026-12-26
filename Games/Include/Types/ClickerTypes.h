// Copyright (c) 2026 Carlos Cortina

#pragma once

#include "Config/ClickerConfig.h"

namespace Clicker {
  enum Action {
    Click
  };

  struct Target {
    sf::CircleShape shape;
    Cooldown teleportCooldown;
  };

  struct Stats {
    int score;
    Cooldown finalCooldown;
    float bestTime;
    sf::Text scoreText{GetDefaultFont()};
    sf::Text finalCooldownText{GetDefaultFont()};
    sf::Text bestTimeText{GetDefaultFont()};
  };
} // namespace Clicker
