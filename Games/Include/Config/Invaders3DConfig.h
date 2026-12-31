// Copyright (c) 2026 Carlos Cortina

#pragma once

#include "Scene/Scene.h"

namespace Invaders3D {
  const int PLAYER_LIVES = 10;
  const float PLAYER_SPEED = 8;
  const float PLAYER_LIMIT_X = 6;
  const float PLAYER_ROLL_ANGLE = 25;
  const float PLAYER_HITBOX_RADIUS = 1;
  const float PLAYER_SHOOT_COOLDOWN_DURATION = 0.25f;
  const float PLAYER_BULLET_SPEED = 18;

  const glm::vec3 CAMERA_POSITION(0, 13, -7);
  const float CAMERA_ANGLE = 45;

  const sf::Vector2i WAVE_COUNT(5, 3);
  const float WAVE_SPACING_X = 2.8f;
  const float WAVE_SPACING_Z = 3;
  const float WAVE_START_Z = 12;
  const float WAVE_SPEED = 2;
  const float WAVE_SPEEDUP_FACTOR = 1.07f;
  const float WAVE_SHOOT_COOLDOWN_DURATION = 0.5f;
  const float WAVE_LIMIT_X = 7;
  const float WAVE_STEP_Z = 0.3f;
  const float WAVE_LOSE_Z = 5;

  const int ENEMY_LIVES = 2;
  const float ENEMY_HITBOX_RADIUS = 1;
  const float ENEMY_BULLET_SPEED = 10;

  const float BULLET_LIMIT_Z = 30;

  const float ENEMY_LASER_SOUND_PITCH = 0.6f;
  const float ENEMY_LASER_SOUND_VOLUME = 50;

  const int BUNKER_COUNT = 4;
  const sf::Vector2i BUNKER_PART_COUNT(8, 5);
  const glm::vec3 BUNKER_PART_SIZE(0.25f, 0.75f, 0.25f);
  const float BUNKER_SPACING_X = 3.6f;
  const float BUNKER_START_Z = 2.5f;

  const unsigned SCREEN_TITLE_SIZE = 64;
  const unsigned SCREEN_MESSAGE_SIZE = 30;
  const unsigned SCREEN_HINT_SIZE = 20;

  const sf::Color PLAYER_BULLET_COLOR(sf::Color::White);
  const sf::Color ENEMY_FULL_COLOR(sf::Color::White);
  const sf::Color ENEMY_HALF_COLOR(sf::Color::Red);
  const sf::Color ENEMY_BULLET_COLOR(255, 0, 50);
  const sf::Color STATS_SCORE_TEXT_COLOR(sf::Color::White);
  const sf::Color STATS_LIVES_TEXT_COLOR(sf::Color::White);
  const sf::Color STATS_HIGH_SCORE_TEXT_COLOR(255, 215, 0);
  const sf::Color SCREEN_BACKDROP_COLOR(6, 10, 18, 220);
  const sf::Color SCREEN_TITLE_COLOR(220, 70, 90);
  const sf::Color SCREEN_MESSAGE_COLOR(sf::Color::White);
  const sf::Color SCREEN_HINT_COLOR(150, 160, 175);

  const std::string SKYBOX_FOLDER = "Space";
  const std::string SPACESHIP_MODEL_FILENAME = "Ship/Ship.obj";
  const std::string ALIEN_MODEL_FILENAME = "Alien/Alien.obj";
  const std::string BULLET_MODEL_FILENAME = "Bullet/Bullet.obj";
  const std::string CUBE_MODEL_FILENAME = "Box/Box.obj";
  const std::string LASER_SOUND_FILENAME = "Laser.mp3";
  const std::string EXPLOSION_SOUND_FILENAME = "Explosion.mp3";

  const std::string_view STATS_HIGH_SCORE_KEY = "Invaders3D:Max Score";
} // namespace Invaders3D
