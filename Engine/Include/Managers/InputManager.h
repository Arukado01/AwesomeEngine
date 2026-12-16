#pragma once
#include "Utils/InputBindings.h"

#include <SFML/Window/Event.hpp>

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// Estado instantáneo de teclado, ratón y mando; el motor lee SFML y las pruebas usan un doble.
class InputDevice {
public:
  virtual ~InputDevice() = default;

  virtual bool KeyDown(sf::Keyboard::Scan key) const = 0; // tecla física pulsada ahora
  virtual bool MouseDown(sf::Mouse::Button button) const = 0; // botón del ratón pulsado ahora
  virtual bool JoystickDown(unsigned int id, unsigned int button) const = 0; // botón físico del mando id pulsado ahora
  virtual float JoystickAxis(unsigned int id, sf::Joystick::Axis axis) const = 0; // posición del eje entre -100 y 100
  virtual bool JoystickConnected(unsigned int) const { return false; } // el mando id está conectado; un doble sin mandos no lo redefine
  virtual std::optional<float> Trigger(unsigned int, bool) const { return std::nullopt; } // un gatillo leído aparte, de 0 a 100 (true: el izquierdo); nada si el sistema no lo da
};

class InputManager {
private:
  // Lo que se recuerda de cada acción entre frames para calcular sus flancos.
  struct ActionState {
    std::optional<bool> wasDown; // nivel en el último Update; vacío tras pausar o enlazar: aún no hay referencia
    bool pressed = false; // la acción empezó a pulsarse en este frame
    bool released = false; // la acción dejó de pulsarse en este frame
  };

  const InputDevice *device_; // prestado: debe vivir más que el gestor
  std::unordered_multimap<int, Input::Binding> bindings_;
  std::unordered_map<int, ActionState> actions_; // una entrada por acción enlazada
  std::unordered_set<int> pressEvents_; // acciones con algún control pulsado en los eventos de este frame
  std::unordered_set<int> releaseEvents_; // acciones con algún control soltado en los eventos de este frame
  float wheelVertical_ = 0.f; // giro vertical acumulado en este frame (+ hacia arriba)
  float wheelHorizontal_ = 0.f; // giro horizontal acumulado en este frame (+ hacia la izquierda)
  sf::Vector2f mouseDelta_; // movimiento crudo del ratón en este frame; sigue llegando aunque esté capturado
  bool paused_ = false; // en pausa o sin foco toda consulta responde en neutro

  Input::GamepadPreferences preferences_; // cómo quiere el jugador su mando
  std::uint64_t preferencesRevision_ = 0; // cuenta los cambios de preferencias
  Input::Device lastDevice_ = Input::Device::KeyboardMouse; // con qué se dio la última orden
  unsigned int activePad_ = 0; // mando que dio la última orden; el 0 mientras no se use otro
  sf::Vector2i navigation_; // pulso de dirección de este frame
  sf::Vector2i heldDirection_; // dirección que ya estaba mantenida en el frame anterior
  float repeatElapsed_ = 0.f; // segundos con esa dirección mantenida desde el último pulso
  bool repeating_ = false; // ya pasó la espera inicial: los pulsos siguen el intervalo corto

public:
  InputManager(); // usa el teclado, el ratón y el mando reales
  explicit InputManager(const InputDevice &device); // las pruebas inyectan un doble del hardware

  void Bind(int action, const Input::Binding &binding);
  void Clear(); // quita bindings y estado del frame: cada escena empieza limpia

  bool Pressed(int action) const; // nivel: algún control de la acción está pulsado ahora
  bool JustPressed(int action) const; // flanco: la acción se activó en este frame
  bool JustReleased(int action) const; // flanco: la acción se soltó en este frame
  float WheelDelta(sf::Mouse::Wheel wheel = sf::Mouse::Wheel::Vertical) const; // giro de la rueda en este frame
  sf::Vector2f MouseDelta() const; // movimiento relativo del ratón en este frame, para cámaras con el ratón capturado

  // Mando: preferencias del jugador y lo que una interfaz necesita de él.
  const Input::GamepadPreferences &GetGamepadPreferences() const { return preferences_; }
  void SetGamepadPreferences(const Input::GamepadPreferences &preferences); // se ajustan a sus intervalos; el motor las guarda en Save.json
  std::uint64_t GamepadPreferencesRevision() const { return preferencesRevision_; } // cambia cuando cambian las preferencias
  Input::Device LastDevice() const { return lastDevice_; } // teclado y ratón, o mando: con qué se dio la última orden
  std::optional<unsigned int> ActiveGamepad() const; // el mando en uso u otro conectado; vacío si no hay ninguno
  sf::Vector2i NavigationPulse() const; // dirección para moverse por un menú: un pulso al inclinar la palanca o pulsar la cruceta, y repeticiones mientras se mantiene
  sf::Vector2f PointerDirection() const; // palanca izquierda con zona muerta, sensibilidad e inversión: mueve el cursor, también con la pausa abierta

  // Ciclo de cada frame: lo dirige el motor y las pruebas lo reproducen paso a paso.
  void BeginFrame(); // descarta los flancos y la rueda del frame anterior
  void ProcessEvent(const sf::Event &event); // anota pulsaciones, sueltas y giros de rueda
  void Update(float deltaTime = 0.f); // calcula los flancos justo antes de que la escena los consulte; el tiempo cuenta para repetir la dirección mantenida
  void SetPaused(bool paused); // al pausar o perder el foco todo vuelve a neutro

  // Consultas para las herramientas: no cambian nada.
  std::vector<std::pair<int, Input::Binding>> Bindings() const; // cada control enlazado, ordenado por acción
  bool IsPaused() const { return paused_; } // en neutro: toda consulta responde como si nada estuviera pulsado

private:
  bool IsDown(int action) const; // nivel real, sin tener en cuenta la pausa
  void TrackDevice(const sf::Event &event); // anota con qué se dio la última orden y con qué mando
  sf::Vector2i NavigationDirection() const; // dirección mantenida ahora en la palanca o en la cruceta
  bool TriggerDown(const Input::Gamepad &binding) const; // L2 o R2 leídos de los gatillos, donde no son botones
  bool Pressed(const Input::Keyboard &) const;
  bool Pressed(const Input::Mouse &) const;
  bool Pressed(const Input::Gamepad &) const;
  bool Pressed(const Input::Axis &) const;
};
