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

  // Carga XInputGetState al primer uso.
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

  // Lee el teclado, el ratón y el mando reales.
  class SfmlInputDevice final : public InputDevice {
  public:
    bool KeyDown(sf::Keyboard::Scan key) const override { return sf::Keyboard::isKeyPressed(key); }
    bool MouseDown(sf::Mouse::Button button) const override { return sf::Mouse::isButtonPressed(button); }
    bool JoystickDown(unsigned int id, unsigned int button) const override { return sf::Joystick::isButtonPressed(id, button); }
    float JoystickAxis(unsigned int id, sf::Joystick::Axis axis) const override { return sf::Joystick::getAxisPosition(id, axis); }
    bool JoystickConnected(unsigned int id) const override { return sf::Joystick::isConnected(id); }

    // En Windows, los gatillos de Xbox se leen por XInput.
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

  const SfmlInputDevice sfmlDevice{}; // sin estado, compartida por todos los gestores

  // Anota las acciones cuyo control coincide con el evento.
  template <typename T, typename Match>
  void MarkActions(const std::unordered_multimap<int, Input::Binding> &bindings,
                   std::unordered_set<int> &actions, Match matches) {
    for (const auto &[action, binding] : bindings) {
      if (const T *control = std::get_if<T>(&binding); control && matches(*control)) {
        actions.insert(action);
      }
    }
  }

  // Compara el botón físico del mismo mando.
  bool SameJoystickButton(const Input::Gamepad &binding, unsigned int id, unsigned int button) {
    return binding.id == static_cast<int>(id) &&
           Input::LogicalToHardware(binding.button, binding.id) == static_cast<int>(button);
  }
} // namespace

InputManager::InputManager() : InputManager(sfmlDevice) {}
InputManager::InputManager(const InputDevice &device) : device_(&device) {
  Input::SetGamepadProfile(preferences_.profile); // fija el perfil de todo el motor
}

void InputManager::SetGamepadPreferences(const Input::GamepadPreferences &preferences) {
  const Input::GamepadPreferences sane = Input::Sanitize(preferences);
  Input::SetGamepadProfile(sane.profile);
  if (sane == preferences_) {
    return;
  }
  preferences_ = sane;
  ++preferencesRevision_;
  // Otro reparto de botones reinicia los flancos.
  for (auto &entry : actions_) {
    entry.second.wasDown.reset();
  }
  heldDirection_ = NavigationDirection(); // cambiar un ajuste no da un pulso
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
  // Aplica la zona muerta y la sensibilidad.
  return direction.length() > preferences_.deadzone ? direction * preferences_.sensitivity : sf::Vector2f{};
}

float InputManager::GamepadAxis(unsigned int pad, sf::Joystick::Axis axis) const {
  if (paused_) {
    return 0.f;
  }
  // Eje entre -1 y 1 con zona muerta.
  const float value = std::clamp(device_->JoystickAxis(pad, axis) / 100, -1.f, 1.f);
  return std::abs(value) > preferences_.deadzone ? value : 0.f;
}

sf::Vector2i InputManager::NavigationDirection() const {
  const auto axis = [this](sf::Joystick::Axis which) { return device_->JoystickAxis(activePad_, which) / 100; };
  const auto sign = [](float value, float threshold) { return value > threshold ? 1 : (value < -threshold ? -1 : 0); };
  sf::Vector2i direction(sign(axis(sf::Joystick::Axis::X) * (preferences_.invertX ? -1.f : 1.f), preferences_.deadzone),
                         sign(axis(sf::Joystick::Axis::Y) * (preferences_.invertY ? -1.f : 1.f), preferences_.deadzone));
  // La cruceta manda sobre la palanca.
  if (const int x = sign(axis(sf::Joystick::Axis::PovX), 0.5f)) {
    direction.x = x;
  }
  if (const int y = sign(axis(sf::Joystick::Axis::PovY), 0.5f)) {
    direction.y = -y;
  }
  return direction;
}

void InputManager::TrackDevice(const sf::Event &event) {
  // Movimiento crudo, solo del ratón.
  if (event.is<sf::Event::KeyPressed>() || event.is<sf::Event::MouseButtonPressed>() || event.is<sf::Event::MouseWheelScrolled>() ||
      event.is<sf::Event::MouseMovedRaw>()) {
    lastDevice_ = Input::Device::KeyboardMouse;
  } else if (const auto *button = event.getIf<sf::Event::JoystickButtonPressed>()) {
    lastDevice_ = Input::Device::Gamepad;
    activePad_ = button->joystickId;
  } else if (const auto *moved = event.getIf<sf::Event::JoystickMoved>()) {
    if (std::abs(moved->position) > preferences_.deadzone * 100) { // ignora el temblor de la palanca
      lastDevice_ = Input::Device::Gamepad;
      activePad_ = moved->joystickId;
    }
  }
}

void InputManager::Bind(int action, const Input::Binding &binding) {
  bindings_.emplace(action, binding);
  // Un control nuevo reinicia el flanco.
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
    return; // no guarda lo que llega en pausa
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

  // Pulso al inclinar, otro tras la espera y luego repeticiones.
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
    const bool known = state.wasDown.has_value(); // sin referencia no hay flanco
    const bool before = state.wasDown.value_or(false);

    // Se activó en este frame.
    state.pressed = !before && ((known && down) || pressEvents_.contains(action));
    // Se soltó en este frame.
    state.released = !down && ((known && before) || releaseEvents_.contains(action));
    state.wasDown = down;
  }
}

void InputManager::SetPaused(bool paused) {
  if (paused == paused_) {
    return; // solo actúan los cambios
  }

  paused_ = paused;
  if (paused) {
    BeginFrame(); // descarta lo anotado antes de pausar
    for (auto &entry : actions_) {
      entry.second.wasDown.reset(); // lo que siga pulsado no cuenta como nuevo
    }
  }
}

// Copia ordenada por acción.
std::vector<std::pair<int, Input::Binding>> InputManager::Bindings() const {
  std::vector<std::pair<int, Input::Binding>> list(bindings_.begin(), bindings_.end());
  std::ranges::stable_sort(list, {}, &std::pair<int, Input::Binding>::first);
  return list;
}

// Pulsada si lo está cualquiera de sus bindings.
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
    return TriggerDown(binding); // sin botón, se leen los gatillos
  }
  return device_->JoystickDown(static_cast<unsigned int>(binding.id), static_cast<unsigned int>(*button));
}

// Gatillos como botones, pulsados a media carrera.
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

// Pasa el eje a -1..1 y lo compara con el umbral.
bool InputManager::Pressed(const Input::Axis &binding) const {
  const float axis = device_->JoystickAxis(static_cast<unsigned int>(binding.id), binding.axis) / 100;
  return (binding.threshold >= 0) ? axis > binding.threshold : axis < binding.threshold;
}
