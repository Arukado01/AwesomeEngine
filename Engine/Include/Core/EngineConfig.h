#pragma once
#include <SFML/Graphics/Color.hpp>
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

// Los valores por defecto son los de Content/Config.json: se usan si un campo falta o no es válido.
struct EngineConfig {
  std::string windowTitle = "Awesome Engine";
  sf::Vector2f windowSize = {800.f, 800.f};
  sf::Vector2u minimumWindowSize = {400, 400}; // la ventana no se encoge por debajo de esto; sin declararlo, la mitad de windowSize
  unsigned int frameRateLimit = 120;
  bool disableSfmlLogs = true;
  sf::Time maximumDeltaTime = sf::seconds(0.03f);
  float globalVolume = 100.f;
  sf::Color backgroundColor = {100, 100, 100};
  float cursorSize = 24.f;
  float cursorSpeed = 800.f;
  float joystickDeadzone = 0.1f;
  std::string firstScene = "Menu"; // escena con la que arranca el ejecutable y a la que se vuelve al pedir el menú; por defecto, el menú del motor
  std::vector<GameEntry> games;
  std::size_t configuredGames = 0; // las primeras entradas de games vienen de Config.json; las siguientes, del registro generado
  std::vector<std::string> issues; // un mensaje por problema (archivo, campo y causa); el motor los registra al arrancar

  EngineConfig(); // nunca lanza: un archivo dañado deja diagnóstico y valores por defecto
  // Para las herramientas: lee el texto de un Content/Config.json sin tocar gConfig ni añadir los juegos generados.
  static EngineConfig Parse(std::string_view text);

private:
  struct Unread {}; // solo los valores por defecto, sin leer nada
  explicit EngineConfig(Unread) {}
  void ReadFile(); // lee Content/Config.json campo a campo
  void Read(std::istream &input); // el documento ya abierto; los diagnósticos nombran Content/Config.json
};

namespace GeneratedProjects {
  // La define el registro generado de cada ejecutable; solo añade datos porque corre mientras se construye gConfig.
  void AppendMenuEntries(std::vector<GameEntry> &games);
} // namespace GeneratedProjects

inline const EngineConfig gConfig;
