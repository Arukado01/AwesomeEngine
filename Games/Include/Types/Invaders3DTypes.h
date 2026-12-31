// Copyright (c) 2026 Carlos Cortina

#pragma once

#include "Config/Invaders3DConfig.h"
#include "Graphics/3D/Transform.h"

namespace Invaders3D {
  enum Action {
    MoveLeft,
    MoveRight,
    Shoot
  };

  enum class Screen {
    Playing,
    GameOver
  };

  struct Player {
    Transform transform;
    Cooldown shootCooldown;
  };

  struct Enemy {
    Transform transform;
    int lives;
  };

  struct Wave {
    std::vector<std::vector<Enemy>> enemies;
    float direction;
    float speed;
    Cooldown shootCooldown;
  };

  struct BunkerPart {
    Transform transform;
    bool alive;
  };

  struct Bunker {
    std::vector<BunkerPart> parts;
  };

  struct Bullet {
    Transform transform;
    float speed;
    bool fromEnemy;
    bool alive;
  };

  struct Stats {
    int score;
    int lives;
    int highScore;
    sf::Text scoreText{GetDefaultFont()};
    sf::Text livesText{GetDefaultFont()};
    sf::Text highScoreText{GetDefaultFont()};
  };

  struct Assets {
    Skybox *skybox;
    Model *spaceship;
    Model *alien;
    Model *bullet;
    Model *cube;
  };
} // namespace Invaders3D
