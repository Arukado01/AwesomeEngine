// Copyright (c) 2026 Carlos Cortina

#pragma once

#include "Scene/Scene.h"

namespace Menu {
  const std::array BUTTONS_NAMES =
      {
          "Clicker", "MemoryCard", "TicTacToe", "MineSweeper",
          "Runner", "Tetris", "Pong", "Breakout",
          "FlappyBird", "SpaceInvaders", "Bounce", "SpaceFighter", "Invaders3D"};

  const int BUTTONS_PER_ROW = 4;
  const float BUTTONS_PADDING_RATIO = 0.5f;

  const int BUTTON_TEXT_SIZE = 24;

  const int CONTROLS_TEXT_SIZE = 30;

  const float MUSIC_VOLUME = 5;
  const float MUSIC_PITCH = 1;

  const sf::Color BUTTON_COLOR(150, 150, 225);
  const sf::Color BUTTON_HOVERED_COLOR(sf::Color::Cyan);
  const sf::Color BUTTON_TEXT_COLOR(sf::Color::Black);
  const sf::Color CONTROLS_TEXT_COLOR(175, 175, 175);
  const sf::Color CONTROLS_BACKGROUND_COLOR(0, 0, 0, 225);

  const std::string BUTTON_TEXTURE_FILENAME = "Button.png";
  const std::string MUSIC_FILENAME = "Music.mp3";

  const std::array CONTROLS_TEXTS =
      {
          R"(Clicker
            Hit: Mouse Left / Gamepad South)",

          R"(MemoryCard
            Reveal: Mouse Button / Gamepad Button)",

          R"(Tic-Tac-Toe
            Select: Mouse Button / Gamepad Button)",

          R"(Minesweeper
            Reveal: Mouse Left / Gamepad South
            Toggle Flag: Mouse Right / Gamepad West)",

          R"(Runner
            Jump: Space / Gamepad South
            Crouch: Left Ctrl / Gamepad West
            Fast Fall: S / Stick Y)",

          R"(Tetris
            Move: Left / Right / A / D / Stick X
            Rotate: Up / W / Gamepad North
            Soft Drop: Down / S / Stick Y
            Hard Drop: Space / Gamepad South)",

          R"(Pong
            Move: W / S / Stick Y)",

          R"(Breakout
            Move: Mouse X / Stick X)",

          R"(Flappy Bird
            No controls - AI plays)",

          R"(Space Invaders
            Move: Left / Right / A / D / Stick X
            Shoot: Space / Gamepad South)",

          R"(Bounce
            Move: W / S / Stick Y)",

          R"(SpaceFighter
            Look: Mouse / Right Stick
            Move: W / A / S / D / Left Stick
            Up: Space / Gamepad South
            Down: Left Ctrl / Gamepad East
            Roll: Q / E / Gamepad L1 / R1
            Boost: Left Shift / Gamepad L2
            Shoot: Mouse Left / Gamepad R2
            Camera: C / Gamepad L3)",

          R"(Invaders3D
            Move: A / D
            Shoot: Space)",
  };
} // namespace Menu