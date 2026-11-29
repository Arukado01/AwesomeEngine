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

// Los valores por defecto son los de Content/Config.json: se usan si un campo falta o no es válido.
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
  std::size_t configuredGames = 0; // las primeras entradas de games vienen de Config.json; las siguientes, del registro generado
  std::vector<std::string> issues; // un mensaje por problema (archivo, campo y causa); el motor los registra al arrancar

  EngineConfig(); // nunca lanza: un archivo dañado deja diagnóstico y valores por defecto

private:
  void ReadFile(); // lee Content/Config.json campo a campo
};

namespace GeneratedProjects {
  // La define el registro generado de cada ejecutable; solo añade datos porque corre mientras se construye gConfig.
  void AppendMenuEntries(std::vector<GameEntry> &games);
} // namespace GeneratedProjects

inline const EngineConfig gConfig;
