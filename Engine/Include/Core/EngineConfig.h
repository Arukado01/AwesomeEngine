#pragma once
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Time.hpp>
#include <SFML/System/Vector2.hpp>
#include <cstddef>
#include <string>
#include <vector>

/* Juego registrado para el menú principal, cargado desde Config.json. */
struct GameEntry {
  std::string name;     // nombre de la escena registrado en SceneFactory
  std::string title;    // título visible en el botón del menú
  std::string controls; // controles mostrados en la pantalla de ayuda
};

// Valores por defecto de Content/Config.json.
struct EngineConfig {
  std::string windowTitle = "Awesome Engine";
  sf::Vector2f windowSize = {800.f, 800.f};
  unsigned int frameRateLimit = 120;
  bool disableSfmlLogs = true;
  sf::Time maximumDeltaTime = sf::seconds(0.03f);
  float globalVolume = 100.f;
  sf::Color backgroundColor = {100, 100, 100};
  float cursorSize = 24.f;
  float cursorSpeed = 800.f;
  float joystickDeadzone = 0.1f;
  std::vector<GameEntry> games;
  std::size_t configuredGames = 0; // juegos que vienen de Config.json
  std::vector<std::string> issues; // un mensaje por problema

  EngineConfig(); // nunca lanza

private:
  void ReadFile(); // lee Content/Config.json campo a campo
};

namespace GeneratedProjects {
  // La define el registro generado de cada ejecutable.
  void AppendMenuEntries(std::vector<GameEntry> &games);
} // namespace GeneratedProjects

inline const EngineConfig gConfig;
