#pragma once
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/String.hpp>
#include <SFML/System/Time.hpp>
#include <SFML/System/Vector2.hpp>
#include <cstddef>
#include <iosfwd>
#include <string>
#include <string_view>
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
  sf::Vector2u minimumWindowSize = {400, 400}; // tamaño mínimo de la ventana
  unsigned int frameRateLimit = 120;
  bool disableSfmlLogs = true;
  sf::Time maximumDeltaTime = sf::seconds(0.03f);
  float globalVolume = 100.f;
  sf::Color backgroundColor = {100, 100, 100};
  float cursorSize = 24.f;
  float cursorSpeed = 800.f;
  float joystickDeadzone = 0.1f;
  std::string firstScene = "Menu"; // escena inicial, el menú por defecto
  std::vector<GameEntry> games;
  std::size_t configuredGames = 0; // juegos que vienen de Config.json
  std::vector<std::string> issues; // un mensaje por problema

  EngineConfig(); // nunca lanza
  // Lee un Config.json sin tocar gConfig.
  static EngineConfig Parse(std::string_view text);
  // Título de la ventana en UTF-8.
  sf::String Title() const;

private:
  struct Unread {}; // solo los valores por defecto, sin leer nada
  explicit EngineConfig(Unread) {}
  void ReadFile(); // lee Content/Config.json campo a campo
  void Read(std::istream &input); // lee un documento ya abierto
};

namespace GeneratedProjects {
  // La define el registro generado de cada ejecutable.
  void AppendMenuEntries(std::vector<GameEntry> &games);
} // namespace GeneratedProjects

inline const EngineConfig gConfig;
