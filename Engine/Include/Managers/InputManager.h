#pragma once
#include "Utils/InputBindings.h"

#include <SFML/Window/Event.hpp>

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// Teclado, ratón y mando en este instante.
class InputDevice {
public:
  virtual ~InputDevice() = default;

  virtual bool KeyDown(sf::Keyboard::Scan key) const = 0; // tecla física pulsada ahora
  virtual bool MouseDown(sf::Mouse::Button button) const = 0; // botón del ratón pulsado ahora
  virtual bool JoystickDown(unsigned int id, unsigned int button) const = 0; // botón físico del mando id pulsado ahora
  virtual float JoystickAxis(unsigned int id, sf::Joystick::Axis axis) const = 0; // posición del eje entre -100 y 100
  virtual bool JoystickConnected(unsigned int) const { return false; } // el mando está conectado
  virtual std::optional<float> Trigger(unsigned int, bool) const { return std::nullopt; } // gatillo de 0 a 100 si el sistema lo da
};

class InputManager {
private:
  // Estado de una acción entre frames.
  struct ActionState {
    std::optional<bool> wasDown; // nivel en el último Update
    bool pressed = false; // la acción empezó a pulsarse en este frame
    bool released = false; // la acción dejó de pulsarse en este frame
  };

  const InputDevice *device_; // prestado, debe vivir más que el gestor
  std::unordered_multimap<int, Input::Binding> bindings_;
  std::unordered_map<int, ActionState> actions_; // una entrada por acción enlazada
  std::unordered_set<int> pressEvents_; // acciones pulsadas en este frame
  std::unordered_set<int> releaseEvents_; // acciones soltadas en este frame
  float wheelVertical_ = 0.f; // giro vertical acumulado en este frame (+ hacia arriba)
  float wheelHorizontal_ = 0.f; // giro horizontal acumulado en este frame (+ hacia la izquierda)
  sf::Vector2f mouseDelta_; // movimiento crudo del ratón en este frame
  bool paused_ = false; // en pausa o sin foco toda consulta responde en neutro

  Input::GamepadPreferences preferences_; // cómo quiere el jugador su mando
  std::uint64_t preferencesRevision_ = 0; // cuenta los cambios de preferencias
  Input::Device lastDevice_ = Input::Device::KeyboardMouse; // con qué se dio la última orden
  unsigned int activePad_ = 0; // mando de la última orden
  sf::Vector2i navigation_; // pulso de dirección de este frame
  sf::Vector2i heldDirection_; // dirección que ya estaba mantenida en el frame anterior
  float repeatElapsed_ = 0.f; // segundos con esa dirección mantenida desde el último pulso
  bool repeating_ = false; // ya repite con el intervalo corto

public:
  InputManager(); // usa el teclado, el ratón y el mando reales
  explicit InputManager(const InputDevice &device); // las pruebas inyectan un doble del hardware

  void Bind(int action, const Input::Binding &binding);
  void Clear(); // quita bindings y estado

  bool Pressed(int action) const; // la acción está pulsada
  bool JustPressed(int action) const; // la acción se activó en este frame
  bool JustReleased(int action) const; // la acción se soltó en este frame
  float WheelDelta(sf::Mouse::Wheel wheel = sf::Mouse::Wheel::Vertical) const; // giro de la rueda en este frame
  sf::Vector2f MouseDelta() const; // movimiento relativo del ratón, para cámaras

  // Preferencias del mando del jugador.
  const Input::GamepadPreferences &GetGamepadPreferences() const { return preferences_; }
  void SetGamepadPreferences(const Input::GamepadPreferences &preferences); // ajusta y guarda las preferencias
  std::uint64_t GamepadPreferencesRevision() const { return preferencesRevision_; } // cambia cuando cambian las preferencias
  Input::Device LastDevice() const { return lastDevice_; } // último dispositivo usado
  std::optional<unsigned int> ActiveGamepad() const; // mando en uso o conectado
  sf::Vector2i NavigationPulse() const; // pulsos para moverse por un menú
  sf::Vector2f PointerDirection() const; // palanca izquierda ajustada, mueve el cursor
  float GamepadAxis(unsigned int pad, sf::Joystick::Axis axis) const; // eje del mando entre -1 y 1, con zona muerta

  // Ciclo de cada frame, también paso a paso en las pruebas.
  void BeginFrame(); // descarta los flancos y la rueda del frame anterior
  void ProcessEvent(const sf::Event &event); // anota pulsaciones, sueltas y giros de rueda
  void Update(float deltaTime = 0.f); // calcula los flancos antes de la escena
  void SetPaused(bool paused); // al pausar o perder el foco todo vuelve a neutro

  // Consultas para las herramientas.
  std::vector<std::pair<int, Input::Binding>> Bindings() const; // cada control enlazado, ordenado por acción
  bool IsPaused() const { return paused_; } // en neutro, nada cuenta como pulsado

private:
  bool IsDown(int action) const; // nivel real, sin tener en cuenta la pausa
  void TrackDevice(const sf::Event &event); // anota el último dispositivo usado
  sf::Vector2i NavigationDirection() const; // dirección mantenida ahora en la palanca o en la cruceta
  bool TriggerDown(const Input::Gamepad &binding) const; // L2 o R2 leídos como gatillos
  bool Pressed(const Input::Keyboard &) const;
  bool Pressed(const Input::Mouse &) const;
  bool Pressed(const Input::Gamepad &) const;
  bool Pressed(const Input::Axis &) const;
};
