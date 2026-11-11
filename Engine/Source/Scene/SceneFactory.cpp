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

#include "Scene/Menu/Menu.h"
#include "Scene/ProjectRegistry.h"

// Fábrica del showcase de transición (F4): las nueve demos siguen aquí hasta que F4B las saque a su proyecto.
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

    scenes.emplace("Menu", std::make_unique<Menu::Game>(context));

    GeneratedProjects::RegisterScenes(scenes, context); // escenas de Games/Projects/*.json; falla ante un nombre repetido

    return scenes;
  }
} // namespace SceneFactory
