#pragma once
#include <SFML/Window/Event.hpp>

enum class EngineShortcut; // Core/EngineShortcuts.h

struct EngineVisitor {
  class Engine &engine; // Forward Declaration

  void Run(EngineShortcut shortcut); // ejecuta el atajo del motor que corresponde a una tecla o a un botón

  void operator()(const sf::Event::Closed &);
  void operator()(const sf::Event::Resized &);
  void operator()(const sf::Event::FocusLost &);
  void operator()(const sf::Event::FocusGained &);
  void operator()(const sf::Event::JoystickConnected &);
  void operator()(const sf::Event::JoystickDisconnected &);
  void operator()(const sf::Event::KeyPressed &);
  void operator()(const sf::Event::JoystickButtonPressed &);
  void operator()(const auto &) {}
};
