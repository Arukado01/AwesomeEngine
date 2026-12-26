// Copyright (c) 2026 Carlos Cortina

#pragma once

#include "Scene/Scene.h"

namespace FlappyBird {
  const int BIRD_COUNT = 50;
  const int BIRD_WEIGHT_COUNT = 4;
  const float BIRD_GRAVITY = 500;
  const float BIRD_JUMP_FORCE = 250;
  const float BIRD_ANGLE_MIN = -35;
  const float BIRD_ANGLE_MAX = 45;
  const float BIRD_ROTATION_VELOCITY_OFFSET = 200;
  const float BIRD_ROTATION_VELOCITY_RANGE = 900;

  const int GENERATION_ELITE_COUNT = BIRD_COUNT / 5;

  const float OBSTACLE_SPAWN_DISTANCE = 300;
  const float OBSTACLE_WIDTH = 50;
  const float OBSTACLE_SPEED = 100;
  const float OBSTACLE_GAP_MIN = 125;
  const float OBSTACLE_GAP_MAX = 175;

  const sf::Color STATS_TEXT_COLOR(175, 175, 175);
  const sf::Color BACKGROUND_COLOR(110, 110, 110);

  const std::string BIRD_TEXTURE_FILENAME = "Bird.png";
  const std::string PIPE_TEXTURE_FILENAME = "Pipe.png";
  const std::size_t BACKGROUND_LAYER_COUNT = 2;
  const std::array<std::string, BACKGROUND_LAYER_COUNT> BACKGROUND_TEXTURE_FILENAMES{{"RunnerSkyline.png", "RunnerCity.png"}};
  const std::array<float, BACKGROUND_LAYER_COUNT> BACKGROUND_SPEED_FACTORS{{0.2f, 0.6f}};
  const sf::Color BACKGROUND_TINT(155, 165, 185);

  const std::string MUSIC_FILENAME = "PongMusic.wav";
  const std::string JUMP_SOUND_FILENAME = "PongBounce.wav";
  const float MUSIC_VOLUME = 30.f;
  const float JUMP_SOUND_VOLUME = 20.f;

  const sf::Vector2f MENU_BUTTON_SIZE(320.f, 70.f);
  const sf::Color MENU_BUTTON_COLOR(30, 30, 40, 220);
  const sf::Color MENU_BUTTON_HOVER_COLOR(70, 70, 110, 235);
  const sf::Color MENU_TEXT_COLOR(sf::Color::White);
  const sf::Color SCREEN_BACKDROP_COLOR(0, 0, 0, 150);
  const unsigned MENU_TITLE_SIZE = 64;
  const unsigned MENU_BUTTON_TEXT_SIZE = 32;
  const unsigned SCREEN_HINT_SIZE = 20;
  const float GAME_OVER_DELAY = 0.5f;
} // namespace FlappyBird
