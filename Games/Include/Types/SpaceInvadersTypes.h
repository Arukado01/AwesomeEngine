// Copyright (c) 2026 Carlos Cortina

#pragma once

#include "Config/SpaceInvadersConfig.h"

namespace SpaceInvaders {
  enum Action {
    MoveLeft,
    MoveRight,
    Shoot
  };

  enum class Screen { Playing,
                      Win,
                      GameOver };

  struct Stats {
    int score;
    int lives;
    int highScore;
    sf::Text scoreText{GetDefaultFont()};
    sf::Text livesText{GetDefaultFont()};
    sf::Text highScoreText{GetDefaultFont()};
  };

  struct Player {
    sf::RectangleShape shape;
    float speed;
    Stats stats;
    Cooldown shootCooldown;
  };

  struct Enemy {
    sf::RectangleShape shape;
    int lives;
  };

  struct Wave {
    std::vector<std::vector<Enemy>> enemies;
    sf::Vector2f direction;
    Cooldown moveCooldown;
    Cooldown shootCooldown;
    std::array<sf::Texture *, 3> textures;
  };

  struct BunkerPart {
    sf::RectangleShape shape;
    bool alive;
  };

  struct Bunker {
    std::vector<BunkerPart> parts;
    sf::RectangleShape bounds;
  };

  struct Bullet {
    sf::CircleShape shape;
    sf::Vector2f direction;
    float speed;
    bool alive;
  };
} // namespace SpaceInvaders
