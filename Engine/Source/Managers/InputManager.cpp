#include "Managers/InputManager.h"

#include <algorithm>
#include <cmath>

#include <SFML/Window/Joystick.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/Mouse.hpp>

#include <algorithm>
#include <variant>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <xinput.h>
#endif

namespace {
#ifdef _WIN32
  using XInputGetStateFunction = DWORD(WINAPI *)(DWORD, XINPUT_STATE *);

  // XInputGetState de la primera versión de XInput que tenga el sistema, cargada al primer uso para no enlazarla; nula si no hay ninguna.
  XInputGetStateFunction XInputGetStateLoaded() {
    static const XInputGetStateFunction function = [] {
      for (const char *library : {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"}) {
        if (const HMODULE module = LoadLibraryA(library)) {
          if (const FARPROC address = GetProcAddress(module, "XInputGetState")) {
            return reinterpret_cast<XInputGetStateFunction>(reinterpret_cast<void (*)()>(address));
          }
        }
      }
      return XInputGetStateFunction{};
    }();
    return function;
  }
#endif

  // Lee el hardware real: teclado y ratón al instante; el mando, según la última actualización de la ventana.
  class SfmlInputDevice final : public InputDevice {
  public:
    bool KeyDown(sf::Keyboard::Scan key) const override { return sf::Keyboard::isKeyPressed(key); }
    bool MouseDown(sf::Mouse::Button button) const override { return sf::Mouse::isButtonPressed(button); }
    bool JoystickDown(unsigned int id, unsigned int button) const override { return sf::Joystick::isButtonPressed(id, button); }
    float JoystickAxis(unsigned int id, sf::Joystick::Axis axis) const override { return sf::Joystick::getAxisPosition(id, axis); }
    bool JoystickConnected(unsigned int id) const override { return sf::Joystick::isConnected(id); }

    // En Windows, los gatillos de un mando de Xbox se leen de XInput, que los da por separado: en el eje Z que comparten, pulsados a la vez se anulan.
    // El mando de Xbox enésimo de SFML es el enésimo conectado de XInput.
    std::optional<float> Trigger(unsigned int id, bool left) const override {
#ifdef _WIN32
      constexpr unsigned int microsoft = 0x045E;
      const XInputGetStateFunction getState = XInputGetStateLoaded();
      if (!getState || !sf::Joystick::isConnected(id) || sf::Joystick::getIdentification(id).vendorId != microsoft) {
        return std::nullopt;
      }
      unsigned int order = 0;
      for (unsigned int other = 0; other < id; ++other) {
        order += sf::Joystick::isConnected(other) && sf::Joystick::getIdentification(other).vendorId == microsoft ? 1u : 0u;
      }
      for (DWORD slot = 0; slot < XUSER_MAX_COUNT; ++slot) {
        XINPUT_STATE state{};
        if (getState(slot, &state) != ERROR_SUCCESS) {
          continue;
        }
        if (order == 0) {
          return static_cast<float>(left ? state.Gamepad.bLeftTrigger : state.Gamepad.bRightTrigger) * 100.f / 255.f;
        }
        --order;
      }
#else
      (void)id;
      (void)left;
#endif
      return std::nullopt;
    }
  };

  const SfmlInputDevice sfmlDevice{}; // no guarda estado: todos los gestores comparten la misma instancia

  // Anota la acción de cada binding de tipo T cuyo control coincide con el del evento.
  template <typename T, typename Match>
  void MarkActions(const std::unordered_multimap<int, Input::Binding> &bindings,
                   std::unordered_set<int> &actions, Match matches) {
    for (const auto &[action, binding] : bindings) {
      if (const T *control = std::get_if<T>(&binding); control && matches(*control)) {
        actions.insert(action);
      }
    }
  }

  // Traduce el botón lógico (South) al físico del mando concreto (1 en Xbox, otro en PlayStation) y exige que sea el mismo id de mando. Sin esto, el botón de un mando desconocido dispararía.
  bool SameJoystickButton(const Input::Gamepad &binding, unsigned int id, unsigned int button) {
    return binding.id == static_cast<int>(id) &&
           Input::LogicalToHardware(binding.button, binding.id) == static_cast<int>(button);
  }
} // namespace

InputManager::InputManager() : InputManager(sfmlDevice) {}
InputManager::InputManager(const InputDevice &device) : device_(&device) {
  Input::SetGamepadProfile(preferences_.profile); // el perfil con que traduce todo el motor es el de este gestor
}

void InputManager::SetGamepadPreferences(const Input::GamepadPreferences &preferences) {
  const Input::GamepadPreferences sane = Input::Sanitize(preferences);
  Input::SetGamepadProfile(sane.profile);
  if (sane == preferences_) {
    return;
  }
  preferences_ = sane;
  ++preferencesRevision_;
  // Otro reparto de botones cambia el nivel de las acciones: la próxima muestra solo sirve de referencia.
  for (auto &entry : actions_) {
    entry.second.wasDown.reset();
  }
  heldDirection_ = NavigationDirection(); // lo que ya estaba inclinado no da un pulso por cambiar un ajuste
  repeatElapsed_ = 0.f;
  repeating_ = false;
}

std::optional<unsigned int> InputManager::ActiveGamepad() const {
  if (device_->JoystickConnected(activePad_)) {
    return activePad_;
  }
  for (unsigned int id = 0; id < sf::Joystick::Count; ++id) {
    if (device_->JoystickConnected(id)) {
      return id;
    }
  }
  return std::nullopt;
}

sf::Vector2i InputManager::NavigationPulse() const { return paused_ ? sf::Vector2i{} : navigation_; }

sf::Vector2f InputManager::PointerDirection() const {
  const sf::Vector2f direction(device_->JoystickAxis(activePad_, sf::Joystick::Axis::X) / 100 * (preferences_.invertX ? -1.f : 1.f),
                               device_->JoystickAxis(activePad_, sf::Joystick::Axis::Y) / 100 * (preferences_.invertY ? -1.f : 1.f));
  // Dentro de la zona muerta la palanca no cuenta; fuera, vale lo que marca, por la sensibilidad.
  return direction.length() > preferences_.deadzone ? direction * preferences_.sensitivity : sf::Vector2f{};
}

sf::Vector2i InputManager::NavigationDirection() const {
  const auto axis = [this](sf::Joystick::Axis which) { return device_->JoystickAxis(activePad_, which) / 100; };
  const auto sign = [](float value, float threshold) { return value > threshold ? 1 : (value < -threshold ? -1 : 0); };
  sf::Vector2i direction(sign(axis(sf::Joystick::Axis::X) * (preferences_.invertX ? -1.f : 1.f), preferences_.deadzone),
                         sign(axis(sf::Joystick::Axis::Y) * (preferences_.invertY ? -1.f : 1.f), preferences_.deadzone));
  // La cruceta manda sobre la palanca. SFML la da positiva hacia arriba; en pantalla, arriba es negativo.
  if (const int x = sign(axis(sf::Joystick::Axis::PovX), 0.5f)) {
    direction.x = x;
  }
  if (const int y = sign(axis(sf::Joystick::Axis::PovY), 0.5f)) {
    direction.y = -y;
  }
  return direction;
}

void InputManager::TrackDevice(const sf::Event &event) {
  // MouseMoved no cuenta: también llega cuando la palanca mueve el cursor. El movimiento crudo solo lo da el ratón.
  if (event.is<sf::Event::KeyPressed>() || event.is<sf::Event::MouseButtonPressed>() || event.is<sf::Event::MouseWheelScrolled>() ||
      event.is<sf::Event::MouseMovedRaw>()) {
    lastDevice_ = Input::Device::KeyboardMouse;
  } else if (const auto *button = event.getIf<sf::Event::JoystickButtonPressed>()) {
    lastDevice_ = Input::Device::Gamepad;
    activePad_ = button->joystickId;
  } else if (const auto *moved = event.getIf<sf::Event::JoystickMoved>()) {
    if (std::abs(moved->position) > preferences_.deadzone * 100) { // el temblor de una palanca en reposo no es una orden
      lastDevice_ = Input::Device::Gamepad;
      activePad_ = moved->joystickId;
    }
  }
}

void InputManager::Bind(int action, const Input::Binding &binding) {
  bindings_.emplace(action, binding);
  // Un control nuevo cambia el nivel de la acción: la próxima muestra solo sirve de referencia.
  actions_[action].wasDown.reset();
}

void InputManager::Clear() {
  bindings_.clear();
  actions_.clear();
  BeginFrame();
}

bool InputManager::Pressed(int action) const { return !paused_ && IsDown(action); }

bool InputManager::JustPressed(int action) const {
  const auto state = actions_.find(action);
  return !paused_ && state != actions_.end() && state->second.pressed;
}

bool InputManager::JustReleased(int action) const {
  const auto state = actions_.find(action);
  return !paused_ && state != actions_.end() && state->second.released;
}

float InputManager::WheelDelta(sf::Mouse::Wheel wheel) const {
  if (paused_) {
    return 0.f;
  }
  return wheel == sf::Mouse::Wheel::Vertical ? wheelVertical_ : wheelHorizontal_;
}

sf::Vector2f InputManager::MouseDelta() const { return paused_ ? sf::Vector2f{} : mouseDelta_; }

void InputManager::BeginFrame() {
  pressEvents_.clear();
  releaseEvents_.clear();
  wheelVertical_ = 0.f;
  wheelHorizontal_ = 0.f;
  mouseDelta_ = {};

  for (auto &entry : actions_) {
    entry.second.pressed = false; // un flanco solo vale durante el frame en que ocurrió
    entry.second.released = false;
  }
}

void InputManager::ProcessEvent(const sf::Event &event) {
  TrackDevice(event);
  if (paused_) {
    return; // lo que llega en pausa no se guarda para cuando la escena vuelva
  }

  if (const auto *keyDown = event.getIf<sf::Event::KeyPressed>()) {
    MarkActions<Input::Keyboard>(bindings_, pressEvents_,
                                 [&](const Input::Keyboard &binding) { return binding.key == keyDown->scancode; });
  } else if (const auto *keyUp = event.getIf<sf::Event::KeyReleased>()) {
    MarkActions<Input::Keyboard>(bindings_, releaseEvents_,
                                 [&](const Input::Keyboard &binding) { return binding.key == keyUp->scancode; });
  } else if (const auto *mouseDown = event.getIf<sf::Event::MouseButtonPressed>()) {
    MarkActions<Input::Mouse>(bindings_, pressEvents_,
                              [&](const Input::Mouse &binding) { return binding.button == mouseDown->button; });
  } else if (const auto *mouseUp = event.getIf<sf::Event::MouseButtonReleased>()) {
    MarkActions<Input::Mouse>(bindings_, releaseEvents_,
                              [&](const Input::Mouse &binding) { return binding.button == mouseUp->button; });
  } else if (const auto *padDown = event.getIf<sf::Event::JoystickButtonPressed>()) {
    MarkActions<Input::Gamepad>(bindings_, pressEvents_, [&](const Input::Gamepad &binding) {
      return SameJoystickButton(binding, padDown->joystickId, padDown->button);
    });
  } else if (const auto *padUp = event.getIf<sf::Event::JoystickButtonReleased>()) {
    MarkActions<Input::Gamepad>(bindings_, releaseEvents_, [&](const Input::Gamepad &binding) {
      return SameJoystickButton(binding, padUp->joystickId, padUp->button);
    });
  } else if (const auto *wheel = event.getIf<sf::Event::MouseWheelScrolled>()) {
    (wheel->wheel == sf::Mouse::Wheel::Vertical ? wheelVertical_ : wheelHorizontal_) += wheel->delta;
  } else if (const auto *moved = event.getIf<sf::Event::MouseMovedRaw>()) {
    mouseDelta_ += sf::Vector2f(moved->delta); // movimiento físico, sin aceleración ni tope del borde
  }
}

void InputManager::Update(float deltaTime) {
  if (paused_) {
    return;
  }

  // Dirección de menú: un pulso al empezar a inclinar, otro tras la espera inicial y después uno por intervalo.
  navigation_ = {};
  const sf::Vector2i direction = NavigationDirection();
  if (direction == sf::Vector2i{}) {
    heldDirection_ = {};
    repeatElapsed_ = 0.f;
    repeating_ = false;
  } else if (direction != heldDirection_) {
    navigation_ = direction;
    heldDirection_ = direction;
    repeatElapsed_ = 0.f;
    repeating_ = false;
  } else {
    repeatElapsed_ += std::clamp(deltaTime, 0.f, 1.f);
    const float interval = preferences_.repeatInterval / preferences_.sensitivity;
    const float wait = repeating_ ? interval : preferences_.repeatDelay;
    if (repeatElapsed_ >= wait) {
      navigation_ = direction;
      repeatElapsed_ = std::fmod(repeatElapsed_ - wait, interval);
      repeating_ = true;
    }
  }

  for (auto &[action, state] : actions_) {
    const bool down = IsDown(action);
    const bool known = state.wasDown.has_value(); // sin referencia, el nivel por sí solo no es un flanco
    const bool before = state.wasDown.value_or(false);

    // Se activó: estaba suelta y ahora está pulsada, o se pulsó y soltó entre dos frames.
    state.pressed = !before && ((known && down) || pressEvents_.contains(action));
    // Se soltó: estaba pulsada y ya no lo está, o un toque corto terminó dentro del frame.
    state.released = !down && ((known && before) || releaseEvents_.contains(action));
    state.wasDown = down;
  }
}

void InputManager::SetPaused(bool paused) {
  if (paused == paused_) {
    return; // el motor lo llama en cada frame: solo actúan los cambios
  }

  paused_ = paused;
  if (paused) {
    BeginFrame(); // lo anotado antes de pausar no debe llegar a la escena al volver
    for (auto &entry : actions_) {
      entry.second.wasDown.reset(); // lo que siga pulsado al volver no cuenta como pulsación nueva
    }
  }
}

// Copia ordenada por acción: el mapa no tiene orden y la lista de una herramienta no debe saltar entre frames.
std::vector<std::pair<int, Input::Binding>> InputManager::Bindings() const {
  std::vector<std::pair<int, Input::Binding>> list(bindings_.begin(), bindings_.end());
  std::ranges::stable_sort(list, {}, &std::pair<int, Input::Binding>::first);
  return list;
}

// Una acción está pulsada si cualquiera de sus bindings lo está.
bool InputManager::IsDown(int action) const {
  const auto [first, last] = bindings_.equal_range(action);

  return std::any_of(first, last, [this](const auto &entry) {
    return std::visit([this](const auto &binding) { return this->Pressed(binding); }, entry.second);
  });
}

bool InputManager::Pressed(const Input::Keyboard &binding) const {
  return device_->KeyDown(binding.key);
}

bool InputManager::Pressed(const Input::Mouse &binding) const {
  return device_->MouseDown(binding.button);
}

bool InputManager::Pressed(const Input::Gamepad &binding) const {
  const auto button = Input::LogicalToHardware(binding.button, binding.id);
  if (!button) {
    return TriggerDown(binding); // un perfil sin botón para L2 y R2 los tiene en los gatillos
  }
  return device_->JoystickDown(static_cast<unsigned int>(binding.id), static_cast<unsigned int>(*button));
}

// Gatillos como botones: pulsados a partir de la mitad del recorrido. Si el sistema da cada gatillo por separado, de ahí, y
// se pueden pulsar los dos a la vez. Si no, juntos comparten el eje Z, el izquierdo hacia el lado positivo y el derecho
// hacia el negativo; separados, el izquierdo va en Z y el derecho en R.
bool InputManager::TriggerDown(const Input::Gamepad &binding) const {
  if (binding.button != GamepadButton::L2 && binding.button != GamepadButton::R2) {
    return false;
  }
  const auto id = static_cast<unsigned int>(binding.id);
  const bool left = binding.button == GamepadButton::L2;
  if (const std::optional<float> value = device_->Trigger(id, left)) {
    return *value > 50;
  }
  if (preferences_.separateTriggers) {
    return device_->JoystickAxis(id, left ? sf::Joystick::Axis::Z : sf::Joystick::Axis::R) > 50;
  }
  const float shared = device_->JoystickAxis(id, sf::Joystick::Axis::Z);
  return left ? shared > 50 : shared < -50;
}

// El eje llega entre -100 y 100: se divide entre 100 para compararlo con el umbral.
bool InputManager::Pressed(const Input::Axis &binding) const {
  const float axis = device_->JoystickAxis(static_cast<unsigned int>(binding.id), binding.axis) / 100;
  return (binding.threshold >= 0) ? axis > binding.threshold : axis < binding.threshold;
}
