#pragma once
#include "Utils/InputBindings.h"

#include <SFML/Window/Event.hpp>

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

  // Ciclo de cada frame, también paso a paso en las pruebas.
  void BeginFrame(); // descarta los flancos y la rueda del frame anterior
  void ProcessEvent(const sf::Event &event); // anota pulsaciones, sueltas y giros de rueda
  void Update(); // calcula los flancos antes de la escena
  void SetPaused(bool paused); // al pausar o perder el foco todo vuelve a neutro

  // Consultas para las herramientas.
  std::vector<std::pair<int, Input::Binding>> Bindings() const; // cada control enlazado, ordenado por acción
  bool IsPaused() const { return paused_; } // en neutro, nada cuenta como pulsado

private:
  bool IsDown(int action) const; // nivel real, sin tener en cuenta la pausa
  bool Pressed(const Input::Keyboard &) const;
  bool Pressed(const Input::Mouse &) const;
  bool Pressed(const Input::Gamepad &) const;
  bool Pressed(const Input::Axis &) const;
};
