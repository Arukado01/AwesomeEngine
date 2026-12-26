// Copyright (c) 2026 Carlos Cortina

#pragma once

#include "Config/FlappyBirdConfig.h"

namespace FlappyBird {

  enum class Mode { Player,
                    AI };

  enum class Screen { Menu,
                      Playing,
                      GameOver };

  struct MenuButton {
    sf::RectangleShape shape;
    sf::Text label{GetDefaultFont()};
  };

  struct BackgroundLayer {
    sf::RectangleShape shape;
    float offset = 0;
  };

  struct Bird {
    sf::RectangleShape shape;
    std::array<float, BIRD_WEIGHT_COUNT> weights;
    sf::Vector2f velocity;
    int targetObstacleIndex;
    bool alive;
    float timeAlive;
  };

  struct Generation {
    std::array<Bird, BIRD_COUNT> birds;
    int index;
    int birdCount;
    int score;
    sf::Text indexText{GetDefaultFont()};
    sf::Text birdCountText{GetDefaultFont()};
    sf::Text scoreText{GetDefaultFont()};
  };

  struct Obstacle {
    sf::RectangleShape top;
    sf::RectangleShape bottom;
  };
} // namespace FlappyBird
