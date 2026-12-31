// Copyright (c) 2026 Carlos Cortina

#include "Scene/SceneFactory.h"

#include "Bounce.h"
#include "Clicker.h"
#include "MemoryCard.h"
#include "TicTacToe.h"
#include "MineSweeper.h"
#include "Runner.h"
#include "Tetris.h"
#include "Pong.h"
#include "Breakout.h"
#include "FlappyBird.h"
#include "SpaceInvaders.h"
#include "Menu.h"
#include "SpaceFighter.h"
#include "Invaders3D.h"

namespace SceneFactory {
  Scenes CreateScenes(EngineContext &context) {
    Scenes scenes;

    scenes.emplace("Bounce", std::make_unique<Bounce::Game>(context));
    scenes.emplace("Clicker", std::make_unique<Clicker::Game>(context));
    scenes.emplace("MemoryCard", std::make_unique<MemoryCard::Game>(context));
    scenes.emplace("TicTacToe", std::make_unique<TicTacToe::Game>(context));
    scenes.emplace("MineSweeper", std::make_unique<MineSweeper::Game>(context));
    scenes.emplace("Runner", std::make_unique<Runner::Game>(context));
    scenes.emplace("Tetris", std::make_unique<Tetris::Game>(context));
    scenes.emplace("Pong", std::make_unique<Pong::Game>(context));
    scenes.emplace("Breakout", std::make_unique<Breakout::Game>(context));
    scenes.emplace("FlappyBird", std::make_unique<FlappyBird::Game>(context));
    scenes.emplace("SpaceInvaders", std::make_unique<SpaceInvaders::Game>(context));
    scenes.emplace("Menu", std::make_unique<Menu::Game>(context));
    scenes.emplace("SpaceFighter", std::make_unique<SpaceFighter::Game>(context));
    scenes.emplace("Invaders3D", std::make_unique<Invaders3D::Game>(context));

    return scenes;
  }
} // namespace SceneFactory
