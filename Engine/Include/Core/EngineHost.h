#pragma once
#include <SFML/System/Time.hpp>
#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>

#include <bitset>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "Graphics/PresentationSurface.h"

namespace sf {
  class RenderWindow;
} // namespace sf

// Dónde compone el motor el frame del juego.
enum class PresentTarget {
  Window, // en la ventana, como el juego independiente
  Texture // en una textura que muestra el anfitrión
};

// Reproducción que pide el anfitrión.
enum class PlaybackState {
  Playing, // la escena avanza cada frame
  Paused, // se dibuja sin avanzar
  Stopped // en el menú, sin avanzar
};

// Lo que decide quien aloja el motor.
class EngineHost {
public:
  virtual ~EngineHost() = default;

  // Ventana del anfitrión, o nula para que el motor cree la suya.
  virtual sf::RenderWindow *Window() { return nullptr; }
  // Escena inicial que pide el anfitrión, vacía para la del proyecto.
  virtual std::string FirstScene() const { return {}; }
  // Dónde se dibuja el frame del juego.
  virtual PresentTarget Target() const { return PresentTarget::Window; }
  // Parte de la ventana donde se ve el juego.
  virtual std::optional<PresentationSurface> Surface(sf::Vector2u) const { return std::nullopt; }
  // Foco de juego, por defecto el de la ventana.
  virtual bool GameHasFocus(bool windowHasFocus) const { return windowHasFocus; }
  // Para también el reloj al perder el foco de juego.
  virtual bool PauseWithoutFocus() const { return true; }
  // Devuelve false si el anfitrión ya pone el cursor del sistema.
  virtual bool DrawEngineCursor() const { return true; }
  // El juego pidió salir y el anfitrión decide.
  virtual void OnCloseRequest() {}
  // El juego pidió alternar la pantalla completa.
  virtual void OnDisplayModeRequest() {}
  // Encierra o suelta el ratón cuando lo pide la escena.
  virtual bool ConfineMouse(bool) { return false; }
};

// Escena inicial del anfitrión o del proyecto, o el menú.
std::string ResolveFirstScene(std::string_view hostScene, std::string_view projectScene, std::span<const std::string> registered);

// Pasa las posiciones del ratón al origen de la textura.
sf::Event ToTargetCoordinates(const sf::Event &event, sf::Vector2i origin);

// Descarta las repeticiones de una tecla mantenida.
class KeyRepeatFilter {
public:
  bool Accept(const sf::Event &event); // false si es una repetición
  void Reset(); // olvida las teclas pulsadas

private:
  std::bitset<sf::Keyboard::ScancodeCount> down_; // teclas pulsadas que llegaron al juego
  bool dropText_ = false; // descarta también el texto de una repetición
};

// Lo que queda en pausa en un frame.
struct PauseState {
  bool scene = false; // para el reloj y avisa a la escena
  bool input = false; // deja la entrada en neutro y suelta el ratón

  bool operator==(const PauseState &) const = default;
};

// Decide qué se pausa por ventana modal, foco y reproducción.
PauseState ResolvePause(bool modalOpen, bool gameFocus, PlaybackState playback, bool pauseWithoutFocus);

// Jugar, pausar, avanzar pasos y detener.
class Playback {
public:
  PlaybackState State() const { return state_; }
  void Play(); // vuelve a avanzar cada frame y descarta los pasos pendientes
  void Pause(); // solo pausa si estaba jugando
  void Stop(); // espera a jugar y descarta los pasos
  void Step(); // deja la reproducción en pausa y añade un paso
  bool TakeStep(); // consume un paso pendiente

  // Delta de un paso, un frame al límite de FPS.
  static sf::Time StepDelta(unsigned int frameRateLimit, sf::Time maximumDelta);

private:
  PlaybackState state_ = PlaybackState::Playing;
  unsigned int pendingSteps_ = 0; // pasos pedidos que aún no se ejecutaron
};
