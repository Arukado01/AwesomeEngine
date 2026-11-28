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
  Window, // en la ventana, dentro de la superficie: el juego independiente
  Texture // en una textura del tamaño de la superficie, que el anfitrión muestra donde quiera
};

// Reproducción que pide el anfitrión.
enum class PlaybackState {
  Playing, // la escena avanza cada frame
  Paused, // la escena se dibuja pero no avanza, salvo los pasos pedidos
  Stopped // se volvió al menú y nada avanza hasta que se pida jugar
};

// Quien aloja el motor decide ventana, superficie, foco de juego y qué hacer con el cierre y la pantalla completa; sin redefinir nada es el juego independiente.
class EngineHost {
public:
  virtual ~EngineHost() = default;

  // Ventana del anfitrión, ya creada y configurada, que el motor no recrea ni ajusta; nula: el motor crea, configura, lee y presenta la suya. Se consulta al crear el motor.
  virtual sf::RenderWindow *Window() { return nullptr; }
  // Escena con la que arranca el motor; vacía: la que declare el proyecto (firstScene de Config.json), que por defecto es el menú.
  virtual std::string FirstScene() const { return {}; }
  // Destino del frame del juego; se consulta al crear el motor y no cambia después.
  virtual PresentTarget Target() const { return PresentTarget::Window; }
  // Rectángulo de la ventana donde se presenta el juego; vacío: toda la ventana. Debe ser el mismo durante todo un frame.
  virtual std::optional<PresentationSurface> Surface(sf::Vector2u) const { return std::nullopt; }
  // Foco de juego: sin él la entrada responde en neutro y no se captura el ratón. Por defecto es el foco de la ventana.
  virtual bool GameHasFocus(bool windowHasFocus) const { return windowHasFocus; }
  // true: sin foco de juego también se para el reloj, como en el juego independiente; false: la escena sigue avanzando.
  virtual bool PauseWithoutFocus() const { return true; }
  // false: el motor no dibuja su cursor porque el anfitrión ya pone el del sistema con su imagen (R22, R29).
  virtual bool DrawEngineCursor() const { return true; }
  // Con ventana del anfitrión: el juego pidió salir (botón Salir o un evento Closed entregado). El anfitrión decide cuándo cerrar.
  virtual void OnCloseRequest() {}
  // Con ventana del anfitrión: el juego pidió alternar la pantalla completa (Alt+Enter). El motor no recrea esa ventana.
  virtual void OnDisplayModeRequest() {}
  // La escena pidió encerrar el ratón (true) o se suelta (false); llega solo cuando cambia, y el motor ya comprobó foco y pausa.
  // true: lo encierra el anfitrión donde se ve el juego; false: el motor lo encierra en su ventana, como el juego independiente.
  virtual bool ConfineMouse(bool) { return false; }
};

// Escena inicial: la que pide el anfitrión o, si no pide ninguna, la del proyecto; una que no esté registrada acaba en el menú.
std::string ResolveFirstScene(std::string_view hostScene, std::string_view projectScene, std::span<const std::string> registered);

// Traslada al origen de la textura del juego las posiciones del ratón y del tacto de un evento; los demás eventos no cambian.
sf::Event ToTargetCoordinates(const sf::Event &event, sf::Vector2i origin);

// Descarta las repeticiones que genera el sistema al mantener una tecla, para anfitriones con la repetición activada (H-28).
class KeyRepeatFilter {
public:
  bool Accept(const sf::Event &event); // false: es una repetición y no debe llegar al juego
  void Reset(); // olvida las teclas pulsadas: llamarlo cuando el juego pierde el foco, porque sus sueltas ya no le llegan

private:
  std::bitset<sf::Keyboard::ScancodeCount> down_; // teclas cuya pulsación llegó al juego y que aún no se soltaron
  bool dropText_ = false; // el carácter que sigue a una pulsación repetida también es repetición
};

// Lo que queda en pausa en un frame.
struct PauseState {
  bool scene = false; // el reloj de juego se para, la escena no avanza y recibe OnPause
  bool input = false; // la entrada responde en neutro y se suelta el ratón capturado

  bool operator==(const PauseState &) const = default;
};

// La ventana modal y la reproducción paran la escena; sin foco de juego la entrada queda en neutro y el reloj solo se para si el anfitrión lo pide.
PauseState ResolvePause(bool modalOpen, bool gameFocus, PlaybackState playback, bool pauseWithoutFocus);

// Jugar, pausar, avanzar pasos sueltos y detener; cada paso pedido vale por exactamente un Update.
class Playback {
public:
  PlaybackState State() const { return state_; }
  void Play(); // vuelve a avanzar cada frame y descarta los pasos pendientes
  void Pause(); // solo si estaba jugando: detenida sigue detenida
  void Stop(); // espera a que se pida jugar y descarta los pasos pendientes
  void Step(); // deja la reproducción en pausa y añade un paso
  bool TakeStep(); // consume un paso pendiente; false si no queda ninguno

  // Delta de un paso: un frame al límite de FPS (60 si no hay límite), con el mismo tope que el delta real.
  static sf::Time StepDelta(unsigned int frameRateLimit, sf::Time maximumDelta);

private:
  PlaybackState state_ = PlaybackState::Playing;
  unsigned int pendingSteps_ = 0; // pasos pedidos que aún no se ejecutaron
};
